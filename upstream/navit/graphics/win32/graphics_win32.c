#include "graphics_win32.h"
#include "callback.h"
#include "color.h"
#include "config.h"
#include "debug.h"
#include "graphics.h"
#include "item.h"
#include "keys.h"
#include "plugin.h"
#include "point.h"
#include "pocket_bench.h"
#include "profile.h"
#include "window.h"
#include "xpm2bmp.h"
#include <glib.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <windows.h>
#include <windowsx.h>
#include <wingdi.h>

#ifdef HAVE_API_WIN32_CE
#    include "libc.h"
#    include "raster16.h"
#    include "splash_wince.h"
#endif

// #define FAST_TRANSPARENCY 1

#if defined(_WIN32_WCE) && _WIN32_WCE < 0x500 && !defined(__MINGW32CE__)

typedef struct {
    int BlendOp;
    int BlendFlags;
    int SourceConstantAlpha;
    int AlphaFormat;
} BLENDFUNCTION;

#    define AC_SRC_OVER 1
#    define AC_SRC_ALPHA 2
#endif

#ifndef STRETCH_HALFTONE
#    define STRETCH_HALFTONE 4
#endif

typedef BOOL(WINAPI *FP_AlphaBlend)(HDC hdcDest, int nXOriginDest, int nYOriginDest, int nWidthDest, int nHeightDest,
                                    HDC hdcSrc, int nXOriginSrc, int nYOriginSrc, int nWidthSrc, int nHeightSrc,
                                    BLENDFUNCTION blendFunction);

typedef int(WINAPI *FP_SetStretchBltMode)(HDC dc, int mode);

struct graphics_priv {
    struct navit *nav;
    struct window window;
    struct point p;
    int x;
    int y;
    int width;
    int height;
    int frame;
    int disabled;
#ifdef HAVE_API_WIN32_CE
    int zoom_overlay;
#endif
    HANDLE wnd_parent_handle;
    HANDLE wnd_handle;
    COLORREF bg_color;
    struct callback_list *cbl;
    enum draw_mode_num mode;
    struct graphics_priv *parent;
    struct graphics_priv *overlays;
    struct graphics_priv *next;
    struct color transparent_color;
    DWORD *pPixelData;
    HDC hMemDC;
    HDC hPrebuildDC;
    HBITMAP hBitmap;
    HBITMAP hPrebuildBitmap;
    HBITMAP hOldBitmap;
    HBITMAP hOldPrebuildBitmap;
    FP_AlphaBlend AlphaBlend;
    FP_SetStretchBltMode SetStretchBltMode;
    BOOL(WINAPI *ChangeWindowMessageFilter)(UINT message, DWORD dwFlag);
    BOOL(WINAPI *ChangeWindowMessageFilterEx)(HWND hWnd, UINT message, DWORD action, void *pChangeFilterStruct);
    HANDLE hCoreDll;
    HANDLE hUser32Dll;
    HANDLE hGdi32Dll;
    GHashTable *image_cache_hash;
#ifdef HAVE_API_WIN32_CE
    struct point pan;
    unsigned char *menu_icons;
    char *menu_folder; /* with the slash */
    int menu_loaded, menu_size;
    /* The bits behind hBitmap and hPrebuildBitmap on a 16-bit screen. */
    struct raster16 drawn, shown;
#endif
};

struct window_priv {
    HANDLE hBackLight;
};

static HWND g_hwnd = NULL;

#ifdef HAVE_API_WIN32_CE
static int fullscr = 0;
static int check_bt_tray;

/* Widcomm can leave its tray window active after closing the serial picker. */
static void restore_picker_focus(HWND hwnd) {
    HWND active = GetForegroundWindow();
    WCHAR name[32];
    POINT centre = {GetSystemMetrics(SM_CXSCREEN) / 2, GetSystemMetrics(SM_CYSCREEN) / 2};
    if (!active || !GetClassNameW(active, name, 32) || wcscmp(name, L"WCE_BTTRAY"))
        return;
    if (WindowFromPoint(centre) == hwnd)
        SetForegroundWindow(hwnd);
}
#endif

#ifndef GET_WHEEL_DELTA_WPARAM
#    define GET_WHEEL_DELTA_WPARAM(wParam) ((short)HIWORD(wParam))
#endif

HFONT EzCreateFont(HDC hdc, TCHAR *szFaceName, int iDeciPtHeight, int iDeciPtWidth, int iAttributes, BOOL fLogRes);

#define EZ_ATTR_BOLD 1
#define EZ_ATTR_ITALIC 2
#define EZ_ATTR_UNDERLINE 4
#define EZ_ATTR_STRIKEOUT 8

HFONT EzCreateFont(HDC hdc, TCHAR *szFaceName, int iDeciPtHeight, int iDeciPtWidth, int iAttributes, BOOL fLogRes) {
    FLOAT cxDpi, cyDpi;
    HFONT hFont;
    LOGFONT lf;
    POINT pt;
    TEXTMETRIC tm;

    SaveDC(hdc);

#ifndef HAVE_API_WIN32_CE
    SetGraphicsMode(hdc, GM_ADVANCED);
    ModifyWorldTransform(hdc, NULL, MWT_IDENTITY);
#endif
    SetViewportOrgEx(hdc, 0, 0, NULL);
#ifndef HAVE_API_WIN32_CE
    SetWindowOrgEx(hdc, 0, 0, NULL);
#endif

    if (fLogRes) {
#ifdef HAVE_API_WIN32_CE
        /* Navit already scales the font size along with its drawing area. */
        cxDpi = cyDpi = 96;
#else
        cxDpi = (FLOAT)GetDeviceCaps(hdc, LOGPIXELSX);
        cyDpi = (FLOAT)GetDeviceCaps(hdc, LOGPIXELSY);
#endif
    } else {
        cxDpi = (FLOAT)(25.4 * GetDeviceCaps(hdc, HORZRES) / GetDeviceCaps(hdc, HORZSIZE));

        cyDpi = (FLOAT)(25.4 * GetDeviceCaps(hdc, VERTRES) / GetDeviceCaps(hdc, VERTSIZE));
    }

    pt.x = (int)(iDeciPtWidth * cxDpi / 72);
    pt.y = (int)(iDeciPtHeight * cyDpi / 72);

#ifndef HAVE_API_WIN32_CE
    DPtoLP(hdc, &pt, 1);
#endif
    lf.lfHeight = -(int)(fabs(pt.y) / 10.0 + 0.5);
    lf.lfWidth = 0;
    lf.lfEscapement = 0;
    lf.lfOrientation = 0;
    lf.lfWeight = iAttributes & EZ_ATTR_BOLD ? 700 : 0;
    lf.lfItalic = iAttributes & EZ_ATTR_ITALIC ? 1 : 0;
    lf.lfUnderline = iAttributes & EZ_ATTR_UNDERLINE ? 1 : 0;
    lf.lfStrikeOut = iAttributes & EZ_ATTR_STRIKEOUT ? 1 : 0;
    lf.lfCharSet = DEFAULT_CHARSET;
    lf.lfOutPrecision = 0;
    lf.lfClipPrecision = 0;
    lf.lfQuality = 0;
    lf.lfPitchAndFamily = 0;

    lstrcpy(lf.lfFaceName, szFaceName);

    hFont = CreateFontIndirect(&lf);

    if (iDeciPtWidth != 0) {
        hFont = (HFONT)SelectObject(hdc, hFont);

        GetTextMetrics(hdc, &tm);

        DeleteObject(SelectObject(hdc, hFont));

        lf.lfWidth = (int)(tm.tmAveCharWidth * fabs(pt.x) / fabs(pt.y) + 0.5);

        hFont = CreateFontIndirect(&lf);
    }

    RestoreDC(hdc, -1);
    return hFont;
}

struct graphics_image_priv {
    PXPM2BMP pxpm;
    int width, height, row_bytes, channels;
    unsigned char *png_pixels;
    HBITMAP hBitmap;
    struct point hot;
};

static void ErrorExit(LPTSTR lpszFunction) {
    // Retrieve the system error message for the last-error code

    LPVOID lpMsgBuf;
    LPVOID lpDisplayBuf;
    DWORD dw = GetLastError();

    FormatMessage(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, NULL, dw,
                  MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT), (LPTSTR)&lpMsgBuf, 0, NULL);

    lpDisplayBuf = (LPVOID)LocalAlloc(LMEM_ZEROINIT, (lstrlen((LPCTSTR)lpMsgBuf) + lstrlen((LPCTSTR)lpszFunction) + 40)
                                                         * sizeof(TCHAR));
    _tprintf((LPTSTR)lpDisplayBuf, TEXT("%s failed with error %d: %s"), lpszFunction, dw, lpMsgBuf);

    dbg(lvl_error, "%s failed with error %d: %s", lpszFunction, dw, lpMsgBuf);
    MessageBox(NULL, (LPCTSTR)lpDisplayBuf, TEXT("Error"), MB_OK);

    LocalFree(lpMsgBuf);
    LocalFree(lpDisplayBuf);
    ExitProcess(dw);
}

struct graphics_gc_priv {
    HWND hwnd;
    int line_width;
    COLORREF fg_color;
    int fg_alpha;
    int bg_alpha;
    COLORREF bg_color;
    int dashed;
    HPEN hpen;
    HBRUSH hbrush;
    struct graphics_priv *gr;
};

#ifdef HAVE_API_WIN32_CE
static HBITMAP create_bitmap16(HDC hdc, struct raster16 *r, int width, int height) {
    struct {
        BITMAPINFOHEADER header;
        DWORD masks[3];
    } info = {{sizeof(BITMAPINFOHEADER), width, -height, 1, 16, BI_BITFIELDS}, {0xf800, 0x7e0, 0x1f}};
    HBITMAP bitmap = CreateDIBSection(hdc, (BITMAPINFO *)&info, DIB_RGB_COLORS, (void **)&r->pixels, NULL, 0);
    if (!bitmap)
        r->pixels = NULL;
    r->width = width;
    r->height = height;
    r->stride = (width + 1) & ~1;
    return bitmap;
}

/* Gives the layer two bitmaps in the screen's own format that can be drawn on directly. */
static int create_raster(struct graphics_priv *gr, HDC hdc) {
    memset(&gr->drawn, 0, sizeof(gr->drawn));
    memset(&gr->shown, 0, sizeof(gr->shown));
    if (GetDeviceCaps(hdc, BITSPIXEL) != 16 || (gr->parent && !gr->parent->drawn.pixels))
        return 0;
    gr->hBitmap = create_bitmap16(hdc, &gr->drawn, gr->width, gr->height);
    /* Overlays are mixed straight from the bitmap they are drawn on. */
    gr->hPrebuildBitmap = gr->parent ? NULL : create_bitmap16(hdc, &gr->shown, gr->width, gr->height);
    if (gr->hBitmap && (gr->parent || gr->hPrebuildBitmap)) {
        gr->hOldBitmap = SelectBitmap(gr->hMemDC, gr->hBitmap);
        if (gr->hPrebuildBitmap) {
            gr->hPrebuildDC = CreateCompatibleDC(NULL);
            gr->hOldPrebuildBitmap = SelectBitmap(gr->hPrebuildDC, gr->hPrebuildBitmap);
        }
        return 1;
    }
    if (gr->hBitmap)
        DeleteBitmap(gr->hBitmap);
    if (gr->hPrebuildBitmap)
        DeleteBitmap(gr->hPrebuildBitmap);
    gr->drawn.pixels = gr->shown.pixels = NULL;
    return 0;
}
#endif

