#include "pocket_reception.h"

/* Planning from a map point pauses tracking but the serial receiver is still running. */
static int pocket_receiver(struct gui_priv *gui, struct attr *a) {
    if (navit_get_attr(gui->nav, attr_vehicle, a, NULL))
        return 1;
    a->type = attr_vehicle;
    a->u.vehicle = gui->paused_receiver;
    return a->u.vehicle != NULL;
}

static int pocket_follow_gps(struct gui_priv *gui, char *function, struct attr **in, struct attr ***out) {
    pocket_start_guidance(gui, NULL, NULL);
    return 0;
}

struct pocket_diagnostics {
    struct gui_priv *gui;
    struct widget *page, *rows;
    struct event_timeout *timer;
    struct callback *tick;
    int compact;
    unsigned char snr[24];
    unsigned short prn[24];
    int signals;
    int count;
    char last[384];
};

static void pocket_gps_free(void *data) {
    struct pocket_diagnostics *d = data;
    if (d->timer)
        event_remove_timeout(d->timer);
    callback_destroy(d->tick);
    g_free(d);
}

static void pocket_gps_signal_menu(struct gui_priv *gui, struct widget *button, void *data);

static struct widget *pocket_gps_bars(struct gui_priv *gui, const unsigned char *snr, int count) {
    struct widget *row = gui_internal_box_new(gui, gravity_bottom_center | orientation_horizontal);
    char label[24];
    int i, peak = 0;
    row->on_resize = NULL;
    row->spx = 2;
    row->w = 220;
    row->h = 22;
    row->background = gui->background2;
    for (i = 0; i < count; i++) {
        struct widget *bar = gui_internal_box_new(gui, gravity_center);
        bar->on_resize = NULL;
        bar->w = MIN(14, 136 / count - row->spx);
        bar->h = snr[i] ? 3 + MIN(snr[i], 55) * 19 / 55 : 2;
        bar->background = gui->text_foreground;
        gui_internal_widget_append(row, bar);
        peak = MAX(peak, snr[i]);
    }
    if (peak)
        g_snprintf(label, sizeof(label), " SNR %d >", peak);
    else
        g_strlcpy(label, " SNR -- >", sizeof(label));
    gui_internal_widget_append(row, gui_internal_label_new(gui, label));
    return row;
}

/* Keep the PRN next to its reading. A blank GSV field has no measured strength. */
static void pocket_gps_signals(struct pocket_diagnostics *d) {
    struct gui_priv *gui = d->gui;
    int ncols = d->count > 16 ? 3 : d->count > 8 ? 2 : 1;
    int nrows = (d->count + ncols - 1) / ncols;
    int width = 222 / ncols - 4;
    int i;
    struct widget *columns = gui_internal_box_new(gui, gravity_top_center | orientation_horizontal);
    struct widget *column = NULL;
    columns->spx = 4;
    gui_internal_widget_append(d->rows, columns);
    if (!d->count)
        gui_internal_widget_append(columns, gui_internal_label_new(gui, _("No data")));
    for (i = 0; i < d->count; i++) {
        char value[16];
        if (!(i % nrows)) {
            column = gui_internal_box_new(gui, gravity_center | orientation_vertical);
            column->spy = 2;
            gui_internal_widget_append(columns, column);
        }
        struct widget *row = gui_internal_box_new(gui, gravity_left_center | orientation_horizontal);
        row->on_resize = NULL;
        row->w = width;
        row->h = 18;
        row->spx = 2;
        if (d->snr[i])
            g_snprintf(value, sizeof(value), "%02u  %02u", (unsigned)d->prn[i], (unsigned)d->snr[i]);
        else
            g_snprintf(value, sizeof(value), "%02u  --", (unsigned)d->prn[i]);
        struct widget *label = gui_internal_label_new(gui, value);
        label->w = MAX(label->w, 50);
        gui_internal_widget_append(row, label);
        if (d->snr[i] && width > label->w + 4) {
            struct widget *bar = gui_internal_box_new(gui, gravity_center);
            bar->on_resize = NULL;
            bar->w = MAX(1, (width - label->w - 2) * MIN(d->snr[i], 55) / 55);
            bar->h = 9;
            bar->background = gui->text_foreground;
            gui_internal_widget_append(row, bar);
        }
        gui_internal_widget_append(column, row);
    }
}

