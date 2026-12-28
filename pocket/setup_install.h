#ifndef NAVIT_POCKET_SETUP_INSTALL_H
#define NAVIT_POCKET_SETUP_INSTALL_H

#include <windows.h>

extern int setup_french;
#define SETUP_TEXT(en, fr) (setup_french ? L##fr : L##en)

int setup_installed(const WCHAR *target);

/* The caller holds NAVIT_MAP_UPDATE_LOCK. On success error may contain a cleanup warning. */
int setup_install(const WCHAR *package, const WCHAR *target, const WCHAR *mapdir,
                void (*progress)(DWORD done, DWORD total, int finishing), WCHAR *error);

#endif
