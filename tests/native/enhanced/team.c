// Teams and settings for each player: allies do not fight, see the same and win and lose
// together; their places on the map, colours, and whole matches of computers in teams.
// Needs nothing of the game.
#include "record.h"
#include "skirmish.h"
#include "view.h"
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

enum { SIDE = 64, SECOND = TICKS, MINUTE = 60 * TICKS };
#define AT(x, y) ((y) * SIDE + (x))

// Rock, with players 0 and 1 in a team against 2.
static Match *flat(void) {
    static const House houses[3] = {HOUSE_ATREIDES, HOUSE_ORDOS, HOUSE_HARKONNEN};
    static const int teams[3] = {1, 1, 2};
    Match *m = match_new(&(MatchSetup){.width = SIDE, .height = SIDE, .seed = 3, .houses = houses, .teams = teams, .player_count = 3,
                                       .credits = 5000});
    for (int i = 0; i < SIDE * SIDE; i++)
        m->tiles[i].ground = GROUND_ROCK;
    search_ground_changed(m);
    return m;
}

static void run(Match *m, int ticks) {
    while (ticks--) match_tick(m);
}

static bool friends(void) {
    Match *m = flat();
    CHECK(!match_enemies(m, 0, 1) && !match_enemies(m, 1, 0) && !match_enemies(m, 0, 0) && match_enemies(m, 0, 2) && match_enemies(m, 2, 1));
    // Two tanks of allies beside each other, and nothing happens; they cannot be told to.
    const UnitId a = match_place(m, UNIT_TANK, 0, 20, 20, 0), b = match_place(m, UNIT_TANK, 1, 22, 20, 0);
    run(m, 20 * SECOND);
    CHECK(match_unit(m, a)->hitpoints == unit_rules[UNIT_TANK].hitpoints);
    CHECK(match_unit(m, b)->hitpoints == unit_rules[UNIT_TANK].hitpoints && !match_unit(m, a)->target.kind);
    const Target ally = {TARGET_UNIT, (int)(match_unit(m, b) - m->units), b};
    CHECK(!target_open(m, 0, ally) && target_open(m, 2, ally));
    // Soldiers of an ally are not run over; those of an enemy are.
    const UnitId man = match_place(m, UNIT_SOLDIER, 1, 40, 40, 0), foe = match_place(m, UNIT_SOLDIER, 2, 42, 40, 0);
    CHECK(!can_crush(m, match_unit(m, a), match_unit(m, man)) && can_crush(m, match_unit(m, a), match_unit(m, foe)));
    match_remove(m, foe);
    // Both fight whoever comes.
    const UnitId enemy = match_place(m, UNIT_QUAD, 2, 21, 23, 0);
    run(m, SECOND);
    CHECK(match_unit(m, a)->target.id == enemy && match_unit(m, b)->target.id == enemy);
    match_free(m);

    // Somebody of an ally who stands in a passage makes way.
    m = flat();
    for (int x = 10; x < 30; x++)
        for (int y = 9; y < 12; y += 2)
            m->tiles[AT(x, y)].ground = GROUND_MOUNTAIN;
    search_ground_changed(m);
    match_place(m, UNIT_TANK, 1, 28, 10, 0);
    const UnitId through = match_place(m, UNIT_TANK, 0, 12, 10, 0);
    match_order(m, &(Order){.kind = ORDER_MOVE, .player = 0, .units = &through, .count = 1, .tile = AT(34, 10)});
    run(m, 60 * SECOND);
    CHECK(match_unit(m, through)->tile == AT(34, 10));
    match_free(m);
    return true;
}

static bool sight(void) {
    Match *m = flat();
    const BuildingId base = match_build(m, BUILDING_CONSTRUCTION_YARD, 2, 41, 41);
    m->fog = m->fades = true;
    for (int i = 0; i < SIDE * SIDE; i++)
        m->tiles[i].seen = m->tiles[i].watched = 0;
    match_building(m, base)->known = 0;
    match_watch(m);
    CHECK(!building_seen(m, 0, match_building(m, base)));
    match_place(m, UNIT_TRIKE, 1, 40, 40, 0);
    match_watch(m);
    CHECK(tile_watched(m, 0, AT(40, 40)) && tile_watched(m, 1, AT(40, 40)) && building_seen(m, 0, match_building(m, base)));
    CHECK(!tile_seen(m, 0, AT(5, 5)) && !tile_seen(m, 2, AT(36, 36)));
    match_free(m);
    return true;
}

