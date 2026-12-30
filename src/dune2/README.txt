The program sources of DUNE2.EXE: a guided tour
===============================================

Read it once from top to bottom; after that sections 4 to 7 and the
table of section 10 serve to look things up.


1  What this folder is
----------------------
This folder holds the recovered source of DUNE2.EXE v1.0 (Westwood,
1992), a real-time strategy game for MS-DOS. Of the 109 C files,
Borland C++ 3.1 compiles 106 separately in the large model with
overlays. scenname.c includes the other three. There are also 30
assembly files for TASM and 35 headers in include/ (section 11).
The result equals the original in every byte. The program is the 139 files
of section 10, and link/dune2-link.json is the link plan. All names are assigned from what the code does; the original
names are not known.

The files lie in folders by what they are for:

  game/           the game itself: program flow, shared data, units,
                  structures, houses and teams, scripts, the map,
                  scenario and saved game files
  ui/             the game screen: side panel, widgets, menus, the
                  mentat, the strategic map, results
  scenes/         cut scenes, animations, pictures
  sound/          effects, voices, music, the sound drivers
  engine/video/   pages, drawing, sprites, the palette
  engine/text/    fonts, text, windows
  engine/files/   files, packed formats, configuration, disk errors
  engine/memory/  memory, extended memory, far pointers
  engine/input/   keyboard and mouse
  engine/time/    the clock, waits, random numbers
  include/        the headers
  link/           the link plan

The folders follow what a file is for, not where it is linked.
engine/ holds 58 of the 64 files of the engine library (rows 39 to
102) and two resident files, pagechg.asm and file.c; the other six
library files lie with what they serve: widggrey.c and stiprect.asm
in ui/, wsaframe.asm, delta.asm and shuffle.c in scenes/,
audiodrv.asm in sound/. Section 10 lists every file under its
folder; the rest of this text names a file without its folder
(unit.c). The folders are for the reader only.
The compiler does not see them: each file is compiled under its DOS
name (UNIT.C) from a folder of copies, and no file names another by
a path. So a file that includes another one lies beside it:
scenname.c with globals.c, globbss.c and widgdata.c, in game/. The
link plan names every file with its folder.

To build the program: make dune2-v1.0, in the root of the repository
(README.md there says what it needs). It compiles all files, makes the
library, links, and compares the checksum with that of the original.
The row of a file is in its head comment and in section 10.


2  From start to end
--------------------
The path through the files, with the routines to follow:

  main                        main.c
    config_read               config.c      DUNE.CFG
    startup_initialize        startup.c     the engine
    driver_initialize         sounddrv.c    sound drivers, the clock
    graphics_initialize       gfxinit.c     video mode, pages, font
    game_run                  gameloop.c
      initialize_game         gameinit.c    loading, main menu
        house_choose          mission.c
        mission_start_brief   mission.c     the first mission
      the loop                section 3
        scenario_end_check    level.c       won or lost, what follows
    game_cleanup              shutdown.c

Start. main checks the free memory and reads the configuration that
the setup program wrote. startup_initialize takes over the interrupt
of the overlay manager (overlay_interrupt, ovrint.c), installs the
handler for disk errors, and starts the pool in extended memory
(pool_initialize), the keyboard (input_initialize) and the files
(file_initialize). main accepts one kind of display, 320 by 200
pixels in 256 colours, and sets the sizes of the page buffers.

Loading and main menu. game_run loads the texts and calls
initialize_game, one long routine: palettes, the values of
PROFILE.INI (profile_load), fonts, the scripts of structures and
teams (script_file_load), sprites (sprite_files_load), the command
widgets (initialize_widgets), the memory of the map and the pools.
Then it runs the main menu, a loop around menu_poll (menulist.c). Its
items play the introduction (intro, titles.c), load a saved game
(menu_file_list, options.c), show the Hall of Fame (fame_open,
score.c) or leave the program. On "play" the player picks a house,
initialize_icons loads the map icons and the unit script, and
mission_start_brief starts mission 1.

A mission. mission_start (mission.c) calls reset_game, which empties
the pools and the map; scenario_load (scenload.c), which reads the
SCEN*.INI file and has map_generate (gameinit.c) make the ground from
the seed in it; and finish_load, which works out what follows from
the loaded state. brief_mission then shows the mentat with the
briefing. A saved game takes the same way through load_game, with
the chunk readers of loadgame.c in place of the scenario; save_game
writes one with savegame.c. The options button (menu_run, options.c)
can load and save, restart, begin again with another house, or quit:
restart and a new game reach the loop through the variable
scenario_request, quit clears game_running.

