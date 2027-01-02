// Buildings: where they may stand, what they make, power and storage. The rules
// are those of Classic 1.0.7 (structur.c and struscr.c in src/dune2-v107/game);
// tests/native/enhanced/economy.c compares them with it. New are the queues.
#include "match.h"
#include <stdlib.h>
#include <string.h>

enum {
    STEP = 256,         // progress of an undamaged building in a step of work
    UPGRADE_STEPS = 20, // for half the price of the building
    REPAIR_POINTS = 5,  // in a step, for the price of REPAIR_PRICE
    REPAIR_PRICE = 2,
    WEAR = 1, // hit points lost to the desert, down to half
};

static const BuildingRule *rule_of(const Building *b) { return building_rules + b->type; }

static bool part_of_ground(BuildingType type) {
    return type == BUILDING_SLAB || type == BUILDING_SLAB4 || type == BUILDING_WALL;
}

Building *match_building(const Match *m, BuildingId id) {
    for (int i = 0; id && i < m->building_count; i++)
        if (m->buildings[i].id == id)
            return m->buildings + i;
    return NULL;
}

// Credits for which there is no room are lost.
static void earn(Match *m, int player, int credits) {
    Player *p = m->players + player;
    const int room = p->storage > p->start_credits ? p->storage : p->start_credits;
    p->credits += credits;
    if (p->credits > room)
        p->credits = room;
}

// What a player has of power, storage and types follows from the buildings.
static void count_up(Match *m, int player) {
    Player *p = m->players + player;
    p->storage = p->power_made = p->power_used = 0;
    p->built = 0;
    for (int i = 0; i < m->building_count; i++) {
        const Building *b = m->buildings + i;
        if (!b->id || b->player != player)
            continue;
        const BuildingRule *rule = rule_of(b);
        p->built |= 1u << b->type;
        p->storage += rule->storage;
        if (rule->power > 0)
            p->power_used += rule->power;
        else { // a damaged windtrap makes less, but at least half
            const int points = 2 * b->hitpoints < rule->hitpoints ? rule->hitpoints / 2 : b->hitpoints;
            p->power_made += -rule->power * points / rule->hitpoints;
        }
    }
    if (p->storage > p->start_credits)
        p->start_credits = 0;
    earn(m, player, 0);
}

void build_power(Match *m, int player) { count_up(m, player); }

bool player_radar(const Match *m, int player) {
    const Player *p = m->players + player;
    return p->built >> BUILDING_OUTPOST & 1 && p->power_used <= p->power_made;
}

// Where a building may stand.

bool building_tile_open(const Match *m, BuildingType type, int x, int y) {
    const bool bare = type == BUILDING_CONSTRUCTION_YARD || type == BUILDING_SLAB || type == BUILDING_SLAB4;
    if (x < 0 || y < 0 || x >= m->width || y >= m->height)
        return false;
    const Tile *tile = m->tiles + y * m->width + x;
    return ground_rules[tile->ground].buildable && !(bare && tile->ground == GROUND_SLAB) &&
           tile->unit == NOWHERE;
}

// Units come out of a building on the free tile around it that is the nearest
// to where they go.
static Unit *come_out(Match *m, const Building *b, UnitType type);
enum { SHUT = 3 * TICKS / 5 }; // rounds: who cannot get out for so long is fetched
static void queue_take(Building *b, int at);

// Something of the player next to a tile, also at a corner.
static bool touches(const Match *m, int player, int tile) {
    for (int d = 0; d < 8; d++) {
        const int beside = tile_beside(m, tile, d);
        if (beside == NOWHERE)
            continue;
        const Tile *t = m->tiles + beside;
        if (t->building != NOWHERE ? m->buildings[t->building].player == player : t->owner == player)
            return true;
    }
    return false;
}

int building_site(const Match *m, BuildingType type, int player, int x, int y) {
    const BuildingRule *rule = building_rules + type;
    int open = 0, slabs = 0;
    bool near = type == BUILDING_CONSTRUCTION_YARD;
    for (int j = y; j < y + rule->height; j++)
        for (int i = x; i < x + rule->width; i++)
            if (building_tile_open(m, type, i, j) && tile_seen(m, player, j * m->width + i)) {
                open++;
                near = near || touches(m, player, j * m->width + i);
                slabs += m->tiles[j * m->width + i].ground == GROUND_SLAB;
            }
    const int all = rule->width * rule->height;
    // Of a large slab each tile that it finds free is enough.
    return near && (type == BUILDING_SLAB4 || open == all) ? all - slabs : NO_SITE;
}

