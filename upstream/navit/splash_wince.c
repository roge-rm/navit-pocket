#include "splash_wince.h"
#include "config.h"
#include "pocket_bench.h"
#include "gui/win32/resources/resource.h"

#include "libc.h"
#include <string.h>

static HWND splash;
static int loading_map;

static int french(void) {
    const char *lang = getenv("LANG");
    return lang && !strncmp(lang, "fr", 2);
}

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
    top = (client.bottom - 132 * scale) / 2;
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
    if (loading_map) {
        line.top = line.bottom + 6 * scale;
        line.bottom = line.top + 22 * scale;
        draw_splash_text(dc, &line, french() ? L"Chargement de la carte..." : L"Loading map...",
                         15 * scale, FW_NORMAL, RGB(239, 253, 253));
    }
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

void splash_wince_loading_map(void) {
    if (splash && !loading_map) {
        loading_map = 1;
        InvalidateRect(splash, NULL, FALSE);
        UpdateWindow(splash);
    }
}

/* Acknowledge the tap before the first icon reads from the card. */
void wince_opening_menu(void *window) {
    HWND hwnd = window;
    RECT line;
    HDC dc;
    HBRUSH brush;
    int scale = wince_screen_scale();
    if (!hwnd || !GetClientRect(hwnd, &line) || !(dc = GetDC(hwnd)))
        return;
    line.top = line.bottom - 44 * scale;
    brush = CreateSolidBrush(RGB(21, 99, 108));
    FillRect(dc, &line, brush ? brush : GetStockObject(BLACK_BRUSH));
    if (brush)
        DeleteObject(brush);
    SetBkMode(dc, TRANSPARENT);
    draw_splash_text(dc, &line, french() ? L"Ouverture du menu..." : L"Opening menu...",
                     16 * scale, FW_BOLD, RGB(239, 253, 253));
    ReleaseDC(hwnd, dc);
    pocket_bench("pressed", 0);
    InvalidateRect(hwnd, &line, FALSE);
}

/* A second tap on the map must not select a row that was still loading. */
void wince_menu_ready(void *window) {
    MSG msg;
    if (!window)
        return;
    UpdateWindow((HWND)window);
    while (PeekMessage(&msg, (HWND)window, WM_LBUTTONDOWN, WM_LBUTTONDBLCLK, PM_REMOVE)) {
    }
}

/* Paint directly before zoom reads the map. The next map paint restores the icon. */
void wince_control_pressed(void *window, int x, int y, int w, int h) {
    HWND hwnd = window;
    HDC dc;
    int s = wince_screen_scale();
    RECT bounds = {x * s, y * s, (x + w) * s, (y + h) * s};
    if (!hwnd || !(dc = GetDC(hwnd)))
        return;
    BitBlt(dc, bounds.left, bounds.top, w * s, h * s, dc, bounds.left, bounds.top, NOTSRCCOPY);
    ReleaseDC(hwnd, dc);
    pocket_bench("pressed", 0);
    InvalidateRect(hwnd, &bounds, FALSE);
}

void wince_zoom_pressed(void *window, int x, int y, int zoom_in) {
    HWND hwnd = window;
    HDC dc;
    HBRUSH brush, previous;
    HPEN pen, old;
    int s = wince_screen_scale(), r = 13 * s;
    RECT bounds;
    if (!hwnd || !(dc = GetDC(hwnd)))
        return;
    x *= s;
    y *= s;
    SetRect(&bounds, x - r, y - r, x + r + 1, y + r + 1);
    brush = CreateSolidBrush(RGB(81, 211, 205));
    pen = CreatePen(PS_SOLID, 3 * s, RGB(16, 29, 37));
    if (brush && pen) {
        POINT line[2] = {{x - 6*s, y}, {x + 6*s, y}};
        previous = SelectObject(dc, brush);
        old = SelectObject(dc, pen);
        Ellipse(dc, bounds.left, bounds.top, bounds.right, bounds.bottom);
        Polyline(dc, line, 2);
        if (zoom_in) {
            line[0].x = line[1].x = x;
            line[0].y -= 6*s;
            line[1].y += 6*s;
            Polyline(dc, line, 2);
        }
        SelectObject(dc, old);
        SelectObject(dc, previous);
    }
    if (pen)
        DeleteObject(pen);
    if (brush)
        DeleteObject(brush);
    ReleaseDC(hwnd, dc);
    pocket_bench("pressed", 0);
    InvalidateRect(hwnd, &bounds, FALSE);
}

void splash_wince_close(void) {
    if (splash) {
        DestroyWindow(splash);
        splash = NULL;
    }
}
