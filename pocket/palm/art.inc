#define TILE 28

static Boolean loadArt(App *a) {
    Err err;
    a->artwork=DmGetResource('npUI',1000);
    if (!a->artwork || MemHandleSize(a->artwork)!=24UL*TILE*TILE*2) return false;
    a->icons=MemHandleLock(a->artwork);
    a->icon=BmpCreate(TILE,TILE,16,NULL,&err);
    if (!a->icon || !a->icons) return false;
    a->small=BmpCreateBitmapV3(a->icon,kDensityDouble,BmpGetBits(a->icon),NULL);
    return a->small!=NULL;
}

static void drawIcon(App *a, UInt16 index, Coord x, Coord y, Boolean pressed) {
    MemMove(BmpGetBits(a->icon),a->icons+(index*2+pressed)*TILE*TILE,TILE*TILE*2);
    WinDrawBitmap((BitmapType *)a->small,x-7,y-7);
}

/* Blend over the cached road bitmap without changing it. */
static void zoomDisc(App *a, UInt16 id, Coord cx, Coord cy, Boolean disabled) {
    UInt16 *dst=BmpGetBits(a->icon), *base=BmpGetBits(a->bitmap);
    Coord x,y;
    for (y=-14;y<14;y++) {
        Coord row=(cy-a->dy)*2+y;
        for (x=-14;x<14;x++) {
            Coord col=(cx-a->dx)*2+x;
            Int16 d=(2*x+1)*(2*x+1)+(2*y+1)*(2*y+1);
            UInt16 pixel=0xf7bd;
            if (a->loaded && col>=0 && row>=0 && col<2*a->w && row<2*(a->h-BAR))
                pixel=base[(UInt32)row*2*a->w+col];
            if (d<=26*26) {
                pixel=a->pressed==id ? 0x0370 : ((pixel>>2)&0x39e7)+0x0907;
                if ((y>=-1 && y<1 && x>=-6 && x<6) ||
                    (id==plus && x>=-1 && x<1 && y>=-6 && y<6))
                    pixel=disabled ? 0x8c91 : 0xffff;
            } else if (d<=28*28) pixel=0xffff;
            *dst++=pixel;
        }
    }
    WinDrawBitmap((BitmapType *)a->small,cx-7,cy-7);
}
