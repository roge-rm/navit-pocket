#ifndef NP_BT_H
#define NP_BT_H
#include <es_sock.h>
#include <bt_sock.h>
#include <btsdp.h>
#include <btextnotifiers.h>
#include "btstate.h"

class CBtGps : public CActive, public MSdpAgentNotifier, public MSdpAttributeValueVisitor {
public:
    static CBtGps *NewL(UI &ui,TCallBack refresh) {
        CBtGps *self=new(ELeave) CBtGps(ui,refresh);
        CleanupStack::PushL(self);
        self->iClock=CPeriodic::NewL(EPriorityLow);
        self->iShow=CPeriodic::NewL(EPriorityLow);
        CleanupStack::Pop(self);
        return self;
    }
    ~CBtGps() {
        delete iClock;
        delete iShow;
#ifdef PALM_BENCH
        delete iFeeder;
        delete iFeed;
#endif
        CloseLink();
    }
#ifdef PALM_BENCH
    // A receiver on a schedule. Each line starts with its time in ms after connecting.
    TBool StartFeed() {
        if (!iFeed) return EFalse;
        iFeedPos=0;
        iFeedStart=User::FastCounter();
        iFeedTick=User::TickCount();
        iUi.btState=BtReading;
        if (!iUi.pinned) iUi.paused=0;
        iLast.UniversalTime();
        iUi.btAge=0;
        uiFix(&iUi,0,0,0,65535,-1);
        Mem::FillZ(&iParser,sizeof(iParser));
        iParser.sats=65535;
        iClock->Start(1000000,1000000,TCallBack(Tick,this));
        iFeeder->Start(15625,15625,TCallBack(Feed,this));
        return ETrue;
    }
    static TInt Feed(TAny *ptr) { return ((CBtGps *)ptr)->Deliver(); }
    TInt Deliver() {
        while (iFeedPos<iFeed->Length()) {
            TInt due=0,i=iFeedPos;
            while ((*iFeed)[i]>='0' && (*iFeed)[i]<='9') due=due*10+(*iFeed)[i++]-'0';
            if ((TInt)(User::TickCount()-iFeedTick)*1000/64<due) return 1;
            benchMark('F',due);
            while (i<iFeed->Length()) {
                char c=(*iFeed)[i++];
                if (gpsByte(&iUi,&iParser,c)) {
                    Parsed();
                    benchMark('f',iUi.fixX);
                }
                if (c=='\n') break;
            }
            iFeedPos=i;
        }
        return 0;
    }
#endif
    void Load(RFs &fs) {
        RFile f;
#ifdef PALM_BENCH
        TInt size=0;
        if (!f.Open(fs,_L("D:\\Navit\\bench.nmea"),EFileRead)) {
            f.Size(size);
            iFeed=HBufC8::New(size);
            iFeeder=CPeriodic::New(EPriorityStandard);
            if (iFeed) {
                TPtr8 to(iFeed->Des());
                f.Read(to);
                iUi.btKnown=1;
            }
            f.Close();
            return;
        }
#endif
        if (!f.Open(fs,_L("C:\\System\\Data\\NavitGps.dat"),EFileRead)) {
            TBuf8<6> addr;
            if (!f.Read(addr) && addr.Length()==6) {
                iAddress=TBTDevAddr(addr);
                ShowAddress();
            }
            f.Close();
        }
    }
    void Save(RFs &fs) {
        if (!iChanged) return;
        RFile f;
        _LIT(tmp,"C:\\System\\Data\\NavitGps.tmp");
        if (!f.Replace(fs,tmp,EFileWrite)) {
            TInt err=f.Write(iAddress.Des());
            if (!err) err=f.Flush();
            f.Close();
            if (!err) fs.Replace(tmp,_L("C:\\System\\Data\\NavitGps.dat"));
        }
    }
    void CheckAge() {
        if (iUi.btState!=BtReading) return;
        TTime now;
        now.UniversalTime();
        TTimeIntervalSeconds elapsed;
        if (now.SecondsFrom(iLast,elapsed) || elapsed.Int()<0) iUi.btAge=30;
        else iUi.btAge=elapsed.Int();
        if (iUi.btAge>=5 && (iUi.valid || iUi.sats>=0)) {
            Mem::FillZ(&iParser,sizeof(iParser));
            iParser.sats=65535;
            uiFix(&iUi,0,0,0,65535,-1);
            iDirty=ETrue;
        }
    }
    void Action() {
        TInt action=iUi.btAction;
        if (!action) return;
        iUi.btAction=BtNone;
        if (action==BtStop && iUi.receiver && iUi.route) {
            int screen=iUi.screen;
            uiEndDemo(&iUi);
            iUi.screen=screen;
        }
        Stop(0);
        if (action==BtChoose && iUi.pairIndex>=0 && iUi.pairIndex<iUi.pairCount) {
            iAddress=iDevices[iUi.pairIndex];
            ShowAddress();
            Mem::Copy(iUi.btName,iUi.paired[iUi.pairIndex],48);
            iChanged=ETrue;
            Discover();
            return;
        }
        if (action==BtFind && Scan()) return;
        if (action==BtPair || action==BtFind) {
            TInt err=iPicker.Connect();
            if (err) { Stop(err); return; }
            iUi.btState=BtSelecting;
            iParams().SetUUID(TUUID(0x1101));
            iPicker.StartNotifierAndGetResponse(iStatus,KDeviceSelectionNotifierUid,iParams,iReply);
            SetActive();
        } else if (action==BtConnect && iUi.btKnown) {
#ifdef PALM_BENCH
            if (StartFeed()) return;
#endif
            Discover();
        }
    }
private:
    CBtGps(UI &ui,TCallBack refresh):CActive(EPriorityStandard),iUi(ui),iRefresh(refresh) {
        CActiveScheduler::Add(this);
    }
    TBool Scan() {
        iUi.pairCount=iUi.pairIndex=0;
        TInt err=iServer.Connect();
        if (!err) err=iResolver.Open(iServer,KBTAddrFamily,KBTLinkManager);
        if (err) { CloseLink(); return EFalse; }
        iUi.btState=BtScan;
        iInquiry.SetIAC(KGIAC);
        iInquiry.SetAction(KHostResInquiry|KHostResName);
        iResolver.GetByAddress(iInquiry,iFound,iStatus);
        SetActive();
        return ETrue;
    }
    void Found(TInt err) {
        if (!err) {
            TInt n=iUi.pairCount++;
            iDevices[n]=TInquirySockAddr::Cast(iFound().iAddr).BTAddr();
            TBuf<48> name;
            name.Copy(iFound().iName.Left(47));
            if (!name.Length()) iDevices[n].GetReadable(name,_L(""),_L(":"),_L(""));
            for (TInt j=0;j<name.Length();j++) iUi.paired[n][j]=name[j]<256 ? (char)name[j] : '?';
            iUi.paired[n][name.Length()]=0;
            if (iUi.pairCount<16) {
                iResolver.Next(iFound,iStatus);
                SetActive();
                return;
            }
        }
        CloseLink();
        iUi.btState=BtList;
        if (!iUi.pairCount && err!=KErrEof) iUi.btError=err;
    }
    void ShowAddress() {
        TBuf<24> addr;
        iAddress.GetReadable(addr,_L(""),_L(":"),_L(""));
        TInt j=0;
        for (;j<addr.Length();j++) iUi.btName[j]=(char)addr[j];
        iUi.btName[j]=0;
        iUi.btKnown=1;
    }
    void DoCancel() {
        switch (iUi.btState) {
        case BtScan: iResolver.Cancel(); break;
        case BtSelecting: iPicker.CancelNotifier(KDeviceSelectionNotifierUid); break;
        case BtConnecting: iSocket.CancelConnect(); break;
        case BtReading: iSocket.CancelRecv(); break;
        }
    }
    void CloseLink() {
        Cancel();
        iPicker.Close();
        delete iAgent;
        iAgent=NULL;
        iResolver.Close();
        iSocket.Close();
        iServer.Close();
    }
    void Stop(TInt err) {
        iClock->Cancel();
        iShow->Cancel();
#ifdef PALM_BENCH
        if (iFeeder) iFeeder->Cancel();
#endif
        CloseLink();
        iUi.btState=BtOff;
        iUi.btError=err;
        iUi.receiver=0;
        iUi.valid=iUi.btAge=0;
        iUi.sats=-1;
        iDirty=EFalse;
        iRetries=0;
    }
    void Failed(TInt err) {
        if (err==KErrCancel || ++iRetries>3) {
            Stop(err==KErrCancel ? 0 : err);
            if (iUi.route) {
                int screen=iUi.screen;
                uiEndDemo(&iUi);
                iUi.screen=screen;
            }
            return;
        }
        CloseLink();
        uiFix(&iUi,0,0,0,65535,-1);
        iUi.btError=err;
        iUi.btState=BtRetry;
        iTicks=0;
    }
    void Discover() {
        if (!iClock->IsActive()) iClock->Start(1000000,1000000,TCallBack(Tick,this));
        uiFix(&iUi,0,0,0,65535,-1);
        iUi.btState=BtSearching;
        iUi.btError=iTicks=iChannel=iResult=iDone=iRfcomm=0;
        TRAPD(err,SearchL());
        if (err) Failed(err);
    }
    void SearchL() {
        iAgent=CSdpAgent::NewL(*this,iAddress);
        CSdpSearchPattern *filter=CSdpSearchPattern::NewL();
        CleanupStack::PushL(filter);
        filter->AddL(TUUID(0x1101));
        iAgent->SetRecordFilterL(*filter);
        CleanupStack::PopAndDestroy(filter);
        iAgent->NextRecordRequestL();
    }
    void NextRecordRequestComplete(TInt err,TSdpServRecordHandle handle,TInt count) {
        if (err || !count) { iResult=err ? err : KErrNotFound; iDone=1; return; }
        TRAPD(res,iAgent->AttributeRequestL(handle,KSdpAttrIdProtocolDescriptorList));
        if (res) { iResult=res; iDone=1; }
    }
    void AttributeRequestResult(TSdpServRecordHandle,TSdpAttributeID id,CSdpAttrValue *v) {
        if (v && id==KSdpAttrIdProtocolDescriptorList) {
            TRAPD(err,v->AcceptVisitorL(*this));
            if (err) iResult=err;
        }
        delete v;
    }
    void AttributeRequestComplete(TSdpServRecordHandle,TInt err) {
        if (err) iResult=err;
        iDone=1;
    }
    void StartListL(CSdpAttrValueList &) { iRfcomm=0; }
    void EndListL() { iRfcomm=0; }
    void VisitAttributeValueL(CSdpAttrValue &v,TSdpElementType type) {
        if (iRfcomm && type==ETypeUint && v.DataSize()==1) iChannel=v.Uint();
        iRfcomm=type==ETypeUUID && v.UUID()==TUUID(KRFCOMM);
    }
    void Connect() {
        // The agent owns its callback stack. Release it on the next clock tick.
        delete iAgent;
        iAgent=NULL;
        if (iResult || iChannel<1 || iChannel>30) {
            Failed(iResult ? iResult : KErrNotFound);
            return;
        }
        TInt err=iServer.Connect();
        if (!err) err=iSocket.Open(iServer,KBTAddrFamily,KSockStream,KRFCOMM);
        if (err) { Failed(err); return; }
        iRemote.SetBTAddr(iAddress);
        iRemote.SetPort(iChannel);
        iTicks=0;
        iUi.btState=BtConnecting;
        iSocket.Connect(iRemote,iStatus);
        SetActive();
    }
    void Receive() {
        iBuffer.Zero();
        iSocket.RecvOneOrMore(iBuffer,0,iStatus,iLength);
        SetActive();
    }
    void RunL() {
        TInt err=iStatus.Int();
        if (iUi.btState==BtScan) Found(err);
        else if (iUi.btState==BtSelecting) {
            iPicker.CancelNotifier(KDeviceSelectionNotifierUid);
            iPicker.Close();
            if (err || !iReply().IsValidBDAddr()) {
                Stop(err==KErrCancel ? 0 : err);
                Scan();
            }
            else {
                iAddress=iReply().BDAddr();
                ShowAddress();
                iChanged=ETrue;
                if (iReply().IsValidDeviceName()) {
                    const TDesC &name=iReply().DeviceName();
                    TInt j=0;
                    for (;j<name.Length() && j<47;j++)
                        iUi.btName[j]=name[j]>=32 && name[j]<127 ? (char)name[j] : '?';
                    if (j) iUi.btName[j]=0;
                }
                Discover();
            }
        } else if (err) Failed(err);
        else if (iUi.btState==BtConnecting) {
            iUi.btState=BtReading;
            if (!iUi.pinned) iUi.paused=0;
            iLast.UniversalTime();
            iUi.btAge=0;
            uiFix(&iUi,0,0,0,65535,-1);
            Mem::FillZ(&iParser,sizeof(iParser));
            iParser.sats=65535;
            Receive();
        } else if (!iBuffer.Length()) Failed(KErrEof);
        else {
            for (TInt n=0;n<iBuffer.Length();n++)
                if (gpsByte(&iUi,&iParser,(char)iBuffer[n])) Parsed();
            Receive();
            return;
        }
        iRefresh.CallBack();
    }
    // Wait a moment for the rest of a burst, but not long enough to hold up a steady stream.
    void Parsed() {
        iLast.UniversalTime();
        iUi.btAge=iRetries=0;
        iDirty=ETrue;
        TUint now=User::TickCount();
        if (!iShow->IsActive()) iBurst=now;
        else if (now-iBurst>6) return;
        else iShow->Cancel();
        ShowSoon();
    }
    void ShowSoon() {
        iDue=User::TickCount()+5;
        iShow->Start(50000,1000000,TCallBack(Show,this));
    }
    static TInt Show(TAny *ptr) {
        ((CBtGps *)ptr)->ShowFix();
        return 0;
    }
    void ShowFix() {
        iShow->Cancel();
        // After the UI was blocked, newer sentences are still waiting in the socket.
        if ((TInt)(User::TickCount()-iDue)>6) {
            iBurst=User::TickCount();
            ShowSoon();
        } else if (iDirty) {
            iDirty=EFalse;
            iRefresh.CallBack();
        }
    }
    static TInt Tick(TAny *ptr) {
        return ((CBtGps *)ptr)->Watch();
    }
    TInt Watch() {
        ++iTicks;
        switch (iUi.btState) {
        case BtSearching:
            if (iDone) { Connect(); break; }
            if (iTicks>=30) Failed(KErrTimedOut); else return 1;
            break;
        case BtConnecting:
            if (iTicks>=60) Failed(KErrTimedOut); else return 1;
            break;
        case BtRetry:
            if (iTicks>=5*iRetries) Discover(); else return 1;
            break;
        case BtReading:
            // New fixes are shown by iShow. This shows the loss of one.
            CheckAge();
            if (iUi.btAge>=30) Failed(KErrTimedOut);
            else if (!iDirty || iShow->IsActive()) return 1;
            iDirty=EFalse;
            break;
        default: return 0;
        }
        iRefresh.CallBack();
        return iUi.btState!=BtOff;
    }
    UI &iUi;
    TCallBack iRefresh;
    CPeriodic *iClock,*iShow;
    TUint iBurst,iDue;
    RNotifier iPicker;
    TBTDeviceSelectionParamsPckg iParams;
    TBTDeviceResponseParamsPckg iReply;
    TBTDevAddr iAddress,iDevices[16];
    CSdpAgent *iAgent;
    RHostResolver iResolver;
    TNameEntry iFound;
    TInquirySockAddr iInquiry;
    TTime iLast;
    RSocketServ iServer;
    RSocket iSocket;
    TRfcommSockAddr iRemote;
    TSockXfrLength iLength;
    TBuf8<1024> iBuffer;
    Receiver iParser;
    TInt iTicks,iChannel,iResult,iDone,iRfcomm,iRetries;
    TBool iDirty,iChanged;
#ifdef PALM_BENCH
    HBufC8 *iFeed;
    CPeriodic *iFeeder;
    TInt iFeedPos;
    TUint32 iFeedStart,iFeedTick;
#endif
};
#endif
