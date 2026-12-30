/* The end of the program: undo what the start-up changed in the machine.
 *
 * Overlay with the stub segment 3300 (directory row 207), 0000..0097, the
 * only routine of its source file, without data of its own. One original
 * source file; the names are assigned, not historical.
 *
 * Build: bcc -ml. */
#include <alloc.h>
#include <dos.h>
#include "dune2.h"

/* The public routine of this file, in front of the declaration headers as in
 * every overlay file (dune2.h). */
void far game_cleanup(void);

#include "g_flow.h"
#include "g_sounds.h"
#include "e_data.h"
#include "e_video.h"
#include "e_text.h"
#include "e_files.h"
#include "e_memory.h"
#include "e_input.h"
#include "e_time.h"

/* [3300:0000] Stop the drivers, the mouse, a recording and the keyboard
 * handler, put back the video mode, give back the extended memory and
 * restore the interrupt vector of the overlay manager. The callers end the
 * program after it.
 *
 * cleanup_hook is called when it is set; no file sets it.
 * A damaged heap is reported, but nothing else is done about it. */
void far game_cleanup(void)
{
    driver_shutdown();
    if (mouse_present) mouse_shutdown();
    if (recording_file != -1) recording_control(RECORDING_OFF, NULL);
    if (file_system_started) file_noop();
    clock_stop_noop();
    input_shutdown();
    if (cleanup_hook) cleanup_hook();
    /* 9 is past the nine display kinds and stands for bios_mode_default,
     * the mode found at the start (startup.c). */
    if (bios_mode_query() != bios_mode_default)
        bios_mode_select(BIOS_MODE_RESTORE);
    pool_shutdown();
    if (heapcheck() == -1) dos_print(cleanup_heap_error);
    setvect(0x3f, overlay_saved_vector);
}