The end of a mission. scenario_end_check (level.c) asks now and then
whether the mission is over (scenario_ended) and how (scenario_won).
After a win come brief_win, the results (fame_results, score.c), a
cut scene (meanwhile_show, meanwhil.c; two levels have one) and the
strategic map (region_map_show, stratmap.c), which gives the number
of the next scenario. After two of the levels the questions about
the manual follow (mentat_manual_questions), and after the ninth
finale_show (finale.c) with the end credits. After a loss come
brief_lose and the strategic map, and the level stays the same. Then
scenario_request is set and the loop starts the next mission.

The end. game_cleanup (shutdown.c) undoes what the start changed in
the machine. main calls it when the loop has ended. The other ways
out call it themselves and then exit: Quit in the main menu, the
finale, a failed manual question, a scenario that cannot be loaded.


3  The game loop
----------------
One pass of the loop in game_run does this, in this order:

  1. A request for a new game: house_choose, and the first scenario.
  2. A wanted change of the input mode: ui_state_transition
     (uimode.c).
  3. palette_animate: the three cycling colours. It also starts the
     next voice sample of a spoken message.
  4. A request for a scenario: mission_start_brief.
  5. The frame of the selection, when the result of a placement has
     changed (selection_move, select.c).
  6. Music: unless a voice plays or waits (audio_voice_pump),
     audio_sequence_select starts a new piece when one is due.
  7. Input and widgets: ui_list_poll (widget.c) takes one event from
     the input queue and scans the command widgets, player_ui_list.
     The scan draws the widgets that changed and calls their click
     routines in widggame.c: ui_map_input for the map, the radar and
     the scroll borders, the button routines for the side panel.
  In the four input modes of the map screen only:
  8. unit_describe now and then, and panel_draw (gui.c), which draws
     the side panel when what it shows has changed.
  9. ui_map_key: Tab and the scroll keys. credit_draw.
 10. team_update_all (team.c), unit_update_all (unitscr.c),
     structure_update_all (struscr.c), house_update_all (house.c).
 11. map_render_update (mapview.c): it runs the explosions
     (effect_update) and tile animations (image_stamp_update),
     scrolls, and has map_render paint what is marked as changed.
  In every mode:
 12. message_bar_update, and scenario_end_check.

The loop has no fixed rate: it runs as fast as the machine allows.
Time comes from one timer callback, clock_advance (clock.asm), which
driver_initialize registers at 60 ticks a second with the timer code
of audiodrv.asm. It counts clock_ticks always, clock_ui_ticks while
the interface clock is on and clock_game_ticks while the game clock
is on (clock_ui_enable and clock_game_enable, uimode.c). The game
clock runs in the four map modes only, and the options menu stops it
itself: the game stands still while another screen is up.

Each update routine keeps the tick at which each kind of its work is
due again. unit_update_all has seven such deadlines (movement every 3
ticks, scripts every 5, targets every 20, and so on), house_update_all
seven, of which one never lies ahead, structure_update_all four; the
comments in front of the routines list them. speed_scale (speed.c)
adapts some of these times to the game speed of the options menu.

Sound effects are not part of the loop: they are played where they
arise, through audio_effect_play (audio.c). Loops that wait elsewhere
(the main menu, for one) call palette_animate themselves.


4  The world model
------------------
include/dune2.h includes all record headers. Variables and tables
that no single file owns are defined in globals.c (with values) and
globbss.c (without).

The map (map.h). 64 by 64 tiles; a tile number is y * 64 + x. A Tile
is 4 bytes: the image of the ground, an overlay image (fog, tracks,
walls), flags with the owning house (TILE_...), and the number of the
unit or structure on it plus 1. The tiles are map_records;
ground_images keeps the ground without what stands on it. Sets of
one bit a tile (tile_dirty, tile_repaint and others, globbss.c) tell
the painter what to draw again. The kind of ground of a tile is one
of 15 (LANDSCAPE_..., from Terrain_Type); the table landscapes says
what each kind allows. map.c has the services: Cell_Object,
Cell_Unit and Cell_Building for what stands on a tile, Map_Cell and
Sight_From for the fog, Spice_Adjust for spice, Unit_Mark and
Mark_Area to mark tiles for the painter.

Positions (types.h, tile.c). A Position is a long with x in the low
word and y in the high word, each in 1/256 tile: the high byte is the
tile, the low byte the fraction. tile.c takes positions and tile
numbers apart and gives distance, heading and steps along a heading
(position_tile, tile_center, position_distance, position_heading,
move_heading). A heading counts 256 to the turn; 0 is up.

The object head (object.h). Unit and Structure both begin with
OBJECT_MEMBERS, 71 bytes: slot in the pool, type, link, flags, owner,
position, hit points, a delay and the state of a script. Code that
handles either kind uses the type Object. The type rows begin alike,
with OBJECT_TYPE_MEMBERS (ObjectType): names, cost, build time, hit
points, sight, what is required.

