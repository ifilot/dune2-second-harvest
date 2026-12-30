// Enhanced by itself, as long as it is being made: a program beside the
// launcher that plays a match against the computer (skirmish.h).
#include "app/settings.h"
#include "layers.h"
#include "platform/display.h"
#include "platform/events.h"
#include "platform/video.h"
#include "skirmish.h"
#include "view.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

enum { SPEED_MOST = 8, OPPONENTS_MOST = 3, CATCH_UP = 6 }; // ticks at once, for each step of the speed

typedef struct {
    Skirmish game;
    View view;
    Art art;
    HostPlace place;
    bool ready;   // the pictures are there
    uint32_t seed;
    int side, speed;
    House house;
    int opponents;
    bool watched; // the computer plays for everybody
    Result result;
    bool pause;
    double wheel; // what is left of a whole step
    GLFWcursor *cursors[CURSORS]; // as they are needed
    int cursor_halves, cursor;    // their size; and the one that is shown, or -1
    char message[STORE_REASON + 80];
} Program;

static const House played[] = {HOUSE_HARKONNEN, HOUSE_ATREIDES, HOUSE_ORDOS};
static const char *const house_names[] = {"Harkonnen", "Atreides", "Ordos"};
enum { PLAYED = sizeof played / sizeof *played };

// Some landscapes have no place for everybody: the next one then.
static void new_match(Program *p) {
    Skirmish next = {0};
    for (int tries = 0; tries < 20 && !next.match; tries++, p->seed += !next.match)
        next = skirmish_new(&(SkirmishSetup){.seed = p->seed,
                                             .side = p->side,
                                             .house = p->house,
                                             .players = p->opponents + 1,
                                             .watched = p->watched,
                                             .credits = START_CREDITS,
                                             .peace = START_PEACE});
    if (!next.match)
        match_fail("no map of this size has room for the players");
    skirmish_free(&p->game);
    p->game = next;
    p->result = MATCH_ON;
    p->view.banner = NULL;
    view_match(&p->view, next.match, next.start);
}

// The match goes on after it was decided, for who wants to look around.
static void play_tick(Program *p) {
    skirmish_tick(&p->game);
    if (p->result == MATCH_ON && p->game.match->tick % TICKS == 0) {
        p->result = skirmish_result(&p->game, 0);
        p->view.banner = p->result == MATCH_WON ? "You have won!  N: again" : p->result == MATCH_LOST ? "You have lost.  N: again" : NULL;
    }
}

static const char *house_name(House house) {
    for (int i = 0; i < PLAYED; i++)
        if (played[i] == house)
            return house_names[i];
    return "";
}

static void open_game(Program *p) {
    p->ready = art_load(&p->art, p->message);
}

static void error(int code, const char *what) { fprintf(stderr, "GLFW %d: %s\n", code, what); }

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
}

static void entered(GLFWwindow *window, int inside) {
    Program *p = glfwGetWindowUserPointer(window);
    if (!inside)
        p->view.inside = false;
}

