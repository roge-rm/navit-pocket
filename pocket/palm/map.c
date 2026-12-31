#define PALM_ARM
#include "probe.h"
#include "zlib.h"
#include <string.h>

#define ITEM(x) type_##x,
#define ITEM2(v,x) type_##x = v,
enum {
#include "item_def.h"
};

typedef unsigned long Word;
typedef unsigned short Pixel;
typedef struct {
    short x, y, u, v;
    Pixel colour, layer;
} Line;

static Word swap(Word n) {
#ifdef NP_NATIVE_WORDS
    return n;
#else
    return n >> 24 | ((n >> 8) & 0xff00) | ((n << 8) & 0xff0000) | n << 24;
#endif
}

#ifdef PALM_BENCH
#ifdef NP_NATIVE_WORDS
Word benchClock(void);
#else
/* TimGetTicks through PACE. */
#define benchClock() r->allocate(r->emulator,0x0f7,0,0)
#endif
#endif

void *memcpy(void *to, const void *from, size_t n) {
    unsigned char *p = to;
    const unsigned char *q = from;
    while (n--) *p++ = *q++;
    return to;
}

/* Cost per map unit, proportional to 600 / car profile speed in km/h. */
static unsigned carCost(Word type) {
    if (type == type_highway_land || type == type_street_n_lanes) return 5;
    if (type == type_highway_city || type == type_street_4_land) return 8;
    if (type == type_street_2_land || type == type_street_3_land) return 9;
    if (type == type_street_1_land) return 10;
    if (type == type_street_4_city) return 12;
    if (type == type_street_3_city || type == type_ramp) return 15;
    if (type == type_street_2_city || type == type_track_paved) return 20;
    return 60;
}

#include "region.inc"

static int segment(Request *r, Line *out, int x, int y, int u, int v, Word type) {
    int layer, cx = swap(r->originX), cy = swap(r->originY), radius = swap(r->radius);
    if ((x < cx-radius && u < cx-radius) || (x > cx+radius && u > cx+radius) ||
        (y < cy-radius && v < cy-radius) || (y > cy+radius && v > cy+radius)) return 0;
    if (type == type_aeroway_runway || type == type_aeroway_taxiway)
        layer = type == type_aeroway_runway ? 2 : 0;
    else if ((type >= type_street_0 && type <= type_roundabout) || type == type_street_service)
        layer = (type >= type_street_3_city && type <= type_highway_city) ||
                (type >= type_street_3_land && type <= type_ramp) ? 3 : 1;
    else if (type == type_street_nopass || type == type_street_pedestrian ||
             type == type_living_street || type == type_street_parking_lane ||
             (type >= type_bridleway && type <= type_track_grass) || type == type_path)
        layer = 0;
    else return 0;
    if (!r->task && radius > 5000 && layer < 2) return 0;
    if (r->regional) {
        if (!regionalRoad(r,type,x,y,u,v)) return 0;
        if (x < cx-524288 || x >= cx+524288 || u < cx-524288 || u >= cx+524288 ||
            y <= cy-524288 || y > cy+524288 || v <= cy-524288 || v > cy+524288 ||
            x-u > 46339 || u-x > 46339 || y-v > 46339 || v-y > 46339) return 0;
        out->colour = (((unsigned)(x-cx)>>16)&15) | (((unsigned)(cy-y)>>12)&240)
                    | (((unsigned)(u-cx)>>8)&3840) | (((unsigned)(cy-v)>>4)&61440);
    } else {
        if (x < cx-32767 || x > cx+32767 || u < cx-32767 || u > cx+32767 ||
            y < cy-32767 || y > cy+32767 || v < cy-32767 || v > cy+32767) return 0;
        out->colour = layer == 3 ? (carCost(type)<=10 ? 0xf4c5 : 0xfe0b) :
                      layer == 2 ? 0x52ab : layer == 1 ? 0x8493 : 0xa556;
    }
    out->x = x-cx;
    out->y = cy-y;
    out->u = u-cx;
    out->v = cy-v;
    out->layer = layer | (carCost(type)<<2);
    return 1;
}

