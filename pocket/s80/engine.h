#ifndef NP_ENGINE_H
#define NP_ENGINE_H
#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    long x, y;
    char name[56];
} UIPlace;

typedef struct Engine Engine;
/* The caller owns the open map. readAt returns nonzero after an exact read. */
Engine *npOpen(void *context, void *(*alloc)(unsigned long), void (*release)(void *),
               int (*readAt)(void *,unsigned long,void *,unsigned long),
               unsigned long fileSize, long x, long y);
int npCentre(Engine *, long *x, long *y);
void npClose(Engine *e);
/* Give up everything but the view on screen and the route, to open another map beside this one. */
void npTrim(Engine *e);
/* Called with pieces the engine will read soon, in order, and with size 0 when a load ends.
 * It may start reading them, and must be done with them all before that last call returns. */
void npReadAhead(Engine *e, void (*ahead)(void *,unsigned long,unsigned long));
/* Called with the map's context between pieces of a load that the engine finishes before it returns.
 * The load gives up and fails if this returns nonzero. */
void npPause(Engine *e, int (*pause)(void *));
/* How the next routes will travel, so the tiles read for the map can serve them. */
void npMode(Engine *e, int mode);
/* Read a little of what may be needed next, for a map of this size and zoom. Returns 0 once there
 * is nothing left. still is set while the map isn't moving. Search results stay valid with onMap 0. */
int npIdle(Engine *e, int w, int h, int shift, int still, int onMap);
/* Read what npDraw needs for this map, which then draws it without reading anything. */
int npView(Engine *e, int w, int h, long x, long y, int shift);
/* Native RGB565, one map unit per pixel at shift 0, up to shift 5. */
int npDraw(Engine *e, unsigned short *pixels, int w, int h, long x, long y, int shift, int night);
enum { npLocal, npNearby, npWider, npTowns, npAutomatic };
int npSearch(Engine *e, const char *query, int scope);
/* Copy the name before the next search, redraw or route. */
const char *npResult(Engine *e, int index, long *x, long *y);
unsigned long npMetres(long x, long y, long destX, long destY);
/* Modes are driving, cycling and walking in that order. */
int npRoute(Engine *e, long x, long y, long destX, long destY, int mode);
/* One to seven stops including the final destination. Returns 32 if the trip is too large. */
int npItinerary(Engine *,long x,long y,const UIPlace *stops,int count,int mode);
/* The same, but the route there was stays as it is, with its progress, unless this one works. */
int npReroute(Engine *,long x,long y,const UIPlace *stops,int count,int mode);
int npPreview(Engine *,long x,long y,const UIPlace *stops,int count,int mode,unsigned long *metres,unsigned long *seconds);
/* What routes return when the npPause function stopped them. */
#define NP_STOPPED 99
int npNextStop(Engine *);
#ifdef PALM_BENCH
void benchMark(int id,unsigned long value);
void npSpent(Engine *,unsigned long *spent);
void npRouteData(Engine *,unsigned long *head,const void **path,const void **weights);
#endif
void npRewind(Engine *);
void npClear(Engine *e);
/* Straight, left, right, U-turn, arrival or off route. -1 without a route. */
int npGuide(Engine *e, long x, long y, unsigned long *ahead,
            unsigned long *remaining, unsigned long *seconds);

#ifdef __cplusplus
}
#endif
#endif
