#include "play.h"
#include "app/maps.h"
#include "app/saved.h"
#include "app/settings.h"
#include "layers.h"
#include "pause.h"
#include "platform/display.h"
#include "platform/events.h"
#include "platform/video.h"
#include "skirmish.h"
#include "sounds.h"
#include "speaker.h"
#include "view.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

enum { CATCH_UP = 6 }; // ticks at once, for each step of the speed

typedef struct {
    Skirmish game;
    View view;
    Ears ears;
    Art art;
    HostPlace *place;
    bool ready;   // the pictures are there, and stay for the next time
    int map;      // from 1 on, or 0: a landscape of the seed
    uint32_t seed;
    int side, speed;
    House house;
    int opponents;
    Side others[OPPONENTS_MOST];
    int32_t credits;
    bool fades;   // see Match
    bool worms;   // there are some
    bool watched; // the computer plays for everybody
    bool mute, sound; // sound: it is open
    bool tune;        // another one has begun
    bool tuned;       // the player has set something that is remembered
    bool left;
    const char *saves;
    int saved;    // to begin with, or 0
    Pause menu;   // the match waits while it is open
    uint32_t kept; // the tick at which the match was saved or loaded, or began
    double noted; // when the note goes
    char note[STORE_REASON];
    Result result;
    Results results; // when it is decided
    double shows;    // seconds until they are shown by themselves, or 0
    bool pause;
    double wheel; // what is left of a whole step
    GLFWcursor *cursors[CURSORS]; // as they are needed
    int cursor_halves, cursor;    // their size; and the one that is shown, or -1
    char message[STORE_REASON + 80];
} Program;

static const House played[] = {HOUSE_HARKONNEN, HOUSE_ATREIDES, HOUSE_ORDOS};
static const char *const house_names[] = {"Harkonnen", "Atreides", "Ordos"};
enum { PLAYED = sizeof played / sizeof *played };

bool play_enemies(const Side *others, int opponents) {
    for (int i = 0; i < opponents; i++)
        if (others[i].team != YOUR_TEAM)
            return true;
    return false;
}

// Some landscapes have no place for everybody: the next one then.
static void new_match(Program *p) {
    Skirmish next = {0};
    Side sides[OPPONENTS_MOST + 1] = {{p->house, p->others[0].difficulty, YOUR_TEAM}}; // difficulty: for watched
    memcpy(sides + 1, p->others, sizeof p->others);
    _Static_assert((int)MAP_STARTS == (int)MAP_PLACES, "the places of a map");
    const MapInfo *map = p->map ? maps + p->map - 1 : NULL;
    uint8_t *land = NULL;
    if (map) {
        static const uint8_t grounds[LANDS] = {[LAND_SAND] = GROUND_SAND, [LAND_DUNE] = GROUND_DUNE, [LAND_ROCK] = GROUND_ROCK,
                                               [LAND_MOUNTAIN] = GROUND_MOUNTAIN, [LAND_SPICE] = GROUND_SPICE,
                                               [LAND_THICK_SPICE] = GROUND_THICK_SPICE};
        p->side = map->side;
        land = match_room(NULL, (size_t)p->side * p->side, 1);
        for (int i = 0; i < p->side * p->side; i++)
            land[i] = grounds[map_land(map, i)];
    }
    for (int tries = 0; tries < 20 && !next.match; tries++, p->seed += !next.match)
        next = skirmish_new(&(SkirmishSetup){.seed = p->seed,
                                             .side = p->side,
                                             .land = land,
                                             .places = map ? map->starts : NULL,
                                             .players = p->opponents + 1,
                                             .watched = p->watched,
                                             .sides = sides,
                                             .credits = p->credits,
                                             .fades = p->fades,
                                             .worms = p->worms,
                                             .peace = START_PEACE});
    free(land);
    if (!next.match)
        match_fail("no map of this size has room for the players");
    skirmish_free(&p->game);
    p->game = next;
    p->result = MATCH_ON;
    p->results = (Results){0};
    p->shows = 0;
    p->ears = (Ears){0};
    p->tune |= music_begin();
    p->kept = 0;
    view_match(&p->view, next.match, next.start);
    p->view.all = p->game.computer_count == next.match->player_count; // nobody plays
}

