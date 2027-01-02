#include <stddef.h>
#include "engine.h"
#define NP_NATIVE_WORDS
#include "../palm/map.c"

#ifdef PALM_BENCH
#define MARK(id,value) benchMark(id,value)
#else
#define MARK(id,value) ((void)0)
#endif

typedef char Require32Bit[(sizeof(Word)==4 && sizeof(void *)==4) ? 1 : -1];

void *memset(void *to, int value, size_t n) {
    unsigned char *p=to;
    while (n--) *p++=value;
    return to;
}

/* A tile's place in the map file, from its directory entry. */
typedef struct { Word offset, packed, size, crc, method; } Tile;

enum { CloseView, LocalView, WideView, VIEWS };
/* Compressed bytes per read. Idle work handles keys between reads. */
#define STEP 12288UL
#define PIECES 4
/* A view this size fits in most of a large city, and leaves room to pan at the usual zoom. */
#define CITY 2560
#define STOPPED NP_STOPPED
#define CROWDED(err) ((err)==19 || (err)==20)
/* A crowded walking or cycling trip keeps the roads nearest the straight lines between its stops, as
 * many as the route has junctions for. Nothing narrower than this, about 600 m either side in London. */
#define CORRIDOR_ROADS 46000UL
#define NARROWEST 1000

/* From one stop to the next, in map units from the middle of the area with y down. */
typedef struct { long x, y, dx, dy, length; } Leg;

struct Engine {
    void *context;
    void *(*alloc)(Word);
    void (*release)(void *);
    Word fileSize;
    int (*readAt)(void *,Word,void *,Word);
    void (*ahead)(void *,Word,Word);
    int (*pause)(void *);
    Word directory, total;
    /* One finished view of each size, the one on screen and one for the area being read. */
    Request areas[VIEWS+1], *held[VIEWS], *view, *next;
    Store store;
    /* The area being read, and how far along it is. */
    Request *load;
    Word index, known, offset, left;
    Tile tiles[MAX_TILES];
    long bounds[MAX_TILES][4];
    Word asked;
    int mode, idleStop, wide, extendView;
    /* Where a view last had more roads than fit. */
    Point crowded;
    int isCrowded;
    /* The last crowded trip that worked, and the level it took. */
    struct { long left, right, bottom, top; int mode, level; } jam;
    /* How far from its legs a crowded walk keeps roads, or 0, and the roads sorted out so far. */
    Word corridor, sorted;
    Leg legs[7];
    /* Where the tiles for a new route were last read. */
    Point ready;
    Place expanded[RESULTS];
    int expandedCount, nextStop;
    Point path[4096];
    unsigned char weights[4096];
};

static Word le16(const Byte *b) { return b[0] | (Word)b[1]<<8; }
static Word le32(const Byte *b) { return le16(b) | le16(b+2)<<16; }

static void releaseSlots(Engine *e, Word *slots, int n) {
    while (n--) if (slots[n]) {
        e->release((void *)slots[n]);
        slots[n]=0;
    }
}

static void discard(Engine *e, Request *r) {
    Turns *t=(Turns *)r->turns;
    if (e->load==r) e->load=0;
    if (t && !r->regional) releaseSlots(e,t->extra,1);
    releaseSlots(e,&r->turns,1);
    releaseSlots(e,&r->areas,1);
    releaseSlots(e,r->cache,CACHE_BLOCKS);
    releaseSlots(e,r->places,PLACE_BLOCKS);
    r->count=r->lines=r->indexed=r->areaUsed=r->resultCount=r->placeCount=0;
    r->task=r->regional=r->townStart=0;
    memset(r->scratch.placeHash,0,sizeof(r->scratch.placeHash));
}

static int viewOf(Word radius) {
    return radius<=2000 ? CloseView : radius<=5000 ? LocalView : WideView;
}

/* Give up everything that can be read again. Returns whether there was anything. */
static int makeRoom(Engine *e) {
    int i,n=0;
    if (e->load==e->next) discard(e,e->next);
    for (i=0;i<VIEWS;i++) if (e->held[i]!=e->view && e->held[i]->count) {
        discard(e,e->held[i]);
        n=1;
    }
    for (i=0;i<STORE_BLOCKS;i++) if (e->store.blocks[i]) n=1;
    releaseSlots(e,e->store.blocks,STORE_BLOCKS);
    e->store.native[0]=0;
    return n;
}

void npTrim(Engine *e) {
    if (!e) return;
    makeRoom(e);
    /* Read the tiles for a reroute again. */
    e->ready.x=e->ready.y=0;
    e->idleStop=0;
}

void npClose(Engine *e) {
    int i;
    if (e) {
        for (i=0;i<=VIEWS;i++) discard(e,e->areas+i);
        releaseSlots(e,e->store.blocks,STORE_BLOCKS);
        releaseSlots(e,&e->view->input,1);
        releaseSlots(e,&e->view->tile,1);
        releaseSlots(e,&e->view->arena,1);
        e->release(e);
    }
}