static void free_memory_dc(struct graphics_priv *gr) {
    if (gr->hMemDC) {
        (void)SelectBitmap(gr->hMemDC, gr->hOldBitmap);
        DeleteBitmap(gr->hBitmap);
        DeleteDC(gr->hMemDC);

        if (gr->hPrebuildDC) {
            (void)SelectBitmap(gr->hPrebuildDC, gr->hOldPrebuildBitmap);
            DeleteBitmap(gr->hPrebuildBitmap);
            DeleteDC(gr->hPrebuildDC);
        }
        gr->hPrebuildDC = 0;
    }
}

static void create_memory_dc(struct graphics_priv *gr) {
    HDC hdc;
    BITMAPINFO bOverlayInfo;
    gr->pPixelData = NULL;

    free_memory_dc(gr);

    hdc = GetDC(gr->wnd_handle);
    // Creates memory DC
    gr->hMemDC = CreateCompatibleDC(hdc);
    dbg(lvl_debug, "resize memDC to: %d %d ", gr->width, gr->height);

#ifdef HAVE_API_WIN32_CE
    if (create_raster(gr, hdc)) {
        ReleaseDC(gr->wnd_handle, hdc);
        return;
    }
#endif
#ifndef FAST_TRANSPARENCY

    memset(&bOverlayInfo, 0, sizeof(BITMAPINFO));
    bOverlayInfo.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bOverlayInfo.bmiHeader.biWidth = gr->width;
    bOverlayInfo.bmiHeader.biHeight = -gr->height;
    bOverlayInfo.bmiHeader.biBitCount = 32;
    bOverlayInfo.bmiHeader.biCompression = BI_RGB;
    bOverlayInfo.bmiHeader.biPlanes = 1;
    gr->hPrebuildDC = CreateCompatibleDC(NULL);
    gr->hPrebuildBitmap =
        CreateDIBSection(gr->hMemDC, &bOverlayInfo, DIB_RGB_COLORS, (void **)&gr->pPixelData, NULL, 0);
    gr->hOldPrebuildBitmap = SelectBitmap(gr->hPrebuildDC, gr->hPrebuildBitmap);

#endif
    gr->hBitmap = CreateCompatibleBitmap(hdc, gr->width, gr->height);

    if (gr->hBitmap) {
        gr->hOldBitmap = SelectBitmap(gr->hMemDC, gr->hBitmap);
    }
    ReleaseDC(gr->wnd_handle, hdc);
}

/* Makes the layer's bitmaps for its new size. Overlays must keep to the kind of bitmap the map has, which changes when
 * there is no memory for one, so they are made again with their picture. */
static void resize_memory_dc(struct graphics_priv *gr) {
#ifdef HAVE_API_WIN32_CE
    struct graphics_priv *overlay, old;
    create_memory_dc(gr);
    for (overlay = gr->overlays; overlay; overlay = overlay->next) {
        if (!overlay->hMemDC || !overlay->drawn.pixels == !gr->drawn.pixels)
            continue;
        old = *overlay;
        overlay->hMemDC = overlay->hPrebuildDC = NULL;
        create_memory_dc(overlay);
        BitBlt(overlay->hMemDC, 0, 0, overlay->width, overlay->height, old.hMemDC, 0, 0, SRCCOPY);
        free_memory_dc(&old);
    }
#else
    create_memory_dc(gr);
#endif
}

static void HandleButtonClick(struct graphics_priv *gra_priv, int updown, int button, long lParam) {
    struct point pt = {LOWORD(lParam), HIWORD(lParam)};
    callback_list_call_attr_3(gra_priv->cbl, attr_button, (void *)updown, (void *)button, (void *)&pt);
}

static void HandleKeyChar(struct graphics_priv *gra_priv, WPARAM wParam) {
    TCHAR key = (TCHAR)wParam;
    char *s = NULL;
    char k[] = {0, 0};
    dbg(lvl_debug, "HandleKey %d", key);
    switch (key) {
    default:
        k[0] = key;
        s = k;
        break;
    }
    if (s)
        callback_list_call_attr_1(gra_priv->cbl, attr_keypress, (void *)s);
}

static void HandleKeyDown(struct graphics_priv *gra_priv, WPARAM wParam) {
    int key = (int)wParam;
    char up[] = {NAVIT_KEY_UP, 0};
    char down[] = {NAVIT_KEY_DOWN, 0};
    char left[] = {NAVIT_KEY_LEFT, 0};
    char right[] = {NAVIT_KEY_RIGHT, 0};
    char *s = NULL;
    dbg(lvl_debug, "HandleKey %d", key);
    switch (key) {
    case 37:
        s = left;
        break;
    case 38:
        s = up;
        break;
    case 39:
        s = right;
        break;
    case 40:
        s = down;
        break;
    }
    if (s)
        callback_list_call_attr_1(gra_priv->cbl, attr_keypress, (void *)s);
}

#ifdef HAVE_API_WIN32_CE
static void invalidate_layer(struct graphics_priv *gr) {
    RECT r = {gr->p.x, gr->p.y, gr->p.x + gr->width, gr->p.y + gr->height};
    if (gr->wnd_handle)
        InvalidateRect(gr->wnd_handle, gr->parent ? &r : NULL, FALSE);
}

/* Convert the damaged screen area to this overlay's local bitmap coordinates. */
static int overlay_damage(struct graphics_priv *overlay, const RECT *dirty, RECT *local) {
    local->left = MAX(0, dirty->left - overlay->p.x);
    local->top = MAX(0, dirty->top - overlay->p.y);
    local->right = MIN(overlay->width, dirty->right - overlay->p.x);
    local->bottom = MIN(overlay->height, dirty->bottom - overlay->p.y);
    return local->right > local->left && local->bottom > local->top;
}
#endif

#ifdef HAVE_API_WIN32_CE
/* Puts the damaged part of the map and the overlays on it together and copies it to the screen. */
static void paint_raster(struct graphics_priv *gr, HDC hdc, const RECT *dirty) {
    int panned = gr->pan.x || gr->pan.y;
    int left = MAX(0, dirty->left), top = MAX(0, dirty->top);
    int right = MIN(gr->width, dirty->right), bottom = MIN(gr->height, dirty->bottom);
    struct graphics_priv *overlay;
    OSVERSIONINFO os = {sizeof(os)};
    int full = !GetVersionEx(&os) || os.dwMajorVersion >= 5;
    RECT local;
    if (panned)
        raster16_shift(&gr->shown, &gr->drawn, gr->pan.x, gr->pan.y, raster16_colour(gr->bg_color));
    else
        raster16_copy(&gr->shown, &gr->drawn, left, top, right, bottom);
    for (overlay = gr->disabled ? NULL : gr->overlays; overlay; overlay = overlay->next) {
        const struct color *key = &overlay->transparent_color;
        /* Only the zoom buttons stay over the map while it is dragged. */
        if (overlay->disabled || !overlay->drawn.pixels || (panned && !overlay->zoom_overlay) || overlay->p.x < 0
            || overlay->p.y < 0 || overlay->p.x >= gr->width || overlay->p.y >= gr->height
            || !overlay_damage(overlay, dirty, &local))
            continue;
        raster16_overlay(&gr->shown, &overlay->drawn, overlay->p.x, overlay->p.y, local.left, local.top,
                         MIN(local.right, gr->width - overlay->p.x), MIN(local.bottom, gr->height - overlay->p.y),
                         RGB(key->r >> 8, key->g >> 8, key->b >> 8), key->a, overlay->zoom_overlay, full);
    }
    BitBlt(hdc, left, top, right - left, bottom - top, gr->hPrebuildDC, left, top, SRCCOPY);
}
#endif