// The match goes on after it was decided, for who wants to look around.
static void play_tick(Program *p) {
    enum { LAST_BLASTS = 3 }; // seconds, to see how it ends
    skirmish_tick(&p->game);
    if (p->result != MATCH_ON || p->game.match->tick % TICKS)
        return;
    p->result = skirmish_result(&p->game, 0);
    if (p->result == MATCH_ON)
        return;
    p->results = skirmish_results(p->game.match);
    p->shows = LAST_BLASTS;
    ears_end(&p->ears, p->result == MATCH_WON);
    p->tune |= music_mood(p->result == MATCH_WON ? MOOD_WON : MOOD_LOST, p->house);
}

// ---- Saved matches ----

static void show_note(Program *p, const char *text) {
    enum { SECONDS = 4 };
    snprintf(p->note, sizeof p->note, "%s", text);
    p->noted = glfwGetTime() + SECONDS;
}

// What belongs to the match and is not in Skirmish.
static bool record_program(Program *p, Record *r) {
    enum { SIDE_MOST = 1024 };
    const int map = (int)record_within(r, p->map, 0, MAP_COUNT);
    const uint32_t seed = (uint32_t)record_number(r, p->seed);
    const int side = (int)record_within(r, p->side, MAP_LEAST, SIDE_MOST);
    const int speed = (int)record_within(r, p->speed, 1, SPEED_MOST);
    const int house = (int)record_within(r, p->house, 0, HOUSES - 1);
    const int opponents = (int)record_within(r, p->opponents, 1, OPPONENTS_MOST);
    Side others[OPPONENTS_MOST];
    for (int i = 0; i < OPPONENTS_MOST; i++) {
        others[i].house = (House)record_within(r, p->others[i].house, 0, HOUSES);
        others[i].difficulty = (Difficulty)record_within(r, p->others[i].difficulty, 0, DIFFICULTIES - 1);
        others[i].team = (int)record_within(r, p->others[i].team, YOUR_TEAM, OPPONENTS_MOST + 1);
    }
    const int32_t credits = (int32_t)record_within(r, p->credits, 0, INT32_MAX);
    const int result = (int)record_within(r, p->result, MATCH_ON, MATCH_LOST);
    Results results = p->results;
    record_results(r, &results);
    if (r->bad || (results.tick != 0) != (result != MATCH_ON) || (results.count && results.count != opponents + 1) || !play_enemies(others, opponents))
        return false;
    p->results = results;
    p->shows = 0;
    p->map = map;
    p->seed = seed;
    p->side = side;
    p->speed = speed;
    p->house = (House)house;
    p->opponents = opponents;
    memcpy(p->others, others, sizeof others);
    p->credits = credits;
    p->result = (Result)result;
    return true;
}

// In the menu while it is open, else over the map.
static void say(Program *p, bool good, const char *text) {
    if (p->menu.page != PAUSE_OFF)
        pause_done(&p->menu, good, text);
    if (p->menu.page == PAUSE_OFF && *text)
        show_note(p, text);
}

// The same for all of them, or DIFFICULTIES.
static int difficulty_of(const Program *p) {
    for (int i = 1; i < p->opponents; i++)
        if (p->others[i].difficulty != p->others[0].difficulty)
            return DIFFICULTIES;
    return (int)p->others[0].difficulty;
}

// Somebody is not alone.
static bool in_teams(const Program *p) {
    for (int i = 0; i < p->opponents; i++)
        for (int k = 0; k < i; k++)
            if (p->others[i].team == p->others[k].team)
                return true;
    for (int i = 0; i < p->opponents; i++)
        if (p->others[i].team == YOUR_TEAM)
            return true;
    return false;
}

static void save_match(Program *p, int place) {
    const SavedHead head = {.house = p->house, .opponents = p->opponents, .teams = in_teams(p), .difficulty = difficulty_of(p), .side = p->side,
                            .seconds = p->game.match->tick / TICKS, .when = (int64_t)time(NULL)};
    char text[STORE_REASON];
    Record r = {0};
    const bool good = record_skirmish(&r, &p->game) && record_program(p, &r);
    view_record(&p->view, &r);
    const bool good_file = good && saved_write(p->saves, place, &head, r.data, r.size);
    if (good_file)
        snprintf(text, sizeof text, "Saved in place %d.", place);
    else
        snprintf(text, sizeof text, "Not saved: nothing can be written in %.180s", p->saves);
    free(r.data);
    if (good_file)
        p->kept = p->game.match->tick;
    say(p, good_file, text);
}

