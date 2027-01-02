/* Roads, turn rules and tile references of recent tiles, kept so a route or reroute doesn't
 * read them from the card again. The Store holds launcher pointers, its data is native. */
#define COVERS 12
#define KEPT 224
#define NO_TILE 65535
/* Other kinds are the road type counted from type_line. */
enum { keptEnd, keptMore, keptNo, keptOnly, keptSubmap, keptItem, keptLong=255 };

/* A tile keeps only the roads its cover asked for. The bounds hold everything it had. */
typedef struct {
    unsigned short id, blocks, load;
    unsigned char cover, regional;
    Word start;
    int left, bottom, right, top;
} Kept;

typedef struct {
    Word ready, access, head, used, open, nextKept, cover, nextCover, busy, load;
    Load covers[COVERS];
    Kept kept[KEPT];
} Kit;
typedef char KitFits[sizeof(Kit) <= 4*STORE_WORDS ? 1 : -1];

static Kit *storage(Request *r) {
    Kit *k;
    Word i;
    if (!r->store) return 0;
    k = (Kit *)((Store *)swap(r->store))->native;
    if (!k->ready || k->access != 256U<<swap(r->mode)) {
        /* Roads are kept for one way of travelling. */
        k->ready = 1;
        k->access = 256U<<swap(r->mode);
        k->open = NO_TILE;
        k->head = k->used = k->nextKept = k->cover = k->nextCover = k->busy = k->load = 0;
        for (i=0; i<KEPT; i++) k->kept[i].id = NO_TILE;
        for (i=0; i<COVERS; i++) k->covers[i].radius = -1;
    }
    return k;
}

static void dropBlock(Kit *k, Word block) {
    Word i;
    for (i=0; i<KEPT; i++) if (k->kept[i].id != NO_TILE && (k->kept[i].blocks & (1U<<block))) k->kept[i].id = NO_TILE;
}

/* The stored tiles use the full margin. Keep the blocks available to the heap. */
static Kit *kitOf(Request *r) {
    return swap(r->regional) == REGIONAL_TIGHT ? 0 : storage(r);
}

/* Give a block back when the heap runs out. */
static Word storeBlock(Request *r) {
    Kit *k = storage(r);
    Store *s;
    Word i, n;
    if (!k) return 0;
    s = (Store *)swap(r->store);
    for (i=1; i<=STORE_BLOCKS; i++) {
        n = (k->head+i)%STORE_BLOCKS;
        if (s->blocks[n] && !(k->busy & (1U<<n)) && (k->open == NO_TILE || !(k->kept[k->open].blocks & (1U<<n)))) {
            Word block = s->blocks[n];
            dropBlock(k,n);
            s->blocks[n] = 0;
            if (n == k->head) k->used = BLOCK/4;
            return block;
        }
    }
    return 0;
}

/* Blocks with tiles of the area being loaded stay. */
static int blockInUse(Kit *k, Word block) {
    int i;
    for (i=0; i<KEPT; i++)
        if (k->kept[i].id != NO_TILE && k->kept[i].load == k->load && (k->kept[i].blocks & (1U<<block))) return 1;
    return 0;
}

static int nextBlock(Request *r, Kit *k) {
    Store *s = (Store *)swap(r->store);
    Word limit = swap(s->limit), n, i, size = swap(BLOCK);
    if (limit > STORE_BLOCKS) limit = STORE_BLOCKS;
    n = k->head;
    for (i=1; i<=limit; i++) {
        if (++n >= limit) n = 0;
        if (s->blocks[n] && blockInUse(k,n)) continue;
        if (!s->blocks[n] && r->allocate) s->blocks[n] = swap(r->allocate(r->emulator,0x013,&size,0x10000004UL));
        if (s->blocks[n]) break;
    }
    if (i > limit || (k->kept[k->open].blocks & (1U<<n))) return 0;
    dropBlock(k,n);
    k->head = n;
    k->used = 0;
    k->kept[k->open].blocks |= 1U<<n;
    return 1;
}

