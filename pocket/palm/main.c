#include <PalmOS.h>
#include <VFSMgr.h>
#include <NotifyMgr.h>
#include <PceNativeCall.h>
#include <PenInputMgr.h>
#include "probe.h"
#include <SerialMgr.h>
#include <BtCommVdrv.h>
#include "gps.inc"

static UInt32 le32(const UInt8 *p) {
    return (UInt32)p[0] | (UInt32)p[1]<<8 | (UInt32)p[2]<<16 | (UInt32)p[3]<<24;
}

static UInt16 le16(const UInt8 *p) {
    return p[0] | p[1]<<8;
}

static NativeFuncType *loadCode(UInt8 **image) {
    MemHandle code = DmGetResource('armc', 1000), table = DmGetResource('npRL', 1000);
    NativeFuncType *entry = NULL;
    if (code && table && (*image = MemPtrNew(MemHandleSize(code)))) {
        UInt16 *offsets = MemHandleLock(table);
        UInt16 i, count = MemHandleSize(table)/2;
        MemMove(*image, MemHandleLock(code), MemHandleSize(code));
        for (i=1; i<count; i++) {
            UInt8 *p = *image + offsets[i];
            UInt32 addr = le32(p) + (UInt32)*image;
            p[0] = addr;
            p[1] = addr>>8;
            p[2] = addr>>16;
            p[3] = addr>>24;
        }
        entry = (NativeFuncType *)(*image + offsets[0]);
        MemHandleUnlock(code);
        MemHandleUnlock(table);
    }
    if (code) DmReleaseResource(code);
    if (table) DmReleaseResource(table);
    return entry;
}

#define BAR 23
enum { idle, pan, minus, plus, centre, menu, back, language, rotate, area, quit, retry,
       settings, search, nearby, favourites, history, trip, stops, keyboard, results, detail,
       savePlace, forget, showPlace, setStart, setEnd, addStop, removeStop, clearRoute,
       earlier, later, changeMode, calculate, prevPage, nextPage, erase, space, submit,
       returnPage, wider, waiting, towns, searchHere, maps, gpsPanel, gpsLink, followGPS,
       lightOption, zoomOption, chooseMode, driveMode, rideMode, walkMode, chooseStop, pickFrom, pickTo, useFix, showRoute, guideNow, keyBase=100, rowBase=200 };

enum { readHome=1, readTowns, locateTown, readyMap };

typedef struct {
    UInt16 count;
    Place entries[16];
} Book;

#ifdef PALM_BENCH
typedef struct { UInt16 id; UInt32 clock, value; } Mark;
#endif

/* Where a tile is on the card, from the ZIP directory. */
typedef struct {
    UInt32 offset, packed, size, crc;
    UInt16 method;
} Tile;

typedef struct {
#ifdef PALM_BENCH
    UInt32 initialFree, lowFree, lowLargest, reads, readBytes, readClock, blitClock;
    Mark *marks;
    Char *feed;
    UInt32 feedSize, feedPos, feedStart, routeTick;
    UInt16 markCount, routes, feeding, pad;
#endif
    /* The spare is the last view, or the one for the other zoom levels. */
    Request *view, *next, *spare, *third;
    NativeFuncType *fn;
    UInt8 *image;
    FileRef file;
    UInt32 position, dir, total, index, offset, left, known, pins, error;
    Tile *tiles;
    Store *store;
    UInt32 storeDir, storeTotal;
    BitmapType *bitmap;
    BitmapTypeV3 *screen;
    FormType *form;
    Coord w, h, downX, downY, dx, dy;
    UInt16 pressed, overview, gpsParent;
    Boolean night, pinned, zoomShown, edgeTap, dragged;
    UInt8 adding;
    Boolean manualStart, reserved[3];
    UInt32 zoomTick;
    BitmapType *icon;
    BitmapTypeV3 *small;
    MemHandle artwork, latitude;
    const long *north;
    UInt16 *icons;
    Boolean french, loaded, done, square;
    UInt16 opened, modeParent, source, offsetRow, stopIndex, count, mode, routeError;
    Place selected, itinerary[8], matches[RESULTS];
    UInt16 matchCount;
    Boolean expanded, menuMap;
    UInt16 mapLoad, seedCount, seedIndex;
    Place seeds[5];
    Char region[49], pending[49];
    Place home, pendingCentre;
    Book saved, recent;
    Point *path;
    UInt32 pathCount, gap, distance, remaining, travelCost;
    Receiver gps;
    UInt16 port, linkError;
    Boolean connected, follow, sleeping, rerouting;
    UInt32 lastPoll, lastFix, progress, cue, ahead, legEnd[8], lastRoute;
    UInt16 missed, nextStop;
    Boolean guidanceOn, pendingGPS;
    UInt16 quiet, idleStop;
    UInt32 touched, painted, regional;
    Int32 readyX, readyY;
    Char query[96], street[96];
    UInt32 searchStep;
    Request a, b;
} App;
typedef char AlignedRequests[(sizeof(App)%4 || sizeof(Request)%4) ? -1 : 1];

/* One code resource holds 32 KB, so these go in a second one. */
#define MORE __attribute__((section("more")))
static void listMaps(App *a) MORE;
static void changeMap(App *a, UInt16 stage, UInt32 err) MORE;
static void navigate(App *a, UInt16 id) MORE;
static Boolean prepareRoute(App *a) MORE;
static void remember(Book *b, UInt16 id, Place *p, Boolean remove) MORE;

/* A quiet load fills the spare in idle time. */
#define loading(a) ((a)->file && !(a)->quiet)

