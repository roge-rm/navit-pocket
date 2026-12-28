#include "pocket_map_cleanup.h"

struct pocket_removal {
    enum pocket_cleanup_kind kind;
    char name[REGION_LIMIT + 1];
    DWORD bytes;
    FILETIME modified;
};

static void pocket_cleanup_menu(struct gui_priv *this);

static int pocket_map_path(WCHAR *wide, const char *folder, const char *file) {
    char *root = getenv("NAVIT_SHAREDIR");
    char *path = root ? g_strconcat(root, "\\", folder, "\\", file, NULL) : NULL;
    int ok = path && mbstowcs(wide, path, MAX_PATH) < MAX_PATH;
    g_free(path);
    return ok;
}

static int pocket_region_in_use(struct gui_priv *this, const char *name) {
    char active[REGION_LIMIT + 1], next[REGION_LIMIT + 1];
    char *dir = navit_get_user_data_directory(0);
    char *path = dir ? g_strconcat(dir, "/region.txt", NULL) : NULL;
    FILE *file = path ? fopen(path, "rb") : NULL;
    int selected = file && pocket_region_read(file, next);
    if (file)
        fclose(file);
    g_free(path);
    pocket_active_region(this, active);
    return !g_ascii_strcasecmp(active, name) || (selected && !g_ascii_strcasecmp(next, name));
}

