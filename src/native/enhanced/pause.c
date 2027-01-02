#include "pause.h"
#include "app/pieces.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { TO_RESULTS = 7 }; // the last item of the first page
enum { MUSIC_LESS, MUSIC_MORE, SOUND_LESS, SOUND_MORE, SPEEDS, TICK_ORIGINAL = SPEEDS + 4, TICK_COINS, TEXT_OFF, TEXT_ON };
enum { TICK_ROW = NAMED + 3 * NAMED_ROW - 6, TEXT_ROW = TICK_ROW + 32 };

const HelpLine *pause_help(int *count) {
    static const HelpLine help[] = {
        {"Left button", "selects; drag for several, Shift adds, twice for all of its type"},
        {"Right button", "moves there, also on the small map; attacks an enemy or a spice bloom"},
        {"Q, then left", "goes there and fights on the way; the right button takes it back"},
        {"Wheel", "zooms; the middle button, W A S D, the arrows and the edges scroll"},
        {"Factory", "left button adds to its queue, right takes away; Shift: five"},
        {"", "The right button on the map: where its units go"},
        {"Building", "when it is ready, click its picture and then the map"},
        {"Infantry", "right button: goes into an enemy building with little left and takes it"},
        {"C, then left", "goes into a stronger one, and only damages it; right takes it back"},
        {"Damaged", "select it: R or the wrench; vehicles: right button on a repair facility"},
        {"Starport", "is paid at once, at the price of the minute, and comes with a ship"},
        {"Palace", "has a weapon that takes some minutes; click its picture when it is ready"},
        {"Aircraft", "carryalls work by themselves; troopers, launchers and turrets hit aircraft"},
        {"Spice bloom", "a shot opens it, and spice comes out; who drives onto it is lost"},
        {"Sandworm", "swallows who is on sand; rock is safe, and enough hits drive it away"},
        {"", "! above a harvester: it feels one, and calls a carryall that is free"},
        {"E  F  X  H", "stop; deploy an MCV on rock; blow up devastators; ornithopters hunt"},
        {"Ctrl+1..9", "keeps a group; 1..9 selects it, twice goes there; Ctrl+A selects all"},
        {"Small map", "needs an outpost and enough power; else it shows only your buildings"},
        {"Diamond", "a small white one is on all that belongs to an ally"},
        {"P + - Space", "pause, faster, slower; to where you were hit last"},
        {"F1  F2", "this help; text about the match and what is selected"},
        {"F5  F9  F11", "save, load, full screen"}};
    *count = sizeof help / sizeof *help;
    return help;
}

// ---- What is on a page ----

// The results: a group for each kind, with a line for each player.
enum { KINDS = 4, GROUP_TOP = TOP + 41, GROUP_HEAD = 12, LINE = 10, GROUP_GAP = 6 };
static int group_high(const Pause *p) { return GROUP_HEAD + LINE * p->results.count + GROUP_GAP; }

static const char *verb(PauseDo what) {
    return what == DO_SAVE ? "SAVE OVER IT" : what == DO_LOAD ? "LOAD" : what == DO_RESTART ? "RESTART" : "LEAVE";
}

// As if in the column of the launcher; from there it goes to the middle (away).
static Rect panel_place(const Pause *p) {
    int lines;
    pause_help(&lines);
    const int narrow = RIGHT - LEFT;
    switch (p->page) {
    case PAUSE_SAVE:
    case PAUSE_LOAD: return (Rect){LEFT, TOP, ROW_WIDTH + 2 * (IN - LEFT), 26 + 20 * SAVED_PLACES + 37};
    case PAUSE_OPTIONS: return (Rect){LEFT, TOP, narrow, 233};
    case PAUSE_HELP: return (Rect){LEFT, TOP, 600, 26 + 11 * lines + 37};
    case PAUSE_QUESTION: return (Rect){LEFT, TOP, narrow, 91};
    case PAUSE_RESULTS: return (Rect){LEFT, TOP, ROW_WIDTH + 2 * (IN - LEFT), GROUP_TOP - TOP + KINDS * group_high(p) + 37};
    default: return (Rect){LEFT, TOP, narrow, 150};
    }
}

