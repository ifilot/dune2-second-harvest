/* The driver files that have a host counterpart (drivers.c), and the
 * commands of a callable driver, ALFX.DRV (alfxdrv.c). */
#ifndef PORT_DRIVERS_H
#define PORT_DRIVERS_H
#include "audiodrv.h"
#include <stdbool.h>

/* The command table of an engine driver by the name of its file, or null
 * when the host has no such driver. */
const struct driver_command *driver_engine_find(const char *name);

/* A callable driver is entered in DOS at offset 0 of its image, with the
 * command in BX. The image that the program has loaded stays its identity;
 * the host keeps the working copy, of one driver at a time. */
bool callable_find(const char *name);
/* A new image was loaded: start over from the bytes of the file. Returns
 * false for a file that is not the driver that alfx.c can run. */
bool callable_load(const void *image, uint32_t size);
int16_t callable_command(uint16_t bx, uint16_t ax, uint16_t cx, uint16_t dx);
/* Command 04h. The host has to be told the size. Bytes that command 0Ah
 * changes are changed in this bank too, as in DOS, until it is forgotten. */
void callable_bank(void *bank, uint32_t size);
void callable_bank_forget(const void *bank);
/* The timer routine at offset 3. */
void callable_service(void);
#endif