Units and structures. A Unit (unit.h; unit.c, unitscr.c) is 128
bytes: action, targets, destination, facings of body and turret,
speed, load, the next steps of its route. A shot in flight is a unit
too. A Structure (structur.h; structur.c, struscr.c) is 88 bytes,
with what a factory is building, its upgrade level and its state.

The pools. initialize_game divides SLOT_GAME among the map, 102 units
(unitpool.c), 16 teams (teampool.c), 6 houses (houspool.c), 80 structures
(strupool.c), 110 stamps and 32 explosions. In v1.07 there are 82
structure records and 112 stamps. The last three structure records
in v1.07 are reserved for walls and the two sizes of slab, leaving
79 for ordinary allocation. GAME_BUFFER_BYTES in dune2.h also counts
the four-byte marker, one structure skipped after the pool and 12
bytes of unknown purpose before rounding to paragraphs.

Each object pool file takes and gives back records, keeps a list of
those in use, and has two routines to go through it with a PoolSearch
(object.h): unit_first and unit_next, structure_first and
structure_next, and so on.

References (types.h, refer.c). A Reference is one word that names a
unit, a structure or a tile: the kind in the top two bits, the pool
index or the tile below. Orders, targets and scripts pass these.
reference_make builds one; reference_kind, reference_unit,
reference_structure, reference_tile and reference_position take one
apart. link.c has two other ties: Object.link is the unit held
inside, and the script variable VAR_LINK is the partner outside (a
harvester and its refinery), set by object_pair.

Houses and teams. A House (house.h; house.c, houspool.c) has credits,
storage, power and counts; allied (level.c) says who fights whom.
Teams (team.h; team.c, teampool.c, teammemb.c) are the groups in
which a computer house moves its units; Unit.team names the team of
a unit. The Scenario record (scenario.h; the variable scenario) has
the conditions of the mission, the score and the reinforcements.

The type tables:

  table            record, header             data in     rows
  unit_types       UnitType, unit.h           unitdata.c  27
  structure_types  StructureType, structur.h  strudata.c  19
  landscapes       Landscape, map.h           globals.c   15
  house_info       HouseType, house.h         globals.c   6
  action_types     ActionType, unit.h         globals.c   14

strudata.c also has the footprints of structures (the layout_...
tables) and their animations. profile_load (gameinit.c) replaces some
values of the first two tables from PROFILE.INI at the start.

Map effects and paths. An explosion (explosn.c; Explosion, map.h) and
a tile animation (stamp.c; Stamp) are each a record that runs a small
command stream; the streams are in explosn.c, strudata.c and
tileanim.c. For the 20 explosion numbers see unit.h and the table
explosion_streams in explosn.c. The number in a unit type can be a
starting value. For example, a minirocket has 18, but on ordinary
arrival unit_move adds the shot's hit points divided by 20 and keeps
only the low two bits. This gives one of the first four effects.

path.c is the path search (find_path). Its one caller is the unit
script callback vm_path.


5  Scripts
----------
What a unit, a structure or a team does next is decided by a script:
a program for a small stack machine, loaded from a file of the game.
There are three programs: UNIT.EMC (the variable unit_script),
BUILD.EMC (build_script, for structures) and TEAM.EMC (team_script).
The programs are data of the game and not in this source; the
machine and everything it can call are.

script.h declares the two records. A ScriptImage is a loaded program:
its instruction words, the offsets of its entries, a text block, and
a table of routines of the game. A Script is the state of one running
script: next instruction, result word, five variables, a stack of 15
words. Every unit, structure and team record contains one.

script.c is the interpreter. script_resource_load reads a program;
script_state_initialize attaches a program to a state and
script_state_select_entry sets it going at an entry: the type of a
unit or structure, the action of a team. script_step executes one
instruction; the comment at its opcodes gives the form of an
instruction word. script_interrupt sends a running script on a
detour through another entry.

One opcode calls a routine of the game by number, through the table
of the program. These are the callback tables:

  unit_callbacks       64 entries  unitscr.c  vm_... routines
  structure_callbacks  25          struscr.c  vm_structure_..., build_
  team_callbacks       15          team.c     team_... routines
  house_callbacks      13          house.c    no program uses it

scriptfn.c holds the callbacks that are not tied to one kind of
object (waiting, random numbers, messages, questions about a target).
A callback gets the Script, takes its arguments from the stack of the
script and returns one word, which becomes the result word. The
object it works on is not an argument: the update pass sets it before
it runs the script (script_unit, script_structure, script_team, and
script_object for the shared callbacks). Every callback comment says
"Callback N:" with its place in the table.

