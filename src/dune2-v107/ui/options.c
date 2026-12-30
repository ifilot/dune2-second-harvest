/* The in-game options menu: load and save a game, the settings, restart,
 * choose another house, quit, and the dialogs for these.
 *
 * Overlay segment 32F1 (directory row 204), 0000..13E7. One original
 * source file; the names are assigned, not historical.
 *
 * Main data
 *   menu_main, menu_options, menu_confirm, menu_files, menu_name
 *                 the five dialogs: window, title and buttons
 *   menu_nodes    the widgets the dialogs share: seven text buttons and
 *                 the two arrows of the file list
 *   menu_list     the widget list of the dialog on screen
 *   menu_names    the descriptions of the five save slots listed
 *   menu_top      the slot in the first line of the list; the lines below
 *                 show the slots before it. menu_save_count in the first
 *                 line is the free slot, offered when saving
 *   game_options  the settings, kept in OPTIONS.CFG
 *
 * How the routines relate
 *   menu_run is the click routine of the options button and runs the main
 *   dialog. It calls menu_options_dialog, menu_file_list (which calls
 *   menu_edit_name to save) and menu_confirm_dialog. Each dialog keeps
 *   the pixels under its window (menu_save_under, menu_restore_under) and
 *   is made by menu_build from its record; menu_button_draw draws the text
 *   buttons and menu_text gives their words.
 *
 * Build: bcc -ml -d.
 * EXACT: -d is needed; the three uses of "OPTIONS.CFG" share one copy. */
#include <dos.h>
#include <stdio.h>
#include <string.h>
#include "dune2.h"

/* One button of a dialog. */
typedef struct {
    int text; /* on the button; negative: see menu_text */
    int x, y, width, height;
    int label; /* text number of a caption left of it, 0 for none;
                     * its first letter is then the shortcut */
    int key2;  /* a second key */
} Field;
typedef struct {
    int window; /* screen window of the dialog */
    int title;  /* text number, 0 for none */
    int scroll; /* nonzero: the dialog has the two arrows */
    char count; /* buttons */
    Field field[7];
} Dialog;

/* The routines of this file in the order of their first declaration,
 * which is the order of the entries in the overlay's stub segment. */
int far menu_read_options(void);
int far menu_run(Widget far *button);
int far menu_file_list(int save);
int far menu_confirm_dialog(int text);
int far menu_edit_name(int slot);
void far menu_fill(Widget far *button, int color);
Text far menu_text(int id);
int far menu_options_dialog(Widget far *button);
void far menu_build(Dialog far *dialog);
void far menu_palette_restore(void);
void far menu_palette_dim(void);
void far menu_save_under(Dialog far *dialog);
void far menu_restore_under(Dialog far *dialog);
int far menu_button_draw(Widget far *button);
int far menu_first_free(void);
void far menu_save_name(Text name, int slot);
int far menu_disk_space(long needed);
void far menu_scroll(int save, int force);
void far menu_refresh(int save);

/* clang-format off */
/* Widget ids of the buttons of a dialog: 30 plus the number of the Field.
 * The main dialog: */
enum {
    MAIN_LOAD = 30,
    MAIN_SAVE,
    MAIN_OPTIONS,
    MAIN_RESTART,
    MAIN_NEW_HOUSE,
    MAIN_CONTINUE,
    MAIN_QUIT
};
/* The settings dialog. */
enum {
    SET_MUSIC = 30,
    SET_SOUND,
    SET_SPEED,
    SET_HINTS,
    SET_SCROLL,
    SET_BACK
};
/* The question, the file list and the name editor. */
#define ANSWER_YES      30
#define ANSWER_NO       31
#define LIST_FIRST_SLOT 30      /* five lines: 30..34 */
#define LIST_CANCEL     35
#define NAME_SAVE       30
#define NAME_CANCEL     31
/* The arrows of the file list. */
#define ID_SCROLL_UP    37
#define ID_SCROLL_DOWN  38
/* clang-format on */


/* The highest slot that can stand in the first line: when saving, one past
 * the last file if the disk has room. */
#define LAST_SLOT(save) (menu_save_count + ((save) ? menu_disk_ok : 0) - 1)

/* The uninitialized data, DS:77C0..78F4.
 * EXACT: in this order, in front of the declaration headers; the compiler
 * lays these out in the reverse order of their first declaration
 * (dune2.h). */
