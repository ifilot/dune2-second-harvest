// What the repair facility, the starport and the palace do beside their times
// and prices (economy.c): who gets in and out, the ship and what it costs, and
// the weapon of each house. Needs nothing of the game.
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

static void run(Match *m, int ticks) {
    while (ticks--) match_tick(m);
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

// ---- Repair ----

static bool repairs(void) {
    enum { MANY = 6 };
    Match *m = flat(HOUSE_ORDOS, 1000, 1);
    put(m, BUILDING_CONSTRUCTION_YARD, 0, 18, 20);
    const Building *b = put(m, BUILDING_REPAIR, 0, 20, 20);
    order(m, ORDER_RALLY, b, 0, 0, AT(30, 30));
    CHECK(b->rally == AT(30, 30));
    // Many at once: one after the other they get in and go to the rally point,
    // with somebody whole and somebody on foot, who only come near.
    UnitId ids[MANY + 2];
    for (int i = 0; i < MANY; i++) {
        ids[i] = match_place(m, i % 2 ? UNIT_TANK : UNIT_QUAD, 0, 5 + i, 10, 0);
        match_unit(m, ids[i])->hitpoints /= 3;
    }
    ids[MANY] = match_place(m, UNIT_TANK, 0, 5, 12, 0);
    ids[MANY + 1] = match_place(m, UNIT_SOLDIER, 0, 6, 12, 0);
    match_unit(m, ids[MANY + 1])->hitpoints = 5;
    go(m, ORDER_MOVE, ids, MANY + 2, AT(21, 20));
    CHECK(match_unit(m, ids[0])->dock == b->id && !match_unit(m, ids[MANY])->dock && !match_unit(m, ids[MANY + 1])->dock);
    int left = MANY;
    while (left && m->tick < 180 * SECOND) {
        match_tick(m);
        left = 0;
        for (int i = 0; i < MANY; i++)
            left += match_unit(m, ids[i])->work != WORK_NONE;
    }
    printf("%d units are repaired in %.0f seconds for %d credits\n", MANY, m->tick / (double)SECOND, 1000 - (int)m->players[0].credits);
    CHECK(!left && !b->inside);
    run(m, 20 * SECOND);
    for (int i = 0; i < MANY; i++) {
        const Unit *u = match_unit(m, ids[i]);
        CHECK(u->hitpoints == unit_rules[u->type].hitpoints && unit_goal_distance(m, u->tile, AT(30, 30)) <= 3);
    }
    CHECK(match_unit(m, ids[MANY + 1])->hitpoints == 5);
    // Without credits it waits, and one sent away from inside goes as it is.
    m->players[0].credits = 0;
    match_unit(m, ids[0])->hitpoints = 20;
    go(m, ORDER_MOVE, ids, 1, AT(21, 20));
    run(m, 40 * SECOND);
    CHECK(b->inside == ids[0] && b->waiting && match_unit(m, ids[0])->hitpoints == 20);
    go(m, ORDER_MOVE, ids, 1, AT(40, 20));
    run(m, 30 * SECOND);
    CHECK(!b->inside && match_unit(m, ids[0])->tile == AT(40, 20) && match_unit(m, ids[0])->hitpoints == 20);
    // Another order on the way; and the facility goes while one is on its way
    // or in it.
    go(m, ORDER_MOVE, ids, 1, AT(21, 20));
    go(m, ORDER_MOVE, ids, 1, AT(40, 30));
    run(m, 30 * SECOND);
    CHECK(match_unit(m, ids[0])->tile == AT(40, 30) && !match_unit(m, ids[0])->work);
    match_unit(m, ids[1])->hitpoints = 20;
    go(m, ORDER_MOVE, ids + 1, 1, AT(21, 20));
    run(m, 40 * SECOND);
    go(m, ORDER_MOVE, ids, 1, AT(21, 20));
    CHECK(b->inside == ids[1]);
    run(m, SECOND);
    match_demolish(m, b->id);
    run(m, 25 * SECOND); // the other one drives on to where it was
    CHECK(!match_unit(m, ids[1]) && match_unit(m, ids[0]) && !match_unit(m, ids[0])->work);
    match_free(m);
    // A harvester goes back to its spice.
    m = flat(HOUSE_ORDOS, 1000, 2);
    put(m, BUILDING_CONSTRUCTION_YARD, 0, 18, 20);
    b = put(m, BUILDING_REPAIR, 0, 20, 20);
    for (int i = 0; i < 25; i++)
        m->tiles[AT(20 + i % 5, 30 + i / 5)].ground = GROUND_THICK_SPICE;
    search_ground_changed(m);
    const UnitId id = match_place(m, UNIT_HARVESTER, 0, 22, 32, 0);
    go(m, ORDER_MOVE, &id, 1, AT(22, 32));
    run(m, 10 * SECOND);
    match_unit(m, id)->hitpoints = 50;
    go(m, ORDER_MOVE, &id, 1, AT(21, 20));
    const int load = match_unit(m, id)->load;
    run(m, 60 * SECOND);
    CHECK(match_unit(m, id)->hitpoints == unit_rules[UNIT_HARVESTER].hitpoints && match_unit(m, id)->load > load &&
          match_unit(m, id)->work == WORK_HARVEST);
    match_free(m);
    return true;
}

// ---- The starport ----

static bool prices(void) {
    // Over many minutes from 40 to 160 percent, the usual one in the middle.
    Match *m = flat(HOUSE_ATREIDES, 0, 3);
    put(m, BUILDING_CONSTRUCTION_YARD, 0, 18, 20);
    const Building *b = put(m, BUILDING_STARPORT, 0, 20, 20);
    int least = 999, most = 0, all = 0;
    for (int minute = 0; minute < 500; minute++) {
        m->tick = (uint32_t)minute * MINUTE_TICKS;
        const int price = building_price(m, b, UNIT_TANK);
        m->tick += MINUTE_TICKS - 1;
        CHECK(building_price(m, b, UNIT_TANK) == price);
        least = price < least ? price : least;
        most = price > most ? price : most;
        all += price;
    }
    printf("a tank for %d costs %d to %d at the starport, %d in the mean\n", unit_rules[UNIT_TANK].cost, least, most, all / 500);
    CHECK(least == 120 && most == 480 && abs(all / 500 - 300) < 12);
    match_free(m);
    return true;
}

static bool ships(void) {
    Match *m = flat(HOUSE_ATREIDES, 5000, 4);
    Player *p = m->players;
    put(m, BUILDING_CONSTRUCTION_YARD, 0, 18, 20);
    Building *b = put(m, BUILDING_STARPORT, 0, 20, 20);
    CHECK(building_offers(m, b, UNIT_SIEGE_TANK) && !building_makes(m, b, UNIT_SONIC_TANK) && !building_can_upgrade(m, b));
    const int stock = m->stock[UNIT_TANK], tank = building_price(m, b, UNIT_TANK), quad = building_price(m, b, UNIT_QUAD);
    order(m, ORDER_QUEUE, b, UNIT_TANK, 3, NOWHERE);
    order(m, ORDER_QUEUE, b, UNIT_QUAD, 1, NOWHERE);
    CHECK(p->credits == 5000 - 3 * tank - quad && m->stock[UNIT_TANK] == stock - 3 && b->due == SHIP_TIME);
    // Something goes back for what was paid, also a minute later when all costs
    // something else; more than there is cannot be had.
    order(m, ORDER_UNQUEUE, b, UNIT_TANK, 1, NOWHERE);
    CHECK(p->credits == 5000 - 2 * tank - quad && m->stock[UNIT_TANK] == stock - 2 && b->queue_count == 3);
    order(m, ORDER_QUEUE, b, UNIT_TANK, 99, NOWHERE);
    CHECK(!m->stock[UNIT_TANK] && !building_offers(m, b, UNIT_TANK) && building_queued(b, UNIT_TANK) == stock);
    order(m, ORDER_UNQUEUE, b, UNIT_TANK, 99, NOWHERE);
    CHECK(m->stock[UNIT_TANK] == stock && b->queue_count == 1);
    order(m, ORDER_UNQUEUE, b, UNIT_QUAD, 1, NOWHERE);
    CHECK(!b->due && p->credits == 5000 && !b->queue_count);
    // Until it lands others can be ordered; then they come out, all of them.
    order(m, ORDER_RALLY, b, 0, 0, AT(30, 30));
    order(m, ORDER_QUEUE, b, UNIT_TANK, 2, NOWHERE);
    run(m, 20 * SECOND);
    CHECK(b->due == SHIP_TIME - 20 && !m->unit_count);
    order(m, ORDER_QUEUE, b, UNIT_LAUNCHER, 1, NOWHERE);
    CHECK(b->due == SHIP_TIME - 20);
    run(m, 10 * SECOND + 1);
    CHECK(p->notice == NOTICE_DELIVERY && !b->due && b->landed + m->unit_count == 3);
    // What is ordered now waits for the next ship.
    order(m, ORDER_QUEUE, b, UNIT_TRIKE, 1, NOWHERE);
    run(m, 15 * SECOND);
    CHECK(m->unit_count == 3 && b->queue_count == 1 && !b->landed && !b->ready && b->due == SHIP_TIME - 15);
    run(m, 20 * SECOND);
    CHECK(m->unit_count == 4 && !b->queue_count && m->units[3].type == UNIT_TRIKE);
    for (int i = 0; i < 3; i++)
        CHECK(unit_goal_distance(m, m->units[i].tile, AT(30, 30)) <= 3);
    // Without credits nothing; and when it goes, what is on its way is paid back.
    p->credits = 30;
    order(m, ORDER_QUEUE, b, UNIT_TANK, 1, NOWHERE);
    CHECK(!b->queue_count && p->credits == 30);
    p->credits = p->start_credits = 4000;
    order(m, ORDER_QUEUE, b, UNIT_MCV, 1, NOWHERE);
    CHECK(p->credits < 4000);
    match_demolish(m, b->id);
    CHECK(p->credits == 4000);
    // New stock comes, but not without end.
    for (int i = 0; i < 9000; i++) {
        m->tick += STOCK_TIME;
        build_stock(m);
    }
    for (int i = 0; i < UNIT_TYPES; i++)
        CHECK(m->stock[i] == (m->stock[i] ? 10 : 0));
    match_free(m);
    return true;
}

// ---- The palace ----

static Match *with_palace(House house, Building **b, uint32_t seed) {
    Match *m = flat(house, 1000, seed);
    put(m, BUILDING_CONSTRUCTION_YARD, 0, 18, 20);
    put(m, BUILDING_CONSTRUCTION_YARD, 1, 50, 50);
    *b = put(m, BUILDING_PALACE, 0, 20, 20);
    return m;
}

static int points_of(const Match *m, int player) {
    int points = 0;
    for (int i = 0; i < m->building_count; i++)
        points += m->buildings[i].id && m->buildings[i].player == player ? m->buildings[i].hitpoints : 0;
    return points;
}

// All five Fremen come every time, on sand, and Space shows where.
static bool fremen(void) {
    enum { MAPS = 60, TIMES = 6 };
    const House houses[2] = {HOUSE_ATREIDES, HOUSE_HARKONNEN};
    for (uint32_t seed = 1; seed <= MAPS; seed++) {
        Match *m = match_new(&(MatchSetup){.width = SIDE, .height = SIDE, .seed = seed, .houses = houses, .player_count = 2});
        if (seed == MAPS) { // hardly any sand
            for (int i = 0; i < SIDE * SIDE; i++)
                m->tiles[i].ground = i % SIDE / 3 == 10 && i / SIDE / 12 == 3 ? GROUND_SAND : GROUND_ROCK;
            search_ground_changed(m);
        }
        for (int time = 1; time <= TIMES; time++) {
            palace_fremen(m, &(Building){.player = 0});
            CHECK(m->unit_count == 5 * time && m->players[0].notice == NOTICE_FREMEN);
            for (int i = 5 * time - 5; i < 5 * time; i++) {
                const Unit *u = m->units + i;
                CHECK(u->wild && worm_ground(m->tiles[u->tile].ground) && m->tiles[u->tile].ground != GROUND_BLOOM &&
                      unit_goal_distance(m, u->tile, m->players[0].hit) <= 3);
            }
        }
        match_free(m);
    }
    return true;
}

static bool palace(void) {
    // Harkonnen: near where it is aimed at. It is for buildings more than units.
    enum { SHOTS = 60 };
    int hit = 0, lost = 0, far = 0;
    for (uint32_t seed = 1; seed <= SHOTS; seed++) {
        Building *b;
        Match *m = with_palace(HOUSE_HARKONNEN, &b, seed);
        const bool base = seed % 2;
        for (int i = 0; base && i < 16; i++) // from the yard on
            CHECK(put(m, BUILDING_WINDTRAP, 1, 52 + i % 4 * 2, 50 - i / 4 * 2));
        for (int i = 0; !base && i < 100; i++)
            CHECK(match_place(m, UNIT_QUAD, 1, 40 + i % 10, 30 + i / 10, 0));
        const int before = points_of(m, 1), units = m->unit_count, aim = base ? AT(56, 48) : AT(45, 35);
        order(m, ORDER_PALACE, m->buildings + 2, 0, 1, NOWHERE);
        CHECK(!m->shot_count);
        order(m, ORDER_PALACE, m->buildings + 2, 0, 1, aim);
        CHECK(m->shot_count == 1 && m->buildings[2].due == 600 && m->players[1].notice == NOTICE_MISSILE);
        order(m, ORDER_PALACE, m->buildings + 2, 0, 1, aim); // not twice
        CHECK(m->shot_count == 1);
        const int way = unit_goal_distance(m, m->shots[0].to_y / TILE * SIDE + m->shots[0].to_x / TILE, aim);
        far = way > far ? way : far;
        while (m->tick < 60 * SECOND && m->shots[0].type == SHOT_DEATH_HAND && m->shot_count) match_tick(m);
        CHECK(!m->shot_count || m->shots[0].type != SHOT_DEATH_HAND);
        lost += before - points_of(m, 1);
        for (int i = 0; i < units; i++)
            hit += !m->units[i].id;
        match_free(m);
    }
    printf("a missile lands up to %d tiles away; it takes %d hit points of a base, or %.1f of a hundred quads\n", far,
           2 * lost / SHOTS, 2. * hit / SHOTS);
    CHECK(far >= 7 && far <= 11 && lost > SHOTS / 2 * 300 && hit > SHOTS);
    // Atreides: five who fight on their own and take no orders.
    Building *b;
    Match *m = with_palace(HOUSE_ATREIDES, &b, 5);
    const Building *enemy = put(m, BUILDING_WINDTRAP, 1, 48, 50);
    const BuildingId target = enemy->id;
    order(m, ORDER_PALACE, b, 0, 1, NOWHERE);
    CHECK(m->unit_count == 5 && b->due == 300);
    UnitId ids[5];
    for (int i = 0; i < 5; i++) {
        CHECK(m->units[i].wild && (m->units[i].type == UNIT_TROOPERS || m->units[i].type == UNIT_TROOPER));
        ids[i] = m->units[i].id;
    }
    go(m, ORDER_STOP, ids, 5, NOWHERE);
    run(m, 5 * SECOND);
    CHECK(m->units[0].goal != NOWHERE || m->units[0].target.kind);
    for (int i = 0; i < 280 && match_building(m, target); i++) run(m, SECOND);
    CHECK(!match_building(m, target) || match_building(m, target)->hitpoints < building_rules[BUILDING_WINDTRAP].hitpoints);
    b = m->buildings + 2;
    while (b->due) match_tick(m);
    CHECK(m->players[0].notice == NOTICE_PALACE);
    match_free(m);
    // Ordos: one that blows itself up at a building, a unit or a wall.
    for (int what = 0; what < 3; what++) {
        m = with_palace(HOUSE_ORDOS, &b, 6);
        order(m, ORDER_PALACE, b, 0, 1, NOWHERE);
        CHECK(m->unit_count == 1 && m->units[0].type == UNIT_SABOTEUR && b->due == 300);
        const UnitId id = m->units[0].id;
        BuildingId trap = 0;
        UnitId tank = 0;
        if (what == 0)
            trap = put(m, BUILDING_WINDTRAP, 1, 48, 50)->id;
        else if (what == 1)
            tank = match_place(m, UNIT_TANK, 1, 35, 35, 0), match_unit(m, tank)->hitpoints = 20000, match_unit(m, tank)->pause = 1;
        else {
            m->tiles[AT(35, 35)].ground = GROUND_WALL;
            m->tiles[AT(35, 35)].owner = 1;
            search_ground_changed(m);
        }
        run(m, 5 * SECOND);
        CHECK(match_unit(m, id));
        const Target to = match_target(m, 0, what ? AT(35, 35) : AT(48, 50));
        CHECK(to.kind);
        match_order(m, &(Order){.kind = ORDER_ATTACK, .units = &id, .count = 1, .target = to});
        for (int i = 0; i < 90 && match_unit(m, id); i++) run(m, SECOND);
        CHECK(!match_unit(m, id));
        // What is counted: a windtrap of 300 credits. The saboteur has done its work and is not lost.
        const Tally mine = m->players[0].tally, other = m->players[1].tally;
        CHECK(!mine.units_lost && !mine.units && !mine.buildings_lost && mine.buildings == (what == 0) && mine.worth == (what ? 0 : 3));
        CHECK(!other.units && !other.buildings && other.buildings_lost == (what == 0) && other.worth == (what ? 0 : -3));
        if (what == 0)
            CHECK(!match_building(m, trap));
        else if (what == 1)
            CHECK(match_unit(m, tank)->hitpoints < 20000);
        else
            CHECK(m->tiles[AT(35, 35)].ground != GROUND_WALL);
        match_free(m);
    }
    // Not in the time of peace.
    m = with_palace(HOUSE_ORDOS, &b, 7);
    m->peace = 1000;
    order(m, ORDER_PALACE, b, 0, 1, NOWHERE);
    CHECK(!m->unit_count && !b->due);
    match_free(m);
    return true;
}

// Its victim is told when it can be seen, once for each of them; nobody else.
static bool seen_coming(void) {
    for (int fades = 0; fades < 2; fades++) {
        Match *m = flat(HOUSE_ORDOS, 1000, 1);
        put(m, BUILDING_CONSTRUCTION_YARD, 1, 50, 50);
        const Building *trap = put(m, BUILDING_WINDTRAP, 1, 48, 50);
        m->fog = true;
        m->fades = fades;
        for (int i = 0; i < SIDE * SIDE; i++)
            m->tiles[i].seen = m->tiles[i].watched = 0;
        match_see(m, 1, trap->tile, 6);
        UnitId ids[2] = {match_place(m, UNIT_SABOTEUR, 0, 20, 50, 0), match_place(m, UNIT_SABOTEUR, 0, 10, 50, 0)};
        run(m, 2 * SECOND);
        CHECK(!m->players[1].notice && !m->units[0].warned);
        int told = 0, near = 0;
        uint32_t heard = m->noise_count;
        go(m, ORDER_MOVE, ids, 2, AT(47, 50));
        for (int i = 0; i < 180 * TICKS; i++) {
            match_tick(m);
            for (; heard != m->noise_count; heard++) {
                const Noise *n = m->noises + heard % NOISES;
                if (n->kind != NOISE_NOTICE)
                    continue;
                CHECK(n->type == NOTICE_SABOTEUR && n->player == 1 && told < 2);
                near = unit_goal_distance(m, m->players[1].hit, trap->tile);
                CHECK(fades ? near <= 3 : near >= 5 && near <= 7); // a windtrap sees two tiles far
                told++;
            }
        }
        CHECK(told == 2 && !m->players[0].notice);
        match_free(m);
    }
    return true;
}

int main(void) {
    bool good = repairs();
    good &= prices();
    good &= ships();
    good &= fremen();
    good &= palace();
    good &= seen_coming();
    puts(good ? "PASS" : "FAIL");
    return !good;
}
