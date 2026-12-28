#include <string.h>

/* The GPS reports speed in km/h. Hold each scale near a threshold so small
 * speed changes don't keep redrawing the map at alternating zoom levels. */
static int pocket_zoom_scale(const char *profile, int speed, long scale) {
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
