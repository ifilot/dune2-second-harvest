// Fighting against that of Classic 1.0.7 (combat.inc, measured by
// combat_reference.py), and what is new: who shoots without an order, how far
// it goes for that, who comes under foreign control, and spice blooms. Needs nothing of the
// game. With an argument it shows all the fights that are compared.
#include "match.h"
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

enum { SIDE = 64, TIME = 3000, MUCH = 30000, WEST = 20 * SIDE + 17, AT = 20 * SIDE + 20 };
static bool show;

static Match *flat(Ground ground, uint32_t seed) {
    static const House houses[3] = {HOUSE_ATREIDES, HOUSE_HARKONNEN, HOUSE_ORDOS};
    Match *m = match_new(&(MatchSetup){.width = SIDE, .height = SIDE, .seed = 1, .houses = houses, .player_count = 3, .credits = 1000});
    for (int i = 0; i < SIDE * SIDE; i++) {
        m->tiles[i].ground = (uint8_t)ground;
        m->tiles[i].image = ground == GROUND_ROCK ? 16 : 0; // rock on all sides
    }
    m->random = seed * 0x9e3779b1u | 1;
    for (int i = 0; i < 20; i++)
        match_random(m);
    search_ground_changed(m);
    return m;
}

static UnitId put(Match *m, UnitType type, int player, int tile, int facing, int points) {
    const UnitId id = match_place(m, type, player, tile % SIDE, tile / SIDE, (uint8_t)facing);
    if (points)
        match_unit(m, id)->hitpoints = points;
    return id;
}

static void order(Match *m, OrderKind kind, UnitId id, int tile, Target target) {
    match_order(m, &(Order){.kind = kind, .player = match_unit(m, id)->player, .units = &id, .count = 1,
                            .tile = tile, .target = target});
}

static void attack(Match *m, UnitId id, int tile) {
    order(m, ORDER_ATTACK, id, NOWHERE, match_target(m, match_unit(m, id)->player, tile));
}

typedef struct { int first, hits, damage; } Hits;

static Hits hits_on(Match *m, UnitId id) {
    Hits h = {0};
    int left = match_unit(m, id)->hitpoints;
    for (int tick = 1; tick <= TIME; tick++) {
        match_tick(m);
        const int now = match_unit(m, id)->hitpoints;
        if (now == left)
            continue;
        h.first = h.first ? h.first : tick;
        h.hits++;
        h.damage += left - now;
        left = now;
    }
    return h;
}

// As close as: so many of each, or a share of 256 of it.
static bool close_to(int value, int wanted, int most, int share) {
    const int off = abs(value - wanted);
    return off <= most || off * 256 <= wanted * share;
}

static int compared, off_by;
static double sum_mine, sum_classic; // of the damage

static bool told(bool good, const char *line) {
    compared++;
    off_by += !good;
    if (show || !good)
        printf("%s%s\n", line, good ? "" : "  <--");
    return good;
}

static void shots_like(UnitType type, int x, int y, int points, int first, int hits, int damage) {
    const int many = type == UNIT_LAUNCHER ? 64 : 1;
    Hits all = {0};
    for (int seed = 1; seed <= many; seed++) {
        Match *m = flat(GROUND_SAND, (uint32_t)seed);
        const UnitId id = put(m, type, 0, WEST, 0, points), victim = put(m, UNIT_MCV, 1, WEST + y * SIDE + x, 0, MUCH);
        attack(m, id, WEST + y * SIDE + x);
        const Hits h = hits_on(m, victim);
        all.first += h.first;
        all.hits += h.hits;
        all.damage += h.damage;
        match_free(m);
    }
    const Hits h = {(all.first + many / 2) / many, (all.hits + many / 2) / many, (all.damage + many / 2) / many};
    char line[200];
    snprintf(line, sizeof line, "%-12s at %2d,%d with %3d: first hit %4d (%4d), %2d hits (%2d), damage %3d (%3d)",
             unit_rules[type].name, x, y, points, h.first, first, h.hits, hits, h.damage, damage);
    sum_mine += h.damage;
    sum_classic += damage;
    // The driving there is a matter of travel.c; some shots of rockets go astray.
    const bool rocket = type == UNIT_LAUNCHER;
    const bool far = (x > y ? x + y / 2 : y + x / 2) >= unit_rules[type].weapon.range;
    // The time from the first hit has little to say when it is the mean of a
    // few that all missed at first.
    told(((rocket && x > 8) || close_to(h.first, first, rocket ? 60 : 45, far ? 80 : 26)) &&
             close_to(h.hits, hits, type == UNIT_SONIC_TANK ? 3 : 1, 26) &&
             close_to(h.damage, damage, rocket ? 30 : 2 * unit_rules[type].weapon.damage, 40),
         line);
}