So the behaviour of a unit has three parts. unit_set_action
(unitscr.c) starts the unit script at the entry of the unit's type,
with the action in the variable VAR_ORDER. The script asks about the
world (vm_query, vm_distance, vm_choose) and gives commands
(vm_destination, vm_path, vm_aim, vm_fire, vm_harvest); to wait, a
callback such as script_delay sets the member delay of the record.
Between script steps unit_update_all moves and turns the unit with
the routines of unit.c (unit_move_tick, unit_turn). Structures work
the same way through structure_update_all, and teams through
team_update_all, which runs one instruction for each team in a pass.


6  The user interface
---------------------
Widgets (gui.h; widget.c, widglist.c). A Widget is a button or
another click area, 60 bytes: place, keys, three states with their
images and colours, flags that say which mouse events it reacts to,
and a click routine. Widgets are linked into lists; a screen calls
ui_list_poll in its loop, and ui_list_dispatch does the work.
widglist.c builds lists and changes single widgets (ui_list_append,
ui_widget_select, ui_widget_disable). scrollbr.c adds scroll bars
and textedit.c a one-line text entry (edit_run).

The game screen. Its widgets are described in widgdata.c
(widget_descriptors); initialize_widgets makes player_ui_list from
them with widget_create. Their click and draw routines are in
widggame.c. What a click on the map means depends on the input mode
ui_mode (UI_MODE_..., gui.h): idle, a unit selected, an order waiting
for its target, a structure to be placed. ui_state_transition
(uimode.c) changes it, and screen_states (globals.c) says which
widgets each mode shows. select.c has the selected tile and the
scrolling of the view.

The side panel (gui.c). panel_draw shows the selected unit or
structure with its buttons, credit_draw the rolling credit counter,
message_bar_update the line of messages; hint_show and dialog_show
put a framed text on the screen; screen_redraw paints everything
again. The order buttons of a unit call unit_action_button (unit.c).

Windows and text. The screen is divided into numbered windows
(Window, gui.h; the table screen_windows in globals.c): window_select
(window.c) makes one current and window_draw (gui.c) draws its frame.
text_format_draw (gui.c) draws a text with a font, an edge and an
alignment. window_print (window.c) prints formatted text with word
wrap and scrolling. The texts of the game have numbers: text_string
(string.c) gives the string.

Menus. The main menu is a menu list (menulist.c: menu_draw,
menu_poll). The options menu with its load, save and settings dialogs
is options.c (menu_run). The factory and starport window is
factory.c: structure_request (structur.c) calls purchase_run.

The mentat (mentscrn.c, menthelp.c). mentat_open and mentat_close
frame the screen, mentat_animate moves the face and mentat_speak
shows a text line by line. The briefings of mission.c (brief_mission,
brief_win, brief_lose) and the choice of a house use it through
brief_dialog. The help button (help_run, uimode.c) opens the list of
topics, help_open.

Between missions. stratmap.c is the strategic map (the region_...
routines) and score.c the results and the Hall of Fame (fame_...).
The cut scenes run on the sequence player (sequence.c:
sequence_start, sequence_run), which shows tables of scenes with
captions and sounds; titles.c, meanwhil.c and finale.c hold the
tables. wsa.c plays the animation files (wsa_open, wsa_display,
wsa_close), picture.c loads still pictures (picture_load), credits.c
scrolls the end credits.


7  The engine library
---------------------
Rows 39 to 102 are the engine library (WW.LIB in the link plan), the
general routines under the game; engdata.c has their variables and
messages.c their texts. The headers e_data.h to e_time.h declare what
lies in engine/ (section 11). Rows 34 to 37 (startup.c, pagechg.asm,
sounddrv.c, file.c) serve in the same way but are linked as resident
modules.

Pages and drawing. The game draws on three 320 by 200 pages. In the
display mode it uses, each page shares its memory with the next odd
resource slot. gui.h names both indices because the program uses both.

  PAGE_SCREEN (0) / SLOT_SCREEN (1)   video memory
  PAGE_BACK   (2) / SLOT_BACK   (3)   drawing, pictures and file data
  PAGE_WORK   (4) / SLOT_WORK   (5)   Mentat, strategic map, credits

During play SLOT_WORK holds the map icons and unit scripts. The options
dialogs save pixels in the same space, so options.c discards the icons
on entry and reloads them on return. SLOT_SPRITES (7) holds the current
sprite set and SLOT_GAME (9) holds the map and pools. The credits reuse
both. See docs/notes-video.txt for sizes in both versions.

graphics.asm copies and fills rectangles, draws lines and glyphs
and paints map tiles. C files call it through far
pointers such as rectangle_fill and tile_draw (e_video.h). Around it:
pagesel.c (page_select), clipcopy.c (page_copy_rect), pageclr.c,
border.c, pagechg.asm, vidmode.c, and shuffle.c with the overlay
dissolve.c, which bring a picture in piece by piece.

