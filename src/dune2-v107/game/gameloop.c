/* The main loop of the game: missions and music, the map keys, the
 * cycling palette colours, and the selection of the next item in view.
 *
 * Resident segment 044B (directory row 1), 000C..0A77. One original
 * source file; the names are assigned, not historical. The bytes
 * 044B:0000..000B belong to the file in front of it.
 *
 * Main data
 *   game_running      the loop ends when it is 0
 *   scenario_request  what the loop has to start next:
 *                     SCENARIO_REQUEST_...
 *   ui_mode_wanted    the input mode asked for; the loop enters it
 *   the deadlines     the tick after which music, unit name and each
 *                     cycling colour are due again
 *
 * How the routines relate
 *   main calls game_run, which stays in its loop until the game ends.
 *   Each pass calls palette_animate, the widget scan, ui_map_key and
 *   the routines that move teams, units, structures and houses on.
 *   ui_map_key calls selection_cycle for the Tab key. Other files call
 *   palette_animate in loops of their own, to keep the colours and the
 *   spoken messages going, and language_file_name for every text file.
 *
 * Build: bcc -ml -y -d. */
#include <string.h>
#include "dune2.h"

/* The initialized data of this file, DS:2846..287E; the string literals
 * come last. */
long audio_music_deadline = 0;   /* [DS:2846] no new idle music before */
int placement_result_last = -2;  /* [DS:284A] placement_result as the loop
                                  * saw it last */
long unit_describe_deadline = 0; /* [DS:284C] on the game clock */
long palette_223_deadline = 0;   /* [DS:2850] on the interface clock, */
long palette_255_deadline = 0;   /* [DS:2854] as the next one and the */
long palette_239_deadline = 0;   /* [DS:2858] one of the music */
int palette_239_phase = 0;       /* [DS:285C] which colour 239 gets next */
int palette_255_target = 15;     /* [DS:285E] the colour 255 moves to */
int palette_223_target = 12;     /* [DS:2860] the colour 223 moves to */

/* [DS:2862] The extensions of the text files, by language.
 * v1.07: four languages more; DUNE.CFG (Config, file.h) and the command
 * line know only the first three. */
char language_extensions[][4] = {"ENG", "FRE", "GER", "ITA", "SPA"};

/* [DS:795C] The result of language_file_name, the only uninitialized
 * variable of this file.
 * EXACT: defined in front of the declaration headers (dune2.h). */
char language_file_name_buffer[14];

#include "g_data.h"
#include "g_flow.h"
#include "g_units.h"
#include "g_struct.h"
#include "g_houses.h"
#include "g_tiles.h"
#include "g_view.h"
#include "g_widget.h"
#include "g_menus.h"
#include "g_mentat.h"
#include "g_scenes.h"
#include "g_sounds.h"
#include "e_data.h"
#include "e_video.h"
#include "e_text.h"
#include "e_input.h"
#include "e_time.h"

/* Alt and Shift together, in the high byte of a key word. */
#define KEY_ALT_SHIFT (KEY_ALT | KEY_SHIFT)

/* [044B:000C] Run the game: load texts and data, pass through the main
 * loop until game_running is 0, and clear the screen. The loop body runs
 * at least once.
 *
 *   argc, argv  handed to initialize_game, which does not use them
 *
 * v1.07: the language is that of the configuration, or FRE or GER as the
 * first word of the command line, which is then taken out of argv.
 * ORIGINAL: with FRE as the only word argv[1] is a null pointer when it is
 * compared with GER.
 *
 * The music: one of the pieces 8 to 16, MUSIC_IDLE_1 to MUSIC_IDLE_9,
 * while nothing happens (the first choices take one of the first six
 * only), one of the pieces 17 to 22, MUSIC_BATTLE_1 to MUSIC_BATTLE_6,
 * after an alert, and MUSIC_MENU while the player chooses a house. */
