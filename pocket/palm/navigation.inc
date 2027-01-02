/* Lists and trip points are copied out of the tile cache before it is replaced. */
static void paint(App *a);
static void update(App *a);
static Boolean followRoute(App *a);

static void loadBook(Book *book, UInt16 id) {
    UInt16 len = sizeof(Book), i;
    if (PrefGetAppPreferences('rmrf',id,book,&len,true) != 1 ||
        len != sizeof(Book) || book->count > 16) book->count = 0;
    for (i=0; i<book->count; i++) book->entries[i].name[54] = 0;
}

static void restore(App *a) {
    UInt16 len = sizeof(UInt16);
    loadBook(&a->saved,16);
    loadBook(&a->recent,17);
    if (PrefGetAppPreferences('rmrf',18,&a->mode,&len,true) != 1 || a->mode > 2) a->mode = 0;
    a->count = 1;
    airport(&a->home);
    a->itinerary[0] = a->home;
    len = sizeof(a->pending);
    if (PrefGetAppPreferences('rmrf',19,a->pending,&len,true) != 1 ||
        !len || len > sizeof(a->pending) || a->pending[len-1] || !validFolder(a->pending))
        a->pending[0] = 0;
}

static UInt16 locate(Book *b, Place *p) {
    UInt16 i;
    for (i=0; i<b->count; i++)
        if (b->entries[i].x == p->x && b->entries[i].y == p->y &&
            !StrCompare(b->entries[i].name,p->name)) break;
    return i;
}

static void remember(Book *b, UInt16 id, Place *p, Boolean remove) {
    UInt16 i = locate(b,p);
    if (i < b->count) {
        b->count--;
        MemMove(&b->entries[i],&b->entries[i+1],(b->count-i)*sizeof(Place));
    }
    if (!remove) {
        if (b->count < 16) b->count++;
        MemMove(&b->entries[1],b->entries,(b->count-1)*sizeof(Place));
        b->entries[0] = *p;
    }
    PrefSetAppPreferences('rmrf',id,1,b,sizeof(Book),true);
}

static const Char *modeName(App *a) {
    if (a->mode == 1) return LANG("Cycling","V\351lo");
    if (a->mode == 2) return LANG("Walking","Marche");
    return LANG("Driving","Voiture");
}

static const Char *caption(App *a, UInt16 id) MORE;
static const Char *caption(App *a, UInt16 id) {
    switch (id) {
    case chooseMode: return modeName(a);
    case driveMode: return LANG("Driving","Voiture");
    case rideMode: return LANG("Cycling","V\351lo");
    case walkMode: return LANG("Walking","Marche");
    case chooseStop: return a->count>1 ? LANG("Add stop","Ajouter") : LANG("Destination","Destination");
    case zoomOption: return a->pinned ? LANG("Always","Toujours") : LANG("Auto-hide","Masquer");
    case gpsPanel: return "GPS";
    case gpsLink: return a->connected ? LANG("Disconnect","D\351connecter") : LANG("Connect","Connecter");
    case followGPS: return LANG("Follow GPS","Suivre GPS");
    case menu: return "Menu";
    case maps: return LANG("Maps","Cartes");
    case search: return LANG("Search","Recherche");
    case nearby: return LANG("Nearby","\300 proximit\351");
    case favourites: return LANG("Favourites","Favoris");
    case history: return LANG("History","Historique");
    case settings: return LANG("Settings","R\351glages");
    case stops: return LANG("Stops","\311tapes");
    case savePlace: return LANG("Save favourite","Enregistrer");
    case forget: return LANG("Remove","Supprimer");
    case showPlace: return LANG("Show","Afficher");
    case setStart: return LANG("Start here","D\351part ici");
    case setEnd: return a->adding==setEnd ? LANG("Set destination","Destination") : LANG("Go here","Aller ici");
    case addStop: return LANG("Add stop","Ajouter");
    case removeStop: return LANG("Remove stop","Retirer");
    case earlier: return LANG("Earlier","Monter");
    case later: return LANG("Later","Descendre");
    case clearRoute: return LANG("Clear route","Effacer");
    case changeMode: return modeName(a);
    case calculate: return LANG("Calculate","Calculer");
    case showRoute: return LANG("Preview","Aper\347u");
    case guideNow: return LANG("Start guidance","Guidage GPS");
    case useFix: return LANG("GPS position","Position GPS");
    case prevPage: return "<";
    case nextPage: return ">";
    case erase: return "<-";
    case space: return LANG("Space","Espace");
    case towns: return LANG("Towns","Villes");
    case searchHere: return LANG("Search here","Chercher ici");
    case wider: return LANG("Farther","Plus loin");
    case submit: return LANG("Find","Chercher");
    case returnPage: return LANG("Back","Retour");
    default: return title(a,id);
    }
}

static void fitted(Coord x, Coord y, Coord w, const Char *s) {
    Char shortened[64];
    UInt16 n = StrLen(s);
    FontID prior = FntGetFont();
    if (FntCharsWidth(s,n) > w-4) FntSetFont(stdFont);
    if (FntCharsWidth(s,n) > w-4) {
        if (n > 60) n = 60;
        while (n && FntCharsWidth(s,n) > w-4-FntCharsWidth("...",3)) n--;
        MemMove(shortened,s,n);
        StrCopy(shortened+n,"...");
        s = shortened;
    }
    text(x+w/2,y,s);
    FntSetFont(prior);
}

typedef struct {
    Boolean draw;
    Coord x, y;
    UInt16 hit;
} Panel;

static void cell(App *a, Panel *p, UInt16 id, const Char *s, Coord x, Coord y, Coord w, Coord h) {
    if (p->draw) {
        fill(x,y,w-1,h-1,a->pressed == id ? 0x146c80UL : NAVY);
        fitted(x,y+h/2,w-1,s ? s : caption(a,id));
    }
    if (p->x >= x && p->x < x+w && p->y >= y && p->y < y+h) p->hit = id;
}

#include "stops.inc"

