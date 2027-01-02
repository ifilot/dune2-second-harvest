#include "menu.h"
#include "look.h"
#include "settings.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// But for those of the match: menu_page and match_name.
static const struct {
    MenuPage page;
    const char *name;   // NULL: that of the engine
    const char *engine; // or NULL
} items[MENU_ITEMS] = {[TOP_CLASSIC] = {PAGE_TOP, "CLASSIC", NULL},
                       [TOP_ENHANCED] = {PAGE_TOP, "ENHANCED", NULL},
                       [TOP_SETTINGS] = {PAGE_TOP, "SETTINGS", NULL},
                       [TOP_EXIT] = {PAGE_TOP, "EXIT", NULL},
                       [CLASSIC_100] = {PAGE_CLASSIC, NULL, "classic100"},
                       [CLASSIC_107] = {PAGE_CLASSIC, NULL, "classic107"},
                       [CLASSIC_107PLUS] = {PAGE_CLASSIC, NULL, "classic107plus"},
                       [QUESTIONS_ON] = {PAGE_CLASSIC, "ON", NULL},
                       [QUESTIONS_OFF] = {PAGE_CLASSIC, "OFF", NULL},
                       [CLASSIC_PLAY] = {PAGE_CLASSIC, "PLAY", NULL},
                       [CLASSIC_BACK] = {PAGE_CLASSIC, "BACK", NULL},
                       [ENHANCED_PLAY] = {PAGE_ENHANCED, "PLAY", NULL},
                       [ENHANCED_LOAD] = {PAGE_ENHANCED, "LOAD", NULL},
                       [ENHANCED_BACK] = {PAGE_ENHANCED, "BACK", NULL},
                       [SAVED_FIRST] = {PAGE_SAVED, "", NULL},
                       [SAVED_FIRST + 1] = {PAGE_SAVED, "", NULL},
                       [SAVED_FIRST + 2] = {PAGE_SAVED, "", NULL},
                       [SAVED_FIRST + 3] = {PAGE_SAVED, "", NULL},
                       [SAVED_FIRST + 4] = {PAGE_SAVED, "", NULL},
                       [SAVED_FIRST + 5] = {PAGE_SAVED, "", NULL},
                       [SAVED_FIRST + 6] = {PAGE_SAVED, "", NULL},
                       [SAVED_FIRST + 7] = {PAGE_SAVED, "", NULL},
                       [SAVED_BACK] = {PAGE_SAVED, "BACK", NULL},
                       [FULL_ON] = {PAGE_SETTINGS, "ON", NULL},
                       [FULL_OFF] = {PAGE_SETTINGS, "OFF", NULL},
                       [FILES_CHANGE] = {PAGE_SETTINGS, "CHANGE", NULL},
                       [SETTINGS_BACK] = {PAGE_SETTINGS, "BACK", NULL},
                       [ASK_FULL] = {PAGE_SCREEN, "FULL SCREEN", NULL},
                       [ASK_WINDOW] = {PAGE_SCREEN, "WINDOW", NULL}};

const Engine *menu_engine(const Menu *m, MenuItem item) {
    return item == CLASSIC_PLAY                             ? m->version
           : item == TOP_ENHANCED || item == ENHANCED_PLAY ? &enhanced
                                                            : find_engine(items[item].engine);
}

// The setting of the match that a field stands for, or -1.
static int setting_of(MenuItem item) {
    switch (item) {
    case SIDE_ITEM: return MATCH_SIDE;
    case HOUSE_ITEM: return MATCH_HOUSE;
    case CREDIT_ITEM: return MATCH_CREDITS;
    case FOG_ITEM: return MATCH_FOG;
    case WORM_ITEM: return MATCH_WORMS;
    default: break;
    }
    if (item < OTHER_ITEMS || item >= OTHER_ADD || (item - OTHER_ITEMS) % OTHER_EACH == OTHER_REMOVE)
        return -1;
    return MATCH_OTHER + 3 * ((item - OTHER_ITEMS) / OTHER_EACH) + (item - OTHER_ITEMS) % OTHER_EACH;
}

