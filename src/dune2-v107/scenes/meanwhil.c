/* The "meanwhile" cut scenes: after the missions that bring the
 * campaign to level 4 and to level 8, one for each house, with their
 * scene tables.
 *
 * FBOV row 190, stub segment 32AD. One original source file; the names
 * are assigned, not historical.
 *
 * Main data
 *   scenes_L_HOUSE, events_L_HOUSE, audio_L_HOUSE   the tables of level L
 *
 * How the routines relate
 *   meanwhile_show picks the tables and hands them to meanwhile_play,
 *   which runs the sequence player (sequence.c).
 *
 * Build: bcc -ml -d.
 * EXACT: -d (merge equal strings) is needed; the tables share their
 * names "MEANWHIL", "EFINALA" and "". */
#include "dune2.h"

/* The tables of the sequence player (gui.h), DS:168A..1921.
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
/* [DS:168A] Level 4, Atreides.
 * v1.07: the caption YOU_LET_THE_ATREIDES_DEFEAT stays 22 steps, 40 in
 * v1.0. */
SequenceScene scenes_4_atreides[] = {
    { "", 50, 10, SCENE_STILL },
    { "MEANWHIL", 75, 2, SCENE_HOLD | SCENE_BUFFERED | SCENE_FADE_IN },
    { "EFINALA", 60, 0, SCENE_ONCE | SCENE_BUFFERED },
    { "MEANWHIL", 70, 2, SCENE_HOLD | SCENE_BUFFERED | SCENE_FADE_OUT },
    { "", 0, 0, SCENE_STILL },
};
SequenceCaption events_4_atreides[] = {
    { STR_AT_THE_EMPERORS_PALACE, 1, 0, 85, 1, 3, 6, 3 },
    { STR_YOU_OF_ALL_PEOPLE_SHOULD, 4, 1, 154, 1, 3, 11, 2 },
    { STR_YES_YOUR_EXCELLENCY_I, 0, 1, 154, 1, 3, 7, 0 },
    { STR_YOU_LET_THE_ATREIDES_DEFEAT, 4, 2, 154, 0, 0, 22, 3 },
    { STR_I_DID_NOT_LET, 0, 3, 154, 1, 3, 4, 0 },
    { STR_I_WILL_NOT_ALLOW_IT_TO, 4, 3, 154, 0, 0, 99, 99 },
    { -1, -1, 0, 0, 0, 0, 0, 0 },
};
SequenceSound audio_4_atreides[] = {
    { 4, -1, 0 },
};
unsigned char extra_4_atreides[2] = { 4, 0 };

/* [DS:16FD] Level 8, Atreides */
SequenceScene scenes_8_atreides[] = {
    { "", 50, 10, SCENE_STILL },
    { "MEANWHIL", 90, 5, SCENE_HOLD | SCENE_BUFFERED | SCENE_FADE_IN },
    { "EFINALA", 60, 0, SCENE_ONCE | SCENE_BUFFERED },
    { "", 0, 0, SCENE_STILL },
};
SequenceCaption events_8_atreides[] = {
    { STR_AT_THE_EMPERORS_PALACE_ON, 1, 0, 85, 1, 3, 6, 3 },
    { STR_FOOLS_I_GAVE_YOU_WEAPONS, 4, 1, 154, 1, 2, 7, 1 },
    { STR_AND_STILL_YOU_FAIL_TO, 4, 1, 154, 0, 1, 8, 1 },
    { STR_BUT_EXCELL, 0, 1, 154, 0, 3, 4, 0 },
    { STR_ENOUGH_TOGETHER_WE_MUST, 4, 2, 154, 0, 0, 99, 99 },
    { -1, -1, 0, 0, 0, 0, 0, 0 },
};
SequenceSound audio_8_atreides[] = {
    { 4, -1, 0 },
};
unsigned char extra_8_atreides[2] = { 4, 0 };

