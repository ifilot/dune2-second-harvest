// What lies over the map: credits and power, what the selected building makes,
// the small map and the texts. After the mockup of the 640 by 480 screen.
#include "view.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

enum {
    CLEAR,
    SHADE,
    WHITE,
    DIM,
    SAND,
    EDGE_DARK,
    EDGE,
    EDGE_LIGHT,
    INSIDE,
    UNDER,
    CHOSEN,
    PRICE,
    TOO_MUCH,
    DONE,
    READY,
    ON,
    GREY,
    AWAY,
    COIN_DARK, // and five more
    SMALL_GROUND = 24, // of the small map, by Ground
    SMALL_HOUSE = 40,  // and by player
    PICTURES = 48,     // from here on those of the pictures, as they are needed
};
enum { HOUSE_FIRST = 144, HOUSE_STEP = 16 }; // in the colours of the game
enum { BORDER = 10, WIDE = 36, HIGH = 28, TOP = 42, BUTTONS = 18 };
enum { BUILDING_ICON = 65 }; // the sprites of the products

static const uint8_t unit_icons[UNIT_TYPES] = {
    [UNIT_INFANTRY] = 93,   [UNIT_TROOPERS] = 103,   [UNIT_SOLDIER] = 102, [UNIT_TROOPER] = 88,
    [UNIT_LAUNCHER] = 85,   [UNIT_DEVIATOR] = 98,    [UNIT_TANK] = 90,     [UNIT_SIEGE_TANK] = 84,
    [UNIT_DEVASTATOR] = 87, [UNIT_SONIC_TANK] = 91,  [UNIT_TRIKE] = 92,    [UNIT_RAIDER_TRIKE] = 99,
    [UNIT_QUAD] = 86,       [UNIT_HARVESTER] = 100,  [UNIT_MCV] = 101};
// Those of the buildings are in the order of their types but for the large slab.
static int building_icon(int type) {
    return type == BUILDING_SLAB    ? BUILDING_ICON
           : type == BUILDING_SLAB4 ? BUILDING_ICON + 18
                                    : BUILDING_ICON - 1 + type;
}

// ---- Where everything is ----

static const Building *shown(const View *v) {
    const Building *b = match_building(v->match, v->building);
    return b && b->player == v->player ? b : NULL;
}

int panel_cells(const View *v, Cell *cells) {
    const Building *b = shown(v);
    const Surface *s = &v->layers[LAYER_PANEL].picture;
    if (!b)
        return 0;
    if (b->type == BUILDING_PALACE) {
        cells[0] = (Cell){CELL_PALACE, NO_PRODUCT, {s->width - BORDER - 2 * WIDE, TOP, 2 * WIDE, HIGH}};
        return 1;
    }
    int count = 0;
    if (b->type == BUILDING_CONSTRUCTION_YARD)
        for (int i = 0; i < BUILDING_TYPES; i++) {
            if (building_makes(v->match, b, i))
                cells[count++].product = i;
        }
    else
        for (const int *made = building_rules[b->type].products; *made != NO_PRODUCT; made++)
            if (building_makes(v->match, b, *made))
                cells[count++].product = *made;
    if (!count)
        return 0;
    // Two columns, or more where the small map leaves no room below them.
    int rows = (small_map(v).y - 8 - BUTTONS - TOP) / HIGH, columns = 2;
    rows = rows < 1 ? 1 : rows;
    while (columns * rows < count) columns++;
    const int left = s->width - BORDER - columns * WIDE;
    for (int i = 0; i < count; i++) {
        cells[i].kind = CELL_PRODUCT;
        cells[i].place = (Rect){left + i % columns * WIDE, TOP + i / columns * HIGH, WIDE, HIGH};
    }
    const int y = TOP + (count + columns - 1) / columns * HIGH + 3;
    if (b->type == BUILDING_STARPORT) {
        cells[count++] = (Cell){CELL_SHIP, NO_PRODUCT, {left, y, 2 * WIDE, BUTTONS}};
        return count;
    }
    cells[count++] = (Cell){CELL_REPEAT, NO_PRODUCT, {left, y, 22, BUTTONS}};
    if (b->upgrading || b->upgrade || building_can_upgrade(v->match, b))
        cells[count++] = (Cell){CELL_UPGRADE, NO_PRODUCT, {left + 22, y, 50, BUTTONS}};
    return count;
}