int pause_items(const Pause *p, PauseItem items[PAUSE_ITEMS]) {
    static const char *const digits[] = {"1", "2", "4", "8"};
    const char *const names[] = {"CONTINUE", "SAVE MATCH", "LOAD MATCH", "OPTIONS", "HELP",
                                 p->result == MATCH_ON ? "RESTART" : "ANOTHER MATCH", "LEAVE MATCH"};
    const Rect panel = panel_place(p);
    // Below all the others, at the right end.
    const PauseItem back = {{panel.x + panel.w - 16 - HALF, panel.y + panel.h - 35, HALF, 23}, "BACK", PIECE_BUTTON, true, false};
    int count = 0;
    switch (p->page) {
    case PAUSE_OFF: return 0;
    case PAUSE_MENU: // the first one has a row of its own
        for (; count < 7; count++)
            items[count] = (PauseItem){{count && count % 2 == 0 ? SECOND : IN, TOP + 28 + (count + 1) / 2 * 29, count ? HALF : OUT - IN, 23},
                                       names[count], PIECE_BUTTON, true, false};
        if (p->results.tick) { // beside the first one
            items[0].place.w = HALF;
            items[count++] = (PauseItem){{SECOND, items[0].place.y, HALF, 23}, "RESULTS", PIECE_BUTTON, true, false};
        }
        return count;
    case PAUSE_RESULTS:
        for (; count < 2; count++)
            items[count] = (PauseItem){{IN + count * (THIRD + 4), back.place.y, THIRD, 23}, names[count + 5], PIECE_BUTTON, true, false};
        items[count] = back;
        if (p->direct)
            items[count].name = "LOOK AROUND";
        return count + 1;
    case PAUSE_QUESTION:
        items[count++] = (PauseItem){{IN, back.place.y, p->asks == DO_SAVE ? HALF : THIRD, 23}, verb(p->asks), PIECE_BUTTON, true, false};
        if (p->asks != DO_SAVE)
            items[count++] = (PauseItem){{IN + THIRD + 4, back.place.y, THIRD, 23}, "SAVE FIRST", PIECE_BUTTON, true, false};
        items[count] = back;
        if (p->asks != DO_SAVE)
            items[count].place = (Rect){IN + 2 * (THIRD + 4), back.place.y, THIRD, 23};
        return count + 1;
    case PAUSE_SAVE:
    case PAUSE_LOAD:
        for (; count < SAVED_PLACES; count++)
            items[count] = (PauseItem){{IN, ROWS + 20 * count, ROW_WIDTH, 17}, p->lines[count], PIECE_ROW,
                                       p->page == PAUSE_SAVE || p->good[count], false};
        break;
    case PAUSE_OPTIONS:
        for (int row = 0; row < 2; row++) {
            const int volume = row ? p->sound : p->music, y = NAMED + row * NAMED_ROW;
            items[count++] = (PauseItem){{IN, y, 24, 17}, "-", PIECE_ROW, volume > 0, false};
            items[count++] = (PauseItem){{OUT - 24, y, 24, 17}, "+", PIECE_ROW, volume < VOLUME_MOST, false};
        }
        for (int i = 0; i < 4; i++)
            items[count++] = (PauseItem){{IN + i * (FOURTH + 5), NAMED + 2 * NAMED_ROW, FOURTH, 17}, digits[i], PIECE_CHOICE, true, p->speed == 1 << i};
        items[count++] = (PauseItem){{OUT - 106, TICK_ROW - 2, 62, 17}, "ORIGINAL", PIECE_CHOICE, true, !p->coins};
        items[count++] = (PauseItem){{OUT - 41, TICK_ROW - 2, 41, 17}, "COINS", PIECE_CHOICE, true, p->coins};
        items[count++] = (PauseItem){{OUT - 69, TEXT_ROW - 2, 35, 17}, "OFF", PIECE_CHOICE, true, !p->text};
        items[count++] = (PauseItem){{OUT - 31, TEXT_ROW - 2, 31, 17}, "ON", PIECE_CHOICE, true, p->text};
        break;
    case PAUSE_HELP: break;
    }
    items[count] = back;
    return count + 1;
}

