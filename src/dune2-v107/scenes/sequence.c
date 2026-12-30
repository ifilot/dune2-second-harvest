/* The sequence player of the cut scenes: it shows a table of scenes,
 * each a WSA animation or a pause, with timed captions, voice messages
 * and sound effects. The opening titles (titles.c), the finale of a house
 * (finale.c) and the "meanwhile" scenes (meanwhil.c) run on it.
 *
 * FBOV row 203, stub segment 32EC, 0000..0C93. One original source file;
 * the names are assigned, not historical.
 *
 * Main data
 *   sequence_scenes   the current SequenceScene (gui.h); a duration of 0
 *                     ends the table
 *   sequence_events   the captions (SequenceCaption), in the order shown;
 *                     text_id -1 ends them
 *   sequence_audio    the sound effects (SequenceSound), in the order
 *                     played
 *   sequence_ramp_*   the six text colours of the captions, palette
 *                     entries 215..220, as they are faded in and out
 *
 * How the routines relate
 *   A caller gives the tables to sequence_start, calls sequence_run and
 *   then sequence_free. sequence_run calls sequence_frame_advance once
 *   for each step of a scene (sounds by sequence_audio_cue, captions by
 *   sequence_caption_draw) and sequence_tick while it waits.
 *
 * Build: bcc -ml. */
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include "dune2.h"


/* sequence_ramp_state. */
enum {
    RAMP_IDLE,
    RAMP_FADE_IN,
    RAMP_FADE_OUT
};

/* The size of the six colours of the ramp in bytes. */
#define RAMP_BYTES 18

/* The scene, caption and sound records are those of gui.h. */

/* The uninitialized data of this file, DS:7766..77BF.
 * EXACT: highest address first and in front of the declaration headers; the
 * compiler lays these out in the reverse order of their first declaration
 * (dune2.h). */
int sequence_ramp_state;                    /* [DS:77BE] RAMP_... */
int sequence_ramp_count;                    /* [DS:77BC] ramp steps left */
signed char sequence_ramp_target[18];       /* [DS:77AA] full colours */
signed char sequence_ramp_colors[18];       /* [DS:7798] present colours */
signed char sequence_ramp_step[18];         /* [DS:7786] change per step */
int sequence_caption_shown;                 /* [DS:7784] */
int sequence_event_index;                   /* [DS:7782] next or present
                                             * caption */
int sequence_audio_index;                   /* [DS:7780] next sound */
long sequence_deadline;                     /* [DS:777C] of the ramp step */
int sequence_delay;                         /* [DS:777A] steps until the
                                             * caption changes; -1: not
                                             * loaded yet */
int sequence_frame;                         /* [DS:7778] steps made in the
                                             * present scene */
void far *sequence_font;                    /* [DS:7774] INTRO.FNT */
int sequence_voice_base;                    /* [DS:7772] voice message of
                                             * caption 0; -1: none */
const SequenceScene far *sequence_scenes;   /* [DS:776E] */
const SequenceCaption far *sequence_events; /* [DS:776A] */
const SequenceSound far *sequence_audio;    /* [DS:7766] */

static void far sequence_audio_cue(unsigned char);

/* EXACT: these prototypes stand before the declaration headers; their order
 * is the order of the entries of the overlay (dune2.h). */
void far sequence_start(const void far *scenes, const void far *events,
    int text_base, const void far *audio, const void far *unused);
void far sequence_free(void);
void far sequence_run(void);
void far sequence_frame_advance(unsigned char scene);
int far sequence_tick(int force);
void far sequence_ramp_to_palette(unsigned char far *palette);
void far sequence_caption_draw(char far *text, int y);

#include "g_data.h"
#include "g_flow.h"
#include "g_widget.h"
#include "g_menus.h"
#include "g_scenes.h"
#include "g_sounds.h"
#include "e_data.h"
#include "e_video.h"
#include "e_text.h"
#include "e_files.h"
#include "e_memory.h"
#include "e_input.h"
#include "e_time.h"

