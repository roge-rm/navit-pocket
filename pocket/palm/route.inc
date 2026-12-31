/* ARM scratch layout in blocks of up to 48 KiB: 24 node blocks, one hash directory,
 * two priority queue blocks and 13 edge blocks. All IDs start at zero. */
#define NO_ID 65535U
#define NODE_LIMIT 49152U
#define EDGE_LIMIT 53248U

typedef unsigned short Id;
typedef struct {
    int x, y;
    Id first, collision, previous, slot;
    Word cost;
} Junction;

typedef struct {
    Id from, to, nextFrom, nextTo;
    Id length, weight;
} Link;

typedef struct {
    Request *request;
    Turns *turns;
    Junction *nodes[24];
    Id *hash, *heap[2];
    Link *links[13];
    unsigned count, edges, queued, mode, base, splitCount;
    struct { Id first, end, from, to; } split[8];
} Network;

typedef struct {
    int x, y, nearX, nearY;
    unsigned best, line, fraction, id;
} Snap;

static Junction *junction(Network *g, unsigned id) {
    return g->nodes[id >> 11] + (id & 2047);
}

static Link *linkAt(Network *g, unsigned id) {
    return g->links[id >> 12] + (id & 4095);
}

static int reserveNode(Network *g) {
    unsigned block = g->count >> 11;
    if (g->count >= NODE_LIMIT) return 0;
    if (!g->nodes[block]) {
        if (!reserveBytes(g->request,&g->request->work[block],2048*sizeof(Junction))) return 0;
        g->nodes[block] = (Junction *)swap(g->request->work[block]);
    }
    return 1;
}

static unsigned nodeFor(Network *g, int x, int y) {
    unsigned bucket = ((unsigned)x*2654435761U + (unsigned)y*2246822519U) >> 18;
    unsigned id = g->hash[bucket];
    Junction *p;
    while (id != NO_ID) {
        p = junction(g,id);
        if (p->x == x && p->y == y) return id;
        id = p->collision;
    }
    if (!reserveNode(g)) return NO_ID;
    id = g->count++;
    p = junction(g,id);
    p->x = x;
    p->y = y;
    p->first = p->slot = NO_ID;
    p->collision = g->hash[bucket];
    g->hash[bucket] = id;
    return id;
}

/* Regional lines use the unused colour field for four signed high nibbles. */
typedef struct { int x,y,u,v; unsigned layer; } Road;

static int extendCoord(short low, unsigned high) {
    return (unsigned short)low + ((int)((high & 15)^8)-8)*65536;
}

static void readRoad(Request *r, unsigned i, Road *out) {
    Line *l = lineAt(r,i);
    out->layer = l->layer;
    if (r->regional) {
        out->x = extendCoord(l->x,l->colour);
        out->y = extendCoord(l->y,l->colour>>4);
        out->u = extendCoord(l->u,l->colour>>8);
        out->v = extendCoord(l->v,l->colour>>12);
    } else {
        out->x = l->x; out->y = l->y;
        out->u = l->u; out->v = l->v;
    }
}

