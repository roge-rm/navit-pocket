/* The compass uses GPS course over ground. Without movement, north stays up. */
/* Some CE SDKs omit these prototypes after including Windows headers. */
extern double sin(double);
extern double cos(double);
extern double atan2(double, double);
extern double sqrt(double);

#include "pocket_reception.h"

struct pocket_compass {
    struct callback *ready, *button, *command, *tick;
    struct event_timeout *timer;
    struct graphics_gc *accent;
    struct pcoord target;
    int waypoint, previous, badge, state, fix, had_fix, link, visible, signal;
};

static int pocket_fix(struct vehicle *v) {
    struct attr valid;
    return v && (!vehicle_get_attr(v, attr_position_valid, &valid, NULL)
                 || valid.u.num != attr_position_valid_invalid);
}

static int pocket_course(struct vehicle *v) {
    struct attr speed, direction;
    if (!pocket_fix(v) || !vehicle_get_attr(v, attr_position_speed, &speed, NULL) || *speed.u.numd < 1.5
        || !vehicle_get_attr(v, attr_position_direction, &direction, NULL))
        return -1;
    return ((int)(*direction.u.numd + 0.5) + 360) % 360;
}

static void pocket_label(struct osd_item *i, struct graphics_gc *gc, int x, int y, const char *text) {
    struct point box[4], p;
    graphics_get_text_bbox(i->gr, i->font, (char *)text, 0x10000, 0, box, 0);
    p.x = x - (box[2].x - box[0].x) / 2;
    p.y = y + (box[0].y - box[2].y) / 2;
    graphics_draw_text(i->gr, gc, NULL, i->font, (char *)text, &p, 0x10000, 0);
}

static const char *pocket_badge(int state) {
    switch (state) {
    case POCKET_RECORDING: return "REC";
    case POCKET_PLAYING: return _("Replay");
    case POCKET_TRACK_ERROR: return "GPX !";
    default: return NULL;
    }
}

static const char *pocket_acquiring(struct pocket_reception gps, int had_fix, char *counts) {
    if (had_fix || gps.link == POCKET_RETRYING || gps.link < 0)
        return "GPS !";
    if (!gps.visible)
        return "GPS...";
    g_snprintf(counts, 16, "GPS %d/%d", gps.signal, gps.visible);
    return counts;
}

