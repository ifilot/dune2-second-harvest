/* The user interface: widgets (buttons and other click areas), windows,
 * dialogs, the input modes and the records of the scenes. */
#ifndef DUNE2_GUI_H
#define DUNE2_GUI_H

#include "types.h"
#include "object.h"

/* A widget, 60 bytes: a button, a list line, a scroll bar arrow. The
 * three states are normal, selected and pressed. */
typedef struct Widget {
    struct Widget far *next;        /* +00 */
    int id;                         /* +04 */
    int shortcut;                   /* +06 key */
    int alternate;                  /* +08 second key */
    unsigned char normal;           /* +0A how to draw each state */
    unsigned char selected;         /* +0B */
    unsigned char pressed;          /* +0C */
    unsigned char unused_0d;        /* +0D set by menthelp.c, no reader.
                                     * GUESS: of a fourth state */
    unsigned flags;                 /* +0E WIDGET_... */
    void far *image[3];             /* +10 sprite, text or draw routine
                                     * of each state */
    int parent;                     /* +1C window */
    int x, y, width, height;        /* +1E */
    unsigned char ink;              /* +26 colours of each state */
    unsigned char paper;            /* +27 */
    unsigned char selected_ink;     /* +28 */
    unsigned char selected_paper;   /* +29 */
    unsigned char pressed_ink;      /* +2A */
    unsigned char pressed_paper;    /* +2B */
    unsigned char unused_ink[2];    /* +2C set by menthelp.c, no reader.
                                     * GUESS: of a fourth state */
    int state;                      /* +2E */
    int (far *click)(struct Widget far *widget);    /* +30 a nonzero
                                     * result ends the scan of the list */
    void far *data;                 /* +34 scroll bar or list entry */
    int text;                       /* +38 text number */
    int unused_3a;                  /* +3A no reader; 1 for the help,
                                     * menu, cancel and exit buttons */
} Widget;

/* Widget.flags, low byte: how the scan of widget.c treats the
 * widget. */
#define WIDGET_CLICKS_ONLY      0x0001  /* notified of a press, or of a
                                         * release while captured, and
                                         * only with the pointer inside;
                                         * without it a held and an idle
                                         * button notify too */
#define WIDGET_SHOWS_PRESS      0x0004  /* drawn pressed while a button
                                         * is down on it; without it,
                                         * while the pointer is on it */
#define WIDGET_DISABLED         0x0008  /* takes no input */
#define WIDGET_STIPPLED         0x0010  /* drawn stippled while disabled;
                                         * without it, not drawn then */
#define WIDGET_ENDS_SCAN        0x0020  /* no widget after it is looked
                                         * at once it has been notified */
#define WIDGET_KEEPS_CAPTURE    0x0040  /* stays the active widget when
                                         * the pointer leaves it; no
                                         * other widget is notified
                                         * meanwhile */
#define WIDGET_0080             0x0080  /* no reader; set on most
                                         * buttons, not on the areas of
                                         * the map */
/* Bit 0x0002 has no name: factory.c and options.c set it on their
 * buttons, and it has no reader either. */

/* Widget.flags, high byte: the mouse button events the widget reacts
 * to. After a notification the high byte of Widget.state holds, in the
 * same bits, what the buttons did. */
#define WIDGET_LEFT_PRESS       0x0100  /* the button went down */
#define WIDGET_LEFT_HELD        0x0200  /* it is down */
#define WIDGET_LEFT_RELEASE     0x0400  /* it came up */
#define WIDGET_LEFT_UP          0x0800  /* it is up */
#define WIDGET_LEFT             0x0f00
#define WIDGET_RIGHT_PRESS      0x1000
#define WIDGET_RIGHT_HELD       0x2000
#define WIDGET_RIGHT_RELEASE    0x4000
#define WIDGET_RIGHT_UP         0x8000
#define WIDGET_RIGHT            0xf000
#define WIDGET_PRESS    (WIDGET_LEFT_PRESS | WIDGET_RIGHT_PRESS)
#define WIDGET_HELD     (WIDGET_LEFT_HELD | WIDGET_RIGHT_HELD)
#define WIDGET_RELEASE  (WIDGET_LEFT_RELEASE | WIDGET_RIGHT_RELEASE)
#define WIDGET_UP       (WIDGET_LEFT_UP | WIDGET_RIGHT_UP)

