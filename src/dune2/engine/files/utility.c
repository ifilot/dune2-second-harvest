/* Helpers of the engine library: a step by step change of a table of
 * numbers, number parsing, and loading and saving of whole files.
 *
 * Resident segment 2196 (directory row 43), 0000..0626. One original
 * source file; the names are assigned, not historical.
 *
 * Main data
 *   whole_file_error_state   what went wrong in the last whole_file_
 *                            routine that was called (WHOLE_FILE_...)
 *   the interpolate_ data    the state of the one change under way
 *
 * The whole_file_ routines use the C library directly, not the
 * catalogue and the handles of file.c. Of all routines here the program
 * calls only whole_file_load_aligned, for sound drivers (sounddrv.c),
 * and what that one uses.
 *
 * Build: bcc -ml -y.
 * EXACT: three forms stand here for "return 0", "maximum / 2" and
 * "text[index]": the RETURN_ macros and the two pieces of assembly. The
 * original was compiled with Borland C++ 2.0, which gives its bytes from
 * plain C; the 3.1 used here gives others (notes-files.txt). */
#include <alloc.h>
#include <ctype.h>
#include <io.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <string.h>
#include <dos.h>
#include "dune2.h"

/* Early returns of 0 or -1. The value goes into AX, or DX and AX for a
 * long or a pointer, and the routine ends at its last label.
 * EXACT: the label in front of the jump is not used by anything; it
 * keeps the compiler from joining equal returns. */
/* clang-format off */
#define RETURN_ZERO(label) { _AX = 0; label: goto done; }
#define RETURN_FAR_ZERO(label) { _DX = 0; _AX = 0; label: goto done; }
#define RETURN_MINUS_ONE(label) { _DX = -1; _AX = -1; label: goto done; }
/* clang-format on */

/* [DS:5DE6] The result of the last whole_file_ routine. */
int whole_file_error_state = 0;
/* [DS:5DE8] Not 0: the next interpolate_step starts a new change. */
int interpolate_needs_setup = 1;
/* [DS:5DEA] The digits of number_parse. */
char number_digits[] = "0123456789ABCDEF";

/* The uninitialized data of this file, DS:8F4A..8F59: the change that
 * interpolate_step works on. The three tables have one entry for each
 * value.
 * EXACT: defined in front of the declaration headers, highest address first
 * (dune2.h). */
int interpolate_remaining;       /* [DS:8F58] steps still to do */
int interpolate_maximum;         /* [DS:8F56] the largest difference */
int far *interpolate_directions; /* [DS:8F52] 1 or -1 */
int far *interpolate_deltas;     /* [DS:8F4E] differences, not negative */
int far *interpolate_errors;     /* [DS:8F4A] running sums */

#include "e_files.h"
#include "e_memory.h"

/* The values of whole_file_error_state. */
enum {
    WHOLE_FILE_OK = 0,
    WHOLE_FILE_NO_MEMORY = 2,
    WHOLE_FILE_NOT_OPENED = 3,
    WHOLE_FILE_WRITE_ERROR = 4, /* or the file could not be created */
    WHOLE_FILE_READ_ERROR = 5,  /* or its size is not known */
    WHOLE_FILE_SHORT_WRITE = 6  /* fewer bytes went out than asked */
};

/* The bytes of one DOS call. */
#define WHOLE_FILE_CHUNK 4096

/* [2196:0000] Move the `count` numbers of `values` one step closer to
 * `target`: the first call works out the differences, and each call
 * changes every number by at most 1, so that all arrive together after
 * as many steps as the largest difference. Returns 1, or 0 from the call
 * after the last step, which releases the tables.
 *
 * Nothing in the program calls it. GUESS: a palette fade.
 *
 * ORIGINAL: when the largest difference is 1 the running sums start at 0
 * and never pass it, so nothing is changed. */