static BuildingId put_up(Match *m, BuildingType type, int player, int x, int y, int bare) {
    const BuildingRule *rule = building_rules + type;
    if (part_of_ground(type)) {
        for (int j = y; j < y + rule->height; j++)
            for (int i = x; i < x + rule->width; i++)
                if (building_tile_open(m, type, i, j)) {
                    Tile *tile = m->tiles + j * m->width + i;
                    tile->ground = type == BUILDING_WALL ? GROUND_WALL : GROUND_SLAB;
                    tile->owner = (int8_t)player;
                    tile->mark = MARK_NONE;
                    match_see(m, player, j * m->width + i, rule->sight);
                }
        m->slabs |= type != BUILDING_WALL;
        if (type == BUILDING_WALL)
            search_ground_changed(m);
        return 0;
    }
    int slot = 0;
    while (slot < m->building_count && m->buildings[slot].id) slot++;
    if (slot == m->building_count) {
        if (slot == m->building_room) {
            m->building_room = slot ? 2 * slot : 32;
            m->buildings = match_room(m->buildings, m->building_room, sizeof *m->buildings);
        }
        m->building_count++;
    }
    // Each tile without a slab costs its share of half the hit points.
    const int share = type == BUILDING_CONSTRUCTION_YARD ? 0 : 256 * bare / (rule->width * rule->height);
    const int lost = (rule->hitpoints / 2 * share + 128) / 256;
    m->buildings[slot] = (Building){.id = ++m->building_number,
                                    .type = type,
                                    .player = player,
                                    .hitpoints = rule->hitpoints - lost,
                                    .tile = y * m->width + x,
                                    .level = building_first_level(type, m->players[player].house),
                                    .bare = bare && type != BUILDING_CONSTRUCTION_YARD, // cannot stand on slabs
                                    .rally = NOWHERE,
                                    .maker = (uint8_t)m->players[player].house,
                                    .state_tick = m->tick};
    for (int j = y; j < y + rule->height; j++)
        for (int i = x; i < x + rule->width; i++) {
            Tile *tile = m->tiles + j * m->width + i;
            tile->ground = GROUND_BUILDING;
            tile->mark = MARK_NONE;
            tile->owner = NOBODY;
            tile->building = slot;
            match_see(m, player, j * m->width + i, rule->sight);
        }
    search_ground_changed(m);
    count_up(m, player);
    // A refinery comes with a harvester.
    if (type == BUILDING_REFINERY)
        carryall_brings(m, UNIT_HARVESTER, m->buildings + slot);
    return m->buildings[slot].id;
}

BuildingId match_build(Match *m, BuildingType type, int player, int x, int y) {
    if ((unsigned)type >= BUILDING_TYPES || player < 0 || player >= m->player_count)
        return 0;
    const int bare = building_site(m, type, player, x, y);
    return bare == NO_SITE ? 0 : put_up(m, type, player, x, y, bare);
}

void match_demolish(Match *m, BuildingId id) {
    Building *b = match_building(m, id);
    if (!b)
        return;
    const int player = b->player, x = b->tile % m->width, y = b->tile / m->width;
    const BuildingRule *rule = rule_of(b);
    Player *p = m->players + player;
    // What it stored goes with it.
    if (rule->storage && p->storage)
        p->credits -= (int32_t)((int64_t)(p->credits < p->storage ? p->credits : p->storage) *
                                rule->storage / p->storage);
    for (int j = y; j < y + rule->height; j++)
        for (int i = x; i < x + rule->width; i++) {
            Tile *tile = m->tiles + j * m->width + i;
            tile->ground = (uint8_t)terrain_ground(tile->image);
            tile->building = NOWHERE;
        }
    if (b->inside)
        match_remove(m, b->inside);
    for (int i = b->landed; i < b->queue_count && b->type == BUILDING_STARPORT; i++)
        earn(m, player, b->prices[i]); // the ship does not come
    free(b->queue);
    free(b->prices);
    *b = (Building){0};
    search_ground_changed(m);
    count_up(m, player);
}

