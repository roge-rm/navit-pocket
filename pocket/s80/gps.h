#ifndef NP_GPS_H
#define NP_GPS_H
#include "ui.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct { long x,y; } Point;
#include "../palm/receiver.h"
int gpsByte(UI *, Receiver *, char);
#ifdef __cplusplus
}
#endif
#endif
