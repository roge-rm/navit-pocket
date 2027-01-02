/*
 * Navit, a modular navigation system.
 * Copyright (C) 2005-2008 Navit Team
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * version 2 as published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the
 * Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
 * Boston, MA  02110-1301, USA.
 */

#include "callback.h"
#include "config.h"
#include "coord.h"
#include "debug.h"
#include "event.h"
#include "item.h"
#include "plugin.h"
#include "vehicle.h"
#include "pocket_bench.h"
#include "splash_wince.h"
#include <fcntl.h>
#include <glib.h>
#include <io.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <wchar.h>
#include <windows.h>  // windows.h must be the first windows include

#include <winbase.h>
#include <windowsx.h>
#include <winioctl.h>

#ifdef HAVE_UNISTD_H
#    include <unistd.h>
#endif

/**
 * @defgroup vehicle-wince Vehicle WinCE
 * @ingroup vehicle-plugins
 * @brief The Vehicle to gain position data from WinCE
 *
 * @{
 */

typedef int(WINAPI *PFN_BthSetMode)(DWORD pBthMode);
typedef int(WINAPI *PFN_BthGetMode)(DWORD *pBthMode);

static void vehicle_wince_disable_watch(struct vehicle_priv *priv);
static void vehicle_wince_enable_watch(struct vehicle_priv *priv);
static int vehicle_wince_parse(struct vehicle_priv *priv, char *buffer);
static int vehicle_wince_open(struct vehicle_priv *priv);
static void vehicle_wince_close(struct vehicle_priv *priv);

enum file_type {
    file_type_pipe = 1,
    file_type_device,
    file_type_file,
    file_type_socket
};

static int buffer_size = 1024;

struct gps_sat {
    int prn;
    int elevation;
    int azimuth;
    int snr;
};

struct vehicle_priv {
    char *source;
    struct callback_list *cbl;
    struct callback_list *priv_cbl;
    struct callback *cb_io;
    struct callback *cb_fix_timeout;
    struct event_timeout *ev_fix_timeout;
    volatile int is_running;
    int disconnected, reconnect, early, pending_port;
    enum pocket_serial_link link;
    DWORD last_read;
    int fd;
    HANDLE m_hGPSDevice;  // Handle to the device
    HANDLE m_hGPSThread;  // Handle to the thread
    DWORD m_dwGPSThread;  // Thread id

    char *buffer;
    int buffer_pos;
    char *read_buffer;
    int read_buffer_pos;
    char *nmea_data;
    char *nmea_data_buf;

    struct coord_geo geo;
    double speed;
    double direction;
    double height;
    double hdop;
    double vdop;
    char fixtime[20];
    int fixyear;
    int fixmonth;
    int fixday;
    int status;
    int sats_used;
    int sats_visible;
    DWORD last_view;
    DWORD search_since, first_fix_ms, gst_at;
    int first_fix_seen;
    double radius;
    char gst_time[7];
    int sats_signal;
    int time;
    int on_eof;
    int baudrate;
    enum file_type file_type;
    struct attr **attrs;
    char fixiso8601[128];
    int checksum_ignore;
    HMODULE hBthDll;
    PFN_BthSetMode BthSetMode;
    int magnetic_direction;
    int current_count;
    struct gps_sat current[24];
    int next_count;
    int next_part, next_total, next_visible;
    char next_talker;
    struct gps_sat next[24];
    struct item sat_item;
    int valid;
    int has_data;
    GMutex lock;
};

static void initBth(struct vehicle_priv *priv) {

    BOOL succeeded = FALSE;
    priv->hBthDll = LoadLibrary(TEXT("bthutil.dll"));
    if (priv->hBthDll) {
        DWORD bthMode;
        PFN_BthGetMode BthGetMode = (PFN_BthGetMode)GetProcAddress(priv->hBthDll, TEXT("BthGetMode"));

        if (BthGetMode && BthGetMode(&bthMode) == ERROR_SUCCESS && bthMode == 0) {
            priv->BthSetMode = (PFN_BthSetMode)GetProcAddress(priv->hBthDll, TEXT("BthSetMode"));
            if (priv->BthSetMode && priv->BthSetMode(1) == ERROR_SUCCESS) {
                dbg(lvl_debug, "bluetooth activated");
                succeeded = TRUE;
            }
        }

    } else {
        dbg(lvl_error, "Bluetooth library notfound");
    }

    if (!succeeded) {

        dbg(lvl_warning, "Bluetooth already enabled or failed to enable it.");
        priv->BthSetMode = NULL;
        if (priv->hBthDll) {
            FreeLibrary(priv->hBthDll);
        }
    }
}

static void release_device(struct vehicle_priv *priv) {
    if (priv->m_hGPSDevice && priv->m_hGPSDevice != INVALID_HANDLE_VALUE)
        CloseHandle(priv->m_hGPSDevice);
    priv->m_hGPSDevice = NULL;
}

static void start_gps_service(void) {
    HANDLE hGPS;
    /* GPD0 is the control port for the GPS driver */
    hGPS = CreateFile(L"GPD0:", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, 0, OPEN_EXISTING,
                      FILE_ATTRIBUTE_NORMAL, 0);
    if (hGPS != INVALID_HANDLE_VALUE) {
#ifndef IOCTL_SERVICE_REFRESH
#    define IOCTL_SERVICE_REFRESH 0x4100000C
#endif
        DeviceIoControl(hGPS, IOCTL_SERVICE_REFRESH, 0, 0, 0, 0, 0, 0);
#ifndef IOCTL_SERVICE_START
#    define IOCTL_SERVICE_START 0x41000004
#endif
        DeviceIoControl(hGPS, IOCTL_SERVICE_START, 0, 0, 0, 0, 0, 0);
        CloseHandle(hGPS);
    }
}