/* Snap to the closest accessible segment within about 300 m at Calgary. */
static void consider(Snap *s, Road *l, unsigned index) {
    int dx = l->u-l->x, dy = l->v-l->y, x = s->x-l->x, y = s->y-l->y;
    unsigned d, t = 0, norm, i;
    int dot;
    if ((x < -480 && x-dx < -480) || (x > 480 && x-dx > 480) ||
        (y < -480 && y-dy < -480) || (y > 480 && y-dy > 480)) return;
    /* Scale long vectors before forming the dot product. */
    while (dx > 30000 || dx < -30000 || dy > 30000 || dy < -30000) {
        x >>= 1;
        y >>= 1;
        dx >>= 1;
        dy >>= 1;
    }
    dot = x*dx + y*dy;
    norm = dx*dx + dy*dy;
    if (dot > 0 && (unsigned)dot >= norm) t = 65536;
    else if (dot > 0) {
        unsigned rem = dot;
        for (i=0; i<16; i++) {
            rem <<= 1;
            t <<= 1;
            if (rem >= norm) { rem -= norm; t++; }
        }
    }
    /* Use unsigned products for full-range signed 16-bit endpoints. */
    dx = l->u-l->x;
    dy = l->v-l->y;
    x = l->x + (dx < 0 ? -(int)(((unsigned)-dx*t+32768)>>16) : (int)((dx*t+32768)>>16));
    y = l->y + (dy < 0 ? -(int)(((unsigned)-dy*t+32768)>>16) : (int)((dy*t+32768)>>16));
    dx = s->x-x;
    dy = s->y-y;
    if (dx < -480 || dx > 480 || dy < -480 || dy > 480) return;
    d = dx*dx + dy*dy;
    if (d < s->best) {
        s->best = d;
        s->line = index;
        s->nearX = x;
        s->nearY = y;
        s->fraction = t;
    }
}

static unsigned lengthOf(Junction *a, Junction *b) {
    int dx = a->x-b->x, dy = a->y-b->y;
    unsigned x = dx < 0 ? -dx : dx, y = dy < 0 ? -dy : dy;
    if (x >= 46340 || y >= 46340) return NO_ID;
    return roundedRoot(x*x+y*y);
}

static int connectNodes(Network *g, unsigned from, unsigned to, unsigned flags) {
    Junction *a, *b;
    Link *edge;
    unsigned oneWay = flags & 0x1800, weight = 4, length;
    if (from == NO_ID || to == NO_ID || g->edges == EDGE_LIMIT) return 32;
    if (from == to) return 0;
    a = junction(g,from);
    b = junction(g,to);
    length = lengthOf(a,b);
    if (length >= NO_ID) return 33;
    if (g->mode == 2 || (g->mode == 1 && (flags & 0x2000))) oneWay = 0;
    if (!g->mode) weight = (flags & 252) ? (flags & 252)>>2 : 60;
    else if (g->mode == 1) weight = flags & 0x4000 ? 3 : (flags & 3) == 3 ? 6 : 4;
    if (!(g->edges & 4095)) {
        unsigned block = g->edges >> 12;
        if (!reserveBlock(g->request,&g->request->work[27+block])) return 32;
        g->links[block] = (Link *)swap(g->request->work[27+block]);
    }
    edge = linkAt(g,g->edges);
    edge->from = from;
    edge->to = to;
    edge->length = length;
    edge->weight = weight;
    edge->nextFrom = a->first;
    edge->nextTo = b->first;
    if (!(oneWay & 0x1000)) a->first = g->edges;
    if (!(oneWay & 0x0800)) b->first = g->edges;
    g->edges++;
    return 0;
}

static int allowed(Road *l, unsigned mode) {
    if (!(l->layer & (256U << mode)) || (l->x == l->u && l->y == l->v)) return 0;
    return (l->layer & 0x1800) != 0x1800 || mode == 2 || (mode == 1 && (l->layer & 0x2000));
}