Sprites. raster_draw (sprite.asm) draws one sprite, clipped to a
window, with the DRAW_... options of gui.h: mirrored, with its
colours sent through a remap table, as the shadow of an aircraft.
sprsize.c reads the size of a sprite; remap.asm passes colours
through a table. The game keeps its sprites in the table sprites
(offsets.c), filled by sprite_files_load.

Fonts and text. font_load (fontload.c) reads a font, font_bind
(fontbind.c) makes it current, string_width (fontsize.c) measures,
and text_draw_backend (textdraw.asm) draws a string glyph by glyph.
window.c is the text window printer, with wingeom.c and winclip.c.
textcode.c and textdata.c pack pairs of letters into one byte
(text_decode). monotext.asm writes to a monochrome display adapter,
dosprint.asm through DOS.

Palette. A palette is 256 colours of 3 bytes. palette.c sets and
fades it (palette_set, palette_fade); palstep.asm sends the changed
colours to the hardware and moves one colour a step toward another
(palette_step_color).

Files and archives. file.c gives one set of handles for files on
disk, members of .PAK archives and copies held in extended memory:
file_open, file_read, file_write, file_seek, file_close. The names it
knows are the table file_catalogue (FileEntry, file.h; data in
globals.c). resfile.c loads whole files and unpacks packed ones
(resource_load, resource_load_packed) with the decoders of
decode.asm. config.c reads DUNE.CFG; utility.c has whole-file helpers
that do not go through file.c; fileerr.c, diskerr.c and dosdrive.asm
deal with errors and drives. The readers of IFF chunks (iff.c) and of
INI text (ini.c) are overlays of the game, not library files.

Memory and XMS. memory_allocate and memory_release (memory.c) serve
both the heap and, with MEMORY_EXTENDED, the pool in extended memory
(xmspool.c, over the driver calls of xms.asm). A pointer into the
pool is a token, not an address; memory_copy (memxfer.asm) knows it
by its segment. farptr.asm and swap.asm do far pointer arithmetic and
byte swaps. memfail.c ends the program when the heap is exhausted.

Keyboard and mouse. keyboard.asm has the keyboard interrupt, the
queue of key and mouse button events and the routines that read it
(input_ready, input_event_raw, input_key_read); its head comment
explains the key word and the key numbers (KEY_..., gui.h).
keyxlat.asm turns a character into a key number. The mouse is five
files: mousedrv.asm (the callback of the mouse driver), mousespr.asm
(the pointer shape), mousehid.asm (mouse_hide, mouse_show),
mousemov.asm and mouselim.asm. inputrec.c records and replays input.

Timers. audiodrv.asm serves up to sixteen periodic callbacks from the
timer interrupt (timer_register, timer_set_frequency, timer_start).
clock.asm is the callback that counts the ticks of section 3 and
clockbit.c switches its counters. delay.c waits for ticks
(clock_wait) or for the display retrace, with retrchk.c and
vretrace.asm. Beside them: random.asm (random_next) and randrang.c
(random_range).

Sound drivers. sounddrv.c loads the driver files that the
configuration names, one each for effects, music and samples, and
has the services that play them (driver_initialize, driver_shutdown).
The other half of audiodrv.asm is the host for such drivers and a
driver of its own for sample files. The game side is the overlay
audio.c: audio_effect_play, audio_voice_request for spoken messages,
audio_sequence_select for music.


8  Overlays and memory layout
-----------------------------
The link plan gives every module one of three places. Rows 1 to 37
are resident, and so is the library, rows 39 to 102. Rows 179 to 214
are overlays: their code stays in the program file until the overlay
manager of the Borland library brings it in, and in the source a call
into an overlay is an ordinary far call. ovrint.c is a small handler
around the interrupt of that manager. The address in the comment of
an overlay routine is the stub segment of its row and the offset
inside the overlay, not a place in the resident image. Rows 162
and 168 are tables without code, and so are four library files
(messages.c, engdata.c, textdata.c, gfxptrs.asm).

The near data of all files lies in one data segment; [DS:xxxx] in a
comment is an offset in it. Some large tables (unit and structure
types, the file catalogue, the scene tables of the cut scenes) have
far segments of their own. The big buffers are allocated at the
start: the pages and slots by graphics_initialize, the map and pools
inside slot 9. The order of declarations is part of this layout: the
compiler lays out the uninitialized variables of a file in the
reverse order of their first declaration, and the entries of an
overlay are numbered by the order in which its file first declares
its routines. So the block of a file's own variables and the prototypes
at the top of an overlay file must stand in front of the declaration
headers (section 11) and keep their order, and so must the definitions
of a data file. The lines of the declaration headers may stand anywhere.
include/dune2.h explains the rule. After any change build the program
again: the checksum tells whether it is still the original.


