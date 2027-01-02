/* Single-field search on the active Windows Mobile map. */
#include "map.h"
#include "mapset.h"
#include "pocket_search.h"

#define POCKET_HITS 20
struct pocket_hit {
    char name[192];
    struct coord point;
    int quality, distance, street;
};

struct pocket_find {
    struct widget *table, *input;
    struct map *map;
    struct map_rect *rect;
    struct map_selection *area;
    struct coord centre;
    char query[96], place[96], town[96];
    int count, local, in_town;
    struct pocket_hit hits[POCKET_HITS];
};

static void pocket_find_end(struct gui_priv *this) {
    struct pocket_find *s = this->find;
    if (!s)
        return;
    if (s->rect)
        map_rect_destroy(s->rect);
    if (s->area)
        map_selection_destroy(s->area);
    g_free(s);
    this->find = NULL;
}

static void pocket_find_guided(struct gui_priv *this, struct widget *button, void *data) {
    gui_internal_search(this, _("Town"), "Town", 1);
}

static void pocket_find_choose(struct gui_priv *this, struct widget *button, void *data) {
    struct widget *input = data;
    pocket_recent_save("Address", input->text);
    gui_internal_cmd_position(this, button, (void *)8);
}

static void pocket_find_row(struct gui_priv *this, const char *name, int x, int y) {
    struct widget *row = gui_internal_widget_table_row_new(this, gravity_left | orientation_horizontal | flags_fill);
    struct widget *button = gui_internal_button_new_with_callback(
        this, NULL, NULL, gravity_left_center | orientation_horizontal | flags_fill, pocket_find_choose, this->find->input);
    button->name = g_strdup(name);
    button->c.pro = projection_mg;
    button->c.x = x;
    button->c.y = y;
    button->bl = 5;
    gui_internal_widget_append(button, pocket_place_label(this, name, this->root.w - 20));
    gui_internal_widget_append(row, button);
    gui_internal_widget_append(this->find->table, row);
}

static void pocket_find_notice(struct gui_priv *this, const char *text) {
    struct widget *row = gui_internal_widget_table_row_new(this, gravity_left | orientation_horizontal | flags_fill);
    gui_internal_widget_append(row, gui_internal_label_new(this, text));
    gui_internal_widget_append(this->find->table, row);
}

static void pocket_latin(char *dst, int size, const char *src) {
    while (src && *src && --size > 0) {
        gunichar c = g_utf8_get_char_validated(src, -1);
        if (c == (gunichar)-1 || c == (gunichar)-2)
            break;
        *dst++ = c < 256 ? c : c == 0x2019 ? 39 : ' ';
        src = g_utf8_next_char(src);
    }
    *dst = 0;
}

static char *pocket_utf8(const char *text) {
    char *result = g_malloc(strlen(text) * 2 + 1), *p = result;
    while (*text)
        p += g_unichar_to_utf8((unsigned char)*text++, p);
    *p = 0;
    return result;
}

static int pocket_index_read(void *ctx, unsigned long at, void *buf, unsigned long size) {
    FILE *f = ctx;
    return !fseek(f, at, SEEK_SET) && fread(buf, 1, size, f) == size;
}

static int pocket_index(struct gui_priv *this) {
    struct pocket_find *s = this->find;
    struct attr data;
    char *path;
    FILE *f;
    int count = -1;
    long size;
    if (!map_get_attr(s->map, attr_data, &data, NULL))
        return -1;
    path = !strncmp(data.u.str, "$NAVIT_SHAREDIR/", sizeof("$NAVIT_SHAREDIR/") - 1) ?
        g_strconcat(getenv("NAVIT_SHAREDIR"), data.u.str + strlen("$NAVIT_SHAREDIR"), NULL) : g_strdup(data.u.str);
    g_strdelimit(path, "/", '\\');
    f = fopen(path, "rb");
    g_free(path);
    if (!f)
        return -1;
    if (!fseek(f, 0, SEEK_END) && (size = ftell(f)) > 0) {
        NpSearch *work = g_new0(NpSearch, 1);
        int i;
        count = np_lookup(work, f, pocket_index_read, size, s->query, s->centre.x, s->centre.y, POCKET_HITS);
        if (count > 0)
            gui_internal_widget_table_clear(this, s->table);
        for (i = 0; i < count; i++) {
            char *text = pocket_utf8(work->hits[i].name);
            pocket_find_row(this, text, work->hits[i].x, work->hits[i].y);
            g_free(text);
        }
        g_free(work);
    }
    fclose(f);
    return count;
}

