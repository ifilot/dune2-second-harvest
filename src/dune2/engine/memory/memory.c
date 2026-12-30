/* The memory manager: blocks of conventional memory from the heap of the
 * C library, and blocks of extended memory through the pool.
 *
 * Resident segment 2145 (directory row 41), 000E..046D. One original
 * source file; the names are assigned, not historical.
 *
 * Main data
 *   the flags byte   the byte in front of each block of conventional
 *                    memory. It holds the MEMORY_ bits the block was
 *                    asked for with (types.h); for an aligned block the
 *                    low four bits are 15 minus the offset at which the
 *                    heap block starts. A block in extended memory has
 *                    no such byte.
 *   memory_retry     what to call when the heap is exhausted (engdata.c)
 *
 * How the routines relate
 *   memory_allocate and memory_release work for both kinds of memory
 *   and pass extended memory on to xmspool.c. The other three know the
 *   heap only.
 *
 * Build: bcc -ml -y. */
#include <alloc.h>
#include <dos.h>
#include <mem.h>
#include <stdlib.h>
#include <string.h>
#include "dune2.h"
#include "g_flow.h"
#include "e_data.h"
#include "e_video.h"
#include "e_text.h"
#include "e_memory.h"
#include "e_input.h"

/* The initialized data of this file, DS:5DDA..5DE5: numbers of bytes. */

/* [DS:5DDA] The least that was free after an allocation. Nothing reads
 * it but memory_allocate itself. */
unsigned long memory_low_water = 1000000;
/* [DS:5DDE] The most that was in use; main prints it. */
unsigned long memory_peak_used = 0;
/* [DS:5DE2] The largest free block before the first allocation. */
unsigned long memory_initial_capacity = 0;

/* The most bytes cleared in one call; a multiple of 16. */
#define CLEAR_CHUNK 32000


/* [2145:000E] Allocate a block; returns 0 when there is no memory and
 * memory_retry gives up. (The two handlers in memfail.c end the program
 * instead.)
 *
 *   mode     a sum of MEMORY_CLEAR, MEMORY_ALIGNED, MEMORY_EXTENDED
 *
 * The heap block is larger than `size`: by the flags byte, or by 16
 * bytes for an aligned block, so that it can start at the next multiple
 * of 16. With MEMORY_EXTENDED the other two bits have no effect.
 *
 * ORIGINAL: a request that fails in extended memory is counted in
 * memory_allocation_count all the same. */
void far *far memory_allocate(unsigned long size, int mode)
{
    unsigned char far *buffer;
    unsigned long remaining;
    unsigned long free_bytes;
    unsigned char far *working;
    if (!memory_initial_capacity)
        memory_initial_capacity = memory_largest_free();
    if (mode & MEMORY_EXTENDED) {
        buffer = pool_allocate(size, POOL_BLOCKS);
    } else {
        /* From the heap, with room for the flags byte; as often as
         * memory_retry says that it is worth another try. */
        remaining = size;
        size += (mode & MEMORY_ALIGNED) ? 16 : 1;
        for (;;) {
            /* EXACT: the inner loop, and two tests with a break. */
            while ((buffer = farmalloc(size)) == 0) {
                break;
            }
            if (buffer || !memory_retry) break;
            if (!memory_retry()) break;
        }
        if (!buffer) return 0;
        buffer = memory_normalize(buffer);
        if (mode & MEMORY_ALIGNED) {
            /* The flags go to offset 15, the last byte in front of the
             * next segment. The offset is below 16 here.
             * EXACT: the local belongs to this block; declared at the
             * top of the routine it gives other bytes. */
            unsigned char gap = 15 - FP_OFF(buffer);
            buffer[gap] = gap | mode;
            buffer = MK_FP(FP_SEG(buffer) + 1, 0);
        } else {
            *buffer++ = mode;
        }
        /* Clear the block in pieces, for memset takes a word. */
        if (mode & MEMORY_CLEAR) {
            working = buffer;
            while (remaining > CLEAR_CHUNK) {
                memset(working, 0, CLEAR_CHUNK);
                remaining -= CLEAR_CHUNK;
                working = MK_FP(FP_SEG(working) + CLEAR_CHUNK / 16,
                                FP_OFF(working));
            }
            memset(working, 0, remaining);
        }
        /* The least that was ever free, the most that was ever used. */
        free_bytes = memory_total_free();
        if (free_bytes < memory_low_water) memory_low_water = free_bytes;
        if (memory_initial_capacity - free_bytes > memory_peak_used)
            memory_peak_used = memory_initial_capacity - free_bytes;
    }
    memory_allocation_count++;
    return buffer;
}