bool menu_field(MenuItem item) { return setting_of(item) >= 0; }

bool menu_aside(MenuItem item) { return item >= HOUSE_ITEM && item <= ENHANCED_BACK; }

bool menu_there(MenuItem item) {
    if (item == SIDE_ITEM)
        return !choices.map;
    if (item == OTHER_ADD)
        return choices.opponents < MATCH_OTHERS;
    if (item < OTHER_ITEMS || item > OTHER_ADD)
        return true;
    const bool removes = (item - OTHER_ITEMS) % OTHER_EACH == OTHER_REMOVE;
    return (item - OTHER_ITEMS) / OTHER_EACH < choices.opponents && !(removes && choices.opponents == 1);
}

static int place_of(int which) {
    int place = 0;
    while (match_choices[which][place] != *match_setting(which)) place++;
    return place;
}

static bool is_map(MenuItem item) { return item >= MAP_ITEMS && item < SIDE_ITEM; }

static const char *match_name(MenuItem item) {
    static const char *const names[MATCH_OTHER + 3][MATCH_CHOICES] = {
        [MATCH_HOUSE] = {"HARKONNEN", "ATREIDES", "ORDOS"},
        [MATCH_SIDE] = {"64 BY 64", "96 BY 96", "128 BY 128", "256 BY 256"},
        [MATCH_CREDITS] = {"1000", "2500", "5000", "10000"},
        [MATCH_FOG] = {"STAYS VISIBLE", "TURNS GREY"},
        [MATCH_WORMS] = {"ON", "OFF"},
        [MATCH_OTHER] = {"ANY HOUSE", "HARKONNEN", "ATREIDES", "ORDOS"},
        [MATCH_OTHER + 1] = {"EASY", "NORMAL", "HARD"},
        [MATCH_OTHER + 2] = {"TEAM 1", "TEAM 2", "TEAM 3", "TEAM 4"}};
    const int which = setting_of(item);
    if (which >= 0)
        return names[which < MATCH_OTHER ? which : MATCH_OTHER + (which - MATCH_OTHER) % 3][place_of(which)];
    if (is_map(item))
        return item == MAP_ITEMS ? "Random map" : maps[item - MAP_ITEMS - 1].name;
    return item == OTHER_ADD ? "ADD AN OPPONENT" : "X";
}

MenuPage menu_page(MenuItem item) {
    return item >= MATCH_FIRST && item < MATCH_END ? PAGE_ENHANCED : items[item].page;
}

bool menu_row(MenuItem item) { return item >= SAVED_FIRST && item < SAVED_BACK; }

const char *menu_name(const Menu *m, MenuItem item) {
    if (menu_row(item))
        return *m->saved[item - SAVED_FIRST] ? m->saved[item - SAVED_FIRST] : "empty";
    if (item >= MATCH_FIRST && item < MATCH_END)
        return match_name(item);
    return items[item].name ? items[item].name : menu_engine(m, item)->name;
}

static bool any_game(void) {
    for (int i = 0; i < engine_count; i++)
        if (!*engine_missing(engines + i))
            return true;
    return false;
}

bool menu_ready(const Menu *m, MenuItem item) {
    if (menu_row(item))
        return m->there[item - SAVED_FIRST];
    const Engine *e = menu_engine(m, item);
    return e ? !*engine_missing(e) : item != TOP_CLASSIC || any_game();
}

bool menu_choice(MenuItem item) {
    return items[item].engine || is_map(item) || item == QUESTIONS_ON || item == QUESTIONS_OFF || item == FULL_ON ||
           item == FULL_OFF;
}

bool menu_holds(const Menu *m, MenuItem item) {
    if (is_map(item))
        return choices.map == (int)(item - MAP_ITEMS);
    switch (item) {
    case QUESTIONS_ON: return m->questions;
    case QUESTIONS_OFF: return !m->questions;
    case FULL_ON: return m->full_screen;
    case FULL_OFF: return !m->full_screen;
    default: return items[item].engine && menu_engine(m, item) == m->version;
    }
}

