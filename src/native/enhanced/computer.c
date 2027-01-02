#include "computer.h"
#include <stdlib.h>
#include <string.h>

enum {
    SECOND = TICKS,
    MINUTE = 60 * TICKS,
    BASE = 26,           // tiles from home within which it builds
    ALARM = 8,           // tiles around its buildings in which it wants no enemy
    FRONT = 7,           // tiles from home to where its units wait
    GATHERED = 10,       // tiles from there that are near enough
    STAGE = 14,          // tiles from the target: out of reach of what is there
    DEFENDERS = 9,       // tiles from its first unit within which an attack fights units before turrets
    NEXT_WAVE = 700,     // credits more for each attack after the first
    LAST_WAVE = 9000,
    TOO_LONG = 5 * MINUTE,   // it does not wait longer than this for more units
    TOGETHER = 6,        // tiles from there that are near enough
    STAGE_TIME = MINUTE, // at most, for those that are slow
    RESERVE = 700,       // credits that it keeps for the base until that has all it needs
};

// How well it plays: with more or less of what the player can have too. Normal
// is the one that the others are measured by (tests/native/enhanced/computer.c).
typedef struct {
    int army;       // units with a weapon, at most
    int harvesters; // for each refinery
    int refineries; // at most
    int first_wave; // credits that the units of its first attack have cost
    int peace;      // minutes before that
    int rest;       // minutes between two attacks, at least
    int carryalls;  // at most, and not more than refineries
    int thopters;   // at most
    int scouts;     // as long as it knows of no enemy; one more every five minutes
    int flees;      // tiles from a sandworm: a harvester goes home, also without a carryall
} Style;
static const Style styles[DIFFICULTIES] = {[EASY] = {15, 1, 2, 1000, 12, 4, 1, 2, 1, 0},
                                           [NORMAL] = {60, 2, 3, 1500, 0, 0, 2, 4, 2, 6},
                                           [HARD] = {60, 3, 5, 1000, 0, 0, 3, 6, 3, 9}};
static const Style *style(const Computer *c) { return styles + c->difficulty; }

static uint32_t draw(Computer *c, int below) {
    c->random = c->random * 1664525u + 1013904223u;
    return (c->random >> 8) % (uint32_t)below;
}

void computer_open(Computer *c, int player, Difficulty difficulty, int32_t home, uint32_t seed) {
    *c = (Computer){.player = player, .difficulty = difficulty, .random = seed * 31 + (uint32_t)player * 7919, .home = home,
                    .enemy = NOWHERE, .rally = home, .stage = NOWHERE};
}

void computer_close(Computer *c) {
    free(c->strike);
    *c = (Computer){0};
}

// ---- What there is ----

typedef struct {
    int buildings[BUILDING_TYPES], units[UNIT_TYPES]; // those in a queue too
    int army;
} Counts;

static Counts count_all(const Computer *c, const Match *m) {
    Counts n = {0};
    for (int i = 0; i < m->building_count; i++) {
        const Building *b = m->buildings + i;
        if (!b->id || b->player != c->player)
            continue;
        n.buildings[b->type]++;
        for (int k = 0; k < b->queue_count; k++)
            (b->type == BUILDING_CONSTRUCTION_YARD ? n.buildings : n.units)[b->queue[k]]++;
    }
    for (int i = 0; i < m->unit_count; i++)
        if (m->units[i].id && m->units[i].player == c->player && !m->units[i].wild && !m->units[i].visits)
            n.units[m->units[i].type]++;
    for (int i = 0; i < UNIT_TYPES; i++)
        n.army += unit_rules[i].weapon.shot && !unit_flies(i) ? n.units[i] : 0;
    return n;
}

static bool knows(const Computer *c, const Match *m, const Building *b) {
    return b->id && match_enemies(m, c->player, b->player) && building_seen(m, c->player, b);
}

static bool sees(const Computer *c, const Match *m, const Unit *u) {
    return u->id && !unit_inside(u) && tile_watched(m, c->player, u->tile);
}

static int credits_of(const Computer *c, const Match *m) { return m->players[c->player].credits; }

static void order_one(const Computer *c, Match *m, OrderKind kind, UnitId unit, int tile) {
    match_order(m, &(Order){.kind = kind, .player = c->player, .tile = tile, .units = &unit, .count = 1});
}

static void order_at(const Computer *c, Match *m, OrderKind kind, const Building *b, int product, int tile) {
    match_order(m, &(Order){.kind = kind, .player = c->player, .building = b->id, .product = product,
                            .tile = tile, .count = 1, .on = true});
}

static int32_t middle_tile(const Match *m, const Building *b) {
    const BuildingRule *rule = building_rules + b->type;
    return b->tile + rule->height / 2 * m->width + rule->width / 2;
}

// Where home is, who is near, and the place between them.
static void look_around(Computer *c, Match *m) {
    int best = 0, first = NOWHERE;
    bool yard = false;
    for (int i = 0; i < m->building_count; i++) {
        const Building *b = m->buildings + i;
        if (!b->id || b->player != c->player)
            continue;
        first = first == NOWHERE ? middle_tile(m, b) : first;
        if (b->type == BUILDING_CONSTRUCTION_YARD && !yard)
            c->home = middle_tile(m, b), yard = true;
    }
    if (!yard && first != NOWHERE)
        c->home = first;
    c->enemy = NOWHERE;
    for (int i = 0; i < m->building_count; i++) {
        const Building *b = m->buildings + i;
        if (!knows(c, m, b))
            continue;
        const int way = unit_goal_distance(m, c->home, b->tile);
        if (c->enemy == NOWHERE || way < best)
            c->enemy = b->tile, best = way;
    }
    const int x = c->home % m->width, y = c->home / m->width;
    const int to_x = c->enemy == NOWHERE ? m->width / 2 : c->enemy % m->width;
    const int to_y = c->enemy == NOWHERE ? m->height / 2 : c->enemy / m->width;
    const int dx = to_x - x, dy = to_y - y, far = abs(dx) > abs(dy) ? abs(dx) : abs(dy);
    c->rally = far > FRONT ? (y + dy * FRONT / far) * m->width + x + dx * FRONT / far : c->home;
}

