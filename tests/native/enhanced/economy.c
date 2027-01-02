// Building and harvesting: the times, prices and hit points against those of
// Classic 1.0.7 (economy.inc, measured by economy_reference.py), and what is
// new: the queues. Needs nothing of the game.
#include "match.h"
#include <math.h>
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

enum { SIDE = 64, RICH = 100000 };
#define AT(x, y) ((y) * SIDE + (x))

static Match *flat(House house, Ground ground, int credits, uint32_t seed) {
    const House houses[2] = {house, HOUSE_HARKONNEN};
    Match *m = match_new(&(MatchSetup){SIDE, SIDE, seed, houses, 2, credits});
    for (int i = 0; i < SIDE * SIDE; i++)
        m->tiles[i].ground = (uint8_t)ground;
    search_ground_changed(m);
    return m;
}

static void run(Match *m, int ticks) {
    while (ticks--) match_tick(m);
}

static void slabs(Match *m, int x, int y, int width, int height, int count) {
    for (int i = 0; i < width * height; i++)
        m->tiles[AT(x + i % width, y + i / width)].ground = i < count ? GROUND_SLAB : GROUND_ROCK;
}

static void order(Match *m, OrderKind kind, BuildingId b, int product, int count) {
    match_order(m, &(Order){.kind = kind, .building = b, .product = product, .count = count, .tile = NOWHERE, .on = true});
}

static void place(Match *m, BuildingId yard, int x, int y) {
    match_order(m, &(Order){.kind = ORDER_PLACE, .building = yard, .tile = AT(x, y)});
}

static bool close_to(int value, int wanted, int most) { return abs(value - wanted) <= most; }

// Against Classic.

static bool product_like(BuildingType factory, int product, int points, int ticks, int credits) {
    House house = HOUSE_ATREIDES;
    if (factory != BUILDING_CONSTRUCTION_YARD)
        while (!(unit_rules[product].houses & 1u << house)) house = (house + 1) % HOUSES;
    else if (!(building_rules[product].houses & 1u << house))
        house = HOUSE_ORDOS;
    Match *m = flat(house, GROUND_ROCK, RICH, 1);
    const BuildingId yard = match_build(m, BUILDING_CONSTRUCTION_YARD, 0, 18, 20);
    slabs(m, 20, 20, 3, 3, 9);
    const BuildingId id = factory == BUILDING_CONSTRUCTION_YARD ? yard : match_build(m, factory, 0, 20, 20);
    Building *b = match_building(m, id);
    CHECK(b && b->hitpoints == building_rules[factory].hitpoints);
    b->hitpoints = points;
    b->level = 3;
    m->players[0].built = ~0u;
    run(m, WORK_TIME);
    const int before = m->players[0].credits, begin = (int)m->tick;
    order(m, ORDER_QUEUE, id, product, 1);
    CHECK(building_queued(b, product) == 1);
    // A unit goes out of the building in the tick in which it is finished.
    while (b->queue_count && !b->ready && m->tick < 20000) match_tick(m);
    const int price = factory == BUILDING_CONSTRUCTION_YARD ? building_rules[product].cost : unit_rules[product].cost;
    CHECK(before - m->players[0].credits == price && close_to(price, credits, price / 50 + 1));
    if (!close_to((int)m->tick - begin, ticks, points == building_rules[factory].hitpoints ? 0 : WORK_TIME))
        fprintf(stderr, "building %d, product %d: %d ticks, in Classic %d\n", factory, product, (int)m->tick - begin, ticks);
    CHECK(close_to((int)m->tick - begin, ticks, points == building_rules[factory].hitpoints ? 0 : WORK_TIME));
    match_free(m);
    return true;
}

