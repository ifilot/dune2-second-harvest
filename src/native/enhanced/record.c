#include "record.h"
#include <stdlib.h>

// Seven bits in each byte, the last one below 128; the sign is the lowest bit.
int64_t record_number(Record *r, int64_t value) {
    uint64_t rest = (uint64_t)value << 1 ^ (value < 0 ? UINT64_MAX : 0);
    if (!r->reads) {
        if (r->room - r->size < 10) {
            r->room = r->room ? 2 * r->room : 65536;
            r->data = match_room(r->data, r->room, 1);
        }
        for (; rest > 127; rest >>= 7)
            r->data[r->size++] = (uint8_t)(rest | 128);
        r->data[r->size++] = (uint8_t)rest;
        return value;
    }
    rest = 0;
    for (int shift = 0; shift < 64 && !r->bad; shift += 7) {
        if (r->at == r->size)
            break;
        const uint8_t byte = r->data[r->at++];
        rest |= (uint64_t)(byte & 127) << shift;
        if (byte < 128)
            return (int64_t)(rest >> 1 ^ (rest & 1 ? UINT64_MAX : 0));
    }
    r->bad = true;
    return 0;
}

int64_t record_within(Record *r, int64_t value, int64_t least, int64_t most) {
    const int64_t found = record_number(r, value);
    if (found >= least && found <= most)
        return found;
    r->bad = true;
    return r->reads ? least : value; // what is written stays as it is
}

#define NUMBER(place) ((place) = record_number(r, (place)))
#define WITHIN(place, least, most) ((place) = record_within(r, (place), (least), (most)))
// Of a list whose parts take a byte at least: not more than there can be.
#define COUNT(place) WITHIN(place, 0, r->reads ? (int64_t)(r->size - r->at) : INT32_MAX)

// Who adds something to one of these has to write it here too.
_Static_assert(sizeof(void *) != 8 || (sizeof(Unit) == 160 && sizeof(Building) == 120 && sizeof(Shot) == 76 &&
                                       sizeof(Blast) == 24 && sizeof(Worm) == 76 && sizeof(Player) == 72 && sizeof(Tile) == 16 &&
                                       sizeof(Computer) == 160),
               "record.c does not know all of it");

static void target(Record *r, Target *t) {
    WITHIN(t->kind, TARGET_NONE, TARGET_WORM);
    WITHIN(t->slot, 0, INT32_MAX);
    NUMBER(t->id);
}

static void tile(Record *r, const Match *m, Tile *t) {
    WITHIN(t->image, 0, 80);
    WITHIN(t->ground, 0, GROUND_KINDS - 1);
    WITHIN(t->mark, 0, MARK_RUIN);
    WITHIN(t->owner, NOBODY, m->player_count - 1);
    WITHIN(t->seen, 0, (1 << m->player_count) - 1);
    WITHIN(t->watched, 0, (1 << m->player_count) - 1);
    WITHIN(t->unit, NOWHERE, m->unit_count - 1);
    WITHIN(t->building, NOWHERE, m->building_count - 1);
}

static void tally(Record *r, Tally *t) {
    NUMBER(t->spice);
    NUMBER(t->units);
    NUMBER(t->buildings);
    NUMBER(t->units_lost);
    NUMBER(t->buildings_lost);
    NUMBER(t->worth);
}

static void player(Record *r, const Match *m, Player *p) {
    WITHIN(p->house, 0, HOUSES - 1);
    WITHIN(p->allies, 1, (1 << m->player_count) - 1);
    NUMBER(p->beaten);
    NUMBER(p->credits);
    NUMBER(p->start_credits);
    NUMBER(p->storage);
    NUMBER(p->power_made);
    NUMBER(p->power_used);
    NUMBER(p->built);
    WITHIN(p->notice, NOTICE_NONE, NOTICE_SABOTEUR);
    NUMBER(p->notice_tick);
    WITHIN(p->hit, NOWHERE, m->width * m->height - 1);
    NUMBER(p->hit_tick);
    tally(r, &p->tally);
}

