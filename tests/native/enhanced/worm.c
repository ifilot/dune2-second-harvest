// Sandworms: when they come and go, whom they like best, that rock is safe, what they
// stand, how harvesters call for help, and whole matches with them. Needs nothing of the
// game. What is seen and heard of them is in view.c and sounds.c.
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

static void ground(Match *m, int x, int y, int width, int height, Ground of) {
    for (int i = 0; i < width * height; i++)
        m->tiles[AT(x + i % width, y + i / width)].ground = (uint8_t)of;
    search_ground_changed(m);
}

// Nothing but sand, and nobody who comes by himself.
static Match *desert(uint32_t peace) {
    const House houses[2] = {HOUSE_HARKONNEN, HOUSE_ORDOS};
    Match *m = match_new(&(MatchSetup){.width = SIDE, .height = SIDE, .seed = 3, .houses = houses, .player_count = 2,
                                       .credits = 5000, .peace = peace});
    ground(m, 0, 0, SIDE, SIDE, GROUND_SAND);
    worms_begin(m);
    return m;
}

static Worm *worm_at(Match *m, int x, int y) {
    const int32_t tile = AT(x, y), to_x = x * TILE + TILE / 2, to_y = y * TILE + TILE / 2;
    for (int i = 1; i < m->worm_count; i++)
        m->worms[i] = (Worm){.rest = INT32_MAX};
    m->worms[0] = (Worm){.id = m->worms[0].id + 1, .there = true, .hitpoints = WORM_POINTS, .hunger = WORM_PREY, .x = to_x, .y = to_y,
                         .old_x = to_x, .old_y = to_y, .tile = tile, .next = NOWHERE, .goal = NOWHERE, .behind = {tile, tile},
                         .patience = 4 * MINUTE};
    return m->worms;
}

static void run(Match *m, int ticks) {
    while (ticks--) match_tick(m);
}

static int blasts(const Match *m, BlastKind kind) {
    int count = 0;
    for (int i = 0; i < m->blast_count; i++)
        count += m->blasts[i].kind == kind;
    return count;
}

static int noises(const Match *m, NoiseKind kind, int player) {
    int count = 0;
    for (uint32_t i = 0; i < m->noise_count && i < NOISES; i++)
        count += m->noises[i].kind == kind && m->noises[i].player == player;
    return count;
}

static bool comes_and_goes(void) {
    Match *m = desert(2 * MINUTE);
    CHECK(m->worm_count == 2);
    ground(m, 0, 0, SIDE, 20, GROUND_ROCK);
    match_place(m, UNIT_TANK, 0, 30, 10, 0);
    int came = 0, went = 0;
    bool there = false;
    uint32_t since = 0, away = UINT32_MAX;
    for (int i = 0; i < 90 * MINUTE; i++) {
        match_tick(m);
        const Worm *w = m->worms;
        CHECK(!w->there || (worm_ground(m->tiles[w->tile].ground) && m->tick >= m->peace));
        CHECK(!w->there || (abs(w->x - w->old_x) <= TILE / 40 + 1 && abs(w->y - w->old_y) <= TILE / 40 + 1));
        if (w->there && !there) {
            if (came++ && m->tick - since < away)
                away = m->tick - since;
            CHECK(m->tick < 8 * MINUTE + m->peace || came > 1);
        } else if (!w->there && there)
            went++, since = m->tick;
        there = w->there;
    }
    printf("in 90 minutes a worm came %d times and went %d times, at the earliest again after %.1f minutes\n", came, went, away / (double)MINUTE);
    CHECK(came >= 4 && came <= 10 && went >= came - 1 && away >= 6 * MINUTE);
    CHECK(m->unit_count == 1 && m->units[0].id); // on the rock
    match_free(m);
    // On a map without sand none comes, and larger ones have more.
    m = desert(0);
    ground(m, 0, 0, SIDE, SIDE, GROUND_ROCK);
    run(m, 20 * MINUTE);
    CHECK(!m->worms[0].there && !m->worms[1].there);
    match_free(m);
    m = match_new(&(MatchSetup){.width = 128, .height = 128, .seed = 3, .houses = (House[2]){HOUSE_HARKONNEN, HOUSE_ORDOS}, .player_count = 2});
    CHECK(!m->worm_count);
    worms_begin(m);
    CHECK(m->worm_count == 8);
    match_free(m);
    return true;
}