// ---- The base ----

static bool open_way(const Match *m, int x, int y) {
    return x >= 0 && y >= 0 && x < m->width && y < m->height && can_enter(m, UNIT_TANK, y * m->width + x);
}

// The tiles around a building, clockwise from its upper left corner.
static void around(int x, int y, int width, int height, int at, int *to_x, int *to_y) {
    const int wide = width + 1, high = height + 1;
    *to_x = at < wide ? x - 1 + at : at < wide + high ? x + width : at < 2 * wide + high ? x + width - (at - wide - high) : x - 1;
    *to_y = at < wide ? y - 1 : at < wide + high ? y - 1 + at - wide : at < 2 * wide + high ? y + height
                                                                                          : y + height - (at - 2 * wide - high);
}

// How many tiles around a building are closed or lead into a narrow lane, or -1 when it would cut a way in
// two or leave a building beside it without a way out.
static int closed_around(const Match *m, int x, int y, const BuildingRule *rule) {
    enum { WAY_OUT = 4 };
    const int all = 2 * (rule->width + rule->height) + 4;
    int closed = 0, walls = 0, parts = 0;
    for (int at = 0; at < all; at++) {
        int tx, ty, px, py;
        around(x, y, rule->width, rule->height, at, &tx, &ty);
        around(x, y, rule->width, rule->height, (at + all - 1) % all, &px, &py);
        const bool open = open_way(m, tx, ty);
        closed += !open;
        walls += !open;
        // Something two tiles away leaves a lane for one unit between them.
        const int far_x = tx + (tx < x ? -1 : tx >= x + rule->width), far_y = ty + (ty < y ? -1 : ty >= y + rule->height);
        closed += open && !open_way(m, far_x, far_y);
        parts += open && !open_way(m, px, py);
        const int slot = tx < 0 || ty < 0 || tx >= m->width || ty >= m->height ? NOWHERE : m->tiles[ty * m->width + tx].building;
        if (slot == NOWHERE)
            continue;
        const Building *b = m->buildings + slot;
        const BuildingRule *other = building_rules + b->type;
        int left = 0;
        for (int k = 0; k < 2 * (other->width + other->height) + 4; k++) {
            around(b->tile % m->width, b->tile / m->width, other->width, other->height, k, &tx, &ty);
            left += open_way(m, tx, ty) && !(tx >= x && ty >= y && tx < x + rule->width && ty < y + rule->height);
        }
        if (left < WAY_OUT)
            return -1;
    }
    return parts > 1 || all - walls < WAY_OUT ? -1 : closed;
}

// bare_cost: how much worse a place is for each of its tiles without concrete, in half tiles.
static int find_site(const Computer *c, const Match *m, BuildingType type, int bare_cost) {
    enum { CLOSED = 2 }; // so much worse for each closed tile around it
    const BuildingRule *rule = building_rules + type;
    const int x = c->home % m->width, y = c->home / m->width;
    const int near = rule->weapon.shot ? c->rally : c->home; // turrets stand in front
    int best = NOWHERE, least = 0;
    for (int j = y - BASE; j <= y + BASE; j++)
        for (int i = x - BASE; i <= x + BASE; i++) {
            if (i < 0 || j < 0 || i >= m->width || j >= m->height)
                continue;
            const int bare = building_site(m, type, c->player, i, j);
            if (bare == NO_SITE)
                continue;
            const int middle = (j + rule->height / 2) * m->width + i + rule->width / 2;
            const int way = 2 * unit_goal_distance(m, near, middle) + bare_cost * bare;
            if (best != NOWHERE && way >= least)
                continue;
            const int closed = closed_around(m, i, j, rule);
            if (closed >= 0 && (best == NOWHERE || way + CLOSED * closed < least))
                best = j * m->width + i, least = way + CLOSED * closed;
        }
    return best;
}

// The next building, or NOWHERE. Whatever is lost comes back by itself, because
// it is wanted again.
static int next_building(const Computer *c, const Match *m, const Building *yard, const Counts *n) {
    const Player *p = m->players + c->player;
    const int *have = n->buildings, minutes = (int)(m->tick / MINUTE);
    const bool rich = p->credits > 2000, full = !p->start_credits && p->credits + 300 > p->storage;
    const struct {
        BuildingType type;
        bool wanted;
    } plan[] = {
        {BUILDING_WINDTRAP, !have[BUILDING_WINDTRAP]},
        {BUILDING_REFINERY, !have[BUILDING_REFINERY]},
        {BUILDING_LIGHT_FACTORY, !have[BUILDING_LIGHT_FACTORY]},
        {BUILDING_OUTPOST, !have[BUILDING_OUTPOST]},
        {BUILDING_HEAVY_FACTORY, !have[BUILDING_HEAVY_FACTORY]},
        {BUILDING_REFINERY, have[BUILDING_REFINERY] < 2},
        {BUILDING_TURRET, have[BUILDING_TURRET] < 2},
        {BUILDING_SILO, full && have[BUILDING_SILO] < 4},
        {BUILDING_BARRACKS, !have[BUILDING_BARRACKS]},
        // Two of them make more soldiers than are good for its tanks (Ordos can have both).
        {BUILDING_WOR, !have[BUILDING_WOR] && (!have[BUILDING_BARRACKS] || rich || minutes >= 20)},
        {BUILDING_ROCKET_TURRET, have[BUILDING_ROCKET_TURRET] < 1 + minutes / 10 && have[BUILDING_ROCKET_TURRET] < 3},
        {BUILDING_TURRET, have[BUILDING_TURRET] < 2 + minutes / 10 && have[BUILDING_TURRET] < 4},
        {BUILDING_REFINERY, have[BUILDING_REFINERY] < style(c)->refineries && minutes >= 10},
        {BUILDING_REPAIR, !have[BUILDING_REPAIR] && minutes >= 8},
        {BUILDING_HI_TECH, !have[BUILDING_HI_TECH] && have[BUILDING_REFINERY] > 1 && (rich || minutes >= 14)},
        {BUILDING_STARPORT, !have[BUILDING_STARPORT] && (rich || minutes >= 18)},
        {BUILDING_PALACE, !have[BUILDING_PALACE] && (rich || minutes >= 22)},
        {BUILDING_IX, !have[BUILDING_IX] && (rich || minutes >= 30)},
        {BUILDING_HEAVY_FACTORY, rich && have[BUILDING_HEAVY_FACTORY] < 2 && minutes >= 12}};
    const int left = p->power_made - p->power_used;
    for (size_t i = 0; i < sizeof plan / sizeof *plan; i++) {
        BuildingType type = plan[i].type;
        if (!plan[i].wanted || !building_offers(m, yard, type) || m->tick < c->blocked[type])
            continue;
        if (building_rules[type].power > left && building_offers(m, yard, BUILDING_WINDTRAP) &&
            m->tick >= c->blocked[BUILDING_WINDTRAP])
            type = BUILDING_WINDTRAP;
        return type;
    }
    return left < 0 && m->tick >= c->blocked[BUILDING_WINDTRAP] ? BUILDING_WINDTRAP : NOWHERE;
}

