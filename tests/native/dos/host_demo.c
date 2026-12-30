/* A stand-in for the translated program, to try the host without it. It
 * uses the machine as the program does: sets mode 13h with INT 10h, the
 * timer through ports 43h and 40h, the palette through 3C8h and 3C9h after a
 * loop on the retrace bit, draws into page 0, counts with clock_ui_ticks and
 * waits in loops on host_service().
 *
 * The screen, from the top: a band that moves with clock_ui_ticks; the last
 * 32 scan codes as columns of 8 bits; the date and time as bits; two boxes
 * lit by the mouse buttons; a pointer that follows the mouse. The first
 * argument is a number added to the colours of the band.
 *
 * Keys: Escape ends main, X calls exit(3) and A _exit(4), S writes the scan
 * codes to DEMO.SAV, C puts the pointer in the middle, W waits for ever
 * without a call of host_service() (for the time limits of the tests). With
 * a second argument the keys do none of this, and the middle button ends
 * main. */
#include "../../../src/native/dos/host/host.h"
#include "dos_rtl.h"
#include <stdlib.h>
#include <string.h>

#define KEYS 32
#define BAR 0x20      /* first of 64 colours of the band */
#define WHITE 15
#define DARK 1
#define BLINK 2       /* changes every half second */

extern int32_t clock_ui_ticks;
int16_t view_origin; /* the host writes it down for the game */
extern uint16_t clock_flags;

static uint8_t keys[KEYS]; /* the newest last */
static unsigned key_count;
static volatile int pressed; /* a make code not looked at yet */
static int pointer_x = MACHINE_WIDTH / 2, pointer_y = MACHINE_HEIGHT / 2;
static unsigned buttons, clicks;

void dos_keyboard_scancode(uint8_t code)
{
    memmove(keys, keys + 1, KEYS - 1);
    keys[KEYS - 1] = code;
    key_count++;
    if (code < 0x80) pressed = code;
}

void dos_mouse_event(int16_t x, int16_t y, uint16_t state)
{
    if (state & ~buttons) clicks++;
    pointer_x = x;
    pointer_y = y;
    buttons = state;
}

/* Of the library's services.c, for the program: it gives IRQ 0 to the timers
 * of the sound driver. The demo has none; the machine counts its ticks. */
void dos_library_initialize(void) {}

static void box(int x, int y, int w, int h, int colour)
{
    for (int row = y; row < y + h; row++)
        for (int column = x; column < x + w; column++)
            if (row >= 0 && row < MACHINE_HEIGHT && column >= 0 &&
                column < MACHINE_WIDTH)
                dos_video_memory[row * MACHINE_WIDTH + column] = (uint8_t)colour;
}

static void bits(int x, int y, uint32_t value, int count)
{
    for (int i = 0; i < count; i++)
        box(x, y + 6 * i, 7, 5, value >> i & 1 ? WHITE : DARK);
}

static void colour(int index, int red, int green, int blue)
{
    dos_outportb(0x3c8, (uint8_t)index);
    dos_outportb(0x3c9, (uint8_t)red);
    dos_outportb(0x3c9, (uint8_t)green);
    dos_outportb(0x3c9, (uint8_t)blue);
}

static void retrace(void)
{
    while (dos_inportb(0x3da) & 8) {}
    while (!(dos_inportb(0x3da) & 8)) {}
}

static void set_mode(int mode)
{
    union dos_REGS regs = {0};

    regs.x.ax = (uint16_t)mode;
    dos_int86(0x10, &regs, &regs);
}

static void text_mode(void)
{
    set_mode(3);
}

static void draw(int shift)
{
    int32_t now = dos_time(NULL);

    for (int x = 0; x < MACHINE_WIDTH; x++)
        box(x, 0, 1, 40, BAR + ((x / 4 + clock_ui_ticks / 2 + shift) & 63));
    box(0, 40, MACHINE_WIDTH, 160, 0);
    for (int i = 0; i < KEYS; i++) bits(8 + 9 * i, 48, keys[i], 8);
    for (int i = 0; i < 32; i++)
        box(8 + 9 * i, 104, 7, 5, now >> i & 1 ? WHITE : DARK);
    bits(300, 48, key_count, 8);
    bits(309, 48, clicks, 8);
    box(40, 130, 60, 40, buttons & 1 ? WHITE : DARK);
    box(120, 130, 60, 40, buttons & 2 ? WHITE : DARK);
    box(200, 130, 60, 40, BLINK);
    box(pointer_x, pointer_y, 9, 1, WHITE);
    box(pointer_x, pointer_y, 1, 9, WHITE);
}

static void save(void)
{
    int16_t file = dos_open("DEMO.SAV", (int16_t)(DOS_O_WRONLY | DOS_O_CREAT |
                                                 DOS_O_TRUNC | DOS_O_BINARY),
                            DOS_S_IWRITE);

    dos_write(file, keys, KEYS);
    dos_close(file);
}

int16_t HOST_PROGRAM(int16_t argc, char **argv)
{
    int shift = argc > 1 ? atoi(argv[1]) : 0;
    uint16_t divisor = 19887; /* 60 Hz, as audiodrv.asm sets it */

    dos_printf("Demo, %d arguments\r\n", argc - 1);
    dos_atexit(text_mode);
    dos_outportb(0x43, 0x36);
    dos_outportb(0x40, (uint8_t)divisor);
    dos_outportb(0x40, (uint8_t)(divisor >> 8));
    set_mode(0x13);
    retrace();
    for (int i = 0; i < 64; i++) colour(BAR + i, i, 63 - i, i / 2);
    colour(WHITE, 63, 63, 63);
    colour(DARK, 12, 12, 16);
    clock_flags |= 1;

    for (int32_t next = clock_ui_ticks;; next = clock_ui_ticks + 1) {
        while (clock_ui_ticks < next) host_service();
        draw(shift);
        if (clock_ui_ticks % 30 == 0) {
            retrace();
            colour(BLINK, clock_ui_ticks / 30 & 1 ? 63 : 0, 0, 40);
        }
        if (argc > 2) {
            if (buttons & 4) return 0;
            continue;
        }
        switch (pressed) {
        case 0x01: dos_printf("Good bye\r\n"); return 0;
        case 0x2d: dos_exit(3); break;
        case 0x1e: dos__exit(4); break;
        case 0x1f: save(); break;
        case 0x2e: machine_mouse_position(160, 100); break;
        case 0x11:
            for (;;) {}
        }
        if (pressed == 0x2e) pointer_x = 160, pointer_y = 100;
        pressed = 0;
    }
}
