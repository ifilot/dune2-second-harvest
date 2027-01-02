// Enhanced by itself, for work on it: a program beside the launcher, with
// options for the match and for the checks. The launcher starts the same
// (play.h) from its menu.
#include "app/maps.h"
#include "app/settings.h"
#include "match.h"
#include "platform/display.h"
#include "platform/events.h"
#include "play.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void error(int code, const char *what) { fprintf(stderr, "GLFW %d: %s\n", code, what); }

static const char usage[] =
    "enhanced [--game DIR] [--map NUMBER] [--side N] [--land NAME] [--house NAME]\n"
    "         [--opponents N] [--difficulty NAME] [--grey] [--watch]\n"
    "         [--opponent N HOUSE DIFFICULTY TEAM] [--full-screen] [--mute]\n"
    "         [--saves DIR]\n"
    "  --game DIR   the folder of Dune II, this time only. Without it the one\n"
    "               in second-harvest.cfg beside the program; or drop the\n"
    "               folder on the window\n"
    "  --map        the number of the landscape\n"
    "  --land NAME  one of the maps in src/native/maps instead, by its file\n"
    "  --side       of the map in tiles, a multiple of 4 from 32 on\n"
    "  --house      harkonnen, atreides or ordos\n"
    "  --opponents  1 to 3 of them\n"
    "  --difficulty easy, normal or hard, for all of them\n"
    "  --opponent   one of them by itself: 1 to 3, its house or any, how well\n"
    "               it plays, and its team, 1 (yours) to 4\n"
    "  --grey       explored ground turns grey where nobody of yours is\n"
    "  --no-worms   no sandworms\n"
    "  --watch      the computer plays for you too\n"
    "  --mute       no sound\n"
    "  --saves DIR  where the matches are saved; else the present folder\n"
    "  --picture FILE [--ticks N] [--size WIDTHxHEIGHT] [--zoom N]\n"
    "               no window: the picture after so many ticks, PPM\n"
    "  --try        a hidden window: does OpenGL show what it should?\n";

static House house_of(const char *name) {
    return *name == 'h' ? HOUSE_HARKONNEN : *name == 'o' ? HOUSE_ORDOS : !strcmp(name, "any") ? HOUSES : HOUSE_ATREIDES;
}

static Difficulty difficulty_of(const char *name) { return *name == 'e' ? EASY : *name == 'h' ? HARD : NORMAL; }

int main(int argc, char **argv) {
    static char message[STORE_REASON];
    static HostPlace place;
    PlaySetup p = play_usual();
    const char *file = NULL;
    int ticks = 0, width = 1280, height = 720, zoom = 0;
    bool full = false, hidden = false, linked = settings_read(argv[0], message);
    for (int i = 1; i < argc; i++) {
        const char *word = argv[i], *value = i + 1 < argc ? argv[i + 1] : "";
        i++;
        if (!strcmp(word, "--game"))
            linked = settings_link(value, false, message);
        else if (!strcmp(word, "--map"))
            p.seed = (uint32_t)strtoul(value, NULL, 10);
        else if (!strcmp(word, "--land") && map_find(value) >= 0)
            p.map = map_find(value) + 1;
        else if (!strcmp(word, "--side"))
            p.side = atoi(value);
        else if (!strcmp(word, "--saves"))
            p.saves = value;
        else if (!strcmp(word, "--opponents"))
            p.opponents = atoi(value);
        else if (!strcmp(word, "--difficulty"))
            for (int k = 0; k < OPPONENTS_MOST; k++)
                p.others[k].difficulty = difficulty_of(value);
        else if (!strcmp(word, "--opponent") && i + 3 < argc && atoi(value) >= 1 && atoi(value) <= OPPONENTS_MOST &&
                 atoi(argv[i + 3]) >= YOUR_TEAM && atoi(argv[i + 3]) <= OPPONENTS_MOST + 1) {
            p.others[atoi(value) - 1] = (Side){house_of(argv[i + 1]), difficulty_of(argv[i + 2]), atoi(argv[i + 3])};
            i += 3;
        }
        else if (!strcmp(word, "--house"))
            p.house = *value == 'a' ? HOUSE_ATREIDES : house_of(value);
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
        else if (!strcmp(word, "--grey"))
            p.fades = true;
        else if (!strcmp(word, "--no-worms"))
            p.worms = false;
        else if (!strcmp(word, "--watch"))
            p.watched = true;
        else if (!strcmp(word, "--mute"))
            p.mute = true;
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
    if (!play_enemies(p.others, p.opponents)) {
        fprintf(stderr, "All of them are in your team: there is nobody to fight\n");
        return 2;
    }
    if (p.side < MAP_LEAST || p.side % 4 || p.side > 1024) {
        fprintf(stderr, "--side takes a multiple of 4 from %d to 1024\n", MAP_LEAST);
        return 2;
    }
    if (!linked)
        p.message = message;
    if (file)
        return play_picture(&p, file, ticks, width, height, zoom);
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
        if (full)
            switch_display(window, &place);
        good = play_window(window, &place, &p, hidden);
        glfwDestroyWindow(window);
    }
    glfwTerminate();
    if (!good && !hidden)
        fprintf(stderr, "Enhanced needs OpenGL 3.3.\n");
    return !good;
}
