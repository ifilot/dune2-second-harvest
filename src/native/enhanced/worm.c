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
    PATIENCE = 4 * 60 * TICKS,  // since the last one: then it goes
    AWAY = 6 * 60 * TICKS,      // until the next one comes, at least; and at most twice that
    AGAIN = 10 * TICKS,         // when there was no place for it
    FROM_BUILDINGS = 12, FROM_UNITS = 8, // tiles, where one comes up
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

// Somewhere in the sand, not beside anybody.
static void come(Match *m, Worm *w) {
    enum { TRIES = 20 };
    for (int tries = 0; tries < TRIES; tries++) {
        const int tile = (int)(match_random(m) % (uint32_t)(m->width * m->height));
        bool good = worm_ground(m->tiles[tile].ground);
        for (int i = 0; i < m->building_count && good; i++)
            good = !m->buildings[i].id || unit_goal_distance(m, m->buildings[i].tile, tile) > FROM_BUILDINGS;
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

static bool in_the_sand(const Match *m, const Unit *u) {
    return u->id && !unit_flies(u->type) && !unit_inside(u) && worm_ground(m->tiles[u->tile].ground);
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
    for (int i = 0; i < m->unit_count; i++) {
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
    } else if (count > 1 && (w->goal == NOWHERE || search_sand_way(m, w->goal) < 0)) // not too near
        w->goal = search_sand_tile(m, count / 2 + (int)(match_random(m) % (uint32_t)(count - count / 2)));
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
