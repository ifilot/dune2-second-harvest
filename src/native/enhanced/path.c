// Finding a way: the shortest in time, by A*. The original walks straight at
// the goal and follows the edge of what is in the way, which is quick but often
// far from the shortest and knows nothing of other units on their way.
#include "match.h"
#include <stdlib.h>
#include <string.h>

enum {
    WORK = 24000, // tiles looked at in one round of decisions, for all units
    CLOSE = 6,    // so far away moving units count as in the way
    KINDS = 2,    // of ways: on foot and with wheels or tracks
    AROUND = 100000, // ticks that a way may be longer to go around a spice bloom
};

typedef struct {
    uint32_t cost; // from the start, and the least to the goal
    uint32_t number;
    int32_t tile;
} Node;

struct Search {
    int tiles;
    uint32_t *cost, *seen; // seen: the number of the search that wrote cost
    uint8_t *from;         // the direction it was reached by
    uint32_t number;
    Node *heap;
    int count, room;
    uint32_t nodes;
    int left; // of WORK
    int32_t *region[KINDS];
    bool regions_known;
    int32_t *queue;
};

Search *search_new(const Match *m) {
    Search *s = match_room(NULL, 1, sizeof *s);
    s->tiles = m->width * m->height;
    s->cost = match_room(NULL, s->tiles, sizeof *s->cost);
    s->seen = match_room(NULL, s->tiles, sizeof *s->seen);
    s->from = match_room(NULL, s->tiles, 1);
    s->queue = match_room(NULL, s->tiles, sizeof *s->queue);
    for (int i = 0; i < KINDS; i++)
        s->region[i] = match_room(NULL, s->tiles, sizeof **s->region);
    s->left = WORK;
    return s;
}

void search_free(Search *s) {
    if (!s)
        return;
    free(s->cost);
    free(s->seen);
    free(s->from);
    free(s->heap);
    free(s->queue);
    for (int i = 0; i < KINDS; i++)
        free(s->region[i]);
    free(s);
}

void search_round(Match *m) { m->search->left = WORK; }
void search_ground_changed(Match *m) { m->search->regions_known = false; }

static int kind_of(UnitType type) { return unit_rules[type].movement != MOVE_FOOT; }

static bool open_to(const Match *m, int kind, int tile) {
    return ground_rules[m->tiles[tile].ground].speed[kind ? MOVE_TRACKED : MOVE_FOOT];
}

// A number for each part of the map from which all of it can be reached.
static void regions_find(Match *m) {
    Search *s = m->search;
    for (int kind = 0; kind < KINDS; kind++) {
        int32_t *region = s->region[kind], number = 0;
        memset(region, 0, s->tiles * sizeof *region);
        for (int first = 0; first < s->tiles; first++) {
            if (region[first] || !open_to(m, kind, first))
                continue;
            int end = 0;
            region[first] = ++number;
            s->queue[end++] = first;
            for (int at = 0; at < end; at++)
                for (int d = 0; d < 8; d++) {
                    int tile = tile_beside(m, s->queue[at], d);
                    if (tile != NOWHERE && !region[tile] && open_to(m, kind, tile)) {
                        region[tile] = number;
                        s->queue[end++] = tile;
                    }
                }
        }
    }
    s->regions_known = true;
}

int search_region(Match *m, UnitType type, int tile) {
    if (unit_flies(type))
        return 1; // everywhere
    if (!m->search->regions_known)
        regions_find(m);
    return m->search->region[kind_of(type)][tile];
}

static bool before(Node a, Node b) {
    return a.cost != b.cost ? a.cost < b.cost : a.number > b.number; // of equals the newest
}

static void push(Search *s, uint32_t cost, int tile) {
    if (s->count == s->room) {
        s->room = s->room ? 2 * s->room : 1024;
        s->heap = match_room(s->heap, s->room, sizeof *s->heap);
    }
    Node node = {cost, s->nodes++, tile};
    int at = s->count++;
    for (; at && before(node, s->heap[(at - 1) / 2]); at = (at - 1) / 2)
        s->heap[at] = s->heap[(at - 1) / 2];
    s->heap[at] = node;
}