static int way(const Match *m, int a, int b) {
    int32_t at[2] = {0};
    for (int i = 0; i < m->building_count; i++)
        for (int k = 0; k < 2; k++)
            if (m->buildings[i].id && m->buildings[i].type == BUILDING_CONSTRUCTION_YARD && m->buildings[i].player == (k ? b : a))
                at[k] = m->buildings[i].tile;
    const int dx = at[0] % m->width - at[1] % m->width, dy = at[0] / m->width - at[1] / m->width;
    return dx * dx + dy * dy;
}

static void demolish(Match *m, int player) {
    for (int i = 0; i < m->building_count; i++)
        if (m->buildings[i].id && m->buildings[i].player == player)
            match_demolish(m, m->buildings[i].id);
}

static bool begins_and_ends(void) {
    // Two and two; the ally is the last one, and still the nearest.
    const Side sides[4] = {{HOUSE_ORDOS, NORMAL, 1}, {HOUSES, EASY, 2}, {HOUSE_ORDOS, HARD, 2}, {HOUSE_ORDOS, NORMAL, 1}};
    SkirmishSetup setup = {.seed = 5, .side = 96, .players = 4, .sides = sides, .credits = START_CREDITS, .peace = START_PEACE};
    Skirmish s = skirmish_new(&setup);
    CHECK(s.match && s.computer_count == 3);
    Match *m = s.match;
    CHECK(m->players[0].house == HOUSE_ORDOS && m->players[1].house != HOUSE_ORDOS && m->players[2].house == HOUSE_ORDOS);
    CHECK(s.computers[0].difficulty == EASY && s.computers[1].difficulty == HARD && s.computers[2].difficulty == NORMAL);
    CHECK(way(m, 0, 3) < way(m, 0, 1) || way(m, 0, 3) < way(m, 0, 2));
    CHECK(m->players[0].allies == 9 && m->players[3].allies == 9 && m->players[1].allies == 6);
    for (int i = 0; i < 4; i++)
        for (int k = 0; k < i; k++)
            CHECK(color_of(m, i) != color_of(m, k));
    CHECK(color_of(m, 0) == HOUSE_ORDOS && color_of(m, 1) == (int)m->players[1].house);
    // The one who looks sees marks on what is of the ally, and on nothing when nobody plays.
    View v = {.match = m, .player = 0};
    CHECK(is_ally(&v, 3) && !is_ally(&v, 0) && !is_ally(&v, 1) && !is_ally(&v, NOBODY));
    v.all = true;
    CHECK(!is_ally(&v, 3));
    uint8_t dots[9 * 9] = {0};
    paint_ally((Surface){9, 9, 9, dots}, 4, 4, 7);
    int white = 0;
    for (int i = 0; i < 81; i++)
        white += dots[i] == 7;
    CHECK(white == 13 && dots[4 * 9 + 4] == 7 && dots[2 * 9 + 4] == 7 && dots[1 * 9 + 4] != 7);
    // The player's own base goes: the match goes on, and it is said once.
    demolish(m, 0);
    for (int i = 0; i < 2 * SECOND; i++) skirmish_tick(&s);
    CHECK(skirmish_result(&s, 0) == MATCH_ON && m->players[0].notice == NOTICE_BEATEN && m->players[0].beaten && !m->players[1].beaten);
    demolish(m, 1);
    CHECK(skirmish_result(&s, 0) == MATCH_ON && skirmish_result(&s, 1) == MATCH_ON);
    demolish(m, 2);
    CHECK(skirmish_result(&s, 0) == MATCH_WON && skirmish_result(&s, 3) == MATCH_WON && skirmish_result(&s, 2) == MATCH_LOST);
    skirmish_free(&s);
    s = skirmish_new(&setup);
    demolish(s.match, 0);
    demolish(s.match, 3);
    CHECK(skirmish_result(&s, 0) == MATCH_LOST && skirmish_result(&s, 1) == MATCH_WON);
    skirmish_free(&s);
    // Without anybody to fight there is no match.
    const Side one[2] = {{HOUSE_ORDOS, NORMAL, 1}, {HOUSES, EASY, 1}};
    setup.sides = one;
    setup.players = 2;
    CHECK(!skirmish_new(&setup).match);
    // Everybody alone: the same match as without sides.
    const Side alone[3] = {{HOUSE_ATREIDES, NORMAL, 1}, {HOUSES, NORMAL, 2}, {HOUSES, NORMAL, 3}};
    setup.sides = alone;
    setup.players = 3;
    Skirmish with = skirmish_new(&setup);
    setup.sides = NULL;
    setup.house = HOUSE_ATREIDES;
    setup.difficulty = NORMAL;
    Skirmish without = skirmish_new(&setup);
    CHECK(with.match && without.match);
    for (int i = 0; i < MINUTE; i++) skirmish_tick(&with), skirmish_tick(&without);
    CHECK(match_sum(with.match) == match_sum(without.match));
    skirmish_free(&with);
    skirmish_free(&without);
    // The same three times and one of its own.
    for (int kind = 0; kind < 81; kind++) {
        const House houses[4] = {kind % 3, kind / 3 % 3, kind / 9 % 3, kind / 27};
        Match *four = match_new(&(MatchSetup){.width = SIDE, .height = SIDE, .seed = 1, .houses = houses, .player_count = 4});
        unsigned colors = 0;
        for (int i = 0; i < 4; i++)
            colors |= 1u << color_of(four, i);
        CHECK(colors < 64 && __builtin_popcount(colors) == 4);
        match_free(four);
    }
    return true;
}