#ifdef PALM_BENCH
static UInt32 sampleHeap(App *a) {
    UInt32 bytes, largest;
    MemHeapFreeBytes(0,&bytes,&largest);
    if (bytes<a->lowFree) a->lowFree=bytes;
    if (largest<a->lowLargest) a->lowLargest=largest;
    return bytes;
}
#define SAMPLE() sampleHeap(a)
#include "bench.inc"
#define MARK(id,value) mark(a,id,value)
#define MARK_STATE(id) markState(a,id)
#define MARK_PHASES() markPhases(a)
#else
#define MARK(id,value) ((void)0)
#define MARK_STATE(id) ((void)0)
#define MARK_PHASES() ((void)0)
#define SAMPLE() ((void)0)
#endif

static Boolean readAt(App *a, UInt32 pos, void *buf, UInt32 len) {
    UInt32 got;
#ifdef PALM_BENCH
    readStart(a,len);
#endif
    if ((pos!=a->position && VFSFileSeek(a->file,vfsOriginBeginning,pos)) ||
        VFSFileRead(a->file,len,buf,&got) || got!=len) return false;
    a->position=pos+len;
#ifdef PALM_BENCH
    readEnd(a);
#endif
    return true;
}

static void trim(Request *r, UInt32 lines) {
    UInt16 i;
    /* The optional geometry is read-only once the view is complete. */
    if (lines && r->areas && r->areaUsed)
        MemPtrResize((void *)r->areas,r->areaUsed*sizeof(Int16));
    else if (r->areas) {
        MemPtrFree((void *)r->areas);
        r->areas=r->areaUsed=0;
    }
    for (i=(lines+LINES_PER_BLOCK-1)/LINES_PER_BLOCK; i<CACHE_BLOCKS; i++) {
        if (r->cache[i]) MemPtrFree((void *)r->cache[i]);
        r->cache[i] = 0;
    }
}

static void trimPlaces(Request *r, UInt32 count) {
    UInt16 i;
    for (i=(count+PER_BLOCK-1)/PER_BLOCK; i<PLACE_BLOCKS; i++) {
        if (r->places[i]) MemPtrFree((void *)r->places[i]);
        r->places[i] = 0;
    }
}

static void freeTurns(Request *r) {
    Turns *t = (Turns *)r->turns;
    if (!t) return;
    /* Only regional routes borrow their extra turn storage from the cache. */
    if (!r->regional && t->extra[0]) MemPtrFree((void *)t->extra[0]);
    MemPtrFree(t);
    r->turns = 0;
}

static void closeMap(App *a) {
    if (a->file) VFSFileClose(a->file);
    a->file = 0;
    a->quiet = false;
    trim(a->next,0);
    trimPlaces(a->next,0);
    freeTurns(a->next);
    a->next->resultCount = 0;
    a->next->task = 0;
    a->next->regional = 0;
    a->next->townStart = 0;
}

static Boolean dropSpare(App *a) {
    Boolean used = a->spare && a->spare->lines;
    if (!a->spare) return false;
    trim(a->spare,0);
    trimPlaces(a->spare,0);
    freeTurns(a->spare);
    a->spare->lines = a->spare->regional = 0;
    return used;
}

/* The route search needs more room than the spare view leaves. */
static void makeRoom(App *a) {
    UInt32 bytes, largest;
    MemHeapFreeBytes(0,&bytes,&largest);
    if (bytes < 2200000UL) dropSpare(a);
}

static FileRef regionFile(UInt16 vol, const Char *name);

/* The store grows into what the area and its graph leave free. Views loaded while driving a
 * long route stay out of it, or they push out the tiles for a reroute. */
static void storeLimit(App *a) {
    UInt32 bytes, largest, keep = a->next->regional ? 2200000UL : 1300000UL;
    UInt16 i, n = 0;
    if (!a->store) return;
    MemHeapFreeBytes(0,&bytes,&largest);
    for (i=0; i<STORE_BLOCKS; i++) if (a->store->blocks[i]) n++;
    if (bytes > keep) n += (bytes-keep)/BLOCK;
    a->store->limit = !a->next->task && a->guidanceOn && a->pathCount && a->regional ? 0 : n > STORE_BLOCKS ? STORE_BLOCKS : n;
}

static void dropStore(App *a) {
    UInt16 i;
    if (!a->store) return;
    for (i=0; i<STORE_BLOCKS; i++) {
        if (a->store->blocks[i]) MemPtrFree((void *)a->store->blocks[i]);
        a->store->blocks[i] = 0;
    }
    a->store->native[0] = 0;
}

/* Kept tiles and the spare view make way when the heap is full. */
static UInt32 grab(App *a, UInt32 size) {
    void *p = MemPtrNew(size);
    if (!p) {
        dropStore(a);
        dropSpare(a);
        p = MemPtrNew(size);
    }
    return (UInt32)p;
}

