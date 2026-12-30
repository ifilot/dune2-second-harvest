/* The shared game variables and tables of DUNE2.EXE: what many files
 * of the game read and write and no single one owns. There is no code
 * here.
 *
 * It is DGROUP [DS:333E] to [DS:573B] and the far segments 2D07, 2D08,
 * 2D09 and 2D1B. scenname.c includes this file, and the two are
 * compiled as one object (segment 1137, directory row 23); the names
 * are assigned, not historical. A name that ends in an address is a
 * variable whose purpose is not known.
 *
 * Main data: the player and the mission, what is selected on the map
 * and the mode of the interface, the tables of houses, kinds of ground,
 * actions and screen windows, and the catalogue of the game's files.
 *
 * Build: -ml -d.
 * EXACT: the order of the definitions is the layout of the program, and
 * so is the order of the string literals: they follow the last near
 * variable in the order in which the tables use them. The option -d
 * stores equal literals once ("Guard" is used by two tables). */

#define NONE (-1)

/* The two sets of flags the catalogue starts with. */
#define ENTRY_HELD (FILE_ENTRY_PRELOAD | FILE_ENTRY_KEEP)
#define ENTRY_PACKED FILE_ENTRY_PACKED

/* FileEntry.archive: the rows of the archives in the catalogue. */
enum {
    PAK_DUNE,
    PAK_MENTAT,
    PAK_INTRO,
    PAK_SOUND,
    PAK_VOC,
    PAK_SCENARIO,
    PAK_FINALE,
    PAK_ENGLISH,
    PAK_INTROVOC,
    PAK_HARK,
    PAK_ATRE,
    PAK_ORDOS,
    PAK_MERC,
    PAK_GERMAN,                         /* v1.07: these two are new */
    PAK_FRENCH
};

/* Switches and counters. Nothing in the program turns on
 * recording_startup_mode, debug_mode, scenario_end_forced, editor_mode,
 * structure_work_always, menu_skip or explosion_harmless, and nothing
 * turns off game_clock_enabled. */

/* [DS:333E] not 0: the input is recorded to or played from DUNE.LOG */
int recording_startup_mode = 0;

/* [DS:3340] no hints, faster reinforcements, other test aids */
int debug_mode = 0;

/* [DS:3342] not 0: the mission ends at once, as won */
int scenario_end_forced = 0;

/* [DS:3344] the whole map is shown; houses, units and structures do
 * not act */
int editor_mode = 0;

int script_run_count = 0; /* [DS:3346] script steps executed */

/* [DS:3348] set to 0 at script steps, stamps and drawing, never read */
int unused_3348 = 0;

int minimap_paint_count = 0; /* [DS:334A] minimap tiles drawn */
int script_stack_peak = 0;   /* [DS:334C] deepest script stack */

/* [DS:334E] argument of clock_game_enable when play goes on */
int game_clock_enabled = 1;

/* [DS:3350] structures work on every pass, without waiting */
int structure_work_always = 0;

/* [DS:3352] the introduction, the main menu and the mentat before and
 * after a mission are left out */
int menu_skip = 0;

int explosion_harmless = 0; /* [DS:3354] explosions do no damage */

/* v1.07: new, [DS:3216] there. For the colour that pulses on the repair
 * button: 1 while the selected structure has more than half of its hit
 * points; panel_state sets it, palette_animate reads it. */
int selection_healthy = 1;

/* [DS:3356] a key ends the intro; set once it has been seen */
int sequence_can_skip = 0;

/* [DS:3358] index of the extension of the text files */
int language = 0;

/* [DS:335A] after a change of mode a button that is still held does
 * nothing until the next press of a button */
int ui_held_ignored = 0;

/* [DS:335C] changes left of the blinking message over the map; it is
 * shown while this is odd */
int view_text_blinks = 0;

Text audio_voice_text = 0; /* [DS:335E] that message */

/* The ranks of the Hall of Fame: the text of the rank and the score
 * below which it is given. v1.07: v1.0 had ten, their number in a
 * variable fame_count in front of the table. */
/* clang-format off */
Rank fame_ranks[FAME_RANKS] = {     /* [DS:3364] text, limit */
    {STR_SAND_FLEA, 25},
    {STR_SAND_SNAKE, 50},
    {STR_DESERT_MONGOOSE, 100},
    {STR_SAND_WARRIOR, 150},
    {STR_DUNE_TROOPER, 200},
    {STR_SQUAD_LEADER, 300},
    {STR_OUTPOST_COMMANDER, 400},
    {STR_BASE_COMMANDER, 500},
    {STR_WARLORD, 700},
    {STR_CHIEF_WARLORD, 1000},
    {STR_RULER_OF_ARRAKIS, 1400},
    {STR_EMPEROR, 1800}
};
/* clang-format on */

/* [DS:338C] one bit per hint already given; in the saved game */
long hints_shown[2] = {0, 0};

/* [DS:3394] The houses, in the order of HOUSE_HARKONNEN and the others.
 *   susceptibility
 *                  of 256, the chance that a deviation takes hold and
 *                  that infantry cut down by half retreats; also what
 *                  one hit takes off the time of a deviation
 *   wear           of 256, the chance that a new tracked unit wears
 *   decay          damage of a decaying structure, less 1 (struscr.c
 *                  always adds 1)
 *   color          on the radar
 *   palace_delay   countdown of the palace
 *   delivery_time  countdown of a starport delivery
 *   voice_letter   put into the names of voice files
 *   win, loss, brief   music of the three screens of a mission, MUSIC_
 *                      numbers; the three houses that cannot be played
 *                      have the win and loss of another house and no
 *                      brief */
/* clang-format off */
HouseType house_info[HOUSE_TYPES] = {
/*   name, susceptibility, wear, decay, color, palace_delay, delivery_time,
 *       voice_letter, palace_action, win, loss, brief, voice_file */
    {"Harkonnen", 200, 85,  2, 144, 600, 10,
        'H', PALACE_MISSILE,
        MUSIC_WIN_HARKONNEN, MUSIC_LOSE_HARKONNEN, MUSIC_MENTAT_HARKONNEN,
        "nhark.voc"},
    {"Atreides",   77,  0,  0, 160, 300, 10,
        'A', PALACE_FREMEN,
        MUSIC_WIN_ATREIDES, MUSIC_LOSE_ATREIDES, MUSIC_MENTAT_ATREIDES,
        "nattr.voc"},
    {"Ordos",     128, 10,  1, 176, 300, 10,
        'O', PALACE_SABOTEUR,
        MUSIC_WIN_ORDOS, MUSIC_LOSE_ORDOS, MUSIC_MENTAT_ORDOS,
        "nordo.voc"},
    {"Fremen",     10,  0,  0, 192, 300,  0,
        'O', PALACE_FREMEN,
        MUSIC_WIN_ORDOS, MUSIC_LOSE_ORDOS, NONE, "afremen.voc"},
    {"Sardaukar",  10,  0,  0, 208, 600,  0,
        'H', PALACE_MISSILE,
        MUSIC_WIN_HARKONNEN, MUSIC_LOSE_HARKONNEN, NONE, "asard.voc"},
    {"Mercenary",   0,  0,  0, 224, 300,  0,
        'M', PALACE_SABOTEUR,
        MUSIC_WIN_ATREIDES, MUSIC_LOSE_ATREIDES, NONE, "amerc.voc"}
};
/* clang-format on */

/* [DS:3448] game clock when the mission began */
long scenario_start_ticks = 0;

/* [DS:344C] the mission number in the name of the scenario file */
int scenario_number = 0;

/* [DS:344E] goes up with each mission won */
int campaign_level = 0;

/* [DS:3450] credits of the player at the start of a mission: kept even
 * without storage, until the storage exceeds it */
int credit_start_limit = 0;

/* [DS:3452] the number the credit counter shows, -1 none yet */
int credit_visible = 0;

/* [DS:3454] DEFECT: compared with the game clock to end a mission, but
 * nothing writes it; original-defects-notes.txt. */
long scenario_timeout = 0;

/* [DS:3458] above 0 while objects are created or loaded: placement
 * tests and their effects are left out, and the searches of the pools
 * give what is off the map as well */
int checks_suspended = 0;

/* [DS:345A] for the main loop: 1 start the mission, 2 choose a house
 * anew first */
int scenario_request = SCENARIO_REQUEST_NONE;

/* [DS:345C] no power update before this tick */
long tick_power_hold = 0;

/* [DS:3460] the message bar is to be painted again */
int message_bar_redraw = 1;

Text message_text = 0;          /* [DS:3462] the loaded file MESSAGE */
Text text_resource = 0;         /* [DS:3466] the loaded text file */
char far *icon_memory_next = 0; /* [DS:346A] free memory of slot 5 */
long icon_memory_left = 0;      /* [DS:346E] and its size */

/* [DS:3472] room for a copy of the screen while the menu is open; no
 * writer is known, so it stays null and the copy is not made */
void far *menu_backing = 0;

/* [DS:3476] the sample being played; also borrowed for the texts of the
 * mentat and for scenario files */
void far *audio_voice_buffer = 0;

long audio_voice_capacity = 0; /* [DS:347A] and the size of it */

/* [DS:347E] type of the structure to be placed, -1 none */
int placement_type = NONE;

Structure far *placement_structure = 0; /* [DS:3480] and the structure */

/* v1.07: two new variables, [DS:334C] and [DS:334E] there. */

/* index of the structure to be placed, -1 none: load_info takes it from
 * the saved game, finish_load makes placement_structure from it */
int placement_index = NONE;

/* index of the structure that asked last for a delivery (starport), -1
 * none; in the saved game */
int starport_index = NONE;

/* [DS:3484] structure_site at the cursor: 0 no room, below 0 allowed
 * at a loss, above 0 good */
int placement_result = 1;

int unused_3486 = 1; /* [DS:3486] no reader in the program */

/* [DS:3488] selected tile to return to after a target or a site was
 * picked */
int selection_saved_tile = 0;

/* [DS:348A] unit that waits for the target of an order */
Unit far *order_unit = 0;

int order_action = NONE; /* [DS:348E] and the order, ACTION_... */
int game_running = 1;    /* [DS:3490] 0 ends the main loop */

/* [DS:3492] the missile of a palace before it is launched */
Unit far *missile_unit = 0;

int missile_countdown = 0; /* [DS:3496] counts to its launch */
int game_speed = 2;        /* [DS:3498] 0..4, 2 normal */

/* The three script programs, loaded from their .EMC files. */
ScriptImage unit_script = {0};  /* [DS:349A] */
ScriptImage build_script = {0}; /* [DS:34B0] */
ScriptImage team_script = {0};  /* [DS:34C6] */