// Which of two at the same distance is gone first.
static UnitType first_of(UnitType a, UnitType b) {
    Match *m = desert(0);
    const UnitId one = match_place(m, a, 0, 20, 30, 64), two = match_place(m, b, 0, 40, 30, 64);
    worm_at(m, 30, 30);
    for (int i = 0; i < 2 * MINUTE && match_unit(m, one) && match_unit(m, two); i++)
        match_tick(m);
    const UnitType gone = !match_unit(m, one) ? a : !match_unit(m, two) ? b : UNIT_TYPES;
    match_free(m);
    return gone;
}

static bool eats(void) {
    CHECK(first_of(UNIT_TANK, UNIT_TRIKE) == UNIT_TRIKE && first_of(UNIT_QUAD, UNIT_HARVESTER) == UNIT_QUAD);
    CHECK(first_of(UNIT_SOLDIER, UNIT_SIEGE_TANK) == UNIT_SIEGE_TANK && first_of(UNIT_MCV, UNIT_TROOPERS) == UNIT_MCV);
    // As fast as a trike on the same ground, whose times travel.c compares with Classic.
    Match *m = desert(0);
    UnitId id = match_place(m, UNIT_HARVESTER, 0, 40, 30, 0);
    const UnitId over = match_place(m, UNIT_CARRYALL, 0, 30, 31, 0);
    const Worm *w = worm_at(m, 30, 30);
    int ticks = 0;
    while (match_unit(m, id) && ticks < MINUTE) match_tick(m), ticks++;
    const int step = step_time(UNIT_TRIKE, GROUND_SAND, false, false, 0);
    CHECK(ticks > 9 * step && ticks <= 10 * step);
    CHECK(match_unit(m, over) && blasts(m, BLAST_SWALLOW) == 1 && w->there && w->hunger == WORM_PREY - 1);
    CHECK(noises(m, NOISE_UNIT_LOST, 0) == 1 && m->players[0].hit == AT(40, 30));
    // Three, and it is gone.
    for (int i = 0; i < 4; i++)
        match_place(m, UNIT_TANK, 1, 42 + 2 * i, 30, 0);
    const UnitId first = m->units[m->unit_count - 1].id;
    run(m, MINUTE - 5 * SECOND); // it is full, for a minute
    CHECK(w->hunger == WORM_PREY - 1 && !w->prey && match_unit(m, first));
    for (int i = 0; i < 10 * MINUTE && w->there; i++) match_tick(m);
    int left = 0;
    for (int i = 0; i < m->unit_count; i++)
        left += m->units[i].id && m->units[i].type == UNIT_TANK;
    CHECK(left == 2 && !w->there && w->rest > 3 * MINUTE);
    match_free(m);
    // Not on rock, not in a building, not from too far away; and it leaves a bloom alone.
    m = desert(0);
    ground(m, 24, 24, 12, 12, GROUND_ROCK);
    m->tiles[AT(38, 30)].ground = GROUND_BLOOM;
    id = match_place(m, UNIT_TRIKE, 0, 35, 30, 0);
    const UnitId far = match_place(m, UNIT_TRIKE, 0, 5, 5, 0);
    w = worm_at(m, 40, 30);
    for (int i = 0; i < 20 * SECOND; i++) {
        match_tick(m);
        CHECK(m->tiles[w->tile].ground != GROUND_ROCK);
    }
    CHECK(match_unit(m, id) && match_unit(m, far) && w->hunger == WORM_PREY && m->tiles[AT(38, 30)].ground == GROUND_BLOOM);
    // Fremen walk beside it, and nobody is hurt.
    const UnitId fremen = match_place(m, UNIT_TROOPERS, 0, 41, 31, 0);
    match_unit(m, fremen)->wild = true;
    run(m, MINUTE);
    CHECK(match_unit(m, fremen) && w->hunger == WORM_PREY && w->hitpoints == WORM_POINTS);
    match_unit(m, fremen)->wild = false; // others do not
    run(m, MINUTE);
    CHECK(!match_unit(m, fremen) && w->hunger == WORM_PREY - 1);
    w = worm_at(m, 40, 30);
    // Over sand it is hunted.
    match_order(m, &(Order){.kind = ORDER_MOVE, .units = &id, .count = 1, .tile = AT(50, 30)});
    run(m, MINUTE);
    CHECK(!match_unit(m, id));
    match_free(m);
    return true;
}

