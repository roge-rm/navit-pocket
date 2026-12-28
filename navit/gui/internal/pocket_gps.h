#include "pocket_reception.h"

struct pocket_diagnostics {
    struct gui_priv *gui;
    struct widget *page, *rows;
    struct event_timeout *timer;
    struct callback *tick;
    int compact;
    char last[384];
};

static void pocket_gps_free(void *data) {
    struct pocket_diagnostics *d = data;
    if (d->timer)
        event_remove_timeout(d->timer);
    callback_destroy(d->tick);
    g_free(d);
}

static void pocket_gps_update(struct pocket_diagnostics *d) {
    struct gui_priv *gui = d->gui;
    GList *top = g_list_last(gui->root.children);
    struct attr a;
    if (!top || top->data != d->page)
        return;
    struct vehicle *v = navit_get_attr(gui->nav, attr_vehicle, &a, NULL) ? a.u.vehicle : NULL;
    struct pocket_reception gps = pocket_reception_read(v);
    int port = v && vehicle_get_attr(v, attr_source, &a, NULL) ? vehicle_gps_port(a.u.str) : -1;
    char lines[7][52] = {{0}}, text[384] = {0};
    int i, visible = 0;
    const char *link = NULL;
    if (gps.track == POCKET_PLAYING)
        g_strlcpy(lines[0], _("Replay"), sizeof(lines[0]));
    else if (port < 0)
        g_strlcpy(lines[0], _("No serial GPS"), sizeof(lines[0]));
    else {
        if (vehicle_get_attr(v, attr_position_serial_link, &a, NULL)) {
            switch (a.u.num) {
            case POCKET_OPENING: link = _("Opening port"); break;
            case POCKET_RETRYING: link = _("Retrying port"); break;
            case POCKET_WAITING: link = _("No data"); break;
            case POCKET_RECEIVING: link = _("Receiving data"); break;
            }
        }
        g_snprintf(lines[0], sizeof(lines[0]), "COM%d   %s", port, link ? link : _("Unavailable"));
        g_strlcpy(lines[1], gps.fix ? _("GPS fix") : _("No fix"), sizeof(lines[1]));
        if (gps.hdop)
            g_snprintf(lines[1] + strlen(lines[1]), sizeof(lines[1]) - strlen(lines[1]), "   HDOP %.1f", gps.hdop);
        if (vehicle_get_attr(v, attr_position_qual, &a, NULL) && a.u.num > 0)
            visible = a.u.num;
        if (gps.used)
            g_snprintf(lines[2], sizeof(lines[2]), "%s   %d", _("Satellites used"), gps.used);
        if (visible)
            g_snprintf(lines[3], sizeof(lines[3]), "%s   %d", _("Satellites in view"), visible);
    }
    if (!d->compact && (gps.fix || gps.track == POCKET_PLAYING)) {
        if (vehicle_get_attr(v, attr_position_coord_geo, &a, NULL))
            g_snprintf(lines[4], sizeof(lines[4]), "%.5f  %.5f", a.u.coord_geo->lat, a.u.coord_geo->lng);
        if (vehicle_get_attr(v, attr_position_speed, &a, NULL))
            g_snprintf(lines[5], sizeof(lines[5]), "%.1f km/h", *a.u.numd);
        if (gps.fix && vehicle_get_attr(v, attr_position_time_iso8601, &a, NULL) && a.u.str
            && strlen(a.u.str) >= 19 && a.u.str[10] == 'T')
            g_snprintf(lines[6], sizeof(lines[6]), "%.8s UTC", a.u.str + 11);
    }
    for (i = 0; i < (d->compact ? 3 : 7); i++) {
        g_strlcat(text, lines[i], sizeof(text));
        g_strlcat(text, "\n", sizeof(text));
    }
    if (!strcmp(d->last, text))
        return;
    g_strlcpy(d->last, text, sizeof(d->last));
    gui_internal_widget_children_destroy(gui, d->rows);
    for (i = 0; i < (d->compact ? 3 : 7); i++)
        if (*lines[i])
            gui_internal_widget_append(d->rows, gui_internal_label_new(gui, lines[i]));
    if (d->timer) {
        graphics_draw_mode(gui->gra, draw_mode_begin);
        gui_internal_widget_pack(gui, d->page);
        gui_internal_widget_render(gui, d->page);
        graphics_draw_mode(gui->gra, draw_mode_end);
    }
}

static void pocket_gps_rows(struct gui_priv *gui, struct widget *menu, int compact) {
    int flags = compact ? 0 : flags_expand | flags_fill;
    struct pocket_diagnostics *d = g_new0(struct pocket_diagnostics, 1);
    d->compact = compact;
    d->gui = gui;
    d->page = g_list_last(gui->root.children)->data;
    d->rows = gui_internal_box_new(gui, gravity_center | orientation_vertical | flags);
    d->rows->spy = compact ? 2 : 3;
    if (compact) {
        d->rows->on_resize = NULL;
        d->rows->w = 228;
        d->rows->h = 64;
    }
    d->rows->data = d;
    d->rows->data_free = pocket_gps_free;
    gui_internal_widget_append(menu, d->rows);
    d->tick = callback_new_1(callback_cast(pocket_gps_update), d);
    pocket_gps_update(d);
    d->timer = event_add_timeout(1000, 1, d->tick);
}

static void pocket_gps_reconnect(struct gui_priv *gui, struct widget *button, void *data) {
    struct attr a, request = {.type = attr_serial_reconnect, .u.num = 1};
    if (navit_get_attr(gui->nav, attr_vehicle, &a, NULL))
        vehicle_set_attr(a.u.vehicle, &request);
}

static void pocket_gps_diagnostics(struct gui_priv *gui) {
    struct widget *menu = gui_internal_menu(gui, _("GPS status"));
    struct attr a, link;
    struct widget *box = gui_internal_box_new(gui, gravity_center | orientation_vertical | flags_expand | flags_fill);
    gui_internal_widget_append(menu, box);
    pocket_gps_rows(gui, box, 0);
    if (navit_get_attr(gui->nav, attr_vehicle, &a, NULL)
        && vehicle_get_attr(a.u.vehicle, attr_position_serial_link, &link, NULL)) {
        struct widget *button = gui_internal_button_new_with_callback(
            gui, _("Reconnect"), NULL, gravity_center | orientation_horizontal, pocket_gps_reconnect, NULL);
        button->background = gui->background2;
        button->on_resize = NULL;
        button->w = 180;
        button->h = 44;
        gui_internal_widget_append(box, button);
    }
    gui_internal_menu_render(gui);
}
