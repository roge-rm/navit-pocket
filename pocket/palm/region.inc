/* Limits of the area being loaded in native byte order, and how far it has come. */
typedef struct {
    int cx, cy, radius, points, px[8], py[8], west, east, south, north, slack;
    Word task, access, used, count, tight;
#ifdef NP_NATIVE_WORDS
    Word coarse;
#endif
} Load;

#ifdef NP_NATIVE_WORDS
#define REACH(n) ((n)>>l->coarse)
#else
#define REACH(n) (n)
#endif

static void startLoad(Request *r, Load *l) {
    int i;
    l->cx = swap(r->originX);
    l->cy = swap(r->originY);
    l->radius = swap(r->radius);
    l->task = swap(r->task);
    l->access = 256U << swap(r->mode);
    l->used = swap(r->lines);
    l->count = swap(r->count);
    l->slack = 0;
#ifdef NP_NATIVE_WORDS
    l->coarse = r->coarse;
#endif
    l->tight = swap(r->regional) == REGIONAL_TIGHT;
    l->points = r->regional ? swap(r->pointCount) : 0;
    l->west = l->south = 20015087;
    l->east = l->north = -20015087;
    for (i=0; i<l->points; i++) {
        int px = l->px[i] = swap(r->points[i].x), py = l->py[i] = swap(r->points[i].y);
        if (px < l->west) l->west = px;
        if (px > l->east) l->east = px;
        if (py < l->south) l->south = py;
        if (py > l->north) l->north = py;
    }
}

/* Keep local streets near the stops and larger roads between them. */
static int boxDetail(const Load *l, int left, int bottom, int right, int top) {
    int i, detail = -1;
#ifdef NP_NATIVE_WORDS
    /* In a dense city keep connecting streets between the stops, including roundabouts. */
    if (l->tight && l->coarse) {
        if (left > l->east+3200 || right < l->west-3200 ||
            bottom > l->north+3200 || top < l->south-3200) return -1;
        for (i=0; i<l->points; i++)
            if (left <= l->px[i]+1500 && right >= l->px[i]-1500 &&
                bottom <= l->py[i]+1500 && top >= l->py[i]-1500) return 18;
        return 9;
    }
#endif
    /* On a crowded trip keep the streets near each stop and cut back the outer margin. */
    if (l->tight && (left > l->east+8000 || right < l->west-8000 ||
                     bottom > l->north+8000 || top < l->south-8000)) return -1;
    for (i=0; i<l->points; i++) {
        int px = l->px[i], py = l->py[i];
        int dx = left > px ? left-px : px-right;
        int dy = bottom > py ? bottom-py : py-top;
        int d = dx > dy ? dx : dy;
        if (!i) d -= l->slack;
        if (d <= REACH(1500)) return 18;
        if (d <= REACH(6000)) detail = 9;
        else if (d <= REACH(12000) && detail < 8) detail = 8;
    }
    if (detail >= 0) return detail;
    i = 24000+l->slack;
    return left <= l->east+i && right >= l->west-i &&
           bottom <= l->north+i && top >= l->south-i ? 6 : -1;
}

/* The detail a road type needs before it is kept. */
static int roadLevel(Word type) {
    switch (type) {
    case type_highway_land: case type_highway_city: case type_street_n_lanes: case type_ramp: return 0;
    case type_street_4_city: case type_street_4_land: return 8;
    case type_street_3_city: case type_street_3_land: case type_street_2_city:
    case type_street_2_land: case type_roundabout: return 9;
    default: return 18;
    }
}

/* Drawing order of the lines the map shows, or -1. */
static int roadLayer(Word type) {
    if (type == type_aeroway_runway) return 2;
    if (type == type_aeroway_taxiway) return 0;
    if ((type >= type_street_0 && type <= type_roundabout) || type == type_street_service)
        return (type >= type_street_3_city && type <= type_highway_city) ||
               (type >= type_street_3_land && type <= type_ramp) ? 3 : 1;
    if (type == type_street_nopass || type == type_street_pedestrian ||
        type == type_living_street || type == type_street_parking_lane ||
        (type >= type_bridleway && type <= type_track_grass) || type == type_path) return 0;
    return -1;
}
