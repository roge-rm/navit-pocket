/* Included by navit.c on Windows Mobile. Zoom is in Navit scale units. */
struct pocket_mode {
    const char *profile, *day, *night;
    int hud, zoom, orientation;
};

static const struct pocket_mode pocket_modes[] = {
    {"car", "Car", "Car-dark", 1, 256, -1},
    {"bike", "Cycling", "Cycling-dark", 2, 64, -1},
    {"pedestrian", "Walking", "Walking-dark", 4, 16, 0},
};

static FILE *pocket_mode_file(int save) {
    char *dir = navit_get_user_data_directory(save);
    if (!dir)
        return NULL;
    char *path = g_strjoin(NULL, dir, "/travel-mode.txt", NULL);
    FILE *fp = fopen(path, save ? "wb" : "rb");
    g_free(path);
    return fp;
}

static const struct pocket_mode *pocket_mode_for(const char *profile) {
    unsigned i;
    for (i = 0; i < G_N_ELEMENTS(pocket_modes); i++)
        if (!strcmp(profile, pocket_modes[i].profile))
            return &pocket_modes[i];
    return NULL;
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
    transform_set_scale(nav->trans, mode->zoom);
    navit_set_layout_by_name(nav, nav->layout_current && nav->layout_current->dayname ? mode->night : mode->day);
    if (save) {
        FILE *fp = pocket_mode_file(1);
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
    FILE *fp = pocket_mode_file(0);
    if (!fp)
        return;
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
