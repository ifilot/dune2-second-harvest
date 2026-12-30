// The engines of the launcher: the releases of the original, each translated
// whole (dos/) and linked in with one entry (dos/host/embed.h), and Enhanced
// (enhanced/play.h), which is entered the same way.
#pragma once
#include "dos/host/embed.h"
#include "store.h"

typedef struct {
    const char *id, *name, *about; // name and about are what the player sees
    FileSet files;
    HostPlay *play; // NULL: in preparation
    // Options of dos/host/main.c that make this engine out of play, with NULL
    // at the end; or NULL.
    const char *const *words;
    // For the panel beside it: a heading, lines with NULL at the end, a note.
    // Only the versions of Classic have it.
    const char *heading, *const *lines, *note;
} Engine;
extern const Engine engines[]; // the versions of Classic
extern const int engine_count;
extern const Engine enhanced;
const Engine *find_engine(const char *id); // of all of them, or NULL
// Why an engine cannot be started, or "".
const char *engine_missing(const Engine *engine);

// An option of the command line that is the engines', not the launcher's.
void engine_option(char *word);
// The folder that the engines get folders of their own in; NULL: saves beside
// the executable. Up to 2026-12-29 the engines were called stock100 and
// stock107: a folder of that name is renamed, if there is none of the new
// name. False when the name of the folder is too long.
bool engine_saves(const char *executable, const char *folder);
void engine_folder(const Engine *engine, char path[STORE_PATH + 16]); // its own
// From the introduction to the end; gives the status of the program, or -1.
// window is a GLFWwindow, NULL with --headless. What the launcher had set up
// for OpenGL has to be closed before. questions: about the manual, as the
// original asks them; else adaptation H1 of dos/adaptations.json leaves them
// out.
int engine_play(const Engine *engine, void *window, HostPlace *place, bool questions);
