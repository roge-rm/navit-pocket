#ifndef NAVIT_RASTER16_H
#define NAVIT_RASTER16_H

#include "point.h"
#include <stdlib.h>
#include <string.h>

/* Draws lines up to four pixels wide and filled shapes straight into a 16-bit 5-6-5 bitmap. Every pixel is the one
 * Windows CE's GDI sets, including how it clips lines, except that GDI leaves out a pixel at some very sharp corners of
 * wide outlines. pocket/test_raster16.c compares the two. */

#define RASTER16_LIMIT 8000      /* largest coordinate that can't overflow */
#define RASTER16_WIDE_LIMIT 1000 /* the same for lines wider than a pixel, and their tallest bitmap */

struct raster16 {
    unsigned short *pixels;
    int width, height, stride; /* in pixels */
};

/* Takes a COLORREF, which has red in the low byte. */
static inline unsigned short raster16_colour(unsigned long c) {
    return (c & 0xf8) << 8 | (c >> 5 & 0x7e0) | (c >> 19 & 0x1f);
}

/* 0xRRGGBB as GDI widens it. Full is 1 from Windows CE 5, where white stays white, and 0 before, where the low bits
 * are left clear. */
static inline unsigned raster16_wide(unsigned c, int full) {
    unsigned r = c >> 11, g = c >> 5 & 63, b = c & 31;
    if (!full)
        return r << 19 | g << 10 | b << 3;
    return (r << 3 | r >> 2) << 16 | (g << 2 | g >> 4) << 8 | (b << 3 | b >> 2);
}

static inline unsigned short raster16_narrow(unsigned c) {
    return (c >> 8 & 0xf800) | (c >> 5 & 0x7e0) | (c >> 3 & 0x1f);
}

static inline int raster16_fits(const struct point *p, int count, int width) {
    int i, limit = width > 1 ? RASTER16_WIDE_LIMIT : RASTER16_LIMIT;
    for (i = 0; i < count; i++)
        if (p[i].x < -limit || p[i].x > limit || p[i].y < -limit || p[i].y > limit)
            return 0;
    return 1;
}

static inline void raster16_span(unsigned short *p, int n, unsigned short c) {
    unsigned two = c | (unsigned)c << 16, *q;
    if (n > 0 && ((size_t)p & 2)) {
        *p++ = c;
        n--;
    }
    for (q = (unsigned *)(void *)p; n >= 16; n -= 16, q += 8) {
        q[0] = two;
        q[1] = two;
        q[2] = two;
        q[3] = two;
        q[4] = two;
        q[5] = two;
        q[6] = two;
        q[7] = two;
    }
    for (; n >= 2; n -= 2)
        *q++ = two;
    if (n > 0)
        *(unsigned short *)(void *)q = c;
}

static inline void raster16_rect(const struct raster16 *r, int left, int top, int right, int bottom, unsigned short c) {
    int y;
    if (left < 0)
        left = 0;
    if (top < 0)
        top = 0;
    if (right > r->width)
        right = r->width;
    if (bottom > r->height)
        bottom = r->height;
    for (y = top; y < bottom; y++)
        raster16_span(r->pixels + y * r->stride + left, right - left, c);
}

/* The last pixel is left out, like LineTo. */
static void raster16_line(const struct raster16 *r, struct point a, struct point b, unsigned short c) {
    int dx = b.x - a.x, dy = b.y - a.y, adx = abs(dx), ady = abs(dy), flat = adx >= ady;
    int major = flat ? adx : ady, minor = flat ? ady : adx;
    int p = flat ? a.x : a.y, q = flat ? a.y : a.x;                                 /* along and across */
    int sp = (flat ? dx : dy) < 0 ? -1 : 1, sq = (flat ? dy : dx) < 0 ? -1 : 1;
    int plast = (flat ? r->width : r->height) - 1, qlast = (flat ? r->height : r->width) - 1;
    int start = major - !(flat && dy < 0); /* halves go up only on lines that rise */
    int pstep = flat ? sp : sp * r->stride, qstep = flat ? sq * r->stride : sq;
    int lead, count = major, left, e;
    unsigned short *at;

    if (!major)
        return;
    /* GDI moves the start to each edge in turn and forgets the fraction. */
    lead = sp > 0 ? -p : p - plast;
    if (lead > 0) {
        q += sq * ((2 * minor * lead + start) / (2 * major));
        p += sp * lead;
        count -= lead;
    }
    lead = sq > 0 ? -q : q - qlast;
    if (lead > 0) {
        int k;
        if (!minor)
            return;
        k = (2 * major * lead - start + 2 * minor - 1) / (2 * minor);
        p += sp * k;
        q += sq * lead;
        count -= k;
    }
    if (p < 0 || p > plast || q < 0 || q > qlast)
        return;
    left = sp > 0 ? plast - p + 1 : p + 1;
    if (count > left)
        count = left;
    if (count <= 0)
        return;
    left = sq > 0 ? qlast - q : q; /* steps across before leaving the bitmap */
    at = r->pixels + (flat ? q * r->stride + p : p * r->stride + q);
    for (e = start;;) {
        *at = c;
        if (!--count)
            return;
        at += pstep;
        e += 2 * minor;
        if (e >= 2 * major) {
            e -= 2 * major;
            if (!left--)
                return;
            at += qstep;
        }
    }
}

