#include <windows.h>
#include <wchar.h>
#include "today.h"

static HINSTANCE module;
static const WCHAR item_class[] = L"NavitPocketToday013";

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID reserved) {
    if (reason == DLL_PROCESS_ATTACH)
        module = instance;
    return TRUE;
}

static void launch(HWND hwnd) {
    WCHAR path[MAX_PATH];
    HKEY k;
    DWORD size = sizeof(path), type;
    PROCESS_INFORMATION info;
    HWND active = FindWindowW(L"NAVGRA", NULL);
    if (active) {
        SetForegroundWindow(active);
        return;
    }
    if (!RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Navit Pocket", 0, KEY_READ, &k)) {
        LONG result = RegQueryValueExW(k, L"Folder", NULL, &type, (BYTE *)path, &size);
        RegCloseKey(k);
        path[MAX_PATH-1] = 0;
        if (!result && type == REG_SZ && path[0] == '\\' && wcslen(path)+11 < MAX_PATH) {
            wcscat(path,L"\\navit.exe");
            if (CreateProcessW(path,NULL,NULL,NULL,FALSE,0,NULL,NULL,NULL,&info)) {
                CloseHandle(info.hThread);
                CloseHandle(info.hProcess);
                return;
            }
        }
    }
    MessageBoxW(hwnd, PRIMARYLANGID(GetUserDefaultLangID()) == LANG_FRENCH ?
                L"Impossible de lancer Navit Pocket. Vérifiez la carte mémoire." :
                L"Could not open Navit Pocket. Check the storage card.", TODAY_NAME, MB_OK);
}

static int item_height(HWND hwnd) {
    HDC dc = GetDC(hwnd);
    int height = (28 * GetDeviceCaps(dc, LOGPIXELSY) + 48) / 96;
    ReleaseDC(hwnd,dc);
    return height;
}

/* The Today item starts with a fixed name buffer, six DWORD fields and the DLL path.
   Check the path before using the height field on shells with different name limits. */
static DWORD *height_field(WCHAR *item) {
    int n;
    if (!item || wcsncmp(item,TODAY_NAME,13))
        return NULL;
    for (n = 13; n <= MAX_PATH; n++) {
        WCHAR *dll = item + n + 12;
        if (*dll == '\\' && !wcsncmp(dll,TODAY_DLL,sizeof(TODAY_DLL)/sizeof(WCHAR)))
            return (DWORD *)(item + n + 4);
    }
    return NULL;
}

static LRESULT CALLBACK proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case TODAY_REFRESH: {
        DWORD *height = height_field((WCHAR *)wp);
        DWORD pixels = item_height(hwnd);
        if (!height || *height == pixels)
            return FALSE;
        *height = pixels;
        return TRUE;
    }
    case WM_LBUTTONDOWN:
        SetCapture(hwnd);
        InvalidateRect(hwnd,NULL,FALSE);
        return 0;
    case WM_LBUTTONUP: {
        RECT rect;
        POINT point = {(short)LOWORD(lp),(short)HIWORD(lp)};
        if (GetCapture() != hwnd)
            return 0;
        ReleaseCapture();
        InvalidateRect(hwnd,NULL,FALSE);
        GetClientRect(hwnd,&rect);
        if (PtInRect(&rect,point))
            launch(hwnd);
        return 0;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        RECT rect;
        HDC dc = BeginPaint(hwnd,&ps);
        int down = GetCapture() == hwnd;
        HICON icon = LoadIconW(module,MAKEINTRESOURCE(1100));
        HFONT old = SelectObject(dc,GetStockObject(DEFAULT_GUI_FONT));
        GetClientRect(hwnd,&rect);
        FillRect(dc,&rect,GetSysColorBrush(down ? COLOR_HIGHLIGHT : COLOR_WINDOW));
        SetTextColor(dc,GetSysColor(down ? COLOR_HIGHLIGHTTEXT : COLOR_WINDOWTEXT));
        SetBkMode(dc,TRANSPARENT);
        if (icon)
            DrawIconEx(dc,rect.bottom/6,rect.bottom/6,icon,rect.bottom*2/3,rect.bottom*2/3,0,NULL,DI_NORMAL);
        rect.left = rect.bottom;
        DrawTextW(dc,TODAY_NAME,-1,&rect,DT_LEFT|DT_SINGLELINE|DT_VCENTER);
        SelectObject(dc,old);
        EndPaint(hwnd,&ps);
        return 0;
    }
    }
    return DefWindowProcW(hwnd,msg,wp,lp);
}

HWND WINAPI InitializeCustomItem(WCHAR *item, HWND parent) {
    WNDCLASSW wc = {0};
    DWORD *height = height_field(item);
    if (!height || !height[1])
        return NULL;
    *height = 0;
    wc.lpfnWndProc = proc;
    wc.hInstance = module;
    wc.lpszClassName = item_class;
    UnregisterClassW(item_class,module);
    if (!RegisterClassW(&wc))
        return NULL;
    return CreateWindowW(item_class,TODAY_NAME,WS_VISIBLE|WS_CHILD,0,0,
                         GetSystemMetrics(SM_CXSCREEN),item_height(parent),parent,NULL,module,NULL);
}
