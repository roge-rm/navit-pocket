#include "ui.h"
#include "btstate.h"
#define NP_TRANSLATIONS
#include "language.h"
#define tr(text) npText(a->prefs.french,text)

#define NAVY 0x102d46UL
#define TEAL 0x006e73UL
#define MINT 0x9de7deUL
#define WHITE 0xffffffUL
#define RULE 0x27516aUL
#define ROWS 6

enum { MapView, MainMenu, Search, Nearby, Trip, Saved, Recent, Regions, GpsView, Settings, PointMenu, Failed, Stops, AddStop, More, About, Shortcuts };
enum { Up=256, Down, Left, Right, Key1, Key2, Key3, Key4, SaveResult };
static const char *const modes[]={"Driving","Cycling","Walking"};
static const char *const titles[]={"Search","Nearby","Route","Favourites","History","Maps","GPS","Settings"};
static const int symbols[]={0,1,14,2,3,23,4,5};

static char *number(char *s, unsigned long n) {
    if (n>=10) s=number(s,n/10);
    *s++='0'+n%10;
    *s=0;
    return s;
}

static void distance(UI *a,char *s, unsigned long m) {
    if (m>=1000) {
        s=number(s,m/1000);
        *s++=a->prefs.french ? ',' : '.';
        *s++='0'+m/100%10;
        *s++=' ';
        *s++='k';
    } else {
        s=number(s,m);
        *s++=' ';
    }
    *s++='m';
    *s=0;
}

static void duration(char *s, unsigned long sec) {
    s=number(s,(sec+59)/60);
    *s++=' ';
    *s++='m';
    *s++='i';
    *s++='n';
    *s=0;
}

static void commands(UI *a,void *c,const char *one,const char *two,const char *three,const char *four) {
    const char *names[4];
    int i;
    names[0]=one; names[1]=two; names[2]=three; names[3]=four;
    box(c,536,0,104,200,RULE);
    for (i=0;i<4;i++) {
        box(c,537,i*50,103,49+(i==3),!i && names[i] ? TEAL : NAVY);
        if (names[i]) label(c,540,i*50+25,97,tr(names[i]),WHITE,1);
    }
}

static void header(UI *a,void *c,int glyph,const char *title,const char *detail) {
    box(c,0,0,536,32,TEAL);
    icon(c,19,16,glyph);
    label(c,38,16,137,tr(title),WHITE,0);
    if (detail) label(c,176,16,276,detail,WHITE,0);
}

static void centreMark(void *c) {
    int i;
    for (i=0;i<2;i++) {
        unsigned long colour=i ? NAVY : WHITE;
        box(c,258+i,98+i,21-i*2,5-i*2,colour);
        box(c,266+i,90+i,5-i*2,21-i*2,colour);
    }
    box(c,266,98,5,5,TEAL);
}

#define OFF_ROUTE 5
#define SOON (5*64UL)

static void follow(UI *a,long x,long y) {
    a->cue=npGuide(a->engine,x,y,&a->ahead,&a->metres,&a->seconds);
    if (a->cue!=OFF_ROUTE) {
        a->missed=0;
        /* After a failed route, only once it has been on this one for a few seconds. */
        if (a->failed && a->ticks && a->ticks(a->owner)-a->offAt>=3*64UL) a->failed=0;
        if (!a->failed) a->wait=SOON;
    } else if (a->ticks) a->offAt=a->ticks(a->owner);
}

/* Automatic routes wait a while after any other. */
static void routed(UI *a,unsigned long wait) {
    a->missed=a->failed=0;
    a->wait=wait;
    if (a->ticks) a->routedAt=a->offAt=a->ticks(a->owner);
}

void uiEndDemo(UI *a) {
    int demo=a->demo;
    a->adding=a->missed=0;
    a->demo=a->valid=a->receiver=a->paused=0;
    a->screen=MapView;
    /* Without a receiver the trip stays where it was. */
    if (!demo) return;
    a->x=a->route ? a->startX : a->homeX;
    a->y=a->route ? a->startY : a->homeY;
    if (a->route) {
        npRewind(a->engine);
        follow(a,a->x,a->y);
    }
}

