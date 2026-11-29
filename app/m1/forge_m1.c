/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Forge M1 on the Monstatek M1: the app layer. It loads the asset pack from the SD
   card, runs the title, scenes and battles on the game core (app/core), and draws
   with u8g2. Pictures and story text come from the pack; this file holds only
   generic interface text. Uses only functions the firmware exports to apps. */
#include "m1app.h"
#include "forge_game.h"
#include "forge_pack.h"
#include "forge_draw.h"

M1_APP_MANIFEST("Forge M1", 1536);

#define APP_DIR    "0:/apps/forge-m1"
#define PACK_PATH  APP_DIR "/forge-m1.pak"
#define SAVE_PATH  APP_DIR "/save.bin"
#define PACK_MAX   (64u * 1024u)

#define W          FORGE_SCREEN_W
#define H          FORGE_SCREEN_H
#define TICK_MS    33
#define ARENA      82           /* battle screen: enemy side width */
#define BATTLE_LIGHT 130        /* fight backgrounds shown brighter */
#define FADE_MS    1200
#define PAN_MS     4000
#define MESSAGE_MS 1100

enum { QUIT, PLAY_NEW, PLAY_CONTINUE };
enum { RUN_DONE, RUN_TITLE };

static u8g2_t *g;
static uint8_t frame[FORGE_FRAME_BYTES];
static uint8_t *pack_data;
static forge_pack pack;
static forge_flight flight;
static forge_rng_t rng;
static FIL file;
static int asc6, asc4, asc10;
static int led_shown = -1;

/* ---- Small helpers ---- */

static int fmt_int(char *out, int v)
{
    char tmp[12];
    int n = 0, i = 0;
    if (v < 0) {
        out[i++] = '-';
        v = -v;
    }
    do {
        tmp[n++] = (char)('0' + v % 10);
        v /= 10;
    } while (v);
    while (n)
        out[i++] = tmp[--n];
    out[i] = '\0';
    return i;
}

/* Joins up to three pieces: text, a number (if with_num), text. */
static void join(char *out, const char *a, int num, int with_num, const char *b)
{
    int i = 0;
    while (*a) out[i++] = *a++;
    if (with_num) i += fmt_int(out + i, num);
    while (b && *b) out[i++] = *b++;
    out[i] = '\0';
}

static int lerp(int a, int b, uint32_t t, uint32_t span)
{
    if (t >= span) return b;
    return a + (int)((long)(b - a) * (long)t / (long)span);
}

static void beep(int freq, int ms)
{
    m1_buzzer_set((uint16_t)freq, (uint16_t)ms);
}

/* ---- LED ---- */

static void led_set(int color)
{
    if (color == led_shown)
        return;
    led_shown = color;
    if (color == FORGE_LED_OFF) {
        lp5814_all_off_RGB();
        return;
    }
    lp5814_led_on_Red(color == FORGE_LED_RED || color == FORGE_LED_AMBER || color == FORGE_LED_WHITE ? 200 : 0);
    lp5814_led_on_Green(color == FORGE_LED_CYAN ? 140 : color == FORGE_LED_AMBER ? 60 : color == FORGE_LED_WHITE ? 200 : 0);
    lp5814_led_on_Blue(color == FORGE_LED_CYAN || color == FORGE_LED_WHITE ? 200 : 0);
}

static void led_cue(int color, int mode, uint32_t t)
{
    uint32_t half = mode == FORGE_LED_FAST ? 150 : 500;
    if (mode != FORGE_LED_STEADY && (t / half) % 2)
        color = FORGE_LED_OFF;
    led_set(color);
}

/* ---- Drawing ---- */

static void font6(void) { u8g2_SetFont(g, u8g2_font_6x10_tr); }
static void font4(void) { u8g2_SetFont(g, u8g2_font_4x6_tr); }

