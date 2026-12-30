/* The finale of the three houses: the scene tables of each and the
 * routine that plays the one of the player's house, followed by the end
 * credits. The level code calls it when the last mission is won.
 *
 * FBOV row 189, stub segment 32AA. One original source file; the names
 * are assigned, not historical.
 *
 * Build: bcc -ml -d.
 * EXACT: -d (merge equal strings) is needed; the empty scene names share
 * the 0 behind "AFINALA". */
#include "dune2.h"

/* The tables of the sequence player (gui.h), DS:1418..1689.
 * SequenceScene    name of the WSA file, duration (times 6 ticks),
 *                  frames, flags; duration 0 ends the table. frames is the
 *                  number of the one frame shown (SCENE_HOLD) or the number
 *                  of steps (SCENE_STILL)
 * SequenceCaption  text number, row of house colours, scene, y, start
 *                  delay, fade-in steps, end delay, fade-out steps; text
 *                  number -1 ends the table
 * SequenceSound    scene, EFFECT_ number, step of the scene; the last
 *                  row, with effect -1, is for a scene that the table does
 *                  not have, so its turn never comes
 * extra_...        the fifth argument of sequence_start, which never
 *                  reads it
 */
/* clang-format off */
/* [DS:1418] House Atreides */
SequenceScene scenes_atreides[] = {
    { "AFINALA", 35, 0, SCENE_HOLD | SCENE_FADE_IN },
    { "EFINALA", 60, 0, SCENE_ONCE | SCENE_BUFFERED },
    { "AFINALA", 40, 0, SCENE_ONCE | SCENE_BUFFERED },
    { "", 16, 10, SCENE_STILL },
    { "EFINALB", 55, 0, SCENE_HOLD },
    { "EFINALB", 20, 1, SCENE_HOLD | SCENE_BUFFERED },
    { "AFINALB", 20, 0, SCENE_ONCE | SCENE_BUFFERED },
    { "", 35, 10, SCENE_STILL | SCENE_FADE_OUT },
    { "", 0, 0, SCENE_STILL },
};
SequenceCaption events_atreides[] = {
    { INTRO_STR_GREETINGS_EMPEROR, 1, 0, 154, 1, 3, 14, 3 },
    { INTRO_STR_WHAT_IS_THE_MEANING, 4, 1, 154, 2, 3, 39, 2 },
    { INTRO_STR_YOU_ARE_FORMALLY, 1, 2, 154, 1, 3, 32, 3 },
    { INTRO_STR_THE_HOUSE_SHALL, 1, 4, 154, 1, 3, 14, 3 },
    { INTRO_STR_UNTIL_THEN_YOU_SHALL, 1, 4, 154, 1, 3, 32, 3 },
    { -1, -1, 0, 0, 0, 0, 0, 0 },
};
SequenceSound audio_atreides[] = {
    { 8, -1, 0 },
};
unsigned char extra_atreides[2] = { 8, 0 };

/* [DS:14A1] House Harkonnen.
 * v1.07: the caption WHAT_LIES_WHAT_ARE stays 22 steps, 40 in v1.0. */
SequenceScene scenes_harkonnen[] = {
    { "HFINALA", 40, 0, SCENE_ONCE | SCENE_BUFFERED | SCENE_FADE_IN },
    { "HFINALA", 40, 0, SCENE_ONCE | SCENE_BUFFERED },
    { "", 20, 10, SCENE_STILL },
    { "EFINALA", 60, 0, SCENE_ONCE | SCENE_BUFFERED },
    { "HFINALB", 45, 0, SCENE_HOLD },
    { "EFINALB", 40, 0, SCENE_HOLD },
    { "EFINALB", 10, 1, SCENE_HOLD | SCENE_BUFFERED },
    { "HFINALB", 20, 0, SCENE_HOLD },
    { "HFINALB", 45, 0, SCENE_ONCE | SCENE_BUFFERED },
    { "HFINALC", 45, 0, SCENE_ONCE },
    { "", 10, 10, SCENE_STILL | SCENE_FADE_OUT },
    { "", 0, 0, SCENE_STILL },
};
SequenceCaption events_harkonnen[] = {
    { INTRO_STR_YOU_ARE_INDEED_NOT, 0, 0, 154, 1, 3, 9, 3 },
    { INTRO_STR_YOU_HAVE_LIED_TO_US, 0, 1, 154, 1, 3, 14, 3 },
    { INTRO_STR_WHAT_LIES_WHAT_ARE, 4, 3, 154, 2, 3, 22, 3 },
    { INTRO_STR_YOUR_LIES_OF_LOYALTY, 0, 4, 154, 1, 3, 17, 3 },
    { INTRO_STR_A_CRIME_FOR_WHICH_YOU, 0, 5, 154, 1, 3, 17, 1 },
    { INTRO_STR_WITH_YOUR_LIFE, 0, 5, 154, 1, 1, 26, 3 },
    { INTRO_STR_NO_NO_NOOO, 4, 8, 154, 2, 2, 10, 3 },
    { -1, -1, 0, 0, 0, 0, 0, 0 },
};
SequenceSound audio_harkonnen[] = {
    { 8, EFFECT_FINALE_CLICK, 2 },
    { 8, EFFECT_FINALE_BLASTER, 10 },
    { 8, EFFECT_FINALE_FLESH, 12 },
    { 8, EFFECT_FINALE_CLICK, 36 },
    { 9, EFFECT_FINALE_BLASTER, 0 },
    { 9, EFFECT_FINALE_FLESH, 2 },
    { 9, EFFECT_FINALE_GLASS, 25 },
    { 11, -1, 0 },
};
unsigned char extra_harkonnen[2] = { 8, 0 };