static LRESULT CALLBACK WndProc(HWND hwnd, UINT Message, WPARAM wParam, LPARAM lParam) {

    struct graphics_priv *gra_priv = (struct graphics_priv *)GetWindowLongPtr(hwnd, DWLP_USER);

    switch (Message) {
    case WM_CREATE: {
        if (gra_priv) {
            RECT rc;

            GetClientRect(hwnd, &rc);
            gra_priv->width = rc.right;
            gra_priv->height = rc.bottom;
            resize_memory_dc(gra_priv);
        }
    } break;
    case WM_COMMAND:
        switch (LOWORD(wParam)) {
        case WM_USER + 1:
            break;
        }
        break;
    case WM_CLOSE:
        DestroyWindow(hwnd);
        break;
    case WM_USER + 1:
        if (gra_priv) {
            RECT rc;

            GetClientRect(hwnd, &rc);
            gra_priv->width = rc.right;
            gra_priv->height = rc.bottom;

            resize_memory_dc(gra_priv);
            callback_list_call_attr_2(gra_priv->cbl, attr_resize, (void *)gra_priv->width, (void *)gra_priv->height);
        }
        break;
    case WM_USER + 2: {
        struct callback_list *cbl = (struct callback_list *)wParam;
#ifdef HAVE_API_WIN32_CE
        /* FIXME: Reset the idle timer  need a better place */
        SystemIdleTimerReset();
#endif
        callback_list_call_0(cbl);
    } break;

    case WM_SIZE:
        if (gra_priv) {
            gra_priv->width = LOWORD(lParam);
            gra_priv->height = HIWORD(lParam);
            resize_memory_dc(gra_priv);
            dbg(lvl_debug, "resize gfx to: %d %d ", gra_priv->width, gra_priv->height);
            callback_list_call_attr_2(gra_priv->cbl, attr_resize, (void *)gra_priv->width, (void *)gra_priv->height);
        }
        break;
    case WM_DESTROY:
#ifdef HAVE_API_WIN32_CE
        if (gra_priv && gra_priv->window.priv) {
            struct window_priv *win_priv = gra_priv->window.priv;
            if (win_priv->hBackLight) {
                ReleasePowerRequirement(win_priv->hBackLight);
            }
        }
#endif
        PostQuitMessage(0);
        break;
    case WM_PAINT:
        if (gra_priv && gra_priv->hMemDC) {
            struct graphics_priv *overlay;
            PAINTSTRUCT ps = {0};
            HDC hdc;
            profile(0, NULL);
            dbg(lvl_debug, "WM_PAINT");
            pocket_bench(gra_priv->pan.x || gra_priv->pan.y ? "drag_begin" : "paint_begin", gra_priv->mode);
            overlay = gra_priv->overlays;

#ifndef FAST_TRANSPARENCY
            hdc = BeginPaint(hwnd, &ps);
#ifdef HAVE_API_WIN32_CE
            if (gra_priv->shown.pixels) {
                paint_raster(gra_priv, hdc, &ps.rcPaint);
                goto painted;
            }
            if (gra_priv->pan.x || gra_priv->pan.y) {
                int x = gra_priv->pan.x, y = gra_priv->pan.y;
                int w = gra_priv->width, h = gra_priv->height;
                RECT column = {x < 0 ? w + x : 0, 0, x < 0 ? w : x, h};
                RECT row = {0, y < 0 ? h + y : 0, w, y < 0 ? h : y};
                HBRUSH brush = CreateSolidBrush(gra_priv->bg_color);
                if (x)
                    FillRect(gra_priv->hPrebuildDC, &column, brush);
                if (y)
                    FillRect(gra_priv->hPrebuildDC, &row, brush);
                DeleteObject(brush);
                BitBlt(gra_priv->hPrebuildDC, x, y, w, h, gra_priv->hMemDC, 0, 0, SRCCOPY);
            } else {
                BitBlt(gra_priv->hPrebuildDC, ps.rcPaint.left, ps.rcPaint.top, ps.rcPaint.right - ps.rcPaint.left,
                       ps.rcPaint.bottom - ps.rcPaint.top, gra_priv->hMemDC, ps.rcPaint.left, ps.rcPaint.top, SRCCOPY);
            }
#else
            BitBlt(gra_priv->hPrebuildDC, 0, 0, gra_priv->width, gra_priv->height, gra_priv->hMemDC, 0, 0, SRCCOPY);
#endif
#endif
            while (!gra_priv->disabled && overlay) {
#ifdef HAVE_API_WIN32_CE
                /* Only blend the zoom buttons while dragging the cached map. */
                if ((gra_priv->pan.x || gra_priv->pan.y) && !overlay->zoom_overlay) {
                    overlay = overlay->next;
                    continue;
                }
                /* There was no memory for one of the bitmaps. */
                if (!overlay->pPixelData || !gra_priv->pPixelData) {
                    overlay = overlay->next;
                    continue;
                }
#endif
                if (!overlay->disabled && overlay->p.x >= 0 && overlay->p.y >= 0 && overlay->p.x < gra_priv->width
                    && overlay->p.y < gra_priv->height) {
                    int x, y;
                    int destPixel, srcPixel;
                    int h, w;
#ifdef FAST_TRANSPARENCY
                    if (!overlay->hPrebuildDC) {
                        overlay->hPrebuildBitmap = CreateBitmap(overlay->width, overlay->height, 1, 1, NULL);
                        overlay->hPrebuildDC = CreateCompatibleDC(NULL);
                        overlay->hOldPrebuildBitmap = SelectBitmap(overlay->hPrebuildDC, overlay->hPrebuildBitmap);
                        SetBkColor(overlay->hMemDC,
                                   RGB(overlay->transparent_color.r >> 8, overlay->transparent_color.g >> 8,
                                       overlay->transparent_color.b >> 8));
                        BitBlt(overlay->hPrebuildDC, 0, 0, overlay->width, overlay->height, overlay->hMemDC, 0, 0,
                               SRCCOPY);
                        BitBlt(overlay->hMemDC, 0, 0, overlay->width, overlay->height, overlay->hPrebuildDC, 0, 0,
                               SRCINVERT);
                    }

#else
                    const COLORREF transparent_color = RGB(overlay->transparent_color.r >> 8,
                                                           overlay->transparent_color.g >> 8,
                                                           overlay->transparent_color.b >> 8);

                    int left = 0, top = 0;
#ifdef HAVE_API_WIN32_CE
                    RECT local;
                    if (!overlay_damage(overlay, &ps.rcPaint, &local)) {
                        overlay = overlay->next;
                        continue;
                    }
                    left = local.left;
                    top = local.top;
                    h = local.bottom;
                    w = local.right;
#else
                    h = overlay->height;
                    w = overlay->width;
                    if (w > gra_priv->width - overlay->p.x)
                        w = gra_priv->width - overlay->p.x;
                    if (h > gra_priv->height - overlay->p.y)
                        h = gra_priv->height - overlay->p.y;
#endif
                    BitBlt(overlay->hPrebuildDC, left, top, w - left, h - top, overlay->hMemDC, left, top, SRCCOPY);
                    for (y = top; y < h; y++) {
                        for (x = left; x < w; x++) {
                            srcPixel = y * overlay->width + x;
                            destPixel = ((overlay->p.y + y) * gra_priv->width) + (overlay->p.x + x);
                            if (overlay->pPixelData[srcPixel] == transparent_color) {
                                /* The zoom surround and solid bars need no channel blending. */
                                if (!overlay->transparent_color.a)
                                    continue;
                                if (overlay->transparent_color.a == 65535) {
                                    gra_priv->pPixelData[destPixel] = transparent_color;
                                    continue;
                                }
                                gra_priv->pPixelData[destPixel] = RGB(
                                    ((65535 - overlay->transparent_color.a) * GetRValue(gra_priv->pPixelData[destPixel])
                                     + overlay->transparent_color.a * GetRValue(overlay->pPixelData[srcPixel]))
                                        / 65535,
                                    ((65535 - overlay->transparent_color.a) * GetGValue(gra_priv->pPixelData[destPixel])
                                     + overlay->transparent_color.a * GetGValue(overlay->pPixelData[srcPixel]))
                                        / 65535,
                                    ((65535 - overlay->transparent_color.a) * GetBValue(gra_priv->pPixelData[destPixel])
                                     + overlay->transparent_color.a * GetBValue(overlay->pPixelData[srcPixel]))
                                        / 65535);

#ifdef HAVE_API_WIN32_CE
                            } else if (overlay->zoom_overlay && GetGValue(overlay->pPixelData[srcPixel]) < 128) {
                                /* The PNG was flattened onto the colour key. Blend the dark disc over the map. */
                                DWORD disc = (overlay->pPixelData[srcPixel] & 0xfcfcfc) >> 2;
                                DWORD map = (gra_priv->pPixelData[destPixel] & 0xfcfcfc) >> 2;
                                gra_priv->pPixelData[destPixel] = 3 * disc + map;
#endif
                            } else {
                                gra_priv->pPixelData[destPixel] = overlay->pPixelData[srcPixel];
                            }
                        }
                    }
#endif
                }
                overlay = overlay->next;
            }

#ifndef FAST_TRANSPARENCY
            BitBlt(hdc, 0, 0, gra_priv->width, gra_priv->height, gra_priv->hPrebuildDC, 0, 0, SRCCOPY);
#else
            HDC hdc = BeginPaint(hwnd, &ps);

            BitBlt(hdc, 0, 0, gra_priv->width, gra_priv->height, gra_priv->hMemDC, 0, 0, SRCCOPY);

            overlay = gra_priv->overlays;
            while (!gra_priv->disabled && overlay && !overlay->disabled) {
                if (overlay->p.x > 0 && overlay->p.y > 0 && overlay->p.x + overlay->width < gra_priv->width
                    && overlay->p.y + overlay->height < gra_priv->height) {
                    BitBlt(hdc, overlay->p.x, overlay->p.y, overlay->width, overlay->height, overlay->hPrebuildDC, 0, 0,
                           SRCAND);
                    BitBlt(hdc, overlay->p.x, overlay->p.y, overlay->width, overlay->height, overlay->hMemDC, 0, 0,
                           SRCPAINT);
                }
                overlay = overlay->next;
            }
#endif
#ifdef HAVE_API_WIN32_CE
        painted:
#endif
            EndPaint(hwnd, &ps);
#ifdef HAVE_API_WIN32_CE
            pocket_bench(gra_priv->pan.x || gra_priv->pan.y ? "drag_end" : "paint_end",
                         (ps.rcPaint.right - ps.rcPaint.left) * 10000 + ps.rcPaint.bottom - ps.rcPaint.top);
#ifdef POCKET_BENCH
            if (!pocket_bench_first_map && gra_priv->mode == draw_mode_end)
                pocket_bench_first_map = GetTickCount();
#endif
            if (check_bt_tray && fullscr)
                restore_picker_focus(hwnd);
            if (gra_priv->mode == draw_mode_end)
                wince_first_frame();
#endif
            profile(0, "WM_PAINT\n");
        }
        break;
    case WM_MOUSEMOVE: {
        struct point pt = {LOWORD(lParam), HIWORD(lParam)};
        callback_list_call_attr_1(gra_priv->cbl, attr_motion, (void *)&pt);
    } break;

    case WM_LBUTTONDOWN: {
        dbg(lvl_debug, "LBUTTONDOWN");
        HandleButtonClick(gra_priv, 1, 1, lParam);
    } break;
    case WM_LBUTTONUP: {
        dbg(lvl_debug, "LBUTTONUP");
        HandleButtonClick(gra_priv, 0, 1, lParam);
    } break;
    case WM_RBUTTONDOWN:
        HandleButtonClick(gra_priv, 1, 3, lParam);
        break;
    case WM_RBUTTONUP:
        HandleButtonClick(gra_priv, 0, 3, lParam);
        break;
    case WM_LBUTTONDBLCLK:
        dbg(lvl_debug, "LBUTTONDBLCLK");
        HandleButtonClick(gra_priv, 1, 6, lParam);
        break;
    case WM_CHAR:
        HandleKeyChar(gra_priv, wParam);
        break;
    case WM_KEYDOWN:
        HandleKeyDown(gra_priv, wParam);
        break;
    case WM_COPYDATA:
        dbg(lvl_debug, "got WM_COPYDATA");
        callback_list_call_attr_2(gra_priv->cbl, attr_wm_copydata, (void *)wParam, (void *)lParam);
        break;
#ifdef HAVE_API_WIN32_CE
    case WM_SETFOCUS:
        check_bt_tray = 0;
        /* Refresh the map or GPS status when the system picker gives focus back. */
        InvalidateRect(hwnd, NULL, FALSE);
        if (fullscr) {
            HWND hwndSip = FindWindow(L"MS_SIPBUTTON", NULL);
            /* A picker can leave the keyboard open when we hide its toggle. */
            if (gra_priv && gra_priv->hCoreDll && GetForegroundWindow() == hwnd) {
                BOOL (WINAPI *show_input)(DWORD) =
                    (BOOL (WINAPI *)(DWORD))GetProcAddress(gra_priv->hCoreDll, L"SipShowIM");
                if (show_input)
                    show_input(0); /* SIPF_OFF */
            }
            if (hwndSip)
                ShowWindow(hwndSip, SW_HIDE);
        }
        break;
    case WM_KILLFOCUS:
        check_bt_tray = fullscr;
        if (fullscr != 1) {
            HWND hwndSip = FindWindow(L"MS_SIPBUTTON", NULL);
            // active the SIP button
            ShowWindow(hwndSip, SW_SHOW);
        }
        break;
#endif
    default:
        return DefWindowProc(hwnd, Message, wParam, lParam);
    }
    return 0;
}

static int fullscreen(struct window *win, int on) {

#ifdef HAVE_API_WIN32_CE
    HWND hwndTaskbar = FindWindow(L"HHTaskBar", NULL);
    HWND hwndSip = FindWindow(L"MS_SIPBUTTON", NULL);
    RECT taskbar_rect;
    fullscr = on;
    if (on) {
        ShowWindow(hwndTaskbar, SW_HIDE);
        MoveWindow(g_hwnd, 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN), FALSE);

        // deactivate the SIP button
        ShowWindow(hwndSip, SW_HIDE);

    } else {
        ShowWindow(hwndTaskbar, SW_SHOW);
        GetWindowRect(hwndTaskbar, &taskbar_rect);
        MoveWindow(g_hwnd, 0, taskbar_rect.bottom, GetSystemMetrics(SM_CXSCREEN),
                   GetSystemMetrics(SM_CYSCREEN) - taskbar_rect.bottom, FALSE);

        // activate the SIP button
        ShowWindow(hwndSip, SW_SHOW);
    }

#else
    if (on) {
        ShowWindow(g_hwnd, SW_MAXIMIZE);
    } else {
        ShowWindow(g_hwnd, SW_RESTORE);
    }

#endif

    return 0;
}

extern void WINAPI SystemIdleTimerReset(void);
static struct event_timeout *event_win32_add_timeout(int timeout, int multi, struct callback *cb);

