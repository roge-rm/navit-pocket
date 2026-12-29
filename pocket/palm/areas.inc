/* Optional geometry for the local map. Each ring ends at a break or the next record. */
#define RING_BREAK (-32768)
typedef struct {
    int kind, start, end, ring, x, left, top, right, bottom;
} AreaState;

static int surface(Word type) {
    switch (type) {
    case type_poly_airport: case type_poly_airfield: case type_poly_industry:
    case type_poly_commercial: case type_poly_retail: case type_poly_railway: return 1;
    case type_poly_park: case type_poly_meadow: case type_poly_garden:
    case type_poly_golf_course: case type_poly_recreation_ground:
    case type_poly_village_green: case type_poly_greenfield: return 2;
    case type_poly_scrub: case type_poly_wood: return 3;
    case type_poly_car_parking: case type_poly_apron: return 4;
    case type_poly_terminal: return 5;
    case type_poly_water: case type_poly_water_tiled: case type_poly_reservoir:
    case type_poly_basin: case type_poly_swimming_pool: return 6;
    default: return 0;
    }
}

static void areaWord(Request *r, AreaState *a, PlaceState *p, Word pos, Word len,
                     Word type, Word coords, Word w) {
    short *buf=(short *)swap(r->areas);
    int radius=swap(r->radius), step=radius<=2000 ? 4 : radius<=4608 ? 20 : 32;
    if (pos==2) {
        a->kind=coords>=6 ? surface(type) : 0;
        a->start=swap(r->areaUsed);
        a->end=a->ring=a->start+6;
        a->left=a->top=32767;
        a->right=a->bottom=-32767;
        return;
    }
    if (!a->kind) return;
    if (pos<3+coords || (p->key==place_attr_poly_hole && pos>p->attr+1)) {
        if (a->end+2>(int)(BLOCK/2)) { a->kind=0; return; }
        if (pos>=3+coords && pos==p->attr+2) {
            if (p->next-pos-1!=2*w || w<3 || w>BLOCK/4 || a->end-a->ring<6) {
                a->kind=0;
                return;
            }
            buf[a->end++]=RING_BREAK;
            buf[a->end++]=0;
            a->ring=a->end;
        } else if ((pos<3+coords ? pos : pos-p->attr)&1) a->x=w;
        else {
            int x,y;
            if (a->x<(int)swap(r->originX)-32767 || a->x>(int)swap(r->originX)+32767 ||
                (int)w<(int)swap(r->originY)-32767 || (int)w>(int)swap(r->originY)+32767) {
                a->kind=0;
                return;
            }
            x=a->x-(int)swap(r->originX);
            y=(int)swap(r->originY)-(int)w;
            if (a->end==a->ring || x-buf[a->end-2]>=step || buf[a->end-2]-x>=step ||
                y-buf[a->end-1]>=step || buf[a->end-1]-y>=step) {
                buf[a->end++]=x; buf[a->end++]=y;
                if (x<a->left) a->left=x;
                if (x>a->right) a->right=x;
                if (y<a->top) a->top=y;
                if (y>a->bottom) a->bottom=y;
            }
        }
    }
    if (pos+1==len && a->end-a->ring>=6 && a->left<=radius && a->right>=-radius &&
        a->top<=radius && a->bottom>=-radius && a->right-a->left>=2*step && a->bottom-a->top>=2*step) {
        short *h=buf+a->start;
        h[0]=a->end-a->start; h[1]=a->kind;
        h[2]=a->left; h[3]=a->top; h[4]=a->right; h[5]=a->bottom;
        r->areaUsed=swap(a->end);
    }
}

/* The Palm ARM target has no integer divide. The slope is in 1/256 pixel units. */
static int slope(int dx, unsigned dy) {
    unsigned n=(dx<0 ? -dx : dx)*256U, bit=1, q=0;
    while (dy<n) { dy<<=1; bit<<=1; }
    while (bit) {
        if (n>=dy) { n-=dy; q|=bit; }
        dy>>=1; bit>>=1;
    }
    return dx<0 ? -(int)q : (int)q;
}

/* Reuse the place index after decoding. Even-odd spans leave inner rings clear. */
static void fillArea(View *v, short *h, Pixel colour, unsigned short *rows) {
    int first=6, used=v->height, top, bottom, y;
    int dx=v->dx+(v->width/2<<v->shift), dy=v->dy+(v->height/2<<v->shift);
    if (h[4]+dx<0 || h[5]+dy<0 || h[2]+dx>=v->width<<v->shift ||
        h[3]+dy>=v->height<<v->shift) return;
    top=(h[3]+dy)>>v->shift;
    bottom=(h[5]+dy)>>v->shift;
    if (top<0) top=0;
    if (bottom>v->height) bottom=v->height;
    for (y=top;y<bottom;y++) rows[y]=0;
    while (first<h[0]) {
        int end=first, i, j;
        while (end<h[0] && h[end]!=RING_BREAK) end+=2;
        for (i=first,j=end-2;i<end;j=i,i+=2) {
            int lo=h[i+1]<h[j+1] ? i : j, hi=lo==i ? j : i;
            int a=(h[lo+1]+dy)>>v->shift, b=(h[hi+1]+dy)>>v->shift;
            int x, delta;
            if (a==b || b<=0 || a>=v->height) continue;
            x=(h[lo]+dx)>>v->shift;
            delta=slope(((h[hi]+dx)>>v->shift)-x,b-a);
            x=x*256+delta/2+128;
            if (a<0) { x-=a*delta; a=0; }
            if (b>v->height) b=v->height;
            if (used+2*(b-a)>5120) return;
            for (y=a;y<b;y++,x+=delta) {
                int link=y, col=x>>8;
                if (col<0) col=0;
                if (col>v->width) col=v->width;
                while (rows[link] && rows[rows[link]+1]<col) link=rows[link];
                rows[used]=rows[link]; rows[used+1]=col;
                rows[link]=used; used+=2;
            }
        }
        first=end+2;
    }
    for (y=top;y<bottom;y++) {
        Pixel *row=v->bits+y*v->width;
        int node=rows[y];
        while (node && rows[node]) {
            int x=rows[node+1], right=rows[rows[node]+1];
            for (;x<right;x++) row[x]=colour;
            node=rows[rows[node]];
        }
    }
}

static void drawAreas(Request *r, View *v) {
    static const Pixel dark[]={0,0x21a9,0x11e6,0x11a5,0x2a0a,0x3a6c,0x02af};
    static const Pixel palette[]={0,0xe75d,0xc6f8,0xb696,0xdedb,0xc67a,0x965c};
    short *buf=(short *)swap(r->areas);
    int i, layer, used=swap(r->areaUsed);
    for (layer=1;layer<=6;layer++) {
        Pixel colour=r->night ? dark[layer] : palette[layer];
        for (i=0;i<used;i+=buf[i])
            if (buf[i+1]==layer) fillArea(v,buf+i,colour<<8 | colour>>8,r->scratch.draw.rows);
    }
}