static void text6(int x, int top, const char *s) { font6(); u8g2_DrawStr(g, (u8g2_uint_t)x, (u8g2_uint_t)(top + asc6), s); }
static void text4(int x, int top, const char *s) { font4(); u8g2_DrawStr(g, (u8g2_uint_t)x, (u8g2_uint_t)(top + asc4), s); }

static void paper_box(int x, int y, int w, int h)
{
    u8g2_SetDrawColor(g, 0);
    u8g2_DrawBox(g, (u8g2_uint_t)x, (u8g2_uint_t)y, (u8g2_uint_t)w, (u8g2_uint_t)h);
    u8g2_SetDrawColor(g, 1);
    u8g2_DrawFrame(g, (u8g2_uint_t)x, (u8g2_uint_t)y, (u8g2_uint_t)w, (u8g2_uint_t)h);
}

/* Text box at the bottom: up to two lines, showing the first `shown` characters. */
static void text_box(const char *l0, const char *l1, int shown)
{
    char a[FORGE_MAX_LINE + 1], b[FORGE_MAX_LINE + 1];
    int i, n0 = 0, lines = l1 && l1[0] ? 2 : 1, top = H - 1 - 11 * lines - 2;
    for (i = 0; l0[i] && i < shown; i++) a[i] = l0[i];
    a[i] = '\0';
    n0 = i;
    shown -= n0;
    for (i = 0; l1 && l1[i] && i < shown; i++) b[i] = l1[i];
    b[i] = '\0';
    paper_box(0, top, W, H - top);
    text6(3, top + 2, a);
    if (lines == 2) text6(3, top + 13, b);
}

static void invert_frame(void)
{
    int i;
    for (i = 0; i < FORGE_FRAME_BYTES; i++) frame[i] = (uint8_t)~frame[i];
}

/* ---- Files ---- */

/* Why the pack could not be used: 0 = loaded. */
enum { PACK_LOADED, PACK_MISSING, PACK_UNREADABLE, PACK_DAMAGED };

/* Reads and checks the pack. Returns PACK_LOADED or the reason it failed; *detail gets
   the file system or pack error. */
static int load_pack(int *detail)
{
    uint8_t head[16];
    unsigned int got = 0;
    uint32_t size;
    int res;
    *detail = 0;
    if ((res = f_open(&file, PACK_PATH, FA_READ | FA_OPEN_EXISTING)) != FR_OK) {
        *detail = res;
        return PACK_MISSING;
    }
    if ((res = f_read(&file, head, sizeof head, &got)) != FR_OK || got != sizeof head) {
        *detail = res != FR_OK ? res : 100;
        f_close(&file);
        return PACK_UNREADABLE;
    }
    size = (uint32_t)head[8] | (uint32_t)head[9] << 8 | (uint32_t)head[10] << 16 | (uint32_t)head[11] << 24;
    if (size < sizeof head || size > PACK_MAX) {
        f_close(&file);
        *detail = 101;
        return PACK_DAMAGED;
    }
    if (!(pack_data = m1app_malloc(size))) {
        f_close(&file);
        *detail = 102;
        return PACK_UNREADABLE;
    }
    memcpy(pack_data, head, sizeof head);
    if ((res = f_read(&file, pack_data + sizeof head, size - sizeof head, &got)) != FR_OK ||
        got != size - sizeof head) {
        *detail = res != FR_OK ? res : 103;
        f_close(&file);
        return PACK_UNREADABLE;
    }
    f_close(&file);
    if ((res = forge_pack_open(&pack, pack_data, size)) != FORGE_PACK_OK) {
        *detail = res;
        return PACK_DAMAGED;
    }
    if (!forge_pack_flight(&pack, &flight)) {
        *detail = 104;
        return PACK_DAMAGED;
    }
    return PACK_LOADED;
}

