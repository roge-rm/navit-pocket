#include <eikapp.h>
#include <eikdoc.h>
#include <eikappui.h>
#include <coecntrl.h>
#include <eikenv.h>
#include <f32file.h>
#include <fbs.h>
#include <bitdev.h>
#include <bitstd.h>
#include <e32keys.h>
#include "gps.h"
#include "language.h"
#include "bt.h"

static const TUid KNavitUid={0x0e4e5054};
#ifdef PALM_BENCH
#include "marks.h"
#define MARK(id,value) benchMark(id,value)
#else
#define MARK(id,value) ((void)0)
static void *allocate(unsigned long bytes) { return ((RHeap *)Dll::Tls())->Alloc(bytes); }
static void release(void *block) { ((RHeap *)Dll::Tls())->Free(block); }
#endif
static int readAt(void *file,unsigned long pos,void *data,unsigned long bytes) {
    TPtr8 buffer((TUint8 *)data,0,bytes);
    return ((RFile *)file)->Read(pos,buffer)==KErrNone && buffer.Length()==(TInt)bytes;
}

#include "mapfile.h"

#include "regions.h"

struct Canvas {
    CFbsBitGc *gc;
    CFbsBitmap *bitmap;
    TUint16 *pixels;
    const CFont *font;
};

static TRgb colour(unsigned long rgb) {
    return TRgb(rgb>>16,(rgb>>8)&255,rgb&255);
}

extern "C" void box(void *ctx,int x,int y,int w,int h,unsigned long rgb) {
    CFbsBitGc *gc=((Canvas *)ctx)->gc;
    gc->SetBrushColor(colour(rgb));
    gc->Clear(TRect(x,y,x+w,y+h));
}

extern "C" void label(void *ctx,int x,int y,int width,const char *text,unsigned long rgb,int centred) {
    Canvas *canvas=(Canvas *)ctx;
    TBuf<80> s;
    while (*text && s.Length()<s.MaxLength()) s.Append((TUint8)*text++);
    const CFont *font=canvas->font;
    if (font->TextWidthInPixels(s)>width) {
        TInt n=font->TextCount(s,Max(0,width-font->TextWidthInPixels(_L("..."))));
        s.SetLength(n);
        s.Append(_L("..."));
    }
    if (centred) x+=(width-font->TextWidthInPixels(s))/2;
    canvas->gc->SetPenColor(colour(rgb));
    canvas->gc->DrawText(s,TPoint(x,y+font->AscentInPixels()-font->HeightInPixels()/2));
}

extern "C" int drawMap(void *ctx,Engine *e,long x,long y,int shift,int night) {
    Canvas *canvas=(Canvas *)ctx;
    CFbsBitmap *map=canvas->bitmap;
    MARK('r',shift);
    int err=npDraw(e,canvas->pixels,536,200,x,y,shift,night);
    MARK('s',shift);
    if (!err) {
        // Keep file reads and decompression outside the shared bitmap heap lock.
        map->LockHeap();
        Mem::Copy(map->DataAddress(),canvas->pixels,536*200*2);
        map->UnlockHeap();
        canvas->gc->BitBlt(TPoint(0,0),map);
        MARK('c',0);
    }
    return err;
}

