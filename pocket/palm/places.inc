/* Read names and access flags as each map item passes through the tile decoder. */
#define ATTR(x) place_attr_##x,
#define ATTR2(value,x) place_attr_##x = value,
#define UNUSED_NAME(line) place_unused_##line,
#define UNUSED_ATTR(line) UNUSED_NAME(line)
#define ATTR_UNUSED UNUSED_ATTR(__LINE__)
enum {
#include "attr_def.h"
};
#undef ATTR
#undef ATTR2
#undef ATTR_UNUSED
#undef UNUSED_ATTR
#undef UNUSED_NAME

typedef struct {
    Word flags, hasFlags, attr, next, key, kind, best;
    long x, y, currentX;
    char label[55], street[55], number[55], town[55], ref[55];
    char *dst;
    unsigned length, prefix, district, population;
} PlaceState;

/* Each 48 KiB block holds 768 records. */
static Place *placeAt(Request *r, Word i) {
    unsigned block = 0;
    while (i >= 768) {
        i -= 768;
        block++;
    }
    return (Place *)swap(r->places[block]) + i;
}

static Word placeDistance(Request *r, long x, long y) {
    Word dx = (Word)x - swap(r->originX), dy = (Word)y - swap(r->originY);
    Word radius = swap(r->radius);
    if (r->regional) {
        dx = (long)dx >> 6;
        dy = (long)dy >> 6;
        radius >>= 6;
    }
    if ((long)dx < 0) dx = 0UL-dx;
    if ((long)dy < 0) dy = 0UL-dy;
    return dx > radius || dy > radius ? ~0UL : dx*dx + dy*dy;
}

static int samePlace(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}

static void addPlace(Request *r, PlaceState *p, Word kind, const char *name) {
    Word count = swap(r->placeCount), hash = kind, i;
    Place *out;
    if (!*name || (swap(r->task) == SEARCH_AREA && matchName(name,r->query) == 3)) return;
    for (i=0; name[i]; i++) hash = hash*33 + (unsigned char)name[i];
    hash &= 8191;
    while (r->scratch.placeHash[hash]) {
        out = placeAt(r,r->scratch.placeHash[hash]-1);
        if (out->kind == kind && samePlace(name,out->name)) {
            long x = swap(out->x), y = swap(out->y);
            /* Keep separate branches of a business. Use the nearest vertex for named streets. */
            if (kind != 2 || (x-p->x >= -32 && x-p->x <= 32 && y-p->y >= -32 && y-p->y <= 32)) {
                if (p->best < placeDistance(r,x,y)) {
                    out->x = swap(p->x);
                    out->y = swap(p->y);
                }
                return;
            }
        }
        hash = (hash+1)&8191;
    }
    /* Leave room for streets and businesses in residential areas. */
    if (r->regional && count >= PER_BLOCK) return;
    if (count >= 6144 || (kind == 3 && count >= 5400)) return;
    if (!(count % PER_BLOCK) && !reserveBlock(r,&r->places[count/PER_BLOCK])) return;
    out = placeAt(r,count);
    out->x = swap(p->x);
    out->y = swap(p->y);
    out->kind = kind;
    for (i=0; i<54 && name[i]; i++) out->name[i] = name[i];
    out->name[i] = 0;
    r->scratch.placeHash[hash] = count+1;
    r->placeCount = swap(count+1);
}

/* Keep only the best town matches. Scores are private to this ARM search. */
static void addTown(Request *r, PlaceState *p, const char *name) {
    Place *list = (Place *)swap(r->places[0]);
    Word i, j, n = swap(r->placeCount), score;
    int rank, dx, dy;
    if (!*name || p->x < -20015087L || p->x > 20015087L ||
        p->y < -20015087L || p->y > 20015087L) return;
    rank = matchName(name,r->query);
    if (rank == 3) return;
    if (!rank && r->query[0]) {
        for (i=0; r->query[i]; i++) {}
        if (!name[i]) rank = -1;
    }
    dx = (p->x-(long)swap(r->x)) >> 13;
    dy = (p->y-(long)swap(r->y)) >> 13;
    score = ((Word)(rank+1)<<28) + dx*dx + dy*dy;
    if (r->townStart) score = 255-p->population;
    if (r->query[0] && p->district) score += 1UL<<27;
    for (i=0; i<n && r->results[i]<=score; i++)
        if ((long)swap(list[i].x)==p->x && (long)swap(list[i].y)==p->y &&
            samePlace(list[i].name,name)) return;
    if (i == RESULTS) return;
    if (n < RESULTS) n++;
    for (j=n-1; j>i; j--) {
        list[j] = list[j-1];
        r->results[j] = r->results[j-1];
    }
    r->results[i] = score;
    list[i].x = swap(p->x);
    list[i].y = swap(p->y);
    list[i].kind = 4;
    for (j=0; j<54 && name[j]; j++) list[i].name[j] = name[j];
    list[i].name[j] = 0;
    r->placeCount = swap(n);
}

