/* Shared by maptool, Windows CE, Palm OS and Series 80. Strings here are Latin-1.
 * The Palm ARM resource has no C library. The 68k launcher uses 16-bit ints. */
#ifndef POCKET_SEARCH_H
#define POCKET_SEARCH_H

#ifndef NP_FN
#define NP_FN
#endif

static NP_FN int np_fold(unsigned char c) {
    if (c >= 'a' && c <= 'z') return c - 32;
    if (c < 192) return c;
    c &= 223;
    if (c <= 198) return 'A';
    if (c == 199) return 'C';
    if (c <= 203) return 'E';
    if (c <= 207) return 'I';
    if (c == 209) return 'N';
    if (c <= 214 || c == 216) return 'O';
    if (c <= 220) return 'U';
    return 'Y';
}

/* Each long form contracts in place, so input and output can share a buffer. */
static NP_FN int np_abbrev(char *word, int len) {
    const char *p;
    int i;
    if (len < 3) return len;
    switch (*word) {
    case 'A': p = "AVENUE AV AVE AV AUTOROUTE AUT ALLEY ALY "; break;
    case 'B': p = "BOULEVARD BLVD BOUL BLVD "; break;
    case 'C': p = "COURT CT CRESCENT CRES CHEMIN CH CIRCLE CIR CENTRE CTR CENTER CTR "; break;
    case 'D': p = "DRIVE DR "; break;
    case 'E': p = "EAST E EST E "; break;
    case 'H': p = "HIGHWAY HWY "; break;
    case 'L': p = "LANE LN "; break;
    case 'N': p = "NORTH N NORD N NORTHEAST NE NORTHWEST NW "; break;
    case 'O': p = "OUEST W "; break;
    case 'P': p = "PARKWAY PKWY PLACE PL "; break;
    case 'R': p = "ROAD RD ROUTE RTE "; break;
    case 'S': p = "STREET ST SAINT ST SAINTE STE SOUTH S SUD S SOUTHEAST SE SOUTHWEST SW SQUARE SQ "; break;
    case 'T': p = "TRAIL TRL TERRACE TER "; break;
    case 'W': p = "WEST W "; break;
    default: return len;
    }
    while (*p) {
        for (i = 0; i < len && p[i] == word[i]; i++) {}
        if (i == len && p[i] == ' ') {
            p += i + 1;
            for (i = 0; p[i] != ' '; i++) word[i] = p[i];
            return i;
        }
        while (*p++ != ' ') {}
        while (*p++ != ' ') {}
    }
    return len;
}

static NP_FN int np_normalize(char *out, int capacity, const char *s) {
    int n = 0, start = 0, c;
    if (capacity <= 0) return 0;
    do {
        c = np_fold((unsigned char)*s++);
        if (c == '\'') continue;
        if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) {
            if (n == capacity - 1) break;
            out[n++] = (char)c;
        } else if (n > start) {
            n = start + np_abbrev(out + start, n - start);
            if (!c || n == capacity - 1) break;
            out[n++] = ' ';
            start = n;
        }
    } while (c);
    if (n && out[n-1] == ' ') n--;
    out[n] = 0;
    return n;
}

/* Prefixes in the sparse directory ignore spaces, including those in postcodes. */
static NP_FN int np_key(char *out, const char *s) {
    int i, n = 0;
    np_normalize(out, 128, s);
    for (i = 0; out[i]; i++) if (out[i] != ' ') out[n++] = out[i];
    for (i = n; i <= 12; i++) out[i] = 0;
    out[n] = 0;
    return n;
}

static NP_FN int np_digit(char c) {
    return c >= '0' && c <= '9';
}

