/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "forge_pack.h"

enum { HEADER = 16, ENTRY = 16, SCENE_HEAD = 16, VERSION = 1 };

static uint16_t u16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static uint32_t u32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

uint32_t forge_crc32(const uint8_t *p, uint32_t len)
{
    uint32_t crc = 0xFFFFFFFFu, i;
    int bit;
    for (i = 0; i < len; i++) {
        crc ^= p[i];
        for (bit = 0; bit < 8; bit++)
            crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}

static int entry(const forge_pack *p, int index, forge_asset *a)
{
    const uint8_t *e;
    if (index < 0 || index >= p->count)
        return 0;
    e = p->data + HEADER + ENTRY * index;
    a->type = e[0];
    a->w = u16(e + 2);
    a->h = u16(e + 4);
    a->size = u32(e + 12);
    a->data = p->data + u32(e + 8);
    return 1;
}

int forge_pack_asset(const forge_pack *p, int index, forge_asset *a)
{
    return entry(p, index, a);
}

static int is_type(const forge_pack *p, int index, int type)
{
    forge_asset a;
    return entry(p, index, &a) && a.type == type;
}

static uint32_t picture_size(int type, uint32_t w, uint32_t h)
{
    if (type == FORGE_ASSET_FIGURE) return 2 * ((w + 7) / 8) * h;
    if (type == FORGE_ASSET_SCENE) return ((w + 3) / 4) * h;
    return 0;
}

/* Walks one scene's boxes; returns the byte after them, or 0 if they run past end. */
static const uint8_t *skip_boxes(const uint8_t *q, const uint8_t *end, int boxes)
{
    int b, l;
    for (b = 0; b < boxes; b++) {
        int lines;
        if (q >= end) return 0;
        lines = *q++;
        if (lines < 1 || lines > 2) return 0;
        for (l = 0; l < lines; l++) {
            int len, i;
            if (q >= end) return 0;
            len = *q++;
            if (len < 1 || len > FORGE_MAX_LINE || q + len > end) return 0;
            for (i = 0; i < len; i++)
                if (q[i] < 32 || q[i] > 126) return 0;
            q += len;
        }
    }
    return q;
}

static int check_script(const forge_pack *p)
{
    forge_asset s;
    int n, i;
    if (!entry(p, p->script, &s) || s.size < 1)
        return 0;
    n = s.data[0];
    if (s.size < 1u + 2u * (uint32_t)n)
        return 0;
    for (i = 0; i < n; i++) {
        forge_scene sc;
        if (!forge_pack_scene(p, i, &sc))
            return 0;
        if (!is_type(p, sc.art, FORGE_ASSET_SCENE))
            return 0;
        if (sc.figure != FORGE_NONE && !is_type(p, sc.figure, FORGE_ASSET_FIGURE))
            return 0;
        if (!skip_boxes(sc.box_data, sc.end, sc.boxes))
            return 0;
    }
    return 1;
}

static int check_flight(const forge_pack *p)
{
    forge_asset f;
    forge_flight fl;
    int scenes = forge_pack_scene_count(p), i;
    if (!entry(p, p->flight, &f) || f.size < 4 || !forge_pack_flight(p, &fl))
        return 0;
    if (f.size != 4u + 4u * fl.fights || fl.opening >= scenes || fl.ending >= scenes)
        return 0;
    if (fl.portrait != FORGE_NONE && !is_type(p, fl.portrait, FORGE_ASSET_FIGURE))
        return 0;
    for (i = 0; i < fl.fights; i++) {
        forge_fight_assets a;
        forge_pack_fight(p, i, &a);
        if (a.intro >= scenes || !is_type(p, a.enemy, FORGE_ASSET_FIGURE)
            || !is_type(p, a.background, FORGE_ASSET_SCENE))
            return 0;
    }
    return 1;
}

int forge_pack_open(forge_pack *p, const uint8_t *data, uint32_t size)
{
    uint32_t dir_end;
    int i;

    p->data = data;
    p->size = size;
    p->count = 0;
    p->script = p->flight = -1;
    if (size < HEADER || data[0] != 'F' || data[1] != 'M' || data[2] != 'P' || data[3] != 'K')
        return FORGE_PACK_BAD_MAGIC;
    if (data[4] != VERSION)
        return FORGE_PACK_BAD_VERSION;
    if (u32(data + 8) != size)
        return FORGE_PACK_BAD_SIZE;
    if (forge_crc32(data + HEADER, size - HEADER) != u32(data + 12))
        return FORGE_PACK_BAD_CRC;

    p->count = u16(data + 6);
    dir_end = HEADER + (uint32_t)ENTRY * p->count;
    if (dir_end > size)
        return FORGE_PACK_BAD_SIZE;
    for (i = 0; i < p->count; i++) {
        forge_asset a;
        uint32_t off;
        entry(p, i, &a);
        off = (uint32_t)(a.data - data);
        if (off < dir_end || off > size || a.size > size - off)
            return FORGE_PACK_BAD_ENTRY;
        if (a.type == FORGE_ASSET_FIGURE || a.type == FORGE_ASSET_SCENE) {
            if (a.w == 0 || a.h == 0 || a.size != picture_size(a.type, a.w, a.h))
                return FORGE_PACK_BAD_ENTRY;
        } else if (a.type == FORGE_ASSET_SCRIPT) {
            if (p->script >= 0) return FORGE_PACK_BAD_ENTRY;
            p->script = i;
        } else if (a.type == FORGE_ASSET_FLIGHT) {
            if (p->flight >= 0) return FORGE_PACK_BAD_ENTRY;
            p->flight = i;
        } else {
            return FORGE_PACK_BAD_ENTRY;
        }
    }
    if (!check_script(p))
        return FORGE_PACK_BAD_SCRIPT;
    if (!check_flight(p))
        return FORGE_PACK_BAD_FLIGHT;
    return FORGE_PACK_OK;
}

int forge_pack_flight(const forge_pack *p, forge_flight *f)
{
    forge_asset a;
    if (!entry(p, p->flight, &a) || a.size < 4)
        return 0;
    f->opening = a.data[0];
    f->ending = a.data[1];
    f->portrait = a.data[2];
    f->fights = a.data[3];
    return 1;
}

int forge_pack_fight(const forge_pack *p, int fight, forge_fight_assets *out)
{
    forge_asset a;
    const uint8_t *q;
    if (!entry(p, p->flight, &a) || a.size < 4 || fight < 0 || fight >= a.data[3])
        return 0;
    q = a.data + 4 + 4 * fight;
    out->intro = q[0];
    out->enemy = q[1];
    out->background = q[2];
    return 1;
}

int forge_pack_scene_count(const forge_pack *p)
{
    forge_asset a;
    return entry(p, p->script, &a) && a.size ? a.data[0] : 0;
}

int forge_pack_scene(const forge_pack *p, int index, forge_scene *s)
{
    forge_asset a;
    const uint8_t *q;
    uint32_t off;
    if (!entry(p, p->script, &a) || a.size < 1 || index < 0 || index >= a.data[0])
        return 0;
    off = u16(a.data + 1 + 2 * index);
    if (off + SCENE_HEAD > a.size)
        return 0;
    q = a.data + off;
    s->art = q[0];
    s->figure = q[1];
    s->light_start = u16(q + 2);
    s->light_end = u16(q + 4);
    s->backlight_start = q[6];
    s->backlight_end = q[7];
    s->led_color = q[8];
    s->led_mode = q[9];
    s->pan_start = u16(q + 10);
    s->pan_end = u16(q + 12);
    s->effects = q[14];
    s->boxes = q[15];
    s->box_data = q + SCENE_HEAD;
    s->end = a.data + a.size;
    return 1;
}

int forge_scene_line(const forge_scene *s, int box, int line, char *text)
{
    const uint8_t *q = s->box_data;
    int b, l, i;
    if (box < 0 || box >= s->boxes || line < 0 || line > 1)
        return -1;
    q = skip_boxes(q, s->end, box);
    if (!q)
        return -1;
    if (line >= q[0])
        return -1;
    q++;
    for (l = 0; l < line; l++)
        q += 1 + q[0];
    b = q[0];
    for (i = 0; i < b; i++)
        text[i] = (char)q[1 + i];
    text[b] = '\0';
    return b;
}