static Node pop(Search *s) {
    Node top = s->heap[0], last = s->heap[--s->count];
    int at = 0;
    for (;;) {
        int child = 2 * at + 1;
        if (child >= s->count)
            break;
        if (child + 1 < s->count && before(s->heap[child + 1], s->heap[child]))
            child++;
        if (!before(s->heap[child], last))
            break;
        s->heap[at] = s->heap[child];
        at = child;
    }
    s->heap[at] = last;
    return top;
}

// What the units of a type need on each kind of ground, in ticks.
typedef struct {
    int step[2][GROUND_KINDS]; // straight on and at an angle; 0: closed
    int least[2];
    int turn[5]; // by so many eighths
} Times;

static Times times_of(const Match *m, const Unit *u) {
    Times t = {.least = {INT32_MAX, INT32_MAX}};
    for (int slanting = 0; slanting < 2; slanting++)
        for (int i = 0; i < GROUND_KINDS; i++) {
            const int time = t.step[slanting][i] =
                step_time(u->type, i, slanting, unit_rules[u->type].hitpoints / 2 > u->hitpoints, u->load);
            // Slabs are much quicker; without any the search has to look at less.
            if (time && time < t.least[slanting] && (i != GROUND_SLAB || m->slabs))
                t.least[slanting] = time;
        }
    for (int i = 0; i < 5; i++)
        t.turn[i] = turn_time(u->type, 32 * i);
    return t;
}

static uint32_t least_way(const Match *m, int from, int to, const Times *t) {
    int dx = abs(from % m->width - to % m->width), dy = abs(from / m->width - to / m->width);
    int slanting = dx < dy ? dx : dy, straight = dx + dy - 2 * slanting;
    return (uint32_t)(straight * t->least[0] + slanting * t->least[1]);
}

static bool in_the_way(const Match *m, const Unit *u, int tile, bool near) {
    int slot = m->tiles[tile].unit;
    if (slot == NOWHERE || m->units + slot == u)
        return false;
    const Unit *other = m->units + slot;
    if (can_crush(m, u, other))
        return false;
    return (other->goal == NOWHERE && other->next == NOWHERE) ||
           (near && unit_goal_distance(m, u->tile, tile) <= CLOSE);
}

PathResult path_find(Match *m, Unit *u, bool near) {
    Search *s = m->search;
    if (s->left <= 0)
        return PATH_LATER;
    u->path_count = 0;
    int region = search_region(m, u->type, u->tile);
    if (!region || region != search_region(m, u->type, u->goal))
        return PATH_NONE;
    const Times times = times_of(m, u);
    if (!++s->number) { // after 2^32 searches
        memset(s->seen, 0, s->tiles * sizeof *s->seen);
        s->number = 1;
    }
    s->count = 0;
    s->nodes = 0;
    s->cost[u->tile] = 0;
    s->seen[u->tile] = s->number;
    push(s, least_way(m, u->tile, u->goal, &times), u->tile);
    bool found = false;
    while (s->count && !found) {
        Node node = pop(s);
        uint32_t cost = s->cost[node.tile];
        if (node.cost != cost + least_way(m, node.tile, u->goal, &times))
            continue; // a shorter way there was found since
        if (node.tile == u->goal) {
            found = true;
            break;
        }
        s->left--;
        // A turn costs time too. The one here depends on the way that was the
        // shortest so far, so it is not always the very best one that is found.
        const int heading = node.tile == u->tile ? (uint8_t)(u->facing + 16) / 32 : s->from[node.tile];
        for (int d = 0; d < 8; d++) {
            int tile = tile_beside(m, node.tile, d);
            if (tile == NOWHERE)
                continue;
            const int here = times.step[d & 1][m->tiles[tile].ground];
            const int turned = (d - heading) & 7;
            // Somebody on the goal itself: it is seen to when we are there.
            if (!here || (tile != u->goal && in_the_way(m, u, tile, near)))
                continue;
            const int bloom = m->tiles[tile].ground == GROUND_BLOOM && tile != u->goal ? AROUND : 0;
            const uint32_t all = cost + (uint32_t)(here + bloom + times.turn[turned > 4 ? 8 - turned : turned]);
            if (s->seen[tile] == s->number && s->cost[tile] <= all)
                continue;
            s->seen[tile] = s->number;
            s->cost[tile] = all;
            s->from[tile] = (uint8_t)d;
            push(s, all + least_way(m, tile, u->goal, &times), tile);
        }
    }
    if (!found)
        return PATH_NONE;
    for (int tile = u->goal; tile != u->tile; tile = tile_beside(m, tile, (s->from[tile] + 4) % 8)) {
        if (u->path_count == u->path_room) {
            u->path_room = u->path_room ? 2 * u->path_room : 32;
            u->path = match_room(u->path, u->path_room, 1);
        }
        u->path[u->path_count++] = s->from[tile];
    }
    return PATH_FOUND;
}

