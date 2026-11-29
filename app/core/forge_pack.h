/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Reads an asset pack held in memory (docs/pack-format.md). No allocation, no files:
   the app loads the pack into a buffer and the pack points into it. */
#ifndef FORGE_PACK_H
#define FORGE_PACK_H

#include <stdint.h>

enum { FORGE_ASSET_FIGURE = 1, FORGE_ASSET_SCENE = 2, FORGE_ASSET_SCRIPT = 3, FORGE_ASSET_FLIGHT = 4 };

enum {
    FORGE_PACK_OK = 0,
    FORGE_PACK_BAD_MAGIC,
    FORGE_PACK_BAD_VERSION,
    FORGE_PACK_BAD_SIZE,
    FORGE_PACK_BAD_CRC,
    FORGE_PACK_BAD_ENTRY,
    FORGE_PACK_BAD_SCRIPT,
    FORGE_PACK_BAD_FLIGHT
};

#define FORGE_NONE 255
#define FORGE_MAX_LINE 21

typedef struct {
    const uint8_t *data;
    uint32_t size;
    uint16_t count;
    int script;   /* entry index, or -1 */
    int flight;   /* entry index, or -1 */
} forge_pack;

typedef struct {
    uint8_t type;
    uint16_t w, h;
    const uint8_t *data;
    uint32_t size;
} forge_asset;

typedef struct {
    uint8_t opening, ending, portrait, fights;
} forge_flight;

typedef struct { uint8_t intro, enemy, background; } forge_fight_assets;

enum { FORGE_FX_SHAKE = 1, FORGE_FX_FLASH = 2, FORGE_FX_FLICKER = 4 };
enum { FORGE_LED_OFF, FORGE_LED_RED, FORGE_LED_CYAN, FORGE_LED_AMBER, FORGE_LED_WHITE };
enum { FORGE_LED_STEADY, FORGE_LED_PULSE, FORGE_LED_FAST };

typedef struct {
    uint8_t art, figure;
    uint16_t light_start, light_end;
    uint8_t backlight_start, backlight_end;
    uint8_t led_color, led_mode;
    uint16_t pan_start, pan_end;
    uint8_t effects;
    uint8_t boxes;
    const uint8_t *box_data;   /* first box */
    const uint8_t *end;        /* end of the script */
} forge_scene;

uint32_t forge_crc32(const uint8_t *p, uint32_t len);

/* Checks the whole pack (header, CRC, directory, script, flight). Returns FORGE_PACK_OK
   or an error code; on error the pack must not be used. */
int forge_pack_open(forge_pack *p, const uint8_t *data, uint32_t size);
int forge_pack_asset(const forge_pack *p, int index, forge_asset *a);   /* 1 if found */

int forge_pack_flight(const forge_pack *p, forge_flight *f);
int forge_pack_fight(const forge_pack *p, int fight, forge_fight_assets *a);

int forge_pack_scene_count(const forge_pack *p);
int forge_pack_scene(const forge_pack *p, int index, forge_scene *s);
/* Line `line` (0 or 1) of box `box`: copies it, NUL-terminated, into text
   (at least FORGE_MAX_LINE + 1 bytes). Returns its length, or -1 if there is none. */
int forge_scene_line(const forge_scene *s, int box, int line, char *text);

#endif /* FORGE_PACK_H */