static Point panel_point(const View *v) {
    const int scale = v->layers[LAYER_PANEL].scale;
    return (Point){v->pointer.x / scale, v->pointer.y / scale};
}

bool panel_cell_at(const View *v, Cell *cell) {
    Cell cells[CELLS_MOST];
    const int count = panel_cells(v, cells);
    for (int i = 0; i < count; i++)
        if (in_rect(cells[i].place, panel_point(v))) {
            *cell = cells[i];
            return true;
        }
    return false;
}

static int digits_of(int number) {
    int count = 1;
    while (number /= 10) count++;
    return count;
}

enum { COIN = 26, COIN_OUT = 12 }; // its size, and how much of it is outside of the box

static Rect credits_box(const View *v) {
    const int digits = digits_of(v->credits), w = 12 * (digits < 4 ? 4 : digits) + COIN + 10; // with the coin
    return (Rect){v->layers[LAYER_PANEL].picture.width - BORDER - w, BORDER, w, 26};
}

static Rect power_box(const View *v) {
    const Player *p = v->match->players + v->player;
    const int w = 42 + 12 * (digits_of(p->power_used) + digits_of(p->power_made));
    return (Rect){credits_box(v).x - 6 - w, BORDER, w, 26};
}

static Rect menu_box(const View *v) { return (Rect){power_box(v).x - 6 - 40, BORDER, 40, 26}; }

bool panel_menu_at(const View *v) { return in_rect(menu_box(v), panel_point(v)); }

bool panel_covers(const View *v) {
    Cell cell;
    const Point p = panel_point(v);
    return panel_menu_at(v) || panel_cell_at(v, &cell) || in_rect(credits_box(v), p) || in_rect(power_box(v), p);
}

// ---- The picture ----

static void panel_colors(View *v) {
    static const uint8_t own[][4] = {
        [CLEAR] = {0, 0, 0, 0},           [SHADE] = {16, 12, 10, 190},
        [WHITE] = {244, 236, 220, 255},   [DIM] = {176, 160, 136, 255},
        [SAND] = {228, 172, 96, 255},     [EDGE_DARK] = {40, 25, 9, 255},
        [EDGE] = {194, 138, 57, 255},     [EDGE_LIGHT] = {255, 213, 123, 255},
        [INSIDE] = {41, 44, 48, 255},     [UNDER] = {25, 24, 20, 255},
        [CHOSEN] = {255, 189, 56, 255},   [PRICE] = {255, 220, 132, 255},
        [TOO_MUCH] = {255, 131, 114, 255}, [DONE] = {115, 222, 255, 255},
        [READY] = {157, 250, 89, 255},    [ON] = {63, 92, 42, 255},
        [GREY] = {150, 156, 163, 255},    [AWAY] = {22, 27, 32, 170},
        [COIN_DARK] = {48, 26, 4, 255},   [COIN_DARK + 1] = {96, 56, 12, 255},
        [COIN_DARK + 2] = {150, 100, 26, 255}, [COIN_DARK + 3] = {176, 125, 34, 255},
        [COIN_DARK + 4] = {206, 150, 48, 255}, [COIN_DARK + 5] = {255, 240, 190, 255}};
    _Static_assert(COIN_DARK + 5 < SMALL_GROUND, "no room for the colours");
    // Those of the small map of the original.
    static const uint8_t ground[GROUND_KINDS] = {88, 28, 92, 89, 30, 29, 12, 133, 215, 216, 133, 133, 133, 50};
    uint8_t(*to)[4] = v->layers[LAYER_PANEL].colors;
    memcpy(to, own, sizeof own);
    for (int i = 0; i < GROUND_KINDS; i++) {
        memcpy(to[SMALL_GROUND + i], v->art->colors[ground[i]], 3);
        to[SMALL_GROUND + i][3] = 255;
    }
    for (int i = 0; i < 6; i++) {
        memcpy(to[SMALL_HOUSE + i], v->art->colors[HOUSE_FIRST + HOUSE_STEP * i], 3);
        to[SMALL_HOUSE + i][3] = 255;
    }
}

static void panel_box(Surface s, Rect r, int inside) {
    box(s, (Rect){r.x + 1, r.y + 2, r.w, r.h}, SHADE);
    box(s, r, EDGE_DARK);
    box(s, (Rect){r.x + 1, r.y + 1, r.w - 2, r.h - 2}, EDGE);
    box(s, (Rect){r.x + 4, r.y + 1, r.w - 8, 1}, EDGE_LIGHT);
    box(s, (Rect){r.x + 2, r.y + 2, r.w - 4, r.h - 4}, inside);
}

