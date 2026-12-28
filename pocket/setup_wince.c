#include <windows.h>
#include <shellapi.h>
#include <wchar.h>
#include "setup_install.h"
#include "map_update_wince.h"

#define TITLE SETUP_TEXT("Navit Pocket Setup", "Installation de Navit Pocket")
enum { HOME, DEST, MAP, COPYING };
enum { LABEL = 100, PATH, CHANGE, SOURCE, PICK, LIST, BACK, NEXT, METER, LANGUAGE, TODAY, LAST };
static HWND window, controls[LAST];
static WCHAR target[MAX_PATH], folder[MAX_PATH], map[MAX_PATH], package[MAX_PATH];
static const WCHAR key[] = L"Software\\Navit Pocket";
static int page, success, percent;
static HINSTANCE instance;
#include "today_setup.h"
static int want_today;

static int has(const WCHAR *dir, const WCHAR *name) {
    WCHAR path[MAX_PATH];
    if (wcslen(dir) + wcslen(name) >= MAX_PATH)
        return 0;
    return GetFileAttributesW(wcscat(wcscpy(path, dir), name)) != INVALID_FILE_ATTRIBUTES;
}

static WCHAR previous[MAX_PATH];

static void remember(void) {
    HKEY k;
    WCHAR path[MAX_PATH], exe[MAX_PATH+2], old[MAX_PATH+2], link[MAX_PATH+2];
    if (!RegCreateKeyExW(HKEY_CURRENT_USER, key, 0, NULL, 0, KEY_WRITE, NULL, &k, NULL)) {
        RegSetValueExW(k, L"Folder", 0, REG_SZ, (BYTE *)target, (wcslen(target)+1)*sizeof(WCHAR));
        RegCloseKey(k);
    }
    if (SHGetSpecialFolderPath(NULL, path, 2, TRUE) && wcslen(path) + 20 < MAX_PATH) {
        wcscat(path, L"\\Navit Pocket.lnk");
        wsprintfW(exe, L"\"%s\\navit.exe\"", target);
        if (GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES) {
            if (!SHGetShortcutTarget(path, link, MAX_PATH))
                goto warning;
            if (!_wcsicmp(link, exe))
                return;
            wsprintfW(old, L"\"%s\\navit.exe\"", previous);
            if (!*previous || _wcsicmp(link, old) || !DeleteFileW(path))
                goto warning;
        }
        SHCreateShortcut(path, exe);
        if (GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES)
            return;
    }
warning:
    {
        MessageBoxW(window, SETUP_TEXT("Installed. Open navit.exe from the chosen folder. The Programs shortcut could not be updated.", "Installation terminée. Ouvrez navit.exe dans le dossier choisi. Le raccourci n’a pas pu être mis à jour."), TITLE, MB_OK);
    }
}

