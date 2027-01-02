// The pages of the launcher over a battle, made of what is in pieces.h.
#include "look.h"
#include "pieces.h"
#include "settings.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const uint8_t look_ground[3] = {30, 22, 14};
uint8_t look_colors[1024];

#define ROW(place) [SAVED_FIRST + (place)] = {IN, ROWS + 20 * (place), ROW_WIDTH, 17}
// The page of a match: the maps on the left, and on the right who plays and how.
enum { LIST_TOP = TOP + 26, LIST_ROW = 15, LIST_WIDTH = 136, VIEW = 128, VIEW_X = OUT - VIEW, MATCH_HIGH = 240 };
enum { ASIDE = 340, ASIDE_IN = ASIDE + 16, ASIDE_WIDTH = 281, ASIDE_OUT = ASIDE + ASIDE_WIDTH - 16 };
enum { PLAYER_TOP = TOP + 27, PLAYER_ROW = 22, FIELDS = ASIDE_IN + 48, MORE_TOP = PLAYER_TOP + 4 * PLAYER_ROW + 10, MORE_X = ASIDE_OUT - 117 };
enum { THIRD_ASIDE = 79, LAST_ROW = TOP + 202 };
#define MAP(place) [MAP_ITEMS + (place)] = {IN + 2, LIST_TOP + 2 + LIST_ROW * (place), LIST_WIDTH - 4, LIST_ROW}
#define OTHER(number)                                                                              \
    [OTHER_ITEMS + OTHER_EACH * (number)] = {FIELDS, PLAYER_TOP + PLAYER_ROW * ((number) + 1), 84, 17}, \
    {FIELDS + 88, PLAYER_TOP + PLAYER_ROW * ((number) + 1), 46, 17},                               \
    {FIELDS + 138, PLAYER_TOP + PLAYER_ROW * ((number) + 1), 46, 17},                              \
    {FIELDS + 188, PLAYER_TOP + PLAYER_ROW * ((number) + 1), 13, 17}
enum { VERSIONS = TOP + 46, QUESTIONS = TOP + 142, SCREEN = TOP + 32, FILES = SCREEN + 42 };
static const Rect places[MENU_ITEMS] = {[TOP_CLASSIC] = {LEFT, TOP, RIGHT - LEFT, 63},
                                        [TOP_ENHANCED] = {LEFT, TOP + 72, RIGHT - LEFT, 63},
                                        [TOP_SETTINGS] = {LEFT, TOP + 148, 149, 23},
                                        [TOP_EXIT] = {SECOND, TOP + 148, 149, 23},
                                        [CLASSIC_100] = {IN, VERSIONS, 59, 17},
                                        [CLASSIC_107] = {IN, VERSIONS + 22, 59, 17},
                                        [CLASSIC_107PLUS] = {IN, VERSIONS + 44, 59, 17},
                                        [QUESTIONS_ON] = {IN, QUESTIONS, 31, 17},
                                        [QUESTIONS_OFF] = {IN + 34, QUESTIONS, 35, 17},
                                        [CLASSIC_PLAY] = {IN, TOP + 172, HALF, 23},
                                        [CLASSIC_BACK] = {SECOND, TOP + 172, HALF, 23},
                                        MAP(0), MAP(1), MAP(2), MAP(3), MAP(4), MAP(5), MAP(6), MAP(7), MAP(8),
                                        [SIDE_ITEM] = {VIEW_X, LIST_TOP + VIEW + 9, VIEW, 17},
                                        [HOUSE_ITEM] = {FIELDS, PLAYER_TOP, 84, 17},
                                        OTHER(0), OTHER(1), OTHER(2),
                                        [OTHER_ADD] = {FIELDS, 0, 201, 17}, // below the others: place_of
                                        [CREDIT_ITEM] = {MORE_X, MORE_TOP, 117, 17},
                                        [FOG_ITEM] = {MORE_X, MORE_TOP + PLAYER_ROW, 117, 17},
                                        [WORM_ITEM] = {MORE_X, MORE_TOP + 2 * PLAYER_ROW, 117, 17},
                                        [ENHANCED_PLAY] = {ASIDE_IN, LAST_ROW, THIRD_ASIDE, 23},
                                        [ENHANCED_LOAD] = {ASIDE_IN + THIRD_ASIDE + 6, LAST_ROW, THIRD_ASIDE, 23},
                                        [ENHANCED_BACK] = {ASIDE_IN + 2 * (THIRD_ASIDE + 6), LAST_ROW, THIRD_ASIDE, 23},
                                        ROW(0), ROW(1), ROW(2), ROW(3), ROW(4), ROW(5), ROW(6), ROW(7),
                                        [SAVED_BACK] = {IN + ROW_WIDTH - HALF, ROWS + 20 * SAVED_PLACES + 4, HALF, 23},
                                        [FULL_ON] = {OUT - 69, SCREEN - 2, 31, 17},
                                        [FULL_OFF] = {OUT - 35, SCREEN - 2, 35, 17},
                                        [FILES_CHANGE] = {OUT - 69, FILES - 2, 69, 17},
                                        [SETTINGS_BACK] = {SECOND, TOP + 128, HALF, 23},
                                        [ASK_FULL] = {IN, TOP + 80, HALF, 23},
                                        [ASK_WINDOW] = {SECOND, TOP + 80, HALF, 23}};