/* Room for one entry and the mark after it. */
static Word *storeRoom(Request *r, Kit *k, Word words) {
    Store *s = (Store *)swap(r->store);
    Word *out = (Word *)swap(s->blocks[k->head]);
    if (!out || k->used+words+1 > BLOCK/4) {
        Word at = k->used;
        if (words+1 > BLOCK/4 || !nextBlock(r,k)) {
            k->open = NO_TILE;
            return 0;
        }
        if (out && at < BLOCK/4) out[at] = keptMore | k->head<<8;
        out = (Word *)swap(s->blocks[k->head]);
    }
    out += k->used;
    k->used += words;
    return out;
}

static int covered(const Load *c, int level, int left, int bottom, int right, int top) {
    int i, reach = level == 18 ? 1500 : level == 9 ? 6000 : 12000;
    if (left > right || bottom > top) return 1;
    if (!c->points) return left >= c->cx-c->radius && right <= c->cx+c->radius &&
                           bottom >= c->cy-c->radius && top <= c->cy+c->radius;
    for (i=0; i<c->points; i++) {
        int d = reach+(i ? 0 : c->slack);
        if (left >= c->px[i]-d && right <= c->px[i]+d && bottom >= c->py[i]-d && top <= c->py[i]+d) return 1;
    }
    reach = 24000+c->slack;
    return !level && left >= c->west-reach && right <= c->east+reach &&
           bottom >= c->south-reach && top <= c->north+reach;
}

/* Only the part of the box that lies in the tile matters. */
static int coveredTile(const Kept *t, const Load *c, int level, int left, int bottom, int right, int top) {
    return covered(c,level,left>t->left ? left : t->left,bottom>t->bottom ? bottom : t->bottom,
                   right<t->right ? right : t->right,top<t->top ? top : t->top);
}

static int keptFor(Kit *k, const Kept *t, const Load *l) {
    static const int levels[3] = {18,9,8}, reaches[3] = {1500,6000,12000};
    const Load *c = k->covers+t->cover;
    int i, j;
    if (!l->points) return coveredTile(t,c,18,l->cx-l->radius,l->cy-l->radius,l->cx+l->radius,l->cy+l->radius);
    for (i=0; i<l->points; i++) for (j=0; j<3; j++) {
        int x = l->px[i], y = l->py[i], d = reaches[j]+(i ? 0 : l->slack);
        if (!coveredTile(t,c,levels[j],x-d,y-d,x+d,y+d)) return 0;
    }
    i = 24000+l->slack;
    return coveredTile(t,c,0,l->west-i,l->south-i,l->east+i,l->north+i);
}

static int findKept(Kit *k, Word id, const Load *l) {
    int i;
    for (i=0; i<KEPT; i++) if (k->kept[i].id == id && keptFor(k,k->kept+i,l)) return i;
    return -1;
}

/* The area being loaded with some room around it, so later ones close by fit too. */
static void useCover(Request *r, Kit *k, Load *l) {
    Load *c = k->covers+k->cover;
    int i, same;
    startLoad(r,l);
    if (l->points) l->slack = swap(r->slack);
    else l->radius += swap(r->slack);
    same = c->cx == l->cx && c->cy == l->cy && c->radius == l->radius && c->points == l->points && c->slack == l->slack;
    for (i=0; same && i<l->points; i++) same = c->px[i] == l->px[i] && c->py[i] == l->py[i];
    if (same) return;
    for (i=0; i<KEPT; i++) if (k->kept[i].cover == k->nextCover) k->kept[i].id = NO_TILE;
    k->cover = k->nextCover;
    k->nextCover = (k->nextCover+1)%COVERS;
    k->covers[k->cover] = *l;
}