static bool place_like(BuildingType type, int bare, int points) {
    Match *m = flat(building_rules[type].houses & 1u << HOUSE_ATREIDES ? HOUSE_ATREIDES : HOUSE_ORDOS, GROUND_ROCK, RICH, 1);
    const BuildingRule *rule = building_rules + type;
    CHECK(match_build(m, BUILDING_CONSTRUCTION_YARD, 0, 18, 20));
    slabs(m, 20, 20, rule->width, rule->height, rule->width * rule->height - bare);
    CHECK(building_site(m, type, 0, 20, 20) == bare);
    const Building *b = match_building(m, match_build(m, type, 0, 20, 20));
    if (b && b->hitpoints != points)
        fprintf(stderr, "building %d, %d without slab: %d, in Classic %d\n", type, bare, b->hitpoints, points);
    CHECK(b && b->hitpoints == points);
    match_free(m);
    return true;
}

static Building *refinery(Match *m) {
    match_build(m, BUILDING_CONSTRUCTION_YARD, 0, 18, 20);
    slabs(m, 20, 20, 3, 2, 6);
    return match_building(m, match_build(m, BUILDING_REFINERY, 0, 20, 20));
}

// The harvester of a refinery comes by air; from when it has driven out of there.
static Unit *brought(Match *m, const Building *b) {
    Unit *u = NULL;
    for (int i = 0; i < m->unit_count; i++)
        if (m->units[i].type == UNIT_HARVESTER)
            u = m->units + i;
    while (u && (u->work == WORK_CARRIED || b->inside) && m->tick < 2000) match_tick(m);
    return u && !unit_inside(u) ? u : NULL;
}

static bool unload_like(int load, int points, int ticks, int credits) {
    Match *m = flat(HOUSE_ATREIDES, GROUND_ROCK, 0, 1);
    Building *b = refinery(m);
    Unit *u = brought(m, b);
    CHECK(u && !m->players[0].credits);
    b->hitpoints = points;
    u->load = load;
    u->work = WORK_RETURN;
    while (!b->inside && m->tick < 5000) match_tick(m);
    while (!unit_inside(u) && m->tick < 5000) match_tick(m);
    const int begin = (int)m->tick;
    while (b->inside && m->tick < 9000) match_tick(m);
    const int took = (int)m->tick - begin;
    CHECK(!u->load && !unit_inside(u) && m->units + m->tiles[u->tile].unit == u);
    CHECK(m->players[0].credits == 7 * load && close_to(credits, 7 * load, 1));
    if (!close_to(took, ticks, ticks / 20 + 40))
        fprintf(stderr, "load %d, %d hit points: %d ticks, in Classic %d\n", load, points, took, ticks);
    CHECK(close_to(took, ticks, ticks / 20 + 40));
    match_free(m);
    return true;
}

// In Classic a step costs the same when it does less, in whole credits; here it
// is in proportion, and the rests are kept.
static bool mend_like(UnitType type, int left, int points, int ticks, int credits) {
    Match *m = flat(HOUSE_ATREIDES, GROUND_ROCK, RICH, 1);
    match_build(m, BUILDING_CONSTRUCTION_YARD, 0, 18, 20);
    slabs(m, 20, 20, 3, 2, 6);
    Building *b = match_building(m, match_build(m, BUILDING_REPAIR, 0, 20, 20));
    b->hitpoints = points;
    const UnitId id = match_place(m, type, 0, 21, 25, 0);
    Unit *u = match_unit(m, id);
    const UnitRule *rule = unit_rules + type;
    u->hitpoints = left;
    match_order(m, &(Order){.kind = ORDER_MOVE, .tile = AT(21, 21), .units = &id, .count = 1});
    while (u->hitpoints == left && m->tick < 5000) match_tick(m);
    const int begin = (int)m->tick - WORK_TIME;
    while (u->hitpoints < rule->hitpoints && m->tick < 9000) match_tick(m);
    const int took = (int)m->tick - begin, paid = RICH - m->players[0].credits;
    const double exact = rule->cost * (double)(rule->hitpoints - left) / rule->hitpoints * rule->build_time / 4 / 128;
    if (!close_to(took, ticks, 2 * WORK_TIME) || fabs(paid - exact) > rule->cost / 128. + 1)
        fprintf(stderr, "unit %d, %d left, %d: %d ticks and %d credits, in Classic %d and %d\n", type, left, points, took, paid, ticks, credits);
    CHECK(close_to(took, ticks, 2 * WORK_TIME) && fabs(paid - exact) <= rule->cost / 128. + 1);
    CHECK(points < building_rules[BUILDING_REPAIR].hitpoints ? paid <= credits + 2 : abs(paid - credits) <= ticks / WORK_TIME / 2 + 2);
    run(m, 60);
    CHECK(!b->inside && !unit_inside(u) && !u->work && m->tiles[u->tile].unit == 0);
    match_free(m);
    return true;
}