void far game_run(int argc, char far *far *argv)
{
    int key;

    language = game_config.language;
    if (argc > 1) {
        if (!stricmp(argv[1], "FRE")) {
            language = 1;
            argc--;
            memcpy(argv + 1, argv + 2, (argc - 1) * sizeof(char far *));
            argv[argc] = 0;
        }
        if (!stricmp(argv[1], "GER")) {
            language = 2;
            argc--;
            memcpy(argv + 1, argv + 2, (argc - 1) * sizeof(char far *));
            argv[argc] = 0;
        }
    }
    /* Load everything, run the main menu and enter the first game. */
    text_resource_load("DUNE");
    driver_init_sequence_play(0);
    initialize_game(argc, argv);
    clock_game_enable(game_clock_enabled);
    mouse_show();
    audio_sequence_select(random_range(0, 5) + MUSIC_IDLE_1);
    do {
        /* A new game: choose a house and ask for its first mission. */
        if (scenario_request == SCENARIO_REQUEST_NEW_GAME) {
            audio_sequence_select(MUSIC_MENU);
            player_house = HOUSE_MERCENARY;
            player_house = house_choose();
            mouse_hide();
            resource_slot_clear(SLOT_SCREEN);
            initialize_icons();
            remap_house_fill(player_house);
            audio_effect_control(player_house);
            mouse_show();
            scenario_request = SCENARIO_REQUEST_START;
            scenario_number = 1;
            campaign_level = 0;
            region_chosen = 0;
        }
        /* A change of the input mode, and the start of a mission. */
        if (ui_mode_wanted != ui_mode) ui_state_transition(ui_mode_wanted);
        palette_animate();
        if (scenario_request == SCENARIO_REQUEST_START) {
            ui_state_transition(UI_MODE_OFF);
            mission_start_brief(player_house, scenario_number);
            scenario_request = SCENARIO_REQUEST_NONE;
            ui_state_transition(UI_MODE_IDLE);
            audio_sequence_select(random_range(0, 8) + MUSIC_IDLE_1);
            audio_music_deadline = clock_ui_ticks + 300;
        }

        /* The frame of the selection shows whether a structure fits
         * there: take it off and set it again when that has changed. */
        if (placement_result_last != placement_result) {
            selection_move(-1);
            selection_move(selection_shown_tile);
            placement_result_last = placement_result;
        }

        /* Choose new music when no voice is playing or waiting. */
        if (driver_selected_music != DRIVER_PC_SPEAKER &&
            driver_selected_music != DRIVER_TANDY && !driver_sample_active() &&
            !audio_voice_pump()) {
            if (music_enabled == 0) {
                /* Nothing plays now, but the bank of this piece is
                 * loaded, for the effects as well. */
                audio_sequence_select(MUSIC_LOSE_ORDOS);
                audio_alert_state = 0;
            } else if (audio_alert_state > 0) {
                audio_sequence_select(random_range(0, 5) + MUSIC_BATTLE_1);
                audio_music_deadline = clock_ui_ticks + 300;
                audio_alert_state = -1;
            } else {
                audio_alert_state = 0;
                if (driver_selected_music &&
                    clock_ui_ticks > audio_music_deadline &&
                    !driver_sequence_active_b()) {
                    audio_sequence_select(random_range(0, 8) + MUSIC_IDLE_1);
                    audio_music_deadline = clock_ui_ticks + 300;
                }
            }
        }

        /* One event of the keyboard or mouse, and then, on the map screen,
         * one step of the game: the panel, the keys, all teams, units,
         * structures and houses, and the map. */
        page_select(PAGE_SCREEN);
        key = ui_list_poll(player_ui_list);
        switch (ui_mode) {
        case UI_MODE_TARGET:
        case UI_MODE_PLACE:
        case UI_MODE_UNIT:
        case UI_MODE_IDLE:
            if (selected_unit) {
                if (unit_describe_deadline < clock_game_ticks) {
                    unit_describe(selected_unit);
                    unit_describe_deadline = clock_game_ticks + 300;
                }
                /* The selected tile goes with the unit, except while the
                 * player moves it about to pick a target. */
                if (ui_mode != UI_MODE_TARGET)
                    selected_tile = position_tile(
                        position_center(selected_unit->position));
            }
            panel_draw(0);
            ui_map_key(key);
            credit_draw(player_house, 0);
            team_update_all();
            unit_update_all();
            structure_update_all();
            house_update_all();
            map_render_update(PAGE_SCREEN);
            break;
        default: break; /* EXACT */
        }
        /* The message bar, and whether the mission is over. */
        message_bar_update(0, 0);
        if (game_running && !editor_mode) game_running = scenario_end_check();
    } while (game_running);

    /* The end: dissolve the screen to an empty one. */
    mouse_hide();
    if (recording_startup_mode) recording_control(RECORDING_OFF, "DUNE.LOG");
    mouse_hide(); /* EXACT: a second time */
    window_select(0);
    page_select(PAGE_BACK);
    page_clear_selected();
    graphics_shuffled_copy(window_x, window_y, window_x, window_y,
                           window_width, window_height, PAGE_BACK,
                           PAGE_SCREEN);
}