/* [DS:175E] Level 4, Ordos */
SequenceScene scenes_4_ordos[] = {
    { "", 50, 10, SCENE_STILL },
    { "MEANWHIL", 70, 0, SCENE_HOLD | SCENE_BUFFERED | SCENE_FADE_IN },
    { "EFINALA", 60, 0, SCENE_ONCE | SCENE_BUFFERED },
    { "MEANWHIL", 70, 0, SCENE_HOLD | SCENE_BUFFERED | SCENE_FADE_OUT },
    { "", 0, 0, SCENE_STILL },
};
SequenceCaption events_4_ordos[] = {
    { STR_AT_THE_EMPERORS_PALACE_2, 2, 0, 85, 1, 3, 6, 3 },
    { STR_I_CANNOT_BELIEVE_THE, 4, 1, 154, 1, 3, 11, 2 },
    { STR_YOUR_HIGHNESS, 1, 1, 154, 1, 3, 7, 0 },
    { STR_I_GIVE_YOU_MY_SARDAUKAR_TO, 4, 2, 154, 0, 0, 22, 3 },
    { STR_WE, 1, 3, 154, 1, 1, 3, 0 },
    { STR_DO_NOT_FAIL_ME_AGAIN_YOU, 4, 3, 154, 0, 0, 99, 99 },
    { -1, -1, 0, 0, 0, 0, 0, 0 },
};
SequenceSound audio_4_ordos[] = {
    { 4, -1, 0 },
};
unsigned char extra_4_ordos[2] = { 4, 0 };

/* [DS:17D1] Level 8, Ordos */
SequenceScene scenes_8_ordos[] = {
    { "", 50, 10, SCENE_STILL },
    { "MEANWHIL", 70, 4, SCENE_HOLD | SCENE_BUFFERED | SCENE_FADE_IN },
    { "EFINALA", 75, 0, SCENE_ONCE | SCENE_BUFFERED },
    { "", 0, 0, SCENE_STILL },
};
SequenceCaption events_8_ordos[] = {
    { STR_AT_THE_EMPERORS_PALACE_ON_2, 2, 0, 85, 1, 3, 6, 3 },
    { STR_THE_ORDOS_WERE_NOT_SUPPOSED, 4, 1, 154, 1, 3, 11, 3 },
    { STR_YOUR_HIGHNESS_LET_US, 1, 1, 154, 1, 2, 8, 0 },
    { STR_NO_MORE_EXPLANATIONS_YOU, 4, 2, 154, 0, 0, 23, 0 },
    { STR_ONLY_TOGETHER_WILL_WE, 4, 2, 154, 0, 0, 99, 99 },
    { -1, -1, 0, 0, 0, 0, 0, 0 },
};
SequenceSound audio_8_ordos[] = {
    { 4, -1, 0 },
};
unsigned char extra_8_ordos[2] = { 4, 0 };

/* [DS:1832] Level 4, Harkonnen */
SequenceScene scenes_4_harkonnen[] = {
    { "", 50, 10, SCENE_STILL },
    { "MEANWHIL", 70, 1, SCENE_HOLD | SCENE_BUFFERED | SCENE_FADE_IN },
    { "EFINALA", 60, 0, SCENE_ONCE | SCENE_BUFFERED },
    { "MEANWHIL", 70, 1, SCENE_HOLD | SCENE_BUFFERED | SCENE_FADE_OUT },
    { "", 0, 0, SCENE_STILL },
};
SequenceCaption events_4_harkonnen[] = {
    { STR_AT_THE_EMPERORS_PALACE_3, 0, 0, 85, 1, 3, 6, 3 },
    { STR_YOU_RECEIVE_THE_ASSISTANCE, 4, 1, 154, 1, 3, 11, 2 },
    { STR_NO_YOUR, 2, 1, 154, 1, 3, 7, 0 },
    { STR_MY_SARDAUKAR_COULD_HELP, 4, 2, 154, 0, 0, 22, 3 },
    { STR_WE_DIDNT_HAVE, 2, 3, 154, 1, 3, 4, 0 },
    { STR_I_WANT_NO_EXCUSES_DO_NOT, 4, 3, 154, 0, 0, 99, 99 },
    { -1, -1, 0, 0, 0, 0, 0, 0 },
};
SequenceSound audio_4_harkonnen[] = {
    { 4, -1, 0 },
};
unsigned char extra_4_harkonnen[2] = { 4, 0 };

