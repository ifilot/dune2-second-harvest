// Aircraft (air.c): how fast they are, what carryalls carry and where to, the
// attacks of the ornithopters, who shoots at them, and that a saved match goes on
// with all of it. Needs nothing of the game.
#include "match.h"
#include "record.h"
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

enum { SIDE = 64, SECOND = TICKS };
#define AT(x, y) ((y) * SIDE + (x))

static Match *flat(House house, int credits, uint32_t seed) {
    const House houses[2] = {house, HOUSE_HARKONNEN};
    Match *m = match_new(&(MatchSetup){.width = SIDE, .height = SIDE, .seed = seed, .houses = houses, .player_count = 2,
                                       .credits = credits});
    for (int i = 0; i < SIDE * SIDE; i++)
        m->tiles[i].ground = GROUND_ROCK;
    search_ground_changed(m);
    return m;
}

// Whoever is picked up or set down is right below the carryall, and points the same way.
static int lifted, landed, aslant;
static void line_up(Match *m) {
    enum { MOST = 64 };
    Work before[MOST] = {0};
    UnitId ids[MOST] = {0};
    for (int i = 0; i < m->unit_count && i < MOST; i++)
        ids[i] = m->units[i].id, before[i] = m->units[i].work;
    match_tick(m);
    for (int i = 0; i < m->unit_count && i < MOST; i++) {
        const Unit *u = m->units + i;
        const bool was = before[i] == WORK_CARRIED, is = u->work == WORK_CARRIED;
        if (!u->id || u->id != ids[i] || was == is)
            continue;
        for (int k = 0; k < m->unit_count; k++) {
            const Unit *by = m->units + k;
            if (!is && by->id && by->type == UNIT_CARRYALL && by->x == u->x && by->y == u->y)
                landed++;
            if (is && before[i] != WORK_UNLOAD && by->id == u->partner) {
                lifted++;
                aslant += by->x != u->x || by->y != u->y || by->facing != u->facing;
            }
        }
    }
}

static void run(Match *m, int ticks) {
    while (ticks--) line_up(m);
}

static Building *put(Match *m, BuildingType type, int player, int x, int y) {
    const BuildingRule *rule = building_rules + type;
    for (int i = 0; type != BUILDING_CONSTRUCTION_YARD && i < rule->width * rule->height; i++)
        m->tiles[AT(x + i % rule->width, y + i / rule->width)].ground = GROUND_SLAB;
    Building *b = match_building(m, match_build(m, type, player, x, y));
    if (b)
        b->hitpoints = rule->hitpoints;
    return b;
}

static void go(Match *m, OrderKind kind, const UnitId *units, int count, int tile) {
    match_order(m, &(Order){.kind = kind, .tile = tile, .units = units, .count = count});
}

static void order(Match *m, OrderKind kind, const Building *b, int product, int count, int tile) {
    match_order(m, &(Order){.kind = kind, .player = b->player, .building = b->id, .product = product, .count = count, .tile = tile, .on = true});
}


static int way(const Unit *u, int x, int y) {
    const int dx = abs(u->x / TILE - x), dy = abs(u->y / TILE - y);
    return dx > dy ? dx : dy;
}

static void spice(Match *m, int x, int y, int size) {
    for (int i = 0; i < size * size; i++) {
        m->tiles[AT(x + i % size, y + i / size)].ground = GROUND_THICK_SPICE;
        m->tiles[AT(x + i % size, y + i / size)].image = 65;
    }
    search_ground_changed(m);
}

// ---- Flying ----

static bool flies(void) {
    Match *m = flat(HOUSE_ATREIDES, 0, 1);
    // Over everything, 48/256 tile in each tick, and none of them has a tile.
    for (int i = 0; i < SIDE; i++)
        m->tiles[AT(20, i)].ground = GROUND_MOUNTAIN;
    search_ground_changed(m);
    const UnitId tank = match_place(m, UNIT_TANK, 0, 10, 10, 0), id = match_place(m, UNIT_THOPTER, 0, 10, 10, 64);
    CHECK(id && m->tiles[AT(10, 10)].unit == (int)(match_unit(m, tank) - m->units));
    go(m, ORDER_MOVE, &id, 1, AT(50, 10));
    run(m, 60);
    const int32_t x = match_unit(m, id)->x;
    run(m, 60);
    CHECK(match_unit(m, id)->x - x == 60 * 48 && match_unit(m, id)->y / TILE == 10);
    CHECK(m->tiles[match_unit(m, id)->tile].unit == NOWHERE);
    // It stays where it was sent, but it does not stand still.
    run(m, 10 * SECOND);
    CHECK(match_unit(m, id)->goal == NOWHERE);
    int far = 0, moved = 0;
    for (int i = 0; i < 60 * SECOND; i++) {
        const Unit *u = match_unit(m, id);
        far = way(u, 50, 10) > far ? way(u, 50, 10) : far;
        moved += u->x != u->old_x || u->y != u->old_y;
        match_tick(m);
    }
    CHECK(far <= 6 && moved == 60 * SECOND);
    // Many to one place, also at the edge of the map: they do not meet there.
    UnitId ids[9];
    for (int i = 0; i < 9; i++) ids[i] = match_place(m, UNIT_THOPTER, 0, 30, 30, 0);
    go(m, ORDER_MOVE, ids, 9, AT(63, 63));
    run(m, 20 * SECOND);
    for (int i = 0; i < 9; i++)
        CHECK(way(match_unit(m, ids[i]), 63, 63) < 12);
    // Together with others that drive.
    const UnitId both[2] = {tank, id};
    go(m, ORDER_MOVE, both, 2, AT(12, 30));
    run(m, 60 * SECOND);
    CHECK(match_unit(m, tank)->tile == AT(12, 30) && way(match_unit(m, id), 12, 30) < 8);
    match_free(m);
    return true;
}

