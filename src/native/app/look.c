// The look: plaques of gold and panels of stone in a column on the left, over
// a battle. The letters are the launcher's own, because it writes before it
// has the game's files; only the title is the game's.
#include "look.h"
#include "settings.h"
#include "title.h"
#include <stdio.h>
#include <string.h>

typedef struct {
    int fill, light, dark, ink;
} Style;
enum {
    CLEAR, // 0: the battle
    EDGE,
    SHADE,
    BAR,
    BAR_TEXT,
    TEXT,
    TEXT_SHADE,
    FAINT,
    HARVEST,
    HARVEST_SHADE,
    RING,
    FIELD,
    FIELD_EDGE,
    GOLD,
    BRIGHT = GOLD + 4,
    DIM = BRIGHT + 4,
    STONE = DIM + 4,
    OWN_TITLE = STONE + 4,
    TITLE // and what follows: the colours of the game's title
};
#define STYLE(first) ((Style){(first), (first) + 1, (first) + 2, (first) + 3})
const uint8_t look_ground[3] = {30, 22, 14};
uint8_t look_colors[1024] = {
#define RGB(color, r, g, b) [4 * (color)] = r, g, b, 255
    RGB(EDGE, 16, 10, 4),
    [4 * SHADE] = 0,
    0,
    0,
    190,
    [4 * BAR] = 14,
    10,
    6,
    225,
    RGB(BAR_TEXT, 232, 214, 170),
    RGB(TEXT, 236, 220, 180),
    RGB(TEXT_SHADE, 20, 14, 8),
    RGB(FAINT, 176, 158, 128),
    RGB(HARVEST, 238, 196, 96),
    RGB(HARVEST_SHADE, 40, 20, 0),
    RGB(RING, 255, 240, 170),
    RGB(FIELD, 58, 48, 36),
    RGB(FIELD_EDGE, 124, 108, 84),
    RGB(GOLD, 176, 125, 34),
    RGB(GOLD + 1, 232, 190, 96),
    RGB(GOLD + 2, 96, 60, 12),
    RGB(GOLD + 3, 48, 26, 4),
    RGB(BRIGHT, 214, 164, 60),
    RGB(BRIGHT + 1, 255, 232, 150),
    RGB(BRIGHT + 2, 120, 76, 14),
    RGB(BRIGHT + 3, 150, 16, 8),
    RGB(DIM, 120, 96, 52),
    RGB(DIM + 1, 160, 136, 84),
    RGB(DIM + 2, 70, 48, 16),
    RGB(DIM + 3, 78, 56, 22),
    RGB(STONE, 92, 78, 60),
    RGB(STONE + 1, 140, 122, 96),
    RGB(STONE + 2, 40, 32, 24),
    RGB(STONE + 3, 220, 200, 160),
    RGB(OWN_TITLE, 190, 24, 16),
#undef RGB
};

// The column: from LEFT to RIGHT, IN and OUT of its panels. Under the title.
enum { TOP = 81, LEFT = 20, RIGHT = 327, IN = 36, OUT = 311 };
enum { HALF = 133, SECOND = 178 }; // two buttons beside each other in a panel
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
                                        [FULL_ON] = {OUT - 69, SCREEN - 2, 31, 17},
                                        [FULL_OFF] = {OUT - 35, SCREEN - 2, 35, 17},
                                        [FILES_CHANGE] = {OUT - 69, FILES - 2, 69, 17},
                                        [SETTINGS_BACK] = {SECOND, TOP + 128, HALF, 23},
                                        [ASK_FULL] = {IN, TOP + 80, HALF, 23},
                                        [ASK_WINDOW] = {SECOND, TOP + 80, HALF, 23}};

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
        if (menu_page(i) == m->page && in_rect(places[i], p))
            return i;
    return NO_ITEM;
}

// To the nearest row above or below, and there to the nearest item; or along
// the row.
MenuItem look_next(const Menu *m, MenuKey arrow) {
    const Rect from = places[m->item];
    const int x = from.x + from.w / 2, y = from.y + from.h / 2;
    const bool along = arrow == KEY_LEFT || arrow == KEY_RIGHT;
    const int way = arrow == KEY_LEFT || arrow == KEY_UP ? -1 : 1;
    MenuItem best = m->item;
    int least = 1 << 30;
    for (MenuItem i = 0; i < MENU_ITEMS; i++) {
        if (menu_page(i) != m->page || i == m->item)
            continue;
        int dx = places[i].x + places[i].w / 2 - x, dy = places[i].y + places[i].h / 2 - y;
        int distance = along ? dx * way : dy * 1000 * way + (dx < 0 ? -dx : dx);
        if ((along && dy) || (!along && dy * way <= 0) || distance <= 0 || distance >= least)
            continue;
        least = distance;
        best = i;
    }
    return best;
}

