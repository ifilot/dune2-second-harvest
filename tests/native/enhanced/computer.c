// The computer opponent and whole matches, without a screen: it builds a base,
// attacks and beats a player who does nothing, on many maps; a better one beats
// a worse one; the same start
// gives the same match; and a match ends as it should. Needs nothing of the
// game. With --match SEED SIDE PLAYERS MINUTES one match of computers alone, and
// how it stands then.
#include "skirmish.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(test)                                                                                \
    do {                                                                                           \
        if (!(test)) {                                                                             \
            fprintf(stderr, "Failed at %d: %s\n", __LINE__, #test);                                \
            return false;                                                                          \
        }                                                                                          \
    } while (0)
enum { MINUTE = 60 * TICKS };

static Skirmish start(uint32_t seed, int side, House house, int players, bool watched) {
    return skirmish_new(&(SkirmishSetup){.seed = seed, .side = side, .house = house, .players = players,
                                         .watched = watched, .difficulty = NORMAL, .credits = START_CREDITS, .peace = START_PEACE});
}

static int have(const Match *m, int player, BuildingType type) {
    int count = 0;
    for (int i = 0; i < m->building_count; i++)
        count += m->buildings[i].id && m->buildings[i].player == player && m->buildings[i].type == type;
    return count;
}

static int units_of(const Match *m, int player, bool armed) {
    int count = 0;
    for (int i = 0; i < m->unit_count; i++)
        count += m->units[i].id && m->units[i].player == player && !m->units[i].wild &&
                 (!armed || (unit_rules[m->units[i].type].weapon.shot && !unit_flies(m->units[i].type)));
    return count;
}

static void run(Skirmish *s, int ticks) {
    while (ticks--) skirmish_tick(s);
}

// Everybody begins with the same, on every map.
static bool beginnings(void) {
    int without = 0;
    for (uint32_t seed = 1; seed <= 60; seed++)
        for (int players = 2; players <= 4; players++) {
            Skirmish s = start(seed, 64, seed % 3, players, false);
            if (!s.match) {
                without++;
                continue;
            }
            CHECK(s.computer_count == players - 1 && s.match->players[0].house == (House)(seed % 3));
            for (int i = 0; i < players; i++)
                CHECK(have(s.match, i, BUILDING_CONSTRUCTION_YARD) == 1 && units_of(s.match, i, true) == 3 &&
                      s.match->players[i].credits == START_CREDITS);
            CHECK(skirmish_result(&s, 0) == MATCH_ON);
            skirmish_free(&s);
        }
    printf("%d of 180 maps have no place for everybody\n", without);
    CHECK(without < 10 && !start(1, 64, HOUSE_ORDOS, 1, false).match && !start(1, 30, HOUSE_ORDOS, 2, false).match);
    return true;
}

// Against somebody who does nothing.
static bool beats_nobody(Difficulty difficulty, int earliest) {
    int longest = 0, attack = INT32_MAX;
    for (uint32_t seed = 1; seed <= 12; seed++) {
        Skirmish s = start(seed, seed % 4 ? 64 : 128, seed % 3, 2, false);
        CHECK(s.match);
        const Match *m = s.match;
        s.computers[0].difficulty = difficulty;
        run(&s, 10 * MINUTE);
        CHECK(have(m, 1, BUILDING_REFINERY) && have(m, 1, BUILDING_HEAVY_FACTORY) && have(m, 1, BUILDING_OUTPOST));
        CHECK(m->players[1].power_made > 0 && m->players[1].credits >= 0);
        while (skirmish_result(&s, 0) == MATCH_ON && m->tick < 30 * MINUTE) {
            run(&s, TICKS);
            if (s.computers[0].waves && (int)m->tick < attack)
                attack = (int)m->tick;
        }
        CHECK(skirmish_result(&s, 0) == MATCH_LOST && skirmish_result(&s, 1) == MATCH_WON);
        longest = (int)m->tick > longest ? (int)m->tick : longest;
        skirmish_free(&s);
    }
    printf("difficulty %d: nobody is beaten in %.1f minutes at most; the first attack begins after %.1f at the earliest\n",
           difficulty, longest / (double)MINUTE, attack / (double)MINUTE);
    CHECK(attack >= earliest * MINUTE);
    return true;
}

// Computers against each other: both build, attack and lose something, some of
// them win, and a second time everything is the same.
static bool each_other(void) {
    int ended = 0, waves = 0, matches = 0;
    for (uint32_t seed = 1; seed <= 9; seed++, matches++) {
        const int players = 2 + seed % 3;
        Skirmish a = start(seed, 64, seed % 3, players, true), b = start(seed, 64, seed % 3, players, true);
        CHECK(a.match && b.match);
        for (int minute = 0; minute < 45; minute++) {
            run(&a, MINUTE);
            run(&b, MINUTE);
            CHECK(match_sum(a.match) == match_sum(b.match));
        }
        for (int i = 0; i < players; i++) {
            waves += a.computers[i].waves;
            CHECK(a.match->players[i].credits >= 0 && units_of(a.match, i, true) <= 60 + players);
        }
        // What is counted for the results: nobody destroys what nobody loses.
        const Results results = skirmish_results(a.match);
        int buildings = 0, buildings_lost = 0, units = 0, units_lost = 0;
        for (int i = 0; i < players; i++) {
            const Tally *t = &results.lines[i].tally;
            CHECK(t->spice > 2000 && t->spice % 7 == 0 && results.lines[i].score >= 0 && t->units_lost > 10);
            buildings += t->buildings, buildings_lost += t->buildings_lost;
            units += t->units, units_lost += t->units_lost;
        }
        CHECK(results.count == players && results.tick == a.match->tick);
        CHECK(buildings > 0 && buildings <= buildings_lost && units > units_lost / 2);
        int left = 0;
        for (int i = 0; i < players; i++)
            left += player_alive(a.match, i);
        CHECK(left);
        ended += left == 1;
        skirmish_free(&a);
        skirmish_free(&b);
    }
    printf("%d matches of computers: %d attacks in 45 minutes, %d are over by then\n", matches, waves, ended);
    CHECK(ended && waves > 3 * matches);
    return true;
}

// A better one wins more often. Each map twice, the second time the other way
// round, so that neither has the better place or house.
static bool better(Difficulty good, Difficulty bad) {
    int won = 0, lost = 0;
    for (uint32_t seed = 1; seed <= 12; seed++)
        for (int first = 0; first < 2; first++) {
            Skirmish s = start(seed, seed % 4 ? 64 : 96, seed % 3, 2, true);
            CHECK(s.match);
            s.computers[first].difficulty = good;
            s.computers[!first].difficulty = bad;
            while (skirmish_result(&s, first) == MATCH_ON && s.match->tick < 60 * MINUTE)
                run(&s, TICKS);
            won += skirmish_result(&s, first) == MATCH_WON;
            lost += skirmish_result(&s, first) == MATCH_LOST;
            for (int i = 0; i < 2; i++)
                CHECK(s.match->players[i].credits >= 0);
            skirmish_free(&s);
        }
    printf("difficulty %d against %d: %d matches won, %d lost of 24 of an hour\n", good, bad, won, lost);
    CHECK(won > 2 * lost && won > 12);
    return true;
}

// It does without a yard what it can: an MCV becomes a new one.
static bool yard_again(void) {
    Skirmish s = start(3, 64, HOUSE_ATREIDES, 2, false);
    Match *m = s.match;
    m->peace = UINT32_MAX;
    run(&s, 8 * MINUTE);
    for (int i = 0; i < m->building_count; i++)
        if (m->buildings[i].player == 1 && m->buildings[i].type == BUILDING_CONSTRUCTION_YARD)
            match_demolish(m, m->buildings[i].id);
    CHECK(!have(m, 1, BUILDING_CONSTRUCTION_YARD) && have(m, 1, BUILDING_HEAVY_FACTORY));
    m->players[1].credits = m->players[1].start_credits = 3000;
    run(&s, 8 * MINUTE);
    CHECK(have(m, 1, BUILDING_CONSTRUCTION_YARD) == 1);
    skirmish_free(&s);
    return true;
}

// Blooms come up when half of the spice is gone, not where that was not asked
// for, and the computer opens them.
static bool spice_comes(void) {
    Skirmish s = start(5, 64, HOUSE_ORDOS, 2, false);
    Match *m = s.match;
    const int first = terrain_spice(m);
    CHECK(first > 50 && m->spice == first / 2);
    terrain_new_bloom(m);
    for (int i = 0; i < m->width * m->height; i++)
        CHECK(m->tiles[i].ground != GROUND_BLOOM);
    for (int i = 0; i < 64 * 64; i++)
        while (has_spice(m, i)) terrain_less_spice(m, i);
    CHECK(!terrain_spice(m));
    for (int i = 0; i < 100; i++)
        terrain_new_bloom(m);
    int blooms = 0;
    for (int i = 0; i < 64 * 64; i++) {
        blooms += m->tiles[i].ground == GROUND_BLOOM;
        CHECK(m->tiles[i].ground != GROUND_BLOOM || (m->tiles[i].building == NOWHERE && m->tiles[i].unit == NOWHERE));
    }
    printf("%d of %d layers of spice are asked for: %d blooms\n", m->spice, first, blooms);
    CHECK(blooms >= m->spice / 60 && blooms <= m->spice / 60 + 1 && !terrain_spice(m));
    m->spice = 0; // no more of them
    m->peace = 0;
    run(&s, 6 * MINUTE);
    const int now = terrain_spice(m);
    CHECK(now > 40);
    skirmish_free(&s);
    return true;
}

static int one_match(char **words) {
    Skirmish s = start((uint32_t)strtoul(words[0], NULL, 10), atoi(words[1]), HOUSE_ATREIDES, atoi(words[2]), true);
    if (!s.match)
        return 1;
    run(&s, atoi(words[3]) * MINUTE);
    for (int i = 0; i < s.match->player_count; i++)
        printf("player %d: %d units, %d credits, %d attacks, %s\n", i, units_of(s.match, i, false),
               (int)s.match->players[i].credits, s.computers[i].waves, player_alive(s.match, i) ? "alive" : "beaten");
    printf("tick %u sum %016llx\n", (unsigned)s.match->tick, (unsigned long long)match_sum(s.match));
    skirmish_free(&s);
    return 0;
}

int main(int argc, char **argv) {
    if (argc == 6 && !strcmp(argv[1], "--match"))
        return one_match(argv + 2);
    bool good = beginnings();
    good &= beats_nobody(EASY, 12);
    good &= beats_nobody(NORMAL, 5);
    good &= beats_nobody(HARD, 5);
    good &= better(NORMAL, EASY);
    good &= better(HARD, NORMAL);
    good &= each_other();
    good &= yard_again();
    good &= spice_comes();
    puts(good ? "PASS" : "FAIL");
    return !good;
}