/* Keep the closest segment of each street and separate branches of a business. */
static void pocket_keep(struct pocket_find *s, const char *name, struct coord point, int street, int quality) {
    int i, distance = transform_distance(projection_mg, &s->centre, &point);
    struct pocket_hit *h = s->hits;
    for (i = 0; i < s->count; i++) {
        if (!strcmp(h[i].name, name) && ((street && h[i].street) ||
                (point.x == h[i].point.x && point.y == h[i].point.y))) {
            if (h[i].distance <= distance)
                return;
            s->count--;
            memmove(h+i, h+i+1, (s->count-i)*sizeof(*h));
            break;
        }
    }
    for (i = 0; i < s->count && (h[i].quality < quality ||
         (h[i].quality == quality && h[i].distance <= distance)); i++) {}
    if (i == POCKET_HITS)
        return;
    if (s->count < POCKET_HITS)
        s->count++;
    memmove(h+i+1, h+i, (s->count-i-1)*sizeof(*h));
    g_strlcpy(h[i].name, name, sizeof(h[i].name));
    h[i].point = point;
    h[i].distance = distance;
    h[i].quality = quality;
    h[i].street = street;
}

static void pocket_candidate(struct pocket_find *s, struct item *item) {
    struct attr attr;
    struct coord point;
    int street = item_is_street(*item), quality;
    char name[192], number[48], latin[192];
    const char *query = s->in_town ? s->place : s->query;
    int address = item->type == type_house_number || item->type == type_poly_building;
    if (!street && !item_is_town(*item) && !item_is_poi(*item) && !address)
        return;
    if (!item_coord_get(item, &point, 1) || (s->area && !coord_rect_contains(&s->area->u.c_rect, &point)))
        return;
    if (address || (item_is_poi(*item) && g_ascii_isdigit(*query) && strchr(query, ' '))) {
        if (!item_attr_get(item, attr_house_number, &attr))
            return;
        g_strlcpy(number, attr.u.str, sizeof(number));
        if (g_ascii_isdigit(*query) && strchr(query, ' ') && query[strspn(query, "0123456789")] == ' '
            && (strlen(number) != strspn(query, "0123456789") || strncmp(number, query, strlen(number))))
            return;
        item_attr_rewind(item);
        if (!item_attr_get(item, attr_street_name, &attr))
            return;
        g_snprintf(name, sizeof(name), "%s %s", number, attr.u.str);
    } else {
        if (!item_attr_get(item, attr_label, &attr))
            return;
        g_strlcpy(name, attr.u.str, sizeof(name));
    }
    if (!g_utf8_validate(name, -1, NULL))
        return;
    pocket_latin(latin, sizeof(latin), name);
    quality = np_match(latin, query);
    if (quality == 3) {
        item_attr_rewind(item);
        if (!item_attr_get(item, attr_postal, &attr) && !item_attr_get(item, attr_town_postal, &attr))
            return;
        pocket_latin(latin, sizeof(latin), attr.u.str);
        quality = np_match(latin, s->query);
    }
    if (quality < 3)
        pocket_keep(s, name, point, street, quality);
}

