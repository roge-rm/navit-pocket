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
    char query[32];
    UIPlace destination, stops[7];
    int stopCount, adding, scope, regionFailed, tooLarge;
} UI;

void uiInit(UI *, Engine *, long x, long y);
void uiRestore(UI *, const UIPrefs *);
void uiEndDemo(UI *);
void uiFix(UI *, int valid, long x, long y, int speed, int sats);
int uiFollow(UI *);
void uiPaint(UI *, void *canvas);
int uiKey(UI *, int key);

void box(void *, int x, int y, int w, int h, unsigned long rgb);
void label(void *, int x, int y, int width, const char *text, unsigned long rgb, int centred);
void icon(void *, int x, int y, int index);
int drawMap(void *, Engine *, long x, long y, int shift, int night);
#ifdef __cplusplus
}
#endif
#endif