/* Widget.state, low byte. */
#define WIDGET_STATE_SELECTED       0x0001  /* ui_widget_selected */
#define WIDGET_STATE_PRESSED        0x0002  /* ui_widget_pressed */
#define WIDGET_STATE_DRAWN_PRESSED  0x0004  /* the pressed form is the
                                             * one to draw */
#define WIDGET_STATE_WAS_SELECTED   0x0008  /* bits 0 and 1 as they were
                                             * before the last scan or
                                             * change (widglist.c) */
#define WIDGET_STATE_WAS_PRESSED    0x0010
#define WIDGET_STATE_BY_KEY         0x0080  /* notified through its key,
                                             * not the mouse */

/* Widget.normal, Widget.selected and Widget.pressed: how a state of
 * the widget is drawn, and what Widget.image holds for it. */
enum {
    WIDGET_DRAW_NONE, WIDGET_DRAW_SPRITE, WIDGET_DRAW_TEXT,
    WIDGET_DRAW_TILE, WIDGET_DRAW_ROUTINE, WIDGET_DRAW_BORDER,
    WIDGET_DRAW_XOR
};

/* What the scan of a widget list returns: the id of the widget that
 * was clicked (a press or a release), with the top bit set. A widget
 * notified of a held or an idle button only does not count. */
#define WIDGET_EVENT    0x8000
#define WIDGET_ID_MASK  0x7fff

/* Button.image and the image argument of widget_create below 0; from
 * 0 up it is a sprite number. */
#define WIDGET_IMAGE_NONE           (-1)
#define WIDGET_IMAGE_TEXT_BUTTON    (-2)
#define WIDGET_IMAGE_BUILD_BUTTON   (-3)
#define WIDGET_IMAGE_SELECTION_ICON (-4)

/* Widget.id of the widgets of the side panel (widget_descriptors). */
enum {
    PANEL_BUTTON_CENTER = 3,        /* the name field: center the view */
    PANEL_BUTTON_REPAIR,            /* repair or upgrade */
    PANEL_BUTTON_BUILD,             /* start, hold, place what is built */
    PANEL_BUTTON_ICON,              /* the picture: choose what to build */
    PANEL_BUTTON_CANCEL,            /* give up a target or a place */
    PANEL_BUTTON_ORDER              /* the first of four orders of a
                                     * unit */
};

/* panel_button_text: what the build button of the side panel says and
 * does; each is the number of its text. */
enum {
    PANEL_TEXT_PLACE = STR_PLACE_IT,
    PANEL_TEXT_COMPLETED = STR_COMPLETED,
    PANEL_TEXT_ON_HOLD = STR_ON_HOLD,
    PANEL_TEXT_BUILD = STR_BUILD_IT,
    PANEL_TEXT_LAUNCH = STR_LAUNCH,
    PANEL_TEXT_FREMEN = STR_FREMEN,
    PANEL_TEXT_SABOTEUR = STR_SABOTEUR,
    PANEL_TEXT_PROGRESS = STR_DONE,
    PANEL_TEXT_UPGRADING = STR_UPGRADING_DONE
};

/* The description of a command button, 24 bytes; the start-up code
 * makes a widget from each. */
typedef struct Button {
    int id;
    int (far *click)(Widget far *widget);   /* +02 */
    int key;                        /* +06 */
    int flags;                      /* +08 */
    int image;                      /* +0A WIDGET_IMAGE_... or sprite */
    int x, y, width, height;        /* +0C */
    int text;                       /* +14 text number */
    int unused_16;                  /* +16 Widget.unused_3a */
} Button;

/* A screen window, 16 bytes. x and width count 8 pixels. */
typedef struct Window {
    int x, y, width, height;
    int ink, paper;                 /* +08 */
    int cursor_x, cursor_row;       /* +0C pixels, +0E text rows */
} Window;

/* A menu list, 16 bytes. */
typedef struct MenuList {
    int x, y, columns, rows;
    int selected;                   /* +08 */
    int ink, active_ink;            /* +0A */
    int unused_0e;                  /* +0E 0, no reader */
} MenuList;

/* The records of the sequence player (row 203): the far tables of the
 * finale (row 189), the "meanwhile" scenes (row 190) and the opening
 * titles (row 194).  A scene of 8 bytes, a caption of 10, a sound of 3. */
