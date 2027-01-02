// Harvesters on their own: to the spice, back to a refinery when they are full,
// and out again; and the way of all units into a repair facility. A
// carryall takes them when there is one (air.c).
#include "match.h"
#include <stdlib.h>

enum {
    GATHER = 5,   // rounds of decisions between two times that it takes spice
    LESS = 32,    // so often on average that costs the tile some of it
    ALARM = 10,   // tiles from a worm: a harvester feels it
    QUIET = 14,   // and here it is over
    SAFE = 22,    // and here a worm does not notice who comes (worm.c)
    CROWDED = 20, // tiles that it would drive further for each one on its way to a refinery
};

static bool beside(const Match *m, const Building *b, int tile, int *onto) {
    const BuildingRule *rule = building_rules + b->type;
    const int left = b->tile % m->width, top = b->tile / m->width, x = tile % m->width, y = tile / m->width;
    const int to_x = x < left ? left : x >= left + rule->width ? left + rule->width - 1 : x;
    const int to_y = y < top ? top : y >= top + rule->height ? top + rule->height - 1 : y;
    *onto = to_y * m->width + to_x;
    return abs(x - to_x) <= 1 && abs(y - to_y) <= 1;
}

Building *refinery_for(const Match *m, const Unit *u) {
    Building *best = match_building(m, u->dock), *b;
    if (best)
        return best;
    int best_way = 0;
    for (int i = 0; i < m->building_count; i++) {
        b = m->buildings + i;
        if (!b->id || b->player != u->player || b->type != BUILDING_REFINERY)
            continue;
        int way = unit_goal_distance(m, u->tile, b->tile);
        for (int k = 0; k < m->unit_count; k++)
            way += m->units[k].id && m->units[k].dock == b->id ? CROWDED : 0;
        if (!best || way < best_way)
            best = b, best_way = way;
    }
    return best;
}

// At a repair facility only the first one comes beside it; the others wait some
// tiles away, so that whoever is in it can get out.
static bool wait_turn(Match *m, Unit *u, const Building *b) {
    enum { NEAR = 5, ASIDE = 4 };
    const int way = unit_goal_distance(m, u->tile, b->tile);
    bool first = true;
    for (int i = 0; i < m->unit_count && first; i++) {
        const Unit *other = m->units + i;
        const int its = other->id ? unit_goal_distance(m, other->tile, b->tile) : 0;
        first = !other->id || other == u || other->dock != b->id || other->work != WORK_RETURN || its > way ||
                (its == way && other > u);
    }
    if (first)
        return false;
    if (way > NEAR) {
        const int x = b->tile % m->width, y = b->tile / m->width, dx = u->tile % m->width - x, dy = u->tile / m->width - y;
        const int far = abs(dx) > abs(dy) ? abs(dx) : abs(dy);
        int32_t tile;
        search_places(m, (y + dy * ASIDE / far) * m->width + x + dx * ASIDE / far, &u, 1, &tile);
        if (tile != NOWHERE && tile != u->tile)
            unit_go(m, u, tile);
    }
    return true;
}

static void go_back(Match *m, Unit *u) {
    Building *b = match_building(m, u->dock);
    if (b && b->player != u->player)
        b = NULL;
    if (!b && u->type == UNIT_HARVESTER) {
        u->dock = 0;
        b = refinery_for(m, u);
    }
    if (!b) {
        u->dock = 0; // a harvester waits until there is one
        if (u->type != UNIT_HARVESTER)
            u->work = WORK_NONE;
        return;
    }
    u->dock = b->id;
    if (b->type == BUILDING_REPAIR && wait_turn(m, u, b))
        return;
    int onto;
    if (!beside(m, b, u->tile, &onto)) {
        int32_t tile = building_exit(m, b, u->type, u->tile, NULL);
        if (tile == NOWHERE)
            search_places(m, b->tile, &u, 1, &tile);
        if (tile != u->tile)
            unit_go(m, u, tile);
        return;
    }
    if (b->inside)
        return; // the next one
    for (int d = 0; d < 8; d++)
        if (tile_beside(m, u->tile, d) == onto && unit_turn(u, (uint8_t)(32 * d))) {
            b->inside = u->id;
            u->work = WORK_ENTER;
            unit_step(m, u, onto);
        }
}