// It goes to another player with who is in it and what is in work, or has landed.
// What only waits in the queue is forgotten.
void build_captured(Match *m, Building *b, int player) {
    const int before = b->player, x = b->tile % m->width, y = b->tile / m->width;
    const BuildingRule *rule = rule_of(b);
    const bool port = b->type == BUILDING_STARPORT;
    for (int at = b->queue_count - 1; at >= (port ? b->landed : 1); at--) {
        if (port)
            earn(m, before, b->prices[at]); // the ship does not come
        queue_take(b, at);
    }
    b->player = player;
    // A yard makes what its player can make, and could not get rid of anything else.
    if (b->type == BUILDING_CONSTRUCTION_YARD && b->queue_count && !building_makes(m, b, b->queue[0]))
        queue_take(b, 0);
    b->ready = port ? b->landed > 0 : b->ready;
    b->due = 0;
    b->repeat = b->upgrading = b->repairing = b->waiting = false;
    b->rally = NOWHERE;
    Unit *u = match_unit(m, b->inside);
    if (u) {
        u->player = u->home = player;
        u->deviation = 0;
        unit_peaceful(u);
        unit_go(m, u, NOWHERE);
    }
    b->known |= m->players[player].allies;
    for (int j = y; j < y + rule->height; j++)
        for (int i = x; i < x + rule->width; i++)
            match_see(m, player, j * m->width + i, rule->sight);
    count_up(m, before);
    count_up(m, player);
}

// What it makes. A yard that of the house of its player; a factory that of the house
// that built it, as in the original.

bool building_makes(const Match *m, const Building *b, int product) {
    const House house = b->type == BUILDING_CONSTRUCTION_YARD ? m->players[b->player].house : (House)b->maker;
    if (b->type == BUILDING_CONSTRUCTION_YARD)
        return product >= 0 && product < BUILDING_TYPES &&
               building_rules[product].houses & 1u << house && building_rules[product].level <= b->level;
    for (const int *made = rule_of(b)->products; *made != NO_PRODUCT; made++)
        if (*made == product)
            return b->type == BUILDING_STARPORT ||
                   (unit_rules[product].houses & 1u << house && unit_level(product, house) <= b->level);
    return false;
}

bool building_offers(const Match *m, const Building *b, int product) {
    if (!building_makes(m, b, product))
        return false;
    if (b->type == BUILDING_STARPORT)
        return m->stock[product] > 0;
    const Player *p = m->players + b->player;
    const uint32_t needs = b->type == BUILDING_CONSTRUCTION_YARD ? building_needs(product, p->house)
                                                                 : unit_rules[product].needs;
    return (p->built & needs) == needs;
}

bool building_can_upgrade(const Match *m, const Building *b) {
    const Player *p = m->players + b->player;
    if (b->level >= building_levels(b->type, (House)b->maker) || b->hitpoints < rule_of(b)->hitpoints)
        return false;
    // The second one of a construction yard is for the rocket turret.
    const uint32_t needs = building_needs(BUILDING_ROCKET_TURRET, p->house);
    return b->type != BUILDING_CONSTRUCTION_YARD || b->level != 1 || (p->built & needs) == needs;
}

int building_queued(const Building *b, int product) {
    int count = 0;
    for (int i = 0; i < b->queue_count; i++)
        count += b->queue[i] == product;
    return count;
}

static int cost_of(const Building *b) {
    return b->type == BUILDING_CONSTRUCTION_YARD ? building_rules[b->queue[0]].cost
                                                 : unit_rules[b->queue[0]].cost;
}

static int time_of(const Building *b) {
    return STEP * (b->type == BUILDING_CONSTRUCTION_YARD ? building_rules[b->queue[0]].build_time
                                                         : unit_rules[b->queue[0]].build_time);
}

int building_done(const Match *m, const Building *b) {
    if (b->type == BUILDING_STARPORT)
        return b->due ? (SHIP_TIME - b->due) * 256 / SHIP_TIME : b->landed ? 256 : 0;
    if (b->type == BUILDING_PALACE)
        return 256 - b->due * 256 / palace_time(m->players[b->player].house);
    if (b->type == BUILDING_REPAIR) {
        const Unit *u = match_unit(m, b->inside);
        return u ? u->hitpoints * 256 / unit_rules[u->type].hitpoints : 0;
    }
    if (b->upgrading)
        return b->upgrade * 256 / UPGRADE_STEPS;
    return !b->queue_count ? 0 : b->ready ? 256 : (int)((int64_t)b->progress * 256 / time_of(b));
}

// ---- The starport ----

static void queue_add(Building *b, int product) {
    if (b->queue_count == b->queue_room) {
        b->queue_room = b->queue_room ? 2 * b->queue_room : 8;
        b->queue = match_room(b->queue, b->queue_room, sizeof *b->queue);
        b->prices = match_room(b->prices, b->queue_room, sizeof *b->prices);
    }
    b->prices[b->queue_count] = 0;
    b->queue[b->queue_count++] = product;
}

