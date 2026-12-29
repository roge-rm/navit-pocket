#include "pocket_region.h"
#include "map_update_wince.h"

static void pocket_map_select(struct gui_priv *this, struct widget *button, void *data) {
    struct widget *menu = gui_internal_menu(this, _("Maps"));
    char *dir = navit_get_user_data_directory(1);
    char *path = dir ? g_strconcat(dir, "/region.txt", NULL) : NULL;
    FILE *file = path ? fopen(path, "wb") : NULL;
    int ok = file && fputs(data, file) >= 0;
    if (file && fclose(file))
        ok = 0;
    g_free(path);
    gui_internal_widget_append(menu, gui_internal_label_new(this, ok ? _("Restart to switch") : _("Could not save map")));
    gui_internal_menu_render(this);
}

static void pocket_map_row(struct gui_priv *this, struct widget *table, const char *name, const char *active) {
    struct widget *row = gui_internal_widget_table_row_new(this, gravity_left | flags_fill | orientation_vertical);
    struct widget *button = gui_internal_button_new_with_callback(
        this, NULL, image_new_xs(this, !strcmp(name, active) ? "gui_active" : "gui_inactive"),
        gravity_left_center | orientation_horizontal | flags_fill, pocket_map_select, g_strdup(name));
    const char *text = *name ? name : _("Main map");
    int width = this->root.w - this->icon_xs - 36;
    struct widget *label = gui_internal_label_new(this, text);
    if (label->w > width) {
        gui_internal_widget_destroy(this, label);
        label = gui_internal_label_new_abbrev(this, text, width);
    }
    button->data_free = g_free;
    button->spx = 6;
    gui_internal_widget_append(button, label);
    gui_internal_widget_append(row, button);
    gui_internal_widget_append(table, row);
}

static void pocket_active_region(struct gui_priv *this, char *active) {
    struct attr map, path;
    struct attr_iter *iter = navit_attr_iter_new(NULL);
    *active = 0;
    while (navit_get_attr(this->nav, attr_map, &map, iter)) {
        const char prefix[] = "$NAVIT_SHAREDIR/regions/";
        if (map_get_attr(map.u.map, attr_data, &path, NULL) && !strncmp(path.u.str, prefix, sizeof(prefix)-1)) {
            const char *name = path.u.str + sizeof(prefix)-1;
            size_t length = strcspn(name, "/");
            if (length <= REGION_LIMIT) {
                memcpy(active, name, length);
                active[length] = 0;
            }
        }
    }
    navit_attr_iter_destroy(iter);
}

static void pocket_maps(struct gui_priv *this);
#include "pocket_map_cleanup_menu.h"

static void pocket_maps(struct gui_priv *this) {
    struct widget *menu = gui_internal_menu(this, _("Maps"));
    struct widget *table = gui_internal_widget_table_new(this, gravity_left_top | flags_fill | flags_expand
                                                         | orientation_vertical, 1);
    WIN32_FIND_DATAW info;
    WCHAR pattern[MAX_PATH];
    char *root = getenv("NAVIT_SHAREDIR");
    char *glob = root ? g_strconcat(root, "\\regions\\*", NULL) : NULL;
    HANDLE find = glob && mbstowcs(pattern, glob, MAX_PATH) < MAX_PATH ? FindFirstFileW(pattern, &info) : INVALID_HANDLE_VALUE;
    char active[REGION_LIMIT + 1];
    GList *names = NULL, *entry;
    g_free(glob);
    pocket_active_region(this, active);
    ((struct table_data *)table->data)->min_row_height = 40;
    gui_internal_widget_append(menu, table);
    pocket_map_row(this, table, "", active);
    /* WinCE can deny a second open of the map in use. */
    if (pocket_region_name(active))
        names = g_list_prepend(names, g_strdup(active));
    if (find != INVALID_HANDLE_VALUE) {
        do {
            char name[REGION_LIMIT + 1];
            WCHAR wide[MAX_PATH];
            char *file;
            if (!(info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
                || !WideCharToMultiByte(CP_UTF8, 0, info.cFileName, -1, name, sizeof(name), NULL, NULL)
                || !pocket_region_name(name) || !g_ascii_strcasecmp(active, name))
                continue;
            file = g_strconcat(root, "\\regions\\", name, "\\map.bin", NULL);
            if (mbstowcs(wide, file, MAX_PATH) < MAX_PATH && wince_map_has_zip_ends(wide))
                names = g_list_prepend(names, g_strdup(name));
            g_free(file);
        } while (FindNextFileW(find, &info));
        FindClose(find);
    }
    names = g_list_sort(names, (GCompareFunc)strcmp);
    for (entry = names; entry; entry = entry->next) {
        pocket_map_row(this, table, entry->data, active);
        g_free(entry->data);
    }
    g_list_free(names);
    pocket_cleanup_row(this, table, _("Remove maps"), NULL);
    gui_internal_menu_render(this);
}