/* n / d rounded down for n from 0 and d from 1, where n * d is under 2^32 for any d under 1024. Older ARM chips have no
 * division of their own. */
static inline int raster16_divide(unsigned n, int d) {
    static unsigned inverse[1024];
    if (d >= 1024)
        return n / d;
    if (!inverse[d])
        inverse[d] = d > 1 ? 0xffffffffu / d + 1 : 0xffffffffu;
    return d > 1 ? (int)((unsigned long long)n * inverse[d] >> 32) : (int)n;
}

/* Fills a triangle or a rectangle at any angle. The corners are in sixteenths of a pixel. */
static void raster16_convex(const struct raster16 *r, const struct point *p, int count, unsigned short c) {
    short sides[2][RASTER16_WIDE_LIMIT], *up = sides[0], *down = sides[1];
    unsigned short *row;
    int top = p[0].y, bottom = p[0].y, least = p[0].x, most = p[0].x, i, y;
    /* Opposite sides of a rectangle have the same slope. */
    int run[2] = {0, 0}, drop[2] = {0, 0}, steps[2] = {0, 0}, parts[2] = {0, 0};
    for (i = 1; i < count; i++) {
        if (top > p[i].y)
            top = p[i].y;
        if (bottom < p[i].y)
            bottom = p[i].y;
        if (least > p[i].x)
            least = p[i].x;
        if (most < p[i].x)
            most = p[i].x;
    }
    /* Most corners are too thin to reach a pixel, or are off to one side. */
    if ((top + 15) >> 4 == (bottom + 15) >> 4 || (least + 15) >> 4 == (most + 15) >> 4 || bottom <= 0 || most <= 0
        || top > r->height * 16 || least > r->width * 16)
        return;
    top = top > 0 ? (top + 15) >> 4 : 0;
    bottom = (bottom + 15) >> 4;
    if (bottom > r->height)
        bottom = r->height;
    /* Short road edges and their joins repeat at different places. Keep their unclipped row spans
     * relative to the first corner. Drawing runs on the UI thread. */
    struct spans {
        int dx, dy, ex, ey, fx, fy;
        signed char left[12], right[12];
    };
    static struct spans saved[512];
    struct spans *save = NULL;
    int origin = p[0].x >> 4;
    if (bottom - top <= 12 && top > 0 && bottom < r->height && least >= 0 && most <= r->width * 16
        && most - least <= 1024) {
        int dx = p[1].x - p[0].x, dy = p[1].y - p[0].y;
        int ex = p[2].x - p[0].x, ey = p[2].y - p[0].y;
        int fx = (count == 3 ? 1 : 17) + (p[0].x & 15), fy = p[0].y & 15;
        save = &saved[((unsigned)dx * 19 + dy * 37 + ex * 43 + ey * 71 + fx) % 512];
        /* For rectangles the fourth corner follows from the other three. Triangles start at a whole pixel. */
        if (save->fx == fx && save->fy == fy && save->dx == dx && save->dy == dy && save->ex == ex && save->ey == ey) {
            int x;
            row = r->pixels + top * r->stride + origin;
            for (i = 0; i < bottom - top; i++, row += r->stride)
                for (x = save->left[i]; x < save->right[i]; x++)
                    row[x] = c;
            return;
        }
        save->dx = dx;
        save->dy = dy;
        save->ex = ex;
        save->ey = ey;
        save->fx = fx;
        save->fy = fy;
    }
    /* Each row crosses one side that goes down and one that goes up. */
    for (i = 0; i < count; i++) {
        const struct point *a = &p[i ? i - 1 : count - 1], *b = &p[i], *t;
        short *at, *end, *side = down;
        int first, last, high, across, unit, x, rest, step, part, n;
        if (a->y > b->y) {
            t = a;
            a = b;
            b = t;
            side = up;
        }
        first = a->y > 0 ? (a->y + 15) >> 4 : 0;
        last = (b->y + 15) >> 4;
        if (last > bottom)
            last = bottom;
        if (first >= last)
            continue;
        high = b->y - a->y;
        across = b->x - a->x;
        unit = high * 16;
        n = a->x * high + across * (first * 16 - a->y);
        /* x is rounded up, rest is from -unit + 1 to 0. Adding 2048 keeps it above 0. */
        if (high < 1024)
            x = raster16_divide(((n + unit - 1) >> 4) + 2048 * high, high) - 2048;
        else
            x = n > 0 ? (n + unit - 1) / unit : n / unit;
        rest = n - x * unit;
        if (across != run[i & 1] || high != drop[i & 1]) {
            step = across < 0 ? -raster16_divide(high - 1 - across, high) : raster16_divide(across, high);
            run[i & 1] = across;
            drop[i & 1] = high;
            steps[i & 1] = step;
            parts[i & 1] = (across - step * high) * 16;
        }
        step = steps[i & 1];
        part = parts[i & 1];
        for (at = side + first, end = side + last; at < end; at++) {
            *at = x;
            x += step;
            rest += part;
            if (rest > 0) {
                rest -= unit;
                x++;
            }
        }
    }
    row = r->pixels + top * r->stride;
    for (y = top; y < bottom; y++, row += r->stride) {
        int from = up[y], to = down[y];
        if (from > to) {
            from = to;
            to = up[y];
        }
        if (from < 0)
            from = 0;
        if (to > r->width)
            to = r->width;
        if (save) {
            save->left[y - top] = from - origin;
            save->right[y - top] = to - origin;
        }
        if (to - from > 8)
            raster16_span(row + from, to - from, c);
        else
            for (; from < to; from++)
                row[from] = c;
    }
}

