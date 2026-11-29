/* SPDX-License-Identifier: GPL-3.0-or-later */
/* m1host: runs the M1 app on a PC. It provides the firmware functions the app uses
   (screen, buttons, files, LED, buzzer, timing), so the app can be played through
   with a scripted or random button sequence, and saves screenshots.

     m1host --sd <folder> --fonts <u8g2 bdf folder> [--keys <sequence>] [--random <seed>]
            [--pool <buttons>] [--steps <n>] [--shots <folder>] [--every <n>]

   --sd       folder standing in for the SD card root ("0:/" maps to it)
   --fonts    folder with 4x6.bdf, 6x10.bdf and 10x20.bdf (from u8g2's tools/font/bdf)
   --keys     buttons to press, in order: U D L R O (OK) B (BACK), . = no button
   --random   after the key sequence, press random buttons from this seed
   --pool     the buttons random play picks from, same letters as --keys
              (default OOOOOOOOODUD.: mostly OK)
   --steps    stop after this many button polls (default 100000)
   --shots    write the screen as PBM images into this folder
   --every    with --shots, keep every n-th frame (default 1)

   Prints one line per screen change of the LED and a summary at the end. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "m1app.h"

/* ---- u8g2 stand-in: a 128x64 buffer, 1 = ink ---- */

typedef struct { int w, h, ox, oy, dw; uint16_t rows[24]; int present; } glyph;
typedef struct { int ascent; glyph g[128]; } bdf_font;
struct u8g2_struct { int color; bdf_font *font; };

static struct u8g2_struct u8g2_obj;
static uint8_t screen[64][128];
static bdf_font fonts[3];

const uint8_t u8g2_font_4x6_tr[] = { 0 };
const uint8_t u8g2_font_6x10_tr[] = { 1 };
const uint8_t u8g2_font_10x20_mr[] = { 2 };

static int load_bdf(bdf_font *f, const char *path)
{
    char line[256];
    FILE *fp = fopen(path, "r");
    int code = -1, in_bitmap = 0, row = 0;
    glyph cur;
    if (!fp) return 0;
    memset(f, 0, sizeof *f);
    memset(&cur, 0, sizeof cur);
    while (fgets(line, sizeof line, fp)) {
        if (!strncmp(line, "FONT_ASCENT", 11)) f->ascent = atoi(line + 12);
        else if (!strncmp(line, "ENCODING", 8)) code = atoi(line + 9);
        else if (!strncmp(line, "DWIDTH", 6)) cur.dw = atoi(line + 7);
        else if (!strncmp(line, "BBX", 3)) sscanf(line + 4, "%d %d %d %d", &cur.w, &cur.h, &cur.ox, &cur.oy);
        else if (!strncmp(line, "BITMAP", 6)) { in_bitmap = 1; row = 0; }
        else if (!strncmp(line, "ENDCHAR", 7)) {
            if (code >= 0 && code < 128) { cur.present = 1; f->g[code] = cur; }
            memset(&cur, 0, sizeof cur);
            in_bitmap = 0;
            code = -1;
        } else if (in_bitmap && row < 24) {
            size_t digits = strspn(line, "0123456789abcdefABCDEF");
            unsigned long v = strtoul(line, 0, 16);
            cur.rows[row++] = (uint16_t)(digits <= 2 ? v << 8 : v);   /* left-aligned in 16 bits */
        }
    }
    fclose(fp);
    return 1;
}

static void px(int x, int y, int c)
{
    if (x >= 0 && y >= 0 && x < 128 && y < 64) screen[y][x] = (uint8_t)c;
}

u8g2_t *m1app_get_u8g2(void) { return &u8g2_obj; }
void u8g2_SetDrawColor(u8g2_t *u, uint8_t c) { u->color = c; }
void u8g2_SetFont(u8g2_t *u, const uint8_t *font) { u->font = &fonts[font[0]]; }
int8_t u8g2_GetAscent(u8g2_t *u) { return (int8_t)u->font->ascent; }

u8g2_uint_t u8g2_GetStrWidth(u8g2_t *u, const char *s)
{
    int w = 0;
    for (; *s; s++) w += u->font->g[(int)*s & 127].dw;
    return (u8g2_uint_t)w;
}