static UInt16 rows(App *a) {
    if (a->opened == favourites) return a->saved.count;
    if (a->opened == history) return a->recent.count;
    if (a->opened == stops) return tripRows(a);
    return a->matchCount;
}

static Place *row(App *a, UInt16 i) {
    if (a->opened == favourites) return &a->saved.entries[i];
    if (a->opened == history) return &a->recent.entries[i];
    if (a->opened == stops) return tripRow(a,i);
    return a->matches+i;
}

static Place *resultAt(Request *r, UInt16 i) {
    UInt16 index = r->results[i];
    return (Place *)r->places[index/PER_BLOCK] + index%PER_BLOCK;
}

static Coord listBottom(App *a) {
    return a->h-BAR-(a->opened == maps ? 40 : 0);
}

static void distanceText(App *a, Char *buf, UInt32 metres) {
    if (metres<1000) StrPrintF(buf,"%ld m",metres);
    else if (metres>=9950) StrPrintF(buf,"%ld km",(metres+500)/1000);
    else StrPrintF(buf,LANG("%ld.%ld km","%ld,%ld km"),(metres+50)/1000,(metres+50)/100%10);
}

static UInt16 pageSize(App *a) {
    return (listBottom(a)-BAR)/(a->opened==nearby ? 32 : 21);
}

static void reading(App *a, Coord top, Coord w, Coord h, const Char *label, const Char *value, Boolean pressed) {
    RGBColorType mint={0,169,230,222},old;
    Coord left=a->opened==nearby ? 20 : 6;
    Coord end=w-6-FntCharsWidth(value,StrLen(value));
    UInt16 n=StrLen(label);
    fill(0,top,w,h-1,pressed ? 0x146c80UL : NAVY);
    WinSetTextColorRGB(&mint,&old);
    WinPaintChars(value,StrLen(value),end,top+(h-FntLineHeight())/2);
    WinSetTextColorRGB(&old,NULL);
    FntSetFont(stdFont);
    if (a->opened==nearby) drawIcon(a,16,10,top+h/2,pressed);
    if (FntCharsWidth(label,n)>end-left-4)
        while (n && FntCharsWidth(label,n)>end-left-4-FntCharsWidth("...",3)) n--;
    WinPaintChars(label,n,left,top+(h-FntLineHeight())/2);
    if (label[n]) WinPaintChars("...",3,left+FntCharsWidth(label,n),top+(h-FntLineHeight())/2);
    FntSetFont(boldFont);
}

static void gpsRows(App *a,Panel *p) {
    Receiver *g=&a->gps;
    Char speed[18],course[14],sats[8];
    Coord height=a->h-2*BAR;
    UInt16 i;
    if (p->draw) {
        StrPrintF(speed,"%d km/h",g->speed);
        StrPrintF(course,"%d\260",g->course);
        StrPrintF(sats,"%d",g->sats);
        for (i=0;i<5;i++) {
            const Char *label=i==0 ? LANG("Receiver","R\351cepteur") : i==1 ? LANG("Status","\311tat") :
                i==2 ? "Satellites" : i==3 ? LANG("Speed","Vitesse") : LANG("Course","Cap");
            const Char *value=i==0 ? "Bluetooth" : i==1 ? gpsStatus(a) :
                !g->valid ? "--" : i==2 ? (g->sats ? sats : "--") :
                i==3 ? (g->speed!=65535 ? speed : "--") : (g->course!=65535 ? course : "--");
            reading(a,BAR+i*height/5,a->w,(i+1)*height/5-i*height/5,label,value,false);
        }
    }
    cell(a,p,gpsLink,NULL,0,a->h-BAR,a->connected ? a->w/2 : a->w,BAR);
    if (a->connected) cell(a,p,followGPS,NULL,a->w/2,a->h-BAR,a->w/2,BAR);
}

static void listPanel(App *a, Panel *p) {
    UInt16 n = rows(a), page = pageSize(a), i;
    Coord bottom = listBottom(a);
    Char label[80];
    if (!n && p->draw) text(a->w/2,a->h/2,LANG("No results","Aucun r\351sultat"));
    for (i=0; i<page && i+a->offsetRow<n; i++) {
        UInt16 index = i+a->offsetRow;
        Place *place = row(a,index);
        Coord top = BAR+(bottom-BAR)*i/page;
        if (a->opened == maps) {
            const Char *name = place->name[0] ? place->name : LANG("Main map","Carte principale");
            if (a->loaded && !StrCaselessCompare(place->name,a->region))
                StrPrintF(label,"%s (active)",name);
            else StrCopy(label,name);
        } else if (a->opened == stops)
            StrPrintF(label,"%d. %s",index+1,place->name);
        else if (a->opened == nearby) {
            Coord end=BAR+(bottom-BAR)*(i+1)/page;
            distanceText(a,label,a->view->metres[index]);
            if (p->draw) reading(a,top,a->w,end-top,place->name,label,a->pressed==rowBase+index);
            if (p->y>=top && p->y<end) p->hit=rowBase+index;
            continue;
        } else StrCopy(label,place->name);
        cell(a,p,rowBase+index,label,0,top,a->w,BAR+(bottom-BAR)*(i+1)/page-top);
    }
    if (a->opened == maps && p->draw) {
        FntSetFont(stdFont);
        text(a->w/2,bottom+8,LANG("\251 OpenStreetMap contributors","\251 Contributeurs OpenStreetMap"));
        text(a->w/2,bottom+20,"Open Database License 1.0");
        text(a->w/2,bottom+32,"openstreetmap.org/copyright");
        FntSetFont(boldFont);
    }
    bottom = a->h-BAR;
    if (a->opened == nearby) {
        Coord left=a->offsetRow ? a->w/4 : 0;
        Coord right=a->offsetRow+page<n ? 3*a->w/4 : a->w;
        if (left) cell(a,p,prevPage,NULL,0,bottom,left,BAR);
        cell(a,p,search,NULL,left,bottom,right-left,BAR);
        if (right<a->w) cell(a,p,nextPage,NULL,right,bottom,a->w-right,BAR);
        return;
    }
    if (a->offsetRow) cell(a,p,prevPage,NULL,0,bottom,a->w/5,BAR);
    if (a->opened == results && !a->expanded && a->query[0]) {
        cell(a,p,returnPage,NULL,a->w/5,bottom,a->w/4,BAR);
        cell(a,p,wider,NULL,a->w*9/20,bottom,a->w*7/20,BAR);
    } else cell(a,p,returnPage,NULL,a->w/5,bottom,a->w*3/5,BAR);
    if (a->offsetRow+page<n) cell(a,p,nextPage,NULL,4*a->w/5,bottom,a->w/5,BAR);
}

