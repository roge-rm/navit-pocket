#ifndef NP_REGIONS_H
#define NP_REGIONS_H

struct TNavitRegion {
    char key[64];
    TInt kind;
    void Path(TDes& path) const {
        path.Zero();
        path.Append(key[0]);
        if (kind==0) path.Append(_L(":\\Navit\\maps\\map.bin"));
        else if (kind==1) path.Append(_L(":\\Navit\\map.bin"));
        else {
            path.Append(_L(":\\Navit\\regions\\"));
            for (TInt i=3;key[i];i++) path.Append(key[i]);
            path.Append(_L("\\map.bin"));
        }
    }
};

class TMaps {
public:
    // Called every so often while a map is read. A load stops when it returns nonzero.
    void Breathe(int (*call)(void *,TMapFile &),void *owner) {
        for (TInt i=0;i<2;i++) {
            iFiles[i].iOwner=owner;
            iFiles[i].iBreathe=call;
        }
    }
    void Add(RFs& fs,UI& ui,char drive,TInt kind,const TDesC& name) {
        if (ui.regionCount>=40 || name.Length()>48) return;
        TNavitRegion& r=iMaps[ui.regionCount];
        Mem::FillZ(&r,sizeof(r));
        r.kind=kind;
        r.key[0]=drive;
        r.key[1]=':';
        r.key[2]=kind==2 ? ' ' : (kind==1 ? '/' : '+');
        for (TInt i=0;i<name.Length();i++) {
            TUint ch=name[i];
            if (ch<32 || ch>126) return;
            r.key[3+i]=(char)ch;
        }
        TBuf<96> path;
        r.Path(path);
        TEntry info;
        if (fs.Entry(path,info) || info.IsDir() || info.iSize<=0) return;
        if (!Mem::Compare((TUint8 *)r.key,64,(TUint8 *)ui.prefs.region,64))
            ui.regionIndex=ui.regionCount;
        ui.regionCount++;
    }
    void Scan(RFs& fs,UI& ui) {
        ui.regionIndex=-1;
        ui.regionCount=0;
        char drive;
        for (drive='D'; drive>='C'; drive--) {
            Add(fs,ui,drive,0,_L(""));
            Add(fs,ui,drive,1,_L(""));
        }
        for (drive='D'; drive>='C'; drive--) {
            TBuf<32> path;
            path.Append(drive);
            path.Append(_L(":\\Navit\\regions\\*"));
            CDir *dirs=NULL;
            if (!fs.GetDir(path,KEntryAttDir|KEntryAttMatchExclusive,ESortByName,dirs)) {
                for (TInt i=0;i<dirs->Count() && ui.regionCount<40;i++)
                    Add(fs,ui,drive,2,(*dirs)[i].iName);
                delete dirs;
            }
        }
    }
    const char *Name(TInt index,int french) {
        const TNavitRegion& r=iMaps[index];
        if (r.kind==2) return r.key;
        iLabel[0]=r.key[0];
        iLabel[1]=':';
        iLabel[2]=' ';
        const char *p=npText(french,r.kind ? "Legacy map" : "Main map");
        TInt i=3;
        while (*p && i<63) iLabel[i++]=*p++;
        iLabel[i]=0;
        return iLabel;
    }
    int Open(RFs& fs,UI& ui,TInt index) {
        if (index<0 || index>=ui.regionCount) return 0;
        TBuf<96> path;
        iMaps[index].Path(path);
        // The engine keeps the address of its file until npClose.
        TMapFile& next=iFiles[1-iActive];
        if (next.iFile.Open(fs,path,EFileRead|EFileShareReadersOnly)) return 0;
        TInt size;
        long x=-12677394,y=6637133;
        Engine *e=NULL;
        // The heap has to hold both maps until the new one is ready.
        npTrim(ui.engine);
        if (!next.iFile.Size(size) && size>0)
            e=npOpen(&next,allocate,release,TMapFile::Read,size,x,y);
        npReadAhead(e,TMapFile::Ahead);
        npPause(e,TMapFile::Pause);
        npMode(e,ui.prefs.mode);
        if (!e || !npCentre(e,&x,&y)) {
            npClose(e);
            next.Close();
            return 0;
        }
        npClose(ui.engine);
        iFiles[iActive].Close();
        iActive=1-iActive;
        ui.engine=e;
        ui.homeX=x;
        ui.homeY=y;
        ui.regionIndex=index;
        Mem::Copy(ui.prefs.region,iMaps[index].key,64);
        return 1;
    }
    void Close() { iFiles[iActive].Close(); }
private:
    TMapFile iFiles[2];
    TInt iActive;
    TNavitRegion iMaps[40];
    char iLabel[64];
};
#endif
