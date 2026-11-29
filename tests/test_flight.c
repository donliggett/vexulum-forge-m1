/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Plays Flight 1 many times with fixed healing strategies and checks the results
   stay within the balance design: the boss needs healing, good healing wins,
   money ends short of the next gear piece, and the hero ends at level 3. */
#include "check.h"
#include "../app/core/forge_game.h"

#define RUNS 20000

typedef struct { int won, level, money; } result;

static result flight(forge_rng_t *rng, int heal_below_percent)
{
    forge_hero h;
    forge_battle b;
    forge_event ev[FORGE_MAX_EVENTS];
    result r = {0, 0, 0};
    int i;

    forge_hero_new(&h, FORGE_CLASS_STRIKER);
    for (i = 0; i < forge_flight1_fights(); i++) {
        int role, level;
        forge_flight1_fight(i, &role, &level);
        forge_battle_start(&b, &h, role, level, rng);
        while (b.outcome == FORGE_BATTLE_ON) {
            int max = forge_hero_stats(&h).hp;
            int act = (h.items && h.hp * 100 <= max * heal_below_percent) ? FORGE_ACT_ITEM : FORGE_ACT_ATTACK;
            forge_battle_turn(&b, &h, act, rng, ev);
        }
        if (b.outcome != FORGE_BATTLE_WON)
            return r;
        forge_battle_reward(&b, &h);
    }
    r.won = 1;
    r.level = h.level;
    r.money = h.money;
    return r;
}

static int win_percent(int heal_below_percent, int *min_level, int *max_level, int *max_money)
{
    forge_rng_t rng;
    int i, wins = 0;
    forge_rng_seed(&rng, 2026);
    *min_level = 99;
    *max_level = 0;
    *max_money = 0;
    for (i = 0; i < RUNS; i++) {
        result r = flight(&rng, heal_below_percent);
        if (!r.won) continue;
        wins++;
        if (r.level < *min_level) *min_level = r.level;
        if (r.level > *max_level) *max_level = r.level;
        if (r.money > *max_money) *max_money = r.money;
    }
    return wins * 100 / RUNS;
}

int main(void)
{
    int lo, hi, money;
    int never = win_percent(0, &lo, &hi, &money);
    int good = win_percent(50, &lo, &hi, &money);

    printf("Flight 1, %d runs: never heal %d%%, heal below 50%% %d%%, levels %d-%d, money up to %d\n",
           RUNS, never, good, lo, hi, money);
    CHECK(never < 25, "the boss needs healing");
    CHECK(good > 90, "good healing wins");
    CHECK(money < forge_gear_price_tier2(), "money ends short of the next gear piece");
    CHECK_EQ(lo, FORGE_FLIGHT1_END_LEVEL, "every win ends at the target level (lowest)");
    CHECK_EQ(hi, FORGE_FLIGHT1_END_LEVEL, "every win ends at the target level (highest)");
    return CHECK_DONE("test_flight");
}