// False, and the match that is on goes on, when it cannot be had.
static bool load_match(Program *p, int place) {
    char reason[STORE_REASON];
    Record r = {.reads = true};
    Skirmish next = {0};
    const House before = p->house;
    r.data = saved_read(p->saves, place, &r.size, reason);
    if (r.data && !(record_skirmish(&r, &next) && record_program(p, &r)))
        snprintf(reason, sizeof reason, "The file is damaged.");
    if (!r.data || r.bad) {
        skirmish_free(&next);
        free(r.data);
        say(p, false, reason);
        return false;
    }
    skirmish_free(&p->game);
    p->game = next;
    p->fades = next.match->fades;
    p->worms = next.match->worm_count > 0;
    p->ears = (Ears){.ended = p->result != MATCH_ON};
    p->tune |= music_begin();
    view_match(&p->view, next.match, next.start);
    p->view.all = p->game.computer_count == next.match->player_count; // nobody plays
    view_record(&p->view, &r);
    free(r.data);
    if (p->sound && p->house != before)
        p->sound = speaker_open(sounds_of(p->house));
    p->kept = next.match->tick;
    p->menu.page = PAUSE_OFF;
    p->pause = false;
    return true;
}

static const char *const difficulties[DIFFICULTIES + 1] = {"easy", "normal", "hard", "mixed"};

static const char *banner(const Program *p) {
    return p->menu.page != PAUSE_OFF ? NULL
           : p->result == MATCH_WON  ? "You have won!  N: again  Esc: menu"
           : p->result == MATCH_LOST ? "You have lost.  N: again  Esc: menu"
                                     : NULL;
}

static const char *house_name(House house) {
    for (int i = 0; i < PLAYED; i++)
        if (played[i] == house)
            return house_names[i];
    return "";
}

// Whose match it is: "Atreides against 3, normal", "Atreides with 1 against 2, mixed".
static const char *who(const Program *p) {
    static char text[64];
    char with[16] = "";
    int allies = 0;
    for (int i = 0; i < p->opponents; i++)
        allies += p->others[i].team == YOUR_TEAM;
    if (allies)
        snprintf(with, sizeof with, " with %d", allies);
    snprintf(text, sizeof text, "%s%s against %d%s, %s", house_name(p->house), with, p->opponents - allies,
             !allies && in_teams(p) ? " in teams" : "", difficulties[difficulty_of(p)]);
    return text;
}

static const char *where(const Program *p) {
    static char text[40];
    if (p->map)
        snprintf(text, sizeof text, "%s", maps[p->map - 1].name);
    else
        snprintf(text, sizeof text, "map %d by %d", p->side, p->side);
    return text;
}

// ---- The menu ----

static void again(Program *p) {
    p->seed = p->seed * 1664525u + 1013904223u;
    new_match(p);
}

// As the player wants it.
static SoundId tick_of(SoundId tick) {
    return !choices.coins || !tick ? tick : tick == SOUND_CREDIT_UP ? SOUND_COIN_UP : SOUND_COIN_DOWN;
}

static void show_text(Program *p, bool text) {
    p->tuned |= text != choices.text;
    choices.text = text;
}

static void open_menu(Program *p, PausePage page, bool direct) {
    p->menu.folder = p->saves;
    p->menu.result = p->result;
    p->menu.results = p->results;
    p->menu.kept = p->kept == p->game.match->tick;
    p->menu.speed = p->speed;
    p->menu.music = choices.music;
    p->menu.sound = choices.sound;
    p->menu.coins = choices.coins;
    p->menu.text = choices.text;
    pause_open(&p->menu, page, direct);
    p->view.drag = DRAG_NONE;
    p->view.scroll = 0;
}

static void menu_do(Program *p, PauseDo what) {
    switch (what) {
    case DO_NOTHING: break;
    case DO_SAVE:
        save_match(p, p->menu.place);
        p->menu.kept = p->kept == p->game.match->tick;
        break;
    case DO_LOAD: load_match(p, p->menu.place); break;
    case DO_RESTART:
    case DO_AGAIN:
        p->menu.page = PAUSE_OFF;
        p->pause = false;
        if (what == DO_AGAIN)
            again(p);
        else
            new_match(p);
        break;
    case DO_LEAVE: p->left = true; break;
    case DO_OPTIONS:
        p->speed = p->menu.speed;
        p->tuned |= choices.music != p->menu.music || choices.sound != p->menu.sound;
        choices.music = p->menu.music;
        choices.sound = p->menu.sound;
        speaker_volume(choices.music, choices.sound);
        show_text(p, p->menu.text);
        if (choices.coins != p->menu.coins) {
            choices.coins = p->menu.coins;
            p->tuned = true;
            speaker_play(&(Heard){.tick = tick_of(SOUND_CREDIT_DOWN)}); // to hear what it is
        }
        break;
    }
    // The map is below the pointer again, which may not have moved.
    if (p->menu.page == PAUSE_OFF)
        view_pointer(&p->view, p->view.pointer.x, p->view.pointer.y);
}

