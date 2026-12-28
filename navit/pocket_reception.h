/* A replay supplies its own coordinates and no receiver measurements. */
struct pocket_reception {
    int track, fix, used;
    double hdop;
};

static struct pocket_reception pocket_reception_read(struct vehicle *v) {
    struct pocket_reception gps = {0};
    struct attr a;
    if (!v)
        return gps;
    gps.track = vehicle_track_state(v);
    if (gps.track == POCKET_PLAYING || !vehicle_get_attr(v, attr_position_valid, &a, NULL)
        || a.u.num != attr_position_valid_valid)
        return gps;
    gps.fix = 1;
    if (vehicle_get_attr(v, attr_position_sats_used, &a, NULL) && a.u.num > 0 && a.u.num < 100)
        gps.used = a.u.num;
    if (vehicle_get_attr(v, attr_position_hdop, &a, NULL) && *a.u.numd > 0 && *a.u.numd < 100)
        gps.hdop = *a.u.numd;
    return gps;
}