/* [DS:34DC] a unit on the screen may run 5 * this + 1 script steps in
 * one turn */
int script_speed = 10;

int unused_34de = 0;           /* [DS:34DE] no reader in the program */
int script_steps_left = 0; /* [DS:34E0] of the unit in turn */

/* [DS:34E2] house of the object being updated */
House far *house_current = 0;

/* [DS:34E6] unit or structure whose script runs */
Object far *script_object = 0;

/* [DS:34EA] 256 bytes: a heading rounded to 8 steps (low nibble) and
 * to 16 (high nibble) */
unsigned char far *facing_table = 0;

Stamp far *image_stamp_records = 0; /* [DS:34EE] the running stamps */
Explosion far *effect_records = 0;  /* [DS:34F2] the running explosions */

/* [DS:34F6] Half the size of an area, as a position (x and y the
 * same), by the size in pixels less 1 (0..32; the walk uses 15..31; the
 * last entry is for 48 pixels). The area walk of map.c subtracts an entry
 * from a position. */
#define HALF(n) ((Position)(8 * (n)) << 16 | 8 * (n))
/* clang-format off */
Position tile_half_span[33] = {
    HALF(1), HALF(2), HALF(3), HALF(4), HALF(5), HALF(6),
    HALF(7), HALF(8), HALF(9), HALF(10), HALF(11), HALF(12),
    HALF(13), HALF(14), HALF(15), HALF(16), HALF(17), HALF(18),
    HALF(19), HALF(20), HALF(21), HALF(22), HALF(23), HALF(24),
    HALF(25), HALF(26), HALF(27), HALF(28), HALF(29), HALF(30),
    HALF(31), HALF(32), HALF(48)
};
/* clang-format on */

/* Set when something on the map has changed and the map view has to draw
 * that layer again; the drawing clears them. */
int tile_updates = 0;       /* [DS:357A] tiles: how many */
int map_worm_updates = 0;   /* [DS:357C] sandworms: nothing sets it, and
                             * they are drawn every time */
int map_ground_updates = 0; /* [DS:357E] units on the ground */
int map_air_updates = 0;    /* [DS:3580] units in the air */

Tile far *map_records = 0;      /* [DS:3582] the map, MAP_TILES tiles */
unsigned far *stamp_images = 0; /* [DS:3586] the file ICON.MAP */

/* The image numbers from here to wall_image are taken from ICON.MAP at
 * start-up. */

/* [DS:358A] overlay of a veiled tile; the 15 below it are the edges of
 * the fog */
int fog_image = 0;

int bloom_image = 0; /* [DS:358C] ground of a spice bloom */

/* [DS:358E] the first ground image of the landscape */
int terrain_image = 0;

int slab_image = 0; /* [DS:3590] a concrete slab */
int wall_image = 0; /* [DS:3592] the first wall image */

/* [DS:3594] tile at the top left of the map view */
int view_origin = 0;

int view_wanted = 0;          /* [DS:3596] and the one to scroll to */
int selection_shown_tile = 0; /* [DS:3598] tile of the frame shown */
int selected_tile = 0;        /* [DS:359A] */
int selection_columns = 1;    /* [DS:359C] size of the frame */
int selection_rows = 1;       /* [DS:359E] in tiles */

/* [DS:35A0] not 0: draw the frame again */
int selection_frame_redraw = 0;

Unit far *selected_unit = 0; /* [DS:35A2] */
int ui_mode = UI_MODE_OFF;             /* [DS:35A6] UI_MODE_... */

/* [DS:35A8] the main loop changes to it */
int ui_mode_wanted = 0;

int view_redraw_all = 1; /* [DS:35AA] draw the whole map view */

/* [DS:35AC] let the next new view appear in shuffled pieces */
int map_shuffle = 1;

/* clang-format off */
Meter ui_meters[1] = {              /* [DS:35AE] */
/*   x, y, width, height, bevel, vertical, value, limit,
 *       normal, low, critical colour */
    {293, 52, 24, 7, 1, 0, 0, 0, 4, 5, 8}
};
/* clang-format on */

void far *text_font1 = 0;           /* [DS:35C4] the font NEW6P.FNT */
void far *text_font2 = 0;           /* [DS:35C8] the default font */
int cursor_shape = NONE;            /* [DS:35CC] mouse pointer in use */
int cursor_map_shape = 0;           /* [DS:35CE] the one over the map */
int player_house = NONE;            /* [DS:35D0] HOUSE_..., -1 none */
House far *player_house_record = 0; /* [DS:35D2] */

/* [DS:35D6] The kinds of ground, in the order of LANDSCAPE_SAND and
 * the others (map.h). speed is by MOVEMENT_..., 255 is full speed. A
 * color of -1 means the colour of the house that owns the tile. The
 * color and sprite of the two spice rows are set again at start-up
 * (initialize_game). The slab and the wall have the icon and the hint of
 * the structure types of that name (strudata.c). */

/* clang-format off */
Landscape landscapes[LANDSCAPE_TYPES] = {
/*   name_text, icon,
 *      {speed: foot, tracked, harvester, wheeled, air, slither},
 *      wobble, buildable, sand, slab, takes_spice, crater, color, sprite,
 *      hint_text */
    {STR_SAND, 107,                     /* sand */
        {112, 112, 112, 160, 255, 192},
        0, 0, 1, 0, NONE, 1, 88, 37, HINT_SAND},
    {STR_ROCK, 109,                     /* partial rock */
        {160, 112, 112,  64, 255,   0},
        1, 0, 0, 0, 0, 1, 28, 39, HINT_ROCK},
    {STR_DUNE, 108,                     /* dune */
        {112, 160, 160, 160, 255, 192},
        0, 0, 1, 0, NONE, 1, 92, 41, HINT_SAND_DUNES},
    {STR_DUNE, 108,                     /* partial dune */
        {112, 160, 160, 160, 255, 192},
        0, 0, 1, 0, NONE, 1, 89, 43, HINT_SAND_DUNES},
    {STR_ROCK, 109,                     /* rock */
        {112, 160, 160, 112, 255,   0},
        1, 1, 0, 1, 0, 2, 30, 45, HINT_ROCK},
    {STR_ROCK, 109,                     /* mostly rock */
        {160, 160, 160, 160, 255,   0},
        1, 1, 0, 1, 0, 2, 29, 47, HINT_ROCK},
    {STR_MOUNTAIN, 110,                 /* mountain */
        { 64,   0,   0,   0, 255,   0},
        1, 0, 0, 0, 0, 0, 12, 49, HINT_MOUNTAIN},
    {STR_MOUNTAIN, 110,                 /* partial mountain */
        { 64,   0,   0,   0, 255,   0},
        1, 0, 0, 0, 0, 0, 133, 51, HINT_MOUNTAIN},
    {STR_SPICE, 106,                    /* spice */
        {112, 160, 160, 160, 255, 192},
        0, 0, 1, 0, 25, 1, 88, 37, HINT_SPICE_FIELD},
    {STR_SPICE_BLOOM, 106,              /* thick spice */
        {112, 160, 160, 160, 255, 192},
        1, 0, 1, 0, 100, 1, 88, 37, HINT_SPICE_FIELD},
    {STR_CONCRETE, 65,                  /* concrete slab */
        {255, 255, 255, 255, 255,   0},
        0, 1, 0, 0, 0, 2, 133, 51, HINT_CONCRETE},
    {STR_WALL, 78,                      /* wall */
        {  0,   0,   0,   0, 255,   0},
        0, 0, 0, 0, 0, 0, NONE, 31, HINT_WALL},
    {STR_STRUCTURE, -1,                 /* structure */
        {  0,   0,   0,   0, 255,   0},
        0, 0, 0, 0, 0, 0, NONE, 31, 0},
    {STR_ROCK, 109,                     /* destroyed wall */
        {160, 160, 160, 160, 255,   0},
        1, 1, 0, 1, 0, 2, 29, 47, HINT_ROCK},
    {STR_PRE_SPICE_MOUND, 107,          /* spice bloom */
        {112, 112, 112, 160, 255, 192},
        0, 0, 1, 0, NONE, 1, 50, 57, HINT_SAND}
};
/* clang-format on */

/* The keywords of the scenario files (scenname.c). */
/* clang-format off */
Text movement_names[MOVEMENT_TYPES] = {     /* [DS:377A] by MOVEMENT_... */
    "Foot", "Tracked", "Harvester", "Wheeled", "Winged", "Slither"
};
Text team_action_names[TEAM_ACTIONS] = {    /* [DS:3792] by Team.action */
    "Normal", "Staging", "Flee", "Kamikaze", "Guard"
};

/* [DS:37A6] The playable part of the map, by Scenario.map_scale. */
MapBounds map_bounds[3] = {
/*   x, y, width, height */
    {1, 1, 62, 62}, {16, 16, 32, 32}, {21, 21, 21, 21}
};
/* clang-format on */

/* [DS:37BE] widgets of the game screen */
Widget far *player_ui_list = 0;

/* [DS:37C2] The orders offered for a unit of another house, except a
 * harvester. */
int other_orders[4] = {ACTION_HUNT, ACTION_AREA_GUARD, ACTION_AMBUSH,
                       ACTION_GUARD};

/* [DS:37CA] the palette of the game, which is animated */
unsigned char far *palette_active = 0;

unsigned char far *palette_black = 0; /* [DS:37CE] all black, to fade to */

/* [DS:37D2] each colour moved towards colour 12, used for shadows */
unsigned char far *remap_dark = 0;

/* [DS:37D6] each colour moved towards colour 15 */
unsigned char far *remap_light = 0;

/* [DS:37DA] house colours changed to those of the player */
unsigned char far *remap_house = 0;

/* [DS:37DE] work memory of the sprite drawing */
void far *sprite_scratch_block = 0;

/* [DS:37E2] set during the question about the manual: the eyes of the
 * mentat look down, not ahead */
int mentat_pose = 0;

/* The step tables by heading: 256 headings, 0 is up, 64 is right. The
 * values are the sine and the cosine of the heading, times 127. */