char menu_names[5][51]; /* descriptions of the listed slots; v1.07: 50
                         * characters, v1.0 has 60 */
int menu_save_count;    /* number of the first missing save file */
int menu_music_stopped; /* set when the music is switched off; no
                         * reader */

#include "g_data.h"
#include "g_flow.h"
#include "g_units.h"
#include "g_struct.h"
#include "g_tiles.h"
#include "g_saves.h"
#include "g_widget.h"
#include "g_menus.h"
#include "g_sounds.h"
#include "e_data.h"
#include "e_video.h"
#include "e_text.h"
#include "e_files.h"
#include "e_memory.h"
#include "e_input.h"

/* clang-format off */
/* The initialized data, DS:20B8..255E. */

/* [DS:20B8] The five dialogs, 105 bytes each:
 *   {window, title, scroll, count,
 *    {{text, x, y, width, height, label, key2}, ...}}
 * The keys 43 and 110 are Enter and Esc.
 *
 * v1.07: menu_main, menu_options and menu_name have wider buttons, or
 * buttons further to the right. */
Dialog menu_main = {16, STR_DUNE_II_THE_BUILDING_OF_A, 0, 7, {
    {STR_LOAD_A_GAME,         16,  23, 208, 15, 0,   0},
    {STR_SAVE_THIS_GAME,      16,  40, 208, 15, 0,   0},
    {STR_GAME_CONTROLS,       16,  57, 208, 15, 0,   0},
    {STR_RESTART_SCENARIO,    16,  74, 208, 15, 0,   0},
    {STR_PICK_ANOTHER_HOUSE,  16,  91, 208, 15, 0,   0},
    {STR_CONTINUE_GAME,      128, 110,  96, 15, 0, 110},
    {STR_QUIT_PLAYING,        16, 110,  96, 15, 0,   0}}};
/* music, sound, speed, hints, scroll (menu_text gives the value); back */
Dialog menu_options = {16, STR_GAME_CONTROLS, 0, 6, {
    {-10,          120,  22,  80, 15, STR_MUSIC_IS,         0},
    {-11,          120,  39,  80, 15, STR_SOUNDS_ARE,       0},
    {-12,          120,  56,  80, 15, STR_GAME_SPEED,       0},
    {-13,          120,  73,  80, 15, STR_HINTS_ARE,        0},
    {-14,          120,  90,  80, 15, STR_AUTO_SCROLL_IS,   0},
    {STR_PREVIOUS,  64, 110, 136, 15, 0,                  110}}};
/* menu_confirm_dialog sets the title, the question */
Dialog menu_confirm = {18, 0, 0, 2, {
    {STR_YES,   8,  30,  72, 15, 0,   0},
    {STR_NO,  208,  30,  72, 15, 0,   0}}};
/* five slot lines and cancel; menu_file_list sets the title */
Dialog menu_files = {17, 0, 1, 6, {
    {-1,          16,  39, 256, 15, 0,   0},
    {-2,          16,  56, 256, 15, 0,   0},
    {-3,          16,  73, 256, 15, 0,   0},
    {-4,          16,  90, 256, 15, 0,   0},
    {-5,          16, 107, 256, 15, 0,   0},
    {STR_CANCEL, 176, 126,  96, 15, 0, 110}}};
Dialog menu_name = {14, STR_ENTER_A_DESCRIPTION_OF_YOUR, 0, 2, {
    {STR_SAVE,     8,  38,  72, 15, 0,  43},
    {STR_CANCEL, 208,  38,  72, 15, 0, 110}}};

/* A widget node with the members that differ. */
#define NODE(id, key, flags, window, x, y, w, h)                              \
    {0, id, key, 0, WIDGET_DRAW_SPRITE, WIDGET_DRAW_SPRITE,                   \
     WIDGET_DRAW_SPRITE, 0, flags, {0, 0, 0}, window, x, y, w, h,             \
     15, 12, 15, 12, 15, 12, {15, 12}}
/* Flags: a release of either button; 02h is a bit without a name. */
#define RELEASE                                                               \
    (WIDGET_LEFT_RELEASE | WIDGET_RIGHT_RELEASE | WIDGET_CLICKS_ONLY)
