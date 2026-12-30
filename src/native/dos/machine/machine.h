/* The PC that the recovered program expects, without a window system.
 *
 * TIME. The machine has a clock of its own, in nanoseconds from
 * machine_init. It moves only when the program calls into this layer:
 *   host_service()      a price for the work since the last call (call_ns)
 *   dos_inportb(0x3da)  a microsecond, so that a loop on the retrace bit
 *                       sees every change
 *   machine_advance(ns) as much as asked for
 * With the real clock the machine may not get ahead of the host: it sleeps
 * when it is more than a millisecond early. When it is late it jumps to the
 * present, over at most a quarter of a second; a longer stall is not made
 * up for. With the virtual clock nothing sleeps and no host time is read,
 * and a run depends on its inputs only.
 *   So a loop that waits rests, a free loop runs at the speed of a PC of
 * that price, and the program behaves alike with both clocks as long as the
 * host keeps up.
 *
 * WORK. Whenever the clock moves, all that falls due is done in the order
 * of time: IRQ 0, vertical retraces, input, and the callbacks of the host.
 * Nothing else is asynchronous. While that work runs, calls of
 * host_service() and machine_advance() from inside it do nothing.
 *
 * Everything here belongs to one thread. */
#ifndef DOS_MACHINE_H
#define DOS_MACHINE_H

#include <stdbool.h>
#include <stdint.h>

#include "../dos.h"    /* host_service, the ports, dos_bios_video, dos_timer_tick,
                         * dos_keyboard_scancode, dos_mouse_event */

enum {
    MACHINE_WIDTH = 320,
    MACHINE_HEIGHT = 200,
    MACHINE_PIXELS = MACHINE_WIDTH * MACHINE_HEIGHT
};

/* What the display shows. */
typedef struct {
    uint8_t pixels[MACHINE_PIXELS]; /* from the start address on */
    uint8_t dac[768];               /* red, green, blue, 0 to 63 */
    uint8_t rgb[768];               /* the same, 0 to 255 */
    int mode;                       /* BIOS mode; pixels are 0 unless 13h */
    uint32_t number;                /* retraces since the start */
} MachineFrame;

typedef struct {
    bool virtual_clock;
    uint32_t cycles;  /* of DOSBox in a millisecond: the price of the work
                       * that the library adds up in dos_cycles (cost.h) */
    uint32_t call_ns; /* price of host_service() */

    /* The real clock and how to sleep; null for those of the host. */
    uint64_t (*now)(void *context);
    void (*sleep)(void *context, uint64_t ns);

    /* Called about every poll_ns: fetch window events and pass them on with
     * machine_key and machine_mouse. May be null. */
    void (*poll)(void *context);
    uint32_t poll_ns;

    /* Called at each vertical retrace, 70 times a second. When several fell
     * due in one move of the clock, once for the last. It should not wait
     * for the retrace of the host: time spent here is time the program does
     * not get. May be null. */
    void (*present)(void *context, const MachineFrame *frame);

    /* The program has moved the pointer (screen coordinates). May be null. */
    void (*pointer)(void *context, int x, int y);

    void *context;
} MachineConfig;

/* The usual values: real clock, 5 microseconds a call, 4 ms a poll, no
 * callbacks. */
MachineConfig machine_defaults(void);

/* Start the machine, or start it again from the beginning. Clears its three
 * parts of dos_memory and touches no other. */
void machine_init(const MachineConfig *config);

uint64_t machine_time(void);         /* nanoseconds since machine_init */
void machine_advance(uint64_t ns);   /* move the clock, do what is due */
void machine_run_irqs(unsigned n);   /* move it to the n-th next IRQ 0 */

/* IRQ 0. Without a handler the machine does for clock_advance what timer_irq
 * did for its slot (machine.c) and calls dos_timer_tick. A replacement of
 * timer_irq [258B:0519] takes over with its own handler, which then has to
 * call clock_advance through its slot; null goes back. The rate is set as
 * on DOS, through ports 43h and 40h. */
void machine_set_irq0(void (*handler)(void));

/* Input. Both queue an event and return false when the queue is full.
 * Events come out in the order they went in, none before the given time of
 * the machine; 0 is at once. Moves without a change of the buttons are
 * joined when they directly follow each other with the same time.
 *   scancode  one byte as port 60h gives it, E0h and E1h included
 *   x, y      place on the screen, 0..319 and 0..199, cut to the limits */
bool machine_key(uint8_t scancode);
bool machine_mouse(int x, int y, unsigned buttons);
bool machine_key_at(uint64_t time, uint8_t scancode);
bool machine_mouse_at(uint64_t time, int x, int y, unsigned buttons);

/* Services 4 and 7, 8 of the mouse driver (INT 33h), in screen coordinates.
 * As with that driver, setting the position is no event. */
void machine_mouse_position(int x, int y);
void machine_mouse_limits(int left, int top, int right, int bottom);

/* The display. */
void machine_frame(MachineFrame *frame);
bool machine_write_ppm(const MachineFrame *frame, const char *path);

/* Port accesses the machine does not know. Each port and direction is
 * reported once on stderr; this is their number. */
unsigned machine_unknown_ports(void);

/* ---- What the replacements of the DOS modules use ---- */

/* The machine keeps three parts of dos_memory: */

/* Segment A000h. Page 0 is the first 64000 bytes. */
#define dos_video_memory (dos_memory + 0xa0000)

/* Segment B800h, the text screen. Only cleared by a mode set, not shown. */
#define dos_text_memory (dos_memory + 0xb8000)

/* Segment 40h, the BIOS variables. The machine sets and keeps those that
 * the program reads, and the mode:
 *   17h  40h Caps Lock, 20h Num Lock on; 02h, 01h left, right Shift held;
 *        04h, 08h a Ctrl, an Alt key held
 *   18h  01h, 02h left Ctrl, left Alt held; 40h, 20h Caps Lock, Num Lock held
 *   49h  video mode
 *   63h  port of the CRTC index, a word
 *   96h  10h enhanced keyboard; 08h, 04h right Alt, right Ctrl held;
 *        02h, 01h the last byte was E0h, a Pause sequence (E1h) is under way
 * The keyboard bytes change after dos_keyboard_scancode has returned, as
 * the BIOS came after the handler of the program. That handler must not
 * change them as well. A host whose Caps Lock is on at the start sets 17h
 * after machine_init. */
#define dos_bios_data (dos_memory + 0x400)

#endif