/* Older maps have a town index, but no index of all addresses and places. */
static int pocket_legacy_town(struct pocket_find *s) {
    /* A point outside the world skips submaps and reads just the country directory. */
    struct pcoord outside = {projection_mg, 30000000, 30000000};
    struct map_selection *sel = map_selection_rect_new(&outside, 0, 0);
    struct map_rect *dir = map_rect_new(s->map, sel);
    struct attr id, town = {.type = attr_town_or_district_name};
    struct item *entry, country = {0};
    int found = 0;
    town.u.str = pocket_utf8(s->town);
    while (dir && !found && (entry = map_rect_get_item(dir))) {
        struct map_search *search;
        struct item *result;
        if (entry->type != type_countryindex || !item_attr_get(entry, attr_country_id, &id)
            || !id.u.num || country.id_lo == id.u.num)
            continue;
        country.id_lo = id.u.num;
        search = map_search_new(s->map, &country, &town, 0);
        if (!search)
            continue;
        result = map_search_get_item(search);
        if (result)
            found = item_coord_get(result, &s->centre, 1);
        map_search_destroy(search);
    }
    if (dir)
        map_rect_destroy(dir);
    map_selection_destroy(sel);
    g_free(town.u.str);
    return found;
}

static void pocket_legacy_start(struct gui_priv *this) {
    struct pocket_find *s = this->find;
    struct pcoord centre;
    if (np_split(s->query, s->place, s->town)) {
        s->in_town = pocket_legacy_town(s);
        if (!s->in_town && strchr(s->query, ','))
            return;
    }
    centre.pro = projection_mg;
    centre.x = s->centre.x;
    centre.y = s->centre.y;
    s->area = map_selection_rect_new(&centre, s->in_town ? 36000 : 10000, 18);
    s->rect = map_rect_new(s->map, s->area);
    s->local = 1;
}

static void pocket_find_idle(struct gui_priv *this) {
    struct pocket_find *s = this->find;
    struct widget *table = s->table;
    int i;
    if (!s->rect && s->map) {
        int count = pocket_index(this);
        if (count > 0) {
            s->count = count;
            goto done;
        }
        /* Streets without a town tag can still be found near the town centre. */
        pocket_legacy_start(this);
    }
    /* Yield to the keyboard, Back and the GPS between batches of map items. */
    for (i = 0; s->rect && i < 256; i++) {
        struct item *item = map_rect_get_item(s->rect);
        if (!item) {
            if (!s->count && s->local && !s->in_town) {
                map_rect_destroy(s->rect);
                map_selection_destroy(s->area);
                s->area = NULL;
                s->local = 0;
                s->rect = map_rect_new(s->map, NULL);
                continue;
            }
            break;
        }
        pocket_candidate(s, item);
    }
    if (i == 256)
        return;
    gui_internal_widget_table_clear(this, table);
    for (i = 0; i < s->count; i++)
        pocket_find_row(this, s->hits[i].name, s->hits[i].point.x, s->hits[i].point.y);
done:
    if (!s->count)
        pocket_find_notice(this, _("No matches"));
    gui_internal_search_idle_end(this);
    gui_internal_show_matches(this, table);
}

static void pocket_find_submit(struct gui_priv *this, struct widget *button, void *data) {
    struct widget *input = data;
    struct mapset_handle *maps;
    struct attr type;
    struct pocket_find *s;
    if (!input->text || !*input->text)
        return;
    gui_internal_search_idle_end(this);
    this->find = s = g_new0(struct pocket_find, 1);
    s->input = input;
    s->table = gui_internal_menu_data(this)->search_list;
    s->centre = *transform_get_center(navit_get_trans(this->nav));
    pocket_latin(s->query, sizeof(s->query), input->text);
    maps = mapset_open(navit_get_mapset(this->nav));
    while ((s->map = mapset_next(maps, 1))) {
        if (map_get_attr(s->map, attr_type, &type, NULL) && !strcmp(type.u.str, "binfile"))
            break;
    }
    mapset_close(maps);
    gui_internal_widget_table_clear(this, s->table);
    pocket_find_notice(this, _("Searching..."));
    gui_internal_show_matches(this, s->table);
    this->idle_cb = callback_new_1(callback_cast(pocket_find_idle), this);
    this->idle = event_add_idle(50, this->idle_cb);
}

static void pocket_find_repeat(struct gui_priv *this, struct widget *button, void *data) {
    struct widget *input = data;
    g_free(input->text);
    input->text = g_strdup(button->name);
    pocket_find_submit(this, NULL, input);
}