// Repairs or upgrades it when that is worth it; true while it is busy with that.
static bool upkeep(const Computer *c, Match *m, const Building *b, bool upgrade) {
    const int full = building_rules[b->type].hitpoints, credits = credits_of(c, m);
    if (b->upgrading || b->repairing)
        return true;
    // A house without a refinery needs its credits for that.
    const int least = m->players[c->player].built >> BUILDING_REFINERY & 1 ? 50 : 600;
    upgrade = upgrade && b->level < building_levels(b->type, (House)b->maker) &&
              credits > RESERVE + building_rules[b->type].cost / 2;
    const bool worn = 4 * b->hitpoints < 3 * full || (b->type == BUILDING_WINDTRAP && 10 * b->hitpoints < 9 * full);
    if (credits > least && b->hitpoints < full && (worn || upgrade)) {
        order_at(c, m, ORDER_REPAIR, b, 0, NOWHERE);
        return true;
    }
    if (upgrade && building_can_upgrade(m, b)) {
        order_at(c, m, ORDER_UPGRADE, b, 0, NOWHERE);
        return true;
    }
    return false;
}

// Concrete for a building that is to stand there: the piece that covers the most
// of what is bare, and where it goes. NOWHERE when all of it is covered.
static int32_t next_slab(const Computer *c, const Match *m, const Building *yard, BuildingType type, int site, BuildingType *slab) {
    const BuildingRule *rule = building_rules + type;
    int32_t place = NOWHERE;
    int most = 0;
    for (int large = building_offers(m, yard, BUILDING_SLAB4); large >= 0; large--)
        for (int j = 0; j + large < rule->height; j++)
            for (int i = 0; i + large < rule->width; i++) {
                const BuildingType piece = large ? BUILDING_SLAB4 : BUILDING_SLAB;
                const int x = site % m->width + i, y = site / m->width + j;
                if (building_site(m, piece, c->player, x, y) == NO_SITE)
                    continue;
                int covers = 0;
                for (int k = 0; k < (large ? 4 : 1); k++)
                    covers += building_tile_open(m, piece, x + k % 2, y + k / 2);
                if (covers > most)
                    most = covers, place = y * m->width + x, *slab = piece;
            }
    // A large one for a single tile would cost four times as much.
    if (most == 1 && *slab == BUILDING_SLAB4)
        for (int k = 0; k < 4; k++)
            if (building_site(m, BUILDING_SLAB, c->player, place % m->width + k % 2, place / m->width + k / 2) != NO_SITE) {
                *slab = BUILDING_SLAB;
                return place + k / 2 * m->width + k % 2;
            }
    return place;
}

static void run_yard(Computer *c, Match *m, const Building *b, const Counts *n) {
    const BuildingId id = b->id;
    if (b->ready && (b->queue[0] == BUILDING_SLAB || b->queue[0] == BUILDING_SLAB4)) {
        const BuildingType slab = b->queue[0];
        const int type = next_building(c, m, b, n), site = type == NOWHERE ? NOWHERE : find_site(c, m, type, 1);
        BuildingType piece = slab;
        const int32_t place = site == NOWHERE ? NOWHERE : next_slab(c, m, b, type, site, &piece);
        if (place != NOWHERE && piece == slab)
            order_at(c, m, ORDER_PLACE, b, slab, place);
        else // what comes next has changed since: it gets the credits back
            order_at(c, m, ORDER_UNQUEUE, b, slab, NOWHERE);
    } else if (b->ready) {
        enum { COVERED = 20, WAITS = 20 * SECOND, SOON = 5 * SECOND };
        const int type = b->queue[0], site = find_site(c, m, type, COVERED);
        // Somebody stands on the concrete that was meant for it: it waits a while.
        if (site != NOWHERE && building_site(m, type, c->player, site % m->width, site / m->width) > 0) {
            if (m->tick >= c->blocked[type] + SOON)
                c->blocked[type] = m->tick + WAITS;
            if (m->tick < c->blocked[type])
                return;
        }
        if (site != NOWHERE) {
            order_at(c, m, ORDER_PLACE, b, type, site);
            return; // b may have moved
        }
        c->blocked[type] = m->tick + MINUTE;
        order_at(c, m, ORDER_UNQUEUE, b, type, NOWHERE);
    }
    b = match_building(m, id);
    // The first upgrade at once: large slabs save it a lot of time.
    if (b->queue_count || upkeep(c, m, b, !b->level || (n->buildings[BUILDING_HEAVY_FACTORY] && n->buildings[BUILDING_REFINERY] > 1)))
        return;
    const int type = next_building(c, m, b, n), site = type == NOWHERE ? NOWHERE : find_site(c, m, type, 1);
    if (type == NOWHERE)
        return;
    if (site == NOWHERE) {
        c->blocked[type] = m->tick + MINUTE;
        return;
    }
    // First the concrete below it.
    BuildingType slab = BUILDING_SLAB;
    const int32_t place = next_slab(c, m, b, type, site, &slab);
    order_at(c, m, ORDER_QUEUE, b, place == NOWHERE ? type : (int)slab, NOWHERE);
}

