/* Resource files: a whole file read, written or loaded through the
 * handles of file.c, and packed files, which are loaded and unpacked in
 * the page buffers.
 *
 * Resident segment 229C (directory row 59), 000B..030E. One original
 * source file; the names are assigned, not historical.
 *
 * Main data: the head of a packed file, 10 bytes
 *   +0  word   length of the rest of the file; only on disk
 *   +2  byte   how the data is packed (PACKED_...)
 *   +3  byte   not used here
 *   +4  long   length of the unpacked data
 *   +8  word   length of an extra block, which stands in front of the
 *              data; in a picture that is the palette (picture.c)
 * The last eight bytes, from the byte at +2 on, are the header that
 * stands in front of the data in memory.
 *
 * Build: bcc -ml -y. */

#include <dos.h>
#include "dune2.h"
#include "e_data.h"
#include "e_video.h"
#include "e_files.h"
#include "e_memory.h"

/* The ways the data is packed. */
enum {
    PACKED_NOT = 0,   /* stored as it is */
    PACKED_RUNS = 3,  /* resource_decode3 */
    PACKED_COPIES = 4 /* resource_decode4 */
};

/* The header in memory: its size, and the places of its members. */
#define PACKED_HEADER 8
#define PACKED_LENGTH 2
#define PACKED_EXTRA 6

/* [229C:000B] Read up to `size` bytes from the start of a file; returns
 * the number read. */
unsigned long far resource_read_file(const char far *name, void far *buffer,
                                     unsigned long size)
{
    register int handle;
    handle = file_open(name, FILE_READ);
    size = file_read(handle, buffer, size);
    file_close(handle);
    return size;
}

/* [229C:0050] Write a new file, or replace the one there is; returns the
 * number of bytes written. Nothing in the program calls it. */
long far resource_write_file(const char far *name, const void far *buffer,
                             long size)
{
    register int handle;
    handle = file_open(name, FILE_WRITE);
    size = file_write(handle, buffer, size);
    file_close(handle);
    return size;
}

/* [229C:0095] Load a file into a new block; returns the block, or 0 when
 * there is no memory.
 *
 *   mode     MEMORY_... for memory_allocate */
char far *far resource_load(const char far *name, unsigned int mode)
{
    unsigned long size;
    char far *buffer;
    register int handle;
    handle = file_open(name, FILE_READ);
    size = file_size(handle);
    buffer = memory_allocate(size, mode);
    if (buffer) file_read(handle, buffer, size);
    file_close(handle);
    return buffer;
}

/* [229C:0105] Load a packed file and unpack it into a page buffer;
 * returns the length of the unpacked data.
 *
 *   index    the page buffer (resource_slot) for the packed data
 *   destination_index  the one for the result
 *   optional  receives the extra block of the file; if null, that block
 *             is passed over
 *
 * The packed data is put at the end of its page, at a multiple of 16, so
 * both pages may be the same (RGNCLK.CPS is loaded with 5 and 5).
 * The first eight bytes of page `index` are overwritten as well: the
 * header is read there first. */
unsigned long far resource_load_packed(const char far *name,
                                       unsigned int index,
                                       unsigned int destination_index,
                                       void far *optional)
{
    unsigned int size;
    unsigned char far *header;
    unsigned char far *destination;
    register int handle;
    register unsigned int skip;
    /* Read the header, and the extra block if it is wanted. */
    header = resource_slot(index);
    handle = file_open(name, FILE_READ);
    file_read(handle, &size, 2);
    file_read(handle, header, PACKED_HEADER);
    size -= PACKED_HEADER;
    skip = *(unsigned int far *)(header + PACKED_EXTRA);
    if (optional && skip)
        file_read(handle, optional, skip);
    else
        file_seek(handle, skip, FILE_SEEK_CURRENT);
    *(unsigned int far *)(header + PACKED_EXTRA) = 0;
    size -= skip;
    /* Move the header to the end of the page and read the data behind it. */
    destination = MK_FP(page_segments[index], 0);
    destination += page_sizes[index] - (size + PACKED_HEADER);
    destination = memory_normalize(destination);
    destination = MK_FP(FP_SEG(destination), 0);
    memory_copy(header, destination, PACKED_HEADER);
    file_read(handle, destination + PACKED_HEADER, size);
    file_close(handle);
    return resource_unpack(destination, resource_slot(destination_index));
}

/* [229C:0245] Unpack data that starts with the header; returns the length
 * of the result. For PACKED_RUNS both must start at offset 0 of their
 * segment.
 *
 * ORIGINAL: for another kind of packing nothing is done and the value
 * returned is not set. */
unsigned long far resource_unpack(const void far *packed, void far *output)
{
    const unsigned char far *source = packed;
    unsigned char far *destination = output;
    unsigned long result;
    register unsigned int skip;
    switch (*source) {
    case PACKED_NOT:
        result = *(const unsigned long far *)(source + PACKED_LENGTH);
        source += PACKED_EXTRA; /* EXACT: in three steps, here and below */
        skip = *(const unsigned int far *)source;
        source += 2;
        source += skip;
        memory_copy(source, destination, result);
        break;
    case PACKED_RUNS:
        result = resource_decode3(FP_SEG(source), FP_SEG(destination));
        break;
    case PACKED_COPIES:
        source += PACKED_EXTRA;
        skip = *(const unsigned int far *)source;
        source += 2;
        source += skip;
        result = resource_decode4(source, destination, 0xFFFF);
        break;
    }
    return result;
}

/* [229C:030A] Does nothing. Nothing in the program calls it. */
void far resource_noop(void)
{
}
