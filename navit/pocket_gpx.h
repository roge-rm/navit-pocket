/* Stream GPX track and route points without loading the track into RAM. */
#ifndef NAVIT_POCKET_GPX_H
#define NAVIT_POCKET_GPX_H
#include <stdio.h>
#include <string.h>

#define POCKET_GPX_START "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\r\n" \
    "<gpx version=\"1.1\" creator=\"Navit Pocket\" xmlns=\"http://www.topografix.com/GPX/1/1\"><trk><trkseg>\r\n"
#define POCKET_GPX_END "</trkseg></trk></gpx>\r\n"

static int pocket_gpx_write(FILE *file, double lat, double lon, const char *utc, int gap) {
    /* Leave a complete document between fixes, even if the app is suspended. */
    return !fseek(file, -(long)strlen(POCKET_GPX_END), SEEK_END)
        && fprintf(file, "%s<trkpt lat=\"%.7f\" lon=\"%.7f\"><time>%s</time></trkpt>\r\n" POCKET_GPX_END,
                   gap ? "</trkseg><trkseg>\r\n" : "", lat, lon, utc) > 0 && !fflush(file);
}

static int pocket_gpx_coord(char *value, double limit, double *out) {
    int decimal = 0, digits = 0;
    double scale = 1, number = 0;
    int negative = *value == '-';
    if (*value == '-' || *value == '+')
        value++;
    for (; *value; value++) {
        if (*value == '.' && !decimal) {
            decimal = 1;
            continue;
        }
        if (*value < '0' || *value > '9')
            return 0;
        digits++;
        if (decimal)
            scale *= 0.1;
        number = (decimal ? number : number * 10) + (*value - '0') * scale;
    }
    *out = negative ? -number : number;
    return digits && number <= limit;
}

static int pocket_gpx_point(char *attrs, double *lat, double *lon) {
    int found = 0;
    while (*attrs) {
        char *key, *end;
        attrs += strspn(attrs, " \t\r\n");
        if (!*attrs || *attrs == '/')
            break;
        key = attrs;
        attrs += strcspn(attrs, "= \t\r\n");
        if (!*attrs)
            return 0;
        end = attrs;
        attrs += strspn(attrs, " \t\r\n");
        if (*attrs != '=')
            return 0;
        *end = 0;
        attrs++;
        attrs += strspn(attrs, " \t\r\n");
        if (*attrs != '"' && *attrs != 39)
            return 0;
        end = strchr(attrs + 1, *attrs);
        if (!end)
            return 0;
        *end = 0;
        if (!strcmp(key, "lat")) {
            if ((found & 1) || !pocket_gpx_coord(attrs + 1, 85.051128, lat))
                return 0;
            found |= 1;
        } else if (!strcmp(key, "lon")) {
            if ((found & 2) || !pocket_gpx_coord(attrs + 1, 180, lon))
                return 0;
            found |= 2;
        }
        attrs = end + 1;
    }
    return found == 3;
}

/* 1 point, 0 end, -1 unreadable or malformed. Limit work per timer tick. */
static int pocket_gpx_next(FILE *file, double *lat, double *lon, int *segment) {
    char tag[1024];
    int c, size, quote, budget = 262144;
    *segment = 0;
    while (budget-- > 0) {
        char *name, *attrs;
        c = fgetc(file);
        if (c == EOF)
            return ferror(file) ? -1 : 0;
        if (c != '<')
            continue;
        quote = size = 0;
        while (budget-- > 0 && (c = fgetc(file)) != EOF) {
            if (size == sizeof(tag)-1 || !c)
                return -1;
            if (!quote && c == '>' &&
                !(size >= 3 && !memcmp(tag, "!--", 3) && memcmp(tag+size-2, "--", 2)) &&
                !(size >= 8 && !memcmp(tag, "![CDATA[", 8) && memcmp(tag+size-2, "]]", 2)))
                break;
            if ((!size || tag[0] != '!') && (c == '"' || c == 39)) {
                if (!quote)
                    quote = c;
                else if (quote == c)
                    quote = 0;
            }
            tag[size++] = c;
        }
        if (c != '>' || budget <= 0)
            return -1;
        tag[size] = 0;
        if (*tag == '!' || *tag == '?' || *tag == '/')
            continue;
        attrs = tag + strcspn(tag, " \r\n\t/");
        if (*attrs)
            *attrs++ = 0;
        name = strrchr(tag, ':');
        name = name ? name + 1 : tag;
        if (!strcmp(name, "trkseg") || !strcmp(name, "rte"))
            *segment = 1;
        if (!strcmp(name, "trkpt") || !strcmp(name, "rtept"))
            return pocket_gpx_point(attrs, lat, lon) ? 1 : -1;
    }
    return -1;
}
#endif