static UInt32 openMap(App *a) {
    UInt8 h[98];
    UInt32 size, iter = vfsIteratorStart;
    UInt16 vol;
    Request *r = a->next;
    UInt16 i;
    if (!r->task || r->task == ROUTE_AREA) {
        for (i=0; i<CACHE_BLOCKS; i++) {
            if (i && (!r->regional || i<REGIONAL_BLOCKS)) continue;
            r->cache[i] = grab(a,BLOCK);
            if (!r->cache[i]) return 1;
        }
        r->turns = grab(a,sizeof(Turns));
        if (!r->turns) return 1;
        MemSet((void *)r->turns,sizeof(Turns),0);
        if (!r->regional && r->radius <= 6400) {
            Turns *t = (Turns *)r->turns;
            t->extra[0] = grab(a,BLOCK);
            if (!t->extra[0]) return 1;
        }
    }
    r->indexed = 0;
    r->placeCount = 0;
    MemSet(r->scratch.placeHash,sizeof(r->scratch.placeHash),0);
    if (r->task != ROUTE_AREA || r->regional) {
        r->places[0] = grab(a,BLOCK);
        if (!r->places[0]) return 1;
    }
    if (!r->task) r->areas=grab(a,BLOCK);
    SAMPLE();
    while (iter != vfsIteratorStop && !VFSVolumeEnumerate(&vol, &iter)) {
        a->file = regionFile(vol,a->mapLoad ? a->pending : a->region);
        if (a->file) break;
    }
    if (!a->file) return 2;
    a->position = ~0UL;
    if (VFSFileSize(a->file, &size) || size < sizeof(h) || size > 0x7fffffffUL ||
        !readAt(a, size-sizeof(h), h, sizeof(h)) || le32(h) != 0x06064b50 ||
        le32(h+36) || le32(h+52)) return 21;
    a->dir = le32(h+48);
    a->total = le32(h+32);
    if (!a->total || a->dir > size || a->total > (size-a->dir)/72) return 22;
    if (a->store && (a->dir != a->storeDir || a->total != a->storeTotal)) {
        a->store->native[0] = 0;
        a->storeDir = a->dir;
        a->storeTotal = a->total;
    }
    r->mode = a->mode;
    r->slack = !r->task ? 4608 : r->regional ? 4000 : 3616;
    MemSet(r->held,sizeof(r->held),0);
    storeLimit(a);
    r->refs[0] = a->total-1;
    r->count = 1;
    r->lines = a->index = a->left = a->known = 0;
    return 0;
}

/* Read the directory entries of the tiles queued so far. Neighbours share one read. */
static Boolean readDirectory(App *a) {
    Request *r = a->next;
    UInt16 order[32], n = 0, i, j, k;
    UInt8 *page = (UInt8 *)r->tile, *held = (UInt8 *)r->held;
    for (; a->known<r->count; a->known++) a->tiles[a->known].packed = 0;
    for (k=a->index; n<32 && k<r->count; k++) {
        UInt32 id = r->refs[k];
        if (a->tiles[k].packed || (k!=a->index && (held[k>>3] & (1<<(k&7))))) continue;
        if (id >= a->total) return false;
        for (i=n++; i && r->refs[order[i-1]]>id; i--) order[i] = order[i-1];
        order[i] = k;
    }
    for (i=0; i<n; i=j) {
        UInt32 first = r->refs[order[i]], last = first, name = first+1 == a->total ? 5 : 14;
        for (j=i+1; j<n && r->refs[order[j]]<last+16 && r->refs[order[j]]<first+512; j++) {
            last = r->refs[order[j]];
            if (last+1 == a->total) name = 5;
        }
        /* No tile is being inflated here, so its buffer is free. */
        if (!readAt(a, a->dir+first*72, page, (last-first)*72+58+name)) return false;
        for (; i<j; i++) {
            UInt32 id = r->refs[order[i]];
            UInt8 *h = page+(id-first)*72;
            Tile *t = a->tiles+order[i];
            name = order[i] ? 14 : 5;
            if (le32(h) != 0x02014b50 || le16(h+28) != name || le16(h+30) != 12 ||
                le32(h+46+name) != 0x80001 || le32(h+54+name)) return false;
            t->method = le16(h+10);
            t->crc = le32(h+16);
            t->packed = le32(h+20);
            t->size = le32(h+24);
            t->offset = le32(h+50+name);
        }
    }
    return true;
}

/* Yield after each compressed block so pen and display events take priority. */
static UInt32 step(App *a) {
    Request *r = a->next;
    UInt8 *input = (UInt8 *)r->input;
    UInt32 err, size, skip = 0;
    Boolean first = !a->left;
    if (first) {
        Tile *t;
        r->index = a->index;
        if (r->store && r->task == ROUTE_AREA) {
            r->op = FETCH;
            err = PceNativeCall(a->fn, r);
            a->index = r->index;
            if (err || a->index == r->count) return err;
        }
        t = a->tiles+a->index;
        if ((a->index >= a->known || !t->packed) && !readDirectory(a)) return 23;
        a->offset = t->offset;
        a->left = t->packed;
        r->size = t->size;
        r->method = t->method;
        r->crc = t->crc;
        skip = a->index ? 44 : 35;
        if (!a->left || a->left >= a->dir || r->size > 16UL*1024*1024 || (r->size & 3) ||
            a->offset >= a->dir || a->left+skip > a->dir-a->offset) return 24;
        r->op = DECODE;
        r->begin = 1;
    }
    /* End on a card sector so the next read starts on one. */
    size = 12288UL-(a->offset & 511);
    if (size > a->left+skip) size = a->left+skip;
    if (!readAt(a, a->offset, input, size)) return 26;
    if (first) {
        UInt32 extra = le16(input+28);
        if (le32(input) != 0x04034b50 || le16(input+26) != skip-30) return 24;
        /* Map Builder leaves this out, other tools may not. */
        if (extra) {
            if (skip+extra+a->left > a->dir-a->offset) return 25;
            skip += extra;
            size = a->left < 12288UL ? a->left : 12288UL;
            if (!readAt(a, a->offset+skip, input, size)) return 26;
            a->offset += skip;
            skip = 0;
        }
    }
    a->offset += size;
    r->packed = size-skip;
    if (skip) MemMove(input,input+skip,r->packed);
    a->left -= r->packed;
    r->end = !a->left;
    err = PceNativeCall(a->fn, r);
    r->begin = 0;
#ifdef PALM_BENCH
    if (!a->left) SAMPLE();
#endif
    if (!a->left) a->index++;
    return err;
}