static const Char keyNames[] = "1234567890QWERTYUIOPASDFGHJKL-ZXCVBNM'.,";

static void keys(App *a, Panel *p) {
    UInt16 i;
    Coord bottom = a->h-BAR;
    Char key[2];
    key[1] = 0;
    for (i=0; i<40; i++) {
        Coord x = i%10*a->w/10, y = BAR+i/10*(bottom-BAR)/4;
        key[0] = keyNames[i];
        cell(a,p,keyBase+i,key,x,y,(i%10+1)*a->w/10-x,BAR+(i/10+1)*(bottom-BAR)/4-y);
    }
    cell(a,p,returnPage,NULL,0,bottom,a->w/5,BAR);
    cell(a,p,space,NULL,a->w/5,bottom,a->w/5,BAR);
    cell(a,p,erase,NULL,a->w*2/5,bottom,a->w*3/20,BAR);
    cell(a,p,towns,NULL,a->w*11/20,bottom,a->w/5,BAR);
    cell(a,p,submit,NULL,a->w*3/4,bottom,a->w/4,BAR);
}

static const Char *routeMessage(App *a) {
    return a->rerouting ? LANG("Rerouting...","Nouvel itin\351raire...") : LANG("Calculating...","Calcul...");
}

static const Char *notice(App *a) {
    switch (a->routeError) {
    case 1: return LANG("Loading map...","Chargement...");
    case 2: return LANG("Zoom in first","Zoomez d'abord");
    case 3: return LANG("Choose a destination","Choisir une destination");
    case 4: return routeMessage(a);
    case 7: return LANG("Stops full","Trajet complet");
    case 6: return LANG("Map unavailable","Carte indisponible");
    case 5: return LANG("Favourites full","Favoris complets");
    case 31: return LANG("Try another road","Changer de route");
    case 32: return LANG("Shorten trip","Raccourcir");
    case 33: return LANG("Pick a road","Viser une route");
    default: return NULL;
    }
}