Engine *npOpen(void *context, void *(*alloc)(Word), void (*release)(void *),
               int (*readAt)(void *,Word,void *,Word), Word size, long x, long y) {
    Byte h[98];
    Engine *e;
    Request *r;
    int i;
    if (!alloc || !release || !readAt || size<sizeof(h) ||
        !readAt(context,size-sizeof(h),h,sizeof(h)) || le32(h)!=0x06064b50 ||
        le32(h+36) || le32(h+52) || !le32(h+32) || le32(h+48)>size ||
        le32(h+32)>(size-le32(h+48))/72) return 0;
    e=alloc(sizeof(*e));
    if (!e) return 0;
    memset(e,0,sizeof(*e));
    e->context=context;
    e->alloc=alloc;
    e->release=release;
    e->readAt=readAt;
    e->fileSize=size;
    e->directory=le32(h+48);
    e->total=le32(h+32);
    for (i=0;i<VIEWS;i++) e->held[i]=e->areas+i;
    e->next=e->areas+VIEWS;
    r=e->view=e->held[LocalView];
    r->x=x; r->y=y;
    r->path=(Word)e->path;
    r->weights=(Word)e->weights;
    r->input=(Word)alloc(BLOCK);
    r->tile=(Word)alloc(BLOCK);
    r->arena=(Word)alloc(BLOCK);
    if (!r->input || !r->tile || !r->arena) { npClose(e); return 0; }
    return e;
}

void npReadAhead(Engine *e,void (*ahead)(void *,Word,Word)) {
    if (e) e->ahead=ahead;
}

void npPause(Engine *e,int (*pause)(void *)) {
    if (e) e->pause=pause;
}

/* The kept tiles hold the roads of one way of travelling. */
void npMode(Engine *e,int mode) {
    if (e) e->mode=mode;
}

static Word allocateBlock(void *context, Word trap, void *size, Word flags) {
    Engine *e=context;
    (void)trap; (void)flags;
    return (Word)e->alloc(*(Word *)size);
}

static void stop(Engine *e) {
    /* Start over on the tiles for a reroute next time. */
    if (e->load && e->load->task) e->ready.x=e->ready.y=0;
    if (e->load) discard(e,e->load);
}

/* Start reading the area around a point, and no less than least of it where roads are dense.
 * The input, tile and arena blocks serve one load at a time. */
static int begin(Engine *e, Request *r, long x, long y, Word radius, Word least) {
    Word i;
    Turns *t;
    e->load=r;
    r->originX=x; r->originY=y;
    r->radius=e->asked=radius;
    r->least=least;
    r->bounds=e->bounds[0];
    r->input=e->view->input; r->tile=e->view->tile; r->arena=e->view->arena;
    if (!r->task || r->task==ROUTE_AREA) {
        if (r->task || radius<=5000) {
            t=e->alloc(sizeof(*t));
            if (!t) return 1;
            memset(t,0,sizeof(*t));
            r->turns=(Word)t;
            if (!r->regional && (radius<=6400 || e->corridor) && !(t->extra[0]=(Word)e->alloc(BLOCK))) return 1;
        }
        r->cache[0]=(Word)e->alloc(BLOCK);
        if (!r->cache[0]) return 1;
        if (r->regional) for (i=REGIONAL_BLOCKS;i<CACHE_BLOCKS;i++)
            if (!(r->cache[i]=(Word)e->alloc(BLOCK))) return 1;
        r->mode=e->mode;
        /* Kept tiles come in all at once, more than a crowded walk has room for. */
        r->store=e->corridor ? 0 : (Word)&e->store;
        r->slack=!r->task ? 4608 : r->regional ? 4000 : 3616;
        /* Views read along a wide route would push out the tiles for the next one. */
        e->store.limit=r->coarse || (!r->task && e->wide && e->view->pathCount) ? 0 : STORE_BLOCKS;
    }
    if (r->task!=ROUTE_AREA && !(r->places[0]=(Word)e->alloc(BLOCK))) return 1;
    if (!r->task && !(r->areas=(Word)e->alloc(BLOCK))) return 1;
    memset(r->held,0,sizeof(r->held));
    r->refs[0]=e->total-1;
    r->count=1;
    e->index=e->known=e->left=e->sorted=0;
    return 0;
}

static int heldTile(Request *r,Word i) { return ((Byte *)r->held)[i>>3]>>(i&7)&1; }

/* Read the directory entries of the tiles queued so far. Neighbours share one read.
 * Navit ZIP64 tiles have fixed directory slots except for the final index. */
static int directory(Engine *e, Request *r) {
    unsigned short order[32];
    Byte *page=(Byte *)r->tile;
    Word i,j,k,n=0;
    for (;e->known<r->count;e->known++) e->tiles[e->known].packed=0;
    for (k=e->index;n<32 && k<r->count;k++) {
        Word id=r->refs[k];
        if (e->tiles[k].packed || (k!=e->index && heldTile(r,k))) continue;
        if (id>=e->total) return 23;
        for (i=n++;i && r->refs[order[i-1]]>id;i--) order[i]=order[i-1];
        order[i]=k;
    }
    for (i=0;i<n;i=j) {
        Word first=r->refs[order[i]], last=first, name=first+1==e->total ? 5 : 14;
        for (j=i+1;j<n && r->refs[order[j]]<last+16 && r->refs[order[j]]<first+512;j++) {
            last=r->refs[order[j]];
            if (last+1==e->total) name=5;
        }
        /* Nothing is being inflated here, so the tile buffer is free. */
        if (!e->readAt(e->context,e->directory+72*first,page,72*(last-first)+58+name)) return 23;
        for (;i<j;i++) {
            Word id=r->refs[order[i]];
            Byte *h=page+72*(id-first);
            Tile *t=e->tiles+order[i];
            name=order[i] ? 14 : 5;
            if (le32(h)!=0x02014b50 || le16(h+28)!=name || le16(h+30)!=12 ||
                le32(h+46+name)!=0x80001 || le32(h+54+name)) return 23;
            t->method=le16(h+10);
            t->crc=le32(h+16);
            t->packed=le32(h+20);
            t->size=le32(h+24);
            t->offset=le32(h+50+name);
        }
    }
    return 0;
}