static bool harvest_like(int ticks, int tiles) {
    enum { FIELDS = 200 };
    int64_t all = 0, moves = 0;
    for (int seed = 1; seed <= FIELDS; seed++) {
        Match *m = flat(HOUSE_ATREIDES, GROUND_THICK_SPICE, 0, (uint32_t)seed * 7919);
        const UnitId id = match_place(m, UNIT_HARVESTER, 0, 30, 30, 0);
        match_order(m, &(Order){.kind = ORDER_MOVE, .tile = AT(30, 31), .units = &id, .count = 1});
        int begin = 0, tile = NOWHERE;
        while (m->units[0].load < FULL_LOAD && m->tick < 20000) {
            match_tick(m);
            if (!begin && m->units[0].load)
                begin = (int)m->tick, moves++, tile = m->units[0].tile;
            if (begin && tile != m->units[0].tile)
                moves++, tile = m->units[0].tile;
        }
        all += (int)m->tick - begin;
        match_free(m);
    }
    printf("a full load takes %d ticks on %d tiles, in Classic %d on %d\n", (int)(all / FIELDS),
           (int)((moves + FIELDS / 2) / FIELDS), ticks, tiles);
    CHECK(close_to((int)(all / FIELDS), ticks, ticks / 25));
    return true;
}

static bool like_classic(void) {
    bool good = true;
#define PRODUCT(factory, product, points, ticks, credits) good &= product_like(factory, product, points, ticks, credits);
#define PLACE(type, bare, points) good &= place_like(type, bare, points);
#define MEND(type, left, points, ticks, credits) good &= mend_like(type, left, points, ticks, credits);
#define UNLOAD(load, points, ticks, credits) good &= unload_like(load, points, ticks, credits);
#define HARVEST(ticks, tiles) good &= harvest_like(ticks, tiles);
#include "economy.inc"
    return good;
}

// What a queue does.