static void turret_like(BuildingType type, int x, int y, int first, int hits, int damage) {
    Match *m = flat(GROUND_ROCK, 1);
    match_build(m, BUILDING_CONSTRUCTION_YARD, 0, WEST % SIDE - 2, WEST / SIDE);
    const BuildingId id = match_build(m, type, 0, WEST % SIDE, WEST / SIDE);
    const UnitId victim = put(m, UNIT_MCV, 1, WEST + y * SIDE + x, 0, MUCH);
    const Hits h = hits_on(m, victim);
    char line[200];
    // There it is being built for the first 300 ticks.
    const int more = first ? (first - h.first) * hits / (TIME - first) : 0;
    snprintf(line, sizeof line, "%-12s at %2d,%d: %2d hits (%2d in less time), damage %3d (%3d)",
             building_rules[type].name, x, y, h.hits - more, hits, h.damage, damage);
    told(id && close_to(h.hits - more, hits, 2, 20) &&
             (!hits || close_to(h.damage / (h.hits ? h.hits : 1), damage / hits, type == BUILDING_ROCKET_TURRET ? 12 : 1, 26)),
         line);
    match_free(m);
}

static void break_like(UnitType type, BuildingType building, int x, int ticks) {
    const int many = type == UNIT_LAUNCHER || building == BUILDING_WALL ? 128 : 1;
    int all = 0;
    for (int seed = 1; seed <= many; seed++) {
        Match *m = flat(GROUND_ROCK, (uint32_t)seed);
        match_build(m, BUILDING_CONSTRUCTION_YARD, 1, AT % SIDE - 2, AT / SIDE);
        const BuildingRule *rule = building_rules + building;
        for (int i = 0; i < rule->width * rule->height && building != BUILDING_WALL; i++)
            m->tiles[AT + i / rule->width * SIDE + i % rule->width].ground = GROUND_SLAB;
        const BuildingId id = match_build(m, building, 1, AT % SIDE, AT / SIDE);
        const UnitId by = put(m, type, 0, AT + rule->width - 1 + x, 192, 0);
        attack(m, by, AT);
        while (m->tick < 40000 && (id ? match_building(m, id) != NULL : m->tiles[AT].ground == GROUND_WALL))
            match_tick(m);
        all += (int)m->tick;
        match_free(m);
    }
    char line[200];
    snprintf(line, sizeof line, "%-12s breaks a %s after %d ticks (%d)", unit_rules[type].name,
             building_rules[building].name, all / many, ticks);
    told(close_to(all / many, ticks, 60, many > 1 ? 50 : 20), line);
}

static void duel_like(UnitType type, UnitType other, int x, int wins, int ticks) {
    enum { MANY = 200 };
    int all = 0, won = 0;
    for (int seed = 1; seed <= MANY; seed++) {
        Match *m = flat(GROUND_SAND, (uint32_t)seed);
        const UnitId one = put(m, type, 0, WEST, 64, 0), two = put(m, other, 1, WEST + x, 192, 0);
        attack(m, one, WEST + x);
        attack(m, two, WEST);
        while (match_unit(m, one) && match_unit(m, two) && m->tick < 30000)
            match_tick(m);
        won += match_unit(m, one) != NULL;
        all += (int)m->tick;
        match_free(m);
    }
    char line[200];
    snprintf(line, sizeof line, "%-12s against %s: wins %d of 256 (%d), after %d ticks (%d)", unit_rules[type].name,
             unit_rules[other].name, won * 256 / MANY, wins, all / MANY, ticks);
    told(close_to(won * 256 / MANY, wins, 64, 0) && close_to(all / MANY, ticks, 60, 40), line);
}

