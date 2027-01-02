// Fighting: what a unit or a turret shoots at, the shots in flight, what they
// do where they come down, and how somebody ends. The rules are those of
// Classic 1.0.7 (unit.c, unitscr.c, struscr.c and explosn.c in
// src/dune2-v107/game, and the scripts of the units and turrets);
// tests/native/enhanced/combat.c compares them with it. New is who decides: a
// unit without an order stands guard, and goes after somebody who shoots at it
// from farther away than it can reach, or at a building nearby.
#include "match.h"
#include <stdlib.h>
#include <string.h>

enum {
    DECISION = 5,
    ROUND = 3,       // ticks of a round of movement in Classic, and of turning
    TURN_ROUND = 4,
    AIMED = 8,       // of 256: so well a weapon has to point
    HIT_NEAR = 16,   // a shot this close has arrived, in 1/256 tile
    PAIR = 15,       // ticks between two shots of a pair
    TURRET_STEP = 80, // ticks that a turret takes for an eighth of a turn
    LEASH = 10,      // tiles from its post, for MISSION_DEFEND
    HELP = 10,       // tiles from a building that is shot at: who is so near goes to help
    CLOSE_BY = 3,    // tiles within which a rocket turret and troopers take another shot
    CONTROL = 120,   // seconds that a unit is under foreign control; a hit ends it
    CONTROL_CHANCE = 128, // of 256, to get it
    HIGH_FLIGHT = 16, // rounds that a rocket steers after an aircraft, at least
    HIGH_TURN = 8,    // and how quickly, at least: as one of a turret
};

// ---- Places and directions ----

static int distance(int dx, int dy) {
    dx = abs(dx);
    dy = abs(dy);
    return dx > dy ? dx + dy / 2 : dy + dx / 2;
}

// Of 256, 0 is north. The way it is rounded decides where some shots come down.
uint8_t heading_to(int32_t dx, int32_t dy) {
    // How often the shorter side goes into the longer one, times 256.
    static const uint16_t slopes[33] = {16383, 10428, 5211, 3471, 2599, 2076, 1726, 1475, 1287, 1140, 1022,
                                        925,   844,   775,  715,  664,  618,  578,  541,  509,  479,  452,
                                        427,   404,   383,  363,  345,  328,  312,  297,  282,  269,  256};
    const int64_t x = llabs(dx), y = llabs(dy), longer = x > y ? x : y, shorter = x > y ? y : x;
    int i = 0;
    while (i < 32 && slopes[i] * shorter > longer * 256)
        i++;
    const int angle = x >= y ? 64 - i : i; // from north or south, whichever is nearer
    if (dy < 0 || (!dy && dx))
        return (uint8_t)(dx < 0 ? 256 - angle : angle);
    return (uint8_t)(dx < 0 ? 128 + angle : 128 - angle);
}

static int sine(int heading) { // of 127
    static const int8_t quarter[65] = {
        0,   3,   6,   9,   12,  15,  18,  21,  24,  27,  30,  33,  36,  39,  42,  45,  48,  51,  54,  57,  59,  62,
        65,  67,  70,  73,  75,  78,  80,  82,  85,  87,  89,  91,  94,  96,  98,  100, 101, 103, 105, 107, 108, 110,
        111, 113, 114, 116, 117, 118, 119, 120, 121, 122, 123, 123, 124, 125, 125, 126, 126, 126, 126, 126, 127};
    const int half = heading & 127, value = quarter[half > 64 ? 128 - half : half];
    return heading & 128 ? -value : value;
}

void go_along(int heading, int way, int32_t *x, int32_t *y) {
    *x += (sine(heading) * way + 64) >> 7;
    *y += (-sine(heading + 64) * way + 64) >> 7;
}

static int tile_of(const Match *m, int32_t x, int32_t y) {
    return x < 0 || y < 0 || x >= m->width * TILE || y >= m->height * TILE ? NOWHERE
                                                                         : y / TILE * m->width + x / TILE;
}

// A place near another one, up to so many sixteenths of a tile away.
static void scatter(Match *m, int most, int32_t *x, int32_t *y) {
    int way = match_random(m) & 255;
    while (way > most) way >>= 1;
    const int heading = match_random(m) & 255;
    *x += (sine(heading) * way >> 7) * 16;
    *y += (-sine(heading + 64) * way >> 7) * 16;
}

// ---- Targets ----

bool match_enemies(const Match *m, int player, int other) {
    return other != NOBODY && player != other && (player == NOBODY || !(m->players[player].allies >> other & 1));
}

static Unit *unit_of(const Match *m, Target t) {
    return t.kind == TARGET_UNIT && t.slot < m->unit_count && m->units[t.slot].id == t.id ? m->units + t.slot : NULL;
}

static Building *building_of(const Match *m, Target t) {
    return t.kind == TARGET_BUILDING && t.slot < m->building_count && m->buildings[t.slot].id == t.id
               ? m->buildings + t.slot
               : NULL;
}

static Worm *worm_of(const Match *m, Target t) {
    return t.kind == TARGET_WORM && t.slot < m->worm_count && m->worms[t.slot].there && m->worms[t.slot].id == t.id
               ? m->worms + t.slot
               : NULL;
}

// Where one that moves is, or NOWHERE.
static int moving_tile(const Match *m, Target t) {
    const Unit *u = unit_of(m, t);
    const Worm *w = worm_of(m, t);
    return u ? u->tile : w ? w->tile : NOWHERE;
}

bool target_open(const Match *m, int player, Target t) {
    if (t.kind == TARGET_WORM)
        return worm_of(m, t);
    const Unit *u = unit_of(m, t);
    if (u)
        return !unit_inside(u) && !(u->fuse && unit_flies(u->type)) && match_enemies(m, player, u->player);
    const Building *b = building_of(m, t);
    if (b)
        return match_enemies(m, player, b->player);
    if (t.kind == TARGET_BLOOM)
        return t.slot >= 0 && t.slot < m->width * m->height && m->tiles[t.slot].ground == GROUND_BLOOM;
    return t.kind == TARGET_WALL && t.slot >= 0 && t.slot < m->width * m->height &&
           m->tiles[t.slot].ground == GROUND_WALL && match_enemies(m, player, m->tiles[t.slot].owner);
}