static void choose_default(void) {
    HKEY k;
    DWORD type, size = sizeof(target);
    WIN32_FIND_DATAW data;
    HANDLE scan;
    *previous = 0;
    if (!RegOpenKeyExW(HKEY_CURRENT_USER, key, 0, KEY_READ, &k)) {
        LONG result = RegQueryValueExW(k, L"Folder", NULL, &type, (BYTE *)target, &size);
        RegCloseKey(k);
        target[MAX_PATH-1] = 0;
        if (!result && type == REG_SZ && *target == '\\' && wcslen(target)+15 < MAX_PATH) {
            wcscpy(previous,target);
            if (setup_installed(target))
                return;
        }
    }
    if (!SHGetSpecialFolderPath(NULL, target, 38, FALSE) || !*target || wcslen(target)+7 >= MAX_PATH)
        wcscpy(target,L"\\Program Files");
    wcscat(target,L"\\navit");
    if (setup_installed(target))
        return;
    if (setup_installed(L"\\navit")) {
        wcscpy(target,L"\\navit");
        return;
    }
    scan = FindFirstFileW(L"\\*", &data);
    if (scan != INVALID_HANDLE_VALUE) {
        do {
            WCHAR candidate[MAX_PATH];
            if (!(data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ||
                wcslen(data.cFileName)+10 >= MAX_PATH || !_wcsicmp(data.cFileName,L"Windows"))
                continue;
            wsprintfW(candidate,L"\\%s\\navit",data.cFileName);
            if (setup_installed(candidate)) {
                wcscpy(target,candidate);
                break;
            }
            if (!_wcsicmp(data.cFileName,L"iPAQ File Store"))
                wcscpy(target,candidate);
        } while (FindNextFileW(scan,&data));
        FindClose(scan);
    }
}

static void show(int id, LPCWSTR text, int x, int y, int width, int height) {
    HWND child = controls[id];
    if (text)
        SetWindowTextW(child, text);
    MoveWindow(child, x, y, width, height, TRUE);
    ShowWindow(child, SW_SHOW);
}

static void fill(void) {
    WIN32_FIND_DATAW data;
    WCHAR pattern[MAX_PATH];
    HWND list = controls[LIST];
    HANDLE find;
    SetWindowTextW(controls[PATH], *folder ? folder : L"\\");
    SendMessageW(list, LB_RESETCONTENT, 0, 0);
    if (*folder)
        SendMessageW(list, LB_ADDSTRING, 0, (LPARAM)L"..");
    find = FindFirstFileW(wcscat(wcscpy(pattern, folder), L"\\*"), &data);
    if (find != INVALID_HANDLE_VALUE) {
        do {
            if ((data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && data.cFileName[0] != '.' &&
                (*folder || _wcsicmp(data.cFileName, L"Windows")) &&
                wcslen(folder)+wcslen(data.cFileName)+20 < MAX_PATH)
                SendMessageW(list, LB_ADDSTRING, 0, (LPARAM)data.cFileName);
        } while (FindNextFileW(find, &data));
        FindClose(find);
    }
}

static void layout(int mode) {
    RECT r;
    int w, h, pad, row, half, i;
    page = mode;
    GetClientRect(window, &r);
    pad = min(r.right, r.bottom)/30;
    w = r.right-2*pad;
    h = r.bottom-2*pad;
    row = min(4*pad,h/8);
    half = (w-pad)/2;
    for (i = LABEL; i < LAST; i++)
        ShowWindow(controls[i], SW_HIDE);
    show(LABEL, mode == HOME ? TITLE : mode == DEST ? SETUP_TEXT("Install folder", "Dossier d’installation") :
         mode == MAP ? SETUP_TEXT("Folder containing map.bin", "Dossier contenant map.bin") : SETUP_TEXT("Preparing files...", "Préparation des fichiers..."), pad,pad,w,row);
    if (mode == COPYING) {
        MoveWindow(controls[LABEL], pad, h/2-row, w, row, TRUE);
        show(METER, NULL, pad,pad+h/2,w,row);
        UpdateWindow(window);
        return;
    }
    show(BACK, mode == HOME ? SETUP_TEXT("Cancel", "Annuler") : SETUP_TEXT("Back", "Retour"), pad,pad+h-row,half,row);
    show(NEXT, mode == HOME ? (setup_installed(target) ? SETUP_TEXT("Update", "Mettre à jour") : SETUP_TEXT("Install", "Installer")) : SETUP_TEXT("Use folder", "Choisir"),
         2*pad+half,pad+h-row,half,row);
    if (mode == HOME) {
        int gap = (h-3*row-pad)/2;
        show(LANGUAGE, setup_french ? L"English" : L"Français",pad, h-2*row,half,row);
        show(TODAY, want_today ? SETUP_TEXT("Today On","Accueil oui") : SETUP_TEXT("Today Off","Accueil non"),
             2*pad+half,h-2*row,half,row);
        show(PATH, target, pad,pad+row,w,gap-row-pad);
        show(CHANGE, SETUP_TEXT("Change folder...", "Changer de dossier..."), pad,pad+gap-pad,w,row);
        show(SOURCE, *map ? map : (has(target,L"\\maps\\map.bin") ? SETUP_TEXT("Keep current map", "Garder la carte actuelle") : SETUP_TEXT("App only", "Application seule")),
             pad,pad+row+gap,w,gap-row-pad);
        show(PICK, *map ? SETUP_TEXT("Skip map", "Sans carte") : SETUP_TEXT("Copy a map...", "Copier une carte..."), pad,pad+2*gap-pad,w,row);
    } else {
        show(PATH, NULL, pad,pad+row,w,row+pad);
        show(LIST, NULL, pad,2*pad+2*row,w,h-3*row-2*pad);
        fill();
    }
}

static void progress(DWORD done, DWORD total, int finishing) {
    static DWORD last;
    DWORD now = GetTickCount();
    WCHAR text[96];
    MSG msg;
    if (done && done < total && now-last < 150)
        return;
    last = now;
    percent = (int)((ULONGLONG)done*100/total);
    if (finishing)
        wsprintfW(text, SETUP_TEXT("Installing files  %lu / %lu", "Installation  %lu / %lu"), done+1, total);
    else
        wsprintfW(text, SETUP_TEXT("%lu / %lu KB  (%d%%)", "%lu / %lu ko  (%d%%)"), done/1024,total/1024,percent);
    SetWindowTextW(controls[LABEL], done == total ? SETUP_TEXT("Finishing installation...", "Fin de l’installation...") : text);
    InvalidateRect(controls[METER], NULL, FALSE);
    UpdateWindow(controls[METER]);
    while (PeekMessageW(&msg, window, 0, 0, PM_REMOVE))
        DispatchMessageW(&msg);
}

static void install(void) {
    HANDLE lock;
    WCHAR error[256];
    if (*map && has(target,L"\\maps\\map.bin") &&
        MessageBoxW(window, SETUP_TEXT("Replace the current map and keep a backup in the maps folder?", "Remplacer la carte et garder une sauvegarde dans le dossier maps ?"), TITLE, MB_YESNO|MB_DEFBUTTON2) != IDYES)
        return;
    lock = CreateMutexW(NULL, FALSE, NAVIT_MAP_UPDATE_LOCK);
    if (!lock || GetLastError() == ERROR_ALREADY_EXISTS || FindWindowW(L"NAVGRA", NULL)) {
        if (lock)
            CloseHandle(lock);
        MessageBoxW(window, SETUP_TEXT("Quit Navit Pocket first.", "Quittez d’abord Navit Pocket."), TITLE, MB_OK);
        return;
    }
    layout(COPYING);
    success = setup_install(package, target, map, progress, error);
    CloseHandle(lock);
    if (success) {
        remember();
        if (want_today && !today_enabled && !today_set(1))
            MessageBoxW(window,SETUP_TEXT("Navit Pocket installed. Could not add the Today entry.",
                        "Navit Pocket installé. Ajout à l’écran Aujourd’hui impossible."),TITLE,MB_OK);
        if (!*error)
            MessageBoxW(window, SETUP_TEXT("Navit Pocket is ready.", "Navit Pocket est prêt."), TITLE, MB_OK);
    }
    if (*error)
        MessageBoxW(window, error, TITLE, MB_OK);
    if (success)
        DestroyWindow(window);
    else
        layout(HOME);
}

static void action(int id) {
    if (page == COPYING)
        return;
    if (id == BACK) {
        if (page == HOME)
            DestroyWindow(window);
        else
            layout(HOME);
    } else if (page == HOME) {
        if (id == NEXT)
            install();
        else if (id == LANGUAGE) {
            setup_french = !setup_french;
            layout(HOME);
        } else if (id == TODAY) {
            if (today_enabled) {
                if (MessageBoxW(window,SETUP_TEXT("Remove the Today entry now?",
                        "Supprimer le raccourci Aujourd’hui maintenant ?"),TITLE,MB_YESNO) == IDYES) {
                    if (today_set(0))
                        want_today = 0;
                    else
                        MessageBoxW(window,SETUP_TEXT("Could not remove the Today entry.",
                                    "Suppression du raccourci impossible."),TITLE,MB_OK);
                }
            } else {
                want_today = !want_today;
            }
            layout(HOME);
        } else if (id == PICK && *map) {
            *map = 0;
            layout(HOME);
        } else if (id == PICK || id == CHANGE) {
            *folder = 0;
            layout(id == PICK ? MAP : DEST);
        }
    } else if (id == LIST) {
        WCHAR name[MAX_PATH];
        int idx = SendMessageW(controls[LIST], LB_GETCURSEL, 0, 0);
        if (idx == LB_ERR || SendMessageW(controls[LIST], LB_GETTEXT, idx, (LPARAM)name) == LB_ERR)
            return;
        if (!wcscmp(name,L".."))
            *wcsrchr(folder,'\\') = 0;
        else
            wcscat(wcscat(folder,L"\\"),name);
        fill();
    } else if (id == NEXT) {
        if (page == DEST) {
            wcscpy(target,folder);
            if (!*folder || (!setup_installed(folder) && _wcsicmp(wcsrchr(folder,'\\'),L"\\navit")))
                wcscat(target,L"\\navit");
        } else if (has(folder,L"\\map.bin") && *folder)
            wcscpy(map,folder);
        else if (has(folder,L"\\maps\\map.bin"))
            wcscat(wcscpy(map,folder),L"\\maps");
        else {
            MessageBoxW(window,SETUP_TEXT("Choose a folder with map.bin in it.", "Choisissez un dossier contenant map.bin."),TITLE,MB_OK);
            return;
        }
        layout(HOME);
    }
}

static LRESULT CALLBACK proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_COMMAND) {
        if (HIWORD(wp) == (LOWORD(wp) == LIST ? LBN_SELCHANGE : BN_CLICKED))
            action(LOWORD(wp));
        return 0;
    }
    if (msg == WM_CLOSE) {
        action(BACK);
        return 0;
    }
    if (msg == WM_DRAWITEM && wp == METER) {
        DRAWITEMSTRUCT *draw = (DRAWITEMSTRUCT *)lp;
        RECT bar = draw->rcItem;
        FillRect(draw->hDC,&bar,GetSysColorBrush(COLOR_BTNFACE));
        bar.right = bar.right*percent/100;
        FillRect(draw->hDC,&bar,GetSysColorBrush(COLOR_HIGHLIGHT));
        return TRUE;
    }
    return DefWindowProcW(h,msg,wp,lp);
}