static Point away(const Pause *p, const View *v) {
    const Surface s = v->layers[LAYER_MENU].picture;
    const Rect panel = panel_place(p);
    return (Point){(s.width - panel.w) / 2 - panel.x, (s.height - panel.h) / 2 - panel.y};
}

static Rect moved(Rect r, Point by) { return (Rect){r.x + by.x, r.y + by.y, r.w, r.h}; }

// ---- What the player does ----

static void turn(Pause *p, PausePage page, int chosen) {
    p->page = page;
    p->chosen = chosen;
    p->seconds = 0;
    *p->note = 0;
}

void pause_open(Pause *p, PausePage page, bool direct) {
    turn(p, page, page == PAUSE_RESULTS ? 2 : 0); // it opens by itself: nothing is lost by a key too many
    p->direct = direct;
    if (page != PAUSE_SAVE && page != PAUSE_LOAD)
        return;
    for (int i = SAVED_PLACES - 1; i >= 0; i--) {
        p->good[i] = saved_line(p->folder, i + 1, p->lines[i]);
        p->taken[i] = saved_there(p->folder, i + 1);
        // The first one that can be had, or that is free.
        if (page == PAUSE_LOAD ? p->good[i] : !p->taken[i])
            p->chosen = i;
    }
    if (page == PAUSE_LOAD && !p->good[p->chosen])
        p->chosen = SAVED_PLACES;
}

static void back(Pause *p) {
    const PausePage from = p->page;
    if (from == PAUSE_QUESTION && (p->asks == DO_SAVE || p->asks == DO_LOAD)) {
        const int place = p->place;
        pause_open(p, p->asks == DO_SAVE ? PAUSE_SAVE : PAUSE_LOAD, p->direct);
        p->chosen = place - 1;
    } else if (from == PAUSE_MENU || p->direct)
        turn(p, PAUSE_OFF, 0);
    else // to the item that led there
        turn(p, PAUSE_MENU, from == PAUSE_QUESTION ? p->asks == DO_LEAVE ? 6 : 5
                            : from == PAUSE_RESULTS ? TO_RESULTS
                                                    : (int)(from - PAUSE_MENU));
}

void pause_done(Pause *p, bool good, const char *note) {
    if (good)
        turn(p, p->direct ? PAUSE_OFF : PAUSE_MENU, 0);
    else if (p->page == PAUSE_QUESTION)
        back(p);
    snprintf(p->note, sizeof p->note, "%s", note);
}

// The player is asked first when something would be lost.
static PauseDo wanted(Pause *p, PauseDo what) {
    const bool loses = what == DO_SAVE ? p->taken[p->place - 1] : !p->kept && p->result == MATCH_ON;
    if (!loses)
        return what;
    turn(p, PAUSE_QUESTION, what == DO_SAVE ? 1 : 2);
    p->asks = what;
    return DO_NOTHING;
}