// ---- Carryalls ----

static int32_t credits_after(bool carryall, int minutes, int *loads) {
    Match *m = flat(HOUSE_ATREIDES, 0, 2);
    put(m, BUILDING_CONSTRUCTION_YARD, 0, 5, 5);
    put(m, BUILDING_REFINERY, 0, 7, 5);
    put(m, BUILDING_SILO, 0, 10, 5);
    put(m, BUILDING_SILO, 0, 12, 5);
    put(m, BUILDING_WINDTRAP, 0, 5, 7);
    spice(m, 40, 40, 14);
    if (carryall)
        match_place(m, UNIT_CARRYALL, 0, 9, 6, 0);
    *loads = 0;
    int32_t all = 0;
    bool had = false;
    for (int i = 0; i < minutes * 60 * SECOND; i++) {
        line_up(m);
        all += m->players[0].credits; // nothing is lost when the storage is full
        m->players[0].credits = 0;
        bool has = false;
        for (int k = 0; k < m->unit_count; k++)
            has |= m->units[k].id && m->units[k].work == WORK_CARRIED;
        *loads += has && !had;
        had = has;
    }
    for (int i = 0; i < m->unit_count; i++)
        if (m->units[i].id && m->units[i].type == UNIT_HARVESTER && !unit_inside(m->units + i) &&
            m->tiles[m->units[i].tile].unit != i)
            all = -1; // it has its tile again
    match_free(m);
    return all;
}

static bool harvests(void) {
    int loads, none;
    const int32_t driven = credits_after(false, 15, &none), carried = credits_after(true, 15, &loads);
    // The first flight is the one that brings the harvester.
    printf("spice from far away in 15 minutes: %d credits, with a carryall %d in %d flights\n", (int)driven, (int)carried, loads);
    CHECK(none == 1 && loads >= 5 && driven > 0 && carried > driven * 5 / 4);
    return true;
}

