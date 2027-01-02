// Capturing: who on foot can go into which building, what that does to a strong and
// to a weak one, and what the new owner has of it. Needs nothing of the game. The
// controls are in view.c.
#include "computer.h"
#include <stdio.h>
#include <stdlib.h>

#define CHECK(test)                                                                                \
    do {                                                                                           \
        if (!(test)) {                                                                             \
            fprintf(stderr, "Failed at %d: %s\n", __LINE__, #test);                                \
            return false;                                                                          \
        }                                                                                          \
    } while (0)

enum { SIDE = 64, SECOND = TICKS };
#define AT(x, y) ((y) * SIDE + (x))

// Player 0 is Atreides, and 1 the house.
static Match *flat(House house) {
    const House houses[2] = {HOUSE_ATREIDES, house};
    Match *m = match_new(&(MatchSetup){.width = SIDE, .height = SIDE, .seed = 3, .houses = houses, .player_count = 2, .credits = 5000});
    for (int i = 0; i < SIDE * SIDE; i++)
        m->tiles[i].ground = GROUND_ROCK;
    search_ground_changed(m);
    return m;
}

static void run(Match *m, int ticks) {
    while (ticks--) match_tick(m);
}

// On the ground of the player, wherever that is.
static Building *put(Match *m, BuildingType type, int player, int x, int y) {
    Tile *beside = m->tiles + AT(x - 1, y);
    beside->ground = GROUND_SLAB;
    beside->owner = (int8_t)player;
    return match_building(m, match_build(m, type, player, x, y));
}

static Target of(const Match *m, const Building *b) { return (Target){TARGET_BUILDING, (int32_t)(b - m->buildings), b->id}; }

static void send(Match *m, const Building *b, UnitId id) {
    match_order(m, &(Order){.kind = ORDER_CAPTURE, .units = &id, .count = 1, .target = of(m, b)});
}

static bool who(void) {
    Match *m = flat(HOUSE_HARKONNEN);
    // Those that TYPE_CAPTURABLE of the original has.
    static const BuildingType can[] = {BUILDING_LIGHT_FACTORY, BUILDING_HEAVY_FACTORY, BUILDING_HI_TECH, BUILDING_CONSTRUCTION_YARD,
                                       BUILDING_WINDTRAP, BUILDING_STARPORT, BUILDING_REFINERY, BUILDING_REPAIR,
                                       BUILDING_TURRET, BUILDING_ROCKET_TURRET, BUILDING_SILO};
    int count = 0;
    for (int i = 0; i < BUILDING_TYPES; i++)
        count += building_can_be_captured((BuildingType)i);
    CHECK(count == sizeof can / sizeof *can);
    for (size_t i = 0; i < sizeof can / sizeof *can; i++)
        CHECK(building_can_be_captured(can[i]));
    const Building *trap = put(m, BUILDING_WINDTRAP, 1, 30, 30);
    const Building *palace = put(m, BUILDING_PALACE, 1, 40, 40), *own = put(m, BUILDING_WINDTRAP, 0, 10, 10);
    CHECK(trap && palace && own);
    static const UnitType feet[] = {UNIT_SOLDIER, UNIT_INFANTRY, UNIT_TROOPER, UNIT_TROOPERS};
    for (int i = 0; i < UNIT_TYPES; i++) {
        const Unit *u = match_unit(m, match_place(m, (UnitType)i, 0, 20, 20, 0));
        bool foot = false;
        for (int k = 0; k < 4; k++)
            foot |= feet[k] == (UnitType)i;
        CHECK(u && unit_captures(m, u, of(m, trap)) == foot && !unit_captures(m, u, of(m, palace)) && !unit_captures(m, u, of(m, own)));
        match_remove(m, u->id);
    }
    // The others of a group go on with what they do, and nobody goes in before the fighting begins.
    const UnitId both[2] = {match_place(m, UNIT_TANK, 0, 20, 20, 0), match_place(m, UNIT_SOLDIER, 0, 22, 20, 0)};
    match_order(m, &(Order){.kind = ORDER_MOVE, .units = both, .count = 1, .tile = AT(5, 20)});
    m->peace = m->tick + 10;
    send(m, trap, both[1]);
    CHECK(match_unit(m, both[1])->mission == MISSION_NONE);
    m->peace = 0;
    match_order(m, &(Order){.kind = ORDER_CAPTURE, .units = both, .count = 2, .target = of(m, trap)});
    CHECK(match_unit(m, both[0])->goal == AT(5, 20) && match_unit(m, both[1])->mission == MISSION_CAPTURE);
    match_free(m);
    return true;
}

// Until it is weak enough, each of them takes twice its own hit points off it, at most half.
static bool strong(void) {
    Match *m = flat(HOUSE_HARKONNEN);
    Building *b = put(m, BUILDING_REFINERY, 1, 30, 30);
    CHECK(b);
    const int full = building_rules[BUILDING_REFINERY].hitpoints;
    b->hitpoints = full;
    b->bare = false;
    const UnitId id = match_place(m, UNIT_TROOPERS, 0, 26, 30, 0);
    const int points = match_unit(m, id)->hitpoints;
    send(m, b, id);
    run(m, 20 * SECOND);
    CHECK(!match_unit(m, id) && b->player == 1 && b->hitpoints == full - 2 * points);
    b->hitpoints = full / 4; // not less than a quarter
    const int half = b->hitpoints / 2, off = 2 * points < half ? 2 * points : half;
    send(m, b, match_place(m, UNIT_TROOPERS, 0, 26, 30, 0));
    run(m, 20 * SECOND);
    CHECK(b->player == 1 && b->hitpoints == full / 4 - off);
    // Now two of them: the first takes it, and the other stays.
    const UnitId two[2] = {match_place(m, UNIT_SOLDIER, 0, 27, 30, 0), match_place(m, UNIT_SOLDIER, 0, 20, 30, 0)};
    match_order(m, &(Order){.kind = ORDER_CAPTURE, .units = two, .count = 2, .target = of(m, b)});
    run(m, 40 * SECOND);
    CHECK(b->player == 0 && b->hitpoints == full / 4 - off);
    const Unit *left = match_unit(m, two[1]);
    CHECK(!match_unit(m, two[0]) && left && left->mission == MISSION_NONE && left->goal == NOWHERE);
    match_free(m);
    return true;
}

static void weaken(Building *b) { b->hitpoints = building_rules[b->type].hitpoints / 4 - 1; }

static bool captured(Match *m, Building *b) {
    weaken(b);
    send(m, b, match_place(m, UNIT_SOLDIER, 0, b->tile % SIDE - 2, b->tile / SIDE, 0));
    for (int i = 0; i < 20 * SECOND && b->player; i++)
        match_tick(m);
    return b->player == 0;
}

// Power, credits and types go with the building, and who is in it too.
static bool belongs(void) {
    Match *m = flat(HOUSE_HARKONNEN);
    CHECK(put(m, BUILDING_WINDTRAP, 0, 4, 4) && put(m, BUILDING_WINDTRAP, 1, 50, 50));
    Building *trap = put(m, BUILDING_WINDTRAP, 1, 30, 10);
    const int own = m->players[0].power_made, theirs = m->players[1].power_made;
    CHECK(captured(m, trap) && m->players[0].power_made > own && m->players[1].power_made < theirs);
    Building *b = put(m, BUILDING_REFINERY, 1, 30, 30);
    // Its harvester unloads.
    Unit *u = NULL;
    for (int i = 0; i < m->unit_count; i++)
        if (m->units[i].id && m->units[i].type == UNIT_HARVESTER)
            u = m->units + i;
    CHECK(b && u && u->player == 1);
    for (int i = 0; i < 30 * SECOND && u->work != WORK_HARVEST; i++) // it comes by air
        match_tick(m);
    u->load = FULL_LOAD;
    match_order(m, &(Order){.kind = ORDER_MOVE, .player = 1, .units = &u->id, .count = 1, .tile = b->tile});
    for (int i = 0; i < 30 * SECOND && u->work != WORK_UNLOAD; i++)
        match_tick(m);
    CHECK(u->work == WORK_UNLOAD && b->inside == u->id);
    const NoiseKind captures = NOISE_CAPTURED;
    CHECK(captured(m, b) && u->player == 0 && u->home == 0);
    CHECK(m->players[0].built >> BUILDING_REFINERY & 1 && !(m->players[1].built >> BUILDING_REFINERY & 1));
    int heard = 0;
    for (uint32_t i = 0; i < m->noise_count && i < NOISES; i++)
        heard += m->noises[i].kind == captures && m->noises[i].player == 1 && m->noises[i].by == 0;
    CHECK(heard);
    const int credits = m->players[0].credits = 0;
    m->players[0].start_credits = 5000;
    b->hitpoints = building_rules[b->type].hitpoints;
    run(m, 10 * SECOND);
    CHECK(m->players[0].credits > credits && u->player == 0);
    // Its former owner can take it back, and it obeys nobody else before.
    match_order(m, &(Order){.kind = ORDER_REPAIR, .player = 1, .building = b->id, .on = true});
    CHECK(!b->repairing);
    weaken(b);
    const UnitId back = match_place(m, UNIT_SOLDIER, 1, 27, 33, 0);
    match_order(m, &(Order){.kind = ORDER_CAPTURE, .player = 1, .units = &back, .count = 1, .target = of(m, b)});
    run(m, 20 * SECOND);
    CHECK(b->player == 1);
    match_free(m);
    return true;
}

// A factory makes the units of the house that built it, a yard the buildings of its owner.
static bool makes(void) {
    Match *m = flat(HOUSE_HARKONNEN);
    Building *b = put(m, BUILDING_HEAVY_FACTORY, 1, 30, 30);
    CHECK(b);
    b->level = 3;
    CHECK(building_makes(m, b, UNIT_DEVASTATOR) && !building_makes(m, b, UNIT_SONIC_TANK));
    match_order(m, &(Order){.kind = ORDER_QUEUE, .player = 1, .building = b->id, .product = UNIT_TANK, .count = 3});
    match_order(m, &(Order){.kind = ORDER_REPEAT, .player = 1, .building = b->id, .on = true});
    b->rally = AT(50, 50);
    const int queued = b->queue_count;
    CHECK(captured(m, b));
    CHECK(building_makes(m, b, UNIT_DEVASTATOR) && !building_makes(m, b, UNIT_SONIC_TANK));
    CHECK(b->queue_count == (queued > 0) && !b->repeat && b->rally == NOWHERE);
    // What was in work comes out for the new owner.
    if (queued) {
        b->hitpoints = building_rules[b->type].hitpoints;
        run(m, 240 * SECOND);
        int tanks = 0;
        for (int i = 0; i < m->unit_count; i++)
            tanks += m->units[i].id && m->units[i].type == UNIT_TANK && m->units[i].player == 0;
        CHECK(tanks == 1 && !b->queue_count);
    }
    Building *yard = put(m, BUILDING_CONSTRUCTION_YARD, 1, 40, 10);
    CHECK(yard);
    CHECK(!building_makes(m, yard, BUILDING_BARRACKS)); // Harkonnen has none
    CHECK(captured(m, yard) && building_makes(m, yard, BUILDING_BARRACKS));
    // Atreides makes no WOR: one that is ready in it is forgotten, so that the yard can go on.
    yard->player = 1;
    yard->level = 2;
    match_order(m, &(Order){.kind = ORDER_QUEUE, .player = 1, .building = yard->id, .product = BUILDING_WINDTRAP, .count = 1});
    CHECK(yard->queue_count == 1);
    yard->queue[0] = BUILDING_WOR;
    yard->ready = true;
    CHECK(captured(m, yard) && !yard->queue_count && !yard->ready);
    match_free(m);
    return true;
}

// What has landed goes with a starport; what is on its way is paid back.
static bool port(void) {
    Match *m = flat(HOUSE_HARKONNEN);
    Building *b = put(m, BUILDING_STARPORT, 1, 30, 30);
    CHECK(b);
    const int before = m->players[1].credits;
    match_order(m, &(Order){.kind = ORDER_QUEUE, .player = 1, .building = b->id, .product = UNIT_TANK, .count = 2});
    CHECK(b->queue_count == 2 && b->due && m->players[1].credits < before);
    CHECK(captured(m, b) && !b->queue_count && !b->due && !b->ready && m->players[1].credits == before);
    match_free(m);
    return true;
}

// A computer goes into what its fight has left of a building, for all to see.
static bool computer(void) {
    Match *m = flat(HOUSE_HARKONNEN);
    CHECK(put(m, BUILDING_WINDTRAP, 1, 50, 50));
    Building *b = put(m, BUILDING_REFINERY, 0, 30, 30);
    CHECK(b);
    const UnitId id = match_place(m, UNIT_TROOPERS, 1, 27, 33, 0);
    Computer c;
    computer_open(&c, 1, NORMAL, AT(50, 50), 5);
    b->hitpoints = building_rules[b->type].hitpoints / 2;
    m->peace = 0;
    for (int i = 0; i < 2 * SECOND; i++)
        computer_tick(&c, m), match_tick(m);
    CHECK(match_unit(m, id) && match_unit(m, id)->mission != MISSION_CAPTURE);
    weaken(b);
    for (int i = 0; i < 30 * SECOND && b->id && !b->player; i++)
        computer_tick(&c, m), match_tick(m);
    CHECK(b->id && b->player == 1 && !match_unit(m, id));
    computer_close(&c);
    match_free(m);
    return true;
}

int main(void) {
    if (!who() || !strong() || !belongs() || !makes() || !port() || !computer())
        return 1;
    puts("PASS");
    return 0;
}