static void save_write(const forge_hero *h, int fight)
{
    forge_save s;
    uint8_t buf[FORGE_SAVE_SIZE];
    unsigned int put;
    s.hero = *h;
    s.flight = 1;
    s.fight = (uint8_t)fight;
    forge_save_encode(&s, buf);
    if (f_open(&file, SAVE_PATH, FA_WRITE | FA_CREATE_ALWAYS) == FR_OK) {
        f_write(&file, buf, sizeof buf, &put);
        f_close(&file);
    }
}

static int save_read(forge_save *s)
{
    uint8_t buf[FORGE_SAVE_SIZE];
    unsigned int got = 0;
    if (f_open(&file, SAVE_PATH, FA_READ | FA_OPEN_EXISTING) != FR_OK)
        return 0;
    f_read(&file, buf, sizeof buf, &got);
    f_close(&file);
    return got == sizeof buf && forge_save_decode(buf, s) && s->flight == 1 && s->fight < flight.fights;
}

/* ---- Screens ---- */

static void error_screen(int why, int detail)
{
    char code[24];
    snprintf(code, sizeof code, "code %d.%d", why, detail);
    for (;;) {
        m1app_display_begin();
        do {
            u8g2_SetDrawColor(g, 1);
            if (why == PACK_MISSING) {
                text6(2, 2, "Asset pack missing");
                text4(2, 20, "Copy forge-m1.pak to");
                text4(2, 28, "apps/forge-m1/ on the SD card.");
            } else {
                text6(2, 2, "Asset pack damaged");
                text4(2, 20, "Copy forge-m1.pak to");
                text4(2, 28, "apps/forge-m1/ again.");
            }
            text4(2, 46, code);
            text4(2, 54, "BACK: quit");
        } while (m1app_display_flush());
        if (game_poll_button(500) == M1APP_BTN_BACK)
            return;
    }
}

static int title(int can_continue)
{
    static const char *items[2] = { "CONTINUE", "NEW GAME" };
    int sel = can_continue ? 0 : 1;
    for (;;) {
        int i;
        m1app_display_begin();
        do {
            u8g2_SetDrawColor(g, 1);
            u8g2_SetFont(g, u8g2_font_10x20_mr);
            u8g2_DrawStr(g, (u8g2_uint_t)((W - u8g2_GetStrWidth(g, "FORGE M1")) / 2), (u8g2_uint_t)(4 + asc10), "FORGE M1");
            for (i = can_continue ? 0 : 1; i < 2; i++) {
                int y = 30 + 11 * i;
                if (i == sel) {
                    u8g2_DrawBox(g, 30, (u8g2_uint_t)(y - 1), 68, 11);
                    u8g2_SetDrawColor(g, 0);
                }
                font6();
                u8g2_DrawStr(g, (u8g2_uint_t)((W - u8g2_GetStrWidth(g, items[i])) / 2), (u8g2_uint_t)(y + asc6), items[i]);
                u8g2_SetDrawColor(g, 1);
            }
            text4(2, 57, "OK: select   BACK: quit");
        } while (m1app_display_flush());
        switch (game_poll_button(500)) {
        case M1APP_BTN_UP: if (can_continue) sel = 0; break;
        case M1APP_BTN_DOWN: sel = 1; break;
        case M1APP_BTN_OK: return sel == 0 ? PLAY_CONTINUE : PLAY_NEW;
        case M1APP_BTN_BACK: return QUIT;
        default: break;
        }
    }
}

/* Plays one scene: its boxes one after another, with its light, pan, LED and effects.
   OK finishes a line or moves on; BACK skips the scene. */