static bool like_classic(void) {
#define SHOTS(...) shots_like(__VA_ARGS__);
#define TURRET(...) turret_like(__VA_ARGS__);
#define BREAK(...) break_like(__VA_ARGS__);
#define DUEL(...) duel_like(__VA_ARGS__);
#include "combat.inc"
    printf("%d fights, %d are not like those of Classic; damage of the shots %.2f of it\n", compared, off_by,
           sum_mine / sum_classic);
    return !off_by;
}

static void run(Match *m, int ticks) {
    while (ticks--) match_tick(m);
}

static const Unit *of(const Match *m, UnitId id) { return match_unit(m, id); }

// Without an order: shoots at what comes near, at the best of them, and stays.
static bool guarding(void) {
    Match *m = flat(GROUND_SAND, 3);
    const UnitId tank = put(m, UNIT_TANK, 0, WEST, 64, 0), near = put(m, UNIT_SOLDIER, 1, WEST + 2, 0, MUCH);
    const UnitId heavy = put(m, UNIT_MCV, 1, WEST + 4 * SIDE, 0, MUCH), far = put(m, UNIT_MCV, 1, WEST + 7, 0, MUCH);
    const UnitId friend = put(m, UNIT_QUAD, 0, WEST - 6, 0, 0);
    run(m, 2000);
    CHECK(of(m, tank)->tile == WEST && of(m, heavy)->hitpoints < MUCH && of(m, far)->hitpoints == MUCH);
    CHECK(of(m, near)->hitpoints == MUCH); // 180 / 4 is more than 20 / 2
    CHECK(of(m, friend)->hitpoints == unit_rules[UNIT_QUAD].hitpoints);
    // Gone out of its reach it is let go, and the next one is the target.
    order(m, ORDER_MOVE, heavy, WEST + 20 * SIDE, (Target){0});
    run(m, 2000);
    CHECK(of(m, tank)->tile == WEST && of(m, near)->hitpoints < MUCH);
    match_free(m);
    return true;
}

// Somebody shot at from farther away goes there, but not to the end of the
// map, and comes back.
static bool defending(void) {
    Match *m = flat(GROUND_SAND, 4);
    const UnitId tank = put(m, UNIT_TANK, 1, WEST, 192, MUCH), by = put(m, UNIT_LAUNCHER, 0, WEST + 8, 192, MUCH);
    const UnitId harvester = put(m, UNIT_HARVESTER, 1, WEST - 10, 0, 0);
    attack(m, by, WEST);
    run(m, 1500);
    CHECK(of(m, tank)->hitpoints < MUCH && of(m, tank)->mission == MISSION_DEFEND && of(m, by)->hitpoints < MUCH);
    order(m, ORDER_MOVE, by, WEST + 36, (Target){0});
    run(m, 9000);
    CHECK(of(m, tank)->tile == WEST && of(m, tank)->mission == MISSION_NONE && of(m, harvester)->tile == WEST - 10);
    // An order goes before it.
    order(m, ORDER_MOVE, by, WEST + 8, (Target){0});
    run(m, 9000);
    attack(m, by, WEST);
    run(m, 400);
    order(m, ORDER_MOVE, tank, WEST - 5, (Target){0});
    run(m, 1200);
    CHECK(of(m, tank)->tile == WEST - 5 || of(m, tank)->mission == MISSION_DEFEND);
    match_free(m);
    return true;
}

