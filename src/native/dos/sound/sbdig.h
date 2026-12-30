/* SBDIG.ADV on the host (sbdig.c). */
#ifndef PORT_SBDIG_H
#define PORT_SBDIG_H
#include "audiodrv.h"
extern const struct driver_command sbdig_commands[];
/* End the blocks whose time is over at a time of timer_now. */
void sbdig_service(uint64_t now);
#endif
