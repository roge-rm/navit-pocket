/* Keep local streets near the stops and larger roads between them. */
static int roadDetail(Request *r, int x, int y, int u, int v) {
    int i, detail = -1;
    int left = x < u ? x : u, right = x > u ? x : u;
    int bottom = y < v ? y : v, top = y > v ? y : v;
    int west = 20015087, east = -20015087, south = west, north = east;
    for (i=0; i<(int)swap(r->pointCount); i++) {
        int px = swap(r->points[i].x), py = swap(r->points[i].y);
        int dx = left > px ? left-px : px-right;
        int dy = bottom > py ? bottom-py : py-top;
        int d = dx > dy ? dx : dy;
        if (d <= 1500) return 18;
        if (d <= 6000) detail = 9;
        else if (d <= 12000 && detail < 8) detail = 8;
        if (px < west) west = px;
        if (px > east) east = px;
        if (py < south) south = py;
        if (py > north) north = py;
    }
    if (detail >= 0) return detail;
    return left <= east+24000 && right >= west-24000 &&
           bottom <= north+24000 && top >= south-24000 ? 6 : -1;
}

static int regionalRoad(Request *r, Word type, int x, int y, int u, int v) {
    int level = roadDetail(r,x,y,u,v);
    if (level < 0) return 0;
    if (level == 18) return 1;
    if (type == type_highway_land || type == type_highway_city || type == type_street_n_lanes || type == type_ramp) return 1;
    if (level >= 8 && (type == type_street_4_city || type == type_street_4_land)) return 1;
    return level >= 9 && (type == type_street_3_city || type == type_street_3_land ||
                          type == type_street_2_city || type == type_street_2_land || type == type_roundabout);
}
