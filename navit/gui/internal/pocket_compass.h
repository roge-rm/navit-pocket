/* The waypoint belongs to the compass, so it can be used without a routable road. */
static void gui_internal_direct_waypoint(struct gui_priv *this, struct widget *wm, void *data) {
    struct attr nav = {.type = attr_navit, .u.navit = this->nav};
    char *command = g_strdup_printf("pocket_compass(%d,%d,%d)", wm->c.pro, wm->c.x, wm->c.y);
    command_evaluate(&nav, command);
    g_free(command);
    gui_internal_prune_menu(this, NULL);
}

static void gui_internal_waypoint_button(struct gui_priv *this, struct widget *table, struct pcoord pc) {
    struct widget *row = gui_internal_widget_table_row_new(this, gravity_left | orientation_horizontal | flags_fill);
    struct widget *button = gui_internal_button_new_with_callback(
        this, _("Direct waypoint"), image_new_xs(this, "gui_position"),
        gravity_left_center | orientation_horizontal | flags_fill, gui_internal_direct_waypoint, NULL);
    button->c = pc;
    gui_internal_widget_append(row, button);
    gui_internal_widget_append(table, row);
}