// The set that was read from a folder, the first of two; FILE_SETS: none.
static FileSet read_set(void) {
    int count;
    for (FileSet set = FILES_V100; set <= FILES_V107; set++)
        if (store_files(set, &count) && !store_patched(set))
            return set;
    return FILE_SETS;
}

const char *menu_folder(void) {
    const FileSet set = read_set();
    return set == FILE_SETS ? "" : settings_folder(set);
}

const char *menu_found(void) {
    int count;
    const FileSet set = read_set();
    if (set == FILE_SETS)
        return "Nothing found";
    const FileSet other = set == FILES_V100 ? FILES_V107 : FILES_V100;
    const bool old = set == FILES_V100;
    if (!store_files(other, &count))
        return old ? "1.0.0 found; 1.0.7 is not there" : "1.0.7 found; 1.0.0 is not there";
    if (!store_patched(other))
        return "1.0.0 and 1.0.7 found";
    return old ? "1.0.0 found; 1.0.7 is made from it" : "1.0.7 found; 1.0.0 is made from it";
}

const char *menu_where(const Menu *m, const char **path) {
    static char saves[STORE_PATH + 16];
    const Engine *e = menu_engine(m, m->item);
    *path = "";
    switch (m->page) {
    case PAGE_TOP: *path = menu_folder(); return **path ? "Game files: " : "Game files: none yet";
    case PAGE_CLASSIC:
        if (e && *engine_missing(e))
            return engine_missing(e);
        engine_folder(m->version, saves);
        *path = saves;
        return "Saved games: ";
    case PAGE_SAVED:
        engine_folder(&enhanced, saves);
        *path = saves;
        return "Saved matches: ";
    case PAGE_FILES: return "The folder is remembered in second-harvest.cfg";
    default: return "Settings are kept in second-harvest.cfg";
    }
}

const char *menu_keys(const Menu *m) {
    switch (m->page) {
    case PAGE_TOP: return "Arrows move   Enter opens   F11 full screen";
    case PAGE_FILES: return "Enter takes it   Ctrl+V pastes   Esc back";
    default:
        return m->item == CLASSIC_PLAY || m->item == ENHANCED_PLAY || menu_row(m->item) ? "Arrows move   Enter plays   Esc back"
               : menu_field(m->item) ? "Arrows move   Enter changes   Esc back"
                                     : "Arrows move   Enter chooses   Esc back";
    }
}

static void turn(Menu *m, MenuPage page, MenuItem item) {
    m->page = page;
    m->item = item;
}

static void top(Menu *m) {
    turn(m, PAGE_TOP, m->page == PAGE_SETTINGS   ? TOP_SETTINGS
                       : m->page == PAGE_ENHANCED ? TOP_ENHANCED
                                                  : TOP_CLASSIC);
}

static void saved_open(Menu *m) {
    char folder[STORE_PATH + 16];
    engine_folder(&enhanced, folder);
    turn(m, PAGE_SAVED, SAVED_BACK);
    for (int i = SAVED_PLACES; i--;)
        if ((m->there[i] = saved_line(folder, i + 1, m->saved[i])))
            m->item = SAVED_FIRST + i; // the first one there is
}

// It is looked at as a whole before the window goes to Enhanced.
static void saved_play(Menu *m, int place) {
    char folder[STORE_PATH + 16], reason[STORE_REASON];
    size_t size;
    engine_folder(&enhanced, folder);
    uint8_t *data = m->there[place - 1] ? saved_read(folder, place, &size, reason) : NULL;
    if (data) {
        choices.saved = place;
        m->launch = &enhanced;
        turn(m, PAGE_ENHANCED, ENHANCED_LOAD); // there may be others when it is over
    } else if (m->there[place - 1])
        snprintf(m->message, sizeof m->message, "%s", reason);
    free(data);
}

static void remember(Menu *m) {
    if (!settings_save())
        snprintf(m->message, sizeof m->message,
                 "second-harvest.cfg cannot be written: this is not remembered.");
}

