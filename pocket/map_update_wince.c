/* Apply a map update from SD to the iPAQ File Store. */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "zlib.h"
#include "map_update_wince.h"

#define TITLE L"Navit Pocket Map Update"
#define STORE L"\\iPAQ File Store\\navit"
#define MAPS STORE L"\\maps"
#define RESERVE (1024UL * 1024)
#define MAX_MAP 0x7fffffffUL
#define UPDATE_DONE 2
#define UPDATE_METADATA_ERROR 3

static BYTE buffer[64 * 1024];

static int message(const WCHAR *text) {
    MessageBoxW(NULL, text, TITLE, MB_OK | MB_ICONEXCLAMATION | MB_SETFOREGROUND | MB_TOPMOST);
    return 1;
}

static int present(const WCHAR *path) {
    return GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES;
}

static int recover(const WCHAR *active, const WCHAR *previous) {
    if (wince_map_has_zip_ends(active))
        return 1;
    if (!wince_map_has_zip_ends(previous) || (present(active) && !DeleteFileW(active)))
        return 0;
    return MoveFileW(previous, active);
}

static int read_crc(const WCHAR *path, DWORD *value) {
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    DWORD count, i, crc = 0;
    char text[10];
    int ok;
    if (file == INVALID_HANDLE_VALUE)
        return 0;
    ok = ReadFile(file, text, sizeof(text), &count, NULL);
    CloseHandle(file);
    if (!ok || count != 9 || text[8] != '\n')
        return 0;
    for (i = 0; i < 8; i++) {
        unsigned char c = text[i];
        if (c >= '0' && c <= '9')
            crc = (crc << 4) | (c - '0');
        else if (c >= 'a' && c <= 'f')
            crc = (crc << 4) | (c - 'a' + 10);
        else
            return 0;
    }
    *value = crc;
    return 1;
}

static int copy_map(HANDLE in, const WCHAR *path, DWORD size, DWORD expected) {
    HANDLE out = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
    DWORD count, written, total = 0;
    uLong crc = crc32(0L, Z_NULL, 0);
    int ok = 0;
    if (out == INVALID_HANDLE_VALUE)
        return 0;
    while (ReadFile(in, buffer, sizeof(buffer), &count, NULL)) {
        if (!count) {
            ok = total == size && crc == expected && FlushFileBuffers(out);
            break;
        }
        if (!total && (count < 4 || memcmp(buffer, "PK\003\004", 4)))
            break;
        if (count > size - total || !WriteFile(out, buffer, count, &written, NULL) || written != count)
            break;
        crc = crc32(crc, buffer, count);
        total += count;
        if (total % RESERVE == 0)
            SystemIdleTimerReset();
    }
    if (!CloseHandle(out))
        ok = 0;
    if (!ok)
        DeleteFileW(path);
    return ok;
}

