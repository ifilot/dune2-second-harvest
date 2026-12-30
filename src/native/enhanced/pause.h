// The menu of a match: go on, save, load, options, help, begin again and leave.
// The match waits while it is open. It knows no window and changes nothing of the
// match itself. It looks like the menu of the launcher (app/pieces.h), in the middle. It gives back what the player wants (PauseDo), and play.c does it.
#pragma once
#include "app/pieces.h"
#include "app/saved.h"
#include "skirmish.h"
#include "view.h"

typedef enum { PAUSE_OFF, PAUSE_MENU, PAUSE_SAVE, PAUSE_LOAD, PAUSE_OPTIONS, PAUSE_HELP, PAUSE_QUESTION, PAUSE_RESULTS } PausePage;
typedef enum { DO_NOTHING, DO_SAVE, DO_LOAD, DO_RESTART, DO_AGAIN, DO_LEAVE, DO_OPTIONS } PauseDo;
typedef enum { PAUSE_UP, PAUSE_DOWN, PAUSE_LEFT, PAUSE_RIGHT, PAUSE_ENTER, PAUSE_BACK } PauseKey;
enum { VOLUME_MOST = 10, SPEED_MOST = 8 };

typedef struct {
    PausePage page;
    bool direct;        // a key has opened this page: BACK goes to the match, not to the menu
    int chosen;         // of pause_items
    const char *folder; // of the saved matches
    Result result;      // of the match
    Results results;    // and what is on the page of them
    double seconds;     // that this page is open: the bars grow
    bool kept;          // nothing is lost when it ends now
    int place;          // of a saved match, for DO_SAVE and DO_LOAD
    PauseDo asks;       // of PAUSE_QUESTION: whether to do that
    char lines[SAVED_PLACES][SAVED_TEXT];
    bool taken[SAVED_PLACES], good[SAVED_PLACES];
    char note[STORE_REASON]; // on the page, until something else happens
    int music, sound, speed; // DO_OPTIONS: one of them is another
    bool coins;              // and this: what the credits sound like
    bool text;               // and this: about the match and what is selected, on the screen
} Pause;

void pause_open(Pause *p, PausePage page, bool direct);
// After DO_SAVE and DO_LOAD: what came of it, to be shown.
void pause_done(Pause *p, bool good, const char *note);
void pause_time(Pause *p, double seconds); // so much more of it
bool pause_grows(const Pause *p);          // a bar of the results does, which can be heard
PauseDo pause_key(Pause *p, PauseKey key);
PauseDo pause_number(Pause *p, int place); // a key 1 to SAVED_PLACES
// at: in dots of the layer.
void pause_point(Pause *p, const View *v, Point at);
PauseDo pause_click(Pause *p, const View *v, Point at);
void pause_paint(const Pause *p, View *v); // into LAYER_MENU, also when it is off

typedef struct {
    Rect place;
    const char *name;
    PieceKind kind;
    bool ready, held; // held: the one of a row that is in force
} PauseItem;
enum { PAUSE_ITEMS = SAVED_PLACES + 5 };
int pause_items(const Pause *p, PauseItem items[PAUSE_ITEMS]); // before they go to the middle

typedef struct {
    const char *key, *what;
} HelpLine;
enum { HELP_KEY = 14, HELP_WHAT = 80 }; // letters that there is room for
const HelpLine *pause_help(int *count);