/* clang-format off */
/* [DS:37E4] x step by heading. */
signed char random_move_x_direction[256] = {
    0, 3, 6, 9, 12, 15, 18, 21, 24, 27, 30, 33,
    36, 39, 42, 45, 48, 51, 54, 57, 59, 62, 65, 67,
    70, 73, 75, 78, 80, 82, 85, 87, 89, 91, 94, 96,
    98, 100, 101, 103, 105, 107, 108, 110, 111, 113, 114, 116,
    117, 118, 119, 120, 121, 122, 123, 123, 124, 125, 125, 126,
    126, 126, 126, 126, 127, 126, 126, 126, 126, 126, 125, 125,
    124, 123, 123, 122, 121, 120, 119, 118, 117, 116, 114, 113,
    112, 110, 108, 107, 105, 103, 102, 100, 98, 96, 94, 91,
    89, 87, 85, 82, 80, 78, 75, 73, 70, 67, 65, 62,
    59, 57, 54, 51, 48, 45, 42, 39, 36, 33, 30, 27,
    24, 21, 18, 15, 12, 9, 6, 3, 0, -3, -6, -9,
    -12, -15, -18, -21, -24, -27, -30, -33, -36, -39, -42, -45,
    -48, -51, -54, -57, -59, -62, -65, -67, -70, -73, -75, -78,
    -80, -82, -85, -87, -89, -91, -94, -96, -98, -100, -102, -103,
    -105, -107, -108, -110, -111, -113, -114, -116, -117, -118, -119, -120,
    -121, -122, -123, -123, -124, -125, -125, -126, -126, -126, -126, -126,
    -126, -126, -126, -126, -126, -126, -125, -125, -124, -123, -123, -122,
    -121, -120, -119, -118, -117, -116, -114, -113, -112, -110, -108, -107,
    -105, -103, -102, -100, -98, -96, -94, -91, -89, -87, -85, -82,
    -80, -78, -75, -73, -70, -67, -65, -62, -59, -57, -54, -51,
    -48, -45, -42, -39, -36, -33, -30, -27, -24, -21, -18, -15,
    -12, -9, -6, -3,
};

/* [DS:38E4] y step by heading (positive is up on the map). */
signed char random_move_y_direction[256] = {
    127, 126, 126, 126, 126, 126, 125, 125, 124, 123, 123, 122,
    121, 120, 119, 118, 117, 116, 114, 113, 112, 110, 108, 107,
    105, 103, 102, 100, 98, 96, 94, 91, 89, 87, 85, 82,
    80, 78, 75, 73, 70, 67, 65, 62, 59, 57, 54, 51,
    48, 45, 42, 39, 36, 33, 30, 27, 24, 21, 18, 15,
    12, 9, 6, 3, 0, -3, -6, -9, -12, -15, -18, -21,
    -24, -27, -30, -33, -36, -39, -42, -45, -48, -51, -54, -57,
    -59, -62, -65, -67, -70, -73, -75, -78, -80, -82, -85, -87,
    -89, -91, -94, -96, -98, -100, -102, -103, -105, -107, -108, -110,
    -111, -113, -114, -116, -117, -118, -119, -120, -121, -122, -123, -123,
    -124, -125, -125, -126, -126, -126, -126, -126, -126, -126, -126, -126,
    -126, -126, -125, -125, -124, -123, -123, -122, -121, -120, -119, -118,
    -117, -116, -114, -113, -112, -110, -108, -107, -105, -103, -102, -100,
    -98, -96, -94, -91, -89, -87, -85, -82, -80, -78, -75, -73,
    -70, -67, -65, -62, -59, -57, -54, -51, -48, -45, -42, -39,
    -36, -33, -30, -27, -24, -21, -18, -15, -12, -9, -6, -3,
    0, 3, 6, 9, 12, 15, 18, 21, 24, 27, 30, 33,
    36, 39, 42, 45, 48, 51, 54, 57, 59, 62, 65, 67,
    70, 73, 75, 78, 80, 82, 85, 87, 89, 91, 94, 96,
    98, 100, 101, 103, 105, 107, 108, 110, 111, 113, 114, 116,
    117, 118, 119, 120, 121, 122, 123, 123, 124, 125, 125, 126,
    126, 126, 126, 126,
};
/* clang-format on */

int unused_39e4 = NONE; /* [DS:39E4] no reader in the program */

/* [DS:39E6] name of the music file that is loaded */
const char far *audio_current_bank = 0;

/* [DS:39EA] 1 an enemy was reported and battle music is due, -1 it has
 * just been started */
int audio_alert_state = 0;

/* [DS:39EC] the voice samples held in memory, by voice file number. */
void far *audio_voice_cached[VOICE_FILES] = {0};
int audio_voice_priority = 0; /* [DS:3BFC] of the voice playing */

/* [DS:3BFE] The screen windows, by window number (window_select). x
 * and width count 8 pixels. The rows without a name are not used. */

/* clang-format off */
Window screen_windows[21] = {
/*   x, y, width, height, ink, paper, cursor_x, cursor_row */
    { 0,   0, 40, 200,  15,  12, 0, 0}, /*  0, the whole screen */
    { 1,  75, 29,  70,  15,  15, 0, 0}, /*  1, message box */
    { 0,  40, 30, 160,  15,  20, 0, 0}, /*  2, map view */
    {32, 136,  8,  64,  15,  12, 0, 0}, /*  3, minimap */
    {32,  44,  8,   9,  29, 116, 0, 0}, /*  4, credit counter */
    {32,   4,  8,   9,  29, 116, 0, 0}, /*  5 */
    {32,  42,  8,  82,  15,  20, 0, 0}, /*  6, side panel */
    { 1,  21, 38,  14,  12, 116, 0, 0}, /*  7, message bar */
    {16,  48, 23, 112,  15, 233, 0, 0}, /*  8, mentat screen */
    { 2, 176, 36,  11,  15,  20, 0, 0}, /*  9, input box of the mentat */
    { 0,  40, 40, 160,  29,  20, 0, 0}, /* 10 */
    {16,  48, 23, 112,  29,  20, 0, 0}, /* 11 */
    { 9,  80, 22, 112,  29, 116, 0, 0}, /* 12 */
    {12, 140, 16,  42, 236, 233, 0, 0}, /* 13, start menu */
    { 2,  89, 36,  60,   0,   0, 0, 0}, /* 14, menu: a name */
    { 4, 110, 32,  12, 232, 235, 0, 0}, /* 15, typing a name */
    { 5,  48, 30, 134,   0,   0, 0, 0}, /* 16, menu and options */
    { 3,  36, 36, 148,   0,   0, 0, 0}, /* 17, menu: saved games */
    { 2,  72, 36,  52,   0,   0, 0, 0}, /* 18, menu: confirm */
    { 0,   0,  0,   0,   0,   0, 0, 0}, /* 19, set at run time for boxes */
    { 2,  24, 36, 152,  12,  12, 0, 0}  /* 20, the credits */
};

MenuList menu_lists[1] = {          /* [DS:3D4E] the start menu */
/*   x, y, columns, rows, selected, ink, active_ink, unused_0e */
    {1, 6, 12, 3, 0, 15, 6, 0}
};

/* [DS:3D5E] music, sound, speed, hints, scroll: the settings, replaced
 * by the file OPTIONS.CFG. */
Options game_options = {1, 1, 2, 1, 0};

/* clang-format on */

/* The buttons of the game screen that take input, by input mode: a count
 * followed by the widget numbers.
 * EXACT: an array without a length opens a far segment of its own, one
 * with a length continues the segment before it. */
/* clang-format off */
unsigned char far widgets_map[] = {                     /* [2D07:0000] */
    9, 45, 2, 1, 44, 43, 42, 41, 40, 39
};
unsigned char far widgets_editor[] = {                  /* [2D08:0000] */
    12, 1, 2, 12, 13, 14, 15, 16, 17, 26, 27, 28, 29
};
unsigned char far widgets_victory[] = {                 /* [2D09:0000] */
    13, 1, 2, 18, 20, 19, 21, 22, 23, 24, 25, 26, 27, 28
};

/* [2D09:000E] What the screen shows in each input mode (uimode.c), by
 * UI_MODE_ number. The widgets of the row UI_MODE_OFF are not used: for
 * that mode uimode.c leaves the widgets in the state they had. */
ScreenState far screen_states[8] = {
/*   widgets, leave_fade, enter_fade, window, always_apply */
    {widgets_map, 1, 0, 0, 0},      /* UI_MODE_OFF */
    {widgets_map, 0, 1, 0, 0},      /* UI_MODE_TARGET */
    {widgets_map, 0, 1, 0, 0},      /* UI_MODE_PLACE */
    {widgets_map, 0, 1, 0, 0},      /* UI_MODE_UNIT */
    {widgets_map, 0, 1, 0, 0},      /* UI_MODE_IDLE */
    {widgets_editor, 1, 1, 2, 0},   /* UI_MODE_EDITOR */
    {widgets_victory, 1, 1, 2, 0},  /* UI_MODE_VICTORY */
    {widgets_map, 1, 0, 0, 0}       /* UI_MODE_INTRO */
};

/* [2D09:006E] The unit actions, in the order of ACTION_ATTACK and the
 * others. start: 0 after the current step, 1 at once. mode: the input
 * mode of the order button; UI_MODE_TARGET asks for a target first.
 * voice: the sample a foot unit answers with (widggame.c).
 * ORIGINAL: the text of the stop order is the second "Stop" of the
 * table of strings, 37. The first, 8, stands in the run of the order
 * names 1 to 12; no table or call of the program files names it. */
ActionType far action_types[ACTION_TYPES] = {
/*   text, name, start, mode, voice */
    {STR_ATTACK,     "Attack",     0, UI_MODE_TARGET, VOC_OVEROUT},
    {STR_MOVE,       "Move",       0, UI_MODE_TARGET, VOC_MOVEOUT},
    {STR_RETREAT,    "Retreat",    0, UI_MODE_UNIT,   VOC_OVEROUT},
    {STR_GUARD,      "Guard",      0, UI_MODE_UNIT,   VOC_OVEROUT},
    {STR_AREA_GUARD, "Area Guard", 0, UI_MODE_UNIT,   VOC_REPORT3},
    {STR_HARVEST,    "Harvest",    0, UI_MODE_TARGET, VOC_REPORT3},
    {STR_RETURN,     "Return",     0, UI_MODE_UNIT,   VOC_OVEROUT},
    {STR_STOP_2,     "Stop",       0, UI_MODE_UNIT,   VOC_OVEROUT},
    {STR_AMBUSH,     "Ambush",     0, UI_MODE_UNIT,   VOC_REPORT3},
    {STR_SABOTAGE,   "Sabotage",   0, UI_MODE_UNIT,   VOC_REPORT3},
    {STR_DIE,        "Die",        1, UI_MODE_UNIT,   NONE},
    {STR_HUNT,       "Hunt",       0, UI_MODE_UNIT,   VOC_REPORT3},
    {STR_DEPLOY,     "Deploy",     0, UI_MODE_UNIT,   VOC_REPORT3},
    {STR_DESTRUCT,   "Destruct",   1, UI_MODE_UNIT,   VOC_REPORT3}
};

