enum pocket_pin_kind { PIN_STOP, PIN_BEFORE, PIN_PLAN, PIN_COMPASS, PIN_BOOKMARK, PIN_SEARCH, PIN_ALL_RESULTS };

static int pocket_near_pin(struct gui_priv *this, struct pcoord *tap, struct pcoord *pin) {
    struct transformation *tr = navit_get_trans(this->nav);
    struct coord a = {tap->x, tap->y}, b = {pin->x, pin->y};
    struct point p, q;
    return transform_point(tr, tap->pro, &a, &p) && transform_point(tr, pin->pro, &b, &q)
           && abs(p.x - q.x) <= 18 && abs(p.y - q.y) <= 18;
}

static int pocket_remove_search_pin(struct gui_priv *this, struct widget *button) {
    struct map *map = mapset_get_map_by_name(navit_get_mapset(this->nav), "search_results");
    struct map_rect *mr = map ? map_rect_new(map, NULL) : NULL;
    struct item *pin;
    int removed = 0;
    if (!mr)
        return 0;
    while ((pin = map_rect_get_item(mr))) {
        struct coord c;
        if (pin->type == type_found_item && item_is_equal(*pin, button->item) && item_coord_get(pin, &c, 1)
            && c.x == button->c.x && c.y == button->c.y) {
            removed = item_type_set(pin, type_none);
            break;
        }
    }
    map_rect_destroy(mr);
    if (removed)
        this->results_map_population--;
    return removed;
}

static void pocket_remove_pin(struct gui_priv *this, struct widget *button, void *data) {
    struct attr nav = {.type = attr_navit, .u.navit = this->nav}, a;
    WCHAR question[512];
    char *text = button->datai == PIN_ALL_RESULTS ? g_strdup(_("Clear all search pins?"))
                                                  : g_strdup_printf("%s\n%s", _("Remove this point?"), button->name);
    int ok = MultiByteToWideChar(CP_UTF8, 0, text, -1, question, 512);
    g_free(text);
    if (!ok || MessageBoxW(NULL, question, L"Navit Pocket", MB_YESNO | MB_DEFBUTTON2) != IDYES)
        return;
    ok = 0;
    switch (button->datai) {
    case PIN_STOP: {
        int i = button->selection_id - 1, count = navit_get_destination_count(this->nav);
        struct pcoord *stops = g_new(struct pcoord, count);
        if (i >= 0 && i < navit_get_destinations(this->nav, stops, count)
            && stops[i].x == button->c.x && stops[i].y == button->c.y) {
            navit_remove_nth_waypoint(this->nav, i);
            ok = 1;
        }
        g_free(stops);
        break;
    }
    case PIN_BOOKMARK:
        ok = navit_get_attr(this->nav, attr_bookmarks, &a, NULL)
             && bookmarks_remove_pin(a.u.bookmarks, &button->item, &button->c, button->prefix);
        break;
    case PIN_COMPASS:
        ok = command_evaluate_to_int(&nav, "pocket_waypoint(0)", NULL);
        break;
    case PIN_SEARCH:
        ok = pocket_remove_search_pin(this, button);
        break;
    case PIN_ALL_RESULTS:
        gui_internal_prepare_search_results_map(this, NULL, NULL);
        ok = 1;
        break;
    }
    if (!ok) {
        if (MultiByteToWideChar(CP_UTF8, 0, _("Cannot remove point"), -1, question, 512))
            MessageBoxW(NULL, question, L"Navit Pocket", MB_OK | MB_ICONERROR);
        return;
    }
    this->redraw = 1;
    gui_internal_prune_menu(this, NULL);
}