int WINAPI WinMain(HINSTANCE module, HINSTANCE prior, LPWSTR args, int show_cmd) {
    WNDCLASSW wc = {0};
    MSG msg;
    int i;
    DWORD length = GetModuleFileNameW(NULL, package, MAX_PATH);
    if (!length || length >= MAX_PATH)
        return 1;
    instance = module;
    setup_french = PRIMARYLANGID(GetUserDefaultLangID()) == LANG_FRENCH;
    today_read();
    want_today = today_enabled;
    choose_default();
    wc.lpfnWndProc = proc;
    wc.hInstance = instance;
    wc.hbrBackground = GetSysColorBrush(COLOR_WINDOW);
    wc.lpszClassName = L"NavitPocketSetup";
    if (!RegisterClassW(&wc))
        return 1;
    window = CreateWindowExW(WS_EX_TOPMOST,wc.lpszClassName,TITLE,WS_VISIBLE|WS_POPUP,
                             0,0,GetSystemMetrics(SM_CXSCREEN),GetSystemMetrics(SM_CYSCREEN),
                             NULL,NULL,instance,NULL);
    if (window) {
        for (i=LABEL; i<LAST; i++) {
            int label = i == LABEL || i == PATH || i == SOURCE;
            DWORD style = i == LIST ? WS_VSCROLL|LBS_NOTIFY|LBS_NOINTEGRALHEIGHT|WS_BORDER :
                          label ? SS_CENTER : i == METER ? BS_OWNERDRAW : BS_PUSHBUTTON;
            controls[i] = CreateWindowW(i == LIST ? L"LISTBOX" : label ? L"STATIC" : L"BUTTON",
                                        L"",WS_CHILD|style,0,0,0,0,window,(HMENU)i,instance,NULL);
            if (!controls[i]) {
                DestroyWindow(window);
                break;
            }
            SendMessageW(controls[i],WM_SETFONT,(WPARAM)GetStockObject(DEFAULT_GUI_FONT),FALSE);
        }
        if (IsWindow(window)) {
            layout(HOME);
            SetForegroundWindow(window);
            while (IsWindow(window) && GetMessageW(&msg,NULL,0,0)>0) {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
            if (IsWindow(window))
                DestroyWindow(window);
        }
    }
    UnregisterClassW(wc.lpszClassName,instance);
    return !success;
}
