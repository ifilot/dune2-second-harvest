/* The clock, waits and random numbers.
 * One section a source file: its routines, then its shared variables.
 * Include it as dune2.h says. */
#ifndef DUNE2_E_TIME_H
#define DUNE2_E_TIME_H

/* clock.asm: tick callback and its counters */
void far clock_start_noop(void);
void far clock_stop_noop(void);
void far clock_advance(void);
extern long clock_ui_ticks;
extern long clock_game_ticks;
extern unsigned recording_ticks;
extern unsigned long clock_ticks;
extern long clock_countdown;
extern unsigned clock_flags;

/* clockbit.c: flags of the tick counters */
int far clock_flag_set(int bit_index);
int far clock_flag_clear(int bit_index);

/* delay.c: waits: ticks, display retrace */
void far clock_wait(int n);
void far retrace_wait_measured(void);

/* retrchk.c: which retrace state is the common one */
void far retrace_classify(void);

/* vretrace.asm: reads the retrace bit, waits for it */
int far retrace_read(void);
void far retrace_wait(int status);

/* random.asm: random number generator */
unsigned far random_next(void);
extern long random_generator_state;

/* randrang.c: random number in a range */
unsigned far random_range(unsigned low, unsigned high);

#endif