static void mouse(GLFWwindow *window, int button, int action, int mods) {
    Program *p = glfwGetWindowUserPointer(window);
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
    if (steps && p->game.match)
        view_wheel(&p->view, steps);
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
    if (scroll && !(mods & GLFW_MOD_CONTROL)) {
        v->scroll |= scroll;
        return;
    }
    if (key == GLFW_KEY_F11 || (key == GLFW_KEY_ENTER && mods & GLFW_MOD_ALT)) {
        switch_display(window, &p->place);
        return;
    }
    if (!p->game.match) {
        if (key == GLFW_KEY_ESCAPE)
            glfwSetWindowShouldClose(window, GLFW_TRUE);
        return;
    }
    const char *name = glfwGetKeyName(key, 0);
    const char letter = name && !name[1] ? *name : 0;
    if (key >= GLFW_KEY_0 && key <= GLFW_KEY_9)
        view_group(v, key - GLFW_KEY_0, mods & GLFW_MOD_CONTROL);
    else if (key == GLFW_KEY_ESCAPE)
        view_clear(v);
    else if (key == GLFW_KEY_A && mods & GLFW_MOD_CONTROL)
        view_select_all(v);
    else if (scroll) // with Ctrl
        ;
    else if (key == GLFW_KEY_Q)
        view_aim(v);
    else if (key == GLFW_KEY_SPACE)
        view_hit(v);
    else if (key == GLFW_KEY_F1)
        v->help = !v->help;
    else if (key == GLFW_KEY_KP_ADD || key == GLFW_KEY_EQUAL || letter == '+')
        p->speed = p->speed < SPEED_MOST ? 2 * p->speed : SPEED_MOST;
    else if (key == GLFW_KEY_KP_SUBTRACT || letter == '-')
        p->speed = p->speed > 1 ? p->speed / 2 : 1;
    else if (letter == 'e')
        view_stop(v);
    else if (letter == 'f')
        view_deploy(v);
    else if (letter == 'x')
        view_destruct(v);
    else if (letter == 'p' || key == GLFW_KEY_PAUSE)
        p->pause = !p->pause;
    else if (letter == 'n') {
        p->seed = p->seed * 1664525u + 1013904223u;
        new_match(p);
    } else if (letter == 'h') {
        for (int i = 0; i < PLAYED; i++)
            if (played[i] == p->house) {
                p->house = played[(i + 1) % PLAYED];
                break;
            }
        new_match(p);
    } else if (letter == 'o') {
        p->opponents = p->opponents % OPPONENTS_MOST + 1;
        new_match(p);
    } else if (letter == 'm') {
        p->side = p->side == 64 ? 96 : p->side == 96 ? 128 : p->side == 128 ? 256 : 64;
        new_match(p);
    }
}

