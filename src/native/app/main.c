// The launcher: the window, the menu (menu.c, look.c) and the command line.
// It runs the engines (engines.c) and knows nothing else of the game.
#include "app/backdrop.h"
#include "app/blur.h"
#include "app/engines.h"
#include "app/look.h"
#include "app/rehearse.h"
#include "app/screen.h"
#include "app/settings.h"
#include "platform/display.h"
#include "platform/events.h"
#include "platform/video.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    Menu menu;
    HostPlace place; // of the window, while it has the whole screen
    bool moved;
    double x, y; // of the pointer, when it has moved
} App;

static App *app_of(GLFWwindow *window) { return glfwGetWindowUserPointer(window); }

static void error(int code, const char *message) {
    fprintf(stderr, "GLFW %d: %s\n", code, message);
}

static void character(GLFWwindow *window, unsigned codepoint) {
    Menu *m = &app_of(window)->menu;
    if (m->page == PAGE_FILES)
        files_type(m, codepoint);
}

static MenuItem item_at(GLFWwindow *window, double x, double y) {
    int w, h, fw, fh;
    glfwGetWindowSize(window, &w, &h);
    glfwGetFramebufferSize(window, &fw, &fh);
    if (!w || !h || x < 0 || y < 0)
        return NO_ITEM;
    Point pixel = {(int)(x * fw / w), (int)(y * fh / h)};
    const Point size = look_size(fw, fh);
    Rect view = viewport(fw, fh, size.x, size.y);
    return look_item(&app_of(window)->menu, logical_point(view, size.x, size.y, pixel));
}

// Many movements can come in one frame. The last counts, but a button or key
// is not to overtake it.
static void motion(GLFWwindow *window, double x, double y) {
    App *app = app_of(window);
    app->x = x;
    app->y = y;
    app->moved = true;
}

static void flush_motion(GLFWwindow *window) {
    App *app = app_of(window);
    if (app->moved)
        menu_point(&app->menu, item_at(window, app->x, app->y), false);
    app->moved = false;
}

static void mouse(GLFWwindow *window, int button, int action, int mods) {
    (void)mods;
    Menu *m = &app_of(window)->menu;
    flush_motion(window);
    if (action != GLFW_PRESS)
        return;
    double x, y;
    glfwGetCursorPos(window, &x, &y);
    if (button == GLFW_MOUSE_BUTTON_LEFT)
        menu_point(m, item_at(window, x, y), true);
    else if (button == GLFW_MOUSE_BUTTON_RIGHT)
        menu_key(m, KEY_BACK);
}

static void keyboard(GLFWwindow *window, int key, int scan, int action, int mods) {
    (void)scan;
    App *app = app_of(window);
    Menu *m = &app->menu;
    if (action == GLFW_RELEASE || (action == GLFW_REPEAT && key != GLFW_KEY_BACKSPACE &&
                                   (key < GLFW_KEY_RIGHT || key > GLFW_KEY_UP)))
        return;
    flush_motion(window);
    if (key == GLFW_KEY_F11) {
        m->full_screen = !m->full_screen;
        return;
    }
    if (m->page == PAGE_FILES) {
        if (key == GLFW_KEY_V && mods & GLFW_MOD_CONTROL) {
            const char *text = glfwGetClipboardString(window);
            if (text)
                files_paste(m, text);
        } else if (key == GLFW_KEY_BACKSPACE || key == GLFW_KEY_ESCAPE || key == GLFW_KEY_ENTER ||
                   key == GLFW_KEY_KP_ENTER)
            files_type(m, key == GLFW_KEY_BACKSPACE ? 8 : key == GLFW_KEY_ESCAPE ? 27 : 13);
        return;
    }
    switch (key) {
    case GLFW_KEY_ESCAPE: menu_key(m, KEY_BACK); break;
    case GLFW_KEY_ENTER:
    case GLFW_KEY_KP_ENTER:
    case GLFW_KEY_SPACE: menu_key(m, KEY_ACCEPT); break;
    case GLFW_KEY_UP: menu_key(m, KEY_UP); break;
    case GLFW_KEY_DOWN: menu_key(m, KEY_DOWN); break;
    case GLFW_KEY_LEFT: menu_key(m, KEY_LEFT); break;
    case GLFW_KEY_RIGHT: menu_key(m, KEY_RIGHT); break;
    default: break;
    }
}

// A folder, or a file in it, dropped on the window.
static void drop(GLFWwindow *window, int count, const char **paths) {
    if (count)
        files_try(&app_of(window)->menu, paths[0]);
}

