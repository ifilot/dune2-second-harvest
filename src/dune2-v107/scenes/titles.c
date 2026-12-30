/* The opening titles: the logos of the two companies, then the
 * introduction, a sequence of animations with captions and sounds.
 *
 * FBOV row 194, stub segment 32BD, 0000..03BC. One original source file;
 * the names are assigned, not historical.
 *
 * Main data: the four tables of the introduction, each in a far segment
 * of its own. The string literals are DS:1DA0..1E44, first the names in
 * the scene table.
 *
 * How the routines relate: the start-up code calls intro, which shows the
 * logos with intro_logos and has the sequence player (sequence.c) play
 * the tables. Where sequence_can_skip is set, a key ends either part.
 *
 * Build: bcc -ml -y -d.
 * EXACT: -d (merge equal strings) is needed; the empty scene name is used
 * many times and stored once. */

#include "dune2.h"

struct intro_pair {
    /* Never read. A scene number and a number of 93 to 99 that rises by
     * one; no sound bank of the introduction has sequences 93 to 99. */
    unsigned char scene, number;
};

/* The tables of the introduction. The records are those of gui.h.
 * EXACT: arrays without a length. Each opens a far segment of its own;
 * with a length it would share the segment of the table before it. */
/* clang-format off */
/* [2AC0:0000] The scenes: name of the WSA file, duration in units of 6
 * ticks, frames, flags. Duration 0 ends the table. frames is the number of
 * steps of a SCENE_STILL or SCENE_LOOP scene; SCENE_ONCE does not use
 * it. */
SequenceScene far intro_scenes[] = {
    {"", 20, 10, SCENE_STILL | SCENE_BUFFERED},
    {"INTRO1", 45, 0, SCENE_ONCE | SCENE_AT_ORIGIN | SCENE_BUFFERED},
    {"", 50, 10, SCENE_STILL | SCENE_FADE_OUT | SCENE_BUFFERED},
    {"INTRO2", 80, 0, SCENE_ONCE | SCENE_FADE_IN | SCENE_BUFFERED},
    {"", 20, 10, SCENE_STILL | SCENE_FADE_OUT},
    {"INTRO3", 100, 0, SCENE_ONCE | SCENE_FADE_IN | SCENE_BUFFERED},
    {"", 30, 10, SCENE_STILL},
    {"INTRO9", 200, 0, SCENE_ONCE | SCENE_FADE_OUT | SCENE_DISSOLVE},
    {"INTRO10", 75, 15, SCENE_LOOP | SCENE_FADE_IN | SCENE_BUFFERED},
    {"EFINALA", 57, 0, SCENE_ONCE | SCENE_BUFFERED},
    {"", 1, 2, SCENE_STILL},
    {"INTRO11", 63, 0, SCENE_ONCE | SCENE_FADE_OUT | SCENE_BUFFERED},
    {"INTRO4", 130, 0, SCENE_ONCE | SCENE_FADE_IN | SCENE_FADE_OUT |
        SCENE_BUFFERED},
    {"", 40, 10, SCENE_STILL},
    {"INTRO6", 90, 0, SCENE_ONCE | SCENE_FADE_IN | SCENE_BUFFERED},
    {"INTRO7a", 55, 0, SCENE_ONCE | SCENE_SHUFFLE},
    {"INTRO7b", 45, 0, SCENE_ONCE},
    {"INTRO8a", 30, 0, SCENE_ONCE | SCENE_SHUFFLE},
    {"INTRO8b", 30, 0, SCENE_ONCE},
    {"INTRO8c", 50, 0, SCENE_ONCE | SCENE_FLASH},
    {"INTRO5", 90, 40, SCENE_LOOP | SCENE_FADE_IN | SCENE_FADE_OUT |
        SCENE_BUFFERED},
    {"", 100, 50, SCENE_STILL},
    {"", 0, 0, SCENE_STILL}
};

/* [2ACC:0000] The captions: text number in INTRO.ENG, palette index n
 * (its six colours start at colour 144 + 16 * n), scene, y; then the
 * delay before it appears, the length of its fade in, the delay before it
 * goes and the length of its fade out. The delays count steps of the
 * scene, the fades steps of 8 ticks. A text number -1 ends the table.
 * v1.07: the two captions of scene 11 stay for 20 steps, 7 in v1.0. */
