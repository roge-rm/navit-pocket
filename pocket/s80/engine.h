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
/* Native RGB565, one map unit per pixel at shift 0, up to shift 5. */
int npDraw(Engine *e, unsigned short *pixels, int w, int h, long x, long y, int shift, int night);
/* Scope: local, nearby POIs, wider area, towns in this region. */
int npSearch(Engine *e, const char *query, int scope);
/* Copy the name before the next search, redraw or route. */
const char *npResult(Engine *e, int index, long *x, long *y);
unsigned long npMetres(long x, long y, long destX, long destY);
/* Modes are driving, cycling and walking in that order. */
int npRoute(Engine *e, long x, long y, long destX, long destY, int mode);
/* One to seven stops including the final destination. */
int npItinerary(Engine *,long x,long y,const UIPlace *stops,int count,int mode);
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