void uiFix(UI *a,int valid,long x,long y,int speed,int sats) {
    a->receiver=1;
    a->valid=valid;
    a->sats=sats;
    a->speed=speed;
    if (!valid) {
        if (a->ticks) a->offAt=a->ticks(a->owner);
        return;
    }
    a->fixX=x;
    a->fixY=y;
    if (a->route && !a->rerouting && !(a->paused && a->pinned)) follow(a,x,y);
}

int uiMissed(UI *a) {
    return a->valid && a->route && a->cue==OFF_ROUTE && !a->pinned && !a->demo && !a->rerouting;
}

int uiRerouteDue(UI *a) {
    return a->missed>=3 && uiMissed(a) && !a->paused && !a->mapError && a->screen==MapView &&
        a->ticks && a->ticks(a->owner)-a->routedAt>=a->wait;
}

void uiReroute(UI *a) {
    UIPlace left[7];
    long x=a->fixX,y=a->fixY;
    int i,err,failed,first=npNextStop(a->engine),n=a->stopCount-first;
    unsigned long wait=a->wait;
    for (i=0;i<n;i++) left[i]=a->stops[first+i];
    a->rerouting=1;
    if (a->busy) a->busy(a->owner);
    err=npReroute(a->engine,x,y,left,n,a->prefs.mode);
    a->rerouting=0;
    if (!err) {
        a->startX=x; a->startY=y;
        for (i=0;i<n;i++) a->stops[i]=left[i];
        a->stopCount=n;
        follow(a,x,y);
    }
    failed=err && err!=NP_STOPPED;
    /* Half a minute after one that failed or whose first road is too far from where it starts, then
     * twice as long each time up to four. */
    if (failed || (!err && a->cue==OFF_ROUTE))
        wait=wait<30*64UL ? 30*64UL : wait<240*64UL ? 2*wait : wait;
    else wait=SOON;
    routed(a,wait);
    a->failed=failed;
    /* The car has moved on meanwhile, or the receiver is gone. */
    if (a->valid) follow(a,a->fixX,a->fixY);
}

static int gpsDisconnected(UI *a) {
    return !a->demo && a->btState==BtOff && a->btError && !a->receiver;
}

static void gpsStatus(UI *a,void *c) {
    char buf[24],*s;
    if (gpsDisconnected(a) || a->btState==BtRetry || a->btState==BtSearching || a->btState==BtConnecting) {
        const char *status=gpsDisconnected(a) ? "GPS disconnected" :
                           a->btState==BtRetry ? "Reconnecting" : "Connecting";
        label(c,145,186,a->route ? 374 : 228,tr(status),0xffc578UL,1);
    } else if (!a->valid) {
        label(c,138,186,202,tr("No GPS fix"),0xffc578UL,1);
        if (a->sats>=0) {
            number(buf,a->sats);
            label(c,286,186,58,tr("Sats"),MINT,1);
            label(c,340,186,32,buf,MINT,1);
        }
    } else if (a->speed>=0 && a->speed<65535) {
        s=number(buf,a->speed);
        *s++=' '; *s++='k'; *s++='m'; *s++='/'; *s++='h'; *s=0;
        label(c,145,186,228,buf,WHITE,1);
    } else label(c,145,186,228,tr("GPS fix"),MINT,1);
}

/* Returns whether the map is what shows, with its place up to date. */
int uiFollow(UI *a) {
    if (a->valid && !a->paused && a->screen==MapView) {
        a->x=a->fixX;
        a->y=a->fixY;
    }
    return a->screen==MapView && a->engine;
}