Target match_target(const Match *m, int player, int tile) {
    Target t = {0};
    if (tile < 0 || tile >= m->width * m->height)
        return t;
    const Tile *at = m->tiles + tile;
    if (at->unit != NOWHERE)
        t = (Target){TARGET_UNIT, at->unit, m->units[at->unit].id};
    else if (at->building != NOWHERE)
        t = (Target){TARGET_BUILDING, at->building, m->buildings[at->building].id};
    else if (at->ground == GROUND_WALL)
        t = (Target){TARGET_WALL, tile, 0};
    else if (at->ground == GROUND_BLOOM)
        t = (Target){TARGET_BLOOM, tile, 0};
    return target_known(m, player, t) ? t : (Target){0};
}

bool target_known(const Match *m, int player, Target t) {
    if (!target_open(m, player, t))
        return false;
    const Building *b = building_of(m, t);
    const int moves = moving_tile(m, t);
    return moves != NOWHERE ? tile_watched(m, player, moves) : b ? building_seen(m, player, b) : tile_seen(m, player, t.slot);
}

static void middle_of(const Match *m, const Building *b, int32_t *x, int32_t *y) {
    *x = b->tile % m->width * TILE + building_rules[b->type].width * TILE / 2;
    *y = b->tile / m->width * TILE + building_rules[b->type].height * TILE / 2;
}

// Where to shoot at, for a target that is there.
void target_place(const Match *m, Target t, int32_t *x, int32_t *y) {
    const Unit *u = unit_of(m, t);
    const Worm *w = worm_of(m, t);
    const Building *b = building_of(m, t);
    if (u) {
        *x = u->x;
        *y = u->y;
    } else if (w) {
        *x = w->x;
        *y = w->y;
    } else if (b)
        middle_of(m, b, x, y);
    else {
        *x = t.slot % m->width * TILE + TILE / 2;
        *y = t.slot / m->width * TILE + TILE / 2;
    }
}

// The tile of it that is the nearest to a unit.
static int target_tile(const Match *m, const Unit *u, Target t) {
    const int moves = moving_tile(m, t);
    if (moves != NOWHERE)
        return moves;
    const Building *b = building_of(m, t);
    if (!b)
        return t.slot;
    const BuildingRule *rule = building_rules + b->type;
    const int left = b->tile % m->width, top = b->tile / m->width;
    int x = u->tile % m->width, y = u->tile / m->width;
    x = x < left ? left : x >= left + rule->width ? left + rule->width - 1 : x;
    y = y < top ? top : y >= top + rule->height ? top + rule->height - 1 : y;
    return y * m->width + x;
}

// Only rockets reach aircraft, and not all of them are for that. Gas does nothing to a worm.
bool can_hit(const Match *m, UnitType type, Target t) {
    const Unit *u = unit_of(m, t);
    if (t.kind == TARGET_WORM)
        return type != UNIT_DEVIATOR && type != UNIT_SABOTEUR;
    return !u || !unit_flies(u->type) || type == UNIT_TROOPERS || type == UNIT_TROOPER || type == UNIT_LAUNCHER;
}

static bool in_reach(const Match *m, const Unit *u, Target t) {
    int32_t x, y;
    if (moving_tile(m, t) != NOWHERE)
        target_place(m, t, &x, &y);
    else {
        const int tile = target_tile(m, u, t);
        x = tile % m->width * TILE + TILE / 2;
        y = tile / m->width * TILE + TILE / 2;
    }
    return distance(x - u->x, y - u->y) <= unit_rules[u->type].weapon.range * TILE;
}

// Of all enemies so near the one that is worth the most for each tile.
Target choose_target(const Match *m, const Unit *u, int tiles_far) {
    const int reach = tiles_far * TILE;
    Target best = {0};
    int most = 0;
    if (m->tick < m->peace)
        return best;
    for (int i = 0; i < m->unit_count; i++) {
        const Unit *other = m->units + i;
        const Target target = {TARGET_UNIT, i, other->id};
        if (!other->id || !target_known(m, u->player, target) || !can_hit(m, u->type, target))
            continue;
        const int way = distance(other->x - u->x, other->y - u->y), tiles = (way + TILE / 2) / TILE;
        const int worth = unit_rules[other->type].priority;
        if (way <= reach && (tiles ? worth / tiles + 1 : worth) > most) {
            most = tiles ? worth / tiles + 1 : worth;
            best = target;
        }
    }
    for (int i = 0; i < m->building_count && u->type != UNIT_DEVIATOR; i++) {
        const Building *b = m->buildings + i;
        if (!b->id || !match_enemies(m, u->player, b->player) || !building_seen(m, u->player, b))
            continue;
        int32_t x, y;
        middle_of(m, b, &x, &y);
        const int way = distance(x - u->x, y - u->y), tiles = (way + TILE / 2) / TILE;
        const int worth = building_rules[b->type].priority / (tiles ? tiles : 1);
        if (way <= reach && worth && worth >= most) {
            most = worth;
            best = (Target){TARGET_BUILDING, i, b->id};
        }
    }
    // A worm when there is nobody else, for who stands guard; but Fremen and worms leave each other alone.
    for (int i = 0; i < m->worm_count && !best.kind && !u->wild && u->mission == MISSION_NONE && !unit_flies(u->type); i++) {
        const Worm *w = m->worms + i;
        const Target target = {TARGET_WORM, i, w->id};
        if (target_known(m, u->player, target) && can_hit(m, u->type, target) && distance(w->x - u->x, w->y - u->y) <= reach)
            best = target;
    }
    return best;
}

// ---- Units ----

void unit_peaceful(Unit *u) {
    u->mission = MISSION_NONE;
    u->helps = false;
    u->target = (Target){0};
    u->post = NOWHERE;
    u->halted = false;
}

// Closer to its target, by a way that ends beside it when it is a building.
static void approach(Match *m, Unit *u) {
    const int tile = target_tile(m, u, u->target);
    if (u->goal != NOWHERE &&
        (u->next != NOWHERE || unit_goal_distance(m, u->goal, tile) * 4 <= unit_goal_distance(m, u->tile, tile)))
        return;
    int32_t place = tile;
    if (search_region(m, u->type, tile) != search_region(m, u->type, u->tile))
        search_places(m, tile, &u, 1, &place);
    if (place == u->goal)
        return;
    // Nowhere closer to it than here: it waits.
    unit_go(m, u, place != NOWHERE && place != u->tile &&
                          unit_goal_distance(m, place, tile) < unit_goal_distance(m, u->tile, tile)
                      ? place
                      : NOWHERE);
}

bool unit_armed(UnitType type) { return unit_rules[type].weapon.shot || type == UNIT_SABOTEUR; }

