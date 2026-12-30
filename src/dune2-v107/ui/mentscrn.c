/* The advisor screen (the Mentat): it is opened and closed here, the
 * advisor's eyes, mouth and accessory are animated, a spoken text is
 * shown line by line, and the questions about the printed manual are
 * asked.
 *
 * Overlay of directory row 199, stub segment 32D9, offsets 0000..19A7,
 * the whole overlay. One original source file; the names are assigned,
 * not historical.
 *
 * Main data
 *   mentat             the shapes, screen places and timers of the face
 *   mentat_positions   where the parts of each house's advisor stand
 *   mentat_hold        nonzero stops the accessory
 *   mentat_pose        (globals.c) nonzero keeps the eyes turned down
 *   mentat_deadline    until when the mouth moves while a question waits
 *
 * How the routines relate
 *   screen      mentat_open prepares it, mentat_close ends it,
 *               mentat_detail redraws the foreground picture.
 *   face        mentat_animate is called over and over by every loop
 *               that waits while the advisor is shown.
 *   speech      mentat_speak; mentat_split cuts its text into groups of
 *               lines and mentat_lines draws the caption.
 *   questions   mentat_manual_questions, with mentat_update,
 *               mentat_key, mentat_caption and mentat_refresh.
 *
 * Build: bcc -ml -i64. */
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <mem.h>
#include "dune2.h"

/* A place on the screen, in pixels. */
typedef struct {
    Byte x, y;
} Point;
/* A rectangle of the screen. */
typedef struct {
    Point from, to;
} Bounds;
/* The advisor's face, 96 bytes. */
typedef struct {
    Bytes eyes[5], mouth[5], extra[5], detail; /* shapes; the detail lies
                                                * in the foreground */
    Bounds eye_box, mouth_box;                 /* where eyes, mouth are */
    Point other, mark;                         /* accessory and detail */
    long eye_time, mouth_time, extra_time;     /* tick of the next change */
    int eye, pending; /* frame of the eyes; frame to show next, 0: none */
    int lips, accessory; /* frame of the mouth; step of the accessory,
                          * negative on the way back */
} Face;
/* Upper left corners of the parts of one advisor. */
typedef struct {
    Point eye, mouth, other, mark;
} FacePositions;

/* Frames of the eyes (mentat.eyes). Which way each one looks is read off
 * the pointer positions that select it. */
enum {
    EYES_AHEAD,
    EYES_LEFT,
    EYES_RIGHT,
    EYES_DOWN, /* also shown on the way to and from EYES_SHUT */
    EYES_SHUT
};

/* The steps of mentat_speak. */
enum {
    SPEAK_MOVIE,      /* wait for a key, or for the movie to run a bit */
    SPEAK_CAPTION,    /* show the caption line by line */
    SPEAK_SAVE_STRIP, /* keep the picture under the text strip */
    SPEAK_TEXT,       /* show the text part by part */
    SPEAK_WAIT,       /* wait for a widget to be clicked */
    SPEAK_DONE
};

/* Position of the selected window; x counts 8 pixels, as window_width
 * does. EXACT: unsigned. */
#define WX ((unsigned)window_x)
#define WY ((unsigned)window_y)
#define NOW clock_ui_ticks
/* Expand message number index of the table in the message buffer.
 * v1.07: letters with accents are turned back as well (text_unescape). */
#define MESSAGE(index, out)                                                   \
    (text_decode(text_at(audio_voice_buffer, index), out),                    \
     text_unescape(out, out))

/* The initialized data of this file: the two variables below, the file
 * names written in the routines (DS:1FEC..2039) and the table of
 * positions in a segment of its own. */
/* [DS:1FEC] Nonzero: the accessory does not move. Set during the
 * questions about the manual. */
int mentat_hold = 0;
/* [DS:1FEE] Tick at which the advisor stops talking while the answer to
 * a question is typed. */