static int makeNetwork(Network *g, Request *r, Snap *stops, unsigned count) {
    Road road, *l = &road;
    unsigned i, j, n = swap(r->lines);
    for (i=0; i<16384; i++) g->hash[i] = NO_ID;
    for (i=0; i<n; i++) {
        readRoad(r,i,l);
        if (!allowed(l,g->mode)) continue;
        for (j=0; j<count; j++) consider(stops+j,l,i);
    }
    for (j=0; j<count; j++) if (stops[j].line == ~0U) return 33;
    for (i=0; i<n; i++) {
        unsigned from, to, start, first = g->edges;
        int err;
        readRoad(r,i,l);
        if (!allowed(l,g->mode)) continue;
        start = from = nodeFor(g,l->x,l->y);
        to = nodeFor(g,l->u,l->v);
        /* Split in road order even if several stops use the same line. */
        for (;;) {
            Snap *s = 0;
            for (j=0; j<count; j++)
                if (stops[j].line == i && (!s || stops[j].fraction < s->fraction)) s = stops+j;
            if (!s) break;
            s->line = ~0U;
            s->id = nodeFor(g,s->nearX,s->nearY);
            err = connectNodes(g,from,s->id,l->layer);
            if (err) return err;
            from = s->id;
        }
        err = connectNodes(g,from,to,l->layer);
        if (err) return err;
        if (g->edges > first+1) {
            unsigned k = g->splitCount++;
            g->split[k].first = first;
            g->split[k].end = g->edges;
            g->split[k].from = start;
            g->split[k].to = to;
        }
    }
    return 0;
}

static Id *queueSlot(Network *g, unsigned slot) {
    return slot < 24576 ? g->heap[0]+slot : g->heap[1]+(slot-24576);
}

static void put(Network *g, unsigned slot, unsigned id) {
    *queueSlot(g,slot) = id;
    junction(g,id)->slot = slot;
}

/* Dijkstra with one heap entry per junction and in-place decrease-key. */
static void offer(Network *g, unsigned id, Word cost, unsigned previous) {
    Junction *p = junction(g,id);
    unsigned slot = p->slot;
    if (slot == NO_ID) slot = g->queued++;
    p->previous = previous;
    p->cost = cost;
    while (slot) {
        unsigned parent = (slot-1)>>1, other = *queueSlot(g,parent);
        if (junction(g,other)->cost <= cost) break;
        put(g,slot,other);
        slot = parent;
    }
    put(g,slot,id);
}

static unsigned take(Network *g) {
    unsigned id = *queueSlot(g,0), last = *queueSlot(g,--g->queued), slot = 0;
    Word cost = junction(g,last)->cost;
    while (2*slot+1 < g->queued) {
        unsigned child = 2*slot+1, other = *queueSlot(g,child);
        if (child+1 < g->queued) {
            unsigned right = *queueSlot(g,child+1);
            if (junction(g,right)->cost < junction(g,other)->cost) {
                child++;
                other = right;
            }
        }
        if (junction(g,other)->cost >= cost) break;
        put(g,slot,other);
        slot = child;
    }
    if (g->queued) put(g,slot,last);
    return id;
}

static unsigned turnBucket(int x, int y) {
    return ((unsigned)x*31+(unsigned)y)&1023;
}

static Turn *ruleAt(Turns *t, unsigned id) {
    if (id < RULE_LIMIT) return t->rules+id;
    return (Turn *)swap(t->extra[(id>>10)-1]) + (id & 1023);
}

static int recordTurn(Turns *t, int *coords, unsigned count, unsigned only) {
    unsigned j, slot = turnBucket(coords[2*count-4],coords[2*count-3]);
    Turn *rule;
    if (t->used >= 4*RULE_LIMIT || (t->used >= RULE_LIMIT && !t->extra[(t->used>>10)-1])) return 0;
    rule = ruleAt(t,t->used++);
    rule->next = t->heads[slot];
    t->heads[slot] = t->used;
    rule->only = only;
    rule->count = count;
    for (j=0; j<count; j++) {
        rule->x[j] = coords[2*j];
        rule->y[j] = coords[2*j+1];
    }
    return 1;
}

/* The junction hash is free after construction. Reserve separate search states
 * for each approach at a restricted turn, including the first via point. */
static void markTurns(Network *g) {
    unsigned i, j;
    g->base = g->count;
    if (!g->turns || g->mode == 2) return;
    for (i=0; i<g->turns->used; i++) {
        Turn *t = ruleAt(g->turns,i);
        for (j=1; j+1<t->count; j++) {
            int x = t->x[j], y = t->y[j];
            unsigned id = g->hash[((unsigned)x*2654435761U + (unsigned)y*2246822519U) >> 18];
            while (id != NO_ID) {
                Junction *p = junction(g,id);
                if (p->x == x && p->y == y) { p->slot = 1; break; }
                id = p->collision;
            }
        }
    }
    for (i=0; i<g->base; i++) junction(g,i)->collision = junction(g,i)->slot == 1;
}

