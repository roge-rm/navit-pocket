#ifndef NAVIT_TILE_INFLATE_H
#define NAVIT_TILE_INFLATE_H

#include <string.h>

/* Unpacks a whole raw deflate stream from one buffer into another, for little endian processors. Input is read two
 * bytes at a time and copies go a word at a time where they line up, as most do in tiles made of 32 bit numbers.
 * Anything unusual returns 0 and zlib gets to deal with it. */

#define TILE_INFLATE_LENGTH_BITS 10
#define TILE_INFLATE_DISTANCE_BITS 8
#define TILE_INFLATE_DISTANCE_OFFSET 5464 /* of `distance` in struct tile_inflate */

/* Table entries: bits used in 0-7, extra bits in 8-15, literal, base or subtable in 16-30. Bit 31 is clear for
 * literals only. The special ones have bit 14 as well. */
#define TILE_INFLATE_OTHER 0x80000000U
#define TILE_INFLATE_SPECIAL 0x4000
#define TILE_INFLATE_BAD (TILE_INFLATE_OTHER | TILE_INFLATE_SPECIAL)
#define TILE_INFLATE_TABLE (TILE_INFLATE_BAD | 0x1000) /* subtable bits in 8-11 */
#define TILE_INFLATE_END (TILE_INFLATE_BAD | 0x2000)
#define TILE_INFLATE_IS(entry, kind) (((entry) & 0xf000) == ((kind) & 0xf000))
#define TILE_INFLATE_VALUE(entry) ((entry) << 1 >> 17)

struct tile_inflate {
    /* Room for the largest subtables 288 and 32 codes of up to 15 bits can need. */
    unsigned length[1366];
    unsigned distance[434];
    unsigned char lens[288 + 32 + 138];
};