/* Half the width across a line, in sixteenths. GDI guesses the length as 17/16 of the longer side unless the line is
 * nearly level or upright. */
static inline struct point raster16_half(struct point a, struct point b, int width) {
    struct point half;
    int dx = b.x - a.x, dy = b.y - a.y, adx = abs(dx), ady = abs(dy);
    int longer = adx > ady ? adx : ady, shorter = adx > ady ? ady : adx, w = width * 8;
    if (4 * shorter >= longer) {
        longer *= 17;
        w *= 16;
    }
    half.x = longer ? raster16_divide(w * ady, longer) : 0;
    half.y = longer ? raster16_divide(w * adx, longer) : 0;
    if (dy > 0)
        half.x = -half.x;
    if (dx < 0)
        half.y = -half.y;
    return half;
}

static void raster16_wide_line(const struct raster16 *r, struct point a, struct point b, struct point half,
                               unsigned short c) {
    struct point p[4];
    if (a.x == b.x && a.y == b.y)
        return;
    p[0].x = a.x * 16 + half.x;
    p[0].y = a.y * 16 + half.y;
    p[1].x = a.x * 16 - half.x;
    p[1].y = a.y * 16 - half.y;
    p[2].x = b.x * 16 - half.x;
    p[2].y = b.y * 16 - half.y;
    p[3].x = b.x * 16 + half.x;
    p[3].y = b.y * 16 + half.y;
    raster16_convex(r, p, 4, c);
}

static inline void raster16_lines(const struct raster16 *r, const struct point *p, int count, int width,
                                  unsigned short c) {
    int i;
    for (i = 1; i < count; i++) {
        if (width > 1)
            raster16_wide_line(r, p[i - 1], p[i], raster16_half(p[i - 1], p[i], width), c);
        else
            raster16_line(r, p[i - 1], p[i], c);
    }
}