#define ARROW (RELEASE | WIDGET_SHOWS_PRESS | WIDGET_0080 | 0x02)
#define BUTTON(id)                                                            \
    NODE(id, 0, (RELEASE | WIDGET_KEEPS_CAPTURE | 0x02), 0, 0, 0, 0, 0)

/* [DS:22C5] Seven text buttons, filled in by menu_build, and the two
 * scroll arrows, with the keys of keypad 8 (96) and keypad 2 (98). */
Widget menu_nodes[9] = {
    BUTTON(30), BUTTON(31), BUTTON(32), BUTTON(33), BUTTON(34), BUTTON(35),
    BUTTON(36),
    NODE(ID_SCROLL_UP, 96, ARROW, 17, 128, 20, 25, 16),
    NODE(ID_SCROLL_DOWN, 98, ARROW, 17, 128, 126, 25, 16)};
#define SCROLL_UP menu_nodes[7]
#define SCROLL_DOWN menu_nodes[8]
/* [DS:24E1] The seven text buttons, by Field number. */
Widget far *menu_buttons[7] = {
    &menu_nodes[0], &menu_nodes[1], &menu_nodes[2], &menu_nodes[3],
    &menu_nodes[4], &menu_nodes[5], &menu_nodes[6]};
int menu_disk_ok = 1;       /* [DS:24FD] room on the disk for a new save */
Widget far *menu_list = 0;  /* [DS:24FF] widgets of the dialog on screen */
int menu_top = 0;           /* [DS:2503] slot in the first line */
int menu_shown = -1;        /* [DS:2505] menu_top the arrows show */
/* clang-format on */

/* [32F1:0000] Read OPTIONS.CFG into game_options and apply the music,
 * sound and speed settings. Returns 0 if there is no such file.
 *
 * ORIGINAL: a short read is not noticed. */
int far menu_read_options(void)
{
    if (file_find("OPTIONS.CFG")) {
        resource_read_file("OPTIONS.CFG", &game_options, sizeof(Options));
        driver_enable_b(game_options.music);
        driver_enable_a(game_options.sound);
        game_speed = game_options.speed;
        return 1;
    }
    return 0;
}

/* [32F1:0051] Write game_options to OPTIONS.CFG; with the music switched
 * off, select MUSIC_NONE as well. Returns 1.
 *
 * ORIGINAL: writes and closes although the open may have failed. */
static int far menu_write_options(void)
{
    int file;
    file = file_open("OPTIONS.CFG", FILE_WRITE);
    file_write(file, &game_options, sizeof(Options));
    file_close(file);
    if (!game_options.music) audio_sequence_select(MUSIC_NONE);
    return 1;
}

/* [32F1:009C] Click routine of the options button: run the main dialog
 * until the player leaves it. The game clock stands meanwhile. At the end
 * the settings are written to OPTIONS.CFG and the structures and units of
 * the houses are counted again.
 *
 * DEFECT: the widget of a chosen button is looked up with
 * WIDGET_EVENT still set, so `button` becomes null. The final
 * ui_widget_select gets null, not the widget that was passed in. */
