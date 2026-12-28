#include "setup_install.h"
#include "map_update_wince.h"
#include "zlib.h"
#include <stdlib.h>
#include <wchar.h>

int setup_french;

#define MAX_FILES 4096
#define RESERVE (1024UL * 1024)
#define STAGED L".np-new"
#define BACKUP L".np-old"

struct entry {
    WCHAR *path;
    DWORD size, crc, offset;
    int staged, saved, installed, unchanged;
    const WCHAR *map_name;
};

static BYTE buffer[64 * 1024];

static int present(const WCHAR *path) {
    return GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES;
}

static int directory(const WCHAR *path) {
    DWORD attr = GetFileAttributesW(path);
    return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY);
}

static int join(WCHAR *path, const WCHAR *base, const WCHAR *part) {
    if (wcslen(base) + wcslen(part) + 1 + wcslen(STAGED) >= MAX_PATH)
        return 0;
    wcscpy(path, base);
    wcscat(path, L"\\");
    wcscat(path, part);
    return 1;
}

static int parents(WCHAR *path, size_t root) {
    WCHAR *p = path + root + 1;
    while ((p = wcschr(p, L'\\'))) {
        int ok;
        *p = 0;
        ok = directory(path) || CreateDirectoryW(path, NULL);
        *p++ = L'\\';
        if (!ok)
            return 0;
    }
    return 1;
}

static HANDLE open_input(const WCHAR *path) {
    return CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
}

static int read_bytes(HANDLE file, void *data, DWORD size) {
    DWORD got;
    return ReadFile(file, data, size, &got, NULL) && got == size;
}

static int write_bytes(HANDLE file, const void *data, DWORD size) {
    DWORD written;
    return WriteFile(file, data, size, &written, NULL) && written == size;
}

/* Only the bundled app files can be replaced by a payload. */
static int app_path(WORD size, WCHAR *path) {
    static const WCHAR *files[] = {L"navit.exe", L"navit-core.exe", L"navit.xml", L"navit.dtd",
                                   L"COPYING", L"COPYRIGHT", L"GPL-2", L"LGPL-2", NULL};
    DWORD i;
    for (i = 0; i < size; i++) {
        if (!buffer[i] || !strchr("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789./_-!", buffer[i]))
            return 0;
        if ((!i || buffer[i-1] == '/') && (buffer[i] == '.' || buffer[i] == '/'))
            return 0;
        if (buffer[i] == '.' && (i+1 == size || buffer[i+1] == '/'))
            return 0;
        path[i] = buffer[i] == '/' ? L'\\' : buffer[i];
    }
    path[size] = 0;
    if (path[size-1] == L'\\')
        return 0;
    for (i = 0; files[i]; i++)
        if (!wcscmp(path, files[i]))
            return 1;
    return !wcsncmp(path, L"icons\\", 6) || !wcsncmp(path, L"locale\\", 7) ||
           !wcsncmp(path, L"espeak-data\\", 12) ||
           (!wcsncmp(path, L"navit_layout_", 13) && !wcschr(path, L'\\') && !wcscmp(path + size - 4, L".xml"));
}

static int set_path(struct entry *item, const WCHAR *target, const WCHAR *name) {
    WCHAR path[MAX_PATH];
    if (!join(path, target, name))
        return 0;
    item->path = malloc((wcslen(path) + 1) * sizeof(WCHAR));
    if (!item->path)
        return 0;
    wcscpy(item->path, path);
    return !present(wcscat(path, BACKUP));
}

/* Copy only the numeric location from a previous configuration. */
static int find_center(HANDLE file, char *center) {
    DWORD size = GetFileSize(file, NULL);
    char *start, *end;
    if (size >= sizeof(buffer) || !read_bytes(file, buffer, size))
        return 0;
    buffer[size] = 0;
    start = strstr((char *)buffer, "center=\"");
    if (!start)
        return 0;
    start += 8;
    end = strchr(start, '"');
    if (!end || end - start >= 64)
        return 0;
    *end = 0;
    if (strspn(start, "-0123456789. ") != strlen(start) || !strchr(start, ' '))
        return 0;
    strcpy(center, start);
    return 1;
}