static void rounded(Coord x, Coord y, Coord w, Coord h, UInt32 colour, UInt16 radius) {
    RectangleType rect;
    RGBColorType rgb;
    RctSetRectangle(&rect, x, y, w, h);
    rgb.index = 0;
    rgb.r = colour>>16;
    rgb.g = colour>>8;
    rgb.b = colour;
    WinSetBackColorRGB(&rgb, NULL);
    WinSetForeColorRGB(&rgb, NULL);
    WinPaintRectangle(&rect, radius);
}

static void fill(Coord x, Coord y, Coord w, Coord h, UInt32 colour) {
    rounded(x,y,w,h,colour,0);
}

static void text(Coord x, Coord y, const Char *s) {
    UInt16 n = StrLen(s);
    WinPaintChars(s, n, x-FntCharsWidth(s,n)/2, y-FntLineHeight()/2);
}

#include "maps.inc"

#define NAVY 0x102d46UL
#define TEAL 0x006e73UL
#define LANG(en,fr) (a->french ? (fr) : (en))

static const Char *title(App *a, UInt16 id) {
    switch (id) {
    case language: return LANG("Fran\347ais","English");
    case rotate: return LANG("Rotate","Pivoter");
    case area: return a->square ? LANG("Full screen","Plein \351cran") : LANG("Keyboard","Clavier");
    case centre: return LANG("Map centre","Centre");
    case trip: return LANG("Route","Trajet");
    case retry: return LANG("Retry","R\351essayer");
    default: return "Menu";
    }
}

#include "art.inc"
#include "serial.inc"
#include "navigation.inc"

#include "hud.inc"

static void paint(App *a) {
    RGBColorType white = {0,255,255,255};
    Coord y = a->h-BAR;
    UInt32 background=a->night ? 0x182838UL : 0xe4eeefUL;
    MARK_STATE('p');
    WinPushDrawState();
    WinSetTextColorRGB(&white,NULL);
    FntSetFont(boldFont);
    if (a->opened) {
        fill(0,0,a->w,a->h,TEAL);
    } else {
        if (!a->loaded) fill(0,0,a->w,y,background);
        else {
            RectangleType clip;
            RctSetRectangle(&clip,0,0,a->w,y);
            WinSetClip(&clip);
            if (a->dx > 0) fill(0,0,a->dx,y,background);
            if (a->dx < 0) fill(a->w+a->dx,0,-a->dx,y,background);
            if (a->dy > 0) fill(0,0,a->w,a->dy,background);
            if (a->dy < 0) fill(0,y+a->dy,a->w,-a->dy,background);
#ifdef PALM_BENCH
            blitMap(a);
#else
            WinDrawBitmap((BitmapType *)a->screen,a->dx,a->dy);
#endif
            WinResetClip();
        }
        if (a->loaded && !a->dx && !a->dy) {
            markers(a);
            drawGPS(a);
        }
        if (loading(a) || a->error || (a->loaded && !a->view->lines)) {
            const Char *s = loading(a) ? LANG("Loading map...","Chargement...") :
                a->error == 1 ? LANG("Low memory","M\351moire basse") :
                a->error == 2 ? LANG("Map missing","Carte absente") :
                a->error ? LANG("Map error","Erreur de carte") : LANG("No roads","Aucune route");
            fill(0,0,a->w,17,TEAL);
            text(a->w/2,8,s);
        }

    }
    controls(a,true,-1,-1);
    WinPopDrawState();
    MARK_STATE('q');
    a->painted = TimGetTicks();
}

/* Update the tile count now and then. */
static void progress(App *a) {
    if (!a->left && TimGetTicks()-a->painted >= SysTicksPerSecond()/3) paint(a);
}

/* A press only changes the controls. */
static void paintControls(App *a) {
    RGBColorType white = {0,255,255,255};
    MARK_STATE('p');
    WinPushDrawState();
    WinSetTextColorRGB(&white,NULL);
    FntSetFont(boldFont);
    controls(a,true,-1,-1);
    WinPopDrawState();
    MARK_STATE('q');
}

static void render(App *a) {
    Request *r = a->view;
    if (a->loaded) {
        r->width = 2*a->w;
        r->height = 2*(a->h-BAR);
        r->pixels = (UInt32)BmpGetBits(a->bitmap);
        r->path = (UInt32)a->path;
        r->pathCount = a->pathCount;
        r->night = a->night;
        r->op = REDRAW;
        MARK('r',r->shift);
        PceNativeCall(a->fn,r);
        MARK('s',r->shift);
    }
    paint(a);
}

static UInt32 reopen(App *a) MORE;
static UInt32 loadView(App *a, UInt16 shift) MORE;
static Int32 idleView(App *a) MORE;
static void idleDone(App *a, UInt32 err) MORE;

/* Start a load again without the spare view after the heap ran out. */
static UInt32 reopen(App *a) {
    Request *r = a->next;
    UInt32 task = r->task, regional = r->regional, start = r->townStart;
    closeMap(a);
    r->task = task;
    r->regional = regional;
    r->townStart = start;
    return openMap(a);
}

/* Wider than the tile store limit of 6400, with main roads only. */
#define CITY_RADIUS 6800