static bool queues(void) {
    Match *m = flat(HOUSE_ATREIDES, GROUND_ROCK, 1000, 1);
    Player *p = m->players;
    const BuildingId yard = match_build(m, BUILDING_CONSTRUCTION_YARD, 0, 20, 20);
    Building *b = match_building(m, yard);
    order(m, ORDER_QUEUE, yard, BUILDING_REFINERY, 1); // needs a windtrap
    order(m, ORDER_QUEUE, yard, BUILDING_SLAB4, 1);    // needs an upgrade
    order(m, ORDER_QUEUE, yard, BUILDING_CONSTRUCTION_YARD, 1);
    order(m, ORDER_QUEUE, yard, -5, 1);
    order(m, ORDER_QUEUE, yard, BUILDING_TYPES, 1);
    CHECK(!b->queue_count);
    order(m, ORDER_QUEUE, yard, BUILDING_WINDTRAP, 2);
    order(m, ORDER_QUEUE, yard, BUILDING_SLAB, 3);
    match_order(m, &(Order){.kind = ORDER_UNQUEUE, .player = 1, .building = yard, .product = BUILDING_SLAB, .count = 9});
    CHECK(building_queued(b, BUILDING_WINDTRAP) == 2 && building_queued(b, BUILDING_SLAB) == 3);
    order(m, ORDER_UNQUEUE, yard, BUILDING_SLAB, 2);
    CHECK(b->queue_count == 3);
    // The one in work goes last and gives back what it has cost.
    run(m, 10 * WORK_TIME);
    CHECK(p->credits < 1000 && building_done(m, b) == 256 * 10 / 48);
    order(m, ORDER_UNQUEUE, yard, BUILDING_WINDTRAP, 1);
    CHECK(b->progress && b->queue_count == 2 && b->queue[0] == BUILDING_WINDTRAP);
    order(m, ORDER_UNQUEUE, yard, BUILDING_WINDTRAP, 1);
    CHECK(!b->progress && p->credits == 1000 && b->queue_count == 1);
    order(m, ORDER_UNQUEUE, yard, BUILDING_SLAB, 1);
    // A finished building waits for its place; the next one waits for it.
    order(m, ORDER_QUEUE, yard, BUILDING_WINDTRAP, 1);
    order(m, ORDER_QUEUE, yard, BUILDING_SLAB, 1);
    run(m, 60 * WORK_TIME);
    CHECK(b->ready && p->credits == 700 && building_done(m, b) == 256);
    place(m, yard, 20, 20); // on itself
    place(m, yard, 40, 40); // away from everything
    CHECK(b->ready);
    CHECK(building_site(m, BUILDING_WINDTRAP, 0, 22, 22) == 4 && building_site(m, BUILDING_WINDTRAP, 1, 22, 22) == NO_SITE);
    place(m, yard, 22, 22); // at a corner
    b = match_building(m, yard);
    CHECK(!b->ready && b->queue_count == 1 && p->power_made == 50 && p->built & 1u << BUILDING_WINDTRAP);
    run(m, 17 * WORK_TIME);
    CHECK(b->ready && p->credits == 695);
    place(m, yard, 24, 24);
    CHECK(m->tiles[AT(24, 24)].ground == GROUND_SLAB && m->tiles[AT(24, 24)].owner == 0);
    // Without credits it waits and goes on later.
    p->credits = 100;
    order(m, ORDER_QUEUE, yard, BUILDING_REFINERY, 1);
    run(m, 40 * WORK_TIME);
    CHECK(b->waiting && p->credits < 5 && !b->ready);
    p->credits = 700;
    run(m, 80 * WORK_TIME);
    CHECK(b->ready && !b->waiting && p->credits > 395 && p->credits <= 400);
    place(m, yard, 25, 25);
    CHECK(m->unit_count == 2 && m->units[0].type == UNIT_CARRYALL && m->units[0].visits && m->units[1].type == UNIT_HARVESTER);
    // The windtrap is lost: what needs it is not begun any more.
    b = match_building(m, yard);
    order(m, ORDER_QUEUE, yard, BUILDING_SLAB, 1);
    order(m, ORDER_QUEUE, yard, BUILDING_OUTPOST, 1);
    match_demolish(m, m->buildings[1].id);
    CHECK(!(p->built & 1u << BUILDING_WINDTRAP) && m->tiles[AT(22, 22)].ground != GROUND_BUILDING);
    run(m, 17 * WORK_TIME);
    place(m, yard, 18, 18);
    CHECK(b->queue_count == 0 || b->queue[0] == BUILDING_SLAB);
    match_free(m);
    return true;
}