static int restore_center(const WCHAR *staged, const WCHAR *old, const WCHAR *mapdir) {
    WCHAR source[MAX_PATH], *slash;
    char center[64], *start, *end;
    HANDLE file = INVALID_HANDLE_VALUE;
    DWORD size;
    int ok;
    if (mapdir) {
        wcscpy(source, mapdir);
        slash = wcsrchr(source, L'\\');
        if (slash && !_wcsicmp(slash, L"\\maps")) {
            wcscpy(slash, L"\\navit.xml");
            file = open_input(source);
        }
    }
    if (file == INVALID_HANDLE_VALUE)
        file = open_input(old);
    if (file == INVALID_HANDLE_VALUE)
        return 1;
    ok = find_center(file, center);
    CloseHandle(file);
    if (!ok)
        return 1;
    file = CreateFileW(staged, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
    if (file == INVALID_HANDLE_VALUE)
        return 0;
    size = GetFileSize(file, NULL);
    ok = size < sizeof(buffer) && read_bytes(file, buffer, size);
    if (ok) {
        buffer[size] = 0;
        start = strstr((char *)buffer, "center=\"");
        end = start ? strchr(start + 8, '"') : NULL;
        ok = end && SetFilePointer(file, start + 8 - (char *)buffer, NULL, FILE_BEGIN) != INVALID_SET_FILE_POINTER &&
             write_bytes(file, center, strlen(center)) && write_bytes(file, end, strlen(end)) && SetEndOfFile(file);
    }
    return CloseHandle(file) && ok;
}

static int stage(struct entry *item, HANDLE package, const WCHAR *mapdir, DWORD *done, DWORD total,
                 void (*progress)(DWORD, DWORD, int)) {
    WCHAR path[MAX_PATH];
    HANDLE in = package, out;
    DWORD left = item->size;
    uLong crc = crc32(0L, Z_NULL, 0);
    int ok = 0;
    if (item->map_name) {
        if (!item->size)
            return 1;
        if (!join(path, mapdir, item->map_name) || (in = open_input(path)) == INVALID_HANDLE_VALUE)
            return 0;
    } else if (SetFilePointer(in, item->offset, NULL, FILE_BEGIN) == INVALID_SET_FILE_POINTER)
        return 0;
    /* Avoid thousands of flash writes when the icons and voices match. */
    if (!item->map_name && left && left <= sizeof(buffer)/2 &&
        _wcsicmp(wcsrchr(item->path, '\\'), L"\\navit.xml")) {
        HANDLE old = open_input(item->path);
        if (old != INVALID_HANDLE_VALUE) {
            DWORD high;
            int same = GetFileSize(old, &high) == left && !high &&
                       read_bytes(old, buffer, left) && read_bytes(in, buffer+left, left) &&
                       !memcmp(buffer, buffer+left, left) && crc32(crc, buffer, left) == item->crc;
            CloseHandle(old);
            if (same) {
                item->unchanged = 1;
                *done += left;
                if (progress)
                    progress(*done, total, 0);
                return 1;
            }
            if (SetFilePointer(in, item->offset, NULL, FILE_BEGIN) == INVALID_SET_FILE_POINTER)
                return 0;
        }
    }
    wcscat(wcscpy(path, item->path), STAGED);
    out = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
    if (out != INVALID_HANDLE_VALUE) {
        item->staged = 1;
        while (left) {
            DWORD block = left < sizeof(buffer) ? left : sizeof(buffer);
            if (!read_bytes(in, buffer, block) || !write_bytes(out, buffer, block))
                break;
            if (!item->map_name)
                crc = crc32(crc, buffer, block);
            left -= block;
            *done += block;
            if ((*done % RESERVE) < block)
                SystemIdleTimerReset();
            if (progress)
                progress(*done, total, 0);
        }
        ok = CloseHandle(out) && !left && (item->map_name || crc == item->crc);
    }
    if (item->map_name)
        CloseHandle(in);
    return ok;
}

/* Reserve a new folder so a previous map and its licence always stay together. */
static int reserve_backup(const WCHAR *target, WCHAR *backup) {
    WCHAR name[32];
    int i;
    for (i = 1; i <= 999; i++) {
        WCHAR path[MAX_PATH];
        wsprintfW(name, L"maps\\backup%d", i);
        if (!join(backup, target, name) || !join(path, backup, L"manifest.json"))
            return 0;
        if (!present(backup))
            return CreateDirectoryW(backup, NULL);
    }
    return 0;
}

static void backup_path(WCHAR *path, const struct entry *item, const WCHAR *backup) {
    if (item->map_name && *backup)
        join(path, backup, item->map_name);
    else
        wcscat(wcscpy(path, item->path), BACKUP);
}

static int replace(struct entry *item, const WCHAR *backup) {
    WCHAR path[MAX_PATH];
    if (present(item->path)) {
        backup_path(path, item, backup);
        if (!MoveFileW(item->path, path))
            return 0;
        item->saved = 1;
    }
    if (item->staged) {
        wcscat(wcscpy(path, item->path), STAGED);
        if (!MoveFileW(path, item->path))
            return 0;
        item->installed = 1;
        item->staged = 0;
    }
    return 1;
}

static int finish(struct entry *items, DWORD count, int success, const WCHAR *backup) {
    WCHAR path[MAX_PATH];
    int ok = 1;
    while (count) {
        struct entry *item = &items[--count];
        if (!success && item->installed && !DeleteFileW(item->path))
            ok = 0;
        if (item->saved && !(success && item->map_name && *backup)) {
            backup_path(path, item, backup);
            if (!(success ? DeleteFileW(path) : MoveFileW(path, item->path)))
                ok = 0;
        }
        if (item->staged && !DeleteFileW(wcscat(wcscpy(path, item->path), STAGED)))
            ok = 0;
        free(item->path);
    }
    free(items);
    return ok;
}

int setup_installed(const WCHAR *target) {
    WCHAR path[MAX_PATH];
    HANDLE file;
    DWORD size, high;
    int pocket;
    if (!join(path, target, L"navit.exe") || !present(path) || directory(path) ||
        !join(path, target, L"navit.xml") || !present(path) || directory(path))
        return 0;
    if (join(path, target, L"navit-core.exe") && present(path))
        return 1;
    /* Older internal exports run the core directly. Require Pocket's menu and commands. */
    if (!join(path, target, L"icons\\menu1.dat") || !present(path) || !join(path, target, L"navit.xml"))
        return 0;
    file = open_input(path);
    if (file == INVALID_HANDLE_VALUE)
        return 0;
    size = GetFileSize(file, &high);
    pocket = !high && size < sizeof(buffer) && read_bytes(file, buffer, size);
    CloseHandle(file);
    if (!pocket)
        return 0;
    buffer[size] = 0;
    return strstr((char *)buffer, "pocket_mode(") && strstr((char *)buffer, "pocket_maps(");
}

int setup_install(const WCHAR *package, const WCHAR *target, const WCHAR *mapdir,
                void (*progress)(DWORD done, DWORD total, int finishing), WCHAR *error) {
    static const WCHAR *maps[] = {L"map.bin", L"manifest.json", L"LICENCE.txt"};
    struct entry *items = NULL, *xml = NULL;
    WCHAR name[MAX_PATH], path[MAX_PATH], backup[MAX_PATH] = {0};
    HANDLE in;
    ULARGE_INTEGER available;
    DWORD start, i, count, entries = 0, done = 0, total = 0, size, high;
    int flags = 0, updating, success = 0;
    if (mapdir && !*mapdir)
        mapdir = NULL;
    wcscpy(error, SETUP_TEXT("Choose a folder for Navit Pocket.", "Choisissez un dossier pour Navit Pocket."));
    if (!target || target[0] != L'\\' || target[wcslen(target)-1] == L'\\' ||
        !join(path, target, L"navit.exe"))
        return 0;
    updating = present(path);
    if (updating && !setup_installed(target)) {
        wcscpy(error, SETUP_TEXT("The selected folder contains another application.", "Le dossier choisi contient une autre application."));
        return 0;
    }
    wcscpy(error, SETUP_TEXT("The Navit Pocket package is missing or damaged.", "Le fichier d'installation de Navit Pocket est absent ou endommagé."));
    in = open_input(package);
    if (in == INVALID_HANDLE_VALUE)
        return 0;
    size = GetFileSize(in, &high);
    if (high || size > 0x7fffffff || size < 12 ||
        SetFilePointer(in, -4, NULL, FILE_END) == INVALID_SET_FILE_POINTER ||
        !read_bytes(in, &start, 4) || !start || start > size-12 ||
        SetFilePointer(in, start, NULL, FILE_BEGIN) != start ||
        !read_bytes(in, buffer, 4) || memcmp(buffer, "NPK1", 4) ||
        !read_bytes(in, &count, 4) || !count || count > MAX_FILES)
        goto cleanup;
    size -= 4;
    entries = count + (mapdir ? 3 : 0);
    items = calloc(entries, sizeof(*items));
    if (!items) {
        wcscpy(error, SETUP_TEXT("Close other programs and try again.", "Fermez les autres programmes et réessayez."));
        goto cleanup;
    }
    for (i = 0; i < count; i++) {
        struct entry *item = &items[i];
        WORD length;
        if (!read_bytes(in, &length, 2) || !length || length >= MAX_PATH ||
            !read_bytes(in, &item->size, 4) || !read_bytes(in, &item->crc, 4) ||
            !read_bytes(in, buffer, length) || !app_path(length, name))
            goto cleanup;
        if (!set_path(item, target, name) || (!updating && present(item->path)) || directory(item->path)) {
            wcscpy(error, SETUP_TEXT("An app file or a previous backup is in the way. Check the installation folder.", "Vérifiez le dossier d'installation. Un fichier ou une sauvegarde bloque la copie."));
            goto cleanup;
        }
        item->offset = SetFilePointer(in, 0, NULL, FILE_CURRENT);
        if (item->offset > size || item->size > size - item->offset ||
            SetFilePointer(in, item->size, NULL, FILE_CURRENT) == INVALID_SET_FILE_POINTER)
            goto cleanup;
        total += item->size;
        if (!wcscmp(name, L"navit.xml"))
            xml = item;
        if (item->size && !wcscmp(name, L"navit.exe"))
            flags |= 1;
        if (item->size && !wcscmp(name, L"navit-core.exe"))
            flags |= 2;
    }
    if (!xml || !xml->size || flags != 3 || SetFilePointer(in, 0, NULL, FILE_CURRENT) != size)
        goto cleanup;
    for (i = count; i < entries; i++) {
        struct entry *item = &items[i];
        HANDLE source;
        item->map_name = maps[i-count];
        wcscpy(error, SETUP_TEXT("Check the map folder and any earlier backup files.", "Vérifiez le dossier de la carte et les sauvegardes précédentes."));
        wcscat(wcscpy(name, L"maps\\"), item->map_name);
        if (!set_path(item, target, name) || directory(item->path) || !join(path, mapdir, item->map_name))
            goto cleanup;
        if (i > count && present(item->path) && !present(items[count].path)) {
            wcscpy(error, SETUP_TEXT("The maps folder contains loose map details. Move them before copying a map.", "Déplacez les fichiers de description sans carte du dossier maps avant la copie."));
            goto cleanup;
        }
        if (!_wcsicmp(path, item->path)) {
            wcscpy(error, SETUP_TEXT("This map is already in the installation folder. Choose an app update only.", "Cette carte est déjà installée. Mettez à jour uniquement l'application."));
            goto cleanup;
        }
        if (i == count && !wince_map_has_index(path))
            goto cleanup;
        if (i > count && !present(path)) {
            if (GetLastError() != ERROR_FILE_NOT_FOUND)
                goto cleanup;
            continue;
        }
        source = open_input(path);
        if (source == INVALID_HANDLE_VALUE)
            goto cleanup;
        item->size = GetFileSize(source, &high);
        CloseHandle(source);
        if (high || !item->size || item->size > 0x7fffffff || item->size > MAXDWORD - total)
            goto cleanup;
        total += item->size;
    }
    wcscpy(error, SETUP_TEXT("Could not open the installation folder.", "Impossible d'ouvrir le dossier d'installation."));
    if (!directory(target) && !CreateDirectoryW(target, NULL))
        goto cleanup;
    wcscpy(error, SETUP_TEXT("Check the free space in the installation folder.", "Vérifiez l'espace libre dans le dossier d'installation."));
    if (!GetDiskFreeSpaceExW(target, &available, NULL, NULL) || available.QuadPart < (ULONGLONG)total + RESERVE)
        goto cleanup;
    if (progress)
        progress(0, total, 0);
    wcscpy(error, SETUP_TEXT("Copy failed. Check the package, free space and any .np-new files.", "Échec de la copie. Vérifiez le fichier d'installation, l'espace libre et les fichiers .np-new."));
    for (i = 0; i < entries; i++) {
        if (!parents(items[i].path, wcslen(target)) || !stage(&items[i], in, mapdir, &done, total, progress))
            goto cleanup;
    }
    if (!restore_center(wcscat(wcscpy(path, xml->path), STAGED), xml->path, mapdir))
        goto cleanup;
    if (mapdir && !wince_map_has_index(wcscat(wcscpy(path, items[count].path), STAGED)))
        goto cleanup;
    if (mapdir && present(items[count].path) && !reserve_backup(target, backup)) {
        wcscpy(error, SETUP_TEXT("Could not create a backup folder for the current map.", "Impossible de créer un dossier de sauvegarde pour la carte actuelle."));
        goto cleanup;
    }
    wcscpy(error, SETUP_TEXT("Could not switch files. Quit Navit Pocket and try again.", "Impossible de remplacer les fichiers. Quittez Navit Pocket et réessayez."));
    for (i = 0; i < entries; i++) {
        if (progress)
            progress(i, entries, 1);
        if (!(i % 32))
            SystemIdleTimerReset();
        if (!items[i].unchanged && !replace(&items[i], backup))
            goto cleanup;
    }
    success = 1;
    *error = 0;
cleanup:
    CloseHandle(in);
    if (items && !finish(items, entries, success, backup))
        wcscpy(error, success ? SETUP_TEXT("Installed. Some .np-old backups remain.", "Installation terminée. Il reste des sauvegardes .np-old.") :
                               SETUP_TEXT("Could not restore all files. Keep the map backup and .np-old files for recovery.", "Certains fichiers sont irrécupérables automatiquement. Gardez la sauvegarde de la carte et les fichiers .np-old."));
    return success;
}