/* [DS:18A5] Level 8, Harkonnen */
SequenceScene scenes_8_harkonnen[] = {
    { "", 50, 10, SCENE_STILL },
    { "MEANWHIL", 70, 3, SCENE_HOLD | SCENE_BUFFERED | SCENE_FADE_IN },
    { "EFINALA", 85, 0, SCENE_ONCE | SCENE_BUFFERED },
    { "", 0, 0, SCENE_STILL },
};
SequenceCaption events_8_harkonnen[] = {
    { STR_AT_THE_EMPERORS_PALACE_ON_3, 0, 0, 85, 1, 3, 6, 3 },
    { STR_I_SHOULD_HAVE_KNOWN_YOUR, 4, 1, 154, 1, 2, 12, 1 },
    { STR_EXCELLENCY_THEY_ARE, 2, 1, 154, 0, 1, 6, 0 },
    { STR_SILENCE, 4, 1, 154, 0, 0, 4, 0 },
    { STR_YOU_ARE_TO_DEFEND_MY_PALACE, 4, 2, 154, 0, 0, 22, 0 },
    { STR_I_WILL_SHOW_YOU_HOW_TO, 4, 2, 154, 0, 0, 99, 99 },
    { -1, -1, 0, 0, 0, 0, 0, 0 },
};
SequenceSound audio_8_harkonnen[] = {
    { 4, -1, 0 },
};
unsigned char extra_8_harkonnen[2] = { 4, 0 };
/* clang-format on */

/* EXACT: these prototypes stand before the declaration headers; their order
 * is the order of the entries of the overlay (dune2.h). */
void far meanwhile_show(void);
void far meanwhile_play(const void far *scenes, const void far *events,
                        const void far *audio, const void far *extra,
                        int track);

#include "g_data.h"
#include "g_scenes.h"
#include "g_sounds.h"
#include "e_input.h"

/* [32AD:0000] Play the scene of the campaign level and the player's
 * house; at levels other than 4 and 8 nothing happens. */
void far meanwhile_show(void)
{
    input_queue_reset();
    switch (campaign_level) {
    case 4:
        switch (player_house) {
        case HOUSE_ATREIDES:
            meanwhile_play(scenes_4_atreides, events_4_atreides,
                           audio_4_atreides, extra_4_atreides,
                           MUSIC_MEANWHILE);
            break;
        case HOUSE_ORDOS:
            meanwhile_play(scenes_4_ordos, events_4_ordos, audio_4_ordos,
                           extra_4_ordos, MUSIC_MEANWHILE);
            break;
        case HOUSE_HARKONNEN:
            meanwhile_play(scenes_4_harkonnen, events_4_harkonnen,
                           audio_4_harkonnen, extra_4_harkonnen,
                           MUSIC_MEANWHILE);
            break;
        }
        break;
    case 8:
        switch (player_house) {
        case HOUSE_ATREIDES:
            meanwhile_play(scenes_8_atreides, events_8_atreides,
                           audio_8_atreides, extra_8_atreides,
                           MUSIC_MEANWHILE);
            break;
        case HOUSE_ORDOS:
            meanwhile_play(scenes_8_ordos, events_8_ordos, audio_8_ordos,
                           extra_8_ordos, MUSIC_MEANWHILE);
            break;
        case HOUSE_HARKONNEN:
            meanwhile_play(scenes_8_harkonnen, events_8_harkonnen,
                           audio_8_harkonnen, extra_8_harkonnen,
                           MUSIC_MEANWHILE);
            break;
        }
        break;
    default: return;
    }
    return;
}

/* [32AD:00F0] Run one sequence without voices.
 *
 *   track   the music, a MUSIC_ number */
void far meanwhile_play(const void far *scenes, const void far *events,
                        const void far *audio, const void far *extra,
                        int track)
{
    sequence_start(scenes, events, -1, audio, extra);
    audio_sequence_select(track);
    sequence_run();
    driver_fade_b();
    sequence_free();
}