static Line *lineAt(Request *r, Word i) {
    return (Line *)swap(r->cache[i / LINES_PER_BLOCK]) + i % LINES_PER_BLOCK;
}

static int matchName(const char *, const char *);
/* Call MemPtrNew through PACE. Store the pointer in 68K byte order for cleanup. */
static int reserveBytes(Request *r, Word *slot, Word size) {
    Word bytes = swap(size);
    if (!*slot && r->allocate)
        *slot = swap(r->allocate(r->emulator,0x013,&bytes,0x10000004UL));
    /* Keep roads and places available if the heap runs short during decoding. */
    if (!*slot && size==BLOCK && r->areas && swap(r->op)==DECODE) {
        *slot=r->areas;
        r->areas=r->areaUsed=0;
    }
    if (!*slot) r->exhausted = 1;
    return *slot != 0;
}

static int reserveBlock(Request *r, Word *slot) {
    return reserveBytes(r,slot,BLOCK);
}

#include "places.inc"
#include "distance.inc"
#include "guide.inc"
#include "route.inc"
#include "access.inc"
#include "find.inc"

typedef struct {
    Pixel *bits;
    int width, height, dx, dy, shift;
} View;

#include "areas.inc"

/* Each tile keeps its inflate window and partial record across VFS reads. */
typedef struct {
    z_stream z;
    PlaceState place;
    AreaState area;
    Word first;
    int turn[8];
    Word allocated, checksum, bytes, partial, shift;
    Word pos, len, type, coords, sub[14];
    int x, y, u;
} Stream;

voidpf zcalloc(voidpf opaque, uInt n, uInt size) {
    Stream *s = opaque;
    Byte *p = (Byte *)s + s->allocated;
    if (size == 1) size = n;
    else if (n != 1) return 0;
    if (size > BLOCK-s->allocated) return 0;
    s->allocated += (size+3) & ~3UL;
    return p;
}

void zcfree(voidpf opaque, voidpf p) {}