static void unit(Record *r, const Match *m, Unit *u) {
    const int last = m->width * m->height - 1, right = m->width * TILE - 1, bottom = m->height * TILE - 1;
    NUMBER(u->id);
    if (!u->id)
        return;
    WITHIN(u->type, 0, UNIT_TYPES - 1);
    WITHIN(u->player, 0, m->player_count - 1);
    NUMBER(u->hitpoints);
    WITHIN(u->x, 0, right);
    WITHIN(u->y, 0, bottom);
    WITHIN(u->old_x, 0, right);
    WITHIN(u->old_y, 0, bottom);
    WITHIN(u->facing, 0, 255);
    WITHIN(u->turn_from, 0, 255);
    WITHIN(u->turn_to, 0, 255);
    WITHIN(u->duration, 0, INT32_MAX);
    WITHIN(u->elapsed, 0, u->duration);
    WITHIN(u->tile, 0, last);
    WITHIN(u->next, NOWHERE, last);
    WITHIN(u->goal, NOWHERE, last);
    COUNT(u->path_count);
    if (r->reads) {
        u->path_room = u->path_count;
        u->path = u->path_count ? match_room(NULL, u->path_count, 1) : NULL;
    }
    for (int i = 0; i < u->path_count; i++)
        WITHIN(u->path[i], 0, 7);
    NUMBER(u->path_known);
    NUMBER(u->waited);
    NUMBER(u->pause);
    WITHIN(u->work, WORK_NONE, WORK_CARRIED);
    WITHIN(u->load, 0, FULL_LOAD);
    WITHIN(u->field, NOWHERE, last);
    NUMBER(u->dock);
    WITHIN(u->mission, MISSION_NONE, MISSION_CAPTURE);
    target(r, &u->target);
    WITHIN(u->post, NOWHERE, last);
    NUMBER(u->helps);
    NUMBER(u->wild);
    NUMBER(u->visits);
    NUMBER(u->halted);
    WITHIN(u->aim, 0, 255);
    WITHIN(u->aim_to, 0, 255);
    NUMBER(u->reload);
    NUMBER(u->second);
    NUMBER(u->crushes);
    NUMBER(u->deviation);
    WITHIN(u->home, 0, m->player_count - 1);
    NUMBER(u->fuse);
    NUMBER(u->partner);
    NUMBER(u->away);
    WITHIN(u->alarm, ALARM_NONE, ALARM_FETCHED);
    WITHIN(u->warned, 0, (1 << m->player_count) - 1);
}

static void building(Record *r, const Match *m, Building *b) {
    NUMBER(b->id);
    if (!b->id)
        return;
    WITHIN(b->type, 0, BUILDING_TYPES - 1);
    WITHIN(b->player, 0, m->player_count - 1);
    NUMBER(b->hitpoints);
    WITHIN(b->tile, 0, m->width * m->height - 1);
    if (b->tile % m->width + building_rules[b->type].width > m->width ||
        b->tile / m->width + building_rules[b->type].height > m->height)
        r->bad = true;
    NUMBER(b->level);
    NUMBER(b->bare);
    NUMBER(b->upgrading);
    NUMBER(b->repairing);
    NUMBER(b->upgrade);
    COUNT(b->queue_count);
    if (r->reads && b->queue_count) {
        b->queue_room = b->queue_count;
        b->queue = match_room(NULL, b->queue_count, sizeof *b->queue);
        b->prices = match_room(NULL, b->queue_count, sizeof *b->prices);
    }
    for (int i = 0; i < b->queue_count; i++) {
        WITHIN(b->queue[i], 0, (b->type == BUILDING_CONSTRUCTION_YARD ? (int)BUILDING_TYPES : (int)UNIT_TYPES) - 1);
        NUMBER(b->prices[i]);
    }
    WITHIN(b->landed, 0, b->queue_count);
    NUMBER(b->due);
    NUMBER(b->landed_tick);
    NUMBER(b->repeat);
    WITHIN(b->ready, 0, b->queue_count > 0);
    NUMBER(b->waiting);
    NUMBER(b->progress);
    NUMBER(b->paid);
    NUMBER(b->rest);
    WITHIN(b->rally, NOWHERE, m->width * m->height - 1);
    NUMBER(b->inside);
    NUMBER(b->pause);
    NUMBER(b->shut);
    WITHIN(b->state, BUILDING_IDLE, BUILDING_READY);
    NUMBER(b->state_tick);
    WITHIN(b->aim, 0, 7);
    NUMBER(b->reload);
    WITHIN(b->known, 0, (1 << m->player_count) - 1);
    WITHIN(b->maker, 0, HOUSES - 1);
}