void unit_attack(Match *m, Unit *u, Target target) {
    if (!unit_armed(u->type) || m->tick < m->peace || !target_open(m, u->player, target) || !can_hit(m, u->type, target))
        return;
    unit_go(m, u, NOWHERE);
    u->mission = MISSION_ATTACK;
    u->target = target;
    u->away = false;
    if (!unit_flies(u->type) && !in_reach(m, u, target))
        approach(m, u);
}

bool building_weak(const Building *b) { return b->hitpoints < building_rules[b->type].hitpoints / 4; }

bool unit_captures(const Match *m, const Unit *u, Target target) {
    const Building *b = building_of(m, target);
    return b && building_can_be_captured(b->type) && unit_rules[u->type].movement == MOVE_FOOT && u->type != UNIT_SABOTEUR &&
           u->player < m->player_count && m->tick >= m->peace && target_open(m, u->player, target);
}

void unit_capture(Match *m, Unit *u, Target target) {
    if (!unit_captures(m, u, target))
        return;
    unit_go(m, u, NOWHERE);
    u->mission = MISSION_CAPTURE;
    u->target = target;
}

static void shoot(Match *m, int player, ShotType type, int32_t x, int32_t y, int power, Target at, Target source) {
    const ShotRule *rule = shot_rules + type;
    if (m->shot_count == m->shot_room) {
        m->shot_room = m->shot_room ? 2 * m->shot_room : 64;
        m->shots = match_room(m->shots, m->shot_room, sizeof *m->shots);
    }
    Shot *s = m->shots + m->shot_count++;
    *s = (Shot){.type = type, .player = player, .fresh = true, .flight = rule->flight ? rule->flight - 1 : 0, .power = power, .source = source, .left = INT32_MAX};
    const Unit *after = unit_of(m, at);
    if (after && unit_flies(after->type))
        s->at = at;
    if (s->at.kind && rule->flight) // a rocket steers after it, and twice as long
        s->flight = (2 * rule->flight > HIGH_FLIGHT ? 2 * rule->flight : HIGH_FLIGHT) - 1;
    target_place(m, at, &s->to_x, &s->to_y);
    s->heading = s->turn_to = heading_to(s->to_x - x, s->to_y - y);
    if (type == SHOT_BULLET || type == SHOT_SONIC) { // from a barrel, a little above the middle
        go_along(0, TILE / 8, &x, &y);
        go_along(s->heading, TILE / 2, &x, &y);
    }
    if (rule->scatters) {
        // One in 16 goes far off, the others the more the farther they fly.
        const int wide = match_random(m) & 15 ? distance(s->to_x - x, s->to_y - y) / TILE : (int)(match_random(m) & 255);
        scatter(m, wide + 8, &s->to_x, &s->to_y);
    }
    s->x = s->old_x = x;
    s->y = s->old_y = y;
    const Unit *by = unit_of(m, source);
    match_noise(m, (Noise){.kind = NOISE_SHOT, .player = player, .type = type, .by = by ? (int)by->type : NOBODY, .x = x, .y = y});
}

// Who is shot at out of the fog sees where that comes from, as in Classic.
static void shown(Match *m, Target at, int32_t x, int32_t y) {
    enum { AROUND = 2 };
    const Unit *u = unit_of(m, at);
    const Building *b = building_of(m, at);
    const int tile = tile_of(m, x, y);
    if ((u || b) && !tile_watched(m, u ? u->player : b->player, tile))
        match_see(m, u ? u->player : b->player, tile, AROUND);
}

void fire(Match *m, Unit *u) {
    const UnitRule *rule = unit_rules + u->type;
    ShotType type = rule->weapon.shot;
    int power = rule->weapon.damage;
    int32_t x, y;
    target_place(m, u->target, &x, &y);
    const Unit *other = unit_of(m, u->target);
    if (((u->type == UNIT_TROOPERS || u->type == UNIT_TROOPER) &&
         (distance(x - u->x, y - u->y) > (CLOSE_BY - 1) * TILE || (other && unit_flies(other->type)))) ||
        rule->weapon.shot == SHOT_MINIROCKET) {
        type = SHOT_MINIROCKET;
        power -= power / 4;
    }
    shoot(m, u->player, type, u->x, u->y, power, u->target, (Target){TARGET_UNIT, (int32_t)(u - m->units), u->id});
    shown(m, u->target, u->x, u->y);
    u->second = rule->twice && 2 * u->hitpoints > rule->hitpoints && !u->second;
    u->reload = (u->second ? PAIR : rule->weapon.reload) + (match_random(m) & 1) * ROUND;
    unit_recover(m, u, 20);
}

static void sabotage(Match *m, Unit *u);
static void walk_in(Match *m, Unit *u);
static void hunt(Match *m, Unit *u);
static void advance(Match *m, Unit *u, int tile);

