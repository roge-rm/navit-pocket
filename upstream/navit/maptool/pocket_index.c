/* Navit Pocket map search. The handheld reads just one range of the sorted names.
 * Merge fixed-size batches on disk so a large region fits on a small computer. */
#include "maptool.h"
#include <stdlib.h>
#include <string.h>
#define NP_FN inline
#define NP_TEXT_ONLY
#include "pocket_search.h"

int pocket_index_enabled;

enum { batch_size = 65536, max_runs = 32, postcode = 5 };
struct entry {
    char key[128];
    unsigned char data[10 + 96 + 64 + 21];
};
struct run {
    FILE *file;
    char suffix[20];
    struct entry first;
};
static struct entry *batch;
static int used, serial;
static struct run *runs[max_runs];

static void put32(unsigned char *p, guint32 n) {
    n = GUINT32_TO_LE(n);
    memcpy(p, &n, 4);
}

static int group_compare(const struct entry *l, const struct entry *r) {
    int diff = strcmp(l->key, r->key);
    if (!diff)
        diff = l->data[1] - r->data[1];
    if (!diff && (l->data[1] == 1 || l->data[1] == postcode)) {
        /* Keep one point per postcode and town, and one per street per 512-unit square. */
        diff = strcmp((char *)l->data + 10 + strlen((char *)l->data + 10) + 1,
                      (char *)r->data + 10 + strlen((char *)r->data + 10) + 1);
        if (l->data[1] == postcode)
            return diff;
        for (int i = 2; !diff && i <= 6; i += 4) {
            guint32 x, y;
            memcpy(&x, l->data + i, 4);
            memcpy(&y, r->data + i, 4);
            diff = (int)(GUINT32_FROM_LE(x) >> 9) - (int)(GUINT32_FROM_LE(y) >> 9);
        }
        return diff;
    }
    return diff ? diff : memcmp(l->data, r->data, MIN(l->data[0], r->data[0]));
}

static int compare(const void *a, const void *b) {
    const struct entry *l = a, *r = b;
    int diff = group_compare(l, r);
    return diff ? diff : memcmp(l->data, r->data, MIN(l->data[0], r->data[0]));
}

static void write_bytes(FILE *f, const void *data, unsigned n) {
    if (fwrite(data, 1, n, f) != n)
        g_error("Cannot write the Pocket search index");
}

static struct run *new_run(void) {
    struct run *r = g_new0(struct run, 1);
    g_snprintf(r->suffix, sizeof(r->suffix), "%d", serial++);
    r->file = tempfile(r->suffix, "search", 1);
    if (!r->file)
        g_error("Cannot open the Pocket search index sort file");
    return r;
}

static void close_run(struct run *r) {
    fclose(r->file);
    tempfile_unlink(r->suffix, "search");
    g_free(r);
}

static void next_entry(struct run *r) {
    struct entry *e = &r->first;
    int n = fgetc(r->file);
    if (n == EOF && feof(r->file)) {
        e->data[0] = 0;
        return;
    }
    if (n < 13 || n > (int)sizeof(e->data) || fread(e->data + 1, 1, n - 1, r->file) != (size_t)n - 1)
        g_error("Cannot read Pocket search records");
    e->data[0] = n;
    np_key(e->key, (char *)e->data + 10);
}

static void begin_run(struct run *r) {
    if (fseek(r->file, 0, SEEK_SET))
        g_error("Cannot rewind Pocket search records");
    next_entry(r);
}

static struct run *merge(struct run *a, struct run *b) {
    struct run *out = new_run();
    while (a->first.data[0] || b->first.data[0]) {
        struct run *src = !b->first.data[0] || (a->first.data[0] && compare(&a->first, &b->first) <= 0) ? a : b;
        write_bytes(out->file, src->first.data, src->first.data[0]);
        next_entry(src);
    }
    close_run(a);
    close_run(b);
    begin_run(out);
    return out;
}

static void flush_batch(void) {
    struct run *r = new_run();
    qsort(batch, used, sizeof(*batch), compare);
    for (int i = 0; i < used; i++)
        if (!i || group_compare(&batch[i - 1], &batch[i]))
            write_bytes(r->file, batch[i].data, batch[i].data[0]);
    used = 0;
    begin_run(r);
    for (int i = 0; i < max_runs; i++) {
        if (!runs[i]) {
            runs[i] = r;
            return;
        }
        r = merge(runs[i], r);
        runs[i] = NULL;
    }
    g_error("Too many Pocket search records");
}