static void play_scene(int index)
{
    forge_scene s;
    forge_asset art, fig;
    int has_fig, box;
    uint32_t start;

    if (!forge_pack_scene(&pack, index, &s) || !forge_pack_asset(&pack, s.art, &art))
        return;
    has_fig = s.figure != FORGE_NONE && forge_pack_asset(&pack, s.figure, &fig);
    start = m1app_get_tick();
    if (s.effects & FORGE_FX_SHAKE)
        beep(140, 250);

    for (box = 0; box < s.boxes; box++) {
        char l0[FORGE_MAX_LINE + 1], l1[FORGE_MAX_LINE + 1];
        int total, shown = 0;
        uint32_t last = m1app_get_tick();
        int n0 = forge_scene_line(&s, box, 0, l0), n1 = forge_scene_line(&s, box, 1, l1);
        if (n0 < 0) { l0[0] = '\0'; n0 = 0; }
        if (n1 < 0) { l1[0] = '\0'; n1 = 0; }
        total = n0 + n1;

        for (;;) {
            uint32_t now = m1app_get_tick(), t = now - start;
            int light = lerp(s.light_start, s.light_end, t, FADE_MS);
            int backlight = lerp(s.backlight_start, s.backlight_end, t, FADE_MS);
            int pan = lerp(s.pan_start, s.pan_end, t, PAN_MS);
            int dx = (s.effects & FORGE_FX_SHAKE) && t < 450 ? ((t / 40) % 2 ? 2 : -2) : 0;
            m1app_button_t btn;

            light = light * backlight / 100;
            if ((s.effects & FORGE_FX_FLICKER) && (t / 90) % 7 == 0)
                light /= 2;
            forge_frame_fill(frame, 0);
            forge_draw_scene(frame, &art, pan, dx, W, light);
            if (has_fig)
                forge_draw_figure(frame, &fig, (W - fig.w) / 2 + dx, H - fig.h);
            if ((s.effects & FORGE_FX_FLASH) && t < 100)
                invert_frame();
            led_cue(s.led_color, s.led_mode, t);

            if (shown < total && now - last >= 30) {
                shown++;
                last = now;
                if (shown % 4 == 1)
                    beep(1800, 4);
            }
            m1app_display_begin();
            do {
                u8g2_SetDrawColor(g, 1);
                u8g2_DrawXBM(g, 0, 0, W, H, frame);
                text_box(l0, l1, shown);
            } while (m1app_display_flush());

            btn = game_poll_button(TICK_MS);
            if (btn == M1APP_BTN_BACK) {
                led_set(FORGE_LED_OFF);
                return;
            }
            if (btn == M1APP_BTN_OK) {
                if (shown < total) shown = total;
                else break;
            }
        }
    }
    led_set(FORGE_LED_OFF);
}

/* ---- Battle ---- */

typedef struct {
    forge_asset enemy, background;
    int menu;
    int enemy_dx;
    int flash;
    const char *message;
} battle_view;

static void draw_battle(const forge_battle *b, const forge_hero *h, const battle_view *v)
{
    char line[24];
    forge_stats hs = forge_hero_stats(h);
    int x = ARENA + 3, bar = W - ARENA - 7, i;
    static const char *menu[3] = { "FIGHT", "ITEM", "RUN" };

    forge_frame_fill(frame, 0);
    forge_draw_scene(frame, &v->background, (v->background.w - ARENA) / 2, 0, ARENA, BATTLE_LIGHT);
    if (b->outcome != FORGE_BATTLE_WON)
        forge_draw_figure(frame, &v->enemy, (ARENA - v->enemy.w) / 2 + v->enemy_dx, H - v->enemy.h);
    if (v->flash)
        invert_frame();

    m1app_display_begin();
    do {
        u8g2_SetDrawColor(g, 1);
        u8g2_DrawXBM(g, 0, 0, W, H, frame);
        u8g2_SetDrawColor(g, 0);
        u8g2_DrawBox(g, ARENA, 0, W - ARENA, H);
        u8g2_SetDrawColor(g, 1);
        u8g2_DrawVLine(g, ARENA, 0, H);
        join(line, "HP ", h->hp, 1, "");
        {
            int n = 0;
            while (line[n]) n++;
            line[n++] = '/';
            fmt_int(line + n, hs.hp);
        }
        text4(x, 2, line);
        u8g2_DrawFrame(g, (u8g2_uint_t)x, 9, (u8g2_uint_t)(bar + 1), 4);
        u8g2_DrawBox(g, (u8g2_uint_t)x, 9, (u8g2_uint_t)(bar * h->hp / (hs.hp ? hs.hp : 1) + 1), 4);
        join(line, "MED x", h->items, 1, "");
        text4(x, 15, line);
        for (i = 0; i < 3; i++) {
            int y = 26 + 12 * i;
            if (i == v->menu && !v->message) {
                u8g2_DrawBox(g, ARENA + 1, (u8g2_uint_t)(y - 1), W - ARENA - 1, 11);
                u8g2_SetDrawColor(g, 0);
            }
            text6(x + 2, y, menu[i]);
            u8g2_SetDrawColor(g, 1);
        }
        if (v->message) {
            paper_box(0, H - 13, W, 13);
            text6(3, H - 12, v->message);
        }
    } while (m1app_display_flush());
}