void fight_unit(Match *m, Unit *u) {
    const UnitRule *rule = unit_rules + u->type;
    if (u->type == UNIT_SABOTEUR) {
        sabotage(m, u);
        return;
    }
    if (!rule->weapon.shot || unit_inside(u) || u->fuse)
        return;
    if (u->mission == MISSION_CAPTURE) { // it does not stop to shoot
        walk_in(m, u);
        return;
    }
    const bool look = (m->tick / DECISION + (uint32_t)(u - m->units)) % (LOOK_TIME / DECISION) == 0;
    if (u->target.kind && !target_open(m, u->player, u->target)) {
        u->target = (Target){0};
        if (u->mission == MISSION_ATTACK) {
            unit_peaceful(u);
            unit_go(m, u, NOWHERE);
        }
    }
    // Out of sight in the grey: it goes and looks where that was. Who defends itself
    // knows where the shots come from.
    const int gone = m->fades && u->mission != MISSION_DEFEND ? moving_tile(m, u->target) : NOWHERE;
    if (gone != NOWHERE && !tile_watched(m, u->player, gone) && !in_reach(m, u, u->target)) {
        const bool goes = u->mission == MISSION_ATTACK;
        u->target = (Target){0};
        if (goes) {
            unit_peaceful(u);
            advance(m, u, gone);
        }
    }
    const bool follows = u->mission == MISSION_ATTACK || u->mission == MISSION_DEFEND;
    if (!follows) {
        // Whoever turns all of itself to shoot cannot do that while it drives.
        const bool ready = rule->turret || (u->goal == NOWHERE && !u->work) || u->mission == MISSION_ADVANCE;
        if (u->target.kind && (!ready || !in_reach(m, u, u->target)))
            u->target = (Target){0};
        if ((!u->target.kind || u->target.kind == TARGET_WORM) && ready && look) // a worm only until an enemy comes
            u->target = choose_target(m, u, rule->weapon.range);
    }
    const bool reached = u->target.kind && in_reach(m, u, u->target);
    switch (u->mission) {
    case MISSION_NONE:
        if (u->wild && !u->target.kind && look)
            hunt(m, u);
        break;
    case MISSION_CAPTURE:
    case MISSION_HUNT: break; // walk_in, and only aircraft (air.c)
    case MISSION_ADVANCE:
        if (u->target.kind) {
            if (!u->halted)
                unit_go(m, u, NOWHERE);
            u->halted = true;
        } else if (u->halted && look) {
            u->halted = false;
            unit_go(m, u, u->post);
        } else if (!u->halted && u->goal == NOWHERE)
            unit_peaceful(u);
        break;
    case MISSION_DEFEND:
        // Whoever is gone, there may be another one here. The building can be
        // between the unit and its attacker.
        if (!u->target.kind)
            u->target = choose_target(m, u, rule->weapon.range);
        if (!u->target.kind ||
            unit_goal_distance(m, u->post, target_tile(m, u, u->target)) > LEASH + (u->helps ? HELP : 0)) {
            const int post = u->post;
            unit_peaceful(u);
            unit_go(m, u, u->tile == post ? NOWHERE : post);
            return;
        }
        // fallthrough
    case MISSION_ATTACK:
        if (!reached) {
            if (u->goal != NOWHERE || look)
                approach(m, u);
        } else if (u->goal != NOWHERE)
            unit_go(m, u, NOWHERE);
        break;
    }
    if (!u->target.kind) {
        if (u->next != NOWHERE)
            u->aim_to = u->facing;
        return;
    }
    int32_t x, y;
    target_place(m, u->target, &x, &y);
    const uint8_t heading = heading_to(x - u->x, y - u->y);
    if (rule->turret)
        u->aim_to = heading;
    else if (u->next == NOWHERE && u->goal == NOWHERE)
        unit_turn(u, heading);
    const Unit *other = unit_of(m, u->target);
    const bool high = other && unit_flies(other->type); // a rocket finds an aircraft by itself
    const int off = high ? 0 : abs((int8_t)(heading - (rule->turret ? u->aim : u->facing)));
    const bool still = high || rule->turret || u->next != NOWHERE || u->elapsed == u->duration;
    if (reached && still && off < AIMED && !u->reload)
        fire(m, u);
}

bool can_crush(const Match *m, const Unit *u, const Unit *other) {
    const Movement by = unit_rules[u->type].movement;
    return (by == MOVE_TRACKED || by == MOVE_HARVESTER) && unit_rules[other->type].movement == MOVE_FOOT &&
           match_enemies(m, u->player, other->player) && m->tick >= m->peace;
}

// ---- Turrets ----

void fight_building(Match *m, Building *b) {
    Weapon weapon = building_rules[b->type].weapon;
    if (!weapon.shot || m->tick < m->peace)
        return;
    if (b->reload > 0) {
        b->reload -= DECISION;
        return;
    }
    int32_t x, y;
    middle_of(m, b, &x, &y);
    int best = NOWHERE, least = weapon.range * TILE;
    for (int i = 0; i < m->unit_count; i++) {
        const Unit *u = m->units + i;
        const int way = u->id ? distance(u->x - x, u->y - y) : 0;
        if (u->id && way < least && target_known(m, b->player, (Target){TARGET_UNIT, i, u->id}))
            best = i, least = way;
    }
    Target target = {TARGET_UNIT, best, best == NOWHERE ? 0 : m->units[best].id};
    for (int i = 0; i < m->worm_count && best == NOWHERE; i++) { // a worm when there is nobody else
        const Worm *w = m->worms + i;
        const int way = distance(w->x - x, w->y - y);
        if (way < least && target_known(m, b->player, (Target){TARGET_WORM, i, w->id}))
            target = (Target){TARGET_WORM, i, w->id}, least = way;
    }
    if (!target.id) {
        b->reload = LOOK_TIME - DECISION;
        return;
    }
    int32_t to_x, to_y;
    target_place(m, target, &to_x, &to_y);
    const bool high = best != NOWHERE && unit_flies(m->units[best].type);
    const int wanted = (uint8_t)(heading_to(to_x - x, to_y - y) + 16) / 32;
    if (high) // too fast to turn after it: the rocket finds it
        b->aim = (uint8_t)wanted;
    if (wanted != b->aim) {
        b->aim = (uint8_t)((b->aim + (((wanted - b->aim) & 7) <= 4 ? 1 : 7)) & 7);
        b->reload = TURRET_STEP;
        return;
    }
    if (b->type == BUILDING_ROCKET_TURRET && least < CLOSE_BY * TILE && !high)
        weapon = building_rules[BUILDING_TURRET].weapon;
    shoot(m, b->player, weapon.shot, x, y, weapon.damage, target,
          (Target){TARGET_BUILDING, (int32_t)(b - m->buildings), b->id});
    shown(m, target, x, y);
    b->reload = weapon.reload;
}

// ---- What a shot does where it comes down ----

void show_blast(Match *m, BlastKind kind, int32_t x, int32_t y, int player, int type) {
    if (m->blast_count == m->blast_room) {
        m->blast_room = m->blast_room ? 2 * m->blast_room : 64;
        m->blasts = match_room(m->blasts, m->blast_room, sizeof *m->blasts);
    }
    m->blasts[m->blast_count++] = (Blast){kind, x, y, m->tick, player, type};
    match_noise(m, (Noise){.kind = NOISE_BLAST, .player = player, .type = kind, .x = x, .y = y});
}

static void blast(Match *m, BlastKind kind, int32_t x, int32_t y, int power, Target source);

// Where a building or a heavy unit was somebody may live on.
static void survivor(Match *m, int player, int chance, int tile, int hitpoints) {
    if ((int)(match_random(m) & 255) >= chance)
        return;
    Unit *u = match_unit(m, match_place(m, UNIT_SOLDIER, player, tile % m->width, tile / m->width,
                                        (uint8_t)match_random(m)));
    if (u)
        u->hitpoints = hitpoints;
}