static int initDevice(struct vehicle_priv *priv, const wchar_t *source) {
    COMMTIMEOUTS commTiming;

    if (priv->file_type == file_type_device) {
        priv->m_hGPSDevice = CreateFileW(source, GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, 0);
        if (priv->m_hGPSDevice == INVALID_HANDLE_VALUE)
            return 0;
        GetCommTimeouts(priv->m_hGPSDevice, &commTiming);
        commTiming.ReadIntervalTimeout = 20;
        commTiming.ReadTotalTimeoutMultiplier = 0;
        commTiming.ReadTotalTimeoutConstant = 200;

        commTiming.WriteTotalTimeoutMultiplier = 5;
        commTiming.WriteTotalTimeoutConstant = 5;
        SetCommTimeouts(priv->m_hGPSDevice, &commTiming);

        if (priv->baudrate) {
            DCB portState;
            if (!GetCommState(priv->m_hGPSDevice, &portState)) {
                dbg(lvl_error, "GetCommState failed");
                return 0;
            }
            portState.BaudRate = priv->baudrate;
            if (!SetCommState(priv->m_hGPSDevice, &portState)) {
                dbg(lvl_error, "SetCommState failed");
                return 0;
            }
        }

    } else {
        dbg(lvl_debug, "Open File");
        priv->m_hGPSDevice = CreateFileW(source, GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, 0);
        if (priv->m_hGPSDevice == INVALID_HANDLE_VALUE) {
            dbg(lvl_error, "Could not open %s", priv->source);
            return 0;
        }
    }
    return 1;
}

static void vehicle_wince_fix_timeout_cb(struct vehicle_priv *priv);

/* GetTickCount can pause in suspend. Check wall time between serial reads. */
static DWORD receiver_seconds(void) {
    SYSTEMTIME now;
    FILETIME ft;
    GetSystemTime(&now);
    if (!SystemTimeToFileTime(&now, &ft))
        return 0;
    return (DWORD)((((unsigned long long)ft.dwHighDateTime << 32) | ft.dwLowDateTime) / 10000000);
}

static int read_win32(struct vehicle_priv *priv) {
    int size, reset, again;
    g_mutex_lock(&priv->lock);
    reset = priv->disconnected;
    priv->disconnected = 0;
    if (reset)
        priv->buffer_pos = 0;
    size = MIN(buffer_size - priv->buffer_pos - 1, priv->read_buffer_pos);
    memcpy(priv->buffer + priv->buffer_pos, priv->read_buffer, size);
    priv->read_buffer_pos -= size;
    if (priv->read_buffer_pos)
        memmove(priv->read_buffer, priv->read_buffer + size, priv->read_buffer_pos);
    again = priv->has_data = priv->read_buffer_pos != 0;
    g_mutex_unlock(&priv->lock);
    if (again && !event_try_call_callback(priv->priv_cbl)) {
        g_mutex_lock(&priv->lock);
        priv->has_data = 0;
        g_mutex_unlock(&priv->lock);
    }
    if (reset) {
        /* Never join partial sentences or satellite reports across connections. */
        g_free(priv->nmea_data_buf);
        priv->nmea_data_buf = NULL;
        priv->next_part = priv->next_count = priv->current_count = 0;
        priv->fixtime[0] = 0;
        if (priv->ev_fix_timeout)
            event_remove_timeout(priv->ev_fix_timeout);
        vehicle_wince_fix_timeout_cb(priv);
    }
    return size;
}

static void notify_reader_data(struct vehicle_priv *priv) {
    while (priv->is_running && !event_try_call_callback(priv->priv_cbl))
        Sleep(50);
}