static struct widget *pocket_pin_row(struct gui_priv *this, struct widget *table, int kind, const char *name) {
    struct widget *row = gui_internal_widget_table_row_new(this, gravity_left | orientation_horizontal | flags_fill);
    struct widget *button = gui_internal_button_new_with_callback(this, NULL, kind == PIN_PLAN ? NULL : image_new_xs(this, kind == PIN_BEFORE ? "gui_nearby" : "gui_stop"),
        gravity_left_center | orientation_horizontal | flags_fill, pocket_remove_pin, NULL);
    struct widget *label;
    int width = this->root.w - this->icon_xs - 36;
    const char *line = strchr(name, '\n');
    if (line && (kind == PIN_STOP || kind == PIN_BEFORE || kind == PIN_PLAN)) {
        char *title = g_strndup(name, line - name);
        label = gui_internal_box_new(this, gravity_left_center | orientation_vertical);
        label->spy = 3;
        gui_internal_widget_append(label, gui_internal_label_font_new(this, title, 1));
        gui_internal_widget_append(label, pocket_place_label(this, line + 1, width));
        gui_internal_widget_pack(this, label);
        g_free(title);
    } else {
        label = pocket_place_label(this, name, width);
    }
    button->background = this->background;
    button->spx = 6;
    button->name = g_strdup(name);
    button->datai = kind;
    gui_internal_widget_append(button, label);
    gui_internal_widget_append(row, button);
    gui_internal_widget_append(table, row);
    return button;
}

static int pocket_map_pins(struct gui_priv *this, struct widget *table, struct pcoord *tap, struct map *map, int kind) {
    struct map_rect *mr = map ? map_rect_new(map, NULL) : NULL;
    struct item *item;
    int count = 0;
    if (!mr)
        return 0;
    while ((item = map_rect_get_item(mr))) {
        struct coord c;
        struct pcoord pc;
        struct attr a;
        struct widget *button;
        char *name;
        if (item->type != (kind == PIN_BOOKMARK ? type_bookmark : type_found_item) || !item_coord_get(item, &c, 1))
            continue;
        pc = (struct pcoord){map_projection(map), c.x, c.y};
        if (!pocket_near_pin(this, tap, &pc))
            continue;
        if (!(kind == PIN_BOOKMARK && item_attr_get(item, attr_path, &a)) && !item_attr_get(item, attr_label, &a))
            continue;
        name = g_strdup_printf("%s  %s", kind == PIN_BOOKMARK ? _("Favourite") : _("Search"), a.u.str);
        button = pocket_pin_row(this, table, kind, name);
        button->item = *item;
        button->prefix = g_strdup(a.u.str);
        button->c = pc;
        g_free(name);
        count++;
    }
    map_rect_destroy(mr);
    return count;
}

static void pocket_remove_menu(struct gui_priv *this, struct widget *wm, void *data) {
    struct attr nav = {.type = attr_navit, .u.navit = this->nav}, a;
    struct widget *menu = gui_internal_menu(this, _("Remove point"));
    struct widget *table = gui_internal_widget_table_new(this, gravity_left_top | flags_fill | flags_expand
                                                         | orientation_vertical, 1);
    int i, rows = 0, count = navit_get_destination_count(this->nav);
    struct pcoord *stops = g_new(struct pcoord, count);
    ((struct table_data *)table->data)->min_row_height = 42;
    count = navit_get_destinations(this->nav, stops, count);
    for (i = 0; i < count; i++) {
        if (pocket_near_pin(this, &wm->c, &stops[i])) {
            char *name = i == count - 1 ? g_strdup(_("Destination")) : g_strdup_printf(_("Stop %d"), i + 1);
            struct widget *button = pocket_pin_row(this, table, PIN_STOP, name);
            button->selection_id = i + 1;
            button->c = stops[i];
            g_free(name);
            rows++;
        }
    }
    g_free(stops);
    if (command_evaluate_to_int(&nav, "pocket_waypoint()", NULL)) {
        pocket_pin_row(this, table, PIN_COMPASS, _("Direct waypoint"));
        rows++;
    }
    if (navit_get_attr(this->nav, attr_bookmarks, &a, NULL))
        rows += pocket_map_pins(this, table, &wm->c, bookmarks_get_map(a.u.bookmarks), PIN_BOOKMARK);
    if (this->results_map_population) {
        rows += pocket_map_pins(this, table, &wm->c, mapset_get_map_by_name(navit_get_mapset(this->nav),
                                "search_results"), PIN_SEARCH);
        pocket_pin_row(this, table, PIN_ALL_RESULTS, _("All search pins"));
        rows++;
    }
    if (rows)
        gui_internal_widget_append(menu, table);
    else {
        gui_internal_widget_destroy(this, table);
        gui_internal_widget_append(menu, gui_internal_label_new(this, _("No points here")));
    }
    gui_internal_menu_render(this);
}

