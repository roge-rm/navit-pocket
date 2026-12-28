#ifndef NAVIT_POCKET_DISPLAY_H
#define NAVIT_POCKET_DISPLAY_H

#include <string.h>

/* The GPS reports speed in km/h. Hold each scale near a threshold so small
 * speed changes don't keep redrawing the map at alternating zoom levels. */
static inline int pocket_zoom_scale(const char *profile, int speed, long scale) {
    if (!strcmp(profile, "pedestrian"))
        return 16;
    if (!strcmp(profile, "bike"))
        return speed >= (scale == 64 ? 12 : 18) ? 64 : 32;
    if (speed >= (scale == 256 ? 75 : 85))
        return 256;
    if (speed >= (scale >= 128 ? 25 : 35))
        return 128;
    return 64;
}

/* Check the previous GPS fix too, so a single speed spike can't change the map. */
static inline long pocket_zoom_target(const char *profile, int speed, int previous, long scale) {
    int target = pocket_zoom_scale(profile, speed, scale);
    if (target != scale && previous >= 0 && pocket_zoom_scale(profile, previous, scale) != target)
        return scale;
    return target;
}

/* Reserve the turn strip, attribution, compass and footer for a 57 px marker. */
static inline void pocket_cursor_bounds(int width, int height, int *x, int *y) {
    if (width < 240 || height < 240)
        return;
    if (*y < 108)
        *y = 108;
    if (*y > height - 77)
        *y = height - 77;
    if (*y < 130 && *x < 95)
        *x = 95;
    if (*x > width - 77)
        *x = width - 77;
}

static inline int pocket_tile_columns(int width, int height) {
    return width >= 300 && width > height ? 3 : 2;
}

static inline int pocket_compact_tiles(int width, int height) {
    return height <= 260 && pocket_tile_columns(width, height) == 2;
}

#endif
