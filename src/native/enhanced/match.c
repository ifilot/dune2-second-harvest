#include "match.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { DECISION = 5 }; // ticks between two rounds of decisions, as in the original

_Noreturn void match_fail(const char *what) {
    fprintf(stderr, "Enhanced: %s\n", what);
    abort();
}

void *match_room(void *old, size_t count, size_t size) {
    void *room = old ? realloc(old, count * size) : calloc(count ? count : 1, size);
    if (!room)
        match_fail("not enough memory");
    return room;
}

Match *match_new(const MatchSetup *setup) {
    const int width = setup->width, height = setup->height;
    if (width < MAP_LEAST || height < MAP_LEAST || width % 4 || height % 4 ||
        width > INT32_MAX / TILE / 2 || height > INT32_MAX / 4 / width || setup->player_count > PLAYERS_MOST)
        return NULL;
    Match *m = match_room(NULL, 1, sizeof *m);
    m->width = width;
    m->height = height;
    m->random = setup->seed ? setup->seed : 1;
    m->tiles = match_room(NULL, (size_t)width * height, sizeof *m->tiles);
    if (setup->land)
        terrain_lay(m, setup->land);
    else
        terrain_generate(m, setup->seed, setup->starts, setup->starts ? setup->player_count : 0);
    for (int i = 0; i < width * height; i++) {
        m->tiles[i].unit = m->tiles[i].building = NOWHERE;
        m->tiles[i].owner = NOBODY;
    }
    m->player_count = setup->player_count;
    m->players = match_room(NULL, setup->player_count, sizeof *m->players);
    for (int i = 0; i < m->player_count; i++)
        m->players[i] = (Player){.house = setup->houses[i],
                                 .credits = setup->credits,
                                 .start_credits = setup->credits,
                                 .hit = NOWHERE};
    for (int i = 0; i < m->player_count; i++)
        for (int k = 0; k < m->player_count; k++)
            if (i == k || (setup->teams && setup->teams[i] == setup->teams[k]))
                m->players[i].allies |= (uint16_t)(1u << k);
    m->search = search_new(m);
    m->peace = setup->peace;
    market_open(m, setup->seed);
    m->spice = setup->new_spice ? terrain_spice(m) / 2 : 0;
    return m;
}

void match_free(Match *m) {
    if (!m)
        return;
    for (int i = 0; i < m->unit_count; i++)
        free(m->units[i].path);
    for (int i = 0; i < m->building_count; i++)
        free(m->buildings[i].queue), free(m->buildings[i].prices);
    free(m->buildings);
    free(m->players);
    search_free(m->search);
    free(m->shots);
    free(m->worms);
    free(m->blasts);
    free(m->units);
    free(m->tiles);
    free(m);
}

void match_noise(Match *m, Noise noise) {
    noise.tick = m->tick;
    m->noises[m->noise_count++ % NOISES] = noise;
}

void match_lost(Match *m, Noise noise) {
    const bool building = noise.kind == NOISE_BUILDING_LOST;
    const int worth = building ? building_rules[noise.type].cost / 100 : 0;
    match_noise(m, noise);
    if (!noise.wild) { // the Fremen are not its own
        Tally *t = &m->players[noise.player].tally;
        ++*(building ? &t->buildings_lost : &t->units_lost);
        t->worth -= worth;
    }
    if (noise.by == NOBODY || !match_enemies(m, noise.player, noise.by))
        return;
    Tally *t = &m->players[noise.by].tally;
    ++*(building ? &t->buildings : &t->units);
    t->worth += worth;
}

uint32_t match_random(Match *m) {
    m->random ^= m->random << 13;
    m->random ^= m->random >> 17;
    m->random ^= m->random << 5;
    return m->random >> 8;
}

bool tile_seen(const Match *m, int player, int tile) { return !m->fog || m->tiles[tile].seen >> player & 1; }

bool tile_watched(const Match *m, int player, int tile) {
    return m->fog && m->fades ? m->tiles[tile].watched >> player & 1 : tile_seen(m, player, tile);
}

bool building_seen(const Match *m, int player, const Building *b) {
    if (m->fog && m->fades)
        return b->known >> player & 1;
    const BuildingRule *rule = building_rules + b->type;
    for (int i = 0; i < rule->width * rule->height; i++)
        if (tile_seen(m, player, b->tile + i / rule->width * m->width + i % rule->width))
            return true;
    return false;
}