SequenceCaption far intro_captions[] = {
    {INTRO_STR_PRESENT, 0, 0, 94, 1, 2, 7, 2},
    {0, 0, 1, 154, 45, 1, 1, 1},
    {INTRO_STR_THE_BUILDING_OF_A, 0, 2, 104, 1, 5, 7, 64},
    {INTRO_STR_THE_PLANET_ARRAKIS, 0, 3, 154, 3, 5, 35, 5},
    {INTRO_STR_LAND_OF_SAND, 0, 5, 154, 1, 4, 16, 4},
    {INTRO_STR_HOME_OF_THE_SPICE, 0, 5, 154, 3, 4, 16, 4},
    {INTRO_STR_THE_SPICE_CONTROLS, 0, 7, 154, 1, 5, 25, 5},
    {INTRO_STR_WHOEVER_CONTROLS_DUNE, 0, 7, 154, 2, 5, 27, 9},
    {INTRO_STR_THE_EMPEROR_HAS, 0, 8, 154, 1, 5, 10, 5},
    {INTRO_STR_THE_HOUSE_THAT, 4, 9, 154, 1, 4, 24, 4},
    {INTRO_STR_THERE_ARE_NO_SET, 4, 11, 154, 1, 4, 20, 3},
    {INTRO_STR_AND_NO_RULES_OF, 4, 11, 154, 1, 3, 20, 4},
    {INTRO_STR_VAST_ARMIES_HAVE, 0, 12, 154, 10, 3, 30, 4},
    {INTRO_STR_NOW_THREE_HOUSES, 0, 13, 85, 0, 2, 10, 1},
    {INTRO_STR_THE_NOBLE_ATREIDES, 0, 14, 154, 32, 2, 35, 7},
    {INTRO_STR_THE_INSIDIOUS_ORDOS, 0, 15, 154, 5, 2, 26, 7},
    {INTRO_STR_AND_THE_EVIL, 0, 17, 154, 1, 2, 34, 7},
    {INTRO_STR_ONLY_ONE_HOUSE_WILL, 0, 20, 154, 1, 4, 29, 5},
    {INTRO_STR_YOUR_BATTLE_FOR_DUNE, 0, 21, 85, 0, 3, 20, 0},
    {INTRO_STR_NOW, 0, 21, 85, 0, 0, 3, 15},
    {-1, -1, 0, 0, 0, 0, 0, 0}
};

/* [2ADA:0000] The sounds: scene, number of the effect (EFFECT_,
 * sound.h), step of the scene. The last row is for scene 22, which is
 * the end of the scenes. */
