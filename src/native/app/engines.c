#include "engines.h"
#include "settings.h"
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#define make_folder(path) _mkdir(path)
#else
#define make_folder(path) mkdir(path, 0777)
#endif

HostPlay classic100_host_play, classic107_host_play, enhanced_host_play;
#include "fixes.inc" // classic107plus_fixes

// 1.0.7+ is classic107 with corrections of ours: the same code with other
// words, files corrected in memory (rules.h) and a folder of saved games of
// its own.
static const char *const classic107plus_words[] = {"--repeating-reinforcements",
                                                   "--slabs-stop-decay", NULL};

// What is said of the two releases was read in their sources, src/dune2 and
// src/dune2-v107.
static const char *const of_100[] = {
    "Computer units have a bonus in firepower", "The computer rebuilds very little",
    "No unit aims at aircraft by itself",       "Saboteurs are never drawn on the map",
    "Repairs cost about as much as rebuilding",  NULL};
static const char *const of_107[] = {"The computer can rebuild what it lost",
                                     "It builds slower in the early missions",
                                     "Troopers and launchers shoot at aircraft",
                                     "Saboteurs are seen on the map",
                                     "Repairing buildings costs far less",
                                     "Damaged units drive to the nearest bay",
                                     NULL};
const Engine engines[] = {
    {"classic100", "1.0.0", "As first released in 1992", FILES_V100, classic100_host_play, NULL,
     "HOW 1.0.0 PLAYS", of_100,
     "The first release, with its own balance and with all of its faults."},
    {"classic107", "1.0.7", "Westwood's last version", FILES_V107, classic107_host_play, NULL,
     "WHAT 1.0.7 CHANGED", of_107, "A choice from the many changes that Westwood made."},
    {"classic107plus", "1.0.7+", "1.0.7, defects repaired", FILES_V107_PLUS, classic107_host_play,
     classic107plus_words, "WHAT 1.0.7+ REPAIRS", classic107plus_fixes,
     "The list is that of a known patch; the repairs are our own."}};
const int engine_count = sizeof engines / sizeof *engines;
// Its pictures are those of 1.0.7.
const Engine enhanced = {.id = "enhanced", .name = "Enhanced", .about = "Skirmish against the computer",
                         .files = FILES_V107, .play = enhanced_host_play};

const Engine *find_engine(const char *id) {
    for (int i = 0; id && i < engine_count; i++)
        if (!strcmp(engines[i].id, id))
            return engines + i;
    return id && !strcmp(enhanced.id, id) ? &enhanced : NULL;
}

const char *engine_missing(const Engine *engine) {
    return engine->play ? store_missing(engine->files) : "In preparation.";
}

enum { WORDS = 64, OWN = 12 };
static char *words[WORDS]; // of the command line, for every engine
static int word_count;
static char saves[STORE_PATH];

void engine_option(char *word) {
    if (word_count < WORDS)
        words[word_count++] = word;
}

static bool there(const char *path) {
    struct stat s;
    return !stat(path, &s);
}

static bool in_saves(const char *name) {
    char path[STORE_PATH + 16];
    snprintf(path, sizeof path, "%s/%s", saves, name);
    return there(path);
}

// The first, handwritten port keeps stock100.cfg, stock100.hof and its own
// folder stock100 beside its executable. Those stay what they are.
static bool of_first_port(const char *executable) {
    char home[STORE_PATH];
    if (in_saves("stock100.cfg") || in_saves("stock100.hof") || !beside(executable, ".", home))
        return true;
#ifdef _WIN32
    char folder[STORE_PATH + 16];
    snprintf(folder, sizeof folder, "%s/.", saves);
    folder[STORE_PATH - 1] = 0;
    absolute(home);
    absolute(folder);
    return !_stricmp(home, folder);
#else
    struct stat a, b;
    return stat(home, &a) || stat(saves, &b) || (a.st_dev == b.st_dev && a.st_ino == b.st_ino);
#endif
}

bool engine_saves(const char *executable, const char *folder) {
    static const struct {
        const char *before, *now;
    } names[] = {{"stock100", "classic100"}, {"stock107", "classic107"}};
    if (folder && strlen(folder) < sizeof saves)
        strcpy(saves, folder);
    else if (folder || !beside(executable, "saves", saves))
        return false;
    for (size_t i = 0; i < sizeof names / sizeof *names; i++) {
        char before[STORE_PATH + 16], now[STORE_PATH + 16];
        snprintf(before, sizeof before, "%s/%s", saves, names[i].before);
        snprintf(now, sizeof now, "%s/%s", saves, names[i].now);
        if (!there(before) || there(now) || of_first_port(executable))
            continue;
        if (rename(before, now))
            fprintf(stderr, "%s cannot be renamed to %s: %s\n", before, names[i].now,
                    strerror(errno));
        else
            printf("%s is now %s\n", before, names[i].now);
    }
    return true;
}

void engine_folder(const Engine *engine, char path[STORE_PATH + 16]) {
    snprintf(path, STORE_PATH + 16, "%s/%s", saves, engine->id);
}

int engine_play(const Engine *engine, void *window, HostPlace *place, bool questions) {
    char folder[STORE_PATH + 16];
    // The two releases write files of the same names: a folder for each.
    engine_folder(engine, folder);
    char *all[OWN + WORDS + 1] = {"dune2", "--saves", folder};
    int count = 3;
    if (!questions)
        all[count++] = "--no-manual-questions";
    for (int i = 0; engine->words && engine->words[i] && count < OWN; i++)
        all[count++] = (char *)engine->words[i];
    memcpy(all + count, words, word_count * sizeof *words);
    HostCall call = {.argc = count + word_count, .argv = all, .window = window, .place = place};
    call.files = store_files(engine->files, &call.file_count);
    if (!call.files || !engine->play || (make_folder(saves) && errno != EEXIST)) {
        perror(saves);
        return -1;
    }
    return engine->play(&call);
}