static void mapScreen(UI *a,void *c) {
    static const char *const cues[]={"Continue","Turn left","Turn right","Turn around","Destination","Off route"};
    char buf[24];
    int mode=a->prefs.mode;
    uiFollow(a);
    a->mapError=!a->engine || drawMap(c,a->engine,a->x,a->y,a->shift,a->prefs.night);
    if (a->mapError) {
        box(c,0,0,536,200,NAVY);
        header(a,c,23,"Navit Pocket",0);
        label(c,0,110,536,tr(a->engine ? "Unable to draw this area" : "Unable to open map.bin"),WHITE,1);
        commands(a,c,a->engine ? "Centre" : 0,"Maps",0,"Quit");
        return;
    }
    centreMark(c);
    commands(a,c,"Menu",a->shift ? "Zoom in" : 0,a->shift<5 ? "Zoom out" : 0,a->route ? "Route" : "Nearby");
    box(c,0,172,536,28,NAVY);
    icon(c,19,186,17+mode);
    label(c,38,186,105,tr(modes[mode]),WHITE,0);
    if (a->paused && a->valid) {
        box(c,0,28,120,21,TEAL);
        label(c,0,38,120,tr("Browsing"),WHITE,1);
    } else if (a->demo) {
        box(c,0,28,55,21,TEAL);
        label(c,0,38,55,tr("Demo"),WHITE,1);
    }
    if (a->route) {
        box(c,0,0,536,28,NAVY);
        label(c,262,14,266,a->stops[npNextStop(a->engine)].name,WHITE,0);
        if ((a->receiver && !a->valid) || gpsDisconnected(a)) {
            icon(c,19,14,4);
            label(c,38,14,210,tr("Guidance paused"),WHITE,0);
            gpsStatus(a,c);
            return;
        }
        if (a->cue>=0 && a->cue<4) icon(c,19,14,8+a->cue);
        if (a->cue>=0 && a->cue<=5)
            label(c,38,14,121,tr(cues[a->cue]),WHITE,0);
        if (a->ahead && a->cue>=0 && a->cue<4) {
            distance(a,buf,a->ahead);
            label(c,161,14,88,buf,MINT,0);
        }
        if (a->cue==OFF_ROUTE) {
            if (a->valid) gpsStatus(a,c);
            return;
        }
        if (a->cue<0) {
            label(c,145,186,374,tr("Route unavailable"),0xffc578UL,1);
            return;
        }
        label(c,156,186,100,tr("Remaining"),MINT,0);
        distance(a,buf,a->metres);
        label(c,257,186,98,buf,WHITE,0);
        label(c,366,186,66,tr("Time"),MINT,0);
        duration(buf,a->seconds);
        label(c,435,186,99,buf,WHITE,0);
    } else {
        if (a->receiver || gpsDisconnected(a)) gpsStatus(a,c);
        else label(c,145,186,250,tr(a->pinned ? "Start set" : "Type to search"),MINT,1);
        distance(a,buf,npMetres(a->x,a->y,a->x+(64L<<a->shift),a->y));
        label(c,382,186,73,buf,WHITE,1);
        box(c,459,188,64,2,MINT);
        box(c,459,182,2,6,MINT);
        box(c,521,182,2,6,MINT);
    }
}

static const char *result(UI *a,int i,long *x,long *y) {
    if (a->screen==Stops) {
        *x=a->stops[i].x;
        *y=a->stops[i].y;
        return a->stops[i].name;
    }
    if (a->screen==Saved || a->screen==Recent) {
        UIBook *b=a->screen==Saved ? &a->prefs.saved : &a->prefs.recent;
        *x=b->places[i].x;
        *y=b->places[i].y;
        return b->places[i].name;
    }
    return npResult(a->engine,i,x,y);
}

static void listScreen(UI *a,void *c) {
    int first=a->selected/ROWS*ROWS,i;
    char buf[24],*end;
    end=number(buf,a->count ? a->selected+1 : 0);
    *end++='/';
    number(end,a->count);
    if (a->screen==Stops) header(a,c,14,"Stops",0);
    else if (a->screen==Regions) header(a,c,23,"Maps",a->regionFailed ? tr("Cannot open map") : 0);
    else if (a->screen==Search) header(a,c,0,a->scope==3 ? "Towns" : a->scope==2 ? "Wider area" : "Search",
                                      a->length ? a->query : tr("Type a name"));
    else header(a,c,symbols[a->screen-Search],titles[a->screen-Search],a->adding ? tr("Add stop") : 0);
    label(c,460,16,76,buf,MINT,1);
    if (!a->count) {
        label(c,0,112,536,tr(a->screen==Saved ? "No favourites" :
              a->screen==Recent ? "No recent destinations" :
              a->screen==Regions ? "No maps found" : "No matches"),MINT,1);
        commands(a,c,0,a->screen==Regions ? "Rescan" : 0,a->screen==Search ? "More" : 0,"Back");
        return;
    }
    for (i=first;i<first+ROWS && i<a->count;i++) {
        long x,y;
        const char *name=a->screen==Regions ? a->regionName(a->owner,i) : result(a,i,&x,&y);
        int top=32+(i-first)*28;
        if (!name) continue;
        box(c,0,top,536,27,i==a->selected ? TEAL : NAVY);
        box(c,0,top+27,536,1,RULE);
        icon(c,19,top+14,16);
        label(c,38,top+14,394,name,WHITE,0);
        if (a->screen==Regions) {
            if (i==a->regionIndex) label(c,437,top+14,96,tr("Current"),MINT,1);
        } else if (a->screen==Stops) {
            label(c,437,top+14,96,tr(i==a->count-1 ? "Destination" :
                  i==npNextStop(a->engine) ? "Next" : i<npNextStop(a->engine) ? "Passed" : ""),MINT,1);
        } else {
            distance(a,buf,npMetres(a->x,a->y,x,y));
            label(c,437,top+14,96,buf,MINT,1);
        }
    }
    if (a->screen==Regions) commands(a,c,"Open","Rescan",0,"Back");
    else if (a->screen==Stops) commands(a,c,a->count-npNextStop(a->engine)<7 ? "Add stop" : 0,"Show",
                                         a->selected>=npNextStop(a->engine) && a->selected<a->count-1 ? "Remove" : 0,"Back");
    else commands(a,c,a->adding ? "Add stop" : "Route here",a->adding ? 0 : "Show",
                  a->screen==Search ? "More" : a->adding ? 0 : a->screen==Nearby ? "Save" : "Remove","Back");
}

