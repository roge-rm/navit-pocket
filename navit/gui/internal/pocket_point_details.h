static const char *pocket_detail_name(struct item *item) {
    struct attr attr;
    if (item_attr_get(item, attr_label, &attr) && attr.u.str && *attr.u.str) {
        const char *name = map_convert_string_tmp(item->map, attr.u.str);
        const char *type = item_to_name(item->type);
        if (name && *name && (!type || strcmp(name, type)))
            return name;
    }

    switch (item->type) {
    case type_street_service:
        return _("Service road");
    case type_footway:
    case type_street_pedestrian:
    case type_poly_pedestrian:
    case type_path:
        return _("Footpath");
    case type_cycleway:
        return _("Cycle path");
    case type_poi_car_parking:
    case type_poly_car_parking:
        return _("Parking");
    case type_poly_building:
    case type_poi_building:
        return _("Building");
    case type_poly_airport:
        return _("Airport");
    case type_poly_terminal:
        return _("Terminal");
    case type_poly_apron:
        return _("Apron");
    case type_highway_city:
    case type_highway_land:
        return _("Motorway");
    default:
        if (item->type >= type_street_0 && item->type <= type_street_n_lanes)
            return _("Street");
        return NULL;
    }
}

static int pocket_detail_row(struct gui_priv *this, struct widget *wtable, struct item *item, struct pcoord pc,
                             GList **seen) {
    const char *name = pocket_detail_name(item);
    struct widget *row, *button, *label;
    int width = this->root.w - this->icon_xs - 36;
    GList *l;

    if (!name)
        return 0;
    /* Several segments of one road can fall under the pen. */
    for (l = *seen; l; l = g_list_next(l))
        if (!g_ascii_strcasecmp(l->data, name))
            return 0;
    *seen = g_list_prepend(*seen, g_strdup(name));
    name = (*seen)->data;

    row = gui_internal_widget_table_row_new(this, gravity_left | orientation_horizontal | flags_fill);
    button = gui_internal_button_new_with_callback(this, NULL, image_new_xs(this, "gui_inactive"),
                                                   gravity_left_center | orientation_horizontal | flags_fill,
                                                   gui_internal_cmd_position, (void *)9);
    button->item = *item;
    button->c = pc;
    button->name = g_strdup(name);
    button->background = this->background;
    button->spx = 6;
    label = pocket_place_label(this, name, width);
    gui_internal_widget_append(button, label);
    gui_internal_widget_append(row, button);
    gui_internal_widget_append(wtable, row);
    return 1;
}