// The callbacks and limits of the launcher. An engine has set its own.
static void take_window(GLFWwindow *window, App *app, bool menu) {
    glfwSetWindowUserPointer(window, app);
    glfwSetKeyCallback(window, keyboard);
    glfwSetCharCallback(window, character);
    glfwSetCursorPosCallback(window, motion);
    glfwSetCursorEnterCallback(window, NULL);
    glfwSetMouseButtonCallback(window, mouse);
    glfwSetScrollCallback(window, NULL);
    glfwSetDropCallback(window, drop);
    glfwSetWindowRefreshCallback(window, NULL);
    glfwSetInputMode(window, GLFW_LOCK_KEY_MODS, GLFW_FALSE);
    glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
    // The window must hold the menu at least once, or that of an engine.
    glfwSetWindowSizeLimits(window, menu ? LOOK_WIDTH : 320, menu ? LOOK_HEIGHT : 200,
                            GLFW_DONT_CARE, GLFW_DONT_CARE);
}

// ---- The battle behind the menu ----

enum { STILL, MOVING, NONE };
static int battle_state; // NONE: it could not be started
static int battle_number;

static void battle_stop(void) {
    backdrop_stop();
    battle_state = STILL;
}

// Its newest picture, soft, for screen.c, and where the camera is by now.
static void battle_step(double seconds) {
    static uint8_t sharp[3 * BACKDROP_WIDTH * BACKDROP_HEIGHT], soft[sizeof sharp];
    static uint8_t changed[BACKDROP_BLOCKS];
    double x, y;
    backdrop_camera(seconds, &x, &y);
    screen_camera((float)x, (float)y, CAMERA_WIDTH, CAMERA_HEIGHT);
    if (battle_state == STILL) {
        battle_state = backdrop_start() ? MOVING : NONE;
        battle_number = 0;
    }
    if (battle_state != MOVING || !backdrop_frame(sharp, changed))
        return;
    blur_changed(sharp, soft, BACKDROP_WIDTH, BACKDROP_HEIGHT, BATTLE_SOFT, changed);
    screen_back(soft, BACKDROP_WIDTH, BACKDROP_HEIGHT, backdrop_battle() != battle_number);
    battle_number = backdrop_battle();
}

// ---- The program ----

typedef struct {
    const Engine *engines[16]; // to play, one after another
    int count, status;         // of the last one
    bool unlinked, no_battle;
    bool this_time;             // the folder is not remembered
    int questions, full;        // of this start: 1, 0, or -1 for what is remembered
    char message[STORE_REASON]; // about the folder of the game
} Options;

static bool is_full(GLFWwindow *window) { return glfwGetWindowMonitor(window) != NULL; }

// As the menu has it. A window that is hidden for a check stays so.
static void set_screen(GLFWwindow *window, App *app) {
    static bool said;
    if (!rehearse_active()) {
        if (is_full(window) != app->menu.full_screen)
            switch_display(window, &app->place);
        app->menu.full_screen = is_full(window);
    } else if (said != app->menu.full_screen) {
        said = app->menu.full_screen;
        printf("full screen: %s\n", said ? "on" : "off");
        fflush(stdout);
    }
}