/* [32EC:0000] Take the tables of a sequence, load INTRO.PAL and INTRO.FNT,
 * clear the selected page and the state of the player, and select the
 * screen page.
 *
 *   text_base   caption n is spoken with voice message text_base + n;
 *               the first one, n = 0, is never spoken. -1 plays no
 *               voices
 *   unused      a fourth table of the callers; it is never read
 *
 * The caption colours are taken from the first caption and then blacked
 * out in the palette.
 *
 * DEFECT: only 7 of the 16 entries of the glyph colour map are set;
 * glyph_colors_set reads all of them. */
void far sequence_start(const void far *scenes, const void far *events,
                        int text_base, const void far *audio,
                        const void far *unused)
{
    int index;
    unsigned char codes[16];
    sequence_scenes = scenes;
    sequence_events = events;
    sequence_audio = audio;
    sequence_voice_base = text_base;
    width_base = 0;
    sequence_event_index = 0;
    sequence_audio_index = 0;
    sequence_frame = 0;
    sequence_ramp_state = RAMP_IDLE;
    sequence_ramp_count = 0;
    sequence_caption_shown = 0;
    sequence_deadline = 0;
    sequence_delay = -1;
    page_clear_selected();
    resource_read_file("INTRO.PAL", palette_active, PALETTE_BYTES);
    memcpy(graphics_palette, palette_active, PALETTE_BYTES);
    sequence_font = font_load("INTRO.FNT");
    font_bind(sequence_font);
    page_select(PAGE_SCREEN);
    /* The colours from 144 on come in rows of 16, one for each house
     * (credits.c); palette_index chooses the row. */
    memcpy(sequence_ramp_target,
           palette_active + (sequence_events->palette_index * 16 + 144) * 3,
           RAMP_BYTES);
    /* 645 = 215 * 3, the first colour of the captions. */
    memset(palette_active + 645, 0, RAMP_BYTES);
    memcpy(sequence_ramp_colors, sequence_ramp_target, RAMP_BYTES);
    memset(sequence_ramp_step, 0, RAMP_BYTES);
    codes[0] = 0;
    for (index = 0; index < 6; index++)
        codes[index + 1] = index + 215;
    glyph_colors_set(codes);
}

/* [32EC:0184] Release the font, fade to black and clear the screen. The
 * two calls of text_format_draw with a null text draw nothing: they make
 * the text printer bind its fonts 1 and 2 and set its colour map again.
 *
 * ORIGINAL: sequence_font keeps the released pointer. */
void far sequence_free(void)
{
    memory_release(sequence_font);
    text_format_draw(0, 0, 0, 0, 0, TEXT_FONT_SMALL);
    text_format_draw(0, 0, 0, 0, 0, TEXT_FONT_DEFAULT);
    palette_fade(palette_black, 60);
    page_clear(PAGE_SCREEN);
    input_queue_reset();
    resource_slot_clear(SLOT_SPRITES);
}

/* [32EC:0200] Play the scene table. A scene takes duration * 6 ticks of
 * the interface clock, and at least 30 more pass before the next one
 * begins. The time left after the opening effect is divided into steps;
 * each step shows one frame and advances captions and sounds. A key
 * ends the whole sequence when sequence_can_skip is set. In mode
 * SCENE_HOLD the one frame `frames` is shown for the whole scene, in
 * about 20 steps: each step draws with frame++ and then does frame--.
 *
 * ORIGINAL: the step length is found by divisions by `frames`, by
 * `frames` - prior or by the frame count of the animation, none of them
 * tested for 0. */
