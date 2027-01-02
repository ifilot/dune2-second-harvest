// Aircraft: how they fly, the work of the carryalls and the attacks of the
// ornithopters. Speeds, turns and distances are those of Classic 1.0.7
// (vm_glide, vm_fire, vm_pickup and vm_unload in src/dune2-v107/game/unitscr.c,
// and the scripts of the two). There an ornithopter looks for enemies on the
// whole map by itself; here it takes orders like any other unit, and one of them is
// to do that (MISSION_HUNT).
#include "match.h"
#include <stdlib.h>

enum {
    GLIDE = 128,         // from here on it moves without turning
    GLIDE_STEP = 8,      // in a tick
    SLOWEST = 25,        // of 255
    CIRCLE_SPEED = 128,
    CIRCLE_TILES = 3,    // from its post
    THERE = 2,           // tiles from its goal: it begins to circle
    WAIT_FOR = 3,        // tiles: so near a carryall has to be that somebody waits for it
    WORTH_IT = 6,        // tiles that somebody has to go: less is quicker on the ground
    ATTACK_FROM = 6,     // tiles from its target an ornithopter fires
    ATTACK_AWAY = 7,     // and turns back to it
    AWAY_SPEED = 200,
    AIMED = 64,          // of 256
    SEES = 8,            // tiles in which one without an order finds a target
    LEASH = 14,          // tiles from its post that it follows it
};

enum { ANY_WAY = -1, SOUTH = 128 }; // how a carryall has to hang above a place

static int distance(int32_t dx, int32_t dy) {
    dx = abs(dx);
    dy = abs(dy);
    return dx > dy ? dx + dy / 2 : dy + dx / 2;
}

static int32_t middle_x(const Match *m, int tile) { return tile % m->width * TILE + TILE / 2; }
static int32_t middle_y(const Match *m, int tile) { return tile / m->width * TILE + TILE / 2; }

static int way_to(const Match *m, const Unit *u, int tile) {
    return distance(middle_x(m, tile) - u->x, middle_y(m, tile) - u->y);
}

static void building_middle(const Match *m, const Building *b, int32_t *x, int32_t *y) {
    *x = b->tile % m->width * TILE + building_rules[b->type].width * TILE / 2;
    *y = b->tile / m->width * TILE + building_rules[b->type].height * TILE / 2;
}

// ---- Flying ----

// speed: of 255. In Classic it goes 1/16 tile for each 16 of its speed, 20 times a second.
static void go_on(Match *m, Unit *u, int speed) {
    const int all = (unit_rules[u->type].speed * speed + 128) >> 8;
    go_along(u->facing, (all < 16 ? all : all / 16 * 16) / 3, &u->x, &u->y);
    // It stays above the map.
    const int32_t right = m->width * TILE - 1, bottom = m->height * TILE - 1;
    u->x = u->x < 0 ? 0 : u->x > right ? right : u->x;
    u->y = u->y < 0 ? 0 : u->y > bottom ? bottom : u->y;
}

static int turn(Unit *u, uint8_t to) { // gives what is left of it
    const int rate = unit_rules[u->type].turn_rate, way = (int8_t)(to - u->facing);
    u->facing = (uint8_t)(u->facing + (way > rate ? rate : way < -rate ? -rate : way));
    return abs((int8_t)(to - u->facing));
}

// To a place, and slower and slower until it is right above it. facing: how it has to hang
// there, or ANY_WAY.
static void glide(Match *m, Unit *u, int32_t x, int32_t y, int facing) {
    const int32_t dx = x - u->x, dy = y - u->y;
    const int way = distance(dx, dy);
    if (way < GLIDE) {
        u->x += dx > GLIDE_STEP ? GLIDE_STEP : dx < -GLIDE_STEP ? -GLIDE_STEP : dx;
        u->y += dy > GLIDE_STEP ? GLIDE_STEP : dy < -GLIDE_STEP ? -GLIDE_STEP : dy;
        if (facing != ANY_WAY)
            turn(u, (uint8_t)facing);
        return;
    }
    const int off = turn(u, heading_to(dx, dy)), speed = way / 8 > 255 ? 255 : way / 8 < SLOWEST ? SLOWEST : way / 8;
    go_on(m, u, speed * (255 - off) / 255);
}

static void circle(Match *m, Unit *u) {
    if (u->post == NOWHERE)
        u->post = u->tile;
    const int32_t dx = middle_x(m, u->post) - u->x, dy = middle_y(m, u->post) - u->y;
    const int off = distance(dx, dy) - CIRCLE_TILES * TILE; // more to the middle the farther it is
    const int inward = off > 2 * TILE ? 64 : off < -TILE ? -32 : off / 8;
    turn(u, (uint8_t)(heading_to(dx, dy) - 64 + inward));
    go_on(m, u, off > 4 * TILE ? 255 : CIRCLE_SPEED);
}