static Rect place_of(MenuItem item) {
    Rect place = places[item];
    if (item == OTHER_ADD)
        place.y = PLAYER_TOP + PLAYER_ROW * (choices.opponents + 1);
    return place;
}

int look_scale(int width, int height) {
    int scale =
        width / LOOK_WIDTH < height / LOOK_HEIGHT ? width / LOOK_WIDTH : height / LOOK_HEIGHT;
    return scale ? scale : 1;
}

Point look_size(int width, int height) {
    const int scale = look_scale(width, height);
    Point size = {width / scale, height / scale};
    if (size.x < LOOK_WIDTH)
        size.x = LOOK_WIDTH;
    if (size.y < LOOK_HEIGHT)
        size.y = LOOK_HEIGHT;
    return size;
}

MenuItem look_item(const Menu *m, Point p) {
    for (MenuItem i = 0; i < MENU_ITEMS; i++)
        if (menu_page(i) == m->page && menu_there(i) && in_rect(place_of(i), p))
            return i;
    return NO_ITEM;
}

// To the nearest row above or below in the same panel, and there to the nearest item;
// or along the row, and from its end to the nearest row of the other panel.
MenuItem look_next(const Menu *m, MenuKey arrow) {
    const Rect from = place_of(m->item);
    const int x = from.x + from.w / 2, y = from.y + from.h / 2;
    const bool along = arrow == KEY_LEFT || arrow == KEY_RIGHT;
    const int way = arrow == KEY_LEFT || arrow == KEY_UP ? -1 : 1;
    MenuItem best = m->item;
    int least = 1 << 30;
    for (MenuItem i = 0; i < MENU_ITEMS; i++) {
        if (menu_page(i) != m->page || i == m->item || !menu_there(i))
            continue;
        const bool over = menu_aside(i) != menu_aside(m->item);
        const Rect to = place_of(i);
        int dx = to.x + to.w / 2 - x, dy = to.y + to.h / 2 - y;
        int distance = along && over ? (dx * way > 0 ? 1000000 + 1000 * (dy < 0 ? -dy : dy) + dx * way : 0)
                       : along ? dx * way : dy * 1000 * way + (dx < 0 ? -dx : dx);
        if ((along && dy && !over) || (!along && (over || dy * way <= 0)) || distance <= 0 || distance >= least)
            continue;
        least = distance;
        best = i;
    }
    return best;
}

float look_light(const Menu *m) { return m->page == PAGE_TOP ? .88f : .76f; }

// ---- Pieces ----

// A card has its name in letters twice as large, and lines about it below.
static const char *const *card(const Menu *m, MenuItem item) {
    static const char *const classic[] = {"The game as Westwood made it", "1.0.0   1.0.7   1.0.7+",
                                          NULL};
    static const char *const unlinked[] = {"The game as Westwood made it",
                                           "First link the folder of your copy", NULL};
    static const char *const skirmish[] = {"Skirmish against the computer", "In development", NULL};
    return item == TOP_ENHANCED  ? skirmish
           : item != TOP_CLASSIC ? NULL
           : menu_ready(m, item) ? classic
                                 : unlinked;
}