// There is some, or there may be.
static bool spice_left(const Computer *c, const Match *m) {
    for (int i = 0; i < m->width * m->height; i++)
        if (has_spice(m, i) || !tile_seen(m, c->player, i))
            return true;
    return false;
}

static void run_factory(Computer *c, Match *m, const Building *b, const Counts *n) {
    // How often each of them is chosen, among those that the factory has.
    static const uint8_t liked[UNIT_TYPES] = {
        [UNIT_INFANTRY] = 2, [UNIT_TROOPERS] = 4, [UNIT_LAUNCHER] = 4,   [UNIT_DEVIATOR] = 2,
        [UNIT_TANK] = 4,     [UNIT_SIEGE_TANK] = 7, [UNIT_DEVASTATOR] = 7, [UNIT_SONIC_TANK] = 6,
        [UNIT_TRIKE] = 1,    [UNIT_RAIDER_TRIKE] = 1, [UNIT_QUAD] = 3,   [UNIT_SOLDIER] = 1, [UNIT_TROOPER] = 1};
    const int *have = n->buildings;
    const bool heavy = b->type == BUILDING_HEAVY_FACTORY;
    if (b->type == BUILDING_BARRACKS && have[BUILDING_WOR])
        return;
    // Without a yard at once: only a better factory makes the MCV for a new one.
    if (b->queue_count || upkeep(c, m, b, have[BUILDING_REFINERY] > 1 || (heavy && !have[BUILDING_CONSTRUCTION_YARD])))
        return;
    const int credits = credits_of(c, m);
    if (building_offers(m, b, UNIT_MCV) && !have[BUILDING_CONSTRUCTION_YARD] && !n->units[UNIT_MCV]) {
        order_at(c, m, ORDER_QUEUE, b, UNIT_MCV, NOWHERE);
        return;
    }
    const int harvesters = style(c)->harvesters * have[BUILDING_REFINERY];
    if (building_offers(m, b, UNIT_HARVESTER) && n->units[UNIT_HARVESTER] < harvesters && spice_left(c, m)) {
        order_at(c, m, ORDER_QUEUE, b, UNIT_HARVESTER, NOWHERE);
        return;
    }
    // First what makes money, then tanks, and light units from what is left.
    const bool ready = have[BUILDING_HEAVY_FACTORY] && have[BUILDING_REFINERY] > 1;
    int least = heavy ? 300 : RESERVE;
    least += ready ? 0 : RESERVE;
    // A few light units to begin with.
    if (!heavy && n->army < 6 && have[BUILDING_REFINERY])
        least = RESERVE;
    if (credits < least || n->army >= style(c)->army)
        return;
    int all = 0;
    for (const int *made = building_rules[b->type].products; *made != NO_PRODUCT; made++)
        all += building_offers(m, b, *made) ? liked[*made] : 0;
    if (!all)
        return;
    int left = (int)draw(c, all);
    for (const int *made = building_rules[b->type].products; *made != NO_PRODUCT; made++) {
        left -= building_offers(m, b, *made) ? liked[*made] : 0;
        if (left < 0) {
            order_at(c, m, ORDER_QUEUE, b, *made, NOWHERE);
            return;
        }
    }
}

static bool wants_carryall(const Computer *c, const Counts *n) {
    const int refineries = n->buildings[BUILDING_REFINERY], most = style(c)->carryalls;
    return n->units[UNIT_CARRYALL] < (refineries < most ? refineries : most) && n->units[UNIT_HARVESTER];
}

// Aircraft: the army comes first.
static void run_hi_tech(Computer *c, Match *m, const Building *b, const Counts *n) {
    enum { SPARE = 2 * RESERVE };
    if (b->queue_count || upkeep(c, m, b, n->buildings[BUILDING_IX]))
        return;
    const int credits = credits_of(c, m);
    if (wants_carryall(c, n) && building_offers(m, b, UNIT_CARRYALL) && credits > RESERVE)
        order_at(c, m, ORDER_QUEUE, b, UNIT_CARRYALL, NOWHERE);
    else if (n->units[UNIT_THOPTER] < style(c)->thopters && building_offers(m, b, UNIT_THOPTER) && credits > SPARE)
        order_at(c, m, ORDER_QUEUE, b, UNIT_THOPTER, NOWHERE);
}

// Buys what it lacks, and otherwise tanks when they are cheap.
static void run_port(Computer *c, Match *m, const Building *b, const Counts *n) {
    enum { CHEAP = 8, AT_ONCE = 4 }; // tenths of the usual price; so many with one ship
    if (upkeep(c, m, b, false) || b->queue_count >= AT_ONCE)
        return;
    const int *have = n->buildings, credits = credits_of(c, m);
    const int harvesters = style(c)->harvesters * have[BUILDING_REFINERY];
    int wanted = NO_PRODUCT;
    if (!have[BUILDING_CONSTRUCTION_YARD] && !n->units[UNIT_MCV])
        wanted = UNIT_MCV;
    else if (n->units[UNIT_HARVESTER] < harvesters && spice_left(c, m) &&
             (!have[BUILDING_HEAVY_FACTORY] || building_price(m, b, UNIT_HARVESTER) <= unit_rules[UNIT_HARVESTER].cost))
        wanted = UNIT_HARVESTER;
    else if (wants_carryall(c, n) && credits > RESERVE + unit_rules[UNIT_CARRYALL].cost && building_offers(m, b, UNIT_CARRYALL) &&
             building_price(m, b, UNIT_CARRYALL) <= unit_rules[UNIT_CARRYALL].cost)
        wanted = UNIT_CARRYALL;
    else if (n->army < style(c)->army) {
        static const UnitType liked[] = {UNIT_SIEGE_TANK, UNIT_LAUNCHER, UNIT_TANK};
        for (size_t i = 0; i < sizeof liked / sizeof *liked && wanted == NO_PRODUCT; i++)
            if (building_offers(m, b, liked[i]) && 10 * building_price(m, b, liked[i]) <= CHEAP * unit_rules[liked[i]].cost)
                wanted = liked[i];
        if (credits < RESERVE + 300)
            return;
    }
    if (wanted != NO_PRODUCT && building_offers(m, b, wanted))
        order_at(c, m, ORDER_QUEUE, b, wanted, NOWHERE);
}