static uint32_t new_search(Search *s) {
    if (!++s->number) { // after 2^32 searches
        memset(s->seen, 0, s->tiles * sizeof *s->seen);
        s->number = 1;
    }
    return s->number;
}

int search_sand(Match *m, int from, int steps) {
    Search *s = m->search;
    const uint32_t mine = new_search(s);
    int end = 0;
    s->seen[from] = mine;
    s->cost[from] = 0;
    s->queue[end++] = from;
    for (int at = 0; at < end && s->cost[s->queue[at]] < (uint32_t)steps; at++)
        for (int d = 0; d < 8; d++) {
            const int here = s->queue[at], way = (d * 2 + d / 4) % 8, beside = tile_beside(m, here, way); // straight ones first
            if (beside == NOWHERE || s->seen[beside] == mine || !worm_ground(m->tiles[beside].ground))
                continue;
            s->seen[beside] = mine;
            s->cost[beside] = s->cost[here] + 1;
            s->from[beside] = (uint8_t)way;
            s->queue[end++] = beside;
        }
    return end;
}

int search_sand_tile(const Match *m, int number) { return m->search->queue[number]; }

int search_sand_way(const Match *m, int tile) {
    const Search *s = m->search;
    return s->seen[tile] == s->number ? (int)s->cost[tile] : -1;
}

int search_sand_step(const Match *m, int from, int tile) {
    int before = tile;
    while (tile != from) {
        before = tile;
        tile = tile_beside(m, tile, (m->search->from[tile] + 4) % 8);
    }
    return before;
}

int search_largest(Match *m) {
    const int tiles = m->width * m->height;
    int *size = match_room(NULL, tiles + 1, sizeof *size), best = 0;
    for (int i = 0; i < tiles; i++) {
        const int region = search_region(m, UNIT_TANK, i);
        if (region && ++size[region] > size[best])
            best = region;
    }
    free(size);
    return best;
}

