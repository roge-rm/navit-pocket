/*
 * Navit, a modular navigation system.
 * Copyright (C) 2005-2011 Navit Team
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
#include "debug.h"
#include "file.h"
#include "fileformat.pb-c.h"
#include "linguistics.h"
#include "maptool.h"
#include "osmformat.pb-c.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <zlib.h>

static double latlon_scale = 10000000.0;

/* Maximum length of a BlobHeader, see
 * http://wiki.openstreetmap.org/wiki/PBF_Format */
#define MAX_HEADER_LENGTH 1024 * 64
/* Maximum length of a Blob */
#define MAX_BLOB_LENGTH 1024 * 1024 * 32

static OSMPBF__BlobHeader *read_header(FILE *f, int *eof) {
    unsigned char buffer[MAX_HEADER_LENGTH], lenb[4];
    size_t read = fread(lenb, 1, sizeof(lenb), f);
    guint32 len;

    *eof = read == 0 && feof(f) && !ferror(f);
    if (read != sizeof(lenb))
        return NULL;
    len = ((guint32)lenb[0] << 24) | ((guint32)lenb[1] << 16) | ((guint32)lenb[2] << 8) | lenb[3];
    if (len == 0 || len > MAX_HEADER_LENGTH || fread(buffer, 1, len, f) != len)
        return NULL;
    return osmpbf__blob_header__unpack(NULL, len, buffer);
}

static OSMPBF__Blob *read_blob(OSMPBF__BlobHeader *header, FILE *f, unsigned char *buffer) {
    int len = header->datasize;
    if (len <= 0 || len > MAX_BLOB_LENGTH || fread(buffer, 1, len, f) != (size_t)len)
        return NULL;
    return osmpbf__blob__unpack(NULL, len, buffer);
}

static unsigned char *uncompress_blob(OSMPBF__Blob *blob) {
    unsigned char *ret;
    int zerr;
    z_stream strm;

    if (!blob || blob->raw_size <= 0 || blob->raw_size > MAX_BLOB_LENGTH || !blob->has_zlib_data)
        return NULL;
    ret = g_malloc(blob->raw_size);
    strm.zalloc = Z_NULL;
    strm.zfree = Z_NULL;
    strm.opaque = Z_NULL;
    strm.avail_in = blob->zlib_data.len;
    strm.next_in = blob->zlib_data.data;
    strm.avail_out = blob->raw_size;
    strm.next_out = ret;
    zerr = inflateInit(&strm);
    if (zerr != Z_OK) {
        g_free(ret);
        return NULL;
    }
    zerr = inflate(&strm, Z_NO_FLUSH);
    inflateEnd(&strm);
    if (zerr != Z_STREAM_END || strm.total_out != (size_t)blob->raw_size || strm.avail_in != 0) {
        g_free(ret);
        return NULL;
    }
    return ret;
}

static int get_string(char *buffer, int buffer_size, OSMPBF__PrimitiveBlock *primitive_block, int id, int escape) {
    int len = primitive_block->stringtable->s[id].len;
    char *data = (char *)primitive_block->stringtable->s[id].data;
    if (primitive_block->stringtable->s[id].len >= buffer_size) {
        buffer[0] = '\0';
        return 0;
    }
    if (escape) {
        int i;
        char *p = buffer;
        for (i = 0; i < len; i++) {
            switch (data[i]) {
            case '\t':
            case '\r':
            case '\n':
            case '>':
            case '<':
            case '\'':
            case '"':
            case '&':
                sprintf(p, "&#%d;", data[i]);
                p += strlen(p);
                break;
            default:
                *p++ = data[i];
            }
        }
        *p++ = '\0';
        return 1;
    } else {
        strncpy(buffer, data, len);
        buffer[len] = '\0';
        return 1;
    }
}

static int process_osmheader(OSMPBF__Blob *blob, unsigned char *data) {
    OSMPBF__HeaderBlock *header_block;
    header_block = osmpbf__header_block__unpack(NULL, blob->raw_size, data);
    if (!header_block)
        return 0;
    osmpbf__header_block__free_unpacked(header_block, NULL);
    return 1;
}

#if 0

static void process_user(OSMPBF__PrimitiveBlock *primitive_block, int user_sid, int uid, int swap) {
    char userbuff[1024];
    get_string(userbuff, sizeof(userbuff), primitive_block, user_sid, 1);
    if (userbuff[0] && uid != -1) {
        if (swap)
            printf(" uid=\"%d\" user=\"%s\"",uid,userbuff);
        else
            printf(" user=\"%s\" uid=\"%d\"",userbuff,uid);
    }
}

static void process_timestamp(long long timestamp) {
    time_t ts;
    struct tm *tm;
    char tsbuff[1024];
    ts=timestamp;
    tm=gmtime(&ts);
    strftime(tsbuff, sizeof(tsbuff), "%Y-%m-%dT%H:%M:%SZ", tm);
    printf(" timestamp=\"%s\"",tsbuff);
}