static NP_FN int np_match(const char *name, const char *query) {
    char a[128], b[128];
    int i, j, rank = 3;
    if (!*query) return 0;
    np_key(a, name);
    if (!np_key(b, query)) return 3;
    while (*query == ' ') query++;
    if (np_digit(*name) && np_digit(*query)) {
        for (i = 0; np_digit(name[i]) && name[i] == query[i]; i++) {}
        if (query[i] && (np_digit(name[i]) || np_digit(query[i]))) return 3;
        if (!query[i] && np_digit(name[i])) return 1;
        /* Extra words can change the street number or the house number. */
        for (j = 0; b[j] && a[j] == b[j]; j++) {}
        if (b[j] || (np_digit(b[j-1]) && np_digit(a[j]))) return 3;
        return 0;
    }
    for (i = 0; a[i]; i++) {
        for (j = 0; b[j] && a[i+j] == b[j]; j++) {}
        if (!b[j]) {
            if (i) return 2;
            if (b[j-1] >= '0' && b[j-1] <= '9' && a[j] >= '0' && a[j] <= '9') return 1;
            return 0;
        }
    }
    /* A place name can include extra words, e.g. Calgary International Airport. */
    np_normalize(a, sizeof(a), name);
    np_normalize(b, sizeof(b), query);
    i = j = 0;
    while (b[j]) {
        int k = 0;
        if (!a[i]) return 3;
        while (b[j+k] && b[j+k] != ' ' && a[i+k] == b[j+k]) k++;
        if (!b[j+k] || b[j+k] == ' ') {
            j += k;
            if (b[j]) j++;
            rank = 1;
        }
        while (a[i] && a[i] != ' ') i++;
        if (a[i]) i++;
    }
    return rank;
}

/* Preserve the spelling for native town searches. A comma takes precedence over a guess. */
static NP_FN int np_split(const char *query, char *place, char *town) {
    int i = 0, n = 0, cut = -1, space = -1, words = 0;
    while (*query == ' ') query++;
    while (query[n] && n < 95) {
        if (query[n] == ',') { cut = n; break; }
        if (query[n] == ' ' && n && query[n-1] != ' ') { space = n; words++; }
        n++;
    }
    if (cut < 0 && words >= 2 && space > 0 && query[space+1]) cut = space;
    if (cut < 0) cut = n;
    while (i < cut) { place[i] = query[i]; i++; }
    while (i && place[i-1] == ' ') i--;
    place[i] = 0;
    while (query[cut] == ' ' || query[cut] == ',') cut++;
    for (i = 0; i < 95 && query[cut+i] && query[cut+i] != ','; i++) town[i] = query[cut+i];
    while (i && town[i-1] == ' ') i--;
    /* Accept a Canadian province and postal code after the town. */
    if (i >= 8 && np_digit(town[i-1]) && np_digit(town[i-3])) {
        int k = i-3;
        if (k && town[k-1] == ' ') k--;
        if (k >= 4 && town[k-4] == ' ' && np_digit(town[k-2]) &&
            !np_digit(town[k-3]) && !np_digit(town[k-1]) && !np_digit(town[i-2])) i = k-4;
    }
    while (i && town[i-1] == ' ') i--;
    if (i >= 4 && town[i-3] == ' ') {
        const char *p = "ABBCMBNBNLNSNTNUONPEQCSKYT";
        while (*p) {
            if (np_fold(town[i-2]) == p[0] && np_fold(town[i-1]) == p[1]) { i -= 3; break; }
            p += 2;
        }
    }
    while (i && town[i-1] == ' ') i--;
    town[i] = 0;
    return place[0] && town[0];
}

#ifndef NP_TEXT_ONLY

/* NPS1 follows the last tile, before the ZIP directory. A fence every 2 KiB
 * holds 12 key bytes and the little-endian offset of the first record. */
typedef struct {
    long x, y;
    int kind;
    char name[96];
    unsigned long score;
} NpHit;
typedef int (*NpRead)(void *, unsigned long, void *, unsigned long);
typedef struct {
    NpHit hits[40];
    unsigned char page[4096];
    char key[128], primary[128], town[128];
    char label[128], locality[128], display[96];
    char place[96], city[96];
    unsigned long base, directory, pages;
    long x, y;
    int count, limit;
    NpRead read;
    void *context;
} NpSearch;

