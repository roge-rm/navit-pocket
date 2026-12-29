#ifndef NAVIT_POCKET_MAP_CLEANUP_H
#define NAVIT_POCKET_MAP_CLEANUP_H
#include "pocket_region.h"

enum pocket_cleanup_kind { POCKET_EXTRA, POCKET_PREVIOUS, POCKET_BACKUP };

/* Setup allocates backup1 through backup999 under maps. */
static inline int pocket_backup_name(const char *name) {
    size_t n = strlen(name);
    size_t i;
    if (n < 7 || n > 9)
        return 0;
    /* FAT can return a short directory name in upper case. */
    for (i = 0; i < 6; i++)
        if (name[i] != "backup"[i] && name[i] != "BACKUP"[i])
            return 0;
    return name[6] != '0'
           && strspn(name + 6, "0123456789") == n - 6;
}

static inline int pocket_cleanup_allowed(enum pocket_cleanup_kind kind, const char *name,
                                         int in_use, int has_previous, int replacement_ready) {
    if (kind == POCKET_BACKUP)
        return pocket_backup_name(name) && replacement_ready;
    if (kind == POCKET_PREVIOUS)
        return (!*name || pocket_region_name(name)) && has_previous && replacement_ready;
    return kind == POCKET_EXTRA && pocket_region_name(name) && !in_use && !has_previous && replacement_ready;
}
#endif