long mentat_deadline = 0;
/* [DS:76D6] The face, cleared by mentat_open. */
Face mentat;
/* [2AEB:0000] Places of the parts, by house. */
/* clang-format off */
FacePositions far mentat_positions[HOUSE_TYPES] = {
    /* eyes      mouth      accessory  detail */
    {{32, 88}, {32, 104}, {0, 0},    {128, 104}},   /* HOUSE_HARKONNEN */
    {{40, 80}, {40, 96},  {72, 152}, {128, 128}},   /* HOUSE_ATREIDES */
    {{16, 80}, {16, 96},  {88, 144}, {128, 128}},   /* HOUSE_ORDOS */
    {{0, 0},   {0, 0},    {0, 0},    {0, 0}},       /* HOUSE_FREMEN */
    {{0, 0},   {0, 0},    {0, 0},    {0, 0}},       /* HOUSE_SARDAUKAR */
    {{64, 80}, {56, 96},  {0, 0},    {0, 0}}        /* HOUSE_MERCENARY */
};
/* clang-format on */

/* EXACT: the order of these prototypes is the order of the entries of the
 * overlay in its stub segment. */
void far mentat_open(Text movie, int owner);
void far mentat_close(void);
void far mentat_animate(int mode);
void far mentat_detail(int page);
int far mentat_speak(Text movie, Text caption, Text text, int loop,
                     Widget far *widgets);
int far mentat_manual_questions(void);
int far mentat_update(void);
void far mentat_key(Text text);
void far mentat_caption(Text text);
void far mentat_refresh(void);
int far mentat_split(Text text, int limit);
int far mentat_lines(Text text, int x, int y, int step, int skip, int count,
                     int unused, int style);

#include "g_data.h"
#include "g_flow.h"
#include "g_tiles.h"
#include "g_widget.h"
#include "g_menus.h"
#include "g_mentat.h"
#include "g_scenes.h"
#include "e_data.h"
#include "e_video.h"
#include "e_text.h"
#include "e_files.h"
#include "e_input.h"
#include "e_time.h"

/* [32D9:0000] Set up the advisor screen on the back page: the background
 * of the house, the shapes and places of the face and, in window 8, the
 * first frame of the movie.
 *
 *   movie    name of the animation behind the advisor, or null
 *   owner    house whose advisor it is; HOUSE_MERCENARY has a palette of
 *            its own (BENE.PAL)
 *
 * The background is MENTATx.CPS, x the first letter of the house name. */
void far mentat_open(Text movie, register int owner)
{
    int page;
    Bytes animation;
    register int i;
    sprintf(text_buffer, "MENTAT%c.CPS", house_info[owner].name[0]);
    picture_load(text_buffer, SLOT_BACK, SLOT_BACK, graphics_palette, 1);
    page_copy(SLOT_BACK, PAGE_BACK, 0);
    page = page_select(PAGE_BACK);
    if (owner == HOUSE_MERCENARY)
        resource_read_file("BENE.PAL", palette_active, 768);
    memset(&mentat, 0, sizeof(mentat));
    mentat.eye_box.from.x = mentat.eye_box.to.x =
        mentat_positions[owner].eye.x;
    mentat.eye_box.from.y = mentat.eye_box.to.y =
        mentat_positions[owner].eye.y;
    /* Shapes 14..28 of the sprite table are the advisor's: eyes, mouth,
     * the detail (24) and the accessory. */
    for (i = 0; i < 5; i++)
        mentat.eyes[i] = sprites[14 + i];
    mentat.eye_box.to.x += sprite_width(mentat.eyes[0]);
    mentat.eye_box.to.y += sprite_height(mentat.eyes[0]);
    mentat.mouth_box.from.x = mentat.mouth_box.to.x =
        mentat_positions[owner].mouth.x;
    mentat.mouth_box.from.y = mentat.mouth_box.to.y =
        mentat_positions[owner].mouth.y;
    for (i = 0; i < 5; i++)
        mentat.mouth[i] = sprites[19 + i];
    mentat.mouth_box.to.x += sprite_width(mentat.mouth[0]);
    mentat.mouth_box.to.y += sprite_height(mentat.mouth[0]);
    mentat.other.x = mentat_positions[owner].other.x;
    mentat.other.y = mentat_positions[owner].other.y;
    for (i = 0; i < 4; i++)
        mentat.extra[i] = sprites[25 + i];
    mentat.mark.x = mentat_positions[owner].mark.x;
    mentat.mark.y = mentat_positions[owner].mark.y;
    mentat.detail = sprites[24];
    window_select_clear(8);
    if (movie) {
        animation = wsa_open(movie, resource_slot(SLOT_WORK),
                             page_sizes[SLOT_WORK], 0, 0L);
        wsa_display(animation, 0, window_x << 3, window_y, PAGE_BACK, 0);
        wsa_close(animation);
    }
    mentat_detail(page_selected);
    page_select(page);
    return; /* EXACT */
}