SequenceSound far intro_sounds[] = {
    {5, EFFECT_INTRO_WIND, 12}, {7, EFFECT_INTRO_CLANK, 19},
    {7, EFFECT_INTRO_109, 33}, {7, EFFECT_INTRO_BRAKES, 52},
    {12, EFFECT_INTRO_105, 2}, {12, EFFECT_INTRO_106, 4},
    {12, EFFECT_INTRO_106, 20}, {12, EFFECT_INTRO_111, 22},
    {12, EFFECT_INTRO_106, 37}, {12, EFFECT_INTRO_CLANK, 38},
    {14, EFFECT_INTRO_GUNSHOT, 21}, {14, EFFECT_INTRO_GUNSHOT, 22},
    {14, EFFECT_INTRO_GUNSHOT, 23}, {14, EFFECT_INTRO_GUNSHOT, 24},
    {14, EFFECT_INTRO_GUNSHOT, 25}, {14, EFFECT_INTRO_GUNSHOT, 26},
    {14, EFFECT_INTRO_GUNSHOT, 27}, {14, EFFECT_INTRO_GUNSHOT, 28},
    {14, EFFECT_INTRO_GUNSHOT, 29}, {14, EFFECT_INTRO_GUNSHOT, 30},
    {14, EFFECT_INTRO_GUNSHOT, 31}, {14, EFFECT_INTRO_GLASS, 32},
    {14, EFFECT_INTRO_GLASS, 33}, {14, EFFECT_INTRO_GLASS, 34},
    {14, EFFECT_INTRO_GUNSHOT, 51}, {14, EFFECT_INTRO_GUNSHOT, 52},
    {14, EFFECT_INTRO_GUNSHOT, 53}, {14, EFFECT_INTRO_GUNSHOT, 54},
    {14, EFFECT_INTRO_GUNSHOT, 55}, {14, EFFECT_INTRO_GUNSHOT, 56},
    {14, EFFECT_INTRO_GUNSHOT, 57}, {14, EFFECT_INTRO_GUNSHOT, 58},
    {14, EFFECT_INTRO_GUNSHOT, 59}, {14, EFFECT_INTRO_GUNSHOT, 60},
    {14, EFFECT_INTRO_GUNSHOT, 61}, {14, EFFECT_INTRO_GLASS, 62},
    {14, EFFECT_INTRO_GLASS, 63}, {15, EFFECT_INTRO_MISSILE, 5},
    {15, EFFECT_INTRO_MISSILE, 9}, {15, EFFECT_INTRO_116, 19},
    {16, EFFECT_INTRO_MISSILE, 3}, {16, EFFECT_INTRO_MISSILE, 13},
    {17, EFFECT_INTRO_GUNSHOT, 2}, {17, EFFECT_INTRO_GUNSHOT, 3},
    {17, EFFECT_INTRO_GUNSHOT, 4}, {17, EFFECT_INTRO_115, 5},
    {17, EFFECT_INTRO_GUNSHOT, 7}, {17, EFFECT_INTRO_115, 8},
    {17, EFFECT_INTRO_GUNSHOT, 9}, {17, EFFECT_INTRO_GUNSHOT, 10},
    {17, EFFECT_INTRO_GUNSHOT, 11}, {17, EFFECT_INTRO_GUNSHOT, 12},
    {17, EFFECT_INTRO_GUNSHOT, 13}, {17, EFFECT_INTRO_GUNSHOT, 14},
    {18, EFFECT_INTRO_GUNSHOT, 3}, {18, EFFECT_INTRO_GUNSHOT, 4},
    {18, EFFECT_INTRO_GUNSHOT, 5}, {18, EFFECT_INTRO_115, 6},
    {18, EFFECT_INTRO_GUNSHOT, 7}, {18, EFFECT_INTRO_GUNSHOT, 8},
    {18, EFFECT_INTRO_GUNSHOT, 9}, {18, EFFECT_INTRO_GUNSHOT, 10},
    {18, EFFECT_INTRO_GUNSHOT, 11}, {18, EFFECT_INTRO_GUNSHOT, 12},
    {18, EFFECT_INTRO_GUNSHOT, 13}, {18, EFFECT_INTRO_GUNSHOT, 14},
    {18, EFFECT_INTRO_GUNSHOT, 15}, {19, EFFECT_INTRO_GUNSHOT, 2},
    {19, EFFECT_INTRO_GUNSHOT, 3}, {19, EFFECT_INTRO_GUNSHOT, 4},
    {19, EFFECT_INTRO_GUNSHOT, 5}, {19, EFFECT_INTRO_GUNSHOT, 6},
    {19, EFFECT_INTRO_GUNSHOT, 7}, {19, EFFECT_INTRO_GUNSHOT, 8},
    {19, EFFECT_INTRO_GUNSHOT, 9}, {19, EFFECT_INTRO_GUNSHOT, 10},
    {19, EFFECT_INTRO_GUNSHOT, 11}, {19, EFFECT_INTRO_GUNSHOT, 12},
    {19, EFFECT_INTRO_GUNSHOT, 13}, {19, EFFECT_INTRO_GUNSHOT, 14},
    {19, EFFECT_INTRO_GUNSHOT, 15}, {19, EFFECT_INTRO_BLOWUP_1, 18},
    {19, EFFECT_INTRO_BLOWUP_2, 28}, {22, -1, 0}
};

/* [2AEA:0000] Passed to sequence_start, which never reads it. The first
 * number is probably a scene. */
struct intro_pair far intro_pairs[] = {
    {1, 93}, {3, 94}, {8, 95}, {12, 96}, {14, 97}, {15, 98}, {17, 99}
};
/* clang-format on */

/* The public routines of this file.
 * EXACT: declared here, in front of the declaration headers and in this
 * order; it is the order of the entries of the overlay. */
void far intro(void);
void far intro_logos(void);

#include "g_data.h"
#include "g_flow.h"
#include "g_menus.h"
#include "g_scenes.h"
#include "g_sounds.h"
#include "e_data.h"
#include "e_video.h"
#include "e_files.h"
#include "e_input.h"
#include "e_time.h"

/* [32BD:0000] Play the logos and the introduction with the texts of
 * INTRO.ENG. The texts of the game are not loaded again here; the caller
 * does that. */
