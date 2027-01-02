// What is remembered from one start to the next: second-harvest.cfg beside the
// executable, UTF-8, a line for each version that was linked and for each
// setting that was chosen,
//   v1.0 = C:\GAMES\DUNE2
//   engine = classic107
//   questions = off
//   full screen = on
//   landscape = crossroads
//   house = ordos
//   opponents = 2
//   map = 128
//   credits = 5000
//   explored = grey
//   sandworms = off
//   opponent 1 house = ordos
//   opponent 1 difficulty = hard
//   opponent 1 team = 1
//   music = 3
//   sound = 8
//   text = on
//   ticks = coins
// Those from landscape on are of Enhanced, and only there when they are not the usual
// ones. "difficulty = hard", as 0.3.0 wrote it, is read for all the opponents.
// Lines with other words are passed over, and gone when it is written again.
#pragma once
#include "store.h"

// The folder of the executable with a separator behind it, and a name in it.
// False when that is too long or not known.
bool beside(const char *executable, const char *name, char path[STORE_PATH]);
// The whole path of a file or folder that is there; else it stays.
void absolute(char path[STORE_PATH]);

enum { MATCH_OTHERS = 3 }; // the most opponents
typedef struct {
    char engine[24];            // the id of the one chosen last, or ""
    int questions, full_screen; // 1 and 0; -1 when it was never chosen
    // The next match of Enhanced: always one of match_choices.
    int map; // of maps.h, from 1 on; 0: a random one with the side below
    // house: 0 Harkonnen, 1 Atreides, 2 Ordos
    // fog: 0 what was seen once stays visible, 1 it turns grey when nobody is there
    // worms: 1 there are sandworms, 0 there are none
    int house, opponents, side, credits, fog, worms;
    // house: also 3, any; difficulty: 0 easy, 1 normal, 2 hard; team: the player is in 1
    struct {
        int house, difficulty, team;
    } others[MATCH_OTHERS];
    int music, sound; // how loud, 0 to 10
    bool coins;       // the credits tick like coins, not as in the original
    bool text;        // about the match, on the screen
    int saved; // not remembered: the place of the saved match (saved.h) to go on with, or 0
} Choices;
extern Choices choices;
enum { MATCH_HOUSE, MATCH_OPPONENTS, MATCH_SIDE, MATCH_CREDITS, MATCH_FOG, MATCH_WORMS, MATCH_OTHER, // three for each of the others
       MATCH_SETTINGS = MATCH_OTHER + 3 * MATCH_OTHERS, MATCH_CHOICES = 4 };
extern const int match_choices[MATCH_SETTINGS][MATCH_CHOICES]; // -1: no more of them
int *match_setting(int which);                                 // its place in choices
// Writes them; false when that is not possible.
bool settings_save(void);

// Take the choices, and link the folders remembered. False when there are none, or when one is
// refused; then reason says why, and it stays remembered.
bool settings_read(const char *executable, char reason[STORE_REASON]);
// Link a folder and, with keep, remember it. True when it is linked; reason
// then is empty or says that it could not be remembered.
bool settings_link(const char *path, bool keep, char reason[STORE_REASON]);
// The folder of a version, or "".
const char *settings_folder(FileSet set);