static void pocket_gps_update(struct pocket_diagnostics *d) {
    struct gui_priv *gui = d->gui;
    GList *top = g_list_last(gui->root.children);
    struct attr a;
    if (!top || top->data != d->page)
        return;
    struct vehicle *v = pocket_receiver(gui, &a) ? a.u.vehicle : NULL;
    struct pocket_reception gps = pocket_reception_read(v);
    int port = v && vehicle_get_attr(v, attr_source, &a, NULL) ? vehicle_gps_port(a.u.str) : -1;
    char lines[7][52] = {{0}}, text[384] = {0};
    unsigned char snr[24] = {0};
    unsigned short prn[24] = {0};
    int count = 0;
    int i;
    const char *link = NULL;
    if (gps.track == POCKET_PLAYING)
        g_strlcpy(lines[0], _("Replay"), sizeof(lines[0]));
    else if (port < 0)
        g_strlcpy(lines[0], _("No serial GPS"), sizeof(lines[0]));
    else {
        if (gps.link >= 0) {
            switch (gps.link) {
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
        if (!gps.fix && gps.visible)
            g_snprintf(lines[2], sizeof(lines[2]), "%s   %d / %d", _("With signal"), gps.signal, gps.visible);
        else if (gps.used)
            g_snprintf(lines[2], sizeof(lines[2]), "%s   %d", _("Satellites used"), gps.used);
        if (gps.fix && gps.used && gps.visible)
            g_snprintf(lines[2] + strlen(lines[2]), sizeof(lines[2]) - strlen(lines[2]), " / %d", gps.visible);
        if (vehicle_get_attr(v, attr_position_acquisition_time, &a, NULL)) {
            if (!gps.fix)
                g_snprintf(lines[1], sizeof(lines[1]), "%s   %d s", _("No fix"), (int)a.u.num);
            else
                g_snprintf(lines[3], sizeof(lines[3]), "%s   %d s", _("First fix"), (int)a.u.num);
        }
        if (!d->compact && gps.visible) {
            struct attr sat;
            if (gps.fix && !gps.used)
                g_snprintf(lines[2], sizeof(lines[2]), "%s   %d", _("Satellites in view"), gps.visible);
            while (count < (int)G_N_ELEMENTS(snr) && vehicle_get_attr(v, attr_position_sat_item, &sat, NULL)) {
                if (item_attr_get(sat.u.item, attr_sat_snr, &a) && a.u.num > 0 && a.u.num <= 99)
                    snr[count] = a.u.num;
                if (item_attr_get(sat.u.item, attr_sat_prn, &a) && a.u.num > 0 && a.u.num <= 999)
                    prn[count] = a.u.num;
                count++;
            }
        }
    }
    if (!d->compact && !d->signals && (gps.fix || gps.track == POCKET_PLAYING)) {
        if (vehicle_get_attr(v, attr_position_coord_geo, &a, NULL))
            g_snprintf(lines[4], sizeof(lines[4]), "%.5f  %.5f", a.u.coord_geo->lat, a.u.coord_geo->lng);
        if (vehicle_get_attr(v, attr_position_speed, &a, NULL))
            g_snprintf(lines[5], sizeof(lines[5]), "%.1f km/h", *a.u.numd);
        if (gps.fix && vehicle_get_attr(v, attr_position_time_iso8601, &a, NULL) && a.u.str
            && strlen(a.u.str) >= 19 && a.u.str[10] == 'T')
            g_snprintf(lines[5] + strlen(lines[5]), sizeof(lines[5]) - strlen(lines[5]), "   %.8s UTC", a.u.str + 11);
        if (gps.fix && vehicle_get_attr(v, attr_position_radius, &a, NULL))
            g_snprintf(lines[6], sizeof(lines[6]), "%s   %.1f m", _("RMS error"), *a.u.numd);
    }
    for (i = 0; !d->signals && i < (d->compact ? 3 : 7); i++) {
        g_strlcat(text, lines[i], sizeof(text));
        g_strlcat(text, "\n", sizeof(text));
    }
    if (d->count == count && !memcmp(d->snr, snr, count) && !memcmp(d->prn, prn, count * sizeof(*prn))
        && !strcmp(d->last, text))
        return;
    d->count = count;
    memcpy(d->snr, snr, count);
    memcpy(d->prn, prn, count * sizeof(*prn));
    g_strlcpy(d->last, text, sizeof(d->last));
    gui_internal_widget_children_destroy(gui, d->rows);
    if (d->signals)
        pocket_gps_signals(d);
    else if (!d->compact) {
        d->rows->func = count ? pocket_gps_signal_menu : NULL;
        if (count)
            d->rows->state |= STATE_SENSITIVE;
        else
            d->rows->state &= ~STATE_SENSITIVE;
    }
    for (i = 0; !d->signals && i < (d->compact ? 3 : 7); i++) {
        if (*lines[i])
            gui_internal_widget_append(d->rows, gui_internal_label_new(gui, lines[i]));
        if (i == 2 && count)
            gui_internal_widget_append(d->rows, pocket_gps_bars(gui, snr, count));
    }
    if (d->timer) {
        graphics_draw_mode(gui->gra, draw_mode_begin);
        gui_internal_widget_pack(gui, d->page);
        gui_internal_widget_render(gui, d->page);
        graphics_draw_mode(gui->gra, draw_mode_end);
    }
}

static void pocket_gps_rows(struct gui_priv *gui, struct widget *menu, int compact) {
    int flags = compact == 1 ? 0 : flags_expand | flags_fill;
    struct pocket_diagnostics *d = g_new0(struct pocket_diagnostics, 1);
    d->compact = compact == 1;
    d->signals = compact == 2;
    d->count = -1;
    d->gui = gui;
    d->page = g_list_last(gui->root.children)->data;
    d->rows = gui_internal_box_new(gui, gravity_center | orientation_vertical | flags);
    d->rows->spy = d->compact || d->signals ? 2 : CLAMP((gui->root.h - 208) / 8, 2, 12);
    if (d->compact) {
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

static void pocket_gps_signal_menu(struct gui_priv *gui, struct widget *button, void *data) {
    struct widget *menu = gui_internal_menu(gui, "PRN / SNR");
    pocket_gps_rows(gui, menu, 2);
    gui_internal_menu_render(gui);
}

static void pocket_gps_reconnect(struct gui_priv *gui, struct widget *button, void *data) {
    struct attr a, request = {.type = attr_serial_reconnect, .u.num = 1};
    if (pocket_receiver(gui, &a))
        vehicle_set_attr(a.u.vehicle, &request);
}

static const WCHAR quickgps_path[] = L"\\Windows\\QuickGPS.exe";

static void pocket_gps_start_choice(struct gui_priv *gui, struct widget *button, void *data) {
    if (button->datai == 2) {
        PROCESS_INFORMATION pi = {0};
        if (CreateProcessW(quickgps_path, NULL, NULL, NULL, FALSE, 0, NULL, NULL, NULL, &pi)) {
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
        } else
            MessageBoxW(NULL, L"QuickGPS.exe", L"Navit Pocket", MB_OK | MB_ICONERROR);
        return;
    }
    if (vehicle_save_gps_start(GPOINTER_TO_INT(data), button->datai))
        gui_internal_prune_menu_count(gui, 1, 1);
    else {
        struct widget *menu = gui_internal_menu(gui, _("GPS settings"));
        gui_internal_widget_append(menu, gui_internal_label_new(gui, _("Could not save GPS port")));
        gui_internal_menu_render(gui);
    }
}

static void pocket_gps_start_menu(struct gui_priv *gui, struct widget *button, void *data) {
    struct attr a, source;
    if (!pocket_receiver(gui, &a)
        || !vehicle_get_attr(a.u.vehicle, attr_source, &source, NULL))
        return;
    int port = vehicle_gps_port(source.u.str);
    if (port < 0)
        return;
    int early = vehicle_gps_early(port);
    char *title = g_strdup_printf("COM%d", port);
    struct widget *menu = gui_internal_menu(gui, title);
    g_free(title);
    struct widget *box = gui_internal_box_new(gui, gravity_center | orientation_vertical | flags_expand | flags_fill);
    box->spy = 5;
    gui_internal_widget_append(menu, box);
    const char *labels[] = {_("After the map opens"), _("While the map loads"), "QuickGPS"};
    int count = GetFileAttributesW(quickgps_path) == INVALID_FILE_ATTRIBUTES ? 2 : 3;
    int n;
    for (n = 0; n < count; n++) {
        button = gui_internal_button_new_with_callback(gui, labels[n],
                    n == early ? image_new_xs(gui, "gui_active") : NULL,
                    gravity_center | orientation_horizontal, pocket_gps_start_choice, GINT_TO_POINTER(port));
        button->datai = n;
        button->background = gui->background2;
        button->on_resize = NULL;
        button->w = 224;
        button->h = 44;
        gui_internal_widget_append(box, button);
    }
    gui_internal_menu_render(gui);
}

static void pocket_gps_diagnostics(struct gui_priv *gui) {
    struct widget *menu = gui_internal_menu(gui, _("GPS status"));
    struct attr a, link;
    struct widget *box = gui_internal_box_new(gui, gravity_center | orientation_vertical | flags_expand | flags_fill);
    gui_internal_widget_append(menu, box);
    pocket_gps_rows(gui, box, 0);
    if (pocket_receiver(gui, &a)
        && vehicle_get_attr(a.u.vehicle, attr_position_serial_link, &link, NULL)) {
        struct widget *row = gui_internal_box_new(gui, gravity_center | orientation_horizontal);
        row->spx = 6;
        gui_internal_widget_append(box, row);
        struct widget *button = gui_internal_button_new_with_callback(
            gui, _("Reconnect"), NULL, gravity_center | orientation_horizontal, pocket_gps_reconnect, NULL);
        button->background = gui->background2;
        button->on_resize = NULL;
        button->w = 114;
        button->h = 44;
        gui_internal_widget_append(row, button);
        button = gui_internal_button_new_with_callback(gui, _("Startup"), NULL, gravity_center | orientation_horizontal,
                                                        pocket_gps_start_menu, NULL);
        button->background = gui->background2;
        button->on_resize = NULL;
        button->w = 100;
        button->h = 44;
        gui_internal_widget_append(row, button);
    }
    gui_internal_menu_render(gui);
}