static void paint_small_map(View *v, Surface s) {
    const Match *m = v->match;
    const Rect r = small_map(v);
    panel_box(s, (Rect){r.x - 2, r.y - 2, r.w + 4, r.h + 4}, UNDER);
    for (int y = 0; y < r.h; y++)
        for (int x = 0; x < r.w; x++) {
            const Tile *tile = m->tiles + y * m->height / r.h * m->width + x * m->width / r.w;
            const int owner = tile->building != NOWHERE         ? m->buildings[tile->building].player
                              : tile->ground == GROUND_WALL ? tile->owner
                                                                : NOBODY;
            dot(s, r.x + x, r.y + y,
                owner == NOBODY ? SMALL_GROUND + tile->ground : SMALL_HOUSE + color_of(m, owner));
        }
    for (int i = 0; i < m->width * m->height; i++)
        if (m->tiles[i].ground == GROUND_BLOOM)
            box(s, (Rect){r.x + i % m->width * r.w / m->width - 1, r.y + i / m->width * r.h / m->height - 1, 3, 3}, CHOSEN);
    // At least two dots, so that one is seen on a large map.
    for (int i = 0; i < m->unit_count; i++)
        if (m->units[i].id && !unit_inside(m->units + i))
            box(s, (Rect){r.x + m->units[i].x / TILE * r.w / m->width,
                          r.y + m->units[i].y / TILE * r.h / m->height, 2, 2},
                SMALL_HOUSE + color_of(m, m->units[i].player));
    // For some seconds after a hit a frame blinks there.
    const Player *p = m->players + v->player;
    if (p->hit != NOWHERE && m->tick - p->hit_tick < 5 * TICKS && m->tick / 15 % 2) {
        const Rect at = {r.x + p->hit % m->width * r.w / m->width - 4, r.y + p->hit / m->width * r.h / m->height - 4, 9, 9};
        frame(s, at, TOO_MUCH, TOO_MUCH);
        frame(s, (Rect){at.x + 1, at.y + 1, 7, 7}, TOO_MUCH, TOO_MUCH);
    }
    const double each_x = (double)r.w / (m->width * TILE_DOTS);
    const double each_y = (double)r.h / (m->height * TILE_DOTS);
    double left = fmax(v->x, 0) * each_x, top = fmax(v->y, 0) * each_y;
    double right = fmin((v->x + (double)v->width / v->zoom) * each_x, r.w);
    double bottom = fmin((v->y + (double)v->height / v->zoom) * each_y, r.h);
    frame(s, (Rect){r.x + whole(left), r.y + whole(top), whole(right) - whole(left),
                    whole(bottom) - whole(top)}, WHITE, WHITE);
}

// Gives the row behind it; what is too long goes on there, from a space on.
static int line(Surface s, int row, int color, const char *text) {
    const int most = (s.width - 14) / 6 > 1 ? (s.width - 14) / 6 : 1;
    while (*text) {
        int columns = small_columns(text), next = columns;
        if (columns > most) {
            for (columns = most; columns > most / 2 && text[columns] != ' '; columns--)
                ;
            next = text[columns] == ' ' ? columns + 1 : columns;
        }
        box(s, (Rect){3, 3 + 11 * row, columns * 6 + 5, 11}, SHADE);
        small_text(s, 6, 5 + 11 * row++, columns, color, text);
        text += next;
    }
    return row;
}

static void selected_text(const View *v, char *text, size_t room) {
    const Building *b = match_building(v->match, v->building);
    if (b) {
        const BuildingRule *rule = building_rules + b->type;
        snprintf(text, room, "Selected: %s, %d of %d hit points", rule->name, b->hitpoints, rule->hitpoints);
        return;
    }
    int count[UNIT_TYPES] = {0}, all = 0;
    for (int i = 0; i < v->selected.count; i++) {
        const Unit *u = match_unit(v->match, v->selected.ids[i]);
        if (u)
            count[u->type]++, all++;
    }
    size_t at = (size_t)snprintf(text, room, all ? "Selected:" : "Nothing selected");
    for (int i = 0, any = 0; i < UNIT_TYPES; i++)
        if (count[i] && at < room)
            at += (size_t)snprintf(text + at, room - at, "%s %d %s", any++ ? "," : "", count[i],
                                   unit_rules[i].name);
}