9  Reading conventions
----------------------
Addresses. Every routine and most variables carry their address in
the original as the first thing in their comment: [17BE:0AF3] is
segment:offset of the resident image, [DS:597E] an offset in the data
segment. One search for the bracket finds the place.

Head comments. Every file begins with what it is for, its segment and
row, its main data, how its routines relate and its compiler options.
Read the head before the code.

Four marks begin a comment sentence, in capitals:
  EXACT:     this form is here only because the natural form
             compiles to other bytes. Do not tidy it.
  ORIGINAL:  the original behaves in this odd way; the code is right
             to do so.
  DEFECT:    the original looks unintended here; the place is listed
             in docs/original-defects-notes.txt.
  GUESS:     an interpretation that the code does not show.

Names are assigned, not historical. A name made of an address or a
number (victory_empty, unused_636e, unused_43, unused_47) marks something
whose purpose is not known. The routines of map.c and math.c have
names with capitals (Unit_Mark, Map_Cell); those names are fixed,
because the order of the public names numbers the entries of the two
overlays.

Constants. A number with a known meaning has a name in the header of
its record, with the prefix of its group: UNIT_, ACTION_ and TRAIT_
in unit.h, STRUCTURE_ in structur.h, HOUSE_ in house.h, TILE_ and
LANDSCAPE_ in map.h, REFERENCE_ and MEMORY_ in types.h, FILE_ in
file.h, and WIDGET_, UI_MODE_, DRAW_, TEXT_, KEY_, PAGE_ and SLOT_ in gui.h.
The strings of the text files have their numbers in text.h (STR_,
INTRO_STR_ and HINT_, named by the first words of the string), the voice
samples and spoken messages in sound.h (VOC_ and VOICE_), and there
too the sound effects and the pieces of music (EFFECT_ and MUSIC_),
named by where the program plays them: the data says where a sound
is stored, not what it is.
A number that only one file uses is named at the top of that file; a
number left as a number has no established meaning. Assembly files
repeat the names they need as equates.

Two sentences have one wording everywhere: "Callback N:" (section
5), and "Nothing in the program calls it.", which rests on a search
for the name and does not rule out a call through a pointer.


10  The files
-------------
File, row, content. All 139 files, each once. The heading of a group
begins with the folder its files lie in.

game/  Program flow
  main.c       179  main: memory, configuration, start, report
  startup.c     34  engine start: overlays, XMS, keyboard, files
  gameinit.c   193  game start, map generator, sprites, main menu
  gameloop.c     1  the main loop, map keys, cycling colours
  mission.c    210  mission start, saved games, briefings, house
  level.c       25  end of a level, palace weapon, sight, alerts
  uimode.c     202  input mode of the screen, the clock switches
  speed.c        6  a duration or rate scaled by the game speed
  shutdown.c   207  game_cleanup, the end of the program

game/  Shared data of the game
  scenname.c    23  scenario keywords; includes the next three
  globals.c     23  shared variables and tables with values
  globbss.c     23  shared variables without values
  widgdata.c   163  the command widgets of the game screen

game/  Units
  unit.c        33  units: movement, creation, damage, targets
  unitscr.c     32  unit pass, change of action, script callbacks
  unitpool.c    17  unit pool and the list of units in play
  unitdata.c    12  the 27 unit types; unit type from its name
  path.c        22  path search

game/  Structures
  structur.c    11  structures: placing, damage, factories, power
  struscr.c      8  structure pass, script callbacks
  strupool.c    19  structure pool
  strudata.c     3  the 19 structure types, layouts, animations;
                    structure type from its name

game/  Houses, teams, links
  house.c       24  house pass: credits, power, deliveries
  houspool.c    20  house pool
  team.c        31  team pass and team script callbacks
  teampool.c    18  team pool
  teammemb.c    30  a unit joins or leaves a team
  link.c        10  partner links between units and structures
  refer.c       29  references to a unit, structure or tile

game/  Scripts
  script.c      28  script engine: load, start, interrupt, step
  scriptfn.c    13  script callbacks shared by the tables

game/  Map
  map.c        198  map services: marks, fog, spice, radar, lookups
  tile.c        14  positions and tiles: parts, distance, heading
  math.c       195  heading between points, fractions of 256
  octant.asm     5  heading between two points in eighths of a turn
  mapview.c      7  the map painter: map window and minimap
  select.c      15  selected ground, tile choice, outline, scroll
  explosn.c      2  explosions and the map effect interpreter
  stamp.c       26  timed map images (tile animations)
  tileanim.c   168  animation streams of units and explosions
  iconload.c    27  loading of the map icons
  offsets.c    162  position tables of the map, sprite pointers

