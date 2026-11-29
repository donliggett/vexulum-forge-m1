/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Reference values for the battle formulas. Each case matches the Godot JRPG
   framework's result for the same inputs, so both games compute fights alike. */
#include "check.h"
#include "../app/core/forge_rules.h"

static void damage(void)
{
    CHECK_EQ(forge_damage(10, 5), 30, "damage: 4 x attack - 2 x defense");
    CHECK_EQ(forge_damage(2, 50), 1, "damage: never below 1");
    CHECK_EQ(forge_damage(14, 11), 34, "damage: level 1 hero against a normal enemy");
}

static void hit(void)
{
    CHECK_EQ(forge_hit_percent(80, 20), 60, "hit: accuracy - evasion");
    CHECK_EQ(forge_hit_percent(80, 0), 80, "hit: no evasion");
    CHECK_EQ(forge_hit_percent(200, 0), 95, "hit: capped at 95");
    CHECK_EQ(forge_hit_percent(0, 50), 5, "hit: at least 5");
    CHECK_EQ(forge_hit_percent(90, 0), 90, "hit: the game's 90%");
}

static void critical(void)
{
    CHECK_EQ(forge_crit_chance_256(100), 50, "crit: speed / 2 out of 256");
    CHECK_EQ(forge_crit_chance_256(11), 5, "crit: rounds down");
    CHECK_EQ(forge_crit_chance_256(600), 255, "crit: capped at 255");
    CHECK_EQ(forge_crit_damage(34), 68, "crit damage: double");
}

static void escape(void)
{
    CHECK_EQ(forge_escape_percent(10, 10, 0), 50, "escape: even speeds, half");
    CHECK_EQ(forge_escape_percent(10, 10, 2), 70, "escape: each failure adds 10");
    CHECK_EQ(forge_escape_percent(40, 10, 0), 100, "escape: capped at certain");
    CHECK_EQ(forge_escape_percent(20, 10, 0), 100, "escape: twice as fast is certain");
    CHECK_EQ(forge_escape_percent(5, 10, 0), 25, "escape: only standing members count");
}

static void rng(void)
{
    forge_rng_t r;
    int i, hits = 0;
    forge_rng_seed(&r, 0);
    CHECK(r.state != 0, "rng: seed 0 is replaced");
    forge_rng_seed(&r, 42);
    for (i = 0; i < 100000; i++)
        hits += forge_rng_percent(&r, 90);
    CHECK(hits > 89500 && hits < 90500, "rng: 90% lands about 90% of the time");
    CHECK_EQ(forge_rng_percent(&r, 0), 0, "rng: 0% never");
    CHECK_EQ(forge_rng_percent(&r, 100), 1, "rng: 100% always");
}

int main(void)
{
    damage();
    hit();
    critical();
    escape();
    rng();
    return CHECK_DONE("test_rules");
}