static DWORD WINAPI wince_reader_thread(LPVOID lParam) {
    struct vehicle_priv *priv = lParam;
    char chunk_buffer[3 * 82];
    DWORD bytes_read, last_poll = 0, wake_tick = 0;
    int resumed = 0;
    size_t capacity = MAX(strlen(priv->source) + 1, 7);
    wchar_t *source = g_new(wchar_t, capacity);
    if (mbstowcs(source, priv->source, capacity) == (size_t)-1) {
        g_free(source);
        return FALSE;
    }

    /* Opening a Bluetooth COM port can bring up the system picker. */
    if (priv->file_type == file_type_device) {
        while (!priv->early && priv->is_running && wince_waiting_for_frame())
            Sleep(50);
        if (priv->is_running)
            start_gps_service();
    }
    while (priv->is_running) {
        int notify, port;
        g_mutex_lock(&priv->lock);
        port = priv->pending_port - 1;
        priv->pending_port = 0;
        if (port >= 0) {
            priv->link = POCKET_OPENING;
            priv->disconnected = 1;
            priv->read_buffer_pos = 0;
            priv->reconnect = 0;
            notify = !priv->has_data;
            priv->has_data = 1;
        }
        g_mutex_unlock(&priv->lock);
        if (port >= 0) {
            char device[7];
            release_device(priv);
            g_snprintf(device, sizeof(device), "COM%d:", port);
            mbstowcs(source, device, capacity);
            priv->early = vehicle_gps_early(port);
            if (notify)
                notify_reader_data(priv);
        }
        if (!priv->m_hGPSDevice) {
            int opened = initDevice(priv, source);
            last_poll = resumed = 0;
            /* Drain startup epochs so a slow first draw can't make an old fix look fresh. */
            while (opened && priv->early && priv->is_running && wince_waiting_for_frame()) {
                opened = ReadFile(priv->m_hGPSDevice, chunk_buffer, sizeof(chunk_buffer), &bytes_read, NULL);
                if (opened && !bytes_read)
                    Sleep(20);
            }
            g_mutex_lock(&priv->lock);
            priv->link = opened ? POCKET_WAITING : POCKET_RETRYING;
            g_mutex_unlock(&priv->lock);
            if (!opened) {
                release_device(priv);
                if (priv->file_type != file_type_device)
                    break;
                Sleep(1000);
                continue;
            }
        }
        if (!priv->is_running)
            break;
        g_mutex_lock(&priv->lock);
        int reconnect = priv->reconnect;
        priv->reconnect = 0;
        g_mutex_unlock(&priv->lock);
        if (reconnect || !ReadFile(priv->m_hGPSDevice, chunk_buffer, sizeof(chunk_buffer), &bytes_read, NULL)) {
            release_device(priv);
            g_mutex_lock(&priv->lock);
            priv->link = reconnect ? POCKET_OPENING : POCKET_RETRYING;
            priv->reconnect = 0;
            priv->disconnected = 1;
            priv->read_buffer_pos = 0;
            notify = !priv->has_data;
            priv->has_data = 1;
            g_mutex_unlock(&priv->lock);
            if (notify)
                notify_reader_data(priv);
            if (!reconnect)
                Sleep(1000);
            continue;
        }
        if (priv->file_type == file_type_device) {
            DWORD now = receiver_seconds();
            if (last_poll && now && (now > last_poll ? now - last_poll : last_poll - now) >= 10) {
                /* Keep a working port open, dropping pre-suspend fragments and measurements. */
                resumed = 1;
                wake_tick = GetTickCount();
                bytes_read = 0;
                if (!PurgeComm(priv->m_hGPSDevice, PURGE_RXCLEAR)) {
                    /* Some serial drivers only implement reads. Stop at idle or after one second. */
                    DWORD start = GetTickCount();
                    while (priv->is_running && GetTickCount() - start < 1000
                           && ReadFile(priv->m_hGPSDevice, chunk_buffer, sizeof(chunk_buffer), &bytes_read, NULL)
                           && bytes_read)
                        ;
                    bytes_read = 0;
                }
                g_mutex_lock(&priv->lock);
                priv->link = POCKET_WAITING;
                priv->disconnected = 1;
                priv->read_buffer_pos = 0;
                notify = !priv->has_data;
                priv->has_data = 1;
                g_mutex_unlock(&priv->lock);
                if (notify)
                    notify_reader_data(priv);
            } else if (bytes_read) {
                resumed = 0;
            } else if (resumed && priv->early && GetTickCount() - wake_tick >= 5000) {
                /* Restart a silent early receiver once. Late ports may open a Bluetooth picker. */
                release_device(priv);
                start_gps_service();
            }
            last_poll = now;
        }
        /* Serial timeouts are normal between fixes. Keep file EOF handling. */
        if (!bytes_read && priv->file_type == file_type_device) {
            Sleep(20);
            continue;
        }
        if (memchr(chunk_buffer, '\n', bytes_read))
            pocket_bench("gps_line", bytes_read);
        g_mutex_lock(&priv->lock);
        if (priv->pending_port) {
            g_mutex_unlock(&priv->lock);
            continue;
        }
        if (bytes_read) {
            priv->link = POCKET_RECEIVING;
            priv->last_read = GetTickCount();
        }
        while (priv->is_running && priv->read_buffer_pos + bytes_read > buffer_size) {
            notify = !priv->has_data;
            priv->has_data = 1;
            g_mutex_unlock(&priv->lock);
            if (notify)
                notify_reader_data(priv);
            Sleep(50);
            g_mutex_lock(&priv->lock);
        }
        if (!priv->is_running) {
            g_mutex_unlock(&priv->lock);
            break;
        }
        memcpy(priv->read_buffer + priv->read_buffer_pos, chunk_buffer, bytes_read);
        priv->read_buffer_pos += bytes_read;
        notify = !priv->has_data;
        priv->has_data = 1;
        g_mutex_unlock(&priv->lock);
        if (notify)
            notify_reader_data(priv);
        if (!bytes_read)
            Sleep(50);
    }
    release_device(priv);
    g_free(source);
    return TRUE;
}

static int vehicle_wince_available_ports(void) {
    HKEY hkResult;
    HKEY hkSubResult;
    wchar_t keyname[20];
    wchar_t devicename[100];
    wchar_t devicetype[100];
    char name[100] = {0}, type[100] = {0};
    int index = 0;
    DWORD regkey_length = sizeof(keyname);
    DWORD regdevtype_length = sizeof(devicetype);

    RegOpenKeyEx(HKEY_LOCAL_MACHINE, TEXT("Drivers\\Active"), 0, 0, &hkResult);
    while (RegEnumKeyEx(hkResult, index++, keyname, &regkey_length, NULL, NULL, NULL, NULL) == ERROR_SUCCESS) {
        if (RegOpenKeyEx(hkResult, keyname, 0, 0, &hkSubResult) == ERROR_SUCCESS) {
            regkey_length = sizeof(keyname);
            if (RegQueryValueEx(hkSubResult, L"Name", NULL, NULL, (LPBYTE)devicename, &regkey_length)
                == ERROR_SUCCESS) {
                wcstombs(name, devicename, sizeof(name) - 1);
                name[sizeof(name) - 1] = 0;
                regdevtype_length = sizeof(devicetype);
                if (RegQueryValueEx(hkSubResult, L"Key", NULL, NULL, (LPBYTE)devicetype, &regdevtype_length)
                    == ERROR_SUCCESS) {
                    wcstombs(type, devicetype, sizeof(type) - 1);
                    type[sizeof(type) - 1] = 0;
                    dbg(lvl_debug, "Found device '%s' (%s)", name, type);
                } else {
                    dbg(lvl_debug, "Found device '%s'", name);
                }
            }
            RegCloseKey(hkSubResult);
        }
        regkey_length = sizeof(keyname);
    }

    RegCloseKey(hkResult);
    return 0;
}

