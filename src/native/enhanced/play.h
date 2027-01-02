// Enhanced in a window: a match against the computer (skirmish.h), until the
// player leaves it. For the launcher and for main.c.
#pragma once
#include "app/store.h"
#include "platform/display.h"
#include "skirmish.h"

enum { OPPONENTS_MOST = 3, YOUR_TEAM = 1 };
typedef struct {
    int map;             // of app/maps.h, from 1 on; or 0, a landscape of the seed
    uint32_t seed;       // its number; on a map it says who begins where
    int side, opponents; // of the map in tiles; 1 to OPPONENTS_MOST
    House house;
    Side others[OPPONENTS_MOST]; // the opponents; the player at the screen is in YOUR_TEAM
    int32_t credits;     // of every player at the start
    bool fades;          // Match.fades
    bool worms;          // there are sandworms
    bool watched;        // the computer plays for the player too
    bool mute;
    const char *saves;   // the folder of the saved matches
    int saved;           // goes on with that one (app/saved.h) instead of a new match, or 0
    const char *message; // why there are no files of the game, or NULL
} PlaySetup;
PlaySetup play_usual(void); // another landscape each second
bool play_enemies(const Side *others, int opponents); // not all of them are in the player's team

// In a window whose context is current and of OpenGL 3.3. It sets callbacks,
// limits and cursor and does not take them back. only_try: a few pictures, and
// whether OpenGL shows them as it should. False when OpenGL does not do it.
bool play_window(GLFWwindow *window, HostPlace *place, const PlaySetup *setup, bool only_try);
// Without a window, for the checks: the picture after so many ticks, as PPM.
int play_picture(const PlaySetup *setup, const char *file, int ticks, int width, int height, int zoom);
// For the launcher (app/engines.c), with the match in choices (app/settings.h). With --script, as in its checks, only_try.
int enhanced_host_play(const HostCall *call);