static UInt16 panel(App *a, Boolean draw, Coord x, Coord y) {
    Panel p;
    static const UInt8 mainIcons[]={0,1,2,3,4,5}, settingsIcons[]={22,23,24,0,25,26};
    static const UInt8 modes[]={17,18,19};
    const UInt8 *icons=NULL;
    UInt16 ids[10], n = 0, i, columns = 2, lines;
    const Char *heading = caption(a,a->opened), *warning;
    Char summary[76];
    Coord side=BAR, height=a->h-BAR;
    Boolean toolbar=a->opened==menu || a->opened==settings || a->opened==trip ||
        a->opened==gpsPanel || a->opened==nearby || a->opened==chooseMode || a->opened==chooseStop;
    p.draw = draw; p.x = x; p.y = y; p.hit = idle;
    switch (a->opened) {
    case menu:
        icons=mainIcons;
        ids[n++] = search; ids[n++] = nearby;
        ids[n++] = favourites; ids[n++] = history;
        ids[n++] = gpsPanel; ids[n++] = settings;
        break;
    case settings:
        icons=settingsIcons;
        height-=BAR;
        cell(a,&p,lightOption,a->night ? LANG("Day map","Carte de jour") : LANG("Night map","Carte de nuit"),
             0,a->h-BAR,a->w,BAR);
        ids[n++] = language; ids[n++] = maps;
        ids[n++] = centre; ids[n++] = zoomOption;
        if (a->pins >= pinAPIVersion1_1) { ids[n++] = rotate; ids[n++] = area; }
        break;
    case gpsPanel:
        gpsRows(a,&p);
        break;
    case chooseMode:
        icons=modes;
        heading=LANG("Travel mode","Transport");
        ids[n++]=driveMode; ids[n++]=rideMode; ids[n++]=walkMode;
        break;
    case chooseStop:
        heading=caption(a,a->adding);
        icons=mainIcons;
        ids[n++]=search; ids[n++]=nearby;
        ids[n++]=favourites; ids[n++]=history;
        if (a->adding==setStart && a->gps.valid) { icons=NULL; ids[n++]=useFix; }
        break;
    case maps:
        if (a->count > 1) heading = LANG("Switch clears route","Changer efface le trajet");
        listPanel(a,&p);
        break;
    case keyboard:
        heading = a->query[0] ? a->query : LANG("Address or name","Adresse ou nom");
        keys(a,&p);
        break;
    case waiting:
        heading = a->mapLoad ? LANG("Loading map...","Chargement...") :
                  a->next->task != ROUTE_AREA ? LANG("Searching...","Recherche...") : routeMessage(a);
        if (draw) {
            StrPrintF(summary,LANG("%ld tiles read","%ld tuiles lues"),a->index);
            text(a->w/2,a->h/2,summary);
        }
        if (!a->mapLoad || a->loaded) cell(a,&p,returnPage,LANG("Cancel","Annuler"),0,a->h-BAR,a->w,BAR);
        break;
    case results:
        heading = a->query[0] ? a->query : caption(a,towns);
        listPanel(a,&p);
        break;
    case nearby:
        heading = LANG("From map centre","Centre carte");
        listPanel(a,&p);
        break;
    case stops: case favourites: case history:
        listPanel(a,&p);
        break;
    case detail:
        heading = a->selected.name;
        if (a->adding) {
            ids[n++]=a->adding; ids[n++]=showPlace;
            if (a->selected.kind==4) ids[n++]=searchHere;
            ids[n++]=returnPage;
            break;
        }
        if (a->selected.kind == 4 && a->source != stops) {
            ids[n++] = searchHere; ids[n++] = showPlace;
            ids[n++] = setEnd;
        } else {
            ids[n++] = setEnd; ids[n++] = showPlace;
        }
        ids[n++] = setStart;
        if (a->source == stops && a->stopIndex && a->stopIndex < tripRows(a)-1) ids[n++] = removeStop;
        else if (a->count > 1 && tripRows(a) < 8 && a->source != stops) ids[n++] = addStop;
        if (a->source == stops && a->stopIndex && a->stopIndex < tripRows(a)-1) {
            if (a->stopIndex > 1) ids[n++] = earlier;
            if (a->stopIndex+2 < tripRows(a)) ids[n++] = later;
        }
        ids[n++] = locate(&a->saved,&a->selected)<a->saved.count ? forget : savePlace;
        ids[n++] = returnPage;
        break;
    case trip:
        {
            Coord h=height/6;
            const Char *from=!a->manualStart && a->gps.valid && !a->pathCount ? "GPS" : a->itinerary[0].name;
            StrPrintF(summary,LANG("From  %s","De  %s"),from);
            cell(a,&p,pickFrom,summary,0,BAR,a->w,h);
            StrPrintF(summary,LANG("To  %s","Vers  %s"),a->count>1 ? a->itinerary[a->count-1].name : caption(a,search));
            cell(a,&p,pickTo,summary,0,BAR+h,a->w,h);
            for (i=0;i<3;i++) {
                Coord x0=i*a->w/3, x1=(i+1)*a->w/3;
                cell(a,&p,driveMode+i,NULL,x0,BAR+2*h,x1-x0,h);
                if (draw && i==a->mode) fill(x0,BAR+3*h-3,x1-x0-1,2,TEAL);
            }
            height-=3*h;
            if (a->pathCount) {
                distanceText(a,summary,a->distance);
                heading=summary;
            }
        }
        ids[n++]=gpsPanel; ids[n++]=stops;
        ids[n++]=a->count>1 ? chooseStop : search; ids[n++]=clearRoute;
        ids[n++]=a->pathCount ? showRoute : calculate;
        ids[n++]=a->guidanceOn ? followGPS : guideNow;
        break;
    }
    warning=notice(a);
    if (warning) heading=warning;
    if (a->opened==menu) {
        static const UInt16 shortcuts[]={back,chooseMode,trip,quit};
        if (draw) {
            fill(0,0,a->w,BAR,NAVY);
            for (i=0;i<4;i++) {
                Boolean down=a->pressed==shortcuts[i];
                if (warning && (i==1 || i==2)) continue;
                if (down) fill(i*a->w/4,0,a->w/4,BAR,0x146c80UL);
                drawIcon(a,12+i,(2*i+1)*a->w/8,BAR/2,down);
            }
            if (warning) fitted(a->w/4,BAR/2,a->w/2,warning);
        }
        if (y>=0 && y<BAR && x>=0 && x<a->w) {
            i=x*4/a->w;
            if (!warning || i==0 || i==3) p.hit=shortcuts[i];
        }
        toolbar=false;
    } else if (draw) {
        fill(0,0,a->w,BAR,TEAL);
        if (a->opened==keyboard && heading==a->query)
            while (*heading && FntCharsWidth(heading,StrLen(heading))>a->w-(toolbar ? 2*side : 0)-4)
                heading++;
        if (!toolbar) fitted(0,BAR/2,a->w,heading);
        else fitted(side,BAR/2,a->w-2*side,heading);
    }
    if (toolbar) {
        UInt16 left=returnPage, right=back;
        if (draw) {
            fill(0,0,side,BAR,a->pressed==left ? 0x146c80UL : TEAL);
            drawIcon(a,27,side/2,BAR/2,a->pressed==left);
            fill(a->w-side,0,side,BAR,a->pressed==right ? 0x146c80UL : TEAL);
            drawIcon(a,28,a->w-side/2-1,BAR/2,a->pressed==right);
        }
        if (y>=0 && y<BAR) p.hit=x<side ? left : x>=a->w-side ? right : idle;
    }
    if (!n) return p.hit;
    if (a->opened!=trip && a->w>a->h && (n==6 || n==3)) columns=3;
    lines = (n+columns-1)/columns;
    for (i=0; i<n; i++) {
        Coord top = (a->opened==trip ? a->h-height : BAR)+height*(i/columns)/lines;
        Coord bottom = (a->opened==trip ? a->h-height : BAR)+height*(i/columns+1)/lines;
        Coord left = (i%columns)*a->w/columns;
        Coord w = (i+1==n ? a->w : (i%columns+1)*a->w/columns)-left;
        Coord cx=left+w/2, cy=(top+bottom)/2;
        if (draw && icons) {
            Boolean pressed=a->pressed==ids[i];
            fill(left,top,w-1,bottom-top-1,pressed ? 0x146c80UL : NAVY);
            if (ids[i]!=zoomOption) {
                drawIcon(a,icons[i],cx,cy-6,pressed);
                FntSetFont(stdFont);
                fitted(left,cy+11,w,caption(a,ids[i]));
                FntSetFont(boldFont);
            } else {
                fitted(left,cy-6,w,"Zoom");
                StrCopy(summary,caption(a,zoomOption));
                FntSetFont(stdFont);
                fitted(left,cy+6,w,summary);
                FntSetFont(boldFont);
            }
        } else cell(a,&p,ids[i],NULL,left,top,w,bottom-top);
    }
    return p.hit;
}

static void append(App *a, Char c) {
    UInt16 n = StrLen(a->query);
    if (n < sizeof(a->query)-1) { a->query[n] = c; a->query[n+1] = 0; }
}