/* [32D9:02DA] Leave the advisor screen: if the player is HOUSE_MERCENARY,
 * load the normal palette again. */
void far mentat_close(void)
{
    if (player_house == HOUSE_MERCENARY)
        resource_read_file("IBM.PAL", palette_active, 768);
}

#define FACE mentat
#define EYE FACE.eye_box
#define MOUTH FACE.mouth_box
/* Either mouse button is down (their key codes are 41h and 42h). */
#define BUTTON()                                                              \
    (input_key_down(KEY_MOUSE_LEFT) || input_key_down(KEY_MOUSE_RIGHT))
#define INSIDE(box) mouse_in_rect(box.from.x, box.from.y, box.to.x, box.to.y)
/* Draw one shape of the face on the screen, with the pointer out of the
 * way. */
#define DRAW(image, point)                                                    \
    {                                                                         \
        frame = (image);                                                      \
        mouse_hide_in_area(point.x, point.y,                                  \
                           point.x + sprite_width(frame),                     \
                           point.y + sprite_height(frame));                   \
        raster_draw(PAGE_SCREEN, frame, point.x, point.y, 0, 0);              \
        mouse_show_from_area();                                               \
    }

/* [32D9:0302] One step of the life of the face on the screen: move those
 * parts whose time has come or that the pointer disturbs.
 *
 *   mode    MENTAT_LISTEN, MENTAT_TALK or MENTAT_PAUSE
 *
 * The accessory steps through its shapes and back again. The mouth moves
 * by itself when talking; otherwise it opens while a button is held on
 * it. The eyes shut under a held button, follow a pointer that is near
 * them, and otherwise look around and blink at random. */