/* [044B:03B4] Act on a key of the map screen: Tab selects the next item
 * in view and Shift+Tab the one before it; the eight outer keys of the
 * keypad scroll the map one tile in their direction, alone, with Alt or
 * with Alt and Shift. The cursor keys do the same: keyboard.asm turns them
 * into those of the keypad.
 *
 *   key  a key number with its modifiers, 0 for none */
void far ui_map_key(register int key)
{
    if (!key) return; /* EXACT */
    switch (key) {
    case KEY_TAB: selection_cycle(1); break;
    case KEY_TAB + KEY_SHIFT: selection_cycle(0); break;
    case KEY_PAD_4:
    case KEY_PAD_4 + KEY_ALT:
    case KEY_PAD_4 + KEY_ALT_SHIFT: view_scroll(6); break;
    case KEY_PAD_6:
    case KEY_PAD_6 + KEY_ALT:
    case KEY_PAD_6 + KEY_ALT_SHIFT: view_scroll(2); break;
    case KEY_PAD_8:
    case KEY_PAD_8 + KEY_ALT:
    case KEY_PAD_8 + KEY_ALT_SHIFT: view_scroll(0); break;
    case KEY_PAD_2:
    case KEY_PAD_2 + KEY_ALT:
    case KEY_PAD_2 + KEY_ALT_SHIFT: view_scroll(4); break;
    case KEY_PAD_7:
    case KEY_PAD_7 + KEY_ALT:
    case KEY_PAD_7 + KEY_ALT_SHIFT: view_scroll(7); break;
    case KEY_PAD_1:
    case KEY_PAD_1 + KEY_ALT:
    case KEY_PAD_1 + KEY_ALT_SHIFT: view_scroll(5); break;
    case KEY_PAD_9:
    case KEY_PAD_9 + KEY_ALT:
    case KEY_PAD_9 + KEY_ALT_SHIFT: view_scroll(1); break;
    case KEY_PAD_3:
    case KEY_PAD_3 + KEY_ALT:
    case KEY_PAD_3 + KEY_ALT_SHIFT: view_scroll(3); break;
    default: break; /* EXACT */
    }
}

/* [044B:048C] Move the three cycling palette colours on when they are
 * due, and start the next voice sample when the last one has ended.
 *
 * - Colour 239 changes between copies of colours 15 and 6 when more
 *   than 60 ticks have passed. The repair button has its label in it
 *   while it offers a repair (ui_text_button_draw), and the build button
 *   when a finished structure can be placed (ui_build_draw).
 *   v1.07: it stays at the copy of colour 15 while selection_healthy is
 *   set: the word on the repair button does not blink for a structure
 *   above half of its hit points, but the label of a finished structure
 *   does not blink then either.
 * - Colour 255 draws the frame of the selection (map_render). It fades
 *   between colours 15 and 13. While the player places a structure, 15
 *   gives way to 6 where it does not fit and to 5 where it fits but
 *   tiles have no slab. The colour rests while ui_mode is UI_MODE_OFF.
 * - Colour 223 fades between colours 12 and 10. */
void far palette_animate(void)
{
    int color = 0;

    if (palette_239_deadline < clock_ui_ticks) {
        if (selection_healthy) /* v1.07: new */
            color = 15;
        else
            color = palette_239_phase ? 6 : 15;
        memcpy(palette_active + 239 * 3, palette_active + color * 3, 3);
        palette_set(palette_active);
        palette_239_phase = !palette_239_phase;
        palette_239_deadline = clock_ui_ticks + 60;
    }
    if (palette_255_deadline < clock_ui_ticks) {
        if (ui_mode != UI_MODE_OFF) {
            /* EXACT: four calls, no loop. The last one returns 0 when
             * the target was reached before it. */
            palette_step_color(palette_active, 255, palette_255_target);
            palette_step_color(palette_active, 255, palette_255_target);
            palette_step_color(palette_active, 255, palette_255_target);
            if (!palette_step_color(palette_active, 255, palette_255_target)) {
                if (palette_255_target != 13)
                    palette_255_target = 13;
                else {
                    palette_255_target = 15;
                    if (ui_mode == UI_MODE_PLACE) {
                        if (placement_result == 0)
                            palette_255_target = 6;
                        else if (placement_result < 0)
                            palette_255_target = 5;
                        else
                            palette_255_target = 15; /* EXACT */
                    }
                }
            }
            palette_set(palette_active);
            palette_255_deadline = clock_ui_ticks + 3;
        }
    }
    if (palette_223_deadline < clock_ui_ticks) {
        palette_step_color(palette_active, 223, palette_223_target);
        if (!palette_step_color(palette_active, 223, palette_223_target)) {
            if (palette_223_target != 12)
                palette_223_target = 12;
            else
                palette_223_target = 10;
        }
        palette_set(palette_active);
        palette_223_deadline = clock_ui_ticks + 5;
    }
    audio_voice_pump();
}