static void gather(Match *m, Unit *u) {
    if (u->load >= FULL_LOAD) {
        u->work = WORK_RETURN;
        return;
    }
    if (has_spice(m, u->tile)) {
        u->field = u->tile;
        if (++u->waited < GATHER)
            return;
        u->waited = 0;
        u->load += match_random(m) & 1;
        if (match_random(m) % LESS)
            return;
        terrain_less_spice(m, u->tile);
    }
    int32_t tile;
    switch (search_spice(m, u, u->field, &tile)) {
    case PATH_FOUND: unit_go(m, u, tile); break;
    case PATH_NONE: u->work = u->load ? WORK_RETURN : WORK_NONE; break;
    case PATH_LATER: break;
    }
}

// Tiles to the nearest worm.
static int worm_way(const Match *m, int tile) {
    int least = INT32_MAX;
    for (int i = 0; i < m->worm_count; i++) {
        const int way = m->worms[i].there ? unit_goal_distance(m, m->worms[i].tile, tile) : INT32_MAX;
        least = way < least ? way : least;
    }
    return least;
}

// One at work in the sand feels a worm that comes near. It tells its player and calls
// for a carryall, until one is free. Once only: whoever sends it back wants it there.
void harvest_alarms(Match *m) {
    for (int i = 0; i < m->unit_count; i++) {
        Unit *u = m->units + i;
        if (!u->id || u->type != UNIT_HARVESTER)
            continue;
        const int way = unit_inside(u) ? INT32_MAX : worm_way(m, u->tile);
        if (way > QUIET)
            u->alarm = ALARM_NONE;
        if (way > ALARM || !worm_ground(m->tiles[u->tile].ground))
            continue;
        if (!u->alarm) {
            worm_warn(m, u);
            u->alarm = ALARM_TOLD;
        }
        if (u->alarm != ALARM_TOLD || u->work != WORK_HARVEST)
            continue;
        const Building *b = refinery_for(m, u);
        if (!b || !carryall_call(m, u, b->tile))
            continue;
        u->alarm = ALARM_FETCHED;
        u->work = WORK_RETURN; // on its way there it drives, as long as it is not fetched
        u->dock = b->id;
        unit_go(m, u, NOWHERE);
    }
}

// The field where it was, or when there is none the nearest; but another one when a worm is
// so near to that that it would notice whoever comes there.
int32_t harvest_field(const Match *m, const Unit *u) {
    if (u->field != NOWHERE && worm_way(m, u->field) > SAFE)
        return u->field;
    int32_t best = NOWHERE, any = NOWHERE;
    int least = 0, least_any = 0;
    for (int i = 0; i < m->width * m->height; i++) {
        if (!has_spice(m, i) || !tile_seen(m, u->player, i))
            continue;
        const int way = unit_goal_distance(m, u->tile, i);
        if (any == NOWHERE || way < least_any)
            any = i, least_any = way;
        if ((best == NOWHERE || way < least) && worm_way(m, i) > SAFE)
            best = i, least = way;
    }
    // For one without a field, NOWHERE is the nearest by the way that it has to drive.
    return best == NOWHERE || (u->field == NOWHERE && best == any) ? u->field : best;
}

void harvest_unit(Match *m, Unit *u) {
    if (u->player >= m->player_count || u->next != NOWHERE)
        return;
    if (u->work == WORK_RETURN && carryall_near(m, u))
        return;
    switch (u->work) {
    case WORK_HARVEST: gather(m, u); break;
    case WORK_RETURN: go_back(m, u); break;
    case WORK_ENTER: {
        u->work = WORK_UNLOAD;
        Building *b = match_building(m, u->dock);
        if (b)
            building_shows(m, b);
        break;
    }
    case WORK_NONE:
    case WORK_UNLOAD:
    case WORK_CARRIED: break;
    }
}
