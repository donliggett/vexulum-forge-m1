/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Battle formulas and the random number generator. Pure functions, no hardware. */
#ifndef FORGE_RULES_H
#define FORGE_RULES_H

#include <stdint.h>

/* xorshift32. State must never be 0; forge_rng_seed maps 0 to a fixed value. */
typedef struct { uint32_t state; } forge_rng_t;

void forge_rng_seed(forge_rng_t *rng, uint32_t seed);
uint32_t forge_rng_next(forge_rng_t *rng);
/* 1 with probability percent / 100 (percent is clamped to 0..100). */
int forge_rng_percent(forge_rng_t *rng, int percent);

/* Damage: 4 x attack - 2 x defense, never below 1 (RPG Maker formula). */
int forge_damage(int attack, int defense);

/* Hit chance in percent: accuracy - evasion, clamped to 5..95 (Fire Emblem formula). */
int forge_hit_percent(int accuracy, int evasion);

/* Critical chance out of 256: floor(speed / 2), capped at 255 (Pokemon formula). */
int forge_crit_chance_256(int speed);
/* Critical damage: double. */
int forge_crit_damage(int damage);

/* Escape chance in percent: 50 x party speed / enemy speed + 10 per failed try,
   capped at 100 (RPG Maker rule). party_speed is the average of standing members. */
int forge_escape_percent(int party_speed, int enemy_speed, int failures);

#endif /* FORGE_RULES_H */
