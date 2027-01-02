#include "view.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

enum { EDGE = 4, SCROLL_SPEED = 1100, NEAR_UNIT = 10, SMALL_MAP = 128 };
static const double DOUBLE_CLICK = .35;

// ---- Groups of units ----

static void group_add(Group *g, UnitId id) {
    for (int i = 0; i < g->count; i++)
        if (g->ids[i] == id)
            return;
    if (g->count == g->room) {
        g->room = g->room ? 2 * g->room : 32;
        g->ids = match_room(g->ids, g->room, sizeof *g->ids);
    }
    g->ids[g->count++] = id;
}

static bool group_remove(Group *g, UnitId id) {
    for (int i = 0; i < g->count; i++)
        if (g->ids[i] == id) {
            memmove(g->ids + i, g->ids + i + 1, (g->count - i - 1) * sizeof *g->ids);
            g->count--;
            return true;
        }
    return false;
}

static void group_living(Group *g, const Match *m) {
    int left = 0;
    for (int i = 0; i < g->count; i++)
        if (match_unit(m, g->ids[i]))
            g->ids[left++] = g->ids[i];
    g->count = left;
}

static bool falls(const Unit *u) { return unit_flies(u->type) && u->fuse; }

// Without units that are under foreign control. A numbered group keeps those,
// because they come back.
static void selected_living(View *v) {
    int left = 0;
    for (int i = 0; i < v->selected.count; i++) {
        const Unit *u = match_unit(v->match, v->selected.ids[i]);
        if (u && u->player == v->player && !falls(u))
            v->selected.ids[left++] = u->id;
    }
    v->selected.count = left;
}

// ---- The part of the map ----

static int map_width(const View *v) { return v->match->width * TILE_DOTS; }
static int map_height(const View *v) { return v->match->height * TILE_DOTS; }

// Within the map, or in the middle of the window when that is larger.
static double held(double at, double shown, double all) {
    if (shown >= all)
        return (all - shown) / 2;
    return at < 0 ? 0 : at > all - shown ? all - shown : at;
}

static void hold(View *v) {
    if (!v->match)
        return;
    v->x = held(v->x, (double)v->width / v->zoom, map_width(v));
    v->y = held(v->y, (double)v->height / v->zoom, map_height(v));
}

static void look_at(View *v, double x, double y) {
    v->x = x - v->width / 2. / v->zoom;
    v->y = y - v->height / 2. / v->zoom;
    hold(v);
}

static double at_x(const View *v) { return v->x + (v->pointer.x + .5) / v->zoom; }
static double at_y(const View *v) { return v->y + (v->pointer.y + .5) / v->zoom; }

static int32_t tile_at(const View *v, double x, double y) {
    int column = (int)floor(x / TILE_DOTS), row = (int)floor(y / TILE_DOTS);
    if (column < 0 || row < 0 || column >= v->match->width || row >= v->match->height)
        return NOWHERE;
    return row * v->match->width + column;
}

Rect small_map(const View *v) {
    const Surface *s = &v->layers[LAYER_PANEL].picture;
    int w = v->match->width, h = v->match->height, most = w > h ? w : h;
    Rect r = {.w = w * SMALL_MAP / most, .h = h * SMALL_MAP / most};
    r.x = s->width - r.w - 5;
    r.y = s->height - r.h - 5;
    return r;
}

// The place of the pointer on the small map, in dots of the map.
static bool on_small_map(const View *v, bool any, double *x, double *y) {
    const int scale = v->layers[LAYER_PANEL].scale;
    const Rect r = small_map(v);
    const Point p = {v->pointer.x / scale, v->pointer.y / scale};
    *x = (p.x - r.x + .5) * map_width(v) / r.w;
    *y = (p.y - r.y + .5) * map_height(v) / r.h;
    return any || in_rect(r, p);
}

bool small_map_at(const View *v) {
    double x, y;
    return v->inside && on_small_map(v, false, &x, &y);
}

bool view_sees(const View *v, int tile) { return v->all || tile_seen(v->match, v->player, tile); }

bool view_watches(const View *v, int tile) { return v->all || tile_watched(v->match, v->player, tile); }

bool view_knows(const View *v, const Building *b) { return v->all || building_seen(v->match, v->player, b); }

// A carryall of the player watches nothing itself.
bool view_sees_unit(const View *v, const Unit *u) {
    return (!match_enemies(v->match, v->player, u->player) ? view_sees : view_watches)(v, u->y / TILE * v->match->width + u->x / TILE);
}