int far menu_run(Widget far *button)
{
    int cursor;
    int running, key;
    /* The plain pointer while the menu is up. */
    cursor = cursor_shape;
    cursor_shape = 0;
    mouse_sprite_update(0, 0, sprites[0]);
    /* The dialogs use slot 5, where the icons are: load them again
     * afterwards. */
    initialize_icons_discard();
    memory_copy(mode3_palette_cache, graphics_palette, 768L);
    menu_music_stopped = 0;
    driver_sample_play(0L); /* stop the sample */
    clock_game_enable(0);
    /* Select the default font and the edge of the letters. */
    text_format_draw(0, 0, 0, 0, 0, TEXT_FONT_DEFAULT | TEXT_SHADOW);
    menu_disk_ok = menu_disk_space(30000L);
    /* With a buffer the whole screen is kept and put back at the end,
     * without one it is drawn again. */
    if (menu_backing) {
        mouse_hide();
        memory_copy(resource_slot(PAGE_SCREEN), menu_backing, 64000L);
        mouse_show();
    }

    /* The main dialog. It is taken off the screen while another one that
     * it leads to is up. */
    menu_palette_dim();
    menu_save_under(&menu_main);
    menu_build(&menu_main);
    running = 1;
    while (running) {
        key = ui_list_poll(menu_list);
        if (key & WIDGET_EVENT) {
            button = ui_widget_find(menu_list, key);
            menu_restore_under(&menu_main);
            /* A file dialog or a question gives 0 when the player changed
             * his mind; then the main dialog comes back. */
            switch (key & WIDGET_ID_MASK) {
            case MAIN_LOAD:
                if (menu_file_list(0)) running = 0;
                break;
            case MAIN_SAVE:
                if (menu_file_list(1)) running = 0;
                break;
            case MAIN_OPTIONS: menu_options_dialog(button); break;
            case MAIN_RESTART:
                if (menu_confirm_dialog(STR_ARE_YOU_SURE_RESTART)) {
                    running = 0;
                    scenario_request = SCENARIO_REQUEST_START;
                }
                break;
            case MAIN_NEW_HOUSE:
                if (menu_confirm_dialog(STR_ARE_YOU_SURE_PICK_NEW_HOUSE)) {
                    running = 0;
                    driver_fade_b();
                    scenario_request = SCENARIO_REQUEST_NEW_GAME;
                }
                break;
            case MAIN_CONTINUE: running = 0; break;
            case MAIN_QUIT:
                /* The speech stops whatever the answer is. */
                game_running = running = !menu_confirm_dialog(
                    STR_ARE_YOU_SURE_QUIT_PLAYING);
                audio_voice_request(VOICE_SILENCE); /* drop all speech */
                while (driver_sample_active())
                    ;
                break;
            default: break;
            }
            if (game_running && running) {
                menu_save_under(&menu_main);
                menu_build(&menu_main);
            }
        }
        palette_animate();
    }

    /* Back to the game: its screen, colours, clock and pointer. */
    message_bar_redraw = 1;
    if (menu_backing) {
        memory_copy(menu_backing, resource_slot(PAGE_SCREEN), 64000L);
        memory_copy(menu_backing, resource_slot(PAGE_BACK), 64000L);
        initialize_icons();
    } else {
        initialize_icons();
        screen_redraw(0);
    }
    menu_palette_restore();
    ui_widget_select(button, 0);
    clock_game_enable(1);
    menu_write_options();
    structure_recount();
    unit_recount();
    cursor_shape = cursor;
    mouse_sprite_update(0, 0, sprites[cursor]);
    return 0;
}

/* [32F1:0387] The settings dialog. Each button steps its setting and is
 * drawn anew; the last button leaves. The argument is not used as passed:
 * the variable holds the widget clicked. */
int far menu_options_dialog(Widget far *button)
{
    int key, running;
    menu_save_under(&menu_options);
    menu_build(&menu_options);
    running = 1;
    while (running) {
        key = ui_list_poll(menu_list);
        if (key & WIDGET_EVENT) {
            button = ui_widget_find(menu_list, key & WIDGET_ID_MASK);
            switch (key & WIDGET_ID_MASK) {
            case SET_MUSIC:
                game_options.music ^= 1;
                if (!game_options.music) {
                    driver_stop_b();
                    menu_music_stopped = 1;
                }
                driver_enable_b(game_options.music);
                break;
            case SET_SOUND:
                game_options.sound ^= 1;
                if (!game_options.sound) ui_widget_deselect(button, 0);
                driver_enable_a(game_options.sound);
                break;
            case SET_SPEED:
                game_options.speed++;
                if (game_options.speed >= 5) game_options.speed = 0; /* 0..4 */
                game_speed = game_options.speed;
                break;
            case SET_HINTS: game_options.hints ^= 1; break;
            case SET_SCROLL: game_options.scroll ^= 1; break;
            case SET_BACK: running = 0; break;
            default: break;
            }
            ui_widget_deselect(button, 0);
            ui_widget_draw(button);
        }
        palette_animate();
    }
    menu_restore_under(&menu_options);
    return 0;
}

/* [32F1:04B7] The list of saved games: five lines and two arrows.
 *
 *   save     zero: choose a game to load; nonzero: a slot to save in
 *   returns  1 when a game was loaded or saved, 0 when cancelled */
