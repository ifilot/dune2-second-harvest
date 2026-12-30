/* The program inside another one: what the launcher of src/native/app hands
 * to a translated engine, and the engine's one entry.
 *
 * The files of an engine are compiled with HOST_EMBEDDED and with a header
 * that puts a prefix before each of their external names (engines.cmake), so
 * several engines and the launcher fit into one executable. This header is
 * read by both sides. */
#ifndef DOS_HOST_EMBED_H
#define DOS_HOST_EMBED_H

#include "../rtl/dos_rtl.h"

/* Where the window goes back to from the whole screen. */
typedef struct {
    int x, y, w, h;
    int maximized;
} HostPlace;

typedef struct {
    int argc; /* the command line of the standalone program */
    char **argv;
    /* The game's files, in place of the folder on the command line. They
     * have to stay until the engine has returned. */
    const struct dos_data_file *files;
    int file_count;
    /* A GLFWwindow whose context is current, or null with --headless. The
     * engine sets its own callbacks, limits and cursor and does not take
     * them back; it never closes the window. */
    void *window;
    HostPlace *place;
} HostCall;

/* Runs the program to its end and returns its status. Each call finds the
 * engine as it was linked: embed.c puts its data back before every run but
 * the first. Not to be called while an engine is running. -1: the engine
 * is not laid out as embed.c needs it, or there is no memory; nothing ran. */
typedef int HostPlay(const HostCall *call);

#endif