bool view_sees_worm(const View *v, const Worm *w) { return w->there && view_watches(v, w->tile); }

void view_open(View *v, const Art *art, int player) {
    *v = (View){.art = art, .player = player, .zoom = 0, .clicked = -1, .ordered = -9, .grouped = -9};
}

void view_close(View *v) {
    for (int i = 0; i < LAYERS; i++)
        free(v->layers[i].picture.pixels);
    for (int i = 0; i < GROUPS; i++)
        free(v->groups[i].ids);
    free(v->selected.ids);
    *v = (View){0};
}

void view_match(View *v, Match *m, int tile) {
    v->match = m;
    v->selected.count = 0;
    v->building = 0;
    v->placing = v->aiming = v->capturing = v->launching = false;
    v->grouped = -9;
    for (int i = 0; i < GROUPS; i++)
        v->groups[i].count = 0;
    v->drag = DRAG_NONE;
    v->ordered = -9;
    v->credits = m->players[v->player].credits;
    v->part = v->counted = 0;
    v->radar = v->all || player_radar(m, v->player); // it was so before, and nobody has to be told
    v->radar_since = -9;
    v->radar_told = 0;
    if (v->width)
        look_at(v, (tile % m->width + .5) * TILE_DOTS, (tile / m->width + .5) * TILE_DOTS);
}

static void layer_size(Layer *l, int width, int height) {
    if (width * height > l->room) {
        l->room = width * height;
        l->picture.pixels = match_room(l->picture.pixels, l->room, 1);
    }
    l->picture.width = l->picture.pitch = width;
    l->picture.height = height;
}

static void layers_fit(View *v) {
    layer_size(v->layers + LAYER_MAP, v->width / v->zoom + 2, v->height / v->zoom + 2);
    Layer *panel = v->layers + LAYER_PANEL;
    panel->scale = v->height / 540 > 1 ? v->height / 540 : 1;
    layer_size(panel, (v->width + panel->scale - 1) / panel->scale,
               (v->height + panel->scale - 1) / panel->scale);
}

// In whole steps like the launcher, whose pages have as much room.
Surface view_menu(View *v, bool open) {
    enum { WIDTH = 640, HEIGHT = 360 };
    Layer *l = v->layers + LAYER_MENU;
    const int across = v->width / WIDTH, down = v->height / HEIGHT, least = across < down ? across : down;
    l->scale = least > 1 ? least : 1;
    layer_size(l, open ? (v->width + l->scale - 1) / l->scale : 0, open ? (v->height + l->scale - 1) / l->scale : 0);
    return l->picture;
}

void view_size(View *v, int width, int height) {
    if (width == v->width && height == v->height)
        return;
    double x = v->x, y = v->y;
    if (v->zoom) {
        x += v->width / 2. / v->zoom;
        y += v->height / 2. / v->zoom;
    } else {
        int zoom = (height + 200) / 460;
        v->zoom = zoom < 1 ? 1 : zoom > 4 ? 4 : zoom;
    }
    v->width = width;
    v->height = height;
    layers_fit(v);
    if (v->match)
        look_at(v, x, y);
}

void view_record(View *v, Record *r) {
    const double half_x = v->width / 2. / v->zoom, half_y = v->height / 2. / v->zoom;
    const int zoom = (int)record_within(r, v->zoom, 1, ZOOM_MOST);
    const int x = (int)record_within(r, (int)(v->x + half_x), 0, map_width(v));
    const int y = (int)record_within(r, (int)(v->y + half_y), 0, map_height(v));
    if (r->reads) {
        v->zoom = zoom;
        layers_fit(v);
        look_at(v, x, y);
    }
    for (int i = 0; i < GROUPS; i++) {
        Group *g = v->groups + i;
        const int count = (int)record_within(r, g->count, 0, r->reads ? (int64_t)(r->size - r->at) : INT32_MAX);
        for (int k = 0; k < count && !r->bad; k++) {
            const UnitId id = (UnitId)record_number(r, r->reads ? 0 : g->ids[k]);
            if (r->reads)
                group_add(g, id);
        }
    }
}

// ---- Selecting and orders ----

bool is_dragging(const View *v) {
    return v->drag == DRAG_SELECT && (fabs(at_x(v) - v->from_x) * v->zoom > 5 ||
                                      fabs(at_y(v) - v->from_y) * v->zoom > 5);
}

