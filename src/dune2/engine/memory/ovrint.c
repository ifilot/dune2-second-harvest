/* The handler of the interrupt of the overlay manager (INT 3Fh), which
 * opens the program file for the manager and closes it again.
 *
 * Resident segment 23B1 (directory row 70), 0006..01C3. One original source
 * file; the names are assigned, not historical.
 *
 * Main data
 *   startup_path          full path of the program file
 *   _OvrDosHandle         the handle the overlay manager reads from
 *   overlay_saved_vector  the handler of the manager
 *
 * startup_initialize installs the handler and changes the end of the
 * manager's own handler to a far return, so that it can be called.
 *
 * Build: bcc -ml.
 */
#include <dos.h>
#include <dir.h>
#include <fcntl.h>
#include <io.h>
#include <stdlib.h>
#include <string.h>
#include "dune2.h"
#include "g_flow.h"
#include "e_data.h"
#include "e_files.h"
#include "e_memory.h"

/* [23B1:0006] Open the program file, call the overlay manager with the
 * registers of the interrupt, and close the file. If the file cannot be
 * opened, the player is asked for its disk and the path is found anew.
 * file_activity is raised for the whole time.
 */
void interrupt far overlay_interrupt(void)
{
    int found;
    int descriptor;
    int drive;

    file_activity++;
    if (_OvrDosHandle != -1) close(_OvrDosHandle);
    if ((descriptor = open(startup_path, O_RDONLY | O_BINARY)) == -1) {
        drive = getdisk();
        /* Ask for the disk until the program file is found.
         * EXACT: a goto into the loop, which starts at its test. */
        goto check_program;
        do {
            if (!file_error_handler(ERROR_FILE_NOT_FOUND, image_name)) break;
        check_program:
            found = file_find(image_name);
        } while (!found);
        if (!found) {
            game_cleanup();
            exit(5);
        }
        /* It lies in what is now the current directory: make the path
         * from that and open the file again. */
        if (!getcwd(startup_path, 80)) {
            file_error_handler(ERROR_FATAL_DISK, image_name);
            game_cleanup();
            exit(5);
        }
        if (startup_path[strlen(startup_path) - 1] != '\\')
            strcat(startup_path, "\\");
        strcat(startup_path, image_name);
        if ((_OvrDosHandle = open(startup_path, O_RDONLY | O_BINARY)) == -1) {
            file_error_handler(ERROR_FILE_NOT_FOUND, image_name);
            game_cleanup();
            exit(5);
        }
        setdisk(drive);
    } else {
        _OvrDosHandle = descriptor;
    }
    /* clang-format off */
    /* Take the registers of the interrupted code back from the stack,
     * call the manager with them and save what it leaves. */
    asm {
        mov sp,bp
        pop bp
        pop di
        pop si
        pop ds
        pop es
        pop dx
        pop cx
        pop bx
        pop ax
        push bp
        call dword ptr overlay_saved_vector
        pop bp
        push ax
        push bx
        push cx
        push dx
        push es
        push ds
        push si
        push di
        push bp
        sti
    }
    /* clang-format on */
    close(_OvrDosHandle);
    _OvrDosHandle = -1;
    file_activity--;
    /* clang-format off */
    asm {
        pop bp
        pop di
        pop si
        pop ds
        pop es
        pop dx
        pop cx
        pop bx
        pop ax
        iret
    }
    /* clang-format on */
}