static void storeBegin(Request *r) {
    Kit *k = kitOf(r);
    Kept *t;
    Load l, tight;
    Word id, i;
    if (!k) return;
    k->open = NO_TILE;
    /* The wide view would push out the tiles near the driver. */
    if ((r->task && swap(r->task) != ROUTE_AREA) || (!r->task && swap(r->radius) > 6400) || !((Store *)swap(r->store))->limit) return;
    if (!swap(r->index)) k->load = (k->load+1) & 65535;
    useCover(r,k,&l);
    id = swap(r->refs[swap(r->index)]);
    if (id >= NO_TILE) return;
    /* Copies with less room around them are good enough until the map moves on. */
    tight = l;
    if (l.points) tight.slack >>= 1;
    else tight.radius -= swap(r->slack)>>1;
    i = findKept(k,id,&tight);
    if ((int)i >= 0) { k->kept[i].load = k->load; return; }
    for (i=0; i<KEPT; i++) if (k->kept[i].id == id && k->kept[i].regional == !!l.points) k->kept[i].id = NO_TILE;
    k->open = k->nextKept;
    k->nextKept = (k->nextKept+1)%KEPT;
    t = k->kept+k->open;
    t->id = NO_TILE;
    t->cover = k->cover;
    t->load = k->load;
    t->regional = !!l.points;
    t->blocks = 0;
    if (((Store *)swap(r->store))->blocks[k->head] && k->used < BLOCK/4-1) t->blocks = 1U<<k->head;
    else if (!nextBlock(r,k)) { k->open = NO_TILE; return; }
    t->start = k->head<<16 | k->used;
    t->left = t->bottom = 0x7fffffff;
    t->right = t->top = -0x7fffffff;
}

static void storeEnd(Request *r) {
    Kit *k = kitOf(r);
    Word *out;
    if (!k || k->open == NO_TILE || !(out = storeRoom(r,k,1))) return;
    *out = keptEnd;
    k->kept[k->open].id = swap(r->refs[swap(r->index)]);
    k->open = NO_TILE;
}

/* Bounds of some points, added to the open tile's. */
static void storeBounds(Kept *t, const int *p, Word n, int *box) {
    box[0] = box[2] = p[0];
    box[1] = box[3] = p[1];
    while (--n) {
        p += 2;
        if (p[0] < box[0]) box[0] = p[0];
        else if (p[0] > box[2]) box[2] = p[0];
        if (p[1] < box[1]) box[1] = p[1];
        else if (p[1] > box[3]) box[3] = p[1];
    }
    if (box[0] < t->left) t->left = box[0];
    if (box[1] < t->bottom) t->bottom = box[1];
    if (box[2] > t->right) t->right = box[2];
    if (box[3] > t->top) t->top = box[3];
}

static int wanted(const Load *c, const int *box, int level) {
    if (c->points) return boxDetail(c,box[0],box[1],box[2],box[3]) >= level;
    return box[0] <= c->cx+c->radius && box[2] >= c->cx-c->radius &&
           box[1] <= c->cy+c->radius && box[3] >= c->cy-c->radius;
}

/* Points after the first are 16-bit steps. A longer step gets an entry of its own. */
static void storeRoad(Request *r, Kit *k, const int *p, Word n, Word type, Word access) {
    int box[4];
    Word i, j, *out;
    storeBounds(k->kept+k->open,p,n,box);
    if (!wanted(k->covers+k->cover,box,roadLevel(type))) return;
    type -= type_line;
    for (i=0; i+1<n; i=j) {
        const int *q = p+2*i;
        for (j=i+1; j<n; j++) {
            int dx = p[2*j]-p[2*j-2], dy = p[2*j+1]-p[2*j-1];
            if (dx < -32768 || dx > 32767 || dy < -32768 || dy > 32767) break;
        }
        if (j == i+1) {
            if (!(out = storeRoom(r,k,5))) return;
            out[0] = keptLong | access | type<<16;
            out[1] = q[0]; out[2] = q[1]; out[3] = q[2]; out[4] = q[3];
            j++;
        } else {
            Word m = j-i;
            if (!(out = storeRoom(r,k,m+2))) return;
            out[0] = type | access | m<<16;
            out[1] = q[0]; out[2] = q[1];
            for (out+=3; --m; q+=2) *out++ = ((q[2]-q[0]) & 65535) | (Word)(q[3]-q[1])<<16;
        }
        j--;
    }
}