Rect drag_rect(const View *v) {
    double x = fmin(v->from_x, at_x(v)), y = fmin(v->from_y, at_y(v));
    return (Rect){(int)floor(x), (int)floor(y), (int)fabs(at_x(v) - v->from_x) + 1,
                  (int)fabs(at_y(v) - v->from_y) + 1};
}

// Carryalls work by themselves: nobody selects them.
static bool is_mine(const View *v, const Unit *u) {
    return u->id && u->player == v->player && !u->wild && !unit_inside(u) && u->type != UNIT_CARRYALL && !falls(u);
}

static UnitId unit_at(const View *v, double x, double y) {
    UnitId best = 0;
    double least = NEAR_UNIT;
    for (int i = 0; i < v->match->unit_count; i++) {
        const Unit *u = v->match->units + i;
        int ux, uy;
        unit_dot(v->match, u, 1, &ux, &uy);
        double way = fmax(fabs(ux - x), fabs(uy - y));
        if (is_mine(v, u) && way < least)
            best = u->id, least = way;
    }
    return best;
}

static bool mine_in(const View *v, const Unit *u, Rect r) {
    int x, y;
    unit_dot(v->match, u, 1, &x, &y);
    return is_mine(v, u) && x + 5 >= r.x && x - 5 < r.x + r.w && y + 5 >= r.y && y - 5 < r.y + r.h;
}

bool in_drag(const View *v, const Unit *u) { return is_dragging(v) && mine_in(v, u, drag_rect(v)); }

// All of mine in a part of the map, of one type or of every (-1).
static void select_in(View *v, Rect r, int type) {
    for (int i = 0; i < v->match->unit_count; i++) {
        const Unit *u = v->match->units + i;
        if (mine_in(v, u, r) && (type < 0 || u->type == (UnitType)type))
            group_add(&v->selected, u->id);
    }
}

// One of the selected at least can shoot at it.
static bool any_hits(const View *v, Target target) {
    for (int i = 0; i < v->selected.count; i++) {
        const Unit *u = match_unit(v->match, v->selected.ids[i]);
        if (u && unit_armed(u->type) && can_hit(v->match, u->type, target))
            return true;
    }
    return false;
}

// The nearest enemy unit, or what stands on the tile. Aircraft only for who can
// shoot at them: the others get what is below.
static Target target_at(const View *v, double x, double y) {
    const Match *m = v->match;
    Target best = {0};
    double least = NEAR_UNIT;
    for (int i = 0; i < m->unit_count; i++) {
        const Unit *u = m->units + i;
        int ux, uy;
        unit_dot(m, u, 1, &ux, &uy);
        const double way = fmax(fabs(ux - x), fabs(uy - y));
        const Target target = {TARGET_UNIT, i, u->id};
        if (u->id && way < least && view_sees_unit(v, u) && target_open(m, v->player, target) && (!unit_flies(u->type) || any_hits(v, target)))
            best = target, least = way;
    }
    for (int i = 0; i < m->worm_count; i++) {
        const Worm *w = m->worms + i;
        const Target target = {TARGET_WORM, i, w->id};
        const double way = fmax(fabs((double)w->x * TILE_DOTS / TILE - x), fabs((double)w->y * TILE_DOTS / TILE - y));
        if (way < least && view_sees_worm(v, w) && any_hits(v, target))
            best = target, least = way;
    }
    return best.kind ? best : match_target(m, v->player, tile_at(v, x, y));
}

static bool have_weapons(const View *v) {
    for (int i = 0; i < v->selected.count; i++) {
        const Unit *u = match_unit(v->match, v->selected.ids[i]);
        if (u && unit_armed(u->type))
            return true;
    }
    return false;
}

static bool have_foot(const View *v) {
    for (int i = 0; i < v->selected.count; i++) {
        const Unit *u = match_unit(v->match, v->selected.ids[i]);
        if (u && unit_rules[u->type].movement == MOVE_FOOT && u->type != UNIT_SABOTEUR)
            return true;
    }
    return false;
}

// Those on foot can go into it. all: nobody else is selected.
static bool can_capture(const View *v, Target target, bool all) {
    int able = 0, others = 0;
    for (int i = 0; i < v->selected.count; i++) {
        const Unit *u = match_unit(v->match, v->selected.ids[i]);
        if (u)
            unit_captures(v->match, u, target) ? able++ : others++;
    }
    return able && !(all && others);
}