// It uncovers as far as sees, and watches what is uncovered as far as watches.
static void look(Match *m, int player, int tile, int sees, int watches) {
    const int tiles_far = sees > watches ? sees : watches;
    const uint16_t bits = player < 0 ? 0 : m->players[player].allies; // who sees it: all of its team
    const int x = tile % m->width, y = tile / m->width;
    for (int j = y - tiles_far; j <= y + tiles_far; j++)
        for (int i = x - tiles_far; i <= x + tiles_far; i++) {
            if (i < 0 || j < 0 || i >= m->width || j >= m->height)
                continue;
            Tile *t = m->tiles + j * m->width + i;
            const int way = unit_goal_distance(m, tile, j * m->width + i);
            if (way <= sees)
                t->seen |= bits;
            if (way > watches || !(t->seen & bits))
                continue;
            t->watched |= bits;
            if (t->building != NOWHERE)
                m->buildings[t->building].known |= bits;
        }
}

// Without fog too, so that it can begin at any time.
void match_see(Match *m, int player, int tile, int tiles_far) { look(m, player, tile, tiles_far, tiles_far); }

// A carryall sees nothing. Whoever shoots farther than they see watches as far as that:
// soldiers see one tile far in Classic, where what was seen once stays visible.
void unit_sees(Match *m, const Unit *u) {
    const int sight = unit_rules[u->type].sight, range = unit_flies(u->type) ? 0 : unit_rules[u->type].weapon.range;
    if (sight)
        look(m, u->player, u->tile, sight, sight > range ? sight : range);
}

void match_watch(Match *m) {
    for (int i = 0; i < m->width * m->height; i++)
        m->tiles[i].watched = 0;
    for (int i = 0; i < m->unit_count; i++)
        if (m->units[i].id && !unit_inside(m->units + i))
            unit_sees(m, m->units + i);
    for (int i = 0; i < m->building_count; i++) {
        const Building *b = m->buildings + i;
        const BuildingRule *rule = building_rules + b->type;
        const int far = rule->sight > rule->weapon.range ? rule->sight : rule->weapon.range;
        for (int k = 0; b->id && k < rule->width * rule->height; k++)
            look(m, b->player, b->tile + k / rule->width * m->width + k % rule->width, rule->sight, far);
    }
}

Unit *match_unit(const Match *m, UnitId id) {
    // The slot is not in the id; the units of an order are few.
    for (int i = 0; id && i < m->unit_count; i++)
        if (m->units[i].id == id)
            return m->units + i;
    return NULL;
}

Unit *match_unit_new(Match *m, UnitType type, int player, int tile, uint8_t facing) {
    int slot = 0;
    while (slot < m->unit_count && m->units[slot].id) slot++;
    if (slot == m->unit_count) {
        if (slot == m->unit_room) {
            m->unit_room = slot ? 2 * slot : 64;
            m->units = match_room(m->units, m->unit_room, sizeof *m->units);
        }
        m->unit_count++;
    }
    const int32_t x = tile % m->width * TILE + TILE / 2, y = tile / m->width * TILE + TILE / 2;
    m->units[slot] = (Unit){.id = ++m->unit_number,
                            .type = type,
                            .player = player,
                            .hitpoints = unit_rules[type].hitpoints,
                            .x = x,
                            .y = y,
                            .old_x = x,
                            .old_y = y,
                            .facing = facing,
                            .turn_from = facing,
                            .turn_to = facing,
                            .aim = facing,
                            .aim_to = facing,
                            .home = player,
                            .post = NOWHERE,
                            .tile = tile,
                            .next = NOWHERE,
                            .field = NOWHERE,
                            .goal = NOWHERE};
    return m->units + slot;
}

UnitId match_place(Match *m, UnitType type, int player, int x, int y, uint8_t facing) {
    if (x < 0 || y < 0 || x >= m->width || y >= m->height || (unsigned)type >= UNIT_TYPES)
        return 0;
    const int tile = y * m->width + x;
    if (!can_enter(m, type, tile) || (m->tiles[tile].unit != NOWHERE && !unit_flies(type)))
        return 0;
    Unit *u = match_unit_new(m, type, player, tile, facing);
    if (!unit_flies(type))
        m->tiles[tile].unit = (int32_t)(u - m->units);
    unit_sees(m, u);
    return u->id;
}