static void pocket_compass_draw(struct osd_priv_common *opc, struct navit *nav, struct vehicle *v) {
    struct osd_item *i = &opc->osd_item;
    struct pocket_compass *c = (void *)opc->data;
    struct attr a, pos;
    struct pcoord *target = NULL;
    struct point centre = {i->w / 2, (i->h - 44) / 2};
    struct point bar = {0, i->h - 44};
    int course, bearing = -1, r = MIN(i->w / 2 - 24, (i->h - 44) / 2 - 46);
    int mode = navit_get_attr(nav, attr_osd_configuration, &a, NULL) ? a.u.num : 1;
    char *title = NULL;
    const char *badge;
    if ((c->badge && mode == 8) || (!c->badge && mode != 8) || !i->gr)
        return;
    if (!v && navit_get_attr(nav, attr_vehicle, &a, NULL))
        v = a.u.vehicle;
    struct pocket_reception gps = pocket_reception_read(v);
    badge = pocket_badge(gps.track);
    if (c->badge) {
        char counts[16];
        int lost = v && c->had_fix && !gps.fix && gps.track != POCKET_PLAYING;
        c->had_fix |= gps.fix;
        if (navit_get_attr(nav, attr_navigation, &a, NULL))
            navigation_set_fix_lost(a.u.navigation, lost);
        vehicle_set_fix_lost(v, lost);
        c->link = gps.link;
        c->visible = gps.visible;
        c->signal = gps.signal;
        c->state = gps.track;
        c->fix = gps.fix;
        if (!v)
            badge = _("GPS paused");
        else if (lost)
            badge = NULL;
        else if (gps.track == POCKET_RECORDING && !gps.fix)
            badge = "REC !";
        if (!lost && !badge && !gps.fix)
            badge = pocket_acquiring(gps, c->had_fix, counts);
        if (!badge) {
            int visible = !graphics_is_disabled(i->gr);
            graphics_overlay_disable(i->gr, 1);
            if (visible) {
                /* Windows Mobile needs a repaint to clear the last warning at rest. */
                graphics_draw_mode(i->gr, draw_mode_begin);
                graphics_draw_mode(i->gr, draw_mode_end);
            }
            return;
        }
        graphics_overlay_disable(i->gr, 0);
        osd_fill_with_bgcolor(i);
        pocket_label(i, c->accent, i->w / 2, i->h / 2, badge);
        graphics_draw_mode(i->gr, draw_mode_end);
        return;
    }

    if (c->waypoint)
        target = &c->target;
    else if (navit_get_attr(nav, attr_destination, &a, NULL))
        target = a.u.pcoord;
    course = pocket_course(v);
    if (!pocket_fix(v) || !vehicle_get_attr(v, attr_position_coord_geo, &pos, NULL))
        title = g_strdup(_("Waiting for GPS"));
    else if (target) {
        struct coord end = {target->x, target->y};
        struct coord_geo dest;
        double lat, lat2, delta, x, y, dot, metres;
        int imperial = navit_get_attr(nav, attr_imperial, &a, NULL) && a.u.num;
        char *distance;
        transform_to_geo(target->pro, &end, &dest);
        lat = pos.u.coord_geo->lat * G_PI / 180;
        lat2 = dest.lat * G_PI / 180;
        delta = (dest.lng - pos.u.coord_geo->lng) * G_PI / 180;
        x = sin(delta) * cos(lat2);
        y = cos(lat) * sin(lat2) - sin(lat) * cos(lat2) * cos(delta);
        dot = sin(lat) * sin(lat2) + cos(lat) * cos(lat2) * cos(delta);
        metres = 6371000 * atan2(sqrt(x*x + y*y), dot);
        distance = format_distance(metres, " ", imperial);
        if (metres >= 1) {
            bearing = (int)(atan2(x, y) * 180 / G_PI + 360.5) % 360;
            title = g_strdup_printf("%s   %03d°", distance, bearing);
            g_free(distance);
        } else
            title = distance;
    } else
        title = g_strdup(_("GPS course"));

    osd_fill_with_bgcolor(i);
    pocket_label(i, c->accent, centre.x, 14, title);
    g_free(title);
    if (r > 10) {
        int j, rotation = course < 0 ? 0 : course;
        const char *cardinal[] = {"N", "E", "S", _("W")};
        graphics_draw_circle(i->gr, i->graphic_fg, &centre, 2*r);
        for (j = 0; j < 4; j++) {
            struct point point = {0, 12-r};
            transform_rotate(&centre, j*90 - rotation, &point, 1);
            pocket_label(i, i->graphic_fg_text, point.x, point.y, cardinal[j]);
        }
        if (bearing >= 0)
            draw_handle(i->gr, c->accent, &centre, r - 30, bearing - rotation);
        else if (course >= 0)
            draw_compass(i->gr, c->accent, i->graphic_fg, &centre, r - 30, -rotation);
    }
    title = course < 0 ? g_strdup(_("North up")) : g_strdup_printf("%s   %03d°", _("Course"), course);
    pocket_label(i, i->graphic_fg_text, centre.x, i->h - 61, title);
    g_free(title);
    if (badge)
        pocket_label(i, c->accent, centre.x, 34, badge);
    graphics_draw_rectangle(i->gr, c->accent, &bar, i->w, 44);
    pocket_label(i, i->graphic_bg, c->waypoint ? i->w / 4 : centre.x, i->h - 22, _("Map"));
    if (c->waypoint)
        pocket_label(i, i->graphic_bg, i->w * 3 / 4, i->h - 22, _("Clear"));
    graphics_draw_mode(i->gr, draw_mode_end);
}

static int pocket_waypoint_state(struct osd_priv_common *opc, char *function, struct attr **in, struct attr ***out) {
    struct pocket_compass *c = (void *)opc->data;
    struct attr active = {.type = attr_active, .u.num = c->waypoint};
    if (in && in[0] && ATTR_IS_INT(in[0]->type) && !in[0]->u.num)
        c->waypoint = 0;
    if (out)
        *out = attr_generic_add_attr(*out, &active);
    return 0;
}

static int pocket_open_compass(struct osd_priv_common *opc, char *function, struct attr **in, struct attr ***out) {
    struct navit *nav = opc->osd_item.navit;
    struct pocket_compass *c = (void *)opc->data;
    struct attr mode;
    if (in && in[0]) {
        if (!in[1] || !in[2] || !ATTR_IS_INT(in[0]->type) || !ATTR_IS_INT(in[1]->type) || !ATTR_IS_INT(in[2]->type))
            return 0;
        c->target.pro = in[0]->u.num;
        c->target.x = in[1]->u.num;
        c->target.y = in[2]->u.num;
        c->waypoint = 1;
    }
    navit_get_attr(nav, attr_osd_configuration, &mode, NULL);
    if (mode.u.num != 8)
        c->previous = mode.u.num;
    mode.u.num = 8;
    navit_set_attr(nav, &mode);
    pocket_compass_draw(opc, nav, NULL);
    return 0;
}