static void queue_take(Building *b, int at) {
    const size_t rest = (size_t)(--b->queue_count - at);
    memmove(b->queue + at, b->queue + at + 1, rest * sizeof *b->queue);
    memmove(b->prices + at, b->prices + at + 1, rest * sizeof *b->prices);
    if (at)
        return;
    b->progress = b->paid = 0;
    b->ready = b->waiting = false;
}

// The first has left the building.
static void queue_next(Building *b) {
    const int product = b->queue[0];
    queue_take(b, 0);
    if (b->landed)
        b->ready = --b->landed;
    if (b->repeat)
        queue_add(b, product);
}

// A number that follows from others, always in the same way.
static uint32_t mixed(uint32_t a, uint32_t b, uint32_t c) {
    uint32_t x = a ^ b * 0x9e3779b1u ^ c * 0x85ebca6bu;
    x = (x ^ x >> 15) * 0x2c1b3c6du;
    x = (x ^ x >> 12) * 0x297a2d39u;
    return x ^ x >> 15;
}

// Of the original (starport_price in ui/factory.c): 40 to 160 percent, in the
// middle more often than at the ends, and new every minute. All players pay the
// same.
int building_price(const Match *m, const Building *b, int product) {
    enum { HALF = 7, LEAST = 4, MOST = 999 };
    if (b->type == BUILDING_CONSTRUCTION_YARD)
        return building_rules[product].cost;
    const int cost = unit_rules[product].cost;
    if (b->type != BUILDING_STARPORT)
        return cost;
    const uint32_t drawn = mixed(m->market, m->tick / MINUTE_TICKS, (uint32_t)product);
    const int price = cost / 10 * (LEAST + (int)(drawn % HALF + drawn / HALF % HALF));
    return price < MOST ? price : MOST;
}

void market_open(Match *m, uint32_t seed) {
    // As in the last missions.
    static const int first[UNIT_TYPES] = {[UNIT_TRIKE] = 5,    [UNIT_QUAD] = 5,      [UNIT_TANK] = 5, [UNIT_SIEGE_TANK] = 3,
                                          [UNIT_LAUNCHER] = 4, [UNIT_HARVESTER] = 2, [UNIT_MCV] = 2,
                                          [UNIT_CARRYALL] = 2, [UNIT_THOPTER] = 5};
    memcpy(m->stock, first, sizeof first);
    m->market = mixed(seed, 1, 1);
}

// Of the 27 types of the original one is drawn, and that is not always for sale.
void build_stock(Match *m) {
    enum { TYPES = 27, STOCK_MOST = 10 };
    const int *sold = building_rules[BUILDING_STARPORT].products;
    const uint32_t drawn = mixed(m->market, m->tick, TYPES) % TYPES;
    for (uint32_t i = 0; sold[i] != NO_PRODUCT; i++)
        if (i == drawn && m->stock[sold[i]] < STOCK_MOST)
            m->stock[sold[i]]++;
}

// It is paid at once, and what is ordered until the ship comes is on it.
static void buy(Match *m, Building *b, int product, int count) {
    Player *p = m->players + b->player;
    for (const int price = building_price(m, b, product); count > 0 && building_offers(m, b, product) && p->credits >= price; count--) {
        p->credits -= price;
        m->stock[product]--;
        queue_add(b, product);
        b->prices[b->queue_count - 1] = price;
        if (!b->due)
            b->due = SHIP_TIME;
    }
}

static void buy_less(Match *m, Building *b, int product, int count) {
    for (int at = b->queue_count - 1; at >= b->landed && count > 0; at--)
        if (b->queue[at] == product) {
            const int landed = b->landed;
            const bool ready = b->ready;
            earn(m, b->player, b->prices[at]);
            m->stock[product]++;
            queue_take(b, at);
            b->landed = landed;
            b->ready = ready;
            count--;
        }
    if (b->queue_count == b->landed)
        b->due = 0;
}

// ---- The palace ----

static void use_palace(Match *m, Building *b, int32_t tile) {
    const House house = m->players[b->player].house;
    if (b->type != BUILDING_PALACE || b->due || m->tick < m->peace)
        return;
    const BuildingId id = b->id;
    switch (palace_weapon(house)) {
    case PALACE_MISSILE:
        if (tile < 0 || tile >= m->width * m->height)
            return;
        palace_missile(m, b, tile);
        break;
    case PALACE_FREMEN: palace_fremen(m, b); break;
    case PALACE_SABOTEUR:
        if (!come_out(m, b, UNIT_SABOTEUR))
            return; // no room: later
        break;
    }
    match_building(m, id)->due = palace_time(house);
}

