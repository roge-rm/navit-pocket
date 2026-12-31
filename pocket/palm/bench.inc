/* Marks are kept in memory and written to the card on exit. They are in 10 ms
 * ticks, so short operations are timed from the emulator's frames instead. */
#define MARKS 1400
#define FEED_LIMIT 24576UL
/* The launcher code resource is full, so these go in a second one. */
#define FAR __attribute__((section("bench")))

static void render(App *a);
static void markState(App *a, UInt16 id) FAR;
static void markEvent(App *a, EventType *e) FAR;
static void readStart(App *a, UInt32 len) FAR;
static void readEnd(App *a) FAR;
static void blitMap(App *a) FAR;
static void launched(App *a, UInt32 ticks) FAR;
static void routeSaved(App *a, Int32 *wait) FAR;
static UInt32 benchNow(App *a) FAR;
static void markAt(App *a, UInt16 id, UInt32 clock, UInt32 value) FAR;
static void mark(App *a, UInt16 id, UInt32 value) FAR;
static void markPhases(App *a) FAR;
static UInt32 screenState(App *a) FAR;
static FileRef benchFile(const Char *name, Boolean create) FAR;
static void benchStart(App *a) FAR;
static void benchRoute(App *a) FAR;
static void benchWrite(App *a) FAR;
static void benchRedraw(App *a) FAR;
static Boolean benchReceive(App *a, UInt32 now) FAR;
static void listMaps(App *a) FAR;
static void changeMap(App *a, UInt16 stage, UInt32 err) FAR;
static void navigate(App *a, UInt16 id) FAR;
static void remember(Book *b, UInt16 id, Place *p, Boolean remove) FAR;

static UInt32 benchNow(App *a) {
    return TimGetTicks();
}

static void markAt(App *a, UInt16 id, UInt32 clock, UInt32 value) {
    Mark *m;
    if (a->markCount==MARKS) return;
    m=a->marks+a->markCount++;
    m->id=id; m->clock=clock; m->value=value;
}

static void mark(App *a, UInt16 id, UInt32 value) {
    markAt(a,id,benchNow(a),value);
}

/* Running totals since launch. The driver takes the differences. */
static void markPhases(App *a) {
    UInt32 now=benchNow(a);
    UInt16 i;
    for (i=0; i<PHASES; i++) markAt(a,200+i,now,a->a.spent[i]+a->b.spent[i]);
    markAt(a,250,now,a->readClock);
    markAt(a,251,now,a->reads);
    markAt(a,252,now,a->readBytes);
    markAt(a,253,now,a->blitClock);
}

static UInt32 screenState(App *a) {
    return a->opened | (a->file ? 0x100UL : 0) | (a->loaded ? 0x200UL : 0) | (a->error ? 0x400UL : 0) |
        (a->pathCount ? 0x800UL : 0) | (a->guidanceOn ? 0x1000UL : 0) | (a->ahead ? 0x2000UL : 0) |
        (a->gps.valid ? 0x4000UL : 0) | (UInt32)a->pressed<<16;
}

static void markState(App *a, UInt16 id) {
    mark(a,id,screenState(a));
}

static void markEvent(App *a, EventType *e) {
    UInt32 at=(UInt32)e->screenX<<16 | (UInt16)e->screenY;
    if (e->eType==penDownEvent) mark(a,'D',at);
    else if (e->eType==penMoveEvent) mark(a,'M',at);
    else if (e->eType==penUpEvent) mark(a,'U',a->pressed);
    else if (e->eType==keyDownEvent) mark(a,'K',e->data.keyDown.chr);
}

/* Card reads are the calls between these two. */
static void readStart(App *a, UInt32 len) {
    a->reads++;
    a->readBytes+=len;
    a->readClock-=benchNow(a);
}

static void readEnd(App *a) {
    a->readClock+=benchNow(a);
}

static void blitMap(App *a) {
    a->blitClock-=benchNow(a);
    WinDrawBitmap((BitmapType *)a->screen,a->dx,a->dy);
    a->blitClock+=benchNow(a);
}

static void launched(App *a, UInt32 ticks) {
    benchStart(a);
    if (a->marks) markAt(a,'A',ticks,0);
}

static void routeSaved(App *a, Int32 *wait) {
    if (!a->routeTick) return;
    if (TimGetTicks()-a->routeTick>250) benchRoute(a);
    else if (*wait<0 || *wait>50) *wait=50;
}