// ---- Carryalls ----

static Unit *partner_of(const Match *m, const Unit *u) {
    Unit *other = match_unit(m, u->partner);
    return other && other->partner == u->id ? other : NULL;
}

// Where it has to be for somebody. As in Classic it turns above them until it points the same
// way, and above a building to the south.
static int fetch_place(const Match *m, const Unit *other, int32_t *x, int32_t *y) {
    const Building *b = other->work == WORK_UNLOAD ? match_building(m, other->dock) : NULL;
    *x = other->x;
    *y = other->y;
    if (b)
        building_middle(m, b, x, y);
    return b ? SOUTH : other->facing;
}

static bool above(const Unit *u, int32_t x, int32_t y, int facing) {
    return u->x == x && u->y == y && (facing == ANY_WAY || u->facing == facing);
}

// The nearest tile at the edge of the map.
static int32_t edge_near(const Match *m, int tile) {
    const int x = tile % m->width, y = tile / m->width, right = m->width - 1 - x, bottom = m->height - 1 - y;
    const int aside = x < right ? x : right, along = y < bottom ? y : bottom;
    return aside < along ? y * m->width + (x < right ? 0 : m->width - 1) : (y < bottom ? 0 : m->height - 1) * m->width + x;
}

static void straight_to(Match *m, Unit *u, int32_t tile) {
    turn(u, heading_to(middle_x(m, tile) - u->x, middle_y(m, tile) - u->y));
    go_on(m, u, 255);
}

static void carry(Match *m, Unit *u) {
    const Unit *other = partner_of(m, u);
    if (!other && u->visits) {
        straight_to(m, u, edge_near(m, u->tile));
        return;
    }
    if (!other) {
        circle(m, u);
        return;
    }
    int32_t x, y;
    int facing = ANY_WAY;
    const Building *b = other->work == WORK_CARRIED ? match_building(m, other->dock) : NULL;
    if (other->work != WORK_CARRIED)
        facing = fetch_place(m, other, &x, &y);
    else if (b) {
        building_middle(m, b, &x, &y);
        facing = SOUTH;
    } else if (u->goal != NOWHERE)
        x = middle_x(m, u->goal), y = middle_y(m, u->goal);
    else {
        circle(m, u);
        return;
    }
    glide(m, u, x, y, facing);
}

static bool idle(const Unit *u) { return u->id && u->type == UNIT_CARRYALL && !u->partner && !u->fuse && !u->visits; }

static void part(Match *m, Unit *u) {
    Unit *other = partner_of(m, u);
    if (other)
        other->partner = 0;
    u->partner = 0;
    u->goal = NOWHERE;
}

bool carryall_near(const Match *m, const Unit *u) {
    const Unit *carryall = u->partner ? partner_of(m, u) : NULL;
    return carryall && distance(carryall->x - u->x, carryall->y - u->y) < WAIT_FOR * TILE;
}

static bool nearest_comes(Match *m, Unit *u) {
    Unit *best = NULL;
    int least = 0;
    for (int i = 0; i < m->unit_count; i++) {
        Unit *other = m->units + i;
        const int way = distance(other->x - u->x, other->y - u->y);
        if (idle(other) && other->player == u->player && (!best || way < least))
            best = other, least = way;
    }
    if (!best)
        return false;
    best->partner = u->id;
    u->partner = best->id;
    return true;
}

bool carryall_call(Match *m, Unit *u, int32_t to) {
    if (u->partner && partner_of(m, u))
        return true;
    u->partner = 0;
    return to != NOWHERE && unit_goal_distance(m, u->tile, to) >= WORTH_IT && nearest_comes(m, u);
}

// As in the original, where it comes from any edge: from the nearest one it seldom
// flies over an enemy.
static UnitId visitor(Match *m, int player, int to) {
    const int32_t from = edge_near(m, to);
    const uint8_t facing = heading_to(middle_x(m, to) - middle_x(m, from), middle_y(m, to) - middle_y(m, from));
    Unit *u = match_unit_new(m, UNIT_CARRYALL, player, from, facing);
    u->visits = true;
    return u->id;
}

// Also in the original one comes from outside when none is free.
void carryall_frees(Match *m, UnitId id) {
    Unit *other = match_unit(m, id);
    if (!other || (other->partner && partner_of(m, other)) || nearest_comes(m, other))
        return;
    const UnitId by = visitor(m, other->player, other->tile);
    other = match_unit(m, id); // there may be more room for units now
    other->partner = by;
    match_unit(m, by)->partner = id;
}