void far mentat_animate(int mode)
{
    Bytes frame;
    int redraw;
    register int eye, index;
    /* The accessory. */
    if (FACE.extra_time < NOW && !mentat_hold) {
        if (FACE.extra_time) {
            index = FACE.accessory;
            if (FACE.extra[MAGNITUDE(index) + 1])
                index++;
            else
                index = -index + 1;
            FACE.accessory = index;
            DRAW(FACE.extra[MAGNITUDE(index)], FACE.other)
        }
        /* Ticks until the accessory moves again, by house. */
        switch (player_house) {
        case HOUSE_ATREIDES:
            FACE.extra_time = NOW + random_range(1, 3) * 60;
            break;
        case HOUSE_ORDOS:
            if (FACE.accessory)
                FACE.extra_time = NOW + 6;
            else
                FACE.extra_time = NOW + random_range(10, 25) * 60;
            break;
        case HOUSE_HARKONNEN: FACE.extra_time = NOW + 18000; break;
        default: break; /* EXACT */
        }
    }
    /* The mouth. */
    if (mode == MENTAT_TALK) {
        if (FACE.mouth_time < NOW) {
            FACE.lips = random_range(0, 4);
            DRAW(FACE.mouth[FACE.lips], MOUTH.from)
            switch (FACE.lips) {
            case 0: FACE.mouth_time = NOW + random_range(7, 30); break;
            case 1:
            case 2:
            case 3: FACE.mouth_time = NOW + random_range(6, 10); break;
            case 4: FACE.mouth_time = NOW + random_range(5, 6); break;
            default: break; /* EXACT */
            }
        }
    } else {
        redraw = 0;
        if (BUTTON() && INSIDE(MOUTH)) {
            /* A new shape once per press: -1 marks a held button. */
            if (FACE.mouth_time != -1) {
                FACE.mouth_time = -1;
                FACE.lips = random_range(1, 4);
                redraw = 1;
            }
        } else if (FACE.lips) {
            FACE.lips = 0;
            FACE.mouth_time = 0;
            redraw = 1;
        }
        if (redraw) DRAW(FACE.mouth[FACE.lips], MOUTH.from)
    }
    /* The eyes. */
    redraw = 0;
    if (BUTTON() && INSIDE(EYE)) {
        /* Shut the eyes, over two calls. */
        if (FACE.eye != EYES_SHUT) {
            redraw = 1;
            if (FACE.eye != EYES_DOWN)
                FACE.eye = EYES_DOWN;
            else
                FACE.eye = EYES_SHUT;
            FACE.pending = 0;
            FACE.eye_time = 0;
        }
    } else if (mouse_in_rect(EYE.from.x - 16, EYE.from.y - 8, EYE.to.x + 16,
                             EYE.to.y + 24)) {
        /* The pointer is near: look down, right, left or ahead. The first
         * rectangle below reaches to the last screen line, but the test
         * above has ended it 24 lines under the eyes. */
        if (mouse_in_rect(EYE.from.x - 8, EYE.to.y, EYE.to.x + 8, 199))
            eye = EYES_DOWN;
        else if (mouse_in_rect(EYE.to.x, EYE.from.y - 8, EYE.to.x + 16,
                               EYE.to.y + 8))
            eye = EYES_RIGHT;
        else if (mouse_in_rect(EYE.from.x - 16, EYE.from.y - 8, EYE.from.x,
                               EYE.to.y + 8))
            eye = EYES_LEFT;
        else
            eye = EYES_AHEAD;
        if (eye != FACE.eye) {
            redraw = 1;
            FACE.eye = eye;
            FACE.pending = 0;
            FACE.eye_time = NOW;
        }
    } else if (FACE.eye_time < NOW) {
        /* The pointer is elsewhere and the time has come: show the frame
         * that waits, or choose one. */
        redraw = 1;
        if (FACE.pending) {
            FACE.eye = FACE.pending;
            FACE.pending = 0;
            if (FACE.eye == EYES_SHUT)
                FACE.eye_time = NOW + random_range(12, 30);
            else
                FACE.eye_time = NOW + random_range(20, 180);
        } else {
            /* Choose the next frame at random. Numbers above the last
             * frame are folded back so that some are more frequent. */
            eye = EYES_AHEAD;
            switch (mode) {
            case MENTAT_LISTEN:
                eye = random_range(0, 7);
                if (eye > 5)
                    eye = EYES_LEFT;
                else if (eye == 5)
                    eye = EYES_SHUT;
                break;
            case MENTAT_TALK:
                /* Return to the resting frame before looking away. */
                if ((mentat_pose ? EYES_DOWN : EYES_AHEAD) != FACE.eye)
                    eye = EYES_AHEAD;
                else {
                    eye = random_range(0, 17);
                    if (eye > 9)
                        eye = EYES_AHEAD;
                    else if (eye >= 5)
                        eye = EYES_SHUT;
                }
                break;
            case MENTAT_PAUSE:
            default:
                /* EXACT, DEFECT: the value set here is replaced by the
                 * next line. */
                if (FACE.eye != EYES_RIGHT) eye = EYES_RIGHT;
                eye = random_range(0, 15);
                if (eye > 10)
                    eye = EYES_RIGHT;
                else if (eye >= 5)
                    eye = EYES_SHUT;
                break;
            }
            /* From one side to the other through the middle; into and out
             * of EYES_SHUT through EYES_DOWN. */
            if ((eye == EYES_RIGHT && FACE.eye == EYES_LEFT) ||
                (eye == EYES_LEFT && FACE.eye == EYES_RIGHT)) {
                FACE.pending = eye;
                FACE.eye = EYES_AHEAD;
                FACE.eye_time = NOW + random_range(1, 5);
            } else if (eye != FACE.eye &&
                       (eye == EYES_SHUT || FACE.eye == EYES_SHUT)) {
                FACE.pending = eye;
                FACE.eye = EYES_DOWN;
                FACE.eye_time = NOW;
            } else {
                FACE.eye = eye;
                if (eye == EYES_SHUT)
                    FACE.eye_time = NOW + random_range(6, 60);
                else
                    FACE.eye_time = NOW + random_range(15, 180);
            }
            if (mentat_pose && FACE.eye == EYES_AHEAD) FACE.eye = EYES_DOWN;
        }
    } else
        return;
    if (redraw) DRAW(FACE.eyes[FACE.eye], EYE.from)
    return; /* EXACT */
}