// The building of the nearest enemy that has cost the most, or NOWHERE.
static int32_t best_target(const Computer *c, const Match *m) {
    if (c->enemy == NOWHERE)
        return NOWHERE;
    const int player = m->buildings[m->tiles[c->enemy].building].player;
    int32_t best = c->enemy;
    int most = 0;
    for (int i = 0; i < m->building_count; i++) {
        const Building *b = m->buildings + i;
        const int cost = b->type == BUILDING_CONSTRUCTION_YARD ? 1000 : building_rules[b->type].cost;
        if (knows(c, m, b) && b->player == player && cost > most)
            best = middle_tile(m, b), most = cost;
    }
    return best;
}

static void run_palace(Computer *c, Match *m, const Building *b) {
    if (upkeep(c, m, b, false) || b->due || m->tick < m->peace)
        return;
    const int32_t target = best_target(c, m);
    if (target != NOWHERE)
        order_at(c, m, ORDER_PALACE, b, 0, target);
}

static void run_base(Computer *c, Match *m) {
    for (int i = 0; i < m->building_count; i++) {
        const Building *b = m->buildings + i;
        if (!b->id || b->player != c->player)
            continue;
        const Counts n = count_all(c, m);
        if (b->type == BUILDING_CONSTRUCTION_YARD)
            run_yard(c, m, b, &n);
        else if (b->type == BUILDING_STARPORT)
            run_port(c, m, b, &n);
        else if (b->type == BUILDING_PALACE)
            run_palace(c, m, b);
        else if (b->type == BUILDING_HI_TECH)
            run_hi_tech(c, m, b, &n);
        else if (building_rules[b->type].products[0] != NO_PRODUCT)
            run_factory(c, m, b, &n);
        else
            upkeep(c, m, b, false);
    }
}

// ---- Units without a weapon ----

// Somewhere it has not been yet and a unit can get to, or NOWHERE. The nearest of a
// few by chance, so that nobody walks along the edge of what is known. again: it has
// been everywhere, and now where nobody of it is.
static int32_t place_unknown(Computer *c, Match *m, const Unit *u, bool again) {
    bool (*const known)(const Match *, int, int) = again ? tile_watched : tile_seen;
    enum { FEW = 6, TRIES = 200 };
    const int all = m->width * m->height, region = search_region(m, u->type, u->tile);
    int32_t best = NOWHERE;
    int least = 0;
    for (int i = 0, found = 0; i < TRIES && found < FEW; i++) {
        const int32_t tile = (int32_t)draw(c, all);
        if (known(m, c->player, tile) || search_region(m, u->type, tile) != region)
            continue;
        const int way = unit_goal_distance(m, u->tile, tile);
        found++;
        if (best == NOWHERE || way < least)
            best = tile, least = way;
    }
    for (int tile = 0; tile < all && best == NOWHERE; tile++) // there is hardly any left
        if (!known(m, c->player, tile) && search_region(m, u->type, tile) == region)
            best = tile;
    return best;
}

static int32_t unknown_place(Computer *c, Match *m, const Unit *u) {
    const int32_t place = place_unknown(c, m, u, false);
    return place == NOWHERE && m->fades ? place_unknown(c, m, u, true) : place;
}

static void run_workers(Computer *c, Match *m) {
    const bool yard = m->players[c->player].built >> BUILDING_CONSTRUCTION_YARD & 1;
    for (int i = 0; i < m->unit_count; i++) {
        const Unit *u = m->units + i;
        if (!u->id || u->player != c->player || unit_inside(u) || u->goal != NOWHERE || u->next != NOWHERE || u->work)
            continue;
        int best = NOWHERE, least = 0;
        const int region = search_region(m, u->type, u->tile);
        if (u->type == UNIT_HARVESTER) {
            for (int at = 0; at < m->width * m->height; at++) {
                const int way = unit_goal_distance(m, u->tile, at);
                if (has_spice(m, at) && tile_seen(m, c->player, at) && (best == NOWHERE || way < least) &&
                    search_region(m, u->type, at) == region)
                    best = at, least = way;
            }
            if (best == NOWHERE)
                best = unknown_place(c, m, u);
        } else if (u->type == UNIT_MCV && !yard) {
            const UnitId id = u->id;
            order_one(c, m, ORDER_DEPLOY, id, NOWHERE);
            u = match_unit(m, id);
            for (int at = 0; u && at < m->width * m->height; at++) {
                const int way = unit_goal_distance(m, u->tile, at);
                if (at != u->tile && (best == NOWHERE || way < least) &&
                    building_site(m, BUILDING_CONSTRUCTION_YARD, c->player, at % m->width, at / m->width) != NO_SITE &&
                    search_region(m, u->type, at) == region)
                    best = at, least = way;
            }
        }
        if (best != NOWHERE)
            order_one(c, m, ORDER_MOVE, u->id, best);
    }
}

// ---- The army ----

static bool strikes(const Computer *c, UnitId id) {
    for (int i = 0; i < c->strike_count; i++)
        if (c->strike[i] == id)
            return true;
    return false;
}