void match_remove(Match *m, UnitId id) {
    Unit *u = match_unit(m, id);
    if (!u)
        return;
    // One in a refinery has no tile, and one on its way into it only the first.
    const int slot = (int)(u - m->units);
    if (m->tiles[u->tile].unit == slot)
        m->tiles[u->tile].unit = NOWHERE;
    if (u->next != NOWHERE && m->tiles[u->next].unit == slot)
        m->tiles[u->next].unit = NOWHERE;
    // Somebody on foot who was lucky.
    const Unit *under = match_unit(m, u->crushes);
    if (under && u->next != NOWHERE && (under->tile == u->next || under->next == u->next))
        m->tiles[u->next].unit = (int32_t)(under - m->units);
    free(u->path);
    *u = (Unit){0};
}

// Who is sent to work where it goes: harvesters, and damaged units to a repair
// facility. True when that is not to go there.
static bool sent_to_work(Match *m, Unit *u, int32_t goal) {
    if (u->work == WORK_ENTER || unit_inside(u))
        return false;
    const Tile *tile = m->tiles + goal;
    const Building *b = tile->building == NOWHERE ? NULL : m->buildings + tile->building;
    if (b && can_mend(m, u, b)) {
        unit_peaceful(u);
        u->work = WORK_RETURN;
        u->dock = b->id;
        unit_go(m, u, NOWHERE);
        return true;
    }
    if (u->type != UNIT_HARVESTER)
        return false;
    u->dock = 0;
    u->work = has_spice(m, goal) ? WORK_HARVEST : WORK_NONE;
    u->field = goal;
    if (!b || b->type != BUILDING_REFINERY || b->player != u->player)
        return false;
    u->work = WORK_RETURN;
    u->dock = b->id;
    unit_go(m, u, NOWHERE);
    return true;
}

void match_order(Match *m, const Order *order) {
    if (order->kind >= ORDER_QUEUE) {
        order_building(m, order);
        return;
    }
    const bool drives = order->kind == ORDER_MOVE || order->kind == ORDER_ADVANCE;
    if (drives && (order->tile < 0 || order->tile >= m->width * m->height))
        return;
    Unit **units = match_room(NULL, order->count, sizeof *units);
    int count = 0;
    // By slot, so that it does not matter in which order they were chosen, and
    // none twice.
    for (int slot = 0; slot < m->unit_count; slot++)
        for (int i = 0; i < order->count; i++)
            if (order->units[i] && m->units[slot].id == order->units[i] &&
                m->units[slot].player == order->player && !m->units[slot].wild) {
                Unit *u = m->units + slot;
                if (u->type == UNIT_CARRYALL || (unit_flies(u->type) && u->fuse)) // that works by itself
                    break;
                if (drives && sent_to_work(m, u, order->tile))
                    break;
                if (u->work == WORK_ENTER || unit_inside(u)) { // it comes out first
                    unit_go(m, u, drives ? order->tile : NOWHERE);
                    Unit *carryall = u->work == WORK_CARRIED ? match_unit(m, u->partner) : NULL;
                    if (carryall && drives) { // that takes it there
                        carryall->goal = NOWHERE;
                        u->dock = 0;
                    }
                    break;
                }
                if ((order->kind == ORDER_HUNT && u->type != UNIT_THOPTER) || // the others go on as they were
                    (order->kind == ORDER_CAPTURE && !unit_captures(m, u, order->target)))
                    break;
                if (order->kind != ORDER_DEPLOY && order->kind != ORDER_DESTRUCT)
                    unit_peaceful(u);
                if (order->kind != ORDER_DEPLOY && order->kind != ORDER_DESTRUCT && u->type != UNIT_HARVESTER) {
                    u->work = WORK_NONE;
                    u->dock = 0;
                }
                units[count++] = u;
                break;
            }
    if (drives) { // aircraft do not need a tile there
        Unit **flying = match_room(NULL, count, sizeof *flying);
        int left = 0, up = 0;
        for (int i = 0; i < count; i++)
            if (unit_flies(units[i]->type))
                flying[up++] = units[i];
            else
                units[left++] = units[i];
        aircraft_go(m, flying, up, order->tile, order->kind == ORDER_ADVANCE);
        free(flying);
        count = left;
    }
    if (drives && count) {
        int32_t *places = match_room(NULL, count, sizeof *places);
        search_places(m, order->tile, units, count, places);
        for (int i = 0; i < count; i++)
            unit_go(m, units[i], places[i] == units[i]->tile && units[i]->next == NOWHERE ? NOWHERE
                                                                                         : places[i]);
        for (int i = 0; i < count && order->kind == ORDER_ADVANCE; i++)
            if (unit_rules[units[i]->type].weapon.shot && units[i]->goal != NOWHERE) {
                units[i]->mission = MISSION_ADVANCE;
                units[i]->post = units[i]->goal;
            }
        free(places);
    } else if (order->kind == ORDER_STOP)
        for (int i = 0; i < count; i++) {
            units[i]->work = WORK_NONE;
            unit_go(m, units[i], NOWHERE);
        }
    else if (order->kind == ORDER_ATTACK) {
        for (int i = 0; i < count; i++)
            unit_attack(m, units[i], order->target);
    } else if (order->kind == ORDER_CAPTURE) {
        for (int i = 0; i < count; i++)
            unit_capture(m, units[i], order->target);
    } else if (order->kind == ORDER_DESTRUCT) {
        for (int i = 0; i < count; i++)
            if (units[i]->type == UNIT_DEVASTATOR && !units[i]->fuse)
                units[i]->fuse = TICKS;
    } else if (order->kind == ORDER_HUNT) {
        for (int i = 0; i < count; i++) {
            unit_go(m, units[i], NOWHERE);
            units[i]->mission = MISSION_HUNT;
        }
    } else if (order->kind == ORDER_DEPLOY)
        for (int i = 0; i < count; i++)
            order_deploy(m, units[i]);
    free(units);
}