/* [32D9:0A88] Draw the foreground detail of the advisor on a page. */
void far mentat_detail(int page)
{
    raster_draw(page, mentat.detail, mentat.mark.x, mentat.mark.y, 0, 0);
}

/* Copy the selected window from the work page to the screen. */
#define COPY_PANEL()                                                          \
    {                                                                         \
        mouse_hide_in_window(window_index);                                   \
        page_copy_rect(WX, WY, WX, WY, window_width, window_height,          \
                       PAGE_WORK, PAGE_SCREEN);                               \
        mouse_show_from_window();                                             \
    }

/* [32D9:0AB2] Let the advisor speak until the player moves on, with the
 * movie running in window 8. First the caption appears line by line. Then
 * the text is shown in the strip at the top (screen rows 0..39), one
 * group of lines at a time; a key or a pause brings the next one.
 *
 *   movie    animation in window 8, or null
 *   caption  text in the window, or null; it is cut into lines here
 *   text     text for the strip, or null; it is cut up here
 *   loop     nonzero repeats the movie
 *   widgets  the routine ends when one of these buttons is clicked. If
 *            null, it ends after the last group, by a key, a click or
 *            the end of the pause (without text: after the caption)
 *   returns  the event that ended it (of ui_list_poll), 0 if none did
 *
 * In an event 800h marks a release and 8000h a widget that was clicked. */