static const unsigned short tile_inflate_length_base[29] = {3,  4,  5,  6,  7,  8,  9,  10, 11,  13,  15,  17,  19,  23, 27,
                                                            31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
static const unsigned char tile_inflate_length_extra[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2,
                                                            2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
static const unsigned short tile_inflate_distance_base[30] = {
    1,   2,   3,   4,   5,   7,    9,    13,   17,   25,   33,   49,   65,    97,    129,
    193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};

static unsigned tile_inflate_entry(int kind, int symbol) {
    if (kind == 0)
        return symbol << 16;
    if (kind == 1) {
        if (symbol < 256)
            return symbol << 16;
        if (symbol == 256)
            return TILE_INFLATE_END;
        if (symbol > 285)
            return TILE_INFLATE_BAD;
        return (unsigned)tile_inflate_length_base[symbol - 257] << 16 | TILE_INFLATE_OTHER
               | tile_inflate_length_extra[symbol - 257] << 8;
    }
    if (symbol > 29)
        return TILE_INFLATE_BAD;
    return (unsigned)tile_inflate_distance_base[symbol] << 16 | TILE_INFLATE_OTHER
           | (symbol < 4 ? 0 : (symbol >> 1) - 1) << 8;
}

/* Fills a lookup table from code lengths. Returns 0 for a set of codes that isn't complete. */
static int tile_inflate_table(unsigned *table, int size, int bits, const unsigned char *lens, int count, int kind) {
    unsigned short offsets[16], sorted[288];
    int counts[16] = {0}, i, len, left = 1, used = 1 << bits, code = 0, last = -1, sub = 0, sub_bits = 0;
    for (i = 0; i < count; i++)
        counts[lens[i]]++;
    counts[0] = 0;
    for (len = 1; len < 16; len++) {
        left = left * 2 - counts[len];
        if (left < 0)
            return 0;
    }
    if (left)
        return 0;
    offsets[1] = 0;
    for (len = 1; len < 15; len++)
        offsets[len + 1] = offsets[len] + counts[len];
    for (i = 0; i < count; i++)
        if (lens[i])
            sorted[offsets[lens[i]]++] = i;
    i = 0;
    for (len = 1; len < 16; len++) {
        int n;
        for (n = counts[len]; n > 0; n--) {
            unsigned entry = tile_inflate_entry(kind, sorted[i++]);
            int at, step;
            if (len <= bits) {
                entry |= len;
                step = 1 << len;
                for (at = code; at < 1 << bits; at += step)
                    table[at] = entry;
            } else {
                if ((code & ((1 << bits) - 1)) != last) {
                    int room = 1, wide = len;
                    /* The longest code with this start decides how big its subtable is. */
                    last = code & ((1 << bits) - 1);
                    sub_bits = len - bits;
                    room = (1 << sub_bits) - n;
                    while (room > 0 && wide < 15) {
                        wide++;
                        sub_bits++;
                        room = room * 2 - counts[wide];
                    }
                    sub = used;
                    used += 1 << sub_bits;
                    if (used > size)
                        return 0;
                    table[last] = (unsigned)sub << 16 | TILE_INFLATE_TABLE | sub_bits << 8 | bits;
                }
                entry |= len - bits;
                step = 1 << (len - bits);
                for (at = code >> bits; at < 1 << sub_bits; at += step)
                    table[sub + at] = entry;
            }
            /* Codes are read from their top bit down, so count up from that end. */
            step = 1 << (len - 1);
            while (code & step)
                step >>= 1;
            code = step ? (code & (step - 1)) + step : 0;
        }
    }
    return 1;
}

/* At least 16 bits are ready after this. Zeros follow the end of the input. */
#define TILE_INFLATE_FILL()                                                                                            \
    if (ready < 16) {                                                                                                  \
        if (careful && (const unsigned char *)in + 2 > in_end) {                                                       \
            if ((const unsigned char *)in < in_end)                                                                    \
                bits |= (unsigned)*(const unsigned char *)in << ready;                                                 \
            in++;                                                                                                      \
            if ((const unsigned char *)in > in_end + 8)                                                                \
                return 0;                                                                                              \
        } else                                                                                                         \
            bits |= (unsigned)*in++ << ready;                                                                          \
        ready += 16;                                                                                                   \
    }
#define TILE_INFLATE_DROP(n)                                                                                           \
    {                                                                                                                  \
        bits >>= (n);                                                                                                  \
        ready -= (n);                                                                                                  \
    }

/* The assembly below knows these places. */
struct tile_inflate_state {
    const unsigned short *in;
    const unsigned char *in_end;
    unsigned bits;
    int ready;
    unsigned char *out, *out_start, *out_end;
    const unsigned char *ahead;
};

static inline void tile_inflate_copy(unsigned char *out, unsigned distance, unsigned length) {
    const unsigned char *from = out - distance;
    if (!(distance & 3) && length >= 8) {
        while ((unsigned long)out & 3) {
            *out++ = *from++;
            length--;
        }
        while (length >= 8) {
            unsigned a = ((const unsigned *)from)[0];
            ((unsigned *)out)[0] = a;
            a = ((const unsigned *)from)[1];
            ((unsigned *)out)[1] = a;
            from += 8;
            out += 8;
            length -= 8;
        }
        if (length & 4) {
            *(unsigned *)out = *(const unsigned *)from;
            from += 4;
            out += 4;
        }
        length &= 3;
        while (length--)
            *out++ = *from++;
        return;
    }
    if (length & 1)
        *out++ = *from++;
    for (length >>= 1; length; length--) {
        unsigned char a = from[0];
        out[0] = a;
        a = from[1];
        out[1] = a;
        from += 2;
        out += 2;
    }
}

/* Decodes until the end of the block (1), a mistake (0) or, unless careful, close to either end of the buffers (2). */
static inline int tile_inflate_codes(struct tile_inflate *t, struct tile_inflate_state *s, int careful) {
    const unsigned *length_table = t->length, *distance_table = t->distance;
    const unsigned short *in = s->in;
    const unsigned char *in_end = s->in_end;
    unsigned bits = s->bits;
    int ready = s->ready;
    unsigned char *out = s->out, *out_end = careful ? s->out_end : s->out_end - 264;
    int ret = 2;

    if (!careful && (s->out_end - out < 264 || in_end - (const unsigned char *)in < 32))
        return 2;
    if (!careful)
        in_end -= 32;
    while (careful || (out < out_end && (const unsigned char *)in < in_end)) {
        unsigned entry, length, distance, n;
        TILE_INFLATE_FILL();
        entry = length_table[bits & ((1 << TILE_INFLATE_LENGTH_BITS) - 1)];
        if (TILE_INFLATE_IS(entry, TILE_INFLATE_TABLE)) {
            TILE_INFLATE_DROP(TILE_INFLATE_LENGTH_BITS);
            entry = length_table[TILE_INFLATE_VALUE(entry) + (bits & ((1 << (entry >> 8 & 15)) - 1))];
        }
        n = entry & 255;
        TILE_INFLATE_DROP(n);
        if (!(entry & TILE_INFLATE_OTHER)) {
            if (careful && out >= out_end)
                return 0;
            *out++ = entry >> 16;
            continue;
        }
        if (entry & TILE_INFLATE_SPECIAL) {
            if (!TILE_INFLATE_IS(entry, TILE_INFLATE_END))
                return 0;
            ret = 1;
            break;
        }
        length = TILE_INFLATE_VALUE(entry);
        n = entry >> 8 & 15;
        TILE_INFLATE_FILL();
        length += bits & ((1 << n) - 1);
        TILE_INFLATE_DROP(n);
        TILE_INFLATE_FILL();
        entry = distance_table[bits & ((1 << TILE_INFLATE_DISTANCE_BITS) - 1)];
        if (TILE_INFLATE_IS(entry, TILE_INFLATE_TABLE)) {
            TILE_INFLATE_DROP(TILE_INFLATE_DISTANCE_BITS);
            entry = distance_table[TILE_INFLATE_VALUE(entry) + (bits & ((1 << (entry >> 8 & 15)) - 1))];
        }
        if (entry & TILE_INFLATE_SPECIAL)
            return 0;
        n = entry & 255;
        TILE_INFLATE_DROP(n);
        TILE_INFLATE_FILL();
        n = entry >> 8 & 15;
        distance = TILE_INFLATE_VALUE(entry) + (bits & ((1 << n) - 1));
        TILE_INFLATE_DROP(n);
        if (distance > (unsigned)(out - s->out_start) || (careful && length > (unsigned)(out_end - out)))
            return 0;
        tile_inflate_copy(out, distance, length);
        out += length;
    }
    s->in = in;
    s->bits = bits;
    s->ready = ready;
    s->out = out;
    return ret;
}

#if defined(__arm__) && !defined(__thumb__) && defined(__GNUC__)
#define TILE_INFLATE_STRING(x) #x
#define TILE_INFLATE_EXPAND(x) TILE_INFLATE_STRING(x)
#define TILE_INFLATE_ASM_FILL                                                                                          \
    "   tst     r3, #0x80\n"                                                                                           \
    "   ldrneh  r9, [r1], #2\n"                                                                                        \
    "   addne   r3, r3, #16\n"                                                                                         \
    "   orrne   r2, r2, r9, lsl r3\n"
/* Takes the extra bits of entry r8 and leaves base and extra bits together in `to`. */
#define TILE_INFLATE_ASM_VALUE(to)                                                                                     \
    "   mov     r9, r8, lsr #8\n"                                                                                      \
    "   mov     r8, r8, lsl #1\n"                                                                                      \
    "   mov     r10, r2, lsr r9\n"                                                                                     \
    "   sub     " to ", r2, r10, lsl r9\n"                                                                             \
    "   sub     r3, r3, r9\n"                                                                                          \
    "   mov     r2, r10\n"                                                                                             \
    "   add     " to ", " to ", r8, lsr #17\n"
#define TILE_INFLATE_ASM_SYMBOL                                                                                        \
    TILE_INFLATE_ASM_FILL                                                                                              \
    "   and     r8, r12, r2, lsl #2\n"                                                                                 \
    "   ldr     r8, [r4, r8]\n"                                                                                        \
    "   cmp     r8, #0\n"                                                                                              \
    "   mov     r2, r2, lsr r8\n"                                                                                      \
    "   sub     r3, r3, r8\n"                                                                                          \
    "   blt     3f\n"                                                                                                  \
    "2: mov     r9, r8, lsr #16\n"                                                                                     \
    "   strb    r9, [r0], #1\n"

/* The same as tile_inflate_codes() when not careful, in ARMv4 code.
 * r0 out, r1 in, r2 bits, r3 bits ready less 16 in the low byte, r4 lengths, r5 distances, r6 where to look up next,
 * r7 state, r8 entry, r11 length, r12 mask, lr distance. The next lines of the output are read before they are written,
 * as these caches only take in what is read and each byte would go out to memory by itself. */
static int __attribute__((naked, noinline)) tile_inflate_codes_arm(struct tile_inflate *t,
                                                                   struct tile_inflate_state *s) {
    __asm__ volatile(
        "   stmfd   sp!, {r4-r11, lr}\n"
        "   mov     r4, r0\n"
        "   add     r5, r0, #(" TILE_INFLATE_EXPAND(TILE_INFLATE_DISTANCE_OFFSET) " & 0xff00)\n"
        "   add     r5, r5, #(" TILE_INFLATE_EXPAND(TILE_INFLATE_DISTANCE_OFFSET) " & 0xff)\n"
        "   mov     r7, r1\n"
        "   mov     r12, #0xff0\n"
        "   orr     r12, r12, #0xc\n"
        "   ldr     r1, [r7]\n"
        "   ldr     r2, [r7, #8]\n"
        "   ldr     r3, [r7, #12]\n"
        "   ldr     r0, [r7, #16]\n"
        "   sub     r3, r3, #16\n"
        "   bic     r11, r0, #31\n"
        "   str     r11, [r7, #28]\n"
        /* Every 32 bytes or so: is there room, and get the next lines in. */
        "1: ldr     r9, [r7, #24]\n"
        "   ldr     r10, [r7, #4]\n"
        "   sub     r9, r9, r0\n"
        "   sub     r10, r10, r1\n"
        "   cmp     r9, #400\n"
        "   cmpge   r10, #160\n"
        "   mov     r9, #2\n"
        "   blt     8f\n"
        "   ldr     r11, [r7, #28]\n"
        "   add     r9, r0, #64\n"
        "4: ldrb    r10, [r11], #32\n"
        "   cmp     r11, r9\n"
        "   blo     4b\n"
        "   str     r11, [r7, #28]\n"
        "   sub     r6, r11, #32\n"
        "5:\n" TILE_INFLATE_ASM_SYMBOL TILE_INFLATE_ASM_SYMBOL
        "   cmp     r0, r6\n"
        "   blo     5b\n"
        "   b       1b\n"
        "3: tst     r8, #0x4000\n"
        "   bne     6f\n"
        "7:\n" TILE_INFLATE_ASM_FILL TILE_INFLATE_ASM_VALUE("r11") TILE_INFLATE_ASM_FILL
        "   and     r8, r2, #0xff\n"
        "   ldr     r8, [r5, r8, lsl #2]\n"
        "   tst     r8, #0x4000\n"
        "   mov     r2, r2, lsr r8\n"
        "   sub     r3, r3, r8\n"
        "   bne     9f\n"
        "10:\n" TILE_INFLATE_ASM_FILL TILE_INFLATE_ASM_VALUE("lr")
        "   ldr     r9, [r7, #20]\n"
        "   sub     r10, r0, lr\n"
        "   cmp     r10, r9\n"
        "   movlo   r9, #0\n"
        "   blo     8f\n"
        "   tst     lr, #3\n"
        "   bne     14f\n"
        "   cmp     r11, #8\n"
        "   blo     14f\n"
        /* A distance of whole words. */
        "12: tst    r0, #3\n"
        "   ldrneb  r9, [r10], #1\n"
        "   subne   r11, r11, #1\n"
        "   strneb  r9, [r0], #1\n"
        "   bne     12b\n"
        "   subs    r11, r11, #4\n"
        "13: ldrhs  r9, [r10], #4\n"
        "   strhs   r9, [r0], #4\n"
        "   subhss  r11, r11, #4\n"
        "   bhs     13b\n"
        "   adds    r11, r11, #4\n"
        "   beq     16f\n"
        /* Byte by byte, two at a time. */
        "14: tst    r11, #1\n"
        "   ldrneb  r9, [r10], #1\n"
        "   strneb  r9, [r0], #1\n"
        "   subs    r11, r11, #2\n"
        "   blo     16f\n"
        "15: ldrb   r9, [r10], #1\n"
        "   subs    r11, r11, #2\n"
        "   strb    r9, [r0], #1\n"
        "   ldrb    r9, [r10], #1\n"
        "   strb    r9, [r0], #1\n"
        "   bhs     15b\n"
        "16: cmp    r0, r6\n"
        "   blo     5b\n"
        "   b       1b\n"
        /* A longer length code. */
        "6: tst     r8, #0x1000\n"
        "   beq     11f\n"
        "   mov     r9, r8, lsr #8\n"
        "   and     r9, r9, #15\n"
        "   mov     r10, r2, lsr r9\n"
        "   sub     r10, r2, r10, lsl r9\n"
        "   mov     r8, r8, lsl #1\n"
        "   add     r10, r10, r8, lsr #17\n"
        "   ldr     r8, [r4, r10, lsl #2]\n"
        "   mov     r2, r2, lsr r8\n"
        "   sub     r3, r3, r8\n"
        "   cmp     r8, #0\n"
        "   movge   r9, r8, lsr #16\n"
        "   strgeb  r9, [r0], #1\n"
        "   bge     16b\n"
        "   tst     r8, #0x4000\n"
        "   beq     7b\n"
        /* The end of the block, or a mistake. */
        "11: ands   r9, r8, #0x2000\n"
        "   movne   r9, #1\n"
        "8: and     r3, r3, #0xff\n"
        "   add     r3, r3, #16\n"
        "   and     r3, r3, #0xff\n"
        "   str     r1, [r7]\n"
        "   str     r2, [r7, #8]\n"
        "   str     r3, [r7, #12]\n"
        "   str     r0, [r7, #16]\n"
        "   mov     r0, r9\n"
        "   ldmfd   sp!, {r4-r11, pc}\n"
        /* A longer distance code. */
        "9: tst     r8, #0x1000\n"
        "   moveq   r9, #0\n"
        "   beq     8b\n"
        "   mov     r9, r8, lsr #8\n"
        "   and     r9, r9, #15\n"
        "   mov     r10, r2, lsr r9\n"
        "   sub     r10, r2, r10, lsl r9\n"
        "   mov     r8, r8, lsl #1\n"
        "   add     r10, r10, r8, lsr #17\n"
        "   ldr     r8, [r5, r10, lsl #2]\n"
        "   tst     r8, #0x4000\n"
        "   movne   r9, #0\n"
        "   bne     8b\n"
        "   mov     r2, r2, lsr r8\n"
        "   sub     r3, r3, r8\n"
        "   b       10b\n");
}
#endif

/**
 * @brief Unpacks a tile
 *
 * @param t Room for the tables, with nothing in it that has to be kept
 * @param out Where the tile goes, on a 4 byte boundary
 * @param size Its size, which has to be exactly right
 * @param in The packed tile
 * @param packed The size of that
 * @return 1, or 0 if the tile has to go through zlib
 */
static int tile_inflate(struct tile_inflate *t, unsigned char *out, int size, const unsigned char *in, int packed) {
    static const unsigned char order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
    struct tile_inflate_state s;
    int last, type, careful = 1;

    if (packed < 2 || size < 1)
        return 0;
    s.in_end = in + packed;
    s.bits = 0;
    s.ready = 0;
    s.out = s.out_start = out;
    s.out_end = out + size;
    if ((unsigned long)in & 1) {
        s.bits = *in++;
        s.ready = 8;
    }
    s.in = (const unsigned short *)in;
    do {
        const unsigned short *in = s.in;
        const unsigned char *in_end = s.in_end;
        unsigned bits = s.bits;
        int ready = s.ready, i, result;
        TILE_INFLATE_FILL();
        last = bits & 1;
        type = bits >> 1 & 3;
        TILE_INFLATE_DROP(3);
        if (type == 0) {
            const unsigned char *from;
            unsigned count;
            TILE_INFLATE_DROP(ready & 7);
            from = (const unsigned char *)in - (ready >> 3);
            if (from + 4 > in_end)
                return 0;
            count = from[0] | from[1] << 8;
            if ((count ^ 0xffff) != (unsigned)(from[2] | from[3] << 8))
                return 0;
            from += 4;
            if (count > (unsigned)(in_end - from) || count > (unsigned)(s.out_end - s.out))
                return 0;
            memcpy(s.out, from, count);
            s.out += count;
            from += count;
            bits = 0;
            ready = 0;
            if (((unsigned long)from & 1) && from < in_end) {
                bits = *from++;
                ready = 8;
            }
            s.in = (const unsigned short *)from;
            s.bits = bits;
            s.ready = ready;
            continue;
        }
        if (type == 3)
            return 0;
        if (type == 1) {
            memset(t->lens, 8, 144);
            memset(t->lens + 144, 9, 112);
            memset(t->lens + 256, 7, 24);
            memset(t->lens + 280, 8, 8);
            if (!tile_inflate_table(t->length, sizeof(t->length) / sizeof(*t->length), TILE_INFLATE_LENGTH_BITS,
                                    t->lens, 288, 1))
                return 0;
            memset(t->lens, 5, 32);
            if (!tile_inflate_table(t->distance, sizeof(t->distance) / sizeof(*t->distance),
                                    TILE_INFLATE_DISTANCE_BITS, t->lens, 32, 2))
                return 0;
        } else {
            int lengths, distances, codes;
            unsigned table[1 << 7];
            TILE_INFLATE_FILL();
            lengths = (bits & 31) + 257;
            distances = (bits >> 5 & 31) + 1;
            codes = (bits >> 10 & 15) + 4;
            TILE_INFLATE_DROP(14);
            if (lengths > 286 || distances > 30)
                return 0;
            memset(t->lens, 0, 19);
            for (i = 0; i < codes; i++) {
                TILE_INFLATE_FILL();
                t->lens[order[i]] = bits & 7;
                TILE_INFLATE_DROP(3);
            }
            if (!tile_inflate_table(table, sizeof(table) / sizeof(*table), 7, t->lens, 19, 0))
                return 0;
            for (i = 0; i < lengths + distances;) {
                unsigned entry;
                int symbol, repeat, fill = 0;
                TILE_INFLATE_FILL();
                entry = table[bits & 127];
                TILE_INFLATE_DROP((int)(entry & 255));
                symbol = entry >> 16;
                if (symbol < 16) {
                    t->lens[i++] = symbol;
                    continue;
                }
                TILE_INFLATE_FILL();
                if (symbol == 16) {
                    if (!i)
                        return 0;
                    fill = t->lens[i - 1];
                    repeat = 3 + (bits & 3);
                    TILE_INFLATE_DROP(2);
                } else if (symbol == 17) {
                    repeat = 3 + (bits & 7);
                    TILE_INFLATE_DROP(3);
                } else {
                    repeat = 11 + (bits & 127);
                    TILE_INFLATE_DROP(7);
                }
                memset(t->lens + i, fill, repeat);
                i += repeat;
            }
            if (i != lengths + distances || !t->lens[256])
                return 0;
            /* A lone distance code leaves its table incomplete, so that goes to zlib too. */
            if (!tile_inflate_table(t->distance, sizeof(t->distance) / sizeof(*t->distance),
                                    TILE_INFLATE_DISTANCE_BITS, t->lens + lengths, distances, 2)
                || !tile_inflate_table(t->length, sizeof(t->length) / sizeof(*t->length), TILE_INFLATE_LENGTH_BITS,
                                       t->lens, lengths, 1))
                return 0;
        }
        s.in = in;
        s.bits = bits;
        s.ready = ready;
#ifdef TILE_INFLATE_EXPAND
        result = tile_inflate_codes_arm(t, &s);
#else
        result = tile_inflate_codes(t, &s, 0);
#endif
        if (result == 2)
            result = tile_inflate_codes(t, &s, 1);
        if (!result)
            return 0;
    } while (!last);
    /* Bits used past the end of the input mean it was cut short. */
    return s.out == s.out_end && (const unsigned char *)s.in - (s.ready >> 3) <= s.in_end;
}

#endif