class CNavitView : public CCoeControl {
public:
    void ConstructL() {
        CreateWindowL();
        SetRect(TRect(0,0,640,200));
        iBitmap=new(ELeave) CFbsBitmap;
        User::LeaveIfError(iBitmap->Create(TSize(536,200),EColor64K));
        iScreen=new(ELeave) CFbsBitmap;
        User::LeaveIfError(iScreen->Create(TSize(640,200),EColor64K));
        iDevice=CFbsBitmapDevice::NewL(iScreen);
        User::LeaveIfError(iDevice->CreateContext(iGc));
        iHeap=UserHeap::ChunkHeap(NULL,262144,6*1024*1024);
        if (!iHeap) User::Leave(KErrNoMemory);
#ifdef PALM_BENCH
        Bench *b=new(ELeave) Bench;
        Mem::FillZ(b,sizeof(*b));
        b->heap=iHeap;
        User::LeaveIfError(Dll::SetTls(b));
        markAt('A',iStarted,0);
        markTicks();
#else
        User::LeaveIfError(Dll::SetTls(iHeap));
#endif
        iPixels=(TUint16 *)iHeap->AllocL(536*200*2);
        iIdle=CIdle::NewL(CActive::EPriorityIdle);
        iTimer=CPeriodic::NewL(CActive::EPriorityLow);
        iPause=CPeriodic::NewL(CActive::EPriorityLow);
        iAhead=CIdle::NewL(CActive::EPriorityIdle);
        iBt=CBtGps::NewL(iUi,TCallBack(GpsRefresh,this));
        iLoading=ETrue;
        ActivateL();
        iIdle->Start(TCallBack(Load,this));
    }
    static TInt Load(TAny *ptr) {
        ((CNavitView *)ptr)->Open();
        return 0;
    }
    static TInt GpsRefresh(TAny *ptr) {
        ((CNavitView *)ptr)->Refresh();
        return 0;
    }
    static const char *RegionName(void *ptr,int index) {
        CNavitView *v=(CNavitView *)ptr;
        return v->iMaps.Name(index,v->iUi.prefs.french);
    }
    static void ScanRegions(void *ptr) {
        CNavitView *v=(CNavitView *)ptr;
        v->iMaps.Scan(v->iCoeEnv->FsSession(),v->iUi);
    }
    static int OpenRegion(void *ptr,int index) {
        CNavitView *v=(CNavitView *)ptr;
        return v->iMaps.Open(v->iCoeEnv->FsSession(),v->iUi,index);
    }
    void Open() {
        RFs& fs=iCoeEnv->FsSession();
        uiInit(&iUi,NULL,-12677394,6637133);
        iUi.regionName=RegionName;
        iUi.scanRegions=ScanRegions;
        iUi.openRegion=OpenRegion;
        iUi.owner=this;
        iUi.busy=Routing;
        iUi.demoAvailable=!iDemo.Open(fs,_L("D:\\Navit\\demo.nmea"),EFileRead|EFileShareReadersOnly)
                       || !iDemo.Open(fs,_L("C:\\Navit\\demo.nmea"),EFileRead|EFileShareReadersOnly);
        RFile prefs;
        TInt err=prefs.Open(fs,_L("C:\\System\\Data\\NavitPocket.dat"),EFileRead);
        iSaveAllowed=(err==KErrNotFound);
        if (!err) {
            UIPrefs *saved=new UIPrefs;
            TInt bytes=0;
            if (saved) Mem::FillZ(saved,sizeof(*saved));
            if (saved && !prefs.Size(bytes) &&
                (bytes==sizeof(*saved) || bytes==2*sizeof(int)+2*sizeof(UIBook)) &&
                readAt(&prefs,0,saved,bytes)) {
                uiRestore(&iUi,saved);
                iSaveAllowed=!Mem::Compare((TUint8 *)saved,sizeof(*saved),
                                           (TUint8 *)&iUi.prefs,sizeof(*saved));
            }
            delete saved;
            prefs.Close();
        }
        iBt->Load(fs);
#ifdef PALM_BENCH
        benchPlaces(iUi);
        iSaveAllowed=EFalse;
#endif
        ScanRegions(this);
        TInt preferred=iUi.regionIndex;
        if (!OpenRegion(this,preferred)) {
            for (TInt n=0;n<iUi.regionCount;n++)
                if (n!=preferred && OpenRegion(this,n)) break;
        }
        iUi.x=iUi.homeX;
        iUi.y=iUi.homeY;
        iLoading=EFalse;
        MARK('l',0);
        Refresh();
#ifdef PALM_BENCH
        markPhases(iUi.engine);
#endif
    }
    static void Routing(void *ptr) {
        CNavitView *v=(CNavitView *)ptr;
        v->iRouting=ETrue;
        v->Refresh();
    }
    static TInt Ready(TAny *ptr) {
        ((CNavitView *)ptr)->iDropKeys=EFalse;
        return 0;
    }
    static TInt Tick(TAny *ptr) {
        return ((CNavitView *)ptr)->ReadEpoch();
    }
    TInt ReadEpoch() {
        TInt parsed=0;
        // One blank-line-separated NMEA epoch per second, bounded on bad input.
        for (TInt n=0;n<2048;n++) {
            if (iPos==iBuffer.Length()) {
                iPos=0;
                if (iDemo.Read(iBuffer) || !iBuffer.Length()) {
                    iTimer->Cancel();
                    uiEndDemo(&iUi);
                    Refresh();
                    return 0;
                }
            }
            char byte=iBuffer[iPos++];
            if (byte=='\r') continue;
            parsed|=gpsByte(&iUi,&iReceiver,byte);
            if (byte=='\n' && iNewline) break;
            iNewline=(byte=='\n');
        }
        if (parsed) iMissed=0;
        else if (iMissed<5 && ++iMissed==5) {
            Mem::FillZ(&iReceiver,sizeof(iReceiver));
            iReceiver.sats=65535;
            uiFix(&iUi,0,0,0,65535,-1);
        }
        Refresh();
        return 1;
    }
    ~CNavitView() {
        delete iBt;
        delete iPause;
        delete iAhead;
        delete iTimer;
        delete iIdle;
        iDemo.Close();
        npClose(iUi.engine);
        // Its read buffer comes from iHeap.
        iMaps.Close();
        if (iHeap) {
            if (iPixels) iHeap->Free(iPixels);
#ifdef PALM_BENCH
            delete bench();
#endif
            Dll::FreeTls();
            iHeap->Close();
        }
        delete iGc;
        delete iDevice;
        delete iScreen;
        delete iBitmap;
    }
    void Save() {
#ifdef PALM_BENCH
        benchWrite(iCoeEnv->FsSession());
#endif
        if (iBt && !iLoading) iBt->Save(iCoeEnv->FsSession());
        if (iLoading || !iSaveAllowed) return;
        RFs& fs=iCoeEnv->FsSession();
        RFile prefs;
        _LIT(temp,"C:\\System\\Data\\NavitPocket.tmp");
        if (!prefs.Replace(fs,temp,EFileWrite)) {
            TInt err=prefs.Write(TPtrC8((TUint8 *)&iUi.prefs,sizeof(iUi.prefs)));
            if (!err) err=prefs.Flush();
            prefs.Close();
            if (!err) fs.Replace(temp,_L("C:\\System\\Data\\NavitPocket.dat"));
        }
    }
    void Refresh() {
        MARK('p',State());
        DrawNow();
        iCoeEnv->WsSession().Flush();
        MARK('q',State());
        if (iUi.x!=iSeenX || iUi.y!=iSeenY) {
            iSeenX=iUi.x; iSeenY=iUi.y;
            iMoved=User::TickCount();
        }
        if (!iLoading && !iAhead->IsActive() && !iPause->IsActive())
            iPause->Start(500000,500000,TCallBack(Paused,this));
    }
    static TInt Paused(TAny *ptr) {
        CNavitView *v=(CNavitView *)ptr;
        v->iPause->Cancel();
        v->iAhead->Start(TCallBack(ReadAhead,ptr));
        return 0;
    }
    // Read what the next zoom or route may need once nothing has been pressed for half a second.
    static TInt ReadAhead(TAny *ptr) {
        CNavitView *v=(CNavitView *)ptr;
        UI &ui=v->iUi;
        // Fixes come every second or so while driving.
        TBool still=!ui.valid || ui.paused || User::TickCount()-v->iMoved>96;
        return npIdle(ui.engine,536,200,ui.shift,still,!ui.screen);
    }
    int Key(int key) {
        if (iLoading || iDropKeys) return 0;
#ifdef PALM_BENCH
        if (key=='/') {
            for (TInt n=0;n<10;n++) { MARK('b',n); Refresh(); MARK('e',n); }
            markPhases(iUi.engine);
            return 0;
        }
        if (key=='#') {
            benchRoute(iCoeEnv->FsSession(),iUi.engine);
            benchWrite(iCoeEnv->FsSession());
            return 0;
        }
        MARK('K',key);
#endif
        iPause->Cancel();
        iAhead->Cancel();
        iBt->CheckAge();
        int demo=iUi.demo;
        if (uiKey(&iUi,key)) return 1;
        iBt->Action();
        if (iUi.demo!=demo) {
            iTimer->Cancel();
            if (iUi.demo) {
                TInt offset=0;
                iBuffer.Zero();
                iPos=iMissed=iNewline=0;
                Mem::FillZ(&iReceiver,sizeof(iReceiver));
                iReceiver.sats=65535;
                if (iDemo.Seek(ESeekStart,offset)) uiEndDemo(&iUi);
                else iTimer->Start(100000,1000000,TCallBack(Tick,this));
            }
        }
        if (iRouting) {
            iRouting=EFalse;
            iDropKeys=ETrue;
            iIdle->Start(TCallBack(Ready,this));
        }
        Refresh();
#ifdef PALM_BENCH
        markPhases(iUi.engine);
#endif
        return 0;
    }
#ifdef PALM_BENCH
    TUint32 State() const {
        return iUi.screen | (iLoading ? 0x100 : 0) | (iRouting ? 0x200 : 0) | (iUi.mapError ? 0x400 : 0) |
            (iUi.route ? 0x800 : 0) | (iUi.valid ? 0x1000 : 0) | (iUi.ahead ? 0x2000 : 0) | (iUi.cue&15)<<16;
    }
    TUint32 iStarted;
#endif
private:
    void Draw(const TRect&) const {
        if (iBt) iBt->CheckAge();
        Canvas canvas;
        canvas.gc=iGc;
        canvas.bitmap=iBitmap;
        canvas.pixels=iPixels;
        canvas.font=CEikonEnv::Static()->NormalFont();
        canvas.gc->UseFont(canvas.font);
        canvas.gc->SetBrushStyle(CGraphicsContext::ENullBrush);
        if (iLoading || iRouting) {
            box(&canvas,0,0,640,200,0x102d46);
            label(&canvas,0,84,640,"Navit Pocket",0xffffff,1);
            label(&canvas,0,116,640,npText(iUi.prefs.french,iLoading ? "Opening map..." : "Working..."),0x9de7de,1);
        } else uiPaint((UI *)&iUi,&canvas);
        canvas.gc->DiscardFont();
        SystemGc().BitBlt(TPoint(0,0),iScreen);
    }
    CIdle *iIdle;
    CPeriodic *iTimer,*iPause;
    CIdle *iAhead;
    long iSeenX,iSeenY;
    TUint iMoved;
    RFile iDemo;
    TBuf8<1024> iBuffer;
    TInt iPos,iMissed;
    TBool iSaveAllowed, iNewline, iLoading, iRouting, iDropKeys;
    Receiver iReceiver;
    RHeap *iHeap;
    TUint16 *iPixels;
    TMaps iMaps;
    CBtGps *iBt;
    UI iUi;
    CFbsBitmap *iBitmap;
    CFbsBitmap *iScreen;
    CFbsBitmapDevice *iDevice;
    CFbsBitGc *iGc;
};