static void pocket_insert_before(struct gui_priv *this, struct widget *button, void *data) {
    struct widget *insert = data;
    int count = navit_get_destination_count(this->nav), i = button->selection_id - 1;
    struct pcoord *stops = g_new(struct pcoord, count);
    int valid = i >= 0 && i < navit_get_destinations(this->nav, stops, count)
                && stops[i].x == button->c.x && stops[i].y == button->c.y;
    g_free(stops);
    if (valid) {
        insert->datai = count - i;
        gui_internal_cmd_insert_destination_do(this, insert, insert->data);
    }
}

static void pocket_move_stop(struct gui_priv *this, struct widget *button, void *data) {
    int count = navit_get_destination_count(this->nav), i = button->selection_id - 1;
    struct pcoord *stops = g_new(struct pcoord, count);
    /* Arriving at a stop while this screen is open can change the numbering. */
    if (count == GPOINTER_TO_INT(data) && i >= 0 && i < navit_get_destinations(this->nav, stops, count)
        && stops[i].x == button->c.x && stops[i].y == button->c.y
        && navit_move_stop(this->nav, i, i + button->datai))
        this->redraw = 1;
    g_free(stops);
    gui_internal_prune_menu_count(this, 2, 0);
    pocket_stop_list(this, NULL);
}

static void pocket_edit_stop(struct gui_priv *this, struct widget *row, void *data) {
    int count = GPOINTER_TO_INT(data), i = row->selection_id - 1, delta;
    char *title = g_strdup_printf(_("Stop %d"), i + 1);
    struct widget *menu = gui_internal_menu(this, title);
    struct widget *box = gui_internal_box_new(this, gravity_center | orientation_vertical | flags_expand | flags_fill);
    const char *place = strchr(row->name, '\n');
    g_free(title);
    box->bt = box->spy = 5;
    gui_internal_widget_append(menu, box);
    gui_internal_widget_append(box, pocket_place_label(this, place ? place + 1 : row->name, this->root.w - 20));
    for (delta = -1; delta <= 1; delta += 2) {
        struct widget *button;
        if (i + delta < 0 || i + delta >= count - 1)
            continue;
        button = gui_internal_button_new_with_callback(this, delta < 0 ? _("Move earlier") : _("Move later"), NULL,
            gravity_center | orientation_horizontal | flags_fill | flags_expand, pocket_move_stop, data);
        button->datai = delta;
        button->selection_id = row->selection_id;
        button->c = row->c;
        button->background = this->panel;
        gui_internal_widget_append(box, button);
    }
    {
        struct widget *button = gui_internal_button_new_with_callback(this, _("Remove stop"), image_new_xs(this, "gui_stop"),
            gravity_center | orientation_horizontal | flags_fill | flags_expand, pocket_remove_pin, NULL);
        button->datai = PIN_STOP;
        button->selection_id = row->selection_id;
        button->c = row->c;
        button->name = g_strdup(row->name);
        button->background = this->panel;
        gui_internal_widget_append(box, button);
    }
    gui_internal_menu_render(this);
}

void pocket_start_guidance(struct gui_priv *this, struct widget *button, void *data) {
    struct attr follow = {.type = attr_follow, .u.num = 1};
    if (this->paused_receiver) {
        struct attr v = {.type = attr_vehicle, .u.vehicle = this->paused_receiver};
        struct attr profile = {.type = attr_profilename};
        struct vehicleprofile *mode = navit_get_vehicleprofile(this->nav);
        if (mode && vehicleprofile_get_attr(mode, attr_name, &profile, NULL)) {
            profile.type = attr_profilename;
            vehicle_set_attr(v.u.vehicle, &profile);
        }
        navit_set_attr(this->nav, &v);
        this->paused_receiver = NULL;
    }
    this->manual_start.pro = projection_none;
    navit_set_attr(this->nav, &follow);
    gui_internal_evaluate(this, "navit.set_center_cursor()");
    if (this->root.children) {
        this->redraw = 1;
        gui_internal_prune_menu(this, NULL);
    }
}