static Point menu_point(const Program *p, double x, double y) {
    const int scale = p->view.layers[LAYER_MENU].scale;
    return (Point){(int)x / (scale ? scale : 1), (int)y / (scale ? scale : 1)};
}

static void menu_key(Program *p, int key) {
    const int place = key >= GLFW_KEY_1 && key < GLFW_KEY_1 + SAVED_PLACES         ? key - GLFW_KEY_1 + 1
                      : key >= GLFW_KEY_KP_1 && key < GLFW_KEY_KP_1 + SAVED_PLACES ? key - GLFW_KEY_KP_1 + 1
                                                                                   : 0;
    static const struct {
        int key;
        PauseKey means;
    } keys[] = {{GLFW_KEY_UP, PAUSE_UP},       {GLFW_KEY_DOWN, PAUSE_DOWN},   {GLFW_KEY_LEFT, PAUSE_LEFT},
                {GLFW_KEY_RIGHT, PAUSE_RIGHT}, {GLFW_KEY_ENTER, PAUSE_ENTER}, {GLFW_KEY_KP_ENTER, PAUSE_ENTER},
                {GLFW_KEY_SPACE, PAUSE_ENTER}, {GLFW_KEY_ESCAPE, PAUSE_BACK}};
    if (place)
        menu_do(p, pause_number(&p->menu, place));
    else if (key == GLFW_KEY_F5 || key == GLFW_KEY_F9)
        pause_open(&p->menu, key == GLFW_KEY_F5 ? PAUSE_SAVE : PAUSE_LOAD, p->menu.direct);
    else if (key == GLFW_KEY_F10) {
        p->menu.page = PAUSE_OFF;
        menu_do(p, DO_NOTHING);
    }
    for (size_t i = 0; i < sizeof keys / sizeof *keys; i++)
        if (keys[i].key == key)
            menu_do(p, pause_key(&p->menu, keys[i].means));
}

static void open_game(Program *p) {
    p->ready = art_load(&p->art, p->message);
    if (p->ready)
        music_open((uint32_t)time(NULL));
}

static void to_dots(GLFWwindow *window, double *x, double *y) {
    int w, h, fw, fh;
    glfwGetWindowSize(window, &w, &h);
    glfwGetFramebufferSize(window, &fw, &fh);
    if (w && h) {
        *x *= (double)fw / w;
        *y *= (double)fh / h;
    }
}

static void forget_cursors(Program *p) {
    for (int i = 0; i < CURSORS; i++) {
        if (p->cursors[i])
            glfwDestroyCursor(p->cursors[i]);
        p->cursors[i] = NULL;
    }
    p->cursor = -1;
}

// False when the system does not take it.
static bool make_cursor(Program *p, int cursor) {
    static uint8_t dots[CURSOR_ROOM][4];
    if (!p->cursors[cursor]) {
        Point spot;
        const int side = cursor_image((Cursor)cursor, p->cursor_halves, dots, &spot);
        p->cursors[cursor] = glfwCreateCursor(&(GLFWimage){side, side, dots[0]}, spot.x, spot.y);
    }
    return p->cursors[cursor];
}

// The system draws it, so it is never late.
static void show_cursor(GLFWwindow *window, Program *p, int height) {
    const int wanted = (height + 180) / 360, halves = wanted < 3 ? 3 : wanted > HALVES_MOST ? HALVES_MOST : wanted;
    const int cursor = (int)view_cursor(&p->view);
    if (halves != p->cursor_halves)
        forget_cursors(p);
    p->cursor_halves = halves;
    if (cursor == p->cursor)
        return;
    make_cursor(p, cursor);
    glfwSetCursor(window, p->cursors[cursor]); // NULL: that of the system
    p->cursor = cursor;
}

static void motion(GLFWwindow *window, double x, double y) {
    Program *p = glfwGetWindowUserPointer(window);
    to_dots(window, &x, &y);
    if (p->ready)
        view_pointer(&p->view, (int)x, (int)y);
    if (p->menu.page != PAUSE_OFF)
        pause_point(&p->menu, &p->view, menu_point(p, x, y));
}

static void entered(GLFWwindow *window, int inside) {
    Program *p = glfwGetWindowUserPointer(window);
    if (!inside)
        p->view.inside = false;
}

