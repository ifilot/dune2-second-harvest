#include "demo.h"
#include <stdlib.h>

enum { PEACE = 60 * TICKS }; // to look around first
enum { SEND = 25 * TICKS }; // between two orders for the same house

static const UnitType army[] = {
    UNIT_TANK,        UNIT_TANK,         UNIT_TANK,      UNIT_TANK,        UNIT_SIEGE_TANK,
    UNIT_SIEGE_TANK,  UNIT_LAUNCHER,     UNIT_LAUNCHER,  UNIT_QUAD,        UNIT_QUAD,
    UNIT_QUAD,        UNIT_TRIKE,        UNIT_TRIKE,     UNIT_RAIDER_TRIKE, UNIT_SONIC_TANK,
    UNIT_DEVASTATOR,  UNIT_DEVIATOR,     UNIT_HARVESTER, UNIT_MCV,         UNIT_INFANTRY,
    UNIT_INFANTRY,    UNIT_TROOPERS,     UNIT_TROOPERS,  UNIT_SOLDIER,     UNIT_SOLDIER,
    UNIT_TROOPER};
enum { ARMY = sizeof army / sizeof *army };

static uint32_t draw(Demo *d) {
    d->random = d->random * 1664525u + 1013904223u;
    return d->random >> 8;
}

// Room for a building with a way around it, which may be of sand.
static bool roomy(const Match *m, int x, int y, int width, int height) {
    for (int j = y - 1; j <= y + height; j++)
        for (int i = x - 1; i <= x + width; i++) {
            if (i < 0 || j < 0 || i >= m->width || j >= m->height)
                return false;
            const Tile *tile = m->tiles + j * m->width + i;
            const bool inside = i >= x && j >= y && i < x + width && j < y + height;
            if (inside ? !ground_rules[tile->ground].buildable || tile->unit != NOWHERE
                       : tile->building != NOWHERE || !can_enter(m, UNIT_TANK, j * m->width + i))
                return false;
        }
    return true;
}

// Slabs on all of a part of the map that takes them.
static void pave(Match *m, int player, int x, int y, int width, int height) {
    for (bool more = true; more;) {
        more = false;
        for (int j = y; j < y + height; j++)
            for (int i = x; i < x + width; i++)
                if (building_site(m, BUILDING_SLAB, player, i, j) != NO_SITE) {
                    match_build(m, BUILDING_SLAB, player, i, j);
                    more = true;
                }
    }
}

static void base_build(Match *m, int player, int yard, int region) {
    static const BuildingType plan[] = {
        BUILDING_CONSTRUCTION_YARD, BUILDING_WINDTRAP, BUILDING_REFINERY,      BUILDING_OUTPOST,
        BUILDING_LIGHT_FACTORY,     BUILDING_WINDTRAP, BUILDING_HEAVY_FACTORY, BUILDING_SILO,
        BUILDING_WINDTRAP,          BUILDING_BARRACKS, BUILDING_WOR,           BUILDING_REPAIR,
        BUILDING_ROCKET_TURRET,     BUILDING_TURRET};
    const int side = m->width;
    for (size_t k = 0; k < sizeof plan / sizeof *plan; k++) {
        const BuildingRule *rule = building_rules + plan[k];
        if (k && !(rule->houses & 1u << m->players[player].house))
            continue;
        int best = NOWHERE, best_way = 0;
        for (int tile = 0; tile < m->width * m->height; tile++) {
            const int x = tile % side, y = tile / side, way = unit_goal_distance(m, yard, tile);
            if ((best != NOWHERE && way >= best_way) || !roomy(m, x, y, rule->width, rule->height) ||
                search_region(m, UNIT_TANK, tile) != region)
                continue;
            bool near = !k;
            for (int j = y - 1; j <= y + rule->height && !near; j++)
                for (int i = x - 1; i <= x + rule->width && !near; i++)
                    near = building_site(m, BUILDING_SLAB, player, i, j) != NO_SITE ||
                           m->tiles[j * side + i].owner == player;
            if (near)
                best = tile, best_way = way;
        }
        if (best == NOWHERE)
            continue;
        const int x = best % side, y = best / side;
        if (k)
            pave(m, player, x - 1, y - 1, rule->width + 2, rule->height + 2);
        match_build(m, plan[k], player, x, y);
        region = search_region(m, UNIT_TANK, m->units[player * ARMY].tile);
    }
}