static void disable_suspend(struct window *win) {
#ifdef HAVE_API_WIN32_CE
    struct window_priv *win_priv = win->priv;
    if (win_priv && !win_priv->hBackLight) {
        win_priv->hBackLight = SetPowerRequirement(TEXT("BKL1:"), 0, 0x01, NULL, 0);
        event_win32_add_timeout(29000, 1, callback_new(SystemIdleTimerReset, 0, NULL));
    }

    SystemIdleTimerReset();
#endif
}

static const TCHAR g_szClassName[] = {'N', 'A', 'V', 'G', 'R', 'A', '\0'};

static HANDLE CreateGraphicsWindows(struct graphics_priv *gr, HMENU hMenu) {
    int wStyle = WS_VISIBLE;
    HWND hwnd;
#ifdef HAVE_API_WIN32_CE
    WNDCLASS wc;
#else
    WNDCLASSEX wc;
    wc.cbSize = sizeof(WNDCLASSEX);
    wc.hIconSm = NULL;
#endif

    wc.style = CS_HREDRAW | CS_VREDRAW | CS_DBLCLKS;
    wc.lpfnWndProc = WndProc;
    wc.cbClsExtra = 0;
    wc.cbWndExtra = 64;
    wc.hInstance = GetModuleHandle(NULL);
    wc.hIcon = NULL;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.lpszMenuName = NULL;
    wc.lpszClassName = g_szClassName;

#ifdef HAVE_API_WIN32_CE
    gr->width = GetSystemMetrics(SM_CXSCREEN);
    gr->height = GetSystemMetrics(SM_CYSCREEN);

#    if 0
    HWND hwndTaskbar = FindWindow(L"HHTaskBar", NULL);
    RECT taskbar_rect;
    GetWindowRect(  hwndTaskbar, &taskbar_rect);

    gr->height -= taskbar_rect.bottom;
#    endif

#endif

#ifdef HAVE_API_WIN32_CE
    if (!RegisterClass(&wc))
#else
    if (!RegisterClassEx(&wc))
#endif
    {
        dbg(lvl_error, "Window registration failed");
        return NULL;
    }

    if (gr->frame) {
        if (hMenu) {
            wStyle = WS_CHILD;
        } else {
            wStyle = WS_OVERLAPPED | WS_VISIBLE;
        }
    } else {
        wStyle = WS_VISIBLE | WS_POPUP | WS_CLIPSIBLINGS | WS_CLIPCHILDREN;
    }

#ifdef HAVE_API_WIN32_CE
    g_hwnd = hwnd = CreateWindow(g_szClassName, TEXT("Navit"), wStyle, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
                                 CW_USEDEFAULT, gr->wnd_parent_handle, hMenu, GetModuleHandle(NULL), NULL);
#else
    g_hwnd = hwnd = CreateWindow(g_szClassName, TEXT("Navit"), wStyle, gr->x, gr->y, gr->width, gr->height,
                                 gr->wnd_parent_handle, hMenu, GetModuleHandle(NULL), NULL);
#endif
    if (hwnd == NULL) {
        dbg(lvl_error, "Window creation failed: %d", GetLastError());
        return NULL;
    }
    /* For Vista, we need here ChangeWindowMessageFilter(WM_COPYDATA,MSGFLT_ADD); since Win7 we need above one or
      ChangeWindowMessageFilterEx (MSDN), both are not avail for earlier Win and not present in my mingw :(.
      ChangeWindowMessageFilter may not be present in later Win versions. Welcome late binding!
    */
    if (gr->ChangeWindowMessageFilter)
        gr->ChangeWindowMessageFilter(WM_COPYDATA, 1 /*MSGFLT_ADD*/);
    else if (gr->ChangeWindowMessageFilterEx)
        gr->ChangeWindowMessageFilterEx(hwnd, WM_COPYDATA, 1 /*MSGFLT_ALLOW*/, NULL);

    gr->wnd_handle = hwnd;

    callback_list_call_attr_2(gr->cbl, attr_resize, (void *)gr->width, (void *)gr->height);
    create_memory_dc(gr);

    SetWindowLongPtr(hwnd, DWLP_USER, (LONG_PTR)gr);

    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);

    PostMessage(gr->wnd_parent_handle, WM_USER + 1, 0, 0);

    return hwnd;
}

static void graphics_destroy(struct graphics_priv *gr) {
#ifdef HAVE_API_WIN32_CE
    g_free(gr->menu_icons);
    g_free(gr->menu_folder);
#endif
    g_free(gr);
}

static void gc_destroy(struct graphics_gc_priv *gc) {
    if (gc->hpen)
        DeleteObject(gc->hpen);
    if (gc->hbrush)
        DeleteObject(gc->hbrush);
    g_free(gc);
}

/* Pens and brushes are made when something is drawn with them. Most shapes never need one. */
static HPEN gc_pen(struct graphics_gc_priv *gc) {
    if (!gc->hpen)
        gc->hpen = CreatePen(gc->dashed ? PS_DASH : PS_SOLID, gc->line_width, gc->fg_color);
    return gc->hpen;
}

static HBRUSH gc_brush(struct graphics_gc_priv *gc) {
    if (!gc->hbrush)
        gc->hbrush = CreateSolidBrush(gc->fg_color);
    return gc->hbrush;
}

static void gc_drop_pen(struct graphics_gc_priv *gc) {
    if (gc->hpen)
        DeleteObject(gc->hpen);
    gc->hpen = NULL;
}

static void gc_set_linewidth(struct graphics_gc_priv *gc, int w) {
    if (gc->line_width == w)
        return;
    gc_drop_pen(gc);
    gc->line_width = w;
}

static void gc_set_dashes(struct graphics_gc_priv *gc, int width, int offset, unsigned char dash_list[], int n) {
    if (gc->dashed == (n > 0))
        return;
    gc->dashed = n > 0;
    gc_drop_pen(gc);
    //    gdk_gc_set_dashes(gc->gc, 0, (gint8 *)dash_list, n);
    //    gdk_gc_set_line_attributes(gc->gc, 1, GDK_LINE_ON_OFF_DASH, GDK_CAP_ROUND, GDK_JOIN_ROUND);
}

static void gc_set_foreground(struct graphics_gc_priv *gc, struct color *c) {
    COLORREF colour = RGB(c->r >> 8, c->g >> 8, c->b >> 8);
    gc->fg_alpha = c->a;
    if (gc->fg_color != colour) {
        gc->fg_color = colour;
        gc_drop_pen(gc);
        if (gc->hbrush)
            DeleteObject(gc->hbrush);
        gc->hbrush = NULL;
    }
    if (gc->gr && c->a < 0xFFFF) {
        gc->gr->transparent_color = *c;
    }
}

static void gc_set_background(struct graphics_gc_priv *gc, struct color *c) {
    gc->bg_color = RGB(c->r >> 8, c->g >> 8, c->b >> 8);
    gc->bg_alpha = c->a;
    if (gc->gr && gc->gr->hMemDC)
        SetBkColor(gc->gr->hMemDC, gc->bg_color);
}

static struct graphics_gc_methods gc_methods = {
    .gc_destroy = gc_destroy,
    .gc_set_linewidth = gc_set_linewidth,
    .gc_set_dashes = gc_set_dashes,
    .gc_set_foreground = gc_set_foreground,
    .gc_set_background = gc_set_background,
};

static struct graphics_gc_priv *gc_new(struct graphics_priv *gr, struct graphics_gc_methods *meth) {
    struct graphics_gc_priv *gc = g_new(struct graphics_gc_priv, 1);
    *meth = gc_methods;
    gc->hwnd = gr->wnd_handle;
    gc->line_width = 1;
    gc->fg_color = RGB(0, 0, 0);
    gc->bg_color = RGB(255, 255, 255);
    gc->fg_alpha = 65535;
    gc->bg_alpha = 0;
    gc->dashed = 0;
    gc->hpen = NULL;
    gc->hbrush = NULL;
    gc->gr = gr;
    return gc;
}

#ifdef HAVE_API_WIN32_CE
/* Whether a shape can go straight into the bitmap. GDI draws the widest and dashed ones. */
static int can_raster(struct graphics_priv *gr, struct graphics_gc_priv *gc, struct point *p, int count) {
    return gr->drawn.pixels && gc->line_width <= 4 && gr->drawn.height <= RASTER16_WIDE_LIMIT && !gc->dashed
           && raster16_fits(p, count, gc->line_width);
}
#endif

static void draw_lines(struct graphics_priv *gr, struct graphics_gc_priv *gc, struct point *p, int count) {
    int i;
#ifdef HAVE_API_WIN32_CE
    if (can_raster(gr, gc, p, count)) {
        raster16_lines(&gr->drawn, p, count, gc->line_width, raster16_colour(gc->fg_color));
        return;
    }
#endif

    HPEN hpenold = SelectObject(gr->hMemDC, gc_pen(gc));
    int oldbkmode = SetBkMode(gr->hMemDC, TRANSPARENT);

    int first = 1;
    for (i = 0; i < count; i++) {
        if (first) {
            first = 0;
            MoveToEx(gr->hMemDC, p[0].x, p[0].y, NULL);
        } else {
            LineTo(gr->hMemDC, p[i].x, p[i].y);
        }
    }
    SetBkMode(gr->hMemDC, oldbkmode);
    SelectObject(gr->hMemDC, hpenold);
}

static void draw_polygon(struct graphics_priv *gr, struct graphics_gc_priv *gc, struct point *p, int count) {
#ifdef HAVE_API_WIN32_CE
    if (can_raster(gr, gc, p, count)) {
        raster16_polygon(&gr->drawn, p, count, gc->line_width, raster16_colour(gc->fg_color));
        return;
    }
#endif
    HPEN holdpen = SelectObject(gr->hMemDC, gc_pen(gc));
    HBRUSH holdbrush = SelectObject(gr->hMemDC, gc_brush(gc));
    if (sizeof(POINT) != sizeof(struct point)) {
        int i;
        POINT *points = g_alloca(sizeof(POINT) * count);
        for (i = 0; i < count; i++) {
            points[i].x = p[i].x;
            points[i].y = p[i].y;
        }
        Polygon(gr->hMemDC, points, count);
    } else
        Polygon(gr->hMemDC, (POINT *)p, count);
    SelectObject(gr->hMemDC, holdbrush);
    SelectObject(gr->hMemDC, holdpen);
}

#if HAVE_API_WIN32_CE
/*
 * Windows CE doesn't feature GraphicsPath, so in order to draw filled polygons
 * with holes, we need to resort on manual raycasting. The following functions
 * have been inspired from SDL backend that does need to raycast all polygons.
 */

/* Helper qsort callback for polygon drawing */
static int gfxPrimitivesCompareInt(const void *a, const void *b) {
    return (*(const int *)a) - (*(const int *)b);
}

/**
 * @brief render filled polygon with holes by raycasting along the y axis
 *
 * This function renders a filled polygon that can have holes by SDL primitive
 * graphic functions by raycasting along the y axis. This works basically the same
 * as for complex polygons. Only difference is the "holes" are individual
 * polygon loops not connected to the outer loop.
 * FIXME: This draws well as long as the "hole" does not intersect with the
 * outer polygon. However such multipolygons are seen a mapping error in OSM
 * and therefore the rendering err may even help in detecting them.
 * But this could be fixed by never starting a line on a vertex that came from a
 * hole intersection.
 *
 * @param gr graphics instance
 * @param gc graphics context
 * @param p Array of points for the outer polygon
 * @param count Number of points in outer polygon
 * @param hole_count Number of hole polygons
 * @param ccount number of points per hole polygon
 * @oaram holes array of point arrays. One for each "hole"
 */