static Word pieceSize(Word offset,Word left) {
    /* End on a card sector so the next read starts on one. */
    Word size=STEP-(offset&511);
    return size<left ? size : left;
}

/* Ask for the next pieces while this one is decoded. */
static void announce(Engine *e, Request *r) {
    Word i=e->index, offset=e->offset, left=e->left, size;
    int n;
    for (n=0;n<PIECES;n++) {
        if (!left) {
            do i++; while (i<r->count && heldTile(r,i));
            if (i>=e->known || !e->tiles[i].packed) return;
            offset=e->tiles[i].offset;
            left=e->tiles[i].packed+44;
        }
        size=pieceSize(offset,left);
        e->ahead(e->context,offset,size);
        offset+=size;
        left-=size;
    }
}

static int needDirectory(Engine *e, Request *r) {
    Word i;
    if (e->index>=e->known || !e->tiles[e->index].packed) return 1;
    for (i=e->index+1;e->ahead && i<r->count && i<=e->index+PIECES;i++)
        if (!heldTile(r,i) && (i>=e->known || !e->tiles[i].packed)) return 1;
    return 0;
}

/* Read and decode one piece of the load. It is complete once index reaches the tile count. */
static int step(Engine *e, Request *r, int ahead) {
    Byte *input=(Byte *)r->input;
    Word size,skip=0;
    int err;
    PHASE_CLOCK
    if (!e->left) {
        Tile *t;
        while ((!r->task || e->corridor) && e->index<r->count && heldTile(r,e->index)) e->index++;
        if (e->index==r->count) return 0;
        r->index=e->index;
        if (r->task==ROUTE_AREA && !e->corridor) {
            r->op=FETCH;
            err=entry(e,r,allocateBlock);
            e->index=r->index;
            if (err || e->index==r->count) return err;
        }
        PHASE_START();
        t=e->tiles+e->index;
        if (needDirectory(e,r) && (err=directory(e,r))) return err;
        PHASE_END(r,spentCard);
        e->offset=t->offset;
        e->left=t->packed;
        r->size=t->size;
        r->method=t->method;
        r->crc=t->crc;
        skip=30+(e->index ? 14 : 5);
        if (!e->left || e->left>=e->directory || r->size>16UL*1024*1024 || (r->size&3) ||
            e->offset>=e->directory || e->left+skip>e->directory-e->offset) return 24;
        r->op=DECODE;
        r->begin=1;
    }
    size=pieceSize(e->offset,e->left+skip);
    PHASE_START();
    if (!e->readAt(e->context,e->offset,input,size)) return 26;
    if (skip) {
        Word extra=le16(input+28);
        if (le32(input)!=0x04034b50 || le16(input+26)!=skip-30) return 24;
        /* Map Builder leaves this out, other tools may not. */
        if (extra) {
            if (skip+extra+e->left>e->directory-e->offset) return 25;
            e->offset+=skip+extra;
            skip=0;
            size=e->left<STEP ? e->left : STEP;
            if (!e->readAt(e->context,e->offset,input,size)) return 26;
        }
    }
    PHASE_END(r,spentCard);
    e->offset+=size;
    r->packed=size-skip;
    if (skip) memcpy(input,input+skip,r->packed);
    e->left-=r->packed;
    r->end=!e->left;
    if (ahead && e->ahead) announce(e,r);
    err=entry(e,r,allocateBlock);
    r->begin=0;
    if (!e->left) e->index++;
    return err;
}

static void setLegs(Engine *e, Request *r) {
    Word i;
    for (i=0;i+1<r->pointCount;i++) {
        Leg *a=e->legs+i;
        a->x=r->points[i].x-r->originX;
        a->y=r->originY-r->points[i].y;
        a->dx=r->points[i+1].x-r->points[i].x;
        a->dy=r->points[i].y-r->points[i+1].y;
        if (!a->dx && !a->dy) a->dx=1;
        a->length=spanLength(a->dx,a->dy);
    }
}

/* Whether a shape with these corners may reach into the corridor. */
static int inCorridor(Engine *e, Word legs, const long *x, const long *y, int n) {
    Word i;
    for (i=0;i<legs;i++) {
        Leg *a=e->legs+i;
        long side=e->corridor*a->length, end=side+a->length*a->length;
        int j,left=0,right=0,before=0,after=0;
        for (j=0;j<n;j++) {
            long u=x[j]-a->x, v=y[j]-a->y, along=u*a->dx+v*a->dy, across=v*a->dx-u*a->dy;
            left+=across< -side; right+=across>side;
            before+=along< -side; after+=along>end;
        }
        if (left<n && right<n && before<n && after<n) return 1;
    }
    return 0;
}

/* Keep the roads from a place in the list on that are in the corridor and can be used. */
static void sortRoads(Engine *e, Request *r, Word from) {
    Word i, kept=from, legs=r->pointCount-1;
    for (i=from;i<r->lines;i++) {
        Line *a=lineAt(r,i);
        long x[2],y[2];
        if (!(a->layer & (256U<<r->mode))) continue;
        x[0]=a->x; x[1]=a->u; y[0]=a->y; y[1]=a->v;
        if (!inCorridor(e,legs,x,y,2)) continue;
        if (kept<i) *lineAt(r,kept)=*a;
        kept++;
    }
    r->lines=e->sorted=kept;
}