static void selectPoint(App *a) {
    Request *v = a->view;
    a->selected.x = v->x + (Int32)(a->downX-a->w/2)*(2L<<v->shift);
    a->selected.y = v->y - (Int32)(a->downY-(a->h-BAR)/2)*(2L<<v->shift);
    a->selected.kind = 0;
    StrPrintF(a->selected.name,LANG("Map point %ld","Point %ld"),TimGetSeconds()%10000UL);
    if (a->quiet) closeMap(a);
    if (a->loaded && !a->file && !a->error && !v->regional) {
        Int32 x = v->x, y = v->y;
        v->x = a->selected.x;
        v->y = a->selected.y;
        v->op = FIND;
        v->nearby = 0;
        v->query[0] = 0;
        PceNativeCall(a->fn,v);
        if (v->resultCount) {
            Place *p = resultAt(v,0);
            Int32 dx = v->x-p->x, dy = v->y-p->y, limit = 10L<<v->shift;
            if (dx >= -limit && dx <= limit && dy >= -limit && dy <= limit)
                StrCopy(a->selected.name,p->name);
        }
        v->x = x;
        v->y = y;
    }
    a->source = idle;
    a->opened = detail;
    a->routeError = 0;
}

static Boolean searchReady(App *a, Boolean local) {
    if (a->quiet) closeMap(a);
    if (a->error) a->routeError = 6;
    else if (a->file || !a->loaded) a->routeError = 1;
    else if (local && a->view->radius > 5000) a->routeError = 2;
    return !a->routeError;
}

static void collect(App *a, Request *v, Boolean businesses) {
    UInt16 i;
    v->op = FIND;
    v->nearby = businesses;
    if (v->task != SEARCH_AREA) StrCopy(v->query, businesses ? "" : a->query);
    PceNativeCall(a->fn,v);
    a->expanded = v->task == SEARCH_AREA;
    a->matchCount = v->resultCount;
    for (i=0; i<a->matchCount; i++) a->matches[i] = *resultAt(v,i);
    a->opened = businesses ? nearby : results;
    a->offsetRow = 0;
}

static UInt32 openArea(App *a, UInt32 task, Int32 x, Int32 y, UInt32 radius) {
    Request *r = a->next;
    r->task = task;
    r->originX = r->x = x;
    r->originY = r->y = y;
    r->radius = radius;
    r->mode = a->mode;
    StrCopy(r->query,a->query);
    if (task == ROUTE_AREA && radius > 10000) {
        UInt16 i;
        r->regional = 1;
        r->pointCount = a->count;
        for (i=0; i<a->count; i++) {
            r->points[i].x = a->itinerary[i].x;
            r->points[i].y = a->itinerary[i].y;
        }
    }
    return openMap(a);
}

static void startArea(App *a, UInt32 task, Int32 x, Int32 y, UInt32 radius) {
    if (a->quiet) closeMap(a);
    /* A long route may need the room. */
    if (task == ROUTE_AREA && radius > 10000) dropSpare(a);
    if (openArea(a,task,x,y,radius)) {
        closeMap(a);
        a->routeError = 6;
    } else a->opened = waiting;
}

#define NP_FN MORE
#include "../../upstream/navit/pocket_search.h"
#undef NP_FN

static MORE int searchRead(void *context, unsigned long pos, void *buf, unsigned long len) {
    return readAt((App *)context,pos,buf,len);
}

static MORE Boolean indexedSearch(App *a) {
    UInt32 size, iter = vfsIteratorStart;
    UInt16 vol;
    NpSearch *work;
    int i, n = 0;
    while (iter != vfsIteratorStop && !VFSVolumeEnumerate(&vol,&iter)) {
        a->file = regionFile(vol,a->region);
        if (a->file) break;
    }
    if (!a->file) return false;
    a->position = ~0UL;
    work = (NpSearch *)grab(a,sizeof(*work));
    if (work) {
        if (!VFSFileSize(a->file,&size))
            n = np_lookup(work,a,searchRead,size,a->query,a->view->x,a->view->y,RESULTS);
        for (i=0; i<n; i++) {
            Place *p = a->matches+i;
            p->x = work->hits[i].x;
            p->y = work->hits[i].y;
            p->kind = work->hits[i].kind;
            StrNCopy(p->name,work->hits[i].name,sizeof(p->name)-1);
            p->name[sizeof(p->name)-1] = 0;
        }
        MemPtrFree(work);
    }
    VFSFileClose(a->file);
    a->file = 0;
    if (n<=0) return false;
    a->expanded = true;
    a->matchCount = n;
    a->offsetRow = 0;
    a->opened = results;
    return true;
}

enum { widerStep=1, townStep, streetStep, exactTownStep };

static MORE void nextSearch(App *a) {
    Char town[96];
    UInt16 step = a->searchStep;
    a->searchStep = 0;
    if (step==widerStep && a->matchCount && np_match(a->query,a->matches[0].name)) {
        startArea(a,TOWN_INDEX,a->view->x,a->view->y,0);
        a->searchStep = exactTownStep;
    } else if (step==townStep && a->matchCount) {
        a->searchStep = streetStep;
        startArea(a,SEARCH_AREA,a->matches[0].x,a->matches[0].y,10000);
        StrCopy(a->next->query,a->street);
        a->matchCount = 0;
    } else if (!a->matchCount) {
        startArea(a,TOWN_INDEX,a->view->x,a->view->y,0);
        if (step==widerStep && np_split(a->query,a->street,town)) {
            a->searchStep = townStep;
            StrCopy(a->next->query,town);
        }
    }
}

static void findLocal(App *a, Boolean businesses) {
    collect(a,a->view,businesses);
    if (!businesses && !a->matchCount && a->query[0] && !loading(a)) {
        startArea(a,SEARCH_AREA,a->view->x,a->view->y,10000);
        a->searchStep = widerStep;
    } else if (!businesses && a->matchCount && a->query[0] && !loading(a) &&
               np_match(a->query,a->matches[0].name)) {
        startArea(a,TOWN_INDEX,a->view->x,a->view->y,0);
        a->searchStep = exactTownStep;
    }
}

