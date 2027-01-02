/* Read the current route each time, including after a recalculation. */
static void pocket_preview(struct gui_priv *this, const char *message);

static void pocket_directions(struct gui_priv *this, struct widget *button, void *data) {
    gui_internal_cmd2_route_description(this, NULL, NULL, NULL);
}

static void pocket_preview_click(struct gui_priv *this, struct widget *button, void *data) {
    struct route *route = navit_get_route(this->nav);
    struct attr distance;
    int action = button->datai;
    if (action < 0 && route && route_get_attr(route, attr_destination_length, &distance, NULL)) {
        struct attr follow = {.type = attr_follow, .u.num = 180};
        navit_set_attr(this->nav, &follow);
        navit_zoom_to_route(this->nav, 0);
        this->redraw = 1;
        gui_internal_prune_menu(this, NULL);
        return;
    }
    int ok = route && action >= 0 && route_set_alternative(route, action);
    if (ok)
        this->redraw = 1;
    gui_internal_prune_menu_count(this, 1, 0);
    pocket_preview(this, ok ? NULL : _("No other route"));
}

static void pocket_preview(struct gui_priv *this, const char *message) {
    struct route *route = navit_get_route(this->nav);
    struct widget *menu = gui_internal_menu(this, _("Preview"));
    struct widget *box = gui_internal_box_new(this, gravity_center | orientation_vertical | flags_expand | flags_fill);
    struct attr distance, duration;
    box->spy = 5;
    gui_internal_widget_append(menu, box);
    if (route && route_get_attr(route, attr_destination_length, &distance, NULL)
        && route_get_attr(route, attr_destination_time, &duration, NULL)) {
        char *length = attr_to_text_ext(&distance, NULL, attr_format_with_units, attr_format_default, NULL);
        char *time = attr_to_text_ext(&duration, NULL, attr_format_with_units, attr_format_default, NULL);
        char *summary = g_strdup_printf("%s   %s", length, time);
        int other = route_has_alternative(route);
        struct widget *button;
        gui_internal_widget_append(box, gui_internal_label_new(this, summary));
        g_free(summary);
        g_free(time);
        g_free(length);
        if (message)
            gui_internal_widget_append(box, gui_internal_label_new(this, message));
        button = gui_internal_button_new_with_callback(this, _("Start guidance"), NULL,
            gravity_center | orientation_horizontal | flags_fill | flags_expand, pocket_start_guidance, NULL);
        gui_internal_widget_append(box, button);
        button = gui_internal_button_new_with_callback(this, _("Show map"), image_new_s(this, "gui_zoom_route"),
            gravity_center | orientation_horizontal | flags_fill | flags_expand, pocket_preview_click, NULL);
        button->datai = -1;
        gui_internal_widget_append(box, button);
        button = gui_internal_button_new_with_callback(this, other ? _("Usual route") : _("Other route"),
            image_new_s(this, "gui_map"), gravity_center | orientation_horizontal | flags_fill | flags_expand,
            pocket_preview_click, NULL);
        button->datai = !other;
        gui_internal_widget_append(box, button);
        button = gui_internal_button_new_with_callback(this, _("Directions"), image_new_s(this, "gui_description"),
            gravity_center | orientation_horizontal | flags_fill | flags_expand, pocket_directions, NULL);
        gui_internal_widget_append(box, button);
    } else
        gui_internal_widget_append(box, gui_internal_label_new(this, _("Route unavailable")));
    gui_internal_menu_render(this);
}
