/* Loading a font file into memory.
 *
 * Resident segment 22CC (directory row 60), 000F..00E7. One original source
 * file; the names are assigned, not historical.
 *
 * Build: bcc -ml.
 */

#include "dune2.h"
#include "e_text.h"
#include "e_files.h"
#include "e_memory.h"

/* [22CC:000F] Load a font file into a new block of memory.
 *
 *   returns  the block, or a null pointer if the file is missing, its
 *            size cannot be read or it is not a font of this format
 *
 * The first word of the file is the size of the whole file, that word
 * included. The bytes at offsets 2 and 3 of a font are 0 and 5.
 *
 * DEFECT: the file stays open when the size cannot be read, neither the
 * allocation nor the second read is checked, and a block of the wrong
 * format is not freed.
 */
unsigned char far *far font_load(const char far *name)
{
    signed char valid;
    unsigned char far *buffer = 0;
    unsigned int size;
    int handle;

    if (file_find(name)) {
        handle = file_open(name, FILE_READ);
        if (file_read(handle, &size, 2L) != 2L) return 0;
        buffer = memory_allocate((unsigned long)size, MEMORY_CLEAR);
        *(unsigned int far *)buffer = size;
        file_read(handle, buffer + 2, (unsigned long)(size - 2));
        file_close(handle);
    } else
        return 0;
    valid = 0; /* EXACT: the test goes through this flag */
    if (buffer[2] == 0 && buffer[3] == 5) valid = 1;
    if (!valid) return 0;
    return buffer;
}
