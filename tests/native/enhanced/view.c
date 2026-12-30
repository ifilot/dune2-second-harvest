// Enhanced as the player has it, without a window: units are selected by
// dragging, sent off with the right button, and the picture is there. Run with
// the folder of the game (tests/native/with_game.py).
#include "app/settings.h"
#include "demo.h"
#include "skirmish.h"
#include "view.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(test)                                                                                \
    do {                                                                                           \
        if (!(test)) {                                                                             \
            fprintf(stderr, "Failed at %d: %s\n", __LINE__, #test);                                \
            return 1;                                                                              \
        }                                                                                          \
    } while (0)

// The slot of the first unit of the player: the houses are put down in turn.
enum { ARMY_FIRST = 26 };
enum { WIDTH = 1280, HEIGHT = 720 };
static uint8_t rgb[WIDTH * HEIGHT * 3];

static void click(View *v, MouseButton button, int x, int y, unsigned add) {
    view_pointer(v, x, y);
    view_button(v, button, true, add);
    view_button(v, button, false, add);
    view_step(v, 1); // so that two are not a double click
}

// Where a tile is in the window.
static Point place(const View *v, int tile) {
    return (Point){(int)((tile % v->match->width * TILE_DOTS + 8 - v->x) * v->zoom),
                   (int)((tile / v->match->width * TILE_DOTS + 8 - v->y) * v->zoom)};
}

static bool save(const View *v, const char *file) {
    view_compose(v, rgb);
    FILE *out = file ? fopen(file, "wb") : NULL;
    if (!out)
        return !file;
    fprintf(out, "P6\n%d %d\n255\n", v->width, v->height);
    fwrite(rgb, 3, (size_t)v->width * v->height, out);
    return !fclose(out);
}

// The middle of a button of the panel, or false when it is not there.
static bool button_at(const View *v, CellKind kind, int product, Point *at) {
    Cell cells[CELLS_MOST];
    const int count = panel_cells(v, cells), scale = v->layers[LAYER_PANEL].scale;
    for (int i = 0; i < count; i++)
        if (cells[i].kind == kind && cells[i].product == product) {
            *at = (Point){(cells[i].place.x + cells[i].place.w / 2) * scale,
                          (cells[i].place.y + cells[i].place.h / 2) * scale};
            return true;
        }
    return false;
}

static const Building *of_player(const Match *m, BuildingType type) {
    for (int i = 0; i < m->building_count; i++)
        if (m->buildings[i].id && m->buildings[i].player == DEMO_PLAYER && m->buildings[i].type == type)
            return m->buildings + i;
    return NULL;
}

static void run(Demo *d, View *v, int ticks) {
    while (ticks--) demo_tick(d);
    view_step(v, 1);
}

// What shows that a building is selected stays on its own tiles: beside it there
// may be another one, or one that is about to be put there.
static bool marked_inside(View *v, const Building *b) {
    const Surface s = v->layers[LAYER_MAP].picture;
    const size_t size = (size_t)s.pitch * s.height;
    const BuildingId was = v->building;
    uint8_t *with = malloc(size);
    v->building = b->id;
    view_draw(v, 0);
    memcpy(with, s.pixels, size);
    v->building = 0;
    view_draw(v, 0);
    v->building = was;
    const int left = b->tile % v->match->width * TILE_DOTS - whole(v->x), top = b->tile / v->match->width * TILE_DOTS - whole(v->y);
    const Rect own = {left, top, building_rules[b->type].width * TILE_DOTS, building_rules[b->type].height * TILE_DOTS};
    int inside = 0, outside = 0;
    for (int y = 0; y < s.height; y++)
        for (int x = 0; x < s.width; x++)
            if (with[y * s.pitch + x] != s.pixels[y * s.pitch + x])
                *(in_rect(own, (Point){x, y}) ? &inside : &outside) += 1;
    free(with);
    return inside && !outside;
}

// The panel of a factory and of the construction yard, as a player clicks it.
static int building(const Art *art, const char *factory_picture, const char *yard_picture) {
    Demo d = demo_new(1234, 128, true);
    Match *m = d.match;
    m->peace = UINT32_MAX;
    View v;
    view_open(&v, art, DEMO_PLAYER);
    view_size(&v, WIDTH, HEIGHT);
    view_match(&v, m, d.base[DEMO_PLAYER]);
    view_wheel(&v, 1 - v.zoom);
    Player *p = m->players + DEMO_PLAYER;
    p->start_credits = p->credits = 20000;
    const Building *b = of_player(m, BUILDING_HEAVY_FACTORY);
    const BuildingId factory = b->id;
    Point at = place(&v, b->tile), tank, other;
    CHECK(!button_at(&v, CELL_REPEAT, NO_PRODUCT, &other));
    click(&v, MOUSE_LEFT, at.x, at.y, false);
    CHECK(v.building == factory && !v.selected.count);
    CHECK(button_at(&v, CELL_PRODUCT, UNIT_TANK, &tank) && !button_at(&v, CELL_PRODUCT, UNIT_MCV, &other));
    CHECK(!button_at(&v, CELL_PRODUCT, UNIT_DEVASTATOR, &other)); // of another house
    // Left adds, five with Shift, right takes away; the map below gets nothing of it.
    click(&v, MOUSE_LEFT, tank.x, tank.y, false);
    click(&v, MOUSE_LEFT, tank.x, tank.y, true);
    CHECK(building_queued(b, UNIT_TANK) == 6 && v.building == factory);
    click(&v, MOUSE_RIGHT, tank.x, tank.y, false);
    CHECK(building_queued(b, UNIT_TANK) == 5 && b->rally == NOWHERE);
    CHECK(button_at(&v, CELL_PRODUCT, UNIT_SONIC_TANK, &other)); // seen, but it needs an IX
    click(&v, MOUSE_LEFT, other.x, other.y, false);
    CHECK(b->queue_count == 5);
    CHECK(button_at(&v, CELL_REPEAT, NO_PRODUCT, &other));
    click(&v, MOUSE_LEFT, other.x, other.y, false);
    CHECK(b->repeat);
    // The right button on the map: its rally point, and on itself none.
    const int goal = b->tile + 14;
    at = place(&v, goal);
    click(&v, MOUSE_RIGHT, at.x, at.y, false);
    CHECK(b->rally == goal);
    run(&d, &v, 45 * WORK_TIME);
    view_pointer(&v, tank.x, tank.y);
    view_draw(&v, 0);
    CHECK(building_done(m, b) > 160 && !b->ready && save(&v, factory_picture));
    // An upgrade puts the tank off and brings the MCV.
    CHECK(button_at(&v, CELL_UPGRADE, NO_PRODUCT, &other));
    click(&v, MOUSE_LEFT, other.x, other.y, false);
    CHECK(b->upgrading);
    run(&d, &v, 21 * WORK_TIME);
    CHECK(b->level == 1 && b->progress && button_at(&v, CELL_PRODUCT, UNIT_MCV, &other));
    at = place(&v, b->tile);
    click(&v, MOUSE_RIGHT, at.x, at.y, false);
    CHECK(b->rally == NOWHERE);

    // The wrench on a damaged one, which is not the edge of the building.
    const Building *trap = of_player(m, BUILDING_WINDTRAP);
    m->buildings[trap - m->buildings].hitpoints = 120;
    at = place(&v, trap->tile);
    click(&v, MOUSE_LEFT, at.x, at.y, false);
    CHECK(v.building == trap->id && !trap->repairing && panel_cells(&v, (Cell[CELLS_MOST]){0}) == 0);
    CHECK(marked_inside(&v, trap) && marked_inside(&v, of_player(m, BUILDING_TURRET)) && marked_inside(&v, of_player(m, BUILDING_REFINERY)));
    const Rect sign = repair_sign(m, trap);
    CHECK(sign.x > trap->tile % m->width * TILE_DOTS && sign.y > trap->tile / m->width * TILE_DOTS);
    click(&v, MOUSE_LEFT, (int)((sign.x + sign.w / 2 - v.x) * v.zoom), (int)((sign.y + sign.h / 2 - v.y) * v.zoom), false);
    CHECK(trap->repairing && v.building == trap->id);
    run(&d, &v, 17 * WORK_TIME);
    CHECK(trap->hitpoints == 200 && !trap->repairing);

    // The yard: a silo is made, picked up, refused, put away and put down.
    b = of_player(m, BUILDING_CONSTRUCTION_YARD);
    const int yard_tile = b->tile;
    at = place(&v, b->tile);
    click(&v, MOUSE_LEFT, at.x, at.y, false);
    Point silo;
    CHECK(button_at(&v, CELL_PRODUCT, BUILDING_SILO, &silo));
    click(&v, MOUSE_LEFT, silo.x, silo.y, false);
    CHECK(!v.placing);
    run(&d, &v, 49 * WORK_TIME);
    CHECK(b->ready);
    click(&v, MOUSE_LEFT, silo.x, silo.y, false);
    CHECK(v.placing && b->queue_count == 1);
    const int count = m->building_count;
    at = place(&v, yard_tile);
    click(&v, MOUSE_LEFT, at.x, at.y, false); // on the yard itself
    CHECK(v.placing && b->ready && m->building_count == count);
    view_clear(&v);
    CHECK(!v.placing && v.building);
    click(&v, MOUSE_LEFT, silo.x, silo.y, false);
    int site = NOWHERE;
    for (int i = 0; i < 128 * 128 && site == NOWHERE; i++)
        if (building_site(m, BUILDING_SILO, DEMO_PLAYER, i % 128, i / 128) > 0)
            site = i;
    CHECK(site != NOWHERE);
    at = place(&v, site);
    CHECK(at.x > 0 && at.y > 0 && at.x < WIDTH && at.y < HEIGHT);
    view_pointer(&v, at.x, at.y);
    CHECK(placing_tile(&v) == site);
    view_draw(&v, 0);
    CHECK(save(&v, yard_picture));
    click(&v, MOUSE_LEFT, at.x, at.y, false);
    CHECK(!v.placing && m->tiles[site].building != NOWHERE && m->building_count == count + 1);

    // Every size of the window with everything on the panel.
    for (int size = 0; size < 12; size++) {
        view_size(&v, 640 + 61 * size, 400 + 29 * size);
        Cell cells[CELLS_MOST];
        const int all = panel_cells(&v, cells), scale = v.layers[LAYER_PANEL].scale;
        CHECK(all > 15);
        for (int i = 0; i < all; i++)
            CHECK(cells[i].place.x > 0 && (cells[i].place.y + cells[i].place.h) * scale < small_map(&v).y * scale);
        for (int i = 0; i < all; i++) {
            view_pointer(&v, cells[i].place.x * scale + 3, cells[i].place.y * scale + 3);
            view_draw(&v, 0);
        }
    }
    view_close(&v);
    match_free(m);
    return 0;
}

// The right button on enemies, and a battle to look at.
static int fighting(const Art *art, const char *battle_picture) {
    Demo d = demo_new(1234, 64, true);
    Match *m = d.match;
    m->peace = 0;
    View v;
    view_open(&v, art, DEMO_PLAYER);
    view_size(&v, WIDTH, HEIGHT);
    view_match(&v, m, d.start[DEMO_PLAYER]);
    view_wheel(&v, 1 - v.zoom);
    const Unit *tank = m->units + ARMY_FIRST;
    CHECK(tank->type == UNIT_TANK && tank->player == DEMO_PLAYER);
    UnitId enemy = 0;
    for (int d8 = 0; d8 < 8 && !enemy; d8++) {
        const int beside = tile_beside(m, tank->tile, d8);
        enemy = beside == NOWHERE ? 0 : match_place(m, UNIT_QUAD, DEMO_PLAYER + 1, beside % 64, beside / 64, 0);
    }
    CHECK(enemy);
    Point at = place(&v, tank->tile);
    click(&v, MOUSE_LEFT, at.x, at.y, 0);
    CHECK(v.selected.count == 1);
    at = place(&v, match_unit(m, enemy)->tile);
    view_pointer(&v, at.x, at.y);
    CHECK(target_at_pointer(&v).kind == TARGET_UNIT && target_at_pointer(&v).id == enemy);
    view_draw(&v, 0);
    click(&v, MOUSE_RIGHT, at.x, at.y, 0);
    CHECK(tank->mission == MISSION_ATTACK && tank->target.id == enemy && v.ordered_attack);
    // Its own units are no target, and with Ctrl it is a way to go.
    at = place(&v, (tank + 1)->tile);
    view_pointer(&v, at.x, at.y);
    CHECK(!target_at_pointer(&v).kind);
    at = place(&v, tank->tile + 6);
    click(&v, MOUSE_RIGHT, at.x, at.y, HELD_CTRL);
    CHECK(tank->mission == MISSION_ADVANCE && !tank->target.kind);
    view_stop(&v);
    CHECK(tank->mission == MISSION_NONE);
    // A building, from the small map too far away to be seen: only a way there.
    const Building *b = NULL;
    for (int i = 0; i < m->building_count; i++)
        if (m->buildings[i].id && m->buildings[i].player == DEMO_PLAYER + 1 && m->buildings[i].type == BUILDING_REFINERY)
            b = m->buildings + i;
    CHECK(b);
    v.x = b->tile % 64 * TILE_DOTS - 300;
    v.y = b->tile / 64 * TILE_DOTS - 300;
    at = place(&v, b->tile);
    click(&v, MOUSE_RIGHT, at.x, at.y, 0);
    CHECK(tank->mission == MISSION_ATTACK && tank->target.kind == TARGET_BUILDING && tank->target.id == b->id);
    // Under foreign control it is not selected any more; its group keeps it.
    view_group(&v, 1, true);
    Unit *taken = m->units + ARMY_FIRST;
    taken->player = DEMO_PLAYER + 1;
    view_step(&v, 0);
    CHECK(!v.selected.count);
    view_group(&v, 1, false);
    CHECK(!v.selected.count && v.groups[1].count == 1);
    taken->player = DEMO_PLAYER;
    view_group(&v, 1, false);
    CHECK(v.selected.count == 1);
    // Every picture of a longer battle, wherever it is.
    size_t most = 0;
    for (int i = 0; i < 9000; i++) {
        demo_tick(&d);
        if (i % 60 && !(m->shot_count > 12 && i % 7 == 0))
            continue;
        const Blast *last = m->blast_count ? m->blasts + m->blast_count - 1 : NULL;
        if (last) {
            v.x = last->x / 16 - WIDTH / 2 / v.zoom;
            v.y = last->y / 16 - HEIGHT / 2 / v.zoom;
        }
        view_step(&v, 1. / 60);
        view_draw(&v, i % 5 / 5.);
        int near = 0; // the one with the most to see
        for (int k = 0; last && k < m->blast_count; k++)
            near += m->tick - m->blasts[k].tick < 40 && abs(m->blasts[k].x - last->x) < 12 * TILE &&
                    abs(m->blasts[k].y - last->y) < 10 * TILE;
        if ((size_t)near > most) {
            most = (size_t)near;
            CHECK(save(&v, battle_picture));
        }
    }
    int left = 0;
    for (int i = 0; i < m->unit_count; i++)
        left += m->units[i].id != 0;
    printf("a battle of 150 seconds: %d units left, %d buildings of %d\n", left,
           (int)m->building_number, m->building_count);
    CHECK(most > 3);
    view_close(&v);
    match_free(m);
    return 0;
}

static Cursor cursor_at(View *v, int tile) {
    const Point at = place(v, tile);
    view_pointer(v, at.x, at.y);
    return view_cursor(v);
}

// The key for an order to fight, the jumps, and what the pointer tells.
static int pointing(const Art *art) {
    Demo d = demo_new(1234, 64, true);
    Match *m = d.match;
    m->peace = 0;
    View v;
    view_open(&v, art, DEMO_PLAYER);
    view_size(&v, WIDTH, HEIGHT);
    view_match(&v, m, d.start[DEMO_PLAYER]);
    view_wheel(&v, 2 - v.zoom); // larger than the window
    view_pointer(&v, WIDTH / 2, HEIGHT / 2);
    const Unit *tank = m->units + ARMY_FIRST;
    const UnitId id = tank->id;
    // The key, and then the left button is the order; the right one takes it back.
    view_aim(&v);
    CHECK(!v.aiming); // nobody is selected
    int32_t goal = NOWHERE;
    for (int i = 0; i < 64 * 64 && goal == NOWHERE; i++)
        if (unit_goal_distance(m, i, tank->tile) == 9 && m->tiles[i].unit == NOWHERE && m->tiles[i].building == NOWHERE &&
            search_region(m, UNIT_TANK, i) == search_region(m, UNIT_TANK, tank->tile))
            goal = i;
    CHECK(goal != NOWHERE && cursor_at(&v, goal) == CURSOR_ARROW && cursor_at(&v, tank->tile) == CURSOR_ARROW &&
          own_unit_at_pointer(&v) == id);
    Point at = place(&v, tank->tile);
    click(&v, MOUSE_LEFT, at.x, at.y, 0);
    CHECK(v.selected.count == 1 && cursor_at(&v, tank->tile) == CURSOR_ARROW && cursor_at(&v, goal) == CURSOR_MOVE);
    view_aim(&v);
    CHECK(v.aiming && view_cursor(&v) == CURSOR_ADVANCE);
    view_step(&v, 3);
    CHECK(v.aiming);
    at = place(&v, goal);
    click(&v, MOUSE_RIGHT, at.x, at.y, 0);
    CHECK(!v.aiming && tank->goal == NOWHERE);
    view_aim(&v);
    click(&v, MOUSE_LEFT, at.x, at.y, 0);
    CHECK(!v.aiming && tank->mission == MISSION_ADVANCE && v.ordered_attack && v.selected.count == 1);
    view_stop(&v);
    view_aim(&v);
    view_clear(&v);
    CHECK(!v.aiming && v.selected.count == 1);
    // A group: once selects it, twice shows it.
    view_group(&v, 4, true);
    view_clear(&v);
    v.x = v.y = 0;
    view_group(&v, 4, false);
    CHECK(v.selected.count == 1 && !v.x && !v.y);
    view_step(&v, 1);
    view_group(&v, 4, false);
    CHECK(!v.x && !v.y);
    view_step(&v, .1);
    view_group(&v, 4, false);
    at = place(&v, tank->tile);
    CHECK((v.x || v.y) && at.x > 0 && at.y > 0 && at.x < WIDTH && at.y < HEIGHT);
    // Where somebody was hit, by an enemy only.
    v.x = v.y = 0;
    view_hit(&v);
    CHECK(m->players[DEMO_PLAYER].hit == NOWHERE && !v.x && !v.y);
    m->players[DEMO_PLAYER].hit = 40 * 64 + 40;
    m->players[DEMO_PLAYER].hit_tick = m->tick;
    view_hit(&v);
    at = place(&v, 40 * 64 + 40);
    CHECK(at.x > 0 && at.y > 0 && at.x < WIDTH && at.y < HEIGHT && v.x > 0 && v.y > 0);
    view_match(&v, m, tank->tile);
    v.selected.count = 1;
    v.selected.ids[0] = id;
    // A spice bloom is something to shoot at for who can.
    const uint8_t was = m->tiles[goal].ground;
    m->tiles[goal].ground = GROUND_BLOOM;
    CHECK(cursor_at(&v, goal) == CURSOR_ATTACK);
    view_draw(&v, 0);
    at = place(&v, goal);
    click(&v, MOUSE_RIGHT, at.x, at.y, 0);
    CHECK(tank->mission == MISSION_ATTACK && tank->target.kind == TARGET_BLOOM);
    view_clear(&v);
    CHECK(cursor_at(&v, goal) == CURSOR_ARROW);
    m->tiles[goal].ground = was;
    // Harvesters.
    const Building *refinery = of_player(m, BUILDING_REFINERY), *factory = of_player(m, BUILDING_HEAVY_FACTORY);
    const Unit *harvester = NULL;
    for (int i = 0; i < m->unit_count && !harvester; i++)
        if (m->units[i].id && m->units[i].player == DEMO_PLAYER && m->units[i].type == UNIT_HARVESTER)
            harvester = m->units + i;
    CHECK(refinery && factory && harvester);
    v.selected.count = 1;
    v.selected.ids[0] = harvester->id;
    v.x = refinery->tile % 64 * TILE_DOTS - 300;
    v.y = refinery->tile / 64 * TILE_DOTS - 300;
    CHECK(cursor_at(&v, refinery->tile) == CURSOR_ENTER);
    m->tiles[goal].ground = GROUND_SPICE;
    v.x = goal % 64 * TILE_DOTS - 300;
    v.y = goal / 64 * TILE_DOTS - 300;
    CHECK(cursor_at(&v, goal) == CURSOR_HARVEST);
    m->tiles[goal].ground = GROUND_WALL;
    search_ground_changed(m);
    CHECK(cursor_at(&v, goal) == CURSOR_NEAR);
    m->tiles[goal].ground = was;
    search_ground_changed(m);
    // The factory: a place for its units, and the wrench.
    v.selected.count = 0;
    v.building = factory->id;
    CHECK(cursor_at(&v, goal) == CURSOR_RALLY);
    m->buildings[factory - m->buildings].hitpoints = 100;
    v.x = factory->tile % 64 * TILE_DOTS - 300;
    v.y = factory->tile / 64 * TILE_DOTS - 300;
    const Rect wrench = repair_sign(m, factory);
    view_pointer(&v, (int)((wrench.x + 6 - v.x) * v.zoom), (int)((wrench.y + 6 - v.y) * v.zoom));
    CHECK(view_cursor(&v) == CURSOR_REPAIR);
    // The edges, but not at the end of the map; and the map in the hand.
    v.x = v.y = 100;
    view_pointer(&v, 1, 300);
    CHECK(view_cursor(&v) == CURSOR_SCROLL + 6);
    view_pointer(&v, WIDTH - 1, 0);
    CHECK(view_cursor(&v) == CURSOR_SCROLL + 1);
    v.x = 0;
    view_pointer(&v, 1, 300);
    CHECK(view_cursor(&v) < CURSOR_SCROLL);
    view_pointer(&v, 500, 300);
    view_button(&v, MOUSE_MIDDLE, true, 0);
    CHECK(view_cursor(&v) == CURSOR_DRAG);
    view_button(&v, MOUSE_MIDDLE, false, 0);
    // Each of them has a picture with room around it, in every size.
    for (int i = 0; i < CURSORS * HALVES_MOST; i++) {
        if (i % HALVES_MOST == 0)
            continue; // half the size is not used
        static uint8_t dots[CURSOR_ROOM][4];
        const int halves = 1 + i % HALVES_MOST;
        Point spot;
        const int side = cursor_image((Cursor)(i / HALVES_MOST), halves, dots, &spot);
        int all = 0, border = 0;
        for (int k = 0; k < side * side; k++) {
            all += dots[k][3] > 128;
            border += dots[k][3] && (k % side == side - 1 || k / side == side - 1);
        }
        CHECK(side == 12 * halves && all > 15 * halves * halves && !border);
        CHECK(spot.x >= 0 && spot.y >= 0 && spot.x < side && spot.y < side);
    }
    CHECK(match_unit(m, id));
    view_close(&v);
    match_free(m);
    return 0;
}

// On slabs, wherever there is room.
static const Building *put(Match *m, BuildingType type) {
    const BuildingRule *rule = building_rules + type;
    for (int i = 0; i < 64 * 64; i++) {
        const int x = i % 64, y = i / 64;
        if (x > 60 || y > 60 || building_site(m, type, DEMO_PLAYER, x, y) == NO_SITE)
            continue;
        for (int k = 0; k < rule->width * rule->height; k++)
            m->tiles[i + k % rule->width + k / rule->width * 64].ground = GROUND_SLAB;
        return match_building(m, match_build(m, type, DEMO_PLAYER, x, y));
    }
    return NULL;
}

// The repair facility, the starport and the palace: the buttons and signs.
static int specials(const Art *art) {
    Demo d = demo_new(1234, 64, true);
    Match *m = d.match;
    m->peace = 0;
    View v;
    view_open(&v, art, DEMO_PLAYER);
    view_size(&v, WIDTH, HEIGHT);
    view_match(&v, m, d.base[DEMO_PLAYER]);
    m->players[DEMO_PLAYER].credits = m->players[DEMO_PLAYER].start_credits = 9000;
    BuildingId port = 0, palace = 0;
    for (int i = 0; i < m->unit_count; i++) // they may stand where these go
        if (m->units[i].id && m->units[i].player == DEMO_PLAYER && i != ARMY_FIRST)
            match_remove(m, m->units[i].id);
    const Building *b = put(m, BUILDING_STARPORT);
    CHECK(b);
    port = b->id;
    b = put(m, BUILDING_PALACE);
    CHECK(b);
    palace = b->id;
    // A damaged tank gets the sign over the repair facility, one that is whole not.
    b = of_player(m, BUILDING_REPAIR);
    Unit *tank = m->units + ARMY_FIRST;
    CHECK(b && tank->id && tank->type == UNIT_TANK);
    v.selected.count = 0;
    view_select_all(&v);
    v.selected.count = 1;
    v.selected.ids[0] = tank->id;
    v.x = b->tile % 64 * TILE_DOTS - 200;
    v.y = b->tile / 64 * TILE_DOTS - 200;
    CHECK(cursor_at(&v, b->tile) != CURSOR_ENTER);
    tank->hitpoints /= 2;
    CHECK(cursor_at(&v, b->tile) == CURSOR_ENTER);
    Point at = place(&v, b->tile);
    click(&v, MOUSE_RIGHT, at.x, at.y, 0);
    CHECK(tank->work == WORK_RETURN && tank->dock == b->id);
    // Two from the starport, and one of them back.
    v.selected.count = 0;
    v.building = port;
    CHECK(button_at(&v, CELL_SHIP, NO_PRODUCT, &at) && !button_at(&v, CELL_REPEAT, NO_PRODUCT, &at));
    CHECK(button_at(&v, CELL_PRODUCT, UNIT_QUAD, &at));
    view_draw(&v, 0);
    click(&v, MOUSE_LEFT, at.x, at.y, 0);
    click(&v, MOUSE_LEFT, at.x, at.y, 0);
    click(&v, MOUSE_RIGHT, at.x, at.y, 0);
    CHECK(building_queued(match_building(m, port), UNIT_QUAD) == 1 && match_building(m, port)->due == SHIP_TIME);
    for (int i = 0; i < 40; i++) { // the ship comes and goes
        run(&d, &v, TICKS);
        view_draw(&v, .5);
    }
    CHECK(!match_building(m, port)->queue_count);
    // The palace: the missile needs a place, which can be on the small map too.
    v.building = palace;
    v.selected.count = 0;
    m->players[DEMO_PLAYER].house = HOUSE_HARKONNEN;
    CHECK(button_at(&v, CELL_PALACE, NO_PRODUCT, &at));
    view_draw(&v, 0);
    click(&v, MOUSE_LEFT, at.x, at.y, 0);
    CHECK(v.launching && !match_building(m, palace)->due);
    view_pointer(&v, 300, 300);
    CHECK(view_cursor(&v) == CURSOR_ATTACK);
    click(&v, MOUSE_RIGHT, 300, 300, 0);
    CHECK(!v.launching && !match_building(m, palace)->due && v.building == palace);
    click(&v, MOUSE_LEFT, at.x, at.y, 0);
    view_clear(&v);
    CHECK(!v.launching && v.building == palace);
    click(&v, MOUSE_LEFT, at.x, at.y, 0);
    const Rect small = small_map(&v);
    const int scale = v.layers[LAYER_PANEL].scale;
    click(&v, MOUSE_LEFT, (small.x + 20) * scale, (small.y + 20) * scale, 0);
    CHECK(!v.launching && match_building(m, palace)->due == palace_time(HOUSE_HARKONNEN) && v.building == palace);
    view_draw(&v, .5);
    click(&v, MOUSE_LEFT, at.x, at.y, 0); // it is not ready
    CHECK(!v.launching);
    // Fremen cannot be selected; a saboteur can, and has the sign to attack.
    m->players[DEMO_PLAYER].house = HOUSE_ATREIDES;
    match_building(m, palace)->due = 0;
    click(&v, MOUSE_LEFT, at.x, at.y, 0);
    CHECK(match_building(m, palace)->due == palace_time(HOUSE_ATREIDES));
    int wild = 0;
    for (int i = 0; i < m->unit_count; i++)
        wild += m->units[i].id && m->units[i].wild;
    CHECK(wild == 5);
    view_select_all(&v);
    for (int i = 0; i < v.selected.count; i++)
        CHECK(!match_unit(m, v.selected.ids[i])->wild);
    m->players[DEMO_PLAYER].house = HOUSE_ORDOS;
    v.building = palace;
    v.selected.count = 0;
    match_building(m, palace)->due = 0;
    click(&v, MOUSE_LEFT, at.x, at.y, 0);
    const Unit *saboteur = NULL;
    for (int i = 0; i < m->unit_count; i++)
        if (m->units[i].id && m->units[i].type == UNIT_SABOTEUR)
            saboteur = m->units + i;
    CHECK(saboteur && saboteur->player == DEMO_PLAYER);
    v.building = 0;
    v.selected.count = 1;
    v.selected.ids[0] = saboteur->id;
    int32_t enemy = NOWHERE;
    for (int i = 0; i < m->building_count; i++)
        if (m->buildings[i].id && m->buildings[i].player != DEMO_PLAYER)
            enemy = m->buildings[i].tile;
    v.x = enemy % 64 * TILE_DOTS - 200;
    v.y = enemy / 64 * TILE_DOTS - 200;
    CHECK(enemy != NOWHERE && cursor_at(&v, enemy) == CURSOR_ATTACK);
    at = place(&v, enemy);
    click(&v, MOUSE_RIGHT, at.x, at.y, 0);
    CHECK(saboteur->mission == MISSION_ATTACK);
    view_draw(&v, .5);
    view_close(&v);
    match_free(m);
    return 0;
}

// Four players of three houses have four colours; and the word at the end.
static int ending(const Art *art) {
    Skirmish s = skirmish_new(&(SkirmishSetup){.difficulty = NORMAL, .seed = 5, .side = 64, .house = HOUSE_ORDOS, .players = 4, .credits = 1000});
    CHECK(s.match);
    for (int i = 0; i < 4; i++)
        for (int k = 0; k < i; k++)
            CHECK(color_of(s.match, i) != color_of(s.match, k) && color_of(s.match, i) < 6);
    View v;
    view_open(&v, art, 0);
    view_size(&v, WIDTH, HEIGHT);
    view_match(&v, s.match, s.start);
    view_draw(&v, 0);
    const Surface p = v.layers[LAYER_PANEL].picture;
    uint32_t before = 0, after = 0;
    for (int i = 0; i < p.pitch * p.height; i++)
        before += p.pixels[i] != 0;
    v.banner = "You have won!  N: again";
    view_draw(&v, 0);
    for (int i = 0; i < p.pitch * p.height; i++)
        after += p.pixels[i] != 0;
    CHECK(after > before + 2000);
    view_size(&v, 640, 400); // the smallest window
    view_draw(&v, 0);
    view_close(&v);
    skirmish_free(&s);
    return 0;
}

int main(int argc, char **argv) {
    char reason[STORE_REASON];
    static Art art;
    CHECK(argc > 1 && settings_link(argv[1], false, reason) && art_load(&art, reason));
    Demo d = demo_new(1234, 128, true);
    Match *m = d.match;
    m->peace = UINT32_MAX;
    View v;
    view_open(&v, &art, DEMO_PLAYER);
    view_size(&v, WIDTH, HEIGHT);
    view_match(&v, m, d.start[DEMO_PLAYER]);
    view_wheel(&v, 1 - v.zoom);
    int all = 0;
    for (int i = 0; i < m->unit_count; i++)
        all += m->units[i].player == DEMO_PLAYER;

    // One, another one with Shift, the first one again: off.
    const Unit *one = m->units + ARMY_FIRST, *two = one + 1;
    Point a = place(&v, one->tile), b = place(&v, two->tile);
    click(&v, MOUSE_LEFT, a.x, a.y, false);
    CHECK(v.selected.count == 1 && v.selected.ids[0] == one->id);
    click(&v, MOUSE_LEFT, b.x, b.y, true);
    CHECK(v.selected.count == 2);
    view_group(&v, 3, true);
    click(&v, MOUSE_LEFT, a.x, a.y, true);
    CHECK(v.selected.count == 1 && v.selected.ids[0] == two->id);
    click(&v, MOUSE_LEFT, 5, HEIGHT - 9, false);
    CHECK(!v.selected.count);
    view_group(&v, 3, false);
    CHECK(v.selected.count == 2);

    // Twice on one: all of the type.
    view_pointer(&v, a.x, a.y);
    for (int i = 0; i < 2; i++) {
        view_button(&v, MOUSE_LEFT, true, false);
        view_button(&v, MOUSE_LEFT, false, false);
        view_step(&v, .1);
    }
    CHECK(v.selected.count == 4 && match_unit(m, v.selected.ids[3])->type == one->type);

    // A frame around everything, and off to a place across the map.
    view_pointer(&v, 100, 8);
    view_button(&v, MOUSE_LEFT, true, false);
    view_pointer(&v, 1100, 700);
    view_draw(&v, .5);
    CHECK(is_dragging(&v) && save(&v, argc > 2 ? argv[2] : NULL));
    view_button(&v, MOUSE_LEFT, false, false);
    CHECK(v.selected.count == all);
    int goal = 0;
    for (int i = 40 * 128 + 60; !goal; i++)
        if (search_region(m, UNIT_TANK, i) == search_region(m, UNIT_TANK, one->tile))
            goal = i;
    view_wheel(&v, 1); // the place under the pointer stays; the order is for what is seen
    v.x = goal % 128 * TILE_DOTS - 300.25; // in the middle of a dot
    v.y = goal / 128 * TILE_DOTS - 200.5;
    Point to = place(&v, goal);
    click(&v, MOUSE_RIGHT, to.x, to.y, false);
    CHECK(v.ordered_to == goal);
    for (int i = 0; i < 1500; i++)
        demo_tick(&d);
    view_draw(&v, .5);
    CHECK(save(&v, argc > 3 ? argv[3] : NULL));
    for (int i = 0; i < 12000; i++)
        demo_tick(&d);
    for (int i = 0; i < v.selected.count; i++)
        CHECK(match_unit(m, v.selected.ids[i])->work ||
              unit_goal_distance(m, match_unit(m, v.selected.ids[i])->tile, goal) <= 12);

    // Windows of every shape, all zooms and the corners of the map; the
    // compiler watches the borders (-fsanitize).
    for (int zoom = 1; zoom <= ZOOM_MOST; zoom++)
        for (int corner = 0; corner < 4; corner++) {
            view_size(&v, 641 + 7 * zoom, 401 + 13 * corner);
            view_wheel(&v, zoom - v.zoom);
            v.scroll = (corner & 1 ? SCROLL_RIGHT : SCROLL_LEFT) | (corner & 2 ? SCROLL_DOWN : SCROLL_UP);
            view_step(&v, 99);
            view_draw(&v, .3);
            view_compose(&v, rgb);
        }
    CHECK(v.x > 0 && v.y > 0);
    view_close(&v);
    match_free(m);
    if (building(&art, argc > 4 ? argv[4] : NULL, argc > 5 ? argv[5] : NULL))
        return 1;
    if (ending(&art) || pointing(&art) || specials(&art) || fighting(&art, argc > 6 ? argv[6] : NULL))
        return 1;
    puts("PASS");
    return 0;
}