void build_second(Match *m) {
    for (int i = 0; i < m->building_count; i++) {
        Building *b = m->buildings + i;
        if (!b->id || !b->due || --b->due)
            continue;
        if (b->type == BUILDING_STARPORT) {
            b->landed = b->queue_count;
            b->ready = b->landed;
            b->landed_tick = m->tick;
        }
        player_notice(m, b->player, b->type == BUILDING_STARPORT ? NOTICE_DELIVERY : NOTICE_PALACE);
    }
}

// ---- Orders ----

bool building_rallies(BuildingType type) {
    return *building_rules[type].products != NO_PRODUCT || type == BUILDING_REPAIR;
}

void order_building(Match *m, const Order *order) {
    Building *b = match_building(m, order->building);
    if (!b || b->player != order->player)
        return;
    if (b->type == BUILDING_STARPORT && (order->kind == ORDER_QUEUE || order->kind == ORDER_UNQUEUE)) {
        (order->kind == ORDER_QUEUE ? buy : buy_less)(m, b, order->product, order->count);
        return;
    }
    const bool inside = order->tile >= 0 && order->tile < m->width * m->height;
    switch (order->kind) {
    case ORDER_QUEUE:
        for (int i = 0; i < order->count && building_offers(m, b, order->product); i++)
            queue_add(b, order->product);
        break;
    case ORDER_UNQUEUE:
        for (int at = b->queue_count - 1, left = order->count; at >= 0 && left > 0; at--)
            if (b->queue[at] == order->product) {
                if (!at) // in work, or finished and still here
                    earn(m, b->player, b->paid);
                queue_take(b, at);
                left--;
            }
        break;
    case ORDER_REPEAT: b->repeat = order->on && b->type != BUILDING_STARPORT; break;
    case ORDER_RALLY:
        if (building_rallies(b->type))
            b->rally = inside ? order->tile : NOWHERE;
        break;
    case ORDER_PLACE:
        if (b->type == BUILDING_CONSTRUCTION_YARD && b->ready && inside) {
            const int x = order->tile % m->width, y = order->tile / m->width, type = b->queue[0];
            const int bare = building_site(m, type, b->player, x, y);
            if (bare == NO_SITE)
                break;
            queue_next(b); // b is not good any more after the next line
            put_up(m, type, order->player, x, y, bare);
        }
        break;
    case ORDER_REPAIR:
        b->repairing = order->on && b->hitpoints < rule_of(b)->hitpoints;
        if (b->repairing)
            b->upgrading = false;
        break;
    case ORDER_UPGRADE: b->upgrading = order->on && building_can_upgrade(m, b); break;
    case ORDER_PALACE: use_palace(m, b, order->tile); break;
    default: break;
    }
}

void order_deploy(Match *m, Unit *u) {
    static const int places[4][2] = {{0, 0}, {-1, 0}, {0, -1}, {-1, -1}};
    if (u->type != UNIT_MCV || u->next != NOWHERE || u->player >= m->player_count)
        return;
    const int x = u->tile % m->width, y = u->tile / m->width, player = u->player, slot = m->tiles[u->tile].unit;
    m->tiles[u->tile].unit = NOWHERE; // it does not stand in its own way
    for (int i = 0; i < 4; i++)
        if (building_site(m, BUILDING_CONSTRUCTION_YARD, player, x + places[i][0], y + places[i][1]) != NO_SITE) {
            m->tiles[u->tile].unit = slot;
            match_remove(m, u->id);
            match_build(m, BUILDING_CONSTRUCTION_YARD, player, x + places[i][0], y + places[i][1]);
            return;
        }
    m->tiles[u->tile].unit = slot;
}

// Work.

static bool pay(Match *m, Building *b, int credits) {
    Player *p = m->players + b->player;
    b->waiting = p->credits < credits;
    if (!b->waiting)
        p->credits -= credits;
    return !b->waiting;
}

static void upgrade_step(Match *m, Building *b) {
    const int price = rule_of(b)->cost / 2, next = b->upgrade + 1;
    if (!pay(m, b, price * next / UPGRADE_STEPS - price * b->upgrade / UPGRADE_STEPS))
        return;
    b->upgrade = next;
    if (next == UPGRADE_STEPS) {
        b->upgrade = 0;
        b->level++;
        b->upgrading = false;
    }
}

