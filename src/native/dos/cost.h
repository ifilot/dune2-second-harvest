/* The time that work takes. The original is paced by its processor wherever
 * it does not wait for the clock: the main loop, a scroll of the map, a
 * picture that is unpacked. The port does the same work in no time that
 * counts, so the routines of the library that move many bytes say here how
 * many cycles they took in DOS, and the machine lets that time go by the next
 * time that it may (machine.c, machine_advance).
 *
 * A cycle is one of DOSBox: an instruction, or one step of a string
 * instruction with REP. The numbers at the routines are counted in their
 * assembly; cost_check.py compares them with the original. */
#ifndef DUNE2_PORT_COST_H
#define DUNE2_PORT_COST_H

#include <stdint.h>

/* All cycles so far; it wraps. In machine/machine.c. */
extern uint32_t dos_cycles;

/* The passes of the main loop, and their part of the cycles
 * (dos_pass_time). In machine/machine.c too. */
extern uint32_t dos_passes, dos_pass_cycles;

#endif