/* The outline of a shape with a wide pen. The outside of each corner is cut straight across. */
static void raster16_wide_outline(const struct raster16 *r, const struct point *p, int count, int width,
                                  unsigned short c) {
    int i, last = count - 1, next;
    struct point half;
    /* Starts with the line that ends at the first point, leaving out points on top of the one before. */
    while (last > 0 && p[last].x == p[0].x && p[last].y == p[0].y)
        last--;
    if (last <= 0)
        return;
    half = raster16_half(p[last], p[0], width);
    for (i = 0; i <= last; i = next) {
        struct point from = p[i ? i - 1 : last], at = p[i], to, after, corner[3];
        int side;
        raster16_wide_line(r, from, at, half, c);
        for (next = i + 1; next <= last && p[next].x == at.x && p[next].y == at.y; next++)
            ;
        to = p[next <= last ? next : 0];
        after = raster16_half(at, to, width);
        side = (at.x - from.x) * (to.y - at.y) - (at.y - from.y) * (to.x - at.x) > 0 ? -1 : 1;
        corner[0].x = at.x * 16;
        corner[0].y = at.y * 16;
        corner[1].x = corner[0].x + side * half.x;
        corner[1].y = corner[0].y + side * half.y;
        corner[2].x = corner[0].x + side * after.x;
        corner[2].y = corner[0].y + side * after.y;
        raster16_convex(r, corner, 3, c);
        half = after;
    }
}

struct raster16_edge {
    int top, bottom;
    int x, step, error, part, height; /* x is rounded down, error / height is the rest */
    int winding;
};

static inline void raster16_step(struct raster16_edge *e) {
    e->x += e->step;
    e->error += e->part;
    if (e->error >= e->height) {
        e->error -= e->height;
        e->x++;
    }
}

/* Fills by the winding rule and draws the outline over it, like Polygon with a pen and brush of one colour. */
static void raster16_polygon(const struct raster16 *r, const struct point *p, int count, int width, unsigned short c) {
    struct raster16_edge few[64], *edges = few, *live[128], **active = live, **order;
    void *big = NULL;
    int i, j, y, n = 0, used = 0, next = 0;

    if (count > 64) {
        big = malloc(count * (sizeof(*edges) + 2 * sizeof(*active)));
        if (!big)
            return;
        edges = big;
        active = (struct raster16_edge **)(void *)(edges + count);
    }
    order = active + (count > 64 ? count : 64); /* edges from the top down */
    for (i = 0; i < count; i++) {
        const struct point *a = &p[i ? i - 1 : count - 1], *b = &p[i], *t;
        struct raster16_edge *e = &edges[n];
        int dx, above, winding = 1;
        if (a->y == b->y)
            continue;
        if (a->y > b->y) {
            t = a;
            a = b;
            b = t;
            winding = -1;
        }
        if (b->y <= 0 || a->y >= r->height)
            continue;
        e->winding = winding;
        e->top = a->y;
        e->bottom = b->y;
        e->x = a->x;
        e->error = 0;
        e->step = e->part = 0;
        e->height = b->y - a->y;
        dx = b->x - a->x;
        if (e->height > 1 && dx) {
            if (abs(dx) >= e->height)
                e->step = dx < 0 ? -raster16_divide(-dx, e->height) : raster16_divide(dx, e->height);
            e->part = dx - e->step * e->height;
            if (e->part < 0) {
                e->part += e->height;
                e->step--;
            }
        }
        above = -e->top;
        if (above > 0) {
            int whole = e->part * above / e->height;
            e->x += e->step * above + whole;
            e->error = e->part * above - whole * e->height;
            e->top = 0;
        }
        for (j = n++; j > 0 && order[j - 1]->top > e->top; j--)
            order[j] = order[j - 1];
        order[j] = e;
    }
    for (y = n ? order[0]->top : 0; y < r->height && (used || next < n); y++) {
        unsigned short *row = r->pixels + y * r->stride;
        int winding = 0, from = 0;
        while (next < n && order[next]->top <= y)
            active[used++] = order[next++];
        if (used == 2 && active[0]->winding != active[1]->winding) {
            /* Most rows of a road or a simple area have two sides. */
            struct raster16_edge *e = active[0], *f = active[1];
            int end = e->bottom < f->bottom ? e->bottom : f->bottom;
            if (next < n && order[next]->top < end)
                end = order[next]->top;
            if (end > r->height)
                end = r->height;
            for (; y < end; y++, row += r->stride) {
                int x = e->x + (e->error > 0), to = f->x + (f->error > 0);
                if (x > to) {
                    int t = x;
                    x = to;
                    to = t;
                }
                if (x < 0)
                    x = 0;
                if (to > r->width)
                    to = r->width;
                if (to > x)
                    raster16_span(row + x, to - x, c);
                raster16_step(e);
                raster16_step(f);
            }
            used = 0;
            if (e->bottom > y)
                active[used++] = e;
            if (f->bottom > y)
                active[used++] = f;
            y--;
            continue;
        }
        for (i = 1; i < used; i++) {
            struct raster16_edge *e = active[i];
            for (j = i; j > 0 && (active[j - 1]->x > e->x || (active[j - 1]->x == e->x && active[j - 1]->error > 0
                                                             && e->error == 0)); j--)
                active[j] = active[j - 1];
            active[j] = e;
        }
        for (i = j = 0; i < used; i++) {
            struct raster16_edge *e = active[i];
            int x = e->x + (e->error > 0);
            if (!winding)
                from = x;
            winding += e->winding;
            if (!winding) {
                if (from < 0)
                    from = 0;
                if (x > r->width)
                    x = r->width;
                if (x > from)
                    raster16_span(row + from, x - from, c);
            }
            if (y + 1 < e->bottom) {
                raster16_step(e);
                active[j++] = e;
            }
        }
        used = j;
    }
    free(big);
    if (width > 1)
        raster16_wide_outline(r, p, count, width, c);
    else
        for (i = 0; i < count; i++)
            raster16_line(r, p[i], p[i + 1 < count ? i + 1 : 0], c);
}

