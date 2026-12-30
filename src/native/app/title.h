// The game's own title, "DUNE II" with the rule below it, out of the player's
// files: the picture TITLE.CPS and the colours INTRO.PAL of INTRO.PAK. The
// line "The Building of A Dynasty" is left away.
#pragma once
#include "store.h"

enum { TITLE_COLORS = 64 };
typedef struct {
    int width, height;               // 0: there is none
    uint8_t pixels[320 * 200];       // row after row; 0 is the ground, to be seen through
    uint8_t colors[TITLE_COLORS][3]; // of the numbers from 1
} Title;
// False, and a title of width 0, when the picture is not as it is known.
bool title_read(const StoreFile *intro, Title *title);