static bool fighter(const Computer *c, const Unit *u) {
    return u->id && u->player == c->player && unit_rules[u->type].weapon.shot && !unit_inside(u) && !u->wild &&
           !unit_flies(u->type);
}

static bool rests(const Unit *u) {
    return u->mission == MISSION_NONE && !u->target.kind && u->goal == NOWHERE && u->next == NOWHERE && !u->work;
}

// Damaged vehicles that have nothing to do, and harvesters, into a repair
// facility; saboteurs to a building.
static void run_others(const Computer *c, Match *m) {
    const Building *repair = NULL;
    for (int i = 0; i < m->building_count && !repair; i++)
        if (m->buildings[i].id && m->buildings[i].player == c->player && m->buildings[i].type == BUILDING_REPAIR)
            repair = m->buildings + i;
    for (int i = 0; i < m->unit_count; i++) {
        const Unit *u = m->units + i;
        if (!u->id || u->player != c->player || unit_inside(u) || u->wild)
            continue;
        const int full = unit_rules[u->type].hitpoints;
        if (u->type == UNIT_SABOTEUR && !u->target.kind) {
            const int32_t at = best_target(c, m);
            if (at != NOWHERE)
                match_order(m, &(Order){.kind = ORDER_ATTACK, .player = c->player, .units = &u->id, .count = 1,
                                        .target = match_target(m, c->player, at)});
        } else if (repair && can_mend(m, u, repair) && !strikes(c, u->id) && credits_of(c, m) > RESERVE &&
                   (u->type == UNIT_HARVESTER ? u->work == WORK_HARVEST && 2 * u->hitpoints < full
                                              : rests(u) && 10 * u->hitpoints < 7 * full) &&
                   search_region(m, u->type, u->tile) == search_region(m, u->type, building_exit(m, repair, u->type, u->tile, NULL)))
            order_one(c, m, ORDER_MOVE, u->id, repair->tile);
    }
}

static bool scouts(const Computer *c, UnitId id) {
    for (int i = 0; i < SCOUTS_MOST; i++)
        if (c->scouts[i] == id)
            return true;
    return false;
}

// As long as it knows of no enemy its fastest units look for one.
static void run_scouts(Computer *c, Match *m) {
    const int wanted = c->enemy == NOWHERE ? style(c)->scouts + (int)(m->tick / TOO_LONG) : 0;
    for (int i = 0; i < SCOUTS_MOST; i++) {
        const Unit *u = match_unit(m, c->scouts[i]);
        if (i >= wanted || !u || !fighter(c, u) || u->work) {
            c->scouts[i] = 0;
            u = NULL;
        }
        for (int k = 0; k < m->unit_count && i < wanted && !c->scouts[i]; k++) {
            const Unit *other = m->units + k;
            if (fighter(c, other) && rests(other) && !strikes(c, other->id) && !scouts(c, other->id) &&
                (!u || unit_rules[other->type].speed > unit_rules[u->type].speed))
                u = other;
        }
        if (!u)
            continue;
        c->scouts[i] = u->id;
        // On to the next place as soon as it has seen this one.
        if (u->mission == MISSION_CAPTURE || (!rests(u) && (u->goal == NOWHERE || !tile_watched(m, c->player, u->goal))))
            continue;
        const int32_t place = unknown_place(c, m, u);
        if (place != NOWHERE)
            order_one(c, m, ORDER_MOVE, u->id, place);
        else
            c->scouts[i] = 0;
    }
}

static void advance(const Computer *c, Match *m, const UnitId *ids, int count, int tile) {
    if (count)
        match_order(m, &(Order){.kind = ORDER_ADVANCE, .player = c->player, .tile = tile, .units = ids, .count = count});
}

// The enemy that is the nearest to one of its buildings, or NOWHERE. of_allies: to one of
// an ally that is near enough to come to its help.
static int32_t intruder(const Computer *c, const Match *m, bool of_allies) {
    enum { HELP = 48 };
    const uint16_t allies = m->players[c->player].allies & (uint16_t)~(1u << c->player);
    if (of_allies && !allies)
        return NOWHERE;
    int32_t found = NOWHERE;
    int least = ALARM + 1;
    for (int i = 0; i < m->unit_count; i++) {
        const Unit *u = m->units + i;
        if (!sees(c, m, u) || unit_flies(u->type) || !match_enemies(m, c->player, u->player) ||
            (of_allies && unit_goal_distance(m, c->home, u->tile) > HELP))
            continue;
        for (int k = 0; k < m->building_count; k++) {
            const Building *b = m->buildings + k;
            const int way = b->id && (of_allies ? allies >> b->player & 1 : b->player == c->player) ? unit_goal_distance(m, middle_tile(m, b), u->tile) : least;
            if (way < least)
                found = u->tile, least = way;
        }
    }
    return found;
}

// What the units and turrets that it has seen of the player whose base is next have cost.
static int strength_of_enemy(const Computer *c, const Match *m) {
    const int player = m->buildings[m->tiles[c->enemy].building].player;
    int worth = 0;
    for (int i = 0; i < m->unit_count; i++)
        if (sees(c, m, m->units + i) && m->units[i].player == player && unit_rules[m->units[i].type].weapon.shot &&
            !unit_flies(m->units[i].type))
            worth += unit_rules[m->units[i].type].cost;
    for (int i = 0; i < m->building_count; i++)
        if (knows(c, m, m->buildings + i) && m->buildings[i].player == player && building_rules[m->buildings[i].type].weapon.shot)
            worth += 2 * building_rules[m->buildings[i].type].cost;
    return worth;
}

