static unsigned char fold(unsigned char c) {
    if (c >= 'a' && c <= 'z') return c-32;
    if (c < 192) return c;
    c &= 223;
    if (c <= 197) return 'A';
    if (c == 199) return 'C';
    if (c >= 200 && c <= 203) return 'E';
    if (c >= 204 && c <= 207) return 'I';
    if (c >= 210 && c <= 214) return 'O';
    if (c >= 217 && c <= 220) return 'U';
    return c;
}

static int matchName(const char *name, const char *query) {
    int i, j;
    for (i=0; name[i]; i++) {
        for (j=0; query[j] && fold(name[i+j]) == fold(query[j]); j++) {}
        if (!query[j]) return !i ? 0 : name[i-1] == ' ' ? 1 : 2;
    }
    return 3;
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
        /* Prefer a complete first word, e.g. 101 Street before 10111. */
        if (!rank && r->query[0]) {
            for (j=0; r->query[j]; j++) {}
            if (p->name[j] && p->name[j] != ' ') rank = 1;
        }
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
