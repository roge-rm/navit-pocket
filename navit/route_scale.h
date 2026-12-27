#ifndef NAVIT_ROUTE_SCALE_H
#define NAVIT_ROUTE_SCALE_H

#include <stdlib.h>
#include "transform.h"

/* Zeroed with the graph. Each slot holds the scale at a 128 m Mercator grid line. */
struct route_scale_cache {
    struct route_scale_entry {
        int index;
        double scale;
    } entries[256];
};

static inline double route_scale_sample(struct route_scale_cache *cache, int index) {
    struct route_scale_entry *entry = &cache->entries[(unsigned)index % 256];
    if (entry->index != index || !entry->scale) {
        entry->index = index;
        entry->scale = transform_scale(index * 128);
    }
    return entry->scale;
}

/* Linear interpolation of cosh(y/R) has relative error below 6e-11 at this spacing. */
static inline double route_scale(struct route_scale_cache *cache, int y) {
    int index = y / 128;
    int offset = y % 128;
    double a = route_scale_sample(cache, index);
    double b = route_scale_sample(cache, index + (offset < 0 ? -1 : 1));
    return a + (b - a) * (abs(offset) / 128.0);
}

#endif
