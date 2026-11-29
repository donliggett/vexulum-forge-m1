/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The asset pack reader and the frame drawing, on a small pack built here. */
#include <string.h>
#include "check.h"
#include "../app/core/forge_pack.h"
#include "../app/core/forge_draw.h"

static uint8_t pack[512];
static uint32_t pack_size;

static void put16(uint8_t *p, unsigned v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put32(uint8_t *p, uint32_t v) { put16(p, v & 0xFFFF); put16(p + 2, v >> 16); }

static void seal(void)
{
    put32(pack + 8, pack_size);
    put32(pack + 12, forge_crc32(pack + 16, pack_size - 16));
}

/* Entries: 0 script, 1 flight, 2 scene 8x2, 3 figure 8x2. */
static void build(void)
{
    static const uint8_t scene[] = { 0xE4, 0xE4, 0x00, 0xFF };   /* row 0: levels 0 1 2 3 0 1 2 3; row 1: 0s then 3s */
    static const uint8_t figure[] = { 0x18, 0x18, 0x3C, 0x3C };   /* ink rows, then halo rows */
    uint8_t script[64], flight[8], *q;
    uint32_t off;
    int n = 0, i;

    q = script;
    *q++ = 1;                       /* one scene */
    put16(q, 3); q += 2;            /* at offset 3 */
    *q++ = 2; *q++ = 3;             /* art, figure */
    put16(q, 100); q += 2; put16(q, 80); q += 2;
    *q++ = 40; *q++ = 100;          /* backlight */
    *q++ = FORGE_LED_RED; *q++ = FORGE_LED_PULSE;
    put16(q, 0); q += 2; put16(q, 4); q += 2;
    *q++ = FORGE_FX_FLASH;
    *q++ = 2;                       /* two boxes */
    *q++ = 2; *q++ = 5; memcpy(q, "HELLO", 5); q += 5; *q++ = 5; memcpy(q, "WORLD", 5); q += 5;
    *q++ = 1; *q++ = 1; *q++ = 'X';
    n = (int)(q - script);

    flight[0] = 0; flight[1] = 0; flight[2] = 3; flight[3] = 1;
    flight[4] = 0; flight[5] = 3; flight[6] = 2; flight[7] = 0;

    memset(pack, 0, sizeof pack);
    memcpy(pack, "FMPK", 4);
    pack[4] = 1;
    put16(pack + 6, 4);
    off = 16 + 4 * 16;
    {
        const uint8_t *blobs[4] = { script, flight, scene, figure };
        uint32_t sizes[4] = { (uint32_t)n, 8, 4, 4 };
        uint8_t types[4] = { FORGE_ASSET_SCRIPT, FORGE_ASSET_FLIGHT, FORGE_ASSET_SCENE, FORGE_ASSET_FIGURE };
        for (i = 0; i < 4; i++) {
            uint8_t *e = pack + 16 + 16 * i;
            e[0] = types[i];
            if (i >= 2) { put16(e + 2, 8); put16(e + 4, 2); }
            put32(e + 8, off);
            put32(e + 12, sizes[i]);
            memcpy(pack + off, blobs[i], sizes[i]);
            off += sizes[i];
        }
    }
    pack_size = off;
    seal();
}

static void reader(void)
{
    forge_pack p;
    forge_flight f;
    forge_fight_assets fa;
    forge_scene s;
    forge_asset a;
    char line[FORGE_MAX_LINE + 1];

    CHECK_EQ(forge_crc32((const uint8_t *)"123456789", 9), 0xCBF43926u, "crc32: standard check value");

    build();
    CHECK_EQ(forge_pack_open(&p, pack, pack_size), FORGE_PACK_OK, "pack: opens");
    CHECK_EQ(p.count, 4, "pack: four entries");
    CHECK(forge_pack_asset(&p, 2, &a) && a.type == FORGE_ASSET_SCENE && a.w == 8 && a.h == 2, "pack: scene entry");

    CHECK(forge_pack_flight(&p, &f), "flight: reads");
    CHECK_EQ(f.portrait, 3, "flight: portrait");
    CHECK_EQ(f.fights, 1, "flight: one fight");
    CHECK(forge_pack_fight(&p, 0, &fa) && fa.enemy == 3 && fa.background == 2, "flight: fight assets");
    CHECK(!forge_pack_fight(&p, 1, &fa), "flight: no second fight");

    CHECK_EQ(forge_pack_scene_count(&p), 1, "script: one scene");
    CHECK(forge_pack_scene(&p, 0, &s), "script: scene reads");
    CHECK_EQ(s.art, 2, "scene: art");
    CHECK_EQ(s.light_end, 80, "scene: light fade");
    CHECK_EQ(s.backlight_start, 40, "scene: backlight");
    CHECK_EQ(s.led_color, FORGE_LED_RED, "scene: LED");
    CHECK_EQ(s.pan_end, 4, "scene: pan");
    CHECK_EQ(s.effects, FORGE_FX_FLASH, "scene: effects");
    CHECK_EQ(s.boxes, 2, "scene: two boxes");
    CHECK_EQ(forge_scene_line(&s, 0, 1, line), 5, "box 1 line 2: length");
    CHECK(strcmp(line, "WORLD") == 0, "box 1 line 2: text");
    CHECK_EQ(forge_scene_line(&s, 1, 0, line), 1, "box 2 line 1: length");
    CHECK_EQ(forge_scene_line(&s, 1, 1, line), -1, "box 2 has no second line");
    CHECK_EQ(forge_scene_line(&s, 2, 0, line), -1, "no third box");
}

static void rejects(void)
{
    forge_pack p;
    uint32_t script_off;

    build();
    pack[40] ^= 1;
    CHECK_EQ(forge_pack_open(&p, pack, pack_size), FORGE_PACK_BAD_CRC, "reject: changed byte");

    build();
    pack[0] = 'X';
    CHECK_EQ(forge_pack_open(&p, pack, pack_size), FORGE_PACK_BAD_MAGIC, "reject: magic");

    build();
    pack[4] = 2;
    CHECK_EQ(forge_pack_open(&p, pack, pack_size), FORGE_PACK_BAD_VERSION, "reject: version");

    build();
    CHECK_EQ(forge_pack_open(&p, pack, pack_size - 1), FORGE_PACK_BAD_SIZE, "reject: truncated");

    build();
    script_off = (uint32_t)(pack[16 + 8] | pack[16 + 9] << 8);
    pack[script_off + 3 + 16 + 1] = 22;           /* first line claims 22 characters */
    seal();
    CHECK_EQ(forge_pack_open(&p, pack, pack_size), FORGE_PACK_BAD_SCRIPT, "reject: line over 21");

    build();
    pack[(pack[32 + 8] | pack[32 + 9] << 8) + 5] = 2;   /* fight's enemy points at the scene */
    seal();
    CHECK_EQ(forge_pack_open(&p, pack, pack_size), FORGE_PACK_BAD_FLIGHT, "reject: enemy is not a figure");
}

static void drawing(void)
{
    forge_pack p;
    forge_asset scene, figure;
    uint8_t frame[FORGE_FRAME_BYTES];
    int x, ink_full = 0, ink_dark = 0;

    build();
    forge_pack_open(&p, pack, pack_size);
    forge_pack_asset(&p, 2, &scene);
    forge_pack_asset(&p, 3, &figure);

    forge_frame_fill(frame, 1);
    forge_draw_scene(frame, &scene, 0, 0, 8, 100);
    CHECK_EQ(forge_frame_get(frame, 0, 0), 1, "scene: level 0 is ink");
    CHECK_EQ(forge_frame_get(frame, 3, 0), 0, "scene: level 3 is paper at full light");
    CHECK_EQ(forge_frame_get(frame, 8, 0), 1, "scene: nothing drawn past its width");
    for (x = 0; x < 4; x++) ink_full += forge_frame_get(frame, 4 + x, 1);
    CHECK_EQ(ink_full, 0, "scene: level 3 row is all paper");

    forge_draw_scene(frame, &scene, 0, 0, 8, 0);
    for (x = 0; x < 8; x++) ink_dark += forge_frame_get(frame, x, 0);
    CHECK_EQ(ink_dark, 8, "scene: light 0 is all ink");

    forge_frame_fill(frame, 1);
    forge_draw_figure(frame, &figure, 10, 10);
    CHECK_EQ(forge_frame_get(frame, 12, 10), 0, "figure: halo cleared to paper");
    CHECK_EQ(forge_frame_get(frame, 13, 10), 1, "figure: ink set");
    CHECK_EQ(forge_frame_get(frame, 9, 10), 1, "figure: outside the halo untouched");
    forge_draw_figure(frame, &figure, 124, 62);   /* clipped, must not write outside */
    CHECK_EQ(forge_frame_get(frame, 127, 63), 1, "figure: clipped at the frame edge");
}

int main(void)
{
    reader();
    rejects();
    drawing();
    return CHECK_DONE("test_pack");
}
