#ifndef NAVIT_POCKET_REGION_H
#define NAVIT_POCKET_REGION_H
#include <stdio.h>
#include <string.h>

#define REGION_LIMIT 48

/* Each name is a single folder below navit/regions. */
static inline int pocket_region_name(const char *name) {
    size_t n = strlen(name);
    return n && n <= REGION_LIMIT && name[0] != ' ' && name[n-1] != ' '
        && strspn(name, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 _-") == n;
}

static inline int pocket_region_read(FILE *file, char *name) {
    size_t n = fread(name, 1, REGION_LIMIT + 1, file);
    if (!n || n > REGION_LIMIT || ferror(file) || memchr(name, 0, n))
        return 0;
    name[n] = 0;
    return pocket_region_name(name);
}
#endif