static int stage_manifest(const WCHAR *source, const WCHAR *target, int legacy) {
    HANDLE in, out;
    DWORD size, count;
    char *name;
    const char field[] = "\"filename\": \"map.bin\"";
    const char replacement[] = "\"filename\": \"alberta.bin\"";
    const DWORD extra = sizeof(replacement) - sizeof(field);
    int ok;
    in = CreateFileW(source, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (in == INVALID_HANDLE_VALUE)
        return 0;
    size = GetFileSize(in, NULL);
    ok = size > 0 && size < sizeof(buffer) - extra - 1 &&
         ReadFile(in, buffer, size, &count, NULL) && count == size;
    CloseHandle(in);
    if (!ok)
        return 0;
    buffer[size] = 0;
    name = strstr((char *)buffer, field);
    if (!name)
        return 0;
    if (legacy) {
        memmove(name + sizeof(replacement) - 1, name + sizeof(field) - 1,
                size - (name - (char *)buffer) - (sizeof(field) - 1));
        memcpy(name, replacement, sizeof(replacement) - 1);
        size += extra;
    }
    out = CreateFileW(target, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
    if (out == INVALID_HANDLE_VALUE)
        return 0;
    ok = WriteFile(out, buffer, size, &count, NULL) && count == size && FlushFileBuffers(out);
    if (!CloseHandle(out))
        ok = 0;
    if (!ok)
        DeleteFileW(target);
    return ok;
}

static int switch_map(const WCHAR *active, const WCHAR *previous, const WCHAR *incoming) {
    if (present(previous) && !DeleteFileW(previous))
        return 0;
    if (!MoveFileW(active, previous))
        return 0;
    if (MoveFileW(incoming, active))
        return 1;
    MoveFileW(previous, active);
    return 0;
}

static int update(void) {
    WCHAR root[MAX_PATH], source[MAX_PATH], *end;
    const WCHAR *active = MAPS L"\\map.bin", *previous = MAPS L"\\map.bin.previous";
    const WCHAR *manifest = MAPS L"\\manifest.json", *old_manifest = MAPS L"\\manifest.json.previous";
    const WCHAR *incoming = MAPS L"\\navit-map.incoming", *new_manifest = MAPS L"\\navit-manifest.incoming";
    HANDLE in;
    DWORD len, size, high, expected;
    ULARGE_INTEGER free_bytes;
    int legacy, copied;

    len = GetModuleFileNameW(NULL, root, MAX_PATH);
    if (!len || len >= MAX_PATH || !(end = wcsrchr(root, L'\\')))
        return message(L"Could not find the update card.");
    *end = 0;
    if (wcslen(root) + wcslen(L"\\navit-update\\manifest.json") >= MAX_PATH)
        return message(L"The update card path is too long.");

    legacy = !present(active) && !present(previous);
    if (!legacy && (present(MAPS L"\\alberta.bin") || present(MAPS L"\\alberta.bin.previous")))
        return message(L"Both map names are present. Check the map path in Navit's configuration.");
    if (legacy) {
        active = MAPS L"\\alberta.bin";
        previous = MAPS L"\\alberta.bin.previous";
    }
    if (!recover(active, previous))
        return message(L"Could not find an installed map in the iPAQ File Store.");
    if (!present(manifest) && present(old_manifest))
        MoveFileW(old_manifest, manifest);

    wsprintfW(source, L"%s\\navit-update\\map.crc", root);
    if (!read_crc(source, &expected))
        return message(L"Could not read the map checksum on the update card.");
    wsprintfW(source, L"%s\\navit-update\\map.bin", root);
    in = CreateFileW(source, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (in == INVALID_HANDLE_VALUE)
        return message(L"Could not open the map on the update card.");
    size = GetFileSize(in, &high);
    if (!size || size > MAX_MAP || high) {
        CloseHandle(in);
        return message(L"The update map has an invalid size.");
    }
    if ((present(incoming) && !DeleteFileW(incoming)) || (present(new_manifest) && !DeleteFileW(new_manifest))) {
        CloseHandle(in);
        return message(L"Could not clear the earlier interrupted copy.");
    }
    if (!GetDiskFreeSpaceExW(L"\\iPAQ File Store", &free_bytes, NULL, NULL) ||
        free_bytes.QuadPart < (ULONGLONG)size + RESERVE) {
        CloseHandle(in);
        return message(L"There is not enough free space in the iPAQ File Store for the new map. If a previous backup remains, confirm the current map works before clearing the backup.");
    }
    if (MessageBoxW(NULL, L"Replace the map in the iPAQ File Store?\n\n"
                          L"Keep the card inserted and the device awake while the map copies.",
                    TITLE, MB_YESNO | MB_ICONQUESTION | MB_SETFOREGROUND | MB_TOPMOST) != IDYES) {
        CloseHandle(in);
        return 0;
    }

    wsprintfW(source, L"%s\\navit-update\\manifest.json", root);
    if (!stage_manifest(source, new_manifest, legacy)) {
        CloseHandle(in);
        return message(L"Could not stage the map information. The previous map is still in place.");
    }
    copied = copy_map(in, incoming, size, expected);
    CloseHandle(in);
    if (!copied || !wince_map_has_zip_ends(incoming)) {
        DeleteFileW(incoming);
        DeleteFileW(new_manifest);
        return message(L"The map did not copy or pass its checksum. The previous map is still in place.");
    }
    if (!switch_map(active, previous, incoming)) {
        DeleteFileW(incoming);
        DeleteFileW(new_manifest);
        return message(L"Could not switch maps. Run the updater again to recover the previous map.");
    }
    if ((present(old_manifest) && !DeleteFileW(old_manifest)) ||
        (present(manifest) && !MoveFileW(manifest, old_manifest)) ||
        !MoveFileW(new_manifest, manifest)) {
        if (!present(manifest) && present(old_manifest))
            MoveFileW(old_manifest, manifest);
        DeleteFileW(new_manifest);
        return UPDATE_METADATA_ERROR;
    }
    return UPDATE_DONE;
}

int WINAPI WinMain(HINSTANCE instance, HINSTANCE previous, LPWSTR arguments, int show) {
    HANDLE mutex;
    int status;
    SetLastError(ERROR_SUCCESS);
    mutex = CreateMutexW(NULL, FALSE, NAVIT_MAP_UPDATE_LOCK);
    if (!mutex)
        return message(L"Could not lock the Navit installation.");
    if (GetLastError() == ERROR_ALREADY_EXISTS || FindWindowW(L"NAVGRA", NULL)) {
        CloseHandle(mutex);
        return message(L"Quit Navit before installing the map update.");
    }
    status = update();
    CloseHandle(mutex);
    if (status == UPDATE_DONE) {
        MessageBoxW(NULL, L"The new map is ready. Open Navit from the iPAQ File Store.", TITLE,
                    MB_OK | MB_SETFOREGROUND | MB_TOPMOST);
        return 0;
    }
    if (status == UPDATE_METADATA_ERROR)
        return message(L"The new map is installed. Its map information could not be updated.");
    return status;
}
