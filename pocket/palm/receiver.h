#ifndef NP_RECEIVER_H
#define NP_RECEIVER_H
/* NMEA fields and map coordinates. Palm int is 16 bits. */
typedef struct {
    Point pos;
    unsigned short used, speed, course, sats, valid, seen;
    char line[100], rmcTime[6];
} Receiver;

#endif