static bool carries(void) {
    Match *m = flat(HOUSE_ATREIDES, 5000, 3);
    put(m, BUILDING_CONSTRUCTION_YARD, 0, 5, 5);
    const Building *b = put(m, BUILDING_REPAIR, 0, 7, 5);
    UnitId tank = match_place(m, UNIT_TANK, 0, 50, 50, 0), id = match_place(m, UNIT_CARRYALL, 0, 9, 9, 0);
    // Nobody gives it orders, and nobody who only drives somewhere gets it.
    go(m, ORDER_MOVE, &id, 1, AT(50, 9));
    go(m, ORDER_MOVE, &tank, 1, AT(50, 30));
    run(m, 10 * SECOND);
    CHECK(way(match_unit(m, id), 9, 9) < 8 && !match_unit(m, id)->partner);
    match_unit(m, tank)->hitpoints = 50;
    go(m, ORDER_MOVE, &tank, 1, b->tile);
    for (int i = 0; i < 20 * SECOND && match_unit(m, tank)->work != WORK_CARRIED; i++) run(m, 1);
    CHECK(match_unit(m, tank)->work == WORK_CARRIED && way(match_unit(m, tank), 10, 5) > 10);
    for (int i = 0; i < 20 * SECOND && !b->inside; i++) run(m, 1);
    CHECK(b->inside == tank && match_unit(m, tank)->work == WORK_UNLOAD);
    run(m, 60 * SECOND);
    CHECK(match_unit(m, tank)->hitpoints == unit_rules[UNIT_TANK].hitpoints && match_unit(m, tank)->work == WORK_NONE);
    // An order while it is in the air: it is set down there, or beside who is there.
    const UnitId other = match_place(m, UNIT_TANK, 0, 40, 20, 0);
    match_unit(m, tank)->hitpoints = 50;
    go(m, ORDER_MOVE, &tank, 1, AT(50, 50));
    run(m, 60 * SECOND);
    go(m, ORDER_MOVE, &tank, 1, b->tile);
    for (int i = 0; i < 20 * SECOND && match_unit(m, tank)->work != WORK_CARRIED; i++) run(m, 1);
    CHECK(match_unit(m, tank)->work == WORK_CARRIED);
    go(m, ORDER_MOVE, &tank, 1, AT(40, 20));
    run(m, 10 * SECOND);
    CHECK(match_unit(m, tank)->work == WORK_NONE && way(match_unit(m, tank), 40, 20) == 1 && match_unit(m, other)->tile == AT(40, 20));
    CHECK(m->tiles[match_unit(m, tank)->tile].unit == (int)(match_unit(m, tank) - m->units));
    // The facility is gone when it gets there.
    go(m, ORDER_MOVE, &tank, 1, AT(55, 55));
    run(m, 60 * SECOND);
    go(m, ORDER_MOVE, &tank, 1, b->tile);
    for (int i = 0; i < 20 * SECOND && match_unit(m, tank)->work != WORK_CARRIED; i++) run(m, 1);
    match_demolish(m, b->id);
    run(m, 10 * SECOND);
    CHECK(match_unit(m, tank)->work == WORK_NONE && !match_unit(m, id)->partner && m->tiles[match_unit(m, tank)->tile].unit != NOWHERE);
    // What it carries is lost with it.
    b = put(m, BUILDING_REPAIR, 0, 7, 5);
    go(m, ORDER_MOVE, &tank, 1, AT(55, 55));
    run(m, 60 * SECOND);
    go(m, ORDER_MOVE, &tank, 1, b->tile);
    for (int i = 0; i < 20 * SECOND && match_unit(m, tank)->work != WORK_CARRIED; i++) run(m, 1);
    CHECK(match_unit(m, tank)->work == WORK_CARRIED);
    aircraft_hit(m, match_unit(m, id), 1);
    CHECK(!match_unit(m, tank) && match_unit(m, id)->fuse);
    run(m, 2 * SECOND);
    CHECK(!match_unit(m, id));
    match_free(m);
    return true;
}

// ---- Ornithopters ----

static bool attacks(void) {
    Match *m = flat(HOUSE_ATREIDES, 0, 4);
    UnitId ids[4];
    for (int i = 0; i < 4; i++) ids[i] = match_place(m, UNIT_THOPTER, 0, 10 + i, 10, 64);
    const UnitId tank = match_place(m, UNIT_TANK, 1, 40, 40, 0);
    // From so far away they do not see it, and it cannot do anything against them.
    run(m, 10 * SECOND);
    CHECK(!match_unit(m, ids[0])->target.kind);
    match_order(m, &(Order){.kind = ORDER_ATTACK, .units = ids, .count = 4, .target = match_target(m, 0, AT(40, 40))});
    match_unit(m, tank)->hitpoints = 1500; // so that there is something to see
    const uint32_t begin = m->tick;
    int least = SIDE, most = 0;
    while (match_unit(m, tank) && m->tick - begin < 120 * SECOND) {
        match_tick(m);
        if (m->tick - begin > 15 * SECOND) {
            const int far = way(match_unit(m, ids[0]), 40, 40);
            least = far < least ? far : least;
            most = far > most ? far : most;
        }
    }
    printf("4 ornithopters against a tank: %d seconds, from %d to %d tiles away from it\n", (int)(m->tick - begin) / SECOND, least, most);
    CHECK(!match_unit(m, tank) && least <= 6 && most >= 7 && most < 20);
    for (int i = 0; i < 4; i++)
        CHECK(match_unit(m, ids[i]) && match_unit(m, ids[i])->hitpoints == unit_rules[UNIT_THOPTER].hitpoints);
    run(m, 5 * SECOND);
    CHECK(!match_unit(m, ids[0])->target.kind && match_unit(m, ids[0])->mission == MISSION_NONE);
    // On its way with Q it fights who is there, and then goes on.
    const UnitId man = match_place(m, UNIT_SOLDIER, 1, 40, 25, 0);
    go(m, ORDER_MOVE, ids, 4, AT(10, 25));
    run(m, 20 * SECOND);
    go(m, ORDER_ADVANCE, ids, 4, AT(58, 25));
    run(m, 60 * SECOND);
    CHECK(!match_unit(m, man) && way(match_unit(m, ids[0]), 58, 25) < 9);
    match_free(m);
    return true;
}

