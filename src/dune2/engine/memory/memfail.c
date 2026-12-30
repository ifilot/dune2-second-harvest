/* What the program does when conventional memory is exhausted: the two
 * values of memory_retry (memory.c). Both end the program, so
 * memory_allocate never tries again.
 *
 * Resident segment 2287 (directory row 53), 000F..006B. One original
 * source file; the names are assigned, not historical.
 *
 * Build: bcc -ml -y. */
#include <stdio.h>
#include <stdlib.h>
#include "dune2.h"
#include "g_flow.h"
#include "e_video.h"
#include "e_text.h"
#include "e_memory.h"
#include "e_input.h"

/* [2287:000F] For the time when graphics are on (main sets it): restore
 * the video mode, show the message, wait for a key and end the
 * program. */
int far memory_failure_exit(void)
{
    bios_mode_select(BIOS_MODE_RESTORE);
    dos_print(memory_failure_message);
    input_key_read();
    game_cleanup();
    exit(5);
    return 0;
}

/* [2287:0045] The first value of memory_retry (engdata.c): print the
 * message and end the program. */
int far memory_alloc_failure_exit(void)
{
    printf(memory_alloc_message);
    game_cleanup();
    exit(5);
    return 0;
}
