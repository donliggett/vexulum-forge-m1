/* SPDX-License-Identifier: GPL-3.0-or-later */
/* packinfo: checks an asset pack and lists what is in it.

     packinfo <pack>                         list entries, the flight and every scene's text
     packinfo <pack> render <scene> <out>    draw a scene's picture (at its pan and light
                                             start, with its figure) to a PBM image
*/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../app/core/forge_pack.h"
#include "../app/core/forge_draw.h"

static const char *type_name(int t)
{
    switch (t) {
    case FORGE_ASSET_FIGURE: return "figure";
    case FORGE_ASSET_SCENE: return "scene";
    case FORGE_ASSET_SCRIPT: return "script";
    case FORGE_ASSET_FLIGHT: return "flight";
    default: return "?";
    }
}

static int list(const forge_pack *p)
{
    forge_flight f;
    char line[FORGE_MAX_LINE + 1];
    int i, b, l;

    printf("%u bytes, %u entries\n", (unsigned)p->size, (unsigned)p->count);
    for (i = 0; i < p->count; i++) {
        forge_asset a;
        forge_pack_asset(p, i, &a);
        printf("  %2d %-6s %3ux%-3u %6u bytes\n", i, type_name(a.type), a.w, a.h, (unsigned)a.size);
    }
    forge_pack_flight(p, &f);
    printf("flight: opening scene %u, ending scene %u, portrait %u, %u fights\n",
           f.opening, f.ending, f.portrait, f.fights);
    for (i = 0; i < f.fights; i++) {
        forge_fight_assets a;
        forge_pack_fight(p, i, &a);
        printf("  fight %d: intro scene %u, enemy %u, background %u\n", i + 1, a.intro, a.enemy, a.background);
    }
    for (i = 0; i < forge_pack_scene_count(p); i++) {
        forge_scene s;
        forge_pack_scene(p, i, &s);
        printf("scene %d: art %u, figure %u, light %u>%u, backlight %u>%u, led %u/%u, pan %u>%u, effects %u\n",
               i, s.art, s.figure, s.light_start, s.light_end, s.backlight_start, s.backlight_end,
               s.led_color, s.led_mode, s.pan_start, s.pan_end, s.effects);
        for (b = 0; b < s.boxes; b++)
            for (l = 0; l < 2; l++)
                if (forge_scene_line(&s, b, l, line) >= 0)
                    printf("  [%d] %s\n", b + 1, line);
    }
    return 0;
}

static int render(const forge_pack *p, int index, const char *out)
{
    forge_scene s;
    forge_asset art, fig;
    uint8_t frame[FORGE_FRAME_BYTES];
    FILE *f;
    int x, y;

    if (!forge_pack_scene(p, index, &s)) {
        fprintf(stderr, "no scene %d\n", index);
        return 1;
    }
    forge_pack_asset(p, s.art, &art);
    forge_frame_fill(frame, 1);
    forge_draw_scene(frame, &art, s.pan_start, 0, FORGE_SCREEN_W, s.light_start);
    if (s.figure != FORGE_NONE && forge_pack_asset(p, s.figure, &fig))
        forge_draw_figure(frame, &fig, (FORGE_SCREEN_W - fig.w) / 2, FORGE_SCREEN_H - fig.h);
    f = fopen(out, "wb");
    if (!f) {
        perror(out);
        return 1;
    }
    fprintf(f, "P1\n%d %d\n", FORGE_SCREEN_W, FORGE_SCREEN_H);
    for (y = 0; y < FORGE_SCREEN_H; y++) {
        for (x = 0; x < FORGE_SCREEN_W; x++)
            fputc(forge_frame_get(frame, x, y) ? '1' : '0', f);
        fputc('\n', f);
    }
    fclose(f);
    return 0;
}

int main(int argc, char **argv)
{
    static uint8_t buf[1 << 20];
    forge_pack p;
    FILE *f;
    size_t n;
    int err;

    if (argc != 2 && !(argc == 5 && strcmp(argv[2], "render") == 0)) {
        fprintf(stderr, "usage: packinfo <pack> [render <scene> <out.pbm>]\n");
        return 2;
    }
    f = fopen(argv[1], "rb");
    if (!f) {
        perror(argv[1]);
        return 1;
    }
    n = fread(buf, 1, sizeof buf, f);
    fclose(f);
    err = forge_pack_open(&p, buf, (uint32_t)n);
    if (err != FORGE_PACK_OK) {
        fprintf(stderr, "%s: not a valid pack (error %d)\n", argv[1], err);
        return 1;
    }
    return argc == 2 ? list(&p) : render(&p, atoi(argv[3]), argv[4]);
}
