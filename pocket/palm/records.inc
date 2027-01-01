/* Read whole map items from an inflated block. */
#define KEEP_LEVEL (l->task || l->radius <= 5000 ? 65535 : 9)

#ifdef NP_NATIVE_WORDS
/* When a view has more roads than there is room for, shrink it until a quarter of the room is free
 * again or it is as small as it may be. Tiles that no longer reach into it don't have to be read. */
static int narrow(Request *r, Load *l) {
    Word i, kept;
    int reach = l->radius;
    if (l->task || reach > 5000 || reach <= r->least) return 0;
    do {
        reach = reach-256 > r->least ? reach-256 : r->least;
        for (i=kept=0; i<l->used; i++) {
            Line *a = lineAt(r,i);
            if ((a->x < -reach && a->u < -reach) || (a->x > reach && a->u > reach) ||
                (a->y < -reach && a->v < -reach) || (a->y > reach && a->v > reach)) continue;
            if (kept < i) *lineAt(r,kept) = *a;
            kept++;
        }
        l->used = kept;
    } while (kept > CACHE_BLOCKS*LINES_PER_BLOCK/4*3 && reach > r->least);
    l->radius = r->radius = reach;
    for (i=r->index+1; i<l->count; i++) {
        const long *b = r->bounds+4*i;
        if (b[0] > l->cx+reach || b[2] < l->cx-reach || b[1] > l->cy+reach || b[3] < l->cy-reach)
            ((unsigned char *)r->held)[i>>3] |= 1<<(i&7);
    }
    return kept < CACHE_BLOCKS*LINES_PER_BLOCK;
}
#endif

/* Add the segments of one line that reach into the area. */
static int addRoads(Request *r, Load *l, const int *p, Word n, Word type, Word access) {
    int cx = l->cx, cy = l->cy, radius = l->radius, layer = roadLayer(type), cost, need = 0;
    int left, right, bottom, top, x, y, inside;
    unsigned colour;
    Word i, limit;
    Line *out;
    if (layer < 0 || n < 2 || !r->cache[0] || (!l->task && radius > 5000 && layer < 2)) return 0;
    left = right = p[0];
    bottom = top = p[1];
    for (i=1; i<n; i++) {
        x = p[2*i];
        y = p[2*i+1];
        if (x < left) left = x;
        else if (x > right) right = x;
        if (y < bottom) bottom = y;
        else if (y > top) top = y;
    }
    if (right < cx-radius || left > cx+radius || top < cy-radius || bottom > cy+radius) return 0;
    inside = left >= cx-radius && right <= cx+radius && bottom >= cy-radius && top <= cy+radius;
    if (r->regional) {
        need = roadLevel(type);
        if (boxDetail(l,left,bottom,right,top) < need) return 0;
        limit = REGIONAL_BLOCKS*LINES_PER_BLOCK;
    } else limit = CACHE_BLOCKS*LINES_PER_BLOCK;
    cost = carCost(type);
    colour = layer == 3 ? (cost<=10 ? 0xf4c5 : 0xfe0b) : layer == 2 ? 0x52ab : layer == 1 ? 0x8493 : 0xa556;
    layer |= cost<<2 | access;
    out = l->used%LINES_PER_BLOCK ? lineAt(r,l->used) : 0;
    x = p[0];
    y = p[1];
    for (i=1; i<n; i++) {
        int u = x, v = y;
        x = p[2*i];
        y = p[2*i+1];
        if (!inside && ((u < cx-radius && x < cx-radius) || (u > cx+radius && x > cx+radius) ||
            (v < cy-radius && y < cy-radius) || (v > cy+radius && y > cy+radius))) continue;
        if (r->regional) {
            if (n > 2 && boxDetail(l,u<x ? u : x,v<y ? v : y,u<x ? x : u,v<y ? y : v) < need) continue;
            if (u < cx-524288 || u >= cx+524288 || x < cx-524288 || x >= cx+524288 ||
                v <= cy-524288 || v > cy+524288 || y <= cy-524288 || y > cy+524288 ||
                u-x > 46339 || x-u > 46339 || v-y > 46339 || y-v > 46339) continue;
            colour = (((unsigned)(u-cx)>>16)&15) | (((unsigned)(cy-v)>>12)&240)
                   | (((unsigned)(x-cx)>>8)&3840) | (((unsigned)(cy-y)>>4)&61440);
        } else if (!inside && (u < cx-32767 || u > cx+32767 || x < cx-32767 || x > cx+32767 ||
            v < cy-32767 || v > cy+32767 || y < cy-32767 || y > cy+32767)) continue;
        if (!(l->used%LINES_PER_BLOCK)) {
#ifdef NP_NATIVE_WORDS
            if (l->used == limit && !narrow(r,l)) return 19;
            radius = l->radius;
#else
            if (l->used == limit) return 19;
#endif
            if (!reserveBlock(r,&r->cache[l->used/LINES_PER_BLOCK])) return 1;
            out = lineAt(r,l->used);
        }
        out->x = u-cx;
        out->y = cy-v;
        out->u = x-cx;
        out->v = cy-y;
        out->colour = colour;
        out->layer = layer;
        out++;
        l->used++;
    }
    return 0;
}

