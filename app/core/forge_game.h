/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Hero progress, battles and the Flight 1 run. Pure C, no hardware, no text:
   the app turns events into words and pictures from the asset pack. */
#ifndef FORGE_GAME_H
#define FORGE_GAME_H

#include <stdint.h>
#include "forge_rules.h"
#include "forge_ids.h"

typedef struct { int hp, attack, defense, speed; } forge_stats;

/* ---- Data (generated tables) ---- */
int forge_level_cap(void);
int forge_kit_attack(void);
int forge_kit_defense(void);
int forge_start_items(void);
int forge_heal_amount(void);
int forge_game_hit_percent(void);   /* chance an attack lands, in percent */
int forge_gear_price_tier2(void);
int forge_xp_to_next(int level);                 /* 0 at the cap */
forge_stats forge_class_stats(int cls, int level); /* without gear */
forge_stats forge_enemy_stats(int role, int level);
int forge_enemy_xp(int role, int level);
int forge_enemy_money(int role, int level);
int forge_flight1_fights(void);
void forge_flight1_fight(int index, int *role, int *level);

/* ---- Hero ---- */
typedef struct {
    uint8_t cls;
    uint8_t level;
    uint16_t xp;
    uint16_t hp;      /* current HP; max HP comes from the class table */
    uint16_t money;
    uint8_t items;    /* healing items */
} forge_hero;

void forge_hero_new(forge_hero *h, int cls);
forge_stats forge_hero_stats(const forge_hero *h); /* with the starting kit */
/* Adds XP and money; raises levels; a level-up adds the max-HP gain to current HP.
   Returns the number of levels gained. */
int forge_hero_reward(forge_hero *h, int xp, int money);

/* ---- Battle ---- */
enum { FORGE_ACT_ATTACK, FORGE_ACT_ITEM, FORGE_ACT_ESCAPE };

enum {
    FORGE_EV_HERO_HIT, FORGE_EV_HERO_CRIT, FORGE_EV_HERO_MISS,
    FORGE_EV_ENEMY_HIT, FORGE_EV_ENEMY_CRIT, FORGE_EV_ENEMY_MISS,
    FORGE_EV_HEAL, FORGE_EV_NO_ITEMS,
    FORGE_EV_ESCAPED, FORGE_EV_ESCAPE_FAILED, FORGE_EV_CANNOT_ESCAPE,
    FORGE_EV_ENEMY_DOWN, FORGE_EV_HERO_DOWN
};

typedef struct { uint8_t type; uint16_t value; } forge_event;

enum { FORGE_BATTLE_ON, FORGE_BATTLE_WON, FORGE_BATTLE_LOST, FORGE_BATTLE_FLED };

#define FORGE_MAX_EVENTS 8

typedef struct {
    uint8_t role, level;
    forge_stats enemy;
    int enemy_hp;
    uint8_t hero_first;
    uint8_t escape_failures;
    uint8_t outcome;
} forge_battle;

void forge_battle_start(forge_battle *b, const forge_hero *h, int role, int level, forge_rng_t *rng);
/* Runs one turn: the hero's action and the enemy's, in speed order. Writes events
   in the order they happen and returns how many. An item with none left, or an
   escape from a boss, writes one event and does not use the turn. */
int forge_battle_turn(forge_battle *b, forge_hero *h, int action, forge_rng_t *rng,
                      forge_event *events);
/* After a win: gives the enemy's XP and money. Returns levels gained. */
int forge_battle_reward(const forge_battle *b, forge_hero *h);

/* ---- Save ---- */
#define FORGE_SAVE_SIZE 16
typedef struct {
    forge_hero hero;
    uint8_t flight;   /* 1 = Flight 1 */
    uint8_t fight;    /* next fight, 0-based */
} forge_save;

void forge_save_encode(const forge_save *s, uint8_t out[FORGE_SAVE_SIZE]);
/* Returns 1 if the data is a valid save of this version, else 0. */
int forge_save_decode(const uint8_t in[FORGE_SAVE_SIZE], forge_save *s);

#endif /* FORGE_GAME_H */
