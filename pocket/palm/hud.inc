static void revealZoom(App *a) {
    a->zoomShown=true;
    a->zoomTick=TimGetTicks();
}

static void tripBar(App *a, Coord top) {
    Char buf[28];
    Receiver *g=&a->gps;
    Coord w=a->w-2*BAR;

    if (a->error) {
        fill(0,top,a->w-BAR,BAR,a->pressed==retry ? NAVY : TEAL);
        fitted(0,top+11,a->w-BAR,title(a,retry));
        fill(a->w-BAR,top,BAR,BAR,a->pressed==menu ? NAVY : TEAL);
        drawIcon(a,7,a->w-12,top+11,a->pressed==menu);
        return;
    }
    fill(0,top,BAR,BAR,a->pressed==trip ? 0x146c80UL : TEAL);
    fill(a->w-BAR,top,BAR,BAR,a->pressed==menu ? 0x146c80UL : TEAL);
    drawIcon(a,6,11,top+11,a->pressed==trip);
    drawIcon(a,7,a->w-12,top+11,a->pressed==menu);
    fill(BAR,top,w,BAR,NAVY);
    if (a->connected && g->valid) {
        FontID prior=FntSetFont(stdFont);
        RGBColorType mint={0,188,227,229},old;
        WinSetTextColorRGB(&mint,&old);
        fitted(BAR,top+5,w/2,LANG("Speed","Vitesse"));
        fitted(a->w/2,top+5,w/2,LANG("Course","Cap"));
        WinSetTextColorRGB(&old,NULL);
        FntSetFont(prior);
        StrPrintF(buf,"%d km/h",g->speed);
        fitted(BAR,top+16,w/2,g->speed==65535 ? "--" : buf);
        StrPrintF(buf,"%d\260",g->course);
        fitted(a->w/2,top+16,w/2,g->course==65535 ? "--" : buf);
    } else fitted(BAR,top+11,w,a->connected || a->linkError ? "GPS" : modeName(a));
}

/* Palm coordinates are half the physical pixels on a high density display. */
static UInt16 controls(App *a, Boolean draw, Coord x, Coord y) {
    Coord top=a->h-BAR;
    if (a->opened) return panel(a,draw,x,y);
    if (draw) tripBar(a,top);
    if (y>=top) {
        if (a->error) return x<a->w-BAR ? retry : menu;
        if (x<BAR) return trip;
        if (x>=a->w-BAR) return menu;
        return a->connected || a->linkError ? gpsPanel : chooseMode;
    }
    if (a->pinned || a->zoomShown) {
        if (draw) {
            zoomDisc(a,plus,a->w-11,top-35,a->view->shift==1);
            zoomDisc(a,minus,a->w-11,top-13,a->view->shift>=(a->view->regional ? a->overview : 5));
        }
        if (x>=a->w-22 && y>=top-46 && y<top-2) return y<top-24 ? plus : minus;
    }
    if (y<BAR && !a->gps.valid && (a->connected || a->linkError) && !a->file && !a->error)
        return gpsPanel;
    return pan;
}