float look_light(const Menu *m) { return m->page == PAGE_TOP ? .88f : .76f; }

// ---- Pieces ----

// Letters of any size and with a gap between them, for names and headings.
static int wide(int size, int gap, const char *label) {
    return (int)strlen(label) * (6 * size + gap) - size - gap;
}

static void letters(Surface s, int x, int y, int size, int gap, int color, const char *label) {
    for (; *label; label++, x += 6 * size + gap)
        for (int i = 0; i < 5 * SMALL_ROWS; i++)
            if (small_dot(*label, i % 5, i / 5))
                box(s, (Rect){x + i % 5 * size, y + i / 5 * size, size, size}, color);
}

static void words(Surface s, int x, int y, int color, const char *label) {
    small_text(s, x, y, s.width / 6, color, label);
}

static void centred(Surface s, int x, int y, int color, const char *label) {
    words(s, x - (small_columns(label) * 6 - 1) / 2, y, color, label);
}

// The name of a part of a panel.
static void part(Surface s, int x, int y, const char *label) {
    letters(s, x + 1, y + 1, 1, 1, TEXT_SHADE, label);
    letters(s, x, y, 1, 1, HARVEST, label);
}

// With a bevel two dots wide.
static void plaque(Surface s, Rect b, Style style, bool pressed) {
    box(s, (Rect){b.x - 1, b.y - 1, b.w + 2, b.h + 2}, EDGE);
    box(s, b, style.fill);
    for (int i = 0; i < 2; i++)
        frame(s, (Rect){b.x + i, b.y + i, b.w - 2 * i, b.h - 2 * i},
              pressed ? style.dark : style.light, pressed ? style.light : style.dark);
}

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
    const Rect b = places[item];
    const bool here = m->item == item, ready = menu_ready(m, item), choice = menu_choice(item);
    const bool held = choice && menu_holds(m, item);
    const char *const *lines = card(m, item), *name = menu_name(m, item);
    const int middle = b.x + b.w / 2, size = lines ? 2 : 1;
    Style style = STYLE(GOLD);
    if (choice || item == FILES_CHANGE)
        style = STYLE(STONE);
    if (held || (here && ready && !choice))
        style = STYLE(BRIGHT);
    if (!ready && !held)
        style = STYLE(DIM);
    if (choice && !held)
        style.ink = FAINT;
    if (here)
        frame(s, (Rect){b.x - 3, b.y - 3, b.w + 6, b.h + 6}, RING, RING);
    plaque(s, b, style, held);
    const int x = middle + 1 - wide(size, 0, name) / 2, y = b.y + (lines ? 10 : (b.h - 7) / 2);
    if (!choice && style.fill != STONE)
        letters(s, x + 1, y + 1, size, 0, style.light, name);
    letters(s, x, y, size, 0, style.ink, name);
    for (int i = 0; lines && lines[i]; i++)
        centred(s, middle, b.y + 34 + 11 * i, ready ? GOLD + 3 : DIM + 3, lines[i]);
}

static void items_draw(const Menu *m, Surface s) {
    for (MenuItem i = 0; i < MENU_ITEMS; i++)
        if (menu_page(i) == m->page && i != m->item)
            item_draw(m, s, i);
    item_draw(m, s, m->item); // its frame lies over the others
}

static void panel(Surface s, Rect b, const char *heading) {
    plaque(s, b, STYLE(STONE), false);
    box(s, (Rect){b.x + 2, b.y + 2, b.w - 4, 15}, GOLD);
    box(s, (Rect){b.x + 2, b.y + 17, b.w - 4, 1}, GOLD + 2);
    const int x = b.x + (b.w - wide(1, 2, heading)) / 2;
    letters(s, x + 1, b.y + 7, 1, 2, GOLD + 1, heading);
    letters(s, x, b.y + 6, 1, 2, GOLD + 3, heading);
}

// Where a line of at most columns ends, broken between words; the next one
// begins at *rest.
static int line_end(const char *label, int columns, const char **rest) {
    int end = 0, count = 0, space = 0;
    for (; label[end] && count <= columns; end++) {
        if (label[end] == ' ')
            space = end;
        count += ((unsigned char)label[end] & 0xc0) != 0x80;
    }
    if (count > columns) // the character at end - 1 is too much
        for (end = space ? space : end - 1; !space && ((unsigned char)label[end] & 0xc0) == 0x80;)
            end--;
    *rest = label + end;
    while (**rest == ' ')
        ++*rest;
    return end;
}