static unsigned latin1(unsigned char *dst, const char *s, unsigned size) {
    unsigned n = 0;
    while (s && *s && n < size) {
        gunichar c = g_utf8_get_char_validated(s, -1);
        if (c == (gunichar)-1 || c == (gunichar)-2) {
            s++;
            continue;
        }
        dst[n++] = c >= 32 && c <= 255 ? c : c == 0x2019 ? 39 : ' ';
        s = g_utf8_next_char(s);
    }
    dst[n] = 0;
    return n + 1;
}

static void add(int kind, struct coord *c, char *label, char *town, char *postal) {
    if (!label || !*label)
        return;
    struct entry e = {0};
    e.data[1] = kind;
    put32(e.data + 2, c->x);
    put32(e.data + 6, c->y);
    unsigned n = 10;
    n += latin1(e.data + n, label, 95);
    n += latin1(e.data + n, town, 63);
    n += latin1(e.data + n, postal, 20);
    e.data[0] = n;
    if (!batch)
        batch = g_new(struct entry, batch_size);
    if (np_key(e.key, (char *)e.data + 10)) {
        batch[used++] = e;
        if (used == batch_size)
            flush_batch();
    }
    if (postal)
        add(postcode, c, postal, town, NULL);
}

void pocket_index_add(struct item_bin *ib) {
    struct coord *c = (struct coord *)(ib + 1);
    enum item_type t = ib->type;
    if (ib->clen < 2 || c->x < -20015087 || c->x > 20015087 || c->y < -20015087 || c->y > 20015087)
        return;
    char *town = item_bin_get_attr(ib, attr_osm_is_in, NULL);
    char *postal = item_bin_get_attr(ib, attr_postal, NULL);
    char *label = item_bin_get_attr(ib, attr_label, NULL);
    char *street = item_bin_get_attr(ib, attr_street_name, NULL);
    char *number = item_bin_get_attr(ib, attr_house_number, NULL);
    if (t >= type_town_label && t <= type_district_label_1e7) {
        town = item_bin_get_attr(ib, attr_town_name, NULL);
        add(4, c, town ? town : item_bin_get_attr(ib, attr_district_name, NULL), NULL,
            item_bin_get_attr(ib, attr_town_postal, NULL));
        return;
    }
    if (street && number) {
        char address[256];
        g_snprintf(address, sizeof(address), "%s %s", number, street);
        add(3, c, address, town, postal);
    }
    if (item_is_street(*ib) || t == type_cycleway) {
        if (!street)
            street = item_bin_get_attr(ib, attr_street_name_systematic, NULL);
        add(1, c, street ? street : label, town, postal);
    } else if ((t >= type_poi_lake && t < type_line) || t == type_poly_airport ||
               t == type_poly_hospital || t == type_poly_park || t == type_poly_building ||
               t == type_poly_university || t == type_poly_college)
        add(2, c, label, town, postal);
}

unsigned pocket_index_write(FILE *output) {
    if (used)
        flush_batch();
    g_free(batch);
    batch = NULL;
    struct run *r = NULL;
    for (int i = 0; i < max_runs; i++) {
        if (runs[i])
            r = r ? merge(r, runs[i]) : runs[i];
        runs[i] = NULL;
    }
    if (!r)
        return 0;
    GByteArray *dir = g_byte_array_new();
    unsigned size = 0, block = 0;
    struct entry prev = {0};
    while (r->first.data[0]) {
        struct entry *e = &r->first;
        if (group_compare(&prev, e)) {
            if (!size || size - block >= 2048) {
                guint32 offset = GUINT32_TO_LE(size);
                g_byte_array_append(dir, (guint8 *)e->key, 12);
                g_byte_array_append(dir, (guint8 *)&offset, 4);
                block = size;
            }
            prev = *e;
            if (e->data[1] == postcode)
                e->data[1] = 2;
            write_bytes(output, e->data, e->data[0]);
            size += e->data[0];
            if (size > G_MAXINT32)
                g_error("Pocket search index exceeds 2 GiB");
        }
        next_entry(r);
    }
    close_run(r);
    unsigned char footer[16] = "NPS1";
    unsigned total = size + dir->len + sizeof(footer);
    put32(footer + 4, total);
    put32(footer + 8, size);
    put32(footer + 12, dir->len / 16);
    write_bytes(output, dir->data, dir->len);
    write_bytes(output, footer, sizeof(footer));
    g_byte_array_free(dir, TRUE);
    fprintf(stderr, "Pocket search index: %u bytes\n", total);
    return total;
}