#include "btui.h"
#include "settings.h"

void uiPaint(UI *a,void *c) {
    int i,mode=a->prefs.mode;
    char buf[24];
    if (a->screen==MapView) { mapScreen(a,c); return; }
    box(c,0,0,536,200,NAVY);
    switch (a->screen) {
    case GpsView: btPaint(a,c); break;
    case More:
        header(a,c,0,"Search",a->query);
        label(c,0,110,536,tr("Search options"),WHITE,1);
        commands(a,c,"Wider area","Towns",a->count && !a->adding ? "Save" : 0,"Back");
        break;
    case AddStop:
        header(a,c,14,"Add stop",tr("Final destination"));
        label(c,0,110,536,a->destination.name,WHITE,1);
        commands(a,c,"Search","Nearby","Favourites","Back");
        break;
    case MainMenu:
        header(a,c,7,"Navit Pocket",0);
        for (i=0;i<8;i++) {
            int x=i%4*134,y=32+i/4*84;
            box(c,x,y,133,83,i==a->tile ? TEAL : NAVY);
            icon(c,x+67,y+28,symbols[i]);
            number(buf,i+1);
            label(c,x+8,y+15,22,buf,MINT,0);
            label(c,x,y+58,133,tr(titles[i]),WHITE,1);
            if (i%4) box(c,x-1,y,1,84,RULE);
        }
        box(c,0,115,536,1,RULE);
        commands(a,c,"Open","Map","Centre","Quit");
        break;
    case Settings: settingsScreen(a,c); break;
    case About: aboutScreen(a,c); break;
    case Shortcuts: shortcutsScreen(a,c); break;
    case Trip:
        header(a,c,14,"Route",tr(modes[mode]));
        if (a->route) {
            label(c,22,77,492,a->destination.name,WHITE,1);
            distance(a,buf,a->metres);
            label(c,0,135,268,buf,MINT,1);
            duration(buf,a->seconds);
            label(c,268,135,268,buf,MINT,1);
            commands(a,c,"Stops","Destination","Clear route","Back");
        } else {
            label(c,0,110,536,tr(a->pinned ? "Start set" : "Route from map centre"),WHITE,1);
            commands(a,c,"Search","Nearby",a->pinned ? "Clear start" : "Set start","Back");
        }
        break;
    case PointMenu:
        header(a,c,24,"Map centre",0);
        label(c,0,110,536,tr("Use this point"),WHITE,1);
        commands(a,c,"Set start",a->pinned ? "Route here" : 0,"Save","Back");
        break;
    case Failed:
        header(a,c,14,"Route",0);
        label(c,0,110,536,tr(a->tooLarge ? "Route too large" : "No route found"),WHITE,1);
        commands(a,c,"Map",0,0,"Back");
        break;
    default: listScreen(a,c);
    }
}

