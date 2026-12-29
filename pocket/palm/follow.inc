static void routeFromGPS(App *a) {
    a->pendingGPS=false;
    if (a->file || a->error || !a->loaded) { a->opened=trip; a->routeError=1; return; }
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
    preview(a);
    if (a->routeError) a->guidanceOn=false;
}

static void trackRoute(App *a) {
    Request *r=a->view;
    if (!a->pathCount) { a->guidanceOn=false; return; }
    r->op=GUIDE;
    r->path=(UInt32)a->path;
    r->pathCount=a->pathCount;
    r->legLimit=a->legEnd[a->nextStop];
    r->fix=a->gps.pos;
    r->progress=a->progress;
    if (PceNativeCall(a->fn,r)) { a->guidanceOn=false; return; }
    a->progress=r->progress;
    a->cue=r->instruction;
    a->ahead=r->ahead;
    if (a->cue==atEnd && a->nextStop<a->count-1) {
        a->progress=a->legEnd[a->nextStop++];
        while (a->nextStop<a->count-1 && a->legEnd[a->nextStop]==a->progress) a->nextStop++;
        a->cue=straightAhead;
        a->ahead=0;
    }
    if (a->cue!=offRoute) a->missed=0;
    else if (++a->missed>=3 && TimGetTicks()-a->lastRoute>=5*SysTicksPerSecond()) routeFromGPS(a);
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
    if (!a->guidanceOn || !a->pathCount || a->file || a->error) return;
    s=a->cue==turnLeft ? LANG("Left","Gauche") :
      a->cue==turnRight ? LANG("Right","Droite") :
      a->cue==turnBack ? LANG("U-turn","Demi-tour") :
      a->cue==offRoute ? LANG("Off route","Hors trajet") :
      a->cue==atEnd ? (a->gap>=30 ? LANG("End of route","Fin du trajet") : LANG("Arrived","Arriv\351e")) :
      LANG("Continue","Continuer");
    fill(0,0,a->w,BAR,NAVY);
    if (a->cue<=turnBack) {
        drawIcon(a,8+a->cue,11,11,false);
        if (a->ahead) {
            RGBColorType mint={0,140,235,217},old;
            StrPrintF(line,"%ld m",a->ahead);
            WinSetTextColorRGB(&mint,&old);
            FntSetFont(largeBoldFont);
            fitted(BAR,11,62,line);
            FntSetFont(boldFont);
            WinSetTextColorRGB(&old,NULL);
            fitted(BAR+62,11,a->w-BAR-62,s);
        } else fitted(BAR,11,a->w-BAR,s);
    } else fitted(0,11,a->w,s);
}
