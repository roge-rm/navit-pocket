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

#endif