/* Shows one turn event: its message, sound, LED and motion. */
static void show_event(const forge_battle *b, const forge_hero *h, battle_view *v, const forge_event *e)
{
    char msg[24];
    uint32_t start = m1app_get_tick(), t;
    int shake = 0, flash = 0;

    switch (e->type) {
    case FORGE_EV_HERO_HIT: join(msg, "You hit for ", e->value, 1, "."); shake = 1; beep(1200, 30); break;
    case FORGE_EV_HERO_CRIT: join(msg, "Critical! ", e->value, 1, "."); shake = 2; beep(1600, 60); break;
    case FORGE_EV_HERO_MISS: join(msg, "You missed.", 0, 0, 0); beep(400, 30); break;
    case FORGE_EV_ENEMY_HIT: join(msg, "It hits for ", e->value, 1, "."); flash = 1; beep(300, 60); break;
    case FORGE_EV_ENEMY_CRIT: join(msg, "Crushing hit! ", e->value, 1, ""); flash = 2; beep(200, 120); break;
    case FORGE_EV_ENEMY_MISS: join(msg, "It missed.", 0, 0, 0); break;
    case FORGE_EV_HEAL: join(msg, "Healed ", e->value, 1, " HP."); beep(2000, 40); break;
    case FORGE_EV_NO_ITEMS: join(msg, "No items left.", 0, 0, 0); break;
    case FORGE_EV_ESCAPED: join(msg, "You got away.", 0, 0, 0); break;
    case FORGE_EV_ESCAPE_FAILED: join(msg, "Couldn't escape!", 0, 0, 0); break;
    case FORGE_EV_CANNOT_ESCAPE: join(msg, "No escape!", 0, 0, 0); break;
    case FORGE_EV_ENEMY_DOWN: join(msg, "Enemy down!", 0, 0, 0); beep(2400, 80); break;
    default: join(msg, "You fell...", 0, 0, 0); beep(120, 300); break;
    }
    v->message = msg;
    if (flash) led_set(FORGE_LED_RED);
    for (;;) {
        m1app_button_t btn;
        t = m1app_get_tick() - start;
        v->enemy_dx = shake && t < 300 ? ((t / 40) % 2 ? shake * 2 : -shake * 2) : 0;
        v->flash = flash && t < 80;
        if (flash && t >= 200) led_set(FORGE_LED_OFF);
        draw_battle(b, h, v);
        btn = game_poll_button(TICK_MS);
        if (btn == M1APP_BTN_OK || t >= MESSAGE_MS)
            break;
    }
    led_set(FORGE_LED_OFF);
    v->enemy_dx = 0;
    v->flash = 0;
    v->message = 0;
}

