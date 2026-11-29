/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The only file that includes the generated tables. */
#include "forge_game.h"
#include "forge_tables.h"

static int clamp_level(int level)
{
    if (level < 1) return 1;
    return level > FORGE_LEVEL_CAP ? FORGE_LEVEL_CAP : level;
}

static forge_stats to_stats(const forge_stats_t *s)
{
    forge_stats out;
    out.hp = s->hp;
    out.attack = s->attack;
    out.defense = s->defense;
    out.speed = s->speed;
    return out;
}

int forge_level_cap(void) { return FORGE_LEVEL_CAP; }
int forge_kit_attack(void) { return FORGE_KIT_ATTACK; }
int forge_kit_defense(void) { return FORGE_KIT_DEFENSE; }
int forge_start_items(void) { return FORGE_START_HEAL_ITEMS; }
int forge_heal_amount(void) { return FORGE_HEAL_AMOUNT; }
int forge_game_hit_percent(void) { return FORGE_HIT_PERCENT; }
int forge_gear_price_tier2(void) { return FORGE_GEAR_PRICE_TIER2; }

int forge_xp_to_next(int level)
{
    level = clamp_level(level);
    return level >= FORGE_LEVEL_CAP ? 0 : forge_xp_table[level - 1];
}

forge_stats forge_class_stats(int cls, int level)
{
    return to_stats(&forge_classes[cls][clamp_level(level) - 1]);
}

forge_stats forge_enemy_stats(int role, int level)
{
    return to_stats(&forge_enemies[role][clamp_level(level) - 1].stats);
}

int forge_enemy_xp(int role, int level) { return forge_enemies[role][clamp_level(level) - 1].xp; }
int forge_enemy_money(int role, int level) { return forge_enemies[role][clamp_level(level) - 1].money; }

int forge_flight1_fights(void) { return FORGE_FLIGHT1_FIGHTS; }

void forge_flight1_fight(int index, int *role, int *level)
{
    *role = forge_flight1[index].role;
    *level = forge_flight1[index].level;
}