int far menu_file_list(int save)
{
    int running, result;
    Widget far *button;
    char name[14];
    int key;
    result = 0;
    menu_save_count = menu_first_free();
    /* Start with the highest slot at the top. */
    menu_top = LAST_SLOT(save);
    menu_top = MAXIMUM(menu_top, 0);
    menu_refresh(save);

    /* The dialog, with the arrows that can move the list. */
    menu_files.title = save ? STR_SELECT_A_POSITION_TO_SAVE
                            : STR_SELECT_A_SAVED_GAME_TO_LOAD;
    menu_save_under(&menu_files);
    menu_build(&menu_files);
    menu_scroll(save, 1);
    running = 1;
    while (running) {
        menu_scroll(save, 0);
        key = ui_list_poll(menu_list);
        if (key & WIDGET_EVENT) {
            key &= WIDGET_ID_MASK;
            button = ui_widget_find(menu_list, key);
            switch (key) {
            case ID_SCROLL_UP:
                menu_top++;
                menu_top = MINIMUM(menu_top, LAST_SLOT(save));
                menu_refresh(save);
                ui_list_draw(menu_list);
                break;
            case ID_SCROLL_DOWN:
                menu_top--;
                menu_top = MAXIMUM(menu_top, 0);
                menu_refresh(save);
                ui_list_draw(menu_list);
                break;
            case LIST_CANCEL:
                result = 0;
                running = 0;
                break;
            default:
                /* A line of the list: load that game, or ask for its
                 * description and save. Cancelled, the list comes back. */
                menu_restore_under(&menu_files);
                key -= LIST_FIRST_SLOT;
                menu_save_name(name, menu_top - key);
                if (save) {
                    result = menu_edit_name(key);
                    if (result) return result;
                } else {
                    load_game(name);
                    return 1;
                }
                menu_save_under(&menu_files);
                menu_scroll(save, 1);
                menu_build(&menu_files);
                menu_scroll(save, 1);
                break;
            }
            ui_widget_deselect(button, 0);
        }
        palette_animate();
    }
    menu_restore_under(&menu_files);
    return result;
}

/* [32F1:06AE] Type the description of a save slot and save the game.
 *
 *   slot     line of the list, 0..4
 *   returns  1 when saved, 0 when cancelled
 *
 * DEFECT: the second test for '[' is never true (see menu_edit_name in
 * original-defects-notes.txt). */
int far menu_edit_name(int slot)
{
    char far *text;
    int running, mode, key;
    char name[14];
    /* EXACT: register, and the parameter copied. */
    register int number, result;
    number = slot;
    text = menu_names[number];
    /* The line of the free slot (STR_EMPTY_SLOT) is not a description to
     * edit; no other text begins so. */
    if (*text == '[') *text = 0;
    menu_save_under(&menu_name);
    menu_build(&menu_name);
    result = 0;
    running = 1;
    mode = 1;
    /* DEFECT: never true, see above. */
    if (*text == '[') number = menu_save_count;

    /* A sunken frame around the line to type in, window 15. */
    page_select(PAGE_SCREEN);
    window_select(15);
    mouse_hide();
    bevel_draw((window_x << 3) - 1, window_y - 1, (window_width << 3) + 2,
               window_height + 2, 4, 0);
    mouse_show();
    while (running) {
        /* Font, edge and colours for the line. */
        text_format_draw(0, 0, 0, 232, 235, TEXT_FONT_DEFAULT | TEXT_SHADOW);
        /* Option 1 clears the window on the first call; 2 has no effect.
         * Enter and Esc arrive as clicks of the two buttons. */
        key = edit_run(text, 50, 15, menu_list, 0, mode);
        mode = 2;
        if (key & WIDGET_EVENT) {
            ui_widget_deselect(ui_widget_find(menu_list, key & WIDGET_ID_MASK),
                               0);
            switch (key & WIDGET_ID_MASK) {
            case NAME_SAVE:
                if (*text) {
                    menu_save_name(name, menu_top - number);
                    save_game(name, text);
                    running = 0;
                    result = 1;
                }
                break;
            case NAME_CANCEL:
                running = 0;
                result = 0;
                menu_refresh(1);
                break;
            default: break;
            }
        }
    }
    menu_restore_under(&menu_name);
    return result;
}

/* [32F1:0855] Make the widgets of a dialog from its record and draw the
 * dialog: composed on the back page, then copied to the screen. A button
 * whose text is null is left out.
 *
 * DEFECT: button texts are drawn as formats (menu_button_draw), so a % in
 * the description of a saved game is read as one. */