// So many against a rocket turret: how many are left when one side is gone.
static int against_turret(int count) {
    Match *m = flat(HOUSE_ATREIDES, 0, 5);
    UnitId ids[16];
    put(m, BUILDING_CONSTRUCTION_YARD, 1, 28, 34);
    put(m, BUILDING_ROCKET_TURRET, 1, 30, 33);
    for (int i = 0; i < count; i++) ids[i] = match_place(m, UNIT_THOPTER, 0, 5, 20 + i, 64);
    match_order(m, &(Order){.kind = ORDER_ATTACK, .units = ids, .count = count, .target = match_target(m, 0, AT(30, 33))});
    int left = count;
    while (left && match_target(m, 0, AT(30, 33)).kind && m->tick < 120 * SECOND) {
        match_tick(m);
        left = 0;
        for (int i = 0; i < count; i++) left += match_unit(m, ids[i]) != NULL;
    }
    match_free(m);
    return left;
}

// By themselves: a harvester without turrets, then the one beside them, then buildings.
static bool hunts(void) {
    enum { MANY = 6 };
    Match *m = flat(HOUSE_ATREIDES, 0, 11);
    put(m, BUILDING_CONSTRUCTION_YARD, 1, 28, 34);
    put(m, BUILDING_TURRET, 1, 30, 33);
    const UnitId guarded = match_place(m, UNIT_HARVESTER, 1, 31, 30, 0), alone = match_place(m, UNIT_HARVESTER, 1, 60, 60, 0);
    UnitId ids[MANY + 1];
    for (int i = 0; i < MANY; i++) ids[i] = match_place(m, UNIT_THOPTER, 0, 5 + i, 10, 64);
    ids[MANY] = match_place(m, UNIT_TANK, 0, 5, 5, 0);
    go(m, ORDER_MOVE, ids + MANY, 1, AT(20, 5));
    m->peace = 5 * SECOND;
    go(m, ORDER_HUNT, ids, MANY + 1, NOWHERE);
    CHECK(match_unit(m, ids[MANY])->goal == AT(20, 5) && match_unit(m, ids[MANY])->mission == MISSION_NONE);
    run(m, 5 * SECOND - 10);
    CHECK(match_unit(m, ids[0])->mission == MISSION_HUNT && !match_unit(m, ids[0])->target.kind && way(match_unit(m, ids[0]), 5, 10) < 9);
    run(m, SECOND);
    for (int i = 0; i < MANY; i++)
        CHECK(match_unit(m, ids[i])->target.id == alone);
    while (match_unit(m, alone) && m->tick < 60 * SECOND) run(m, 1);
    CHECK(!match_unit(m, alone) && match_unit(m, guarded));
    while (match_unit(m, guarded) && m->tick < 120 * SECOND) run(m, 1);
    CHECK(!match_unit(m, guarded));
    while (m->tick < 600 * SECOND && (match_target(m, 0, AT(30, 33)).kind || match_target(m, 0, AT(28, 34)).kind)) run(m, 1);
    CHECK(!match_target(m, 0, AT(30, 33)).kind && !match_target(m, 0, AT(28, 34)).kind);
    // Nothing is left: they stay there, and go on when there is something again.
    run(m, 30 * SECOND);
    int one = 0;
    while (one < MANY && !match_unit(m, ids[one])) one++;
    CHECK(one < MANY && match_unit(m, ids[one])->mission == MISSION_HUNT && way(match_unit(m, ids[one]), 30, 33) < 25);
    const UnitId next = match_place(m, UNIT_HARVESTER, 1, 5, 60, 0);
    run(m, SECOND);
    CHECK(match_unit(m, ids[one])->target.id == next);
    // Until another order.
    go(m, ORDER_STOP, ids, MANY, NOWHERE);
    run(m, 5 * SECOND);
    CHECK(match_unit(m, ids[one])->mission == MISSION_NONE && !match_unit(m, ids[one])->target.kind);
    match_free(m);
    return true;
}

// ---- Who shoots at them ----

// How many of ten ornithopters that fly past, or stay there, come through, and the
// shots at them.
static int past(UnitType type, BuildingType turret, bool stay, int *shots) {
    enum { MANY = 10 };
    Match *m = flat(HOUSE_ATREIDES, 0, 5);
    UnitId ids[MANY];
    if (type != UNIT_TYPES)
        for (int i = 0; i < 4; i++) match_place(m, type, 1, 30 + i, 33, 0);
    else {
        put(m, BUILDING_CONSTRUCTION_YARD, 1, 28, 34);
        put(m, BUILDING_WINDTRAP, 1, 26, 34);
        put(m, turret, 1, 30, 33);
    }
    // They hold out, so that this is about how well they shoot.
    for (int i = 0; i < m->unit_count; i++) m->units[i].hitpoints = 30000;
    for (int i = 0; i < m->building_count; i++) m->buildings[i].hitpoints = 30000;
    for (int i = 0; i < MANY; i++) ids[i] = match_place(m, UNIT_THOPTER, 0, 2, 26 + i, 64);
    go(m, ORDER_MOVE, ids, MANY, AT(stay ? 31 : 58, 30));
    *shots = 0;
    uint32_t heard = m->noise_count;
    for (int i = 0; i < (stay ? 30 : 15) * SECOND; i++) {
        match_tick(m);
        for (; heard != m->noise_count; heard++)
            *shots += m->noises[heard % NOISES].kind == NOISE_SHOT && m->noises[heard % NOISES].player == 1;
    }
    int left = 0;
    for (int i = 0; i < MANY; i++) left += match_unit(m, ids[i]) != NULL;
    match_free(m);
    return left;
}