static void mouse(GLFWwindow *window, int button, int action, int mods) {
    Program *p = glfwGetWindowUserPointer(window);
    if (p->menu.page != PAUSE_OFF) {
        if (button == GLFW_MOUSE_BUTTON_LEFT && action == GLFW_PRESS)
            menu_do(p, pause_click(&p->menu, &p->view, menu_point(p, p->view.pointer.x, p->view.pointer.y)));
        return;
    }
    if (p->game.match && button <= GLFW_MOUSE_BUTTON_MIDDLE)
        view_button(&p->view,
                    button == GLFW_MOUSE_BUTTON_LEFT    ? MOUSE_LEFT
                    : button == GLFW_MOUSE_BUTTON_RIGHT ? MOUSE_RIGHT
                                                        : MOUSE_MIDDLE,
                    action == GLFW_PRESS,
                    (mods & GLFW_MOD_SHIFT ? HELD_SHIFT : 0) | (mods & GLFW_MOD_CONTROL ? HELD_CTRL : 0));
}

static void wheel(GLFWwindow *window, double x, double y) {
    Program *p = glfwGetWindowUserPointer(window);
    (void)x;
    p->wheel += y;
    int steps = (int)p->wheel;
    p->wheel -= steps;
    if (steps && p->game.match && p->menu.page == PAUSE_OFF)
        view_wheel(&p->view, steps);
}

static void set_speed(Program *p, int speed) {
    char text[32];
    p->speed = speed;
    snprintf(text, sizeof text, "Speed %d", speed);
    show_note(p, text);
}

static void keyboard(GLFWwindow *window, int key, int scancode, int action, int mods) {
    Program *p = glfwGetWindowUserPointer(window);
    View *v = &p->view;
    (void)scancode;
    // W, A, S, D and Q by their place, for the left hand; the other letters by
    // what is on the key, whatever the layout.
    const unsigned scroll = key == GLFW_KEY_LEFT || key == GLFW_KEY_A    ? SCROLL_LEFT
                            : key == GLFW_KEY_RIGHT || key == GLFW_KEY_D ? SCROLL_RIGHT
                            : key == GLFW_KEY_UP || key == GLFW_KEY_W    ? SCROLL_UP
                            : key == GLFW_KEY_DOWN || key == GLFW_KEY_S  ? SCROLL_DOWN
                                                                         : 0;
    if (action == GLFW_RELEASE)
        v->scroll &= ~scroll;
    if (action != GLFW_PRESS)
        return;
    if (scroll && !(mods & GLFW_MOD_CONTROL) && p->menu.page == PAUSE_OFF) {
        v->scroll |= scroll;
        return;
    }
    if (key == GLFW_KEY_F11 || (key == GLFW_KEY_ENTER && mods & GLFW_MOD_ALT)) {
        switch_display(window, p->place);
        return;
    }
    if (!p->game.match) {
        p->left = key == GLFW_KEY_ESCAPE || key == GLFW_KEY_F10;
        return;
    }
    if (p->menu.page != PAUSE_OFF) {
        menu_key(p, key);
        return;
    }
    if (key == GLFW_KEY_F5 || key == GLFW_KEY_F9) {
        open_menu(p, key == GLFW_KEY_F5 ? PAUSE_SAVE : PAUSE_LOAD, true);
        return;
    }
    if (key == GLFW_KEY_F1) {
        open_menu(p, PAUSE_HELP, true);
        return;
    }
    if (key == GLFW_KEY_F10 || (key == GLFW_KEY_ESCAPE && !view_clear(v))) {
        open_menu(p, PAUSE_MENU, false);
        return;
    }
    const char *name = glfwGetKeyName(key, 0);
    const char letter = name && !name[1] ? *name : 0;
    if (key >= GLFW_KEY_0 && key <= GLFW_KEY_9)
        view_group(v, key - GLFW_KEY_0, mods & GLFW_MOD_CONTROL);
    else if (key == GLFW_KEY_A && mods & GLFW_MOD_CONTROL)
        view_select_all(v);
    else if (scroll) // with Ctrl
        ;
    else if (key == GLFW_KEY_Q)
        view_aim(v);
    else if (key == GLFW_KEY_SPACE)
        view_hit(v);
    else if (key == GLFW_KEY_F2)
        show_text(p, !choices.text);
    else if (key == GLFW_KEY_KP_ADD || key == GLFW_KEY_EQUAL || letter == '+')
        set_speed(p, p->speed < SPEED_MOST ? 2 * p->speed : SPEED_MOST);
    else if (key == GLFW_KEY_KP_SUBTRACT || letter == '-')
        set_speed(p, p->speed > 1 ? p->speed / 2 : 1);
    else if (letter == 'e')
        view_stop(v);
    else if (letter == 'f')
        view_deploy(v);
    else if (letter == 'x')
        view_destruct(v);
    else if (letter == 'c')
        view_capture(v);
    else if (letter == 'h')
        view_hunt(v);
    else if (letter == 'r')
        view_repair(v);
    else if (letter == 'p' || key == GLFW_KEY_PAUSE)
        p->pause = !p->pause;
    else if (letter == 'n' && p->result != MATCH_ON) // as the banner says
        again(p);
}

