/* Small per-field lists shared by address and Nearby searches. */
#include <stdio.h>
#include <string.h>

#define POCKET_RECENT_COUNT 3
struct pocket_recents {
    char value[POCKET_RECENT_COUNT][128];
};

static FILE *pocket_recent_file(const char *field, int write) {
    char *dir = navit_get_user_data_directory(write);
    char *path = dir ? g_strconcat(dir, "/recent-", field, ".txt", NULL) : NULL;
    FILE *file = path ? fopen(path, write ? "wb" : "rb") : NULL;
    g_free(path);
    return file;
}

static int pocket_recent_valid(const char *s) {
    return s && *s && strlen(s) < sizeof(((struct pocket_recents *)0)->value[0])
           && !strpbrk(s, "\r\n\t") && g_utf8_validate(s, -1, NULL);
}

static int pocket_recent_load(const char *field, struct pocket_recents *list) {
    char line[132];
    int n = 0;
    FILE *file = pocket_recent_file(field, 0);
    if (!file)
        return 0;
    while (n < POCKET_RECENT_COUNT && fgets(line, sizeof(line), file)) {
        if (!strchr(line, '\n'))
            break;
        line[strcspn(line, "\r\n")] = 0;
        if (pocket_recent_valid(line))
            strcpy(list->value[n++], line);
    }
    fclose(file);
    return n;
}

/* Only write on selection. A null value clears this field. */
static int pocket_recent_save(const char *field, const char *value) {
    struct pocket_recents list;
    int n = 0, i, written = 0, ok;
    FILE *file;
    if (value) {
        if (!pocket_recent_valid(value))
            return 0;
        n = pocket_recent_load(field, &list);
        if (n && !strcmp(list.value[0], value))
            return 1;
    }
    file = pocket_recent_file(field, 1);
    if (!file)
        return 0;
    if (value) {
        fprintf(file, "%s\n", value);
        for (i = 0; i < n && written < POCKET_RECENT_COUNT - 1; i++) {
            if (strcmp(list.value[i], value)) {
                fprintf(file, "%s\n", list.value[i]);
                written++;
            }
        }
    }
    ok = !ferror(file);
    return !fclose(file) && ok;
}

static void pocket_recent_clear(struct gui_priv *this, struct widget *button, void *data) {
    if (pocket_recent_save(button->name, NULL)) {
        gui_internal_widget_table_clear(this, data);
        gui_internal_menu_render(this);
    }
}

static void pocket_recent_rows(struct gui_priv *this, struct widget *table, struct widget *input,
                               const char *field, void (*select)(struct gui_priv *, struct widget *, void *)) {
    struct pocket_recents list;
    int i, n = pocket_recent_load(field, &list);
    if (!n)
        return;
    for (i = 0; i <= n; i++) {
        struct widget *row = gui_internal_widget_table_row_new(this, gravity_left | orientation_horizontal | flags_fill);
        struct widget *button = gui_internal_button_new_with_callback(
            this, NULL, i < n ? image_new_xs(this, "gui_formerdests") : NULL,
            gravity_left_center | orientation_horizontal | flags_fill,
            i < n ? select : pocket_recent_clear, i < n ? input : table);
        button->name = g_strdup(i < n ? list.value[i] : field);
        button->bl = button->spx = 6;
        gui_internal_widget_append(button, pocket_place_label(this, i < n ? list.value[i] : _("Clear searches"),
                                                             this->root.w - this->icon_xs - 24));
        gui_internal_widget_append(row, button);
        gui_internal_widget_append(table, row);
    }
}
