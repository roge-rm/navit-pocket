#include "splash_wince.h"
#include "config.h"
#include "gui/win32/resources/resource.h"

static HWND splash;
static LONG waiting_for_frame;

void wince_first_frame(void) {
    InterlockedExchange(&waiting_for_frame, 0);
}

int wince_waiting_for_frame(void) {
    return InterlockedCompareExchange(&waiting_for_frame, 0, 0);
}

/* Keep at least 240 logical pixels on the short side in either orientation. */
int wince_screen_scale(void) {
    return GetSystemMetrics(SM_CXSCREEN) >= 480 && GetSystemMetrics(SM_CYSCREEN) >= 480 ? 2 : 1;
}

static void draw_splash_text(HDC dc, RECT *bounds, const WCHAR *text, int height, int weight, COLORREF colour) {
    LOGFONT style = {0};
    HFONT font, old_font;

    style.lfHeight = -height;
    style.lfWeight = weight;
    font = CreateFontIndirect(&style);
    old_font = font ? SelectObject(dc, font) : NULL;
    SetTextColor(dc, colour);
    DrawTextW(dc, text, -1, bounds, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    if (old_font)
        SelectObject(dc, old_font);
    if (font)
        DeleteObject(font);
}

static void paint_splash(HWND hwnd) {
    PAINTSTRUCT ps = {0};
    RECT client, line;
    HDC dc = BeginPaint(hwnd, &ps);
    HBRUSH background = CreateSolidBrush(RGB(16, 29, 37));
    const int scale = wince_screen_scale();
    const int icon_size = 48 * scale;
    int top;
    HICON icon;

    GetClientRect(hwnd, &client);
    top = (client.bottom - 104 * scale) / 2;
    if (top < 0)
        top = 0;
    FillRect(dc, &client, background ? background : GetStockObject(BLACK_BRUSH));
    if (background)
        DeleteObject(background);

    icon = LoadImageW(GetModuleHandle(NULL), MAKEINTRESOURCEW(IDI_NAVIT), IMAGE_ICON, icon_size, icon_size, 0);
    if (icon) {
        DrawIconEx(dc, (client.right - icon_size) / 2, top, icon, icon_size, icon_size, 0, NULL, DI_NORMAL);
        DestroyIcon(icon);
    }

    SetBkMode(dc, TRANSPARENT);
    line = client;
    line.top = top + 54 * scale;
    line.bottom = top + 84 * scale;
    draw_splash_text(dc, &line, L"Navit Pocket", 24 * scale, FW_BOLD, RGB(239, 253, 253));
    line.top = line.bottom;
    line.bottom += 20 * scale;
    draw_splash_text(dc, &line, L"Version " PACKAGE_VERSION, 15 * scale, FW_NORMAL, RGB(81, 211, 205));
    EndPaint(hwnd, &ps);
}

static LRESULT CALLBACK splash_proc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
    if (message == WM_PAINT) {
        paint_splash(hwnd);
        return 0;
    }
    if (message == WM_NCDESTROY && hwnd == splash)
        splash = NULL;
    return DefWindowProcW(hwnd, message, wparam, lparam);
}

void splash_wince_show(void) {
    static const WCHAR name[] = L"NavitPocketSplash";
    WNDCLASSW wc = {0};

    waiting_for_frame = 1;
    wc.lpfnWndProc = splash_proc;
    wc.hInstance = GetModuleHandle(NULL);
    wc.lpszClassName = name;
    if (!RegisterClassW(&wc))
        return;
    splash = CreateWindowExW(WS_EX_TOPMOST, name, L"Navit Pocket", WS_POPUP, 0, 0,
                            GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN),
                            NULL, NULL, wc.hInstance, NULL);
    if (splash) {
        ShowWindow(splash, SW_SHOWNOACTIVATE);
        UpdateWindow(splash);
    }
}

void splash_wince_close(void) {
    if (splash) {
        DestroyWindow(splash);
        splash = NULL;
    }
}
