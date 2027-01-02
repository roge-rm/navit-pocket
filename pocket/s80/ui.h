#ifndef NAVIT_S80_UI_H
#define NAVIT_S80_UI_H

#ifdef __cplusplus
extern "C" {
#endif
#include "engine.h"

typedef struct {
    int count;
    UIPlace places[16];
} UIBook;

typedef struct {
    int mode, night;
    UIBook saved, recent;
    int french;
    char region[64];
} UIPrefs;

typedef struct {
    Engine *engine;
    void (*busy)(void *);
    /* A count that goes up 64 times a second. */
    unsigned long (*ticks)(void *);
    void *owner;
    int regionCount, regionIndex;
    const char *(*regionName)(void *,int);
    void (*scanRegions)(void *);
    int (*openRegion)(void *,int);
    int btState, btAction, btError, btAge, btKnown;
    char btName[48], paired[16][48];
    int pairIndex, pairCount;
    int demoAvailable, demo;
    UIPrefs prefs;
    long x, y, homeX, homeY, startX, startY;
    int shift, screen, tile, selected, count, length;
    long fixX, fixY;
    int receiver, valid, speed, sats, paused;
    int mapError, pinned, route, cue;
    unsigned long ahead, metres, seconds;
    char query[96];
    int pendingSearch;
    UIPlace destination, stops[7];
    UIPlace draft[7], origin;
    int original[7];
    int draftCount, draftMode, customStart, field, insert, planning;
    unsigned long previewMetres, previewSeconds;
    int stopCount, adding, scope, regionFailed, tooLarge;
    /* Seconds off the route in a row, whether an automatic route is being worked out and
     * whether the last one failed, and how long after the last route, at routedAt, there can be one.
     * offAt is when it was last off the route or without a fix. */
    int missed, rerouting, failed;
    unsigned long routedAt, offAt, wait;
} UI;

void uiInit(UI *, Engine *, long x, long y);
void uiRestore(UI *, const UIPrefs *);
/* Also for a receiver that is disconnected, which leaves the trip and the map where they are. */
void uiEndDemo(UI *);
void uiFix(UI *, int valid, long x, long y, int speed, int sats);
int uiFollow(UI *);
/* Whether the last fix was off a route that follows the receiver. */
int uiMissed(UI *);
/* Whether it's time for a new route by itself, and working it out. Nothing else may be using the
 * engine. Fixes can come in meanwhile. */
int uiRerouteDue(UI *);
void uiReroute(UI *);
void uiPaint(UI *, void *canvas);
int uiKey(UI *, int key);
void uiSearchPending(UI *);

void box(void *, int x, int y, int w, int h, unsigned long rgb);
/* A negative centred value keeps the end of a long search visible. */
void label(void *, int x, int y, int width, const char *text, unsigned long rgb, int centred);
void icon(void *, int x, int y, int index);
int drawMap(void *, Engine *, long x, long y, int shift, int night);
#ifdef __cplusplus
}
#endif
#endif