static void draw_polygon_with_holes(struct graphics_priv *gr, struct graphics_gc_priv *gc, struct point *p, int count,
                                    int hole_count, int *ccount, struct point **holes) {
    int vertex_max;
    int vertex_count;
    int *vertexes;
    int miny, maxy;
    int i;
    int y;
    HPEN holdpen;
    HBRUSH holdbrush;
    HPEN linepen;

    /* Sanity check number of edges */
    if (count < 3) {
        return;
    }

    /*
     * Prepare a buffer for vertexes. Maximum number of vertexes is the number of points
     * of polygon and holes
     */
    vertex_max = count;
    for (i = 0; i < hole_count; i++) {
        vertex_max += ccount[i];
    }
    vertexes = g_malloc(sizeof(int) * vertex_max);
    if (vertexes == NULL) {
        return;
    }

    /* create pen to draw the lines */
    linepen = CreatePen(PS_SOLID, 1, gc->fg_color);

    /* remeber pen and brush */
    holdpen = SelectObject(gr->hMemDC, linepen);
    holdbrush = SelectObject(gr->hMemDC, gc_brush(gc));

    /* calculate y min and max coordinate. We can ignore the holes, as we won't render hole
     * parts "bigger" than the surrounding polygon.*/
    miny = p[0].y;
    maxy = p[0].y;
    for (i = 1; (i < count); i++) {
        if (p[i].y < miny) {
            miny = p[i].y;
        } else if (p[i].y > maxy) {
            maxy = p[i].y;
        }
    }

    /* scan y coordinates from miny to maxy */
    for (y = miny; y <= maxy; y++) {
        int h;
        vertex_count = 0;
        /* calculate the intersecting points of the polygon with current y and add to vertexes array*/
        for (i = 0; (i < count); i++) {
            int ind1;
            int ind2;
            struct point p1;
            struct point p2;

            if (!i) {
                ind1 = count - 1;
                ind2 = 0;
            } else {
                ind1 = i - 1;
                ind2 = i;
            }
            p1.y = p[ind1].y;
            p2.y = p[ind2].y;
            if (p1.y < p2.y) {
                p1.x = p[ind1].x;
                p2.x = p[ind2].x;
            } else if (p1.y > p2.y) {
                p2.y = p[ind1].y;
                p1.y = p[ind2].y;
                p2.x = p[ind1].x;
                p1.x = p[ind2].x;
            } else {
                continue;
            }
            if (((y >= p1.y) && (y < p2.y)) || ((y == maxy) && (y > p1.y) && (y <= p2.y))) {
                vertexes[vertex_count++] = ((65536 * (y - p1.y)) / (p2.y - p1.y)) * (p2.x - p1.x) + (65536 * p1.x);
            }
        }
        for (h = 0; h < hole_count; h++) {
            /* add the intersecting points from the holes as well */
            for (i = 0; (i < ccount[h]); i++) {
                int ind1;
                int ind2;
                struct point p1;
                struct point p2;

                if (!i) {
                    ind1 = ccount[h] - 1;
                    ind2 = 0;
                } else {
                    ind1 = i - 1;
                    ind2 = i;
                }
                p1.y = holes[h][ind1].y;
                p2.y = holes[h][ind2].y;
                if (p1.y < p2.y) {
                    p1.x = holes[h][ind1].x;
                    p2.x = holes[h][ind2].x;
                } else if (p1.y > p2.y) {
                    p2.y = holes[h][ind1].y;
                    p1.y = holes[h][ind2].y;
                    p2.x = holes[h][ind1].x;
                    p1.x = holes[h][ind2].x;
                } else {
                    continue;
                }
                if (((y >= p1.y) && (y < p2.y)) || ((y == maxy) && (y > p1.y) && (y <= p2.y))) {
                    vertexes[vertex_count++] = ((65536 * (y - p1.y)) / (p2.y - p1.y)) * (p2.x - p1.x) + (65536 * p1.x);
                }
            }
        }

        /* sort the vertexes */
        qsort(vertexes, vertex_count, sizeof(int), gfxPrimitivesCompareInt);
        /* draw the lines between every second vertex */
        for (i = 0; (i < vertex_count); i += 2) {
            int xa;
            int xb;
            xa = (vertexes[i] >> 16);
            xb = (vertexes[i + 1] >> 16);
            if (gr->drawn.pixels) {
                /* The line below draws one pixel when both ends are the same. */
                raster16_rect(&gr->drawn, xa + 1, y, xa == xb ? xa + 2 : xb, y + 1, raster16_colour(gc->fg_color));
                continue;
            }
            MoveToEx(gr->hMemDC, xa + 1, y, NULL);
            LineTo(gr->hMemDC, xb, y);
        }
    }
    /* free vertex buffer */
    g_free(vertexes);

    /* restore pen and brush */
    SelectObject(gr->hMemDC, holdbrush);
    SelectObject(gr->hMemDC, holdpen);

    /* delete linepen */
    DeleteObject(linepen);
}
#else
static void draw_polygon_with_holes(struct graphics_priv *gr, struct graphics_gc_priv *gc, struct point *p, int count,
                                    int hole_count, int *ccount, struct point **holes) {
    /* remeber pen and brush */
    HPEN holdpen = SelectObject(gr->hMemDC, gc_pen(gc));
    HBRUSH holdbrush = SelectObject(gr->hMemDC, gc_brush(gc));
    /* remember fill mode */
    int holdmode = GetPolyFillMode(gr->hMemDC);

    /* set polygon fill mode */
    SetPolyFillMode(gr->hMemDC, ALTERNATE);

    /* use poly path */
    if (BeginPath(gr->hMemDC)) {
        int a;
        /* add outer polygon */
        if (sizeof(POINT) != sizeof(struct point)) {
            int i;
            POINT *points = g_alloca(sizeof(POINT) * count);
            for (i = 0; i < count; i++) {
                points[i].x = p[i].x;
                points[i].y = p[i].y;
            }
            Polyline(gr->hMemDC, points, count);
        } else
            Polyline(gr->hMemDC, (POINT *)p, count);
        /* add inner polygons */
        for (a = 0; a < hole_count; a++) {
            if (sizeof(POINT) != sizeof(struct point)) {
                int i;
                POINT *points = g_alloca(sizeof(POINT) * ccount[a]);
                for (i = 0; i < ccount[a]; i++) {
                    points[i].x = holes[a][i].x;
                    points[i].y = holes[a][i].y;
                }
                Polyline(gr->hMemDC, points, ccount[a]);
            } else
                Polyline(gr->hMemDC, (POINT *)(holes[a]), ccount[a]);
        }
        /* done with this path */
        EndPath(gr->hMemDC);
        /* fill the shape */
        FillPath(gr->hMemDC);
    }

    /* restore fill mode */
    SetPolyFillMode(gr->hMemDC, holdmode);
    /* restore pen and brush */
    SelectObject(gr->hMemDC, holdbrush);
    SelectObject(gr->hMemDC, holdpen);
}
#endif

static void draw_rectangle(struct graphics_priv *gr, struct graphics_gc_priv *gc, struct point *p, int w, int h) {
#ifdef HAVE_API_WIN32_CE
    if (w >= 0 && h >= 0 && gc->line_width <= 1 && can_raster(gr, gc, p, 1)) {
        raster16_rect(&gr->drawn, p->x, p->y, p->x + w, p->y + h, raster16_colour(gc->fg_color));
        return;
    }
#endif
    HPEN holdpen = SelectObject(gr->hMemDC, gc_pen(gc));
    HBRUSH holdbrush = SelectObject(gr->hMemDC, gc_brush(gc));

    Rectangle(gr->hMemDC, p->x, p->y, p->x + w, p->y + h);

    SelectObject(gr->hMemDC, holdbrush);
    SelectObject(gr->hMemDC, holdpen);
}

static void draw_circle(struct graphics_priv *gr, struct graphics_gc_priv *gc, struct point *p, int r) {
    HPEN holdpen = SelectObject(gr->hMemDC, gc_pen(gc));
    HBRUSH holdbrush = SelectObject(gr->hMemDC, GetStockObject(NULL_BRUSH));

    r = r / 2;

    Ellipse(gr->hMemDC, p->x - r, p->y - r, p->x + r, p->y + r);

    SelectObject(gr->hMemDC, holdbrush);
    SelectObject(gr->hMemDC, holdpen);
}

static void draw_drag(struct graphics_priv *gr, struct point *p) {
    if (p) {
#ifdef HAVE_API_WIN32_CE
        if (!gr->parent) {
            if (gr->pan.x != p->x || gr->pan.y != p->y) {
                gr->pan = *p;
                InvalidateRect(gr->wnd_handle, NULL, FALSE);
                UpdateWindow(gr->wnd_handle);
            }
            return;
        }
#endif
#ifdef HAVE_API_WIN32_CE
        if (!gr->disabled && (gr->p.x != p->x || gr->p.y != p->y))
            invalidate_layer(gr);
#endif
        gr->p.x = p->x;
        gr->p.y = p->y;

        if (p->x < 0 || p->y < 0
            || (gr->parent && ((p->x + gr->width > gr->parent->width) || (p->y + gr->height > gr->parent->height)))) {
            gr->disabled = TRUE;
        } else {
            gr->disabled = FALSE;
        }
    }
}

static void draw_mode(struct graphics_priv *gr, enum draw_mode_num mode) {
    dbg(lvl_debug, "set draw_mode to %x, %d", gr, (int)mode);

    if (mode == draw_mode_begin) {
#ifdef HAVE_API_WIN32_CE
        /* Keep the preview until the replacement frame starts. */
        gr->pan.x = gr->pan.y = 0;
#endif
        if (gr->wnd_handle == NULL) {
            CreateGraphicsWindows(gr, (HMENU)ID_CHILD_GFX);
        }
        if (gr->mode != draw_mode_begin) {
            if (gr->hMemDC) {
                dbg(lvl_debug, "Erase dc: %x, w: %d, h: %d, bg_color: %x", gr, gr->width, gr->height, gr->bg_color);
#ifdef FAST_TRANSPARENCY
                if (gr->hPrebuildDC) {
                    (void)SelectBitmap(gr->hPrebuildDC, gr->hOldPrebuildBitmap);
                    DeleteBitmap(gr->hPrebuildBitmap);
                    DeleteDC(gr->hPrebuildDC);
                    gr->hPrebuildDC = 0;
                }
#endif
            }
        }
#ifdef FAST_TRANSPARENCY
        else if (gr->hPrebuildDC) {
            (void)SelectBitmap(gr->hPrebuildDC, gr->hOldPrebuildBitmap);
            DeleteBitmap(gr->hPrebuildBitmap);
            DeleteDC(gr->hPrebuildDC);
            gr->hPrebuildDC = 0;
        }
#endif
    }

    // force paint
    if (mode == draw_mode_end && gr->mode == draw_mode_begin) {
#ifdef HAVE_API_WIN32_CE
        if (!gr->parent)
            splash_wince_close();
        if (!gr->parent || !gr->disabled)
            invalidate_layer(gr);
#else
        InvalidateRect(gr->wnd_handle, NULL, FALSE);
#endif
    }

    gr->mode = mode;
}