static void item_draw(const Menu *m, Surface s, MenuItem item) {
    const Rect b = place_of(item);
    const bool ready = menu_ready(m, item), choice = menu_choice(item);
    const char *const *lines = card(m, item);
    const bool map = item >= MAP_ITEMS && item < SIDE_ITEM, row = item == FILES_CHANGE || menu_row(item) || (item >= MATCH_FIRST && item < MATCH_END);
    piece_item(s, b, map ? PIECE_LINE : choice ? PIECE_CHOICE : row ? PIECE_ROW : PIECE_BUTTON,
               (m->item == item ? ITEM_HERE : 0) | (ready ? ITEM_READY : 0) | (choice && menu_holds(m, item) ? ITEM_HELD : 0),
               menu_name(m, item), lines ? 2 : 1);
    for (int i = 0; lines && lines[i]; i++)
        piece_centred(s, b.x + b.w / 2, b.y + 34 + 11 * i, ready ? GOLD + 3 : DIM + 3, lines[i]);
}

static void items_draw(const Menu *m, Surface s) {
    for (MenuItem i = 0; i < MENU_ITEMS; i++)
        if (menu_page(i) == m->page && i != m->item && menu_there(i))
            item_draw(m, s, i);
    item_draw(m, s, m->item); // its frame lies over the others
}

static void bar(const Menu *m, Surface s) {
    const char *path, *where = menu_where(m, &path);
    piece_bar(s, m->page != PAGE_FILES ? m->message : "", where, path, menu_keys(m));
}

// ---- Pages ----

// On the right, what there is to say about a version.
static void version_draw(Surface s, const Engine *e) {
    enum { X = 340, WIDTH = 281, COLUMNS = 41 };
    int lines = 0;
    while (e->lines[lines])
        lines++;
    piece_panel(s, (Rect){X, TOP, WIDTH, 67 + 14 * lines}, e->heading);
    int y = TOP + 30;
    for (int i = 0; i < lines; i++, y += 14) {
        box(s, (Rect){X + 14, y + 2, 3, 3}, HARVEST);
        piece_words(s, X + 23, y, TEXT, e->lines[i]);
    }
    piece_paragraph(s, X + 14, y + 6, COLUMNS, FAINT, e->note);
}

static void classic_draw(const Menu *m, Surface s) {
    piece_panel(s, (Rect){LEFT, TOP, RIGHT - LEFT, 210}, "CLASSIC");
    piece_part(s, IN, TOP + 30, "VERSION");
    for (MenuItem i = CLASSIC_100; i <= CLASSIC_107PLUS; i++)
        piece_words(s, IN + 70, places[i].y + 5, menu_holds(m, i) ? TEXT : FAINT,
              menu_ready(m, i) ? menu_engine(m, i)->about : "Its files are not there");
    piece_part(s, IN, QUESTIONS - 16, "MANUAL QUESTIONS");
    piece_paragraph(s, IN + 80, QUESTIONS, 32, FAINT,
              m->questions ? "The game asks for a word from its manual, as in 1992"
                           : "The game does not ask for words from its manual");
    const Engine *e = menu_engine(m, m->item);
    version_draw(s, e ? e : m->version);
}