static void drop(GLFWwindow *window, int count, const char **paths) {
    Program *p = glfwGetWindowUserPointer(window);
    // The pictures that are there stay as they are.
    if (count && !p->ready && settings_link(paths[0], true, p->message))
        open_game(p);
    if (count && p->ready && !p->game.match && !p->mute)
        p->sound = speaker_open(sounds_of(p->house));
}

// What there is to say without the game: the panel, with nothing below it.
static void show_message(Program *p, int width, int height) {
    enum { WIDE = 400 };
    View only = {.width = width, .height = height};
    const int scale = width / WIDE > 1 ? width / WIDE : 1;
    static const char *const lines[] = {"Enhanced needs the files of your Dune II.",
                                        "Drop its folder (the one with DUNE.PAK) on this window."};
    Surface words = {width / scale + 1, height / scale + 1, 0, NULL};
    words.pitch = words.width;
    words.pixels = match_room(NULL, (size_t)words.width * words.height, 1);
    small_text(words, 10, 10, 60, 1, lines[0]);
    small_text(words, 10, 22, 60, 1, lines[1]);
    for (int row = 0, at = 0; row < 4 && p->message[at]; row++) {
        char part[64] = {0};
        snprintf(part, sizeof part, "%.60s", p->message + at);
        at += (int)strlen(part);
        small_text(words, 10, 42 + 10 * row, 60, 1, part);
    }
    for (int i = 0; i < LAYERS; i++) {
        only.layers[i] = (Layer){.picture = words, .scale = scale};
        only.layers[i].colors[0][3] = only.layers[i].colors[1][3] = 255;
        for (int k = 0; k < 3; k++)
            only.layers[i].colors[1][k] = 220;
    }
    layers_show(&only);
    free(words.pixels);
}

static void play_music(Program *p) {
    if (!p->sound || !p->game.match)
        return;
    if (p->result == MATCH_ON)
        p->tune |= music_mood(music_listen(p->game.match, p->view.player), p->house);
    speaker_music(p->tune);
    p->tune = false;
}

static void run(GLFWwindow *window, Program *p) {
    double last = glfwGetTime(), due = 0;
    char status[256];
    Heard heard;
    pacing_init();
    while (!p->left && !glfwWindowShouldClose(window)) {
        poll_window_events(window);
        int w, h;
        glfwGetFramebufferSize(window, &w, &h);
        play_music(p);
        if (!w || !h || glfwGetWindowAttrib(window, GLFW_ICONIFIED)) {
            glfwWaitEventsTimeout(.1);
            last = glfwGetTime();
            continue;
        }
        const double now = glfwGetTime(), seconds = now - last;
        last = now;
        if (!p->ready) {
            show_message(p, w, h);
            glfwSwapBuffers(window);
            glfwWaitEventsTimeout(.05);
            continue;
        }
        view_size(&p->view, w, h);
        if (!p->game.match) {
            if (!(p->saved && load_match(p, p->saved))) // else it says why
                new_match(p);
            if (!p->saved) {
                show_note(p, "F1: help   Esc: menu");
                p->noted += 6; // longer than the others
            }
        }
        if (p->view.menu && p->menu.page == PAUSE_OFF)
            open_menu(p, PAUSE_MENU, false);
        p->view.menu = false;
        if (p->shows && p->menu.page == PAUSE_OFF && (p->shows -= seconds) <= 0) {
            p->shows = 0;
            open_menu(p, PAUSE_RESULTS, true);
        }
        const bool open = p->menu.page != PAUSE_OFF;
        pause_time(&p->menu, seconds < .1 ? seconds : .1);
        if (open || !glfwGetWindowAttrib(window, GLFW_FOCUSED))
            p->view.inside = false, p->view.scroll = 0;
        if (!p->pause && !open)
            due += seconds * TICKS * p->speed;
        for (int i = 0; due >= 1 && i < CATCH_UP * p->speed; i++, due--)
            play_tick(p);
        if (due >= 1) // too much for this computer, or it slept
            due = 0;
        view_step(&p->view, seconds < .1 ? seconds : .1);
        show_cursor(window, p, h);
        ears_listen(&p->ears, &p->view, speaker_speaking(), &heard);
        heard.tick = tick_of(pause_grows(&p->menu) ? SOUND_CREDIT_UP : heard.tick);
        speaker_play(&heard);
        snprintf(status, sizeof status, "%s   %s   %u:%02u   speed %d%s", who(p), where(p), (unsigned)p->game.match->tick / (60 * TICKS),
                 (unsigned)p->game.match->tick / TICKS % 60, p->speed, p->pause ? ", paused" : "");
        p->view.line = status;
        p->view.text = choices.text && !open; // the menu says it below
        p->view.note = open ? NULL : p->pause ? "Paused; P goes on" : now < p->noted ? p->note : NULL;
        p->view.banner = banner(p);
        view_draw(&p->view, due);
        pause_paint(&p->menu, &p->view);
        layers_show(&p->view);
        glfwSwapBuffers(window);
        // Where the driver does not wait for the screen.
        if (glfwGetTime() - now < .003)
            glfwWaitEventsTimeout(.004);
    }
    if (p->tuned)
        settings_save();
    pacing_shutdown();
    glfwSetCursor(window, NULL);
    forget_cursors(p);
}