static void vehicle_wince_drop_fix(struct vehicle_priv *priv) {
    if (priv->valid == attr_position_valid_valid)
        priv->search_since = GetTickCount();
    priv->radius = 0;
    priv->speed = 0;
    priv->status = 0;
    priv->valid = attr_position_valid_invalid;
    priv->sats_used = 0;
    priv->hdop = 0;
}

static void vehicle_wince_valid_fix(struct vehicle_priv *priv) {
    if (!priv->first_fix_seen) {
        priv->first_fix_ms = GetTickCount() - priv->search_since;
        priv->first_fix_seen = 1;
    }
    priv->valid = attr_position_valid_valid;
}

static int vehicle_wince_has_error_estimate(struct vehicle_priv *priv) {
    return priv->valid == attr_position_valid_valid && priv->radius > 0
           && GetTickCount() - priv->gst_at < 3000 && !strncmp(priv->fixtime, priv->gst_time, 6);
}

static void vehicle_wince_fix_timeout_cb(struct vehicle_priv *priv) {
    vehicle_wince_drop_fix(priv);
    priv->next_part = priv->next_count = priv->current_count = 0;
    priv->sats_signal = priv->sats_visible = 0;
    priv->ev_fix_timeout = NULL;
    callback_list_call_attr_0(priv->cbl, attr_position_coord_geo);
}

/**
 * @brief Cancel previous fix timeout event and add a new one
 *
 * @param priv Pointer on the private data of the plugin
 */
static void vehicle_wince_restart_fix_timeout(struct vehicle_priv *priv) {
    if (priv->ev_fix_timeout != NULL)
        event_remove_timeout(priv->ev_fix_timeout);
    priv->ev_fix_timeout = event_add_timeout(10000, 0, priv->cb_fix_timeout);
}

static int vehicle_wince_open(struct vehicle_priv *priv) {
    char *raw_setting_str;
    char *strport;
    char *strsettings;

    dbg(lvl_debug, "enter vehicle_wince_open, priv->source='%s'", priv->source);

    if (priv->source) {

        if (strcmp(priv->source, "list") == 0) {
            vehicle_wince_available_ports();
            return 0;
        }

        raw_setting_str = g_strdup(priv->source);
        strport = strchr(raw_setting_str, ':');
        strsettings = strchr(raw_setting_str, ' ');

        if (raw_setting_str && strport && strsettings) {
            strport++;
            *strsettings = '\0';
            strsettings++;

            dbg(lvl_debug, "serial('%s', '%s')", strport, strsettings);
        }
        if (raw_setting_str)
            g_free(raw_setting_str);
    }
    return 1;
}

static void vehicle_wince_close(struct vehicle_priv *priv) {
    dbg(lvl_debug, "enter");
}

