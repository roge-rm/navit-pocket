#ifndef NAVIT_SPLASH_WINCE_H
#define NAVIT_SPLASH_WINCE_H

int wince_screen_scale(void);
void splash_wince_show(void);
void splash_wince_loading_map(void);
void wince_control_pressed(void *window, int x, int y, int w, int h);
void wince_zoom_pressed(void *window, int x, int y, int zoom_in);
void wince_menu_ready(void *window);
void wince_opening_menu(void *window);
void splash_wince_close(void);
void wince_first_frame(void);
int wince_waiting_for_frame(void);

#endif