// The right button on a building that is weak enough; others are shot at. With tanks
// among them too: those would only destroy it.
static bool right_captures(const View *v, Target target) {
    return target.kind == TARGET_BUILDING && building_weak(v->match->buildings + target.slot) && can_capture(v, target, true);
}

// On the map itself, with nothing going on that a click would be for.
static bool on_map(const View *v) {
    double x, y;
    return v->match && v->inside && !panel_covers(v) && v->drag == DRAG_NONE && !v->placing && !on_small_map(v, false, &x, &y);
}

Target target_at_pointer(const View *v) {
    const Target found = on_map(v) ? target_at(v, at_x(v), at_y(v)) : (Target){0};
    return found.kind == TARGET_BLOOM && !have_weapons(v) ? (Target){0} : found;
}

UnitId own_unit_at_pointer(const View *v) { return on_map(v) ? unit_at(v, at_x(v), at_y(v)) : 0; }

static BuildingId building_at(const View *v, int32_t tile) {
    if (tile == NOWHERE || v->match->tiles[tile].building == NOWHERE)
        return 0;
    const Building *b = v->match->buildings + v->match->tiles[tile].building;
    return b->player == v->player ? b->id : 0;
}

BuildingId own_building_at_pointer(const View *v) {
    return on_map(v) && !own_unit_at_pointer(v) ? building_at(v, tile_at(v, at_x(v), at_y(v))) : 0;
}

static void ask_who(View *v) {
    if (v->selected.count)
        v->ask = ASK_WHO;
}

static void select_end(View *v) {
    if (is_dragging(v)) {
        if (!v->add)
            v->selected.count = 0;
        select_in(v, drag_rect(v), -1);
        ask_who(v);
        v->building = 0;
        return;
    }
    UnitId id = unit_at(v, v->from_x, v->from_y);
    if (id && id == v->clicked_on && v->seconds - v->clicked < DOUBLE_CLICK) {
        const Rect all = {(int)v->x, (int)v->y, v->width / v->zoom, v->height / v->zoom};
        select_in(v, all, match_unit(v->match, id)->type);
        ask_who(v);
        return;
    }
    v->clicked = v->seconds;
    v->clicked_on = id;
    v->building = id || v->add ? 0 : building_at(v, tile_at(v, v->from_x, v->from_y));
    if (!v->add)
        v->selected.count = 0;
    else if (id && group_remove(&v->selected, id))
        return;
    if (id) {
        group_add(&v->selected, id);
        ask_who(v);
    }
}

static void order(View *v, OrderKind kind, int32_t tile, Target target) {
    const bool to = kind == ORDER_MOVE || kind == ORDER_ADVANCE || kind == ORDER_ATTACK || kind == ORDER_CAPTURE;
    if (!v->selected.count || (to && tile == NOWHERE))
        return;
    match_order(v->match, &(Order){.kind = kind,
                                   .player = v->player,
                                   .tile = tile,
                                   .target = target,
                                   .units = v->selected.ids,
                                   .count = v->selected.count});
    v->ask = kind == ORDER_MOVE ? ASK_MOVE : to || kind == ORDER_STOP ? ASK_FIGHT : ASK_OTHER;
    if (to) {
        v->ordered = v->seconds;
        v->ordered_attack = kind != ORDER_MOVE;
        v->ordered_to = tile;
    }
}

// ---- The selected building ----

static void building_order(View *v, Order order) {
    order.player = v->player;
    order.building = v->building;
    match_order(v->match, &order);
}

int32_t placing_tile(const View *v) {
    const Building *b = match_building(v->match, v->building);
    const int32_t tile = tile_at(v, at_x(v), at_y(v));
    if (!b || !b->ready || tile == NOWHERE || !v->inside || panel_covers(v))
        return NOWHERE;
    // The pointer is in the middle of it, and all of it on the map.
    const BuildingRule *rule = building_rules + b->queue[0];
    int x = tile % v->match->width - (rule->width - 1) / 2, y = tile / v->match->width - (rule->height - 1) / 2;
    x = x < 0 ? 0 : x > v->match->width - rule->width ? v->match->width - rule->width : x;
    y = y < 0 ? 0 : y > v->match->height - rule->height ? v->match->height - rule->height : y;
    return y * v->match->width + x;
}