// Digits of 3 by 5 dots, on a dark ground.
static void tag(Surface s, int number, int x, int y, int color) {
    static const uint8_t shapes[10][5] = {{7, 5, 5, 5, 7}, {2, 6, 2, 2, 7}, {7, 1, 7, 4, 7}, {7, 1, 7, 1, 7},
                                          {5, 5, 7, 1, 1}, {7, 4, 7, 1, 7}, {7, 4, 7, 5, 7}, {7, 1, 2, 2, 2},
                                          {7, 5, 7, 5, 7}, {7, 5, 7, 1, 7}};
    const int digits = digits_of(number);
    box(s, (Rect){x, y, 4 * digits + 3, 7}, INSIDE);
    for (int i = digits - 1; i >= 0; i--, number /= 10)
        for (int k = 0; k < 15; k++)
            if (shapes[number % 10][k / 3] >> (2 - k % 3) & 1)
                dot(s, x + 2 + 4 * i + k % 3, y + 1 + k / 3, color);
}

// Those of the small letters, scale times as large.
static void number_text(Surface s, int number, int x, int y, int scale, int color) {
    for (int i = digits_of(number) - 1; i >= 0; i--, number /= 10)
        for (int k = 0; k < 35; k++)
            if (small_dot((char)('0' + number % 10), k % 5, k / 5))
                box(s, (Rect){x + (6 * i + k % 5) * scale, y + k / 5 * scale, scale, scale}, color);
}

static void banner(Surface s, const char *text) {
    const int letters = (int)strlen(text), scale = (s.width - 20) / (6 * letters + 4) >= 3 ? 3 : 2;
    const int w = 6 * scale * letters + 4 * scale, h = 13 * scale, x = (s.width - w) / 2, y = s.height / 3 - h / 2;
    panel_box(s, (Rect){x, y, w, h}, INSIDE);
    for (int i = 0; i < letters; i++)
        for (int k = 0; k < 5 * SMALL_ROWS; k++)
            if (small_dot(text[i], k % 5, k / 5))
                box(s, (Rect){x + (6 * i + 2 + k % 5) * scale + scale / 2, y + (3 + k / 5) * scale, scale, scale}, WHITE);
}

static void sign(Surface s, const char *const *rows, int count, int x, int y, int scale, int color) {
    for (int row = 0; row < count; row++)
        for (int column = 0; rows[row][column]; column++)
            if (rows[row][column] == '#')
                box(s, (Rect){x + column * scale, y + row * scale, scale, scale}, color);
}

// A coin of the empire, with the golden lion of House Corrino under its crown.
static void coin(Surface s, int x, int y) {
    static const char *const rows[COIN] = {
        "..........wwllll..........", ".......wwwwddddllll.......", "......wwdddffffdddll......",
        "....wwddffffffffffddll....", "...wwddffwffwffwfffddll...", "...wdffffwwwwwwwkffffdg...",
        "..wddffffkkkkkkkgffffddg..", ".wwdfffflllgggdgggffffmgg.", ".wdfffflllldkgdggdgffffmg.",
        ".wdffflkllllkggdggdgfffmg.", "wwdffllllllllggdggdggffmgg", "wdffllllllllggdggdggdkffmg",
        "ldffklllllllgdggdggdgkfflm", "ldfflllllllgdggdggdggkfflm", "ldfffkkkllgdggdggdggdkfflm",
        "lldfflllllgdggdggdggkkflmm", ".ldffflllgdggdggdggdkfflm.", ".ldffffkggdggdggdggkkfflm.",
        ".lldfffffgdggdggdggkfflmm.", "..lddfffffggdggdggkkfllm..", "...ldffffffkgdggkkkfflm...",
        "...llddffffffkkkkffllmm...", "....lgdmffffffffffllmm....", "......ggmmmfffflllmm......",
        ".......ggggmlllmmmm.......", "..........ggmmmm.........."};
    static const char letters[] = "kdfmglw"; // from dark to light
    static const uint8_t shades[] = {COIN_DARK, COIN_DARK + 1, COIN_DARK + 2, COIN_DARK + 3, COIN_DARK + 4, EDGE_LIGHT, COIN_DARK + 5};
    for (int i = 0; i < COIN * COIN; i++) {
        const char c = rows[i / COIN][i % COIN];
        if (c != '.')
            dot(s, x + i % COIN, y + i / COIN, shades[strchr(letters, c) - letters]);
    }
}

