/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "forge_game.h"

/* ---- Hero ---- */

void forge_hero_new(forge_hero *h, int cls)
{
    h->cls = (uint8_t)cls;
    h->level = 1;
    h->xp = 0;
    h->hp = (uint16_t)forge_class_stats(cls, 1).hp;
    h->money = 0;
    h->items = (uint8_t)forge_start_items();
}

forge_stats forge_hero_stats(const forge_hero *h)
{
    forge_stats s = forge_class_stats(h->cls, h->level);
    s.attack += forge_kit_attack();
    s.defense += forge_kit_defense();
    return s;
}

int forge_hero_reward(forge_hero *h, int xp, int money)
{
    int gained = 0;
    long total_xp = (long)h->xp + xp;
    long total_money = (long)h->money + money;

    h->money = (uint16_t)(total_money > 65535 ? 65535 : total_money);
    while (h->level < forge_level_cap() && total_xp >= forge_xp_to_next(h->level)) {
        int before = forge_class_stats(h->cls, h->level).hp;
        total_xp -= forge_xp_to_next(h->level);
        h->level++;
        h->hp = (uint16_t)(h->hp + forge_class_stats(h->cls, h->level).hp - before);
        gained++;
    }
    if (h->level >= forge_level_cap()) total_xp = 0;
    h->xp = (uint16_t)(total_xp > 65535 ? 65535 : total_xp);
    return gained;
}

/* ---- Battle ---- */

void forge_battle_start(forge_battle *b, const forge_hero *h, int role, int level, forge_rng_t *rng)
{
    forge_stats hero = forge_hero_stats(h);
    b->role = (uint8_t)role;
    b->level = (uint8_t)level;
    b->enemy = forge_enemy_stats(role, level);
    b->enemy_hp = b->enemy.hp;
    if (hero.speed != b->enemy.speed)
        b->hero_first = hero.speed > b->enemy.speed;
    else
        b->hero_first = (uint8_t)(forge_rng_next(rng) & 1u);
    b->escape_failures = 0;
    b->outcome = FORGE_BATTLE_ON;
}

static int add(forge_event *ev, int n, int type, int value)
{
    if (n < FORGE_MAX_EVENTS) {
        ev[n].type = (uint8_t)type;
        ev[n].value = (uint16_t)(value < 0 ? 0 : value);
        n++;
    }
    return n;
}

/* An attack: 0 on a miss, else damage; *crit is set on a critical hit. */
static int strike(forge_rng_t *rng, const forge_stats *a, const forge_stats *d, int *crit)
{
    int dmg;
    *crit = 0;
    if (!forge_rng_percent(rng, forge_hit_percent(forge_game_hit_percent(), 0)))
        return 0;
    dmg = forge_damage(a->attack, d->defense);
    if ((int)(forge_rng_next(rng) % 256u) < forge_crit_chance_256(a->speed)) {
        dmg = forge_crit_damage(dmg);
        *crit = 1;
    }
    return dmg;
}

static int hero_acts(forge_battle *b, forge_hero *h, int action, forge_rng_t *rng,
                     forge_event *ev, int n)
{
    forge_stats hero = forge_hero_stats(h);
    int crit, dmg;

    if (action == FORGE_ACT_ITEM) {
        int max = hero.hp, healed = forge_heal_amount();
        if (h->hp + healed > max) healed = max - h->hp;
        h->items--;
        h->hp = (uint16_t)(h->hp + healed);
        return add(ev, n, FORGE_EV_HEAL, healed);
    }
    if (action == FORGE_ACT_ESCAPE) {
        int chance = forge_escape_percent(hero.speed, b->enemy.speed, b->escape_failures);
        if (forge_rng_percent(rng, chance)) {
            b->outcome = FORGE_BATTLE_FLED;
            return add(ev, n, FORGE_EV_ESCAPED, 0);
        }
        b->escape_failures++;
        return add(ev, n, FORGE_EV_ESCAPE_FAILED, 0);
    }
    dmg = strike(rng, &hero, &b->enemy, &crit);
    if (!dmg)
        return add(ev, n, FORGE_EV_HERO_MISS, 0);
    b->enemy_hp -= dmg;
    n = add(ev, n, crit ? FORGE_EV_HERO_CRIT : FORGE_EV_HERO_HIT, dmg);
    if (b->enemy_hp <= 0) {
        b->enemy_hp = 0;
        b->outcome = FORGE_BATTLE_WON;
        n = add(ev, n, FORGE_EV_ENEMY_DOWN, 0);
    }
    return n;
}