// The menu, or the engines of the command line and then the end.
static bool run(GLFWwindow *window, Options *options) {
    static App app;
    Surface screen = {0}; // as large as the window asks for
    Menu *m = &app.menu;
    const Engine *first = options->count ? options->engines[0] : NULL;
    m->questions = options->questions != 0;
    m->full_screen = options->full > 0;
    m->ask_screen = options->full < 0;
    m->unlink = battle_stop;
    menu_open(m, !options->unlinked, options->message);
    if (options->this_time && m->page == PAGE_SCREEN)
        m->page = PAGE_TOP, m->item = TOP_CLASSIC;
    if (first && *engine_missing(first)) {
        files_open(m, *options->message ? options->message : engine_missing(first));
        options->count = 0;
    }
    const bool menu = !options->count;
    int played = 0;
    float light = look_light(m);
    bool good = true;
    take_window(window, &app, menu);
    pacing_init();
    double origin = glfwGetTime();
    while (!m->quit && !glfwWindowShouldClose(window)) {
        if (!menu) {
            if (played == options->count)
                break;
            m->launch = options->engines[played++];
        }
        set_screen(window, &app);
        if (m->launch) {
            // It takes the window and gives it back at its end.
            const Engine *engine = m->launch;
            m->launch = NULL;
            battle_stop();
            screen_shutdown();
            options->status = engine_play(engine, window, &app.place, m->questions);
            if (glfwWindowShouldClose(window))
                break;
            glfwMakeContextCurrent(window);
            glfwSwapInterval(1);
            if (!screen_init()) {
                good = false;
                break;
            }
            take_window(window, &app, menu);
            if (!rehearse_active())
                m->full_screen = is_full(window); // F11 works in the game too
            if (options->status)
                snprintf(m->message, sizeof m->message, "%s%s ended with an error (%d).",
                         engine == &enhanced ? "" : "Classic ", engine->name, options->status);
            m->entered = m->tick;
            origin = glfwGetTime() - m->tick / 60.0;
            continue;
        }
        double now = (wait_for_tick(origin, m->tick + 1) - origin) * 60;
        // Not to catch up after sleep or a stop in the debugger.
        if (now > m->tick + 60) {
            origin += (now - m->tick - 60) / 60;
            now = m->tick + 60;
        }
        // A rehearsal counts pictures: one tick for each, however late it is.
        if (rehearse_active() && now >= m->tick + 2) {
            origin += (now - m->tick - 1) / 60;
            now = m->tick + 1.5;
        }
        m->tick = (uint64_t)now;
        poll_window_events(window);
        flush_motion(window);
        int w, h;
        glfwGetFramebufferSize(window, &w, &h);
        if (!w || !h || glfwGetWindowAttrib(window, GLFW_ICONIFIED)) {
            glfwWaitEventsTimeout(.1);
            continue;
        }
        if (!options->no_battle)
            battle_step((rehearse_active() ? (double)m->tick : now) / 60);
        const Point size = look_size(w, h);
        if (size.x != screen.width || size.y != screen.height) {
            free(screen.pixels);
            screen = (Surface){size.x, size.y, size.x, malloc((size_t)size.x * size.y)};
            if (!screen.pixels) {
                good = false;
                break;
            }
        }
        look_draw(m, screen);
        const float change = look_light(m) - light;
        light += change < .004f && change > -.004f ? change : change / 8;
        uint64_t age = m->tick - m->entered;
        float level = age >= 15 ? 1 : age / 15.f;
        if (!screen_draw(w, h, screen, look_colors, look_ground, light, level, glfwGetTime())) {
            good = false;
            break;
        }
        if (rehearse_active() && !rehearse_step(window, screen, look_colors, look_ground))
            break;
        glfwSwapBuffers(window);
    }
    free(screen.pixels);
    battle_stop();
    pacing_shutdown();
    return good && !rehearse_failed();
}

static const char usage[] =
    "dune2 [--engine ID]...\n"
    "  The engines are classic100 (Classic 1.0.0), classic107 (Classic 1.0.7),\n"
    "  classic107plus (1.0.7+, with corrections of ours) and enhanced.\n"
    "  Several play one after another. Without --engine there is a menu.\n"
    "  --link DIR      use the game in this folder and remember it\n"
    "  --game DIR      use it this time only\n"
    "  --saves DIR     where the engines write, each in a folder of its own\n"
    "                  (default: saves beside the program)\n"
    "  --mute          no sound\n"
    "  --full-screen   or --window, whatever is remembered from the menu; F11 switches\n"
    "  --manual-questions  or --no-manual-questions, likewise: the original asks\n"
    "                  questions about its manual\n"
    "  --no-battle     a plain ground behind the menu\n"
    "  --scale N       size of the window, N pixels for one of the game\n"
    "  --version --help\n"
    "For the engines, to test them:\n"
    "  --headless --script FILE --virtual-clock --clock 'YYYY-MM-DD HH:MM:SS'\n"
    "  --record FILE --sound-log FILE --wav FILE --tall -- ARGUMENTS\n";

static bool given(const char *word, const char *option, int i, int argc) {
    if (strcmp(word, option))
        return false;
    if (i + 1 < argc)
        return true;
    fprintf(stderr, "%s needs a value\n", option);
    exit(2);
}

static int run_headless(const Options *options) {
    int status = options->count ? 0 : 2;
    if (!options->count)
        fprintf(stderr, "--headless needs --engine\n");
    for (int i = 0; i < options->count && !status; i++) {
        const Engine *engine = options->engines[i];
        if (*engine_missing(engine)) {
            fprintf(stderr, "%s: %s\n", engine->id,
                    *options->message ? options->message : engine_missing(engine));
            return 2;
        }
        status = engine_play(engine, NULL, NULL, options->questions != 0);
    }
    return status < 0 ? 1 : status;
}