static bool is_shot(void) {
    // Whoever stands guard shoots at it when there is nobody else; not in the fog.
    Match *m = desert(0);
    ground(m, 24, 24, 12, 12, GROUND_ROCK);
    UnitId tank = match_place(m, UNIT_TANK, 0, 34, 30, 64), gas = match_place(m, UNIT_DEVIATOR, 0, 34, 28, 64);
    Worm *w = worm_at(m, 37, 30);
    for (int i = 0; i < 20 * SECOND; i++) {
        w->rest = SECOND; // it stays there
        match_tick(m);
    }
    CHECK(w->hitpoints < WORM_POINTS && match_unit(m, tank)->target.kind == TARGET_WORM && !match_unit(m, gas)->target.kind);
    const UnitId enemy = match_place(m, UNIT_TANK, 1, 34, 33, 0);
    w->rest = 5 * SECOND;
    run(m, 5 * SECOND);
    CHECK(match_unit(m, tank)->target.id == enemy && match_unit(m, tank)->target.kind == TARGET_UNIT);
    match_free(m);
    // With an order, and until half of its hit points are gone.
    m = desert(0);
    ground(m, 24, 24, 12, 12, GROUND_ROCK);
    UnitId ids[6];
    for (int i = 0; i < 6; i++)
        ids[i] = match_place(m, UNIT_SIEGE_TANK, 0, 32, 25 + 2 * i, 64);
    w = worm_at(m, 36, 30);
    match_order(m, &(Order){.kind = ORDER_ATTACK, .units = ids, .count = 6, .tile = w->tile, .target = {TARGET_WORM, 0, w->id}});
    CHECK(match_unit(m, ids[0])->mission == MISSION_ATTACK);
    int ticks = 0, least = WORM_POINTS;
    for (; w->there && ticks < 2 * MINUTE; ticks++) {
        least = w->hitpoints;
        w->rest = SECOND;
        match_tick(m);
    }
    CHECK(!w->there && 2 * least >= WORM_POINTS && w->rest > 3 * MINUTE);
    run(m, SECOND);
    for (int i = 0; i < 6; i++)
        CHECK(match_unit(m, ids[i])->mission == MISSION_NONE && !match_unit(m, ids[i])->target.kind);
    match_free(m);
    // A turret too.
    m = desert(0);
    ground(m, 24, 24, 12, 12, GROUND_SLAB);
    for (int i = 0; i < SIDE * SIDE; i++)
        m->tiles[i].owner = 0;
    CHECK(match_build(m, BUILDING_TURRET, 0, 33, 30));
    w = worm_at(m, 37, 30);
    for (int i = 0; i < 30 * SECOND; i++) {
        w->rest = SECOND;
        match_tick(m);
    }
    CHECK(w->hitpoints < WORM_POINTS);
    match_free(m);
    return true;
}