static void cell_pressed(View *v, const Cell *cell, bool right, bool five) {
    const Building *b = match_building(v->match, v->building);
    const int count = five ? 5 : 1;
    if (cell->kind == CELL_SHIP)
        return;
    if (cell->kind == CELL_PALACE) {
        if (right || b->due)
            v->launching = false;
        else if (palace_weapon(v->match->players[v->player].house) == PALACE_MISSILE)
            v->launching = v->match->tick >= v->match->peace;
        else
            building_order(v, (Order){.kind = ORDER_PALACE, .tile = NOWHERE});
        return;
    }
    if (cell->kind == CELL_REPEAT)
        building_order(v, (Order){.kind = ORDER_REPEAT, .on = !b->repeat});
    else if (cell->kind == CELL_UPGRADE)
        building_order(v, (Order){.kind = ORDER_UPGRADE, .on = !b->upgrading});
    else if (right)
        building_order(v, (Order){.kind = ORDER_UNQUEUE, .product = cell->product, .count = count});
    else if (b->type == BUILDING_CONSTRUCTION_YARD && b->ready && b->queue[0] == cell->product && !v->placing)
        v->placing = true;
    else
        building_order(v, (Order){.kind = ORDER_QUEUE, .product = cell->product, .count = count});
}

// A click on the map that is for the building; false when it is not.
static bool building_pressed(View *v, bool right, int32_t tile, bool small) {
    const Building *b = match_building(v->match, v->building);
    if (!b)
        return false;
    if (v->placing) {
        const int32_t place = small ? NOWHERE : placing_tile(v);
        if (right)
            v->placing = false;
        else if (place != NOWHERE) {
            if (building_site(v->match, b->queue[0], v->player, place % v->match->width, place / v->match->width) != NO_SITE)
                v->ask = ASK_PLACED;
            building_order(v, (Order){.kind = ORDER_PLACE, .tile = place});
        }
        return !small;
    }
    if (right) {
        if (tile == NOWHERE || !building_rallies(b->type))
            return true;
        building_order(v, (Order){.kind = ORDER_RALLY, .tile = building_at(v, tile) == b->id ? NOWHERE : tile});
        v->ordered = v->seconds;
        v->ordered_attack = false;
        v->ordered_to = tile;
        return true;
    }
    const Rect sign = repair_sign(v->match, b);
    if (small || !in_rect(sign, (Point){(int)floor(at_x(v)), (int)floor(at_y(v))}))
        return false;
    building_order(v, (Order){.kind = ORDER_REPAIR, .on = !b->repairing});
    return true;
}

void view_repair(View *v) {
    const Building *b = match_building(v->match, v->building);
    if (b && b->player == v->player && repair_sign(v->match, b).w)
        building_order(v, (Order){.kind = ORDER_REPAIR, .on = !b->repairing});
}

void view_stop(View *v) { order(v, ORDER_STOP, NOWHERE, (Target){0}); }
void view_deploy(View *v) { order(v, ORDER_DEPLOY, NOWHERE, (Target){0}); }
void view_destruct(View *v) { order(v, ORDER_DESTRUCT, NOWHERE, (Target){0}); }
void view_hunt(View *v) {
    for (int i = 0; i < v->selected.count; i++) {
        const Unit *u = match_unit(v->match, v->selected.ids[i]);
        if (u && u->type == UNIT_THOPTER) { // nobody answers when there is none
            order(v, ORDER_HUNT, NOWHERE, (Target){0});
            return;
        }
    }
}
bool view_clear(View *v) {
    const bool intends = v->placing || v->aiming || v->capturing || v->launching, any = intends || v->selected.count || v->building;
    if (!intends) {
        v->selected.count = 0;
        v->building = 0;
    }
    v->placing = v->aiming = v->capturing = v->launching = false;
    return any;
}

void view_aim(View *v) {
    v->aiming = have_weapons(v);
    v->capturing = false;
}

void view_capture(View *v) {
    v->capturing = have_foot(v);
    v->aiming = false;
}

static void look_at_tile(View *v, int32_t tile) {
    look_at(v, (tile % v->match->width + .5) * TILE_DOTS, (tile / v->match->width + .5) * TILE_DOTS);
}

void view_hit(View *v) {
    const int32_t tile = v->match->players[v->player].hit;
    if (tile != NOWHERE)
        look_at_tile(v, tile);
}