static void *get_data(struct graphics_priv *this_, const char *type) {
#ifdef HAVE_API_WIN32_CE
    if (!strcmp(type, "wince_zoom_overlay"))
        return &this_->zoom_overlay;
    if (!strcmp(type, "wince_hwnd"))
        return this_->wnd_handle;
#endif
    if (strcmp("wnd_parent_handle_ptr", type) == 0) {
        return &(this_->wnd_parent_handle);
    }
    if (strcmp("START_CLIENT", type) == 0) {
        CreateGraphicsWindows(this_, (HMENU)ID_CHILD_GFX);
        return NULL;
    }
    if (!strcmp(type, "window")) {
        CreateGraphicsWindows(this_, NULL);

        this_->window.fullscreen = fullscreen;
        this_->window.disable_suspend = disable_suspend;

        this_->window.priv = g_new0(struct window_priv, 1);

        return &this_->window;
    }
    return NULL;
}

static void background_gc(struct graphics_priv *gr, struct graphics_gc_priv *gc) {
    RECT rcClient = {0, 0, gr->width, gr->height};
    HBRUSH bgBrush;

#ifdef HAVE_API_WIN32_CE
    if (gr->drawn.pixels) {
        gr->bg_color = gc->bg_color;
        raster16_rect(&gr->drawn, 0, 0, gr->width, gr->height, raster16_colour(gc->bg_color));
        return;
    }
#endif
    bgBrush = CreateSolidBrush(gc->bg_color);
    gr->bg_color = gc->bg_color;

    FillRect(gr->hMemDC, &rcClient, bgBrush);
    DeleteObject(bgBrush);
}

struct graphics_font_priv {
    LOGFONT lf;
    HFONT hfont;
    int size;
};

/* Keep the unrotated font for both measurement and drawing. */
static HFONT horizontal_font(struct graphics_priv *gr, struct graphics_font_priv *font) {
    if (!font->hfont) {
#ifdef WIN_USE_SYSFONT
        if (!GetObject(GetStockObject(SYSTEM_FONT), sizeof(LOGFONT), &font->lf))
            return NULL;
        font->hfont = CreateFontIndirect(&font->lf);
#else
        font->hfont = EzCreateFont(gr->hMemDC, TEXT("Arial"), font->size / 2, 0, 0, TRUE);
#endif
    }
    return font->hfont;
}

static void draw_text(struct graphics_priv *gr, struct graphics_gc_priv *fg, struct graphics_gc_priv *bg,
                      struct graphics_font_priv *font, char *text, struct point *p, int dx, int dy) {
    int prevBkMode;
    HFONT hOldFont, face = horizontal_font(gr, font);
    if (!face)
        return;
    if (dy || dx < 0) {
        LOGFONT lf;
        double angle = -atan2(dy, dx) * 180 / 3.14159;
        if (angle < 0)
            angle += 360;
        if (!GetObject(face, sizeof(lf), &lf))
            return;
        lf.lfEscapement = lf.lfOrientation = angle * 10;
        face = CreateFontIndirect(&lf);
        if (!face)
            return;
    }
    prevBkMode = SetBkMode(gr->hMemDC, TRANSPARENT);
    SetTextAlign(gr->hMemDC, TA_BASELINE);
    SetViewportOrgEx(gr->hMemDC, p->x, p->y, NULL);
    hOldFont = SelectObject(gr->hMemDC, face);

    {
        wchar_t utf16[1024];
        SetBkMode(gr->hMemDC, TRANSPARENT);

        int convertResult = MultiByteToWideChar(CP_UTF8, 0, text, -1, utf16, 1024);

        if (convertResult > 0) {  // Convert was ok
            if (bg && bg->fg_alpha) {
                SetTextColor(gr->hMemDC, bg->fg_color);
                ExtTextOutW(gr->hMemDC, -1, -1, 0, NULL, utf16, convertResult - 1, NULL);
                ExtTextOutW(gr->hMemDC, 1, 1, 0, NULL, utf16, convertResult - 1, NULL);
                ExtTextOutW(gr->hMemDC, -1, 1, 0, NULL, utf16, convertResult - 1, NULL);
                ExtTextOutW(gr->hMemDC, 1, -1, 0, NULL, utf16, convertResult - 1, NULL);
            }
            SetTextColor(gr->hMemDC, fg->fg_color);
            ExtTextOutW(gr->hMemDC, 0, 0, 0, NULL, utf16, convertResult - 1, NULL);
        }
    }

    SelectObject(gr->hMemDC, hOldFont);
    if (face != font->hfont)
        DeleteObject(face);

    SetBkMode(gr->hMemDC, prevBkMode);

    SetViewportOrgEx(gr->hMemDC, 0, 0, NULL);
}

static void font_destroy(struct graphics_font_priv *font) {
    if (font->hfont) {
        DeleteObject(font->hfont);
    }
    g_free(font);
}

static struct graphics_font_methods font_methods = {font_destroy};

static struct graphics_font_priv *font_new(struct graphics_priv *gr, struct graphics_font_methods *meth, char *name,
                                           int size, int flags) {
    struct graphics_font_priv *font = g_new(struct graphics_font_priv, 1);
    *meth = font_methods;

    font->hfont = NULL;
    font->size = size;

    return font;
}

#include "png.h"

struct menu_png {
    const unsigned char *data;
    size_t left;
};

#ifdef HAVE_API_WIN32_CE
/* Takes the icon out of the pack when the folder has another one under its name. */
static void menu_icon_check(struct graphics_priv *gr, const WIN32_FIND_DATAW *file, ULONGLONG packed) {
    ULONGLONG written = (ULONGLONG)file->ftLastWriteTime.dwHighDateTime << 32 | file->ftLastWriteTime.dwLowDateTime;
    unsigned char *p = gr->menu_icons;
    size_t left = gr->menu_size, length = wcslen(file->cFileName), i;
    while (left >= 3) {
        size_t key = p[0], size = p[1] + 256 * p[2];
        if (3 + key + size > left)
            break;
        if (length == key) {
            for (i = 0; i < key && (file->cFileName[i] | 32) == (p[3 + i] | 32); i++)
                ;
            /* Copying the whole app can take a while, so a file a little newer than the pack is the app's own. */
            if (i == key && (file->nFileSizeLow != size || written > packed + 3600 * (ULONGLONG)10000000))
                p[3] = 0;
        }
        p += 3 + key + size;
        left -= 3 + key + size;
    }
}

/* Reads the pack of usual icons, as finding a file in a folder of a thousand can take 50 ms on a card. Going through
 * the whole folder once takes about as long, and shows which icons were changed or added. */