// Who stands idle near a building that is shot at goes after the attacker and
// comes back; who is far away or has an order does not.
static bool helping(void) {
    Match *m = flat(GROUND_ROCK, 9);
    match_build(m, BUILDING_CONSTRUCTION_YARD, 1, WEST % SIDE, WEST / SIDE);
    const BuildingId yard = m->buildings[0].id;
    m->buildings[0].hitpoints = MUCH;
    const UnitId near = put(m, UNIT_TANK, 1, WEST - 8, 192, 0), far = put(m, UNIT_TANK, 1, WEST - 14, 192, 0);
    const UnitId sent = put(m, UNIT_TANK, 1, WEST - 5 * SIDE, 192, 0);
    const UnitId harvester = put(m, UNIT_HARVESTER, 1, WEST - 4, 0, 0);
    const UnitId by = put(m, UNIT_LAUNCHER, 0, WEST + 9, 192, 0);
    order(m, ORDER_MOVE, sent, WEST - 12 - 5 * SIDE, (Target){0});
    match_order(m, &(Order){.kind = ORDER_ATTACK, .player = 0, .units = &by, .count = 1, .target = {TARGET_BUILDING, 0, yard}});
    run(m, 400);
    CHECK(of(m, near)->mission == MISSION_DEFEND && of(m, near)->target.id == by && of(m, far)->mission == MISSION_NONE);
    run(m, 3000);
    CHECK(!of(m, by) && m->buildings[0].hitpoints < MUCH);
    run(m, 6000);
    CHECK(of(m, near)->tile == WEST - 8 && of(m, near)->mission == MISSION_NONE && of(m, far)->tile == WEST - 14);
    CHECK(of(m, sent)->tile == WEST - 12 - 5 * SIDE && of(m, harvester)->tile == WEST - 4);
    match_free(m);
    return true;
}

// ORDER_ADVANCE stops at an enemy and goes on; ORDER_MOVE passes him by.
static bool advancing(void) {
    for (int advance = 0; advance < 2; advance++) {
        Match *m = flat(GROUND_SAND, 5);
        const UnitId quad = put(m, UNIT_QUAD, 0, WEST, 64, 0), prey = put(m, UNIT_MCV, 1, WEST + 12 + 2 * SIDE, 0, 20);
        const UnitId tank = put(m, UNIT_TANK, 0, WEST + 6 * SIDE, 64, 0);
        order(m, advance ? ORDER_ADVANCE : ORDER_MOVE, quad, WEST + 30, (Target){0});
        run(m, 6000);
        CHECK(of(m, quad)->tile == WEST + 30 && of(m, quad)->mission == MISSION_NONE);
        CHECK((of(m, prey) == NULL) == advance);
        // What has a turret shoots while it drives.
        const UnitId next = put(m, UNIT_MCV, 1, WEST + 12 + 7 * SIDE, 0, MUCH);
        order(m, ORDER_MOVE, tank, WEST + 30 + 6 * SIDE, (Target){0});
        run(m, 3000);
        CHECK(of(m, tank)->tile == WEST + 30 + 6 * SIDE && of(m, next)->hitpoints < MUCH);
        match_free(m);
    }
    return true;
}

static bool crushing(void) {
    Match *m = flat(GROUND_SAND, 6);
    const UnitId tank = put(m, UNIT_TANK, 0, WEST, 64, 0), man = put(m, UNIT_SOLDIER, 1, WEST + 4, 0, 0);
    const UnitId own = put(m, UNIT_SOLDIER, 0, WEST + 8, 0, 0);
    match_unit(m, tank)->reload = MUCH; // that is not how he is to end
    order(m, ORDER_MOVE, tank, WEST + 12, (Target){0});
    run(m, 4000);
    CHECK(of(m, tank)->tile == WEST + 12 && !of(m, man) && of(m, own));
    for (int i = 0; i < SIDE * SIDE; i++)
        CHECK(m->tiles[i].unit == NOWHERE || of(m, m->units[m->tiles[i].unit].id)->tile == i);
    match_free(m);
    // Quads drive around him, and he who leaves in time lives.
    m = flat(GROUND_SAND, 7);
    const UnitId quad = put(m, UNIT_QUAD, 0, WEST, 64, 0), other = put(m, UNIT_SOLDIER, 1, WEST + 4, 0, MUCH);
    order(m, ORDER_MOVE, quad, WEST + 12, (Target){0});
    run(m, 4000);
    CHECK(of(m, quad)->tile == WEST + 12 && of(m, other));
    match_free(m);
    return true;
}

