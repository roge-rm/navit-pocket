/* Mercator ground scale in 1/1024 units at 2^19 intervals along Y. */
static unsigned groundScale(int y) {
    static const unsigned short scale[] = {
        1024,1021,1010,994,971,943,911,875,836,796,754,712,670,629,588,549,512,477,443,411,
        381,353,326,302,279,258,238,219,202,187,172,159,146,135,124,115,106,97,90,83
    };
    unsigned pos = y < 0 ? 0U-(unsigned)y : (unsigned)y;
    unsigned i = pos>>19;
    if (i >= 39) return scale[39];
    return scale[i]-(((scale[i]-scale[i+1])*(pos&524287)+262144)>>19);
}

static unsigned roundedRoot(unsigned rem) {
    unsigned root = 0, bit = 1U<<30;
    while (bit > rem) bit >>= 2;
    while (bit) {
        if (rem >= root+bit) {
            rem -= root+bit;
            root = (root>>1)+bit;
        } else root >>= 1;
        bit >>= 2;
    }
    return root + (rem > root);
}