// The chosen map from above, with the places to start; of a random one nobody knows.
static void map_draw(Surface s) {
    const Rect r = {VIEW_X, LIST_TOP + 1, VIEW, VIEW};
    const MapInfo *map = choices.map ? maps + choices.map - 1 : NULL;
    box(s, r, FIELD);
    for (int i = 0; map && i < VIEW * VIEW; i++)
        dot(s, r.x + i % VIEW, r.y + i / VIEW,
            LAND_COLORS + (int)map_land(map, i / VIEW * map->side / VIEW * map->side + i % VIEW * map->side / VIEW));
    for (int i = 0; map && i < MAP_STARTS; i++) {
        const int x = r.x + map->starts[i] % map->side * VIEW / map->side, y = r.y + map->starts[i] / map->side * VIEW / map->side;
        box(s, (Rect){x - 3, y - 3, 7, 7}, EDGE);
        box(s, (Rect){x - 2, y - 2, 5, 5}, WHITE_MARK);
    }
    if (!map)
        piece_letters(s, r.x + (VIEW - piece_wide(7, 0, "?")) / 2, r.y + (VIEW - 49) / 2, 7, 0, FIELD_EDGE, "?");
    frame(s, (Rect){r.x - 1, r.y - 1, r.w + 2, r.h + 2}, EDGE, EDGE);
    if (map) {
        char side[24];
        snprintf(side, sizeof side, "%d BY %d", map->side, map->side);
        piece_centred(s, r.x + VIEW / 2, LIST_TOP + VIEW + 14, FAINT, side);
    }
    piece_paragraph(s, IN, LIST_TOP + 166, (OUT - IN) / 6, TEXT,
                    map ? map->about : "Another landscape each time, made from a number as in the original game.");
}

static bool is_friend(int other) { return choices.others[other].team == 1; }

static void enhanced_draw(Surface s) {
    piece_panel(s, (Rect){LEFT, TOP, RIGHT - LEFT, MATCH_HIGH}, "MAP");
    const Rect list = {IN, LIST_TOP, LIST_WIDTH, (MAP_COUNT + 1) * LIST_ROW + 4};
    box(s, list, FIELD);
    frame(s, list, STONE + 2, FIELD_EDGE);
    map_draw(s);
    piece_panel(s, (Rect){ASIDE, TOP, ASIDE_WIDTH, MATCH_HIGH}, "PLAYERS");
    piece_part(s, ASIDE_IN, PLAYER_TOP + 5, "YOU");
    for (int i = 0; i < choices.opponents; i++) {
        const int y = PLAYER_TOP + PLAYER_ROW * (i + 1) + 5;
        piece_part(s, ASIDE_IN, y, is_friend(i) ? "ALLY" : "ENEMY");
        for (int row = -3; is_friend(i) && row <= 3; row++) // the mark of allies in a match
            box(s, (Rect){ASIDE_IN + 36 - 3 + abs(row), y + 3 + row, 7 - 2 * abs(row), 1}, EDGE);
        for (int row = -2; is_friend(i) && row <= 2; row++)
            box(s, (Rect){ASIDE_IN + 36 - 2 + abs(row), y + 3 + row, 5 - 2 * abs(row), 1}, WHITE_MARK);
    }
    piece_words(s, FIELDS + 142, PLAYER_TOP + 5, STONE + 3, "TEAM 1");
    box(s, (Rect){ASIDE_IN, MORE_TOP - 9, ASIDE_OUT - ASIDE_IN, 1}, FIELD_EDGE);
    static const char *const names[] = {"CREDITS", "EXPLORED MAP", "SANDWORMS"};
    for (int i = 0; i < 3; i++)
        piece_part(s, ASIDE_IN, MORE_TOP + PLAYER_ROW * i + 5, names[i]);
}

// A dot in the colour of the house on its field, over the field itself.
static void houses_draw(Surface s) {
    for (int i = -1; i < choices.opponents; i++) {
        const int house = i < 0 ? choices.house : choices.others[i].house;
        const Rect b = places[i < 0 ? HOUSE_ITEM : (MenuItem)(OTHER_ITEMS + OTHER_EACH * i)];
        if (house > 2)
            continue;
        box(s, (Rect){b.x + 5, b.y + 5, 7, 7}, EDGE);
        box(s, (Rect){b.x + 6, b.y + 6, 5, 5}, HOUSE_COLORS + house);
    }
}

static void saved_draw(Surface s) {
    piece_panel(s, (Rect){LEFT, TOP, ROW_WIDTH + 2 * (IN - LEFT), 26 + 20 * SAVED_PLACES + 37}, "SAVED MATCHES");
}