static void paint_numbers(View *v, Surface s) {
    static const char *const bolt[8] = {"...###", "..###.", ".###..", "######", "..###.", "..##..", ".##...", ".#...."};
    const Player *p = v->match->players + v->player;
    const Rect money = credits_box(v), power = power_box(v);
    const Rect menu = menu_box(v);
    panel_box(s, menu, INSIDE);
    small_text(s, menu.x + 9, menu.y + 10, 4, v->inside && panel_menu_at(v) ? CHOSEN : WHITE, "MENU");
    panel_box(s, (Rect){money.x + COIN_OUT, money.y, money.w - COIN_OUT, money.h}, INSIDE);
    coin(s, money.x, money.y);
    number_text(s, v->credits, money.x + money.w - 5 - 12 * digits_of(v->credits), money.y + 6, 2, WHITE);
    panel_box(s, power, INSIDE);
    sign(s, bolt, 8, power.x + 7, power.y + 5, 2, CHOSEN);
    const int slash = power.x + 25 + 12 * digits_of(p->power_used);
    number_text(s, p->power_used, power.x + 25, power.y + 6, 2, p->power_used > p->power_made ? TOO_MUCH : WHITE);
    for (int i = 0; i < 7; i++)
        box(s, (Rect){slash + 7 - i, power.y + 6 + 2 * i, 2, 2}, GREY);
    number_text(s, p->power_made, slash + 11, power.y + 6, 2, WHITE);
}

// The colours of the game that a picture has get places of their own here.
static void picture(View *v, Surface s, int number, int x, int y, uint8_t *place, int *used) {
    const Shape *shape = v->art->sprites + number;
    uint8_t(*colors)[4] = v->layers[LAYER_PANEL].colors;
    for (int i = 0; shape->pixels && i < shape->width * shape->height; i++) {
        const int c = shape->pixels[i];
        if (!c)
            continue;
        if (!place[c]) {
            if (*used == 256)
                continue;
            place[c] = (uint8_t)(*used)++;
            memcpy(colors[place[c]], v->art->colors[c], 3);
            colors[place[c]][3] = 255;
        }
        dot(s, x + i % shape->width, y + i / shape->width, place[c]);
    }
}

static const char *palace_name(House house) {
    const PalaceWeapon weapon = palace_weapon(house);
    return weapon == PALACE_MISSILE ? "Death Hand" : weapon == PALACE_FREMEN ? "Fremen" : "Saboteur";
}

static void palace_hint(const View *v, const Building *b, char *text, size_t room) {
    static const char *const does[] = {"click, then where it goes", "click, and they come and fight on their own",
                                       "click, and it comes out; send it to a building"};
    const House house = v->match->players[v->player].house;
    snprintf(text, room, "%s: %s", palace_name(house),
             b->due                           ? "not ready yet"
             : v->match->tick < v->match->peace ? "not before the fighting begins"
                                              : does[palace_weapon(house)]);
}

static void hint(const View *v, Surface s, const Building *b, const Cell *cell) {
    char text[200];
    size_t at = 0;
    const bool yard = b->type == BUILDING_CONSTRUCTION_YARD;
    if (cell->kind == CELL_PALACE)
        palace_hint(v, b, text, sizeof text);
    else if (cell->kind == CELL_SHIP)
        snprintf(text, sizeof text, "%s", b->due      ? "The ship brings all that is ordered until it lands"
                                          : b->landed ? "They come out one by one"
                                                      : "Order something, and a ship comes");
    else if (b->type == BUILDING_STARPORT)
        snprintf(text, sizeof text, "%s: %d for sale, usually for %d", unit_rules[cell->product].name,
                 (int)v->match->stock[cell->product], unit_rules[cell->product].cost);
    else if (cell->kind == CELL_REPEAT)
        at = (size_t)snprintf(text, sizeof text, "Repeat: %s", b->repeat ? "on" : "off");
    else if (cell->kind == CELL_UPGRADE)
        at = (size_t)snprintf(text, sizeof text, "%s", b->upgrading ? "Stop the upgrade" : "Upgrade for more products");
    else {
        at = (size_t)snprintf(text, sizeof text, "%s", yard ? building_rules[cell->product].name : unit_rules[cell->product].name);
        const uint32_t needs = (yard ? building_needs(cell->product, v->match->players[v->player].house)
                                     : unit_rules[cell->product].needs) & ~v->match->players[v->player].built;
        for (int i = 0, any = 0; i < BUILDING_TYPES; i++)
            if (needs >> i & 1 && at < sizeof text)
                at += (size_t)snprintf(text + at, sizeof text - at, "%s%s", any++ ? ", " : ": needs ", building_rules[i].name);
        if (yard && b->ready && b->queue[0] == cell->product && at < sizeof text)
            at += (size_t)snprintf(text + at, sizeof text - at, ": ready, click and place it");
    }
    if (b->waiting && at < sizeof text && (cell->kind == CELL_UPGRADE ? b->upgrading : b->queue_count && b->queue[0] == cell->product))
        snprintf(text + at, sizeof text - at, ": waits for credits");
    Cell first[CELLS_MOST];
    panel_cells(v, first);
    const int w = 6 * small_columns(text) + 5, x = first[0].place.x - w - 4;
    box(s, (Rect){x, cell->place.y + 4, w, 11}, SHADE);
    small_text(s, x + 3, cell->place.y + 6, small_columns(text), WHITE, text);
}