// Whoever sees an enemy saboteur is told, once for each of them.
static void saboteurs_seen(Match *m) {
    for (int i = 0; i < m->unit_count; i++) {
        Unit *u = m->units + i;
        if (!u->id || u->type != UNIT_SABOTEUR || unit_inside(u))
            continue;
        for (int k = 0; k < m->player_count; k++) {
            if (u->warned >> k & 1 || !match_enemies(m, k, u->player) || !tile_watched(m, k, u->tile))
                continue;
            u->warned |= (uint16_t)(1u << k);
            m->players[k].hit = u->tile;
            m->players[k].hit_tick = m->tick;
            player_notice(m, k, NOTICE_SABOTEUR);
        }
    }
}

void match_tick(Match *m) {
    m->tick++;
    for (int i = 0; i < m->unit_count; i++)
        if (m->units[i].id)
            (unit_flies(m->units[i].type) ? fly_unit : move_unit)(m, m->units + i);
    worms_tick(m);
    if (m->worm_count && m->tick % LOOK_TIME == 0)
        harvest_alarms(m);
    fight_tick(m);
    if (m->tick % WORK_TIME == 0)
        build_work(m);
    if (m->tick % WEAR_TIME == 0)
        build_wear(m);
    if (m->tick % TICKS == 0)
        build_second(m);
    if (m->tick % STOCK_TIME == 0)
        build_stock(m);
    if (m->tick % HARVESTER_TIME == 0)
        build_harvesters(m);
    if (m->tick % SPICE_TIME == 0)
        terrain_new_bloom(m);
    if (m->fades && m->tick % LOOK_TIME == 0)
        match_watch(m);
    if (m->tick % LOOK_TIME == 0)
        saboteurs_seen(m);
    // Steps and turns take a multiple of this, so nobody waits for it.
    if (m->tick % DECISION)
        return;
    search_round(m);
    build_round(m);
    for (int i = 0; i < m->building_count; i++)
        if (m->buildings[i].id)
            fight_building(m, m->buildings + i);
    if (!m->unit_count)
        return;
    // Not always the same one first: the search for ways has only so much time.
    m->decided = (m->decided + 1) % m->unit_count;
    for (int i = 0; i < m->unit_count; i++) {
        Unit *u = m->units + (m->decided + i) % m->unit_count;
        if (!u->id)
            continue;
        if (unit_flies(u->type)) {
            decide_aircraft(m, u);
            continue;
        }
        fight_unit(m, u);
        if (!u->id)
            continue;
        if (u->work && u->goal == NOWHERE)
            harvest_unit(m, u);
        else if (!unit_inside(u))
            decide_unit(m, u);
    }
}