static int consume(Request *r, Stream *s, Byte *buf, Word size) {
    int cx = swap(r->originX), cy = swap(r->originY), radius = swap(r->radius);
    Word used = swap(r->lines), count = swap(r->count);
    if (r->regional && r->turns) {
        int i;
        Turns *t = (Turns *)swap(r->turns);
        for (i=0; i<3; i++) t->extra[i] = r->cache[REGIONAL_BLOCKS+i];
    }
    if (size > swap(r->size)-s->bytes) return 15;
    s->bytes += size;
    s->checksum = crc32(s->checksum, buf, size);
    while (size) {
        Word w;
        if (!s->shift && size >= 4 && !((Word)buf & 3)) {
            w = *(Word *)buf;
            buf += 4;
            size -= 4;
        } else {
            s->partial |= (Word)*buf++ << s->shift;
            size--;
            s->shift += 8;
            if (s->shift < 32) continue;
            w = s->partial;
            s->partial = s->shift = 0;
        }
        if (!s->pos) {
            if (w < 2 || w >= swap(r->size)/4) return 16;
            s->first = used;
            s->len = w+1;
        } else if (s->pos == 1) {
            s->type = w;
        } else if (s->pos == 2) {
            if ((w & 1) || w > s->len-3) return 16;
            s->coords = w;
        } else if (swap(r->task) == TOWN_INDEX || (r->regional && s->type == type_countryindex)) {
            /* Country records point either to town tiles or another directory. */
            PlaceState *p = &s->place;
            if (s->type == type_countryindex && s->pos == p->attr+2 &&
                p->key == place_attr_zipfile_ref) {
                Word i;
                for (i=0; i<count && swap(r->refs[i]) != w; i++) {}
                if (i == count) {
                    if (count == MAX_TILES) return 18;
                    r->refs[count++] = swap(w);
                }
            }
        } else if (s->type == type_submap) {
            if (s->coords != 4 || s->len != 14) return 17;
            s->sub[s->pos] = w;
            if (s->pos == 12 && (!r->regional || (int)(s->sub[9]&65535) <=
                roadDetail(r,s->sub[3],s->sub[4],s->sub[5],s->sub[6])) && (r->task || radius <= 5000 || (s->sub[9] & 0xffff) <= 9) &&
                (int)s->sub[3] <= cx+radius && (int)s->sub[5] >= cx-radius &&
                (int)s->sub[4] <= cy+radius && (int)s->sub[6] >= cy-radius) {
                if (s->sub[11] != 0x20009 || count == MAX_TILES) return 18;
                r->refs[count++] = swap(w);
            }
        } else if ((s->type == type_street_turn_restriction_no ||
                    s->type == type_street_turn_restriction_only) &&
                   (s->coords == 6 || s->coords == 8) && s->pos < 3+s->coords) {
            s->turn[s->pos-3] = w;
            if (s->pos == s->coords+2 && r->turns && (r->task || radius <= 5000)) {
                Word k;
                for (k=0; k<s->coords; k+=2) {
                    if (!r->regional && (s->turn[k] < cx-32767 || s->turn[k] > cx+32767 ||
                        s->turn[k+1] < cy-32767 || s->turn[k+1] > cy+32767)) break;
                    s->turn[k] -= cx;
                    s->turn[k+1] = cy-s->turn[k+1];
                }
                if (k == s->coords && s->turn[k-4] >= -radius && s->turn[k-4] <= radius &&
                    s->turn[k-3] >= -radius && s->turn[k-3] <= radius &&
                    (!r->regional || roadDetail(r,cx+s->turn[k-4],cy-s->turn[k-3],
                                                  cx+s->turn[k-4],cy-s->turn[k-3]) >= 0) &&
                    !recordTurn((Turns *)swap(r->turns),s->turn,k/2,
                                                   s->type == type_street_turn_restriction_only)) return 20;
            }
        } else if (s->type >= type_line && s->type < type_area && s->pos < 3+s->coords) {
            if (s->pos & 1) s->u = w;
            else {
                if (s->pos > 4 && r->cache[0]) {
                    if (used == (r->regional ? REGIONAL_BLOCKS : CACHE_BLOCKS)*LINES_PER_BLOCK) return 19;
                    if (!(used % LINES_PER_BLOCK) && !reserveBlock(r,&r->cache[used / LINES_PER_BLOCK])) return 1;
                    used += segment(r, lineAt(r, used), s->x, s->y, s->u, w, s->type);
                }
                s->x = s->u;
                s->y = w;
            }
        }
        placeWord(r,&s->place,s->pos,s->len,s->type,s->coords,w);
        if (r->areas && s->type>=type_area && (s->pos==2 || (s->pos>2 && s->area.kind)))
            areaWord(r,&s->area,&s->place,s->pos,s->len,s->type,s->coords,w);
        if (r->exhausted) return 1;
        if (++s->pos == s->len) {
            if (used > s->first) {
                Word i, access = roadAccess(s->type,s->place.flags,s->place.hasFlags);
                if (swap(r->task) == ROUTE_AREA && !(access & (256U << swap(r->mode))))
                    used = s->first;
                else for (i=s->first; i<used; i++) lineAt(r,i)->layer |= access;
            }
            s->pos = 0;
        }
    }
    r->lines = swap(used);
    r->count = swap(count);
    return 0;
}

