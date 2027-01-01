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

struct Engine {
    void *context;
    void *(*alloc)(Word);
    void (*release)(void *);
    int (*readAt)(void *,Word,void *,Word);
    Word directory, total;
    Request view;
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
    if (t && !r->regional) releaseSlots(e,t->extra,1);
    releaseSlots(e,&r->turns,1);
    releaseSlots(e,&r->areas,1);
    releaseSlots(e,r->cache,CACHE_BLOCKS);
    releaseSlots(e,r->places,PLACE_BLOCKS);
    r->count=r->lines=r->indexed=r->areaUsed=r->resultCount=r->placeCount=0;
    memset(r->scratch.placeHash,0,sizeof(r->scratch.placeHash));
}

void npClose(Engine *e) {
    if (e) {
        Request *r=&e->view;
        discard(e,r);
        releaseSlots(e,&r->input,1);
        releaseSlots(e,&r->tile,1);
        releaseSlots(e,&r->arena,1);
        e->release(e);
    }
}

Engine *npOpen(void *context, void *(*alloc)(Word), void (*release)(void *),
               int (*readAt)(void *,Word,void *,Word), Word size, long x, long y) {
    Byte h[98];
    Engine *e;
    Request *r;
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
    e->directory=le32(h+48);
    e->total=le32(h+32);
    r=&e->view;
    r->x=x; r->y=y;
    r->path=(Word)e->path;
    r->weights=(Word)e->weights;
    r->input=(Word)alloc(BLOCK);
    r->tile=(Word)alloc(BLOCK);
    r->arena=(Word)alloc(BLOCK);
    if (!r->input || !r->tile || !r->arena) { npClose(e); return 0; }
    return e;
}

static Word allocateBlock(void *context, Word trap, void *size, Word flags) {
    Engine *e=context;
    (void)trap; (void)flags;
    return (Word)e->alloc(*(Word *)size);
}

/* Navit ZIP64 tiles have fixed directory slots except for the final index. */
static int tileData(Engine *e, Request *r, Word index) {
    Byte h[72];
    Word id=r->refs[index], name=index ? 14 : 5, offset, left, header;
    int err;
    PHASE_CLOCK
    PHASE_START();
    if (id>=e->total || !e->readAt(e->context,e->directory+72*id,h,58+name) ||
        le32(h)!=0x02014b50 || le16(h+28)!=name || le16(h+30)!=12 ||
        le32(h+46+name)!=0x80001 || le32(h+54+name)) return 23;
    offset=le32(h+50+name);
    left=le32(h+20);
    r->method=le16(h+10);
    r->size=le32(h+24);
    r->crc=le32(h+16);
    if (!left || r->size>16UL*1024*1024 || (r->size&3) || offset>=e->directory ||
        !e->readAt(e->context,offset,h,30) || le32(h)!=0x04034b50) return 24;
    header=30UL+le16(h+26)+le16(h+28);
    if (header>e->directory-offset || left>e->directory-offset-header) return 25;
    offset+=header;
    PHASE_END(r,spentCard);
    r->op=DECODE;
    r->begin=1;
    while (left) {
        r->packed=left<BLOCK ? left : BLOCK;
        PHASE_START();
        if (!e->readAt(e->context,offset,(void *)r->input,r->packed)) return 26;
        PHASE_END(r,spentCard);
        offset+=r->packed;
        left-=r->packed;
        r->end=!left;
        err=entry(e,r,allocateBlock);
        if (err) return err;
        r->begin=0;
    }
    return 0;
}

static int loadArea(Engine *e, Request *r, long x, long y, Word radius) {
    Word i;
    int err;
    Turns *t;
    r->originX=x; r->originY=y;
    r->radius=radius;
    r->input=e->view.input; r->tile=e->view.tile; r->arena=e->view.arena;
    if (!r->task || r->task==ROUTE_AREA) {
        t=e->alloc(sizeof(*t));
        if (!t) return 1;
        memset(t,0,sizeof(*t));
        r->turns=(Word)t;
        if (!r->regional && radius<=6400 && !(t->extra[0]=(Word)e->alloc(BLOCK))) return 1;
        r->cache[0]=(Word)e->alloc(BLOCK);
        if (!r->cache[0]) return 1;
        if (r->regional) for (i=REGIONAL_BLOCKS;i<CACHE_BLOCKS;i++)
            if (!(r->cache[i]=(Word)e->alloc(BLOCK))) return 1;
    }
    if (r->task!=ROUTE_AREA && !(r->places[0]=(Word)e->alloc(BLOCK))) return 1;
    if (!r->task) r->areas=(Word)e->alloc(BLOCK);
    r->refs[0]=e->total-1;
    r->count=1;
    for (i=0;i<r->count;i++) {
        err=tileData(e,r,i);
        if (err) return err;
    }
    return 0;
}

/* Try the preferred centre first, then the largest towns in the extract. */
int npCentre(Engine *e,long *x,long *y) {
    Request *r;
    Point seeds[6];
    unsigned i,n=0;
    if (!e) return 0;
    r=&e->view;
    discard(e,r);
    if (!loadArea(e,r,*x,*y,4608) && r->lines) return 1;
    discard(e,r);
    r->task=TOWN_INDEX;
    r->townStart=1;
    r->query[0]=0;
    if (!loadArea(e,r,*x,*y,0)) {
        Place *places=(Place *)r->places[0];
        for (;n<6 && n<r->placeCount;n++) {
            seeds[n].x=places[n].x;
            seeds[n].y=places[n].y;
        }
    }
    discard(e,r);
    r->task=r->townStart=0;
    for (i=0;i<n;i++) {
        if (!loadArea(e,r,seeds[i].x,seeds[i].y,4608) && r->lines) {
            *x=seeds[i].x; *y=seeds[i].y;
            return 1;
        }
        discard(e,r);
    }
    return 0;
}