static void pocket_plan_action(struct gui_priv *this, struct widget *button, void *data);

static struct widget *pocket_plan_row(struct gui_priv *this, struct widget *table, const char *text,
                                      const char *action) {
    struct widget *button = pocket_pin_row(this, table, PIN_PLAN, text);
    button->func = pocket_plan_action;
    button->data = (void *)action;
    return button;
}

static void pocket_plan_action(struct gui_priv *this, struct widget *button, void *data) {
    const char *action = data;
    if (*action == '#') {
        gui_internal_html_load_href(this, (char *)action, 0);
    } else if (!strcmp(action, "from") || !strcmp(action, "mode")) {
        int from = !strcmp(action, "from");
        struct widget *menu = gui_internal_menu(this, from ? _("From") : _("Travel mode"));
        struct widget *table = gui_internal_widget_table_new(this, gravity_left_top | flags_fill | flags_expand
                                                             | orientation_vertical, 1);
        ((struct table_data *)table->data)->min_row_height = 42;
        if (from) {
            gui_internal_menu_data(this)->picking_start = 1;
            pocket_plan_row(this, table, _("Use GPS"), "gps");
            pocket_plan_row(this, table, _("Search"), "town()");
            pocket_plan_row(this, table, _("Favourites"), "bookmarks()");
            pocket_plan_row(this, table, _("History"), "formerdests()");
            pocket_plan_row(this, table, _("Pick on map"), "back_to_map()");
        } else {
            pocket_plan_row(this, table, _("Driving"), "car");
            pocket_plan_row(this, table, _("Cycling"), "bike");
            pocket_plan_row(this, table, _("Walking"), "pedestrian");
        }
        gui_internal_widget_append(menu, table);
        gui_internal_menu_render(this);
    } else if (!strcmp(action, "gps")) {
        pocket_start_guidance(this, button, NULL);
    } else if (!strchr(action, '(')) {
        if (this->paused_receiver)
            navit_set_vehicleprofile_name(this->nav, (char *)action);
        else {
            char *cmd = g_strdup_printf("navit.pocket_mode(\"%s\")", action);
            gui_internal_evaluate(this, cmd);
            g_free(cmd);
        }
        this->redraw = 1;
        gui_internal_prune_menu_count(this, 2, 0);
        pocket_stop_list(this, NULL);
    } else
        gui_internal_evaluate(this, action);
}

static void pocket_plan_header(struct gui_priv *this, struct widget *table) {
    struct vehicleprofile *profile = navit_get_vehicleprofile(this->nav);
    struct attr a;
    const char *mode = _("Driving");
    char coord[64], *label;
    if (profile && vehicleprofile_get_attr(profile, attr_name, &a, NULL)) {
        if (!strcmp(a.u.str, "bike")) mode = _("Cycling");
        if (!strcmp(a.u.str, "pedestrian")) mode = _("Walking");
    }
    if (this->manual_start.pro)
        pcoord_format_degree_short(&this->manual_start, coord, sizeof(coord), " ");
    label = g_strdup_printf("%s\n%s", _("From"), this->manual_start.pro ? coord : _("GPS"));
    pocket_plan_row(this, table, label, "from");
    g_free(label);
    pocket_plan_row(this, table, mode, "mode");
}

