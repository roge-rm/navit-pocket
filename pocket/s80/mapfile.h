#ifndef NP_MAPFILE_H
#define NP_MAPFILE_H

// The card reads on its own, so the next pieces come in while the last one is decoded.
class TMapFile {
public:
    enum { EPieces=4, EBytes=12288 };
    TMapFile():iBlock(NULL),iFirst(0),iCount(0) {}
    static int Read(void *ptr,unsigned long pos,void *data,unsigned long bytes) {
        return ((TMapFile *)ptr)->Take(pos,data,bytes);
    }
    static void Ahead(void *ptr,unsigned long pos,unsigned long bytes) {
        TMapFile *f=(TMapFile *)ptr;
        if (bytes) f->Queue(pos,bytes);
        else while (f->iCount) f->Wait();
    }
    void Close() {
        while (iCount) Wait();
        iFile.Close();
        if (iBlock) release(iBlock);
        iBlock=NULL;
    }
    RFile iFile;
private:
    struct TPiece {
        TPiece():iTo(NULL,0,0) {}
        TPtr8 iTo;
        TUint32 iPos,iBytes;
        TRequestStatus iStatus;
    };
    // Nothing may be left running when the active scheduler gets control back.
    TPiece& Wait() {
        TPiece& p=iPieces[iFirst];
        User::WaitForRequest(p.iStatus);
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
