#include "today.h"

static int today_enabled, today_registered;

static void today_read(void) {
    HKEY k;
    DWORD enabled = 0, type, size = sizeof(enabled);
    if (!RegOpenKeyExW(HKEY_LOCAL_MACHINE,TODAY_KEY,0,KEY_READ,&k)) {
        today_registered = 1;
        if (!RegQueryValueExW(k,L"Enabled",NULL,&type,(BYTE *)&enabled,&size) && type == REG_DWORD)
            today_enabled = !!enabled;
        RegCloseKey(k);
    }
}

static int today_file(int remove) {
    HRSRC id = FindResourceW(instance,MAKEINTRESOURCE(TODAY_ID),RT_RCDATA);
    HGLOBAL data = id ? LoadResource(instance,id) : NULL;
    BYTE *bytes = data ? LockResource(data) : NULL;
    DWORD size = id ? SizeofResource(instance,id) : 0;
    HANDLE file;
    DWORD n, pos;
    if (!bytes || !size)
        return 0;
    file = CreateFileW(TODAY_DLL,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,0,NULL);
    if (file == INVALID_HANDLE_VALUE) {
        if (remove)
            return GetLastError() == ERROR_FILE_NOT_FOUND;
        CreateDirectoryW(L"\\Program Files",NULL);
        file = CreateFileW(TODAY_DLL,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);
        if (file == INVALID_HANDLE_VALUE)
            return 0;
        int ok = WriteFile(file,bytes,size,&n,NULL) && n == size;
        if (CloseHandle(file) && ok)
            return 1;
        DeleteFileW(TODAY_DLL);
        return 0;
    }
    /* Never replace or remove a DLL belonging to another build. */
    BYTE block[1024];
    for (pos = 0; pos < size; pos += n) {
        DWORD chunk = min(sizeof(block),size-pos);
        if (!ReadFile(file,block,chunk,&n,NULL) || n != chunk || memcmp(bytes+pos,block,n))
            break;
    }
    int same = pos == size && GetFileSize(file,NULL) == size;
    CloseHandle(file);
    return same && (!remove || DeleteFileW(TODAY_DLL));
}

static int today_set(int enable) {
    DWORD type = 4, yes = 1, no = 0, disposition;
    HKEY k;
    WCHAR name[MAX_PATH] = {0};
    DWORD kind, size = sizeof(name);
    if (RegCreateKeyExW(HKEY_LOCAL_MACHINE,TODAY_KEY,0,NULL,0,KEY_READ|KEY_WRITE,NULL,&k,&disposition))
        return 0;
    if (disposition == REG_OPENED_EXISTING_KEY &&
        (RegQueryValueExW(k,L"DLL",NULL,&kind,(BYTE *)name,&size) || kind != REG_SZ ||
         size != sizeof(TODAY_DLL) || memcmp(name,TODAY_DLL,size))) {
        RegCloseKey(k);
        return 0;
    }
    int ok = !enable || (today_file(0) &&
        !RegSetValueExW(k,L"DLL",0,REG_SZ,(BYTE *)TODAY_DLL,sizeof(TODAY_DLL)) &&
        !RegSetValueExW(k,L"Type",0,REG_DWORD,(BYTE *)&type,sizeof(type)) &&
        !RegSetValueExW(k,L"Options",0,REG_DWORD,(BYTE *)&no,sizeof(no)) &&
        !RegSetValueExW(k,L"Enabled",0,REG_DWORD,(BYTE *)&yes,sizeof(yes)));
    RegCloseKey(k);
    if (!enable || (!ok && disposition == REG_CREATED_NEW_KEY)) {
        if (RegDeleteKeyW(HKEY_LOCAL_MACHINE,TODAY_KEY))
            return 0;
    }
    if (ok) {
        today_registered = today_enabled = enable;
        PostMessageW(HWND_BROADCAST,WM_WININICHANGE,0xF2,0);
        if (!enable && !today_file(1))
            MessageBoxW(window,SETUP_TEXT("Today entry removed. Restart before deleting NavitPocketToday013.dll from Program Files.",
                        "Raccourci supprimé. Redémarrez avant de supprimer NavitPocketToday013.dll dans Program Files."),TITLE,MB_OK);
    }
    return ok;
}