// A harvester that feels a worm, with and without a carryall.
static bool calls(bool carryall) {
    Match *m = desert(0);
    ground(m, 0, 0, 16, 16, GROUND_ROCK);
    for (int i = 0; i < SIDE * SIDE; i++)
        m->tiles[i].seen = 1;
    m->tiles[AT(3, 6)].ground = GROUND_SLAB;
    m->tiles[AT(3, 6)].owner = 0;
    CHECK(match_build(m, BUILDING_REFINERY, 0, 4, 6));
    ground(m, 40, 40, 6, 6, GROUND_THICK_SPICE);
    ground(m, 40, 8, 6, 6, GROUND_THICK_SPICE);
    run(m, 5);
    for (int i = 0; i < m->unit_count; i++) // the one that comes with it
        if (m->units[i].id && m->units[i].type == UNIT_HARVESTER)
            match_remove(m, m->units[i].id);
    for (int i = 0; i < m->building_count; i++)
        m->buildings[i].inside = 0;
    const UnitId id = match_place(m, UNIT_HARVESTER, 0, 42, 42, 0);
    if (carryall)
        match_place(m, UNIT_CARRYALL, 0, 10, 10, 0);
    match_order(m, &(Order){.kind = ORDER_MOVE, .units = &id, .count = 1, .tile = AT(42, 42)});
    run(m, 10 * SECOND);
    const Unit *u = match_unit(m, id);
    CHECK(u->work == WORK_HARVEST && !u->alarm && !noises(m, NOISE_WORM, 0));
    Worm *w = worm_at(m, 58, 42);
    w->rest = 10 * SECOND; // too far away
    run(m, 5 * SECOND);
    CHECK(!u->alarm);
    w = worm_at(m, 50, 42);
    if (carryall)
        w->rest = MINUTE; // it only has to be near
    run(m, SECOND);
    CHECK(noises(m, NOISE_WORM, 0) == 1 && m->players[0].hit_tick > m->tick - SECOND);
    if (!carryall) {
        CHECK(u->alarm == ALARM_TOLD && u->work == WORK_HARVEST);
        run(m, MINUTE);
        CHECK(!match_unit(m, id) && noises(m, NOISE_WORM, 0) == 1);
        match_free(m);
        return true;
    }
    CHECK(u->alarm == ALARM_FETCHED && u->work == WORK_RETURN && u->partner);
    int ticks = 0;
    for (; u->work != WORK_CARRIED && ticks < MINUTE; ticks++) run(m, 1);
    CHECK(ticks < 20 * SECOND);
    // It is brought to the refinery, and from there to the other field.
    w->rest = 10 * MINUTE;
    bool inside = false;
    for (ticks = 0; ticks < 2 * MINUTE && !(inside && u->work == WORK_HARVEST); ticks++) {
        run(m, 1);
        inside |= u->work == WORK_UNLOAD;
    }
    CHECK(inside && u->work == WORK_HARVEST && !u->alarm);
    CHECK(unit_goal_distance(m, u->tile, AT(42, 10)) < 8 && unit_goal_distance(m, u->field, AT(42, 10)) < 8);
    // Whoever sends it back wants it there.
    match_order(m, &(Order){.kind = ORDER_MOVE, .units = &id, .count = 1, .tile = AT(42, 42)});
    m->worms[0].tile = m->worms[0].goal = AT(52, 42);
    for (ticks = 0; ticks < 2 * MINUTE && u->alarm != ALARM_FETCHED; ticks++) run(m, 1);
    CHECK(u->alarm == ALARM_FETCHED && noises(m, NOISE_WORM, 0) == 2);
    match_order(m, &(Order){.kind = ORDER_MOVE, .units = &id, .count = 1, .tile = AT(42, 42)});
    run(m, 3 * SECOND);
    CHECK(u->work == WORK_HARVEST && !u->partner);
    match_free(m);
    return true;
}