void far sequence_run(void)
{
    unsigned char scene;
    int count, x, y;
    void far *animation;
    long deadline, finished, delay, remaining;
    int mode, allocation;
    unsigned long capacity;
    register int frame, prior;
    for (scene = 0; sequence_scenes->duration;) {
        deadline = clock_ui_ticks + sequence_scenes->duration * 6;
        finished = deadline + 30;
        y = sequence_scenes->flags & SCENE_AT_ORIGIN ? 0 : 24;
        x = sequence_scenes->flags & SCENE_AT_ORIGIN ? 0 : 8;
        mode = sequence_scenes->flags & SCENE_MODE;
        sequence_frame = 0;
        /* Open the animation, if the scene has one. */
        if (mode == SCENE_STILL) {
            animation = 0;
            frame = 0;
        } else {
            if (mode == SCENE_HOLD) {
                frame = sequence_scenes->frames;
                allocation = 1;
            } else {
                frame = 0;
                allocation = sequence_scenes->flags & SCENE_BUFFERED;
            }
            /* A scene with a transition is drawn to the back page
             * first; its animation goes into fewer buffer slots and
             * is never buffered. */
            if (sequence_scenes->flags & (SCENE_DISSOLVE | SCENE_SHUFFLE)) {
                page_clear(SLOT_BACK);
                animation = resource_slot(SLOT_WORK);
                capacity = page_sizes[SLOT_WORK] + page_sizes[SLOT_SPRITES];
                allocation = 0;
            } else {
                animation = resource_slot(SLOT_BACK);
                capacity = page_sizes[SLOT_BACK] + page_sizes[SLOT_WORK] +
                           page_sizes[SLOT_SPRITES];
            }
            sprintf(text_buffer, "%s.WSA", sequence_scenes->name);
            animation = wsa_open(text_buffer, animation, capacity, allocation,
                                 0L);
        }
        /* Keep time back for the closing effect. prior counts the steps
         * that this and the opening effect take off. */
        prior = 0;
        if (sequence_scenes->flags & SCENE_FADE_OUT) {
            deadline -= 45;
            prior++;
        } else if (sequence_scenes->flags & SCENE_FLASH) {
            deadline -= 15;
            prior++;
        }
        /* The opening effect: the first frame is faded in, dissolved in or
         * shuffled in. */
        if (sequence_scenes->flags & SCENE_FADE_IN) {
            sequence_frame_advance(scene);
            wsa_display(animation, frame++, x, y, PAGE_SCREEN, 0);
            sequence_tick(1);
            sequence_ramp_to_palette(palette_active);
            palette_fade(palette_active, 45);
            prior++;
        } else if (sequence_scenes->flags & (SCENE_DISSOLVE | SCENE_SHUFFLE)) {
            sequence_frame_advance(scene);
            wsa_display(animation, frame++, x, y, PAGE_BACK, 0);
            prior++;
            switch (sequence_scenes->flags &
                    (SCENE_DISSOLVE | SCENE_SHUFFLE)) {
            case SCENE_DISSOLVE:
                page_rect_dissolve(8, 24, 304, 120, PAGE_BACK, PAGE_SCREEN, 1,
                                   0);
                break;
            case SCENE_SHUFFLE:
                /* The same rectangle; x and width count 8 pixels. */
                graphics_shuffled_copy(1, 24, 1, 24, 38, 120, PAGE_BACK,
                                       PAGE_SCREEN);
                break;
            default: break;
            }
        }
        /* The length of a step, and the number of frames. */
        remaining = deadline - clock_ui_ticks;
        delay = 0;
        count = 1;
        switch (mode) {
        case SCENE_STILL:
            count = sequence_scenes->frames - prior;
            delay = remaining / count;
            break;
        case SCENE_LOOP:
            count = wsa_frame_count(animation);
            delay = remaining / sequence_scenes->frames;
            break;
        case SCENE_ONCE:
            count = wsa_frame_count(animation) - prior;
            delay = remaining / count;
            deadline -= delay;
            break;
        case SCENE_HOLD:
            frame = sequence_scenes->frames;
            count = 1;
            delay = remaining / 20;
            break;
        default: /* not reached: the mode has two bits */
            game_cleanup();
            printf("Bad mode in animation #%i.\r\n", scene);
            exit(0);
        }
        /* Play the scene, step by step, until its time is over. */
        while (deadline > clock_ui_ticks) {
            clock_countdown = delay;
            sequence_frame_advance(scene);
            /* In a still scene the handle is null and nothing is drawn. */
            wsa_display(animation, frame++, x, y, PAGE_SCREEN, 0);
            if (mode == SCENE_LOOP && frame == count)
                frame = 0;
            else if (mode == SCENE_HOLD)
                frame--;
            if (input_ascii_poll() && sequence_can_skip) {
                wsa_close(animation);
                return;
            }
            do {
                sequence_tick(0);
            } while (clock_countdown && deadline > clock_ui_ticks);
        }
        /* Show the frames that the time did not allow. */
        if (mode == SCENE_ONCE) {
            do {
                sequence_frame_advance(scene);
            } while (wsa_display(animation, frame++, x, y, PAGE_SCREEN, 0));
        }
        if (sequence_scenes->flags & SCENE_FLASH) {
            /* The closing flash: every colour but 0 and the six of the
             * captions becomes white. */
            memset(graphics_palette + 3, 63, 765);
            sequence_ramp_to_palette(graphics_palette);
            palette_fade(graphics_palette, 15);
            memcpy(graphics_palette, palette_active, PALETTE_BYTES);
        }
        /* The closing fade to black. */
        if (sequence_scenes->flags & SCENE_FADE_OUT) {
            sequence_tick(1);
            sequence_ramp_to_palette(graphics_palette);
            palette_fade(palette_black, 45);
        }
        wsa_close(animation);
        scene++;
        sequence_scenes++;
        /* The last picture stays until the next scene is due. */
        while (finished > clock_ui_ticks) {
        }
    }
    return; /* EXACT */
}