/* [044B:067C] The name of a text file in the current language: the
 * first eight characters of a name, a point and the extension.
 *
 *   returns  a buffer that the next call overwrites; null for a null
 *            name
 *
 * ORIGINAL: 14 bytes are copied however short the name is, and the
 * language is not checked: v1.0 has one extension, v1.07 has five. */
char far *far language_file_name(const void far *source)
{
    if (!source) return 0;
    memcpy(language_file_name_buffer, source, 14);
    language_file_name_buffer[8] = 0;
    strcat(language_file_name_buffer, ".");
    strcat(language_file_name_buffer, language_extensions[language]);
    return language_file_name_buffer;
}

/* [044B:06DD] Select the next or the previous unit or structure in the
 * part of the map on the screen.
 *
 *   direction  nonzero for the next one, 0 for the previous one
 *
 * The order is that of the unit list and then that of the structure
 * list, and the last is followed by the first. Only what the player's
 * house has seen counts, and only units of a TYPE_SELECT_CYCLE type. If
 * the selected item is not in view, the first in the order stands for
 * it, so that the next one is the second.
 *
 * DEFECT: Cell_Building gives a null pointer for a tile without a
 * structure; it is used without a test (original-defects-notes.txt). */
void far selection_cycle(int direction)
{
    Unit far *unit;
    Structure far *building;
    Object far *selected = 0, *previous = 0, *next = 0, *first = 0, *last = 0;
    int found = 0, after = 0;

    if (selected_unit != 0) {
        if (In_Tactical(position_tile(selected_unit->position)))
            selected = (Object far *)selected_unit;
    } else {
        building = Cell_Building(selected_tile);
        if (In_Tactical(position_tile(building->position)))
            selected = (Object far *)building;
    }

    /* previous ends as the last item in front of the selected one, next
     * is the first one after it. */
    unit = unit_first(0, -1, -1);
    while (unit != 0) {
        if ((unit_types[unit->type].flags & TYPE_SELECT_CYCLE) &&
            In_Tactical(position_tile(unit->position)) &&
            (unit->seen & (1 << player_house))) {
            if (first == 0) first = (Object far *)unit;
            last = (Object far *)unit;
            if (selected == 0) selected = (Object far *)unit;
            if (selected == (Object far *)unit)
                found = 1;
            else if (!found)
                previous = (Object far *)unit;
            else if (!after) {
                next = (Object far *)unit;
                after = 1;
            }
        }
        unit = unit_next(0);
    }
    building = structure_first(0, -1, -1);
    while (building != 0) {
        if (In_Tactical(position_tile(building->position)) &&
            (building->seen & (1 << player_house))) {
            if (first == 0) first = (Object far *)building;
            last = (Object far *)building;
            if (selected == 0) selected = (Object far *)building;
            if (selected == (Object far *)building)
                found = 1;
            else if (!found)
                previous = (Object far *)building;
            else if (!after) {
                next = (Object far *)building;
                after = 1;
            }
        }
        building = structure_next(0);
    }

    if (previous == 0) previous = last;
    if (next == 0) next = first;
    if (previous == 0) previous = next;
    if (next == 0) next = previous;
    if (direction)
        selected = next;
    else
        selected = previous;
    if (selected != 0) tile_select(position_tile(selected->position));
}

/* [044B:09F1] Set up an MT-32: play a sequence of the bank DUNEINIT to
 * its end, with a message (STR_INITIALIZING_THE_MT_32) and a new point
 * after each wait of 60 ticks. Does nothing when neither music nor
 * effects use this device. */
void far driver_init_sequence_play(int sequence)
{
    int offset = 0;

    if (driver_selected_music == DRIVER_MT32 ||
        driver_selected_effects == DRIVER_MT32) {
        driver_bank_load_b("DUNEINIT", 0, 0);
        driver_sequence_b_play(sequence);
        text_draw_backend(text_string(STR_INITIALIZING_THE_MT_32), 0, 0, 15,
                          12);
        while (driver_sequence_active_b()) {
            clock_wait(60);
            text_draw_backend(".", offset += 6, 10, 15, 12);
        }
    }
}