// Without a window, for a look and for the checks: so many ticks, and what the
// player would see then.
static int picture(Program *p, const char *file, int ticks, int width, int height, int zoom) {
    if (!p->ready) {
        fprintf(stderr, "%s\n", p->message);
        return 2;
    }
    view_size(&p->view, width, height);
    if (zoom)
        view_wheel(&p->view, zoom - p->view.zoom);
    new_match(p);
    view_select_all(&p->view);
    for (int i = 0; i < ticks; i++)
        play_tick(p);
    view_step(&p->view, 1);
    p->view.banner = banner(p);
    view_draw(&p->view, 0);
    uint8_t *rgb = match_room(NULL, (size_t)width * height, 3);
    view_compose(&p->view, rgb);
    FILE *out = fopen(file, "wb");
    bool good = out && fprintf(out, "P6\n%d %d\n255\n", width, height) > 0 &&
                fwrite(rgb, 3, (size_t)width * height, out) == (size_t)width * height;
    if (out && fclose(out))
        good = false;
    free(rgb);
    printf("tick %u sum %016llx\n", (unsigned)p->game.match->tick,
           (unsigned long long)match_sum(p->game.match));
    return good ? 0 : 1;
}

// Every sound once, too soft to hear. A computer without sound is no mistake.
static bool try_sound(const Program *p) {
    const Sound *sounds = sounds_of(p->house);
    int count = 0;
    if (p->mute || !speaker_open(sounds)) {
        puts("sound: none");
        return true;
    }
    for (int i = SOUND_NONE + 1; i < SOUNDS; i++) {
        count += sounds[i].size != 0;
        speaker_play(&(Heard){.effects = {{(SoundId)i, .001f, 0}}, .effect_count = 1});
    }
    speaker_volume(1, 1);
    for (int i = 0; i < 8; i++)
        speaker_music(!i);
    const bool good = speaker_good();
    printf("music: %s\n", music_tune() ? "yes" : "none");
    printf("sound: %d of %d%s\n", count, SOUNDS - 1, good ? "" : ", but OpenAL does not take them");
    return good;
}

// A few pictures in a window that stays hidden, read back from it.
static bool try_window(GLFWwindow *window, Program *p) {
    static const int zooms[] = {1, 2, 3, 5};
    if (!p->ready) {
        fprintf(stderr, "%s\n", p->message);
        return false;
    }
    int w, h;
    glfwGetFramebufferSize(window, &w, &h);
    view_size(&p->view, w, h);
    new_match(p);
    printf("%s, %s, %d credits%s%s\n", who(p), where(p),
           (int)p->game.match->players[0].credits, p->fades ? ", explored map grey" : "", p->worms ? "" : ", no sandworms");
    view_select_all(&p->view);
    for (size_t i = 0; i < sizeof zooms / sizeof *zooms; i++) {
        view_wheel(&p->view, zooms[i] - p->view.zoom);
        p->view.x += .4; // between two dots
        for (int tick = 0; tick < 200; tick++)
            play_tick(p);
        view_draw(&p->view, .5);
        if (!layers_show(&p->view) || !layers_right(&p->view))
            return false;
        glfwSwapBuffers(window);
    }
    bool good = true;
    for (p->cursor_halves = 3; p->cursor_halves <= HALVES_MOST; p->cursor_halves++) {
        for (int i = 0; i < CURSORS; i++)
            good &= make_cursor(p, i);
        forget_cursors(p);
    }
    show_cursor(window, p, h);
    glfwSetCursor(window, NULL);
    forget_cursors(p);
    return good;
}

