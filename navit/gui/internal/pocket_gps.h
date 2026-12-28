#include "pocket_reception.h"

struct pocket_diagnostics {
    struct gui_priv *gui;
    struct widget *page, *rows;
    struct event_timeout *timer;
    struct callback *tick;
    char last[200];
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
    char lines[4][50] = {{0}}, text[200];
    int i;
    if (gps.track == POCKET_PLAYING)
        g_strlcpy(lines[0], _("Replay"), sizeof(lines[0]));
    else if (port < 0)
        g_strlcpy(lines[0], _("No serial GPS"), sizeof(lines[0]));
    else {
        g_snprintf(lines[0], sizeof(lines[0]), "COM%d   %s", port, gps.fix ? _("GPS fix") : _("No fix"));
        if (gps.used)
            g_snprintf(lines[1], sizeof(lines[1]), "%s   %d", _("Satellites used"), gps.used);
        if (gps.hdop)
            g_snprintf(lines[2], sizeof(lines[2]), "HDOP   %.1f", gps.hdop);
    }
    if ((gps.fix || gps.track == POCKET_PLAYING) && vehicle_get_attr(v, attr_position_coord_geo, &a, NULL))
        g_snprintf(lines[3], sizeof(lines[3]), "%.5f  %.5f", a.u.coord_geo->lat, a.u.coord_geo->lng);
    g_snprintf(text, sizeof(text), "%s\n%s\n%s\n%s", lines[0], lines[1], lines[2], lines[3]);
    if (!strcmp(d->last, text))
        return;
    g_strlcpy(d->last, text, sizeof(d->last));
    gui_internal_widget_children_destroy(gui, d->rows);
    for (i = 0; i < 4; i++)
        if (*lines[i])
            gui_internal_widget_append(d->rows, gui_internal_label_new(gui, lines[i]));
    if (d->timer) {
        graphics_draw_mode(gui->gra, draw_mode_begin);
        gui_internal_widget_pack(gui, d->page);
        gui_internal_widget_render(gui, d->page);
        graphics_draw_mode(gui->gra, draw_mode_end);
    }
}

static void pocket_gps_diagnostics(struct gui_priv *gui) {
    struct widget *menu = gui_internal_menu(gui, _("GPS status"));
    struct pocket_diagnostics *d = g_new0(struct pocket_diagnostics, 1);
    d->gui = gui;
    d->page = g_list_last(gui->root.children)->data;
    d->rows = gui_internal_box_new(gui, gravity_center | orientation_vertical | flags_expand | flags_fill);
    d->rows->spy = 5;
    d->rows->data = d;
    d->rows->data_free = pocket_gps_free;
    gui_internal_widget_append(menu, d->rows);
    d->tick = callback_new_1(callback_cast(pocket_gps_update), d);
    pocket_gps_update(d);
    d->timer = event_add_timeout(1000, 1, d->tick);
    gui_internal_menu_render(gui);
}