/* [2145:01CC] Free a block of either kind of memory; a null pointer is
 * ignored. The flags byte tells where the heap block starts. */
void far memory_release(void far *buffer)
{
    unsigned char far *header;
    unsigned char flags;
    if (!buffer) return;
    if (pool_contains(buffer)) {
        pool_release(buffer);
    } else {
        header = MK_FP(FP_SEG(buffer) - 1, FP_OFF(buffer) + 15);
        flags = *header;
        if (flags & MEMORY_ALIGNED)
            free(MK_FP(FP_SEG(header), 15 - (flags & 15)));
        else {
            /* EXACT: two calls, not one with ?: */
            if (FP_OFF(buffer))
                free(MK_FP(FP_SEG(buffer), FP_OFF(buffer) - 1));
            else
                free(MK_FP(FP_SEG(buffer) - 1, FP_OFF(buffer) + 15));
        }
    }
    memory_allocation_count--;
}

/* [2145:0260] Change the size of a block of conventional memory; returns
 * its new place, or 0. Nothing in the program calls it.
 *
 * DEFECT: for an aligned block the result of farrealloc is not tested;
 * if it is null the flags are written to 0000:000F and the pointer
 * returned is 0001:0000. */
void far *far memory_reallocate(void far *buffer, unsigned long size)
{
    unsigned char far *header;
    unsigned char adjustment;
    unsigned char flags;
    if (FP_OFF(buffer))
        header = (unsigned char far *)buffer - 1;
    else
        header = MK_FP(FP_SEG(buffer) - 1, FP_OFF(buffer) + 15);
    adjustment = *header & 15;
    flags = *header & 0xf0;
    size += (flags & MEMORY_ALIGNED) ? 16 : 1;
    if (flags & MEMORY_ALIGNED) {
        header = farrealloc(MK_FP(FP_SEG(header), 15 - adjustment), size);
        adjustment = 16 - FP_OFF(header);
        *(header + adjustment - 1) = (adjustment - 1) | flags;
        header = MK_FP(FP_SEG(header) + 1, 0);
    } else {
        header = farrealloc(header, size);
        if (header) *header++ = flags;
    }
    return header;
}

/* [2145:033E] The size of the largest free block of conventional memory,
 * less the 16 bytes an aligned block needs in addition. A damaged heap
 * ends the program with a message. */
long far memory_largest_free(void)
{
    long largest;
    struct farheapinfo info;
    if (heapcheck() == _HEAPCORRUPT) {
        game_cleanup();
        dos_print(memory_heap_error);
        input_key_read();
        exit(5);
    }
    largest = farcoreleft();
    info.ptr = 0; /* the walk starts at the first block */
    while (farheapwalk(&info) == _HEAPOK) {
        if (!info.in_use && info.size > largest) largest = info.size;
    }
    largest -= 16;
    return MAXIMUM(largest, 0);
}

/* [2145:03E5] The size of all free conventional memory together. A
 * damaged heap ends the program, as above, but game_cleanup is called
 * after the message here, not before it. */
unsigned long far memory_total_free(void)
{
    unsigned long total;
    struct farheapinfo info;
    if (heapcheck() == _HEAPCORRUPT) {
        bios_mode_select(BIOS_MODE_RESTORE);
        dos_print(memory_heap_error);
        input_key_read();
        game_cleanup();
        exit(5);
    }
    total = farcoreleft();
    info.ptr = 0;
    while (farheapwalk(&info) == _HEAPOK) {
        if (!info.in_use) total = total + info.size; /* EXACT */
    }
    return total;
}