uint16_t u8g2_DrawStr(u8g2_t *u, u8g2_uint_t x, u8g2_uint_t y, const char *s)
{
    int cx = x;
    for (; *s; s++) {
        glyph *gl = &u->font->g[(int)*s & 127];
        int r, c;
        for (r = 0; r < gl->h; r++)
            for (c = 0; c < gl->w; c++)
                if (gl->rows[r] & (0x8000 >> c))
                    px(cx + gl->ox + c, y - gl->oy - gl->h + r, u->color);
        cx += gl->dw;
    }
    return (uint16_t)(cx - x);
}

void u8g2_DrawBox(u8g2_t *u, u8g2_uint_t x, u8g2_uint_t y, u8g2_uint_t w, u8g2_uint_t h)
{
    int i, j;
    for (j = 0; j < h; j++) for (i = 0; i < w; i++) px(x + i, y + j, u->color);
}

void u8g2_DrawFrame(u8g2_t *u, u8g2_uint_t x, u8g2_uint_t y, u8g2_uint_t w, u8g2_uint_t h)
{
    int i;
    for (i = 0; i < w; i++) { px(x + i, y, u->color); px(x + i, y + h - 1, u->color); }
    for (i = 0; i < h; i++) { px(x, y + i, u->color); px(x + w - 1, y + i, u->color); }
}

void u8g2_DrawVLine(u8g2_t *u, u8g2_uint_t x, u8g2_uint_t y, u8g2_uint_t h)
{
    int i;
    for (i = 0; i < h; i++) px(x, y + i, u->color);
}

void u8g2_DrawXBM(u8g2_t *u, u8g2_uint_t x, u8g2_uint_t y, u8g2_uint_t w, u8g2_uint_t h, const uint8_t *b)
{
    int r, c, row = (w + 7) / 8;
    for (r = 0; r < h; r++)
        for (c = 0; c < w; c++)
            if ((b[r * row + c / 8] >> (c % 8)) & 1)
                px(x + c, y + r, u->color);
}

/* ---- Display, timing, input ---- */

static unsigned long now_ms, frames, polls, max_polls = 100000;
static const char *keys = "";
static unsigned long seed;
static int use_random;
static const char *shots;
static unsigned long every = 1;
static const char *pool = "OOOOOOOOODUD.";

void m1app_display_begin(void) { memset(screen, 0, sizeof screen); }
void m1_lcd_cleardisplay(void) { memset(screen, 0, sizeof screen); }

uint8_t m1app_display_flush(void)
{
    frames++;
    if (shots && frames % every == 0) {
        char path[512];
        FILE *f;
        int x, y;
        snprintf(path, sizeof path, "%s/frame%06lu.pbm", shots, frames);
        f = fopen(path, "w");
        if (f) {
            fprintf(f, "P1\n128 64\n");
            for (y = 0; y < 64; y++) {
                for (x = 0; x < 128; x++) fputc(screen[y][x] ? '1' : '0', f);
                fputc('\n', f);
            }
            fclose(f);
        }
    }
    return 0;
}

uint32_t m1app_get_tick(void) { return (uint32_t)now_ms; }
void m1app_delay(uint32_t ms) { now_ms += ms; }

static unsigned long rnd(void)
{
    seed = seed * 6364136223846793005ul + 1442695040888963407ul;
    return seed >> 33;
}

m1app_button_t game_poll_button(uint32_t timeout_ms)
{
    char k;
    if (++polls > max_polls) {
        printf("stopped after %lu polls (%lu frames, %lu ms of game time)\n", polls - 1, frames, now_ms);
        exit(0);
    }
    k = *keys ? *keys++ : 0;
    if (!k && use_random)
        k = pool[rnd() % strlen(pool)];
    if (!k) k = 'B';   /* no more keys: back out */
    now_ms += k == '.' ? timeout_ms : 33;
    switch (k) {
    case 'U': return M1APP_BTN_UP;
    case 'D': return M1APP_BTN_DOWN;
    case 'L': return M1APP_BTN_LEFT;
    case 'R': return M1APP_BTN_RIGHT;
    case 'O': return M1APP_BTN_OK;
    case 'B': return M1APP_BTN_BACK;
    default: return M1APP_BTN_NONE;
    }
}