static void repair_step(Match *m, Building *b) {
    const BuildingRule *rule = rule_of(b);
    const int cost = rule->cost * REPAIR_PRICE + b->rest;
    if (!pay(m, b, cost / rule->hitpoints))
        return;
    b->rest = cost % rule->hitpoints;
    b->hitpoints += REPAIR_POINTS;
    if (b->hitpoints >= rule->hitpoints) {
        b->hitpoints = rule->hitpoints;
        b->rest = 0;
        b->repairing = false;
    }
    if (b->type == BUILDING_WINDTRAP)
        count_up(m, b->player);
}

// Vehicles, and not the MCV and aircraft, as in the original.
bool can_mend(const Match *m, const Unit *u, const Building *b) {
    (void)m;
    return b->type == BUILDING_REPAIR && b->player == u->player && unit_rules[u->type].movement != MOVE_FOOT &&
           !unit_flies(u->type) && u->type != UNIT_MCV && u->hitpoints < unit_rules[u->type].hitpoints;
}

// All hit points of a unit take a quarter of the time that it takes to make it,
// and for each step 2/256 of its price. Here they come back little by little.
// The rests of the divisions are in progress and paid.
static void mend_step(Match *m, Building *b) {
    enum { PRICE_PART = 128, QUARTER = 4 };
    Unit *u = match_unit(m, b->inside);
    b->waiting = false;
    if (!u || u->work != WORK_UNLOAD || u->goal != NOWHERE || u->hitpoints >= unit_rules[u->type].hitpoints)
        return;
    const UnitRule *rule = unit_rules + u->type;
    const int speed = STEP * b->hitpoints / rule_of(b)->hitpoints; // slower when damaged
    const int all = STEP * rule->build_time / QUARTER;
    const int cost = rule->cost * speed + b->paid, points = rule->hitpoints * speed + b->progress;
    if (!pay(m, b, cost / (STEP * PRICE_PART)))
        return;
    b->paid = cost % (STEP * PRICE_PART);
    b->progress = points % all;
    u->hitpoints += points / all;
    if (u->hitpoints < rule->hitpoints)
        return;
    u->hitpoints = rule->hitpoints;
    match_noise(m, (Noise){.kind = NOISE_REPAIRED, .player = b->player, .type = u->type, .by = NOBODY});
}

static void production_step(Match *m, Building *b) {
    // A building that it needs may be gone since the order.
    while (b->queue_count && !b->ready && !b->progress && !building_offers(m, b, b->queue[0]))
        queue_take(b, 0);
    if (!b->queue_count || b->ready)
        return;
    const int all = time_of(b);
    int progress = b->progress + STEP * b->hitpoints / rule_of(b)->hitpoints; // slower when damaged
    if (progress > all)
        progress = all;
    const int due = (int)((int64_t)cost_of(b) * progress / all);
    if (!pay(m, b, due - b->paid))
        return;
    b->paid = due;
    b->progress = progress;
    b->ready = progress == all;
    if (b->ready && b->type == BUILDING_CONSTRUCTION_YARD)
        match_noise(m, (Noise){.kind = NOISE_BUILT, .player = b->player, .type = b->queue[0], .by = NOBODY});
}

void build_work(Match *m) {
    for (int i = 0; i < m->building_count; i++) {
        Building *b = m->buildings + i;
        if (!b->id)
            continue;
        if (b->upgrading)
            upgrade_step(m, b);
        else if (b->repairing)
            repair_step(m, b);
        else if (b->type == BUILDING_REPAIR)
            mend_step(m, b);
        else if (b->type != BUILDING_STARPORT && b->type != BUILDING_PALACE)
            production_step(m, b);
    }
}

// The desert, where there is no slab below a building, and what too little power
// does to all of them. The original meant the first to be so too, but by a mistake
// of it (structur.c) slabs did not help.
void build_wear(Match *m) {
    for (int i = 0; i < m->building_count; i++) {
        Building *b = m->buildings + i;
        if (!b->id)
            continue;
        const Player *p = m->players + b->player;
        const int full = rule_of(b)->hitpoints;
        int limit = p->power_made < p->power_used ? (int)((int64_t)full * p->power_made / p->power_used) : full;
        limit = limit < full / 2 ? full / 2 : limit;
        int lost = b->bare && b->hitpoints > full / 2 ? WEAR : 0;
        lost += b->hitpoints - lost > limit;
        b->hitpoints -= lost;
        if (b->type == BUILDING_WINDTRAP)
            count_up(m, b->player);
    }
}

// Units come out.

