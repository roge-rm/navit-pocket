/* Keep leg indices intact while browsing. The editor skips completed stops. */
static UInt16 passedStops(App *a) {
    return a->nextStop>1 && a->nextStop<a->count ? a->nextStop-1 : 0;
}

static UInt16 tripRows(App *a) {
    return a->count-passedStops(a);
}

static Place *tripRow(App *a, UInt16 i) {
    return a->itinerary+i+(i ? passedStops(a) : 0);
}

static void remainingTrip(App *a) {
    UInt16 passed=passedStops(a);
    if (passed) {
        a->count-=passed;
        MemMove(a->itinerary+1,a->itinerary+passed+1,(a->count-1)*sizeof(Place));
    }
    a->nextStop=1;
}