static void shot(Record *r, const Match *m, Shot *s) {
    WITHIN(s->type, 0, SHOT_TYPES - 1);
    WITHIN(s->player, 0, m->player_count - 1);
    NUMBER(s->x);
    NUMBER(s->y);
    NUMBER(s->old_x);
    NUMBER(s->old_y);
    NUMBER(s->to_x);
    NUMBER(s->to_y);
    NUMBER(s->left);
    NUMBER(s->flight);
    NUMBER(s->fresh);
    NUMBER(s->power);
    WITHIN(s->heading, 0, 255);
    WITHIN(s->turn_to, 0, 255);
    target(r, &s->source);
    target(r, &s->at);
}

static void blast(Record *r, const Match *m, Blast *b) {
    WITHIN(b->kind, 0, BLAST_KINDS - 1);
    WITHIN(b->x, 0, m->width * TILE - 1);
    WITHIN(b->y, 0, m->height * TILE - 1);
    NUMBER(b->tick);
    WITHIN(b->player, NOBODY, m->player_count - 1);
    WITHIN(b->type, 0, (b->kind == BLAST_RUBBLE ? (int)BUILDING_TYPES : (int)UNIT_TYPES) - 1);
    const BuildingRule *rule = building_rules + b->type;
    if (b->kind == BLAST_RUBBLE && (b->x < rule->width * TILE / 2 || b->x + rule->width * TILE / 2 > m->width * TILE ||
                                    b->y < rule->height * TILE / 2 || b->y + rule->height * TILE / 2 > m->height * TILE))
        r->bad = true;
}

static void worm(Record *r, const Match *m, Worm *w) {
    const int last = m->width * m->height - 1, right = m->width * TILE - 1, bottom = m->height * TILE - 1;
    NUMBER(w->id);
    NUMBER(w->there);
    WITHIN(w->rest, 0, INT32_MAX);
    if (!w->there)
        return;
    NUMBER(w->hitpoints);
    NUMBER(w->hunger);
    WITHIN(w->x, 0, right);
    WITHIN(w->y, 0, bottom);
    WITHIN(w->old_x, 0, right);
    WITHIN(w->old_y, 0, bottom);
    WITHIN(w->tile, 0, last);
    WITHIN(w->next, NOWHERE, last);
    WITHIN(w->goal, NOWHERE, last);
    WITHIN(w->behind[0], 0, last);
    WITHIN(w->behind[1], 0, last);
    WITHIN(w->duration, w->next == NOWHERE ? 0 : 1, INT32_MAX);
    WITHIN(w->elapsed, 0, w->duration);
    WITHIN(w->patience, 1, INT32_MAX);
    WITHIN(w->full, 0, INT32_MAX);
    NUMBER(w->prey);
}

static void computer(Record *r, const Match *m, Computer *c) {
    const int last = m->width * m->height - 1;
    WITHIN(c->player, 0, m->player_count - 1);
    WITHIN(c->difficulty, 0, DIFFICULTIES - 1);
    NUMBER(c->random);
    WITHIN(c->home, 0, last);
    WITHIN(c->enemy, NOWHERE, last);
    for (int i = 0; i < SCOUTS_MOST; i++)
        NUMBER(c->scouts[i]);
    WITHIN(c->rally, 0, last);
    NUMBER(c->waves);
    NUMBER(c->rested);
    COUNT(c->strike_count);
    if (r->reads && c->strike_count) {
        c->strike_room = c->strike_count;
        c->strike = match_room(NULL, c->strike_count, sizeof *c->strike);
    }
    for (int i = 0; i < c->strike_count; i++)
        NUMBER(c->strike[i]);
    WITHIN(c->stage, NOWHERE, last);
    NUMBER(c->left);
    for (int i = 0; i < BUILDING_TYPES; i++)
        NUMBER(c->blocked[i]);
}

