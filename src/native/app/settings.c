#define _XOPEN_SOURCE 700
#include "settings.h"
#include "maps.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#endif

enum { USUAL_HOUSE = 1, USUAL_OPPONENTS = 1, USUAL_DIFFICULTY = 1, ANY_HOUSE = 3, USUAL_SIDE = 64, USUAL_CREDITS = 2500, USUAL_FOG = 0, USUAL_WORMS = 1 };
enum { USUAL_MUSIC = 8, USUAL_SOUND = 10, LOUDEST = 10 };
Choices choices = {.questions = -1, .full_screen = -1, .house = USUAL_HOUSE, .opponents = USUAL_OPPONENTS, .side = USUAL_SIDE,
                   .credits = USUAL_CREDITS, .fog = USUAL_FOG, .worms = USUAL_WORMS, .music = USUAL_MUSIC, .sound = USUAL_SOUND,
                   .others = {{ANY_HOUSE, USUAL_DIFFICULTY, 2}, {ANY_HOUSE, USUAL_DIFFICULTY, 3}, {ANY_HOUSE, USUAL_DIFFICULTY, 4}}};
static const int usual[MATCH_SETTINGS] = {USUAL_HOUSE, USUAL_OPPONENTS, USUAL_SIDE, USUAL_CREDITS, USUAL_FOG, USUAL_WORMS,
                                          ANY_HOUSE, USUAL_DIFFICULTY, 2, ANY_HOUSE, USUAL_DIFFICULTY, 3, ANY_HOUSE, USUAL_DIFFICULTY, 4};
const int match_choices[MATCH_SETTINGS][MATCH_CHOICES] = {
    {0, 1, 2, -1}, {1, 2, 3, -1}, {64, 96, 128, 256}, {1000, 2500, 5000, 10000}, {0, 1, -1}, {1, 0, -1},
#define OTHER {ANY_HOUSE, 0, 1, 2}, {0, 1, 2, -1}, {1, 2, 3, 4}
    OTHER, OTHER, OTHER};
static const char *const match_names[MATCH_SETTINGS] = {
    "house", "opponents", "map", "credits", "explored", "sandworms",
    "opponent 1 house", "opponent 1 difficulty", "opponent 1 team", "opponent 2 house", "opponent 2 difficulty", "opponent 2 team",
    "opponent 3 house", "opponent 3 difficulty", "opponent 3 team"};
// The values that are a word in the file.
static const char *const words[MATCH_SETTINGS][MATCH_CHOICES] = {[MATCH_HOUSE] = {"harkonnen", "atreides", "ordos"},
                                                     [MATCH_OTHER] = {"any", "harkonnen", "atreides", "ordos"}, {"easy", "normal", "hard"},
                                                     [MATCH_OTHER + 3] = {"any", "harkonnen", "atreides", "ordos"}, {"easy", "normal", "hard"},
                                                     [MATCH_OTHER + 6] = {"any", "harkonnen", "atreides", "ordos"}, {"easy", "normal", "hard"},
                                                     [MATCH_FOG] = {"visible", "grey"},
                                                     [MATCH_WORMS] = {"on", "off"}};

int *match_setting(int which) {
    int *const all[MATCH_OTHER] = {&choices.house, &choices.opponents, &choices.side, &choices.credits, &choices.fog, &choices.worms};
    if (which < MATCH_OTHER)
        return all[which];
    const int other = (which - MATCH_OTHER) / 3, part = (which - MATCH_OTHER) % 3;
    return part == 0 ? &choices.others[other].house : part == 1 ? &choices.others[other].difficulty : &choices.others[other].team;
}
// In use, and as remembered: --game does not change the second.
static char folders[FILE_SETS][STORE_PATH], kept[FILE_SETS][STORE_PATH], file[STORE_PATH];

bool beside(const char *executable, const char *name, char path[STORE_PATH]) {
#ifdef _WIN32
    // In UTF-8, as app/dune2.manifest asks for.
    (void)executable;
    DWORD length = GetModuleFileNameA(NULL, path, STORE_PATH);
    if (!length || length >= STORE_PATH)
        return false;
    char *slash = strrchr(path, '\\');
#else
    ssize_t length = readlink("/proc/self/exe", path, STORE_PATH - 1);
    if (length > 0)
        path[length] = 0;
    else if (strlen(executable) < STORE_PATH)
        strcpy(path, executable);
    else
        return false;
    char *slash = strrchr(path, '/');
#endif
    size_t dir = slash ? (size_t)(slash - path) + 1 : 0;
    if (dir + strlen(name) >= STORE_PATH)
        return false;
    strcpy(path + dir, name);
    return true;
}

// The value in a line "name = value", or NULL.
static const char *value_of(const char *line, const char *name) {
    size_t n = strlen(name);
    if (strncmp(line, name, n))
        return NULL;
    line += n + strspn(line + n, " ");
    return *line == '=' ? line + 1 + strspn(line + 1, " ") : NULL;
}

