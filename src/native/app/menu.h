// What the launcher's menu does, without how it looks (look.h): the engines
// and settings to choose from, and the page that asks for the folder of the
// game. It uses nothing of the game, because it comes before its files.
#pragma once
#include "engines.h"
#include "maps.h"
#include "saved.h"
#include "settings.h"
#include <stdbool.h>
#include <stdint.h>

typedef enum { PAGE_TOP, PAGE_CLASSIC, PAGE_ENHANCED, PAGE_SAVED, PAGE_SETTINGS, PAGE_SCREEN, PAGE_FILES, PAGES } MenuPage;
typedef enum {
    NO_ITEM = -1,
    // The top page
    TOP_CLASSIC,
    TOP_ENHANCED,
    TOP_SETTINGS,
    TOP_EXIT,
    // Classic: a version, the questions about the manual, and off it goes
    CLASSIC_100,
    CLASSIC_107,
    CLASSIC_107PLUS,
    QUESTIONS_ON,
    QUESTIONS_OFF,
    CLASSIC_PLAY,
    CLASSIC_BACK,
    // Enhanced: a list of maps, a random one first; and fields that go on to their next
    // value when they are chosen
    MATCH_FIRST,
    MAP_ITEMS = MATCH_FIRST,
    SIDE_ITEM = MAP_ITEMS + 1 + MAP_COUNT, // of a random map
    HOUSE_ITEM,
    OTHER_ITEMS, // for each opponent: house, difficulty, team, and away with it
    OTHER_DIFFICULTY = 1,
    OTHER_TEAM,
    OTHER_REMOVE,
    OTHER_EACH,
    OTHER_ADD = OTHER_ITEMS + OTHER_EACH * MATCH_OTHERS, // one more of them
    CREDIT_ITEM,
    FOG_ITEM,
    WORM_ITEM,
    MATCH_END,
    ENHANCED_PLAY = MATCH_END,
    ENHANCED_LOAD,
    ENHANCED_BACK,
    // The saved matches, a row for each place
    SAVED_FIRST,
    SAVED_BACK = SAVED_FIRST + SAVED_PLACES,
    // Settings
    FULL_ON,
    FULL_OFF,
    FILES_CHANGE,
    SETTINGS_BACK,
    // Asked once, when there is a game to play: full screen?
    ASK_FULL,
    ASK_WINDOW,
    MENU_ITEMS
} MenuItem;
typedef enum { KEY_UP, KEY_DOWN, KEY_LEFT, KEY_RIGHT, KEY_ACCEPT, KEY_BACK } MenuKey;
typedef struct {
    MenuPage page, from;    // from: where PAGE_FILES was opened
    MenuItem item;          // chosen, on this page
    const Engine *version;  // of Classic
    bool questions;         // about the manual
    bool full_screen;       // main.c makes the window so
    bool ask_screen;        // PAGE_SCREEN is still to come
    char saved[SAVED_PLACES][SAVED_TEXT]; // of PAGE_SAVED, since it was opened
    bool there[SAVED_PLACES];             // and whether it can be played
    char message[256];      // in place of the bar's words
    char path[4096];        // being typed on PAGE_FILES, UTF-8
    uint64_t tick, entered; // in sixtieths of a second: now, and of the first picture
    bool quit;
    const Engine *launch; // to be run by main.c
    void (*unlink)(void); // called before the files in memory change, or NULL
} Menu;

// The first page: the menu, the question about the screen or, with a message,
// the folder.
void menu_open(Menu *m, bool linked, const char *message);
MenuPage menu_page(MenuItem item); // the page it stands on
bool menu_there(MenuItem item);    // false for what has no use now, as an opponent that does not play
bool menu_field(MenuItem item);    // its name is the value of a setting, which it changes
bool menu_aside(MenuItem item);    // in the panel on the right
const char *menu_name(const Menu *m, MenuItem item);
// False for what cannot be had now. Choosing Classic without the files of the
// game asks for them.
bool menu_ready(const Menu *m, MenuItem item);
bool menu_row(MenuItem item);                            // a saved match
bool menu_choice(MenuItem item);                         // one of a row, of which one holds
bool menu_holds(const Menu *m, MenuItem item);           // this one
const Engine *menu_engine(const Menu *m, MenuItem item); // it stands for, or NULL
// For the bar: where the files or saved games are, a name and the path behind
// it (or ""), and the keys of the page.
const char *menu_where(const Menu *m, const char **path);
const char *menu_keys(const Menu *m);
// The folder that is read, and of which version its files are.
const char *menu_folder(void); // or ""
const char *menu_found(void);
void menu_key(Menu *m, MenuKey key);
// The pointer is on this item (look_item).
void menu_point(Menu *m, MenuItem item, bool click);

void files_open(Menu *m, const char *message);
void files_type(Menu *m, unsigned codepoint); // 8, 13 and 27 are the keys
void files_paste(Menu *m, const char *text);
void files_try(Menu *m, const char *path);