static Boolean coversAt(App *a, Request *cache, UInt16 shift) {
    Request *v = a->view;
    Int32 dx = v->x-cache->originX, dy = v->y-cache->originY;
    return !cache->regional && (cache->radius == CITY_RADIUS ? shift == 4 : (shift == 5) == (cache->radius > 5000)) &&
        (dx<0 ? -dx : dx) + ((UInt32)a->w<<shift) <= cache->radius &&
        (dy<0 ? -dy : dy) + ((UInt32)(a->h-BAR)<<shift) <= cache->radius;
}

static Boolean covers(App *a, Request *cache) {
    return coversAt(a,cache,a->view->shift);
}

/* Show another view of the map at the same place. */
static void swapView(App *a, Request **other) {
    Request *old = a->view;
    a->view = *other;
    *other = old;
    a->view->x = old->x;
    a->view->y = old->y;
    a->view->shift = old->shift;
}

static UInt32 loadView(App *a, UInt16 shift) {
    Request *v = a->view, *r = a->next;
    r->originX = v->x;
    r->originY = v->y;
    r->radius = shift == 5 ? 8800 : shift <= 3 ? 2000 : 4608;
    return openMap(a);
}

/* Once nothing has been touched for half a second, read the view for the other zoom levels.
 * Returns the ticks left until then, or -1. */
static Int32 idleView(App *a) {
    UInt16 other = a->view->shift == 5 || a->view->radius < 4608 ? 4 : 5;
    UInt32 still = TimGetTicks()-a->touched, delay = SysTicksPerSecond()/2;
    if (!a->spare || !a->loaded || a->file || a->opened == waiting || a->pressed || a->error || a->idleStop ||
        a->next->task || a->mapLoad || a->view->regional || a->view->shift > 5) return -1;
    if (a->spare->lines && coversAt(a,a->spare,other)) return prepareRoute(a) ? 0 : -1;
    if (still < delay) return delay-still;
    if (loadView(a,other)) {
        closeMap(a);
        a->idleStop = true;
        return -1;
    }
    a->quiet = true;
    return 0;
}

/* Keep a finished idle view, or give up until the next normal load. */
static void idleDone(App *a, UInt32 err) {
    Request *r = a->next;
    if (r->task) {
        MARK('j',a->index);
        closeMap(a);
        return;
    }
    if (err || !r->lines) a->idleStop = true;
    else {
        trim(r,r->lines);
        trimPlaces(r,r->placeCount);
        a->next = a->spare;
        a->spare = r;
        MARK('i',r->radius);
    }
    closeMap(a);
    a->next->lines = 0;
}

static void update(App *a) {
    Request *v = a->view, *r = a->next;
    if (a->quiet && r->task && !covers(a,v)) closeMap(a);
    if ((r->task && !a->quiet) || a->mapLoad) { paint(a); return; }
    if (!a->loaded) {
        airport(&a->pendingCentre);
        changeMap(a,readHome,0);
        paint(a);
        return;
    }
    a->error = 0;
    if (v->shift > 5 && (v->regional || a->pathCount)) { closeMap(a); render(a); return; }
    if (a->loaded && covers(a,v)) {
        if (!a->quiet) closeMap(a);
    } else if (a->spare && a->spare->lines && covers(a,a->spare)) {
        closeMap(a);
        swapView(a,&a->spare);
        if (a->spare->regional) dropSpare(a);
    } else {
        if (!a->file || !covers(a,r)) {
            closeMap(a);
            a->error = loadView(a,v->shift);
            if (a->error) closeMap(a);
        }
        a->quiet = a->idleStop = false;
    }
    render(a);
}

static void resize(App *a) {
    RectangleType rect;
    Err err;
    a->menuMap = false;
    WinGetDisplayExtent(&a->w,&a->h);
    RctSetRectangle(&rect,0,0,a->w,a->h);
    WinSetBounds(FrmGetWindowHandle(a->form),&rect);
    WinSetDrawWindow(FrmGetWindowHandle(a->form));
    WinResetClip();
    if (a->pins) a->square = PINGetInputAreaState() == pinInputAreaOpen;
    a->pressed = idle;
    a->dx = a->dy = 0;
    if (a->screen) BmpDelete((BitmapType *)a->screen);
    if (a->bitmap) BmpDelete(a->bitmap);
    a->screen = NULL;
    a->bitmap = BmpCreate(2*a->w,2*(a->h-BAR),16,NULL,&err);
    if (!a->bitmap) {
        dropStore(a);
        dropSpare(a);
        a->bitmap = BmpCreate(2*a->w,2*(a->h-BAR),16,NULL,&err);
    }
    if (a->bitmap) a->screen = BmpCreateBitmapV3(a->bitmap,kDensityDouble,BmpGetBits(a->bitmap),NULL);
    if (!a->screen) { a->error = 1; a->done = true; }
    else update(a);
}