static int addSubmap(Request *r, Load *l, const Word *w) {
    int level = w[9] & 65535;
    if (level > KEEP_LEVEL || (int)w[3] > l->cx+l->radius || (int)w[5] < l->cx-l->radius ||
        (int)w[4] > l->cy+l->radius || (int)w[6] < l->cy-l->radius ||
        (r->regional && level > boxDetail(l,w[3],w[4],w[5],w[6]))) return 0;
    if (w[11] != 0x20009 || l->count == MAX_TILES) return 18;
#ifdef NP_NATIVE_WORDS
    if (r->bounds) memcpy(r->bounds+4*l->count,w+3,16);
#endif
    r->refs[l->count++] = swap(w[12]);
    return 0;
}

static int addTurn(Request *r, Load *l, const int *p, Word coords, Word type) {
    int turn[8], x, y;
    Word i;
    if (!r->turns || (!l->task && l->radius > 5000)) return 0;
    x = p[coords-4]-l->cx;
    y = l->cy-p[coords-3];
    if (x < -l->radius || x > l->radius || y < -l->radius || y > l->radius ||
        (r->regional && boxDetail(l,p[coords-4],p[coords-3],p[coords-4],p[coords-3]) < 0)) return 0;
    for (i=0; i<coords; i+=2) {
        turn[i] = p[i]-l->cx;
        turn[i+1] = l->cy-p[i+1];
        if (!r->regional && (turn[i] < -32767 || turn[i] > 32767 ||
                             turn[i+1] < -32767 || turn[i+1] > 32767)) return 0;
    }
    return recordTurn((Turns *)swap(r->turns),turn,coords/2,type == type_street_turn_restriction_only) ? 0 : 20;
}

/* The last flags attribute counts. */
static Word roadFlags(const Word *w, Word pos, Word len, int *found) {
    Word flags = 0;
    *found = 0;
    while (pos+1 < len) {
        Word n = w[pos];
        if (w[pos+1] == place_attr_flags && n != 1 && pos+2 < len) {
            flags = w[pos+2];
            *found = 1;
        }
        if (!n || n >= len-pos) break;
        pos += n+1;
    }
    return flags;
}

#include "store.inc"