// The places are those next to the tile that a unit can reach, ring by ring. A
// bloom is one only for who is sent to it.
// Those that come from the same side do not have to pass each other: the place
// farthest from where the group is goes first, to the unit nearest to it.
void search_places(Match *m, int tile, Unit *const *units, int count, int32_t *places) {
    Search *s = m->search;
    if (!s->regions_known)
        regions_find(m);
    int end = 0, open = count;
    int64_t from_x = 0, from_y = 0;
    uint32_t mine = ++s->number;
    if (!mine) {
        memset(s->seen, 0, s->tiles * sizeof *s->seen);
        mine = s->number = 1;
    }
    for (int i = 0; i < count; i++) {
        places[i] = NOWHERE;
        from_x += units[i]->tile % m->width;
        from_y += units[i]->tile / m->width;
    }
    from_x /= count;
    from_y /= count;
    // How many of the units still need a place, by the kind and region: a unit
    // stands for its group until that has as many places as units.
    int32_t *found = match_room(NULL, count, sizeof *found), *owner = match_room(NULL, count, sizeof *owner);
    int32_t *wanted = match_room(NULL, count, sizeof *wanted), *group = match_room(NULL, count, sizeof *group);
    for (int i = 0; i < count; i++) {
        int kind = kind_of(units[i]->type), region = s->region[kind][units[i]->tile];
        group[i] = i;
        for (int j = 0; j < i; j++)
            if (kind_of(units[j]->type) == kind && s->region[kind][units[j]->tile] == region) {
                group[i] = group[j];
                break;
            }
        wanted[group[i]]++;
    }
    int taken = 0;
    s->seen[tile] = mine;
    s->queue[end++] = tile;
    for (int at = 0; at < end && open; at++) {
        int here = s->queue[at], slot = m->tiles[here].unit;
        bool free_here = slot == NOWHERE && (here == tile || m->tiles[here].ground != GROUND_BLOOM);
        if (slot != NOWHERE) { // of the group itself, or on its way
            const Unit *other = m->units + slot;
            free_here = other->next != NOWHERE ? other->tile == here : other->goal != NOWHERE;
            for (int i = 0; i < count && !free_here; i++)
                free_here = units[i] == other;
        }
        for (int i = 0; i < count && free_here; i++) {
            int kind = kind_of(units[i]->type);
            if (group[i] == i && wanted[i] && s->region[kind][here] &&
                s->region[kind][here] == s->region[kind][units[i]->tile]) {
                wanted[i]--;
                open--;
                found[taken] = here;
                owner[taken++] = i;
                break;
            }
        }
        for (int d = 0; d < 8; d++) {
            int beside = tile_beside(m, here, (d * 2 + d / 4) % 8); // straight ones first
            if (beside != NOWHERE && s->seen[beside] != mine) {
                s->seen[beside] = mine;
                s->queue[end++] = beside;
            }
        }
    }
    for (int left = taken; left; left--) {
        int far = -1, far_way = -1, near = -1, near_way = 0;
        for (int i = 0; i < taken; i++) {
            int dx = abs((int)from_x - found[i] % m->width), dy = abs((int)from_y - found[i] / m->width);
            int way = dx > dy ? 2 * dx + dy : 2 * dy + dx;
            if (owner[i] >= 0 && way > far_way)
                far = i, far_way = way;
        }
        for (int i = 0; i < count; i++)
            if (places[i] == NOWHERE && group[i] == owner[far]) {
                int way = unit_goal_distance(m, units[i]->tile, found[far]);
                if (near < 0 || way < near_way)
                    near = i, near_way = way;
            }
        places[near] = found[far];
        owner[far] = -1;
    }
    free(found);
    free(owner);
    free(wanted);
    free(group);
}

PathResult search_spice(Match *m, const Unit *u, int from, int32_t *found) {
    enum { THICK_WITHIN = 4 }; // so near thick spice goes before other spice, as in the original
    Search *s = m->search;
    if (s->left <= 0)
        return PATH_LATER;
    if (from == NOWHERE || search_region(m, u->type, from) != search_region(m, u->type, u->tile))
        from = u->tile;
    if (!++s->number) {
        memset(s->seen, 0, s->tiles * sizeof *s->seen);
        s->number = 1;
    }
    int end = 0;
    *found = NOWHERE;
    s->seen[from] = s->number;
    s->cost[from] = 0;
    s->queue[end++] = from;
    for (int at = 0; at < end; at++) {
        const int here = s->queue[at], ground = m->tiles[here].ground;
        if (*found != NOWHERE && s->cost[here] >= THICK_WITHIN)
            break;
        s->left--;
        const bool thick = ground == GROUND_THICK_SPICE && s->cost[here] < THICK_WITHIN;
        if ((thick || (*found == NOWHERE && has_spice(m, here))) &&
            m->tiles[here].unit == NOWHERE) {
            bool wanted = false;
            for (int i = 0; i < m->unit_count && !wanted; i++)
                wanted = m->units[i].id && m->units[i].goal == here && m->units + i != u;
            if (!wanted)
                *found = here;
            if (!wanted && thick)
                break;
        }
        for (int d = 0; d < 8; d++) {
            const int beside = tile_beside(m, here, (d * 2 + d / 4) % 8); // straight ones first
            if (beside != NOWHERE && s->seen[beside] != s->number && can_enter(m, u->type, beside)) {
                s->seen[beside] = s->number;
                s->cost[beside] = s->cost[here] + 1;
                s->queue[end++] = beside;
            }
        }
    }
    return *found == NOWHERE ? PATH_NONE : PATH_FOUND;
}