static void action(App *a, UInt16 id) {
    Request *v = a->view;
    /* A direct return from the menu can reuse a stationary map. */
    if (id == back && a->opened == menu && a->menuMap) {
        a->menuMap = a->adding = false;
        a->routeError = 0;
        a->opened = idle;
        paint(a);
        return;
    }
    a->menuMap = id == menu && !a->opened && !a->connected && a->loaded && !loading(a) && !a->error;
    switch (id) {
    case back: a->routeError = 0; a->opened = idle; break;
    case retry: break;
    case lightOption:
        a->night=!a->night;
        PrefSetAppPreferences('rmrf',21,1,&a->night,sizeof(Boolean),true);
        break;
    case zoomOption:
        a->pinned=!a->pinned;
        a->zoomShown=false;
        PrefSetAppPreferences('rmrf',20,1,&a->pinned,sizeof(Boolean),true);
        break;
    case language:
        a->french = !a->french;
        PrefSetAppPreferences('rmrf', 15, 1, &a->french, sizeof(Boolean), true);
        break;
    case rotate:
        SysSetOrientation((SysGetOrientation() & 1) ? sysOrientationLandscape : sysOrientationPortrait);
        break;
    case area:
        a->square = !a->square;
        if (a->square) StatShow();
        else StatHide();
        PINSetInputAreaState(a->square ? pinInputAreaOpen : pinInputAreaClosed);
        break;
    case quit: a->done = true; return;
    case centre:
        a->pendingGPS=a->follow=false;
        a->opened = idle;
        v->x = a->home.x; v->y = a->home.y;
        v->shift = a->home.kind == 4 ? 3 : 4;
        break;
    case plus: revealZoom(a); if (v->shift > 1) v->shift--; break;
    case minus:
        revealZoom(a);
        if (v->shift < (v->regional ? a->overview : 5)) v->shift++;
        break;
    case pan:
        if (!a->dragged && a->dx > -3 && a->dx < 3 && a->dy > -3 && a->dy < 3) {
            a->dx = a->dy = 0;
            if (a->edgeTap) revealZoom(a);
            else selectPoint(a);
            paint(a);
            return;
        }
        a->pendingGPS=a->follow=false;
        revealZoom(a);
        v->x -= (Int32)a->dx*(2L<<v->shift);
        v->y += (Int32)a->dy*(2L<<v->shift);
        if (v->x < -20015087L) v->x = -20015087L;
        if (v->x > 20015087L) v->x = 20015087L;
        if (v->y < -20015087L) v->y = -20015087L;
        if (v->y > 20015087L) v->y = 20015087L;
        a->dx = a->dy = 0;
        break;
    case gpsLink:
        navigate(a,id);
        resize(a);
        return;
    default: navigate(a,id); break;
    }
    if (a->opened) paint(a);
    else { a->adding=false; update(a); }
}

static void pollGPS(App *a) {
    UInt32 n, i, now = TimGetTicks(), rate = SysTicksPerSecond();
    Err err;
    Char buf[384];
    Point old=a->gps.pos;
    Boolean changed=false, wasValid=a->gps.valid;
    if (!a->connected || now-a->lastPoll < rate/20) return;
    a->lastPoll=now;
#ifdef PALM_BENCH
    if (!a->feeding)
#endif
    err=SrmReceiveCheck(a->port,&n);
#ifdef PALM_BENCH
    if (a->feeding) {
        err=n=0;
        changed=benchReceive(a,now);
    }
#endif
    if (!err && n) {
        n=SrmReceive(a->port,buf,n>sizeof(buf)?sizeof(buf):n,0,&err);
        for (i=0;!err && i<n;i++) if (readFix(&a->gps,a->north,buf[i])) {
            a->lastFix=now;
            changed=true;
        }
    }
    if (err) {
        disconnectGPS(a);
        a->linkError=err;
        changed=true;
    }
    if (a->gps.valid && now-a->lastFix >= 4*rate) {
        a->gps.valid=false;
        changed=true;
    }
    if (!a->gps.valid) a->missed=0;
    if (!changed) return;
    if (a->opened==gpsPanel) paint(a);
    else if (!a->opened && a->loaded) {
        if (a->gps.valid && !loading(a) && a->count>1) {
            if (a->pendingGPS) routeFromGPS(a,false);
            else if (a->guidanceOn) trackRoute(a);
        }
        if (wasValid && a->gps.valid && old.x==a->gps.pos.x && old.y==a->gps.pos.y &&
            !a->guidanceOn && !a->opened && !a->error) return;
        if (a->follow && a->gps.valid && !a->opened) {
            a->view->x=a->gps.pos.x;
            a->view->y=a->gps.pos.y;
            update(a);
        } else paint(a);
    }
}

static void readMore(App *a) MORE;
static void readMore(App *a) {
    UInt32 err = step(a);
    /* If local streets fill the view, retry with the main roads at the same zoom. */
    if ((err == 19 || err == 20) && !a->next->task && a->next->radius == 4608) {
        UInt16 quiet = a->quiet;
        a->next->radius = CITY_RADIUS;
        err = reopen(a);
        a->quiet = quiet;
        if (!err) return;
    }
    if (a->quiet) {
        if (err || a->index == a->next->count) idleDone(a,err);
        return;
    }
    a->touched=TimGetTicks();
    if (err == 1 && dropSpare(a) && !(err = reopen(a))) return;
    if (a->mapLoad) {
        if (err || a->index == a->next->count) {
            MARK('l',a->index);
            changeMap(a,a->mapLoad,err);
            render(a);
            MARK_PHASES();
        } else progress(a);
        return;
    }
    if ((err == 19 || err == 20) && a->next->regional == 1) {
        a->next->regional = REGIONAL_TIGHT;
        if (!(err = reopen(a))) return;
    }
    if (a->next->task) {
        if (err || a->index == a->next->count) {
            MARK('l',a->index);
            finishArea(a,err);
            if (!a->opened) update(a);
            else paint(a);
            MARK_PHASES();
        } else progress(a);
        return;
    }
    a->error = err;
    if (a->error || a->index == a->next->count) {
        if (!a->error) {
            Request *old = a->view;
            swapView(a,&a->next);
            trim(a->view,a->view->lines);
            trimPlaces(a->view,a->view->placeCount);
            if (a->routeError == 1) a->routeError = 0;
            if (a->opened == results || a->opened == nearby)
                findLocal(a,a->opened == nearby);
            a->loaded = true;
            /* Zooming back is quicker with the old view at hand. */
            if (a->spare && old->lines && !old->regional && (old->radius==8800) != (a->view->radius==8800)) {
                a->next = a->spare;
                a->spare = old;
            }
        }
        closeMap(a);
        MARK('l',a->error);
        render(a);
        MARK_PHASES();
    }
}