static void fitRoute(App *a) {
    Request *r = a->view;
    UInt32 i;
    Int32 left = a->path[0].x, right = left, top = a->path[0].y, bottom = top;
    for (i=1; i<a->pathCount; i++) {
        Point *p = a->path+i;
        if (p->x<left) left=p->x;
        if (p->x>right) right=p->x;
        if (p->y<bottom) bottom=p->y;
        if (p->y>top) top=p->y;
    }
    r->x = (left+right)/2;
    r->y = (top+bottom)/2;
    r->shift = 1;
    while (r->shift < 13 && (right-left > ((Int32)(a->w-20)<<(r->shift+1)) ||
            top-bottom > ((Int32)(a->h-BAR-40)<<(r->shift+1)))) r->shift++;
}

static void calculatePath(App *a, Request *r) {
    UInt16 i;
    a->routeError = 4;
    paint(a);
    a->pathCount = a->distance = 0;
    r->op = ROUTE;
    r->weights = (UInt32)(a->path+4096);
    r->pointCount = a->count;
    r->mode = a->mode;
    r->path = (UInt32)a->path;
    for (i=0; i<a->count; i++) {
        r->points[i].x = a->itinerary[i].x;
        r->points[i].y = a->itinerary[i].y;
    }
    /* No tile can be in flight during the synchronous graph search. */
    r->work[24]=r->input;
    r->work[25]=r->tile;
    r->work[26]=r->arena;
    makeRoom(a);
    MARK('g',r->lines);
    a->routeError = PceNativeCall(a->fn,r);
    MARK('h',a->routeError);
    r->work[24]=r->work[25]=r->work[26]=0;
    SAMPLE();
    for (i=0; i<WORK_BLOCKS; i++) if (r->work[i]) {
        MemPtrFree((void *)r->work[i]);
        r->work[i] = 0;
    }
    if (a->routeError) return;
    a->pathCount = r->pathCount;
    a->distance = r->distance;
    a->regional = r->regional;
    a->readyX = a->itinerary[0].x;
    a->readyY = a->itinerary[0].y;
    a->gap = r->gap;
    a->travelCost=r->travelCost;
#ifdef PALM_BENCH
    a->routeTick=TimGetTicks();
    MemMove(a->legEnd,r->legEnd,sizeof(a->legEnd));
#endif
    if (a->guidanceOn) {
        a->remaining=r->distance;
        a->progress=a->missed=a->cue=a->ahead=0;
        a->nextStop=1;
        MemMove(a->legEnd,r->legEnd,sizeof(a->legEnd));
        a->view->shift=3;
        a->view->x=a->itinerary[0].x;
        a->view->y=a->itinerary[0].y;
    } else fitRoute(a);
    if (!r->regional && a->view->shift > 5) a->view->shift = 5;
    remember(&a->recent,17,&a->itinerary[a->count-1],false);
    a->opened = idle;
    /* Show the first instruction with the route. */
    if (a->guidanceOn && a->gps.valid) followRoute(a);
}

static void preview(App *a, Boolean automatic) {
    Request *v = a->view;
    Int32 left, right, top, bottom, x, y, span;
    UInt16 i;
    a->rerouting = automatic;
    if (a->count < 2) { a->routeError = 3; return; }
    if (a->quiet) closeMap(a);
    if (a->error || a->file || !a->loaded) { a->routeError = a->error ? 6 : 1; return; }
    left = right = a->itinerary[0].x;
    top = bottom = a->itinerary[0].y;
    for (i=1; i<a->count; i++) {
        Place *p = a->itinerary+i;
        if (p->x < left) left = p->x;
        if (p->x > right) right = p->x;
        if (p->y < bottom) bottom = p->y;
        if (p->y > top) top = p->y;
    }
    if (cachedTrip(v,left,right,bottom,top)) {
        calculatePath(a,v);
        if (a->routeError != 31) return;
        a->routeError = 0;
    }
    span = right-left > top-bottom ? right-left : top-bottom;
    if (span > 950000 || (span > 11000 && a->mode)) { a->routeError = 32; return; }
    x = (right+left)/2;
    y = (top+bottom)/2;
    startArea(a,ROUTE_AREA,x,y,span > 11000 ? span/2+24000 : span > 8000 ? span/2+900 : 5600);
}

static void finishArea(App *a, UInt32 err) {
    Request *r = a->next;
    a->opened = r->task == ROUTE_AREA ? trip : r->task == TOWN_INDEX ? keyboard : results;
    if (err) a->routeError = err == 19 || err == 20 ? 32 : 6;
    else if (r->task == TOWN_INDEX) {
        Place *townsFound = (Place *)r->places[0];
        /* Avoid treating a direction such as NE as a town name. */
        Boolean exact = r->placeCount && !np_match(r->query,townsFound->name)
                        && !np_match(townsFound->name,r->query);
        if (a->searchStep==townStep && !exact) a->matchCount = 0;
        else if (a->searchStep!=exactTownStep || exact) {
            a->matchCount = r->placeCount;
            MemMove(a->matches,townsFound,a->matchCount*sizeof(Place));
        }
        a->offsetRow = 0;
        a->expanded = true;
        a->opened = results;
    } else if (r->task == SEARCH_AREA) collect(a,r,false);
    else {
        calculatePath(a,r);
        if (!a->routeError && r->regional && a->view->shift > 5) {
            Request *old = a->view;
            r->x = old->x;
            r->y = old->y;
            r->shift = old->shift;
            a->overview = r->shift;
            r->task = 0;
            a->view = r;
            a->next = old;
            freeTurns(r);
            trim(r,r->lines);
        }
    }
    if (a->routeError && r->task==ROUTE_AREA) a->guidanceOn=false;
    closeMap(a);
    if (!err && a->searchStep) nextSearch(a);
    else a->searchStep = 0;
}

#include "follow.inc"