Demo demo_new(uint32_t seed, int side, bool bases) {
    static const House houses[DEMO_HOUSES] = {HOUSE_HARKONNEN, HOUSE_ATREIDES, HOUSE_ORDOS};
    int32_t starts[DEMO_HOUSES];
    terrain_starts(side, side, DEMO_HOUSES, seed, starts);
    Demo d = {.match = match_new(&(MatchSetup){.width = side,
                                               .height = side,
                                               .seed = seed,
                                               .houses = houses,
                                               .player_count = DEMO_HOUSES,
                                               .credits = 5000,
                                               .peace = PEACE,
                                               .starts = bases ? starts : NULL}),
              .random = seed};
    Match *m = d.match;
    if (!m)
        return d;
    const int region = search_largest(m);
    for (int house = 0; house < DEMO_HOUSES; house++) {
        // The units of a base stand between it and the middle of the map.
        int x = starts[house] % side, y = starts[house] / side;
        x += bases ? (side / 2 - x) * 2 / 5 : 0;
        y += bases ? (side / 2 - y) * 2 / 5 : 0;
        int placed = 0;
        // Ring by ring around the place, with a tile between two units.
        for (int ring = 0; ring < side && placed < ARMY; ring += 2)
            for (int dy = -ring; dy <= ring && placed < ARMY; dy += 2)
                for (int dx = -ring; dx <= ring && placed < ARMY; dx += 2) {
                    if ((abs(dx) != ring && abs(dy) != ring) || x + dx < 0 || y + dy < 0 ||
                        x + dx >= side || y + dy >= side)
                        continue;
                    const int tile = (y + dy) * side + x + dx;
                    if (search_region(m, UNIT_TANK, tile) != region ||
                        !match_place(m, army[placed], house, x + dx, y + dy,
                                     (uint8_t)(draw(&d) % 8 * 32)))
                        continue;
                    if (!placed++)
                        d.start[house] = tile;
                }
    }
    for (int house = 0; bases && house < DEMO_HOUSES; house++)
        base_build(m, house, starts[house], region);
    for (int house = 0; house < DEMO_HOUSES; house++)
        d.base[house] = bases ? starts[house] : d.start[house];
    return d;
}

static void send(Demo *d, int house) {
    Match *m = d->match;
    UnitId units[ARMY];
    int count = 0;
    for (int i = 0; i < m->unit_count && count < ARMY; i++)
        if (m->units[i].id && m->units[i].player == house && !m->units[i].work)
            units[count++] = m->units[i].id;
    if (!count)
        return;
    const int region = search_region(m, UNIT_TANK, match_unit(m, units[0])->tile);
    for (int tries = 0; tries < 100; tries++) {
        int tile = (int)(draw(d) % (uint32_t)(m->width * m->height));
        const bool attack = m->building_count && !(tries % 2) && m->tick > m->peace;
        if (attack) { // beside a building of another house
            const Building *b = m->buildings + draw(d) % (uint32_t)m->building_count;
            tile = b->id && b->player != house ? b->tile - 1 : 0;
            if (tile < 0 || !tile)
                continue;
        }
        if (search_region(m, UNIT_TANK, tile) == region) {
            match_order(m, &(Order){.kind = attack ? ORDER_ADVANCE : ORDER_MOVE, .player = house, .tile = tile, .units = units, .count = count});
            return;
        }
    }
}

void demo_tick(Demo *d) {
    for (int house = 0; house < DEMO_HOUSES; house++)
        if (house != DEMO_PLAYER && d->match->tick % SEND == (uint32_t)(house + 1) * 2 * TICKS)
            send(d, house);
    match_tick(d->match);
}