static void eventLoop(App *a) {
    EventType e;
    while (!a->done) {
        Int32 wait;
        if (!a->pressed) pollGPS(a);
        wait=a->connected ? SysTicksPerSecond()/20 : evtWaitForever;
        if (a->zoomShown && !a->pressed && !a->pinned) {
            UInt32 elapsed=TimGetTicks()-a->zoomTick, delay=4UL*SysTicksPerSecond();
            if (elapsed>=delay) {
                a->zoomShown=false;
                if (!a->opened) paint(a);
            } else if (wait<0 || delay-elapsed<(UInt32)wait) wait=delay-elapsed;
        }
        {
            Int32 idleWait=idleView(a);
            if (idleWait>=0 && (wait<0 || idleWait<wait)) wait=idleWait;
        }
#ifdef PALM_BENCH
        routeSaved(a,&wait);
#endif
        EvtGetEvent(&e,a->file && !a->pressed ? 0 : wait);
        if (e.eType==keyDownEvent && e.data.keyDown.chr==vchrPowerOff && a->connected) {
            disconnectGPS(a);
            a->sleeping=true;
        }
        if (e.eType==keyDownEvent && e.data.keyDown.chr==vchrLateWakeup && a->sleeping) {
            a->sleeping=false;
            if ((!a->next->task || a->quiet) && !a->mapLoad) { a->gpsParent=idle; a->opened=gpsPanel; }
            paint(a);
        }
        if (e.eType == appStopEvent) break;
        if (e.eType != nilEvent) a->touched=TimGetTicks();
#ifdef PALM_BENCH
        markEvent(a,&e);
        if (e.eType==keyDownEvent && e.data.keyDown.chr==vchrHard2) { benchRedraw(a); continue; }
#endif
        if (e.eType==keyDownEvent && !a->opened && !a->pressed) {
            UInt16 c=e.data.keyDown.chr;
            if (c==vchrPageUp || c==vchrRockerUp || c==vchrPageDown || c==vchrRockerDown) {
                action(a,c==vchrPageUp || c==vchrRockerUp ? plus : minus);
                continue;
            }
        }
        /* Keep map strokes out of the system Graffiti shortcut handler. */
        if (e.eType != penDownEvent && e.eType != penMoveEvent &&
            e.eType != penUpEvent && SysHandleEvent(&e)) continue;
        if (e.eType == winDisplayChangedEvent) resize(a);
        else if (e.eType == keyDownEvent && a->opened == keyboard) {
            UInt16 c = e.data.keyDown.chr;
            if (c == 8) action(a,erase);
            else if (c == 10 || c == 13) action(a,submit);
            else if (c >= 32 && c <= 255) { append(a,c); paint(a); }
        }
        else if (e.eType == penDownEvent) {
            a->downX = e.screenX;
            a->downY = e.screenY;
            a->pressed = controls(a,false,e.screenX,e.screenY);
            a->dragged=false;
            a->edgeTap=a->pressed==pan && !a->zoomShown && !a->pinned && e.screenX>=a->w-22;
            if (a->edgeTap || a->opened==waiting) {
                if (a->edgeTap) revealZoom(a);
                paint(a);
            } else if (a->pressed!=pan) paintControls(a);
        } else if (e.eType == penMoveEvent && a->pressed == pan) {
            a->dx = e.screenX-a->downX;
            a->dy = e.screenY-a->downY;
            if (a->dx<=-3 || a->dx>=3 || a->dy<=-3 || a->dy>=3) {
                a->dragged=true;
                revealZoom(a);
            }
            paint(a);
        } else if (e.eType == penUpEvent) {
            UInt16 id = a->pressed;
            a->pressed = idle;
            if (id == pan) {
                a->dx = e.data.penUp.end.x-a->downX;
                a->dy = e.data.penUp.end.y-a->downY;
            }
            if (id == pan || (id && id == controls(a,false,e.screenX,e.screenY))) action(a,id);
            else paint(a);
        } else if (e.eType == nilEvent && a->file && !a->pressed) {
            readMore(a);
        } else if (e.eType == frmUpdateEvent || e.eType == winEnterEvent) paint(a);
    }
}

static void release(UInt32 p) {
    if (p) MemPtrFree((void *)p);
}

/* Keep the current trip on screen when the map card is put back. */
static Err mounted(SysNotifyParamType *event) {
    event->handled |= vfsHandledUIAppSwitch;
    return errNone;
}