/* The same for the turn rules, which don't count for walking. */
static void sortTurns(Engine *e, Request *r) {
    Turns *t=(Turns *)r->turns;
    Word i, kept=0;
    memset(t->heads,0,sizeof(t->heads));
    for (i=0;r->mode<2 && i<t->used;i++) {
        Turn *a=ruleAt(t,i),*b;
        long *x=a->x+a->count-2, *y=a->y+a->count-2;
        unsigned slot=turnBucket(*x,*y);
        if (!inCorridor(e,r->pointCount-1,x,y,1)) continue;
        b=ruleAt(t,kept++);
        if (b!=a) *b=*a;
        b->next=t->heads[slot];
        t->heads[slot]=kept;
    }
    t->used=kept;
}

/* After each piece of a crowded walk, leave out what it doesn't need and narrow the corridor until
 * the rest fits. Tiles that no longer reach into it aren't read. */
static int thin(Engine *e, Request *r) {
    Word i;
    sortRoads(e,r,e->sorted);
    while (r->lines>CORRIDOR_ROADS) {
        if (e->corridor==NARROWEST) return 19;
        e->corridor-=e->corridor/8;
        if (e->corridor<NARROWEST) e->corridor=NARROWEST;
        sortRoads(e,r,0);
    }
    if (((Turns *)r->turns)->used>RULE_LIMIT) sortTurns(e,r);
    for (i=e->index+!!e->left;i<r->count;i++) if (!heldTile(r,i)) {
        long *b=e->bounds[i], most=r->radius, x[4], y[4];
        int j;
        for (j=0;j<4;j++) {
            long u=b[j&1 ? 2 : 0]-r->originX, v=r->originY-b[j&2 ? 3 : 1];
            x[j]=u< -most ? -most : u>most ? most : u;
            y[j]=v< -most ? -most : v>most ? most : v;
        }
        if (!inCorridor(e,r->pointCount-1,x,y,4)) ((Byte *)r->held)[i>>3]|=1<<(i&7);
    }
    return 0;
}

static int finish(Engine *e, Request *r) {
    int err=0;
    while (!err && e->index<r->count) {
        err=step(e,r,1);
        if (!err && e->corridor) err=thin(e,r);
        if (!err && e->pause && e->index<r->count && e->pause(e->context)) err=STOPPED;
    }
    if (e->ahead) e->ahead(e->context,0,0);
    if (!err) e->load=0;
    return err;
}

static int loadArea(Engine *e, Request *r, long x, long y, Word radius, Word least) {
    int err=begin(e,r,x,y,radius,least);
    return err ? err : finish(e,r);
}

/* The route, its progress and the place shown stay with the view on screen. */
static void show(Engine *e, Request *r) {
    Request *old=e->view;
    if (r==old) return;
    memcpy(&r->path,&old->path,(Byte *)&r->nearby-(Byte *)&r->path);
    r->x=old->x; r->y=old->y;
    e->view=r;
}

static void noteCrowd(Engine *e, Request *r) {
    e->crowded.x=r->originX;
    e->crowded.y=r->originY;
    e->isCrowded=1;
}

/* Put the finished load in place of the last view of its size. */
static void adopt(Engine *e, int shown) {
    Request *r=e->next, *old;
    int size=viewOf(r->radius);
    if (r->radius<e->asked) noteCrowd(e,r);
    old=e->held[size];
    e->held[size]=r;
    e->next=old;
    if (shown || old==e->view) show(e,r);
    discard(e,old);
}

static int openView(Engine *e, long x, long y, Word radius, Word least) {
    Request *r=e->next;
    int err;
    stop(e);
    err=loadArea(e,r,x,y,radius,least);
    if (err==1) {
        discard(e,r);
        if (makeRoom(e)) err=loadArea(e,r,x,y,radius,least);
    }
    if (CROWDED(err)) noteCrowd(e,r);
    if (err) discard(e,r);
    else adopt(e,1);
    e->idleStop=0;
    return err;
}

/* Try the preferred centre first, then the largest towns in the extract. */
int npCentre(Engine *e,long *x,long *y) {
    Request *r;
    Point seeds[6];
    unsigned i,n=0;
    int err;
    if (!e) return 0;
    err=openView(e,*x,*y,4608,2200);
    if (!err && e->view->lines) return 1;
    if (err==STOPPED) return 0;
    r=e->next;
    r->task=TOWN_INDEX;
    r->townStart=1;
    r->query[0]=0;
    err=loadArea(e,r,*x,*y,0,0);
    if (!err) {
        Place *places=(Place *)r->places[0];
        for (;n<6 && n<r->placeCount;n++) {
            seeds[n].x=places[n].x;
            seeds[n].y=places[n].y;
        }
    }
    discard(e,r);
    /* Town centres are dense. Start with a smaller area, idle time reads the rest. */
    for (i=0;i<n && err!=STOPPED;i++) {
        err=openView(e,seeds[i].x,seeds[i].y,CITY,2200);
        if (!err && e->view->lines) {
            *x=seeds[i].x; *y=seeds[i].y;
            return 1;
        }
    }
    return 0;
}

static long delta(long a,long b) { return a>b ? a-b : b-a; }

static int reach(int w,int h,int shift) { return ((w>h ? w : h)/2+4)<<shift; }
static Word radiusFor(int extent) { return extent<=1800 ? 2000 : extent<=4600 ? 4608 : extent+1024; }

static int inCrowd(Engine *e,long x,long y) {
    return e->isCrowded && delta(x,e->crowded.x)<4608 && delta(y,e->crowded.y)<4608;
}

