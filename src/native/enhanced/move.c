// How a unit drives. A step from one tile to the next and a turn take as long
// as in Classic 1.0.7 (unit_move_tick, unit_move and unit_turn in
// src/dune2-v107/game/unit.c, and the script of the units, which looks every
// CHECK ticks whether the unit is there); tests/native/enhanced/travel.c
// compares them. There a unit drives in small jumps and then stands still until
// the script looks; here it goes at an even pace all the time.
#include "match.h"

enum {
    ROUND = 3,       // ticks between two rounds of movement in Classic
    TURN_ROUND = 4,  // and of turning
    CHECK = 15,
    NEAR_TILE = 16,  // a unit this close has arrived, in 1/256 tile
    PATIENCE = 6,    // rounds of decisions before it looks for a way around
    GIVE_UP = 240,   // and before it stays where it is
};

static const int8_t step_x[8] = {0, 1, 1, 1, 0, -1, -1, -1};
static const int8_t step_y[8] = {-1, -1, 0, 1, 1, 1, 0, -1};

int tile_beside(const Match *m, int tile, int direction) {
    int x = tile % m->width + step_x[direction], y = tile / m->width + step_y[direction];
    return x < 0 || y < 0 || x >= m->width || y >= m->height ? NOWHERE : y * m->width + x;
}

static int share(int value, int of) { return (value * of + 128) >> 8; } // of 256

static int distance(int dx, int dy) {
    dx = dx < 0 ? -dx : dx;
    dy = dy < 0 ? -dy : dy;
    return dx > dy ? dx + dy / 2 : dy + dx / 2;
}

static int checked(int ticks) { return (ticks + CHECK - 1) / CHECK * CHECK; }

int step_time(UnitType type, Ground ground, bool slanting, bool weak, int load) {
    int speed = ground_rules[ground].speed[unit_rules[type].movement];
    if (weak)
        speed -= speed / 4;
    if (type == UNIT_HARVESTER)
        speed = share(speed, 255 - load);
    speed = share(unit_rules[type].speed, speed);
    return speed ? speed_time(speed, slanting) : 0;
}

int speed_time(int speed, bool slanting) {
    // In each round it goes step times 1/16 tile, but only in rate of 256
    // rounds. The rest of the division is lost, so all speeds from 16 to 31 are
    // the same.
    const int step = speed < 16 ? 1 : speed / 16, rate = speed < 16 ? speed * 16 : 255;
    int moves = 0, left = TILE, before;
    do {
        int way = distance(left, slanting ? left : 0) + 16;
        way = step * 16 < way ? step * 16 : way;
        before = distance(left, slanting ? left : 0);
        left -= ((slanting ? 90 : 127) * way + 64) >> 7; // of 128, by the table of the original
        moves++;
    } while (distance(left, slanting ? left : 0) >= NEAR_TILE &&
             distance(left, slanting ? left : 0) <= before);
    return checked((moves * 256 + rate - 1) / rate * ROUND);
}

int turn_time(UnitType type, int angle) {
    const int rate = unit_rules[type].turn_rate * 4;
    return angle ? checked((angle + rate - 1) / rate * TURN_ROUND - 1) : 0;
}

int unit_goal_distance(const Match *m, int from, int to) {
    return distance(from % m->width - to % m->width, from / m->width - to / m->width);
}

static int32_t middle_x(const Match *m, int tile) { return tile % m->width * TILE + TILE / 2; }
static int32_t middle_y(const Match *m, int tile) { return tile / m->width * TILE + TILE / 2; }

bool can_enter(const Match *m, UnitType type, int tile) {
    return tile >= 0 && tile < m->width * m->height &&
           ground_rules[m->tiles[tile].ground].speed[unit_rules[type].movement];
}

static int slot_of(const Match *m, const Unit *u) { return (int)(u - m->units); }

void move_unit(Match *m, Unit *u) {
    u->old_x = u->x;
    u->old_y = u->y;
    if (u->elapsed == u->duration)
        return;
    const bool there = ++u->elapsed == u->duration;
    if (u->next == NOWHERE) {
        const int way = (int8_t)(u->turn_to - u->turn_from);
        u->facing = (uint8_t)(u->turn_from + way * u->elapsed / u->duration);
        return;
    }
    const int32_t x = middle_x(m, u->tile), y = middle_y(m, u->tile);
    u->x = x + (middle_x(m, u->next) - x) * u->elapsed / u->duration;
    u->y = y + (middle_y(m, u->next) - y) * u->elapsed / u->duration;
    if (!there)
        return;
    if (m->tiles[u->tile].unit == slot_of(m, u))
        m->tiles[u->tile].unit = NOWHERE;
    u->tile = u->next;
    u->next = NOWHERE;
    unit_sees(m, u);
    Unit *under = match_unit(m, u->crushes);
    u->crushes = 0;
    if (under && (under->tile == u->tile || under->next == u->tile))
        unit_kill(m, under, true, u->player);
    if (m->tiles[u->tile].ground == GROUND_BLOOM)
        bloom_open(m, u->tile);
}