static FileRef benchFile(const Char *name, Boolean create) {
    UInt32 iter=vfsIteratorStart;
    UInt16 vol;
    FileRef f, dir;
    while (iter!=vfsIteratorStop && !VFSVolumeEnumerate(&vol,&iter)) {
        if (VFSFileOpen(vol,"/Navit",vfsModeRead,&dir)) continue;
        VFSFileClose(dir);
        if (create) {
            VFSFileDelete(vol,name);
            VFSFileCreate(vol,name);
        }
        if (!VFSFileOpen(vol,name,create ? vfsModeReadWrite : vfsModeRead,&f)) return f;
    }
    return 0;
}

/* Bookmarks shared by every device, without the user's own lists. */
static void benchStart(App *a) {
    Place *spots=a->saved.entries;
    UInt32 size;
    FileRef f;
    SysSetAutoOffTime(0);
    a->saved.count=2;
    MemSet(spots,2*sizeof(Place),0);
    spots[0].x=-12678211L; spots[0].y=6630900L;
    StrCopy(spots[0].name,"Airside Link NE");
    spots[1].x=-12629973L; spots[1].y=7032240L;
    StrCopy(spots[1].name,"Edmonton Airport");
    a->recent.count=0;
    a->pinned=false;
    a->french=a->night=false;
    a->mode=0;
    a->pending[0]=0;
    a->marks=MemPtrNew(MARKS*sizeof(Mark));
    f=benchFile("/Navit/bench.nmea",false);
    if (!f) return;
    if (!VFSFileSize(f,&size) && size && size<=FEED_LIMIT && (a->feed=MemPtrNew(size)) &&
        !VFSFileRead(f,size,a->feed,NULL)) a->feedSize=size;
    VFSFileClose(f);
}

/* Saved a little after the route is on screen so the card write is not timed. */
static void benchRoute(App *a) {
    Char name[32];
    UInt32 head[14];
    FileRef f;
    a->routeTick=0;
    mark(a,'w',a->routes);
    StrPrintF(name,"/Navit/route%d.bin",a->routes++);
    f=benchFile(name,true);
    if (!f) return;
    head[0]=a->pathCount; head[1]=a->distance; head[2]=a->gap; head[3]=a->travelCost;
    head[4]=a->guidanceOn; head[5]=a->mode;
    MemMove(head+6,a->legEnd,sizeof(a->legEnd));
    VFSFileWrite(f,sizeof(head),head,NULL);
    if (a->pathCount) {
        VFSFileWrite(f,a->pathCount*sizeof(Point),a->path,NULL);
        VFSFileWrite(f,a->pathCount,a->path+4096,NULL);
    }
    VFSFileClose(f);
    mark(a,'v',a->routes);
}

static void benchWrite(App *a) {
    UInt32 head[4];
    FileRef f;
    mark(a,'H',a->initialFree);
    mark(a,'L',a->lowFree);
    f=benchFile("/Navit/bench.bin",true);
    if (!f) return;
    head[0]=0x4e504231UL; head[1]=SysTicksPerSecond(); head[2]=a->markCount; head[3]=sizeof(Mark);
    VFSFileWrite(f,sizeof(head),head,NULL);
    VFSFileWrite(f,(UInt32)a->markCount*sizeof(Mark),a->marks,NULL);
    VFSFileClose(f);
}

/* Ten full redraws with the tiles already loaded. */
static void benchRedraw(App *a) {
    UInt16 i;
    for (i=0; i<10; i++) {
        mark(a,'b',i);
        render(a);
        mark(a,'e',i);
    }
    markPhases(a);
}

/* A receiver on a schedule. Each line starts with its time in milliseconds after connecting. */
static Boolean benchReceive(App *a, UInt32 now) {
    Boolean changed=false;
    while (a->feedPos<a->feedSize) {
        UInt32 due=0, i=a->feedPos;
        while (a->feed[i]>='0' && a->feed[i]<='9') due=due*10+a->feed[i++]-'0';
        due=a->feedStart+due/10;
        if ((Int32)(benchNow(a)-due)<0) break;
        while (i<a->feedSize) {
            Char c=a->feed[i++];
            if (readFix(&a->gps,a->north,c)) {
                markAt(a,'F',due,a->gps.pos.x);
                mark(a,'f',a->gps.pos.y);
                a->lastFix=now;
                changed=true;
            }
            if (c=='\n') break;
        }
        a->feedPos=i;
    }
    return changed;
}