// A turret that reaches them is the target of all who do not fight units; false
// when there is none.
static bool storm(const Computer *c, Match *m, int32_t from, UnitId *ids) {
    int best = NOWHERE, least = 0, count = 0;
    // But first whoever shoots and can move.
    for (int i = 0; i < m->unit_count; i++) {
        const Unit *u = m->units + i;
        const int way = unit_goal_distance(m, from, u->tile);
        if (sees(c, m, u) && unit_rules[u->type].weapon.shot && !unit_flies(u->type) &&
            match_enemies(m, c->player, u->player) && way <= DEFENDERS && (best == NOWHERE || way < least))
            best = u->tile, least = way;
    }
    if (best != NOWHERE) {
        for (int i = 0; i < c->strike_count; i++) {
            const Unit *u = match_unit(m, c->strike[i]);
            if (rests(u) || (u->mission == MISSION_ATTACK && u->target.kind == TARGET_BUILDING))
                ids[count++] = u->id;
        }
        advance(c, m, ids, count, best);
        return true;
    }
    for (int i = 0; i < m->building_count; i++) {
        const Building *b = m->buildings + i;
        const int way = unit_goal_distance(m, from, b->tile), range = building_rules[b->type].weapon.range;
        if (knows(c, m, b) && range && way <= range + 3 && (best == NOWHERE || way < least))
            best = i, least = way;
    }
    if (best == NOWHERE)
        return false;
    const Target turret = {TARGET_BUILDING, best, m->buildings[best].id};
    for (int i = 0; i < c->strike_count; i++) {
        const Unit *u = match_unit(m, c->strike[i]);
        if (u->target.kind != TARGET_UNIT && u->target.id != turret.id && u->type != UNIT_DEVIATOR && u->mission != MISSION_CAPTURE)
            ids[count++] = u->id;
    }
    if (count)
        match_order(m, &(Order){.kind = ORDER_ATTACK, .player = c->player, .units = ids, .count = count, .target = turret});
    return true;
}

static void run_strike(Computer *c, Match *m, UnitId *ids) {
    int left = 0, count = 0, here = 0;
    const Unit *first = NULL;
    for (int i = 0; i < c->strike_count; i++) {
        const Unit *u = match_unit(m, c->strike[i]);
        if (!u || !fighter(c, u))
            continue;
        c->strike[left++] = u->id;
        // The one farthest in front.
        if (!first || (c->enemy != NOWHERE &&
                       unit_goal_distance(m, u->tile, c->enemy) < unit_goal_distance(m, first->tile, c->enemy)))
            first = u;
        here += c->stage != NOWHERE && unit_goal_distance(m, u->tile, c->stage) <= TOGETHER;
        if (rests(u))
            ids[count++] = u->id;
    }
    c->strike_count = left;
    if (left)
        c->rested = m->tick;
    if (c->stage != NOWHERE) {
        if (left && 4 * here < 3 * left && m->tick - c->left < STAGE_TIME) {
            // Those who stopped on the way for a fight.
            int far = 0;
            for (int i = 0; i < count; i++)
                if (unit_goal_distance(m, match_unit(m, ids[i])->tile, c->stage) > TOGETHER)
                    ids[far++] = ids[i];
            advance(c, m, ids, far, c->stage);
            return;
        }
        c->stage = NOWHERE;
    }
    if (first && storm(c, m, first->tile, ids))
        return;
    if (!count)
        return;
    int32_t best = NOWHERE;
    int least = 0;
    for (int i = 0; i < m->building_count; i++) {
        const Building *b = m->buildings + i;
        const int way = unit_goal_distance(m, first->tile, b->tile);
        if (knows(c, m, b) && (best == NOWHERE || way < least))
            best = middle_tile(m, b), least = way;
    }
    if (best == NOWHERE) // that base is gone: they look for the next one
        best = unknown_place(c, m, first);
    if (best != NOWHERE)
        advance(c, m, ids, count, best);
}

// It stands beside a factory with somebody in it who cannot get out.
static bool in_the_way(const Match *m, const Unit *u) {
    for (int d = 0; d < 8; d++) {
        const int beside = tile_beside(m, u->tile, d), slot = beside == NOWHERE ? NOWHERE : m->tiles[beside].building;
        const Building *b = slot == NOWHERE ? NULL : m->buildings + slot;
        if (b && b->player == u->player && b->type != BUILDING_CONSTRUCTION_YARD && b->ready)
            return true;
    }
    return false;
}

static void run_army(Computer *c, Match *m) {
    UnitId *ids = match_room(NULL, m->unit_count, sizeof *ids);
    const int32_t danger = m->tick > m->peace ? intruder(c, m, false) : NOWHERE;
    const int32_t help = m->tick > m->peace && danger == NOWHERE ? intruder(c, m, true) : NOWHERE;
    int count = 0, worth = 0;
    for (int i = 0; i < m->unit_count; i++) {
        const Unit *u = m->units + i;
        if (!fighter(c, u) || strikes(c, u->id) || scouts(c, u->id) || u->work)
            continue;
        if (unit_goal_distance(m, u->tile, c->rally) <= 2 * GATHERED)
            worth += unit_rules[u->type].cost;
        if (rests(u) && (danger != NOWHERE || help != NOWHERE || unit_goal_distance(m, u->tile, c->rally) > GATHERED || in_the_way(m, u)))
            ids[count++] = u->id;
    }
    const uint32_t now = m->tick / SECOND;
    if (danger != NOWHERE)
        advance(c, m, ids, count, danger);
    else if (help != NOWHERE)
        advance(c, m, ids, count, help);
    else if (now % 10 == 0)
        advance(c, m, ids, count, c->rally);
    const Style *s = style(c);
    const uint32_t rested = m->tick - c->rested;
    int wanted = s->first_wave + NEXT_WAVE * c->waves;
    const int enemy = c->enemy == NOWHERE ? 0 : strength_of_enemy(c, m);
    wanted = wanted < enemy ? enemy : wanted;
    wanted = wanted > LAST_WAVE ? LAST_WAVE : wanted;
    if (rested > TOO_LONG)
        wanted = s->first_wave;
    const bool may = m->tick >= (uint32_t)s->peace * MINUTE && (!c->waves || rested >= (uint32_t)s->rest * MINUTE);
    if (may && danger == NOWHERE && m->tick > m->peace && worth >= wanted && c->enemy != NOWHERE && !c->strike_count) {
        c->waves++;
        c->left = m->tick;
        const int x = c->enemy % m->width, y = c->enemy / m->width;
        const int dx = c->home % m->width - x, dy = c->home / m->width - y, far = abs(dx) > abs(dy) ? abs(dx) : abs(dy);
        c->stage = far > STAGE + FRONT ? (y + dy * STAGE / far) * m->width + x + dx * STAGE / far : NOWHERE;
        for (int i = 0; i < m->unit_count; i++) {
            const Unit *u = m->units + i;
            if (!fighter(c, u) || u->work || scouts(c, u->id) || unit_goal_distance(m, u->tile, c->rally) > 2 * GATHERED)
                continue;
            if (c->strike_count == c->strike_room) {
                c->strike_room = c->strike_room ? 2 * c->strike_room : 32;
                c->strike = match_room(c->strike, c->strike_room, sizeof *c->strike);
            }
            c->strike[c->strike_count++] = u->id;
        }
    }
    if (now % 3 == 0)
        run_strike(c, m, ids);
    free(ids);
}