// Not the noises, which are over, and not the search: all that it keeps from one
// tick to the next follows from the map.
static void match(Record *r, Match *m) {
    enum { SIDE_MOST = 1024 };
    WITHIN(m->width, MAP_LEAST, SIDE_MOST);
    WITHIN(m->height, MAP_LEAST, SIDE_MOST);
    r->bad |= m->width % 4 || m->height % 4;
    NUMBER(m->tick);
    NUMBER(m->random);
    NUMBER(m->unit_number);
    NUMBER(m->building_number);
    NUMBER(m->peace);
    NUMBER(m->spice);
    NUMBER(m->slabs);
    NUMBER(m->fog);
    NUMBER(m->fades);
    NUMBER(m->market);
    for (int i = 0; i < UNIT_TYPES; i++)
        NUMBER(m->stock[i]);
    WITHIN(m->player_count, 1, PLAYERS_MOST);
    COUNT(m->unit_count);
    COUNT(m->building_count);
    COUNT(m->shot_count);
    COUNT(m->blast_count);
    COUNT(m->worm_count);
    WITHIN(m->decided, 0, m->unit_count);
    if (r->reads) {
        m->players = match_room(NULL, m->player_count, sizeof *m->players);
        m->units = match_room(NULL, m->unit_room = m->unit_count + 1, sizeof *m->units);
        m->buildings = match_room(NULL, m->building_room = m->building_count + 1, sizeof *m->buildings);
        m->shots = match_room(NULL, m->shot_room = m->shot_count + 1, sizeof *m->shots);
        m->blasts = match_room(NULL, m->blast_room = m->blast_count + 1, sizeof *m->blasts);
        m->worms = match_room(NULL, m->worm_count, sizeof *m->worms);
        m->tiles = match_room(NULL, (size_t)m->width * m->height, sizeof *m->tiles);
    }
    for (int i = 0; i < m->player_count; i++)
        player(r, m, m->players + i);
    for (int i = 0; i < m->player_count * m->player_count; i++) { // an ally has all the others too
        const int a = i / m->player_count, b = i % m->player_count;
        if (m->players[a].allies >> b & 1 ? m->players[a].allies != m->players[b].allies : a == b)
            r->bad = true;
    }
    for (int i = 0; i < m->width * m->height && !r->bad; i++)
        tile(r, m, m->tiles + i);
    for (int i = 0; i < m->unit_count && !r->bad; i++)
        unit(r, m, m->units + i);
    for (int i = 0; i < m->building_count && !r->bad; i++)
        building(r, m, m->buildings + i);
    for (int i = 0; i < m->shot_count && !r->bad; i++)
        shot(r, m, m->shots + i);
    for (int i = 0; i < m->blast_count && !r->bad; i++)
        blast(r, m, m->blasts + i);
    for (int i = 0; i < m->worm_count && !r->bad; i++)
        worm(r, m, m->worms + i);
}

void record_results(Record *r, Results *s) {
    NUMBER(s->tick);
    WITHIN(s->count, 0, PLAYERS_MOST);
    for (int i = 0; i < s->count; i++) {
        WITHIN(s->lines[i].house, 0, HOUSES - 1);
        NUMBER(s->lines[i].score);
        tally(r, &s->lines[i].tally);
    }
}

bool record_skirmish(Record *r, Skirmish *s) {
    if (r->reads)
        s->match = match_room(NULL, 1, sizeof *s->match);
    match(r, s->match);
    WITHIN(s->computer_count, 0, s->match->player_count);
    WITHIN(s->start, 0, s->match->width * s->match->height - 1);
    if (r->reads)
        s->computers = match_room(NULL, s->match->player_count, sizeof *s->computers);
    for (int i = 0; i < s->computer_count && !r->bad; i++)
        computer(r, s->match, s->computers + i);
    if (!r->reads)
        return !r->bad;
    if (r->bad)
        skirmish_free(s);
    else
        s->match->search = search_new(s->match);
    return !r->bad;
}
