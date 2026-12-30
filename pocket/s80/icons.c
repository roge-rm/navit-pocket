#include "ui.h"
#include "icons.inc"

void icon(void *canvas, int x, int y, int index) {
    int i;
    if (index < 0 || index >= (int)(sizeof(offsets)/sizeof(*offsets))-1) return;
    for (i=offsets[index]; i<offsets[index+1]; ++i) {
        const unsigned char *p = runs[i];
        box(canvas,x-10+p[0],y-10+p[1],p[2],1,p[3] ? 0x63e0cb : 0xeffdfd);
    }
}