static bool factories(void) {
    Match *m = flat(HOUSE_ORDOS, GROUND_ROCK, RICH, 1);
    match_build(m, BUILDING_CONSTRUCTION_YARD, 0, 20, 20);
    const BuildingId id = match_build(m, BUILDING_LIGHT_FACTORY, 0, 22, 20);
    Building *b = match_building(m, id);
    b->hitpoints = building_rules[b->type].hitpoints;
    order(m, ORDER_QUEUE, id, UNIT_TRIKE, 1); // of Atreides
    order(m, ORDER_QUEUE, id, UNIT_QUAD, 1);  // after an upgrade
    order(m, ORDER_QUEUE, id, UNIT_TANK, 1);
    CHECK(!b->queue_count && building_can_upgrade(m, b));
    const int before = m->players[0].credits;
    order(m, ORDER_UPGRADE, id, 0, 0);
    run(m, 10 * WORK_TIME);
    CHECK(b->upgrading && building_done(m, b) == 128);
    run(m, 10 * WORK_TIME);
    CHECK(!b->upgrading && b->level == 1 && before - m->players[0].credits == 200 && !building_can_upgrade(m, b));
    // Over and over, one after the other, to the rally point.
    match_order(m, &(Order){.kind = ORDER_RALLY, .building = id, .tile = AT(40, 40)});
    order(m, ORDER_QUEUE, id, UNIT_RAIDER_TRIKE, 1);
    order(m, ORDER_QUEUE, id, UNIT_QUAD, 1);
    order(m, ORDER_REPEAT, id, 0, 0);
    run(m, 2 * (40 + 48) * WORK_TIME + 40 * WORK_TIME + 5 * TICKS); // and a second for each until it is out
    CHECK(b->queue_count == 2 && b->queue[0] == UNIT_QUAD);
    int trikes = 0, quads = 0;
    for (int i = 0; i < m->unit_count; i++) {
        trikes += m->units[i].type == UNIT_RAIDER_TRIKE;
        quads += m->units[i].type == UNIT_QUAD;
    }
    CHECK(trikes == 3 && quads == 2 && m->unit_count == 5);
    match_order(m, &(Order){.kind = ORDER_REPEAT, .building = id});
    run(m, 200 * WORK_TIME);
    CHECK(!b->queue_count && m->unit_count == 7);
    for (int i = 0; i < m->unit_count; i++)
        CHECK(unit_goal_distance(m, m->units[i].tile, AT(40, 40)) <= 3);
    // Walled in it keeps the unit, and a carryall fetches it; but it drives when there is a way
    // before that.
    for (int y = 19; y <= 22; y++)
        for (int x = 19; x <= 24; x++)
            if (m->tiles[AT(x, y)].ground != GROUND_BUILDING)
                m->tiles[AT(x, y)].ground = GROUND_WALL;
    search_ground_changed(m);
    order(m, ORDER_QUEUE, id, UNIT_QUAD, 2);
    for (int i = 0; i < 120 * WORK_TIME && !b->inside; i++) match_tick(m);
    Unit *u = match_unit(m, b->inside);
    CHECK(u && u->type == UNIT_QUAD && unit_inside(u) && b->queue_count == 1 && b->state == BUILDING_READY && b->shut >= 3 * TICKS / 5);
    const UnitId out = u->id;
    for (int i = 0; i < 10 && !match_unit(m, out)->partner; i++) match_tick(m);
    CHECK(match_unit(m, out)->partner);
    m->tiles[AT(24, 22)].ground = GROUND_ROCK;
    search_ground_changed(m);
    run(m, 10);
    u = match_unit(m, out);
    CHECK(!b->inside && !unit_inside(u) && !u->dock && u->tile == AT(24, 22));
    run(m, 20 * TICKS);
    CHECK(!match_unit(m, out)->partner && m->unit_count == 9);
    for (int i = 0; i < m->unit_count; i++)
        CHECK(!m->units[i].visits); // it is gone again
    match_free(m);
    return true;
}