static void navigate(App *a, UInt16 id) {
    Request *v = a->view;
    UInt16 i;
    a->routeError = 0;
    a->searchStep = 0;
    if (id >= rowBase) {
        i = id-rowBase;
        if (i >= rows(a)) return;
        if (a->opened == maps) {
            if (a->loaded && !StrCaselessCompare(a->region,row(a,i)->name)) {
                a->opened = idle;
                return;
            }
            StrCopy(a->pending,row(a,i)->name);
            airport(&a->pendingCentre);
            changeMap(a,readHome,0);
            return;
        }
        a->selected = *row(a,i);
        a->stopIndex = i;
        a->source = a->opened;
        a->opened = detail;
        return;
    }
    if (id >= keyBase) {
        append(a,keyNames[id-keyBase]);
        return;
    }
    switch (id) {
    case maps:
        if (a->quiet) closeMap(a);
        if (a->file) a->routeError = 1;
        else listMaps(a);
        break;
    case pickFrom: case pickTo: case chooseStop:
        if (id==chooseStop && tripRows(a)==8) { a->routeError=7; break; }
        a->adding=id==pickFrom ? setStart : id==pickTo ? setEnd : addStop;
        a->opened=chooseStop;
        break;
    case chooseMode: a->modeParent=a->opened; a->opened=chooseMode; break;
    case search: if (a->opened==trip) a->adding=setEnd; a->opened = keyboard; a->query[0] = 0; break;
    case erase: i = StrLen(a->query); if (i) a->query[i-1]=0; break;
    case space: append(a,' '); break;
    case towns:
        if (loading(a)) a->routeError = 1;
        else startArea(a,TOWN_INDEX,v->x,v->y,0);
        break;
    case wider:
        if (searchReady(a,true)) startArea(a,SEARCH_AREA,v->x,v->y,10000);
        break;
    case nearby: case submit:
        if (!searchReady(a,id==nearby)) break;
        if (id==submit && *a->query && indexedSearch(a)) break;
        findLocal(a,id == nearby);
        break;
    case favourites: case history: case stops:
        a->offsetRow = 0;
        a->opened = id;
        break;
    case returnPage:
        if (a->opened == maps) a->opened = settings;
        else if (a->opened==gpsPanel) a->opened=a->gpsParent;
        else if (a->opened==chooseMode) a->opened=a->modeParent;
        else if (a->opened==chooseStop) { a->adding=false; a->opened=trip; }
        else if (a->adding && (a->opened==keyboard || a->opened==nearby || a->opened==history || a->opened==favourites)) a->opened=chooseStop;
        else if (a->opened == waiting && a->mapLoad) {
            closeMap(a);
            a->mapLoad = 0;
            a->opened = maps;
        } else if (a->opened == waiting) {
            a->opened = a->next->task == ROUTE_AREA ? trip : a->next->task == TOWN_INDEX ? keyboard : results;
            if (a->next->task==ROUTE_AREA) a->guidanceOn=false;
            closeMap(a);
        } else if (a->opened == detail) a->opened = a->source;
        else if (a->opened == results) a->opened = keyboard;
        else if (a->opened == stops) a->opened = trip;
        else a->opened = menu;
        break;
    case prevPage: a->offsetRow = a->offsetRow > pageSize(a) ? a->offsetRow-pageSize(a) : 0; break;
    case nextPage: a->offsetRow += pageSize(a); break;
    case savePlace:
        if (a->saved.count == 16) { a->routeError = 5; break; }
        remember(&a->saved,16,&a->selected,false);
        a->opened = favourites; a->offsetRow = 0; break;
    case forget:
        remember(&a->saved,16,&a->selected,true);
        a->opened = favourites; a->offsetRow = 0; break;
    case searchHere:
        a->query[0] = 0;
        a->opened = keyboard;
        v->x = a->selected.x; v->y = a->selected.y; v->shift = 3;
        update(a);
        if (loading(a)) a->routeError = 1;
        else if (a->error) a->routeError = 6;
        break;
    case showPlace:
        a->pendingGPS=a->follow=false;
        v->x = a->selected.x; v->y = a->selected.y; v->shift = 3;
        a->opened = idle; break;
    case showRoute:
        if (a->pathCount) {
            a->follow=false;
            fitRoute(a);
            if (!a->regional && v->shift>5) v->shift=5;
            a->opened=idle;
        }
        return;
    case guideNow:
        if (a->count<2) { a->routeError=3; return; }
        if (!a->connected) { a->gpsParent=trip; a->opened=gpsPanel; return; }
        a->manualStart=false;
        a->follow=true;
        a->opened=idle;
        if (a->gps.valid && !loading(a)) routeFromGPS(a,false);
        else a->pendingGPS=true;
        return;
    case useFix:
        if (!a->gps.valid) { a->opened=gpsPanel; a->gpsParent=trip; return; }
        a->selected.x=a->gps.pos.x; a->selected.y=a->gps.pos.y;
        a->selected.kind=0;
        StrCopy(a->selected.name,"GPS");
        id=setStart;
        a->manualStart=false;
        a->itinerary[0]=a->selected;
        break;
    case setStart: a->manualStart=true; a->follow=false; a->itinerary[0] = a->selected; break;
    case setEnd:
        if (a->count == 1) a->count++;
        a->itinerary[a->count-1] = a->selected;
        break;
    case addStop:
        if (a->count < 2 || tripRows(a) >= 8) return;
        remainingTrip(a);
        a->itinerary[a->count] = a->itinerary[a->count-1];
        a->itinerary[a->count-1] = a->selected;
        a->count++;
        break;
    case removeStop:
        if (!a->stopIndex || a->stopIndex+1 >= tripRows(a)) return;
        remainingTrip(a);
        a->count--;
        MemMove(a->itinerary+a->stopIndex,a->itinerary+a->stopIndex+1,(a->count-a->stopIndex)*sizeof(Place));
        break;
    case earlier: case later:
        i = id == earlier ? a->stopIndex-1 : a->stopIndex+1;
        if (!i || i+1 >= tripRows(a)) return;
        remainingTrip(a);
        a->itinerary[a->stopIndex] = a->itinerary[i];
        a->itinerary[i] = a->selected;
        break;
    case driveMode: case rideMode: case walkMode:
        if (a->mode==id-driveMode) { a->opened=trip; return; }
        a->mode = id-driveMode;
        id=changeMode;
        PrefSetAppPreferences('rmrf',18,1,&a->mode,sizeof(a->mode),true);
        break;
    case calculate: break;
    case clearRoute:
        a->count = 1;
        if (v->regional || v->shift>5) {
            v->x = a->itinerary[0].x;
            v->y = a->itinerary[0].y;
            v->shift = 3;
        }
        break;
    case gpsLink:
        if (a->connected) disconnectGPS(a);
        else connectGPS(a);
        return;
    case followGPS:
        a->opened=idle;
        a->follow=true;
        a->pendingGPS=a->count>1 && !a->guidanceOn;
        v->shift=3;
        if (a->gps.valid) {
            v->x=a->gps.pos.x; v->y=a->gps.pos.y;
            if (a->pendingGPS && !loading(a)) routeFromGPS(a,false);
        }
        return;
    case gpsPanel: a->gpsParent=a->opened; a->opened=gpsPanel; return;
    case trip: case settings: case menu: a->opened = id; return;
    default: return;
    }
    if (id == calculate || id == setEnd || id == addStop || id == removeStop ||
        id == earlier || id == later || id == changeMode || id == clearRoute || id == setStart) {
        Boolean planning=a->adding==setEnd;
        a->adding=false;
        remainingTrip(a);
        a->pendingGPS=a->guidanceOn=false;
        a->pathCount = a->distance = 0;
        if (!v->regional && v->shift>5) v->shift=5;
        a->opened = trip;
        if (id==setEnd && !planning && a->follow && a->count>1) {
            if (a->gps.valid) routeFromGPS(a,false);
            else { a->pendingGPS=true; a->opened=idle; }
            return;
        }
        if (id == calculate || (id == setEnd && !planning)) {
            a->follow=false;
            if (a->gps.valid && !a->manualStart) {
                a->itinerary[0].x=a->gps.pos.x;
                a->itinerary[0].y=a->gps.pos.y;
                a->itinerary[0].kind=0;
                StrCopy(a->itinerary[0].name,"GPS");
            }
            preview(a,false);
        }
    }
}