// At the one that is the nearest to the middle of them: there is always
// something to see, also when they are far apart.
static void look_at_selected(View *v) {
    const Match *m = v->match;
    double x = 0, y = 0, least = 0;
    int32_t best = NOWHERE;
    for (int i = 0; i < v->selected.count; i++) {
        const Unit *u = match_unit(m, v->selected.ids[i]);
        x += (double)(u->tile % m->width) / v->selected.count;
        y += (double)(u->tile / m->width) / v->selected.count;
    }
    for (int i = 0; i < v->selected.count; i++) {
        const int32_t tile = match_unit(m, v->selected.ids[i])->tile;
        const double way = fmax(fabs(tile % m->width - x), fabs(tile / m->width - y));
        if (best == NOWHERE || way < least)
            best = tile, least = way;
    }
    if (best != NOWHERE)
        look_at_tile(v, best);
}

void view_select_all(View *v) {
    v->building = 0;
    select_in(v, (Rect){0, 0, map_width(v), map_height(v)}, -1);
    ask_who(v);
}

void view_group(View *v, int number, bool store) {
    Group *from = store ? &v->selected : v->groups + number;
    Group *to = store ? v->groups + number : &v->selected;
    group_living(from, v->match);
    if (!store && !from->count)
        return;
    if (!store)
        v->building = 0;
    to->count = 0;
    for (int i = 0; i < from->count; i++)
        group_add(to, from->ids[i]);
    selected_living(v);
    if (store)
        return;
    ask_who(v);
    if (v->grouped_number == number && v->seconds - v->grouped < DOUBLE_CLICK)
        look_at_selected(v);
    v->grouped = v->seconds;
    v->grouped_number = number;
}

// ---- The mouse ----

void view_pointer(View *v, int x, int y) {
    v->pointer = (Point){x, y};
    v->inside = x >= 0 && y >= 0 && x < v->width && y < v->height;
    double to_x, to_y;
    if (v->drag == DRAG_MAP) {
        v->x -= (double)(x - v->grabbed.x) / v->zoom;
        v->y -= (double)(y - v->grabbed.y) / v->zoom;
        v->grabbed = v->pointer;
        hold(v);
    } else if (v->drag == DRAG_SMALL_MAP && on_small_map(v, true, &to_x, &to_y))
        look_at(v, to_x, to_y);
}

void view_button(View *v, MouseButton button, bool down, unsigned keys) {
    const bool add = keys & HELD_SHIFT;
    double x, y;
    if (!down) {
        if (button == MOUSE_LEFT && v->drag == DRAG_SELECT)
            select_end(v);
        if (button == MOUSE_MIDDLE ? v->drag == DRAG_MAP
                                   : button == MOUSE_LEFT && v->drag != DRAG_MAP)
            v->drag = DRAG_NONE;
        return;
    }
    const bool small = on_small_map(v, false, &x, &y);
    const int32_t tile = small ? tile_at(v, x, y) : tile_at(v, at_x(v), at_y(v));
    Cell cell;
    if (button != MOUSE_MIDDLE && v->drag == DRAG_NONE && panel_covers(v)) {
        if (panel_menu_at(v))
            v->menu = true;
        else if (panel_cell_at(v, &cell))
            cell_pressed(v, &cell, button == MOUSE_RIGHT, add);
        return;
    }
    if (button != MOUSE_MIDDLE && v->drag == DRAG_NONE && v->launching) {
        if (button == MOUSE_LEFT && tile == NOWHERE)
            return;
        if (button == MOUSE_LEFT) {
            building_order(v, (Order){.kind = ORDER_PALACE, .tile = tile});
            v->ordered = v->seconds;
            v->ordered_attack = true;
            v->ordered_to = tile;
        }
        v->launching = false;
        return;
    }
    if (button != MOUSE_MIDDLE && v->drag == DRAG_NONE && v->aiming) {
        // The right button takes it back.
        const Target target = small ? (Target){0} : target_at(v, at_x(v), at_y(v));
        if (button == MOUSE_LEFT)
            order(v, target.kind ? ORDER_ATTACK : ORDER_ADVANCE, tile, target);
        v->aiming = false;
        return;
    }
    if (button != MOUSE_MIDDLE && v->drag == DRAG_NONE && v->capturing) {
        const Target target = match_target(v->match, v->player, small ? NOWHERE : tile); // also behind a unit
        if (button == MOUSE_LEFT && can_capture(v, target, false))
            order(v, ORDER_CAPTURE, tile, target);
        v->capturing = false;
        return;
    }
    if (button != MOUSE_MIDDLE && v->drag == DRAG_NONE && building_pressed(v, button == MOUSE_RIGHT, tile, small))
        return;
    if (button == MOUSE_RIGHT) {
        const Target target = small || keys & HELD_CTRL ? (Target){0} : target_at(v, at_x(v), at_y(v));
        if (right_captures(v, target))
            order(v, ORDER_CAPTURE, tile, target);
        else if (target.kind && have_weapons(v))
            order(v, ORDER_ATTACK, tile, target);
        else
            order(v, keys & HELD_CTRL ? ORDER_ADVANCE : ORDER_MOVE, tile, target);
    } else if (v->drag != DRAG_NONE) {
        return;
    } else if (button == MOUSE_MIDDLE) {
        v->drag = DRAG_MAP;
        v->grabbed = v->pointer;
    } else if (small) {
        v->drag = DRAG_SMALL_MAP;
        look_at(v, x, y);
    } else {
        v->drag = DRAG_SELECT;
        v->add = add;
        v->from_x = at_x(v);
        v->from_y = at_y(v);
    }
}