// ---- The ornithopters ----

// Together, all to the same target.
static void run_thopters(const Computer *c, Match *m) {
    const Style *s = style(c);
    UnitId ids[16];
    int count = 0, there = 0;
    if (m->tick <= m->peace || m->tick < (uint32_t)s->peace * MINUTE)
        return;
    for (int i = 0; i < m->unit_count; i++) {
        const Unit *u = m->units + i;
        if (u->id && u->type == UNIT_THOPTER && u->player == c->player && !u->fuse) {
            there++;
            if (rests(u) && count < (int)(sizeof ids / sizeof *ids))
                ids[count++] = u->id;
        }
    }
    if (!count || (count < s->thopters && count < there)) // the others are still busy
        return;
    if (there < s->thopters / 2)
        return;
    const Target best = thopter_prey(m, c->player, c->home);
    if (best.kind)
        match_order(m, &(Order){.kind = ORDER_ATTACK, .player = c->player, .units = ids, .count = count, .target = best});
}

// The spice below a bloom on its side of the map, or below any when there is
// hardly any left, comes out when somebody shoots at it.
static void open_bloom(const Computer *c, Match *m) {
    const int32_t bloom = terrain_bloom(m, c->player, c->home);
    if (bloom == NOWHERE || m->tick < m->peace)
        return;
    if (c->enemy != NOWHERE && unit_goal_distance(m, bloom, c->enemy) < unit_goal_distance(m, bloom, c->home) &&
        terrain_spice(m) > m->spice / 2)
        return;
    const Unit *best = NULL;
    for (int i = 0; i < m->unit_count; i++) {
        const Unit *u = m->units + i;
        if (!fighter(c, u))
            continue;
        if (u->target.kind == TARGET_BLOOM)
            return; // somebody does it already
        // Rockets fly over what is close.
        if (u->type == UNIT_LAUNCHER || u->type == UNIT_DEVIATOR)
            continue;
        if (rests(u) && !strikes(c, u->id) && search_region(m, u->type, u->tile) == search_region(m, u->type, bloom) &&
            (!best || unit_goal_distance(m, u->tile, bloom) < unit_goal_distance(m, best->tile, bloom)))
            best = u;
    }
    if (best)
        match_order(m, &(Order){.kind = ORDER_ATTACK, .player = c->player, .units = &best->id, .count = 1,
                                .target = {TARGET_BLOOM, bloom, 0}});
}

// Whoever is on foot and near goes into an enemy building that can be captured now.
static void run_captures(const Computer *c, Match *m) {
    enum { WITHIN = 8 };
    for (int i = 0; i < m->building_count; i++) {
        const Building *b = m->buildings + i;
        const Target target = {TARGET_BUILDING, i, b->id};
        if (!knows(c, m, b) || !building_weak(b))
            continue;
        const Unit *best = NULL;
        int least = WITHIN + 1;
        bool done = false;
        for (int k = 0; k < m->unit_count && !done; k++) {
            const Unit *u = m->units + k;
            if (!fighter(c, u) || !unit_captures(m, u, target))
                continue;
            const int way = unit_goal_distance(m, u->tile, middle_tile(m, b));
            done = u->mission == MISSION_CAPTURE && u->target.id == b->id;
            if (way < least && u->mission != MISSION_CAPTURE)
                best = u, least = way;
        }
        if (best && !done)
            match_order(m, &(Order){.kind = ORDER_CAPTURE, .player = c->player, .units = &best->id, .count = 1, .target = target});
    }
}

// Away from the worms: over rock nothing happens to them, and they come back by themselves.
static void run_from_worms(const Computer *c, Match *m) {
    for (int i = 0; i < m->unit_count; i++) {
        const Unit *u = m->units + i;
        if (!u->id || u->type != UNIT_HARVESTER || u->player != c->player || u->work != WORK_HARVEST)
            continue;
        bool near = false;
        for (int k = 0; k < m->worm_count && !near; k++)
            near = m->worms[k].there && unit_goal_distance(m, m->worms[k].tile, u->tile) <= style(c)->flees;
        const Building *b = near ? refinery_for(m, u) : NULL;
        if (b)
            order_one(c, m, ORDER_MOVE, u->id, b->tile);
    }
}

void computer_tick(Computer *c, Match *m) {
    // Not all of them in the same tick.
    if (m->tick % SECOND != (uint32_t)(c->player * 7 + 3) % SECOND)
        return;
    look_around(c, m);
    run_base(c, m);
    if (m->tick / SECOND % 5 == 0) {
        run_workers(c, m);
        open_bloom(c, m);
        run_others(c, m);
        run_thopters(c, m);
    }
    if (style(c)->flees)
        run_from_worms(c, m);
    run_scouts(c, m);
    run_army(c, m);
    run_captures(c, m); // last, so that nobody is called back
}
