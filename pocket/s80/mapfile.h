#ifndef NP_MAPFILE_H
#define NP_MAPFILE_H

// The card reads on its own, so the next pieces come in while the last one is decoded.
class TMapFile {
public:
    enum { EPieces=4, EBytes=12288 };
    TMapFile():iOwner(NULL),iBreathe(NULL),iBlock(NULL),iFirst(0),iCount(0) {}
    static int Read(void *ptr,unsigned long pos,void *data,unsigned long bytes) {
        return ((TMapFile *)ptr)->Take(pos,data,bytes);
    }
    static void Ahead(void *ptr,unsigned long pos,unsigned long bytes) {
        TMapFile *f=(TMapFile *)ptr;
        if (bytes) f->Queue(pos,bytes);
        else while (f->iCount) f->Wait();
    }
    static int Pause(void *ptr) {
        TMapFile *f=(TMapFile *)ptr;
        return f->iBreathe ? f->iBreathe(f->iOwner,*f) : 0;
    }
    // Nothing may be left running when the active scheduler gets control. The pieces stay ready for Take.
    void Settle() {
        for (TInt i=0;i<iCount;i++) Finish(iPieces[(iFirst+i)%EPieces]);
    }
    void Close() {
        while (iCount) Wait();
        iFile.Close();
        if (iBlock) release(iBlock);
        iBlock=NULL;
    }
    RFile iFile;
    void *iOwner;
    int (*iBreathe)(void *owner,TMapFile &file);
private:
    struct TPiece {
        TPiece():iTo(NULL,0,0) {}
        TPtr8 iTo;
        TUint32 iPos,iBytes;
        TRequestStatus iStatus;
        TBool iDone;
    };
    static void Finish(TPiece& p) {
        if (!p.iDone) User::WaitForRequest(p.iStatus);
        p.iDone=ETrue;
    }
    TPiece& Wait() {
        TPiece& p=iPieces[iFirst];
        Finish(p);
        iFirst=(iFirst+1)%EPieces;
        iCount--;
        return p;
    }
    void Queue(TUint32 pos,TUint32 bytes) {
        TInt i;
        for (i=0;i<iCount;i++) if (iPieces[(iFirst+i)%EPieces].iPos==pos) return;
        if (iCount==EPieces || bytes>EBytes) return;
        if (!iBlock) iBlock=(TUint8 *)allocate(EPieces*EBytes);
        if (!iBlock) return;
        i=(iFirst+iCount++)%EPieces;
        TPiece& p=iPieces[i];
        p.iPos=pos;
        p.iBytes=bytes;
        p.iDone=EFalse;
        p.iTo.Set(iBlock+i*EBytes,0,EBytes);
        iFile.Read(pos,p.iTo,bytes,p.iStatus);
    }
    int Take(TUint32 pos,void *data,TUint32 bytes) {
        TInt i;
        for (i=0;i<iCount;i++) {
            TPiece& p=iPieces[(iFirst+i)%EPieces];
            if (p.iPos!=pos || p.iBytes!=bytes) continue;
            // The ones before it are no longer wanted.
            while (i--) Wait();
            Wait();
            if (p.iStatus.Int() || p.iTo.Length()!=(TInt)bytes) return 0;
            Mem::Copy(data,p.iTo.Ptr(),bytes);
            return 1;
        }
        return readAt(&iFile,pos,data,bytes);
    }
    TPiece iPieces[EPieces];
    TUint8 *iBlock;
    TInt iFirst,iCount;
};
#endif
