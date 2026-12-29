/* The CE serial reader stays open during playback. Only the active track supplies
 * position attributes, so switching back does not restart a blocked COM read. */
#include "pocket_gpx.h"

enum pocket_track_state vehicle_track_state(struct vehicle *v) {
    return v ? v->track.state : POCKET_IDLE;
}

static void pocket_track_close(struct vehicle *v, int error) {
    struct pocket_track *t = &v->track;
    if (t->timer)
        event_remove_timeout(t->timer);
    if (t->file && fclose(t->file))
        error = 1;
    g_free(t->time);
    memset(t, 0, sizeof(*t));
    t->state = error ? POCKET_TRACK_ERROR : POCKET_IDLE;
}

int vehicle_track_stop(struct vehicle *v) {
    int playing = v->track.state == POCKET_PLAYING;
    pocket_track_close(v, 0);
    if (playing)
        callback_list_call_attr_0(v->cbl, attr_position_coord_geo);
    return v->track.state == POCKET_IDLE;
}

static void pocket_track_fix(struct vehicle *v) {
    struct pocket_track *t = &v->track;
    struct attr valid, pos, stamp;
    char *utc;
    if (t->state != POCKET_RECORDING)
        return;
    if (!vehicle_get_attr(v, attr_position_valid, &valid, NULL) || valid.u.num == attr_position_valid_invalid
        || !vehicle_get_attr(v, attr_position_coord_geo, &pos, NULL)) {
        t->segment = t->time != NULL;
        return;
    }
    utc = vehicle_get_attr(v, attr_position_time_iso8601, &stamp, NULL) && stamp.u.str
        && strlen(stamp.u.str) >= 20 && strspn(stamp.u.str, "0123456789-T:Z.") == strlen(stamp.u.str)
        ? g_strdup(stamp.u.str) : current_to_iso8601();
    if (t->time && !strcmp(t->time, utc)) {
        g_free(utc);
        return;
    }
    g_free(t->time);
    t->time = utc;
    if (!pocket_gpx_write(t->file, pos.u.coord_geo->lat, pos.u.coord_geo->lng, utc, t->segment))
        pocket_track_close(v, 1);
    t->segment = 0;
}

/* Each point advances one simulated second. Start new segments at rest. */
static int pocket_track_advance(struct pocket_track *t) {
    int segment;
    double lat, lon;
    int result = pocket_gpx_next(t->file, &lat, &lon, &segment);
    struct coord_geo next;
    if (result != 1)
        return result;
    next.lat = lat;
    next.lng = lon;
    t->speed = 0;
    if (t->time && !segment) {
        struct coord from, to;
        transform_from_geo(projection_mg, &t->pos, &from);
        transform_from_geo(projection_mg, &next, &to);
        t->speed = transform_distance(projection_mg, &from, &to) * 3.6;
        if (t->speed > 0)
            t->direction = transform_get_angle_delta(&from, &to, 0);
    }
    t->pos = next;
    g_free(t->time);
    t->time = current_to_iso8601();
    return 1;
}

static void pocket_track_tick(struct vehicle *v) {
    int result = pocket_track_advance(&v->track);
    if (result != 1)
        pocket_track_close(v, result < 0);
    callback_list_call_attr_0(v->cbl, attr_position_coord_geo);
}

/* Takes ownership of file on success and failure. */
int vehicle_track_start(struct vehicle *v, FILE *file, int play) {
    struct pocket_track *t = &v->track;
    if (t->state == POCKET_PLAYING || t->state == POCKET_RECORDING) {
        fclose(file);
        return 0;
    }
    t->file = file;
    if (!play) {
        if (fputs(POCKET_GPX_START POCKET_GPX_END, file) == EOF || fflush(file))
            goto failed;
        t->state = POCKET_RECORDING;
        return 1;
    }
    if (pocket_track_advance(t) != 1)
        goto failed;
    if (!v->track_tick)
        v->track_tick = callback_new_1(callback_cast(pocket_track_tick), v);
    t->timer = event_add_timeout(1000, 1, v->track_tick);
    if (!t->timer)
        goto failed;
    t->state = POCKET_PLAYING;
    callback_list_call_attr_0(v->cbl, attr_position_coord_geo);
    return 1;
failed:
    pocket_track_close(v, 1);
    return 0;
}

static int pocket_track_attr(struct pocket_track *t, enum attr_type type, struct attr *attr) {
    switch (type) {
    case attr_position_valid: attr->u.num = attr_position_valid_valid; break;
    case attr_position_fix_type: attr->u.num = 2; break;
    case attr_position_coord_geo: attr->u.coord_geo = &t->pos; break;
    case attr_position_direction: attr->u.numd = &t->direction; break;
    case attr_position_speed: attr->u.numd = &t->speed; break;
    case attr_position_time_iso8601: attr->u.str = t->time; break;
    case attr_position_sats:
    case attr_position_qual:
    case attr_position_sats_signal:
    case attr_position_sats_used: attr->u.num = 0; break;
    case attr_position_height:
    case attr_position_hdop:
    case attr_position_sat_item:
    case attr_position_nmea: return 0;
    default: return -1;
    }
    attr->type = type;
    return 1;
}
