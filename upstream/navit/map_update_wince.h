#ifndef NAVIT_MAP_UPDATE_WINCE_H
#define NAVIT_MAP_UPDATE_WINCE_H

#include <windows.h>
#include <string.h>

#define NAVIT_MAP_UPDATE_LOCK L"NavitPocketMapUse"

/* Pocket publishes single ZIP files with no archive comment. */
static inline int wince_map_has_zip_ends(const WCHAR *path) {
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                              NULL, OPEN_EXISTING, 0, NULL);
    unsigned char tail[22];
    DWORD size, high, count;
    int ok;
    if (file == INVALID_HANDLE_VALUE)
        return 0;
    size = GetFileSize(file, &high);
    ok = !high && size > sizeof(tail) && size <= 0x7fffffffUL &&
         ReadFile(file, tail, 4, &count, NULL) && count == 4 && !memcmp(tail, "PK\003\004", 4) &&
         SetFilePointer(file, -(LONG)sizeof(tail), NULL, FILE_END) != INVALID_SET_FILE_POINTER &&
         ReadFile(file, tail, sizeof(tail), &count, NULL) && count == sizeof(tail) &&
         !memcmp(tail, "PK\005\006", 4) && !tail[20] && !tail[21];
    CloseHandle(file);
    return ok;
}

/* Pocket binfiles end with the index entry, then the ZIP or ZIP64 trailer. */
static inline int wince_map_has_index(const WCHAR *path) {
    HANDLE file;
    DWORD size, length, i, got;
    BYTE buffer[512];
    int ok = 0;
    if (!wince_map_has_zip_ends(path))
        return 0;
    file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
    if (file == INVALID_HANDLE_VALUE)
        return 0;
    size = GetFileSize(file, NULL);
    length = size < 512 ? size : 512;
    if (SetFilePointer(file, -(LONG)length, NULL, FILE_END) != INVALID_SET_FILE_POINTER &&
        ReadFile(file, buffer, length, &got, NULL) && got == length) {
        for (i = 0; i + 51 + 22 <= length; i++) {
            BYTE *p = buffer + i;
            DWORD end = i + 51 + p[30] + 256*p[31] + p[32] + 256*p[33];
            if (!memcmp(p, "PK\001\002", 4) && p[28] == 5 && !p[29] &&
                !memcmp(p+46, "index", 5) && memcmp(p+24, "\0\0\0\0", 4) &&
                (end+22 == length || (end+98 == length && !memcmp(buffer+end, "PK\006\006", 4)))) {
                ok = 1;
                break;
            }
        }
    }
    CloseHandle(file);
    return ok;
}

#endif