static int vehicle_wince_parse(struct vehicle_priv *priv, char *buffer) {
    char *nmea_data_buf, *p, *item[32];
    double lat, lng;
    int i, j, bcsum;
    int len = strlen(buffer);
    unsigned char csum = 0;
    int ret = 0;

    dbg(lvl_info, "enter: buffer='%s'", buffer);
    for (;;) {
        if (len < 4) {
            dbg(lvl_error, "'%s' too short", buffer);
            return ret;
        }
        if (buffer[len - 1] == '\r' || buffer[len - 1] == '\n') {
            buffer[--len] = '\0';
            if (buffer[len - 1] == '\r')
                buffer[--len] = '\0';
        } else
            break;
    }
    if (buffer[0] != '$') {
        dbg(lvl_error, "no leading $ in '%s'", buffer);
        return ret;
    }
    if (buffer[len - 3] != '*') {
        dbg(lvl_error, "no *XX in '%s'", buffer);
        return ret;
    }
    for (i = 1; i < len - 3; i++) {
        csum ^= (unsigned char)(buffer[i]);
    }
    if (!sscanf(buffer + len - 2, "%x", &bcsum) && priv->checksum_ignore != 2) {
        dbg(lvl_error, "no checksum in '%s'", buffer);
        return ret;
    }
    if (bcsum != csum && priv->checksum_ignore == 0) {
        dbg(lvl_error, "wrong checksum in '%s'", buffer);
        return ret;
    }

    if (!priv->nmea_data_buf || strlen(priv->nmea_data_buf) < 65536) {
        nmea_data_buf = g_strconcat(priv->nmea_data_buf ? priv->nmea_data_buf : "", buffer, "\n", NULL);
        g_free(priv->nmea_data_buf);
        priv->nmea_data_buf = nmea_data_buf;
    } else {
        dbg(lvl_error, "nmea buffer overflow, discarding '%s'", buffer);
    }
    i = 0;
    p = buffer;
    while (i < 31) {
        item[i++] = p;
        while (*p && *p != ',')
            p++;
        if (!*p)
            break;
        *p++ = '\0';
    }

    if (!strcmp(buffer + 3, "GST")) {
        /* Horizontal RMS from latitude and longitude standard deviations in metres. */
        priv->radius = 0;
        if (i >= 9 && strspn(item[1], "0123456789") == 6) {
            char *end_lat, *end_lng;
            double north = g_ascii_strtod(item[6], &end_lat);
            double east = g_ascii_strtod(item[7], &end_lng);
            if (end_lat != item[6] && !*end_lat && end_lng != item[7] && !*end_lng
                && north > 0 && north < 10000 && east > 0 && east < 10000) {
                priv->radius = sqrt(north * north + east * east);
                memcpy(priv->gst_time, item[1], 6);
                priv->gst_at = GetTickCount();
            }
        }
    }
    if (i >= 10 && !strncmp(&buffer[3], "GGA", 3)) {
        /*                                                           1 1111
           0      1          2         3 4          5 6 7  8   9     0 1234
           $GPGGA,184424.505,4924.2811,N,01107.8846,E,1,05,2.5,408.6,M,,,,0000*0C
           UTC of Fix[1],Latitude[2],N/S[3],Longitude[4],E/W[5],Quality(0=inv,1=gps,2=dgps)[6],Satelites used[7],
           HDOP[8],Altitude[9],"M"[10],height of geoid[11], "M"[12], time since dgps update[13], dgps ref station [14]
         */
        if (*item[2] && *item[3] && *item[4] && *item[5] && *item[6] >= '1' && *item[6] <= '8' && !item[6][1]) {
            lat = g_ascii_strtod(item[2], NULL);
            priv->geo.lat = floor(lat / 100);
            lat -= priv->geo.lat * 100;
            priv->geo.lat += lat / 60;

            if (!g_strcasecmp(item[3], "S"))
                priv->geo.lat = -priv->geo.lat;

            lng = g_ascii_strtod(item[4], NULL);
            priv->geo.lng = floor(lng / 100);
            lng -= priv->geo.lng * 100;
            priv->geo.lng += lng / 60;

            if (!g_strcasecmp(item[5], "W"))
                priv->geo.lng = -priv->geo.lng;

            if (priv->valid == attr_position_valid_invalid)
                ret = 1;
            vehicle_wince_valid_fix(priv);
            vehicle_wince_restart_fix_timeout(priv);

            if (*item[1] && strncmp(priv->fixtime, item[1], sizeof(priv->fixtime))) {
                ret = 1;
                strncpy(priv->fixtime, item[1], sizeof(priv->fixtime));
            }

            dbg(lvl_info, "latitude '%2.4f' longitude %2.4f", priv->geo.lat, priv->geo.lng);

        } else {
            if (priv->valid == attr_position_valid_valid)
                ret = 1;
            vehicle_wince_drop_fix(priv);
        }

        if (priv->valid == attr_position_valid_valid)
            priv->status = *item[6] - '0';
        priv->sats_used = priv->valid == attr_position_valid_valid ? atoi(item[7]) : 0;
        priv->hdop = priv->valid == attr_position_valid_valid ? g_ascii_strtod(item[8], NULL) : 0;
        if (*item[9])
            sscanf(item[9], "%lf", &priv->height);

        g_free(priv->nmea_data);
        priv->nmea_data = priv->nmea_data_buf;
        priv->nmea_data_buf = NULL;
    }
    if (!strncmp(&buffer[3], "VTG", 3)) {
        /* 0      1      2 34 5    6 7   8
           $GPVTG,143.58,T,,M,0.26,N,0.5,K*6A
           Course Over Ground Degrees True[1],"T"[2],Course Over Ground Degrees Magnetic[3],"M"[4],
           Speed in Knots[5],"N"[6],"Speed in KM/H"[7],"K"[8]
         */
        if (i >= 9 && *item[7] && (i < 10 || *item[9] != 'N')) {
            if (*item[1])
                priv->direction = g_ascii_strtod(item[1], NULL);
            priv->speed = g_ascii_strtod(item[7], NULL);
            dbg(lvl_info, "direction %lf, speed %2.1lf", priv->direction, priv->speed);
        }
    }
    if (!strncmp(&buffer[3], "RMC", 3)) {
        /*                                                           1     1
           0      1      2 3        4 5         6 7     8     9      0     1
           $GPRMC,123519,A,4807.038,N,01131.000,E,022.4,084.4,230394,003.1,W*6A
           Time[1],Active/Void[2],lat[3],N/S[4],long[5],W/E[6],speed in knots[7],track angle[8],date[9],
           magnetic variation[10],magnetic variation direction[11]
         */
        /* Some receivers retain coordinates and mode during a void epoch. */
        if (i >= 10 && *item[2] == 'A' && *item[3] && *item[4] && *item[5] && *item[6]) {
            priv->direction = g_ascii_strtod(item[8], NULL);
            priv->speed = g_ascii_strtod(item[7], NULL);
            priv->speed *= 1.852;
            sscanf(item[9], "%02d%02d%02d", &priv->fixday, &priv->fixmonth, &priv->fixyear);
            priv->fixyear += 2000;

            lat = g_ascii_strtod(item[3], NULL);
            priv->geo.lat = floor(lat / 100);
            lat -= priv->geo.lat * 100;
            priv->geo.lat += lat / 60;

            if (!g_ascii_strcasecmp(item[4], "S"))
                priv->geo.lat = -priv->geo.lat;

            lng = g_ascii_strtod(item[5], NULL);
            priv->geo.lng = floor(lng / 100);
            lng -= priv->geo.lng * 100;
            priv->geo.lng += lng / 60;

            if (!g_ascii_strcasecmp(item[6], "W"))
                priv->geo.lng = -priv->geo.lng;

            if (priv->valid == attr_position_valid_invalid)
                ret = 1;
            vehicle_wince_valid_fix(priv);
            vehicle_wince_restart_fix_timeout(priv);

            if (*item[1] && strncmp(priv->fixtime, item[1], sizeof(priv->fixtime))) {
                /* Wait for GGA measurements from this fix. */
                priv->sats_used = 0;
                priv->hdop = 0;
                ret = 1;
                strncpy(priv->fixtime, item[1], sizeof(priv->fixtime));
            }

            dbg(lvl_info, "latitude '%2.4f' longitude %2.4f", priv->geo.lat, priv->geo.lng);

        } else {
            if (priv->valid == attr_position_valid_valid)
                ret = 1;
            vehicle_wince_drop_fix(priv);
        }
    }
    if ((!strcmp(buffer, "$GPGSV") || !strcmp(buffer, "$GNGSV")) && i >= 4) {
        /*
                0 GSV	   Satellites in view
                1 2 	   Number of sentences for full data
                2 1 	   sentence 1 of 2
                3 08	   Number of satellites in view

                4 01	   Satellite PRN number
                5 40	   Elevation, degrees
                6 083	   Azimuth, degrees
                7 46	   SNR - higher is better
                           for up to 4 satellites per sentence
                *75	   the checksum data, always begins with *
        */
        /* A receiver can restart a multipart report after a gap. */
        int part = atoi(item[2]), total = atoi(item[1]), visible = atoi(item[3]);
        if (part == 1) {
            priv->next_count = 0;
            priv->next_part = 1;
            priv->next_total = total;
            priv->next_visible = visible;
            priv->next_talker = buffer[2];
        }
        if (part < 1 || part > total || total > 9 || part != priv->next_part || total != priv->next_total
            || visible != priv->next_visible || visible < 0 || visible > total * 4 || buffer[2] != priv->next_talker) {
            priv->next_part = priv->next_count = 0;
            return ret;
        }
        priv->next_part++;
        j = 4;
        while (j + 4 <= i && priv->next_count < (int)G_N_ELEMENTS(priv->next)) {
            int prn = atoi(item[j]);
            if (prn < 1 || prn > 999 || priv->next_count >= visible) {
                j += 4;
                continue;
            }
            struct gps_sat *sat = &priv->next[priv->next_count++];
            sat->prn = prn;
            sat->elevation = atoi(item[j + 1]);
            sat->azimuth = atoi(item[j + 2]);
            const char *snr = item[j + 3];
            size_t digits = strspn(snr, "0123456789");
            sat->snr = digits && digits <= 2 && (!snr[digits] || snr[digits] == '*') ? atoi(snr) : 0;
            j += 4;
        }
        if (part == total) {
            priv->next_part = 0;
            priv->last_view = GetTickCount();
            priv->sats_visible = visible;
            priv->sats_signal = 0;
            for (i = 0; i < priv->next_count; i++) {
                priv->current[i] = priv->next[i];
                if (priv->current[i].snr > 0 && priv->current[i].snr <= 99)
                    priv->sats_signal++;
            }
            priv->current_count = priv->next_count;
            priv->next_count = 0;
        }
    }
    if (!strncmp(&buffer[3], "ZDA", 3)) {
        /*
                0        1        2  3  4    5  6
                $GPZDA,hhmmss.ss,dd,mm,yyyy,xx,yy*CC
                        hhmmss    HrMinSec(UTC)
                        dd,mm,yyy Day,Month,Year
                        xx        local zone hours -13..13
                        yy        local zone minutes 0..59
        */
        if (item[1] && item[2] && item[3] && item[4]) {
            strncpy(priv->fixtime, item[1], strlen(priv->fixtime));
            priv->fixday = atoi(item[2]);
            priv->fixmonth = atoi(item[3]);
            priv->fixyear = atoi(item[4]);
        }
    }
    if (!strncmp(buffer, "$IISMD", 6)) {
        /*
                0      1   2     3      4
                $IISMD,dir,press,height,temp*CC"
                        dir 	  Direction (0-359)
                        press	  Pressure (hpa, i.e. 1032)
                        height    Barometric height above ground (meter)
                        temp      Temperature (Degree Celsius)
        */
        if (item[1]) {
            priv->magnetic_direction = g_ascii_strtod(item[1], NULL);
            dbg(lvl_debug, "magnetic %d", priv->magnetic_direction);
        }
    }
    return ret;
}