static int enemy_acts(forge_battle *b, forge_hero *h, forge_rng_t *rng, forge_event *ev, int n)
{
    forge_stats hero = forge_hero_stats(h);
    int crit, dmg = strike(rng, &b->enemy, &hero, &crit);
    if (!dmg)
        return add(ev, n, FORGE_EV_ENEMY_MISS, 0);
    h->hp = (uint16_t)(dmg >= h->hp ? 0 : h->hp - dmg);
    n = add(ev, n, crit ? FORGE_EV_ENEMY_CRIT : FORGE_EV_ENEMY_HIT, dmg);
    if (h->hp == 0) {
        b->outcome = FORGE_BATTLE_LOST;
        n = add(ev, n, FORGE_EV_HERO_DOWN, 0);
    }
    return n;
}

int forge_battle_turn(forge_battle *b, forge_hero *h, int action, forge_rng_t *rng,
                      forge_event *events)
{
    int n = 0, i;
    if (b->outcome != FORGE_BATTLE_ON)
        return 0;
    if (action == FORGE_ACT_ITEM && h->items == 0)
        return add(events, 0, FORGE_EV_NO_ITEMS, 0);
    if (action == FORGE_ACT_ESCAPE && b->role == FORGE_ROLE_BOSS)
        return add(events, 0, FORGE_EV_CANNOT_ESCAPE, 0);

    for (i = 0; i < 2 && b->outcome == FORGE_BATTLE_ON; i++) {
        int hero_turn = (i == 0) == (b->hero_first != 0);
        n = hero_turn ? hero_acts(b, h, action, rng, events, n)
                      : enemy_acts(b, h, rng, events, n);
    }
    return n;
}

int forge_battle_reward(const forge_battle *b, forge_hero *h)
{
    if (b->outcome != FORGE_BATTLE_WON)
        return 0;
    return forge_hero_reward(h, forge_enemy_xp(b->role, b->level), forge_enemy_money(b->role, b->level));
}

/* ---- Save ---- */

enum { SAVE_VERSION = 1 };

static uint8_t crc8(const uint8_t *p, int len)
{
    uint8_t crc = 0;
    int i, bit;
    for (i = 0; i < len; i++) {
        crc ^= p[i];
        for (bit = 0; bit < 8; bit++)
            crc = (uint8_t)(crc & 0x80 ? (crc << 1) ^ 0x07 : crc << 1);
    }
    return crc;
}

void forge_save_encode(const forge_save *s, uint8_t out[FORGE_SAVE_SIZE])
{
    out[0] = 'F';
    out[1] = 'M';
    out[2] = SAVE_VERSION;
    out[3] = s->hero.cls;
    out[4] = s->hero.level;
    out[5] = (uint8_t)(s->hero.xp & 0xFF);
    out[6] = (uint8_t)(s->hero.xp >> 8);
    out[7] = (uint8_t)(s->hero.hp & 0xFF);
    out[8] = (uint8_t)(s->hero.hp >> 8);
    out[9] = (uint8_t)(s->hero.money & 0xFF);
    out[10] = (uint8_t)(s->hero.money >> 8);
    out[11] = s->hero.items;
    out[12] = s->flight;
    out[13] = s->fight;
    out[14] = 0;
    out[15] = crc8(out, 15);
}

int forge_save_decode(const uint8_t in[FORGE_SAVE_SIZE], forge_save *s)
{
    if (in[0] != 'F' || in[1] != 'M' || in[2] != SAVE_VERSION)
        return 0;
    if (crc8(in, 15) != in[15])
        return 0;
    if (in[3] > 3 || in[4] < 1 || in[4] > forge_level_cap())
        return 0;
    s->hero.cls = in[3];
    s->hero.level = in[4];
    s->hero.xp = (uint16_t)(in[5] | in[6] << 8);
    s->hero.hp = (uint16_t)(in[7] | in[8] << 8);
    s->hero.money = (uint16_t)(in[9] | in[10] << 8);
    s->hero.items = in[11];
    s->flight = in[12];
    s->fight = in[13];
    return 1;
}