static long delta(long a,long b) { return a>b ? a-b : b-a; }

int npDraw(Engine *e, Pixel *pixels, int w, int h, long x, long y, int shift, int night) {
    Request *r;
    int i,err,extent,radius;
    PHASE_CLOCK
    if (!e || !pixels || w<1 || h<1 || w>640 || h>640 || shift<0 || shift>5) return 1;
    r=&e->view;
    extent=((w>h?w:h)/2+4)<<shift;
    radius=extent<=1800 ? 2000 : extent<=4600 ? 4608 : extent+1024;
    if (!r->count || (radius>5000)!=(r->radius>5000) ||
        delta(r->originX,x)+extent>r->radius || delta(r->originY,y)+extent>r->radius) {
        discard(e,r);
        MARK('o',radius);
        err=loadArea(e,r,x,y,radius);
        MARK('n',r->count);
        if (err) { discard(e,r); return err; }
    }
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

int npSearch(Engine *e, const char *query, int scope) {
    int i, n=0;
    Request *r;
    if (!e || !query) return 0;
    e->expandedCount=0;
    if (scope<2) r=&e->view;
    else {
        /* The wider search borrows decode buffers, keeping the drawn area intact. */
        r=e->alloc(sizeof(*r));
        if (!r) return 0;
        memset(r,0,sizeof(*r));
        r->x=e->view.x; r->y=e->view.y;
        r->task=scope==3 ? TOWN_INDEX : SEARCH_AREA;
    }
    for (i=0;i<31 && query[i];i++) r->query[i]=query[i];
    r->query[i]=0;
    if (scope<2) {
        r->nearby=scope;
        findPlaces(r);
        return r->resultCount;
    }
    if (!loadArea(e,r,r->x,r->y,scope==3 ? 0 : 10000)) {
        if (scope==3) n=r->placeCount;
        else { findPlaces(r); n=r->resultCount; }
        for (i=0;i<n;i++) e->expanded[i]=*placeAt(r,scope==3 ? (Word)i : r->results[i]);
    }
    discard(e,r);
    e->release(r);
    e->expandedCount=n ? n : -1;
    return n;
}

const char *npResult(Engine *e, int index, long *x, long *y) {
    Place *p;
    if (!e || index<0) return 0;
    if (e->expandedCount) {
        if (index>=e->expandedCount) return 0;
        p=e->expanded+index;
    } else {
        if ((Word)index>=e->view.resultCount) return 0;
        p=placeAt(&e->view,e->view.results[index]);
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
        e->view.progress=0;
        e->view.legLimit=e->view.legEnd[1];
    }
}

void npClear(Engine *e) {
    if (e) e->view.pathCount=e->view.progress=0;
}

#ifdef PALM_BENCH
void npSpent(Engine *e,Word *spent) {
    int i;
    for (i=0;i<PHASES;i++) spent[i]=e ? e->view.spent[i] : 0;
}

/* Count, distance, straight gap to the destination, cost and leg ends. */
void npRouteData(Engine *e,Word *head,const void **path,const void **weights) {
    Request *r=&e->view;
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
    Request *view=&e->view;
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
        view->pointCount=r->pointCount;
        for (i=1;i<=count;i++) view->legEnd[i]=r->legEnd[i];
        npRewind(e);
        view->remaining=r->distance;
        view->travelCost=r->travelCost;
#ifdef PALM_BENCH
        view->gap=r->gap;
#endif
        view->mode=mode;
    }
    return err;
}

int npRoute(Engine *e,long x,long y,long u,long v,int mode) {
    UIPlace p;
    p.x=u; p.y=v;
    return npItinerary(e,x,y,&p,1,mode);
}

int npItinerary(Engine *e,long x,long y,const UIPlace *stops,int count,int mode) {
    Request *r,*view;
    int err,i;
    long left=x,right=x,bottom=y,top=y,span;
    if (!e || !stops || count<1 || count>7 || mode<0 || mode>2) return 31;
    npClear(e);
    for (i=0;i<count;i++) {
        if (stops[i].x<left) left=stops[i].x;
        if (stops[i].x>right) right=stops[i].x;
        if (stops[i].y<bottom) bottom=stops[i].y;
        if (stops[i].y>top) top=stops[i].y;
    }
    span=right-left>top-bottom ? right-left : top-bottom;
    if (span>950000 || (mode && span>11000)) return 32;
    view=&e->view;
    if (view->lines && cachedTrip(view,left,right,bottom,top)) {
        err=calculate(e,view,x,y,stops,count,mode);
        if (!err) return 0;
        npClear(e);
    }
    r=e->alloc(sizeof(*r));
    if (!r) return 32;
    memset(r,0,sizeof(*r));
    r->task=ROUTE_AREA;
    r->regional=span>11000;
    r->path=view->path;
    r->weights=view->weights;
    /* A wide area keeps roads by their distance from the stops. */
    setPoints(r,x,y,stops,count,mode);
    err=loadArea(e,r,(left+right)/2,(bottom+top)/2,r->regional ? span/2+24000 : span>8000 ? span/2+900 : 5600);
    if (!err) err=calculate(e,r,x,y,stops,count,mode);
#ifdef PALM_BENCH
    for (i=0;i<PHASES;i++) view->spent[i]+=r->spent[i];
#endif
    discard(e,r);
    e->release(r);
    return err;
}

int npGuide(Engine *e,long x,long y,Word *ahead,Word *remaining,Word *seconds) {
    Request *r;
    if (!e || !e->view.pathCount) return -1;
    r=&e->view;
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
