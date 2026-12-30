/* The clock of the host, for machine.c. */
#ifndef DOS_HOST_CLOCK_H
#define DOS_HOST_CLOCK_H

#include <stdint.h>

uint64_t host_clock_now(void *context); /* nanoseconds, never backwards */
void host_clock_sleep(void *context, uint64_t ns);

#endif