static void barrage(Match *m, int32_t x, int32_t y) {
    blast(m, BLAST_BARRAGE, x, y, 25 + (int)(match_random(m) % 26), (Target){0});
    for (int i = 0; i < 7; i++) {
        int32_t to_x = x, to_y = y;
        scatter(m, 32, &to_x, &to_y);
        if (tile_of(m, to_x, to_y) != NOWHERE)
            blast(m, BLAST_BARRAGE, to_x, to_y, 75 + (int)(match_random(m) % 76), (Target){0});
    }
}

void unit_kill(Match *m, Unit *u, bool crushed, int by) {
    const Unit was = *u;
    const UnitRule *rule = unit_rules + was.type;
    match_lost(m, (Noise){.kind = NOISE_UNIT_LOST, .player = was.player, .type = was.type, .by = by, .wild = was.wild});
    match_remove(m, was.id); // first, so that its own end does not hit it
    if (rule->movement == MOVE_FOOT) {
        show_blast(m, crushed ? BLAST_CRUSHED : BLAST_BODY, was.x, was.y, was.player, was.type);
        return;
    }
    const Target nobody = {0};
    if (was.type == UNIT_HARVESTER && was.load >= 32)
        terrain_more_spice(m, was.tile, was.load / 32);
    if (rule->movement == MOVE_WHEELED) {
        blast(m, BLAST_WHEELED, was.x, was.y, rule->hitpoints, nobody);
        return;
    }
    if (was.type == UNIT_DEVASTATOR) {
        barrage(m, was.x, was.y);
        return;
    }
    if (match_random(m) % 3 == 0) {
        if (was.type != UNIT_MCV)
            show_blast(m, BLAST_WRECK, was.x, was.y, was.home, was.type);
        blast(m, BLAST_VEHICLE_SMOKE, was.x, was.y, rule->hitpoints, nobody);
    } else
        blast(m, match_random(m) & 1 ? BLAST_LARGE : BLAST_VEHICLE, was.x, was.y, rule->hitpoints, nobody);
    survivor(m, was.player, rule->survivor, was.tile, unit_rules[UNIT_SOLDIER].hitpoints);
}

void bloom_open(Match *m, int at) {
    Tile *tile = m->tiles + at;
    const int32_t x = at % m->width * TILE + TILE / 2, y = at / m->width * TILE + TILE / 2;
    if (tile->unit != NOWHERE) {
        const Unit *u = m->units + tile->unit;
        match_lost(m, (Noise){.kind = NOISE_UNIT_LOST, .player = u->player, .type = u->type, .by = NOBODY, .wild = u->wild});
        match_remove(m, u->id);
    }
    tile->ground = (uint8_t)terrain_ground(tile->image);
    show_blast(m, BLAST_SAND, x, y, NOBODY, 0);
    terrain_more_spice(m, at, BLOOM_RADIUS);
}

// For the player to look at.
static void remember_hit(Match *m, int player, int by, int32_t tile) {
    if (player < 0 || player >= m->player_count || !match_enemies(m, player, by))
        return;
    m->players[player].hit = tile;
    m->players[player].hit_tick = m->tick;
}

// NOBODY for an explosion that nobody aimed.
static int player_of(const Match *m, Target source) {
    const Unit *u = unit_of(m, source);
    const Building *b = building_of(m, source);
    return u ? u->player : b ? b->player : source.kind ? m->shooter : NOBODY;
}

// Back to its owner when nothing is left of the control over it.
void unit_recover(Match *m, Unit *u, int amount) {
    if (!u->deviation)
        return;
    u->deviation -= amount;
    if (u->deviation > 0)
        return;
    u->deviation = 0;
    u->player = u->home;
    unit_sees(m, u);
    unit_peaceful(u);
    unit_go(m, u, NOWHERE);
}

static void deviate(Match *m, Unit *u, int player) {
    if (u->deviation || !match_enemies(m, player, u->player) || u->work == WORK_ENTER || unit_inside(u) ||
        u->type == UNIT_CARRYALL || (unit_flies(u->type) && u->fuse) || (int)(match_random(m) & 255) >= CONTROL_CHANCE)
        return;
    remember_hit(m, u->player, player, u->tile);
    u->deviation = CONTROL;
    u->player = player;
    unit_sees(m, u);
    u->work = WORK_NONE;
    u->dock = 0;
    unit_peaceful(u);
    unit_go(m, u, NOWHERE);
}

static bool idle(const Unit *u) {
    return u->mission == MISSION_NONE && !u->target.kind && u->goal == NOWHERE && u->next == NOWHERE &&
           unit_rules[u->type].weapon.shot && u->work == WORK_NONE;
}

static void defend(Unit *u, Target against, bool helps) {
    u->mission = MISSION_DEFEND;
    u->target = against;
    u->post = u->tile;
    u->helps = helps;
}

static void unit_hurt(Match *m, Unit *u, int power, Target source) {
    if (!power || (u->fuse && unit_flies(u->type)))
        return;
    const int by = player_of(m, source);
    remember_hit(m, u->player, by, u->tile);
    u->hitpoints -= power;
    if (u->hitpoints <= 0) {
        if (unit_flies(u->type))
            aircraft_hit(m, u, by);
        else
            unit_kill(m, u, false, by);
        return;
    }
    unit_recover(m, u, CONTROL);
    // Half of a squad are dead: what is left counts as one man.
    if ((u->type == UNIT_INFANTRY || u->type == UNIT_TROOPERS) &&
        u->hitpoints < unit_rules[u->type].hitpoints / 2) {
        u->type = u->type == UNIT_INFANTRY ? UNIT_SOLDIER : UNIT_TROOPER;
        u->hitpoints = unit_rules[u->type].hitpoints;
    }
    if (idle(u) && target_open(m, u->player, source) && can_hit(m, u->type, source))
        defend(u, source, false);
}