static void paint_palace(View *v, Surface s, const Building *b, Rect r, bool pointed, uint8_t *place, int *used) {
    enum { MISSILE = 278, FREMEN = 94, SABOTEUR = 96 };
    const PalaceWeapon weapon = palace_weapon(v->match->players[v->player].house);
    const bool ready = !b->due, blink = v->match->tick / 20 % 2;
    char text[16];
    panel_box(s, r, ready ? ON : INSIDE);
    if (pointed || v->launching)
        frame(s, r, v->launching ? READY : WHITE, v->launching ? READY : WHITE);
    if (weapon == PALACE_MISSILE)
        picture(v, s, MISSILE, r.x + 14, r.y + 5, place, used);
    else
        picture(v, s, weapon == PALACE_FREMEN ? FREMEN : SABOTEUR, r.x + 2, r.y + 2, place, used);
    snprintf(text, sizeof text, ready ? "READY" : "%d:%02d", b->due / 60, b->due % 60);
    small_text(s, r.x + 53 - 3 * small_columns(text), r.y + 9, small_columns(text), ready ? blink ? READY : WHITE : GREY, text);
    box(s, (Rect){r.x + 36, r.y + r.h - 6, 32, 3}, UNDER);
    box(s, (Rect){r.x + 36, r.y + r.h - 6, building_done(v->match, b) / 8, 3}, ready ? READY : DONE);
}

static void paint_ship(const View *v, Surface s, const Building *b, Rect r) {
    char text[16];
    snprintf(text, sizeof text, b->due ? "SHIP %d:%02d" : b->landed ? "LANDED" : "NO SHIP", b->due / 60, b->due % 60);
    panel_box(s, r, b->landed ? ON : INSIDE);
    small_text(s, r.x + (r.w - 6 * small_columns(text)) / 2, r.y + 4, small_columns(text), b->due || b->landed ? WHITE : GREY, text);
    if (b->due)
        box(s, (Rect){r.x + 3, r.y + r.h - 4, (r.w - 6) * building_done(v->match, b) / 256, 2}, DONE);
}

