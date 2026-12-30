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
        width > INT32_MAX / TILE / 2 || height > INT32_MAX / 4 / width)
        return NULL;
    Match *m = match_room(NULL, 1, sizeof *m);
    m->width = width;
    m->height = height;
    m->random = setup->seed ? setup->seed : 1;
    m->tiles = match_room(NULL, (size_t)width * height, sizeof *m->tiles);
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
    free(m->blasts);
    free(m->units);
    free(m->tiles);
    free(m);
}

void match_noise(Match *m, Noise noise) {
    noise.tick = m->tick;
    m->noises[m->noise_count++ % NOISES] = noise;
}

uint32_t match_random(Match *m) {
    m->random ^= m->random << 13;
    m->random ^= m->random >> 17;
    m->random ^= m->random << 5;
    return m->random >> 8;
}

Unit *match_unit(const Match *m, UnitId id) {
    // The slot is not in the id; the units of an order are few.
    for (int i = 0; id && i < m->unit_count; i++)
        if (m->units[i].id == id)
            return m->units + i;
    return NULL;
}

UnitId match_place(Match *m, UnitType type, int player, int x, int y, uint8_t facing) {
    if (x < 0 || y < 0 || x >= m->width || y >= m->height || (unsigned)type >= UNIT_TYPES)
        return 0;
    const int tile = y * m->width + x;
    if (!can_enter(m, type, tile) || m->tiles[tile].unit != NOWHERE)
        return 0;
    int slot = 0;
    while (slot < m->unit_count && m->units[slot].id) slot++;
    if (slot == m->unit_count) {
        if (slot == m->unit_room) {
            m->unit_room = slot ? 2 * slot : 64;
            m->units = match_room(m->units, m->unit_room, sizeof *m->units);
        }
        m->unit_count++;
    }
    m->units[slot] = (Unit){.id = ++m->unit_number,
                            .type = type,
                            .player = player,
                            .hitpoints = unit_rules[type].hitpoints,
                            .x = x * TILE + TILE / 2,
                            .y = y * TILE + TILE / 2,
                            .old_x = x * TILE + TILE / 2,
                            .old_y = y * TILE + TILE / 2,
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
    m->tiles[tile].unit = slot;
    return m->units[slot].id;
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
                if (drives && sent_to_work(m, u, order->tile))
                    break;
                if (u->work == WORK_ENTER || unit_inside(u)) { // it comes out first
                    unit_go(m, u, drives ? order->tile : NOWHERE);
                    break;
                }
                if (order->kind != ORDER_DEPLOY && order->kind != ORDER_DESTRUCT)
                    unit_peaceful(u);
                if (order->kind != ORDER_DEPLOY && order->kind != ORDER_DESTRUCT && u->type != UNIT_HARVESTER) {
                    u->work = WORK_NONE;
                    u->dock = 0;
                }
                units[count++] = u;
                break;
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
    } else if (order->kind == ORDER_DESTRUCT) {
        for (int i = 0; i < count; i++)
            if (units[i]->type == UNIT_DEVASTATOR && !units[i]->fuse)
                units[i]->fuse = TICKS;
    } else if (order->kind == ORDER_DEPLOY)
        for (int i = 0; i < count; i++)
            order_deploy(m, units[i]);
    free(units);
}

void match_tick(Match *m) {
    m->tick++;
    for (int i = 0; i < m->unit_count; i++)
        if (m->units[i].id)
            move_unit(m, m->units + i);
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
        if (u->id)
            fight_unit(m, u);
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
    for (int i = 0; i < UNIT_TYPES; i++)
        add(&sum, m->stock[i]);
    for (int i = 0; i < m->shot_count; i++) {
        const Shot *s = m->shots + i;
        const int64_t values[] = {s->type,  s->player,  s->x,       s->y,           s->to_x,        s->to_y, s->left,
                                  s->flight, s->power,  s->heading, s->turn_to,     s->source.kind, s->source.slot,
                                  s->source.id, s->fresh};
        for (size_t k = 0; k < sizeof values / sizeof *values; k++)
            add(&sum, values[k]);
    }
    for (int i = 0; i < m->width * m->height; i++) {
        const Tile *t = m->tiles + i;
        add(&sum, (int64_t)t->unit * 65536 + t->ground * 256 + t->image);
        if (t->building != NOWHERE || t->owner != NOBODY)
            add(&sum, (int64_t)t->building * 65536 + t->owner);
    }
    for (int i = 0; i < m->player_count; i++) {
        const Player *p = m->players + i;
        const int64_t values[] = {p->house, p->credits, p->start_credits, p->storage,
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
                                  b->landed,   b->due};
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
                                  u->helps,    u->pause,    u->wild};
        for (size_t k = 0; k < sizeof values / sizeof *values; k++)
            add(&sum, values[k]);
        for (int k = 0; k < u->path_count; k++)
            add(&sum, u->path[k]);
    }
    return sum;
}