static Program *begin(const PlaySetup *setup) {
    static Program p;
    p.map = setup->map;
    p.seed = setup->seed;
    p.side = setup->side;
    p.house = setup->house;
    p.opponents = setup->opponents;
    memcpy(p.others, setup->others, sizeof p.others);
    p.credits = setup->credits;
    p.fades = setup->fades;
    p.worms = setup->worms;
    p.watched = setup->watched;
    p.mute = setup->mute;
    p.saves = setup->saves;
    p.saved = setup->saved;
    p.sound = p.tune = false;
    p.menu.page = PAUSE_OFF;
    p.noted = 0;
    p.tuned = false;
    p.speed = 1;
    p.cursor = -1;
    p.pause = p.left = false;
    p.wheel = 0;
    view_open(&p.view, &p.art, 0);
    if (setup->message)
        snprintf(p.message, sizeof p.message, "%s", setup->message);
    else if (!p.ready)
        open_game(&p);
    return &p;
}

static void end(Program *p) {
    view_close(&p->view);
    skirmish_free(&p->game);
}

PlaySetup play_usual(void) {
    return (PlaySetup){.seed = (uint32_t)time(NULL) % 100000, .side = 64, .house = HOUSE_ATREIDES, .opponents = 1,
                       .others = {{HOUSES, NORMAL, 2}, {HOUSES, NORMAL, 3}, {HOUSES, NORMAL, 4}},
                       .credits = START_CREDITS, .worms = true, .saves = "."};
}

int play_picture(const PlaySetup *setup, const char *file, int ticks, int width, int height, int zoom) {
    Program *p = begin(setup);
    const int status = picture(p, file, ticks, width, height, zoom);
    end(p);
    return status;
}

bool play_window(GLFWwindow *window, HostPlace *place, const PlaySetup *setup, bool only_try) {
    Program *p = begin(setup);
    p->place = place;
    glfwSetWindowSizeLimits(window, 640, 400, GLFW_DONT_CARE, GLFW_DONT_CARE);
    glfwSetWindowUserPointer(window, p);
    glfwSetCursorPosCallback(window, motion);
    glfwSetCursorEnterCallback(window, entered);
    glfwSetMouseButtonCallback(window, mouse);
    glfwSetScrollCallback(window, wheel);
    glfwSetKeyCallback(window, keyboard);
    glfwSetCharCallback(window, NULL); // the launcher's would take p for its own
    glfwSetDropCallback(window, drop);
    bool good = layers_init();
    if (good && only_try)
        good = try_window(window, p) && try_sound(p);
    else if (good) {
        speaker_volume(choices.music, choices.sound);
        p->sound = !p->mute && p->ready && speaker_open(sounds_of(p->house));
        run(window, p);
    }
    speaker_close();
    layers_shutdown();
    end(p);
    return good;
}

int enhanced_host_play(const HostCall *call) {
    bool only_try = false, mute = false;
    const char *saves = ".";
    for (int i = 1; i < call->argc; i++) {
        only_try |= !strcmp(call->argv[i], "--script");
        mute |= !strcmp(call->argv[i], "--mute");
        if (!strcmp(call->argv[i], "--saves") && i + 1 < call->argc)
            saves = call->argv[++i];
    }
    if (!call->window) {
        fprintf(stderr, "Enhanced needs a window\n");
        return 2;
    }
    PlaySetup setup = play_usual();
    setup.house = played[choices.house];
    setup.opponents = choices.opponents;
    for (int i = 0; i < OPPONENTS_MOST; i++)
        setup.others[i] = (Side){choices.others[i].house < PLAYED ? played[choices.others[i].house] : HOUSES,
                                 (Difficulty)choices.others[i].difficulty, choices.others[i].team};
    setup.map = choices.map;
    setup.side = choices.side;
    setup.credits = choices.credits;
    setup.fades = choices.fog;
    setup.worms = choices.worms;
    setup.mute = mute;
    setup.saves = saves;
    setup.saved = choices.saved;
    return play_window(call->window, call->place, &setup, only_try) ? 0 : 1;
}