game/  Scenario and saved game files
  scenload.c   192  scenario loader (SCEN*.INI)
  scensave.c   205  scenario writer
  ini.c        206  reader and writers of INI text
  loadgame.c   196  readers of the chunks of a saved game
  savegame.c   209  writers of the chunks of a saved game
  iff.c        191  chunks of IFF FORM files

ui/  Game screen, widgets, menus
  gui.c         21  side panel, dialogs, credits, message bar, text
  widggame.c     9  click and draw routines of the game screen
  widget.c     186  widget scan (mouse and keys) and drawing
  widglist.c   182  widget lists, state of single widgets
  widggrey.c    42  drawing of a disabled widget
  stiprect.asm  81  the stipple over a disabled widget
  scrollbr.c   212  scroll bars
  textedit.c   213  one-line text entry
  menulist.c   201  menu lists (keys and mouse)
  options.c    204  options menu, load and save, settings
  factory.c    184  factory and starport window
  string.c      16  text resource, reader of the house text files

ui/  Mentat, campaign, results
  mentscrn.c   199  mentat screen, speech, manual questions
  menthelp.c   200  mentat help topics
  stratmap.c   208  strategic map between missions
  score.c      211  mission results, Hall of Fame
  victory.c    188  "Victory Controls" screen; nothing calls it

scenes/  Cut scenes, animations, pictures
  titles.c     194  opening titles and introduction
  sequence.c   203  sequence player of the cut scenes
  meanwhil.c   190  "meanwhile" scenes
  finale.c     189  finale of the three houses
  credits.c    183  end credits
  wsa.c        214  WSA animation player
  wsaframe.asm  78  animation picture drawn clipped to a window
  delta.asm     86  far block moves, decoders of animation frames
  picture.c    197  picture loading
  dissolve.c   181  dissolve of a rectangle, pixel by pixel
  shuffle.c    102  copy of a rectangle in shuffled pieces

sound/  Sound
  audio.c      180  effects, spoken messages, music
  sounddrv.c    36  sound drivers: install, banks, playing
  audiodrv.asm  76  timers, sound driver host, sample driver

engine/video/  Engine: pages and drawing
  graphics.asm  40  graphics library: copies, fills, lines, glyphs
  gfxinit.c     65  graphics start: mode, pages, font, palette
  gfxstart.c    39  start of the graphics driver
  gfxptrs.asm   83  pointer block for a graphics driver; data only
  vidmode.c     71  BIOS video mode
  pagesel.c     62  selects the page drawn to
  pageclr.c     46  clears pages and slot buffers
  resslot.c     54  addresses of the resource slot buffers
  clipcopy.c    45  clipped rectangle copy between pages
  pagechg.asm   35  copies the changed words of a page to the screen
  border.c      50  one-pixel border of a rectangle

engine/video/  Engine: sprites and palette
  sprite.asm    80  raster_draw, sprite headers
  sprsize.c     67  height and width of a sprite
  remap.asm     95  colour remap of a sprite or a page rectangle
  palette.c     64  palette: set, fade, read from a file
  palstep.asm   93  palette output, one colour step

engine/text/  Engine: fonts, text, windows
  fontload.c    60  font file loader
  fontbind.c    66  makes a font the current one
  fontsize.c    52  text widths
  textdraw.asm  97  text draw, glyph by glyph
  window.c      72  text window printer
  wingeom.c     63  place and size of a window
  winclip.c     73  keeps the mouse pointer out of a window
  textcode.c    49  text codec, string lookup
  textdata.c    75  tables of the text codec
  messages.c    51  texts of the engine library
  monotext.asm  88  text console on a monochrome display
  dosprint.asm  77  text output through DOS

engine/files/  Engine: files
  file.c        37  files, .PAK members, copies in extended memory
  resfile.c     59  whole files, packed files
  decode.asm    99  decoders of the packed formats
  utility.c     43  whole-file helpers, number parsing, steps
  config.c      47  DUNE.CFG
  fileerr.c     68  file error window
  diskerr.c     55  critical error handler
  dosdrive.asm  79  drive services of DOS

engine/memory/  Engine: memory
  memory.c      41  memory manager
  memfail.c     53  what happens when memory is exhausted
  xmspool.c     74  pool in extended memory
  xms.asm      101  calls of the XMS driver
  memxfer.asm   87  far block copy, pointer normalizing
  farptr.asm    44  far pointer library
  swap.asm      96  byte and word swaps
  ovrint.c      70  interrupt handler of the overlay manager
  engdata.c     58  variables of the engine library