int main(int argc, char **argv) {
    static Options options = {.questions = -1, .full = -1};
    bool headless = false, tall = false, keep = false;
    int scale = 0;
    char *saves = NULL, *folder = NULL;
    for (int i = 1; i < argc; i++) {
        char *word = argv[i];
        if (given(word, "--engine", i, argc)) {
            const Engine *engine = find_engine(argv[++i]);
            if (!engine || !engine->play) {
                fprintf(stderr, "Unknown engine: %s. There are", argv[i]);
                for (int e = 0; e < engine_count; e++)
                    if (engines[e].play)
                        fprintf(stderr, " %s", engines[e].id);
                fprintf(stderr, " %s\n", enhanced.id);
                return 2;
            }
            if (options.count == sizeof options.engines / sizeof *options.engines)
                return 2;
            options.engines[options.count++] = engine;
        } else if (given(word, "--link", i, argc) || given(word, "--game", i, argc)) {
            keep = !strcmp(word, "--link");
            folder = argv[++i];
        } else if (given(word, "--saves", i, argc))
            saves = argv[++i];
        else if (given(word, "--scale", i, argc)) {
            scale = atoi(argv[++i]);
            if (scale < 1 || scale > 16) {
                fprintf(stderr, "--scale takes a number from 1 to 16\n");
                return 2;
            }
        } else if (given(word, "--script", i, argc) || given(word, "--clock", i, argc) ||
                   given(word, "--record", i, argc) || given(word, "--sound-log", i, argc) ||
                   given(word, "--wav", i, argc)) {
            engine_option(word);
            engine_option(argv[++i]);
        } else if (given(word, "--rehearse", i, argc)) {
            if (!rehearse_open(argv[++i])) {
                perror(argv[i]);
                return 2;
            }
        } else if (!strcmp(word, "--headless") || !strcmp(word, "--virtual-clock") ||
                   !strcmp(word, "--tall") || !strcmp(word, "--mute")) {
            headless |= !strcmp(word, "--headless");
            tall |= !strcmp(word, "--tall");
            engine_option(word);
        } else if (!strcmp(word, "--manual-questions") || !strcmp(word, "--no-manual-questions"))
            options.questions = !strcmp(word, "--manual-questions");
        else if (!strcmp(word, "--full-screen") || !strcmp(word, "--window"))
            options.full = !strcmp(word, "--full-screen");
        else if (!strcmp(word, "--no-battle"))
            options.no_battle = true;
        else if (!strcmp(word, "--")) {
            while (i < argc)
                engine_option(argv[i++]);
        } else if (!strcmp(word, "--version")) {
            puts("Dune II: Second Harvest " DUNE_VERSION);
            return 0;
        } else {
            fputs(usage, stdout);
            return strcmp(word, "--help") ? 2 : 0;
        }
    }
    if (!engine_saves(argv[0], saves)) {
        fprintf(stderr, "The folder for saved games has too long a name\n");
        return 2;
    }
    options.unlinked = !settings_read(argv[0], options.message);
    if (options.questions < 0)
        options.questions = choices.questions;
    if (options.full < 0)
        options.full = choices.full_screen;
    if (folder && !settings_link(folder, keep, options.message)) {
        fprintf(stderr, "%s: %s\n", folder, options.message);
        return 2;
    }
    if (folder) {
        options.unlinked = false;
        options.this_time = !keep;
        if (*options.message)
            fprintf(stderr, "%s\n", options.message);
    }
    if (headless)
        return run_headless(&options);
    glfwSetErrorCallback(error);
    if (!glfwInit())
        return 1;
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
    glfwWindowHint(GLFW_VISIBLE, !rehearse_active());
    if (!scale) {
        scale = 3;
        GLFWmonitor *monitor = glfwGetPrimaryMonitor();
        if (monitor) {
            int w, h;
            glfwGetMonitorWorkarea(monitor, NULL, NULL, &w, &h);
            if (w >= 1296 && h >= 844)
                scale = 4;
            else if (w < 976 || h < 644)
                scale = 2;
        }
    }
    GLFWwindow *window = glfwCreateWindow(320 * scale, (tall ? 240 : 200) * scale,
                                          "Dune II: Second Harvest", NULL, NULL);
    bool good = false;
    if (window) {
        glfwMakeContextCurrent(window);
        glfwSwapInterval(1);
        if (screen_init()) {
            good = run(window, &options);
            screen_shutdown();
        }
        glfwDestroyWindow(window);
    }
    glfwTerminate();
    if (!good)
        fprintf(stderr, "The launcher failed. It needs OpenGL 3.3.\n");
    return !good || options.status < 0 ? 1 : options.count ? options.status : 0;
}
