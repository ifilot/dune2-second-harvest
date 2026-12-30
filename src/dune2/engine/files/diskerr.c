/* The handler for critical errors of DOS, such as a drive that is not
 * ready: it notes the error and lets the program go on.
 *
 * Resident segment 2291 (directory row 55), 0000..0027. One original
 * source file; the names are assigned, not historical.
 *
 * Build: bcc -ml -y. */
#include <dos.h>
#include "dune2.h"
#include "e_data.h"
#include "e_files.h"

/* [2291:0000] Called by the C library in place of the question "Abort,
 * Retry, Fail?". It stores the first of its four arguments in
 * disk_error_code, which nothing in the program reads. hardretn goes
 * back to the program behind the DOS call that failed and not to the
 * place it was called from, so there is no return value. */
int far disk_error_handler(int error, int ax, int bp, int si)
{
    disk_error_code = error;
    hardretn(0);
}

/* [2291:0014] Install the handler. startup_initialize calls it. */
void far disk_error_install(void)
{
    harderr(disk_error_handler);
}