static void vehicle_wince_io(struct vehicle_priv *priv) {
    int size, rc = 0;
    char *str, *tok;

    dbg(lvl_debug, "vehicle_file_io : enter");

    size = read_win32(priv);

    if (size <= 0) {
        if (priv->file_type == file_type_device)
            return;
        switch (priv->on_eof) {
        case 0:
            vehicle_wince_close(priv);
            vehicle_wince_open(priv);
            break;
        case 1:
            vehicle_wince_disable_watch(priv);
            break;
        case 2:
            exit(0);
            break;
        }
        return;
    }
    priv->buffer_pos += size;
    priv->buffer[priv->buffer_pos] = '\0';
    dbg(lvl_debug, "size=%d pos=%d buffer='%s'", size, priv->buffer_pos, priv->buffer);
    str = priv->buffer;
    while ((tok = strchr(str, '\n'))) {
        *tok++ = '\0';
        dbg(lvl_debug, "line='%s'", str);
        rc += vehicle_wince_parse(priv, str);
        str = tok;
        if (priv->file_type == file_type_file && rc)
            break;
    }

    if (str != priv->buffer) {
        size = priv->buffer + priv->buffer_pos - str;
        memmove(priv->buffer, str, size + 1);
        priv->buffer_pos = size;
        dbg(lvl_info, "now pos=%d buffer='%s'", priv->buffer_pos, priv->buffer);
    } else if (priv->buffer_pos == buffer_size - 1) {
        dbg(lvl_error, "Overflow. Most likely wrong baud rate or no nmea protocol\n");
        priv->buffer_pos = 0;
    }
    if (rc) {
        pocket_bench("gps_fix", 0);
        callback_list_call_attr_0(priv->cbl, attr_position_coord_geo);
    }
}

static void vehicle_wince_enable_watch(struct vehicle_priv *priv) {
    dbg(lvl_debug, "enter");
    vehicle_wince_disable_watch(priv);
    priv->search_since = GetTickCount();
    priv->is_running = 1;

    priv->link = POCKET_OPENING;
    InitializeCriticalSection(&priv->lock);
    priv->m_hGPSThread = CreateThread(NULL, 0, wince_reader_thread, priv, 0, &priv->m_dwGPSThread);

    if (!priv->m_hGPSThread) {
        priv->is_running = 0;
        DeleteCriticalSection(&priv->lock);
        MessageBox(NULL, TEXT("Can not create GPS reader thread"), TEXT(""), MB_APPLMODAL | MB_OK);
    }
}