static bool upkeep(void) {
    Match *m = flat(HOUSE_ATREIDES, GROUND_ROCK, 1500, 1);
    Player *p = m->players;
    match_build(m, BUILDING_CONSTRUCTION_YARD, 0, 20, 20);
    slabs(m, 22, 20, 3, 2, 6);
    slabs(m, 22, 23, 2, 2, 4);
    const BuildingId trap = match_build(m, BUILDING_WINDTRAP, 0, 22, 22);
    CHECK(match_building(m, trap)->hitpoints == 150 && p->power_made == 75); // two of its tiles on slab
    // A repair costs 2/5 of the price for all hit points.
    order(m, ORDER_REPAIR, trap, 0, 0);
    run(m, 11 * WORK_TIME);
    CHECK(match_building(m, trap)->hitpoints == 200 && !match_building(m, trap)->repairing);
    CHECK(p->power_made == 100 && 1500 - p->credits == 300 * 2 * 10 / 200);
    // Credits need storage once there is more of it than there was at the start.
    match_build(m, BUILDING_REFINERY, 0, 22, 20);
    CHECK(p->storage == 1005 && p->credits == 1470 && p->start_credits == 1500);
    slabs(m, 25, 20, 2, 2, 4);
    const BuildingId silo = match_build(m, BUILDING_SILO, 0, 25, 20);
    CHECK(p->storage == 2005 && !p->start_credits && p->credits == 1470);
    match_demolish(m, silo);
    CHECK(p->storage == 1005 && p->credits == 1470 - 1470 * 1000 / 2005);
    // The desert wears what has not slabs below all of it, and nothing else.
    const BuildingId open = match_build(m, BUILDING_WINDTRAP, 0, 20, 22);
    CHECK(match_building(m, open)->bare && match_building(m, open)->hitpoints == 100);
    match_building(m, open)->hitpoints = 200;
    slabs(m, 25, 20, 2, 2, 4);
    const BuildingId whole = match_build(m, BUILDING_SILO, 0, 25, 20);
    const Building *yard = m->buildings;
    CHECK(!match_building(m, whole)->bare && !yard->bare);
    run(m, 5 * WEAR_TIME);
    CHECK(match_building(m, open)->hitpoints == 195 && match_building(m, whole)->hitpoints == 150 && yard->hitpoints == 400);
    match_demolish(m, open);
    // Without power all buildings lose hit points, but never more than half.
    match_demolish(m, trap);
    Building *b = m->buildings;
    run(m, 5 * WEAR_TIME);
    CHECK(p->power_made == 0 && b->hitpoints == 400 - 5);
    b->hitpoints = 201;
    run(m, 3 * WEAR_TIME);
    CHECK(b->hitpoints == 200);
    // A lost harvester is replaced.
    for (int i = 0; i < m->unit_count; i++)
        match_remove(m, m->units[i].id);
    run(m, HARVESTER_TIME);
    int harvesters = 0;
    for (int i = 0; i < m->unit_count; i++)
        harvesters += m->units[i].id && m->units[i].type == UNIT_HARVESTER;
    CHECK(harvesters == 1);
    match_free(m);
    return true;
}

static bool deploying(void) {
    Match *m = flat(HOUSE_ATREIDES, GROUND_ROCK, 0, 1);
    const UnitId id = match_place(m, UNIT_MCV, 0, 30, 30, 0), other = match_place(m, UNIT_TANK, 0, 31, 31, 0);
    match_order(m, &(Order){.kind = ORDER_DEPLOY, .units = &other, .count = 1});
    CHECK(match_unit(m, other));
    match_order(m, &(Order){.kind = ORDER_DEPLOY, .units = &id, .count = 1});
    CHECK(!match_unit(m, id) && m->building_count == 1 && m->buildings[0].tile == AT(29, 30));
    CHECK(m->buildings[0].hitpoints == 400 && m->tiles[AT(30, 30)].unit == NOWHERE);
    // On sand it stays what it is.
    m->tiles[AT(40, 40)].ground = GROUND_SAND;
    const UnitId there = match_place(m, UNIT_MCV, 0, 40, 40, 0);
    match_order(m, &(Order){.kind = ORDER_DEPLOY, .units = &there, .count = 1});
    CHECK(match_unit(m, there) && m->tiles[AT(40, 40)].unit != NOWHERE);
    match_free(m);
    return true;
}