// Where they come up and go: in the middle, and far from the bases.
static bool keeps_away(void) {
    Match *m = desert(0);
    ground(m, 2, 2, 10, 10, GROUND_ROCK);
    ground(m, 52, 52, 10, 10, GROUND_ROCK);
    CHECK(match_build(m, BUILDING_CONSTRUCTION_YARD, 0, 9, 9) && match_build(m, BUILDING_CONSTRUCTION_YARD, 1, 53, 53));
    int came = 0, near = 0, all = 0;
    bool there[2] = {false, false};
    for (int i = 0; i < 300 * MINUTE; i++) {
        match_tick(m);
        for (int k = 0; k < 2; k++) {
            const Worm *w = m->worms + k;
            const int a = unit_goal_distance(m, m->buildings[0].tile, w->tile), b = unit_goal_distance(m, m->buildings[1].tile, w->tile);
            if (w->there && !there[k]) {
                CHECK(a > 24 && b > 24);
                const int x = w->tile % SIDE, y = w->tile / SIDE;
                came++;
                near += x >= 16 && x < 48 && y >= 16 && y < 48;
            }
            CHECK(!w->there || (a > 12 && b > 12)); // also on its way
            all += w->there && (a <= 20 || b <= 20);
            there[k] = w->there;
        }
    }
    printf("%d worms came, %d of them in the middle; %d ticks within 20 tiles of a base\n", came, near, all);
    CHECK(came > 30 && near == came);
    match_free(m);
    return true;
}

// A new harvester does not go where the last one was swallowed, when there is another field.
static bool looks_first(void) {
    for (int worm = 0; worm < 2; worm++) {
        Match *m = desert(0);
        ground(m, 20, 20, 12, 12, GROUND_ROCK);
        for (int i = 0; i < SIDE * SIDE; i++)
            m->tiles[i].seen = 1;
        CHECK(match_build(m, BUILDING_CONSTRUCTION_YARD, 0, 22, 24) && match_build(m, BUILDING_REFINERY, 0, 24, 24));
        ground(m, 34, 24, 4, 4, GROUND_THICK_SPICE); // the nearer one
        ground(m, 4, 24, 4, 4, GROUND_THICK_SPICE);
        worm_at(m, 40, 25)->rest = worm ? 10 * MINUTE : 0;
        m->worms[0].there = worm;
        const Unit *u = NULL;
        for (int i = 0; i < m->unit_count; i++)
            if (m->units[i].type == UNIT_HARVESTER)
                u = m->units + i;
        for (int i = 0; i < MINUTE && !u->load; i++) match_tick(m);
        CHECK(u->load && (u->tile % SIDE < 20) == worm);
        match_free(m);
    }
    return true;
}

static bool matches(void) {
    int swallowed = 0;
    for (uint32_t seed = 1; seed <= 4; seed++) {
        const SkirmishSetup setup = {.seed = seed, .side = seed % 2 ? 64 : 96, .house = HOUSE_ORDOS, .players = 2, .watched = true,
                                     .difficulty = NORMAL, .credits = START_CREDITS, .peace = START_PEACE, .fades = seed > 2, .worms = true};
        Skirmish a = skirmish_new(&setup), b = skirmish_new(&setup);
        CHECK(a.match && b.match);
        uint32_t heard = 0;
        for (int second = 0; second < 25 * 60; second++) {
            for (int i = 0; i < SECOND; i++)
                skirmish_tick(&a), skirmish_tick(&b);
            const Match *m = a.match;
            heard = m->noise_count - heard > NOISES ? m->noise_count - NOISES : heard;
            for (; heard != m->noise_count; heard++)
                swallowed += m->noises[heard % NOISES].kind == NOISE_BLAST && m->noises[heard % NOISES].type == BLAST_SWALLOW;
            CHECK(second % 60 || match_sum(m) == match_sum(b.match));
        }
        skirmish_free(&a);
        skirmish_free(&b);
    }
    printf("4 matches of 25 minutes: %d units are swallowed\n", swallowed);
    CHECK(swallowed > 8 && swallowed < 120);
    return true;
}

int main(void) {
    bool good = comes_and_goes();
    good &= eats();
    good &= is_shot();
    good &= calls(false);
    good &= calls(true);
    good &= keeps_away();
    good &= looks_first();
    good &= matches();
    puts(good ? "PASS" : "FAIL");
    return !good;
}