UInt32 PilotMain(UInt16 cmd, MemPtr params, UInt16 flags) {
    UInt16 len = sizeof(Boolean), input = 0, trigger = 0, rotation = 0, orientation = 0;
    UInt32 visible = 1, previousDepth, colourDepth = 16;
    LocalID db;
    UInt16 card;
    Boolean watching, changedDepth = false;
    App *a;
#ifdef PALM_BENCH
    UInt32 started=TimGetTicks();
#endif
    if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
    a = MemPtrNew(sizeof(App));
    if (!a) return memErrNotEnoughSpace;
    MemSet(a,sizeof(App),0);
#ifdef PALM_BENCH
    a->lowLargest=~0UL;
    a->initialFree=a->lowFree=sampleHeap(a);
#endif
    a->view = &a->a;
    a->next = &a->b;
    a->view->x = AIRPORT_X;
    a->view->y = AIRPORT_Y;
    a->view->shift = 4;
    PrefGetAppPreferences('rmrf',15,&a->french,&len,true);
    len=sizeof(Boolean);
    a->pinned=true;
    PrefGetAppPreferences('rmrf',20,&a->pinned,&len,true);
    len=sizeof(Boolean);
    PrefGetAppPreferences('rmrf',21,&a->night,&len,true);
    restore(a);
    a->path = MemPtrNew(4096UL*(sizeof(Point)+1));
    a->tiles = MemPtrNew(MAX_TILES*sizeof(Tile));
    a->store = MemPtrNew(sizeof(Store));
    if (a->store) MemSet(a->store,sizeof(Store),0);
    a->a.store = a->b.store = (UInt32)a->store;
    a->spare = a->third = MemPtrNew(sizeof(Request));
    if (a->third) {
        MemSet(a->third,sizeof(Request),0);
        a->third->store = (UInt32)a->store;
    }
    a->fn = loadCode(&a->image);
#ifdef PALM_BENCH
    if (!a->fn) goto done;
    launched(a,started);
    if (!a->marks) goto done;
#endif
    a->a.input = a->b.input = (UInt32)MemPtrNew(BLOCK);
    a->a.tile = a->b.tile = (UInt32)MemPtrNew(BLOCK);
    a->a.arena = a->b.arena = (UInt32)MemPtrNew(BLOCK);
    if (a->third) {
        a->third->input = a->a.input;
        a->third->tile = a->a.tile;
        a->third->arena = a->a.arena;
    }
    if (!a->path || !a->tiles || !a->fn || !a->a.input || !a->a.tile || !a->a.arena) goto done;
    a->latitude=DmGetResource('npYt',1000);
    if (!a->latitude || MemHandleSize(a->latitude)!=343UL*sizeof(long)) goto done;
    a->north=MemHandleLock(a->latitude);
    if (!a->north || !loadArt(a)) goto done;
    /* Some launchers use an indexed palette even on a 16-bit screen. */
    if (!WinScreenMode(winScreenModeGet,NULL,NULL,&previousDepth,NULL) && previousDepth < 16)
        changedDepth = !WinScreenMode(winScreenModeSet,NULL,NULL,&colourDepth,NULL);
    a->form = FrmNewForm(1000,NULL,0,0,160,160,false,0,0,0);
    if (!a->form) goto done;
    FrmSetActiveForm(a->form);
    if (!FtrGet(pinCreator,pinFtrAPIVersion,&a->pins)) {
        input = PINGetInputAreaState();
        trigger = PINGetInputTriggerState();
        FrmSetDIAPolicyAttr(a->form,frmDIAPolicyCustom);
        WinSetConstraintsSize(FrmGetWindowHandle(a->form),160,240,240,160,240,240);
        PINSetInputTriggerState(pinInputTriggerEnabled);
        PINSetInputAreaState(pinInputAreaClosed);
        if (a->pins >= pinAPIVersion1_1) {
            orientation = SysGetOrientation();
            rotation = SysGetOrientationTriggerState();
            SysSetOrientationTriggerState(sysOrientationTriggerEnabled);
            StatGetAttribute(statAttrBarVisible,&visible);
            StatHide();
        }
    }
    watching = !SysCurAppDatabase(&card,&db) &&
        !SysNotifyRegister(card,db,sysNotifyVolumeMountedEvent,mounted,sysNotifyNormalPriority,NULL);
    FrmDrawForm(a->form);
    resize(a);
    eventLoop(a);
    if (watching) SysNotifyUnregister(card,db,sysNotifyVolumeMountedEvent,sysNotifyNormalPriority);
    disconnectGPS(a);
    closeMap(a);
    if (a->pins >= pinAPIVersion1_1) {
        if (visible) StatShow();
        else StatHide();
        SysSetOrientation(orientation);
        SysSetOrientationTriggerState(rotation);
    }
    if (a->pins) {
        PINSetInputAreaState(input);
        PINSetInputTriggerState(trigger);
    }
    FrmCloseAllForms();
done:
    if (a->north) MemHandleUnlock(a->latitude);
    if (a->latitude) DmReleaseResource(a->latitude);
    if (a->small) BmpDelete((BitmapType *)a->small);
    if (a->icon) BmpDelete(a->icon);
    if (a->icons) MemHandleUnlock(a->artwork);
    if (a->artwork) DmReleaseResource(a->artwork);
    if (a->screen) BmpDelete((BitmapType *)a->screen);
    if (a->bitmap) BmpDelete(a->bitmap);
    trim(a->view,0);
    trimPlaces(a->view,0);
    freeTurns(a->view);
    if (a->path) MemPtrFree(a->path);
    if (a->tiles) MemPtrFree(a->tiles);
    trim(a->next,0);
    trimPlaces(a->next,0);
    freeTurns(a->next);
    release(a->a.input);
    release(a->a.tile);
    release(a->a.arena);
    release((UInt32)a->image);
    dropSpare(a);
    dropStore(a);
    release((UInt32)a->third);
    if (a->store) MemPtrFree(a->store);
#ifdef PALM_BENCH
    if (a->marks) benchWrite(a);
    release((UInt32)a->marks);
    release((UInt32)a->feed);
#endif
    if (changedDepth) WinScreenMode(winScreenModeSet,NULL,NULL,&previousDepth,NULL);
    if (!a->form || !a->screen) { MemPtrFree(a); return memErrNotEnoughSpace; }
    MemPtrFree(a);
    return 0;
}