void far menu_build(Dialog far *dialog)
{
    Field far *field;
    Widget far *button;
    int i;
    if (dialog) {
        menu_list = 0;
        page_select(PAGE_BACK);
        window_select(dialog->window);
        window_draw(window_index, 2, 1);

        /* The title, and a remark in place of an empty file list. */
        if (menu_text(dialog->title))
            text_format_draw(menu_text(dialog->title),
                             (window_x << 3) + (window_width << 2),
                             window_y + (dialog == &menu_confirm ? 2 : 0) + 6,
                             238, 0,
                             (TEXT_CENTRED | TEXT_FONT_DEFAULT | TEXT_SHADOW));
        if (!menu_text(dialog->field[0].text))
            /* v1.07: from the text file; v1.0 has it in the program. */
            text_format_draw(text_string(STR_THERE_ARE_NO_SAVED_GAMES_TO),
                             (window_x + 2) << 3, window_y + 42, 232, 0,
                             TEXT_FONT_DEFAULT | TEXT_SHADOW);

        /* The buttons, each with its caption. */
        for (i = 0; i < dialog->count; i++) {
            button = menu_buttons[i];
            field = &dialog->field[i];
            if (menu_text(field->text)) {
                button->next = 0;
                button->x = field->x;
                button->y = field->y;
                button->width = field->width;
                button->height = field->height;
                /* The keys. In the name editor letters are typed, so
                 * there the buttons have no shortcut. */
                button->shortcut = 0;
                button->alternate = 0;
                if (dialog != &menu_name) {
                    if (field->label)
                        button->shortcut = ui_shortcut_translate(
                            *menu_text(field->label));
                    else
                        button->shortcut = ui_shortcut_translate(
                            *menu_text(field->text));
                }
                button->alternate = field->key2;
                /* Key 27 is what a text that begins with '[' gives; such a
                 * button gets the second key 19, the letter E. */
                if (button->shortcut == 27) button->alternate = 19;
                /* The look: menu_button_draw in every state. */
                button->text = field->text;
                button->normal = WIDGET_DRAW_ROUTINE;
                button->selected = WIDGET_DRAW_ROUTINE;
                button->pressed = WIDGET_DRAW_ROUTINE;
                button->image[0] = menu_button_draw;
                button->image[1] = menu_button_draw;
                button->image[2] = menu_button_draw;
                button->parent = dialog->window;
                button->state = 0;
                menu_list = ui_list_append(menu_list, button);
                ui_widget_enable(button);
                ui_widget_deselect(button, 0);
                ui_widget_draw(button);
                if (field->label)
                    text_format_draw(
                        menu_text(field->label),
                        button->x + (screen_windows[button->parent].x << 3) -
                            10,
                        button->y + screen_windows[button->parent].y + 3, 232,
                        0, (TEXT_RIGHT | TEXT_FONT_DEFAULT | TEXT_SHADOW));
            }
        }

        /* The arrows, with five saved games or more. They start disabled;
         * menu_scroll enables them. v1.07: picture numbers 5 higher, as in
         * all shapes of the game from 7 on. */
        if (menu_save_count >= 5 && dialog->scroll) {
            SCROLL_UP.image[0] = sprites[59];
            SCROLL_UP.image[1] = sprites[60];
            SCROLL_UP.image[2] = sprites[60];
            SCROLL_UP.next = 0;
            SCROLL_UP.parent = dialog->window;
            ui_widget_deselect(&SCROLL_UP, 0);
            ui_widget_disable(&SCROLL_UP);
            menu_fill(&SCROLL_UP, 233);
            menu_list = ui_list_append(menu_list, &SCROLL_UP);
            SCROLL_DOWN.image[0] = sprites[61];
            SCROLL_DOWN.image[1] = sprites[62];
            SCROLL_DOWN.image[2] = sprites[62];
            SCROLL_DOWN.next = 0;
            SCROLL_DOWN.parent = dialog->window;
            ui_widget_deselect(&SCROLL_DOWN, 0);
            ui_widget_disable(&SCROLL_DOWN);
            menu_fill(&SCROLL_DOWN, 233);
            menu_list = ui_list_append(menu_list, &SCROLL_DOWN);
        }

        /* Show it. */
        mouse_hide();
        window_select(dialog->window);
        page_copy_rect(window_x, window_y, window_x, window_y, window_width,
                       window_height, PAGE_BACK, PAGE_SCREEN);
        mouse_show();
        page_select(PAGE_SCREEN);
    }
}