/* Reserve the header and numbered stops before placing town labels. */
static void townsOnRoute(App *a) {
    Request *r = a->view;
    Place *list = (Place *)r->places[0];
    Coord rowsUsed[14];
    UInt16 i, n = 0;
    FontID font = FntSetFont(stdFont);
    RGBColorType ink = {0,52,77,92}, paper = {0,247,246,239}, old;
    WinSetTextColorRGB(&ink,&old);
    for (i=0; i<a->count; i++) {
        Int32 y = (a->h-BAR)/2 + ((r->y-a->itinerary[i].y)>>(r->shift+1));
        if (y>=0 && y<a->h-BAR) rowsUsed[n++] = y;
    }
    for (i=0; i<r->placeCount && n<14; i++) {
        Int32 x = a->w/2 + ((list[i].x-r->x)>>(r->shift+1));
        Int32 y = (a->h-BAR)/2 + ((r->y-list[i].y)>>(r->shift+1));
        Coord width, left;
        UInt16 j;
        if (x<2 || x>=a->w-2 || y<39 || y>=a->h-BAR-7) continue;
        for (j=0; j<n; j++) if (y > rowsUsed[j]-15 && y < rowsUsed[j]+15) break;
        if (j<n) continue;
        width = FntCharsWidth(list[i].name,StrLen(list[i].name));
        left = x < a->w/2 ? x-width-5 : x+5;
        if (left<1 || left+width>=a->w) continue;
        rowsUsed[n++] = y;
        fill(x-1,y-1,3,3,0x344d5cUL);
        WinSetBackColorRGB(&paper,NULL);
        text(left+width/2,y,list[i].name);
    }
    WinSetTextColorRGB(&old,NULL);
    FntSetFont(font);
}

static void markers(App *a) {
    UInt16 i;
    Char s[48];
    Request *r = a->view;
    if (r->regional && r->shift > 5) townsOnRoute(a);
    for (i=a->guidanceOn ? 1 : 0; i<a->count; i++) {
        Int32 x = a->w/2 + ((a->itinerary[i].x-r->x)>>(r->shift+1));
        Int32 y = (a->h-BAR)/2 + ((r->y-a->itinerary[i].y)>>(r->shift+1));
        if (x<5 || x>a->w-5 || y<6 || y>a->h-BAR-6) continue;
        if (r->shift > 5 && (!i || i+1 == a->count)) {
            const Char *name = a->itinerary[i].name;
            Coord width = FntCharsWidth(name,StrLen(name))+8, left;
            Coord labelY = y < (a->h-BAR)/2 ? y-14 : y+14;
            if (width > a->w-4) width = a->w-4;
            left = x-width/2;
            if (left<2) left=2;
            if (left+width>a->w-2) left=a->w-2-width;
            if (labelY>= (a->gap>=30 ? 39 : 24) && labelY<a->h-BAR-7) {
                fill(left,labelY-6,width,13,NAVY);
                fitted(left,labelY,width,name);
            }
        }
        fill(x-5,y-5,11,11,i == 0 ? TEAL : 0xb53330UL);
        StrPrintF(s,"%d",i+1);
        text(x,y,s);
    }
    if (!a->distance || loading(a) || a->error || a->guidanceOn) return;
    fill(0,0,a->w,17,TEAL);
    StrPrintF(s,"%s   ",modeName(a));
    distanceText(a,s+StrLen(s),a->distance);
    text(a->w/2,8,s);
    if (a->gap >= 30) {
        fill(0,17,a->w,15,NAVY);
        StrPrintF(s,LANG("Route ends %ld m away","Fin du trajet \340 %ld m"),a->gap);
        fitted(0,24,a->w,s);
    }
}