static PauseDo press(Pause *p, int item) {
    // Whoever was still fighting when this page came up did not mean it.
    enum { SETTLES = 1 };
    if (p->page == PAUSE_RESULTS && p->direct && p->seconds < SETTLES)
        return DO_NOTHING;
    PauseItem items[PAUSE_ITEMS];
    const int count = pause_items(p, items);
    if (item >= count || !items[item].ready)
        return DO_NOTHING;
    *p->note = 0;
    if (p->page == PAUSE_MENU) {
        if (item == 0)
            back(p);
        else if (item <= 4)
            pause_open(p, PAUSE_MENU + item, false);
        else if (item == TO_RESULTS)
            pause_open(p, PAUSE_RESULTS, false);
        else
            return wanted(p, item == 6 ? DO_LEAVE : p->result == MATCH_ON ? DO_RESTART : DO_AGAIN);
    } else if (item == count - 1) {
        back(p);
    } else if (p->page == PAUSE_RESULTS) {
        return item ? DO_LEAVE : DO_AGAIN;
    } else if (p->page == PAUSE_QUESTION) {
        if (item == 0)
            return p->asks;
        pause_open(p, PAUSE_SAVE, false);
    } else if (p->page == PAUSE_SAVE || p->page == PAUSE_LOAD) {
        p->place = item + 1;
        return wanted(p, p->page == PAUSE_SAVE ? DO_SAVE : DO_LOAD);
    } else if (p->page == PAUSE_OPTIONS) {
        p->music += (item == MUSIC_MORE) - (item == MUSIC_LESS);
        p->sound += (item == SOUND_MORE) - (item == SOUND_LESS);
        if (item >= SPEEDS && item < TICK_ORIGINAL)
            p->speed = 1 << (item - SPEEDS);
        else if (item == TICK_ORIGINAL || item == TICK_COINS)
            p->coins = item == TICK_COINS;
        if (item >= TEXT_OFF)
            p->text = item == TEXT_ON;
        return DO_OPTIONS;
    }
    return DO_NOTHING;
}

// To the nearest row above or below, or along the row, as in the launcher.
static void move(Pause *p, PauseKey key) {
    PauseItem items[PAUSE_ITEMS];
    const int count = pause_items(p, items), from = p->chosen;
    const bool along = key == PAUSE_LEFT || key == PAUSE_RIGHT;
    const int way = key == PAUSE_LEFT || key == PAUSE_UP ? -1 : 1;
    int least = INT32_MAX;
    for (int i = 0; i < count; i++) {
        const int dx = items[i].place.x + items[i].place.w / 2 - items[from].place.x - items[from].place.w / 2;
        const int dy = items[i].place.y - items[from].place.y;
        const int far = along ? dx * way : dy * way * 1000 + abs(dx);
        if ((along ? dy != 0 || far <= 0 : dy * way <= 0) || far >= least)
            continue;
        least = far;
        p->chosen = i;
    }
}

PauseDo pause_key(Pause *p, PauseKey key) {
    if (key == PAUSE_ENTER)
        return press(p, p->chosen);
    if (key == PAUSE_BACK)
        back(p);
    else
        move(p, key);
    return DO_NOTHING;
}

PauseDo pause_number(Pause *p, int place) {
    if (p->page == PAUSE_QUESTION && p->asks == DO_SAVE && place == p->place)
        return DO_SAVE; // the same number twice
    if (p->page != PAUSE_SAVE && p->page != PAUSE_LOAD)
        return DO_NOTHING;
    p->chosen = place - 1;
    return press(p, place - 1);
}

static int item_at(const Pause *p, const View *v, Point at) {
    PauseItem items[PAUSE_ITEMS];
    const int count = pause_items(p, items);
    for (int i = 0; i < count; i++)
        if (in_rect(moved(items[i].place, away(p, v)), at))
            return i;
    return -1;
}

void pause_point(Pause *p, const View *v, Point at) {
    const int item = item_at(p, v, at);
    if (item >= 0)
        p->chosen = item;
}

PauseDo pause_click(Pause *p, const View *v, Point at) {
    const int item = item_at(p, v, at);
    if (item < 0)
        return DO_NOTHING;
    p->chosen = item;
    return press(p, item);
}

// ---- The results ----

static const double START = .4, EACH = .8, GROWS = .6; // seconds; from one group to the next

static double grown(const Pause *p, int group) {
    const double part = (p->seconds - START - group * EACH) / GROWS;
    return part < 0 ? 0 : part > 1 ? 1 : part;
}

void pause_time(Pause *p, double seconds) { p->seconds += seconds; }

