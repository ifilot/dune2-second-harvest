// The fog: what uncovers tiles and for whom, that nobody shoots at, builds on or
// hunts what is below it, and that a computer has to find its enemy first. Needs
// nothing of the game. How it looks is in view.c.
#include "skirmish.h"
#include <stdio.h>
#include <stdlib.h>

#define CHECK(test)                                                                                \
    do {                                                                                           \
        if (!(test)) {                                                                             \
            fprintf(stderr, "Failed at %d: %s\n", __LINE__, #test);                                \
            return false;                                                                          \
        }                                                                                          \
    } while (0)

enum { SIDE = 64, SECOND = TICKS, MINUTE = 60 * TICKS };
#define AT(x, y) ((y) * SIDE + (x))

static Match *flat(void) {
    const House houses[2] = {HOUSE_ATREIDES, HOUSE_ORDOS};
    Match *m = match_new(&(MatchSetup){.width = SIDE, .height = SIDE, .seed = 3, .houses = houses, .player_count = 2, .credits = 5000});
    for (int i = 0; i < SIDE * SIDE; i++)
        m->tiles[i].ground = GROUND_ROCK;
    search_ground_changed(m);
    m->fog = true;
    return m;
}

static void run(Match *m, int ticks) {
    while (ticks--) match_tick(m);
}

static int count(const Match *m, int player) {
    int seen = 0;
    for (int i = 0; i < SIDE * SIDE; i++)
        seen += tile_seen(m, player, i);
    return seen;
}

static bool uncovers(void) {
    Match *m = flat();
    CHECK(!count(m, 0) && !count(m, 1));
    // As far as Sight_From in the original: the longer way and half of the shorter one.
    const UnitId tank = match_place(m, UNIT_TANK, 0, 20, 20, 0);
    const int sight = unit_rules[UNIT_TANK].sight;
    for (int i = 0; i < SIDE * SIDE; i++) {
        const int dx = abs(i % SIDE - 20), dy = abs(i / SIDE - 20);
        CHECK(tile_seen(m, 0, i) == ((dx > dy ? dx + dy / 2 : dy + dx / 2) <= sight));
    }
    CHECK(!count(m, 1));
    // On its way too, and what was seen stays so when nobody is left.
    match_order(m, &(Order){.kind = ORDER_MOVE, .tile = AT(30, 20), .units = &tank, .count = 1});
    run(m, 60 * SECOND);
    CHECK(match_unit(m, tank)->tile == AT(30, 20));
    for (int x = 20 - sight; x <= 30 + sight; x++)
        CHECK(tile_seen(m, 0, AT(x, 20)));
    CHECK(!tile_seen(m, 0, AT(31 + sight, 20)));
    const int before = count(m, 0);
    match_remove(m, tank);
    run(m, SECOND);
    CHECK(count(m, 0) == before);
    // At the corner of the map, and aircraft: a carryall sees nothing.
    match_place(m, UNIT_QUAD, 1, SIDE - 1, SIDE - 1, 0);
    CHECK(count(m, 1) == 8 && tile_seen(m, 1, AT(SIDE - 1, SIDE - 3)));
    match_place(m, UNIT_CARRYALL, 1, 10, 40, 0);
    run(m, 5 * SECOND);
    CHECK(count(m, 1) == 8);
    match_place(m, UNIT_THOPTER, 1, 40, 40, 0);
    CHECK(tile_seen(m, 1, AT(45, 40)) && !tile_seen(m, 1, AT(46, 40)));
    // Without fog everything is seen.
    m->fog = false;
    CHECK(count(m, 0) == SIDE * SIDE);
    match_free(m);
    return true;
}

static bool builds(void) {
    Match *m = flat();
    CHECK(building_site(m, BUILDING_CONSTRUCTION_YARD, 0, 20, 20) == NO_SITE);
    match_see(m, 0, AT(20, 20), 2);
    CHECK(match_build(m, BUILDING_CONSTRUCTION_YARD, 0, 20, 20));
    // From each of its tiles.
    const int sight = building_rules[BUILDING_CONSTRUCTION_YARD].sight;
    CHECK(tile_seen(m, 0, AT(20 - sight, 20)) && tile_seen(m, 0, AT(21 + sight, 21)) && !tile_seen(m, 0, AT(22 + sight, 21)));
    // Slabs go one tile farther each time, not into what nobody has seen.
    int x = 22;
    for (; x < 30; x++) {
        CHECK(building_site(m, BUILDING_SLAB, 0, x, 20) != NO_SITE);
        match_build(m, BUILDING_SLAB, 0, x, 20);
        CHECK(tile_seen(m, 0, AT(x + 1, 20)));
    }
    CHECK(building_site(m, BUILDING_REFINERY, 0, x, 20) == NO_SITE);
    match_see(m, 0, AT(x + 1, 20), 3);
    CHECK(building_site(m, BUILDING_REFINERY, 0, x, 20) != NO_SITE);
    match_free(m);
    return true;
}

static bool fights(void) {
    Match *m = flat();
    // A launcher shoots farther than it sees.
    const UnitId launcher = match_place(m, UNIT_LAUNCHER, 0, 20, 20, 64), victim = match_place(m, UNIT_HARVESTER, 1, 28, 20, 0);
    CHECK(!tile_seen(m, 0, AT(28, 20)) && !match_target(m, 0, AT(28, 20)).kind);
    run(m, 30 * SECOND);
    CHECK(match_unit(m, victim)->hitpoints == unit_rules[UNIT_HARVESTER].hitpoints && !match_unit(m, launcher)->target.kind);
    match_see(m, 0, AT(28, 20), 0);
    CHECK(match_target(m, 0, AT(28, 20)).id == victim);
    run(m, 30 * SECOND);
    const Unit *u = match_unit(m, victim);
    CHECK(!u || u->hitpoints < unit_rules[UNIT_HARVESTER].hitpoints);
    // And whose it is knows now where that comes from.
    CHECK(tile_seen(m, 1, AT(20, 20)) && tile_seen(m, 1, AT(18, 20)) && !tile_seen(m, 1, AT(17, 20)));
    match_free(m);

    // The same for ornithopters that hunt.
    m = flat();
    const UnitId thopter = match_place(m, UNIT_THOPTER, 0, 10, 10, 0);
    match_place(m, UNIT_HARVESTER, 1, 50, 50, 0);
    match_order(m, &(Order){.kind = ORDER_HUNT, .units = &thopter, .count = 1});
    run(m, 10 * SECOND);
    CHECK(match_unit(m, thopter)->mission == MISSION_HUNT && !match_unit(m, thopter)->target.kind);
    match_see(m, 0, AT(50, 50), 1);
    run(m, 2 * SECOND);
    CHECK(match_unit(m, thopter)->target.kind == TARGET_UNIT);
    match_free(m);
    return true;
}

// Match.fades: units only where somebody watches, buildings from the first time on.
static bool fades(void) {
    Match *m = flat();
    m->fades = true;
    const UnitId scout = match_place(m, UNIT_TRIKE, 0, 20, 20, 0), enemy = match_place(m, UNIT_HARVESTER, 1, 21, 20, 0);
    match_see(m, 1, AT(23, 23), 3);
    CHECK(match_build(m, BUILDING_CONSTRUCTION_YARD, 1, 22, 20));
    match_watch(m);
    CHECK(tile_watched(m, 0, AT(21, 20)) && match_target(m, 0, AT(21, 20)).id == enemy && match_target(m, 0, AT(22, 20)).kind == TARGET_BUILDING);
    const Building *yard = m->buildings + m->tiles[AT(22, 20)].building;
    CHECK(building_seen(m, 0, yard));
    // The scout leaves: the ground is still known, and the yard; the harvester not.
    match_remove(m, scout);
    run(m, LOOK_TIME);
    CHECK(tile_seen(m, 0, AT(21, 20)) && !tile_watched(m, 0, AT(21, 20)));
    CHECK(!match_target(m, 0, AT(21, 20)).kind && match_target(m, 0, AT(22, 20)).kind == TARGET_BUILDING);
    // What is built there since is not known until somebody comes back.
    for (int i = 0; i < 4; i++)
        m->tiles[AT(20 + i % 2, 22 + i / 2)].ground = GROUND_SLAB;
    CHECK(match_build(m, BUILDING_WINDTRAP, 1, 20, 22));
    const Building *trap = m->buildings + m->tiles[AT(20, 22)].building;
    run(m, LOOK_TIME);
    CHECK(tile_seen(m, 0, AT(20, 22)) && !building_seen(m, 0, trap) && !match_target(m, 0, AT(20, 22)).kind);
    match_place(m, UNIT_TRIKE, 0, 19, 20, 0);
    CHECK(building_seen(m, 0, trap) && match_target(m, 0, AT(20, 22)).kind == TARGET_BUILDING);
    match_free(m);

    // Soldiers watch as far as they shoot, over ground that is known; they uncover one tile.
    m = flat();
    m->fades = true;
    const int range = unit_rules[UNIT_TROOPERS].weapon.range;
    match_see(m, 0, AT(20, 20), 9);
    match_place(m, UNIT_TROOPERS, 0, 20, 20, 0);
    match_place(m, UNIT_TROOPERS, 0, 50, 50, 0);
    match_watch(m);
    CHECK(range > unit_rules[UNIT_TROOPERS].sight);
    CHECK(tile_watched(m, 0, AT(20 + range, 20)) && !tile_watched(m, 0, AT(21 + range, 20)));
    CHECK(tile_watched(m, 0, AT(51, 50)) && !tile_seen(m, 0, AT(52, 50)) && !tile_watched(m, 0, AT(52, 50)));
    match_free(m);

    // Who goes after somebody drives to where that was last seen, and looks around there.
    m = flat();
    m->fades = true;
    match_see(m, 0, AT(30, 20), 25);
    const UnitId tank = match_place(m, UNIT_TANK, 0, 20, 20, 0), spy = match_place(m, UNIT_TRIKE, 0, 38, 20, 0);
    const UnitId prey = match_place(m, UNIT_HARVESTER, 1, 40, 20, 0);
    match_watch(m);
    match_order(m, &(Order){.kind = ORDER_ATTACK, .units = &tank, .count = 1, .target = match_target(m, 0, AT(40, 20))});
    run(m, 2 * SECOND);
    CHECK(match_unit(m, tank)->mission == MISSION_ATTACK && match_unit(m, tank)->target.id == prey);
    match_remove(m, spy);
    run(m, SECOND);
    CHECK(match_unit(m, tank)->mission == MISSION_ADVANCE && !match_unit(m, tank)->target.kind);
    CHECK(unit_goal_distance(m, match_unit(m, tank)->goal, AT(40, 20)) <= 1);
    run(m, 120 * SECOND);
    const Unit *left = match_unit(m, prey);
    CHECK(!left || left->hitpoints < unit_rules[UNIT_HARVESTER].hitpoints);
    match_free(m);
    return true;
}

// At every moment what it is after is something that it has seen.
static bool finds(void) {
    int latest = 0;
    for (uint32_t seed = 1; seed <= 6; seed++) {
        const Difficulty difficulty = (Difficulty)(seed % DIFFICULTIES);
        Skirmish s = skirmish_new(&(SkirmishSetup){.seed = seed, .side = 64, .house = HOUSE_ORDOS, .players = 2, .difficulty = difficulty,
                                                   .credits = START_CREDITS, .peace = START_PEACE, .fades = seed > 3});
        CHECK(s.match && s.match->fog);
        const Match *m = s.match;
        const Computer *c = s.computers;
        int found = 0;
        for (int i = 0; i < 20 * MINUTE && skirmish_result(&s, 0) == MATCH_ON; i++) {
            skirmish_tick(&s);
            if (c->enemy == NOWHERE)
                continue;
            found = found ? found : i;
            const int slot = m->tiles[c->enemy].building;
            CHECK(slot == NOWHERE || building_seen(m, c->player, m->buildings + slot));
        }
        CHECK(found > 10 * SECOND);
        latest = found > latest ? found : latest;
        skirmish_free(&s);
    }
    printf("6 computers on maps of 64 by 64: the last one finds its enemy after %d seconds\n", latest / SECOND);
    return true;
}

int main(void) {
    bool good = uncovers();
    good &= builds();
    good &= fights();
    good &= fades();
    good &= finds();
    puts(good ? "PASS" : "FAIL");
    return !good;
}