/* [32F1:0D04] Enable the arrows that can still move the list and blank
 * the others. Without `force` only when menu_top has changed. */
void far menu_scroll(int save, int force)
{
    if (force || menu_top != menu_shown) {
        menu_shown = menu_top;
        if (menu_top >= 5) {
            ui_widget_enable(&SCROLL_DOWN);
        } else {
            ui_widget_disable(&SCROLL_DOWN);
            menu_fill(&SCROLL_DOWN, 233);
        }
        if (LAST_SLOT(save) > menu_top) {
            ui_widget_enable(&SCROLL_UP);
        } else {
            ui_widget_disable(&SCROLL_UP);
            menu_fill(&SCROLL_UP, 233);
        }
    }
}

/* [32F1:0D95] Take the colours kept by menu_palette_dim back and show
 * them. */
void far menu_palette_restore(void)
{
    memory_copy(graphics_palette, palette_active, 768L);
    palette_set(palette_active);
}

/* [32F1:0DC8] Darken the screen behind the menu: keep the active palette
 * in graphics_palette and halve every component of the active one except
 * those of the colours 231..238.
 *
 * DEFECT: the palette uploaded here is the kept copy, not the halved
 * one; the darker colours appear with a later upload of palette_active
 * (palette_animate). */
void far menu_palette_dim(void)
{
    int far *keep;
    Byte far *color;
    /* The colours kept bright; -1 ends the list. */
    int colors[9] = {231, 232, 233, 234, 235, 236, 237, 238, -1};
    int i;
    memory_copy(palette_active, graphics_palette, 768L);
    color = palette_active;
    for (i = 0; i < 768; color++, i++)
        *color = *color >> 1; /* EXACT: not >>= */
    for (keep = colors; *keep != -1; keep++)
        memory_copy(graphics_palette + *keep * 3, palette_active + *keep * 3,
                    3L);
    palette_set(graphics_palette);
}

/* [32F1:0E92] Keep the pixels under the window of a dialog, in resource
 * slot 5. */
void far menu_save_under(Dialog far *dialog)
{
    window_select(dialog->window);
    mouse_hide();
    rectangle_from_page(window_x, window_y, window_width, window_height,
                        resource_slot(SLOT_WORK));
    mouse_show();
}

/* [32F1:0ED6] Put the pixels kept by menu_save_under back. */
void far menu_restore_under(Dialog far *dialog)
{
    window_select(dialog->window);
    mouse_hide();
    rectangle_to_page(window_x, window_y, window_width, window_height,
                      resource_slot(SLOT_WORK));
    mouse_show();
}

/* [32F1:0F1A] Draw routine of the text buttons: a frame in screen window
 * 19, set here to the button, and the text centred. A selected button gets
 * a single frame (window style 0) instead of a double one (2); a selected
 * or pressed one gets text colour 231, red, instead of 232, white.
 * Composed on the back page. Returns 0. */
int far menu_button_draw(Widget far *button)
{
    int page, width, height, style, color;
    int x, y;
    page = page_select(PAGE_BACK);
    x = button->x + (screen_windows[button->parent].x << 3);
    y = button->y + screen_windows[button->parent].y;
    width = button->width;
    height = button->height;
    screen_windows[19].x = x >> 3;
    screen_windows[19].y = y;
    screen_windows[19].width = width >> 3;
    screen_windows[19].height = height;
    /* Bit 0001h: selected; bit 0004h: drawn pressed. */
    switch (button->state & 5) {
    case 4:
        style = 2;
        color = 231;
        break;
    case 1:
    case 5:
        style = 0;
        color = 231;
        break;
    default:
        style = 2;
        color = 232;
        break;
    }
    window_draw(19, style, 1);
    text_format_draw(menu_text(button->text), x + (width >> 1), y + 2, color,
                     0, (TEXT_CENTRED | TEXT_FONT_DEFAULT | TEXT_SHADOW));
    if (!page) {
        mouse_hide_in_area(x, y, x + width, y + height);
        page_copy_rect(x >> 3, y, x >> 3, y, width >> 3, height, PAGE_BACK,
                       PAGE_SCREEN);
        mouse_show_from_area();
    }
    page_select(page);
    return 0;
}