typedef struct SequenceScene {
    const char far *name;           /* WSA file without extension */
    unsigned char duration;         /* +04 in units of 6 ticks, 0 ends the
                                     * table */
    unsigned char frames;           /* +05 SCENE_HOLD: the number of the
                                     * frame; SCENE_STILL and _LOOP: steps
                                     * the scene is divided into;
                                     * SCENE_ONCE: not used */
    unsigned flags;                 /* +06 SCENE_... */
} SequenceScene;
typedef struct SequenceCaption {
    int text_id, palette_index;
    unsigned char scene, text_y;    /* +04 scene number, +05 y of the text */
    unsigned char start_delay, fade_in_steps;   /* +06, +07 */
    unsigned char end_delay, fade_out_steps;    /* +08, +09 */
} SequenceCaption;
typedef struct SequenceSound {
    unsigned char scene;
    signed char id;                 /* +01 EFFECT_ number, -1 none */
    unsigned char frame;
} SequenceSound;

/* A bar that shows a value, 22 bytes. */
typedef struct Meter {
    int x, y, width, height;
    int bevel, vertical;            /* +08 */
    int value, limit;               /* +0C */
    int normal, low, critical;      /* +10 colours */
} Meter;

/* What the screen shows in one input mode, 12 bytes. */
typedef struct ScreenState {
    unsigned char far *widgets;     /* a count and the button numbers */
    int leave_fade, enter_fade;     /* +04 the screen is drawn anew when
                                     * the old mode has the first and the
                                     * new one the second */
    int window;                     /* +08 */
    int always_apply;               /* +0A also when the mode is in force
                                     * already; 0 in every row */
} ScreenState;

/* The input mode: ui_mode, the argument of ui_state_transition and
 * the index of screen_states. */
enum {
    UI_MODE_OFF,                    /* another screen is up; the widgets
                                     * keep the state they had */
    UI_MODE_TARGET,                 /* the player picks the target of
                                     * an order */
    UI_MODE_PLACE,                  /* the player places a structure */
    UI_MODE_UNIT,                   /* a unit is selected */
    UI_MODE_IDLE,                   /* no unit is selected */
    UI_MODE_EDITOR,                 /* the scenario editor: entered at the
                                     * start when editor_mode is set, and
                                     * by victory_controls_key */
    UI_MODE_VICTORY,                /* the victory controls of the editor
                                     * (victory.c), by its widgets; no
                                     * routine enters it */
    UI_MODE_INTRO                   /* while the introduction runs */
};

/* Indices into page_segments and page_sizes. In GRAPHICS_MGA the
 * even page and the following odd resource slot share one buffer.
 * Keep the index the caller passes. For instance, page_copy reads
 * the odd slot and writes the even page, skipping equal segments. */
#define PAGE_SCREEN     0           /* video memory */
#define SLOT_SCREEN     1
#define PAGE_BACK       2           /* compose the next picture here */
#define SLOT_BACK       3           /* pictures, file and animation data */
#define PAGE_WORK       4           /* Mentat, strategic map and credits */
#define SLOT_WORK       5           /* icons and unit scripts during play,
                                     * reused by menus and briefings */

/* The last two pairs hold data. The credits reuse both buffers. */
#define SLOT_SPRITES    7           /* sprite sets, also space for movies */
#define SLOT_GAME       9           /* map, pools, stamps and explosions */

/* The flags argument of raster_draw (sprite.asm). Some flags announce
 * extra arguments, which follow the flags in this order: palette,
 * remap table and count, dither step, priority, scale x and y. */
#define DRAW_MIRROR         0x0001  /* left and right exchanged */
#define DRAW_UPSIDE_DOWN    0x0002  /* rows drawn bottom up */
#define DRAW_SCALED         0x0004  /* + int scale x, scale y (256 is
                                     * full size) */
#define DRAW_REMAP          0x0100  /* + far table, int count: colours
                                     * go through the table, count times
                                     * (0: not at all) */
#define DRAW_WOBBLE         0x0200  /* a pixel of the sprite becomes a
                                     * copy of a screen pixel 2, 4 or 6
                                     * to its right. With DRAW_REMAP it
                                     * is the screen pixel at the place
                                     * itself, sent through the table:
                                     * the shadow of an aircraft */
#define DRAW_OWN_PALETTE    0x0400  /* the sprite carries 16 colours;
                                     * raster_draw sets it itself */
#define DRAW_PRIORITY       0x0800  /* + int priority, compared with a
                                     * byte of another page for each
                                     * pixel; no call passes the flag */
#define DRAW_DITHER         0x1000  /* + int step: with DRAW_WOBBLE,
                                     * how often (256 is every pixel) */