static NP_FN unsigned long np_u32(const unsigned char *p) {
    return p[0] | (unsigned long)p[1]<<8 | (unsigned long)p[2]<<16 | (unsigned long)p[3]<<24;
}

static NP_FN long np_coord(const unsigned char *p) {
    unsigned long n = np_u32(p);
    return n <= 0x7fffffffUL ? (long)n : -1L - (long)(0xffffffffUL - n);
}

static NP_FN int np_compare(const char *a, const char *prefix, int length) {
    while (length-- && *prefix) {
        if (*a != *prefix) return (unsigned char)*a - (unsigned char)*prefix;
        a++;
        prefix++;
    }
    return 0;
}

static NP_FN int np_equal(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}

static NP_FN int np_append(char *dest, int n, const char *src) {
    while (*src && n < 95) dest[n++] = *src++;
    dest[n] = 0;
    return n;
}

/* Prefer a whole name to a prefix, then nearby matches. Ignore repeated segments
 * of the same street but keep branches of a business at different locations. */
static NP_FN void np_insert(NpSearch *w, long x, long y, int kind, int rank) {
    unsigned long dx = x > w->x ? x - w->x : w->x - x;
    unsigned long dy = y > w->y ? y - w->y : w->y - y;
    unsigned long score = ((unsigned long)rank << 27) + (dx > dy ? dx + (dy>>1) : dy + (dx>>1));
    int i, j, at = 0;
    /* Group nearby segments when there is no town tag. Keep distant namesakes. */
    long radius = kind == 1 ? 6000L : 60L;
    NpHit *p;
    if (w->count == w->limit && score >= w->hits[w->limit-1].score) return;
    for (i = 0; i < w->count; i++) {
        p = w->hits + i;
        if (p->kind != kind) continue;
        if ((kind == 1 && (w->locality[0] || w->town[0])) ||
            (x - p->x < radius && p->x - x < radius && y - p->y < radius && p->y - y < radius)) {
            if (!np_equal(p->name, w->display)) {
                if (kind != 1 || w->locality[0]) continue;
                np_key(w->primary, p->name);
                if (!np_equal(w->primary, w->label)) continue;
            }
            if (p->score <= score) return;
            for (j = i; j+1 < w->count; j++) w->hits[j] = w->hits[j+1];
            w->count--;
            break;
        }
    }
    while (at < w->count && w->hits[at].score <= score) at++;
    if (w->count < w->limit) w->count++;
    for (j = w->count-1; j > at; j--) w->hits[j] = w->hits[j-1];
    p = w->hits + at;
    p->x = x;
    p->y = y;
    p->kind = kind;
    p->score = score;
    np_append(p->name, 0, w->display);
}

/* Find the page before the first matching fence. Equal keys can fill several pages. */
static NP_FN int np_page(NpSearch *w, int length, unsigned long *offset) {
    unsigned long lo = 0, hi = w->pages, pos;
    unsigned char fence[16];
    *offset = 0;
    while (lo < hi) {
        unsigned long mid = lo + ((hi - lo) >> 1);
        if (!w->read(w->context, w->base + w->directory + mid*16, fence, 16)) return 0;
        pos = np_u32(fence+12);
        if (pos >= w->directory) return 0;
        if (np_compare((const char *)fence, w->key, length < 12 ? length : 12) < 0) {
            *offset = pos;
            lo = mid+1;
        } else hi = mid;
    }
    return 1;
}

enum { NP_PREFIX, NP_WORDS, NP_TOWN, NP_STREET };