/* [32F1:1072] Ask a yes or no question.
 *
 *   text     number of the question
 *   returns  1 for yes; any other widget click is no */
int far menu_confirm_dialog(int text)
{
    int key;
    /* EXACT: register. */
    register int result, running;
    result = 0;
    menu_confirm.title = text;
    menu_save_under(&menu_confirm);
    menu_build(&menu_confirm);
    running = 1;
    while (running) {
        key = ui_list_poll(menu_list);
        if (key & WIDGET_EVENT) {
            switch (key & WIDGET_ID_MASK) {
            case ANSWER_YES: result = 1; break;
            case ANSWER_NO: result = 0; break;
            default: break;
            }
            running = 0;
        }
        palette_animate();
    }
    menu_restore_under(&menu_confirm);
    return result;
}

/* [32F1:10F3] The number of the first save file that does not exist. */
int far menu_first_free(void)
{
    char name[14];
    int i;
    for (i = 0; menu_save_name(name, i), file_find(name); i++)
        ;
    return i;
}

/* [32F1:1126] The file name of a save slot, into `name`. */
void far menu_save_name(Text name, int slot)
{
    sprintf(name, "_SAVE%03d.DAT", slot);
}

/* [32F1:1141] Has the current drive more than `needed` bytes free? Gives
 * 0 when DOS reports an error.
 *
 * ORIGINAL: the product is a signed long, which a drive of 2 GB or more
 * of free space would overflow. */
int far menu_disk_space(long needed)
{
    struct dfree disk;
    getdfree(0, &disk);
    if (disk.df_sclus != 0xFFFF &&
        (long)disk.df_avail * disk.df_bsec * disk.df_sclus > needed)
        return 1;
    return 0;
}

/* [32F1:1193] Read the descriptions of the five slots listed, menu_top
 * downwards. A slot below 0 or without a file gives an empty name; the
 * first free slot gets STR_EMPTY_SLOT when saving. */
void far menu_refresh(int save)
{
    char name[14];
    int i, file;
    for (i = 0; i < 5; i++) {
        if (menu_top - i < 0) {
            menu_names[i][0] = 0;
        } else if (menu_top - i == menu_save_count) {
            if (save)
                strcpy(menu_names[i], menu_text(STR_EMPTY_SLOT));
            else
                menu_names[i][0] = 0;
        } else {
            menu_save_name(name, menu_top - i);
            if (file_find(name)) {
                file = chunk_open(name);
                /* The chunk "NAME". */
                chunk_read(file, 0x454D414EL, menu_names[i], 50L);
                chunk_close(file);
            } else {
                menu_names[i][0] = 0;
            }
        }
    }
}

/* [32F1:1275] The text of a button.
 *
 *   id       a text number, or negative: -1..-5 the description of a
 *            listed slot, -10..-14 the value of a setting
 *   returns  the text, null for an empty description */
Text far menu_text(int id)
{
    /* [DS:2519] text numbers of the five speeds */
    static int speeds[5] = {STR_SLOWEST, STR_SLOW, STR_NORMAL, STR_FAST,
                            STR_FASTEST};
    Text name;
    switch (id) {
    case -1:
    case -2:
    case -3:
    case -4:
    case -5:
        name = menu_names[-id - 1];
        if (!*name) name = 0;
        return name;
    case -10: id = game_options.music ? STR_ON : STR_OFF; break;
    case -11: id = game_options.sound ? STR_ON : STR_OFF; break;
    case -12: id = speeds[game_speed]; break;
    case -13: id = game_options.hints ? STR_ON : STR_OFF; break;
    case -14: id = game_options.scroll ? STR_ON : STR_OFF; break;
    default: break;
    }
    return text_string(id);
}

/* [32F1:1340] Fill the rectangle of a widget with one colour. */
void far menu_fill(Widget far *button, int color)
{
    int width, height;
    int x, y;
    if (button) {
        x = button->x;
        y = button->y;
        width = button->width;
        height = button->height;
        x += screen_windows[button->parent].x << 3;
        y += screen_windows[button->parent].y;
        if (!page_selected) mouse_hide_in_area(x, y, x + width, y + height);
        rectangle_fill(x, y, x + width - 1, y + height - 1, color);
        if (!page_selected) mouse_show_from_area();
    }
}
