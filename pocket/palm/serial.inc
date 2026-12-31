static void disconnectGPS(App *a) {
#ifdef PALM_BENCH
    if (a->feeding) a->feeding=a->connected=false;
#endif
    if (a->connected) SrmClose(a->port);
    a->connected=a->gps.valid=a->follow=false;
    a->gps.used=0;
    a->pendingGPS=a->guidanceOn=false;
}

static void connectGPS(App *a) {
    SrmOpenConfigType config;
    BtVdOpenParams bt;
    BtLibSdpUuidType uuid;
    MemSet(&config,sizeof(config),0);
    MemSet(&bt,sizeof(bt),0);
    MemSet(&uuid,sizeof(uuid),0);
    uuid.size=btLibUuidSize16;
    uuid.UUID[0]=0x11;
    uuid.UUID[1]=1;
    bt.role=btVdClient;
    bt.authenticate=true;
    bt.u.client.method=btVdUseUuidList;
    bt.u.client.u.uuidList.tab=&uuid;
    bt.u.client.u.uuidList.len=1;
    config.drvrDataP=&bt;
    config.drvrDataSize=sizeof(bt);
#ifdef PALM_BENCH
    if (a->feedSize) {
        a->feeding=true;
        a->feedPos=0;
        a->feedStart=benchNow(a);
        a->linkError=0;
    } else
#endif
    a->linkError=SrmExtOpen(sysFileCVirtRfComm,&config,sizeof(config),&a->port);
    if (a->pins && !a->square) {
        PINSetInputAreaState(pinInputAreaClosed);
        if (a->pins>=pinAPIVersion1_1) StatHide();
    }
    a->sleeping=false;
    if (a->linkError) return;
    MemSet(&a->gps,sizeof(a->gps),0);
    a->gps.speed=a->gps.course=65535;
    a->connected=true;
}

static const Char *gpsStatus(App *a) {
    if (a->linkError) return LANG("GPS unavailable","GPS indisponible");
    if (!a->connected) return LANG("GPS off","GPS inactif");
    if (a->gps.valid) return LANG("GPS fix","Position GPS");
    return a->gps.seen ? LANG("GPS lost","GPS perdu") : LANG("Finding GPS","Recherche GPS");
}