static void paint_cells(View *v, Surface s) {
    static const char *const loop[10] = {"..####..#", ".#....#.#", "#......##", "#.....###", "#........",
                                         "........#", "###.....#", "##......#", "#.#....#.", "#..####.."};
    static const char *const up[8] = {"...#...", "..###..", ".##.##.", "##...##", "...#...", "..###..", ".##.##.", "##...##"};
    Cell cells[CELLS_MOST], hovered;
    uint8_t place[256] = {0};
    int used = PICTURES;
    const Building *b = shown(v);
    const int count = panel_cells(v, cells), credits = v->match->players[v->player].credits;
    const bool yard = b && b->type == BUILDING_CONSTRUCTION_YARD, blink = v->match->tick / 20 % 2;
    const bool hover = v->inside && panel_cell_at(v, &hovered);
    for (int i = 0; i < count; i++) {
        const Rect r = cells[i].place;
        const int product = cells[i].product;
        const bool pointed = hover && r.x == hovered.place.x && r.y == hovered.place.y;
        if (cells[i].kind == CELL_PALACE) {
            paint_palace(v, s, b, r, pointed, place, &used);
        } else if (cells[i].kind == CELL_SHIP) {
            paint_ship(v, s, b, r);
        } else if (cells[i].kind == CELL_REPEAT) {
            panel_box(s, r, b->repeat ? ON : INSIDE);
            sign(s, loop, 10, r.x + r.w / 2 - 4, r.y + 4, 1, b->repeat ? READY : pointed ? WHITE : GREY);
        } else if (cells[i].kind == CELL_UPGRADE) {
            const int price = building_rules[b->type].cost / 2;
            panel_box(s, r, b->upgrading ? ON : INSIDE);
            sign(s, up, 8, r.x + 9, r.y + 5, 1, pointed ? WHITE : PRICE);
            number_text(s, price, r.x + 33 - 3 * digits_of(price), r.y + 5, 1, WHITE);
            if (b->upgrading || b->upgrade)
                box(s, (Rect){r.x + 2, r.y + r.h - 4, (r.w - 4) * b->upgrade / 20, 2}, b->waiting ? TOO_MUCH : DONE);
        } else {
            const bool first = b->queue_count && b->queue[0] == product, ready = first && b->ready;
            const bool port = b->type == BUILDING_STARPORT, work = first && !b->upgrading && !port;
            const int price = building_price(v->match, b, product);
            const int waiting = building_queued(b, product);
            box(s, r, UNDER);
            if (port ? waiting || pointed : first || pointed)
                box(s, r, port ? waiting ? CHOSEN : WHITE : ready && yard ? (blink || v->placing ? READY : UNDER) : first ? CHOSEN : WHITE);
            picture(v, s, yard ? building_icon(product) : unit_icons[product], r.x + 2, r.y + 2, place, &used);
            if (!building_offers(v->match, b, product))
                for (int k = 0; k < 32 * 24; k++)
                    if ((k + k / 32) & 1)
                        dot(s, r.x + 2 + k % 32, r.y + 2 + k / 32, UNDER);
            if (waiting)
                tag(s, waiting, r.x + 2, r.y + 2, WHITE);
            if (port) // what is left there
                tag(s, v->match->stock[product], r.x + 31 - 4 * digits_of(v->match->stock[product]), r.y + 2, DONE);
            tag(s, price, r.x + 31 - 4 * digits_of(price), r.y + (work ? 15 : 19), (first && !port) || price <= credits ? PRICE : TOO_MUCH);
            if (work) {
                box(s, (Rect){r.x + 2, r.y + 23, 32, 3}, UNDER);
                box(s, (Rect){r.x + 2, r.y + 23, building_done(v->match, b) / 8, 3},
                    ready ? READY : b->waiting ? TOO_MUCH : DONE);
            }
        }
    }
    if (hover && !v->placing && !v->launching)
        hint(v, s, b, &hovered);
}

// What has just happened, or NULL.
static const char *notice(const View *v) {
    enum { SEEN = 6 * TICKS };
    static const char *const texts[] = {[NOTICE_DELIVERY] = "The ship has landed at the starport",
                                        [NOTICE_PALACE] = "The weapon of the palace is ready",
                                        [NOTICE_FREMEN] = "The Fremen have come to help",
                                        [NOTICE_MISSILE] = "A missile is on its way!"};
    const Player *p = v->match->players + v->player;
    if (v->launching)
        return "Click where the missile is to come down; the right button takes it back";
    return p->notice && v->match->tick - p->notice_tick < SEEN ? texts[p->notice] : NULL;
}

void panel_paint(View *v) {
    const Surface s = v->layers[LAYER_PANEL].picture;
    char text[256];
    panel_colors(v);
    memset(s.pixels, CLEAR, (size_t)s.pitch * s.height);
    int row = 0;
    if (v->text && v->line)
        row = line(s, row, SAND, v->line);
    if (notice(v))
        row = line(s, row, v->match->players[v->player].notice == NOTICE_MISSILE ? TOO_MUCH : READY, notice(v));
    if (v->text) {
        selected_text(v, text, sizeof text);
        row = line(s, row, v->selected.count || v->building ? WHITE : DIM, text);
    }
    if (v->note)
        line(s, row, READY, v->note);
    paint_small_map(v, s);
    paint_numbers(v, s);
    paint_cells(v, s);
    if (v->banner)
        banner(s, v->banner);
}