/* The area to read. Where not all roads fit, the second widest zoom shows the main roads of the widest. */
static Word areaFor(Engine *e,long x,long y,int extent) {
    Word radius=radiusFor(extent);
    if (radius!=4608 || !inCrowd(e,x,y)) return radius;
    if (extent>4000) return 2*extent+1024;
    return extent+576<CITY ? CITY : extent+576;
}

static int covers(Engine *e,Request *r,long x,long y,int extent) {
    return r->count && (r->radius>5000 ? areaFor(e,x,y,extent)>5000 : radiusFor(extent)<=5000) &&
        delta(r->originX,x)+extent<=(long)r->radius && delta(r->originY,y)+extent<=(long)r->radius;
}

static Request *findView(Engine *e,long x,long y,int extent) {
    int i;
    if (covers(e,e->view,x,y,extent)) return e->view;
    for (i=0;i<VIEWS;i++) if (covers(e,e->held[i],x,y,extent)) return e->held[i];
    return 0;
}

/* Centre a new area ahead of a pan, so holding the key runs off it less often. */
static long lead(long at,long old,long room,Word radius) {
    long moved=at-old;
    if (moved>(long)radius || moved< -(long)radius) return at;
    return at+(moved>room/2 ? room/2 : moved< -room/2 ? -room/2 : 0);
}

/* How far an area has to reach to show a map that isn't at its centre. */
static Word leastFor(long x,long y,long toX,long toY,int extent) {
    return extent+(delta(x,toX)>delta(y,toY) ? delta(x,toX) : delta(y,toY));
}

int npView(Engine *e, int w, int h, long x, long y, int shift) {
    Request *r;
    Word radius;
    long room;
    int err=-1,extent;
    if (!e || w<1 || h<1 || w>640 || h>640 || shift<0 || shift>5) return 1;
    extent=reach(w,h,shift);
    /* A tall movement can still fit the much shorter side of a landscape map. */
    r=e->view;
    if (!r->count || r->radius>5000 || delta(r->originX,x)+(((w/2)+4)<<shift)>(long)r->radius ||
        delta(r->originY,y)+(((h/2)+4)<<shift)>(long)r->radius)
        r=findView(e,x,y,extent);
    if (r) { show(e,r); return 0; }
    MARK('o',areaFor(e,x,y,extent));
    r=e->next;
    /* Idle time may have started on it. A pan may already be near its edge. */
    if (e->load==r && !r->task && covers(e,r,x,y,extent+((int)radiusFor(extent)-extent)/2)) {
        r->least=leastFor(x,y,r->originX,r->originY,extent);
        err=finish(e,r);
        if (!err) adopt(e,1);
        else if (CROWDED(err)) noteCrowd(e,r);
        else if (err==STOPPED) discard(e,r);
    }
    for (radius=0;err && err!=STOPPED;) {
        long toX=x,toY=y;
        /* A crowded area can take a second, coarser try. */
        if (radius && (!CROWDED(err) || radius==areaFor(e,x,y,extent))) break;
        radius=areaFor(e,x,y,extent);
        room=(long)radius-extent;
        if (viewOf(e->view->radius)==viewOf(radius)) {
            toX=lead(x,e->view->originX,room,radius);
            toY=lead(y,e->view->originY,room,radius);
        }
        err=openView(e,toX,toY,radius,leastFor(x,y,toX,toY,extent));
    }
    MARK('n',e->view->count);
    return err;
}

int npDraw(Engine *e, Pixel *pixels, int w, int h, long x, long y, int shift, int night) {
    Request *r;
    int i,err;
    PHASE_CLOCK
    if (!pixels) return 1;
    err=npView(e,w,h,x,y,shift);
    if (err) return err;
    r=e->view;
    r->x=x; r->y=y;
    r->width=w; r->height=h;
    r->shift=shift; r->night=night;
    r->pixels=(Word)pixels;
    r->op=REDRAW;
    err=entry(e,r,allocateBlock);
    PHASE_START();
    for (i=0;i<w*h;i++) pixels[i]=pixels[i]<<8 | pixels[i]>>8;
    PHASE_END(r,spentWords);
    return err;
}

static int searchRead(void *context,Word pos,void *data,Word size) {
    Engine *e=context;
    if (e->pause && e->pause(e->context)) return 0;
    return e->readAt(e->context,pos,data,size);
}

static int searchArea(Engine *e,const char *query,int scope,long x,long y,int exact) {
    int i, n=0;
    Request *r;
    if (!exact) e->expandedCount=0;
    if (scope<npWider) r=e->view;
    else {
        if (e->pause && e->pause(e->context)) return 0;
        stop(e);
        /* The wider search borrows decode buffers, keeping the drawn area intact. */
        r=e->alloc(sizeof(*r));
        if (!r) return 0;
        memset(r,0,sizeof(*r));
        r->x=x; r->y=y;
        r->task=scope==npTowns ? TOWN_INDEX : SEARCH_AREA;
    }
    for (i=0;i<(int)sizeof(r->query)-1 && query[i];i++) r->query[i]=query[i];
    r->query[i]=0;
    if (scope<npWider) {
        r->nearby=scope;
        findPlaces(r);
        return r->resultCount;
    }
    if (!loadArea(e,r,r->x,r->y,scope==npTowns ? 0 : 10000,0)) {
        if (scope==npTowns) n=r->placeCount;
        else { findPlaces(r); n=r->resultCount; }
        if (exact && n && (np_match(query,placeAt(r,0)->name) ||
                           np_match(placeAt(r,0)->name,query))) n=0;
        for (i=0;i<n;i++) e->expanded[i]=*placeAt(r,scope==npTowns ? (Word)i : r->results[i]);
    }
    discard(e,r);
    e->release(r);
    if (!exact || n) e->expandedCount=n ? n : -1;
    return n;
}