static int decode(Request *r) {
    Stream *s = (Stream *)swap(r->arena);
    z_stream *z = &s->z;
    Byte *out = (Byte *)swap(r->tile);
    int err;
    PHASE_CLOCK
    if (r->begin) {
        Word i;
        for (i=0; i<sizeof(*s); i++) ((Byte *)s)[i] = 0;
        s->allocated = sizeof(*s);
        z->zalloc = zcalloc;
        z->zfree = zcfree;
        z->opaque = s;
        if (swap(r->method) == 8 && inflateInit2(z, -15) != Z_OK) return 11;
    }
    z->next_in = (Byte *)swap(r->input);
    z->avail_in = swap(r->packed);
    if (swap(r->method) == 8) {
        int result;
        do {
            z->next_out = out;
            z->avail_out = BLOCK;
            PHASE_START();
            result = inflate(z, Z_NO_FLUSH);
            PHASE_END(r,spentInflate);
            if (result != Z_OK && result != Z_STREAM_END) return 40-result;
            err = consume(r, s, out, BLOCK-z->avail_out);
            PHASE_END(r,spentRead);
            if (err) return err;
        } while (result != Z_STREAM_END && (z->avail_in || (r->end && !z->avail_out)));
        if (z->avail_in || (result == Z_STREAM_END) != !!r->end) return 13;
        if (r->end) inflateEnd(z);
    } else if (!r->method) {
        err = consume(r, s, z->next_in, z->avail_in);
        if (err) return err;
    } else return 13;
    if (r->end && (s->pos || s->shift || s->bytes != swap(r->size) ||
                   s->checksum != swap(r->crc))) return 14;
    return 0;
}

static void draw(View *view, Line *l, int radius, Pixel ink) {
    int x = ((l->x+view->dx) >> view->shift) + view->width/2;
    int y = ((l->y+view->dy) >> view->shift) + view->height/2;
    int u = ((l->u+view->dx) >> view->shift) + view->width/2;
    int v = ((l->v+view->dy) >> view->shift) + view->height/2;
    int sx = x < u ? 1 : -1, sy = y < v ? 1 : -1;
    int dx = (u-x)*sx, dy = (y-v)*sy, e = dx+dy;
    int lastX=x, lastY=y;
    Pixel colour = ink << 8 | ink >> 8;
    if ((x < -radius && u < -radius) || (x > view->width+radius && u > view->width+radius) ||
        (y < -radius && v < -radius) || (y > view->height+radius && v > view->height+radius)) return;
    /* Only paint the leading edges of overlapping strokes. */
    for (;;) {
        int i, j, twice = 2*e;
        if (!radius) {
            if ((unsigned)x < view->width && (unsigned)y < view->height)
                view->bits[y*view->width+x] = colour;
        } else {
            if (x!=lastX) {
                i=x+sx*radius;
                if ((unsigned)i<view->width)
                    for (j=y-radius;j<=y+radius;j++)
                        if ((unsigned)j<view->height) view->bits[j*view->width+i]=colour;
            }
            if (y!=lastY || x==lastX) {
                int start=y!=lastY ? y+sy*radius : y-radius;
                int end=y!=lastY ? start : y+radius;
                for (j=start;j<=end;j++)
                    if ((unsigned)j<view->height)
                        for (i=x-radius;i<=x+radius;i++)
                            if ((unsigned)i<view->width) view->bits[j*view->width+i]=colour;
            }
            lastX=x; lastY=y;
        }
        if (x == u && y == v) break;
        if (twice >= dy) { e += dy; x += sx; }
        if (twice <= dx) { e += dx; y += sy; }
    }
}