static void choice(const char *line) {
    static const char *const names[] = {"questions", "full screen"};
    int *switches[] = {&choices.questions, &choices.full_screen};
    const char *value = value_of(line, "engine");
    if (value)
        snprintf(choices.engine, sizeof choices.engine, "%s", value);
    for (int i = 0; i < 2; i++)
        if ((value = value_of(line, names[i])))
            *switches[i] = !strcmp(value, "on") ? 1 : !strcmp(value, "off") ? 0 : -1;
    if ((value = value_of(line, "music")) && *value >= '0' && *value <= '9' && atoi(value) <= LOUDEST)
        choices.music = atoi(value);
    if ((value = value_of(line, "sound")) && *value >= '0' && *value <= '9' && atoi(value) <= LOUDEST)
        choices.sound = atoi(value);
    if ((value = value_of(line, "ticks")))
        choices.coins = !strcmp(value, "coins");
    if ((value = value_of(line, "text")))
        choices.text = !strcmp(value, "on");
    if ((value = value_of(line, "landscape")))
        choices.map = map_find(value) + 1;
    for (int i = 0; i < 3 && (value = value_of(line, "difficulty")); i++)
        for (int k = 0; k < MATCH_OTHERS && !strcmp(value, words[MATCH_OTHER + 1][i]); k++)
            choices.others[k].difficulty = i;
    for (int which = 0; which < MATCH_SETTINGS; which++) {
        if (!(value = value_of(line, match_names[which])))
            continue;
        for (int i = 0; i < MATCH_CHOICES && match_choices[which][i] >= 0; i++)
            if (words[which][0] ? !strcmp(value, words[which][i]) : atoi(value) == match_choices[which][i])
                *match_setting(which) = match_choices[which][i];
    }
}

const char *settings_folder(FileSet set) { return folders[set]; }

static int link_one(const char *path, char reason[STORE_REASON]) {
    char folder[STORE_PATH];
    int set = store_link(path, folder, reason);
    if (set >= 0)
        strcpy(folders[set], folder);
    return set;
}

bool settings_read(const char *executable, char reason[STORE_REASON]) {
    char line[STORE_PATH + 32];
    bool good = true, any = false;
    *reason = 0;
    if (!beside(executable, "second-harvest.cfg", file)) {
        *file = 0;
        return false;
    }
    FILE *f = fopen(file, "r");
    if (!f)
        return false;
    while (fgets(line, sizeof line, f)) {
        const char *value = NULL;
        line[strcspn(line, "\r\n")] = 0;
        choice(line);
        int set = 0;
        while (set <= FILES_V107 && !(value = value_of(line, store_set_name(set))))
            set++;
        if (!value || !*value || strlen(value) >= STORE_PATH)
            continue;
        any = true;
        strcpy(folders[set], value);
        strcpy(kept[set], value);
        char why[STORE_REASON];
        if (link_one(value, why) < 0) {
            snprintf(reason, STORE_REASON, "%.90s: %.150s", value, why);
            good = false;
        }
    }
    fclose(f);
    return any && good;
}

void absolute(char path[STORE_PATH]) {
#ifdef _WIN32
    char full[STORE_PATH];
    DWORD length = GetFullPathNameA(path, STORE_PATH, full, NULL);
    if (length && length < STORE_PATH)
        strcpy(path, full);
#else
    char *full = realpath(path, NULL);
    if (full && strlen(full) < STORE_PATH)
        strcpy(path, full);
    free(full);
#endif
}

bool settings_save(void) {
    FILE *f = *file ? fopen(file, "w") : NULL;
    if (!f)
        return false;
    for (int i = 0; i < FILE_SETS; i++)
        if (*kept[i])
            fprintf(f, "%s = %s\n", store_set_name(i), kept[i]);
    if (*choices.engine)
        fprintf(f, "engine = %s\n", choices.engine);
    if (choices.questions >= 0)
        fprintf(f, "questions = %s\n", choices.questions ? "on" : "off");
    if (choices.full_screen >= 0)
        fprintf(f, "full screen = %s\n", choices.full_screen ? "on" : "off");
    if (choices.map)
        fprintf(f, "landscape = %s\n", maps[choices.map - 1].id);
    for (int which = 0; which < MATCH_SETTINGS; which++) {
        const int value = *match_setting(which);
        if (value == usual[which])
            continue;
        int place = 0;
        while (match_choices[which][place] != value) place++;
        if (words[which][0])
            fprintf(f, "%s = %s\n", match_names[which], words[which][place]);
        else
            fprintf(f, "%s = %d\n", match_names[which], value);
    }
    if (choices.music != USUAL_MUSIC)
        fprintf(f, "music = %d\n", choices.music);
    if (choices.sound != USUAL_SOUND)
        fprintf(f, "sound = %d\n", choices.sound);
    if (choices.text)
        fprintf(f, "text = on\n");
    if (choices.coins)
        fprintf(f, "ticks = coins\n");
    bool good = !ferror(f);
    return !fclose(f) && good;
}

bool settings_link(const char *path, bool keep, char reason[STORE_REASON]) {
    int set = link_one(path, reason);
    if (set < 0)
        return false;
    if (!keep)
        return true;
    absolute(folders[set]); // the next start can be from elsewhere
    strcpy(kept[set], folders[set]);
    if (!settings_save())
        snprintf(reason, STORE_REASON,
                 "The folder is linked, but second-harvest.cfg beside the program cannot be "
                 "written: you will be asked again.");
    return true;
}