void game_rand_seed(void) {}
int game_rand_range(int min, int max) { return min + (int)(rnd() % (unsigned long)(max - min + 1)); }

/* ---- Memory, sound, light ---- */

void *m1app_malloc(size_t n) { return malloc(n); }
void m1app_free(void *p) { free(p); }
void m1_buzzer_set(uint16_t f, uint16_t ms) { (void)f; (void)ms; }

static int led[3];
static void led_report(void) { printf("%8lu ms  LED %3d %3d %3d\n", now_ms, led[0], led[1], led[2]); }
void lp5814_led_on_Red(uint8_t v) { led[0] = v; }
void lp5814_led_on_Green(uint8_t v) { led[1] = v; }
void lp5814_led_on_Blue(uint8_t v) { led[2] = v; led_report(); }
void lp5814_all_off_RGB(void) { led[0] = led[1] = led[2] = 0; led_report(); }

/* ---- Files: "0:/" maps to the --sd folder ---- */

static const char *sd = ".";
typedef struct { FILE *fp; } host_fil;

static void host_path(char *out, size_t n, const char *path)
{
    if (!strncmp(path, "0:/", 3)) path += 3;
    snprintf(out, n, "%s/%s", sd, path);
}

FRESULT f_open(FIL *fp, const char *path, uint8_t mode)
{
    char p[512];
    FILE *f;
    host_path(p, sizeof p, path);
    f = fopen(p, (mode & FA_WRITE) ? "wb" : "rb");
    ((host_fil *)fp)->fp = f;
    return f ? FR_OK : FR_NO_FILE;
}

FRESULT f_close(FIL *fp) { fclose(((host_fil *)fp)->fp); return FR_OK; }

FRESULT f_read(FIL *fp, void *buf, unsigned int n, unsigned int *got)
{
    *got = (unsigned int)fread(buf, 1, n, ((host_fil *)fp)->fp);
    return FR_OK;
}

FRESULT f_write(FIL *fp, const void *buf, unsigned int n, unsigned int *put)
{
    *put = (unsigned int)fwrite(buf, 1, n, ((host_fil *)fp)->fp);
    return FR_OK;
}

/* ---- Main ---- */

extern int32_t app_main(void *context);

int main(int argc, char **argv)
{
    const char *font_dir = 0;
    char p[512];
    int i;
    for (i = 1; i + 1 < argc; i += 2) {
        if (!strcmp(argv[i], "--sd")) sd = argv[i + 1];
        else if (!strcmp(argv[i], "--fonts")) font_dir = argv[i + 1];
        else if (!strcmp(argv[i], "--keys")) keys = argv[i + 1];
        else if (!strcmp(argv[i], "--random")) { use_random = 1; seed = strtoul(argv[i + 1], 0, 10); }
        else if (!strcmp(argv[i], "--pool")) pool = argv[i + 1];
        else if (!strcmp(argv[i], "--steps")) max_polls = strtoul(argv[i + 1], 0, 10);
        else if (!strcmp(argv[i], "--shots")) shots = argv[i + 1];
        else if (!strcmp(argv[i], "--every")) every = strtoul(argv[i + 1], 0, 10);
    }
    if (!font_dir) {
        fprintf(stderr, "usage: m1host --sd <folder> --fonts <bdf folder> [--keys ...] [--random seed] [--pool buttons] [--steps n] [--shots folder] [--every n]\n");
        return 2;
    }
    snprintf(p, sizeof p, "%s/4x6.bdf", font_dir);
    if (!load_bdf(&fonts[0], p)) { fprintf(stderr, "missing %s\n", p); return 1; }
    snprintf(p, sizeof p, "%s/6x10.bdf", font_dir);
    if (!load_bdf(&fonts[1], p)) { fprintf(stderr, "missing %s\n", p); return 1; }
    snprintf(p, sizeof p, "%s/10x20.bdf", font_dir);
    if (!load_bdf(&fonts[2], p)) { fprintf(stderr, "missing %s\n", p); return 1; }
    u8g2_obj.font = &fonts[1];
    app_main(0);
    printf("app returned after %lu polls, %lu frames, %lu ms of game time\n", polls, frames, now_ms);
    return 0;
}