/* An item longer than the inflate buffer arrives in parts. Returns the words used. */
static Word readWords(Request *r, Stream *s, Kit *kit, Load *l, const Word *data, Word n, int *err) {
    Word used = 0;
    while (used < n) {
        Word w = data[used++];
        if (!s->pos) {
            if (w < 2 || w >= swap(r->size)/4) { *err = 16; break; }
            s->first = l->used;
            s->len = w+1;
        } else if (s->pos == 1) {
            s->type = w;
            /* Too long to keep. */
            if (kit && (roadLayer(w) >= 0 || w == type_submap || w == type_countryindex)) kit->open = NO_TILE;
        } else if (s->pos == 2) {
            if ((w & 1) || w > s->len-3) { *err = 16; break; }
            s->coords = w;
        } else if (l->task == TOWN_INDEX || (r->regional && s->type == type_countryindex)) {
            /* Country records point either to town tiles or another directory. */
            PlaceState *p = &s->place;
            if (s->type == type_countryindex && s->pos == p->attr+2 &&
                p->key == place_attr_zipfile_ref) {
                Word i;
                for (i=0; i<l->count && swap(r->refs[i]) != w; i++) {}
                if (i == l->count) {
                    if (l->count == MAX_TILES) { *err = 18; break; }
                    r->refs[l->count++] = swap(w);
                }
            }
        } else if (s->type >= type_line && s->type < type_area && s->pos < 3+s->coords) {
            if (s->pos & 1) s->u = w;
            else {
                int p[4];
                p[0] = s->x; p[1] = s->y; p[2] = s->u; p[3] = w;
                if (s->pos > 4 && (*err = addRoads(r,l,p,2,s->type,0))) break;
                s->x = s->u;
                s->y = w;
            }
        }
        placeWord(r,&s->place,s->pos,s->len,s->type,s->coords,w);
        if (r->areas && s->type>=type_area && (s->pos==2 || (s->pos>2 && s->area.kind)))
            areaWord(r,&s->area,&s->place,s->pos,s->len,s->type,s->coords,w);
        if (r->exhausted) break;
        if (++s->pos == s->len) {
            if (l->used > s->first) {
                Word i, access = roadAccess(s->type,s->place.flags,s->place.hasFlags);
                if (l->task == ROUTE_AREA && !(access & l->access)) l->used = s->first;
                else for (i=s->first; i<l->used; i++) lineAt(r,i)->layer |= access;
            }
            s->pos = 0;
            break;
        }
    }
    return used;
}

static int readRecord(Request *r, Stream *s, Kit *kit, Load *l, const Word *w, Word len) {
    Word type = w[1], coords = w[2];
    if ((coords & 1) || coords > len-3) return 16;
    if (kit && kit->open == NO_TILE) kit = 0;
    if (l->task == TOWN_INDEX || type == type_countryindex) {
        int err = 0;
        if (l->task == TOWN_INDEX || r->regional) readWords(r,s,0,l,w,len,&err);
        if (kit) storeRecord(r,kit,w,len,keptItem,0);
        return err;
    }
    if (type >= type_line && type < type_area) {
        if (type == type_street_turn_restriction_no || type == type_street_turn_restriction_only) {
            if (coords != 6 && coords != 8) return 0;
            if (kit) storeRecord(r,kit,w,3+coords,type == type_street_turn_restriction_only ? keptOnly : keptNo,coords);
            return addTurn(r,l,(const int *)w+3,coords,type);
        } else if ((kit || r->cache[0]) && coords >= 4 && roadLayer(type) >= 0) {
            int found, err;
            Word flags = roadFlags(w,3+coords,len,&found), access = roadAccess(type,flags,found);
            if (kit && (access & kit->access)) storeRoad(r,kit,(const int *)w+3,coords/2,type,access);
            if ((l->task != ROUTE_AREA || (access & l->access)) &&
                (err = addRoads(r,l,(const int *)w+3,coords/2,type,access))) return err;
        }
    } else if (type == type_submap) {
        if (coords != 4 || len != 14) return 17;
        if (kit) storeRecord(r,kit,w,len,keptSubmap,2);
        return addSubmap(r,l,w);
    } else if (r->areas && type >= type_area) areaRecord(r,w,len);
    else if (kit && type >= type_town_label_5e4 && type <= type_town_label_1e7 && coords)
        storeRecord(r,kit,w,len,keptItem,coords);
    if (r->places[0]) placeRecord(r,l,&s->place,w,len);
    return 0;
}