static void building_hurt(Match *m, Building *b, int power, Target source) {
    const Target self = {TARGET_BUILDING, (int32_t)(b - m->buildings), b->id};
    for (int i = 0; power && source.kind == TARGET_UNIT && target_open(m, b->player, source) && i < m->unit_count; i++) {
        Unit *u = m->units + i;
        if (u->id && u->player == b->player && idle(u) && !unit_inside(u) && can_hit(m, u->type, source) &&
            unit_goal_distance(m, u->tile, target_tile(m, u, self)) <= HELP)
            defend(u, source, true);
    }
    const int by = player_of(m, source);
    if (power)
        remember_hit(m, b->player, by, b->tile);
    if (power && match_enemies(m, b->player, by))
        match_noise(m, (Noise){.kind = NOISE_ATTACKED, .player = b->player, .type = b->type, .by = by});
    b->hitpoints -= power;
    if (b->hitpoints > 0) {
        if (b->type == BUILDING_WINDTRAP)
            build_power(m, b->player);
        return;
    }
    const Building was = *b;
    const BuildingRule *rule = building_rules + was.type;
    int32_t x, y;
    middle_of(m, b, &x, &y);
    match_demolish(m, was.id);
    match_lost(m, (Noise){.kind = NOISE_BUILDING_LOST, .player = was.player, .type = was.type, .by = by});
    show_blast(m, BLAST_RUBBLE, x, y, was.player, was.type);
    for (int i = 0; i < rule->width * rule->height; i++) {
        const int tile = was.tile + i / rule->width * m->width + i % rule->width;
        show_blast(m, BLAST_COLLAPSE, tile % m->width * TILE + TILE / 2, tile / m->width * TILE + TILE / 2, was.player, 0);
        survivor(m, was.player, rule->survivor, tile,
                 (unit_rules[UNIT_SOLDIER].hitpoints * (int)((match_random(m) & 255) | 3) + 128) / 256);
    }
}

// A hole in the ground: less spice, no slab any more.
static void crater(Match *m, int at) {
    Tile *tile = m->tiles + at;
    if (tile->ground == GROUND_BUILDING || tile->ground == GROUND_WALL || tile->mark == MARK_RUIN)
        return;
    if (tile->ground == GROUND_SLAB) {
        tile->ground = (uint8_t)terrain_ground(tile->image);
        tile->owner = NOBODY;
    }
    if (tile->ground == GROUND_MOUNTAIN || tile->ground == GROUND_PARTIAL_MOUNTAIN)
        return;
    if (!tile->mark)
        tile->mark = (uint8_t)(MARK_CRATER + (match_random(m) & 1));
    else if (tile->mark + 2 <= MARK_CRATER_LAST)
        tile->mark += 2;
    terrain_less_spice(m, at);
}

// On the ground: who flies above it does not notice.
static void blast(Match *m, BlastKind kind, int32_t x, int32_t y, int power, Target source) {
    const int at = tile_of(m, x, y);
    if (at == NOWHERE)
        return;
    // It takes all of its power at the middle, and half of that for every
    // quarter of a tile that somebody is away from it.
    const int radius = kind == BLAST_BARRAGE ? 2 * TILE : TILE, tiles = radius / TILE + 1;
    const int left = at % m->width - tiles, top = at / m->width - tiles;
    for (int j = top; power && j <= top + 2 * tiles; j++)
        for (int i = left; i <= left + 2 * tiles; i++) {
            const int tile = i < 0 || j < 0 || i >= m->width || j >= m->height ? NOWHERE : j * m->width + i;
            if (tile == NOWHERE || m->tiles[tile].unit == NOWHERE)
                continue;
            Unit *u = m->units + m->tiles[tile].unit;
            const int way = distance(u->x - x, u->y - y);
            if (u->tile == tile && way < radius && !unit_inside(u)) // it can have two tiles
                unit_hurt(m, u, power >> (way / 64), source);
        }
    for (int i = 0; i < m->worm_count && power; i++) {
        Worm *w = m->worms + i;
        const int way = distance(w->x - x, w->y - y);
        if (w->there && way < radius)
            worm_hurt(m, w, power >> (way / 64));
    }
    const int slot = m->tiles[at].building;
    if (power && slot != NOWHERE) {
        Building *b = m->buildings + slot;
        if (kind == BLAST_SMALL && 2 * b->hitpoints < building_rules[b->type].hitpoints)
            kind = BLAST_BUILDING_SMOKE;
        building_hurt(m, b, power, source);
    }
    // A wall falls or not.
    const int strong = building_rules[BUILDING_WALL].hitpoints;
    if (power && m->tiles[at].ground == GROUND_WALL &&
        (power >= strong || (int)(match_random(m) & 255) <= power * 256 / strong)) {
        m->tiles[at].ground = (uint8_t)terrain_ground(m->tiles[at].image);
        m->tiles[at].owner = NOBODY;
        m->tiles[at].mark = MARK_RUIN;
        search_ground_changed(m);
    }
    show_blast(m, kind, x, y, NOBODY, 0);
    if (m->tiles[at].ground == GROUND_BLOOM)
        bloom_open(m, at);
    else if (kind != BLAST_HIT && kind != BLAST_HIT_HEAVY && kind != BLAST_GAS && kind != BLAST_BUILDING_SMOKE &&
             kind != BLAST_AIRCRAFT)
        crater(m, at);
}

static void gas(Match *m, int32_t x, int32_t y, int player) {
    const int at = tile_of(m, x, y);
    show_blast(m, BLAST_GAS, x, y, player, 0);
    if (at != NOWHERE && m->tiles[at].ground == GROUND_BLOOM)
        bloom_open(m, at);
    for (int i = 0; i < m->unit_count; i++) {
        Unit *u = m->units + i;
        if (u->id && distance(u->x - x, u->y - y) < 2 * TILE)
            deviate(m, u, player);
    }
}

// ---- The weapons of a palace ----

void player_notice(Match *m, int player, Notice notice) {
    m->players[player].notice = notice;
    m->players[player].notice_tick = m->tick;
    match_noise(m, (Noise){.kind = NOISE_NOTICE, .player = player, .type = notice, .by = NOBODY});
}

// It comes down up to 10 tiles from where it was aimed at.
void palace_missile(Match *m, const Building *b, int32_t tile) {
    enum { MISS = 160 }; // in 1/16 tile
    int32_t x, y, to_x = tile % m->width * TILE + TILE / 2, to_y = tile / m->width * TILE + TILE / 2;
    const Target self = {TARGET_BUILDING, (int32_t)(b - m->buildings), b->id};
    middle_of(m, b, &x, &y);
    scatter(m, MISS, &to_x, &to_y);
    const int32_t right = m->width * TILE - 1, bottom = m->height * TILE - 1;
    to_x = to_x < 0 ? 0 : to_x > right ? right : to_x;
    to_y = to_y < 0 ? 0 : to_y > bottom ? bottom : to_y;
    shoot(m, b->player, SHOT_DEATH_HAND, x, y, 0, (Target){TARGET_WALL, tile, 0}, self);
    Shot *s = m->shots + m->shot_count - 1;
    s->to_x = to_x;
    s->to_y = to_y;
    s->heading = s->turn_to = heading_to(to_x - x, to_y - y);
    match_noise(m, (Noise){.kind = NOISE_LAUNCHED, .player = b->player, .by = NOBODY});
    for (int i = 0; i < m->player_count; i++)
        if (match_enemies(m, b->player, i))
            player_notice(m, i, NOTICE_MISSILE);
}