static void full_screen(Menu *m, bool full) {
    choices.full_screen = m->full_screen = full;
    m->ask_screen = false;
    remember(m);
}

static bool any_enemy(void) {
    for (int i = 0; i < choices.opponents; i++)
        if (choices.others[i].team != 1)
            return true;
    return false;
}

static void match_choose(Menu *m) {
    const int which = setting_of(m->item);
    if (which >= 0) {
        const int next = place_of(which) + 1;
        *match_setting(which) = match_choices[which][next < MATCH_CHOICES && match_choices[which][next] >= 0 ? next : 0];
    } else if (is_map(m->item))
        choices.map = m->item - MAP_ITEMS;
    else if (m->item == OTHER_ADD)
        m->item = OTHER_ITEMS + OTHER_EACH * choices.opponents++;
    else { // those below it move up, and it is the first to come back
        const int other = (m->item - OTHER_ITEMS) / OTHER_EACH, last = --choices.opponents;
        for (int i = other; i < last; i++)
            for (int part = 0; part < 3; part++) {
                int *const here = match_setting(MATCH_OTHER + 3 * i + part), *const below = match_setting(MATCH_OTHER + 3 * i + 3 + part);
                const int value = *here;
                *here = *below;
                *below = value;
            }
        m->item = other < last ? OTHER_ITEMS + OTHER_EACH * other : OTHER_ADD;
    }
}

static void choose(Menu *m) {
    if (m->item >= MATCH_FIRST && m->item < MATCH_END) {
        match_choose(m);
        remember(m);
        return;
    }
    if (menu_row(m->item)) {
        saved_play(m, m->item - SAVED_FIRST + 1);
        return;
    }
    switch (m->item) {
    case TOP_CLASSIC:
        if (any_game())
            turn(m, PAGE_CLASSIC, CLASSIC_PLAY);
        else
            files_open(m, "");
        break;
    case TOP_ENHANCED:
        if (*engine_missing(&enhanced))
            files_open(m, "");
        else
            turn(m, PAGE_ENHANCED, ENHANCED_PLAY);
        break;
    case ENHANCED_PLAY:
        if (*engine_missing(&enhanced))
            files_open(m, engine_missing(&enhanced));
        else if (!any_enemy())
            snprintf(m->message, sizeof m->message, "Everybody is in your team: there is nobody to fight.");
        else {
            choices.saved = 0;
            m->launch = &enhanced;
        }
        break;
    case ENHANCED_LOAD: saved_open(m); break;
    case SAVED_BACK: turn(m, PAGE_ENHANCED, ENHANCED_LOAD); break;
    case TOP_SETTINGS: turn(m, PAGE_SETTINGS, m->full_screen ? FULL_ON : FULL_OFF); break;
    case TOP_EXIT: m->quit = true; break;
    case CLASSIC_100:
    case CLASSIC_107:
    case CLASSIC_107PLUS:
        if (!menu_ready(m, m->item))
            break;
        m->version = menu_engine(m, m->item);
        snprintf(choices.engine, sizeof choices.engine, "%s", m->version->id);
        remember(m);
        break;
    case QUESTIONS_ON:
    case QUESTIONS_OFF:
        choices.questions = m->questions = m->item == QUESTIONS_ON;
        remember(m);
        break;
    case CLASSIC_PLAY:
        if (*engine_missing(m->version))
            files_open(m, engine_missing(m->version));
        else
            m->launch = m->version;
        break;
    case FULL_ON:
    case FULL_OFF: full_screen(m, m->item == FULL_ON); break;
    case FILES_CHANGE: files_open(m, ""); break;
    case ASK_FULL:
    case ASK_WINDOW:
        full_screen(m, m->item == ASK_FULL);
        top(m);
        break;
    case CLASSIC_BACK:
    case ENHANCED_BACK:
    case SETTINGS_BACK: top(m); break;
    default: break;
    }
}