static Id *approach(Network *g, unsigned id) {
    return g->hash+16384+(id-g->base)*3;
}

static unsigned arrival(Network *g, unsigned via, unsigned from, unsigned before) {
    unsigned bucket = (via*13+from*19+before)&16383;
    unsigned id = g->hash[bucket];
    Id *state;
    Junction *copy;
    while (id != NO_ID) {
        state = approach(g,id);
        if (state[0] == via && state[1] == from && state[2] == before) return id;
        id = junction(g,id)->collision;
    }
    if (g->count-g->base >= 2730 || !reserveNode(g)) return NO_ID;
    id = g->count++;
    state = approach(g,id);
    state[0] = via;
    state[1] = from;
    state[2] = before;
    copy = junction(g,id);
    *copy = *junction(g,via);
    copy->collision = g->hash[bucket];
    g->hash[bucket] = id;
    return id;
}

static int prohibited(Network *g, Id *state, unsigned target) {
    Junction *p = junction(g,state[0]), *next = junction(g,target);
    unsigned id = g->turns->heads[turnBucket(p->x,p->y)];
    while (id) {
        Turn *rule = ruleAt(g->turns,id-1);
        int j = rule->count-2, k = 0;
        id = rule->next;
        for (; j>=0; j--, k++) {
            Junction *q;
            if (state[k] == NO_ID) break;
            q = junction(g,state[k]);
            if (rule->x[j] != q->x || rule->y[j] != q->y) break;
        }
        if (j < 0) {
            int same = next->x == rule->x[rule->count-1] && next->y == rule->y[rule->count-1];
            if (same != rule->only) return 1;
        }
    }
    return 0;
}

static int leg(Network *g, unsigned from, unsigned to) {
    unsigned i;
    g->count = g->base;
    for (i=0; i<16384; i++) g->hash[i] = NO_ID;
    g->queued = 0;
    for (i=0; i<g->count; i++) {
        Junction *p = junction(g,i);
        p->cost = ~0UL;
        p->slot = NO_ID;
    }
    offer(g,from,0,NO_ID);
    while (g->queued) {
        unsigned id = take(g);
        Junction *p = junction(g,id);
        Id *state = id >= g->base ? approach(g,id) : 0;
        unsigned index = p->first;
        if (id == to) return 0;
        while (index != NO_ID) {
            Link *edge = linkAt(g,index);
            unsigned forward = (state ? state[0] : id) == edge->from;
            unsigned next = forward ? edge->to : edge->from;
            Word cost = p->cost + (Word)edge->length*edge->weight;
            if (p->previous != NO_ID && next == (p->previous >= g->base ? approach(g,p->previous)[0] : p->previous)) cost = 0;
            if (g->turns && g->mode != 2 && (state || junction(g,next)->collision)) {
                unsigned start = edge->from, end = edge->to, k;
                /* A snap can split a restricted road into several links. */
                for (k=0; k<g->splitCount; k++)
                    if (index >= g->split[k].first && index < g->split[k].end) {
                        start = g->split[k].from;
                        end = g->split[k].to;
                        break;
                    }
                if (state && prohibited(g,state,forward ? end : start)) cost = 0;
                if (cost && next != to && junction(g,next)->collision) {
                    next = arrival(g,next,forward ? start : end,state ? state[1] : NO_ID);
                    if (next == NO_ID) return 32;
                }
            }
            if (cost > p->cost && cost < junction(g,next)->cost) offer(g,next,cost,id);
            index = forward ? edge->nextFrom : edge->nextTo;
        }
    }
    return 31;
}

