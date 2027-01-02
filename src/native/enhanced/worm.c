// Sandworms: they belong to nobody, live in the sand and swallow whoever stands or
// drives on it. What they like best, how fast they are, what they stand and when they
// have had enough is as in Classic 1.0.7 (prey_score and unit_damage in
// src/dune2-v107/game/unit.c, vm_fire in unitscr.c, and the script of the worm).
// There a worm knows of everybody on the whole map that the player has seen, and one
// that is gone does not come back. Here it notices who is near, whoever that is, and
// after some minutes another one comes, because a match has no end by itself.
#include "match.h"
#include <stdlib.h>

enum {
    DECISION = 5,
    TILES_EACH = 2048,          // of the map, for one worm: 2 on 64 by 64, as in Classic
    NOTICES = 20,               // so many tiles of way over sand
    REACH = TILE / 2,           // so close it swallows
    REST = TICKS,               // after that
    WAIT = 5 * TICKS,           // where it came to without prey
    FULL = 60 * TICKS,          // and so long it goes for nobody, but back to the middle
    PATIENCE = 4 * 60 * TICKS,  // since the last one: then it goes
    AWAY = 6 * 60 * TICKS,      // until the next one comes, at least; and at most twice that
    AGAIN = 10 * TICKS,         // when there was no place for it
    FROM_BUILDINGS = 24,        // tiles, where one comes up and goes without prey: farther than it notices
    FROM_UNITS = 12,            // where it comes up: farther than a harvester feels it
    ROOM = 150,                 // tiles of sand around it, at least
};

bool worm_ground(Ground ground) { return ground_rules[ground].spice || ground == GROUND_BLOOM; }

static int distance(int32_t dx, int32_t dy) {
    dx = abs(dx);
    dy = abs(dy);
    return dx > dy ? dx + dy / 2 : dy + dx / 2;
}

static int32_t middle_x(const Match *m, int tile) { return tile % m->width * TILE + TILE / 2; }
static int32_t middle_y(const Match *m, int tile) { return tile / m->width * TILE + TILE / 2; }

static void go_away(Match *m, Worm *w) {
    *w = (Worm){.id = w->id, .rest = AWAY + (int32_t)(match_random(m) % AWAY)};
}

void worms_begin(Match *m) {
    const int tiles = m->width * m->height;
    m->worm_count = tiles > TILES_EACH ? tiles / TILES_EACH : 1;
    m->worms = match_room(NULL, m->worm_count, sizeof *m->worms);
    for (int i = 0; i < m->worm_count; i++)
        m->worms[i].rest = (int32_t)(m->peace + match_random(m) % AWAY);
}

static bool far_from_buildings(const Match *m, int tile) {
    for (int i = 0; i < m->building_count; i++)
        if (m->buildings[i].id && unit_goal_distance(m, m->buildings[i].tile, tile) <= FROM_BUILDINGS)
            return false;
    return true;
}

// Somewhere in the sand, in the middle of the map when there is a place, and not
// near anybody.
static void come(Match *m, Worm *w) {
    enum { TRIES = 40, IN_THE_MIDDLE = 30 };
    for (int tries = 0; tries < TRIES; tries++) {
        const bool middle = tries < IN_THE_MIDDLE; // half as wide and half as high as the map
        const uint32_t width = (uint32_t)(middle ? m->width / 2 : m->width), height = (uint32_t)(middle ? m->height / 2 : m->height);
        const int x0 = middle ? m->width / 4 : 0, y0 = middle ? m->height / 4 : 0;
        const int column = x0 + (int)(match_random(m) % width), row = y0 + (int)(match_random(m) % height);
        const int tile = row * m->width + column;
        bool good = worm_ground(m->tiles[tile].ground) && far_from_buildings(m, tile);
        for (int i = 0; i < m->unit_count && good; i++)
            good = !m->units[i].id || unit_goal_distance(m, m->units[i].tile, tile) > FROM_UNITS;
        if (!good || search_sand(m, tile, NOTICES) < ROOM)
            continue;
        const int32_t x = middle_x(m, tile), y = middle_y(m, tile);
        *w = (Worm){.id = w->id + 1, .there = true, .hitpoints = WORM_POINTS, .hunger = WORM_PREY, .x = x, .y = y,
                    .old_x = x, .old_y = y, .tile = tile, .next = NOWHERE, .goal = NOWHERE, .behind = {tile, tile},
                    .patience = PATIENCE};
        return;
    }
    w->rest = AGAIN;
}

// Where one without prey goes, out of the sand that was just searched: not too near to
// where it is, and not to a base.
static int32_t stroll(Match *m, int count) {
    enum { TRIES = 8 };
    int32_t best = NOWHERE;
    int least = 0;
    for (int i = 0; i < TRIES; i++) {
        const int32_t tile = search_sand_tile(m, count / 2 + (int)(match_random(m) % (uint32_t)(count - count / 2)));
        if (far_from_buildings(m, tile))
            return tile;
        const int way = unit_goal_distance(m, tile, m->height / 2 * m->width + m->width / 2);
        if (best == NOWHERE || way < least)
            best = tile, least = way;
    }
    return best;
}

