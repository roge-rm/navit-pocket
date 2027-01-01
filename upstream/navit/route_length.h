#ifndef NAVIT_ROUTE_LENGTH_H
#define NAVIT_ROUTE_LENGTH_H

#include "coord.h"
#include "transform.h"

/* Road lengths in whole metres without floating point, which these processors have to emulate. The answer is
 * always the one the floating point sum gives: a length too close to a whole metre to be sure of is refused. */

#define ROUTE_LENGTH_BITS 12  /* fraction bits of a metre */
#define ROUTE_LENGTH_GRID 512 /* scales kept, 128 m of Mercator y apart */
#define ROUTE_LENGTH_COARSE 256 /* and 2048 m apart, which the others are worked out from */

/* Zeroed with the graph. Reciprocal scales in 1/2^32. */
struct route_length_scale {
    int index;
    unsigned inverse;
};

struct route_length_cache {
    struct route_length_scale entries[ROUTE_LENGTH_GRID];
    struct route_length_scale coarse[ROUTE_LENGTH_COARSE];
};

/* 2^15 / sqrt(v) in the middle of each 1/256 of v from 1/4 to 1. */
static const unsigned short route_length_roots[192] = {
    65281, 64781, 64292, 63814, 63347, 62889, 62442, 62004, 61575, 61154, 60742, 60339,
    59943, 59555, 59175, 58801, 58435, 58075, 57722, 57376, 57035, 56700, 56372, 56049,
    55731, 55419, 55112, 54810, 54513, 54221, 53933, 53650, 53371, 53097, 52826, 52560,
    52298, 52040, 51785, 51535, 51288, 51044, 50804, 50567, 50333, 50103, 49876, 49652,
    49430, 49212, 48997, 48784, 48574, 48367, 48163, 47961, 47761, 47564, 47370, 47178,
    46988, 46800, 46615, 46432, 46251, 46072, 45895, 45720, 45547, 45376, 45207, 45040,
    44875, 44711, 44550, 44390, 44232, 44075, 43920, 43767, 43615, 43465, 43316, 43169,
    43024, 42879, 42737, 42595, 42456, 42317, 42180, 42044, 41910, 41776, 41644, 41514,
    41384, 41256, 41129, 41003, 40878, 40754, 40631, 40510, 40390, 40270, 40152, 40035,
    39919, 39803, 39689, 39576, 39464, 39352, 39242, 39133, 39024, 38916, 38810, 38704,
    38599, 38494, 38391, 38289, 38187, 38086, 37986, 37887, 37788, 37690, 37593, 37497,
    37401, 37307, 37213, 37119, 37027, 36935, 36843, 36753, 36663, 36573, 36485, 36397,
    36309, 36222, 36136, 36051, 35966, 35882, 35798, 35715, 35632, 35550, 35469, 35388,
    35307, 35228, 35148, 35070, 34991, 34914, 34837, 34760, 34684, 34608, 34533, 34458,
    34384, 34310, 34237, 34164, 34092, 34020, 33949, 33878, 33807, 33737, 33668, 33599,
    33530, 33461, 33393, 33326, 33259, 33192, 33126, 33060, 32994, 32929, 32864, 32800,
};

/* sqrt(n) in 1/2^12, never more than n / 2^24 + 1 away. */
static inline unsigned route_length_root(unsigned n) {
    unsigned shift = 0, root, square, rest;
    int i;
    if (!n)
        return 0;
    if (!(n >> 16)) {
        n <<= 16;
        shift = 8;
    }
    if (!(n >> 24)) {
        n <<= 8;
        shift += 4;
    }
    if (!(n >> 28)) {
        n <<= 4;
        shift += 2;
    }
    if (!(n >> 30)) {
        n <<= 2;
        shift++;
    }
    /* 1 / sqrt(n / 2^32) in 1/2^30, two Newton steps from the table. */
    root = (unsigned)route_length_roots[(n >> 24) - 64] << 15;
    for (i = 0; i < 2; i++) {
        square = ((unsigned long long)root * root) >> 32;
        rest = (3U << 28) - (unsigned)(((unsigned long long)n * square) >> 32);
        root = ((unsigned long long)root * rest) >> 27 >> 2;
    }
    /* That gives sqrt(n / 2^32) in 1/2^30, and sqrt(n) is 2^16 times as much. */
    return (unsigned)(((unsigned long long)n * root) >> 32) >> (2 + shift);
}

static inline unsigned route_length_coarse(struct route_length_cache *cache, int index) {
    struct route_length_scale *entry = &cache->coarse[(unsigned)index % ROUTE_LENGTH_COARSE];
    if (entry->index != index || !entry->inverse) {
        double scale = transform_scale(index * 2048);
        entry->index = index;
        entry->inverse = scale > 1.0000001 ? (unsigned)(4294967296.0 / scale) : 4294967295U;
    }
    return entry->inverse;
}

static inline unsigned route_length_inverse(struct route_length_cache *cache, int index) {
    struct route_length_scale *entry = &cache->entries[(unsigned)index % ROUTE_LENGTH_GRID];
    if (entry->index != index || !entry->inverse) {
        /* A parabola through three coarse scales is within a few 1/2^32 of the real one. */
        int step = index & 15;
        unsigned a = route_length_coarse(cache, index >> 4), b = route_length_coarse(cache, (index >> 4) + 1);
        int first = (int)(b - a), second = (int)(route_length_coarse(cache, (index >> 4) + 2) - b) - first;
        long long inverse = (long long)a + first * step / 16 - second * step * (16 - step) / 512;
        entry->index = index;
        entry->inverse = inverse < 4294967295LL ? (unsigned)inverse : 4294967295U;
    }
    return entry->inverse;
}

/**
 * @brief Length of a line in whole metres
 *
 * @param cache Scales from earlier lines
 * @param c The coordinates as x and y pairs in Navit's Mercator projection
 * @param count How many pairs
 * @return The length, or -1 if it has to be worked out in floating point
 */
static inline int route_length(struct route_length_cache *cache, const int *c, int count) {
    unsigned sum = 0, error = 0;
    for (; count > 1; count--, c += 2) {
        int dx = c[0] - c[2], dy = c[1] - c[3], y, step;
        unsigned root, inverse;
        if ((unsigned)(dx + 32767) > 65534 || (unsigned)(dy + 32767) > 65534)
            return -1;
        root = route_length_root(dx * dx + dy * dy);
        y = (c[1] + c[3]) / 2;
        inverse = route_length_inverse(cache, y >> 7);
        step = (int)(route_length_inverse(cache, (y >> 7) + 1) - inverse);
        /* Neighbouring scales differ by less than 2^17 here. */
        inverse += (step * (y & 127)) >> 7;
        sum += ((unsigned long long)root * inverse) >> 32;
        error += 3;
        if (sum >> 30)
            return -1;
    }
    error += sum >> 23;
    if (count && (sum < error ? sum != 0 : (sum - error) >> ROUTE_LENGTH_BITS != (sum + error) >> ROUTE_LENGTH_BITS))
        return -1;
    return sum >> ROUTE_LENGTH_BITS;
}

#endif