// Half a squad is a man, and a house loses what it had in a building.
static bool losses(void) {
    Match *m = flat(GROUND_ROCK, 8);
    const UnitId squad = put(m, UNIT_TROOPERS, 1, WEST, 0, 56), by = put(m, UNIT_TROOPER, 0, WEST + 2, 0, MUCH);
    attack(m, by, WEST);
    run(m, 200);
    CHECK(of(m, squad)->type == UNIT_TROOPER && of(m, squad)->hitpoints == unit_rules[UNIT_TROOPER].hitpoints);
    match_free(m);
    int survivors = 0;
    for (uint32_t seed = 1; seed <= 100; seed++) {
        m = flat(GROUND_ROCK, seed);
        match_build(m, BUILDING_CONSTRUCTION_YARD, 1, AT % SIDE - 2, AT / SIDE);
        for (int i = 0; i < 4; i++)
            m->tiles[AT + i / 2 * SIDE + i % 2].ground = GROUND_SLAB;
        const BuildingId trap = match_build(m, BUILDING_WINDTRAP, 1, AT % SIDE, AT / SIDE);
        const int made = m->players[1].power_made;
        match_building(m, trap)->hitpoints = 130;
        put(m, UNIT_TANK, 0, AT + 3, 192, 0);
        run(m, 60);
        while (match_building(m, trap)->hitpoints == 130) match_tick(m);
        CHECK(m->players[1].power_made < made && m->players[1].power_made > 0);
        while (match_building(m, trap)) match_tick(m);
        CHECK(!m->players[1].power_made && m->tiles[AT].ground == GROUND_ROCK);
        for (int i = 0; i < m->unit_count; i++)
            survivors += m->units[i].id && m->units[i].type == UNIT_SOLDIER;
        match_free(m);
    }
    CHECK(survivors > 60 && survivors < 140); // one in four, of 400 tiles
    return true;
}

static bool control(void) {
    int taken = 0, back = 0;
    for (uint32_t seed = 1; seed <= 100; seed++) {
        Match *m = flat(GROUND_SAND, seed);
        const UnitId tank = put(m, UNIT_TANK, 1, WEST, 192, 0), by = put(m, UNIT_DEVIATOR, 2, WEST + 6, 192, MUCH);
        attack(m, by, WEST);
        run(m, 250);
        taken += of(m, tank)->player == 2;
        if (of(m, tank)->player != 2) {
            match_free(m);
            continue;
        }
        CHECK(of(m, tank)->home == 1);
        match_remove(m, by);
        run(m, (120 - 1) * TICKS); // since it was taken a little time has gone by
        back += of(m, tank)->player == 1 && !of(m, tank)->deviation;
        CHECK(of(m, tank)->deviation < 10);
        run(m, 10 * TICKS);
        CHECK(of(m, tank)->player == 1);
        match_free(m);
    }
    CHECK(taken > 30 && taken < 75 && back > taken / 3);
    return true;
}

static bool destruct(void) {
    Match *m = flat(GROUND_SAND, 9);
    const UnitId big = put(m, UNIT_DEVASTATOR, 0, WEST, 0, 0), near = put(m, UNIT_MCV, 1, WEST + 1, 0, MUCH);
    order(m, ORDER_DESTRUCT, near, NOWHERE, (Target){0}); // it cannot
    order(m, ORDER_DESTRUCT, big, NOWHERE, (Target){0});
    run(m, TICKS + 5);
    CHECK(!of(m, big) && of(m, near)->hitpoints < MUCH - 50 && m->tiles[WEST].mark);
    match_free(m);
    return true;
}