static bool shot_down(void) {
    int shots;
    const int two = against_turret(2), six = against_turret(6);
    printf("ornithopters left after an attack on a rocket turret: %d of 2, %d of 6\n", two, six);
    CHECK(!two && six > 3);
    static const UnitType units[] = {UNIT_TANK, UNIT_TRIKE, UNIT_INFANTRY, UNIT_SIEGE_TANK, UNIT_DEVASTATOR, UNIT_SONIC_TANK, UNIT_DEVIATOR};
    for (size_t i = 0; i < sizeof units / sizeof *units; i++)
        CHECK(past(units[i], 0, true, &shots) == 10 && !shots);
    static const struct {
        const char *name;
        UnitType type;
        BuildingType turret;
    } against[] = {{"4 launchers", UNIT_LAUNCHER, 0}, {"4 squads of troopers", UNIT_TROOPERS, 0},
                   {"a turret", UNIT_TYPES, BUILDING_TURRET}, {"a rocket turret", UNIT_TYPES, BUILDING_ROCKET_TURRET}};
    for (size_t i = 0; i < sizeof against / sizeof *against; i++) {
        int more;
        const int left = past(against[i].type, against[i].turret, false, &shots), stay = past(against[i].type, against[i].turret, true, &more);
        printf("%s against 10 ornithopters: %d come past (%d shots), %d are left after 30 seconds there (%d shots)\n",
               against[i].name, left, shots, stay, more);
        // The small rockets of troopers take only 4 points of 25.
        CHECK(shots && more && (against[i].turret == BUILDING_TURRET || stay < (against[i].type == UNIT_TROOPERS ? 10 : 7)));
    }
    // One that comes down hurts who is below, is no target any more and leaves a wreck.
    Match *m = flat(HOUSE_ATREIDES, 0, 6);
    const UnitId id = match_place(m, UNIT_CARRYALL, 0, 30, 30, 0);
    aircraft_hit(m, match_unit(m, id), 1);
    const Target target = {TARGET_UNIT, 0, id};
    CHECK(match_unit(m, id)->fuse && !target_open(m, 1, target));
    run(m, 2 * SECOND);
    CHECK(!match_unit(m, id));
    int fallen = 0;
    for (int i = 0; i < m->blast_count; i++) fallen += m->blasts[i].kind == BLAST_FALLEN;
    CHECK(fallen == 1);
    match_free(m);
    return true;
}

// ---- Factory, starport and saving ----

static bool made(void) {
    Match *m = flat(HOUSE_ATREIDES, 9000, 7);
    put(m, BUILDING_CONSTRUCTION_YARD, 0, 5, 5);
    for (int i = 0; i < 4; i++) put(m, BUILDING_WINDTRAP, 0, 5 + 2 * i, 7);
    Building *b = put(m, BUILDING_HI_TECH, 0, 7, 5);
    CHECK(building_offers(m, b, UNIT_CARRYALL) && !building_offers(m, b, UNIT_THOPTER));
    order(m, ORDER_RALLY, b, 0, 1, AT(40, 40));
    // Also with no free tile around it.
    for (int y = 4; y < 8; y++)
        for (int x = 6; x < 11; x++)
            if (m->tiles[AT(x, y)].building == NOWHERE)
                m->tiles[AT(x, y)].ground = GROUND_WALL;
    order(m, ORDER_QUEUE, b, UNIT_CARRYALL, 1, 0);
    // The dome has a second to open before it takes off.
    for (int i = 0; i < 90 * SECOND && !b->ready; i++) match_tick(m);
    CHECK(b->ready && !m->unit_count);
    run(m, SECOND - 10);
    CHECK(b->state == BUILDING_READY && !m->unit_count);
    run(m, 20);
    CHECK(b->state == BUILDING_IDLE && m->unit_count == 1);
    run(m, 30 * SECOND);
    CHECK(m->unit_count == 1 && m->units[0].type == UNIT_CARRYALL && way(m->units, 40, 40) < 8);
    put(m, BUILDING_IX, 0, 10, 5);
    b->level = 1;
    CHECK(building_offers(m, b, UNIT_THOPTER));
    order(m, ORDER_QUEUE, b, UNIT_THOPTER, 1, 0);
    run(m, 120 * SECOND);
    CHECK(m->units[1].id && m->units[1].type == UNIT_THOPTER && way(m->units + 1, 40, 40) < 10);
    CHECK(m->stock[UNIT_CARRYALL] >= 2 && m->stock[UNIT_THOPTER] >= 5);
    match_free(m);
    m = flat(HOUSE_HARKONNEN, 0, 8);
    put(m, BUILDING_CONSTRUCTION_YARD, 0, 5, 5);
    b = put(m, BUILDING_HI_TECH, 0, 7, 5);
    CHECK(building_makes(m, b, UNIT_CARRYALL) && !building_makes(m, b, UNIT_THOPTER) && !building_can_upgrade(m, b));
    match_free(m);
    return true;
}