int far mentat_speak(Text movie, Text caption, Text text, int loop,
                     Widget far *widgets)
{
    Bytes animation;
    int redraw = 0, done, last, window, page, frame, x;
    long next;
    int mode, result;
    long speech = 0, duration = 0;
    int lines, visible, remaining;
    register int state, event;
    /* Open the movie, and cut both texts into lines. */
    window = window_select(8);
    page = page_select(PAGE_WORK);
    animation = 0;
    if (movie)
        animation = wsa_open(movie, resource_slot(SLOT_BACK),
                             page_sizes[SLOT_BACK], 0, 0L);
    if (!animation) {
        window_clear();
        state = SPEAK_CAPTION;
    } else
        state = SPEAK_MOVIE;
    /* Select the font before the widths are measured. */
    text_format_draw(0, 0, 0, 0, 0, TEXT_FONT_SMALL | TEXT_OUTLINE);
    lines = dialog_wrap(caption, ((unsigned)window_width << 3) - 10, 0);
    text_format_draw(0, 0, 0, 0, 0, TEXT_FONT_DEFAULT | TEXT_OUTLINE);
    remaining = mentat_split(text, 304);
    mode = MENTAT_PAUSE;
    visible = 0;
    clock_countdown = frame = 0;
    next = NOW + 30;
    x = window_x << 3;
    input_queue_reset();
    done = last = 0;
    result = 0;
    while (!done) {
        /* What has the player done? Without widgets anything counts, once
         * the last group is up. */
        page_select(PAGE_SCREEN);
        event = ui_list_poll(widgets);
        palette_animate();
        if (event) {
            if (event & KEY_RELEASED)
                event = 0;
            else if (widgets) {
                if ((event & 0x8000) && !result) result = event;
            } else if (last)
                result = event;
        }
        /* Move the speech on. */
        switch (state) {
        case SPEAK_MOVIE:
            if (!event) break;
            if (result)
                goto finish;
            else /* EXACT */
                state = SPEAK_CAPTION;
            /* fall through */
        case SPEAK_CAPTION:
            if (event) {
                if (result) {
                finish:
                    state = SPEAK_DONE;
                    break;
                }
                visible = lines;
                redraw = 1;
            } else if (NOW > next) {
                next = NOW + 15;
                visible++;
                redraw = 1;
            }
            if (visible >= lines || visible > 12) {
                if (text)
                    state = SPEAK_SAVE_STRIP;
                else
                    state = SPEAK_WAIT;
                visible = lines;
            }
            break;
        case SPEAK_SAVE_STRIP:
            /* To row 160 of the work page. */
            mouse_hide_in_area(0, 0, 320, 40);
            page_copy_rect(0, 0, 0, 160, 40, 40, PAGE_SCREEN, PAGE_WORK);
            mouse_show_from_area();
            state = SPEAK_TEXT;
            event = 1;
            /* fall through */
        case SPEAK_TEXT:
            if (mode == MENTAT_PAUSE && speech < NOW) event = 1;
            if ((event && last) || result) {
                mouse_hide_in_area(0, 0, 320, 40);
                page_copy_rect(0, 160, 0, 0, 40, 40, PAGE_WORK, PAGE_SCREEN);
                mouse_show_from_area();
                state = SPEAK_WAIT;
                mode = MENTAT_LISTEN;
            } else if (event) {
                /* The next group, built on the work page. */
                page_copy_rect(0, 160, 0, 0, 40, 40, PAGE_WORK, PAGE_WORK);
                if (remaining--) {
                    page_select(PAGE_WORK);
                    text_format_draw(text, 4, 1, window_ink, 0,
                                     TEXT_FONT_DEFAULT | TEXT_OUTLINE);
                    mode = MENTAT_TALK;
                    /* The mouth moves 4 ticks for each character. */
                    duration = (long)strlen(text) << 2;
                    speech = NOW + duration;
                    if (remaining) {
                        while (*text++) { /* skip to the next group */
                        }
                    } else
                        last = 1;
                    page_select(PAGE_SCREEN);
                }
                mouse_hide_in_area(0, 0, 320, 40);
                page_copy_rect(0, 0, 0, 0, 40, 40, PAGE_WORK, PAGE_SCREEN);
                mouse_show_from_area();
            } else if (mode == MENTAT_TALK && speech < NOW) {
                /* Pause for one and a half times the talking time, then
                 * go on. */
                mode = MENTAT_PAUSE;
                speech += duration + (duration >> 1);
            }
            break;
        case SPEAK_WAIT:
            if (result || !widgets) state = SPEAK_DONE;
            break;
        case SPEAK_DONE:
            redraw = 1;
            done = 1;
            break;
        default: break; /* EXACT */
        }
        mentat_animate(mode);
        /* A new frame of the movie every 7 ticks. At its end it starts
         * again (loop) or is closed. */
        if (animation && !clock_countdown) {
            clock_countdown = 7;
            do {
                if (state == SPEAK_MOVIE && frame > 4) state = SPEAK_CAPTION;
                if (!wsa_display(animation, frame++, x, window_y, PAGE_WORK,
                                 0)) {
                    if (state == SPEAK_MOVIE) state = SPEAK_CAPTION;
                    if (loop)
                        frame = 0;
                    else {
                        wsa_close(animation);
                        animation = 0;
                    }
                }
            } while (!frame);
            redraw = 1;
        }
        /* Draw the caption over the picture and show the window. */
        if (redraw) {
            mentat_lines(caption, x + 5, window_y + 3, 8, 0, visible, 0, 0x31);
            mentat_detail(PAGE_WORK);
            COPY_PANEL()
            redraw = 0;
        }
    }
    if (animation) wsa_close(animation);
    page_select(PAGE_WORK);
    mentat_detail(PAGE_WORK);
    COPY_PANEL()
    window_select(window);
    page_select(page);
    input_queue_reset();
    return result;
}

/* [32D9:108D] Ask the questions about the printed manual.
 *
 *   returns  1 when the player passed
 *
 * PROTECT.<language> is a table of messages. Entry 0 is the number of
 * questions in decimal. For house h of the first three the entries 3h+1,
 * 3h+2 and 3h+3 are the introduction, the approval and the rejection.
 * Question q uses the entries 3q+10 (text), 3q+11 (picture) and 3q+12
 * (answer). Answers are compared by their letters and digits only.
 *
 * Up to three questions are asked, until one is answered. A program built
 * with NO_MANUAL_QUESTIONS does not call this (scenario_end_check). */
