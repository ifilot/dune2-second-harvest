/* The tile animations that moving units, dead units and explosions
 * start: command streams for the image stamps (stamp.c). Data only.
 *
 * Data segment 31C7 (directory row 168), 0000..017F. It is not known
 * which original source file held it; the names are assigned, not
 * historical.
 *
 * A stream is a list of words: the number of the command in the upper
 * four bits, its operand in the lower twelve (stamp.c has the handlers).
 * Whoever starts a stream also names the group of its images, and the
 * image numbers count within that group. Every stream has room for eight
 * words; the unused ones are 0 and never reached.
 *
 * Build: bcc -ml -y.
 * EXACT: all arrays share one far segment. Without the option below the
 * compiler gives each far array a segment of its own. */
#pragma option -zETILE_ANIM_DATA
#include "dune2.h"
#include "g_view.h"

#define ANIM_WORDS 8

/* The commands, read by image_stamp_update (stamp.c). The animations of
 * the structures use the other commands of the same set (strudata.c). */
#define REMOVE 0x0000                /* clear the tile, stop */
#define OVERLAY(n) (0x2000 | (n))    /* show image n on the tile */
#define WAIT(ticks) (0x3000 | (ticks)) /* plus 0 to 3 ticks at random */
#define SOUND(n) (0x5000 | (n))      /* play sound effect n */

#define STAY WAIT(600)
#define SOUND_CRUSHED SOUND(EFFECT_CRUSHED)

typedef unsigned TileAnimation[ANIM_WORDS];

/* clang-format off */

/* [31C7:0000] Image group 5: the tracks a vehicle leaves on sand, by
 * its heading in eight steps from north, clockwise. Opposite headings
 * have the same images. */
TileAnimation far unit_tracks[8]={
    { OVERLAY(0), STAY, OVERLAY(4), STAY, REMOVE },
    { OVERLAY(1), STAY, OVERLAY(5), STAY, REMOVE },
    { OVERLAY(2), STAY, OVERLAY(6), STAY, REMOVE },
    { OVERLAY(3), STAY, OVERLAY(7), STAY, REMOVE },
    { OVERLAY(0), STAY, OVERLAY(4), STAY, REMOVE },
    { OVERLAY(1), STAY, OVERLAY(5), STAY, REMOVE },
    { OVERLAY(2), STAY, OVERLAY(6), STAY, REMOVE },
    { OVERLAY(3), STAY, OVERLAY(7), STAY, REMOVE }
};

/* [31C7:0080] Image group 4: a dead unit whose type is drawn as
 * DISPLAY_STEPS_3, a single man. vm_stamp (unitscr.c) takes the third or
 * fourth when the script variable VAR_STATE of the unit is 1.
 *
 * State 1 means that the unit was run over: unit_move sets it when a
 * crushing vehicle reaches a foot unit. */
TileAnimation far stamp_steps_3[4]={
    { OVERLAY(0), STAY, OVERLAY(1), STAY, REMOVE },     /* on sand */
    { OVERLAY(0), STAY, REMOVE },                       /* elsewhere */
    { OVERLAY(4), SOUND_CRUSHED, STAY, REMOVE },        /* run over, sand */
    { OVERLAY(5), SOUND_CRUSHED, STAY, REMOVE }         /* run over */
};

/* [31C7:00C0] Image group 4: a dead unit of any other type, chosen in
 * the same way. */
TileAnimation far stamp_other[4]={
    { OVERLAY(2), STAY, OVERLAY(3), STAY, REMOVE },
    { OVERLAY(2), STAY, REMOVE },
    { OVERLAY(4), SOUND_CRUSHED, STAY, REMOVE },
    { OVERLAY(5), SOUND_CRUSHED, STAY, REMOVE }
};

/* [31C7:0100] Image group 3: the wreck of an aircraft that was shot down,
 * 0 a 'thopter and 4 a carryall. effect_stamp (explosn.c) adds its
 * operand (0 or 4), one random bit, and 2 off sand.
 *
 * ORIGINAL: the random bit makes no difference; the two streams of each
 * pair are equal. */
TileAnimation far effect_streams[8]={
    { OVERLAY(1), STAY, OVERLAY(2), STAY, REMOVE },     /* 0, on sand */
    { OVERLAY(1), STAY, OVERLAY(2), STAY, REMOVE },
    { OVERLAY(0), STAY, REMOVE },                       /* 0, elsewhere */
    { OVERLAY(0), STAY, REMOVE },
    { OVERLAY(4), STAY, OVERLAY(5), STAY, REMOVE },     /* 4, on sand */
    { OVERLAY(4), STAY, OVERLAY(5), STAY, REMOVE },
    { OVERLAY(3), STAY, REMOVE },                       /* 4, elsewhere */
    { OVERLAY(3), STAY, REMOVE }
};

/* clang-format on */
