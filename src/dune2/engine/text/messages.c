/* The texts of the engine library: thirty-two pointers, followed by their
 * literals. Other files print them through the pointers.
 *
 * Directory row 51 (image segment 2281, no code). One original source file
 * with data only, DS:5DFC..634F; the names are assigned, not historical.
 * The spelling "occured" is that of the original.
 *
 * Build: bcc -ml.
 */

#include "dune2.h"
#include "e_text.h"

/* clang-format off */

/* [DS:5DFC] the heap check failed (memory.c) */
const char far *memory_heap_error =
    "Ram Free Error! Press any key to exit to DOS.\r\n";
/* [DS:5E00] files are being loaded into extended memory (file.c) */
const char far *file_preload_text =
    "Taking advantage of extended memory.\r\nPlease wait...\r\n";
/* [DS:5E04] an allocation failed (memfail.c) */
const char far *memory_failure_message =
    "Insufficient memory error! Press any key to exit to DOS.\r\n";
/* [DS:5E08] the same, printed by the other handler (memfail.c) */
const char far *memory_alloc_message =
    "A memory allocation error has occured - exiting\r\n";
/* [DS:5E0C] the heap is damaged at the end of the program (shutdown.c) */
const char far *cleanup_heap_error = "\r\nMemory Corrupt!!!\r\n";
/* [DS:5E10] %s is the name of the driver overlay (gfxinit.c) */
const char far *graphics_driver_error = "\r\nCould not load overlay \"%s\".  "
                                        "Press a key to return to DOS...\r\n";
/* [DS:5E14] %s is the name of the font file (gfxinit.c) */
const char far *graphics_font_error =
    "\r\nUnable to load font %s\r\nReinstall program.\r\n";

/* [DS:5E18] The texts of the file error screen, by error number (fileerr.c).
 * Entry 12 (DS:5E48) is also shown when ESC ends the program there. */
const char far *error_formats[18] = {
    "Could not create file '%s' on disk.",
    "Illegal MODE in Open_File.",
    "Could not find file '%s'.",
    "Too many files open.",
    "Trying to close unopened file.",
    "Trying to read unopened file.",
    "Trying to write unopened file.",
    "Trying to seek unopened file.",
    "Illegal starting position in Seek_File.",
    "Trying to write resident file '%s'.",
    "Trying to Get_Resident_Index on unknown file.",
    "You are exiting with open files.",
    "A fatal disk error has occurred. Now returning to DOS.",
    "File '%s' not listed in FileData[].",
    "File length does not match size listed in FileData[].",
    "Internal Error in File_Exists().",
    "Trying to Alloc a 0 sized file entry.",
    "Failure in sort code for resident files."};

/* [DS:5E60] disk name, file name (fileerr.c) */
const char far *error_drive_format =
    "\rInsert disk %s containing '%s' into any drive";
/* [DS:5E64] file name (fileerr.c) */
const char far *error_open_failure_format = "Cannot open %s - exiting\r\n";
/* [DS:5E68] file name, error number (fileerr.c) */
const char far *error_io_failure_format =
    "IO error with %s (%d) - exiting\r\n";
/* [DS:5E6C] start-up: _OvrDosHandle is 0 (startup.c) */
const char far *startup_manager_error =
    "\r\nBorland overlay manager not enabled.\r\n";
/* [DS:5E70] start-up: the program file was not found (startup.c) */
const char far *startup_source_error =
    "\r\nProgram must be run from the source directory.\r\n";
/* [DS:5E74] start-up: too little memory (startup.c) */
const char far *startup_memory_error =
    "\r\nNot enough memory to run program.\r\n";
/* [DS:5E78] prompt of the paged text output */
const char far *window_prompt = "<MORE>";

/* clang-format on */