static void missile_lands(Match *m, const Shot *s) {
    enum { WARHEADS = 17, POWER = 200 };
    static const int16_t places[WARHEADS][2] = {{0, 0},      {0, -256}, {200, -200}, {256, 0}, {200, 200},  {0, 256},
                                                {-200, 200}, {-256, 0}, {-200, -200}, {0, -512}, {400, -400}, {512, 0},
                                                {400, 400},  {0, 512},  {-400, 400}, {-512, 0}, {-400, -400}};
    for (int i = 0; i < WARHEADS; i++)
        blast(m, BLAST_BARRAGE, s->to_x + places[i][0], s->to_y + places[i][1], POWER, s->source);
}

// The free tiles of a kind around one, where they can leave.
enum { FREMEN_WITHIN = 2, FREMEN_TILES = 25 };
typedef enum { ON_SAND, ON_SPICE, ON_ANYTHING } Landing;

static int fremen_tiles(Match *m, int around, Landing kind, int region, int tiles[FREMEN_TILES]) {
    int count = 0;
    for (int i = 0; i < FREMEN_TILES; i++) {
        const int x = around % m->width + i % 5 - FREMEN_WITHIN, y = around / m->width + i / 5 - FREMEN_WITHIN, at = y * m->width + x;
        if (x < 0 || y < 0 || x >= m->width || y >= m->height)
            continue;
        const Ground ground = (Ground)m->tiles[at].ground;
        if (m->tiles[at].unit != NOWHERE || ground == GROUND_BLOOM || !can_enter(m, UNIT_TROOPERS, at) ||
            search_region(m, UNIT_TANK, at) != region)
            continue;
        if (kind == ON_ANYTHING || (worm_ground(ground) && (kind == ON_SPICE || !has_spice(m, at))))
            tiles[count++] = at;
    }
    return count;
}

// Five of them out of the sand somewhere on the map, where the most of it can be reached
// from. There is always room: after some tries by chance it looks at every tile, and only
// on a map without sand they come somewhere else.
void palace_fremen(Match *m, const Building *b) {
    enum { COUNT = 5, TRIES = 200 };
    const int player = b->player, region = search_largest(m), all = m->width * m->height;
    int tiles[FREMEN_TILES], count = 0, at = 0;
    for (Landing kind = ON_SAND; kind <= ON_ANYTHING && count < COUNT; kind++)
        for (int i = 0; i < TRIES + all && count < COUNT; i++) {
            at = i < TRIES ? (int)(match_random(m) % (uint32_t)all) : (at + 1) % all;
            count = fremen_tiles(m, at, kind, region, tiles);
        }
    for (int placed = 0; placed < COUNT && count; placed++) {
        const int pick = (int)(match_random(m) % (uint32_t)count), tile = tiles[pick];
        tiles[pick] = tiles[--count];
        Unit *u = match_unit(m, match_place(m, match_random(m) & 3 ? UNIT_TROOPERS : UNIT_TROOPER, player,
                                            tile % m->width, tile / m->width, (uint8_t)match_random(m)));
        if (u)
            u->wild = true;
    }
    m->players[player].hit = at; // Space shows it
    m->players[player].hit_tick = m->tick;
    player_notice(m, player, NOTICE_FREMEN);
}

// To a tile or beside it, and it fights whoever is on the way.
static void advance(Match *m, Unit *u, int tile) {
    int32_t place;
    search_places(m, tile, &u, 1, &place);
    if (place == NOWHERE || place == u->tile)
        return;
    unit_go(m, u, place);
    u->mission = MISSION_ADVANCE;
    u->post = place;
}

// To the nearest enemy.
static void hunt(Match *m, Unit *u) {
    int32_t best = NOWHERE;
    int least = 0;
    for (int i = 0; i < m->unit_count + m->building_count; i++) {
        const bool unit = i < m->unit_count;
        const Unit *other = m->units + i;
        const Building *b = unit ? NULL : m->buildings + (i - m->unit_count);
        if (unit ? !other->id || unit_flies(other->type) || unit_inside(other) || !match_enemies(m, u->player, other->player)
                 : !b->id || !match_enemies(m, u->player, b->player))
            continue;
        const int tile = unit ? other->tile : b->tile, way = unit_goal_distance(m, u->tile, tile);
        if (best == NOWHERE || way < least)
            best = tile, least = way;
    }
    if (best != NOWHERE)
        advance(m, u, best);
}

// The next step would be onto its target; if not, on the way there.
static bool arrives(Match *m, Unit *u) {
    const int tile = target_tile(m, u, u->target);
    if (abs(tile % m->width - u->tile % m->width) <= 1 && abs(tile / m->width - u->tile / m->width) <= 1)
        return true;
    approach(m, u);
    return false;
}

static void walk_in(Match *m, Unit *u) {
    if (u->next != NOWHERE)
        return;
    if (!unit_captures(m, u, u->target)) { // gone, or somebody else of its side was first
        unit_peaceful(u);
        unit_go(m, u, NOWHERE);
        return;
    }
    if (!arrives(m, u))
        return;
    Building *b = building_of(m, u->target);
    const Target self = {TARGET_UNIT, (int32_t)(u - m->units), u->id};
    const int by = u->player, points = u->hitpoints;
    match_remove(m, u->id);
    if (!building_weak(b)) { // as in the original at most half of what it has left
        building_hurt(m, b, 2 * points < b->hitpoints / 2 ? 2 * points : b->hitpoints / 2, self);
        return;
    }
    remember_hit(m, b->player, by, b->tile);
    match_noise(m, (Noise){.kind = NOISE_CAPTURED, .player = b->player, .type = b->type, .by = by});
    build_captured(m, b, by);
}

// A saboteur goes to its target and blows itself up there.
static void sabotage(Match *m, Unit *u) {
    enum { POWER = 500 };
    if (u->mission != MISSION_ATTACK || u->next != NOWHERE)
        return;
    if (!target_open(m, u->player, u->target)) {
        unit_peaceful(u);
        unit_go(m, u, NOWHERE);
        return;
    }
    if (!arrives(m, u))
        return;
    const int tile = target_tile(m, u, u->target);
    const Target target = u->target, self = {TARGET_UNIT, (int32_t)(u - m->units), u->id};
    const int32_t x = tile % m->width * TILE + TILE / 2, y = tile / m->width * TILE + TILE / 2;
    m->shooter = u->player;
    match_remove(m, u->id);
    Building *b = building_of(m, target);
    if (b) {
        show_blast(m, BLAST_LARGE, x, y, NOBODY, 0);
        building_hurt(m, b, POWER, self);
    } else
        blast(m, BLAST_LARGE, x, y, POWER, self);
}