static void pocket_touch(struct osd_priv_common *opc, struct navit *nav, int pressed, int button, struct point *p) {
    struct pocket_compass *c = (void *)opc->data;
    struct osd_item *i = &opc->osd_item;
    struct attr mode = {.type = attr_osd_configuration, .u.num = c->previous};
    if (button != 1 || !i->configured || navit_ignore_button(nav))
        return;
    if (pressed) {
        if (p->y >= i->h - 44) {
            int x = c->waypoint && p->x >= i->w / 2 ? i->w / 2 : 0;
            wince_control_pressed(graphics_get_data(navit_get_graphics(nav), "wince_hwnd"), x, i->h - 44,
                                  c->waypoint && !x ? i->w / 2 : i->w - x, 44);
        }
        i->pressed = 1;
        return;
    }
    if (!i->pressed)
        return;
    i->pressed = 0;
    if (p->y < i->h - 44)
        return;
    if (c->waypoint && p->x >= i->w / 2)
        c->waypoint = 0;
    navit_set_attr(nav, &mode);
    navit_draw_displaylist(nav);
}

static void pocket_tick(struct osd_priv_common *opc) {
    struct navit *nav = opc->osd_item.navit;
    struct pocket_compass *c = (void *)opc->data;
    struct attr a;
    if (c->badge) {
        struct vehicle *v = navit_get_attr(nav, attr_vehicle, &a, NULL) ? a.u.vehicle : NULL;
        struct pocket_reception gps = pocket_reception_read(v);
        int hidden = (gps.fix && !pocket_badge(gps.track))
                     || (v && c->had_fix && !gps.fix && gps.track != POCKET_PLAYING);
        if (gps.track == c->state && gps.fix == c->fix && graphics_is_disabled(opc->osd_item.gr) == hidden
            && (hidden || (gps.link == c->link && gps.visible == c->visible && gps.signal == c->signal)))
            return;
    }
    pocket_compass_draw(opc, nav, NULL);
}

static void pocket_init(struct osd_priv_common *opc, struct navit *nav) {
    struct pocket_compass *c = (void *)opc->data;
    struct color mint = {0x8888, 0xebeb, 0xdede, 0xffff};
    osd_set_std_graphic(nav, &opc->osd_item, (struct osd_priv *)opc);
    c->accent = graphics_gc_new(opc->osd_item.gr);
    graphics_gc_set_foreground(c->accent, &mint);
    graphics_gc_set_linewidth(c->accent, 4);
    if (!c->badge) {
        c->button = callback_new_attr_1(callback_cast(pocket_touch), attr_button, opc);
        navit_add_callback(nav, c->button);
    }
    /* Invalid GPS epochs don't trigger Navit's position callback. */
    c->tick = callback_new_1(callback_cast(pocket_tick), opc);
    c->timer = event_add_timeout(1000, 1, c->tick);
}

static void pocket_destroy(struct osd_priv *priv) {
    struct osd_priv_common *opc = (void *)priv;
    struct pocket_compass *c = (void *)opc->data;
    struct navit *nav = opc->osd_item.navit;
    osd_remove_timeout(&c->timer, &c->tick);
    osd_remove_callback(nav, &c->ready);
    osd_remove_callback(nav, &c->button);
    osd_remove_callback(nav, &c->command);
    if (c->accent)
        graphics_gc_destroy(c->accent);
    osd_destroy_std_graphic(&opc->osd_item, nav);
    g_free(c);
    g_free(opc);
}

static struct osd_priv *pocket_new(struct navit *nav, struct osd_methods *meth, struct attr **attrs) {
    static struct command_table commands[] = {{"pocket_compass", command_cast(pocket_open_compass)},
                                              {"pocket_waypoint", command_cast(pocket_waypoint_state)}};
    struct osd_priv_common *opc = g_new0(struct osd_priv_common, 1);
    struct pocket_compass *c = g_new0(struct pocket_compass, 1);
    struct attr command;
    opc->data = (void *)c;
    opc->osd_item.navit = nav;
    opc->osd_item.meth.draw = osd_draw_cast(pocket_compass_draw);
    meth->destroy = pocket_destroy;
    osd_set_std_attr(attrs, &opc->osd_item, ITEM_HAS_TEXT);
    c->badge = opc->osd_item.osd_configuration == 0;
    c->state = -1;
    if (!c->badge) {
        command_add_table_attr(commands, 2, opc, &command);
        c->command = command.u.callback;
        navit_add_callback(nav, c->command);
    }
    c->ready = callback_new_attr_1(callback_cast(pocket_init), attr_graphics_ready, opc);
    navit_add_callback(nav, c->ready);
    return (struct osd_priv *)opc;
}