static NP_FN int np_record(NpSearch *w, const unsigned char *p, int length, int mode) {
    const char *text[3];
    int i, j = 10, rank, cmp, kind = p[1];
    long x, y;
    if (kind < 1 || kind > 4) return -1;
    for (i = 0; i < 3; i++) {
        int first = j;
        text[i] = (const char *)p+j;
        while (j < p[0] && p[j]) j++;
        if (j == p[0] || j-first > (i == 0 ? 95 : i == 1 ? 63 : 20)) return -1;
        j++;
    }
    if (j != p[0] || !*text[0]) return -1;
    np_key(w->label, text[0]);
    cmp = np_compare(w->label, w->key, length);
    if (cmp) return cmp < 0 ? 0 : 1;
    rank = np_equal(w->label, w->key) ? 0 : 1;
    if (mode == NP_TOWN && (kind != 4 || rank)) return 0;
    np_key(w->locality, text[1]);
    if (mode == NP_STREET) {
        if (kind != 1 || rank || w->locality[0]) return 0;
    } else if (mode != NP_TOWN && w->town[0] && !np_equal(w->town, w->locality)) return 0;
    if (mode != NP_TOWN && np_digit(*text[0]) && np_digit(*w->place)) {
        for (i = 0; np_digit(text[0][i]) && text[0][i] == w->place[i]; i++) {}
        if (w->place[i] && (np_digit(text[0][i]) || np_digit(w->place[i]))) return 0;
        if (np_digit(text[0][i])) rank = 2;
        else if (np_digit(w->key[length-1]) && np_digit(w->label[length])) return 0;
    }
    if (mode == NP_WORDS && rank) {
        int n = np_match(text[0], w->place);
        if (n == 3) return 0;
        rank = 2;
        /* Prefer Calgary International Airport over Calgary Airport Marriott. */
        if (n == 1) {
            for (i = 0; w->label[i]; i++) {}
            for (j = 0; w->key[j]; j++) {}
            while (i && j && w->label[i-1] == w->key[j-1]) { i--; j--; }
            if (j <= length) rank = 1;
        }
    }
    if (rank == 1 && mode == NP_PREFIX && kind == 2 && !w->town[0]) rank = 2;
    if (rank && kind == 2 && w->town[0]) {
        /* A street abbreviation must not match the start of a business name. */
        int n = np_normalize(w->primary, sizeof(w->primary), w->place);
        if (n >= 3 && (np_equal(w->primary+n-3, " ST") || np_equal(w->primary+n-3, " RD")))
            return 0;
    }
    x = np_coord(p+2);
    y = np_coord(p+6);
    if (x < -20015087L || x > 20015087L || y < -20015087L || y > 20015087L) return -1;
    if (mode == NP_STREET && (x < w->x-36000L || x > w->x+36000L || y < w->y-36000L || y > w->y+36000L))
        return 0;
    i = np_append(w->display, 0, text[0]);
    if (*text[1] && i < 92 && !np_equal(w->label, w->locality)) {
        i = np_append(w->display, i, ", ");
        np_append(w->display, i, text[1]);
    }
    np_insert(w, x, y, kind, rank);
    return 0;
}

static NP_FN int np_scan(NpSearch *w, int length, int mode) {
    unsigned long offset, left;
    int budget = 48;
    if (!length) return 1;
    if (!np_page(w, length, &offset)) return 0;
    while (offset < w->directory && budget--) {
        int i = 0, size;
        left = w->directory - offset;
        size = left > sizeof(w->page) ? sizeof(w->page) : (int)left;
        if (!w->read(w->context, w->base + offset, w->page, size)) return 0;
        while (i < size) {
            int len = w->page[i], result;
            if (len < 14) return 0;
            if (len > size-i) {
                if (left == (unsigned long)size) return 0;
                break;
            }
            result = np_record(w, w->page+i, length, mode);
            if (result) return result > 0;
            i += len;
        }
        offset += i;
    }
    return 1;
}

/* Many street segments have no city tag. Only use an exact street name near
 * an exact town match. Leave the town off the result when it is inferred. */