// Three harvesters, a refinery and a field, for some minutes: everything goes
// on, credits come in, the field gets smaller, and twice the same.
static bool harvesting(void) {
    uint64_t sums[2];
    for (int time = 0; time < 2; time++) {
        Match *m = flat(HOUSE_ATREIDES, GROUND_ROCK, 0, 5);
        Building *b = refinery(m);
        match_build(m, BUILDING_SILO, 0, 23, 20);
        match_build(m, BUILDING_SILO, 0, 25, 20);
        for (int y = 30; y < 38; y++)
            for (int x = 18; x < 28; x++)
                m->tiles[AT(x, y)].ground = x > 20 && x < 25 ? GROUND_THICK_SPICE : GROUND_SPICE;
        UnitId ids[2] = {match_place(m, UNIT_HARVESTER, 0, 10, 10, 0), match_place(m, UNIT_HARVESTER, 0, 12, 10, 0)};
        match_order(m, &(Order){.kind = ORDER_MOVE, .tile = AT(22, 33), .units = ids, .count = 2});
        int before = 0, after = 0, visits = 0;
        for (int i = 0; i < SIDE * SIDE; i++)
            before += (m->tiles[i].ground == GROUND_SPICE) + 2 * (m->tiles[i].ground == GROUND_THICK_SPICE);
        UnitId last = 0;
        for (int i = 0; i < 10 * 60 * TICKS; i++) {
            match_tick(m);
            visits += b->inside && b->inside != last;
            // It is seen in the refinery from when it is in it, and not before.
            CHECK((b->state == BUILDING_READY) == (b->inside && unit_inside(match_unit(m, b->inside))));
            last = b->inside;
        }
        for (int i = 0; i < SIDE * SIDE; i++)
            after += (m->tiles[i].ground == GROUND_SPICE) + 2 * (m->tiles[i].ground == GROUND_THICK_SPICE);
        if (!time)
            printf("10 minutes, 3 harvesters: %d visits, %d credits, %d of %d layers of spice left\n", visits,
                   (int)m->players[0].credits, after, before);
        CHECK(visits >= 6 && m->players[0].credits == m->players[0].storage && after < before);
        // One sent away from inside comes out at once and stays where it is sent.
        while (!b->inside || !unit_inside(match_unit(m, b->inside))) match_tick(m);
        const UnitId inside = b->inside;
        match_order(m, &(Order){.kind = ORDER_MOVE, .tile = AT(5, 5), .units = &inside, .count = 1});
        run(m, 60);
        CHECK(b->inside != inside);
        run(m, 60 * TICKS);
        CHECK(match_unit(m, inside)->tile == AT(5, 5) && match_unit(m, inside)->work == WORK_NONE);
        // Back to the refinery, by a click on it.
        match_unit(m, inside)->load = 30;
        match_order(m, &(Order){.kind = ORDER_MOVE, .tile = AT(21, 21), .units = &inside, .count = 1});
        for (int i = 0; i < 90 * TICKS && match_unit(m, inside)->load; i++) match_tick(m);
        CHECK(!match_unit(m, inside)->load);
        sums[time] = match_sum(m);
        match_free(m);
    }
    CHECK(sums[0] == sums[1]);
    return true;
}

// The tables, for values_check.py.
static void values(void) {
    for (int i = 0; i < BUILDING_TYPES; i++) {
        const BuildingRule *r = building_rules + i;
        printf("building %d %d %d %d %d %d %d %d %d %d %u %u %d %d", i, r->hitpoints, r->sight, r->cost, r->build_time,
               r->level, r->storage, r->power, r->width, r->height, (unsigned)r->needs, (unsigned)r->houses,
               r->priority, r->survivor);
        for (const int *made = r->products; *made != NO_PRODUCT; made++)
            printf(" %s", unit_rules[*made].name);
        puts("");
    }
    for (int i = 0; i < UNIT_TYPES; i++) {
        const UnitRule *r = unit_rules + i;
        printf("unit %d %d %d %d %d %d %d %d %u %u %d %d %d %d %d %d %d %d %s\n", i, r->hitpoints, r->sight, r->cost, r->build_time, r->speed,
               r->turn_rate, r->level, (unsigned)r->needs, (unsigned)r->houses, r->priority, r->survivor, r->weapon.shot, r->weapon.range,
               r->weapon.damage, r->weapon.reload, r->turret, r->twice, r->name);
    }
    printf("worm 0 %d %d %d\n", WORM_POINTS, WORM_SPEED, WORM_PREY);
    for (int i = 0; i < GROUND_KINDS; i++) {
        const GroundRule *r = ground_rules + i;
        printf("ground %d %d %d %d %d %d %d %d %d\n", i, r->speed[0], r->speed[1], r->speed[2], r->speed[3], r->speed[4],
               worm_ground((Ground)i) ? WORM_GROUND : 0, r->rough, r->buildable);
    }
}

int main(int argc, char **argv) {
    if (argc > 1 && !strcmp(argv[1], "values")) {
        values();
        return 0;
    }
    bool good = like_classic();
    good &= queues();
    good &= factories();
    good &= upkeep();
    good &= deploying();
    good &= harvesting();
    puts(good ? "PASS" : "FAIL");
    return !good;
}
