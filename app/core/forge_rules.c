/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "forge_rules.h"

void forge_rng_seed(forge_rng_t *rng, uint32_t seed)
{
    rng->state = seed ? seed : 0x9E3779B9u;
}

uint32_t forge_rng_next(forge_rng_t *rng)
{
    uint32_t x = rng->state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    rng->state = x;
    return x;
}

int forge_rng_percent(forge_rng_t *rng, int percent)
{
    if (percent <= 0) return 0;
    if (percent >= 100) return 1;
    return (int)(forge_rng_next(rng) % 100u) < percent;
}

int forge_damage(int attack, int defense)
{
    int d = 4 * attack - 2 * defense;
    return d < 1 ? 1 : d;
}

int forge_hit_percent(int accuracy, int evasion)
{
    int p = accuracy - evasion;
    if (p < 5) return 5;
    if (p > 95) return 95;
    return p;
}

int forge_crit_chance_256(int speed)
{
    int c = speed / 2;
    if (c < 0) return 0;
    return c > 255 ? 255 : c;
}

int forge_crit_damage(int damage)
{
    return damage * 2;
}

int forge_escape_percent(int party_speed, int enemy_speed, int failures)
{
    int p;
    if (enemy_speed < 1) enemy_speed = 1;
    p = 50 * party_speed / enemy_speed + 10 * failures;
    return p > 100 ? 100 : p;
}