void far intro(void)
{
    /* v1.07: before the texts are loaded; v1.0 did it after the logos. */
    ui_state_transition(UI_MODE_INTRO);
    text_resource_load("INTRO");
    intro_logos();
    if (!input_ascii_poll() || !sequence_can_skip) {
        audio_sequence_select(MUSIC_INTRO);
        sequence_start(intro_scenes, intro_captions, VOICE_INTRO_FIRST,
                       intro_sounds, intro_pairs);
        sequence_run();
        driver_fade_b();
        sequence_free();
    }
    ui_state_transition(UI_MODE_OFF);
    text_resource_load(0);
}

/* [32BD:008B] Show the Westwood animation, then the pictures AND.ENG and
 * VIRGIN.CPS, each faded in and out. The voices of the introduction are
 * loaded after the animation, unless a key was pressed and
 * sequence_can_skip is set.
 *
 * With sequence_can_skip set, a key during one of the waits goes straight
 * to the end.
 *
 * ORIGINAL: `skipped` is never read. The size passed as the last argument
 * of picture_load is not looked at for these files. */
void far intro_logos(void)
{
    long deadline;
    int previous_page;
    void far *animation;
    register int skipped = 0;
    register int frame;
    previous_page = page_select(PAGE_SCREEN);
    palette_set(palette_black);
    page_clear_selected();
    resource_read_file("WESTWOOD.PAL", graphics_palette, PALETTE_BYTES);
    /* The Westwood animation, with its music. The first frame fades in;
     * the buffer reaches over the slots 3, 5 and 7. */
    animation = wsa_open("WESTWOOD.WSA", resource_slot(SLOT_BACK),
                         page_sizes[SLOT_BACK] + page_sizes[SLOT_WORK] +
                             page_sizes[SLOT_SPRITES],
                         1, 0L);
    /* EXACT: the assignment inside the call. */
    wsa_display(animation, frame = 0, 0, 0, PAGE_SCREEN, 0);
    palette_fade(graphics_palette, 60);
    audio_sequence_select(MUSIC_LOGO);
    clock_countdown = 360;
    while (wsa_display(animation, frame++, 0, 0, PAGE_SCREEN, 0)) {
        deadline = clock_ui_ticks + 6;
        while (deadline > clock_ui_ticks) {
        }
    }
    wsa_close(animation);
    /* Load the voices while the last frame stands. */
    /* EXACT: the second test of sequence_can_skip. */
    if (!sequence_can_skip || (!input_ascii_poll() && sequence_can_skip))
        audio_effect_control(VOICE_SET_INTRO);
    /* Leave it until 360 ticks after the music began, fade out and let the
     * music end. */
    while (clock_countdown) {
        if (input_ascii_poll() && sequence_can_skip) {
            skipped = 1;
            goto finished;
            break; /* EXACT */
        }
    }
    palette_fade(palette_black, 60);
    while (driver_sequence_active_b()) {
    }
    while (clock_countdown) {
        if (input_ascii_poll() && sequence_can_skip) {
            skipped = 1;
            goto finished;
            break; /* EXACT */
        }
    }
    palette_fade(palette_black, 60);
    page_clear_selected();
    /* The picture AND.CPS, for 60 ticks. v1.07: it is AND.ENG, .GER or
     * .FRE. */
    picture_load(language_file_name("AND"), PAGE_BACK, PAGE_BACK,
                 graphics_palette, page_sizes[PAGE_BACK]);
    page_copy_rect(0, 0, 0, 0, 40, 200, PAGE_BACK, PAGE_SCREEN);
    palette_fade(graphics_palette, 30);
    clock_countdown = 60;
    while (clock_countdown) {
        if (input_ascii_poll() && sequence_can_skip) {
            skipped = 1;
            goto finished;
            break; /* EXACT */
        }
    }
    palette_fade(palette_black, 30);
    page_clear(PAGE_SCREEN);
    /* The picture VIRGIN.CPS, for 180 ticks. */
    picture_load("VIRGIN.CPS", PAGE_BACK, PAGE_BACK, graphics_palette,
                 page_sizes[PAGE_BACK]);
    page_copy_rect(0, 0, 0, 0, 40, 200, PAGE_BACK, PAGE_SCREEN);
    palette_fade(graphics_palette, 30);
    clock_countdown = 180;
    while (clock_countdown) {
        if (input_ascii_poll() && sequence_can_skip) {
            skipped = 1;
            goto finished;
            break; /* EXACT */
        }
    }
    /* v1.07: v1.0 fades to black here too, and so twice without a key. */
finished:
    palette_fade(palette_black, 30);
    page_clear(PAGE_SCREEN);
    page_select(previous_page);
    return; /* EXACT */
}