// A round of its flight; false when it is over.
static bool fly(Match *m, Shot *s) {
    const ShotRule *rule = shot_rules + s->type;
    if (s->fresh) {
        s->fresh = false;
        return true;
    }
    const int left = distance(s->to_x - s->x, s->to_y - s->y);
    s->old_x = s->x;
    s->old_y = s->y;
    go_along(s->heading, rule->step < left + 16 ? rule->step : left + 16, &s->x, &s->y);
    const int at = tile_of(m, s->x, s->y), way = distance(s->to_x - s->x, s->to_y - s->y);
    if (at == NOWHERE)
        return false;
    const Tile *tile = m->tiles + at;
    if (s->type == SHOT_SONIC) { // through all that is on its way, getting weaker
        const int power = s->power / 4 + 1;
        for (int i = 0; i < m->worm_count; i++)
            if (m->worms[i].there && m->worms[i].tile == at)
                worm_hurt(m, m->worms + i, power);
        if (tile->unit != NOWHERE) {
            if (m->units[tile->unit].type != UNIT_SONIC_TANK)
                unit_hurt(m, m->units + tile->unit, power, s->source);
        } else if (tile->building != NOWHERE)
            building_hurt(m, m->buildings + tile->building, power, s->source);
        else if (tile->ground == GROUND_BLOOM)
            bloom_open(m, at);
        return --s->power > 0 && s->flight-- > 0;
    }
    const BlastKind kind = rule->blast;
    if (s->type == SHOT_BULLET) {
        // It hits what is in its way, but a turret shoots over its own base.
        const int owner = tile->ground == GROUND_WALL       ? tile->owner
                          : tile->ground == GROUND_BUILDING ? m->buildings[tile->building].player
                                                            : NOBODY;
        if (tile->ground == GROUND_MOUNTAIN ||
            (owner != NOBODY && !(!match_enemies(m, s->player, owner) && s->source.kind == TARGET_BUILDING))) {
            blast(m, (kind + s->power / 10) & 3, s->x, s->y, s->power, s->source);
            return false;
        }
    }
    if (s->type == SHOT_DEATH_HAND && (s->left < way || way < HIT_NEAR)) {
        missile_lands(m, s);
        return false;
    }
    // In Classic a rocket after an aircraft goes off where that was when it left, and
    // hardly ever hits. Here it does when it gets to it.
    Unit *high = target_open(m, s->player, s->at) ? unit_of(m, s->at) : NULL;
    if (high && distance(high->x - s->x, high->y - s->y) < (rule->flight ? rule->step : TILE / 2)) {
        show_blast(m, kind, high->x, high->y, NOBODY, 0);
        unit_hurt(m, high, s->power, s->source);
        return false;
    }
    const bool after = high && s->flight;
    if (!after && (s->left < way || way < HIT_NEAR) && (!s->flight || s->type == SHOT_TURRET_ROCKET)) {
        if (s->type == SHOT_GAS_ROCKET)
            gas(m, s->x, s->y, s->player);
        else
            blast(m,
                  (s->type == SHOT_ROCKET || s->type == SHOT_TURRET_ROCKET) && tile->ground == GROUND_SAND
                      ? BLAST_SAND
                      : (kind + s->power / 20) & 3,
                  s->x, s->y, s->power, s->source);
        return false;
    }
    s->left = after ? INT32_MAX : way;
    if (s->flight) { // it steers for so long only, and may be past its target by then
        int32_t x = s->to_x, y = s->to_y;
        if (high)
            target_place(m, s->at, &x, &y);
        s->turn_to = heading_to(x - s->x, y - s->y);
        s->flight--;
    }
    return true;
}

static void unit_kill_self(Match *m, Unit *u) { unit_kill(m, u, false, NOBODY); }

// An aircraft that was shot down hits the ground, and who is there.
static void come_down(Match *m, Unit *u) {
    const Unit was = *u;
    match_remove(m, was.id);
    if (m->tiles[was.tile].building == NOWHERE)
        show_blast(m, BLAST_FALLEN, was.x, was.y, was.home, was.type);
    blast(m, BLAST_AIRCRAFT, was.x, was.y, unit_rules[was.type].hitpoints, (Target){0});
}

static void turn_by(uint8_t *heading, uint8_t wanted, int most) {
    const int way = (int8_t)(wanted - *heading);
    *heading = (uint8_t)(*heading + (way > most ? most : way < -most ? -most : way));
}

void fight_tick(Match *m) {
    for (int i = 0; i < m->unit_count; i++) {
        Unit *u = m->units + i;
        if (!u->id)
            continue;
        u->reload -= u->reload > 0;
        if (unit_rules[u->type].turret)
            turn_by(&u->aim, u->aim_to, unit_rules[u->type].turn_rate);
        else
            u->aim = u->facing;
        if (u->deviation && m->tick % TICKS == 0)
            unit_recover(m, u, 1);
        if (u->fuse && !--u->fuse)
            (unit_flies(u->type) ? come_down : unit_kill_self)(m, u);
    }
    if (m->tick % ROUND == 0)
        for (int i = 0; i < m->shot_count;) {
            // By value: what it does can make others that need more room.
            Shot s = m->shots[i];
            m->shooter = s.player;
            if (fly(m, &s))
                m->shots[i++] = s;
            else {
                m->shot_count--;
                memmove(m->shots + i, m->shots + i + 1, (m->shot_count - i) * sizeof *m->shots);
            }
        }
    if (m->tick % TURN_ROUND == 0)
        for (int i = 0; i < m->shot_count; i++) {
            const int rate = shot_rules[m->shots[i].type].turn_rate;
            turn_by(&m->shots[i].heading, m->shots[i].turn_to, (m->shots[i].at.kind && rate && rate < HIGH_TURN ? HIGH_TURN : rate) * 4);
        }
    if (m->tick % TICKS == 0) {
        int left = 0;
        for (int i = 0; i < m->blast_count; i++)
            if (m->tick - m->blasts[i].tick <= BLAST_TIME)
                m->blasts[left++] = m->blasts[i];
        m->blast_count = left;
    }
}