void menu_key(Menu *m, MenuKey key) {
    if (m->page == PAGE_FILES)
        return; // its keys come through files_type
    *m->message = 0;
    switch (key) {
    case KEY_BACK:
        if (m->page == PAGE_TOP) {
            m->quit = true;
            break;
        }
        if (m->page == PAGE_SAVED) {
            turn(m, PAGE_ENHANCED, ENHANCED_LOAD);
            break;
        }
        if (m->page == PAGE_SCREEN) // as it is, and not to be asked again
            full_screen(m, m->full_screen);
        top(m);
        break;
    case KEY_ACCEPT: choose(m); break;
    default: m->item = look_next(m, key); break;
    }
}

void menu_point(Menu *m, MenuItem item, bool click) {
    if (item == NO_ITEM || menu_page(item) != m->page || !menu_there(item))
        return;
    if (m->item != item)
        *m->message = 0;
    m->item = item;
    if (click)
        menu_key(m, KEY_ACCEPT);
}

void menu_open(Menu *m, bool linked, const char *message) {
    const Engine *chosen = find_engine(choices.engine);
    m->version = chosen && chosen->play && chosen != &enhanced ? chosen : engines;
    turn(m, PAGE_TOP, TOP_CLASSIC);
    if (!linked)
        files_open(m, message);
    else if (m->ask_screen)
        turn(m, PAGE_SCREEN, ASK_FULL);
}

// ---- The folder of the game ----

void files_open(Menu *m, const char *message) {
    if (m->page != PAGE_FILES)
        m->from = m->page;
    m->page = PAGE_FILES;
    *m->path = 0;
    snprintf(m->message, sizeof m->message, "%s", message);
}

void files_try(Menu *m, const char *path) {
    char reason[STORE_REASON];
    if (m->unlink)
        m->unlink();
    bool linked = settings_link(path, true, reason);
    if (m->page != PAGE_FILES)
        files_open(m, "");
    if (!linked) {
        snprintf(m->path, sizeof m->path, "%s", path);
        snprintf(m->message, sizeof m->message, "%s", reason);
        return;
    }
    if (m->ask_screen)
        turn(m, PAGE_SCREEN, ASK_FULL);
    else
        m->page = m->from;
    snprintf(m->message, sizeof m->message, "%s", *reason ? reason : menu_found());
}

void files_type(Menu *m, unsigned codepoint) {
    char *path = m->path, bytes[5] = {0};
    size_t length = strlen(path);
    switch (codepoint) {
    case 27:
        m->page = m->from;
        *m->message = 0;
        return;
    case 13:
        if (length) {
            char typed[STORE_PATH];
            memcpy(typed, path, length + 1);
            files_try(m, typed);
        }
        return;
    case 8:
        while (length && ((unsigned char)path[--length] & 0xc0) == 0x80)
            ;
        path[length] = 0;
        return;
    }
    if (codepoint < 32)
        return;
    if (codepoint < 0x80)
        bytes[0] = (char)codepoint;
    else if (codepoint < 0x800) {
        bytes[0] = (char)(0xc0 | codepoint >> 6);
        bytes[1] = (char)(0x80 | (codepoint & 63));
    } else if (codepoint < 0x10000) {
        bytes[0] = (char)(0xe0 | codepoint >> 12);
        bytes[1] = (char)(0x80 | (codepoint >> 6 & 63));
        bytes[2] = (char)(0x80 | (codepoint & 63));
    } else {
        bytes[0] = (char)(0xf0 | codepoint >> 18);
        bytes[1] = (char)(0x80 | (codepoint >> 12 & 63));
        bytes[2] = (char)(0x80 | (codepoint >> 6 & 63));
        bytes[3] = (char)(0x80 | (codepoint & 63));
    }
    files_paste(m, bytes);
}

void files_paste(Menu *m, const char *text) {
    char *path = m->path;
    size_t length = strlen(path), more = strcspn(text, "\r\n");
    if (length + more < sizeof m->path) {
        memcpy(path + length, text, more);
        path[length + more] = 0;
    }
    *m->message = 0;
}
