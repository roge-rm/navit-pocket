/**
 * Navit, a modular navigation system.
 * Copyright (C) 2005-2009 Navit Team
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Library General Public License
 * version 2 as published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU Library General Public License for more details.
 *
 * You should have received a copy of the GNU Library General Public
 * License along with this program; if not, write to the
 * Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
 * Boston, MA  02110-1301, USA.
 */

#ifndef NAVIT_VEHICLE_H
#define NAVIT_VEHICLE_H

#ifdef __cplusplus
extern "C" {
#endif

#include "attr.h"
#include "attr_type_def.h"

struct point;
struct vehicle_priv;
struct attr;

struct vehicle_methods {
    void (*destroy)(struct vehicle_priv *priv);
    int (*position_attr_get)(struct vehicle_priv *priv, enum attr_type type, struct attr *attr);
    int (*set_attr)(struct vehicle_priv *priv, struct attr *attr);
};

/* prototypes */
enum attr_type;
struct attr;
struct attr_iter;
struct cursor;
struct graphics;
struct point;
struct vehicle;

#ifdef HAVE_API_WIN32_CE
#include <stdio.h>
enum pocket_serial_link { POCKET_OPENING, POCKET_RETRYING, POCKET_WAITING, POCKET_RECEIVING };
enum pocket_track_state { POCKET_IDLE, POCKET_RECORDING, POCKET_PLAYING, POCKET_TRACK_ERROR };
enum pocket_track_state vehicle_track_state(struct vehicle *v);
int vehicle_track_start(struct vehicle *v, FILE *file, int play);
int vehicle_track_stop(struct vehicle *v);
int vehicle_gps_port(const char *source);
int vehicle_detect_gps_port(void);
int vehicle_saved_gps_port(void);
int vehicle_save_gps_port(int port);
int vehicle_gps_early(int port);
int vehicle_save_gps_start(int port, int early);
#endif
struct vehicle *vehicle_new(struct attr *parent, struct attr **attrs);
void vehicle_destroy(struct vehicle *this_);
struct attr_iter *vehicle_attr_iter_new(void *unused);
void vehicle_attr_iter_destroy(struct attr_iter *iter);
int vehicle_get_attr(struct vehicle *this_, enum attr_type type, struct attr *attr, struct attr_iter *iter);
int vehicle_set_attr(struct vehicle *this_, struct attr *attr);
int vehicle_add_attr(struct vehicle *this_, struct attr *attr);
int vehicle_remove_attr(struct vehicle *this_, struct attr *attr);
void vehicle_set_cursor(struct vehicle *this_, struct cursor *cursor, int overwrite);
#ifdef HAVE_API_WIN32_CE
void vehicle_set_fix_lost(struct vehicle *v, int lost);
#endif
void vehicle_draw(struct vehicle *this_, struct graphics *gra, struct point *pnt, int angle, int speed);
int vehicle_get_cursor_data(struct vehicle *this_, struct point *pnt, int *angle, int *speed);
void vehicle_log_gpx_add_tag(char *tag, char **logstr);
struct vehicle *vehicle_ref(struct vehicle *this_);
void vehicle_unref(struct vehicle *this_);
/* end of prototypes */

#ifdef __cplusplus
}
#endif

#endif