/* Runs one fight. Returns the battle outcome, or -1 if the player quits (BACK). */
static int battle(forge_hero *h, int fight)
{
    forge_fight_assets fa;
    forge_battle b;
    battle_view v;
    forge_event ev[FORGE_MAX_EVENTS];
    int role, level;

    if (!forge_pack_fight(&pack, fight, &fa) || !forge_pack_asset(&pack, fa.enemy, &v.enemy)
        || !forge_pack_asset(&pack, fa.background, &v.background))
        return -1;
    forge_flight1_fight(fight, &role, &level);
    forge_battle_start(&b, h, role, level, &rng);
    v.menu = 0;
    v.enemy_dx = 0;
    v.flash = 0;
    v.message = 0;

    while (b.outcome == FORGE_BATTLE_ON) {
        m1app_button_t btn;
        draw_battle(&b, h, &v);
        btn = game_poll_button(500);
        if (btn == M1APP_BTN_UP && v.menu > 0) v.menu--;
        else if (btn == M1APP_BTN_DOWN && v.menu < 2) v.menu++;
        else if (btn == M1APP_BTN_BACK) return -1;
        else if (btn == M1APP_BTN_OK) {
            static const int actions[3] = { FORGE_ACT_ATTACK, FORGE_ACT_ITEM, FORGE_ACT_ESCAPE };
            int n = forge_battle_turn(&b, h, actions[v.menu], &rng, ev), i;
            for (i = 0; i < n; i++)
                show_event(&b, h, &v, &ev[i]);
        }
    }
    return b.outcome;
}

static void wait_ok(uint32_t at_least_ms)
{
    uint32_t start = m1app_get_tick();
    for (;;) {
        m1app_button_t btn = game_poll_button(100);
        if ((btn == M1APP_BTN_OK || btn == M1APP_BTN_BACK) && m1app_get_tick() - start >= at_least_ms)
            return;
    }
}

static void stat_line(int top, const char *name, int before, int after)
{
    char line[24];
    int n;
    text4(48, top, name);
    n = fmt_int(line, before);
    line[n++] = ' '; line[n++] = '>'; line[n++] = ' ';
    fmt_int(line + n, after);
    text4(68, top, line);
}

static void level_up_screen(const forge_hero *h, forge_stats before)
{
    forge_stats after = forge_hero_stats(h);
    forge_asset portrait;
    char lv[8];
    int has = flight.portrait != FORGE_NONE && forge_pack_asset(&pack, flight.portrait, &portrait);

    forge_frame_fill(frame, 0);
    if (has) forge_draw_figure(frame, &portrait, 6, 14);
    fmt_int(lv, h->level);
    beep(1500, 80);
    led_set(FORGE_LED_WHITE);
    m1app_display_begin();
    do {
        u8g2_SetDrawColor(g, 1);
        u8g2_DrawXBM(g, 0, 0, W, H, frame);
        u8g2_DrawBox(g, 0, 0, W, 9);
        u8g2_SetDrawColor(g, 0);
        text6(2, 0, "LEVEL UP");
        u8g2_SetDrawColor(g, 1);
        text6(48, 13, "LEVEL");
        u8g2_SetFont(g, u8g2_font_10x20_mr);
        u8g2_DrawStr(g, 86, (u8g2_uint_t)(9 + asc10), lv);
        stat_line(32, "HP", before.hp, after.hp);
        stat_line(40, "ATK", before.attack, after.attack);
        stat_line(48, "DEF", before.defense, after.defense);
    } while (m1app_display_flush());
    wait_ok(400);
    led_set(FORGE_LED_OFF);
}

static void reward_screen(int xp, int money)
{
    char line[24];
    int n = 0;
    line[n++] = '+';
    n += fmt_int(line + n, xp);
    join(line + n, " XP  +", money, 1, " MONEY");
    m1app_display_begin();
    do {
        u8g2_SetDrawColor(g, 1);
        u8g2_DrawXBM(g, 0, 0, W, H, frame);
        paper_box(0, H - 13, W, 13);
        text6(3, H - 12, line);
    } while (m1app_display_flush());
    wait_ok(300);
}

