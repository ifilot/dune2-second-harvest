/* The start of the engine, called by main: overlay manager, disk errors,
 * extended memory, keyboard and files.
 *
 * Resident segment 1B1A (directory row 34), 000D..01D1, the only routine of
 * its source file. One original source file; the names are assigned, not
 * historical.
 *
 * Build: bcc -ml. */
#include <dos.h>
#include <dir.h>
#include <io.h>
#include <string.h>
#include "dune2.h"

/* clang-format off */
/* The initialized data of this file, DS:59E0..59EB; the string "\\"
 * comes last. */
char file_system_started = 0;                       /* [DS:59E0] */

/* [DS:59E1] The machine code push bp; mov bp,sp; add bp,6; jne +6; nop,
 * the new beginning of the INT 3Fh handler of the overlay manager. */
unsigned char startup_vector_patch[9] = {
    0x55, 0x8b, 0xec, 0x83, 0xc5, 0x06, 0x75, 0x06, 0x90
};

/* [DS:8F20] The uninitialized data of this file: that handler.
 * EXACT: in front of the declaration headers (dune2.h). */
void interrupt (far *overlay_saved_vector)(void);
/* clang-format on */

#include "g_flow.h"
#include "e_data.h"
#include "e_video.h"
#include "e_text.h"
#include "e_files.h"
#include "e_memory.h"
#include "e_input.h"
#include "e_time.h"

/* [1B1A:000D] Start the engine.
 *
 *   image_file_name    the program file; null leaves the overlay manager
 *                      and its interrupt alone
 *   minimum_memory     bytes that must be free after that
 *   pool_bytes         size of the pool in extended memory
 *   extended_overlays  let the overlay manager use expanded and extended
 *                      memory
 *   returns            1 after an error, which has been printed; else 0
 *
 * With a program file overlay_interrupt (ovrint.c) takes over INT 3Fh. It
 * opens the program file at each interrupt, calls the old handler, which
 * is patched for that, and closes the file; so the handle of the overlay
 * manager is closed here.
 *
 * ORIGINAL: after an error the vector is put back, but the old handler
 * stays patched.
 * ORIGINAL: getcwd is not checked. */
int far startup_initialize(const char far *image_file_name,
                           long minimum_memory, unsigned long pool_bytes,
                           int extended_overlays)
{
    int drive;

    bios_mode_default = bios_mode_query();
    overlay_saved_vector = getvect(0x3f);
    if (image_file_name) {
        /* overlay_interrupt enters the old handler with a far call, not
         * through INT: the byte at 65h becomes a far return. */
        setvect(0x3f, overlay_interrupt);
        memcpy(overlay_saved_vector, startup_vector_patch,
               sizeof startup_vector_patch);
        ((unsigned char far *)overlay_saved_vector)[0x65] = 0xcb; /* retf */
    }
    /* From here on disk errors are handled; note the drives. */
    drive = getdisk();
    disk_error_install();
    drive_initialize();
    /* Take the program file away from the overlay manager and note its full
     * path for overlay_interrupt. */
    if (image_file_name) {
        if (!_OvrDosHandle) {
            dos_print(startup_manager_error);
            setvect(0x3f, overlay_saved_vector);
            return 1;
        } else { /* EXACT */
            close(_OvrDosHandle);
        }
        if (extended_overlays) {
            _OvrInitEms(0, 0, 0);
            _OvrInitExt(0, 0);
        }
        if (file_find(image_file_name)) {
            getcwd(startup_path, 80);
            strcpy(startup_source_directory, startup_path);
            if (startup_path[strlen(startup_path) - 1] != '\\')
                strcat(startup_path, "\\");
            strcat(startup_path, image_file_name);
            _OvrDosHandle = -1;
            setdisk(drive);
        } else {
            dos_print(startup_source_error);
            setvect(0x3f, overlay_saved_vector);
            return 1;
        }
    }
    if (memory_largest_free() < minimum_memory) {
        dos_print(startup_memory_error);
        setvect(0x3f, overlay_saved_vector);
        return 1;
    }
    /* The rest of the engine. */
    pool_initialize(pool_bytes);
    input_initialize();
    clock_start_noop();
    file_initialize();
    file_system_started = 1;
    return 0;
}