static void vehicle_wince_disable_watch(struct vehicle_priv *priv) {
    priv->is_running = 0;
    if (priv->m_hGPSThread) {
        /* Some Bluetooth drivers block inside CreateFile until the picker closes. */
        if (WaitForSingleObject(priv->m_hGPSThread, 1500) != WAIT_OBJECT_0)
            TerminateThread(priv->m_hGPSThread, -1);
        CloseHandle(priv->m_hGPSThread);
        priv->m_hGPSThread = NULL;
        release_device(priv);
        DeleteCriticalSection(&priv->lock);
    }
}

/**
 * @brief Frees the wince_vehicle
 *
 * @param priv vehicle_priv structure for the vehicle
 */
static void vehicle_wince_destroy(struct vehicle_priv *priv) {
    vehicle_wince_disable_watch(priv);
    vehicle_wince_close(priv);
    if (priv->ev_fix_timeout)
        event_remove_timeout(priv->ev_fix_timeout);
    callback_destroy(priv->cb_fix_timeout);
    if (priv->has_data) {
        /* A queued window message still owns the callback list. */
        callback_list_remove_destroy(priv->priv_cbl, priv->cb_io);
        callback_list_add(priv->priv_cbl, callback_new_1(callback_cast(callback_list_destroy), priv->priv_cbl));
    } else
        callback_list_destroy(priv->priv_cbl);
    g_free(priv->nmea_data_buf);
    g_free(priv->nmea_data);
    if (priv->BthSetMode) {
        (void)priv->BthSetMode(0);
        FreeLibrary(priv->hBthDll);
    }
    if (priv->source)
        g_free(priv->source);
    if (priv->buffer)
        g_free(priv->buffer);
    if (priv->read_buffer)
        g_free(priv->read_buffer);
    attr_list_free(priv->attrs);
    g_free(priv);
}

/**
 * @brief Retrieves a vehicle attribute.
 *
 * @param priv vehicle_priv structure for the vehicle
 * @param type The attribute type to retrieve
 * @param attr Points to an attr structure that will receive the attribute data
 *
 * @return True for success, false for failure
 */
static int vehicle_wince_position_attr_get(struct vehicle_priv *priv, enum attr_type type, struct attr *attr) {
    switch (type) {
    case attr_position_serial_link:
        if (priv->file_type != file_type_device || !priv->m_hGPSThread)
            return 0;
        g_mutex_lock(&priv->lock);
        attr->u.num = priv->link;
        if (priv->link == POCKET_RECEIVING && GetTickCount() - priv->last_read >= 10000)
            attr->u.num = POCKET_WAITING;
        g_mutex_unlock(&priv->lock);
        break;
    case attr_position_fix_type:
        attr->u.num = priv->status;
        break;
    case attr_position_height:
        attr->u.numd = &priv->height;
        break;
    case attr_position_speed:
        attr->u.numd = &priv->speed;
        break;
    case attr_position_direction:
        attr->u.numd = &priv->direction;
        break;
    case attr_position_magnetic_direction:
        attr->u.num = priv->magnetic_direction;
        break;
    case attr_position_acquisition_time:
        if (priv->file_type != file_type_device || !priv->m_hGPSThread)
            return 0;
        attr->u.num = (priv->valid == attr_position_valid_valid ? priv->first_fix_ms
                                                               : GetTickCount() - priv->search_since) / 1000;
        break;
    case attr_position_radius:
        if (!vehicle_wince_has_error_estimate(priv))
            return 0;
        attr->u.numd = &priv->radius;
        break;
    case attr_position_hdop:
        attr->u.numd = &priv->hdop;
        break;
    case attr_position_qual:
        attr->u.num = GetTickCount() - priv->last_view < 15000 ? priv->sats_visible : 0;
        break;
    case attr_position_sats_signal:
        attr->u.num = GetTickCount() - priv->last_view < 15000 ? priv->sats_signal : 0;
        break;
    case attr_position_sats_used:
        attr->u.num = priv->sats_used;
        break;
    case attr_position_coord_geo:
        attr->u.coord_geo = &priv->geo;
        break;
    case attr_position_nmea:
        attr->u.str = priv->nmea_data;
        if (!attr->u.str)
            return 0;
        break;
    case attr_position_time_iso8601:
        if (!priv->fixyear || !priv->fixtime[0])
            return 0;
        sprintf(priv->fixiso8601, "%04d-%02d-%02dT%.2s:%.2s:%sZ", priv->fixyear, priv->fixmonth, priv->fixday,
                priv->fixtime, (priv->fixtime + 2), (priv->fixtime + 4));
        attr->u.str = priv->fixiso8601;
        break;
    case attr_position_sat_item:
        dbg(lvl_debug, "at here");
        priv->sat_item.id_lo++;
        if (priv->sat_item.id_lo > priv->current_count) {
            priv->sat_item.id_lo = 0;
            return 0;
        }
        attr->u.item = &priv->sat_item;
        break;
    case attr_position_valid:
        attr->u.num = priv->valid;
        break;
    default:
        return 0;
    }
    if (type != attr_position_sat_item)
        priv->sat_item.id_lo = 0;
    attr->type = type;
    return 1;
}

