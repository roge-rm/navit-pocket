/* Match the current leg in map units. Reduce long segments before multiplying. */
static unsigned spanLength(int x, int y) {
    unsigned shift = 0;
    while (x>32000 || x< -32000 || y>32000 || y< -32000) {
        x>>=1; y>>=1; shift++;
    }
    return roundedRoot(x*x+y*y)<<shift;
}

static unsigned bend(int x, int y, int u, int v) {
    int dot, cross;
    while (x>16000 || x< -16000 || y>16000 || y< -16000) { x>>=1; y>>=1; }
    while (u>16000 || u< -16000 || v>16000 || v< -16000) { u>>=1; v>>=1; }
    dot=x*u+y*v;
    cross=x*v-y*u;
    if (dot<0 && cross<-dot/2 && cross>dot/2) return turnBack;
    if (cross>dot/2) return turnLeft;
    if (cross< -dot/2) return turnRight;
    return straightAhead;
}

/* Include later stops, even when the next turn belongs to the current leg. */
static void tripLeft(Request *r, Point *path, unsigned next, int x, int y) {
    unsigned char *weights=(unsigned char *)swap(r->weights);
    unsigned i, metres=0, cost=0, fraction=512;
    for (i=next;i<swap(r->pathCount);i++) {
        int u=(int)swap(path[i].x), v=(int)swap(path[i].y);
        fraction+=spanLength(u-x,v-y)*groundScale(v);
        metres+=fraction>>10;
        if (weights) cost+=(fraction>>10)*weights[i];
        fraction&=1023;
        x=u; y=v;
    }
    r->remaining=swap(metres);
    r->travelCost=swap(cost);
}

static unsigned guidance(Request *r) {
    Point *path=(Point *)swap(r->path);
    unsigned i, count=swap(r->pathCount), first=swap(r->progress), best=~0U, match=0;
    int x=(int)swap(r->fix.x), y=(int)swap(r->fix.y);
    unsigned scale=groundScale(y), dist=0, cue=straightAhead;
    if (!path || count<2 || count>4096 || first>=count || swap(r->legLimit)>=count) return 31;
    /* A return leg may run alongside the current one. */
    count=swap(r->legLimit)+1;
    if (first==count-1) {
        tripLeft(r,path,count,swap(path[first].x),swap(path[first].y));
        r->instruction=swap(atEnd);
        r->ahead=0;
        return 0;
    }
    if (first>=count) return 31;
    for (i=first+1;i<count;i++) {
        int ax=(int)swap(path[i-1].x)-x, ay=(int)swap(path[i-1].y)-y;
        int bx=(int)swap(path[i].x)-x, by=(int)swap(path[i].y)-y;
        int u=bx-ax, v=by-ay, mx, my;
        unsigned gap;
        if ((ax>1024 && bx>1024) || (ax< -1024 && bx< -1024) ||
            (ay>1024 && by>1024) || (ay< -1024 && by< -1024)) continue;
        while (u>512 || u< -512 || v>512 || v< -512) { u>>=1; v>>=1; }
        while (bx-ax>1 || ax-bx>1 || by-ay>1 || ay-by>1) {
            mx=(ax+bx)>>1; my=(ay+by)>>1;
            if (mx*u+my*v<0) { ax=mx; ay=my; }
            else { bx=mx; by=my; }
        }
        gap=spanLength(ax,ay);
        if (gap<best) { best=gap; match=i; }
    }
    if (!match || best*scale>50*1024U) {
        r->instruction=swap(offRoute);
        return 0;
    }
    r->progress=swap(match-1);
    tripLeft(r,path,match,x,y);
    dist=spanLength((int)swap(path[match].x)-x,(int)swap(path[match].y)-y);
    for (i=match;i+1<count;i++) {
        int ax=(int)swap(path[i].x), ay=(int)swap(path[i].y);
        int u=(int)swap(path[i+1].x)-ax, v=(int)swap(path[i+1].y)-ay;
        if (dist*scale>=2000*1024U) { dist=0; break; }
        if (dist*scale>5*1024U) {
            cue=bend(ax-(int)swap(path[i-1].x),ay-(int)swap(path[i-1].y),u,v);
            if (cue) break;
        }
        dist+=spanLength(u,v);
    }
    r->ahead=swap((dist*scale+512)>>10);
    if (i+1==count && swap(r->ahead)<=20) cue=atEnd;
    r->instruction=swap(cue);
    return 0;
}