int npSearch(Engine *e,const char *query,int scope) {
    char place[96], town[96];
    long x,y;
    int i,j,n;
    NpSearch *work;
    if (!e || !query) return 0;
    x=e->view->x;
    y=e->view->y;
    if (scope!=npAutomatic || !*query) return searchArea(e,query,scope==npAutomatic ? npLocal : scope,x,y,0);
    stop(e);
    work=e->alloc(sizeof(*work));
    if (work) {
        n=np_lookup(work,e,searchRead,e->fileSize,query,x,y,RESULTS);
        for (i=0;i<n;i++) {
            Place *p=e->expanded+i;
            p->x=work->hits[i].x;
            p->y=work->hits[i].y;
            p->kind=work->hits[i].kind;
            for (j=0;j<(int)sizeof(p->name)-1 && work->hits[i].name[j];j++)
                p->name[j]=work->hits[i].name[j];
            p->name[j]=0;
        }
        e->release(work);
        if (n>0) return e->expandedCount=n;
    }
    n=searchArea(e,query,npLocal,x,y,0);
    if (!n) n=searchArea(e,query,npWider,x,y,0);
    /* A prefix such as Edmonton Trail can hide the town. */
    if (n && np_match(query,npResult(e,0,0,0)) && searchArea(e,query,npTowns,x,y,1))
        return e->expandedCount;
    if (!n && np_split(query,place,town) && searchArea(e,town,npTowns,x,y,1))
        n=searchArea(e,place,npWider,e->expanded[0].x,e->expanded[0].y,0);
    if (!n) n=searchArea(e,query,npTowns,x,y,0);
    return n;
}

const char *npResult(Engine *e, int index, long *x, long *y) {
    Place *p;
    if (!e || index<0) return 0;
    if (e->expandedCount) {
        if (index>=e->expandedCount) return 0;
        p=e->expanded+index;
    } else {
        if ((Word)index>=e->view->resultCount) return 0;
        p=placeAt(e->view,e->view->results[index]);
    }
    if (x) *x=p->x;
    if (y) *y=p->y;
    return p->name;
}

Word npMetres(long x,long y,long u,long v) {
    Word d=spanLength(u-x,v-y), scale=groundScale((y+v)/2);
    return (d>>10)*scale+(((d&1023)*scale+512)>>10);
}

void npRewind(Engine *e) {
    if (e) {
        e->nextStop=0;
        e->view->progress=0;
        e->view->legLimit=e->view->legEnd[1];
    }
}

void npClear(Engine *e) {
    if (e) e->view->pathCount=e->view->progress=0;
}

#ifdef PALM_BENCH
void npSpent(Engine *e,Word *spent) {
    int i,j;
    for (i=0;i<PHASES;i++) for (spent[i]=j=0;e && j<=VIEWS;j++) spent[i]+=e->areas[j].spent[i];
}

/* Count, distance, straight gap to the destination, cost and leg ends. */
void npRouteData(Engine *e,Word *head,const void **path,const void **weights) {
    Request *r=e->view;
    int i;
    head[0]=r->pathCount; head[1]=r->remaining; head[2]=r->gap; head[3]=r->travelCost;
    head[4]=1; head[5]=r->mode;
    for (i=0;i<8;i++) head[6+i]=r->legEnd[i];
    *path=e->path; *weights=e->weights;
}
#endif

int npNextStop(Engine *e) { return e ? e->nextStop : 0; }

static void setPoints(Request *r,long x,long y,const UIPlace *stops,int count,int mode) {
    int i;
    r->mode=mode;
    r->pointCount=count+1;
    r->points[0].x=x; r->points[0].y=y;
    for (i=0;i<count;i++) {
        r->points[i+1].x=stops[i].x;
        r->points[i+1].y=stops[i].y;
    }
}

static int calculate(Engine *e,Request *r,long x,long y,const UIPlace *stops,int count,int mode) {
    Request *view=e->view;
    int err,i;
    setPoints(r,x,y,stops,count,mode);
    r->op=ROUTE;
    r->work[24]=r->input; r->work[25]=r->tile; r->work[26]=r->arena;
    MARK('g',r->lines);
    err=entry(e,r,allocateBlock);
    MARK('h',err);
    r->work[24]=r->work[25]=r->work[26]=0;
    releaseSlots(e,r->work,WORK_BLOCKS);
    if (!err && r->pathCount<2) err=31;
    if (!err) {
        view->pathCount=r->pathCount;
        setPoints(view,x,y,stops,count,mode);
        for (i=1;i<=count;i++) view->legEnd[i]=r->legEnd[i];
        npRewind(e);
        view->remaining=r->distance;
        view->travelCost=r->travelCost;
#ifdef PALM_BENCH
        view->gap=r->gap;
#endif
        e->wide=r->regional==1 && !r->coarse;
        e->extendView=e->wide && view->radius==CITY;
        e->ready=view->points[0];
    }
    return err;
}

int npRoute(Engine *e,long x,long y,long u,long v,int mode) {
    UIPlace p;
    p.x=u; p.y=v;
    return npItinerary(e,x,y,&p,1,mode);
}

static Word routeRadius(long span) {
    return span>11000 ? span/2+24000 : span>8000 ? span/2+900 : 5600;
}

/* Levels of a trip with more roads than fit. Driving keeps fewer small roads away from the stops at
 * each one, walking and cycling have the corridor. Past 11000 units driving starts at the first. */