#define DRAW_PALETTE        0x2000  /* + far table used in place of
                                     * the 16 colours of the sprite */
#define DRAW_IN_WINDOW      0x4000  /* x and y count from the corner of
                                     * the window */
#define DRAW_CENTRED        0x8000  /* x and y are the middle of the
                                     * sprite, not its corner */

/* The flags argument of text_format_draw (gui.c). Bits 0..3: the
 * font; 0 keeps the one in use. That holds for a call with a text: in a
 * call with a null text 0 selects font_default and no edge colours. */
#define TEXT_FONT_SMALL     0x0001  /* text_font1, from NEW6P.FNT */
#define TEXT_FONT_DEFAULT   0x0002  /* text_font2, the default font */
/* Bits 4..7: what becomes of the two edge colours of a glyph; 0 keeps
 * what is in use. */
#define TEXT_PLAIN          0x0010  /* both edges not drawn */
#define TEXT_SHADOW         0x0020  /* one edge drawn, in colour 12 */
#define TEXT_OUTLINE        0x0030  /* both edges drawn, in colour 12 */
#define TEXT_HIGHLIGHT      0x0040  /* as TEXT_SHADOW in colour 232 */
/* Bits 8..11: where the text stands. */
#define TEXT_CENTRED        0x0100  /* x is the middle of the text */
#define TEXT_RIGHT          0x0200  /* x is its right end */

/* The mode argument of credit_draw. */
enum { CREDIT_DRAW_STEP, CREDIT_DRAW_FORCE, CREDIT_DRAW_JUMP };

/* The priority argument of message_bar_update below 0. */
#define MESSAGE_CLEAR           (-1)    /* empty the message bar */
#define MESSAGE_DROP_WAITING    (-2)    /* forget the waiting messages,
                                         * but not one that scrolls in */

/* Screen windows: the index of screen_windows. */
#define WINDOW_MAP      2           /* the map view */
#define WINDOW_MINIMAP  3

/* How the factory window was left: purchase_result and the result of
 * purchase_run. */
#define PURCHASE_OPEN       (-1)    /* still open */
#define PURCHASE_CANCELLED  0
#define PURCHASE_ORDERED    1
#define PURCHASE_UPGRADE    2

/* The argument of mentat_animate. */
enum { MENTAT_LISTEN, MENTAT_TALK, MENTAT_PAUSE };

/* The sets of sprite files: the first argument of sprite_files_load. */
enum { SPRITES_GAME, SPRITES_MENTAT, SPRITES_FACTORY };

/* The flags word at the start of a sprite (sprite_flags_get). */
#define SPRITE_HAS_PALETTE  0x0001  /* 16 colours follow the header */
#define SPRITE_NOT_PACKED   0x0002  /* the rows are stored as they are */

/* The bytes of a palette: 256 colours of 3. */
#define PALETTE_BYTES 768

/* The screen in the units the block routines count in: columns of 8
 * pixels, and rows. */
#define SCREEN_COLUMNS  40
#define SCREEN_ROWS     200

/* graphics_mode and the first argument of graphics_initialize: the
 * display kinds, by the names of their drivers (graphics_driver_names).
 * The game runs in GRAPHICS_MGA: 320 by 200 in 256 colours. */
enum {
    GRAPHICS_CGA, GRAPHICS_TGA, GRAPHICS_EGA, GRAPHICS_MGA, GRAPHICS_VGA,
    GRAPHICS_XGA, GRAPHICS_YGA,
    GRAPHICS_KEEP_SCREEN = 8        /* no driver and no font are
                                     * started */
};

/* The argument of bios_mode_select that brings back the video mode
 * found at start-up. */
#define BIOS_MODE_RESTORE 9

/* The number of entries of page_segments and page_sizes in use. */
#define PAGE_SLOTS 16

/* recording_mode: whether input is recorded to a file or replayed from
 * one. */
enum { RECORDING_OFF, RECORDING_RECORD, RECORDING_REPLAY };

/* The bits of input_flags (input_flags_add, input_flags_remove). */
#define INPUT_REPEATS           0x0001  /* a held key repeats */
#define INPUT_ENHANCED_KEYS     0x0002  /* the keys only an enhanced
                                         * keyboard has are not turned
                                         * into the older ones */
#define INPUT_KEYS_TO_BIOS      0x0004  /* every key but Pause goes on to
                                         * the old keyboard interrupt */