class CNavitUi : public CEikAppUi {
public:
    void ConstructL() {
        BaseConstructL();
        iView=new(ELeave) CNavitView;
#ifdef PALM_BENCH
        iView->iStarted=User::FastCounter();
#endif
        iView->ConstructL();
        AddToStackL(iView);
    }
    ~CNavitUi() {
        if (iView) RemoveFromStack(iView);
        delete iView;
    }
private:
    void HandleCommandL(TInt cmd) {
        if (cmd==EEikCmdExit) { iView->Save(); Exit(); }
    }
    TKeyResponse HandleKeyEventL(const TKeyEvent& event,TEventCode type) {
#ifdef PALM_BENCH
        if (type==EEventKeyDown) MARK('D',event.iScanCode);
        if (type==EEventKeyUp) MARK('U',event.iScanCode);
#endif
        if (type!=EEventKey) return EKeyWasNotConsumed;
        TInt k=event.iCode;
        switch (k) {
        case EKeyUpArrow: k=256; break;
        case EKeyDownArrow: k=257; break;
        case EKeyLeftArrow: k=258; break;
        case EKeyRightArrow: k=259; break;
        default:
            if (k>=EKeyF1 && k<=EKeyF4) k=260+k-EKeyF1;
            else if (k>=EKeyDevice0 && k<=EKeyDevice3) k=260+k-EKeyDevice0;
            else if (k>255) return EKeyWasNotConsumed;
        }
        if (iView->Key(k)) HandleCommandL(EEikCmdExit);
        return EKeyWasConsumed;
    }
    CNavitView *iView;
};

class CNavitDocument : public CEikDocument {
public:
    CNavitDocument(CEikApplication& app):CEikDocument(app) {}
private:
    CEikAppUi *CreateAppUiL() { return new(ELeave) CNavitUi; }
};
class CNavitApplication : public CEikApplication {
private:
    TUid AppDllUid() const { return KNavitUid; }
    CApaDocument *CreateDocumentL() { return new(ELeave) CNavitDocument(*this); }
};
EXPORT_C CApaApplication *NewApplication() { return new CNavitApplication; }
GLDEF_C TInt E32Dll(TDllReason) { return KErrNone; }