static void drop(GLFWwindow *window, int count, const char **paths) {
    Program *p = glfwGetWindowUserPointer(window);
    // The pictures that are there stay as they are.
    if (count && !p->ready && settings_link(paths[0], true, p->message))
        open_game(p);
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

static void run(GLFWwindow *window, Program *p) {
    double last = glfwGetTime(), due = 0, counted = last, slowest = 0;
    int frames = 0;
    char numbers[96] = "", status[256];
    pacing_init();
    while (!glfwWindowShouldClose(window)) {
        poll_window_events(window);
        int w, h;
        glfwGetFramebufferSize(window, &w, &h);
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
        if (!p->game.match)
            new_match(p);
        if (!glfwGetWindowAttrib(window, GLFW_FOCUSED))
            p->view.inside = false, p->view.scroll = 0;
        if (!p->pause)
            due += seconds * TICKS * p->speed;
        for (int i = 0; due >= 1 && i < CATCH_UP * p->speed; i++, due--)
            play_tick(p);
        if (due >= 1) // too much for this computer, or it slept
            due = 0;
        view_step(&p->view, seconds < .1 ? seconds : .1);
        show_cursor(window, p, h);
        snprintf(status, sizeof status, "%s against %d   map %d by %d, number %u   %u:%02u   speed %d%s%s", house_name(p->house),
                 p->opponents, p->side, p->side, (unsigned)p->seed,
                 (unsigned)p->game.match->tick / (60 * TICKS), (unsigned)p->game.match->tick / TICKS % 60, p->speed, p->pause ? ", paused" : "", numbers);
        p->view.line = status;
        view_draw(&p->view, due);
        const double worked = glfwGetTime() - now;
        slowest = worked > slowest ? worked : slowest;
        layers_show(&p->view);
        glfwSwapBuffers(window);
        // Where the driver does not wait for the screen.
        if (glfwGetTime() - now < .003)
            glfwWaitEventsTimeout(.004);
        frames++;
        if (now - counted >= 1) {
            snprintf(numbers, sizeof numbers, "   %d pictures a second, %.1f ms at most",
                     (int)(frames / (now - counted) + .5), 1000 * slowest);
            counted = now;
            frames = 0;
            slowest = 0;
        }
    }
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

static const char usage[] =
    "enhanced [--game DIR] [--map NUMBER] [--side N] [--house NAME]\n"
    "         [--opponents N] [--watch] [--full-screen]\n"
    "  --game DIR   the folder of Dune II, this time only. Without it the one\n"
    "               in second-harvest.cfg beside the program; or drop the\n"
    "               folder on the window\n"
    "  --map        the number of the landscape\n"
    "  --side       of the map in tiles, a multiple of 4 from 32 on\n"
    "  --house      harkonnen, atreides or ordos\n"
    "  --opponents  1 to 3 of them\n"
    "  --watch      the computer plays for you too\n"
    "  --picture FILE [--ticks N] [--size WIDTHxHEIGHT] [--zoom N]\n"
    "               no window: the picture after so many ticks, PPM\n"
    "  --try        a hidden window: does OpenGL show what it should?\n";

int main(int argc, char **argv) {
    static Program p = {.side = 64, .speed = 1, .house = HOUSE_ATREIDES, .opponents = 1, .cursor = -1};
    const char *file = NULL;
    int ticks = 0, width = 1280, height = 720, zoom = 0;
    bool full = false, hidden = false, linked = settings_read(argv[0], p.message);
    p.seed = (uint32_t)time(NULL) % 100000;
    for (int i = 1; i < argc; i++) {
        const char *word = argv[i], *value = i + 1 < argc ? argv[i + 1] : "";
        i++;
        if (!strcmp(word, "--game"))
            linked = settings_link(value, false, p.message);
        else if (!strcmp(word, "--map"))
            p.seed = (uint32_t)strtoul(value, NULL, 10);
        else if (!strcmp(word, "--side"))
            p.side = atoi(value);
        else if (!strcmp(word, "--opponents"))
            p.opponents = atoi(value);
        else if (!strcmp(word, "--house"))
            p.house = *value == 'h' ? HOUSE_HARKONNEN : *value == 'o' ? HOUSE_ORDOS : HOUSE_ATREIDES;
        else if (!strcmp(word, "--picture"))
            file = value;
        else if (!strcmp(word, "--ticks"))
            ticks = atoi(value);
        else if (!strcmp(word, "--zoom"))
            zoom = atoi(value);
        else if (!strcmp(word, "--size") && sscanf(value, "%dx%d", &width, &height) == 2 &&
                 width > 0 && height > 0 && width <= 16384 && height <= 16384)
            ;
        else if (i--, !strcmp(word, "--full-screen"))
            full = true;
        else if (!strcmp(word, "--watch"))
            p.watched = true;
        else if (!strcmp(word, "--try"))
            hidden = true;
        else {
            fputs(usage, stdout);
            return strcmp(word, "--help") ? 2 : 0;
        }
    }
    if (p.opponents < 1 || p.opponents > OPPONENTS_MOST) {
        fprintf(stderr, "--opponents takes 1 to %d\n", OPPONENTS_MOST);
        return 2;
    }
    if (p.side < MAP_LEAST || p.side % 4 || p.side > 1024) {
        fprintf(stderr, "--side takes a multiple of 4 from %d to 1024\n", MAP_LEAST);
        return 2;
    }
    view_open(&p.view, &p.art, 0);
    if (linked)
        open_game(&p);
    if (file)
        return picture(&p, file, ticks, width, height, zoom);
    glfwSetErrorCallback(error);
    if (!glfwInit())
        return 1;
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
    glfwWindowHint(GLFW_VISIBLE, !hidden);
    int x, y, w = 1280, h = 720;
    GLFWmonitor *monitor = glfwGetPrimaryMonitor();
    if (monitor && !hidden) { // most of the screen
        glfwGetMonitorWorkarea(monitor, &x, &y, &w, &h);
        w = w * 5 / 6;
        h = h * 5 / 6;
    }
    GLFWwindow *window = glfwCreateWindow(w, h, "Second Harvest: Enhanced", NULL, NULL);
    bool good = false;
    if (window) {
        glfwMakeContextCurrent(window);
        glfwSwapInterval(1);
        glfwSetWindowSizeLimits(window, 640, 400, GLFW_DONT_CARE, GLFW_DONT_CARE);
        glfwSetWindowUserPointer(window, &p);
        glfwSetCursorPosCallback(window, motion);
        glfwSetCursorEnterCallback(window, entered);
        glfwSetMouseButtonCallback(window, mouse);
        glfwSetScrollCallback(window, wheel);
        glfwSetKeyCallback(window, keyboard);
        glfwSetDropCallback(window, drop);
        if (full)
            switch_display(window, &p.place);
        good = layers_init();
        if (good && hidden)
            good = try_window(window, &p);
        else if (good)
            run(window, &p);
        layers_shutdown();
        glfwDestroyWindow(window);
    }
    glfwTerminate();
    if (!good && !hidden)
        fprintf(stderr, "Enhanced needs OpenGL 3.3.\n");
    view_close(&p.view);
    skirmish_free(&p.game);
    return !good;
}