static void settings_draw(Surface s) {
    char folder[256];
    piece_panel(s, (Rect){LEFT, TOP, RIGHT - LEFT, 166}, "SETTINGS");
    piece_part(s, IN, SCREEN, "FULL SCREEN");
    piece_words(s, IN, SCREEN + 13, FAINT, "F11 switches at any time");
    box(s, (Rect){IN, SCREEN + 30, OUT - IN, 1}, FIELD_EDGE);
    piece_part(s, IN, FILES, "GAME FILES");
    piece_folder(folder, sizeof folder, 45, menu_folder());
    piece_words(s, IN, FILES + 19, TEXT, *folder ? folder : "none");
    piece_words(s, IN, FILES + 31, FAINT, menu_found());
}

static void screen_draw(Surface s) {
    piece_panel(s, (Rect){LEFT, TOP, RIGHT - LEFT, 118}, "YOUR GAME IS LINKED");
    piece_part(s, IN, TOP + 30, "PLAY IN FULL SCREEN?");
    piece_paragraph(s, IN, TOP + 46, 45, FAINT,
              "This is asked once. F11 switches at any time, and SETTINGS has it too.");
}

static void files_draw(const Menu *m, Surface s) {
    enum { WIDTH = 600, COLUMNS = (WIDTH - 32) / 6 };
    piece_panel(s, (Rect){LEFT, TOP, WIDTH, 243}, "THE FILES OF DUNE II");
    piece_part(s, IN, TOP + 30, "YOUR OWN COPY");
    int y =
        piece_paragraph(s, IN, TOP + 44, COLUMNS, TEXT,
                  "This program does not bring the files of the game: they are not ours to "
                  "give. It needs your own copy of Dune II, the folder with DUNE.PAK and the "
                  "other PAK files, in English. Version 1.0.0 or 1.0.7 will do: the other one is "
                  "made from it in memory. Your copy is only read.");
    piece_part(s, IN, y + 11, "WHERE IS IT?");
    y = piece_paragraph(s, IN, y + 25, COLUMNS, TEXT,
                  "Drop the folder on this window, or type its place here (Ctrl+V pastes it) and "
                  "press Enter.");
    const Rect b = {IN, y + 5, WIDTH - 32, 17};
    box(s, b, FIELD);
    frame(s, b, STONE + 2, FIELD_EDGE);
    // The end of a long path is what is being typed.
    const char *tail = m->path;
    for (int skip = small_columns(tail) - COLUMNS + 3; skip > 0; tail++)
        if (((unsigned char)tail[1] & 0xc0) != 0x80)
            skip--;
    piece_words(s, IN + 6, b.y + 5, TEXT, tail);
    if (m->tick / 20 % 2 == 0)
        box(s, (Rect){IN + 6 + 6 * small_columns(tail), b.y + 5, 5, 7}, TEXT);
    piece_paragraph(s, IN, b.y + 24, COLUMNS, HARVEST, m->message);
    y = TOP + 198;
    piece_part(s, IN, y, "LINKED NOW");
    for (int i = 0; i < 2; i++) {
        const FileSet set = i ? FILES_V107 : FILES_V100;
        char folder[512];
        int count;
        piece_folder(folder, sizeof folder, COLUMNS - 8, settings_folder(set));
        piece_words(s, IN, y + 14 + 12 * i, FAINT, i ? "1.0.7" : "1.0.0");
        piece_words(s, IN + 48, y + 14 + 12 * i, FAINT,
              !store_files(set, &count) ? "not there"
              : store_patched(set)
                  ? i ? "made from the files of 1.0.0" : "made from the files of 1.0.7"
                  : folder);
    }
}

void look_draw(const Menu *m, Surface s) {
    piece_colors(look_colors);
    for (int y = 0; y < s.height; y++)
        memset(s.pixels + (size_t)y * s.pitch, CLEAR, s.width);
    piece_title(s, look_colors);
    switch (m->page) {
    case PAGE_FILES: files_draw(m, s); break;
    case PAGE_CLASSIC: classic_draw(m, s); break;
    case PAGE_ENHANCED: enhanced_draw(s); break;
    case PAGE_SAVED: saved_draw(s); break;
    case PAGE_SETTINGS: settings_draw(s); break;
    case PAGE_SCREEN: screen_draw(s); break;
    default: break;
    }
    if (m->page != PAGE_FILES)
        items_draw(m, s);
    if (m->page == PAGE_ENHANCED)
        houses_draw(s);
    bar(m, s);
}