int building_exit(const Match *m, const Building *b, UnitType type, int toward, uint8_t *facing) {
    const BuildingRule *rule = rule_of(b);
    const int left = b->tile % m->width, top = b->tile / m->width;
    // Without a goal in front of it.
    const int to_x = toward == NOWHERE ? left + rule->width / 2 : toward % m->width;
    const int to_y = toward == NOWHERE ? top + rule->height + 1 : toward / m->width;
    int best = NOWHERE, best_way = 0;
    for (int y = top - 1; y <= top + rule->height; y++)
        for (int x = left - 1; x <= left + rule->width; x++) {
            const int tile = y * m->width + x;
            if (x < 0 || y < 0 || x >= m->width || y >= m->height || !can_enter(m, type, tile) ||
                m->tiles[tile].unit != NOWHERE || m->tiles[tile].ground == GROUND_BLOOM)
                continue;
            const int dx = abs(x - to_x), dy = abs(y - to_y), way = dx > dy ? 2 * dx + dy : 2 * dy + dx;
            if (best != NOWHERE && way >= best_way)
                continue;
            static const uint8_t away[3][3] = {{224, 0, 32}, {192, 0, 64}, {160, 128, 96}};
            best = tile;
            best_way = way;
            if (facing)
                *facing = away[y < top ? 0 : y < top + rule->height ? 1 : 2]
                              [x < left ? 0 : x < left + rule->width ? 1 : 2];
        }
    return best;
}

static Unit *come_out(Match *m, const Building *b, UnitType type) {
    uint8_t facing = 0;
    const BuildingRule *rule = rule_of(b);
    // Aircraft take off from the roof.
    const int tile = unit_flies(type) ? b->tile + rule->height / 2 * m->width + rule->width / 2
                                      : building_exit(m, b, type, b->rally, &facing);
    return tile == NOWHERE ? NULL
                           : match_unit(m, match_place(m, type, b->player, tile % m->width,
                                                       tile / m->width, facing));
}

static void deployed(Match *m, const Unit *u) {
    match_noise(m, (Noise){.kind = NOISE_DEPLOYED, .player = u->player, .type = u->type, .by = NOBODY});
}

static void to_rally(Match *m, const Building *b, Unit *u) {
    int32_t place;
    if (u->type == UNIT_CARRYALL) { // it waits there for work
        u->post = b->rally;
        return;
    }
    if (unit_flies(u->type)) {
        aircraft_go(m, &u, 1, b->rally, false);
        return;
    }
    search_places(m, b->rally, &u, 1, &place);
    unit_go(m, u, place);
}

// Who is in a refinery or a repair facility, and out again.
static void unload(Match *m, Building *b) {
    enum { MOST = 3, CREDITS = 7, PAUSE = 8 }; // spice in a round, for each of it, rounds
    if (b->pause && --b->pause)
        return;
    Unit *u = match_unit(m, b->inside);
    if (!u)
        b->inside = 0;
    if (!u || u->work != WORK_UNLOAD)
        return;
    const bool mends = b->type == BUILDING_REPAIR;
    if (mends && u->goal == NOWHERE && u->hitpoints < unit_rules[u->type].hitpoints)
        return;
    if (!mends && u->load && u->goal == NOWHERE) { // it may be sent away in between
        const int full = rule_of(b)->hitpoints;
        int amount = (2 * MOST * b->hitpoints + full) / (2 * full); // less when damaged
        amount = amount < 1 ? 1 : amount > u->load ? u->load : amount;
        u->load -= amount;
        earn(m, b->player, CREDITS * amount);
        m->players[b->player].tally.spice += CREDITS * amount;
        b->pause = PAUSE;
        return;
    }
    if (u->type == UNIT_HARVESTER && u->goal == NOWHERE)
        u->field = harvest_field(m, u);
    if (u->type == UNIT_HARVESTER && u->goal == NOWHERE && carryall_call(m, u, u->field))
        return; // it comes for it
    uint8_t facing = 0;
    const int tile = building_exit(m, b, u->type, u->goal != NOWHERE ? u->goal : u->type == UNIT_HARVESTER ? u->field : b->rally, &facing);
    if (tile == NOWHERE) {
        if (b->shut < SHUT) {
            b->shut++;
            return;
        }
        if (u->goal == NOWHERE && u->type != UNIT_HARVESTER && b->rally != NOWHERE)
            unit_go(m, u, b->rally);
        carryall_frees(m, u->id);
        return;
    }
    b->shut = 0;
    m->tiles[tile].unit = (int)(u - m->units);
    u->tile = tile;
    unit_sees(m, u);
    u->x = u->old_x = tile % m->width * TILE + TILE / 2;
    u->y = u->old_y = tile / m->width * TILE + TILE / 2;
    u->facing = u->turn_from = u->turn_to = facing;
    u->dock = 0;
    b->inside = 0;
    if (u->type != UNIT_HARVESTER) {
        u->work = WORK_NONE;
        if (u->goal == NOWHERE && b->rally != NOWHERE)
            to_rally(m, b, u);
        return;
    }
    u->work = u->goal == NOWHERE || has_spice(m, u->goal) ? WORK_HARVEST : WORK_NONE;
}

