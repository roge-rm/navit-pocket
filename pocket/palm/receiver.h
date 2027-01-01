#ifndef NP_RECEIVER_H
#define NP_RECEIVER_H
/* NMEA fields and map coordinates. Palm int is 16 bits. */
typedef struct {
    Point pos;
    unsigned short used, speed, course, sats, valid, seen;
    /* Set by the first position with a new time, until it has counted as off the route. */
    unsigned short fresh;
    char line[100], rmcTime[6], fixTime[6];
} Receiver;

#endif
