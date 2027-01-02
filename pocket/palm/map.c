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

/* Tiles are copied in and out of the inflate window, so move words where the ends allow it. */
void *memcpy(void *to, const void *from, size_t n) {
    unsigned char *p = to;
    const unsigned char *q = from;
    if (n >= 16) {
        Word *out;
        while ((Word)p & 3) { *p++ = *q++; n--; }
        out = (Word *)p;
        if (!((Word)q & 3)) {
            const Word *in = (const Word *)q;
            for (; n >= 16; n -= 16, out += 4, in += 4) {
                Word a = in[0], b = in[1], c = in[2], d = in[3];
                out[0] = a; out[1] = b; out[2] = c; out[3] = d;
            }
            q = (const unsigned char *)in;
        } else {
            unsigned low = ((Word)q & 3)*8, high = 32-low;
            const Word *in = (const Word *)(q-((Word)q & 3));
            Word held = *in++;
            for (; n >= 12; n -= 8, out += 2, in += 2) {
                Word a = in[0], b = in[1];
                out[0] = held>>low | a<<high;
                out[1] = a>>low | b<<high;
                held = b;
            }
            q = (const unsigned char *)in-high/8;
        }
        p = (unsigned char *)out;
    }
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

static Line *lineAt(Request *r, Word i) {
    return (Line *)swap(r->cache[i / LINES_PER_BLOCK]) + i % LINES_PER_BLOCK;
}

static int matchName(const char *, const char *);
/* Call MemPtrNew through PACE. Store the pointer in 68K byte order for cleanup. */
static Word storeBlock(Request *);
static int reserveBytes(Request *r, Word *slot, Word size) {
    Word bytes = swap(size);
    if (!*slot && r->allocate)
        *slot = swap(r->allocate(r->emulator,0x013,&bytes,0x10000004UL));
    /* Keep roads and places available if the heap runs short during decoding. */
    if (!*slot && size==BLOCK && r->areas && swap(r->op)==DECODE) {
        *slot=r->areas;
        r->areas=r->areaUsed=0;
    }
    if (!*slot && size<=BLOCK) *slot = storeBlock(r);
    if (!*slot) r->exhausted = 1;
    return *slot != 0;
}

static int reserveBlock(Request *r, Word *slot) {
    return reserveBytes(r,slot,BLOCK);
}

#include "region.inc"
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
#include "icon.inc"

/* Each tile keeps its inflate window and the end of the last block across VFS reads. */
typedef struct {
    z_stream z;
    PlaceState place;
    AreaState area;
    Word first, allocated, checksum, bytes, held;
    Word pos, len, type, coords, sub[14];
    int x, y, u, turn[8];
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

/* Regional routes keep more turn rules in unused road blocks. */
static void linkTurns(Request *r) {
    int i;
    if (r->regional && r->turns)
        for (i=0; i<3; i++) ((Turns *)swap(r->turns))->extra[i] = r->cache[REGIONAL_BLOCKS+i];
}

#include "records.inc"

static int consume(Request *r, Stream *s, Word size) {
    Byte *out = (Byte *)swap(r->tile);
    Word *words = (Word *)out, n, used = 0;
    Load l;
    Kit *kit = kitOf(r);
    int err = 0;
    if (size > swap(r->size)-s->bytes) return 15;
    s->bytes += size;
    s->checksum = crc32(s->checksum, out+s->held, size);
    size += s->held;
    startLoad(r,&l);
    linkTurns(r);
    n = size>>2;
    while (used < n) {
        Word len = words[used]+1;
        if (s->pos || len > BLOCK/4) {
            /* Only an item longer than the whole buffer is read in parts. */
            used += readWords(r,s,kit,&l,words+used,n-used,&err);
        } else {
            if (len < 3 || len > swap(r->size)/4) return 16;
            if (len > n-used) break;
            err = readRecord(r,s,kit,&l,words+used,len);
            used += len;
        }
        if (err) return err;
        if (r->exhausted) return 1;
    }
    s->held = size-4*used;
    if (used) for (n=0; 4*n<s->held; n++) words[n] = words[used+n];
    r->lines = swap(l.used);
    r->count = swap(l.count);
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
        for (i=0; i<sizeof(*s)/4; i++) ((Word *)s)[i] = 0;
        s->allocated = sizeof(*s);
        z->zalloc = zcalloc;
        z->zfree = zcfree;
        z->opaque = s;
        if (swap(r->method) == 8 && inflateInit2(z, -15) != Z_OK) return 11;
        storeBegin(r);
    }
    z->next_in = (Byte *)swap(r->input);
    z->avail_in = swap(r->packed);
    if (swap(r->method) == 8) {
        int result;
        do {
            z->next_out = out+s->held;
            z->avail_out = BLOCK-s->held;
            PHASE_START();
            result = inflate(z, Z_NO_FLUSH);
            PHASE_END(r,spentInflate);
            if (result != Z_OK && result != Z_STREAM_END) return 40-result;
            err = consume(r, s, BLOCK-s->held-z->avail_out);
            PHASE_END(r,spentRead);
            if (err) return err;
        } while (result != Z_STREAM_END && (z->avail_in || (r->end && !z->avail_out)));
        if (z->avail_in || (result == Z_STREAM_END) != !!r->end) return 13;
        if (r->end) inflateEnd(z);
    } else if (!r->method) {
        while (z->avail_in) {
            Word n = BLOCK-s->held < z->avail_in ? BLOCK-s->held : z->avail_in;
            memcpy(out+s->held,z->next_in,n);
            z->next_in += n;
            z->avail_in -= n;
            err = consume(r, s, n);
            if (err) return err;
        }
    } else return 13;
    if (r->end && (s->pos || s->held || s->bytes != swap(r->size) ||
                   s->checksum != swap(r->crc))) return 14;
    if (r->end) storeEnd(r);
    return r->exhausted;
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
    if (swap(r->op) == FETCH) return fetchTiles(r);
    if (swap(r->op) == ICON) {
        if (r->art) drawArt(r);
        else drawZoom(r);
        return 0;
    }
    view.bits = (Pixel *)swap(r->pixels);
    view.width = swap(r->width);
    view.height = swap(r->height);
    view.dx = swap(r->originX)-swap(r->x);
    view.dy = swap(r->y)-swap(r->originY);
    view.shift = swap(r->shift);
    PHASE_START();
    for (i=0; i<view.width*view.height; i++) view.bits[i] = r->night ? 0x4719 : 0xbdf7;
    PHASE_END(r,spentClear);
    /* Preview can still show the whole path after the overview roads were released. */
    if (!r->regional && view.shift>5) n=0;
    else if (r->areas && r->areaUsed) drawAreas(r,&view);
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
        if (n && !r->indexed) {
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
