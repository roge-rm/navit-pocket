#ifndef NAVIT_TILE_INDEX_H
#define NAVIT_TILE_INDEX_H

#include "coord.h"
#include <stdlib.h>

/* A small box for every item of an unpacked map tile, so that drawing can pass over the items outside the view without
 * reading them. Boxes are rounded outwards to a 256 by 256 grid over the tile, so some items just outside are kept.
 * Words are native integers. */

#define TILE_INDEX_BYTES (256 * 1024) /* all indexes together */

struct tile_index {
    struct tile_index *next;
    const void *map;
    int tile, words, used; /* used counts the map rects reading it */
    int count, x, y, shift;
    unsigned char (*box)[4];      /* left, bottom, right, top */
    unsigned short *size;         /* words in the item after its first */
};

struct tile_index_list {
    struct tile_index *first; /* newest first */
    int bytes;
};

static inline int tile_index_bytes(int count) {
    return sizeof(struct tile_index) + count * (4 + sizeof(unsigned short));
}

/* NULL when the tile isn't laid out as expected or there is no memory. */
static struct tile_index *tile_index_new(const int *start, const int *end) {
    int count = 0, i, left = 0, right = 0, bottom = 0, top = 0, any = 0, shift = 0;
    const int *p, *c, *stop;
    struct tile_index *index;
    for (p = start; p < end; p += p[0] + 1, count++) {
        if (end - p < 3 || p[0] < 2 || p[0] > 65535 || p[0] >= end - p || p[2] < 0 || p[2] > p[0] - 2)
            return NULL;
        for (c = p + 3, stop = c + (p[2] & ~1); c < stop; c += 2) {
            if (!any) {
                left = right = c[0];
                bottom = top = c[1];
                any = 1;
            }
            if (c[0] < left)
                left = c[0];
            else if (c[0] > right)
                right = c[0];
            if (c[1] < bottom)
                bottom = c[1];
            else if (c[1] > top)
                top = c[1];
        }
    }
    if (!count || tile_index_bytes(count) > TILE_INDEX_BYTES / 2 || !(index = malloc(tile_index_bytes(count))))
        return NULL;
    while (((unsigned)right - (unsigned)left) >> shift > 255 || ((unsigned)top - (unsigned)bottom) >> shift > 255)
        shift++;
    index->next = NULL;
    index->used = 0;
    index->words = end - start;
    index->count = count;
    index->x = left;
    index->y = bottom;
    index->shift = shift;
    index->box = (unsigned char(*)[4])(index + 1);
    index->size = (unsigned short *)(void *)(index->box + count);
    for (p = start, i = 0; i < count; p += p[0] + 1, i++) {
        unsigned char *box = index->box[i];
        index->size[i] = p[0];
        /* An item without coordinates gets the whole tile. It can't be drawn. */
        box[0] = box[1] = 0;
        box[2] = box[3] = 255;
        c = p + 3;
        stop = c + (p[2] & ~1);
        if (c < stop) {
            left = right = c[0];
            bottom = top = c[1];
            for (c += 2; c < stop; c += 2) {
                if (c[0] < left)
                    left = c[0];
                else if (c[0] > right)
                    right = c[0];
                if (c[1] < bottom)
                    bottom = c[1];
                else if (c[1] > top)
                    top = c[1];
            }
            box[0] = ((unsigned)left - (unsigned)index->x) >> shift;
            box[1] = ((unsigned)bottom - (unsigned)index->y) >> shift;
            box[2] = ((unsigned)right - (unsigned)index->x) >> shift;
            box[3] = ((unsigned)top - (unsigned)index->y) >> shift;
        }
    }
    return index;
}

static inline int tile_index_cell(int at, int origin, int shift) {
    unsigned cell;
    if (at < origin)
        return -1;
    cell = ((unsigned)at - (unsigned)origin) >> shift;
    return cell > 255 ? 256 : (int)cell;
}

/* The first item from `at` on that may touch the rectangle, or the count. Adds the words passed over to `skipped`. */
static int tile_index_next(const struct tile_index *index, int at, const struct coord_rect *r, int *skipped) {
    int left = tile_index_cell(r->lu.x, index->x, index->shift), right = tile_index_cell(r->rl.x, index->x, index->shift);
    int top = tile_index_cell(r->lu.y, index->y, index->shift), bottom = tile_index_cell(r->rl.y, index->y, index->shift);
    int words = 0, count = index->count;
    for (; at < count; at++) {
        const unsigned char *box = index->box[at];
        if (box[2] >= left && box[0] <= right && box[3] >= bottom && box[1] <= top)
            break;
        words += index->size[at] + 1;
    }
    *skipped += words;
    return at;
}

/* Frees the oldest unused indexes until this many bytes are in use. */
static void tile_index_trim(struct tile_index_list *list, int bytes) {
    while (list->bytes > bytes) {
        struct tile_index **at, **oldest = NULL, *gone;
        for (at = &list->first; *at; at = &(*at)->next)
            if (!(*at)->used)
                oldest = at;
        if (!oldest)
            return;
        gone = *oldest;
        *oldest = gone->next;
        list->bytes -= tile_index_bytes(gone->count);
        free(gone);
    }
}

/* Finds or makes the index of a tile and counts the caller as a reader. */
static struct tile_index *tile_index_get(struct tile_index_list *list, const void *map, int tile, const int *start,
                                         const int *end) {
    struct tile_index **at, *index;
    for (at = &list->first; (index = *at); at = &index->next)
        if (index->map == map && index->tile == tile && index->words == end - start) {
            *at = index->next;
            break;
        }
    if (!index) {
        if (!(index = tile_index_new(start, end)))
            return NULL;
        index->map = map;
        index->tile = tile;
        list->bytes += tile_index_bytes(index->count);
    }
    index->next = list->first;
    list->first = index;
    index->used++;
    tile_index_trim(list, TILE_INDEX_BYTES);
    return index;
}

/* Forgets a map's indexes. Ones still being read go later. */
static void tile_index_forget(struct tile_index_list *list, const void *map) {
    struct tile_index *index;
    int bytes = 0;
    for (index = list->first; index; index = index->next)
        if (index->map == map)
            index->map = NULL;
    for (index = list->first; index; index = index->next)
        if (index->map || index->used)
            bytes += tile_index_bytes(index->count);
    tile_index_trim(list, bytes);
}

#endif