static void storeRecord(Request *r, Kit *k, const Word *w, Word len, Word kind, Word n) {
    int box[4];
    Word i, *out;
    if (kind == keptSubmap) {
        storeBounds(k->kept+k->open,(const int *)w+3,2,box);
        if (!wanted(k->covers+k->cover,box,w[9] & 65535)) return;
    } else if (n) {
        storeBounds(k->kept+k->open,(const int *)w+3,n/2,box);
        if (kind != keptItem) {
            /* Turn rules belong to their second last point. */
            box[0] = box[2] = w[n-1];
            box[1] = box[3] = w[n];
            if (!wanted(k->covers+k->cover,box,0)) return;
        }
    }
    if (!(out = storeRoom(r,k,len+1))) return;
    *out++ = kind | len<<8;
    for (i=0; i<len; i++) out[i] = w[i];
}

static int readRecord(Request *, Stream *, Kit *, Load *, const Word *, Word);

/* Add kept tiles to the area until one has to come from the card. */
static Word fetchTiles(Request *r) {
    Kit *k = kitOf(r);
    Store *s = (Store *)swap(r->store);
    Load l;
    Stream *stream = (Stream *)swap(r->arena);
    int points[2*256];
    Word index = swap(r->index), err = 0, i;
    startLoad(r,&l);
    linkTurns(r);
    if (k && !index) k->load = (k->load+1) & 65535;
    for (i=0; i<MAX_TILES/32; i++) r->held[i] = 0;
    for (; k && !err && index < l.count; index++) {
        int found = findKept(k,swap(r->refs[index]),&l);
        Word *in;
        if (found < 0) break;
        k->busy = k->kept[found].blocks;
        k->kept[found].load = k->load;
        in = (Word *)swap(s->blocks[k->kept[found].start>>16])+(k->kept[found].start & 65535);
        for (;;) {
            Word head = *in++, kind = head & 255;
            if (kind == keptEnd) break;
            if (kind == keptMore) in = (Word *)swap(s->blocks[head>>8]);
            else if (kind == keptNo || kind == keptOnly) {
                err = addTurn(r,&l,(int *)in+3,in[2],kind == keptNo ? type_street_turn_restriction_no : type_street_turn_restriction_only);
                in += head>>8;
            } else if (kind == keptSubmap) {
                err = addSubmap(r,&l,in);
                in += head>>8;
            } else if (kind == keptItem) {
                stream->pos = 0;
                r->size = swap(head>>6);
                err = readRecord(r,stream,0,&l,in,head>>8);
                in += head>>8;
            } else if (kind == keptLong) {
                err = addRoads(r,&l,(int *)in,2,type_line+(head>>16),head & 65280);
                in += 4;
            } else {
                Word n = head>>16;
                int x = in[0], y = in[1];
                in += 2;
                points[0] = x; points[1] = y;
                for (i=1; ; i++) {
                    if (i == n || i == 256) {
                        if ((err = addRoads(r,&l,points,i,type_line+kind,head & 65280)) || i == n) break;
                        points[0] = x; points[1] = y;
                        n -= 255;
                        i = 1;
                    }
                    x += (short)*in;
                    y += (int)*in++>>16;
                    points[2*i] = x; points[2*i+1] = y;
                }
            }
            if (err || r->exhausted) break;
        }
        if (r->exhausted) err = 1;
    }
    if (k) {
        k->busy = 0;
        for (i=index; !err && i<l.count; i++) {
            int found = findKept(k,swap(r->refs[i]),&l);
            if (found < 0) continue;
            k->kept[found].load = k->load;
            ((unsigned char *)r->held)[i>>3] |= 1<<(i&7);
        }
    }
    r->lines = swap(l.used);
    r->count = swap(l.count);
    r->index = swap(index);
    return err;
}