#define INPUT_PASS_CTRL_ALT     0x0010  /* Ctrl+Alt with - or + goes on
                                         * to it */
#define INPUT_PASS_PAUSE        0x0080  /* Pause goes on to it */
#define INPUT_KEYPAD_CURSOR     0x0200  /* the keypad gives cursor keys
                                         * whatever Num Lock says; no
                                         * code sets it */
#define INPUT_RELEASES          0x0800  /* the release of a key is
                                         * queued too */
#define INPUT_KEYPAD_MOUSE      0x1000  /* the keypad moves the pointer */
#define INPUT_ENTER_CLICKS      0x2000  /* with INPUT_KEYPAD_MOUSE:
                                         * Enter, Space and keypad Enter
                                         * are the left mouse button */

/* A key word of the input queue: a key number in the low byte and
 * these bits above it. */
#define KEY_SHIFT       0x0100
#define KEY_CTRL        0x0200
#define KEY_ALT         0x0400
#define KEY_RELEASED    0x0800      /* the key or button went up */

/* Key numbers. The mouse buttons are keys; KEY_NONE stands for an
 * event that left nothing to queue. */
enum {
    KEY_BACKSPACE = 0x0f,
    KEY_TAB = 0x10,
    KEY_ENTER = 0x2b,
    KEY_NONE = 0x2d,
    KEY_SPACE = 0x3d,
    KEY_MOUSE_LEFT = 0x41,
    KEY_MOUSE_RIGHT = 0x42,
    KEY_BUTTON_LAST = 0x44,
    KEY_INSERT = 0x4b,
    KEY_DELETE = 0x4c,
    KEY_LEFT = 0x4f,
    KEY_HOME = 0x50,
    KEY_END = 0x51,
    KEY_UP = 0x53,
    KEY_DOWN = 0x54,
    KEY_PAGE_UP = 0x55,
    KEY_PAGE_DOWN = 0x56,
    KEY_RIGHT = 0x59,
    KEY_PAD_7 = 0x5b,
    KEY_PAD_4 = 0x5c,
    KEY_PAD_1 = 0x5d,
    KEY_PAD_8 = 0x60,
    KEY_PAD_5 = 0x61,
    KEY_PAD_2 = 0x62,
    KEY_PAD_0 = 0x63,
    KEY_PAD_9 = 0x65,
    KEY_PAD_6 = 0x66,
    KEY_PAD_3 = 0x67,
    KEY_PAD_DOT = 0x68,
    KEY_ESCAPE = 0x6e,
    KEY_F1 = 0x70,
    KEY_F10 = 0x79
};

/* SequenceScene.flags. Bits 0 and 1: how the frames of the scene
 * run. */
#define SCENE_MODE          0x0003
#define SCENE_STILL         0
#define SCENE_LOOP          1
#define SCENE_ONCE          2
#define SCENE_HOLD          3       /* frame `frames` for the whole scene */
#define SCENE_FADE_IN       0x0004
#define SCENE_FADE_OUT      0x0008
#define SCENE_FLASH         0x0010  /* a fade to white follows */
#define SCENE_AT_ORIGIN     0x0020  /* drawn at 0, 0, not at 8, 24 */
#define SCENE_BUFFERED      0x0040  /* wsa_open: the frames are built in
                                     * memory; SCENE_HOLD does it always */
#define SCENE_DISSOLVE      0x0080  /* the first frame is dissolved in */
#define SCENE_SHUFFLE       0x0400  /* it comes in shuffled pieces
                                     * (graphics_shuffled_copy) */

/* The four colors of a raised or sunken frame, 8 bytes. */
typedef struct BevelColors { int fill, lower, upper, corner; } BevelColors;

/* The file OPTIONS.CFG, 10 bytes. */
typedef struct Options {
    int music, sound, speed, hints, scroll;
} Options;

/* A rank of the Hall of Fame: its text and the score below which it
 * is given. */
typedef struct Rank { int text, limit; } Rank;
#define FAME_RANKS 12               /* v1.07: v1.0 has 10 */

/* A line of the factory and starport window, 11 bytes. */
typedef struct FactoryOrder {
    int type;                       /* unit or structure type */
    char quantity;                  /* +02 */
    unsigned price;                 /* +03 */
    int rank;                       /* +05 order in the list */
    ObjectType far *item;           /* +07 its type row, of a unit or a
                                     * structure; available is -1 for an
                                     * item shown gray, 0 for one not
                                     * offered */
} FactoryOrder;

#endif