static bool saves(void) {
    Skirmish s = {.match = flat(HOUSE_ATREIDES, 5000, 9), .start = AT(5, 5)}, other = {0};
    Match *m = s.match;
    put(m, BUILDING_CONSTRUCTION_YARD, 0, 5, 5);
    put(m, BUILDING_REFINERY, 0, 7, 5);
    put(m, BUILDING_CONSTRUCTION_YARD, 1, 43, 44);
    put(m, BUILDING_ROCKET_TURRET, 1, 45, 45);
    spice(m, 40, 20, 10);
    s.computers = match_room(NULL, 1, sizeof *s.computers);
    match_place(m, UNIT_CARRYALL, 0, 9, 9, 0);
    UnitId ids[3];
    for (int i = 0; i < 3; i++) ids[i] = match_place(m, UNIT_THOPTER, 0, 20 + i, 40, 0);
    match_order(m, &(Order){.kind = ORDER_ATTACK, .units = ids, .count = 3, .target = match_target(m, 0, AT(45, 45))});
    int carried = 0, steered = 0, falling = 0, away = 0;
    for (int i = 0; i < 400; i++) {
        for (int k = 0; k < (i < 200 ? 5 : 101); k++) {
            match_tick(m);
            if (other.match)
                match_tick(other.match);
        }
        CHECK(!other.match || match_sum(m) == match_sum(other.match));
        for (int k = 0; k < m->unit_count; k++) {
            carried += m->units[k].work == WORK_CARRIED;
            falling += m->units[k].fuse > 0;
            away += m->units[k].away;
        }
        for (int k = 0; k < m->shot_count; k++) steered += m->shots[k].at.kind != TARGET_NONE;
        skirmish_free(&other);
        Record r = {0};
        CHECK(record_skirmish(&r, &s));
        r.reads = true;
        CHECK(record_skirmish(&r, &other) && r.at == r.size && match_sum(m) == match_sum(other.match));
        free(r.data);
    }
    printf("saved 400 times: %d with a load, %d rockets after aircraft, %d falling, %d turning away\n", carried, steered, falling, away);
    CHECK(carried && steered && away);
    skirmish_free(&s);
    skirmish_free(&other);
    return true;
}

// ---- The mouse ----

static void click(View *v, MouseButton button, const Unit *u) {
    int x, y;
    unit_dot(v->match, u, 1, &x, &y);
    view_pointer(v, (int)((x - v->x) * v->zoom), (int)((y - v->y) * v->zoom));
    view_button(v, button, true, 0);
    view_button(v, button, false, 0);
    view_step(v, 1); // so that two are not a double click
}

static bool clicks(void) {
    static Art none;
    Match *m = flat(HOUSE_ATREIDES, 0, 10);
    const UnitId thopter = match_place(m, UNIT_THOPTER, 0, 20, 20, 0), carryall = match_place(m, UNIT_CARRYALL, 0, 24, 20, 0);
    const UnitId launcher = match_place(m, UNIT_LAUNCHER, 0, 20, 24, 0), tank = match_place(m, UNIT_TANK, 0, 24, 24, 0);
    const UnitId enemy = match_place(m, UNIT_THOPTER, 1, 28, 22, 0);
    View v;
    view_open(&v, &none, 0);
    view_size(&v, 1280, 720);
    view_match(&v, m, AT(24, 22));
    click(&v, MOUSE_LEFT, match_unit(m, carryall));
    CHECK(!v.selected.count);
    click(&v, MOUSE_LEFT, match_unit(m, thopter));
    CHECK(v.selected.count == 1 && v.selected.ids[0] == thopter);
    view_select_all(&v);
    CHECK(v.selected.count == 3);
    view_hunt(&v);
    CHECK(match_unit(m, thopter)->mission == MISSION_HUNT && match_unit(m, tank)->mission == MISSION_NONE);
    view_stop(&v);
    // A tank cannot shoot at it and is sent there, a launcher attacks it.
    click(&v, MOUSE_LEFT, match_unit(m, tank));
    click(&v, MOUSE_RIGHT, match_unit(m, enemy));
    CHECK(match_unit(m, tank)->mission == MISSION_NONE && match_unit(m, tank)->goal == AT(28, 22));
    click(&v, MOUSE_LEFT, match_unit(m, launcher));
    click(&v, MOUSE_RIGHT, match_unit(m, enemy));
    CHECK(match_unit(m, launcher)->mission == MISSION_ATTACK && match_unit(m, launcher)->target.id == enemy);
    // One that falls cannot be selected any more.
    click(&v, MOUSE_LEFT, match_unit(m, thopter));
    aircraft_hit(m, match_unit(m, thopter), 1);
    view_step(&v, 1);
    CHECK(!v.selected.count);
    view_close(&v);
    match_free(m);
    return true;
}