static int itinerary(Engine *e,long x,long y,const UIPlace *stops,int count,int mode,int rerouting) {
    Request *r,*view;
    int err,i,full,level,first,known,tried=0;
    long left=x,right=x,bottom=y,top=y,span,slack;
    if (!e || !stops || count<1 || count>7 || mode<0 || mode>2) return 31;
    npClear(e);
    stop(e);
    e->mode=mode;
    e->idleStop=0;
    for (i=0;i<count;i++) {
        if (stops[i].x<left) left=stops[i].x;
        if (stops[i].x>right) right=stops[i].x;
        if (stops[i].y<bottom) bottom=stops[i].y;
        if (stops[i].y>top) top=stops[i].y;
    }
    span=right-left>top-bottom ? right-left : top-bottom;
    if (span>950000 || (mode && span>11000)) return 32;
    view=e->view;
    if (view->lines && cachedTrip(view,left,right,bottom,top)) {
        err=calculate(e,view,x,y,stops,count,mode);
        if (!err) return 0;
        npClear(e);
    }
    r=e->alloc(sizeof(*r));
    if (!r && makeRoom(e)) r=e->alloc(sizeof(*r));
    if (!r) return 32;
    memset(r,0,sizeof(*r));
    first=level=span>11000;
    /* A trip that takes in most of the last crowded one starts the way that one worked out. */
    slack=(e->jam.right-e->jam.left>e->jam.top-e->jam.bottom ? e->jam.right-e->jam.left : e->jam.top-e->jam.bottom)/8;
    known=e->jam.level>first && e->jam.mode==mode &&
        left<=e->jam.left+slack && right>=e->jam.right-slack &&
        bottom<=e->jam.bottom+slack && top>=e->jam.top-slack;
    /* After a missed turn a shorter trip in the same city can still need the regional roads. */
    if (rerouting && !mode && e->jam.level==1 && !e->jam.mode && e->wide && !first &&
        count==1 && e->view->pointCount==2 &&
        stops[0].x==e->view->points[1].x && stops[0].y==e->view->points[1].y &&
        delta(x,e->ready.x)<1500 && delta(y,e->ready.y)<1500) known=1;
    if (known) level=e->jam.level;
    for (;;) {
        Word radius=routeRadius(span);
        r->task=ROUTE_AREA;
        r->regional=level && !mode;
        r->coarse=r->regional ? level-1 : 0;
        if (level>=4) {
            r->regional=REGIONAL_TIGHT;
            r->coarse=level-4;
        }
        if (r->regional && span<=11000) radius=span/2+6000;
        r->path=view->path;
        r->weights=view->weights;
        /* A wide area keeps roads by their distance from the stops. */
        setPoints(r,x,y,stops,count,mode);
        r->originX=(left+right)/2; r->originY=(bottom+top)/2;
        /* This much covers the whole area, thin narrows it. */
        e->corridor=level && mode ? 2*radius : 0;
        if (e->corridor) setLegs(e,r);
        err=loadArea(e,r,r->originX,r->originY,radius,0);
        e->corridor=0;
        if (!err) err=calculate(e,r,x,y,stops,count,mode);
#ifdef PALM_BENCH
        for (i=0;i<PHASES;i++) { view->spent[i]+=r->spent[i]; r->spent[i]=0; }
#endif
        full=err==1 || r->exhausted;
        discard(e,r);
        if (!err || err==STOPPED) break;
        if (full) {
            /* Once for each level. The tiles this one kept would be there to give up every time. */
            if (!makeRoom(e) || tried) break;
            tried=1;
            continue;
        }
        if (known && (err==31 || err==33)) {
            /* The roads it needs may have been left out. */
            known=e->jam.level=0;
            level=first;
            tried=0;
            continue;
        }
        if (level==4 && span<=50000 && (CROWDED(err) || err==31 || err==32 || err==33)) level=5;
        else if (first && (level==2 || level==3) && (err==31 || err==33)) level=4;
        else if ((CROWDED(err) || err==32) && level<(mode ? 1 : first ? 4 : 3)) level++;
        else break;
        tried=0;
    }
    /* Nearby trips can need roads beyond the tighter margin. */
    if (!err && level>first && level<4) {
        e->jam.left=left; e->jam.right=right;
        e->jam.bottom=bottom; e->jam.top=top;
        e->jam.mode=mode; e->jam.level=level;
    }
    /* The way there may be one of the roads left out. The last level can miss those at the stops too. */
    if (CROWDED(err) || err==18 || (level>first && (err==31 || (err==33 && level>=3)))) err=32;
    e->release(r);
    return err;
}

int npItinerary(Engine *e,long x,long y,const UIPlace *stops,int count,int mode) {
    return itinerary(e,x,y,stops,count,mode,0);
}