Word entry(void *emulator, Request *r, void *callback) {
    View view;
    Word i, layer, n = swap(r->lines);
    PHASE_CLOCK
    r->emulator = emulator;
    r->allocate = callback;
    r->exhausted = 0;
    if (swap(r->op) == GUIDE) return guidance(r);
    if (swap(r->op) == FIND) return findPlaces(r);
    if (swap(r->op) == ROUTE) return route(r);
    if (swap(r->op) == DECODE) return decode(r);
    view.bits = (Pixel *)swap(r->pixels);
    view.width = swap(r->width);
    view.height = swap(r->height);
    view.dx = swap(r->originX)-swap(r->x);
    view.dy = swap(r->y)-swap(r->originY);
    view.shift = swap(r->shift);
    PHASE_START();
    for (i=0; i<view.width*view.height; i++) view.bits[i] = r->night ? 0x4719 : 0xbdf7;
    PHASE_END(r,spentClear);
    if (r->areas && r->areaUsed) drawAreas(r,&view);
    PHASE_END(r,spentAreas);
    if (r->regional) {
        /* Downshift only for display. Keep full coordinates in the graph. */
        View wide = view;
        wide.dx = wide.dy = 0;
        wide.shift = 0;
        for (i=0; i<n; i++) {
            Road road;
            Line line;
            int x,y,u,v;
            readRoad(r,i,&road);
            x = (road.x+view.dx)>>view.shift;
            y = (road.y+view.dy)>>view.shift;
            u = (road.u+view.dx)>>view.shift;
            v = (road.v+view.dy)>>view.shift;
            if (x < -32767 || x > 32767 || y < -32767 || y > 32767 ||
                u < -32767 || u > 32767 || v < -32767 || v > 32767) continue;
            line.x = x; line.y = y; line.u = u; line.v = v;
            line.layer = 1;
            line.colour = (road.layer & 3) == 3 ? (r->night ? 0xf509 : 0xe4c4) :
                          (r->night ? 0x7492 : 0x9d34);
            draw(&wide,&line,0,line.colour);
        }
    } else {
        int left=-view.dx-((view.width/2+4)<<view.shift);
        int right=-view.dx+((view.width/2+4)<<view.shift);
        int top=-view.dy-((view.height/2+4)<<view.shift);
        int bottom=-view.dy+((view.height/2+4)<<view.shift);
        struct RoadBox *boxes=r->scratch.draw.boxes;
        /* Groups of 128 consecutive segments stay within one line block. */
        if (!r->indexed) {
            for (i=0;i<n;i+=128) {
                struct RoadBox *box=boxes+(i>>7);
                Line *l=lineAt(r,i);
                Word j;
                box->left=box->top=32767;
                box->right=box->bottom=-32767;
                box->layers=0;
                for (j=i;j<n && j<i+128;j++,l++) {
                    if (l->x<box->left) box->left=l->x;
                    if (l->u<box->left) box->left=l->u;
                    if (l->y<box->top) box->top=l->y;
                    if (l->v<box->top) box->top=l->v;
                    if (l->x>box->right) box->right=l->x;
                    if (l->u>box->right) box->right=l->u;
                    if (l->y>box->bottom) box->bottom=l->y;
                    if (l->v>box->bottom) box->bottom=l->v;
                    box->layers|=1<<(l->layer&3);
                }
            }
            r->indexed=1;
        }
        for (layer=0;layer<5;layer++) {
            static const Pixel dark[]={0x3a29,0x532e,0x84d4,0x3925,0xf529};
            int kind=layer==4 ? 3 : layer;
            int radius=layer==2 || (layer==1 && view.shift<=2);
            if (layer>=3) radius=(layer==3 ? 2 : 1)+(view.shift<=3);
            for (i=0;i<n;i+=128) {
                struct RoadBox *box=boxes+(i>>7);
                Line *line;
                Word j;
                if (!(box->layers & (1<<kind)) || box->right<left || box->left>right ||
                    box->bottom<top || box->top>bottom) continue;
                line=lineAt(r,i);
                for (j=i;j<n && j<i+128;j++,line++)
                    if ((line->layer&3)==kind) draw(&view,line,radius,r->night ? dark[layer] : layer==3 ? 0xa426 : line->colour);
            }
        }
    }
    PHASE_END(r,spentRoads);
    if (r->pathCount) {
        Point *path = (Point *)swap(r->path);
        Line leg;
        leg.colour = r->night ? 0x2e9f : 0x0b1b;

        view.shift = 0;
        for (i=1; i<swap(r->pathCount); i++) {
            int x = swap(path[i-1].x)-swap(r->x), y = swap(r->y)-swap(path[i-1].y);
            int u = swap(path[i].x)-swap(r->x), v = swap(r->y)-swap(path[i].y);
            x >>= swap(r->shift); y >>= swap(r->shift);
            u >>= swap(r->shift); v >>= swap(r->shift);
            if (x < -32767 || x > 32767 || y < -32767 || y > 32767 ||
                u < -32767 || u > 32767 || v < -32767 || v > 32767) continue;
            leg.x = x; leg.y = y; leg.u = u; leg.v = v;
            view.dx = view.dy = 0;
            draw(&view,&leg,2,leg.colour);
        }
    }
    PHASE_END(r,spentPath);
    return 0;
}