static NP_FN int np_in_town(NpSearch *w) {
    long x = w->x, y = w->y;
    int len = np_key(w->key, w->place);
    if (!np_scan(w, len, NP_PREFIX)) return 0;
    if (w->count || !w->town[0]) return 1;
    len = np_key(w->key, w->town);
    if (!np_scan(w, len, NP_TOWN)) return 0;
    if (!w->count) return 1;
    w->x = w->hits[0].x;
    w->y = w->hits[0].y;
    w->count = 0;
    len = np_key(w->key, w->place);
    if (!np_scan(w, len, NP_STREET)) return 0;
    w->x = x;
    w->y = y;
    return 1;
}

/* Read only bounded ranges from the active map. A missing or invalid index
 * returns -1 so the caller can use the map's original search data. */
static NP_FN int np_lookup(NpSearch *w, void *context, NpRead read, unsigned long size,
                           const char *query, long x, long y, int limit) {
    unsigned char *tail = w->page;
    unsigned long zip, total;
    int len, i, comma = 0;
    w->count = 0;
    if (size < 98 || !read(context, size-98, tail, 98) || np_u32(tail+76) != 0x06054b50UL ||
        tail[96] || tail[97]) return -1;
    if (np_u32(tail) == 0x06064b50UL && np_u32(tail+56) == 0x07064b50UL) {
        if (np_u32(tail+52)) return -1;
        zip = np_u32(tail+48);
    } else zip = np_u32(tail+92);
    if (zip < 16 || zip > size-22 || !read(context, zip-16, tail, 16) ||
        np_u32(tail) != 0x3153504eUL) return -1;
    total = np_u32(tail+4);
    w->directory = np_u32(tail+8);
    w->pages = np_u32(tail+12);
    if (total > zip || total < 32 || !w->pages || w->directory > total-16 ||
        (total-16-w->directory) & 15 || (total-16-w->directory) >> 4 != w->pages) return -1;
    if (limit < 1 || x < -20015087L || x > 20015087L || y < -20015087L || y > 20015087L) return 0;
    w->base = zip-total;
    w->context = context;
    w->read = read;
    w->limit = limit > 40 ? 40 : limit;
    w->x = x;
    w->y = y;
    w->town[0] = 0;
    for (i = 0; query[i]; i++) if (query[i] == ',') { comma = 1; break; }
    while (*query == ' ') query++;
    np_append(w->place, 0, query);
    if (!comma) {
        len = np_key(w->key, query);
        if (!np_scan(w, len, NP_PREFIX)) return -1;
        if (w->count && w->hits[0].score < (1UL << 27)) return w->count;
    }
    if (np_split(query, w->place, w->city) || (!comma && !w->count)) {
        np_key(w->town, w->city);
        if (w->town[0]) {
            if (!np_in_town(w)) return -1;
        }
        /* Try earlier word boundaries for a town such as Red Deer. */
        if (!comma && !w->count) {
            int attempts = 2;
            while (attempts-- && !w->count) {
                for (i = 0; w->place[i]; i++) {}
                while (i && w->place[i-1] != ' ') i--;
                if (!i) break;
                w->place[i-1] = 0;
                np_key(w->town, query+i);
                if (!np_in_town(w)) return -1;
            }
        }
    }
    if (!w->count || (w->count < w->limit && w->hits[0].score >= (1UL << 27))) {
        if (!comma) {
            np_append(w->place, 0, query);
            w->town[0] = 0;
        }
        len = np_normalize(w->primary, sizeof(w->primary), w->place);
        for (i = 0; i < len && w->primary[i] != ' '; i++) {}
        if (i >= 3 && i < len && !np_digit(w->primary[0])) {
            np_key(w->key, w->place);
            if (!np_scan(w, i, NP_WORDS)) return -1;
        }
    }
    return w->count;
}
#endif
#endif