void uiInit(UI *a,Engine *engine,long x,long y) {
    unsigned i;
    for (i=0;i<sizeof(*a);i++) ((unsigned char *)a)[i]=0;
    a->engine=engine;
    a->x=a->homeX=x;
    a->y=a->homeY=y;
    a->shift=3;
}

static int validBook(const UIBook *b) {
    int i;
    if (b->count<0 || b->count>16) return 0;
    for (i=0;i<b->count;i++) {
        const UIPlace *p=b->places+i;
        if (!p->name[0] || p->name[55] || p->x< -20040000 || p->x>20040000 ||
            p->y< -21000000 || p->y>21000000) return 0;
    }
    return 1;
}

void uiRestore(UI *a,const UIPrefs *p) {
    if (p && p->mode>=0 && p->mode<=2 && (p->night==0 || p->night==1)
        && (p->french==0 || p->french==1) && !p->region[63]
        && validBook(&p->saved) && validBook(&p->recent)) a->prefs=*p;
}

static void remember(UIBook *b,const UIPlace *p) {
    int i;
    for (i=0;i<b->count;i++)
        if (b->places[i].x==p->x && b->places[i].y==p->y) break;
    if (i==b->count && b->count<16) b->count++;
    if (i==16) i--;
    for (;i;i--) b->places[i]=b->places[i-1];
    b->places[0]=*p;
}

static void show(UI *a,long x,long y) {
    a->paused=1;
    a->x=x;
    a->y=y;
    a->screen=MapView;
}

static void clearRoute(UI *a) {
    a->route=a->stopCount=a->adding=0;
    a->pinned=a->missed=0;
    npClear(a->engine);
}

static void pin(UI *a) {
    clearRoute(a);
    a->startX=a->x;
    a->startY=a->y;
    a->pinned=1;
    a->screen=MapView;
}

static void plan(UI *a,UIPlace *p) {
    int err;
    if (p!=&a->destination) {
        a->stopCount=1;
        a->stops[0]=*p;
    }
    a->adding=0;
    if (p!=&a->destination && !a->pinned) {
        a->startX=a->x; a->startY=a->y;
        if (a->valid && !a->paused) { a->startX=a->fixX; a->startY=a->fixY; }
    }
    a->destination=*p;
    a->route=0;
    if (a->busy) a->busy(a->owner);
    err=npItinerary(a->engine,a->startX,a->startY,a->stops,a->stopCount,a->prefs.mode);
    routed(a,SOON);
    a->tooLarge=err==32;
    if (err) {
        a->screen=Failed;
        return;
    }
    follow(a,a->startX,a->startY);
    if (a->cue<0) {
        clearRoute(a);
        a->screen=Failed;
        return;
    }
    a->route=1;
    remember(&a->prefs.recent,p);
    show(a,a->startX,a->startY);
    a->paused=a->pinned;
}

/* Recalculate only the unvisited part. Retry the old trip if a stop cannot be reached. */
static void editTrip(UI *a,const UIPlace *extra,int remove,int mode) {
    UIPlace old[7];
    int i,n=a->stopCount,first=npNextStop(a->engine),oldMode=a->prefs.mode,tooLarge;
    long x=a->startX,y=a->startY;
    for (i=0;i<n;i++) old[i]=a->stops[i];
    if (!a->pinned && a->valid) {
        a->startX=a->fixX;
        a->startY=a->fixY;
    } else if (first) {
        a->startX=old[first-1].x;
        a->startY=old[first-1].y;
    }
    a->prefs.mode=mode;
    a->stopCount=0;
    for (i=first;i<n-1;i++)
        if (i!=remove) a->stops[a->stopCount++]=old[i];
    if (extra) a->stops[a->stopCount++]=*extra;
    a->stops[a->stopCount++]=a->destination;
    plan(a,&a->destination);
    if (a->route) return;
    tooLarge=a->tooLarge;
    a->startX=x; a->startY=y;
    a->prefs.mode=oldMode;
    for (i=0;i<n;i++) a->stops[i]=old[i];
    a->stopCount=n;
    plan(a,&a->destination);
    if (a->route && a->valid && !a->pinned) follow(a,a->fixX,a->fixY);
    a->tooLarge=tooLarge;
    a->screen=Failed;
}