Unit *carryall_brings(Match *m, UnitType type, const Building *b) {
    const UnitId id = visitor(m, b->player, b->tile);
    Unit *u = match_unit(m, id);
    const int32_t from = u->tile;
    const uint8_t facing = u->facing;
    Unit *other = match_unit_new(m, type, b->player, from, facing);
    u = match_unit(m, id);
    u->partner = other->id;
    other->partner = id;
    other->work = WORK_CARRIED;
    other->dock = b->id;
    return other;
}

// Somebody comes to it by air already.
static bool expected(const Match *m, const Building *b) {
    for (int i = 0; i < m->unit_count; i++) {
        const Unit *u = m->units + i;
        if (u->id && u->dock == b->id && u->partner && partner_of(m, u))
            return true;
    }
    return false;
}

// Somebody on the way to a refinery or a repair facility that is free now: the
// one that has the farthest to go.
static void find_work(Match *m, Unit *u) {
    Unit *best = NULL;
    int most = WORTH_IT - 1;
    for (int i = 0; i < m->unit_count; i++) {
        Unit *other = m->units + i;
        if (!other->id || other->player != u->player || other->work != WORK_RETURN || (other->partner && partner_of(m, other)))
            continue;
        const Building *b = match_building(m, other->dock);
        const int way = b && !b->inside && !expected(m, b) ? unit_goal_distance(m, other->tile, b->tile) : 0;
        if (way > most)
            best = other, most = way;
    }
    if (best) {
        u->partner = best->id;
        best->partner = u->id;
    }
}

static void lift(Match *m, Unit *u, Unit *other) {
    const int slot = (int)(other - m->units);
    Building *b = other->work == WORK_UNLOAD ? match_building(m, other->dock) : NULL;
    if (b) {
        b->inside = 0;
        other->dock = 0; // that is done
    } else if (m->tiles[other->tile].unit == slot)
        m->tiles[other->tile].unit = NOWHERE;
    unit_peaceful(other);
    unit_go(m, other, b ? other->goal : NOWHERE); // where it wanted to go from there
    other->elapsed = other->duration;
    other->work = WORK_CARRIED;
    u->goal = NOWHERE;
    if (b)
        building_shows(m, b);
}

static bool may_land(Match *m, const Unit *other, int tile, int region) {
    return can_enter(m, other->type, tile) && m->tiles[tile].unit == NOWHERE && m->tiles[tile].ground != GROUND_BLOOM &&
           search_region(m, other->type, tile) == region;
}

// The nearest free tile, for a harvester one with spice if there is any.
static int32_t landing(Match *m, const Unit *other, int around) {
    enum { SPICE_WITHIN = 8, WITHIN = 24 };
    const int x = around % m->width, y = around / m->width;
    int region = search_region(m, other->type, around);
    region = region ? region : search_largest(m);
    for (int spice = other->type == UNIT_HARVESTER; spice >= 0; spice--)
        for (int r = 0; r <= (spice ? SPICE_WITHIN : WITHIN); r++)
            for (int j = y - r; j <= y + r; j++)
                for (int i = x - r; i <= x + r; i += j == y - r || j == y + r || !r ? 1 : 2 * r) {
                    const int tile = j * m->width + i;
                    if (i >= 0 && j >= 0 && i < m->width && j < m->height && may_land(m, other, tile, region) &&
                        (!spice || has_spice(m, tile)))
                        return tile;
                }
    return NOWHERE;
}

static void set_down(Match *m, Unit *u, Unit *other, Building *b) {
    if (b) {
        b->inside = other->id;
        other->work = WORK_UNLOAD;
        building_shows(m, b);
    } else {
        m->tiles[u->goal].unit = (int32_t)(other - m->units);
        other->tile = u->goal;
        unit_sees(m, other);
        other->x = middle_x(m, u->goal);
        other->y = middle_y(m, u->goal);
        other->work = other->type != UNIT_HARVESTER                                    ? WORK_NONE
                      : other->goal == NOWHERE || has_spice(m, other->goal) ? WORK_HARVEST
                                                                            : WORK_NONE;
        other->field = other->goal == NOWHERE ? u->goal : other->goal;
        other->facing = other->turn_from = other->turn_to = other->aim = other->aim_to = u->facing;
        if (other->goal == u->goal)
            unit_go(m, other, NOWHERE);
    }
    other->old_x = other->x;
    other->old_y = other->y;
    match_noise(m, (Noise){.kind = NOISE_SET_DOWN, .player = u->player, .type = other->type, .by = NOBODY, .x = u->x, .y = u->y});
    part(m, u);
}