// Before its end nobody shoots, not even with an order.
static bool peace(void) {
    Match *m = flat(GROUND_SAND, 10);
    m->peace = 1000;
    const UnitId tank = put(m, UNIT_TANK, 0, WEST, 64, 0), other = put(m, UNIT_MCV, 1, WEST + 2, 0, MUCH);
    attack(m, tank, WEST + 2);
    run(m, 999);
    CHECK(of(m, other)->hitpoints == MUCH && m->players[1].hit == NOWHERE);
    run(m, 600);
    CHECK(of(m, other)->hitpoints < MUCH);
    CHECK(m->players[1].hit == of(m, other)->tile && m->players[1].hit_tick > 999 && m->players[0].hit == NOWHERE);
    match_free(m);
    return true;
}

// A bloom opens under who is sent onto it, and that one is gone; a shot opens it
// from afar; all others go around it.
static bool blooms(void) {
    enum { BLOOM = WEST + 6 };
    Match *m = flat(GROUND_SAND, 11);
    m->tiles[BLOOM].ground = GROUND_BLOOM;
    UnitId quad = put(m, UNIT_QUAD, 0, WEST, 64, 0);
    order(m, ORDER_MOVE, quad, WEST + 12, (Target){0});
    run(m, 1500);
    CHECK(of(m, quad)->tile == WEST + 12 && !terrain_spice(m));
    CHECK(match_target(m, 0, BLOOM).kind == TARGET_BLOOM && match_target(m, 1, BLOOM).kind == TARGET_BLOOM);
    order(m, ORDER_MOVE, quad, BLOOM, (Target){0});
    run(m, 1500);
    CHECK(!of(m, quad) && terrain_spice(m) > 50 && m->tiles[BLOOM].ground == GROUND_THICK_SPICE && m->tiles[BLOOM].unit == NOWHERE);
    match_free(m);
    // Nobody shoots at it without an order.
    static const UnitType with[] = {UNIT_SOLDIER, UNIT_TANK, UNIT_TROOPERS, UNIT_LAUNCHER, UNIT_SONIC_TANK, UNIT_DEVIATOR};
    for (size_t i = 0; i < sizeof with / sizeof *with; i++) {
        m = flat(GROUND_SAND, 12);
        m->tiles[BLOOM].ground = GROUND_BLOOM;
        const UnitId by = put(m, with[i], 0, WEST + 1, 64, 0); // rockets fly over what is closer
        run(m, 1000);
        CHECK(m->tiles[BLOOM].ground == GROUND_BLOOM);
        attack(m, by, BLOOM);
        run(m, 6000);
        CHECK(terrain_spice(m) > 50 && m->tiles[BLOOM].ground != GROUND_BLOOM && of(m, by) && of(m, by)->mission == MISSION_NONE);
        match_free(m);
    }
    // One across the only way does not close it, and a group of four that is sent
    // to one loses only the first.
    m = flat(GROUND_SAND, 13);
    for (int y = 0; y < SIDE; y++)
        m->tiles[y * SIDE + BLOOM % SIDE].ground = y == BLOOM / SIDE ? GROUND_BLOOM : GROUND_MOUNTAIN;
    search_ground_changed(m);
    UnitId four[4];
    for (int i = 0; i < 4; i++)
        four[i] = put(m, UNIT_TANK, 0, WEST + SIDE * (i - 2), 64, 0);
    match_order(m, &(Order){.kind = ORDER_MOVE, .player = 0, .tile = WEST + 12, .units = four, .count = 4});
    run(m, 6000);
    int left = 0;
    for (int i = 0; i < 4; i++)
        left += of(m, four[i]) && of(m, four[i])->tile % SIDE > BLOOM % SIDE;
    CHECK(left == 3);
    match_free(m);
    return true;
}

int main(int argc, char **argv) {
    (void)argv;
    show = argc > 1;
    bool good = like_classic();
    good &= guarding();
    good &= defending();
    good &= advancing();
    good &= crushing();
    good &= losses();
    good &= helping();
    good &= control();
    good &= destruct();
    good &= peace();
    good &= blooms();
    puts(good ? "PASS" : "FAIL");
    return !good;
}
