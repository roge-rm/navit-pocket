/* All file names come from this installation's tracks directory. */
#include <wchar.h>

static WCHAR *track_path(const WCHAR *name) {
    WCHAR *path = g_new(WCHAR, MAX_PATH);
    char *base = navit_get_user_data_directory(1);
    if (!base || mbstowcs(path, base, MAX_PATH) >= MAX_PATH
        || wcslen(path) + 8 + wcslen(name) >= MAX_PATH) {
        g_free(path);
        return NULL;
    }
    wcscat(path, L"\\tracks");
    if (*name == L'*')
        CreateDirectoryW(path, NULL);
    wcscat(path, L"\\");
    wcscat(path, name);
    return path;
}

static FILE *track_create(void) {
    SYSTEMTIME now;
    int i;
    GetLocalTime(&now);
    for (i = 0; i < 100; i++) {
        WCHAR name[48], *path;
        FILE *file;
        HANDLE handle;
        wsprintfW(name, L"%04d-%02d-%02d %02d%02d%02d-%02d.gpx", now.wYear, now.wMonth,
                  now.wDay, now.wHour, now.wMinute, now.wSecond, i);
        path = track_path(name);
        if (!path)
            return NULL;
        handle = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
        if (handle == INVALID_HANDLE_VALUE) {
            DWORD error = GetLastError();
            g_free(path);
            if (error == ERROR_FILE_EXISTS || error == ERROR_ALREADY_EXISTS)
                continue;
            return NULL;
        }
        CloseHandle(handle);
        file = _wfopen(path, L"r+b");
        if (!file)
            DeleteFileW(path);
        g_free(path);
        return file;
    }
    return NULL;
}

enum track_action { TRACK_RECORD, TRACK_STOP, TRACK_PLAY };

static void track_click(struct gui_priv *this, struct widget *button, void *data) {
    struct attr vehicle;
    int ok = 0;
    if (navit_get_attr(this->nav, attr_vehicle, &vehicle, NULL)) {
        struct vehicle *v = vehicle.u.vehicle;
        if (button->datai == TRACK_STOP)
            ok = vehicle_track_stop(v);
        else if (vehicle_track_state(v) != POCKET_RECORDING && vehicle_track_state(v) != POCKET_PLAYING) {
            FILE *file = data ? _wfopen(data, L"rb") : track_create();
            ok = file && vehicle_track_start(v, file, button->datai == TRACK_PLAY);
        }
    }
    if (!ok) {
        struct widget *menu = gui_internal_menu(this, _("Tracks"));
        gui_internal_widget_append(menu, gui_internal_label_new(this, button->datai == TRACK_PLAY
            ? _("Cannot read GPX") : _("Cannot save GPX")));
        gui_internal_menu_render(this);
        return;
    }
    gui_internal_prune_menu(this, NULL);
}

static void track_row(struct gui_priv *this, struct widget *table, int action, const char *text, WCHAR *path) {
    struct widget *row = gui_internal_widget_table_row_new(this, gravity_left | flags_fill | orientation_vertical);
    struct widget *button = gui_internal_button_new_with_callback(
        this, NULL, image_new_xs(this, action == TRACK_PLAY ? "gui_arrow_right" : "gui_active"),
        gravity_left_center | orientation_horizontal | flags_fill, track_click, path);
    struct widget *label = gui_internal_label_new(this, text);
    int width = this->root.w - this->icon_xs - 36;
    if (label->w > width) {
        gui_internal_widget_destroy(this, label);
        label = gui_internal_label_new_abbrev(this, text, width);
    }
    button->datai = action;
    button->data_free = g_free;
    button->bl = 5;
    button->spx = 6;
    gui_internal_widget_append(button, label);
    gui_internal_widget_append(row, button);
    gui_internal_widget_append(table, row);
}

static int track_newest_first(const void *a, const void *b) {
    return wcscmp(b, a);
}

static void gui_internal_cmd_pocket_tracks(struct gui_priv *this) {
    struct attr vehicle;
    struct widget *menu = gui_internal_menu(this, _("Tracks"));
    enum pocket_track_state state;
    struct widget *table;
    if (!navit_get_attr(this->nav, attr_vehicle, &vehicle, NULL)) {
        gui_internal_widget_append(menu, gui_internal_label_new(this, _("No serial GPS")));
        gui_internal_menu_render(this);
        return;
    }
    state = vehicle_track_state(vehicle.u.vehicle);
    table = gui_internal_widget_table_new(this, gravity_left_top | flags_fill | flags_expand | orientation_vertical, 1);
    ((struct table_data *)table->data)->min_row_height = 40;
    gui_internal_widget_append(menu, table);
    if (state == POCKET_RECORDING || state == POCKET_PLAYING)
        track_row(this, table, TRACK_STOP, state == POCKET_RECORDING ? _("Stop recording") : _("Stop playback"), NULL);
    else {
        WIN32_FIND_DATAW info;
        WCHAR *search = track_path(L"*.gpx");
        HANDLE find = search ? FindFirstFileW(search, &info) : INVALID_HANDLE_VALUE;
        GList *paths = NULL, *entry;
        g_free(search);
        track_row(this, table, TRACK_RECORD, _("Record track"), NULL);
        if (find != INVALID_HANDLE_VALUE) {
            do {
                WCHAR *path;
                if (!(info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && (path = track_path(info.cFileName)))
                    paths = g_list_prepend(paths, path);
            } while (FindNextFileW(find, &info));
            FindClose(find);
        }
        paths = g_list_sort(paths, track_newest_first);
        for (entry = paths; entry; entry = entry->next) {
            char label[MAX_PATH * 4];
            WCHAR *name = wcsrchr(entry->data, L'\\') + 1;
            if (WideCharToMultiByte(CP_UTF8, 0, name, -1, label, sizeof(label), NULL, NULL)) {
                if (strlen(label) > 4)
                    label[strlen(label)-4] = 0;
                track_row(this, table, TRACK_PLAY, label, entry->data);
            } else
                g_free(entry->data);
        }
        g_list_free(paths);
    }
    gui_internal_menu_render(this);
}