engine/input/  Engine: keyboard and mouse
  keyboard.asm  85  keyboard interrupt, input queue, key translation
  keyxlat.asm   84  key number of a character
  inputrec.c    61  input recording and replay
  mousedrv.asm  82  mouse driver callback, setup, pointer record
  mousespr.asm  90  pointer shape, variables of the pointer
  mousehid.asm  91  hiding and showing the pointer
  mousemov.asm  92  moving the pointer from the program
  mouselim.asm  89  limits of the pointer

engine/time/  Engine: time and chance
  clock.asm     98  tick callback and its counters
  clockbit.c    69  flags of the tick counters
  delay.c       48  waits: ticks, display retrace
  retrchk.c     56  which retrace state is the common one
  vretrace.asm 100  reads the retrace bit, waits for it
  random.asm    94  random number generator
  randrang.c    57  random number in a range


11  The headers
---------------
Two kinds of headers lie in include/.

The type headers have records, constants and types, and declare
nothing: types.h, text.h, script.h, object.h, unit.h, structur.h,
team.h, house.h, map.h, scenario.h, gui.h, file.h and sound.h. Every
file gets them all through dune2.h.

The declaration headers have the prototypes and the extern lines, in
one section for each source file. Their names begin with g for the
game and with e for the engine library. A file includes the one with its
own section and those of which it uses something, so its #include lines
tell which parts of the program it works with. They stand in this
order, behind dune2.h and the file's own uninitialized variables
(section 8):

  g_data.h    the shared variables and tables of the game
              scenname.c with globals.c, globbss.c and widgdata.c
  g_flow.h    the flow of the program: start, main loop, missions, end
              main.c startup.c gameinit.c gameloop.c mission.c level.c
              uimode.c speed.c shutdown.c
  g_units.h   units: their pool, types, behaviour and paths
              unit.c unitscr.c unitpool.c unitdata.c path.c
  g_struct.h  structures: their pool, types and behaviour
              structur.c struscr.c strupool.c strudata.c
  g_houses.h  houses and teams, and the links and references between
              objects
              house.c houspool.c team.c teampool.c teammemb.c link.c
              refer.c
  g_script.h  the script engine and the callbacks that all scripts
              share
              script.c scriptfn.c
  g_tiles.h   the ground: tiles, positions, headings, fog and spice,
              map icons
              map.c tile.c math.c octant.asm iconload.c offsets.c
  g_view.h    what the map shows, explosions, tile animations
              mapview.c select.c explosn.c stamp.c tileanim.c
  g_saves.h   the files of scenarios and saved games
              scenload.c scensave.c ini.c loadgame.c savegame.c iff.c
  g_widget.h  the game screen: side panel, message bar, dialogs,
              widgets
              gui.c widggame.c widget.c widglist.c widggrey.c
              stiprect.asm scrollbr.c
  g_menus.h   menus, text entry, the factory window and the texts of
              the game
              textedit.c menulist.c options.c factory.c string.c
  g_mentat.h  the screens between missions: mentat, strategic map,
              results
              mentscrn.c menthelp.c stratmap.c score.c victory.c
  g_scenes.h  cut scenes, animations and pictures
              titles.c sequence.c meanwhil.c finale.c credits.c wsa.c
              wsaframe.asm delta.asm picture.c dissolve.c shuffle.c
  g_sounds.h  sound effects, voices, music, the sound drivers and the
              timers
              audio.c sounddrv.c audiodrv.asm
  e_data.h    the shared variables of the engine library
              engdata.c
  e_video.h   pages, drawing, sprites and the palette
              graphics.asm gfxinit.c gfxstart.c gfxptrs.asm vidmode.c
              pagesel.c pageclr.c resslot.c clipcopy.c pagechg.asm
              border.c sprite.asm sprsize.c remap.asm palette.c
              palstep.asm
  e_text.h    fonts, text and text windows
              fontload.c fontbind.c fontsize.c textdraw.asm window.c
              wingeom.c winclip.c textcode.c textdata.c messages.c
              monotext.asm dosprint.asm
  e_files.h   files, archives, packed formats, disk errors
              file.c resfile.c decode.asm utility.c config.c fileerr.c
              diskerr.c dosdrive.asm
  e_memory.h  memory, extended memory, far pointers, the overlay
              manager
              memory.c memfail.c xmspool.c xms.asm memxfer.asm
              farptr.asm swap.asm ovrint.c
  e_input.h   keyboard and mouse
              keyboard.asm keyxlat.asm mousedrv.asm mousespr.asm
              mousehid.asm mousemov.asm mouselim.asm inputrec.c
  e_time.h    the clock, waits and random numbers
              clock.asm clockbit.c delay.c retrchk.c vretrace.asm
              random.asm randrang.c

A file of the engine library that lies with what it serves (section 1)
is declared there too: wsaframe.asm in g_scenes.h. A header that differs
in v1.07 lies in src/dune2-v107/include as well. No declaration header
includes another.
