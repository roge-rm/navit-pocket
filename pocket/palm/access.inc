/* The map stores flags after the coordinates. Keep access with each cached line. */
static Word roadAccess(Word type, Word flags, int explicitFlags) {
    Word bits = 0;
    if (type == type_aeroway_runway || type == type_aeroway_taxiway) return 0;
    if (explicitFlags) {
        if ((flags & ((1UL<<26)|(1UL<<18))) == (1UL<<26)) bits |= 256;
        if (flags & (1UL<<30)) bits |= 512;
        if (flags & (1UL<<31)) bits |= 1024;
        if (flags & 1) bits |= 2048;
        if (flags & 2) bits |= 4096;
        if (flags & 32) bits |= 8192;
    } else if (type == type_highway_city || type == type_highway_land ||
               type == type_street_n_lanes || type == type_ramp) bits = 256;
    else if (type == type_street_nopass || type == type_street_pedestrian ||
             type == type_bridleway || type == type_footway || type == type_steps ||
             type == type_cycleway || type == type_path) bits = 512|1024;
    else bits = 256|512|1024;
    if (type == type_steps) bits &= ~512UL;
    if (type == type_cycleway || type == type_path || type == type_footway) bits |= 16384;
    if (type == type_street_service || type == type_street_parking_lane) bits |= 32768;
    return bits;
}