static Unit *first(const Match *m, UnitType type) {
    for (int i = 0; i < m->unit_count; i++)
        if (m->units[i].id && m->units[i].type == type)
            return m->units + i;
    return NULL;
}

// A new harvester comes from the nearest edge, into its refinery, and who brought it leaves.
static bool brings(void) {
    Match *m = flat(HOUSE_ATREIDES, 0, 12);
    put(m, BUILDING_CONSTRUCTION_YARD, 0, 50, 20);
    spice(m, 40, 30, 6);
    for (int again = 0; again < 2; again++) {
        Building *b = again ? NULL : put(m, BUILDING_REFINERY, 0, 52, 20);
        for (int i = 0; i < m->building_count && !b; i++)
            b = m->buildings[i].type == BUILDING_REFINERY ? m->buildings + i : NULL;
        for (int i = 0; i <= HARVESTER_TIME && !first(m, UNIT_HARVESTER); i++)
            match_tick(m);
        Unit *u = first(m, UNIT_HARVESTER);
        const Unit *by = first(m, UNIT_CARRYALL);
        CHECK(b && u && by && by->visits && u->work == WORK_CARRIED && !u->load && by->x / TILE >= SIDE - 2 && by->y / TILE == 20);
        for (int i = 0; i < 10 * SECOND && u->work == WORK_CARRIED; i++) {
            match_tick(m);
            CHECK(by->x / TILE >= 51); // not over the whole map
        }
        CHECK(u->work == WORK_UNLOAD && b->inside == u->id);
        run(m, 10 * SECOND);
        CHECK(!first(m, UNIT_CARRYALL) && u->work == WORK_HARVEST && !unit_inside(u) && !b->inside);
        match_remove(m, u->id); // nobody with a refinery is without one for long
    }
    // Nobody else is fetched by it, and the player has no carryall through it.
    for (int i = 0; i <= HARVESTER_TIME && !first(m, UNIT_HARVESTER); i++)
        match_tick(m);
    Unit *u = first(m, UNIT_HARVESTER);
    CHECK(u && u->work == WORK_CARRIED);
    const UnitId other = match_place(m, UNIT_HARVESTER, 0, 20, 50, 0);
    match_unit(m, other)->load = FULL_LOAD;
    match_unit(m, other)->work = WORK_RETURN;
    run(m, 5 * SECOND);
    CHECK(!match_unit(m, other)->partner && !first(m, UNIT_CARRYALL));
    match_free(m);
    // Without its refinery the harvester is set down where there is a place.
    m = flat(HOUSE_ATREIDES, 0, 13);
    put(m, BUILDING_CONSTRUCTION_YARD, 0, 30, 20);
    const BuildingId gone = put(m, BUILDING_REFINERY, 0, 32, 20)->id;
    run(m, 10);
    match_demolish(m, gone);
    run(m, 20 * SECOND);
    u = first(m, UNIT_HARVESTER);
    CHECK(u && !unit_inside(u) && m->units + m->tiles[u->tile].unit == u && !first(m, UNIT_CARRYALL));
    match_free(m);
    // Shot down, both are lost, and another one comes.
    m = flat(HOUSE_ATREIDES, 0, 14);
    put(m, BUILDING_CONSTRUCTION_YARD, 0, 30, 20);
    put(m, BUILDING_REFINERY, 0, 32, 20);
    run(m, 10);
    aircraft_hit(m, first(m, UNIT_CARRYALL), 1);
    CHECK(!first(m, UNIT_HARVESTER));
    run(m, HARVESTER_TIME + 10 * SECOND);
    CHECK(first(m, UNIT_HARVESTER) && !first(m, UNIT_CARRYALL));
    match_free(m);
    return true;
}

static void wall_in(Match *m, const Building *b, Ground ground) {
    const BuildingRule *rule = building_rules + b->type;
    for (int y = b->tile / SIDE - 1; y <= b->tile / SIDE + rule->height; y++)
        for (int x = b->tile % SIDE - 1; x <= b->tile % SIDE + rule->width; x++)
            if (m->tiles[AT(x, y)].ground != GROUND_BUILDING)
                m->tiles[AT(x, y)].ground = (uint8_t)ground;
    search_ground_changed(m);
}

