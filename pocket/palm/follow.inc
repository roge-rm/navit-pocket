static void routeFromGPS(App *a, Boolean automatic) {
    a->pendingGPS=false;
    if (loading(a) || a->error || !a->loaded) { a->opened=trip; a->routeError=1; return; }
    if (a->nextStop>1 && a->nextStop<a->count) {
        a->count-=a->nextStop-1;
        MemMove(a->itinerary+1,a->itinerary+a->nextStop,(a->count-1)*sizeof(Place));
    }
    a->nextStop=1;
    a->itinerary[0].x=a->gps.pos.x;
    a->itinerary[0].y=a->gps.pos.y;
    a->itinerary[0].kind=0;
    StrCopy(a->itinerary[0].name,"GPS");
    a->guidanceOn=true;
    a->lastRoute=TimGetTicks();
    a->pathCount=a->distance=0;
    a->opened=trip;
    preview(a,automatic);
    if (a->routeError) a->guidanceOn=false;
}

/* Match the last fix to the route and work out the next instruction. */
static Boolean followRoute(App *a) {
    Request *r=a->view;
    r->op=GUIDE;
    r->weights=(UInt32)(a->path+4096);
    r->path=(UInt32)a->path;
    r->pathCount=a->pathCount;
    r->legLimit=a->legEnd[a->nextStop];
    r->fix=a->gps.pos;
    r->progress=a->progress;
    if (PceNativeCall(a->fn,r)) { a->guidanceOn=false; return false; }
    a->progress=r->progress;
    a->cue=r->instruction;
    a->remaining=r->remaining;
    a->travelCost=r->travelCost;
    a->ahead=r->ahead;
    if (a->cue==atEnd && a->nextStop<a->count-1) {
        a->progress=a->legEnd[a->nextStop++];
        while (a->nextStop<a->count-1 && a->legEnd[a->nextStop]==a->progress) a->nextStop++;
        a->cue=straightAhead;
        a->ahead=0;
    }
    return true;
}

static void trackRoute(App *a) {
    if (!a->pathCount) { a->guidanceOn=false; return; }
    if (!followRoute(a)) return;
    if (a->cue!=offRoute) a->missed=0;
    else if (newMiss(&a->gps) && ++a->missed>=3 && TimGetTicks()-a->lastRoute>=5*SysTicksPerSecond()) {
        MARK('R',a->missed);
        routeFromGPS(a,true);
    }
}

/* On a long route, read the tiles a reroute from here would need every kilometre or so.
 * They stay in the store, which covers at least 2000 map units around here. */
static Boolean prepareRoute(App *a) {
    Int32 dx=a->gps.pos.x-a->readyX, dy=a->gps.pos.y-a->readyY;
    Int32 left=a->gps.pos.x, right=left, bottom=a->gps.pos.y, top=bottom, span;
    Place first;
    UInt16 i;
    UInt32 err;
    if (!a->store || !a->guidanceOn || !a->pathCount || !a->regional || !a->gps.valid || a->nextStop>=a->count ||
        (dx<0 ? -dx : dx)+(dy<0 ? -dy : dy) < 2000) return false;
    a->readyX=a->gps.pos.x;
    a->readyY=a->gps.pos.y;
    for (i=a->nextStop; i<a->count; i++) {
        Place *p=a->itinerary+i;
        if (p->x<left) left=p->x;
        if (p->x>right) right=p->x;
        if (p->y<bottom) bottom=p->y;
        if (p->y>top) top=p->y;
    }
    span=right-left>top-bottom ? right-left : top-bottom;
    if (span<=11000 || span>950000) return false;
    first=a->itinerary[a->nextStop-1];
    a->itinerary[a->nextStop-1].x=a->gps.pos.x;
    a->itinerary[a->nextStop-1].y=a->gps.pos.y;
    err=openArea(a,ROUTE_AREA,(left+right)/2,(bottom+top)/2,span/2+24000);
    a->itinerary[a->nextStop-1]=first;
    if (err) closeMap(a);
    else a->quiet=true;
    return !err;
}

static void drawGPS(App *a) {
    Request *v=a->view;
    Char line[48];
    const Char *s;
    if (!a->connected && !a->linkError && !a->sleeping) return;
    if (a->connected && a->gps.seen) {
        Int32 x=a->w/2+((a->gps.pos.x-v->x)>>(v->shift+1));
        Int32 y=(a->h-BAR)/2+((v->y-a->gps.pos.y)>>(v->shift+1));
        if (x>=6 && x<a->w-6 && y>=6 && y<a->h-BAR-6) {
            rounded(x-6,y-6,13,13,0xffffffUL,6);
            rounded(x-5,y-5,11,11,a->gps.valid ? 0x006abbUL : 0x657178UL,5);
        }
    }
    if (!a->gps.valid) {
        fill(0,0,a->w,BAR,0x993a22UL);
        text(a->w/2,BAR/2,gpsStatus(a));
        return;
    }
    if (!a->guidanceOn || !a->pathCount || loading(a) || a->error) return;
    s=a->cue==turnLeft ? LANG("Turn left","Tournez \340 gauche") :
      a->cue==turnRight ? LANG("Turn right","Tournez \340 droite") :
      a->cue==turnBack ? LANG("U-turn","Demi-tour") :
      a->cue==offRoute ? LANG("Off route","Hors trajet") :
      a->cue==atEnd ? (a->gap>=30 ? LANG("End of route","Fin du trajet") : LANG("Arrived","Arriv\351e")) :
      LANG("Continue","Continuer");
    if (a->cue<=turnBack && a->ahead) {
        RGBColorType mint={0,136,235,222},old;
        fill(0,0,a->w,30,NAVY);
        drawIcon(a,8+a->cue,14,15,false);
        distanceText(a,line,a->ahead);
        WinSetTextColorRGB(&mint,&old);
        FntSetFont(largeBoldFont);
        WinPaintChars(line,StrLen(line),29,1);
        WinSetTextColorRGB(&old,NULL);
        FntSetFont(stdFont);
        WinPaintChars(s,StrLen(s),29,17);
        FntSetFont(boldFont);
    } else {
        fill(0,0,a->w,BAR,NAVY);
        if (a->cue<=turnBack) drawIcon(a,8+a->cue,11,11,false);
        fitted(a->cue<=turnBack ? BAR : 0,11,a->w-(a->cue<=turnBack ? BAR : 0),s);
    }
}