bool pause_grows(const Pause *p) {
    bool grows = false;
    for (int i = 0; i < KINDS; i++)
        grows |= grown(p, i) > 0 && grown(p, i) < 1;
    return p->page == PAUSE_RESULTS && grows;
}

static const char *house_name(House house) {
    return house == HOUSE_HARKONNEN ? "Harkonnen" : house == HOUSE_ATREIDES ? "Atreides" : "Ordos";
}

static int32_t value_of(const Results *r, int group, int player) {
    const Tally *t = &r->lines[player].tally;
    return group == 0 ? r->lines[player].score : group == 1 ? t->spice : group == 2 ? t->units : t->buildings;
}

static void right(Surface s, int x, int y, int color, const char *text) {
    piece_words(s, x - 6 * small_columns(text) + 1, y, color, text);
}

// ---- The picture ----

enum { VEIL = 255 }; // over the match

static void volume(Surface s, Point by, int row, const char *name, int value) {
    const int x = by.x + IN, y = by.y + NAMED + row * NAMED_ROW;
    piece_part(s, x, y - 12, name);
    for (int i = 0; i < VOLUME_MOST; i++) {
        const Rect r = {x + 33 + i * 21, y + 2, 19, 13};
        box(s, r, i < value ? BRIGHT : FIELD);
        frame(s, r, i < value ? BRIGHT + 1 : STONE + 2, i < value ? BRIGHT + 2 : FIELD_EDGE);
    }
}

static void options(const Pause *p, Surface s, Point by) {
    volume(s, by, 0, "MUSIC", p->music);
    volume(s, by, 1, "SOUND", p->sound);
    piece_part(s, by.x + IN, by.y + NAMED + 2 * NAMED_ROW - 12, "SPEED");
    piece_part(s, by.x + IN, by.y + TICK_ROW, "CREDITS SOUND");
    piece_words(s, by.x + IN, by.y + TICK_ROW + 13, FAINT, p->coins ? "Coins being stacked" : "The tick of the game");
    piece_part(s, by.x + IN, by.y + TEXT_ROW, "TEXT ON THE SCREEN");
    piece_words(s, by.x + IN, by.y + TEXT_ROW + 13, FAINT, "F2 switches at any time");
}

// The columns: who, the bar, how many, and how many of its own it has lost.
static void results(const Pause *p, Surface s, Point by, const View *v, uint8_t *colors) {
    enum { PLAYER = 240, BAR = IN + 108, BAR_WIDTH = 220, VALUE = BAR + BAR_WIDTH + 48, LOST = IN + ROW_WIDTH };
    static const char *const names[KINDS] = {"SCORE", "SPICE HARVESTED", "UNITS DESTROYED", "BUILDINGS DESTROYED"};
    const Results *r = &p->results;
    char text[64];
    const unsigned seconds = r->tick / TICKS;
    snprintf(text, sizeof text, "The match took %u:%02u:%02u", seconds / 3600, seconds / 60 % 60, seconds % 60);
    piece_words(s, by.x + IN, by.y + TOP + 26, TEXT, text);
    for (int i = 0; i < r->count && v->art && v->match; i++)
        memcpy(colors + 4 * (PLAYER + i), v->art->colors[color_of(v->match, i) * 16 + 146], 3), colors[4 * (PLAYER + i) + 3] = 255;
    for (int group = 0; group < KINDS; group++) {
        const int top = by.y + GROUP_TOP + group * group_high(p);
        const bool loses = group > 1;
        int32_t most = 1;
        for (int i = 0; i < r->count; i++)
            most = value_of(r, group, i) > most ? value_of(r, group, i) : most;
        piece_part(s, by.x + IN, top, names[group]);
        if (loses)
            right(s, by.x + LOST, top, FAINT, "lost");
        for (int i = 0; i < r->count; i++) {
            const int y = top + GROUP_HEAD + i * LINE;
            const int32_t value = (int32_t)(value_of(r, group, i) * grown(p, group) + .5);
            const bool ally = v->match && !v->all && !match_enemies(v->match, v->player, i);
            snprintf(text, sizeof text, "%s%s", !ally ? "" : i == v->player ? "You, " : "Ally, ", house_name(r->lines[i].house));
            piece_words(s, by.x + IN, y, i == v->player && !v->all ? HARVEST : TEXT, text);
            box(s, (Rect){by.x + BAR, y, BAR_WIDTH, 7}, STONE + 2);
            box(s, (Rect){by.x + BAR, y, (int)((int64_t)BAR_WIDTH * value / most), 7}, v->art && v->match ? PLAYER + i : BRIGHT);
            snprintf(text, sizeof text, "%d", (int)value);
            right(s, by.x + VALUE, y, TEXT, text);
            snprintf(text, sizeof text, "%d", (int)(group == 2 ? r->lines[i].tally.units_lost : r->lines[i].tally.buildings_lost));
            if (loses)
                right(s, by.x + LOST, y, FAINT, text);
        }
    }
}