/* Use the destination list even while the receiver is waiting for a fix. */
static void pocket_stop_list(struct gui_priv *this, struct widget *insert) {
    struct widget *menu = gui_internal_menu(this, insert ? _("Add stop") : _("Route"));
    struct widget *table = gui_internal_widget_table_new(this, gravity_left_top | flags_fill | flags_expand
                                                         | orientation_vertical, 1);
    int i, count = navit_get_destination_count(this->nav);
    struct pcoord *stops = g_new(struct pcoord, count);
    struct attr history, label;
    struct map_rect *mr = NULL;
    struct item *item;
    char **names = g_new0(char *, count);
    ((struct table_data *)table->data)->min_row_height = 42;
    if (!insert)
        pocket_plan_header(this, table);
    if (count)
        count = navit_get_destinations(this->nav, stops, count);
    if (navit_get_attr(this->nav, attr_former_destination_map, &history, NULL) && history.u.map)
        mr = map_rect_new(history.u.map, NULL);
    while (mr && (item = map_rect_get_item(mr))) {
        struct coord c;
        struct coord extra;
        if ((item->type != type_former_destination && item->type != type_former_itinerary)
            || !item_attr_get(item, attr_label, &label) || !label.u.str || !*label.u.str
            || !item_coord_get(item, &c, 1) || item_coord_get(item, &extra, 1))
            continue;
        for (i = 0; i < count; i++) {
            if (stops[i].x == c.x && stops[i].y == c.y) {
                g_free(names[i]);
                names[i] = g_strdup(label.u.str);
            }
        }
    }
    if (mr)
        map_rect_destroy(mr);
    /* Saved names also cover destinations missing from recent history. */
    if (navit_get_attr(this->nav, attr_bookmarks, &history, NULL)) {
        mr = map_rect_new(bookmarks_get_map(history.u.bookmarks), NULL);
        while (mr && (item = map_rect_get_item(mr))) {
            struct coord c;
            if (item->type != type_bookmark || !item_coord_get(item, &c, 1)
                || !item_attr_get(item, attr_label, &label))
                continue;
            for (i = 0; i < count; i++)
                if (!names[i] && stops[i].x == c.x && stops[i].y == c.y)
                    names[i] = g_strdup(label.u.str);
        }
        if (mr)
            map_rect_destroy(mr);
    }
    for (i = 0; i < count; i++) {
        char coord[64];
        char *title = i == count - 1 ? g_strdup(_("To")) : g_strdup_printf(_("Stop %d"), i + 1);
        char *name;
        struct widget *button;
        pcoord_format_degree_short(&stops[i], coord, sizeof(coord), " ");
        name = g_strdup_printf("%s\n%s", title, names[i] ? names[i] : coord);
        if (insert) {
            button = pocket_pin_row(this, table, PIN_BEFORE, _("+ Insert here"));
            button->selection_id = i + 1;
            button->c = stops[i];
            button->func = pocket_insert_before;
            button->data = insert;
        }
        button = pocket_pin_row(this, table, PIN_PLAN, name);
        button->selection_id = i + 1;
        button->c = stops[i];
        if (insert) {
            button->state &= ~STATE_SENSITIVE;
            button->func = NULL;
        } else if (i == count - 1) {
            button->func = pocket_plan_action;
            button->data = "#Destination";
        } else if (i < count - 1) {
            button->func = pocket_edit_stop;
            button->data = GINT_TO_POINTER(count);
        }
        g_free(title);
        g_free(name);
        g_free(names[i]);
    }
    g_free(names);
    g_free(stops);
    if (!insert) {
        struct attr destination, status;
        struct route *route = navit_get_route(this->nav);
        int set = count || navit_get_attr(this->nav, attr_destination, &destination, NULL);
        if (!count)
            pocket_plan_row(this, table, _("To"), "#Destination");
        else
            pocket_plan_row(this, table, _("Add stop"), "#Add stop");
        if (set) {
            if (route && route_get_attr(route, attr_route_status, &status, NULL)
                && (status.u.num & 48)) {
                pocket_plan_row(this, table, _("Preview"), "preview_route()");
                pocket_plan_row(this, table, _("Start guidance"), "gps");
            } else if (!count || (route && route_get_attr(route, attr_route_status, &status, NULL)
                                  && status.u.num == route_status_not_found))
                pocket_plan_row(this, table, _("No route. Change destination"), "#Destination");
            pocket_plan_row(this, table, _("Clear route"), "clear_route()");
        }
    }
    gui_internal_widget_append(menu, table);
    gui_internal_menu_render(this);
}

void pocket_remove_stop_menu(struct gui_priv *this) {
    pocket_stop_list(this, NULL);
}
