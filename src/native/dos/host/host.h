/* The host around the machine: command line, window, scripts. */
#ifndef DOS_HOST_H
#define DOS_HOST_H

#include "../machine/machine.h"
#include "embed.h"
#include <stdbool.h>
#include <stdint.h>

/* The main program of the translated source. */
#ifndef HOST_PROGRAM
#define HOST_PROGRAM dune2_main
#endif
int16_t HOST_PROGRAM(int16_t argc, char **argv);

/* main.c. Input from the window and from a script goes through these two;
 * with --record they write it down as a script. */
void host_key(uint8_t scancode);
void host_mouse(int x, int y, unsigned buttons);
/* The place that input counts from, and the buttons held. */
void host_pointer(int *x, int *y, unsigned *buttons);
bool host_has_window(void);
bool host_real_clock(void); /* not --virtual-clock */
/* The picture of the last vertical retrace. */
const MachineFrame *host_frame(void);
/* Leave at once, without the exit functions of the program. */
_Noreturn void host_end(int status);

/* window.c, or nothing at all when built with HOST_NO_WINDOW. */
typedef struct {
    int scale; /* window pixels for one of the screen; 0: what fits */
    bool tall; /* 4:3 as on a monitor of the time, not square pixels */
    void *given;      /* a GLFWwindow of the launcher, to use and not to close */
    HostPlace *place; /* of the given window */
} WindowOptions;
#ifndef HOST_NO_WINDOW
bool window_open(const WindowOptions *options);
bool window_poll(void); /* pass input on; false when the user closes it */
void window_present(const MachineFrame *frame);
void window_pointer(int x, int y);
/* Draw the picture shown last once more and read it back. */
bool window_check(int *width, int *height);
void window_close(void);
#endif

/* capture.c: the sound of the run in files; either name may be null. */
bool capture_open(const char *log, const char *wav);
void capture_poll(void); /* render what is due */
bool capture_close(void);

/* script.c; the commands are explained there. */
bool script_open(const char *path); /* "-" is the standard input */
/* Do the commands that are due. */
void script_poll(void);
/* The program ends; returns the status for the host. */
int script_end(int status);
void script_console(const char *text, uint32_t count);

#endif
