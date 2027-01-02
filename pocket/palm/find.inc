#ifndef NP_NATIVE_WORDS
#define NP_TEXT_ONLY
#endif
#include "pocket_search.h"

static int matchName(const char *name, const char *query) {
    return np_match(name,query);
}

static Word findPlaces(Request *r) {
    Word scores[RESULTS], count = 0, i, j, k;
    for (i=0; i<swap(r->placeCount); i++) {
        Word block = 0;
        Place *p;
        int rank, dx, dy;
        Word score;
        while ((block+1)*PER_BLOCK <= i) block++;
        p = (Place *)swap(r->places[block]) + (i-block*PER_BLOCK);
        if (r->nearby && p->kind != 2) continue;
        rank = matchName(p->name, r->query);
        if (rank == 3) continue;
        dx = (int)(swap(p->x)-swap(r->x));
        dy = (int)(swap(p->y)-swap(r->y));
        if (dx < -16000 || dx > 16000 || dy < -16000 || dy > 16000) continue;
        score = (r->nearby ? 0 : rank<<29) + dx*dx + dy*dy;
        for (j=0; j<count && scores[j]<=score; j++) {}
        if (j == RESULTS) continue;
        if (count < RESULTS) count++;
        for (k=count-1; k>j; k--) {
            scores[k] = scores[k-1];
            r->results[k] = r->results[k-1];
        }
        scores[j] = score;
        r->results[j] = swap(i);
    }
    if (r->nearby) {
        unsigned scale = groundScale(swap(r->y));
        for (i=0; i<count; i++)
            r->metres[i] = swap((roundedRoot(scores[i])*scale+512)>>10);
    }
    r->resultCount = swap(count);
    return 0;
}
