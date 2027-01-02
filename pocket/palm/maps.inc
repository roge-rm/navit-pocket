/* Folder names follow Map Builder's card export. */
static Boolean validFolder(const Char *name) {
    UInt16 n = 0;
    while (name[n]) {
        Char c = name[n++];
        if (n > 48 || !((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                        (c >= '0' && c <= '9') || c == ' ' || c == '_' || c == '-')) return false;
    }
    return n && name[0] != ' ' && name[n-1] != ' ';
}

static FileRef regionFile(UInt16 vol, const Char *name) {
    Char path[80];
    FileRef f;
    if (!*name) {
        if (!VFSFileOpen(vol,"/Navit/maps/map.bin",vfsModeRead,&f) ||
            !VFSFileOpen(vol,"/Navit/map.bin",vfsModeRead,&f)) return f;
    } else if (validFolder(name)) {
        StrPrintF(path,"/Navit/regions/%s/map.bin",name);
        if (!VFSFileOpen(vol,path,vfsModeRead,&f)) return f;
    }
    return 0;
}

static void listMaps(App *a) {
    UInt32 vols = vfsIteratorStart;
    UInt16 vol;
    a->matchCount = 1;
    a->matches[0].name[0] = 0;
    while (vols != vfsIteratorStop && !VFSVolumeEnumerate(&vol,&vols)) {
        FileRef dir;
        UInt32 iter = vfsIteratorStart;
        Char name[256];
        FileInfoType entry;
        if (VFSFileOpen(vol,"/Navit/regions",vfsModeRead,&dir)) continue;
        entry.nameP = name;
        entry.nameBufLen = sizeof(name);
        while (iter != vfsIteratorStop && a->matchCount < RESULTS &&
               !VFSDirEntryEnumerate(dir,&iter,&entry)) {
            UInt16 i, j;
            FileRef f;
            if (!(entry.attributes & vfsFileAttrDirectory) || !validFolder(name)) continue;
            f = regionFile(vol,name);
            if (!f) continue;
            VFSFileClose(f);
            for (i=1; i<a->matchCount && StrCaselessCompare(a->matches[i].name,name)<0; i++) {}
            if (i<a->matchCount && !StrCaselessCompare(a->matches[i].name,name)) continue;
            for (j=a->matchCount; j>i; j--) StrCopy(a->matches[j].name,a->matches[j-1].name);
            StrCopy(a->matches[i].name,name);
            a->matchCount++;
        }
        VFSFileClose(dir);
    }
    a->offsetRow = 0;
    a->opened = maps;
}

static void airport(Place *p) {
    p->x = AIRPORT_X;
    p->y = AIRPORT_Y;
    p->kind = 0;
    StrCopy(p->name,"Calgary Airport");
}

/* Commit only after the new map has produced a usable road cache. */
static void changeMap(App *a, UInt16 stage, UInt32 err) {
    Request *r = a->next;
    if (stage == readHome) {
        if (a->quiet) closeMap(a);
        a->seedCount = a->seedIndex = 0;
        if (a->pending[0]) stage = readTowns;
    }
    if (!err && stage == locateTown) {
        /* The largest town can be just outside a clipped extract. */
        a->seedCount = r->placeCount > 4 ? 4 : r->placeCount;
        MemMove(a->seeds,(Place *)r->places[0],a->seedCount*sizeof(Place));
        if (a->pending[0]) airport(&a->seeds[a->seedCount++]);
        if (a->seedCount) a->pendingCentre = a->seeds[a->seedIndex++];
        else err = 2;
    }
    if (stage == readyMap && ((!err && !r->lines) || err == 19 || err == 20)) {
        if (a->seedIndex < a->seedCount) {
            a->pendingCentre = a->seeds[a->seedIndex++];
            stage = locateTown;
            err = 0;
        } else if (!a->seedCount && !a->pending[0]) {
            stage = readTowns;
            err = 0;
        } else if (!err) err = 2;
    }
    if (!err && stage == readyMap) {
        dropSpare(a);
        a->next = a->view;
        a->view = r;
        r->x = r->originX;
        r->y = r->originY;
        r->shift = a->pendingCentre.kind == 4 ? (r->lines < 100 ? 1 : 3) : 4;
        trim(r,r->lines);
        trimPlaces(r,r->placeCount);
        a->loaded = true;
        a->nextStop=1;
        a->manualStart=a->pendingGPS=a->guidanceOn=a->follow=false;
        a->error = a->distance = a->pathCount = a->gap = 0;
        a->count = 1;
        a->home = a->itinerary[0] = a->pendingCentre;
        StrCopy(a->region,a->pending);
        PrefSetAppPreferences('rmrf',19,1,a->region,StrLen(a->region)+1,true);
        a->opened = idle;
        a->mapLoad = 0;
        a->matchCount = 0;
        closeMap(a);
        return;
    }
    closeMap(a);
    if (!err) {
        if (stage == readTowns) {
            a->mapLoad = locateTown;
            r->task = TOWN_INDEX;
            r->townStart = 1;
            r->query[0] = 0;
            r->x = r->y = 0;
        } else {
            a->mapLoad = readyMap;
            r->originX = a->pendingCentre.x;
            r->originY = a->pendingCentre.y;
            r->radius = a->pendingCentre.kind == 4 ? 2000 : 4608;
        }
        err = openMap(a);
        if (!err) { a->opened = waiting; return; }
        closeMap(a);
    }
    a->mapLoad = 0;
    if (!a->loaded && a->pending[0]) {
        a->pending[0] = 0;
        airport(&a->pendingCentre);
        changeMap(a,readHome,0);
    } else if (!a->loaded) {
        a->error = err;
        a->opened = idle;
    } else {
        a->opened = maps;
        a->routeError = 6;
    }
}