int far interpolate_step(int far *values, const int far *target, int count)
{
    register int index;
    register int difference;

    if (interpolate_needs_setup) {
        interpolate_errors = malloc(count * sizeof(int));
        interpolate_deltas = malloc(count * sizeof(int));
        interpolate_directions = malloc(count * sizeof(int));
        interpolate_maximum = 0;
        for (index = 0; index < count; index++) {
            difference = values[index] - target[index];
            if (difference < 0) {
                difference = -difference;
                interpolate_directions[index] = 1;
            } else {
                interpolate_directions[index] = -1;
            }
            interpolate_deltas[index] = difference;
            if (difference > interpolate_maximum)
                interpolate_maximum = difference;
        }
        /* EXACT: difference = interpolate_maximum / 2, by division. */
        /* clang-format off */
        asm mov ax,word ptr interpolate_maximum
        asm mov bx,2
        asm cwd
        asm idiv bx
        difference = _AX;
        /* clang-format on */
        for (index = 0; index < count; index++)
            interpolate_errors[index] = difference;
        interpolate_remaining = interpolate_maximum;
        interpolate_needs_setup = 0;
    }

    if (interpolate_remaining-- == 0) {
        free(interpolate_errors);
        free(interpolate_deltas);
        free(interpolate_directions);
        interpolate_needs_setup = 1;
        RETURN_ZERO(stop1)
    }
    for (index = 0; index < count; index++) {
        if ((interpolate_errors[index] += interpolate_deltas[index]) >
            interpolate_maximum) {
            interpolate_errors[index] -= interpolate_maximum;
            values[index] += interpolate_directions[index];
        }
    }
    return 1;
done:;
}

/* [2196:0182] The value of a string of digits in a base of 2 to 16, -1
 * if there is another character in it. There is no sign, and an empty
 * string gives 0. Nothing in the program calls it. */
long far number_parse(char far *text, int base)
{
    long number = 0;
    register int digit;
    /* The index is in DI for the assembly below. EXACT: and not in a
     * register variable, which the compiler no longer puts there when
     * assembly names DI; nor may the test be turned round. */
#define index _DI
    for (index = 0; strlen(text) > index; index++) {
        for (digit = 0; digit < base; digit++) {
            /* EXACT: AX = text[index], with the index added in the
             * address. */
            /* clang-format off */
            asm les bx,text
            asm mov al,es:[bx+di]
            asm cbw
            if (toupper(_AX) == number_digits[digit]) {
                /* clang-format on */
                number = number * base + digit;
                break;
            }
        }
        if (digit == base) RETURN_MINUS_ONE(stop1)
    }
    return number;
#undef index
done:;
}

/* [2196:020E] The error state (WHOLE_FILE_...). Nothing in the program
 * calls it. */
int far whole_file_error(void)
{
    return whole_file_error_state;
}

/* [2196:0218] The size of a file, or -1. */
long far whole_file_size(const char far *name)
{
    long size;
    register int descriptor;

    whole_file_error_state = WHOLE_FILE_OK;
    descriptor = open(name, O_RDONLY | O_BINARY);
    if (descriptor == -1) {
        whole_file_error_state = WHOLE_FILE_NOT_OPENED;
        RETURN_MINUS_ONE(stop1)
    }
    size = filelength(descriptor);
    if (size == -1) whole_file_error_state = WHOLE_FILE_READ_ERROR;
    close(descriptor);
    return size;
done:;
}

/* [2196:027F] Load a file; returns its place, or 0 for an error.
 *
 *   buffer   where to put it; if null, a block of the heap is allocated
 *
 * DEFECT: when opening or reading fails the block is released with
 * free, also if it is the buffer of the caller, and after a read error
 * the DOS handle stays open. */
void far *far whole_file_load(const char far *name, void far *buffer)
{
    unsigned long size;
    unsigned char far *working;
    unsigned char far *allocated;
    register int descriptor;
    register int transferred;

    whole_file_error_state = WHOLE_FILE_OK;
    size = whole_file_size(name);
    if (size == -1) {
        whole_file_error_state = WHOLE_FILE_NOT_OPENED;
        RETURN_FAR_ZERO(stop1)
    }
    /* EXACT: the test this way round. */
    working = allocated = !buffer ? farmalloc(size) : buffer;
    if (!working) {
        whole_file_error_state = WHOLE_FILE_NO_MEMORY;
        RETURN_FAR_ZERO(stop2)
    }
    descriptor = open(name, O_RDONLY | O_BINARY);
    if (descriptor == -1) {
        free(allocated);
        whole_file_error_state = WHOLE_FILE_NOT_OPENED;
        RETURN_FAR_ZERO(stop3)
    }
    while (size >= WHOLE_FILE_CHUNK) {
        transferred = read(descriptor, working, WHOLE_FILE_CHUNK);
        if (transferred != WHOLE_FILE_CHUNK) {
            free(allocated);
            whole_file_error_state = WHOLE_FILE_READ_ERROR;
            RETURN_FAR_ZERO(stop4)
        }
        size -= WHOLE_FILE_CHUNK;
        working = pointer_add(working, WHOLE_FILE_CHUNK);
    }
    transferred = read(descriptor, working, size);
    if (transferred != (unsigned int)size) {
        free(allocated);
        whole_file_error_state = WHOLE_FILE_READ_ERROR;
        RETURN_FAR_ZERO(stop5)
    }
    close(descriptor);
    return allocated;
done:;
}