// Somebody it can go for. Fremen know how to walk in the desert.
static bool in_the_sand(const Match *m, const Unit *u) {
    return u->id && !u->wild && !unit_flies(u->type) && !unit_inside(u) && worm_ground(m->tiles[u->tile].ground);
}

// What somebody so many tiles away is worth to it.
static int worth(const Unit *u, int way) {
    const Movement movement = unit_rules[u->type].movement;
    int worth = movement == MOVE_FOOT ? 100 : movement == MOVE_WHEELED ? 5000 : 1000;
    if (u->next != NOWHERE || u->reload) // it hears who drives or shoots
        worth *= 4;
    if (way)
        worth /= way;
    return way < 2 ? 2 * worth : worth;
}

// Where somebody will be when it gets there.
static int ahead(const Match *m, const Unit *u) {
    return u->next != NOWHERE && worm_ground(m->tiles[u->next].ground) ? u->next : u->tile;
}

void worm_warn(Match *m, const Unit *u) {
    m->players[u->player].hit = u->tile;
    m->players[u->player].hit_tick = m->tick;
    match_noise(m, (Noise){.kind = NOISE_WORM, .player = u->player, .by = NOBODY, .x = u->x, .y = u->y});
}

static void swallow(Match *m, Worm *w, const Unit *u) {
    m->players[u->player].hit = u->tile;
    m->players[u->player].hit_tick = m->tick;
    match_lost(m, (Noise){.kind = NOISE_UNIT_LOST, .player = u->player, .type = u->type, .by = NOBODY, .wild = u->wild});
    match_remove(m, u->id);
    show_blast(m, BLAST_SWALLOW, w->x, w->y, NOBODY, 0);
    w->prey = 0;
    w->rest = REST;
    w->patience = PATIENCE;
    w->full = FULL;
    w->goal = NOWHERE;
    if (!--w->hunger)
        go_away(m, w);
}

// After each step it looks again who is best.
static void decide(Match *m, Worm *w) {
    const Unit *prey = match_unit(m, w->prey);
    if (prey && in_the_sand(m, prey) && distance(prey->x - w->x, prey->y - w->y) <= REACH) {
        swallow(m, w, prey);
        return;
    }
    if (w->next != NOWHERE)
        return;
    const int count = search_sand(m, w->tile, NOTICES);
    int most = 0;
    prey = NULL;
    for (int i = 0; i < m->unit_count && !w->full; i++) {
        const Unit *u = m->units + i;
        const int way = in_the_sand(m, u) ? search_sand_way(m, ahead(m, u)) : -1;
        if (way >= 0 && worth(u, way) > most)
            prey = u, most = worth(u, way);
    }
    if (prey) {
        // Harvesters feel it themselves (harvest.c); of the others when it can be seen.
        if (w->prey != prey->id && prey->type != UNIT_HARVESTER && tile_watched(m, prey->player, w->tile))
            worm_warn(m, prey);
        w->goal = ahead(m, prey);
    } else if (w->goal == w->tile) {
        w->goal = NOWHERE;
        w->rest = WAIT;
    } else if (count > 1 && (w->goal == NOWHERE || search_sand_way(m, w->goal) < 0))
        w->goal = stroll(m, count);
    w->prey = prey ? prey->id : 0;
    if (w->goal == NOWHERE || w->goal == w->tile)
        return;
    w->next = search_sand_step(m, w->tile, w->goal);
    w->elapsed = 0;
    w->duration = speed_time((WORM_SPEED * WORM_GROUND + 128) / 256,
                             w->next % m->width != w->tile % m->width && w->next / m->width != w->tile / m->width);
}

static void move(const Match *m, Worm *w) {
    w->old_x = w->x;
    w->old_y = w->y;
    if (w->next == NOWHERE)
        return;
    w->elapsed++;
    const int32_t x = middle_x(m, w->tile), y = middle_y(m, w->tile);
    w->x = x + (middle_x(m, w->next) - x) * w->elapsed / w->duration;
    w->y = y + (middle_y(m, w->next) - y) * w->elapsed / w->duration;
    if (w->elapsed < w->duration)
        return;
    w->behind[1] = w->behind[0];
    w->behind[0] = w->tile;
    w->tile = w->next;
    w->next = NOWHERE;
    w->elapsed = w->duration = 0;
}

void worm_hurt(Match *m, Worm *w, int power) {
    w->hitpoints -= power;
    if (2 * w->hitpoints < WORM_POINTS)
        go_away(m, w);
}

void worms_tick(Match *m) {
    for (int i = 0; i < m->worm_count; i++) {
        Worm *w = m->worms + i;
        if (w->there)
            move(m, w);
        w->full -= w->full > 0;
        if (w->rest) {
            w->rest--;
            continue;
        }
        if (!w->there)
            come(m, w);
        else if (!--w->patience)
            go_away(m, w);
        else if (m->tick % DECISION == 0)
            decide(m, w);
    }
}
