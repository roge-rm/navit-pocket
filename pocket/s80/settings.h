static void settingsScreen(UI *a,void *c) {
    int i;
    const char *names[3]={"Travel mode","Map colours","Language"};
    header(a,c,5,"Settings",0);
    for (i=0;i<3;i++) {
        int y=32+i*56;
        box(c,0,y,536,55,i==a->selected ? TEAL : NAVY);
        if (i<2) box(c,0,y+55,536,1,RULE);
        label(c,24,y+28,240,tr(names[i]),WHITE,0);
        label(c,280,y+28,246,i==0 ? tr(modes[a->prefs.mode]) :
              i==1 ? tr(a->prefs.night ? "Night" : "Day") :
              a->prefs.french ? "Fran\347ais" : "English",MINT,0);
    }
    commands(a,c,"Change","Shortcuts","About","Back");
}

static void shortcutsScreen(UI *a,void *c) {
    static const char *const key[]={"Esc","1 to 8","Arrows","+ / -","Space","Enter"};
    static const char *const action[]={"Open menu","Choose a menu tile","Move map","Zoom",
                                      "Centre map","Use map point"};
    int i;
    header(a,c,5,"Shortcuts",0);
    for (i=0;i<6;i++) {
        label(c,24,46+28*i,150,tr(key[i]),MINT,0);
        label(c,186,46+28*i,340,tr(action[i]),WHITE,0);
    }
    commands(a,c,0,0,0,"Back");
}

static void aboutScreen(UI *a,void *c) {
    header(a,c,22,"About",0);
    label(c,0,59,536,"Navit Pocket 0.18.0",WHITE,1);
    label(c,0,88,536,"github.com/roge-rm/navit-pocket",MINT,1);
    label(c,0,126,536,tr("\251 OpenStreetMap contributors"),WHITE,1);
    label(c,0,155,536,"openstreetmap.org/copyright",MINT,1);
    label(c,0,183,536,"Open Database License 1.0",MINT,1);
    commands(a,c,0,0,0,"Back");
}