void view_wheel(View *v, int steps) {
    const int zoom = v->zoom + steps;
    const double x = at_x(v), y = at_y(v);
    v->zoom = zoom < 1 ? 1 : zoom > ZOOM_MOST ? ZOOM_MOST : zoom;
    // What is below the pointer stays there.
    v->x = x - (v->pointer.x + .5) / v->zoom;
    v->y = y - (v->pointer.y + .5) / v->zoom;
    layers_fit(v);
    hold(v);
}

// The sides to which the pointer at the edge of the window moves the map.
static unsigned edges(const View *v) {
    if (!v->inside || v->drag == DRAG_MAP || v->drag == DRAG_SMALL_MAP)
        return 0;
    return (v->pointer.x < EDGE ? SCROLL_LEFT : 0) | (v->pointer.x >= v->width - EDGE ? SCROLL_RIGHT : 0) |
           (v->pointer.y < EDGE ? SCROLL_UP : 0) | (v->pointer.y >= v->height - EDGE ? SCROLL_DOWN : 0);
}

// As the counter of Classic (credit_draw): 60 times a second by a quarter of what
// is missing, in eighths of a credit, and 16 credits at most.
static void count_credits(View *v, double seconds) {
    enum { STEPS = 60, MOST = 128 };
    for (v->counting += seconds * STEPS; v->counting >= 1; v->counting--) {
        const int32_t missing = v->match->players[v->player].credits - v->credits;
        if (!missing) {
            v->part = 0;
            continue;
        }
        const int32_t quarter = missing / 4 ? missing / 4 : missing > 0 ? 1 : -1;
        v->part += quarter > MOST ? MOST : quarter < -MOST ? -MOST : quarter;
        if (v->part / 8) // a whole one: that is heard
            v->counted = v->part > 0 ? 1 : -1;
        v->credits += v->part / 8;
        v->part %= 8;
    }
}

static void watch_radar(View *v) {
    const bool now = v->all || player_radar(v->match, v->player);
    if (now == v->radar)
        return;
    v->radar = now;
    if (v->all)
        return;
    v->radar_since = v->seconds;
    v->radar_told = now ? 1 : -1;
}

void view_step(View *v, double seconds) {
    v->seconds += seconds;
    count_credits(v, seconds);
    watch_radar(v);
    selected_living(v);
    v->aiming &= have_weapons(v);
    v->capturing &= have_foot(v);
    const Building *b = match_building(v->match, v->building);
    const bool mine = b && b->player == v->player; // an enemy may have captured it
    if (!mine)
        v->building = 0;
    v->placing &= mine && b->ready;
    v->launching &= b && b->type == BUILDING_PALACE && !b->due;
    const unsigned to = v->scroll | edges(v);
    const double way = SCROLL_SPEED * seconds / v->zoom;
    v->x += way * (!!(to & SCROLL_RIGHT) - !!(to & SCROLL_LEFT));
    v->y += way * (!!(to & SCROLL_DOWN) - !!(to & SCROLL_UP));
    hold(v);
}

// ---- What a click would do ----