int far mentat_manual_questions(void)
{
    Bytes picture;
    Text text; /* the last 1000 bytes of the message buffer */
    Bytes slot;
    Dword capacity;
    int count, window, page;
    Text movie;
    long until;
    int passed;
    register int question, tries;

    mentat_pose = mentat_hold = 1;
    switch (player_house) {
    case HOUSE_HARKONNEN: movie = "FHARK.WSA"; break;
    default:
    case HOUSE_ATREIDES: movie = "FARTR.WSA"; break;
    case HOUSE_ORDOS: movie = "FORDOS.WSA"; break;
    }
    slot = resource_slot(SLOT_BACK);
    capacity = page_sizes[SLOT_BACK];
    text = (Text) & ((Bytes)audio_voice_buffer)[audio_voice_capacity - 1000];
    resource_read_file(language_file_name("PROTECT"), audio_voice_buffer,
                       audio_voice_capacity);
    MESSAGE(player_house * 3 + 1, text);

    /* The introduction. */
    palette_fade(palette_black, 15);
    mentat_open(movie, player_house);
    mouse_hide();
    page_copy_rect(0, 0, 0, 0, 40, 200, PAGE_BACK, PAGE_SCREEN);
    mouse_show();
    palette_fade(palette_active, 15);
    mentat_speak(movie, 0, text, 1, 0);

    MESSAGE(0, text);
    sscanf(text, "%d", &count);
    window = window_select(8);
    page = page_select(PAGE_WORK);
    for (tries = 0, passed = 0; tries < 3 && !passed; tries++) {
        question = random_range(0, count - 1);
        question = question * 3 + 10;

        /* Picture and question. */
        window_select(8);
        MESSAGE(question + 1, text);
        picture = wsa_open(text, slot, capacity, 0, 0L);
        wsa_display(picture, 0, WX << 3, WY, PAGE_WORK, 0);
        wsa_close(picture);
        mentat_detail(PAGE_WORK);
        mouse_hide_in_window(window_index);
        page_copy_rect(WX, WY, WX, WY, window_width, window_height,
                       PAGE_WORK, PAGE_SCREEN);
        mouse_show_from_window();
        MESSAGE(question, text);
        mentat_caption(text);
        mentat_deadline = NOW + ((long)strlen(text) << 2);

        /* The box for the answer in window 9, with two frames around it.
         * What it covers is kept in the corner of the work page. */
        window_select(9);
        mouse_hide();
        page_copy_rect(WX - 1, WY - 8, 0, 0, window_width + 2,
                       window_height + 16, PAGE_SCREEN, PAGE_WORK);
        mouse_show();
        page_select(PAGE_SCREEN);
        mouse_hide();
        bevel_draw((WX << 3) - 6, WY - 6, (window_width << 3) + 12,
                   window_height + 12, 1, 1);
        bevel_draw((WX << 3) - 2, WY - 2, (window_width << 3) + 4,
                   window_height + 4, 2, 0);
        mouse_show();
        input_queue_reset();
        text_buffer[0] = 0;
        text_format_draw(0, 0, 0, 0, 0, TEXT_FONT_DEFAULT | TEXT_SHADOW);
        edit_run(text_buffer, 80, 9, 0, mentat_update, 0);
        mentat_refresh();
        mouse_hide();
        page_copy_rect(0, 0, WX - 1, WY - 8, window_width + 2,
                       window_height + 16, PAGE_WORK, PAGE_SCREEN);
        mouse_show();

        /* Compare the answers, and approve or reject. */
        mentat_key(text_buffer);
        MESSAGE(question + 2, text);
        mentat_key(text);
        if (strcmp(text, text_buffer)) {
            MESSAGE(player_house * 3 + 3, text);
        } else {
            MESSAGE(player_house * 3 + 2, text);
            passed = 1;
        }
        mentat_caption(text);

        /* The advisor talks until a key is pressed or until 120 ticks
         * before the end of a time of 4 ticks for each character. A text
         * of 30 characters or less is given no time at all, and the
         * argument of mentat_animate is always MENTAT_TALK here. */
        until = NOW + ((long)strlen(text) << 2);
        input_queue_reset();
        while (NOW + 120 < until && !input_ascii_poll())
            mentat_animate(until > NOW);
        mentat_refresh();
    }
    window_select(window);
    page_select(page);
    input_queue_reset();
    mentat_close();
    mentat_hold = mentat_pose = 0;
    return passed;
}

/* [32D9:162D] Called by the text entry while it waits (the idle routine
 * of edit_run): animate the face, talking until mentat_deadline.
 *
 *   returns  0, so that the entry goes on */
