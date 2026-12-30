/* Chunks of IFF "FORM" files: a 4 byte tag, "FORM", the length of what
 * follows, then a type and the chunks. A chunk is a 4 byte tag, a 4 byte
 * length, high byte first, and the data, padded to an even length.
 *
 * Segment 32B0 (overlay, directory row 191), 0000..04D6, one original
 * source file; the names are assigned, not historical. No data of its own.
 *
 * Build: -ml. */

#include "dune2.h"

/* EXACT: the order of first declaration is the order of the overlay
 * entries. */
int far chunk_open(const char far *name);
Dword far chunk_read(int handle, Dword tag, void far *destination, Dword size);
void far chunk_write(int handle, Dword tag, const void far *source,
                     Dword size);
Dword far chunk_length(int handle, Dword tag);
void far chunk_close(int handle);
#include "g_saves.h"
#include "e_files.h"
#include "e_memory.h"

#define FIRST_CHUNK 12L /* behind "FORM", the length and the type */

/* [32B0:0000] Open a FORM file for reading and leave the position behind the
 * outer length.
 *
 *   returns  the handle, or -1 if the file does not begin with "FORM"
 *
 * ORIGINAL: the file is opened and closed once before, to no visible
 * purpose, and the result of the second open is not tested. */
int far chunk_open(const char far *name)
{
    int handle;
    Dword magic;

    handle = file_open(name, FILE_READ);
    file_close(handle);
    handle = file_open(name, FILE_READ);
    file_read(handle, &magic, 4L);
    if (magic == CHUNK_FORM) {
        file_seek(handle, 4L, FILE_SEEK_CURRENT);
    } else {
        file_close(handle);
        handle = -1;
    }
    return handle;
}

/* [32B0:0082] Close a handle of chunk_open; -1 is ignored. */
void far chunk_close(int handle)
{
    if (handle != -1) file_close(handle);
}

/* [32B0:0098] Find a chunk and give its length; the position is left at its
 * tag. The chunk at the present position is tried first, then all chunks
 * from the start of the file. Four zero bytes in place of a tag are passed
 * over.
 *
 *   returns  the length, or 0 if there is no such chunk
 *
 * ORIGINAL: short reads are not noticed before the search has gone back to
 * the start. */
Dword far chunk_length(int handle, Dword tag)
{
    Dword id = 0;
    Dword length;
    char first = 1;

    for (;;) {
        if (file_read(handle, &id, 4L) != 4 && !first) break;
        if (!id && file_read(handle, &id, 4L) != 4 && !first) break;
        if (file_read(handle, &length, 4L) != 4 && !first) break;
        length = long_swap_bytes(length);
        if (tag == id) {
            file_seek(handle, -8L, FILE_SEEK_CURRENT);
            return length;
        } else if (first) {
            file_seek(handle, FIRST_CHUNK, FILE_SEEK_START);
            first = 0;
        } else {
            length = (length + 1) & 0xFFFFFFFEL;
            file_seek(handle, length, FILE_SEEK_CURRENT);
        }
    }
    return 0;
}

/* [32B0:01CD] Find a chunk as chunk_length does, read at most size bytes of
 * its data and leave the position behind the chunk.
 *
 *   returns  the number of bytes asked for, size or the length of the
 *            chunk if that is less; 0 if there is no such chunk */
Dword far chunk_read(int handle, Dword tag, void far *destination, Dword size)
{
    Dword id = 0;
    Dword length;
    char first = 1;

    for (;;) {
        if (file_read(handle, &id, 4L) != 4 && !first) break;
        if (!id && file_read(handle, &id, 4L) != 4 && !first) break;
        if (file_read(handle, &length, 4L) != 4 && !first) break;
        length = long_swap_bytes(length);
        if (tag == id) {
            size = size < length ? size : length;
            file_read(handle, destination, size);
            length = (length + 1) & 0xFFFFFFFEL;
            if (size < length)
                file_seek(handle, length - size, FILE_SEEK_CURRENT);
            return size;
        } else if (first) {
            file_seek(handle, FIRST_CHUNK, FILE_SEEK_START);
            first = 0;
        } else {
            length = (length + 1) & 0xFFFFFFFEL;
            file_seek(handle, length, FILE_SEEK_CURRENT);
        }
    }
    return 0;
}

/* [32B0:0373] Write a chunk at the present position and set the length of
 * the FORM, at offset 4, to match. Nothing is done if size is 0.
 *
 * EXACT: "+ -4" and "+ -8"; subtracting gives other instructions. */
void far chunk_write(int handle, Dword tag, const void far *source, Dword size)
{
    Dword end;
    Dword start;
    Dword word;
    char pad = 0;
    int odd;

    if (size) {
        word = tag;
        odd = size & 1;
        file_write(handle, &word, 4L);
        start = file_seek(handle, 0L, FILE_SEEK_CURRENT);
        file_write(handle, &word, 4L); /* room for the length */
        file_write(handle, source, size);
        end = file_seek(handle, 0L, FILE_SEEK_CURRENT);
        if (odd) file_write(handle, &pad, 1L);
        file_seek(handle, start, FILE_SEEK_START);
        word = long_swap_bytes(end - start + -4);
        file_write(handle, &word, 4L);
        file_seek(handle, 4L, FILE_SEEK_START);
        word = long_swap_bytes(end + odd + -8);
        file_write(handle, &word, 4L);
        file_seek(handle, 0L, FILE_SEEK_END);
    }
}
