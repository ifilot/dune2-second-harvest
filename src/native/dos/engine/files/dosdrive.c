/* Drive services of DOS, for src/dune2/engine/files/dosdrive.asm: which drive
 * is current, which is the last one, and whether a drive letter is the one in
 * use for its drive.  [2732:000A] to 2732:006B.
 *
 * The host has one drive, C: (rtl_file.c). */
#include "../../dos.h"
#include "../../rtl/dos_rtl.h"

void drive_initialize(void);
int16_t drive_is_active(int16_t drive);

/* [2732:000A] Sets file_current_drive and file_highest_drive.  The second is
 * found by going down from the last drive letter that DOS reports until
 * function 440Eh does not answer "invalid drive".
 * ORIGINAL: the search has no lower limit. */
void drive_initialize(void)
{
    uint16_t last;
    file_current_drive = (char)dos_getdisk();
    last = (uint8_t)(dos_setdisk((uint8_t)file_current_drive) - 1);
    while (dos_drive_map((uint8_t)(last + 1)) < 0) last--;
    file_highest_drive = (char)last;
}

/* [2732:003B] drive counts from 0 (A:).  Returns 1 if the drive letter is the
 * one in use for its drive: function 440Eh returns 0 (one letter) or that
 * letter.  Errors give 0 except "invalid function", which the host has not. */
int16_t drive_is_active(int16_t drive)
{
    int16_t letter = dos_drive_map((uint8_t)(drive + 1));
    if (letter < 0) return 0;
    return letter == 0 || (uint8_t)(letter - 1) == (uint16_t)drive;
}