static int pocket_file_info(const WCHAR *path, WIN32_FIND_DATAW *info) {
    HANDLE find = FindFirstFileW(path, info);
    if (find == INVALID_HANDLE_VALUE)
        return 0;
    FindClose(find);
    return !(info->dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && !info->nFileSizeHigh && info->nFileSizeLow;
}

static int pocket_replacement_ready(struct gui_priv *this, const WCHAR *path, const char *folder) {
    WIN32_FIND_DATAW info;
    struct attr map;
    struct attr_iter *iter;
    int valid = 0;
    char *source;
    if (wince_map_has_index(path))
        return 1;
    if (!pocket_file_info(path, &info))
        return 0;
    source = g_strconcat("$NAVIT_SHAREDIR/", folder, "/map.bin", NULL);
    g_strdelimit(source, "\\", '/');
    iter = navit_attr_iter_new(NULL);
    while (!valid && navit_get_attr(this->nav, attr_map, &map, iter))
        valid = map_pocket_matches(map.u.map, source, info.nFileSizeLow, info.ftLastWriteTime.dwLowDateTime,
                                   info.ftLastWriteTime.dwHighDateTime);
    navit_attr_iter_destroy(iter);
    g_free(source);
    return valid;
}

/* Check again after confirmation. Never walk a tree or remove unrelated files. */
static int pocket_cleanup_file(struct gui_priv *this, struct pocket_removal *item, int remove) {
    WCHAR path[MAX_PATH], current[MAX_PATH], previous[MAX_PATH];
    char folder[REGION_LIMIT + 16];
    WIN32_FIND_DATAW info;
    int old = item->kind == POCKET_PREVIOUS, backup = item->kind == POCKET_BACKUP;
    int busy = item->kind == POCKET_EXTRA && pocket_region_in_use(this, item->name);
    const char *base = backup || !*item->name ? "maps" : "regions";
    g_snprintf(folder, sizeof(folder), "%s%s%s", base, *item->name ? "\\" : "", item->name);
    if (!pocket_map_path(current, old ? folder : "maps", "map.bin")
        || !pocket_map_path(previous, folder, "map.bin.previous")
        || !pocket_map_path(path, folder, old ? "map.bin.previous" : "map.bin")
        || !pocket_cleanup_allowed(item->kind, item->name, busy,
                                   GetFileAttributesW(previous) != INVALID_FILE_ATTRIBUTES,
                                   pocket_file_info(current, &info))
        || !pocket_file_info(path, &info))
        return 0;
    if (!remove) {
        item->bytes = info.nFileSizeLow;
        item->modified = info.ftLastWriteTime;
        return 1;
    }
    if (item->bytes != info.nFileSizeLow || memcmp(&item->modified, &info.ftLastWriteTime, sizeof(FILETIME))
        || !pocket_replacement_ready(this, current, old ? folder : "maps") || !wince_map_has_zip_ends(path) || !DeleteFileW(path))
        return 0;
    if (pocket_map_path(path, folder, old ? "manifest.json.previous" : "manifest.json"))
        DeleteFileW(path);
    if (!old) {
        if (pocket_map_path(path, folder, "LICENCE.txt"))
            DeleteFileW(path);
        if (pocket_map_path(path, base, item->name))
            RemoveDirectoryW(path);
    }
    return 1;
}

static void pocket_cleanup_click(struct gui_priv *this, struct widget *button, void *data) {
    struct pocket_removal *item = data;
    WCHAR question[256];
    char *text;
    int ok;
    if (!item) {
        pocket_cleanup_menu(this);
        return;
    }
    text = g_strdup_printf("%s\n%s%s\n%lu MiB",
                           item->kind == POCKET_EXTRA ? _("Delete this map?") : _("Delete this backup?"),
                           item->kind == POCKET_BACKUP ? "maps/" : "",
                           *item->name ? item->name : _("Main map"), (unsigned long)((item->bytes - 1)/1048576 + 1));
    ok = MultiByteToWideChar(CP_UTF8, 0, text, -1, question, 256);
    g_free(text);
    if (!ok || MessageBoxW(NULL, question, L"Navit Pocket", MB_YESNO | MB_DEFBUTTON2) != IDYES)
        return;
    if (!pocket_cleanup_file(this, item, 1)) {
        if (MultiByteToWideChar(CP_UTF8, 0, _("Cannot remove map"), -1, question, 256))
            MessageBoxW(NULL, question, L"Navit Pocket", MB_OK | MB_ICONERROR);
        return;
    }
    gui_internal_prune_menu_count(this, 2, 0);
    pocket_maps(this);
}

static void pocket_cleanup_row(struct gui_priv *this, struct widget *table, const char *text, struct pocket_removal *item) {
    struct widget *row = gui_internal_widget_table_row_new(this, gravity_left | flags_fill | orientation_vertical);
    struct widget *button = gui_internal_button_new_with_callback(
        this, NULL, image_new_xs(this, "gui_arrow_right"), gravity_left_center | orientation_horizontal | flags_fill,
        pocket_cleanup_click, item);
    struct widget *size = NULL, *label;
    int width = this->root.w - this->icon_xs - 36;
    if (item) {
        char bytes[32];
        g_snprintf(bytes, sizeof(bytes), "%lu MiB", (unsigned long)((item->bytes - 1)/1048576 + 1));
        size = gui_internal_label_new(this, bytes);
        width -= size->w + 6;
    }
    label = gui_internal_label_new(this, text);
    if (label->w > width) {
        gui_internal_widget_destroy(this, label);
        label = gui_internal_label_new_abbrev(this, text, MAX(width, 24));
    }
    button->data_free = g_free;
    button->spx = 6;
    gui_internal_widget_append(button, label);
    if (size)
        gui_internal_widget_append(button, size);
    gui_internal_widget_append(row, button);
    gui_internal_widget_append(table, row);
}

static int pocket_candidate(struct gui_priv *this, struct widget *table, enum pocket_cleanup_kind kind, const char *name) {
    struct pocket_removal *item = g_new0(struct pocket_removal, 1);
    char *text;
    item->kind = kind;
    strcpy(item->name, name);
    if (!pocket_cleanup_file(this, item, 0)) {
        g_free(item);
        return 0;
    }
    if (kind == POCKET_EXTRA)
        text = g_strdup(name);
    else
        text = g_strdup_printf("%s %s", _("Map backup"), kind == POCKET_BACKUP ? name + 6 : *name ? name : _("Main map"));
    pocket_cleanup_row(this, table, text, item);
    g_free(text);
    return 1;
}

static void pocket_cleanup_menu(struct gui_priv *this) {
    struct widget *menu = gui_internal_menu(this, _("Remove maps"));
    struct widget *table = gui_internal_widget_table_new(this, gravity_left_top | flags_fill | flags_expand
                                                         | orientation_vertical, 1);
    int count = pocket_candidate(this, table, POCKET_PREVIOUS, ""), regions;
    ((struct table_data *)table->data)->min_row_height = 40;
    for (regions = 0; regions <= 1; regions++) {
        WCHAR glob[MAX_PATH];
        WIN32_FIND_DATAW info;
        HANDLE find;
        if (!pocket_map_path(glob, regions ? "regions" : "maps", "*"))
            continue;
        find = FindFirstFileW(glob, &info);
        if (find == INVALID_HANDLE_VALUE)
            continue;
        do {
            char name[REGION_LIMIT + 1];
            if (!(info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
                || !WideCharToMultiByte(CP_UTF8, 0, info.cFileName, -1, name, sizeof(name), NULL, NULL))
                continue;
            if (regions && pocket_region_name(name)) {
                count += pocket_candidate(this, table, POCKET_PREVIOUS, name);
                count += pocket_candidate(this, table, POCKET_EXTRA, name);
            } else if (!regions && pocket_backup_name(name))
                count += pocket_candidate(this, table, POCKET_BACKUP, name);
        } while (FindNextFileW(find, &info));
        FindClose(find);
    }
    if (count)
        gui_internal_widget_append(menu, table);
    else {
        gui_internal_widget_destroy(this, table);
        gui_internal_widget_append(menu, gui_internal_label_new(this, _("Nothing to remove")));
    }
    gui_internal_menu_render(this);
}