static void decide_carryall(Match *m, Unit *u) {
    Unit *other = partner_of(m, u);
    if (!other) {
        u->partner = 0;
        u->goal = NOWHERE;
        if (u->visits) {
            if (edge_near(m, u->tile) == u->tile)
                match_remove(m, u->id);
            return;
        }
        if ((m->tick / 5 + (uint32_t)(u - m->units)) % (LOOK_TIME / 5) == 0)
            find_work(m, u);
        return;
    }
    int32_t x, y;
    if (other->work != WORK_CARRIED) {
        const Building *in = other->work == WORK_UNLOAD ? match_building(m, other->dock) : NULL;
        const bool waits = in && (other->goal == NOWHERE || building_exit(m, in, other->type, other->goal, NULL) == NOWHERE);
        if (other->player != u->player || (other->work != WORK_RETURN && !waits) || !match_building(m, other->dock)) {
            part(m, u); // it goes by itself, or somewhere else
            return;
        }
        const int facing = fetch_place(m, other, &x, &y);
        if (!waits && carryall_near(m, other) && other->goal != NOWHERE)
            unit_go(m, other, NOWHERE);
        if (other->next == NOWHERE && above(u, x, y, facing))
            lift(m, u, other);
        return;
    }
    Building *b = match_building(m, other->dock);
    if (!b || b->player != other->player) {
        b = NULL;
        // One with spice to another refinery; others are set down here.
        other->dock = 0;
        if (other->type == UNIT_HARVESTER && other->load >= FULL_LOAD && other->goal == NOWHERE && (b = refinery_for(m, other)))
            other->dock = b->id;
    }
    if (b) {
        building_middle(m, b, &x, &y);
        if (!b->inside && above(u, x, y, SOUTH))
            set_down(m, u, other, b);
        return;
    }
    // Where it stands now may be taken when it gets there.
    if (u->goal == NOWHERE || m->tiles[u->goal].unit != NOWHERE || !can_enter(m, other->type, u->goal))
        u->goal = landing(m, other, other->goal != NOWHERE ? other->goal : other->field != NOWHERE ? other->field : u->tile);
    if (u->goal != NOWHERE && above(u, middle_x(m, u->goal), middle_y(m, u->goal), ANY_WAY))
        set_down(m, u, other, NULL);
}

// ---- Ornithopters ----

// Away from its target, back to it, and away again after two rockets.
static void attack(Match *m, Unit *u) {
    int32_t x, y;
    target_place(m, u->target, &x, &y);
    const uint8_t heading = heading_to(x - u->x, y - u->y);
    turn(u, (uint8_t)(heading + (u->away ? 128 : 0)));
    go_on(m, u, u->away ? AWAY_SPEED : 255);
}

// How many turrets of an enemy shoot at an ornithopter there.
static int guns_at(const Match *m, int player, int32_t tile) {
    enum { AROUND = 6 }; // tiles that they fly around their target
    int count = 0;
    for (int i = 0; i < m->building_count; i++) {
        const Building *b = m->buildings + i;
        const int range = building_rules[b->type].weapon.range;
        count += b->id && range && match_enemies(m, player, b->player) && building_seen(m, player, b) &&
                 unit_goal_distance(m, b->tile, tile) < range + AROUND;
    }
    return count;
}

// A harvester, or a building when there is none; not where the turrets are when
// there is another one.
Target thopter_prey(const Match *m, int player, int from) {
    enum { GUN = 60 }; // tiles that they rather fly than meet a turret
    Target best = {0};
    int least = 0;
    for (int i = 0; i < m->unit_count; i++) {
        const Unit *u = m->units + i;
        const Target target = {TARGET_UNIT, i, u->id};
        if (!u->id || u->type != UNIT_HARVESTER || !target_known(m, player, target))
            continue;
        const int way = unit_goal_distance(m, from, u->tile) + GUN * guns_at(m, player, u->tile);
        if (!best.kind || way < least)
            best = target, least = way;
    }
    if (best.kind)
        return best;
    for (int i = 0; i < m->building_count; i++) {
        const Building *b = m->buildings + i;
        const Target target = {TARGET_BUILDING, i, b->id};
        if (!b->id || !target_known(m, player, target))
            continue;
        const int way = unit_goal_distance(m, from, b->tile) + GUN * guns_at(m, player, b->tile);
        if (!best.kind || way < least)
            best = target, least = way;
    }
    return best;
}