/* [DS:156B] House Ordos.
 * v1.07: the caption WHAT_GAMES_WHAT_ARE stays 22 steps, 40 in v1.0. */
SequenceScene scenes_ordos[] = {
    { "OFINALA", 65, 0, SCENE_HOLD | SCENE_FADE_IN },
    { "EFINALA", 60, 0, SCENE_ONCE | SCENE_BUFFERED },
    { "OFINALA", 20, 0, SCENE_ONCE | SCENE_BUFFERED },
    { "", 19, 10, SCENE_STILL },
    { "OFINALB", 20, 0, SCENE_ONCE },
    { "", 15, 10, SCENE_STILL },
    { "OFINALC", 20, 0, SCENE_ONCE },
    { "", 22, 10, SCENE_STILL },
    { "EFINALB", 25, 0, SCENE_HOLD },
    { "EFINALB", 15, 1, SCENE_HOLD | SCENE_BUFFERED },
    { "OFINALD", 10, 0, SCENE_HOLD },
    { "OFINALD", 16, 0, SCENE_ONCE | SCENE_BUFFERED },
    { "", 20, 10, SCENE_STILL | SCENE_FADE_OUT },
    { "", 0, 0, SCENE_STILL },
};
SequenceCaption events_ordos[] = {
    { INTRO_STR_YOU_ARE_AWARE_EMPEROR, 2, 0, 154, 1, 3, 18, 3 },
    { INTRO_STR_WHAT_GAMES_WHAT_ARE, 4, 1, 154, 2, 3, 22, 3 },
    { INTRO_STR_I_AM_REFERRING_TO, 2, 2, 154, 1, 3, 15, 3 },
    { INTRO_STR_WE_WERE_YOUR_PAWNS, 2, 4, 154, 1, 3, 25, 3 },
    { INTRO_STR_WE_HAVE_DECIDED_TO, 2, 6, 154, 1, 3, 22, 3 },
    { INTRO_STR_YOU_ARE_TO_BE_OUR, 2, 8, 154, 3, 3, 40, 3 },
    { -1, -1, 0, 0, 0, 0, 0, 0 },
};
SequenceSound audio_ordos[] = {
    { 2, EFFECT_FINALE_LIZARD, 2 },
    { 6, EFFECT_FINALE_LIZARD, 1 },
    { 13, -1, 0 },
};
unsigned char extra_ordos[2] = { 8, 0 };
/* clang-format on */

/* EXACT: this prototype stands before the declaration headers; the order of
 * these is the order of the entries of the overlay (dune2.h). */
void far finale_show(void);

#include "g_data.h"
#include "g_menus.h"
#include "g_scenes.h"
#include "g_sounds.h"

/* [32AA:0000] Play the finale of the player's house with its music and
 * then the end credits. A house other than Harkonnen or Ordos gets the
 * Atreides finale. No voices are played (voice base -1). */
void far finale_show(void)
{
    text_resource_load("INTRO");
    audio_effect_control(VOICE_SET_FINALE);
    switch (player_house) {
    case HOUSE_HARKONNEN:
        sequence_start(scenes_harkonnen, events_harkonnen, -1, audio_harkonnen,
                       extra_harkonnen);
        audio_sequence_select(MUSIC_FINALE_HARKONNEN);
        sequence_run();
        driver_fade_b();
        sequence_free();
        break;
    case HOUSE_ORDOS:
        sequence_start(scenes_ordos, events_ordos, -1, audio_ordos,
                       extra_ordos);
        audio_sequence_select(MUSIC_FINALE_ORDOS);
        sequence_run();
        driver_fade_b();
        sequence_free();
        break;
    case HOUSE_ATREIDES:
    default:
        sequence_start(scenes_atreides, events_atreides, -1, audio_atreides,
                       extra_atreides);
        audio_sequence_select(MUSIC_FINALE_ATREIDES);
        sequence_run();
        driver_fade_b();
        sequence_free();
        break;
    }
    credits_play();
}