// Gives the row below it.
static int paragraph(Surface s, int x, int y, int columns, int color, const char *label) {
    for (const char *rest; *label; y += 11, label = rest) {
        char line[512];
        snprintf(line, sizeof line, "%.*s", line_end(label, columns, &rest), label);
        words(s, x, y, color, line);
    }
    return y;
}

// The end of a name that is too long for its place, as dots and what fits.
static void folder_name(char *out, size_t room, int columns, const char *folder) {
    const char *tail = folder;
    int count = small_columns(folder);
    if (count > columns)
        for (int skip = count - columns + 3; skip > 0; tail++)
            if (((unsigned char)tail[1] & 0xc0) != 0x80)
                skip--;
    snprintf(out, room, "%s%s", tail == folder ? "" : "...", tail);
}

// The dark bar at the bottom: where things are on the left, the keys on the
// right; or what there is to say, in as many lines as it takes.
static void bar(const Menu *m, Surface s) {
    enum { MARGIN = 12, ROW = 11 };
    const int columns = (s.width - 2 * MARGIN) / 6;
    int lines = 1;
    const char *rest = m->message, *path;
    if (m->page != PAGE_FILES && *rest)
        for (lines = 0; *rest; lines++)
            line_end(rest, columns, &rest);
    const int top = s.height - 5 - ROW * lines;
    box(s, (Rect){0, top, s.width, s.height - top}, BAR);
    box(s, (Rect){0, top, s.width, 1}, GOLD);
    const char *keys = menu_keys(m), *where = menu_where(m, &path);
    const int keys_at = s.width - MARGIN - 6 * small_columns(keys) + 1;
    if (m->page != PAGE_FILES && *m->message) {
        paragraph(s, MARGIN, top + 5, columns, HARVEST, m->message);
        if (MARGIN + 6 * small_columns(m->message) + 18 <= keys_at)
            words(s, keys_at, top + 5, BAR_TEXT, keys);
        return;
    }
    char name[1024], line[1200];
    folder_name(name, sizeof name, columns - small_columns(keys) - small_columns(where) - 3, path);
    snprintf(line, sizeof line, "%s%s", where, name);
    words(s, MARGIN, top + 5, BAR_TEXT, line);
    words(s, keys_at, top + 5, BAR_TEXT, keys);
}

// The game's title when there are its files, the launcher's own until then.
static void title(Surface s) {
    enum { Y = 12, WIDTH = RIGHT - LEFT, UNDER = 60 };
    static const char harvest[] = "S E C O N D   H A R V E S T", name[] = "DUNE II";
    static Title of_game;
    static const uint8_t *read_from;
    int count;
    const StoreFile *intro =
        store_file(store_files(FILES_V100, &count) ? FILES_V100 : FILES_V107, "INTRO.PAK");
    if (!intro)
        read_from = NULL;
    else if (intro->data != read_from) {
        read_from = intro->data;
        title_read(intro, &of_game);
        for (int i = 1; i < TITLE_COLORS; i++) {
            memcpy(look_colors + 4 * (TITLE + i), of_game.colors[i], 3);
            look_colors[4 * (TITLE + i) + 3] = 255;
        }
    }
    const bool own = !intro || !of_game.width;
    const int x = LEFT + (WIDTH - (own ? wide(5, 0, name) : of_game.width)) / 2;
    for (int shade = 1; shade >= 0; shade--)
        if (own)
            letters(s, x + shade, Y + shade, 5, 0, shade ? SHADE : OWN_TITLE, name);
        else
            for (int i = 0; i < of_game.width * of_game.height; i++)
                if (of_game.pixels[i])
                    dot(s, x + i % of_game.width + shade, Y + i / of_game.width + shade,
                        shade ? SHADE : TITLE + of_game.pixels[i]);
    const int middle = LEFT + WIDTH / 2;
    centred(s, middle + 1, UNDER + 1, HARVEST_SHADE, harvest);
    centred(s, middle, UNDER, HARVEST, harvest);
}

// ---- Pages ----

// On the right, what there is to say about a version.
static void version_draw(Surface s, const Engine *e) {
    enum { X = 340, WIDTH = 281, COLUMNS = 41 };
    int lines = 0;
    while (e->lines[lines])
        lines++;
    panel(s, (Rect){X, TOP, WIDTH, 67 + 14 * lines}, e->heading);
    int y = TOP + 30;
    for (int i = 0; i < lines; i++, y += 14) {
        box(s, (Rect){X + 14, y + 2, 3, 3}, HARVEST);
        words(s, X + 23, y, TEXT, e->lines[i]);
    }
    paragraph(s, X + 14, y + 6, COLUMNS, FAINT, e->note);
}

