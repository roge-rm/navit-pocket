/* The launch block contains big-endian Palm words. */
#define AIRPORT_X (-12677394L)
#define AIRPORT_Y 6637133L
#define MAX_TILES 768
#define SEARCH_AREA 1
#define ROUTE_AREA 2
#define TOWN_INDEX 3
#define BLOCK 49152UL
#define CACHE_BLOCKS 16
#define LINES_PER_BLOCK 4096UL
#define REDRAW 1
#define DECODE 2
#define FIND 3
#define ROUTE 4
#define GUIDE 5
#define FETCH 6
#define ICON 7
#define ICON_SIZE 40
enum { iconPressed=1, iconPlus=2, iconDisabled=4 };
#define STORE_BLOCKS 16
#define STORE_WORDS 2048
#include "bench.h"
enum { straightAhead, turnLeft, turnRight, turnBack, atEnd, offRoute };
#define RESULTS 40
#define PLACE_BLOCKS 8
#define PER_BLOCK 768
#define WORK_BLOCKS 40
#define RULE_LIMIT 1024
#define REGIONAL_TIGHT 2
#define REGIONAL_BLOCKS 13

typedef struct { long x, y; } Point;
typedef struct {
    long x[4], y[4];
    unsigned short next, only, count, reserved;
} Turn;
typedef struct {
    unsigned long extra[3];
    unsigned short heads[1024], used, reserved;
    Turn rules[RULE_LIMIT];
} Turns;
typedef struct {
    long x, y;
    unsigned char kind;
    char name[55];
} Place;

/* Tiles kept for later routes. The launcher owns the blocks and says how many there can be. */
typedef struct {
    unsigned long blocks[STORE_BLOCKS], limit, native[STORE_WORDS];
} Store;

typedef struct {
    unsigned long width, height, shift, radius, task, regional, townStart;
    long x, y, originX, originY;
    unsigned long op, input, tile, arena, pixels, packed, size, crc, method;
    unsigned long count, lines, begin, end, cache[CACHE_BLOCKS], refs[MAX_TILES];
    unsigned long turns, areas, areaUsed;
    unsigned long places[PLACE_BLOCKS], placeCount, work[WORK_BLOCKS];
    unsigned long path, pathCount, gap, distance, mode, pointCount, weights, remaining, travelCost;
    Point points[8], fix;
    unsigned long legEnd[8], legLimit, progress, instruction, ahead;
    unsigned long nearby, resultCount, results[RESULTS], metres[RESULTS];
    char query[32];
    /* Once decoding finishes, the renderer can reuse the name index. */
    union {
        unsigned short placeHash[8192];
        struct {
            unsigned short rows[5120];
            struct RoadBox { short left, top, right, bottom, layers, pad; } boxes[512];
        } draw;
    } scratch;
    unsigned long indexed, night;
    /* Tile being read, room to keep around the area, and tiles after it that are in the store. */
    unsigned long store, index, slack, held[MAX_TILES/32];
    /* Icon pixels, its art or 0 for a zoom button, the palette or map bitmap, and the button's place in that. */
    unsigned long icon, art, under, look;
    long column, row;
    /* Native-only fields, valid during one ARM call. */
    void *emulator;
    unsigned long (*allocate)(void *, unsigned long, void *, unsigned long);
    unsigned long exhausted;
#ifdef NP_NATIVE_WORDS
    /* A crowded view may shrink to this radius, and needs the bounds of its tiles for that. A crowded
     * route keeps its small roads 1, 2 or 4 times closer to the stops. */
    long least, *bounds;
    unsigned long coarse;
#endif
#ifdef PALM_BENCH
    unsigned long spent[PHASES];
#endif
} Request;

/* Both compilers must agree on the offsets after the scratch buffer. */
typedef char ScratchFits[(sizeof(((Request *)0)->scratch)==16384) ? 1 : -1];

#if !defined(PALM_ARM) || defined(NP_NATIVE_WORDS)
/* Longer trips need the same detour space regardless of where the map was panned. */
static int cachedTrip(Request *v, long left, long right, long bottom, long top) {
    long limit;
    if (v->radius != 4608 && v->radius != 2000) return 0;
    limit = v->radius-508;
    return right-left <= limit && top-bottom <= limit &&
        left >= v->originX-limit && right <= v->originX+limit &&
        bottom >= v->originY-limit && top <= v->originY+limit;
}
#endif
