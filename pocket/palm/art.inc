#define TILE ICON_SIZE

static Boolean loadArt(App *a) {
    Err err;
    a->artwork=DmGetResource('npUI',1000);
    if (!a->artwork || MemHandleSize(a->artwork)!=512UL+29UL*TILE*TILE) return false;
    a->icons=MemHandleLock(a->artwork);
    a->icon=BmpCreate(TILE,TILE,16,NULL,&err);
    if (!a->icon || !a->icons) return false;
    a->small=BmpCreateBitmapV3(a->icon,kDensityDouble,BmpGetBits(a->icon),NULL);
    return a->small!=NULL;
}

static void showIcon(App *a, Coord x, Coord y, UInt32 look) {
    Request *r=a->view;
    r->op=ICON;
    r->icon=(UInt32)BmpGetBits(a->icon);
    r->look=look;
    PceNativeCall(a->fn,r);
    WinDrawBitmap((BitmapType *)a->small,x-TILE/4,y-TILE/4);
}

static void drawIcon(App *a, UInt16 index, Coord x, Coord y, Boolean pressed) {
    Request *r=a->view;
    r->art=(UInt32)(a->icons+256)+(UInt32)index*TILE*TILE;
    r->under=(UInt32)a->icons;
    showIcon(a,x,y,pressed ? iconPressed : 0);
}

static void zoomDisc(App *a, UInt16 id, Coord cx, Coord cy, Boolean disabled) {
    Request *r=a->view;
    r->art=0;
    r->under=a->loaded ? (UInt32)BmpGetBits(a->bitmap) : 0;
    r->width=2*a->w;
    r->height=2*(a->h-BAR);
    r->night=a->night;
    r->column=2*(cx-a->dx);
    r->row=2*(cy-a->dy);
    showIcon(a,cx,cy,(a->pressed==id ? iconPressed : 0) | (id==plus ? iconPlus : 0) | (disabled ? iconDisabled : 0));
}