static void classic_draw(const Menu *m, Surface s) {
    panel(s, (Rect){LEFT, TOP, RIGHT - LEFT, 210}, "CLASSIC");
    part(s, IN, TOP + 30, "VERSION");
    for (MenuItem i = CLASSIC_100; i <= CLASSIC_107PLUS; i++)
        words(s, IN + 70, places[i].y + 5, menu_holds(m, i) ? TEXT : FAINT,
              menu_ready(m, i) ? menu_engine(m, i)->about : "Its files are not there");
    part(s, IN, QUESTIONS - 16, "MANUAL QUESTIONS");
    paragraph(s, IN + 80, QUESTIONS, 32, FAINT,
              m->questions ? "The game asks for a word from its manual, as in 1992"
                           : "The game does not ask for words from its manual");
    const Engine *e = menu_engine(m, m->item);
    version_draw(s, e ? e : m->version);
}

static void settings_draw(Surface s) {
    char folder[256];
    panel(s, (Rect){LEFT, TOP, RIGHT - LEFT, 166}, "SETTINGS");
    part(s, IN, SCREEN, "FULL SCREEN");
    words(s, IN, SCREEN + 13, FAINT, "F11 switches at any time");
    box(s, (Rect){IN, SCREEN + 30, OUT - IN, 1}, FIELD_EDGE);
    part(s, IN, FILES, "GAME FILES");
    folder_name(folder, sizeof folder, 45, menu_folder());
    words(s, IN, FILES + 19, TEXT, *folder ? folder : "none");
    words(s, IN, FILES + 31, FAINT, menu_found());
}

static void screen_draw(Surface s) {
    panel(s, (Rect){LEFT, TOP, RIGHT - LEFT, 118}, "YOUR GAME IS LINKED");
    part(s, IN, TOP + 30, "PLAY IN FULL SCREEN?");
    paragraph(s, IN, TOP + 46, 45, FAINT,
              "This is asked once. F11 switches at any time, and SETTINGS has it too.");
}

static void files_draw(const Menu *m, Surface s) {
    enum { WIDTH = 600, COLUMNS = (WIDTH - 32) / 6 };
    panel(s, (Rect){LEFT, TOP, WIDTH, 243}, "THE FILES OF DUNE II");
    part(s, IN, TOP + 30, "YOUR OWN COPY");
    int y =
        paragraph(s, IN, TOP + 44, COLUMNS, TEXT,
                  "This program does not bring the files of the game: they are not ours to "
                  "give. It needs your own copy of Dune II, the folder with DUNE.PAK and the "
                  "other PAK files, in English. Version 1.0.0 or 1.0.7 will do: the other one is "
                  "made from it in memory. Your copy is only read.");
    part(s, IN, y + 11, "WHERE IS IT?");
    y = paragraph(s, IN, y + 25, COLUMNS, TEXT,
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
    words(s, IN + 6, b.y + 5, TEXT, tail);
    if (m->tick / 20 % 2 == 0)
        box(s, (Rect){IN + 6 + 6 * small_columns(tail), b.y + 5, 5, 7}, TEXT);
    paragraph(s, IN, b.y + 24, COLUMNS, HARVEST, m->message);
    y = TOP + 198;
    part(s, IN, y, "LINKED NOW");
    for (int i = 0; i < 2; i++) {
        const FileSet set = i ? FILES_V107 : FILES_V100;
        char folder[512];
        int count;
        folder_name(folder, sizeof folder, COLUMNS - 8, settings_folder(set));
        words(s, IN, y + 14 + 12 * i, FAINT, i ? "1.0.7" : "1.0.0");
        words(s, IN + 48, y + 14 + 12 * i, FAINT,
              !store_files(set, &count) ? "not there"
              : store_patched(set)
                  ? i ? "made from the files of 1.0.0" : "made from the files of 1.0.7"
                  : folder);
    }
}

void look_draw(const Menu *m, Surface s) {
    for (int y = 0; y < s.height; y++)
        memset(s.pixels + (size_t)y * s.pitch, CLEAR, s.width);
    title(s);
    switch (m->page) {
    case PAGE_FILES: files_draw(m, s); break;
    case PAGE_CLASSIC: classic_draw(m, s); break;
    case PAGE_SETTINGS: settings_draw(s); break;
    case PAGE_SCREEN: screen_draw(s); break;
    default: break;
    }
    if (m->page != PAGE_FILES)
        items_draw(m, s);
    bar(m, s);
}