/* Returns 1 to retry the fight, 0 for the title. */
static int game_over(void)
{
    int sel = 0;
    for (;;) {
        m1app_display_begin();
        do {
            u8g2_SetDrawColor(g, 1);
            u8g2_DrawBox(g, 0, 0, W, H);
            u8g2_SetDrawColor(g, 0);
            u8g2_SetFont(g, u8g2_font_10x20_mr);
            u8g2_DrawStr(g, (u8g2_uint_t)((W - u8g2_GetStrWidth(g, "DEFEATED")) / 2), (u8g2_uint_t)(6 + asc10), "DEFEATED");
            text6(36, 34, sel == 0 ? "> RETRY FIGHT" : "  RETRY FIGHT");
            text6(36, 46, sel == 1 ? "> TITLE" : "  TITLE");
            u8g2_SetDrawColor(g, 1);
        } while (m1app_display_flush());
        switch (game_poll_button(500)) {
        case M1APP_BTN_UP: sel = 0; break;
        case M1APP_BTN_DOWN: sel = 1; break;
        case M1APP_BTN_OK: return sel == 0;
        case M1APP_BTN_BACK: return 0;
        default: break;
        }
    }
}

/* Plays the flight from `fight`. Returns RUN_DONE when it is finished, RUN_TITLE to go back. */
static int run_flight(forge_hero *hero, int fight)
{
    while (fight < flight.fights) {
        forge_fight_assets fa;
        forge_hero at_start;
        int outcome;

        save_write(hero, fight);
        at_start = *hero;
        if (forge_pack_fight(&pack, fight, &fa))
            play_scene(fa.intro);
        for (;;) {
            outcome = battle(hero, fight);
            if (outcome != FORGE_BATTLE_LOST)
                break;
            /* A retry starts at full HP; items, XP and level are as the fight began. */
            at_start.hp = (uint16_t)forge_hero_stats(&at_start).hp;
            save_write(&at_start, fight);
            *hero = at_start;
            if (!game_over())
                return RUN_TITLE;
        }
        if (outcome < 0)
            return RUN_TITLE;
        if (outcome == FORGE_BATTLE_WON) {
            int role, level;
            forge_stats before = forge_hero_stats(hero);
            forge_flight1_fight(fight, &role, &level);
            reward_screen(forge_enemy_xp(role, level), forge_enemy_money(role, level));
            if (forge_hero_reward(hero, forge_enemy_xp(role, level), forge_enemy_money(role, level)))
                level_up_screen(hero, before);
        }
        fight++;
    }
    save_write(hero, fight);
    play_scene(flight.ending);
    return RUN_DONE;
}

int32_t app_main(void *context)
{
    (void)context;
    g = m1app_get_u8g2();
    game_rand_seed();
    forge_rng_seed(&rng, (uint32_t)game_rand_range(1, 0x7FFF) << 16 ^ (uint32_t)game_rand_range(1, 0x7FFF) ^ m1app_get_tick());

    font6(); asc6 = u8g2_GetAscent(g);
    font4(); asc4 = u8g2_GetAscent(g);
    u8g2_SetFont(g, u8g2_font_10x20_mr); asc10 = u8g2_GetAscent(g);

    int why, detail;
    if ((why = load_pack(&detail)) != PACK_LOADED) {
        error_screen(why, detail);
    } else {
        for (;;) {
            forge_save s;
            forge_hero hero;
            int can = save_read(&s), choice = title(can), fight = 0;
            if (choice == QUIT)
                break;
            if (choice == PLAY_CONTINUE) {
                hero = s.hero;
                fight = s.fight;
            } else {
                forge_hero_new(&hero, FORGE_CLASS_STRIKER);
                play_scene(flight.opening);
            }
            run_flight(&hero, fight);
        }
    }
    led_set(FORGE_LED_OFF);
    if (pack_data)
        m1app_free(pack_data);
    m1_lcd_cleardisplay();
    return 0;
}
