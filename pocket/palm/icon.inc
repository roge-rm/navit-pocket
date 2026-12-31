/* Pixels here stay in 68K byte order. */
static Pixel flip(Word p) { return p<<8 | p>>8; }

static void drawArt(Request *r) {
    Pixel *out = (Pixel *)swap(r->icon);
    const Pixel *palette = (const Pixel *)swap(r->under);
    const unsigned char *art = (const unsigned char *)swap(r->art);
    int i, pressed = swap(r->look) & iconPressed, paper = art[0];
    for (i=0; i<ICON_SIZE*ICON_SIZE; i++) out[i] = pressed && art[i]==paper ? flip(0x1370) : palette[art[i]];
}

/* Blend a zoom button over the road bitmap without changing it. */
static void drawZoom(Request *r) {
    Pixel *out = (Pixel *)swap(r->icon);
    const Pixel *map = (const Pixel *)swap(r->under);
    int width = swap(r->width), height = swap(r->height), look = swap(r->look), x, y;
    int column = swap(r->column), row = swap(r->row);
    Pixel white = flip(0xffff), sign = look & iconDisabled ? flip(0x8c91) : white;
    for (y=-ICON_SIZE/2; y<ICON_SIZE/2; y++) for (x=-ICON_SIZE/2; x<ICON_SIZE/2; x++) {
        int col = column+x, line = row+y, d = (2*x+1)*(2*x+1)+(2*y+1)*(2*y+1);
        Pixel pixel = flip(r->night ? 0x1947 : 0xf7bd);
        if (map && col>=0 && line>=0 && col<width && line<height) pixel = map[line*width+col];
        if (d<=24*24) {
            if ((y>=-1 && y<1 && x>=-6 && x<6) || ((look & iconPlus) && x>=-1 && x<1 && y>=-6 && y<6)) pixel = sign;
            else pixel = look & iconPressed ? flip(0x0370) : flip(((flip(pixel)>>2)&0x39e7)+0x0907);
        } else if (d<=26*26) pixel = white;
        *out++ = pixel;
    }
}