static int vehicle_wince_sat_attr_get(void *priv_data, enum attr_type type, struct attr *attr) {
    struct vehicle_priv *priv = priv_data;
    struct gps_sat *sat;

    if (priv->sat_item.id_lo < 1)
        return 0;
    if (priv->sat_item.id_lo > priv->current_count)
        return 0;
    sat = &priv->current[priv->sat_item.id_lo - 1];
    switch (type) {
    case attr_sat_prn:
        attr->u.num = sat->prn;
        break;
    case attr_sat_elevation:
        attr->u.num = sat->elevation;
        break;
    case attr_sat_azimuth:
        attr->u.num = sat->azimuth;
        break;
    case attr_sat_snr:
        attr->u.num = sat->snr;
        break;
    default:
        return 0;
    }
    attr->type = type;
    return 1;
}

static struct item_methods vehicle_wince_sat_methods = {
    .item_coord_rewind = NULL,
    .item_coord_get = NULL,
    .item_attr_rewind = NULL,
    .item_attr_get = vehicle_wince_sat_attr_get,
    .item_coord_is_node = NULL,
    .item_attr_set = NULL,
    .item_coord_set = NULL,
    .item_type_set = NULL,
};

static int vehicle_wince_set_attr(struct vehicle_priv *priv, struct attr *attr) {
    if (attr->type == attr_source) {
        int port = vehicle_gps_port(attr->u.str);
        if (port < 0 || priv->file_type != file_type_device || !priv->m_hGPSThread)
            return 0;
        g_mutex_lock(&priv->lock);
        priv->pending_port = port + 1;
        g_mutex_unlock(&priv->lock);
        return 1;
    }
    if (attr->type != attr_serial_reconnect)
        return 1;
    if (priv->file_type != file_type_device || !priv->m_hGPSThread)
        return 0;
    /* Only the reader closes the port. Never interrupt a pending device picker. */
    g_mutex_lock(&priv->lock);
    if (priv->link == POCKET_RECEIVING || priv->link == POCKET_WAITING)
        priv->reconnect = 1;
    g_mutex_unlock(&priv->lock);
    return 2;
}

struct vehicle_methods vehicle_wince_methods = {
    vehicle_wince_destroy,
    vehicle_wince_position_attr_get,
    vehicle_wince_set_attr,
};

/**
 * @brief Creates a new wince_vehicle
 *
 * @param meth ?
 * @param cbl ?
 * @param attrs ?
 *
 * @return vehicle_priv
 */
static struct vehicle_priv *vehicle_wince_new(struct vehicle_methods *meth, struct callback_list *cbl,
                                              struct attr **attrs) {
    struct vehicle_priv *ret;
    struct attr *source;
    struct attr *time;
    struct attr *on_eof;
    struct attr *baudrate;
    struct attr *checksum_ignore;
    struct attr *handle_bluetooth;
    char *cp;

    dbg(lvl_debug, "enter");
    source = attr_search(attrs, attr_source);
    ret = g_new0(struct vehicle_priv, 1);
    ret->fd = -1;
    ret->cbl = cbl;

    ret->file_type = file_type_device;
    cp = strchr(source->u.str, ':');
    if (cp) {
        if (strncmp(source->u.str, "file", 4) == 0)
            ret->file_type = file_type_file;
        cp++;
    } else
        cp = source->u.str;
    ret->source = g_strdup(cp);
    ret->buffer = g_malloc(buffer_size);
    ret->time = 1000;
    ret->baudrate = 0;  // do not change the rate if not configured
    ret->fixtime[0] = '\0';
    ret->ev_fix_timeout = NULL;

    time = attr_search(attrs, attr_time);
    if (time)
        ret->time = time->u.num;
    baudrate = attr_search(attrs, attr_baudrate);
    if (baudrate) {
        ret->baudrate = baudrate->u.num;
    }
    checksum_ignore = attr_search(attrs, attr_checksum_ignore);
    if (checksum_ignore)
        ret->checksum_ignore = checksum_ignore->u.num;
    ret->attrs = attr_list_dup(attrs);
    on_eof = attr_search(attrs, attr_on_eof);
    if (on_eof && !g_strcasecmp(on_eof->u.str, "stop"))
        ret->on_eof = 1;
    if (on_eof && !g_strcasecmp(on_eof->u.str, "exit"))
        ret->on_eof = 2;
    dbg(lvl_debug, "on_eof=%d", ret->on_eof);
    *meth = vehicle_wince_methods;
    ret->priv_cbl = callback_list_new();
    ret->cb_io = callback_new_1(callback_cast(vehicle_wince_io), ret);
    callback_list_add(ret->priv_cbl, ret->cb_io);
    ret->cb_fix_timeout = callback_new_1(callback_cast(vehicle_wince_fix_timeout_cb), ret);
    ret->sat_item.type = type_position_sat;
    ret->sat_item.id_hi = ret->sat_item.id_lo = 0;
    ret->sat_item.priv_data = ret;
    ret->sat_item.meth = &vehicle_wince_sat_methods;

    ret->read_buffer = g_malloc(buffer_size);

    handle_bluetooth = attr_search(attrs, attr_bluetooth);
    if (handle_bluetooth && handle_bluetooth->u.num == 1)
        initBth(ret);

    int port = vehicle_gps_port(source->u.str);
    ret->early = port >= 0 && !(handle_bluetooth && handle_bluetooth->u.num) && vehicle_gps_early(port);
    if (vehicle_wince_open(ret)) {
        vehicle_wince_enable_watch(ret);
        return ret;
    }
    dbg(lvl_error, "Failed to open '%s'", ret->source);
    vehicle_wince_destroy(ret);
    return NULL;
}

/**
 * @brief Registers the vehicle_wince plugin
 */
void plugin_init(void) {
    dbg(lvl_debug, "enter");
    plugin_register_category_vehicle("wince", vehicle_wince_new);
    plugin_register_category_vehicle("file", vehicle_wince_new);
}