static Cursor scroll_cursor(const View *v) {
    static const Cursor way[16] = {[SCROLL_UP] = CURSOR_SCROLL, [SCROLL_UP | SCROLL_RIGHT] = CURSOR_SCROLL + 1,
                                   [SCROLL_RIGHT] = CURSOR_SCROLL + 2, [SCROLL_RIGHT | SCROLL_DOWN] = CURSOR_SCROLL + 3,
                                   [SCROLL_DOWN] = CURSOR_SCROLL + 4, [SCROLL_DOWN | SCROLL_LEFT] = CURSOR_SCROLL + 5,
                                   [SCROLL_LEFT] = CURSOR_SCROLL + 6, [SCROLL_LEFT | SCROLL_UP] = CURSOR_SCROLL + 7};
    // Not at the end of the map.
    const unsigned open = (v->x > 0 ? SCROLL_LEFT : 0) | (v->y > 0 ? SCROLL_UP : 0) |
                          (v->x + (double)v->width / v->zoom < map_width(v) ? SCROLL_RIGHT : 0) |
                          (v->y + (double)v->height / v->zoom < map_height(v) ? SCROLL_DOWN : 0);
    return way[edges(v) & open];
}

// The orders of the right button for units.
static Cursor order_cursor(const View *v, int32_t tile) {
    if (tile == NOWHERE)
        return CURSOR_ARROW;
    const Match *m = v->match;
    if (!view_sees(v, tile)) // nobody knows yet what is there
        return CURSOR_MOVE;
    const Building *b = match_building(m, building_at(v, tile));
    bool harvesters = true, there = false, mends = false;
    for (int i = 0; i < v->selected.count; i++) {
        const Unit *u = match_unit(m, v->selected.ids[i]);
        if (!u)
            continue;
        harvesters &= u->type == UNIT_HARVESTER;
        mends |= b && can_mend(m, u, b);
        there |= unit_inside(u) || search_region(v->match, u->type, u->tile) == search_region(v->match, u->type, tile);
    }
    if (mends || (harvesters && b && b->type == BUILDING_REFINERY))
        return CURSOR_ENTER;
    if (harvesters && there && has_spice(m, tile))
        return CURSOR_HARVEST;
    return there ? CURSOR_MOVE : CURSOR_NEAR;
}

Cursor view_cursor(const View *v) {
    if (!v->match || !v->inside)
        return CURSOR_ARROW;
    if (v->drag == DRAG_MAP)
        return CURSOR_DRAG;
    if (v->drag != DRAG_NONE)
        return CURSOR_ARROW;
    const Cursor scrolls = scroll_cursor(v);
    if (scrolls)
        return scrolls;
    double x, y;
    if (v->placing || panel_covers(v))
        return CURSOR_ARROW;
    if (v->launching)
        return CURSOR_ATTACK;
    if (on_small_map(v, false, &x, &y))
        return v->aiming             ? CURSOR_ADVANCE
               : v->capturing        ? CURSOR_NO_CAPTURE
               : !v->selected.count ? CURSOR_ARROW
               : v->radar            ? order_cursor(v, tile_at(v, x, y))
                                     : CURSOR_MOVE; // it does not tell what is there
    const Target target = target_at_pointer(v);
    if (v->capturing)
        return can_capture(v, match_target(v->match, v->player, tile_at(v, at_x(v), at_y(v))), false) ? CURSOR_CAPTURE : CURSOR_NO_CAPTURE;
    if (!v->aiming && right_captures(v, target))
        return CURSOR_CAPTURE;
    if (v->aiming || (target.kind && have_weapons(v)))
        return target.kind ? CURSOR_ATTACK : CURSOR_ADVANCE;
    const Building *b = match_building(v->match, v->building);
    if (b && in_rect(repair_sign(v->match, b), (Point){(int)floor(at_x(v)), (int)floor(at_y(v))}))
        return CURSOR_REPAIR;
    if (own_unit_at_pointer(v))
        return CURSOR_ARROW;
    const int32_t tile = tile_at(v, at_x(v), at_y(v));
    const Cursor order = v->selected.count ? order_cursor(v, tile) : CURSOR_ARROW;
    if (own_building_at_pointer(v))
        return order == CURSOR_ENTER ? order : CURSOR_ARROW;
    if (b && tile != NOWHERE && building_rallies(b->type))
        return CURSOR_RALLY;
    return order;
}