static Word route(Request *r) {
    Network g;
    Snap stops[8];
    Point *path = (Point *)swap(r->path);
    unsigned count = swap(r->pointCount), i, used = 1;
    unsigned char *weights = (unsigned char *)swap(r->weights);
    Word metres = 0, fraction = 512, travelCost = 0;
    int err;
    PHASE_CLOCK
    r->pathCount = r->distance = 0;
    g.turns = (Turns *)swap(r->turns);
    g.mode = swap(r->mode);
    g.count = g.edges = g.splitCount = 0;
    if (count < 2 || count > 8 || g.mode > 2 || !path) return 31;
    g.request = r;
    for (i=24; i<27; i++) if (!reserveBlock(r,&r->work[i])) return 32;
    for (i=0; i<24; i++) g.nodes[i] = (Junction *)swap(r->work[i]);
    g.hash = (Id *)swap(r->work[24]);
    for (i=0; i<2; i++) g.heap[i] = (Id *)swap(r->work[25+i]);
    for (i=0; i<13; i++) g.links[i] = (Link *)swap(r->work[27+i]);
    for (i=0; i<count; i++) {
        stops[i].x = swap(r->points[i].x)-swap(r->originX);
        stops[i].y = swap(r->originY)-swap(r->points[i].y);
        stops[i].best = 480U*480U+1;
        stops[i].line = ~0U;
    }
    PHASE_START();
    err = makeNetwork(&g,r,stops,count);
    PHASE_END(r,spentGraph);
    if (err) return err;
    markTurns(&g);
    PHASE_END(r,spentTurns);
    for (i=1; i<count; i++) {
        unsigned from = stops[i-1].id, id = stops[i].id, first = used, k;
        r->legEnd[i] = swap(used-1);
        if (from == id) continue;
        PHASE_START();
        err = leg(&g,from,id);
        PHASE_END(r,spentSearch);
        if (err) return err;
        while (id != from) {
            Junction *p = junction(&g,id);
            if (used == 4096) return 32;
            path[used].x = swap(swap(r->originX)+p->x);
            path[used].y = swap(swap(r->originY)-p->y);
            if (weights) {
                /* Recover the road weight from the winning edge without ARM division. */
                Junction *prev = junction(&g,p->previous);
                unsigned length = lengthOf(p,prev), weight = 0, bit;
                for (bit=32; bit; bit>>=1)
                    if (length*(weight+bit)<=p->cost-prev->cost) weight+=bit;
                weights[used] = weight;
                fraction += length*groundScale(swap(r->originY)-p->y);
                travelCost += (fraction>>10)*weight;
            } else fraction += lengthOf(p,junction(&g,p->previous))*groundScale(swap(r->originY)-p->y);
            used++;
            metres += fraction>>10;
            fraction &= 1023;
            id = p->previous;
        }
        r->legEnd[i] = swap(used-1);
        for (k=0; k<(used-first)/2; k++) {
            Point tmp = path[first+k];
            if (weights) {
                unsigned char w = weights[first+k];
                weights[first+k] = weights[used-1-k];
                weights[used-1-k] = w;
            }
            path[first+k] = path[used-1-k];
            path[used-1-k] = tmp;
        }
    }
    PHASE_END(r,spentTrace);
    if (used == 1) return 31;
    path[0].x = swap(swap(r->originX)+stops[0].nearX);
    path[0].y = swap(swap(r->originY)-stops[0].nearY);
    {
        Snap *end = stops+count-1;
        Junction a, b;
        a.x = a.y = 0;
        b.x = end->nearX-end->x;
        b.y = end->nearY-end->y;
        r->gap = swap((lengthOf(&a,&b)*groundScale(swap(r->points[count-1].y))+512)>>10);
    }
    r->pathCount = swap(used);
    r->distance = swap(metres);
    r->travelCost = swap(travelCost);
    return 0;
}