int far mentat_update(void)
{
    register int mode;
    if (mentat_deadline < NOW)
        mode = MENTAT_LISTEN;
    else
        mode = MENTAT_TALK;
    mentat_animate(mode);
    return 0;
}

/* [32D9:165A] Reduce a string in place to its letters and digits, in
 * upper case. */
void far mentat_key(Text text)
{
    Text from, to;
    for (from = to = text; *from; from++) {
        if (isalnum(*from)) {
            if (islower(*from)) *from = toupper(*from);
            *to++ = *from;
        }
    }
    *to = 0;
}

/* [32D9:16CE] Show a text in the strip above the advisor (screen rows
 * 0..39). The strip is first saved to row 160 of the work page for
 * mentat_refresh. Only the first group that mentat_split makes of the
 * text is drawn; the text is changed. */
void far mentat_caption(Text text)
{
    int page;
    page = page_select(PAGE_WORK);
    mouse_hide_in_area(0, 0, 320, 40);
    page_copy_rect(0, 0, 0, 0, 40, 40, PAGE_SCREEN, PAGE_WORK);
    mouse_show_from_area();
    page_copy_rect(0, 0, 0, 160, 40, 40, PAGE_WORK, PAGE_WORK);
    mentat_split(text, 304);
    text_format_draw(text, 4, 1, window_ink, 0,
                     TEXT_FONT_DEFAULT | TEXT_OUTLINE);
    mouse_hide_in_area(0, 0, 320, 40);
    page_copy_rect(0, 0, 0, 0, 40, 40, PAGE_WORK, PAGE_SCREEN);
    mouse_show_from_area();
    page_select(page);
}

/* [32D9:17C2] Put back the strip that mentat_caption saved. */
void far mentat_refresh(void)
{
    mouse_hide();
    page_copy_rect(0, 160, 0, 0, 40, 40, PAGE_WORK, PAGE_SCREEN);
    mouse_show();
}

/* v1.07: the end of the text and a carriage return count too. */
#define END_SENTENCE(p)                                                       \
    (*(p) == '.' || *(p) == '!' || *(p) == '?' || *(p) == 0 || *(p) == 13)
/* [32D9:17F5] Cut a text, in place, into groups of at most three lines.
 * A group also ends at the end of a sentence. Lines are broken at a blank
 * before they reach `limit` pixels; inside a group a line ends with a
 * carriage return, and a group ends with a NUL.
 *
 *   returns  the number of groups, 0 for a null text */
int far mentat_split(Text text, int limit)
{
    register int width, lines = 0;
    int count = 0;
    if (!text) return 0;
    while (*text) {
        width = 0;
        /* v1.07: no test for characters below a blank here, and tests for
         * the blank itself below. A letter with an accent is negative as
         * a char; it ended the line in v1.0. */
        while (width < limit && !END_SENTENCE(text))
            width += character_width(*text++);
        if (width >= limit) {
            while (*text != ' ')
                width -= character_width(*text--);
        }
        lines++;
        if ((*text && END_SENTENCE(text)) || lines >= 3) {
            /* End the group on the last mark or blank before what
             * follows. */
            while (*text && (*text == ' ' || END_SENTENCE(text)))
                text++;
            if (*text) text[-1] = 0;
            lines = 0;
            count++;
        } else if (*text) {
            *text++ = 13;
        } else {
            count++;
            lines = 0;
        }
    }
    return count;
}

/* [32D9:1912] Draw NUL-terminated lines below one another on the work
 * page: skip `skip` of them, then draw `count`, the first at x, y and
 * each one `step` pixels lower. `style` is the flags argument of
 * text_format_draw; `unused` is not used.
 *
 *   returns  0 when count is not positive, else 1 */
int far mentat_lines(Text text, int x, register int y, int step, int skip,
                     register int count, int unused, int style)
{
    int page;
    if (count <= 0) return 0;
    page = page_select(PAGE_WORK);
    while (skip--)
        text += strlen(text) + 1;
    while (count--) {
        if (*text) text_format_draw(text, x, y, window_ink, 0, style);
        y += step;
        text += strlen(text) + 1;
    }
    page_select(page);
    return 1;
}