/* [2196:03D9] Load a file into a new block, at offset 0 of a segment.
 * Returns its place, or 0 for an error. The heap block starts up to 16
 * bytes in front of it, and nothing records where.
 *
 * DEFECT: when loading fails the block is not released properly:
 * whole_file_load passes the aligned address to free. */
void far *far whole_file_load_aligned(const char far *name)
{
    unsigned long size;
    void far *buffer;

    size = whole_file_size(name);
    if (size == -1) {
        whole_file_error_state = WHOLE_FILE_NOT_OPENED;
        RETURN_FAR_ZERO(stop1)
    }
    size += 16;
    if (farcoreleft() < size) {
        whole_file_error_state = WHOLE_FILE_NO_MEMORY;
        RETURN_FAR_ZERO(stop2)
    }
    buffer = MK_FP(FP_SEG(farmalloc(size)) + 1, 0);
    if (!whole_file_load(name, buffer)) RETURN_FAR_ZERO(stop3)
    return buffer;
done:;
}

/* [2196:046D] Write a new file, or replace the one there is; 1, or 0 for
 * an error. Nothing in the program calls it.
 *
 * ORIGINAL: after a write error the DOS handle stays open; so also in
 * whole_file_append. */
int far whole_file_save(const char far *name, const void far *buffer,
                        unsigned long size)
{
    register int transferred;
    register int descriptor;

    whole_file_error_state = WHOLE_FILE_OK;
    descriptor = open(name, O_RDWR | O_CREAT | O_TRUNC | O_BINARY,
                      S_IREAD | S_IWRITE);
    if (descriptor == -1) {
        whole_file_error_state = WHOLE_FILE_WRITE_ERROR;
        RETURN_ZERO(stop1)
    }
    while (size >= WHOLE_FILE_CHUNK) {
        transferred = write(descriptor, buffer, WHOLE_FILE_CHUNK);
        if (transferred == -1) {
            whole_file_error_state = WHOLE_FILE_WRITE_ERROR;
            RETURN_ZERO(stop2)
        }
        if (transferred != WHOLE_FILE_CHUNK) {
            whole_file_error_state = WHOLE_FILE_SHORT_WRITE;
            RETURN_ZERO(stop3)
        }
        size -= WHOLE_FILE_CHUNK;
        buffer = pointer_add(buffer, WHOLE_FILE_CHUNK);
    }
    transferred = write(descriptor, buffer, size);
    if (transferred == -1) {
        whole_file_error_state = WHOLE_FILE_WRITE_ERROR;
        RETURN_ZERO(stop4)
    }
    if (transferred != (unsigned int)size) {
        whole_file_error_state = WHOLE_FILE_SHORT_WRITE;
        RETURN_ZERO(stop5)
    }
    close(descriptor);
    return 1;
done:;
}

/* [2196:054C] Write at the end of a file, which must exist; 1, or 0 for
 * an error. Nothing in the program calls it. */
int far whole_file_append(const char far *name, const void far *buffer,
                          unsigned long size)
{
    register int transferred;
    register int descriptor;

    whole_file_error_state = WHOLE_FILE_OK;
    descriptor = open(name, O_RDWR | O_APPEND | O_BINARY);
    if (descriptor == -1) {
        whole_file_error_state = WHOLE_FILE_NOT_OPENED;
        RETURN_ZERO(stop1)
    }
    while (size >= WHOLE_FILE_CHUNK) {
        transferred = write(descriptor, buffer, WHOLE_FILE_CHUNK);
        if (transferred == -1) {
            whole_file_error_state = WHOLE_FILE_WRITE_ERROR;
            RETURN_ZERO(stop2)
        }
        if (transferred != WHOLE_FILE_CHUNK) {
            whole_file_error_state = WHOLE_FILE_SHORT_WRITE;
            RETURN_ZERO(stop3)
        }
        size -= WHOLE_FILE_CHUNK;
        buffer = pointer_add(buffer, WHOLE_FILE_CHUNK);
    }
    transferred = write(descriptor, buffer, size);
    if (transferred == -1) {
        whole_file_error_state = WHOLE_FILE_WRITE_ERROR;
        RETURN_ZERO(stop4)
    }
    if (transferred != (unsigned int)size) {
        whole_file_error_state = WHOLE_FILE_SHORT_WRITE;
        RETURN_ZERO(stop5)
    }
    close(descriptor);
    return 1;
done:;
}
