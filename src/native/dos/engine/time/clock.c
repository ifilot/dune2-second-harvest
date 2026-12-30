/* The clock of the program: replaces src/dune2/engine/time/clock.asm,
 * [29FD:0006] to [29FD:0051], data DS:6DB6 to DS:6DC9.
 *
 * On DOS clock_advance was a callback of the timer interrupt. Here the
 * machine layer calls dos_timer_tick, 60 times in a second of its clock
 * (machine.c, where the rate is explained). */
#include "../../machine/machine.h"

/* Bits of clock_flags. A test defines them otherwise to see its comparison
 * fail. */
#ifndef CLOCK_UI_BIT
#define CLOCK_UI_BIT 1
#endif
#ifndef CLOCK_GAME_BIT
#define CLOCK_GAME_BIT 2
#endif

uint16_t recording_ticks = 0; /* [DS:6DB6] every tick (keyboard.asm) */
uint32_t clock_ticks = 0;     /* [DS:6DB8] every tick */
int32_t clock_ui_ticks = 0;   /* [DS:6DBC] ticks while flag bit 0 set */
int32_t clock_game_ticks = 0; /* [DS:6DC0] ticks while flag bit 1 set */
int32_t clock_countdown = 0;  /* [DS:6DC4] down to 0, set by callers */
uint16_t clock_flags = 0;     /* [DS:6DC8] bits set by clock_flag_set */

void clock_start_noop(void);
void clock_stop_noop(void);
void clock_advance(void);

/* [29FD:0006] Does nothing. Called at the start of the program. */
void clock_start_noop(void) {}

/* [29FD:0007] Does nothing. Called at the end of the program. */
void clock_stop_noop(void) {}

/* A 32-bit count that wraps, as ADD and ADC do. */
static int32_t add(int32_t count, uint32_t amount)
{
    return (int32_t)((uint32_t)count + amount);
}

/* [29FD:0008] Count one tick. The countdown stops at 0; a negative one
 * counts on down and wraps. */
void clock_advance(void)
{
    if (clock_flags & CLOCK_UI_BIT) clock_ui_ticks = add(clock_ui_ticks, 1);
    if (clock_flags & CLOCK_GAME_BIT)
        clock_game_ticks = add(clock_game_ticks, 1);
    recording_ticks++;
    clock_ticks++;
    if (clock_countdown) clock_countdown = add(clock_countdown, 0xffffffffu);
}

void dos_timer_tick(void)
{
    clock_advance();
}