/* [2D1B:0000] The files the game knows by a row. A file that is not
 * listed can be opened as well (OPTIONS.CFG, SAVEFAME.DAT). Sizes are
 * given only for the archives; buffers and positions are filled in at
 * run time. A packed file names the archive that holds it. A row with an
 * empty name ends the table. ORIGINAL: AATTACK.VOC stands twice. */
FileEntry far file_catalogue[] = {
/*   name, size, buffer, position, archive, unused_11, flags */
    {"DUNE.PAK", 439833, 0, 0, 0, 0, ENTRY_HELD},
    {"MENTAT.PAK", 573794, 0, 0, 0, 0, ENTRY_HELD},
    {"INTRO.PAK", 1154074, 0, 0, 0, 0, ENTRY_HELD},
    {"SOUND.PAK", 1201761, 0, 0, 0, 0, ENTRY_HELD},
    {"VOC.PAK", 427826, 0, 0, 0, 0, 0},
    {"SCENARIO.PAK", 226797, 0, 0, 0, 0, ENTRY_HELD},
    {"FINALE.PAK", 481314, 0, 0, 0, 0, 0},
    {"ENGLISH.PAK", 39066, 0, 0, 0, 0, ENTRY_HELD},
    {"INTROVOC.PAK", 983052, 0, 0, 0, 0, 0},
    {"HARK.PAK", 407953, 0, 0, 0, 0, 0},
    {"ATRE.PAK", 391782, 0, 0, 0, 0, 0},
    {"ORDOS.PAK", 444719, 0, 0, 0, 0, 0},
    {"MERC.PAK", 100000, 0, 0, 0, 0, 0},
    {"GERMAN.PAK", 50000, 0, 0, 0, 0, 0},
    {"FRENCH.PAK", 50000, 0, 0, 0, 0, 0},
    {"GRAYRMAP.TBL", 0, 0, 0, PAK_DUNE, 0, ENTRY_PACKED},
    {"CHOAM.CPS", 0, 0, 0, PAK_DUNE, 0, ENTRY_PACKED},
    {"WIN1.WSA", 0, 0, 0, PAK_DUNE, 0, ENTRY_PACKED},
    {"WIN2.WSA", 0, 0, 0, PAK_DUNE, 0, ENTRY_PACKED},
    {"MOUSE.SHP", 0, 0, 0, PAK_DUNE, 0, ENTRY_PACKED},
    {"BUILD.EMC", 0, 0, 0, PAK_DUNE, 0, ENTRY_PACKED},
    {"IBM.PAL", 0, 0, 0, PAK_DUNE, 0, ENTRY_PACKED},
    {"BENE.PAL", 0, 0, 0, PAK_DUNE, 0, ENTRY_PACKED},
    {"ICON.ICN", 0, 0, 0, PAK_DUNE, 0, ENTRY_PACKED},
    {"ICON.MAP", 0, 0, 0, PAK_DUNE, 0, ENTRY_PACKED},
    {"FAME.CPS", 0, 0, 0, PAK_DUNE, 0, ENTRY_PACKED},
    {"LOSTBILD.WSA", 0, 0, 0, PAK_DUNE, 0, ENTRY_PACKED},
    {"LOSTVEHC.WSA", 0, 0, 0, PAK_DUNE, 0, ENTRY_PACKED},
    {"MENTATM.CPS", 0, 0, 0, PAK_DUNE, 0, ENTRY_PACKED},
    {"MENTATA.CPS", 0, 0, 0, PAK_DUNE, 0, ENTRY_PACKED},
    {"MENTATH.CPS", 0, 0, 0, PAK_DUNE, 0, ENTRY_PACKED},
    {"MENTATO.CPS", 0, 0, 0, PAK_DUNE, 0, ENTRY_PACKED},
    {"MENSHPM.SHP", 0, 0, 0, PAK_DUNE, 0, ENTRY_PACKED},
    {"MENSHPA.SHP", 0, 0, 0, PAK_DUNE, 0, ENTRY_PACKED},
    {"MENSHPH.SHP", 0, 0, 0, PAK_DUNE, 0, ENTRY_PACKED},
    {"MENSHPO.SHP", 0, 0, 0, PAK_DUNE, 0, ENTRY_PACKED},
    {"NEW10P.FNT", 0, 0, 0, PAK_DUNE, 0, ENTRY_PACKED},
    {"NEW6P.FNT", 0, 0, 0, PAK_DUNE, 0, ENTRY_PACKED},
    {"NEW8P.FNT", 0, 0, 0, PAK_DUNE, 0, ENTRY_PACKED},
    {"SCREEN.CPS", 0, 0, 0, PAK_DUNE, 0, ENTRY_PACKED},
    {"STATIC.WSA", 0, 0, 0, PAK_DUNE, 0, ENTRY_PACKED},
    {"STD3P.FNT", 0, 0, 0, PAK_DUNE, 0, ENTRY_PACKED},
    {"TEAM.EMC", 0, 0, 0, PAK_DUNE, 0, ENTRY_PACKED},
    {"UNIT.EMC", 0, 0, 0, PAK_DUNE, 0, ENTRY_PACKED},
    {"SHAPES.SHP", 0, 0, 0, PAK_DUNE, 0, ENTRY_PACKED},
    {"UNITS.SHP", 0, 0, 0, PAK_DUNE, 0, ENTRY_PACKED},
    {"UNITS1.SHP", 0, 0, 0, PAK_DUNE, 0, ENTRY_PACKED},
    {"UNITS2.SHP", 0, 0, 0, PAK_DUNE, 0, ENTRY_PACKED},
    {"PIECES.SHP", 0, 0, 0, PAK_DUNE, 0, ENTRY_PACKED},
    {"ARROWS.SHP", 0, 0, 0, PAK_DUNE, 0, ENTRY_PACKED},
    {"DUNEMAP.CPS", 0, 0, 0, PAK_DUNE, 0, ENTRY_PACKED},
    {"MAPMACH.CPS", 0, 0, 0, PAK_DUNE, 0, ENTRY_PACKED},
    {"DUNERGN.CPS", 0, 0, 0, PAK_DUNE, 0, ENTRY_PACKED},
    {"RGNCLK.CPS", 0, 0, 0, PAK_DUNE, 0, ENTRY_PACKED},
    {"PLANET.CPS", 0, 0, 0, PAK_DUNE, 0, ENTRY_PACKED},
    {"INTRO.FNT", 0, 0, 0, PAK_INTRO, 0, ENTRY_PACKED},
    {"INTRO.PAL", 0, 0, 0, PAK_INTRO, 0, ENTRY_PACKED},
    {"INTRO1.WSA", 0, 0, 0, PAK_INTRO, 0, ENTRY_PACKED},
    {"INTRO10.WSA", 0, 0, 0, PAK_INTRO, 0, ENTRY_PACKED},
    {"INTRO11.WSA", 0, 0, 0, PAK_INTRO, 0, ENTRY_PACKED},
    {"INTRO2.WSA", 0, 0, 0, PAK_INTRO, 0, ENTRY_PACKED},
    {"INTRO3.WSA", 0, 0, 0, PAK_INTRO, 0, ENTRY_PACKED},
    {"INTRO4.WSA", 0, 0, 0, PAK_INTRO, 0, ENTRY_PACKED},
    {"INTRO5.WSA", 0, 0, 0, PAK_INTRO, 0, ENTRY_PACKED},
    {"INTRO6.WSA", 0, 0, 0, PAK_INTRO, 0, ENTRY_PACKED},
    {"INTRO7A.WSA", 0, 0, 0, PAK_INTRO, 0, ENTRY_PACKED},
    {"INTRO7B.WSA", 0, 0, 0, PAK_INTRO, 0, ENTRY_PACKED},
    {"INTRO8a.WSA", 0, 0, 0, PAK_INTRO, 0, ENTRY_PACKED},
    {"INTRO8b.WSA", 0, 0, 0, PAK_INTRO, 0, ENTRY_PACKED},
    {"INTRO8c.WSA", 0, 0, 0, PAK_INTRO, 0, ENTRY_PACKED},
    {"INTRO9.WSA", 0, 0, 0, PAK_INTRO, 0, ENTRY_PACKED},
    {"VIRGIN.CPS", 0, 0, 0, PAK_INTRO, 0, ENTRY_PACKED},
    {"WESTWOOD.WSA", 0, 0, 0, PAK_INTRO, 0, ENTRY_PACKED},
    {"WESTWOOD.PAL", 0, 0, 0, PAK_INTRO, 0, ENTRY_PACKED},
    {"SARDUKAR.WSA", 0, 0, 0, PAK_MENTAT, 0, ENTRY_PACKED},
    {"4SLAB.WSA", 0, 0, 0, PAK_MENTAT, 0, ENTRY_PACKED},
    {"BARRAC.WSA", 0, 0, 0, PAK_MENTAT, 0, ENTRY_PACKED},
    {"CARRYALL.WSA", 0, 0, 0, PAK_MENTAT, 0, ENTRY_PACKED},
    {"CONSTRUC.WSA", 0, 0, 0, PAK_MENTAT, 0, ENTRY_PACKED},
    {"FARTR.WSA", 0, 0, 0, PAK_MENTAT, 0, ENTRY_PACKED},
    {"FHARK.WSA", 0, 0, 0, PAK_MENTAT, 0, ENTRY_PACKED},
    {"FORDOS.WSA", 0, 0, 0, PAK_MENTAT, 0, ENTRY_PACKED},
    {"FREMEN.WSA", 0, 0, 0, PAK_MENTAT, 0, ENTRY_PACKED},
    {"FRIGATE.WSA", 0, 0, 0, PAK_MENTAT, 0, ENTRY_PACKED},
    {"GOLD-BB.WSA", 0, 0, 0, PAK_MENTAT, 0, ENTRY_PACKED},
    {"HARKTANK.WSA", 0, 0, 0, PAK_MENTAT, 0, ENTRY_PACKED},
    {"HARVEST.WSA", 0, 0, 0, PAK_MENTAT, 0, ENTRY_PACKED},
    {"HEADQRTS.WSA", 0, 0, 0, PAK_MENTAT, 0, ENTRY_PACKED},
    {"HITCFTRY.WSA", 0, 0, 0, PAK_MENTAT, 0, ENTRY_PACKED},
    {"HTANK.WSA", 0, 0, 0, PAK_MENTAT, 0, ENTRY_PACKED},
    {"HVYFTRY.WSA", 0, 0, 0, PAK_MENTAT, 0, ENTRY_PACKED},
    {"HYINFY.WSA", 0, 0, 0, PAK_MENTAT, 0, ENTRY_PACKED},
    {"INFANTRY.WSA", 0, 0, 0, PAK_MENTAT, 0, ENTRY_PACKED},
    {"IX.WSA", 0, 0, 0, PAK_MENTAT, 0, ENTRY_PACKED},
    {"LITEFTRY.WSA", 0, 0, 0, PAK_MENTAT, 0, ENTRY_PACKED},
    {"LTANK.WSA", 0, 0, 0, PAK_MENTAT, 0, ENTRY_PACKED},
    {"MCV.WSA", 0, 0, 0, PAK_MENTAT, 0, ENTRY_PACKED},
    {"ORDRTANK.WSA", 0, 0, 0, PAK_MENTAT, 0, ENTRY_PACKED},
    {"ORNI.WSA", 0, 0, 0, PAK_MENTAT, 0, ENTRY_PACKED},
    {"OTRIKE.WSA", 0, 0, 0, PAK_MENTAT, 0, ENTRY_PACKED},
    {"PALACE.WSA", 0, 0, 0, PAK_MENTAT, 0, ENTRY_PACKED},
    {"QUAD.WSA", 0, 0, 0, PAK_MENTAT, 0, ENTRY_PACKED},
    {"REFINERY.WSA", 0, 0, 0, PAK_MENTAT, 0, ENTRY_PACKED},
    {"REPAIR.WSA", 0, 0, 0, PAK_MENTAT, 0, ENTRY_PACKED},
    {"RTANK.WSA", 0, 0, 0, PAK_MENTAT, 0, ENTRY_PACKED},
    {"SABOTURE.WSA", 0, 0, 0, PAK_MENTAT, 0, ENTRY_PACKED},
    {"SLAB.WSA", 0, 0, 0, PAK_MENTAT, 0, ENTRY_PACKED},
    {"STANK.WSA", 0, 0, 0, PAK_MENTAT, 0, ENTRY_PACKED},
    {"STARPORT.WSA", 0, 0, 0, PAK_MENTAT, 0, ENTRY_PACKED},
    {"STORAGE.WSA", 0, 0, 0, PAK_MENTAT, 0, ENTRY_PACKED},
    {"TRIKE.WSA", 0, 0, 0, PAK_MENTAT, 0, ENTRY_PACKED},
    {"RTURRET.WSA", 0, 0, 0, PAK_MENTAT, 0, ENTRY_PACKED},
    {"TURRET.WSA", 0, 0, 0, PAK_MENTAT, 0, ENTRY_PACKED},
    {"WALL.WSA", 0, 0, 0, PAK_MENTAT, 0, ENTRY_PACKED},
    {"WINDTRAP.WSA", 0, 0, 0, PAK_MENTAT, 0, ENTRY_PACKED},
    {"WOR.WSA", 0, 0, 0, PAK_MENTAT, 0, ENTRY_PACKED},
    {"WORM.WSA", 0, 0, 0, PAK_MENTAT, 0, ENTRY_PACKED},
    {"algdig.adv", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"pasdig.adv", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"sbdig.adv", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"sbpdig.adv", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"tandy.adv", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"mt32mpu.adv", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"pcsound.drv", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"pcspkr.adv", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"alfx.drv", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE0.ADL", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE1.ADL", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE2.ADL", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE3.ADL", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE4.ADL", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE5.ADL", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE6.ADL", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE7.ADL", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE8.ADL", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE9.ADL", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE10.ADL", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE11.ADL", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE12.ADL", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE13.ADL", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE14.ADL", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE15.ADL", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE16.ADL", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE17.ADL", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE18.ADL", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE19.ADL", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE20.ADL", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNEINIT.XMI", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE0.XMI", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE1.XMI", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE2.XMI", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE3.XMI", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE4.XMI", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE5.XMI", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE6.XMI", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE7.XMI", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE8.XMI", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE9.XMI", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE10.XMI", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE11.XMI", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE12.XMI", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE13.XMI", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE14.XMI", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE15.XMI", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE16.XMI", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE17.XMI", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE18.XMI", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE19.XMI", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE20.XMI", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE0.C55", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE1.C55", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE2.C55", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE3.C55", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE4.C55", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE5.C55", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE6.C55", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE7.C55", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE8.C55", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE9.C55", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE10.C55", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE11.C55", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE12.C55", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE13.C55", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE14.C55", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE15.C55", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE16.C55", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE17.C55", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE18.C55", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE19.C55", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE20.C55", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE0.PCS", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE1.PCS", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE2.PCS", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE3.PCS", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE4.PCS", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE5.PCS", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE6.PCS", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE7.PCS", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE8.PCS", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE9.PCS", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE10.PCS", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE11.PCS", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE12.PCS", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE13.PCS", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE14.PCS", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE15.PCS", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE16.PCS", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE17.PCS", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE18.PCS", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE19.PCS", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE20.PCS", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE0.TAN", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE1.TAN", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE2.TAN", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE3.TAN", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE4.TAN", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE5.TAN", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE6.TAN", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE7.TAN", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE8.TAN", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE9.TAN", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE10.TAN", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE11.TAN", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE12.TAN", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE13.TAN", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE14.TAN", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE15.TAN", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE16.TAN", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE17.TAN", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE18.TAN", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE19.TAN", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"DUNE20.TAN", 0, 0, 0, PAK_SOUND, 0, ENTRY_PACKED},
    {"SQUISH2.VOC", 0, 0, 0, PAK_VOC, 0, ENTRY_PACKED},
    {"MISLTINP.VOC", 0, 0, 0, PAK_VOC, 0, ENTRY_PACKED},
    {"WORMET3P.VOC", 0, 0, 0, PAK_VOC, 0, ENTRY_PACKED},
    {"STATICP.VOC", 0, 0, 0, PAK_VOC, 0, ENTRY_PACKED},
    {"EXTINY.VOC", 0, 0, 0, PAK_VOC, 0, ENTRY_PACKED},
    {"DROPEQ2P.VOC", 0, 0, 0, PAK_VOC, 0, ENTRY_PACKED},
    {"BUTTON.VOC", 0, 0, 0, PAK_VOC, 0, ENTRY_PACKED},
    {"CRUMBLE.VOC", 0, 0, 0, PAK_VOC, 0, ENTRY_PACKED},
    {"EXCANNON.VOC", 0, 0, 0, PAK_VOC, 0, ENTRY_PACKED},
    {"EXDUD.VOC", 0, 0, 0, PAK_VOC, 0, ENTRY_PACKED},
    {"EXGAS.VOC", 0, 0, 0, PAK_VOC, 0, ENTRY_PACKED},
    {"EXLARGE.VOC", 0, 0, 0, PAK_VOC, 0, ENTRY_PACKED},
    {"EXMED.VOC", 0, 0, 0, PAK_VOC, 0, ENTRY_PACKED},
    {"EXSAND.VOC", 0, 0, 0, PAK_VOC, 0, ENTRY_PACKED},
    {"EXSMALL.VOC", 0, 0, 0, PAK_VOC, 0, ENTRY_PACKED},
    {"GUN.VOC", 0, 0, 0, PAK_VOC, 0, ENTRY_PACKED},
    {"GUNMULTI.VOC", 0, 0, 0, PAK_VOC, 0, ENTRY_PACKED},
    {"ROCKET.VOC", 0, 0, 0, PAK_VOC, 0, ENTRY_PACKED},
    {"VSCREAM1.VOC", 0, 0, 0, PAK_VOC, 0, ENTRY_PACKED},
    {"VSCREAM2.VOC", 0, 0, 0, PAK_VOC, 0, ENTRY_PACKED},
    {"VSCREAM3.VOC", 0, 0, 0, PAK_VOC, 0, ENTRY_PACKED},
    {"VSCREAM4.VOC", 0, 0, 0, PAK_VOC, 0, ENTRY_PACKED},
    {"VSCREAM5.VOC", 0, 0, 0, PAK_VOC, 0, ENTRY_PACKED},
    {"AFFIRM.VOC", 0, 0, 0, PAK_VOC, 0, ENTRY_PACKED},
    {"REPORT1.VOC", 0, 0, 0, PAK_VOC, 0, ENTRY_PACKED},
    {"REPORT2.VOC", 0, 0, 0, PAK_VOC, 0, ENTRY_PACKED},
    {"REPORT3.VOC", 0, 0, 0, PAK_VOC, 0, ENTRY_PACKED},
    {"OVEROUT.VOC", 0, 0, 0, PAK_VOC, 0, ENTRY_PACKED},
    {"MOVEOUT.VOC", 0, 0, 0, PAK_VOC, 0, ENTRY_PACKED},
    {"OK.VOC", 0, 0, 0, PAK_VOC, 0, ENTRY_PACKED},
    {"POPPA.VOC", 0, 0, 0, PAK_VOC, 0, ENTRY_PACKED},
    {"SANDBUG.VOC", 0, 0, 0, PAK_VOC, 0, ENTRY_PACKED},
    {"HATTACK.VOC", 0, 0, 0, PAK_HARK, 0, ENTRY_PACKED},
    {"HARRIVE.VOC", 0, 0, 0, PAK_HARK, 0, ENTRY_PACKED},
    {"HCONST.VOC", 0, 0, 0, PAK_HARK, 0, ENTRY_PACKED},
    {"HONE.VOC", 0, 0, 0, PAK_HARK, 0, ENTRY_PACKED},
    {"HTWO.VOC", 0, 0, 0, PAK_HARK, 0, ENTRY_PACKED},
    {"HTHREE.VOC", 0, 0, 0, PAK_HARK, 0, ENTRY_PACKED},
    {"HFOUR.VOC", 0, 0, 0, PAK_HARK, 0, ENTRY_PACKED},
    {"HFIVE.VOC", 0, 0, 0, PAK_HARK, 0, ENTRY_PACKED},
    {"HAPPRCH.VOC", 0, 0, 0, PAK_HARK, 0, ENTRY_PACKED},
    {"HENEMY.VOC", 0, 0, 0, PAK_HARK, 0, ENTRY_PACKED},
    {"HHARK.VOC", 0, 0, 0, PAK_HARK, 0, ENTRY_PACKED},
    {"HATRE.VOC", 0, 0, 0, PAK_HARK, 0, ENTRY_PACKED},
    {"HORDOS.VOC", 0, 0, 0, PAK_HARK, 0, ENTRY_PACKED},
    {"HFREMEN.VOC", 0, 0, 0, PAK_HARK, 0, ENTRY_PACKED},
    {"HSARD.VOC", 0, 0, 0, PAK_HARK, 0, ENTRY_PACKED},
    {"HMERC.VOC", 0, 0, 0, PAK_HARK, 0, ENTRY_PACKED},
    {"HUNIT.VOC", 0, 0, 0, PAK_HARK, 0, ENTRY_PACKED},
    {"HSTRUCT.VOC", 0, 0, 0, PAK_HARK, 0, ENTRY_PACKED},
    {"HBLOOM.VOC", 0, 0, 0, PAK_HARK, 0, ENTRY_PACKED},
    {"HDEPLOY.VOC", 0, 0, 0, PAK_HARK, 0, ENTRY_PACKED},
    {"HDESTROY.VOC", 0, 0, 0, PAK_HARK, 0, ENTRY_PACKED},
    {"HEAST.VOC", 0, 0, 0, PAK_HARK, 0, ENTRY_PACKED},
    {"HFRIGATE.VOC", 0, 0, 0, PAK_HARK, 0, ENTRY_PACKED},
    {"HLOCATED.VOC", 0, 0, 0, PAK_HARK, 0, ENTRY_PACKED},
    {"HLOSE.VOC", 0, 0, 0, PAK_HARK, 0, ENTRY_PACKED},
    {"HMISSILE.VOC", 0, 0, 0, PAK_HARK, 0, ENTRY_PACKED},
    {"HNORTH.VOC", 0, 0, 0, PAK_HARK, 0, ENTRY_PACKED},
    {"HRADAR.VOC", 0, 0, 0, PAK_HARK, 0, ENTRY_PACKED},
    {"HOFF.VOC", 0, 0, 0, PAK_HARK, 0, ENTRY_PACKED},
    {"HON.VOC", 0, 0, 0, PAK_HARK, 0, ENTRY_PACKED},
    {"HSABOT.VOC", 0, 0, 0, PAK_HARK, 0, ENTRY_PACKED},
    {"HSOUTH.VOC", 0, 0, 0, PAK_HARK, 0, ENTRY_PACKED},
    {"HWARNING.VOC", 0, 0, 0, PAK_HARK, 0, ENTRY_PACKED},
    {"HWEST.VOC", 0, 0, 0, PAK_HARK, 0, ENTRY_PACKED},
    {"HWIN.VOC", 0, 0, 0, PAK_HARK, 0, ENTRY_PACKED},
    {"HLAUNCH.VOC", 0, 0, 0, PAK_HARK, 0, ENTRY_PACKED},
    {"HVEHICLE.VOC", 0, 0, 0, PAK_HARK, 0, ENTRY_PACKED},
    {"HREPAIR.VOC", 0, 0, 0, PAK_HARK, 0, ENTRY_PACKED},
    {"HHARVEST.VOC", 0, 0, 0, PAK_HARK, 0, ENTRY_PACKED},
    {"HWORMY.VOC", 0, 0, 0, PAK_HARK, 0, ENTRY_PACKED},
    {"HCAPTURE.VOC", 0, 0, 0, PAK_HARK, 0, ENTRY_PACKED},
    {"AATTACK.VOC", 0, 0, 0, PAK_ATRE, 0, ENTRY_PACKED},
    {"AATTACK.VOC", 0, 0, 0, PAK_ATRE, 0, ENTRY_PACKED},
    {"AARRIVE.VOC", 0, 0, 0, PAK_ATRE, 0, ENTRY_PACKED},
    {"ACONST.VOC", 0, 0, 0, PAK_ATRE, 0, ENTRY_PACKED},
    {"AONE.VOC", 0, 0, 0, PAK_ATRE, 0, ENTRY_PACKED},
    {"ATWO.VOC", 0, 0, 0, PAK_ATRE, 0, ENTRY_PACKED},
    {"ATHREE.VOC", 0, 0, 0, PAK_ATRE, 0, ENTRY_PACKED},
    {"AFOUR.VOC", 0, 0, 0, PAK_ATRE, 0, ENTRY_PACKED},
    {"AFIVE.VOC", 0, 0, 0, PAK_ATRE, 0, ENTRY_PACKED},
    {"AAPPRCH.VOC", 0, 0, 0, PAK_ATRE, 0, ENTRY_PACKED},
    {"AENEMY.VOC", 0, 0, 0, PAK_ATRE, 0, ENTRY_PACKED},
    {"AHARK.VOC", 0, 0, 0, PAK_ATRE, 0, ENTRY_PACKED},
    {"AATRE.VOC", 0, 0, 0, PAK_ATRE, 0, ENTRY_PACKED},
    {"AORDOS.VOC", 0, 0, 0, PAK_ATRE, 0, ENTRY_PACKED},
    {"AFREMEN.VOC", 0, 0, 0, PAK_ATRE, 0, ENTRY_PACKED},
    {"ASARD.VOC", 0, 0, 0, PAK_ATRE, 0, ENTRY_PACKED},
    {"AMERC.VOC", 0, 0, 0, PAK_ATRE, 0, ENTRY_PACKED},
    {"AUNIT.VOC", 0, 0, 0, PAK_ATRE, 0, ENTRY_PACKED},
    {"ASTRUCT.VOC", 0, 0, 0, PAK_ATRE, 0, ENTRY_PACKED},
    {"ABLOOM.VOC", 0, 0, 0, PAK_ATRE, 0, ENTRY_PACKED},
    {"ADEPLOY.VOC", 0, 0, 0, PAK_ATRE, 0, ENTRY_PACKED},
    {"ADESTROY.VOC", 0, 0, 0, PAK_ATRE, 0, ENTRY_PACKED},
    {"AEAST.VOC", 0, 0, 0, PAK_ATRE, 0, ENTRY_PACKED},
    {"AFRIGATE.VOC", 0, 0, 0, PAK_ATRE, 0, ENTRY_PACKED},
    {"ALOCATED.VOC", 0, 0, 0, PAK_ATRE, 0, ENTRY_PACKED},
    {"ALOSE.VOC", 0, 0, 0, PAK_ATRE, 0, ENTRY_PACKED},
    {"AMISSILE.VOC", 0, 0, 0, PAK_ATRE, 0, ENTRY_PACKED},
    {"ANORTH.VOC", 0, 0, 0, PAK_ATRE, 0, ENTRY_PACKED},
    {"ARADAR.VOC", 0, 0, 0, PAK_ATRE, 0, ENTRY_PACKED},
    {"AOFF.VOC", 0, 0, 0, PAK_ATRE, 0, ENTRY_PACKED},
    {"AON.VOC", 0, 0, 0, PAK_ATRE, 0, ENTRY_PACKED},
    {"ASABOT.VOC", 0, 0, 0, PAK_ATRE, 0, ENTRY_PACKED},
    {"ASOUTH.VOC", 0, 0, 0, PAK_ATRE, 0, ENTRY_PACKED},
    {"AWARNING.VOC", 0, 0, 0, PAK_ATRE, 0, ENTRY_PACKED},
    {"AWEST.VOC", 0, 0, 0, PAK_ATRE, 0, ENTRY_PACKED},
    {"AWIN.VOC", 0, 0, 0, PAK_ATRE, 0, ENTRY_PACKED},
    {"ALAUNCH.VOC", 0, 0, 0, PAK_ATRE, 0, ENTRY_PACKED},
    {"AVEHICLE.VOC", 0, 0, 0, PAK_ATRE, 0, ENTRY_PACKED},
    {"AREPAIR.VOC", 0, 0, 0, PAK_ATRE, 0, ENTRY_PACKED},
    {"AHARVEST.VOC", 0, 0, 0, PAK_ATRE, 0, ENTRY_PACKED},
    {"AWORMY.VOC", 0, 0, 0, PAK_ATRE, 0, ENTRY_PACKED},
    {"ACAPTURE.VOC", 0, 0, 0, PAK_ATRE, 0, ENTRY_PACKED},
    {"OATTACK.VOC", 0, 0, 0, PAK_ORDOS, 0, ENTRY_PACKED},
    {"OARRIVE.VOC", 0, 0, 0, PAK_ORDOS, 0, ENTRY_PACKED},
    {"OCONST.VOC", 0, 0, 0, PAK_ORDOS, 0, ENTRY_PACKED},
    {"OONE.VOC", 0, 0, 0, PAK_ORDOS, 0, ENTRY_PACKED},
    {"OTWO.VOC", 0, 0, 0, PAK_ORDOS, 0, ENTRY_PACKED},
    {"OTHREE.VOC", 0, 0, 0, PAK_ORDOS, 0, ENTRY_PACKED},
    {"OFOUR.VOC", 0, 0, 0, PAK_ORDOS, 0, ENTRY_PACKED},
    {"OFIVE.VOC", 0, 0, 0, PAK_ORDOS, 0, ENTRY_PACKED},
    {"OAPPRCH.VOC", 0, 0, 0, PAK_ORDOS, 0, ENTRY_PACKED},
    {"OENEMY.VOC", 0, 0, 0, PAK_ORDOS, 0, ENTRY_PACKED},
    {"OHARK.VOC", 0, 0, 0, PAK_ORDOS, 0, ENTRY_PACKED},
    {"OATRE.VOC", 0, 0, 0, PAK_ORDOS, 0, ENTRY_PACKED},
    {"OORDOS.VOC", 0, 0, 0, PAK_ORDOS, 0, ENTRY_PACKED},
    {"OFREMEN.VOC", 0, 0, 0, PAK_ORDOS, 0, ENTRY_PACKED},
    {"OSARD.VOC", 0, 0, 0, PAK_ORDOS, 0, ENTRY_PACKED},
    {"OMERC.VOC", 0, 0, 0, PAK_ORDOS, 0, ENTRY_PACKED},
    {"OUNIT.VOC", 0, 0, 0, PAK_ORDOS, 0, ENTRY_PACKED},
    {"OSTRUCT.VOC", 0, 0, 0, PAK_ORDOS, 0, ENTRY_PACKED},
    {"OBLOOM.VOC", 0, 0, 0, PAK_ORDOS, 0, ENTRY_PACKED},
    {"ODEPLOY.VOC", 0, 0, 0, PAK_ORDOS, 0, ENTRY_PACKED},
    {"ODESTROY.VOC", 0, 0, 0, PAK_ORDOS, 0, ENTRY_PACKED},
    {"OEAST.VOC", 0, 0, 0, PAK_ORDOS, 0, ENTRY_PACKED},
    {"OFRIGATE.VOC", 0, 0, 0, PAK_ORDOS, 0, ENTRY_PACKED},
    {"OLOCATED.VOC", 0, 0, 0, PAK_ORDOS, 0, ENTRY_PACKED},
    {"OLOSE.VOC", 0, 0, 0, PAK_ORDOS, 0, ENTRY_PACKED},
    {"OMISSILE.VOC", 0, 0, 0, PAK_ORDOS, 0, ENTRY_PACKED},
    {"ONORTH.VOC", 0, 0, 0, PAK_ORDOS, 0, ENTRY_PACKED},
    {"ORADAR.VOC", 0, 0, 0, PAK_ORDOS, 0, ENTRY_PACKED},
    {"OOFF.VOC", 0, 0, 0, PAK_ORDOS, 0, ENTRY_PACKED},
    {"OON.VOC", 0, 0, 0, PAK_ORDOS, 0, ENTRY_PACKED},
    {"OSABOT.VOC", 0, 0, 0, PAK_ORDOS, 0, ENTRY_PACKED},
    {"OSOUTH.VOC", 0, 0, 0, PAK_ORDOS, 0, ENTRY_PACKED},
    {"OWARNING.VOC", 0, 0, 0, PAK_ORDOS, 0, ENTRY_PACKED},
    {"OWEST.VOC", 0, 0, 0, PAK_ORDOS, 0, ENTRY_PACKED},
    {"OWIN.VOC", 0, 0, 0, PAK_ORDOS, 0, ENTRY_PACKED},
    {"OLAUNCH.VOC", 0, 0, 0, PAK_ORDOS, 0, ENTRY_PACKED},
    {"OVEHICLE.VOC", 0, 0, 0, PAK_ORDOS, 0, ENTRY_PACKED},
    {"OREPAIR.VOC", 0, 0, 0, PAK_ORDOS, 0, ENTRY_PACKED},
    {"OHARVEST.VOC", 0, 0, 0, PAK_ORDOS, 0, ENTRY_PACKED},
    {"OWORMY.VOC", 0, 0, 0, PAK_ORDOS, 0, ENTRY_PACKED},
    {"OCAPTURE.VOC", 0, 0, 0, PAK_ORDOS, 0, ENTRY_PACKED},
    {"MSELECT1.VOC", 0, 0, 0, PAK_MERC, 0, ENTRY_PACKED},
    {"MSELECT2.VOC", 0, 0, 0, PAK_MERC, 0, ENTRY_PACKED},
    {"MATRE.VOC", 0, 0, 0, PAK_MERC, 0, ENTRY_PACKED},
    {"MHARK.VOC", 0, 0, 0, PAK_MERC, 0, ENTRY_PACKED},
    {"MORDOS.VOC", 0, 0, 0, PAK_MERC, 0, ENTRY_PACKED},
    {"HOUSE.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"REGIONA.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"REGIONH.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"REGIONO.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENA001.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENA002.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENA003.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENA004.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENA005.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENA006.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENA007.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENA008.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENA009.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENA010.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENA011.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENA012.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENA013.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENA014.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENA015.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENA016.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENA017.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENA018.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENA019.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENA020.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENA021.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENA022.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENH001.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENH002.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENH003.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENH004.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENH005.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENH006.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENH007.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENH008.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENH009.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENH010.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENH011.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENH012.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENH013.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENH014.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENH015.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENH016.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENH017.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENH018.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENH019.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENH020.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENH021.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENH022.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENO001.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENO002.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENO003.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENO004.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENO005.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENO006.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENO007.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENO008.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENO009.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENO010.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENO011.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENO012.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENO013.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENO014.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENO015.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENO016.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENO017.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENO018.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENO019.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENO020.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENO021.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"SCENO022.INI", 0, 0, 0, PAK_SCENARIO, 0, ENTRY_PACKED},
    {"AFINALA.WSA", 0, 0, 0, PAK_FINALE, 0, ENTRY_PACKED},
    {"AFINALB.WSA", 0, 0, 0, PAK_FINALE, 0, ENTRY_PACKED},
    {"HFINALA.WSA", 0, 0, 0, PAK_FINALE, 0, ENTRY_PACKED},
    {"HFINALB.WSA", 0, 0, 0, PAK_FINALE, 0, ENTRY_PACKED},
    {"HFINALC.WSA", 0, 0, 0, PAK_FINALE, 0, ENTRY_PACKED},
    {"OFINALA.WSA", 0, 0, 0, PAK_FINALE, 0, ENTRY_PACKED},
    {"OFINALB.WSA", 0, 0, 0, PAK_FINALE, 0, ENTRY_PACKED},
    {"OFINALC.WSA", 0, 0, 0, PAK_FINALE, 0, ENTRY_PACKED},
    {"OFINALd.WSA", 0, 0, 0, PAK_FINALE, 0, ENTRY_PACKED},
    {"EFINALA.WSA", 0, 0, 0, PAK_FINALE, 0, ENTRY_PACKED},
    {"EFINALB.WSA", 0, 0, 0, PAK_FINALE, 0, ENTRY_PACKED},
    {"MEANWHIL.WSA", 0, 0, 0, PAK_FINALE, 0, ENTRY_PACKED},
    {"CREDIT1.SHP", 0, 0, 0, PAK_FINALE, 0, ENTRY_PACKED},
    {"CREDIT2.SHP", 0, 0, 0, PAK_FINALE, 0, ENTRY_PACKED},
    {"CREDIT3.SHP", 0, 0, 0, PAK_FINALE, 0, ENTRY_PACKED},
    {"CREDIT4.SHP", 0, 0, 0, PAK_FINALE, 0, ENTRY_PACKED},
    {"CREDIT5.SHP", 0, 0, 0, PAK_FINALE, 0, ENTRY_PACKED},
    {"CREDIT6.SHP", 0, 0, 0, PAK_FINALE, 0, ENTRY_PACKED},
    {"CREDIT7.SHP", 0, 0, 0, PAK_FINALE, 0, ENTRY_PACKED},
    {"CREDIT8.SHP", 0, 0, 0, PAK_FINALE, 0, ENTRY_PACKED},
    {"CREDIT9.SHP", 0, 0, 0, PAK_FINALE, 0, ENTRY_PACKED},
    {"CREDIT10.SHP", 0, 0, 0, PAK_FINALE, 0, ENTRY_PACKED},
    {"CREDIT11.SHP", 0, 0, 0, PAK_FINALE, 0, ENTRY_PACKED},
    {"CREDIT12.SHP", 0, 0, 0, PAK_FINALE, 0, ENTRY_PACKED},
    {"CREDIT13.SHP", 0, 0, 0, PAK_FINALE, 0, ENTRY_PACKED},
    {"CREDIT14.SHP", 0, 0, 0, PAK_FINALE, 0, ENTRY_PACKED},
    {"CREDIT15.SHP", 0, 0, 0, PAK_FINALE, 0, ENTRY_PACKED},
    {"BIGPLAN.CPS", 0, 0, 0, PAK_FINALE, 0, ENTRY_PACKED},
    {"MAPPLAN.CPS", 0, 0, 0, PAK_FINALE, 0, ENTRY_PACKED},
    {"DUNE.ENG", 0, 0, 0, PAK_ENGLISH, 0, ENTRY_PACKED},
    {"TEXTA.ENG", 0, 0, 0, PAK_ENGLISH, 0, ENTRY_PACKED},
    {"TEXTH.ENG", 0, 0, 0, PAK_ENGLISH, 0, ENTRY_PACKED},
    {"TEXTO.ENG", 0, 0, 0, PAK_ENGLISH, 0, ENTRY_PACKED},
    {"MENTATA.ENG", 0, 0, 0, PAK_ENGLISH, 0, ENTRY_PACKED},
    {"MENTATO.ENG", 0, 0, 0, PAK_ENGLISH, 0, ENTRY_PACKED},
    {"MENTATH.ENG", 0, 0, 0, PAK_ENGLISH, 0, ENTRY_PACKED},
    {"MESSAGE.ENG", 0, 0, 0, PAK_ENGLISH, 0, ENTRY_PACKED},
    {"PROTECT.ENG", 0, 0, 0, PAK_ENGLISH, 0, ENTRY_PACKED},
    {"INTRO.ENG", 0, 0, 0, PAK_ENGLISH, 0, ENTRY_PACKED},
    {"CREDITS.ENG", 0, 0, 0, PAK_ENGLISH, 0, ENTRY_PACKED},
    {"MENTAT.ENG", 0, 0, 0, PAK_ENGLISH, 0, ENTRY_PACKED},
    {"CHOAM.ENG", 0, 0, 0, PAK_ENGLISH, 0, ENTRY_PACKED},
    {"MISC.ENG", 0, 0, 0, PAK_ENGLISH, 0, ENTRY_PACKED},
    {"BTTN.ENG", 0, 0, 0, PAK_ENGLISH, 0, ENTRY_PACKED},
    {"AND.ENG", 0, 0, 0, PAK_ENGLISH, 0, ENTRY_PACKED},
    {"TITLE.ENG", 0, 0, 0, PAK_ENGLISH, 0, ENTRY_PACKED},
    {"HERALD.ENG", 0, 0, 0, PAK_ENGLISH, 0, ENTRY_PACKED},
    {"WIND2BP.VOC", 0, 0, 0, PAK_INTROVOC, 0, ENTRY_PACKED},
    {"ORNY2P.VOC", 0, 0, 0, PAK_INTROVOC, 0, ENTRY_PACKED},
    {"BRAKES2P.VOC", 0, 0, 0, PAK_INTROVOC, 0, ENTRY_PACKED},
    {"LANDINGL.VOC", 0, 0, 0, PAK_INTROVOC, 0, ENTRY_PACKED},
    {"GUNSHOT.VOC", 0, 0, 0, PAK_INTROVOC, 0, ENTRY_PACKED},
    {"GLASS.VOC", 0, 0, 0, PAK_INTROVOC, 0, ENTRY_PACKED},
    {"MISSLE8.VOC", 0, 0, 0, PAK_INTROVOC, 0, ENTRY_PACKED},
    {"BEDUP2LP.VOC", 0, 0, 0, PAK_INTROVOC, 0, ENTRY_PACKED},
    {"CLANK.VOC", 0, 0, 0, PAK_INTROVOC, 0, ENTRY_PACKED},
    {"BLOWUP1.VOC", 0, 0, 0, PAK_INTROVOC, 0, ENTRY_PACKED},
    {"BLOWUP2.VOC", 0, 0, 0, PAK_INTROVOC, 0, ENTRY_PACKED},
    {"BLASTER.VOC", 0, 0, 0, PAK_INTROVOC, 0, ENTRY_PACKED},
    {"GLASS6.VOC", 0, 0, 0, PAK_INTROVOC, 0, ENTRY_PACKED},
    {"LIZARD1.VOC", 0, 0, 0, PAK_INTROVOC, 0, ENTRY_PACKED},
    {"FLESH.VOC", 0, 0, 0, PAK_INTROVOC, 0, ENTRY_PACKED},
    {"CLICK.VOC", 0, 0, 0, PAK_INTROVOC, 0, ENTRY_PACKED},
    {"3HOUSES.VOC", 0, 0, 0, PAK_INTROVOC, 0, ENTRY_PACKED},
    {"ANDNOW.VOC", 0, 0, 0, PAK_INTROVOC, 0, ENTRY_PACKED},
    {"ARRIVED.VOC", 0, 0, 0, PAK_INTROVOC, 0, ENTRY_PACKED},
    {"BATTLE.VOC", 0, 0, 0, PAK_INTROVOC, 0, ENTRY_PACKED},
    {"BEGINS.VOC", 0, 0, 0, PAK_INTROVOC, 0, ENTRY_PACKED},
    {"BLDING.VOC", 0, 0, 0, PAK_INTROVOC, 0, ENTRY_PACKED},
    {"CONTROL2.VOC", 0, 0, 0, PAK_INTROVOC, 0, ENTRY_PACKED},
    {"CONTROL3.VOC", 0, 0, 0, PAK_INTROVOC, 0, ENTRY_PACKED},
    {"CONTROL4.VOC", 0, 0, 0, PAK_INTROVOC, 0, ENTRY_PACKED},
    {"CONTROLS.VOC", 0, 0, 0, PAK_INTROVOC, 0, ENTRY_PACKED},
    {"DUNE.VOC", 0, 0, 0, PAK_INTROVOC, 0, ENTRY_PACKED},
    {"DYNASTY.VOC", 0, 0, 0, PAK_INTROVOC, 0, ENTRY_PACKED},
    {"EACHHOME.VOC", 0, 0, 0, PAK_INTROVOC, 0, ENTRY_PACKED},
    {"EANDNO.VOC", 0, 0, 0, PAK_INTROVOC, 0, ENTRY_PACKED},
    {"ECONTROL.VOC", 0, 0, 0, PAK_INTROVOC, 0, ENTRY_PACKED},
    {"EHOUSE.VOC", 0, 0, 0, PAK_INTROVOC, 0, ENTRY_PACKED},
    {"EMPIRE.VOC", 0, 0, 0, PAK_INTROVOC, 0, ENTRY_PACKED},
    {"EPRODUCE.VOC", 0, 0, 0, PAK_INTROVOC, 0, ENTRY_PACKED},
    {"ERULES.VOC", 0, 0, 0, PAK_INTROVOC, 0, ENTRY_PACKED},
    {"ETERRIT.VOC", 0, 0, 0, PAK_INTROVOC, 0, ENTRY_PACKED},
    {"EMOST.VOC", 0, 0, 0, PAK_INTROVOC, 0, ENTRY_PACKED},
    {"ENOSET.VOC", 0, 0, 0, PAK_INTROVOC, 0, ENTRY_PACKED},
    {"EVIL.VOC", 0, 0, 0, PAK_INTROVOC, 0, ENTRY_PACKED},
    {"HARK.VOC", 0, 0, 0, PAK_INTROVOC, 0, ENTRY_PACKED},
    {"HOME.VOC", 0, 0, 0, PAK_INTROVOC, 0, ENTRY_PACKED},
    {"HOUSE2.VOC", 0, 0, 0, PAK_INTROVOC, 0, ENTRY_PACKED},
    {"INSID.VOC", 0, 0, 0, PAK_INTROVOC, 0, ENTRY_PACKED},
    {"KING.VOC", 0, 0, 0, PAK_INTROVOC, 0, ENTRY_PACKED},
    {"KNOWN.VOC", 0, 0, 0, PAK_INTROVOC, 0, ENTRY_PACKED},
    {"MELANGE.VOC", 0, 0, 0, PAK_INTROVOC, 0, ENTRY_PACKED},
    {"NOBLE.VOC", 0, 0, 0, PAK_INTROVOC, 0, ENTRY_PACKED},
    {"NOW.VOC", 0, 0, 0, PAK_INTROVOC, 0, ENTRY_PACKED},
    {"OFDUNE.VOC", 0, 0, 0, PAK_INTROVOC, 0, ENTRY_PACKED},
    {"ORD.VOC", 0, 0, 0, PAK_INTROVOC, 0, ENTRY_PACKED},
    {"PLANET.VOC", 0, 0, 0, PAK_INTROVOC, 0, ENTRY_PACKED},
    {"PREVAIL.VOC", 0, 0, 0, PAK_INTROVOC, 0, ENTRY_PACKED},
    {"PROPOSED.VOC", 0, 0, 0, PAK_INTROVOC, 0, ENTRY_PACKED},
    {"SANDLAND.VOC", 0, 0, 0, PAK_INTROVOC, 0, ENTRY_PACKED},
    {"SPICE.VOC", 0, 0, 0, PAK_INTROVOC, 0, ENTRY_PACKED},
    {"SPICE2.VOC", 0, 0, 0, PAK_INTROVOC, 0, ENTRY_PACKED},
    {"VAST.VOC", 0, 0, 0, PAK_INTROVOC, 0, ENTRY_PACKED},
    {"WHOEVER.VOC", 0, 0, 0, PAK_INTROVOC, 0, ENTRY_PACKED},
    {"YOUR.VOC", 0, 0, 0, PAK_INTROVOC, 0, ENTRY_PACKED},
    {"FILLER.VOC", 0, 0, 0, PAK_INTROVOC, 0, ENTRY_PACKED},
    {"DUNE.GER", 0, 0, 0, PAK_GERMAN, 0, ENTRY_PACKED},
    {"TEXTA.GER", 0, 0, 0, PAK_GERMAN, 0, ENTRY_PACKED},
    {"TEXTH.GER", 0, 0, 0, PAK_GERMAN, 0, ENTRY_PACKED},
    {"TEXTO.GER", 0, 0, 0, PAK_GERMAN, 0, ENTRY_PACKED},
    {"MENTATA.GER", 0, 0, 0, PAK_GERMAN, 0, ENTRY_PACKED},
    {"MENTATO.GER", 0, 0, 0, PAK_GERMAN, 0, ENTRY_PACKED},
    {"MENTATH.GER", 0, 0, 0, PAK_GERMAN, 0, ENTRY_PACKED},
    {"MESSAGE.GER", 0, 0, 0, PAK_GERMAN, 0, ENTRY_PACKED},
    {"PROTECT.GER", 0, 0, 0, PAK_GERMAN, 0, ENTRY_PACKED},
    {"INTRO.GER", 0, 0, 0, PAK_GERMAN, 0, ENTRY_PACKED},
    {"CREDITS.GER", 0, 0, 0, PAK_GERMAN, 0, ENTRY_PACKED},
    {"MENTAT.GER", 0, 0, 0, PAK_GERMAN, 0, ENTRY_PACKED},
    {"CHOAM.GER", 0, 0, 0, PAK_GERMAN, 0, ENTRY_PACKED},
    {"MISC.GER", 0, 0, 0, PAK_GERMAN, 0, ENTRY_PACKED},
    {"BTTN.GER", 0, 0, 0, PAK_GERMAN, 0, ENTRY_PACKED},
    {"AND.GER", 0, 0, 0, PAK_GERMAN, 0, ENTRY_PACKED},
    {"TITLE.GER", 0, 0, 0, PAK_GERMAN, 0, ENTRY_PACKED},
    {"HERALD.GER", 0, 0, 0, PAK_GERMAN, 0, ENTRY_PACKED},
    {"DUNE.FRE", 0, 0, 0, PAK_FRENCH, 0, ENTRY_PACKED},
    {"TEXTA.FRE", 0, 0, 0, PAK_FRENCH, 0, ENTRY_PACKED},
    {"TEXTH.FRE", 0, 0, 0, PAK_FRENCH, 0, ENTRY_PACKED},
    {"TEXTO.FRE", 0, 0, 0, PAK_FRENCH, 0, ENTRY_PACKED},
    {"MENTATA.FRE", 0, 0, 0, PAK_FRENCH, 0, ENTRY_PACKED},
    {"MENTATO.FRE", 0, 0, 0, PAK_FRENCH, 0, ENTRY_PACKED},
    {"MENTATH.FRE", 0, 0, 0, PAK_FRENCH, 0, ENTRY_PACKED},
    {"MESSAGE.FRE", 0, 0, 0, PAK_FRENCH, 0, ENTRY_PACKED},
    {"PROTECT.FRE", 0, 0, 0, PAK_FRENCH, 0, ENTRY_PACKED},
    {"INTRO.FRE", 0, 0, 0, PAK_FRENCH, 0, ENTRY_PACKED},
    {"CREDITS.FRE", 0, 0, 0, PAK_FRENCH, 0, ENTRY_PACKED},
    {"MENTAT.FRE", 0, 0, 0, PAK_FRENCH, 0, ENTRY_PACKED},
    {"CHOAM.FRE", 0, 0, 0, PAK_FRENCH, 0, ENTRY_PACKED},
    {"MISC.FRE", 0, 0, 0, PAK_FRENCH, 0, ENTRY_PACKED},
    {"BTTN.FRE", 0, 0, 0, PAK_FRENCH, 0, ENTRY_PACKED},
    {"AND.FRE", 0, 0, 0, PAK_FRENCH, 0, ENTRY_PACKED},
    {"TITLE.FRE", 0, 0, 0, PAK_FRENCH, 0, ENTRY_PACKED},
    {"HERALD.FRE", 0, 0, 0, PAK_FRENCH, 0, ENTRY_PACKED},
    {0}                                 /* ends the table */
};
/* clang-format on */

/* [2D1B:2A3B] The ground image of every tile as the map has it beneath
 * what was built or damaged there: the tile goes back to it. Bit 15
 * marks a tile whose ground changed after the map was made; a saved
 * game holds the tiles with the bit or with another ground. The array
 * is 64 words longer than the map; no use of those is known. */
unsigned far ground_images[64 * 65] = {0};
