// Timing marks for the benchmark build. TLS holds this in place of the bare heap.
#include <hal.h>
#include "../palm/bench.h"

struct Mark { TUint32 id,clock,value; };

struct Bench {
    RHeap *heap;
    TUint32 used,peak;
    TInt count,routes;
    Mark marks[3000];
};

static Bench *bench() { return (Bench *)Dll::Tls(); }
extern "C" unsigned long benchClock() { return User::FastCounter(); }

static void markAt(TInt id,TUint32 clock,TUint32 value) {
    Bench *b=bench();
    if (!b || b->count==3000) return;
    Mark &m=b->marks[b->count++];
    m.id=id; m.clock=clock; m.value=value;
}

extern "C" void benchMark(int id,unsigned long value) { markAt(id,User::FastCounter(),value); }

static void *allocate(unsigned long bytes) {
    Bench *b=bench();
    void *p=b->heap->Alloc(bytes);
    if (p) {
        b->used+=b->heap->AllocLen(p);
        if (b->used>b->peak) b->peak=b->used;
    }
    return p;
}

static void release(void *block) {
    Bench *b=bench();
    if (block) b->used-=b->heap->AllocLen(block);
    b->heap->Free(block);
}

// Pairs of the fast counter and the system tick give the counter's rate.
static void markTicks() {
    TInt period=0;
    HAL::Get(HAL::ESystemTickPeriod,period);
    TUint tick=User::TickCount();
    while (User::TickCount()==tick) {}
    benchMark('T',User::TickCount());
    benchMark('t',period);
}

static void markPhases(Engine *engine) {
    TUint32 now=User::FastCounter();
    unsigned long spent[PHASES];
    npSpent(engine,spent);
    for (TInt i=0;i<PHASES;i++) markAt(200+i,now,spent[i]);
}

static void benchSave(RFs &fs,const TDesC &name,const TDesC8 &head,const TDesC8 &body) {
    RFile f;
    if (f.Replace(fs,name,EFileWrite)) return;
    f.Write(head);
    f.Write(body);
    f.Close();
}

static void benchWrite(RFs &fs) {
    Bench *b=bench();
    markTicks();
    benchMark('L',b->peak);
    TUint32 head[4];
    head[0]=0x4e504231; head[1]=0; head[2]=b->count; head[3]=sizeof(Mark);
    benchSave(fs,_L("D:\\Navit\\bench.bin"),TPtrC8((TUint8 *)head,sizeof(head)),
              TPtrC8((TUint8 *)b->marks,b->count*sizeof(Mark)));
}

static void benchRoute(RFs &fs,Engine *engine) {
    TBuf<40> name;
    unsigned long head[14];
    const void *path,*weights;
    npRouteData(engine,head,&path,&weights);
    name.Format(_L("D:\\Navit\\route%d.bin"),bench()->routes++);
    RFile f;
    if (f.Replace(fs,name,EFileWrite)) return;
    f.Write(TPtrC8((TUint8 *)head,sizeof(head)));
    f.Write(TPtrC8((TUint8 *)path,head[0]*8));
    f.Write(TPtrC8((TUint8 *)weights,head[0]));
    f.Close();
}

// The same bookmarks and settings on every device.
static void benchPlaces(UI &ui) {
    static const UIPlace spots[]={{-12678211,6630900,"Airside Link NE"},{-12629973,7032240,"Edmonton Airport"},
                                  {-13766,6708214,"Kings Cross"},{-12619650,7076749,"Edmonton"}};
    Mem::FillZ(&ui.prefs,sizeof(ui.prefs));
    ui.prefs.saved.count=4;
    ui.prefs.saved.places[0]=spots[0];
    ui.prefs.saved.places[1]=spots[1];
    ui.prefs.saved.places[2]=spots[2];
    ui.prefs.saved.places[3]=spots[3];
}
