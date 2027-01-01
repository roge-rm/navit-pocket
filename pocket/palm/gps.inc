#include "receiver.h"

static int hexDigit(char c) {
    if (c >= '0' && c <= '9') return c-'0';
    if (c >= 'A' && c <= 'F') return c-'A'+10;
    if (c >= 'a' && c <= 'f') return c-'a'+10;
    return -1;
}

static long decimalField(const char *p, long scale) {
    long n = 0;
    if (*p < '0' || *p > '9') return -1;
    while (*p >= '0' && *p <= '9') {
        n = 10*n+(*p++-'0');
        if (n > 18099) return -1;
    }
    n *= scale;
    if (*p == '.') {
        p++;
        while (*p >= '0' && *p <= '9') {
            scale /= 10;
            n += scale*(*p++-'0');
        }
    }
    return *p ? -1 : n;
}

static long portion(long value, long part) {
    return (value/100)*part/1500 + (value%100)*part/150000;
}

static int coordinate(const long *north, char *s, char *side, int lat, long *out) {
    /* Spherical Mercator Y at quarter degrees, with cubic interpolation. */
    unsigned i, digits = lat ? 4 : 5;
    long deg, min, value, n = decimalField(s,10000);
    if (n < 0 || !side[0] || side[1]) return 0;
    for (i=0; i<digits; i++) if (s[i]<'0' || s[i]>'9') return 0;
    if (s[i] && s[i]!='.') return 0;
    deg = n/1000000;
    min = n%1000000;
    if (min>=600000) return 0;
    if (lat) {
        if (deg>85 || (deg==85 && min>30677) || (*side!='N' && *side!='S')) return 0;
        i = deg*4+min/150000;
        min %= 150000;
        value = (north[i+2]-2*north[i+1]+north[i])/2;
        if (i) value += portion((north[i+2]-3*north[i+1]+3*north[i]-north[i-1])/6,min-300000);
        value = north[i]+portion(north[i+1]-north[i]+portion(value,min-150000),min);
    } else {
        if (deg>180 || (deg==180 && min) || (*side!='E' && *side!='W')) return 0;
        value = deg*111195-deg*73/1000+portion(27799,min);
    }
    *out = (*side=='S' || *side=='W') ? -value : value;
    return 1;
}

static int readFix(Receiver *g, const long *north, char c) {
    char *s = g->line, *f[14];
    unsigned i, sum = 0, k = 1;
    long speed, heading, quality;
    Point p;
    if (c=='$') { g->used=1; s[0]=c; return 0; }
    if (!g->used) return 0;
    if (c!='\r' && c!='\n') {
        if (g->used < sizeof(g->line)-1 && c>=32 && c<=126) s[g->used++]=c;
        else g->used=0;
        return 0;
    }
    i = g->used;
    g->used = 0;
    if (i<10 || s[i-3]!='*' || s[6]!=',') return 0;
    for (k=1; k<i-3; k++) sum ^= s[k];
    if (hexDigit(s[i-2])!=(int)(sum>>4) || hexDigit(s[i-1])!=(int)(sum&15)) return 0;
    s[i-3]=0;
    f[0]=s;
    for (i=1,k=1; s[i] && k<14; i++) if (s[i]==',') { s[i]=0; f[k++]=s+i+1; }
    if (k<9) return 0;
    if (s[3]=='R' && s[4]=='M' && s[5]=='C') {
        if (*f[2]=='V' || (k>12 && (*f[12]=='E' || *f[12]=='M' || *f[12]=='S' || *f[12]=='N'))) {
            g->valid=0;
            g->speed=g->course=65535;
            return 1;
        }
        if (*f[2]!='A' || f[2][1] || !coordinate(north,f[3],f[4],1,&p.y) ||
            !coordinate(north,f[5],f[6],0,&p.x)) return 0;
        for (i=0;i<6;i++) {
            if (f[1][i]<'0' || f[1][i]>'9') return 0;
            g->rmcTime[i]=f[1][i];
        }
        speed=decimalField(f[7],10);
        heading=decimalField(f[8],1);
        g->speed=speed>=0 && speed<10000 ? (speed*1852+5000)/10000 : 65535;
        g->course=heading>=0 && heading<=360 ? heading%360 : 65535;
    } else if (s[3]=='G' && s[4]=='G' && s[5]=='A') {
        quality=decimalField(f[6],1);
        g->sats=decimalField(f[7],1);
        if (g->sats>99) g->sats=0;
        if (!quality || quality>5) {
            g->valid=0;
            g->speed=g->course=65535;
            return 1;
        }
        for (i=0;i<6;i++) if (!f[1][i] || f[1][i]!=g->rmcTime[i]) {
            g->speed=g->course=65535;
            break;
        }
        if (quality<1 || quality>5 || !coordinate(north,f[2],f[3],1,&p.y) ||
            !coordinate(north,f[4],f[5],0,&p.x)) return 0;
    } else return 0;
    /* RMC and GGA of one report share a time. Without one each counts. */
    for (i=0;i<6 && f[1][i] && f[1][i]==g->fixTime[i];i++) {}
    if (i<6) g->fresh=1;
    for (i=0;i<6;i++) {
        g->fixTime[i]=*f[1];
        if (*f[1]) f[1]++;
    }
    g->pos=p;
    g->valid=g->seen=1;
    return 1;
}

/* Whether a position off the route is the first one in its second. */
static int newMiss(Receiver *g) {
    int fresh = g->fresh;
    g->fresh=0;
    return fresh;
}
