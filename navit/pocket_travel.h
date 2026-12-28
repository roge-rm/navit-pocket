/* Included by navit.c on Windows Mobile. Zoom is in Navit scale units. */
struct pocket_mode {
    const char *profile, *day, *night;
    int hud, zoom, orientation;
};

static const struct pocket_mode pocket_modes[] = {
    {"car", "Car", "Car-dark", 1, 128, -1},
    {"bike", "Cycling", "Cycling-dark", 2, 64, -1},
    {"pedestrian", "Walking", "Walking-dark", 4, 16, 0},
};

static FILE *pocket_setting_file(const char *file, int save) {
    char *dir = navit_get_user_data_directory(save);
    if (!dir)
        return NULL;
    char *path = g_strjoin(NULL, dir, "/", file, NULL);
    FILE *fp = fopen(path, save ? "wb" : "rb");
    g_free(path);
    return fp;
}

static void pocket_save_light(struct navit *nav) {
    FILE *fp = pocket_setting_file("day-night.txt", 1);
    if (fp) {
        int written = fputs(nav->auto_switch ? "auto" : nav->layout_current->dayname ? "night" : "day", fp);
        if (fclose(fp) == 0 && written >= 0)
            return;
    }
    dbg(lvl_error, "Could not save day/night setting");
}

static void pocket_restore_light(struct navit *nav) {
    char value[8] = {0};
    FILE *fp = pocket_setting_file("day-night.txt", 0);
    if (!fp)
        return;
    size_t len = fread(value, 1, sizeof(value), fp);
    fclose(fp);
    if (!nav->layout_current || len == sizeof(value) || strlen(value) != len)
        return;
    if (!strcmp(value, "auto")) {
        nav->auto_switch = TRUE;
    } else if (!strcmp(value, "day") || !strcmp(value, "night")) {
        const char *target = !strcmp(value, "day") ? nav->layout_current->dayname : nav->layout_current->nightname;
        nav->auto_switch = FALSE;
        if (target)
            navit_set_layout_by_name(nav, target);
    }
}

static const struct pocket_mode *pocket_mode_for(const char *profile) {
    unsigned i;
    for (i = 0; i < G_N_ELEMENTS(pocket_modes); i++)
        if (!strcmp(profile, pocket_modes[i].profile))
            return &pocket_modes[i];
    return NULL;
}

static const char *pocket_view_file(const struct pocket_mode *mode) {
    if (mode == &pocket_modes[1])
        return "view-bike.txt";
    if (mode == &pocket_modes[2])
        return "view-walk.txt";
    return "view-car.txt";
}

static void pocket_save_view(struct navit *nav) {
    const struct pocket_mode *mode;
    FILE *fp;
    long scale;
    if (!nav->vehicleprofile || !nav->vehicleprofile->name || !nav->trans)
        return;
    mode = pocket_mode_for(nav->vehicleprofile->name);
    if (!mode)
        return;
    /* A route overview is temporary, even if the user quits from it. */
    scale = nav->scale_before_preview ? nav->scale_before_preview : transform_get_scale(nav->trans);
    fp = pocket_setting_file(pocket_view_file(mode), 1);
    if (fp) {
        fprintf(fp, "%ld %d %d", scale, nav->orientation, !!nav->autozoom_active);
        fclose(fp);
    }
}

static void pocket_restore_view(struct navit *nav, const struct pocket_mode *mode) {
    FILE *fp = pocket_setting_file(pocket_view_file(mode), 0);
    char value[32] = {0}, extra;
    int orientation, automatic;
    long scale;
    if (!fp)
        return;
    size_t len = fread(value, 1, sizeof(value), fp);
    fclose(fp);
    if (len == sizeof(value) || strlen(value) != len ||
        sscanf(value, "%7ld %4d %1d%c", &scale, &orientation, &automatic, &extra) != 3 ||
        scale < nav->zoom_min || scale > nav->zoom_max || orientation < -1 || orientation >= 360 ||
        (automatic != 0 && automatic != 1))
        return;
    nav->orientation = orientation;
    nav->autozoom_active = automatic;
    nav->autozoom_paused = 0;
    transform_set_scale(nav->trans, scale);
    transform_set_yaw(nav->trans, orientation < 0 ? (nav->vehicle ? nav->vehicle->dir : 0) : orientation);
}

static void pocket_apply_mode(struct navit *nav, const char *name, int save) {
    const struct pocket_mode *mode = pocket_mode_for(name);
    struct attr a;
    if (!mode)
        mode = pocket_modes;
    if (!navit_get_layout_by_name(nav, mode->day))
        return;
    a.type = attr_osd_configuration;
    a.u.num = mode->hud;
    navit_set_attr_do(nav, &a, !save);
    if (!save)
        callback_list_call_attr_2(nav->attr_cbl, attr_osd_configuration, nav, &a);
    a.type = attr_orientation;
    a.u.num = mode->orientation;
    navit_set_attr_do(nav, &a, !save);
    if (!save)
        transform_set_yaw(nav->trans, 0);
    nav->scale_before_preview = 0;
    transform_set_scale(nav->trans, mode->zoom);
    pocket_restore_view(nav, mode);
    navit_set_layout_by_name(nav, nav->layout_current && nav->layout_current->dayname ? mode->night : mode->day);
    if (save) {
        FILE *fp = pocket_setting_file("travel-mode.txt", 1);
        if (fp) {
            int written = fputs(mode->profile, fp);
            if (fclose(fp) == 0 && written >= 0)
                return;
        }
        dbg(lvl_error, "Could not save travel mode");
    }
}

static void pocket_choose_mode(struct navit *nav, char *name) {
    struct attr profile = {.type = attr_profilename, .u.str = name};
    if (nav->vehicle && pocket_mode_for(name) && navit_set_vehicleprofile_name(nav, name))
        vehicle_set_attr(nav->vehicle->vehicle, &profile);
}

static void pocket_restore_mode(struct navit *nav) {
    char name[16] = {0};
    FILE *fp = pocket_setting_file("travel-mode.txt", 0);
    if (!fp) {
        pocket_restore_view(nav, pocket_modes);
        return;
    }
    size_t len = fread(name, 1, sizeof(name), fp);
    fclose(fp);
    if (len < sizeof(name) && strlen(name) == len && pocket_mode_for(name)) {
        pocket_choose_mode(nav, name);
        pocket_apply_mode(nav, name, 0);
    }
}

static int navit_cmd_pocket_mode(struct navit *nav, char *function, struct attr **in, struct attr ***out) {
    if (in && in[0] && ATTR_IS_STRING(in[0]->type))
        pocket_choose_mode(nav, in[0]->u.str);
    return 0;
}