// Whole matches, two against two and two against one: nobody aims at an ally, and what is
// saved in the middle goes on as the other does.
static bool matches(void) {
    int decided = 0, helped = 0;
    for (uint32_t seed = 1; seed <= 4; seed++) {
        const Side sides[4] = {{HOUSES, NORMAL, 1}, {HOUSES, NORMAL, 2}, {HOUSES, NORMAL, 1}, {HOUSES, HARD, 2}};
        const SkirmishSetup setup = {.seed = seed, .side = 96, .players = seed % 2 ? 4 : 3, .sides = sides, .watched = true,
                                     .credits = START_CREDITS, .peace = START_PEACE, .fades = seed > 2, .worms = true};
        Skirmish a = skirmish_new(&setup), b = {0};
        CHECK(a.match);
        for (int second = 0; second < 40 * 60; second++) {
            for (int i = 0; i < SECOND; i++) {
                skirmish_tick(&a);
                if (b.match)
                    skirmish_tick(&b);
            }
            const Match *m = a.match;
            for (int i = 0; i < m->unit_count; i++) {
                const Unit *u = m->units + i;
                if (!u->id || !u->target.kind || !target_open(m, u->player, u->target))
                    continue;
                const int other = u->target.kind == TARGET_UNIT ? m->units[u->target.slot].player
                                  : u->target.kind == TARGET_BUILDING ? m->buildings[u->target.slot].player : NOBODY;
                CHECK(other == NOBODY || match_enemies(m, u->player, other));
                for (int k = 0; k < m->building_count && other != NOBODY; k++) // near the base of an ally
                    helped += second % 10 == 0 && m->buildings[k].id && m->buildings[k].player != u->player &&
                              m->buildings[k].type == BUILDING_CONSTRUCTION_YARD && !match_enemies(m, u->player, m->buildings[k].player) &&
                              abs(m->buildings[k].tile % m->width - u->tile % m->width) < 14 &&
                              abs(m->buildings[k].tile / m->width - u->tile / m->width) < 14;
            }
            if (second == 12 * 60) {
                Record out = {0};
                CHECK(record_skirmish(&out, &a));
                Record in = {.reads = true, .data = out.data, .size = out.size};
                CHECK(record_skirmish(&in, &b) && b.match->players[0].allies == m->players[0].allies);
                free(out.data);
            }
            CHECK(!b.match || second % 60 || match_sum(m) == match_sum(b.match));
        }
        decided += skirmish_result(&a, 0) != MATCH_ON;
        skirmish_free(&a);
        skirmish_free(&b);
    }
    printf("4 matches in teams of 40 minutes: %d are decided, allies fight beside the base of another %d times\n", decided, helped);
    CHECK(helped > 0);
    return true;
}

int main(void) {
    bool good = friends();
    good &= sight();
    good &= begins_and_ends();
    good &= matches();
    puts(good ? "PASS" : "FAIL");
    return !good;
}