// Nobody stays locked in: a carryall fetches them, and one from outside when there is none.
static bool frees(bool carryall, BuildingType type, UnitType made, bool rally) {
    Match *m = flat(HOUSE_ATREIDES, 9000, 15);
    put(m, BUILDING_CONSTRUCTION_YARD, 0, 10, 10);
    put(m, BUILDING_WINDTRAP, 0, 12, 10);
    put(m, BUILDING_WINDTRAP, 0, 10, 12);
    Building *b = put(m, type, 0, 14, 10);
    CHECK(b);
    if (made == UNIT_HARVESTER)
        spice(m, 40, 40, 6);
    for (int i = 0; i < SIDE * SIDE; i++)
        m->tiles[i].seen = 1;
    const UnitId own = carryall ? match_place(m, UNIT_CARRYALL, 0, 20, 20, 0) : 0;
    wall_in(m, b, type == BUILDING_BARRACKS ? GROUND_WALL : GROUND_MOUNTAIN); // soldiers climb
    if (rally)
        match_order(m, &(Order){.kind = ORDER_RALLY, .building = b->id, .tile = AT(40, 20)});
    if (type == BUILDING_REPAIR) { // brought there by hand
        Unit *u = match_unit(m, match_place(m, made, 0, 30, 30, 0));
        m->tiles[u->tile].unit = NOWHERE;
        u->tile = b->tile;
        u->hitpoints /= 2;
        u->work = WORK_UNLOAD;
        u->dock = b->id;
        b->inside = u->id;
    } else if (type == BUILDING_STARPORT) {
        b->queue = match_room(NULL, 2, sizeof *b->queue);
        b->prices = match_room(NULL, 2, sizeof *b->prices);
        b->queue[0] = b->queue[1] = made;
        b->queue_count = b->queue_room = b->landed = 2;
        b->ready = true;
    } else if (type != BUILDING_REFINERY)
        order(m, ORDER_QUEUE, b, made, 1, NOWHERE);
    bool visited = false, carried = false;
    int ticks = 0;
    const Unit *u = NULL;
    for (; ticks < 3 * 60 * SECOND; ticks++) {
        match_tick(m);
        int there = 0;
        for (int i = 0; i < m->unit_count; i++) {
            visited |= m->units[i].id && m->units[i].visits && type != BUILDING_REFINERY;
            if (m->units[i].id && m->units[i].type == made) {
                u = m->units + i;
                there += !unit_inside(u);
                carried |= u->work == WORK_CARRIED;
            }
        }
        if (there == (type == BUILDING_STARPORT ? 2 : 1))
            break;
    }
    CHECK(u && carried && !b->inside && !b->ready);
    // With two to fetch, the second does not wait for the one that has the first.
    CHECK(type == BUILDING_REFINERY || visited == (!carryall || type == BUILDING_STARPORT));
    CHECK(m->units + m->tiles[u->tile].unit == u && u->hitpoints == unit_rules[made].hitpoints);
    run(m, 20 * SECOND);
    CHECK(!rally || way(u, 40, 20) <= 2);
    CHECK(made != UNIT_HARVESTER || u->work == WORK_HARVEST);
    for (int i = 0; i < m->unit_count; i++)
        CHECK(!m->units[i].id || !m->units[i].visits);
    CHECK(!own || (match_unit(m, own) && !match_unit(m, own)->partner));
    match_free(m);
    return true;
}

static bool frees_all(void) {
    bool good = true;
    for (int i = 0; i < 4; i++) {
        good &= frees(i & 1, BUILDING_HEAVY_FACTORY, UNIT_TANK, i & 2);
        good &= frees(i & 1, BUILDING_LIGHT_FACTORY, UNIT_TRIKE, i & 2);
        good &= frees(i & 1, BUILDING_BARRACKS, UNIT_SOLDIER, i & 2);
        good &= frees(i & 1, BUILDING_REPAIR, UNIT_TANK, i & 2);
        good &= frees(i & 1, BUILDING_STARPORT, UNIT_TANK, i & 2);
    }
    good &= frees(false, BUILDING_REFINERY, UNIT_HARVESTER, false);
    good &= frees(true, BUILDING_REFINERY, UNIT_HARVESTER, false);
    return good;
}

int main(void) {
    bool good = flies();
    good &= frees_all();
    good &= brings();
    good &= harvests();
    good &= carries();
    good &= attacks();
    good &= hunts();
    good &= shot_down();
    good &= made();
    good &= saves();
    good &= clicks();
    printf("%d are picked up on the ground, %d of them aslant; %d are set down\n", lifted, aslant, landed);
    good &= lifted >= 8 && landed >= 8 && !aslant;
    puts(good ? "PASS" : "FAIL");
    return !good;
}
