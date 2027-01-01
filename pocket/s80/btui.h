#include "btstate.h"

static void btPaint(UI *a,void *c) {
    char buf[32],*p;
    const char *status=tr("Off");
    int on=a->btState!=BtOff;
    if (a->btState==BtList || a->btState==BtScan) {
        int i,first=a->pairIndex/6*6;
        header(a,c,4,"Receivers",a->btState==BtScan ? tr("Searching...") : 0);
        if (!a->pairCount && a->btState==BtList) label(c,0,100,536,tr("None"),MINT,1);
        for (i=first;i<a->pairCount && i<first+6;i++) {
            int y=32+(i-first)*28;
            box(c,0,y,536,27,i==a->pairIndex ? TEAL : NAVY);
            label(c,18,y+14,500,a->paired[i],WHITE,0);
        }
        commands(a,c,a->pairCount ? "Connect" : 0,"Pair","Rescan","Back");
        return;
    }
    if (a->demo) status=tr("GPS demo");
    else switch (a->btState) {
    case BtSelecting: status=tr("Choose receiver"); break;
    case BtSearching: status=tr("Finding serial port"); break;
    case BtConnecting: status=tr("Connecting"); break;
    case BtReading: status=a->btAge>=5 ? tr("No data") : tr("Connected"); break;
    case BtRetry: status=tr("Reconnecting"); break;
    default: if (a->btError) status=tr("Connection failed");
    }
    header(a,c,4,"GPS",0);
    label(c,20,52,186,tr("Receiver"),WHITE,0);
    label(c,210,52,310,a->demo ? tr("GPS demo") :
          (a->btKnown ? a->btName : tr("None")),MINT,0);
    label(c,20,92,186,"Bluetooth",WHITE,0);
    label(c,210,92,242,status,MINT,0);
    if (a->btError) {
        p=buf;
        if (a->btError<0) *p++='-';
        number(p,a->btError<0 ? 0UL-(unsigned long)a->btError : (unsigned long)a->btError);
        label(c,452,92,80,buf,0xffc578UL,0);
    }
    label(c,20,132,186,tr("Position"),WHITE,0);
    label(c,210,132,310,a->valid ? tr("GPS fix") : tr("No GPS fix"),MINT,0);
    label(c,20,172,186,tr("Satellites used"),WHITE,0);
    number(buf,a->sats>0 ? a->sats : 0);
    label(c,210,172,84,a->receiver && a->sats>=0 ? buf : "-",MINT,0);
    if (a->valid && a->speed>=0 && a->speed<65535) {
        p=number(buf,a->speed);
        *p++=' '; *p++='k'; *p++='m'; *p++='/'; *p++='h'; *p=0;
        label(c,308,172,202,buf,WHITE,0);
    }
    commands(a,c,a->demo ? 0 : on ? "Disconnect" : a->btKnown ? "Connect" : "Find GPS",
             !on && !a->demo && a->btKnown ? "Change" : 0,
             !on && a->demoAvailable ? (a->demo ? "Stop demo" : "GPS demo") : 0,"Back");
}

static void btKey(UI *a,int key) {
    if (a->btState==BtList || a->btState==BtScan) {
        if (key==Up && a->pairIndex) a->pairIndex--;
        if (key==Down && a->pairIndex+1<a->pairCount) a->pairIndex++;
        if ((key==Key1 || key==13) && a->pairCount) a->btAction=BtChoose;
        if (key==Key3) a->btAction=BtFind;
        if (key==Key2) a->btAction=BtPair;
        if (key==Key4 || key==27) a->btAction=BtStop;
        return;
    }
    if (key==Key4 || key==27) a->screen=MainMenu;
    else if ((key==Key1 || key==13) && !a->demo)
        a->btAction=a->btState ? BtStop : a->btKnown ? BtConnect : BtFind;
    else if (key==Key2 && a->btKnown && !a->btState && !a->demo) a->btAction=BtFind;
    else if (key==Key3 && a->demoAvailable && !a->btState) {
        int start=!a->demo;
        /* Starting one goes back to the start of the trip too. */
        a->demo=1;
        uiEndDemo(a);
        a->btError=0;
        a->demo=start;
    }
}