bool unit_turn(Unit *u, uint8_t wanted) {
    if (u->facing == wanted)
        return true;
    if (u->turn_to == wanted && u->elapsed != u->duration)
        return false; // it does already
    const int way = (int8_t)(wanted - u->facing);
    u->turn_from = u->facing;
    u->turn_to = wanted;
    u->elapsed = 0;
    u->duration = turn_time(u->type, way < 0 ? -way : way);
    return false;
}

void unit_step(Match *m, Unit *u, int next) {
    const int dx = next % m->width - u->tile % m->width, dy = next / m->width - u->tile / m->width;
    Tile *tile = m->tiles + next;
    int ground = tile->ground;
    if (ground == GROUND_BUILDING)
        ground = GROUND_SLAB; // into a refinery or a repair facility, where it is the only one on its tile
    else
        tile->unit = slot_of(m, u); // it has both tiles while it drives, so no other one takes the next
    u->next = next;
    unit_recover(m, u, 10);
    u->waited = 0;
    u->elapsed = 0;
    u->duration = step_time(u->type, ground, dx && dy, unit_rules[u->type].hitpoints / 2 > u->hitpoints,
                            u->load);
}

bool unit_inside(const Unit *u) { return u->work == WORK_UNLOAD || u->work == WORK_CARRIED; }

void unit_go(Match *m, Unit *u, int tile) {
    (void)m;
    u->goal = tile;
    u->path_known = false;
    u->path_count = 0;
    u->waited = 0;
    u->pause = 0;
}

static bool resting(const Unit *u) { return u->goal == NOWHERE && u->next == NOWHERE; }

// Somebody has to come through here: to the next free tile, if there is one.
static void make_room(Match *m, Unit *u, int asked_by) {
    for (int i = 0; i < 8; i++) {
        // Not straight on, where the other one goes, before anything else.
        static const int turns[8] = {2, 6, 1, 7, 3, 5, 0, 4};
        int tile = tile_beside(m, u->tile, (asked_by + turns[i]) % 8);
        if (tile != NOWHERE && can_enter(m, u->type, tile) && m->tiles[tile].unit == NOWHERE &&
            m->tiles[tile].ground != GROUND_BLOOM) {
            unit_go(m, u, tile);
            return;
        }
    }
}

// The tile in front belongs to another unit.
static void blocked(Match *m, Unit *u, Unit *other, int direction) {
    u->waited++;
    if (resting(other)) {
        if (u->path_count == 1) { // it has our place: another one close by
            int32_t place;
            Unit *self = u;
            search_places(m, u->goal, &self, 1, &place);
            if (place == NOWHERE || unit_goal_distance(m, place, u->goal) >=
                                        unit_goal_distance(m, u->tile, u->goal))
                unit_go(m, u, NOWHERE); // here is as good
            else
                unit_go(m, u, place);
            return;
        }
        if (u->waited % PATIENCE == 1)
            u->path_known = false; // around it
        else if (u->waited > PATIENCE && !match_enemies(m, u->player, other->player))
            make_room(m, other, direction);
    } else {
        bool against = other->next == NOWHERE && other->path_count &&
                       tile_beside(m, other->tile, other->path[other->path_count - 1]) == u->tile;
        // Of two that want each other's tile the first one goes around.
        if (against ? u < other || u->waited > PATIENCE : u->waited % PATIENCE == 0)
            u->path_known = false;
    }
    if (u->waited > GIVE_UP)
        unit_go(m, u, NOWHERE);
}

void decide_unit(Match *m, Unit *u) {
    if (u->next != NOWHERE || u->goal == NOWHERE)
        return;
    if (u->tile == u->goal) {
        unit_go(m, u, NOWHERE);
        return;
    }
    if (u->pause && u->pause--) {
        u->waited++;
        return;
    }
    if (!u->path_known || !u->path_count) {
        switch (path_find(m, u, u->waited > 0)) {
        case PATH_LATER: return;
        case PATH_NONE:
            // With others in the way there may be one later.
            if (!u->waited || ++u->waited > GIVE_UP)
                unit_go(m, u, NOWHERE);
            else
                u->pause = PATIENCE;
            return;
        case PATH_FOUND: u->path_known = true;
        }
        if (!u->path_count)
            return;
    }
    const int direction = u->path[u->path_count - 1];
    const uint8_t heading = (uint8_t)(direction * 32);
    if (!unit_turn(u, heading))
        return;
    const int next = tile_beside(m, u->tile, direction);
    if (next == NOWHERE || !can_enter(m, u->type, next)) { // the ground has changed
        u->path_known = false;
        return;
    }
    if (m->tiles[next].unit != NOWHERE) {
        Unit *other = m->units + m->tiles[next].unit;
        if (!can_crush(m, u, other)) {
            blocked(m, u, other, direction);
            return;
        }
        u->crushes = other->id;
    }
    u->path_count--; // first: the step can end foreign control, and with it the way
    unit_step(m, u, next);
}