#endif

static void process_tag(OSMPBF__PrimitiveBlock *primitive_block, int key, int val) {
    char keybuff[1024];
    char valbuff[1024];
    get_string(keybuff, sizeof(keybuff), primitive_block, key, 0);
    get_string(valbuff, sizeof(valbuff), primitive_block, val, 0);
    osm_add_tag(keybuff, valbuff);
}

static void process_dense(OSMPBF__PrimitiveBlock *primitive_block, OSMPBF__DenseNodes *dense, struct maptool_osm *osm) {
    int i, j = 0, has_tags;
    long long id = 0, lat = 0, lon = 0;

    if (!dense)
        return;

    for (i = 0; i < dense->n_id; i++) {
        id += dense->id[i];
        lat += dense->lat[i];
        lon += dense->lon[i];
        has_tags = dense->keys_vals && dense->keys_vals[j];
        osm_add_node(id, lat / latlon_scale, lon / latlon_scale);
        if (has_tags) {
            while (dense->keys_vals[j]) {
                process_tag(primitive_block, dense->keys_vals[j], dense->keys_vals[j + 1]);
                j += 2;
            }
        }
        osm_end_node(osm);
        j++;
    }
}

#if 0
static void process_info(OSMPBF__PrimitiveBlock *primitive_block, OSMPBF__Info *info) {
    printf(" version=\"%d\" changeset=\"%Ld\"",info->version,info->changeset);
    process_user(primitive_block, info->user_sid, info->uid, 1);
    process_timestamp(info->timestamp);
}
#endif

static void process_way(OSMPBF__PrimitiveBlock *primitive_block, OSMPBF__Way *way, struct maptool_osm *osm) {
    int i;
    long long ref = 0;

    osm_add_way(way->id);
    for (i = 0; i < way->n_refs; i++) {
        ref += way->refs[i];
        osm_add_nd(ref);
    }
    for (i = 0; i < way->n_keys; i++)
        process_tag(primitive_block, way->keys[i], way->vals[i]);
    osm_end_way(osm);
}

static void process_relation(OSMPBF__PrimitiveBlock *primitive_block, OSMPBF__Relation *relation,
                             struct maptool_osm *osm) {
    int i;
    long long ref = 0;
    char rolebuff[1024];

    osm_add_relation(relation->id);
    for (i = 0; i < relation->n_roles_sid; i++) {
        ref += relation->memids[i];
        get_string(rolebuff, sizeof(rolebuff), primitive_block, relation->roles_sid[i], 1);
        osm_add_member(relation->types[i] + 1, ref, rolebuff);
    }
    for (i = 0; i < relation->n_keys; i++)
        process_tag(primitive_block, relation->keys[i], relation->vals[i]);
    osm_end_relation(osm);
}

static int process_osmdata(OSMPBF__Blob *blob, unsigned char *data, struct maptool_osm *osm) {
    int i, j;
    OSMPBF__PrimitiveBlock *primitive_block;
    primitive_block = osmpbf__primitive_block__unpack(NULL, blob->raw_size, data);
    if (!primitive_block)
        return 0;
    for (i = 0; i < primitive_block->n_primitivegroup; i++) {
        OSMPBF__PrimitiveGroup *primitive_group = primitive_block->primitivegroup[i];
        process_dense(primitive_block, primitive_group->dense, osm);
        for (j = 0; j < primitive_group->n_ways; j++)
            process_way(primitive_block, primitive_group->ways[j], osm);
        for (j = 0; j < primitive_group->n_relations; j++)
            process_relation(primitive_block, primitive_group->relations[j], osm);
    }
    osmpbf__primitive_block__free_unpacked(primitive_block, NULL);
    return 1;
}

int map_collect_data_osm_protobuf(FILE *in, struct maptool_osm *osm) {
    OSMPBF__BlobHeader *header;
    unsigned char *buffer = g_malloc(MAX_BLOB_LENGTH);
    int eof, ok = 1;

    while ((header = read_header(in, &eof))) {
        OSMPBF__Blob *blob = read_blob(header, in, buffer);
        unsigned char *data = uncompress_blob(blob);

        if (!data)
            ok = 0;
        else if (!g_strcmp0(header->type, "OSMHeader"))
            ok = process_osmheader(blob, data);
        else if (!g_strcmp0(header->type, "OSMData"))
            ok = process_osmdata(blob, data, osm);

        g_free(data);
        if (blob)
            osmpbf__blob__free_unpacked(blob, NULL);
        osmpbf__blob_header__free_unpacked(header, NULL);
        if (!ok)
            break;
    }
    g_free(buffer);
    return ok && eof;
}