void pause_paint(const Pause *p, View *v) {
    const Surface s = view_menu(v, p->page != PAUSE_OFF);
    if (p->page == PAUSE_OFF)
        return;
    uint8_t *colors = v->layers[LAYER_MENU].colors[0];
    static const uint8_t veil[4] = {10, 7, 5, 105};
    memset(colors, 0, 4);
    piece_colors(colors);
    memcpy(colors + 4 * VEIL, veil, sizeof veil);
    memset(s.pixels, VEIL, (size_t)s.pitch * s.height);
    const Point by = away(p, v);
    static const char *const headings[] = {[PAUSE_SAVE] = "SAVE MATCH", [PAUSE_LOAD] = "LOAD MATCH",
                                           [PAUSE_OPTIONS] = "OPTIONS", [PAUSE_HELP] = "HELP"};
    piece_panel(s, moved(panel_place(p), by), p->page == PAUSE_QUESTION ? verb(p->asks)
                                   : p->page != PAUSE_MENU && p->page != PAUSE_RESULTS ? headings[p->page]
                                   : p->result == MATCH_WON  ? "YOU HAVE WON"
                                   : p->result == MATCH_LOST ? "YOU HAVE LOST"
                                                             : "MATCH");
    if (p->page == PAUSE_QUESTION)
        piece_words(s, by.x + IN, by.y + TOP + 32, TEXT,
                    p->asks == DO_SAVE ? "There is a match in this place." : "This match has not been saved.");
    if (p->page == PAUSE_OPTIONS)
        options(p, s, by);
    if (p->page == PAUSE_RESULTS)
        results(p, s, by, v, colors);
    int lines;
    const HelpLine *help = pause_help(&lines);
    for (int i = 0; p->page == PAUSE_HELP && i < lines; i++) {
        piece_words(s, by.x + IN, by.y + TOP + 26 + 11 * i, HARVEST, help[i].key);
        piece_words(s, by.x + IN + 6 * HELP_KEY, by.y + TOP + 26 + 11 * i, TEXT, help[i].what);
    }
    PauseItem items[PAUSE_ITEMS];
    const int count = pause_items(p, items);
    for (int pass = 0; pass < 2; pass++) // the frame of the chosen one lies over the others
        for (int i = 0; i < count; i++)
            if ((i == p->chosen) == pass)
                piece_item(s, moved(items[i].place, by), items[i].kind,
                           (pass ? ITEM_HERE : 0) | (items[i].ready ? ITEM_READY : 0) | (items[i].held ? ITEM_HELD : 0),
                           items[i].name, 1);
    piece_bar(s, p->note, p->page == PAUSE_HELP ? "You win when no enemy has a building left" : v->line ? v->line : "", "",
              p->page == PAUSE_SAVE || p->page == PAUSE_LOAD ? "1 to 8 choose a place   Esc back"
              : p->page == PAUSE_HELP                        ? "Esc back"
                                                             : "Arrows move   Enter chooses   Esc back");
}