static void decide_thopter(Match *m, Unit *u) {
    if (u->target.kind && !target_open(m, u->player, u->target)) {
        u->target = (Target){0};
        if (u->mission != MISSION_ADVANCE && u->mission != MISSION_HUNT) {
            const int32_t post = u->post;
            unit_peaceful(u);
            u->post = post;
        }
    }
    if (u->goal != NOWHERE && way_to(m, u, u->goal) < THERE * TILE && !u->target.kind) {
        const int32_t there = u->goal;
        unit_peaceful(u);
        unit_go(m, u, NOWHERE);
        u->post = there;
    }
    const bool look = (m->tick / 5 + (uint32_t)(u - m->units)) % (LOOK_TIME / 5) == 0;
    const bool free = u->mission == MISSION_ADVANCE || (u->goal == NOWHERE && u->mission != MISSION_ATTACK && u->mission != MISSION_HUNT);
    if (!u->target.kind && free && look) {
        u->target = choose_target(m, u, SEES);
        u->away = false;
    }
    if (!u->target.kind && u->mission == MISSION_HUNT && look && m->tick >= m->peace) {
        u->target = thopter_prey(m, u->player, u->tile);
        u->away = false;
        if (u->target.kind)
            u->post = NOWHERE; // when nothing is left it stays where it is then
    }
    if (!u->target.kind)
        return;
    int32_t x, y;
    target_place(m, u->target, &x, &y);
    if (free && u->mission != MISSION_ADVANCE && u->post != NOWHERE &&
        distance(x - middle_x(m, u->post), y - middle_y(m, u->post)) > LEASH * TILE) {
        const int32_t post = u->post;
        unit_peaceful(u);
        u->post = post;
        return;
    }
    const int way = distance(x - u->x, y - u->y), off = abs((int8_t)(heading_to(x - u->x, y - u->y) - u->facing));
    if (u->away)
        u->away = way <= ATTACK_AWAY * TILE;
    else if (way <= ATTACK_FROM * TILE && off < AIMED && m->tick >= m->peace) {
        if (!u->reload)
            fire(m, u);
        u->away = !u->second; // both rockets of a pair first
    }
}

// ---- Both ----

void fly_unit(Match *m, Unit *u) {
    u->old_x = u->x;
    u->old_y = u->y;
    if (u->fuse) // on its way down
        go_on(m, u, CIRCLE_SPEED);
    else if (u->type == UNIT_CARRYALL)
        carry(m, u);
    else if (u->target.kind && target_open(m, u->player, u->target))
        attack(m, u);
    else if (u->goal != NOWHERE)
        straight_to(m, u, u->goal);
    else
        circle(m, u);
    const int32_t before = u->tile;
    u->tile = u->y / TILE * m->width + u->x / TILE;
    if (u->tile != before)
        unit_sees(m, u);
    Unit *other = u->type == UNIT_CARRYALL ? partner_of(m, u) : NULL;
    if (other && other->work == WORK_CARRIED) {
        other->x = other->old_x = u->x;
        other->y = other->old_y = u->y;
        other->tile = u->tile;
    }
}

void decide_aircraft(Match *m, Unit *u) {
    if (!u->fuse)
        (u->type == UNIT_CARRYALL ? decide_carryall : decide_thopter)(m, u);
}

// Each has a place of its own, two tiles from the next.
void aircraft_go(Match *m, Unit *const *units, int count, int tile, bool fights) {
    int side = 1;
    while (side * side < count) side++;
    for (int i = 0; i < count; i++) {
        int x = tile % m->width + 2 * (i % side) - (side - 1), y = tile / m->width + 2 * (i / side) - (side - 1);
        x = x < 0 ? 0 : x >= m->width ? m->width - 1 : x;
        y = y < 0 ? 0 : y >= m->height ? m->height - 1 : y;
        unit_go(m, units[i], y * m->width + x);
        units[i]->post = NOWHERE;
        units[i]->mission = fights ? MISSION_ADVANCE : MISSION_NONE;
    }
}

// It flies on for up to a second. What it carries is lost with it.
void aircraft_hit(Match *m, Unit *u, int by) {
    enum { LEAST = 10, MORE = 60 };
    Unit *other = partner_of(m, u);
    match_lost(m, (Noise){.kind = NOISE_UNIT_LOST, .player = u->player, .type = u->type, .by = by});
    unit_peaceful(u);
    unit_go(m, u, NOWHERE);
    u->hitpoints = 0;
    u->fuse = LEAST + (int)(match_random(m) % MORE);
    part(m, u);
    if (other && other->work == WORK_CARRIED) {
        match_lost(m, (Noise){.kind = NOISE_UNIT_LOST, .player = other->player, .type = other->type, .by = by});
        match_remove(m, other->id);
    }
}