/* [32EC:0757] Play the next sound effect when its scene and step have
 * come; one sound at most for each call. A sound of an earlier scene
 * waits only for its step number. */
static void far sequence_audio_cue(unsigned char scene)
{
    const SequenceSound far *record = sequence_audio + sequence_audio_index;
    if (record->scene > scene) return;
    if (record->frame <= sequence_frame) {
        audio_effect_play(record->id, 0);
        sequence_audio_index++;
    }
}

/* [32EC:07B0] One step of a scene: count it, play a due sound, and move
 * the captions on. A caption appears start_delay steps after its turn has
 * come, stays end_delay steps and is then faded out; the next one then
 * has its turn. A caption that is spoken is printed as well only if its
 * voice message has the text 1 and not 0 (audio.c).
 *
 *   scene   number of the present scene, from 0 */
void far sequence_frame_advance(unsigned char scene)
{
    const SequenceCaption far *record;
    int index;
    unsigned char codes[16];
    register int i;
    sequence_frame++;
    sequence_audio_cue(scene);
    record = sequence_events + sequence_event_index;
    if (record->text_id == -1 || record->scene > scene) return;
    /* A caption is up: when it has stayed long enough, start its fade
     * out. */
    if (sequence_caption_shown) {
        if (sequence_delay == -1) sequence_delay = record->end_delay;
        if (sequence_delay-- == 0) {
            sequence_caption_shown = 0;
            sequence_event_index++;
            sequence_ramp_state = RAMP_FADE_OUT;
            if (record->fade_out_steps) {
                sequence_ramp_count = record->fade_out_steps;
                for (i = 0; i < RAMP_BYTES; i++) {
                    /* EXACT: the assignment inside the test. */
                    if ((sequence_ramp_step[i] = sequence_ramp_target[i] /
                                                 sequence_ramp_count) == 0)
                        sequence_ramp_step[i] = 1;
                }
            } else {
                memcpy(sequence_ramp_step, sequence_ramp_target, RAMP_BYTES);
                sequence_ramp_count = 1;
            }
        }
        return;
    }
    /* The next caption: wait until it is due, then take the colours of its
     * house. */
    if (sequence_delay == -1) sequence_delay = record->start_delay;
    if (sequence_delay-- != 0) return;
    memcpy(sequence_ramp_target,
           palette_active + (record->palette_index * 16 + 144) * 3,
           RAMP_BYTES);
    sequence_caption_shown = 1;
    /* Clear from the caption's line down; y 85 clears the whole screen. */
    if (record->text_y == 85)
        rectangle_fill(0, 0, 319, 199, 0);
    else
        rectangle_fill(0, record->text_y, 319, 199, 0);
    /* Speak it, or else print it. The sample driver ALGDIG gets no voices
     * here. The first caption is printed and never spoken. */
    if (driver_selected_sample != 0 &&
        driver_selected_sample != SAMPLE_DRIVER_ALGDIG &&
        sequence_voice_base != -1 && sequence_event_index != 0) {
        /* EXACT: the assignment inside the argument. */
        audio_voice_request(index = sequence_voice_base +
                                    sequence_event_index);
        if (audio_voice_messages[index].text)
            sequence_caption_draw(text_string(record->text_id),
                                  record->text_y);
    } else if (record->text_id)
        sequence_caption_draw(text_string(record->text_id), record->text_y);
    /* Start its fade in. */
    sequence_ramp_state = RAMP_FADE_IN;
    if (record->fade_in_steps) {
        sequence_ramp_count = record->fade_in_steps;
        for (i = 0; i < RAMP_BYTES; i++) {
            if ((sequence_ramp_step[i] = sequence_ramp_target[i] /
                                         sequence_ramp_count) == 0)
                sequence_ramp_step[i] = 1;
        }
    } else {
        memcpy(sequence_ramp_step, sequence_ramp_target, RAMP_BYTES);
        sequence_ramp_count = 1;
    }
    /* With no house chosen (the opening titles) the third caption brings
     * the copyright line with it. */
    if (player_house == -1 && sequence_event_index == 2) {
        text_format_draw(0, 0, 0, 0, 0, TEXT_FONT_SMALL | TEXT_SHADOW);
        text_format_draw("Copyright (c) 1992 Westwood Studios, Inc.", 160, 189,
                         215, 0,
                         TEXT_CENTRED | TEXT_FONT_DEFAULT | TEXT_PLAIN);
        width_base = 0;
        codes[0] = 0;
        for (index = 0; index < 6; index++)
            codes[index + 1] = index + 215;
        glyph_colors_set(codes);
        font_bind(sequence_font);
    }
}