static void openList(UI *a,int screen) {
    a->screen=screen;
    a->selected=a->length=0;
    a->query[0]=0;
    a->scope=0;
    if (screen==Regions) {
        a->regionFailed=0;
        if (a->scanRegions) a->scanRegions(a->owner);
        a->count=a->regionName ? a->regionCount : 0;
        if (a->regionIndex>=0 && a->regionIndex<a->count) a->selected=a->regionIndex;
    } else if (screen==Stops) {
        a->count=a->stopCount;
        a->selected=npNextStop(a->engine);
    } else if (screen==Saved) a->count=a->prefs.saved.count;
    else if (screen==Recent) a->count=a->prefs.recent.count;
    else if (screen==Search || screen==Nearby)
        a->count=npSearch(a->engine,a->query,screen==Nearby);
}

static void listKey(UI *a,int key) {
    UIPlace p;
    const char *name;
    int i;
    if (a->screen==Search && (key==8 || (key>=32 && key<=255))) {
        if (key==8) {
            if (a->length) a->length--;
        } else if (a->length<31) a->query[a->length++]=(char)key;
        a->query[a->length]=0;
        a->selected=0;
        a->scope=0;
        a->count=npSearch(a->engine,a->query,0);
        return;
    }
    if (a->screen==Search && key==Key3) { a->screen=More; return; }
    if (a->screen==Regions && key==Key2) { openList(a,Regions); return; }
    if (!a->count) return;
    if (key==Down || key==Up || key==Left || key==Right) {
        a->selected+=key==Down ? 1 : key==Up ? -1 : key==Left ? -ROWS : ROWS;
        if (a->selected<0) a->selected=0;
        if (a->selected>=a->count) a->selected=a->count-1;
        return;
    }
    if (a->screen==Regions) {
        if ((key==Key1 || key==13) && a->openRegion) {
            if (a->busy) a->busy(a->owner);
            if (!a->openRegion(a->owner,a->selected)) { a->regionFailed=1; return; }
            a->regionIndex=a->selected;
            clearRoute(a);
            show(a,a->homeX,a->homeY);
            a->shift=3;
            a->mapError=0;
        }
        return;
    }
    if (a->screen==Stops) {
        if ((key==Key1 || key==13) && a->count-npNextStop(a->engine)<7) a->screen=AddStop;
        if (key==Key2) show(a,a->stops[a->selected].x,a->stops[a->selected].y);
        if (key==Key3 && a->selected>=npNextStop(a->engine) && a->selected<a->count-1) {
            editTrip(a,0,a->selected,a->prefs.mode);
        }
        return;
    }
    if (a->adding && key!=Key1 && key!=13) return;
    if (key==Key3 && (a->screen==Saved || a->screen==Recent)) {
        UIBook *b=a->screen==Saved ? &a->prefs.saved : &a->prefs.recent;
        b->count--;
        for (i=a->selected;i<b->count;i++) b->places[i]=b->places[i+1];
        a->count=b->count;
        if (a->selected && a->selected==a->count) a->selected--;
        return;
    }
    name=result(a,a->selected,&p.x,&p.y);
    if (!name) return;
    for (i=0;i<55 && name[i];i++) p.name[i]=name[i];
    for (;i<56;i++) p.name[i]=0;
    if (key==Key1 || key==13) {
        if (a->adding) {
            if (a->stopCount<1 || a->stopCount-npNextStop(a->engine)>=7) return;
            editTrip(a,&p,-1,a->prefs.mode);
        } else plan(a,&p);
    }
    if (key==Key2) show(a,p.x,p.y);
    if (key==Key3 || key==SaveResult) {
        remember(&a->prefs.saved,&p);
        openList(a,Saved);
    }
}

static void home(UI *a) {
    a->shift=3;
    show(a,a->homeX,a->homeY);
    if (a->route && a->valid) {
        a->pinned=0;
        follow(a,a->fixX,a->fixY);
    }
    a->paused=0;
}