static int tryRoute(Engine *e,long x,long y,const UIPlace *stops,int count,int mode,unsigned long *metres,unsigned long *seconds) {
    /* The route and how far along it is, which move with the view on screen. */
    struct {
        Byte state[offsetof(Request,nearby)-offsetof(Request,path)];
        int wide, mode, nextStop;
    } was;
    Byte *copy;
    Word points,size;
    int err;
    if (!e || !e->view->pathCount) return 31;
    points=e->view->pathCount;
    size=points*(sizeof(Point)+1);
    copy=e->alloc(size);
    if (!copy && makeRoom(e)) copy=e->alloc(size);
    if (!copy) return 1;
    memcpy(was.state,&e->view->path,sizeof(was.state));
    was.wide=e->wide;
    was.mode=e->mode; was.nextStop=e->nextStop;
    memcpy(copy,e->path,points*sizeof(Point));
    memcpy(copy+points*sizeof(Point),e->weights,points);
    err=itinerary(e,x,y,stops,count,mode,1);
    if (!err && npGuide(e,x,y,0,metres,seconds)<0) err=31;
    if (err || metres) {
        memcpy(&e->view->path,was.state,sizeof(was.state));
        memcpy(e->path,copy,points*sizeof(Point));
        memcpy(e->weights,copy+points*sizeof(Point),points);
        e->wide=was.wide;
        e->mode=was.mode; e->nextStop=was.nextStop;
        /* This may have interrupted reading the tiles for the next one, or dropped them. */
        e->ready.x=e->ready.y=0;
    }
    e->release(copy);
    return err;
}

int npReroute(Engine *e,long x,long y,const UIPlace *stops,int count,int mode) {
    return tryRoute(e,x,y,stops,count,mode,0,0);
}

int npPreview(Engine *e,long x,long y,const UIPlace *stops,int count,int mode,unsigned long *metres,unsigned long *seconds) {
    return tryRoute(e,x,y,stops,count,mode,metres,seconds);
}

/* On a wide route, read the tiles another route from here would need every kilometre or so.
 * They stay in the store, which covers at least 2000 map units around here. */
static int prepareRoute(Engine *e) {
    Request *v=e->view, *r=e->next;
    Point here=v->fix;
    long left=here.x,right=left,bottom=here.y,top=bottom,span;
    Word i,n=0;
    if (!e->wide || !v->pathCount || (Word)e->nextStop+1>=v->pointCount ||
        delta(here.x,e->ready.x)+delta(here.y,e->ready.y)<2000) return 0;
    e->ready=here;
    for (i=e->nextStop+1;i<v->pointCount;i++) {
        Point p=v->points[i];
        if (p.x<left) left=p.x;
        if (p.x>right) right=p.x;
        if (p.y<bottom) bottom=p.y;
        if (p.y>top) top=p.y;
        r->points[++n]=p;
    }
    span=right-left>top-bottom ? right-left : top-bottom;
    if (span<=11000 || span>950000) return 0;
    r->points[0]=here;
    r->pointCount=n+1;
    r->task=ROUTE_AREA;
    r->regional=1;
    return !begin(e,r,(left+right)/2,(bottom+top)/2,routeRadius(span),0);
}

int npIdle(Engine *e, int w, int h, int shift, int still, int onMap) {
    Request *v,*r;
    Word radius=0;
    long x,y;
    int extent=reach(w,h,shift);
    int i,err=0;
    if (!e || !e->view->count || e->idleStop) return 0;
    v=e->view; r=e->next;
    x=v->x; y=v->y;
    /* Give up on a view the map has moved away from. */
    if (e->load && !r->task && !covers(e,r,x,y,reach(w,h,r->radius>5000 ? 5 : shift<4 ? shift : 4))) stop(e);
    if (!e->load) {
        long room=(long)v->radius-extent;
        /* A map that stays put gets its whole margin back. */
        long most=still ? room/8 : room/2;
        if (onMap && room>0 && (delta(x,v->originX)>most || delta(y,v->originY)>most))
            radius=v->radius<CITY ? areaFor(e,x,y,extent) : v->radius;
        /* Give the small first view room for side streets while the driver is still. */
        if (e->extendView && still && onMap && v->pathCount && v->radius==CITY && extent<CITY) {
            e->extendView=0;
            radius=CITY+192;
        }
        for (i=4;still && !radius && i<6;i++) {
            Word size=areaFor(e,x,y,reach(w,h,i));
            if (!findView(e,x,y,reach(w,h,i)) && (onMap || viewOf(size)!=viewOf(v->radius))) {
                radius=size;
                extent=reach(w,h,i);
            }
        }
        if (radius) err=begin(e,r,x,y,radius,extent);
        else if (prepareRoute(e)) return 1;
        else if (!e->load) return 0;
        else err=1;
    } else if (e->index<r->count) err=step(e,r,0);
    if (err) {
        /* Go on with what does fit here. */
        int again=CROWDED(err) && !r->task && !inCrowd(e,x,y);
        if (again) noteCrowd(e,r);
        discard(e,r);
        if (again) return 1;
        e->idleStop=1;
        return 0;
    }
    if (e->index==r->count) {
        /* An open list may hold results from the view this one replaces. Wait for the map. */
        if (!onMap && !r->task && e->held[viewOf(r->radius)]==e->view) return 0;
        e->load=0;
        if (r->task) discard(e,r);
        else adopt(e,0);
    }
    return 1;
}

int npGuide(Engine *e,long x,long y,Word *ahead,Word *remaining,Word *seconds) {
    Request *r;
    if (!e || !e->view->pathCount) return -1;
    r=e->view;
    r->fix.x=x; r->fix.y=y;
    r->ahead=0;
    for (;;) {
        if (guidance(r)) return -1;
        if (r->instruction!=atEnd || (Word)e->nextStop+2>=r->pointCount) break;
        r->progress=r->legLimit;
        e->nextStop++;
        r->legLimit=r->legEnd[e->nextStop+1];
    }
    if (ahead) *ahead=r->ahead;
    if (remaining) *remaining=r->remaining;
    if (seconds) *seconds=r->mode ? r->remaining*18/(r->mode==1 ? 75 : 25) :
        (r->travelCost/1000)*6+(r->travelCost%1000)*6/1000;
    return r->instruction;
}