static void add(uint64_t *sum, int64_t value) {
    for (int i = 0; i < 8; i++)
        *sum = (*sum ^ (value >> 8 * i & 255)) * 0x100000001b3u;
}

uint64_t match_sum(const Match *m) {
    uint64_t sum = 0xcbf29ce484222325u;
    add(&sum, m->width);
    add(&sum, m->height);
    add(&sum, m->tick);
    add(&sum, m->random);
    add(&sum, m->unit_number);
    add(&sum, m->building_number);
    add(&sum, m->decided);
    add(&sum, m->peace);
    add(&sum, m->spice);
    add(&sum, m->market);
    add(&sum, m->fog);
    add(&sum, m->fades);
    for (int i = 0; i < UNIT_TYPES; i++)
        add(&sum, m->stock[i]);
    for (int i = 0; i < m->worm_count; i++) {
        const Worm *w = m->worms + i;
        const int64_t values[] = {w->id, w->there, w->hitpoints, w->hunger, w->x, w->y, w->tile, w->next, w->goal,
                                  w->elapsed, w->duration, w->rest, w->patience, w->full, w->prey};
        for (size_t k = 0; k < sizeof values / sizeof *values; k++)
            add(&sum, values[k]);
    }
    for (int i = 0; i < m->shot_count; i++) {
        const Shot *s = m->shots + i;
        const int64_t values[] = {s->type,  s->player,  s->x,       s->y,           s->to_x,        s->to_y, s->left,
                                  s->flight, s->power,  s->heading, s->turn_to,     s->source.kind, s->source.slot,
                                  s->source.id, s->fresh, s->at.kind, s->at.slot, s->at.id};
        for (size_t k = 0; k < sizeof values / sizeof *values; k++)
            add(&sum, values[k]);
    }
    for (int i = 0; i < m->width * m->height; i++) {
        const Tile *t = m->tiles + i;
        add(&sum, (int64_t)t->unit * 65536 + t->ground * 256 + t->image);
        add(&sum, t->watched * 65536 + t->seen);
        if (t->building != NOWHERE || t->owner != NOBODY)
            add(&sum, (int64_t)t->building * 65536 + t->owner);
    }
    for (int i = 0; i < m->player_count; i++) {
        const Player *p = m->players + i;
        const int64_t values[] = {p->house, p->allies, p->credits, p->start_credits, p->storage,
                                  p->power_made, p->power_used, p->built};
        for (size_t k = 0; k < sizeof values / sizeof *values; k++)
            add(&sum, values[k]);
    }
    for (int i = 0; i < m->building_count; i++) {
        const Building *b = m->buildings + i;
        const int64_t values[] = {b->id,       b->type,     b->player, b->hitpoints, b->tile,
                                  b->level,    b->upgrading, b->repairing, b->upgrade, b->queue_count,
                                  b->repeat,   b->ready,    b->waiting, b->progress, b->paid,
                                  b->rest,     b->rally,    b->inside, b->pause, b->aim, b->reload, b->bare,
                                  b->landed,   b->due, b->known, b->maker, b->shut, b->state, b->state_tick};
        for (size_t k = 0; k < sizeof values / sizeof *values; k++)
            add(&sum, values[k]);
        for (int k = 0; k < b->queue_count; k++)
            add(&sum, b->queue[k]), add(&sum, b->prices[k]);
    }
    for (int i = 0; i < m->unit_count; i++) {
        const Unit *u = m->units + i;
        const int64_t values[] = {u->id,       u->type,     u->player,     u->hitpoints, u->x,
                                  u->y,        u->facing,   u->turn_from,  u->turn_to,   u->elapsed,
                                  u->duration, u->tile,     u->next,       u->goal,      u->path_count,
                                  u->path_known, u->waited,   u->work,       u->load,      u->field,
                                  u->dock, u->mission,  u->target.kind, u->target.slot, u->target.id,
                                  u->post,     u->halted,   u->aim,        u->aim_to,    u->reload,
                                  u->second,   u->crushes,  u->deviation,  u->home,      u->fuse,
                                  u->helps,    u->pause,    u->wild,       u->visits,     u->partner,   u->away,
                                  u->alarm};
        for (size_t k = 0; k < sizeof values / sizeof *values; k++)
            add(&sum, values[k]);
        for (int k = 0; k < u->path_count; k++)
            add(&sum, u->path[k]);
    }
    return sum;
}