/* Copies an overlay onto the picture. Key is the overlay's background in 0xBBGGRR, which alpha makes solid (65535) or
 * lets the map show through. The dark discs of the zoom buttons are always mixed with the map. */
static void raster16_overlay(const struct raster16 *to, const struct raster16 *from, int x, int y, int left, int top,
                             int right, int bottom, unsigned key, int alpha, int zoom, int full) {
    unsigned short key16 = raster16_narrow(key), red[32], green[64], blue[32];
    int matches = raster16_wide(key16, full) == key, keyed = matches && alpha < 65535, i, row;

    if (keyed && alpha) {
        for (i = 0; i < 32; i++) {
            int wide = raster16_wide(i, full);
            red[i] = ((65535 - alpha) * wide + alpha * (int)(key >> 16)) / 65535 >> 3 << 11;
            blue[i] = ((65535 - alpha) * wide + alpha * (int)(key & 255)) / 65535 >> 3;
        }
        for (i = 0; i < 64; i++)
            green[i] = ((65535 - alpha) * (int)(raster16_wide(i << 5, full) >> 8) + alpha * (int)(key >> 8 & 255))
                / 65535 >> 2 << 5;
    }
    for (row = top; row < bottom; row++) {
        const unsigned short *s = from->pixels + row * from->stride + left;
        unsigned short *d = to->pixels + (y + row) * to->stride + x + left;
        if (!keyed && !zoom) {
            memcpy(d, s, (right - left) * sizeof(*d));
            continue;
        }
        for (i = right - left; i > 0; i--, s++, d++) {
            unsigned c = *s;
            if (c == key16 && matches) {
                if (!keyed)
                    *d = c;
                else if (alpha)
                    *d = red[*d >> 11] | green[*d >> 5 & 63] | blue[*d & 31];
            } else if (zoom && (c >> 5 & 63) < 32)
                *d = raster16_narrow(3 * ((raster16_wide(c, full) & 0xfcfcfc) >> 2)
                                     + ((raster16_wide(*d, full) & 0xfcfcfc) >> 2));
            else
                *d = c;
        }
    }
}

static inline void raster16_copy(const struct raster16 *to, const struct raster16 *from, int left, int top, int right,
                                 int bottom) {
    int y;
    if (left >= right)
        return;
    for (y = top; y < bottom; y++)
        memcpy(to->pixels + y * to->stride + left, from->pixels + y * from->stride + left,
               (right - left) * sizeof(*to->pixels));
}

/* Copies the whole picture moved by x and y, with the background colour where nothing lands. */
static inline void raster16_shift(const struct raster16 *to, const struct raster16 *from, int x, int y,
                                  unsigned short back) {
    int row, left = x > 0 ? x : 0, right = x < 0 ? to->width + x : to->width;
    for (row = 0; row < to->height; row++) {
        unsigned short *d = to->pixels + row * to->stride;
        if (row - y < 0 || row - y >= from->height || right <= left) {
            raster16_span(d, to->width, back);
            continue;
        }
        raster16_span(d, left, back);
        memcpy(d + left, from->pixels + (row - y) * from->stride + left - x, (right - left) * sizeof(*d));
        raster16_span(d + right, to->width - right, back);
    }
}

#endif
