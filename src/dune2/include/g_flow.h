/* The flow of the program: start, main loop, missions, end.
 * One section a source file: its routines, then its shared variables.
 * Include it as dune2.h says. */
#ifndef DUNE2_G_FLOW_H
#define DUNE2_G_FLOW_H

/* main.c: main: memory, configuration, start, report */
int far main(int argc, char **argv);
extern char *font_name;
extern char *image_name;
extern long memory_conventional;
extern long memory_total;
extern long memory_buffers;

/* startup.c: engine start: overlays, XMS, keyboard, files */
int far startup_initialize(const char far *image_file_name,
    long minimum_memory, unsigned long pool_bytes, int extended_overlays);
extern char file_system_started;
extern unsigned char startup_vector_patch[9];
extern void interrupt (far *overlay_saved_vector)(void);

/* gameinit.c: game start, map generator, sprites, main menu */
void far map_generate(long seed);
void far sprite_files_load(int set, int slot, void far *far *out);
void far initialize_icons(void);
void far initialize_icons_discard(void);
void far map_spice_add(int tile);
unsigned far tile_pack_wrapped(int x, int y);
Widget far *far widget_create(unsigned id, unsigned key, int x, int y,
    int image, int text, int unused_3a);
void far remap_house_fill(int house);
void far initialize_game(int argc, char far *far *argv);
unsigned far script_file_load(char far *name, ScriptImage far *image,
    ScriptCallback far *functions, char far *storage);
extern char map_height_offsets[21];
extern int initialize_icons_loaded;
extern int game_jump_points[9][2];
extern int title_menu_items[4][6];

/* gameloop.c: the main loop, map keys, cycling colours */
void far game_run(int argc, char far *far *argv);
void far ui_map_key(int key);
void far palette_animate(void);
char far *far language_file_name(const void far *source);
void far selection_cycle(int direction);
void far driver_init_sequence_play(int sequence);
extern long audio_music_deadline;
extern int placement_result_last;
extern long unit_describe_deadline;
extern long palette_223_deadline;
extern long palette_255_deadline;
extern long palette_239_deadline;
extern int palette_239_phase;
extern int palette_255_target;
extern int palette_223_target;
extern char language_extensions[][4];
extern char language_file_name_buffer[14];

/* mission.c: mission start, saved games, briefings, house */
void far mission_start_brief(unsigned owner, unsigned mission);
void far mission_start(unsigned owner, unsigned mission);
void far finish_load(void);
void far load_game(unsigned char far *filename);
void far campaign_save_scenario(int house, int mission);
void far save_game(unsigned char far *filename, unsigned char far *label);
void far reset_game(void);
void far brief_mission(void);
void far brief_win(void);
void far brief_lose(void);
void far brief_show(int owner, int index, char far *movie, int music);
int far brief_dialog(char far *text, char far *movie, Widget far *list,
    int close);
int far house_choose(void);

/* level.c: end of a level, palace weapon, sight, alerts */
int far palace_activate(Structure far *palace);
void far visibility_add(Unit far *unit, int observer);
void far visibility_clear(Unit far *unit, int player);
int far structure_choose_product(Structure far *building);
void far house_storage_update(int owner);
int far allied(int first, int second);
int far scenario_ended(void);
int far scenario_won(void);
int far scenario_end_check(void);
void far missile_launch(int tile);
int far house_alert(int owner);
extern int fremen_types[4];

/* uimode.c: input mode of the screen, the clock switches */
int far ui_state_transition(int state);
int far help_run(Widget far *widget);
unsigned far clock_game_enable(unsigned enabled);
unsigned far clock_ui_enable(unsigned enabled);

/* speed.c: a duration or rate scaled by the game speed */
int far speed_scale(int value, int minimum, int maximum, int forward);

/* shutdown.c: game_cleanup, the end of the program */
void far game_cleanup(void);

#endif
