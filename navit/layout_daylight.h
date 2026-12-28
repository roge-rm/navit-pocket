/* Sunrise and sunset are UTC hours and can straddle midnight. */
static int layout_is_daylight(int polar, double rise, double set, int utc_seconds) {
    if (polar)
        return polar > 0;
    int elapsed = (utc_seconds - (int)(rise * 3600) + 2 * 86400) % 86400;
    return elapsed < (int)((set - rise) * 3600);
}
