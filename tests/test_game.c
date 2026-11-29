/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Hero progress, battle turns and the save format. */
#include <string.h>
#include "check.h"
#include "../app/core/forge_game.h"

static void hero(void)
{
    forge_hero h;
    forge_stats s;
    int gained;

    forge_hero_new(&h, FORGE_CLASS_STRIKER);
    s = forge_hero_stats(&h);
    CHECK_EQ(h.level, 1, "hero: starts at level 1");
    CHECK_EQ(h.hp, 60, "hero: starts at full HP");
    CHECK_EQ(h.items, FORGE_START_HEAL_ITEMS, "hero: starts with the kit's items");
    CHECK_EQ(s.attack, 14 + FORGE_KIT_ATTACK, "hero: kit adds attack");
    CHECK_EQ(s.defense, 7 + FORGE_KIT_DEFENSE, "hero: kit adds defense");

    h.hp = 40;
    gained = forge_hero_reward(&h, forge_xp_to_next(1), 5);
    CHECK_EQ(gained, 1, "reward: exactly enough XP gains a level");
    CHECK_EQ(h.level, 2, "reward: now level 2");
    CHECK_EQ(h.xp, 0, "reward: XP carries the remainder");
    CHECK_EQ(h.hp, 40 + 12, "reward: level-up adds the max-HP gain, not a full heal");
    CHECK_EQ(h.money, 5, "reward: money added");
}

static void battle(void)
{
    forge_hero h;
    forge_battle b;
    forge_event ev[FORGE_MAX_EVENTS];
    forge_rng_t rng;
    int n, turns = 0;

    forge_rng_seed(&rng, 7);
    forge_hero_new(&h, FORGE_CLASS_STRIKER);

    forge_battle_start(&b, &h, FORGE_ROLE_BOSS, 2, &rng);
    n = forge_battle_turn(&b, &h, FORGE_ACT_ESCAPE, &rng, ev);
    CHECK_EQ(n, 1, "boss: one event");
    CHECK_EQ(ev[0].type, FORGE_EV_CANNOT_ESCAPE, "boss: cannot escape");
    CHECK_EQ(h.hp, 60, "boss: refused escape costs no turn");

    h.items = 0;
    n = forge_battle_turn(&b, &h, FORGE_ACT_ITEM, &rng, ev);
    CHECK_EQ(ev[0].type, FORGE_EV_NO_ITEMS, "item: none left");
    CHECK_EQ(n, 1, "item: none left costs no turn");

    h.items = 1;
    h.hp = 50;
    forge_battle_turn(&b, &h, FORGE_ACT_ITEM, &rng, ev);
    CHECK_EQ(h.items, 0, "item: used up");
    CHECK(h.hp <= 60, "item: heal is capped at max HP");

    forge_hero_new(&h, FORGE_CLASS_STRIKER);
    forge_battle_start(&b, &h, FORGE_ROLE_NORMAL, 1, &rng);
    CHECK_EQ(b.hero_first, 1, "order: the faster hero acts first");
    while (b.outcome == FORGE_BATTLE_ON && turns < 50) {
        forge_battle_turn(&b, &h, FORGE_ACT_ATTACK, &rng, ev);
        turns++;
    }
    CHECK_EQ(b.outcome, FORGE_BATTLE_WON, "normal level 1 fight: the geared hero wins");
    CHECK(turns >= 2 && turns <= 4, "normal level 1 fight: about 2 hits");
    CHECK_EQ(forge_battle_reward(&b, &h), 0, "reward: 6 XP is not a level");
    CHECK_EQ(h.xp, 6, "reward: XP from a normal level 1 enemy");
    CHECK_EQ(h.money, 4, "reward: money from a normal level 1 enemy");
}

static void save(void)
{
    forge_save in, out;
    uint8_t buf[FORGE_SAVE_SIZE];

    memset(&in, 0, sizeof in);
    forge_hero_new(&in.hero, FORGE_CLASS_STRIKER);
    in.hero.level = 3;
    in.hero.xp = 300;
    in.hero.hp = 77;
    in.hero.money = 43;
    in.hero.items = 2;
    in.flight = 1;
    in.fight = 4;
    forge_save_encode(&in, buf);
    CHECK_EQ(forge_save_decode(buf, &out), 1, "save: round trip decodes");
    CHECK_EQ(out.hero.level, 3, "save: level");
    CHECK_EQ(out.hero.xp, 300, "save: XP above 255");
    CHECK_EQ(out.hero.hp, 77, "save: HP");
    CHECK_EQ(out.hero.money, 43, "save: money");
    CHECK_EQ(out.hero.items, 2, "save: items");
    CHECK_EQ(out.fight, 4, "save: next fight");

    buf[9] ^= 1;
    CHECK_EQ(forge_save_decode(buf, &out), 0, "save: a changed byte is rejected");
    buf[9] ^= 1;
    buf[2] = 99;
    CHECK_EQ(forge_save_decode(buf, &out), 0, "save: another version is rejected");
}

int main(void)
{
    hero();
    battle();
    save();
    return CHECK_DONE("test_game");
}