static void menu_icons_load(struct graphics_priv *gr) {
    char *path = graphics_icon_path(wince_screen_scale() == 2 ? "menu2.dat" : "menu1.dat");
    WCHAR wide[MAX_PATH];
    HANDLE file = INVALID_HANDLE_VALUE, find;
    WIN32_FIND_DATAW data;
    FILETIME written;
    unsigned char header[2];
    DWORD count;
    int i;
    gr->menu_loaded = 1;
    if (mbstowcs(wide, path, MAX_PATH) < MAX_PATH) {
        for (i = 0; wide[i]; i++)
            if (wide[i] == '/')
                wide[i] = '\\';
        file = CreateFileW(wide, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    }
    if (file == INVALID_HANDLE_VALUE) {
        g_free(path);
        return;
    }
    if (GetFileTime(file, NULL, NULL, &written) && ReadFile(file, header, 2, &count, NULL) && count == 2) {
        DWORD size = header[0] + 256 * header[1];
        gr->menu_icons = g_try_malloc(size);
        if (gr->menu_icons && ReadFile(file, gr->menu_icons, size, &count, NULL) && count == size)
            gr->menu_size = size;
    }
    CloseHandle(file);
    strrchr(path, '/')[1] = 0;
    gr->menu_folder = path;
    wcscpy(wcsrchr(wide, '\\') + 1, L"*");
    if (!gr->menu_size || (find = FindFirstFileW(wide, &data)) == INVALID_HANDLE_VALUE)
        return;
    do {
        menu_icon_check(gr, &data, (ULONGLONG)written.dwHighDateTime << 32 | written.dwLowDateTime);
    } while (FindNextFileW(find, &data));
    FindClose(find);
}

/* stage_runtime.py stores the name and PNG lengths before each pair of byte strings. An empty PNG is a file that isn't
 * in the folder. */
static int menu_icon(struct graphics_priv *gr, const char *path, struct menu_png *icon) {
    const char *name = strrchr(path, '/');
    const unsigned char *p;
    size_t left, length;
    if (!name)
        return 0;
    name++;
    while (gr->parent) /* the overlays share one pack */
        gr = gr->parent;
    if (!gr->menu_loaded)
        menu_icons_load(gr);
    if (!gr->menu_size || name - path != strlen(gr->menu_folder) || memcmp(path, gr->menu_folder, name - path))
        return 0;
    p = gr->menu_icons;
    left = gr->menu_size;
    length = strlen(name);
    while (left >= 3) {
        size_t key = p[0], size = p[1] + 256 * p[2];
        if (3 + key + size > left)
            break;
        if (length == key && !memcmp(p + 3, name, key)) {
            icon->data = p + 3 + key;
            icon->left = size;
            return 1;
        }
        p += 3 + key + size;
        left -= 3 + key + size;
    }
    return 0;
}
#endif

static void PNGAPI read_menu_png(png_structp png, png_bytep dest, png_size_t length) {
    struct menu_png *icon = png_get_io_ptr(png);
    if (length > icon->left)
        png_error(png, "Short menu icon");
    memcpy(dest, icon->data, length);
    icon->data += length;
    icon->left -= length;
}

static int decode_image(FILE *png_file, struct menu_png *icon, struct graphics_image_priv *img) {
    png_struct *png_ptr;
    png_info *info_ptr;
    png_byte **volatile row_pointers = NULL;
    int bit_depth, color_type, i;
    BITMAPINFO pnginfo;
    HDC dc;

    png_ptr = png_create_read_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
    if (!png_ptr)
        return FALSE;
    info_ptr = png_create_info_struct(png_ptr);
    if (!info_ptr) {
        png_destroy_read_struct(&png_ptr, NULL, NULL);
        return FALSE;
    }

    if (setjmp(png_jmpbuf(png_ptr))) {
        g_free(row_pointers);
        if (img->hBitmap)
            DeleteObject(img->hBitmap);
        img->hBitmap = NULL;
        img->png_pixels = NULL;
        png_destroy_read_struct(&png_ptr, &info_ptr, NULL);
        return FALSE;
    }
    if (icon)
        png_set_read_fn(png_ptr, icon, read_menu_png);
    else
        png_init_io(png_ptr, png_file);

    /* read the file information */
    png_read_info(png_ptr, info_ptr);

    /* get size and bit-depth of the PNG-image */
    png_get_IHDR(png_ptr, info_ptr, (png_uint_32 *)&img->width, (png_uint_32 *)&img->height, &bit_depth, &color_type,
                 NULL, NULL, NULL);

    if (icon && (img->width > 80 || img->height > 80))
        png_error(png_ptr, "Oversized menu icon");

    /* set-up the transformations */

    /* transform paletted images into full-color rgb */
    if (color_type == PNG_COLOR_TYPE_PALETTE)
        png_set_palette_to_rgb(png_ptr);

    /* expand images to bit-depth 8 (only applicable for grayscale images) */
    if (color_type == PNG_COLOR_TYPE_GRAY || color_type == PNG_COLOR_TYPE_GRAY_ALPHA && bit_depth < 8)
        png_set_expand_gray_1_2_4_to_8(png_ptr);

    /* Expand grayscale to rgb */
    if (color_type == PNG_COLOR_TYPE_GRAY || color_type == PNG_COLOR_TYPE_GRAY_ALPHA)
        png_set_gray_to_rgb(png_ptr);

    /* expand colored images to bit-depth 8 */
    if (color_type == PNG_COLOR_TYPE_RGB && bit_depth < 8)
        png_set_packing(png_ptr);

    /* transform transparency maps into full alpha-channel */
    if (png_get_valid(png_ptr, info_ptr, PNG_INFO_tRNS))
        png_set_tRNS_to_alpha(png_ptr);

    /* Add opaque alpha channel if no alpha channel exist */
    if (color_type == PNG_COLOR_TYPE_RGB || color_type == PNG_COLOR_TYPE_GRAY || color_type == PNG_COLOR_TYPE_PALETTE)
        png_set_filler(png_ptr, 0xff, PNG_FILLER_AFTER);

    /* Strip the pixels down to 8 bit */
    if (bit_depth == 16)
        png_set_strip_16(png_ptr);

    png_set_bgr(png_ptr);

    /* all transformations have been registered; now update info_ptr data,
     * get rowbytes, and allocate image memory */

    png_read_update_info(png_ptr, info_ptr);

    img->channels = 4;

    /* row_bytes is the width x number of channels x (bit-depth / 8) */
    img->row_bytes = png_get_rowbytes(png_ptr, info_ptr);

    memset(&pnginfo, 0, sizeof(pnginfo));
    pnginfo.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    pnginfo.bmiHeader.biWidth = img->width;
    pnginfo.bmiHeader.biHeight = -img->height;
    pnginfo.bmiHeader.biBitCount = 32;
    pnginfo.bmiHeader.biCompression = BI_RGB;
    pnginfo.bmiHeader.biPlanes = 1;
    dc = CreateCompatibleDC(NULL);
    img->hBitmap = CreateDIBSection(dc, &pnginfo, DIB_RGB_COLORS, (void **)&img->png_pixels, NULL, 0);
    DeleteDC(dc);

    if (!img->hBitmap || !img->png_pixels)
        png_error(png_ptr, "Could not create icon bitmap");
    row_pointers = g_new(png_bytep, img->height);

    /* set the individual row_pointers to point at the correct offsets */
    for (i = 0; i < (img->height); i++)
        row_pointers[i] = img->png_pixels + i * img->row_bytes;

    /* now we can go ahead and just read the whole image */
    png_read_image(png_ptr, row_pointers);

    /* read rest of file, and get additional chunks in info_ptr - REQUIRED */
    png_read_end(png_ptr, info_ptr);

    /* clean up after the read, and free any memory allocated - REQUIRED */
    png_destroy_read_struct(&png_ptr, &info_ptr, (png_infopp)NULL);

    if (row_pointers != (unsigned char **)NULL)
        g_free(row_pointers);
    img->hot.x = img->width / 2 - 1;
    img->hot.y = img->height / 2 - 1;
    dbg(lvl_debug, "ok");
    return TRUE;
}

static int pngdecode(struct graphics_priv *gr, char *name, struct graphics_image_priv *img) {
    FILE *file;
    int ok;
#ifdef HAVE_API_WIN32_CE
    struct menu_png icon;
    if (menu_icon(gr, name, &icon)) {
        if (!icon.left)
            return FALSE;
        if (decode_image(NULL, &icon, img))
            return TRUE;
    }
#endif
    file = fopen(name, "rb");
    if (!file)
        return FALSE;
    ok = decode_image(file, NULL, img);
    fclose(file);
    return ok;
} /* end of source */

static void pngscale(struct graphics_image_priv *img, struct graphics_priv *gr, int width, int height) {
    HBITMAP origBmp;
    BITMAPINFO pnginfo;
    HDC dc1, dc2;

    origBmp = img->hBitmap;

    memset(&pnginfo, 0, sizeof(pnginfo));
    pnginfo.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    pnginfo.bmiHeader.biWidth = width;
    pnginfo.bmiHeader.biHeight = -height;
    pnginfo.bmiHeader.biBitCount = 32;
    pnginfo.bmiHeader.biCompression = BI_RGB;
    pnginfo.bmiHeader.biPlanes = 1;
    dc1 = CreateCompatibleDC(NULL);
    dc2 = CreateCompatibleDC(NULL);
    img->hBitmap = CreateDIBSection(dc1, &pnginfo, DIB_RGB_COLORS, (void **)&(img->png_pixels), NULL, 0);

    if (gr->SetStretchBltMode) {
        gr->SetStretchBltMode(dc1, STRETCH_HALFTONE);
        SetBrushOrgEx(dc1, 0, 0, NULL);
    }

    SelectBitmap(dc1, img->hBitmap);
    SelectBitmap(dc2, origBmp);

    StretchBlt(dc1, 0, 0, width, height, dc2, 0, 0, img->width, img->height, SRCCOPY);
    img->width = width;
    img->height = height;
    img->hot.x = width / 2 - 1;
    img->hot.y = height / 2 - 1;

    DeleteDC(dc1);
    DeleteDC(dc2);
    DeleteObject(origBmp);
}

static void pngrender(struct graphics_image_priv *img, struct graphics_priv *gr, int x0, int y0) {
    if (gr->AlphaBlend && img->hBitmap) {
        HDC hdc;
        HBITMAP oldBitmap;
        BLENDFUNCTION blendFunction;
        blendFunction.BlendOp = AC_SRC_OVER;
        blendFunction.BlendFlags = 0;
        blendFunction.SourceConstantAlpha = 255;
        blendFunction.AlphaFormat = AC_SRC_ALPHA;
        hdc = CreateCompatibleDC(NULL);
        oldBitmap = SelectBitmap(hdc, img->hBitmap);
        gr->AlphaBlend(gr->hMemDC, x0, y0, img->width, img->height, hdc, 0, 0, img->width, img->height, blendFunction);
        (void)SelectBitmap(hdc, oldBitmap);
        DeleteDC(hdc);
    } else {
        int x, y;
        HDC hdc = gr->hMemDC;
        png_byte *pix_ptr = img->png_pixels;
        COLORREF *pixeldata;
        HDC dc;
        HBITMAP bitmap;
        HBITMAP oldBitmap;

        BITMAPINFO pnginfo;

        memset(&pnginfo, 0, sizeof(pnginfo));
        pnginfo.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        pnginfo.bmiHeader.biWidth = img->width;
        pnginfo.bmiHeader.biHeight = -img->height;
        pnginfo.bmiHeader.biBitCount = 32;
        pnginfo.bmiHeader.biCompression = BI_RGB;
        pnginfo.bmiHeader.biPlanes = 1;
        dc = CreateCompatibleDC(NULL);
        bitmap = CreateDIBSection(hdc, &pnginfo, DIB_RGB_COLORS, (void **)&pixeldata, NULL, 0);
        oldBitmap = SelectBitmap(dc, bitmap);
        BitBlt(dc, 0, 0, img->width, img->height, hdc, x0, y0, SRCCOPY);
        for (y = 0; y < img->width; y++) {
            for (x = 0; x < img->height; x++) {
                int b = pix_ptr[0];
                int g = pix_ptr[1];
                int r = pix_ptr[2];
                int a = pix_ptr[3];
                if (a != 0xff) {
                    int p = *pixeldata;
                    int ai = 0xff - a;
                    r = (r * a + ((p >> 16) & 0xff) * ai) / 255;
                    g = (g * a + ((p >> 8) & 0xff) * ai) / 255;
                    b = (b * a + ((p >> 0) & 0xff) * ai) / 255;
                }
                *pixeldata++ = (r << 16) | (g << 8) | b;
                pix_ptr += img->channels;
            }
        }

        BitBlt(hdc, x0, y0, img->width, img->height, dc, 0, 0, SRCCOPY);
        (void)SelectBitmap(dc, oldBitmap);
        DeleteBitmap(bitmap);
        DeleteDC(dc);
    }
}

static int xpmdecode(char *name, struct graphics_image_priv *img) {
    img->pxpm = Xpm2bmp_new();
    if (Xpm2bmp_load(img->pxpm, name) != 0) {
        g_free(img->pxpm);
        return FALSE;
    }
    img->width = img->pxpm->size_x;
    img->height = img->pxpm->size_y;
    img->hot.x = img->pxpm->hotspot_x;
    img->hot.y = img->pxpm->hotspot_y;
    return TRUE;
}

static struct graphics_image_priv *image_new(struct graphics_priv *gr, struct graphics_image_methods *meth, char *name,
                                             int *w, int *h, struct point *hot, int rotation) {
    struct graphics_image_priv *ret;

    char *hash_key = g_strdup_printf("%s_%d_%d_%d", name, *w, *h, rotation);

    if (!g_hash_table_lookup_extended(gr->image_cache_hash, hash_key, NULL, (gpointer)&ret)) {
        int len = strlen(name);
        int rc = 0;

        if (len >= 4) {
            char *ext;
            dbg(lvl_info, "loading image '%s'", name);
            ret = g_new0(struct graphics_image_priv, 1);
            ext = name + len - 4;
            if (!strcmp(ext, ".xpm")) {
                rc = xpmdecode(name, ret);
            } else if (!strcmp(ext, ".png")) {
                rc = pngdecode(gr, name, ret);
            }
        }
        if (!rc) {
            dbg(lvl_warning, "failed loading '%s'", name);
            g_free(ret);
            ret = NULL;
        }

        g_hash_table_insert(gr->image_cache_hash, hash_key, (gpointer)ret);
        /* Hash_key will be freed ater the hash table, so set it to NULL here to disable freing it on this function
         * return */
        hash_key = NULL;
        if (ret) {
            if (*w == IMAGE_W_H_UNSET)
                *w = ret->width;
            if (*h == IMAGE_W_H_UNSET)
                *h = ret->height;
            if (*w != ret->width || *h != ret->height) {
                if (ret->png_pixels && ret->hBitmap)
                    pngscale(ret, gr, *w, *h);
            }
        }
    }
    if (ret) {
        *w = ret->width;
        *h = ret->height;
        if (hot)
            *hot = ret->hot;
    }
    g_free(hash_key);
    return ret;
}

static void draw_image(struct graphics_priv *gr, struct graphics_gc_priv *fg, struct point *p,
                       struct graphics_image_priv *img) {
    if (img->pxpm)
        Xpm2bmp_paint(img->pxpm, gr->hMemDC, p->x, p->y);
    if (img->png_pixels)
        pngrender(img, gr, p->x, p->y);
}

static struct graphics_priv *graphics_win32_new_helper(struct graphics_methods *meth);

static void overlay_resize(struct graphics_priv *gr, struct point *p, int w, int h, int wraparound) {
    dbg(lvl_debug, "resize overlay: %x, x: %d, y: %d, w: %d, h: %d, wraparound: %d", gr, p->x, p->y, w, h, wraparound);

#ifdef HAVE_API_WIN32_CE
    if (!gr->disabled)
        invalidate_layer(gr);
#endif
    if (gr->width != w || gr->height != h) {
        gr->width = w;
        gr->height = h;
        create_memory_dc(gr);
    }
    gr->p.x = p->x;
    gr->p.y = p->y;
}

static struct graphics_priv *overlay_new(struct graphics_priv *gr, struct graphics_methods *meth, struct point *p,
                                         int w, int h, int wraparound) {
    struct graphics_priv *this = graphics_win32_new_helper(meth);
    dbg(lvl_debug, "overlay: %x, x: %d, y: %d, w: %d, h: %d, wraparound: %d", this, p->x, p->y, w, h, wraparound);
    this->width = w;
    this->height = h;
    this->parent = gr;
    this->p.x = p->x;
    this->p.y = p->y;
    this->disabled = 0;
    this->hPrebuildDC = 0;
    this->AlphaBlend = gr->AlphaBlend;
    this->image_cache_hash = gr->image_cache_hash;

    this->next = gr->overlays;
    gr->overlays = this;
    this->wnd_handle = gr->wnd_handle;

    if (wraparound) {
        if (p->x < 0) {
            this->p.x += gr->width;
        }

        if (p->y < 0) {
            this->p.y += gr->height;
        }
    }

    create_memory_dc(this);
    return this;
}

static void overlay_disable(struct graphics_priv *gr, int disable) {
    dbg(lvl_debug, "overlay: %x, disable: %d", gr, disable);
#ifdef HAVE_API_WIN32_CE
    if (!!gr->disabled != !!disable)
        invalidate_layer(gr);
#endif
    gr->disabled = disable;
}

static void get_text_bbox(struct graphics_priv *gr, struct graphics_font_priv *font, char *text, int dx, int dy,
                          struct point *ret, int estimate) {
    int len = g_utf8_strlen(text, -1);
    int xMin = 0;
    int yMin = 0;
    int yMax = 13 * font->size / 256;
    int xMax = 9 * font->size * len / 256;

#ifdef HAVE_API_WIN32_CE
    if (!estimate && !dy && dx > 0 && gr->hMemDC) {
        wchar_t utf16[1024];
        int count = MultiByteToWideChar(CP_UTF8, 0, text, -1, utf16, 1024);
        HFONT face = horizontal_font(gr, font);
        if (count > 1 && face) {
            HFONT old = SelectObject(gr->hMemDC, face);
            SIZE extent;
            if (old) {
                if (GetTextExtentPoint32W(gr->hMemDC, utf16, count - 1, &extent))
                    xMax = extent.cx;
                SelectObject(gr->hMemDC, old);
            }
        }
    }
#endif
    dbg(lvl_info, "Get bbox for %s", text);

    ret[0].x = xMin;
    ret[0].y = -yMin;
    ret[1].x = xMin;
    ret[1].y = -yMax;
    ret[2].x = xMax;
    ret[2].y = -yMax;
    ret[3].x = xMax;
    ret[3].y = -yMin;
}

static struct graphics_methods graphics_methods = {
    graphics_destroy,
    draw_mode,
    draw_lines,
    draw_polygon,
    draw_rectangle,
    draw_circle,
    draw_text,
    draw_image,
#ifdef HAVE_IMLIB2
    NULL,  // draw_image_warp,
#else
    NULL,
#endif
    draw_drag,
    font_new,
    gc_new,
    background_gc,
    overlay_new,
    image_new,
    get_data,
    NULL,  // image_free
    get_text_bbox,
    overlay_disable,
    overlay_resize,
    NULL, /* set_attr */
    NULL, /* show_native_keyboard */
    NULL, /* hide_native_keyboard */
    NULL, /* get dpi */
    draw_polygon_with_holes,
};

static struct graphics_priv *graphics_win32_new_helper(struct graphics_methods *meth) {
    struct graphics_priv *this_ = g_new0(struct graphics_priv, 1);
    *meth = graphics_methods;
    this_->mode = -1;
    return this_;
}

static void bind_late(struct graphics_priv *gra_priv) {
#if HAVE_API_WIN32_CE
    gra_priv->hCoreDll = LoadLibrary(TEXT("coredll.dll"));
#else
    gra_priv->hCoreDll = LoadLibrary(TEXT("msimg32.dll"));
    gra_priv->hGdi32Dll = LoadLibrary(TEXT("gdi32.dll"));
    gra_priv->hUser32Dll = GetModuleHandle("user32.dll");
#endif
    if (gra_priv->hCoreDll) {
        gra_priv->AlphaBlend = (FP_AlphaBlend)GetProcAddress(gra_priv->hCoreDll, TEXT("AlphaBlend"));
        if (!gra_priv->AlphaBlend) {
            dbg(lvl_warning, "AlphaBlend not supported");
        }
#if HAVE_API_WIN32_CE
        gra_priv->SetStretchBltMode =
            (FP_SetStretchBltMode)GetProcAddress(gra_priv->hCoreDll, TEXT("SetStretchBltMode"));
#else
        gra_priv->SetStretchBltMode =
            (FP_SetStretchBltMode)GetProcAddress(gra_priv->hGdi32Dll, TEXT("SetStretchBltMode"));
#endif
        if (!gra_priv->SetStretchBltMode) {
            dbg(lvl_warning, "SetStretchBltMode not supported");
        }
    } else {
        dbg(lvl_error, "Error loading coredll");
    }

    if (gra_priv->hUser32Dll) {
        gra_priv->ChangeWindowMessageFilterEx = GetProcAddress(gra_priv->hUser32Dll, "ChangeWindowMessageFilterEx");
        gra_priv->ChangeWindowMessageFilter = GetProcAddress(gra_priv->hUser32Dll, "ChangeWindowMessageFilter");
    }
}

static struct graphics_priv *graphics_win32_new(struct navit *nav, struct graphics_methods *meth, struct attr **attrs,
                                                struct callback_list *cbl) {
    struct attr *attr;

    struct graphics_priv *this_;
    if (!event_request_system("win32", "graphics_win32"))
        return NULL;
    this_ = graphics_win32_new_helper(meth);
    this_->nav = nav;
    this_->frame = 1;
    if ((attr = attr_search(attrs, attr_frame)))
        this_->frame = attr->u.num;
    this_->x = 0;
    if ((attr = attr_search(attrs, attr_x)))
        this_->x = attr->u.num;
    this_->y = 0;
    if ((attr = attr_search(attrs, attr_y)))
        this_->y = attr->u.num;
    this_->width = 792;
    if ((attr = attr_search(attrs, attr_w)))
        this_->width = attr->u.num;
    this_->height = 547;
    if ((attr = attr_search(attrs, attr_h)))
        this_->height = attr->u.num;
    this_->overlays = NULL;
    this_->cbl = cbl;
    this_->parent = NULL;
    this_->window.priv = NULL;
    this_->image_cache_hash = g_hash_table_new(g_str_hash, g_str_equal);

    bind_late(this_);

    return this_;
}

static void event_win32_main_loop_run(void) {
    MSG msg;

    dbg(lvl_debug, "enter");
    while (GetMessage(&msg, 0, 0, 0)) {
#ifdef POCKET_BENCH
        DWORD started = GetTickCount();
        if (msg.message == WM_LBUTTONDOWN || msg.message == WM_LBUTTONDBLCLK || msg.message == WM_KEYDOWN)
            pocket_bench("down", started - msg.time);
        else if (msg.message == WM_LBUTTONUP)
            pocket_bench("up", started - msg.time);
        else if (msg.message == WM_MOUSEMOVE)
            pocket_bench("move", started - msg.time);
#endif
        TranslateMessage(&msg); /*  Keyboard input.      */
        DispatchMessage(&msg);
#ifdef POCKET_BENCH
        started = GetTickCount() - started;
        if (started >= 30)
            pocket_bench("busy", started);
#endif
    }
}

static void event_win32_main_loop_quit(void) {
#ifdef HAVE_API_WIN32_CE
    HWND hwndTaskbar;
    HWND hwndSip;
#endif

    dbg(lvl_debug, "enter");

#ifdef HAVE_API_WIN32_CE
    hwndTaskbar = FindWindow(L"HHTaskBar", NULL);
    hwndSip = FindWindow(L"MS_SIPBUTTON", NULL);
    // activate the SIP button
    ShowWindow(hwndSip, SW_SHOW);
    ShowWindow(hwndTaskbar, SW_SHOW);
#endif

    DestroyWindow(g_hwnd);
}

static struct event_watch *event_win32_add_watch(int h, enum event_watch_cond cond, struct callback *cb) {
    dbg(lvl_debug, "enter");
    return NULL;
}

static void event_win32_remove_watch(struct event_watch *ev) {
    dbg(lvl_debug, "enter");
}

static GList *timers;
struct event_timeout {
    UINT_PTR timer_id;
    int multi;
    struct callback *cb;
    struct event_timeout *next;
};

static void run_timer(UINT_PTR idEvent) {
    GList *l;
    struct event_timeout *t;
    l = timers;
    while (l) {
        t = l->data;
        if (t->timer_id == idEvent) {
            struct callback *cb = t->cb;
            dbg(lvl_info, "Timer %d (multi: %d)", t->timer_id, t->multi);
            if (!t->multi) {
                KillTimer(NULL, t->timer_id);
                timers = g_list_remove(timers, t);
                g_free(t);
            }
            callback_call_0(cb);
            return;
        }
        l = g_list_next(l);
    }
    dbg(lvl_error, "timer %d not found", idEvent);
}

static VOID CALLBACK win32_timer_cb(HWND hwnd, UINT uMsg, UINT_PTR idEvent, DWORD dwTime) {
    run_timer(idEvent);
}

static struct event_timeout *event_win32_add_timeout(int timeout, int multi, struct callback *cb) {
    struct event_timeout *t;
    t = g_new0(struct event_timeout, 1);
    if (!t)
        return t;
    t->multi = multi;
    timers = g_list_prepend(timers, t);
    t->cb = cb;
    t->timer_id = SetTimer(NULL, 0, timeout, win32_timer_cb);
    dbg(lvl_debug, "Started timer %d for %d (multi: %d)", t->timer_id, timeout, multi);
    return t;
}

static void event_win32_remove_timeout(struct event_timeout *to) {
    if (to) {
        GList *l;
        struct event_timeout *t = NULL;
        dbg(lvl_debug, "Try stopping timer %d", to->timer_id);
        l = timers;
        while (l) {
            t = l->data;
            /* Use the pointer not the ID, IDs are reused */
            if (t == to) {
                KillTimer(NULL, t->timer_id);
                timers = g_list_remove(timers, t);
                g_free(t);
                return;
            }
            l = g_list_next(l);
        }
        dbg(lvl_error, "Timer %d not found", to->timer_id);
        g_free(to);
    }
}

static struct event_idle *event_win32_add_idle(int priority, struct callback *cb) {
    return (struct event_idle *)event_win32_add_timeout(1, 1, cb);
}

static void event_win32_remove_idle(struct event_idle *ev) {
    event_win32_remove_timeout((struct event_timeout *)ev);
}

static int event_win32_call_callback(struct callback_list *cb) {
    return g_hwnd && PostMessage(g_hwnd, WM_USER + 2, (WPARAM)cb, (LPARAM)0);
}

static struct event_methods event_win32_methods = {
    .main_loop_run = event_win32_main_loop_run,
    .main_loop_quit = event_win32_main_loop_quit,
    .add_watch = event_win32_add_watch,
    .remove_watch = event_win32_remove_watch,
    .add_timeout = event_win32_add_timeout,
    .remove_timeout = event_win32_remove_timeout,
    .add_idle = event_win32_add_idle,
    .remove_idle = event_win32_remove_idle,
    .try_call_callback = event_win32_call_callback,
};

static struct event_priv *event_win32_new(struct event_methods *meth) {
    *meth = event_win32_methods;
    return NULL;
}

void plugin_init(void) {
    plugin_register_category_graphics("win32", graphics_win32_new);
    plugin_register_category_event("win32", event_win32_new);
}