static void finishPlace(Request *r, PlaceState *p) {
    if (p->best == ~0UL) return;
    if (swap(r->task) == TOWN_INDEX) {
        addTown(r,p,p->town[0] ? p->town : p->label);
        return;
    }
    if (p->kind == 1) {
        addPlace(r,p,1,p->street[0] ? p->street : p->ref[0] ? p->ref : p->label);
    } else if (p->kind == 4) {
        addPlace(r,p,4,p->town[0] ? p->town : p->label);
    } else {
        if (p->label[0] && !samePlace(p->label,p->number)) addPlace(r,p,2,p->label);
        if (p->number[0] && p->street[0]) {
            unsigned i = 0, j = 0;
            while (i<52 && p->number[i]) i++;
            p->number[i++] = ' ';
            while (i<54 && p->street[j]) p->number[i++] = p->street[j++];
            p->number[i] = 0;
            addPlace(r,p,3,p->number);
        }
    }
}

/* Palm Western uses single-byte Latin letters. Keep UTF-8 state between words. */
static void placeText(PlaceState *p, Word w) {
    unsigned i;
    for (i=0; i<4; i++, w >>= 8) {
        unsigned c = w & 255;
        if (!c || p->length == 54) { p->dst = 0; break; }
        if (c >= 192) { p->prefix = c; continue; }
        if (c >= 128) {
            if (p->prefix == 195) c += 64;
            else if (p->prefix != 194 || c < 160) {
                if (!p->prefix) continue;
                c = '?';
            }
        }
        p->prefix = 0;
        p->dst[p->length++] = c < 32 ? ' ' : c;
        p->dst[p->length] = 0;
    }
}

/* What to look for in an item. Kind stays 0 for those without a place. */
static void placeKind(Request *r, PlaceState *p, Word type) {
    if (!r->places[0]) return;
    if (r->regional && (type < type_town_label_5e4 || type > type_town_label_1e7)) return;
    if (type >= type_town_label && type <= type_district_label_1e7) {
        p->kind = 4;
        p->district = type >= type_district_label;
        p->population = p->district ? 0 : type-type_town_label;
    } else if (swap(r->task) == TOWN_INDEX) return;
    else if ((type >= type_poi_lake && type < type_line) || type == type_poly_airport ||
             type == type_poly_hospital || type == type_poly_park || type == type_poly_building ||
             type == type_poly_university || type == type_poly_college) p->kind = 2;
    else if ((type >= type_street_nopass && type <= type_roundabout) ||
             type == type_street_service || type == type_street_pedestrian ||
             type == type_living_street || type == type_cycleway ||
             type == type_footway || type == type_path) p->kind = 1;
}

static char *placeField(PlaceState *p, Word key) {
    switch (key) {
    case place_attr_label: return p->label;
    case place_attr_house_number: return p->number;
    case place_attr_street_name: return p->street;
    case place_attr_street_name_systematic: return p->ref;
    case place_attr_town_name: case place_attr_district_name: return p->town;
    default: return 0;
    }
}

static void placeWord(Request *r, PlaceState *p, Word pos, Word len, Word type, Word coords, Word w) {
    if (pos == 0) {
        p->flags = p->hasFlags = p->kind = p->key = p->attr = 0;
        p->dst = 0;
        p->best = ~0UL;
        p->street[0] = p->town[0] = p->label[0] = p->number[0] = p->ref[0] = 0;
    } else if (pos == 2) {
        p->next = 3+coords;
        placeKind(r,p,type);
    } else if (pos < 3) return;
    else if (pos < 3+coords) {
        if (!p->kind) return;
        if (pos & 1) p->currentX = w;
        else {
            Word d = swap(r->task) == TOWN_INDEX ? 0 : placeDistance(r,p->currentX,w);
            if (d < p->best) {
                p->best = d;
                p->x = p->currentX;
                p->y = w;
            }
        }
    } else if (pos == p->next) {
        p->attr = pos;
        p->next = w && w < len-pos ? pos+1+w : len;
        p->key = 0;
        p->dst = 0;
    } else if (pos == p->attr+1) {
        p->key = w;
        if (p->best == ~0UL) return;
        p->length = p->prefix = 0;
        p->dst = placeField(p,w);
    } else if (p->key == place_attr_flags && pos == p->attr+2) {
        p->hasFlags = 1;
        p->flags = w;
    } else if (p->dst) placeText(p,w);
    if (pos+1 == len && p->kind) finishPlace(r,p);
}

/* Names are only read once the item is known to reach into the area. */
static void placeRecord(Request *r, const Load *l, PlaceState *p, const Word *w, Word len) {
    Word coords = w[2], pos, end;
    p->kind = 0;
    placeKind(r,p,w[1]);
    if (!p->kind) return;
    p->best = ~0UL;
    for (pos=3; pos<3+coords; pos+=2) {
        int x = w[pos], y = w[pos+1], dx = x-l->cx, dy = y-l->cy;
        Word d;
        if (r->regional) d = placeDistance(r,x,y);
        else {
            if (dx > l->radius || dx < -l->radius || dy > l->radius || dy < -l->radius) continue;
            d = (Word)(dx*dx)+(Word)(dy*dy);
        }
        if (d < p->best) {
            p->best = d;
            p->x = x;
            p->y = y;
        }
    }
    if (p->best == ~0UL) return;
    p->street[0] = p->town[0] = p->label[0] = p->number[0] = p->ref[0] = 0;
    for (; pos+1<len; pos=end) {
        end = w[pos] && w[pos] < len-pos ? pos+1+w[pos] : len;
        p->dst = placeField(p,w[pos+1]);
        p->length = p->prefix = 0;
        for (pos+=2; pos<end && p->dst; pos++) placeText(p,w[pos]);
    }
    finishPlace(r,p);
}