int uiKey(UI *a,int key) {
    if (a->screen==GpsView) { btKey(a,key); return 0; }
    if (a->screen==MapView) {
        long step=48L<<a->shift;
        if (a->mapError || !a->engine) {
            if (key==Key1 && a->engine) home(a);
            if (key==Key2) openList(a,Regions);
            return key==Key4;
        }
        if (key>=Up && key<=Right) a->paused=1;
        switch (key) {
        case Left: if (a->x> -20040000+step) a->x-=step; break;
        case Right: if (a->x<20040000-step) a->x+=step; break;
        case Up: if (a->y<21000000-step) a->y+=step; break;
        case Down: if (a->y> -21000000+step) a->y-=step; break;
        case ' ': home(a); break;
        case 27: case Key1: a->screen=MainMenu; break;
        case 13: a->screen=PointMenu; break;
        case '+': case '=': case Key2: if (a->shift) a->shift--; break;
        case '-': case Key3: if (a->shift<5) a->shift++; break;
        case Key4: openList(a,a->route ? Trip : Nearby); break;
        default:
            if (key>=32 && key<=255) {
                openList(a,Search);
                listKey(a,key);
            }
        }
    } else if (a->screen==MainMenu) {
        if (key>='1' && key<='8') {
            a->tile=key-'1';
            key=13;
        }
        if (key==Key4) return 1;
        if (key==27 || key==Key2) a->screen=MapView;
        if (key==Key3) home(a);
        if (key==Left) a->tile=(a->tile+7)%8;
        if (key==Right) a->tile=(a->tile+1)%8;
        if (key==Up || key==Down) a->tile=(a->tile+4)%8;
        if (key==13 || key==Key1) openList(a,Search+a->tile);
    } else if (key==27 || key==Key4) {
        if (a->screen==About || a->screen==Shortcuts) a->screen=Settings;
        else if (a->screen==More) a->screen=Search;
        else if (a->adding) { a->adding=0; a->screen=AddStop; }
        else if (a->screen==AddStop) openList(a,Stops);
        else if (a->screen==Stops) a->screen=Trip;
        else a->screen=a->screen==PointMenu || a->screen==Failed ? MapView : MainMenu;
    } else if (a->screen==More) {
        if (key==Key3 && a->count && !a->adding) {
            a->screen=Search;
            listKey(a,SaveResult);
        } else if (key==Key1 || key==Key2 || key==13) {
            a->screen=Search;
            a->scope=key==Key2 ? 3 : 2;
            a->selected=0;
            if (a->busy) a->busy(a->owner);
            a->count=npSearch(a->engine,a->query,a->scope);
        }
    } else if (a->screen==AddStop) {
        if (key==Key1 || key==Key2 || key==Key3 || key==13) {
            a->adding=1;
            openList(a,key==Key3 ? Saved : key==Key2 ? Nearby : Search);
        }
    } else if (a->screen==Settings) {
        if (key==Up || key==Down) a->selected=(a->selected+(key==Down ? 1 : 2))%3;
        if (key==Key2) a->screen=Shortcuts;
        if (key==Key3) a->screen=About;
        if (key==Key1 || key==13 || key==Left || key==Right) {
            if (a->selected==0) {
                int mode=(a->prefs.mode+(key==Left ? 2 : 1))%3;
                if (a->route) editTrip(a,0,-1,mode);
                else {
                    a->prefs.mode=mode;
                    npMode(a->engine,mode);
                }
            } else if (a->selected==1) a->prefs.night=!a->prefs.night;
            else a->prefs.french=!a->prefs.french;
        }
    } else if (a->screen==Trip) {
        if (a->route) {
            if (key==Key1 || key==13) openList(a,Stops);
            if (key==Key2) show(a,a->destination.x,a->destination.y);
            if (key==Key3) { clearRoute(a); a->screen=MapView; }
        } else {
            if (key==Key1 || key==13) openList(a,Search);
            if (key==Key2) openList(a,Nearby);
            if (key==Key3) {
                if (a->pinned) { clearRoute(a); a->screen=MapView; }
                else pin(a);
            }
        }
    } else if (a->screen==PointMenu) {
        static const UIPlace point={0,0,"Map point"};
        static const UIPlace pointFr={0,0,"Point sur la carte"};
        UIPlace p=a->prefs.french ? pointFr : point;
        p.x=a->x;
        p.y=a->y;
        if (key==Key1 || key==13) pin(a);
        if (key==Key2 && a->pinned) plan(a,&p);
        if (key==Key3) {
            remember(&a->prefs.saved,&p);
            openList(a,Saved);
        }
    } else if (a->screen==Failed) {
        if (key==Key1 || key==13) a->screen=MapView;
    } else if (a->screen!=About && a->screen!=Shortcuts) listKey(a,key);
    return 0;
}