// Somebody is on the way to it.
static bool awaits(const Match *m, const Building *b) {
    for (int i = 0; i < m->unit_count; i++)
        if (m->units[i].id && m->units[i].dock == b->id && m->units[i].work)
            return true;
    return false;
}

static BuildingState state_of(const Match *m, const Building *b) {
    const Unit *u = match_unit(m, b->inside);
    switch (b->type) {
    case BUILDING_REFINERY: return u && u->work == WORK_UNLOAD ? BUILDING_READY : awaits(m, b) ? BUILDING_BUSY : BUILDING_IDLE;
    case BUILDING_REPAIR:
        return !u ? BUILDING_IDLE : u->work != WORK_UNLOAD || u->hitpoints < unit_rules[u->type].hitpoints ? BUILDING_BUSY : BUILDING_READY;
    case BUILDING_STARPORT: return b->landed || u ? BUILDING_READY : b->due ? BUILDING_BUSY : BUILDING_IDLE;
    default: return b->ready || u ? BUILDING_READY : b->queue_count ? BUILDING_BUSY : BUILDING_IDLE;
    }
}

// Its picture can have somebody in it, who must not be seen beside it at the same time.
void building_shows(const Match *m, Building *b) {
    const BuildingState state = state_of(m, b);
    if (state != b->state)
        b->state = state, b->state_tick = m->tick;
}

// In Classic it takes up to a second until the script of a factory lets a unit out, and
// that long it is seen in front of a heavy factory, the lamp of a light one is green, or the
// dome of a hi-tech one opens.
static bool opens(const Match *m, const Building *b) {
    return (b->type == BUILDING_HEAVY_FACTORY || b->type == BUILDING_LIGHT_FACTORY || b->type == BUILDING_HI_TECH) && m->tick - b->state_tick < TICKS;
}

// A new unit without a way out waits in the building, until it is fetched or there is one.
static void keep_inside(Match *m, Building *b) {
    const BuildingRule *rule = rule_of(b);
    Unit *u = match_unit_new(m, b->queue[0], b->player, b->tile + rule->height / 2 * m->width + rule->width / 2, 128);
    u->work = WORK_UNLOAD;
    u->dock = b->id;
    unit_go(m, u, b->rally);
    b->inside = u->id;
    deployed(m, u);
    queue_next(b);
}

void build_round(Match *m) {
    for (int i = 0; i < m->building_count; i++) {
        Building *b = m->buildings + i;
        if (!b->id)
            continue;
        if (b->inside)
            unload(m, b);
        building_shows(m, b);
        if (!b->ready || b->inside || b->type == BUILDING_CONSTRUCTION_YARD || opens(m, b))
            continue;
        Unit *u = come_out(m, b, b->queue[0]);
        if (!u) { // somebody may only be in the way
            if (b->shut < SHUT)
                b->shut++;
            else
                keep_inside(m, b);
            continue;
        }
        b->shut = 0;
        deployed(m, u);
        if (b->rally != NOWHERE) {
            to_rally(m, b, u);
            if (u->type == UNIT_HARVESTER && has_spice(m, b->rally))
                u->work = WORK_HARVEST;
        } else if (u->type == UNIT_HARVESTER)
            u->work = WORK_HARVEST;
        queue_next(b);
        building_shows(m, b);
    }
}

// Nobody with a refinery is ever without a harvester, as in the original.
void build_harvesters(Match *m) {
    for (int player = 0; player < m->player_count; player++) {
        bool there = false;
        for (int i = 0; i < m->unit_count && !there; i++)
            there = m->units[i].id && m->units[i].player == player && m->units[i].type == UNIT_HARVESTER;
        for (int i = 0; i < m->building_count && !there; i++) {
            const Building *b = m->buildings + i;
            if (!b->id || b->player != player || b->type != BUILDING_REFINERY)
                continue;
            deployed(m, carryall_brings(m, UNIT_HARVESTER, b));
            there = true;
        }
    }
}
