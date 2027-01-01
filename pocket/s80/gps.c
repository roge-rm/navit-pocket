#include "gps.h"
#include "../palm/gps.inc"
#include "north.inc"

int gpsByte(UI *ui, Receiver *r, char byte) {
    if (!readFix(r,north,byte)) return 0;
    /* RMC has no satellite count. A void epoch invalidates the previous GGA. */
    if (!r->valid && r->line[3]=='R') r->sats=65535;
    uiFix(ui,r->valid,r->pos.x,r->pos.y,r->speed,r->sats==65535 ? -1 : r->sats);
    /* One miss per second of the receiver's time, however many sentences it took. */
    if (uiMissed(ui) && newMiss(r)) ui->missed++;
    return 1;
}