/* [32EC:0A98] Keep the voice messages going and, every 8 ticks, move the
 * caption colours one step towards their goal: the full colours while a
 * caption fades in, black while it fades out.
 *
 *   force     finish the fade at once; the caller then uploads the colours
 *   returns   the state of the fade, RAMP_... */
int far sequence_tick(register int force)
{
    int value;
    register int i;
    audio_voice_pump();
    if (sequence_ramp_state != RAMP_IDLE &&
        (sequence_deadline < clock_ui_ticks || force)) {
        sequence_deadline = clock_ui_ticks + 7;
        if (--sequence_ramp_count == 0 || force) {
            if (sequence_ramp_state == RAMP_FADE_IN)
                memcpy(sequence_ramp_colors, sequence_ramp_target, RAMP_BYTES);
            else
                memset(sequence_ramp_colors, 0, RAMP_BYTES);
            sequence_ramp_state = RAMP_IDLE;
        } else if (sequence_ramp_state == RAMP_FADE_IN) {
            for (i = 0; i < RAMP_BYTES; i++) {
                value = sequence_ramp_step[i] + sequence_ramp_colors[i];
                sequence_ramp_colors[i] =
                    MINIMUM(value, sequence_ramp_target[i]);
            }
        } else {
            for (i = 0; i < RAMP_BYTES; i++) {
                value = sequence_ramp_colors[i] - sequence_ramp_step[i];
                if (value > 0)
                    sequence_ramp_colors[i] = value;
                else
                    sequence_ramp_colors[i] = 0;
            }
        }
        if (!force) {
            sequence_ramp_to_palette(graphics_palette);
            palette_transfer(graphics_palette, 215, 221);
        }
    }
    return sequence_ramp_state;
}

/* [32EC:0BC7] Put the caption colours into entries 215..220 of a
 * palette. */
void far sequence_ramp_to_palette(unsigned char far *palette)
{
    memcpy(palette + 645, sequence_ramp_colors, RAMP_BYTES);
}

/* [32EC:0BE7] Draw a caption of one or two lines, centred, the second
 * after a CR and 18 pixels lower. The CR is overwritten by a 0 for the
 * first line and put back. */
void far sequence_caption_draw(char far *text, int y)
{
    char far *first;
    char far *rest;
    register int top = y; /* EXACT: the copy of y */
    first = rest = text;
    /* EXACT: "\r"[0] is read from the string in the data; '\r' is not. */
    while (*rest && *rest != "\r"[0])
        rest++;
    if (*rest) {
        *rest = 0;
        rest++;
    } else
        rest = 0;
    text_format_draw(first, 160, top, 215, 0, TEXT_CENTRED);
    if (rest) {
        text_format_draw(rest, 160, top + 18, 215, 0, TEXT_CENTRED);
        rest--;
        *rest = '\r';
    }
}
