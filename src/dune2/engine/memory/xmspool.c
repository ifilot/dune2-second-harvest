/* The pool in extended memory: blocks allocated and released in memory
 * above 1 MB, and copies to and from it, through the XMS driver
 * (HIMEM.SYS).
 *
 * Resident segment 247E (directory row 74), 000E..10DD. One original
 * source file; the names are assigned, not historical. The bytes
 * 247E:0000..000D are the end of the last routine of row 73.
 *
 * Main data
 *   pool_handle      the one block of extended memory the program gets
 *                    from the driver
 *   pools            its two parts: POOL_BLOCKS for memory_allocate and
 *                    POOL_FILES for the files that file.c holds
 *   struct pool_block   the 16 byte header in front of each block, in
 *                    extended memory. The blocks of a part follow each
 *                    other without gaps; the free ones form a ring.
 *   pool_move        the parameter block of a copy by the driver
 *
 * Two kinds of numbers stand for a place in the pool. An address counts
 * the bytes from the start of the block of the driver; headers and
 * routines of this file use it. The rest of the program gets a pool
 * pointer, which looks like a far pointer: F0h plus the index of the
 * part in the top byte, and in the low 24 bits the distance from the
 * start of the part. The memory cannot be reached through it. A sum with
 * it must be worked out on all 32 bits. memory_copy (memxfer.asm) and
 * pool_contains know it by its segment.
 *
 * How the routines relate
 *   pool_initialize sets up the parts, pool_shutdown returns the memory.
 *   pool_allocate and pool_release work on the headers with
 *   pool_block_read and pool_block_write. pool_copy_to, pool_copy_from
 *   and pool_copy_between do the work of memory_copy. All copies go
 *   through xms_move (xms.asm); that file calls pool_error_report when
 *   the driver reports an error.
 *
 * Build: bcc -ml -y. */
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <dos.h>
#include "dune2.h"

/* A part of the pool, 14 bytes. */
struct pool_descriptor {
    unsigned int handle;     /* of the driver; 0 if there is no such part */
    unsigned long base;      /* +02 address of its first block */
    unsigned long size;      /* +06 with all headers */
    unsigned long free_head; /* +0A a free block, or POOL_NONE */
};

/* The header of a block, 16 bytes. The links are the addresses of other
 * headers. */
struct pool_block {
    unsigned long size;           /* without the header */
    unsigned long previous_block; /* +04 the block in front of it, or
                                   * POOL_NONE for the first */
    unsigned long next;           /* +08 the next free block; POOL_NONE
                                   * marks a block that is in use */
    unsigned long previous;       /* +0C the previous free block; not set
                                   * while the block is in use */
};

/* What the driver wants to know for a copy, 16 bytes. With handle 0 the
 * place is a far pointer, else an offset in the memory of the handle.
 * The size must be even. */
struct pool_move {
    unsigned long size;
    unsigned int source_handle;      /* +04 */
    unsigned long source;            /* +06 */
    unsigned int destination_handle; /* +0A */
    unsigned long destination;       /* +0C */
};

/* A pool pointer and its pieces. */
union pool_pointer {
    void far *pointer;
    unsigned long value;
    unsigned int words[2];  /* [1] is the segment */
    unsigned char bytes[4]; /* [3] is F0h plus the index of the part */
};

/* These two are declared here because their record is private. */
int far pool_block_write(const struct pool_block far *, unsigned long);
int far pool_block_read(struct pool_block far *, unsigned long);

/* The initialized data of this file, DS:654C..6596. */

/* [DS:654C] pool_a20_enable has taken the high memory area. */
int pool_a20_enabled = 0;
/* [DS:654E] The entry point of the driver, a far pointer; 0 without a
 * driver. xms_driver_find (xms.asm) sets it. */
unsigned long xms_entry = 0;
/* [DS:6552] The segment of the last upper memory block, set by
 * xms_umb_request (xms.asm). No reader, as for the next one. */
unsigned int xms_umb_address = 0;
/* [DS:6554] Its size in units of 16 bytes. */
unsigned int xms_umb_paragraphs = 0;
/* [DS:6556] and [DS:657E], for pool_error_report. */
char pool_error_message[] = "Run setup and remove XMS and HMA usage.";
char pool_error_format[] = "HIMEM.SYS error %x -- %s";

/* The uninitialized data of this file, DS:915A..918F.
 * EXACT: defined in front of the declaration headers, highest address first
 * (dune2.h). */
struct pool_move pool_move;        /* [DS:9180] */
unsigned char pool_handle_info[4]; /* [DS:917C] set by xms_handle_info
                                    * (xms.asm); no reader */
unsigned long pool_capacity;       /* [DS:9178] bytes in both parts; until
                                    * pool_initialize: free in all */
unsigned int pool_handle;          /* [DS:9176] */
struct pool_descriptor pools[2];   /* [DS:915A] */

#include "e_data.h"
#include "e_text.h"
#include "e_files.h"
#include "e_memory.h"
#include "e_input.h"
#include "e_time.h"

/* The size of a header, and the unit of all sizes and addresses. */
#define POOL_HEADER 16
#define ROUNDED_UP(size) (((size) + 15) & ~15L)

/* In place of an address: no block. Addresses are multiples of 16. */
#define POOL_NONE 1

/* The error of the driver when all extended memory is in use. */
#define XMS_NO_MEMORY 0xa0

/* [247E:000E] Look for the driver and ask it for the size of the largest
 * free block. Returns 0 without a driver, else that size less 1072.
 *
 * ORIGINAL: for less than 1072 bytes the difference wraps round to a
 * large number. The only caller, pool_initialize, just tests for 0. */
unsigned long far pool_detect(void)
{
    memset(pools, 0, sizeof(pools));
    if (!xms_driver_find()) return 0;
    pool_capacity = xms_free_query(0) * 1024UL;
    return pool_capacity - 1072;
}

/* [247E:005E] Get extended memory and set up the two parts, each as one
 * free block. Returns 1, or 0 if there is no driver or no memory.
 *
 *   requested   size of the first part. The second gets what the files
 *               to be held need, as far as there is memory for it.
 *
 * Even for a request of 0 the first part has the 16 bytes of a
 * header. */
int far pool_initialize(unsigned long requested)
{
    unsigned long kilobytes;
    unsigned long remaining = 0;
    struct pool_descriptor far *pool;
    struct pool_block block;
    if (!xms_entry && !pool_detect()) return 0;
    /* The sizes of the two parts, each with its header. */
    requested = ROUNDED_UP(requested);
    requested += POOL_HEADER;
    if (requested > pool_capacity)
        requested = pool_capacity;
    else {
        remaining = pool_capacity - (requested + POOL_HEADER);
        if ((long)remaining < 0) remaining = 0;
        remaining = file_preload_size(remaining);
        remaining = ROUNDED_UP(remaining);
        if (remaining) remaining += POOL_HEADER;
    }
    /* One block of the driver holds both. */
    kilobytes = (requested + remaining + 1023) >> 10;
    pool_handle = xms_allocate(kilobytes);
    if (!pool_handle) {
        xms_entry = 0;
        return 0;
    }
    pool_capacity = requested + remaining;
    /* The first part: one free block, alone in its ring. */
    if (requested) {
        pool = &pools[POOL_BLOCKS];
        pool->handle = pool_handle;
        pool->base = 0;
        pool->size = requested;
        pool->free_head = 0;
        block.size = requested - POOL_HEADER;
        block.previous_block = POOL_NONE;
        block.next = 0;
        block.previous = 0;
        pool_block_write(&block, pool->base);
    }
    /* The second part, behind the first, in the same way. */
    if (remaining) {
        pool = &pools[POOL_FILES];
        pool->handle = pool_handle;
        pool->base = requested;
        pool->size = remaining;
        pool->free_head = requested;
        block.size = remaining - POOL_HEADER;
        block.previous_block = POOL_NONE;
        block.next = requested;
        block.previous = requested;
        pool_block_write(&block, pool->base);
    }
    return 1;
}

/* [247E:02C4] The size of the largest free block in part `index`. */
unsigned long far pool_largest_free(int index)
{
    return pool_free_space(index, 0);
}

/* [247E:02D8] The size of all free blocks in part `index` together.
 * Nothing in the program calls it. */
unsigned long far pool_total_free(int index)
{
    return pool_free_space(index, 1);
}

/* [247E:02ED] Take the high memory area, the first 64 KB above 1 MB, and
 * open address line A20 for it; 1 if that worked, else 0. Nothing in the
 * program calls it. */
int far pool_a20_enable(void)
{
    if (!xms_driver_find()) return 0;
    if (xms_hma_request() && (xms_a20_query() || xms_a20_global_enable()))
        pool_a20_enabled = 1;
    return pool_a20_enabled;
}

/* [247E:0325] Undo pool_a20_enable. Nothing in the program calls it. */
void far pool_a20_disable(void)
{
    if (pool_a20_enabled) {
        xms_a20_global_disable();
        xms_hma_release();
        pool_a20_enabled = 0;
    }
}

/* [247E:0341] Allocate a block in part `index`; returns a pool pointer to
 * its data, or 0.
 *
 * The first block in the ring that is large enough is taken. The new
 * block is cut off at its end; if no more than 64 bytes would remain,
 * the whole block is given out. */
void far *far pool_allocate(unsigned long size, register int index)
{
    struct pool_descriptor far *pool = &pools[index];
    unsigned long start, position, end;
    struct pool_block block, other;
    if (!xms_entry || !size || !pool->handle || pool->free_head == POOL_NONE)
        return NULL;
    size = ROUNDED_UP(size);
    start = position = pool->free_head;
    for (;;) {
        pool_block_read(&block, position);
        if (block.size >= size) break;
        position = block.next;
        if (start == position) return NULL;
    }
    if (size + 64 >= block.size) size = block.size;
    if (size == block.size) {
        /* Take the block out of the ring. */
        if (block.previous == position)
            pool->free_head = POOL_NONE;
        else {
            pool_block_read(&other, block.previous);
            other.next = block.next;
            pool_block_write(&other, block.previous);
            pool_block_read(&other, block.next);
            other.previous = block.previous;
            pool_block_write(&other, block.next);
            pool->free_head = block.next;
        }
        block.next = POOL_NONE;
        pool_block_write(&block, position);
    } else {
        /* Cut the new block off at the end; it is put into `other`. */
        block.size -= size + POOL_HEADER;
        pool_block_write(&block, position);
        other.size = size;
        other.previous_block = position;
        other.next = POOL_NONE;
        position += block.size + POOL_HEADER;
        pool_block_write(&other, position);
        end = position + other.size + POOL_HEADER;
        if (pool->base + pool->size > end) {
            pool_block_read(&block, end);
            block.previous_block = position;
            pool_block_write(&block, end);
        }
    }
    return pool_pointer_make(index, position + POOL_HEADER);
}

/* [247E:05EA] Release a block and join it with the free blocks next to
 * it. Any pointer that is not a pool pointer, or whose block is free
 * already, is ignored.
 *
 *   before, after   the headers of the blocks on both sides. If there is
 *                   none, or it is in use, its `next` is POOL_NONE.
 *   after_after     the header behind `after`; it has to be told when the
 *                   start of the block in front of it changes */
void far pool_release(void far *pointer)
{
    struct pool_descriptor far *pool;
    unsigned long position, next, next_next;
    struct pool_block block, after, before, after_after;
    if (!pool_contains(pointer)) return;
    /* The header of the block; one with a `next` is free already. */
    position = pool_address(pointer) - POOL_HEADER;
    pool = &pools[pool_index(pointer)];
    pool_block_read(&block, position);
    if (block.next != POOL_NONE) return;
    /* The headers of the blocks in front of it and behind it. */
    if (block.previous_block == POOL_NONE)
        before.next = POOL_NONE;
    else
        pool_block_read(&before, block.previous_block);
    next = position + block.size + POOL_HEADER;
    if (pool->base + pool->size <= next) {
        after.next = POOL_NONE;
        next = POOL_NONE;
        next_next = POOL_NONE;
    } else {
        pool_block_read(&after, next);
        next_next = next + after.size + POOL_HEADER;
        if (pool->base + pool->size > next_next)
            pool_block_read(&after_after, next_next);
        else
            next_next = POOL_NONE;
    }
    if (before.next == POOL_NONE && after.next == POOL_NONE) {
        /* Nothing to join: put the block into the ring in front of the
         * head. */
        if (pool->free_head == POOL_NONE) {
            pool->free_head = position;
            block.next = block.previous = position;
        } else {
            block.next = pool->free_head;
            pool_block_read(&after, block.next);
            block.previous = after.previous;
            after.previous = position;
            if (pool->free_head == after.next)
                /* The ring has one block: it is before and after. */
                memcpy(&before, &after, sizeof(before)); /* EXACT */
            else {
                pool_block_write(&after, block.next);
                pool_block_read(&before, block.previous);
            }
            before.next = position;
            pool_block_write(&before, block.previous);
        }
        pool_block_write(&block, position);
    } else if (before.next == POOL_NONE) {
        /* Join with the free block behind it and take its place in the
         * ring. */
        block.size += after.size + POOL_HEADER;
        if (after.next == next)
            block.next = block.previous = position;
        else {
            block.next = after.next;
            block.previous = after.previous;
            pool_block_read(&after, block.next);
            after.previous = position;
            pool_block_write(&after, block.next);
            pool_block_read(&before, block.previous);
            before.next = position;
            pool_block_write(&before, block.previous);
        }
        pool_block_write(&block, position);
        if (pool->free_head == next) pool->free_head = position;
        if (next_next != POOL_NONE) {
            after_after.previous_block = position;
            pool_block_write(&after_after, next_next);
        }
    } else if (after.next == POOL_NONE) {
        /* Join with the free block in front of it, which stays where it
         * is in the ring. */
        if (next != POOL_NONE) {
            after.previous_block = block.previous_block;
            pool_block_write(&after, next);
        }
        before.size += block.size + POOL_HEADER;
        pool_block_write(&before, block.previous_block);
    } else {
        /* Join all three into `before`. */
        before.size += block.size + after.size + 2 * POOL_HEADER;
        pool_block_write(&before, block.previous_block);
        if (pool->free_head == next) pool->free_head = block.previous_block;
        if (next_next != POOL_NONE) {
            after_after.previous_block = block.previous_block;
            pool_block_write(&after_after, next_next);
        }
        /* Take `after` out of the ring. */
        memcpy(&block, &after, sizeof(block)); /* EXACT: no assignment */
        pool_block_read(&before, block.previous);
        before.next = block.next;
        pool_block_write(&before, block.previous);
        pool_block_read(&after, block.next);
        after.previous = block.previous;
        pool_block_write(&after, block.next);
    }
}

/* [247E:0AE5] Give the memory back to the driver. After this pool_allocate
 * returns 0. */
void far pool_shutdown(void)
{
    if (!xms_entry) return;
    if (pool_handle) xms_release(pool_handle);
    xms_entry = 0;
}

/* [247E:0B12] The handle of the driver for a pool pointer. */
unsigned int far pool_handle_of(const void far *p)
{
    return pools[pool_index(p)].handle;
}

/* [247E:0B31] The address for a pool pointer. */
unsigned long far pool_address(const void far *p)
{
    unsigned long address = (unsigned long)p + pools[pool_index(p)].base;
    /* EXACT: the segment word alone is changed. */
    ((unsigned int *)&address)[1] &= 0xff;
    return address;
}

/* [247E:0B6F] The size of the block that a pool pointer stands for, or 0.
 * The pointer must be the one that pool_allocate gave. */
unsigned long far pool_block_size(const void far *p)
{
    struct pool_block block;
    if (!pool_contains(p)) return 0;
    pool_block_read(&block, pool_address(p) - POOL_HEADER);
    return block.size;
}

/* [247E:0BB9] Whether a pointer is a pool pointer: 1 or 0.
 *
 * DEFECT: part 2 is accepted, but there are only two; for it the words
 * behind the table are read. original-defects-notes.txt. */
int far pool_contains(const void far *p)
{
    union pool_pointer address;
    int index;
    address.pointer = p;
    if (address.words[1] < POOL_TOKEN_SEGMENT) return 0;
    index = address.bytes[3] & 15;
    if (index > 2) return 0;
    address.words[1] &= 0xff;
    if (address.value >= pools[index].size) return 0; /* EXACT: if */
    return 1;
}

/* [247E:0C14] Copy from conventional memory to the pool; returns the
 * result of xms_move, 0 for an error.
 *
 * The driver copies an even number of bytes only. For an odd number one
 * byte is copied first, by reading a pair of bytes from the pool,
 * changing one and writing the pair back: the first byte if the
 * destination has an odd address, else the last. */
int far pool_copy_to(const void far *source, void far *destination,
                     unsigned long size)
{
    unsigned char pair[2];
    unsigned char far *last;
    if (size & 1) {
        size--;
        if (pool_address(destination) & 1) {
            pool_copy_from((unsigned char far *)destination - 1, pair, 2);
            pair[1] = *(const unsigned char far *)source;
            pool_copy_to(pair, (unsigned char far *)destination - 1, 2);
            /* One is added to the offset of the far pointer, but to all
             * 32 bits of the pool pointer. EXACT: in place. */
            (*(const unsigned char far **)&source)++;
            (*(unsigned long *)&destination) += 1;
        } else {
            pool_copy_from((void far *)((unsigned long)destination + size),
                           pair, 2);
            last = pool_far_pointer_add((void far *)source, size);
            pair[0] = *last;
            pool_copy_to(pair, (void far *)((unsigned long)destination + size),
                         2);
        }
    }
    pool_move.size = size;
    pool_move.source_handle = 0;
    pool_move.source = (unsigned long)source;
    pool_move.destination_handle = pool_handle_of(destination);
    pool_move.destination = pool_address(destination);
    return xms_move();
}

/* [247E:0D4B] Copy from the pool to conventional memory. An odd byte is
 * copied first, as in pool_copy_to. */
int far pool_copy_from(const void far *source, void far *destination,
                       unsigned long size)
{
    unsigned char pair[2];
    unsigned char far *last;
    if (size & 1) {
        size--;
        if (pool_address(source) & 1) {
            pool_copy_from((const unsigned char far *)source - 1, pair, 2);
            *(unsigned char far *)destination = pair[1];
            /* EXACT: in place, as in pool_copy_to. */
            (*(unsigned char far **)&destination)++;
            (*(unsigned long *)&source) += 1;
        } else {
            pool_copy_from((void far *)((unsigned long)source + size), pair,
                           2);
            last = pool_far_pointer_add(destination, size);
            *last = pair[0];
        }
    }
    pool_move.size = size;
    pool_move.source_handle = pool_handle_of(source);
    pool_move.source = pool_address(source);
    pool_move.destination_handle = 0;
    pool_move.destination = (unsigned long)destination;
    return xms_move();
}

/* [247E:0E44] Copy inside the pool. The number of bytes must be even. */
int far pool_copy_between(const void far *source, void far *destination,
                          unsigned long size)
{
    pool_move.size = size;
    pool_move.source_handle = pool_handle_of(source);
    pool_move.source = pool_address(source);
    pool_move.destination_handle = pool_handle_of(destination);
    pool_move.destination = pool_address(destination);
    return xms_move();
}

/* [247E:0EA1] An ordinary far pointer moved by any number of bytes. */
void far *far pool_far_pointer_add(void far *p, long offset)
{
    return MK_FP(FP_SEG(p) + (unsigned int)(offset >> 4),
                 FP_OFF(p) + ((unsigned int)offset & 15));
}

/* [247E:0EC9] Write a header to the pool. */
int far pool_block_write(const struct pool_block far *block,
                         unsigned long address)
{
    pool_move.size = POOL_HEADER;
    pool_move.source_handle = 0;
    pool_move.source = (unsigned long)block;
    pool_move.destination_handle = pool_handle;
    pool_move.destination = address;
    return xms_move();
}

/* [247E:0F07] Read a header from the pool. */
int far pool_block_read(struct pool_block far *block, unsigned long address)
{
    pool_move.size = POOL_HEADER;
    pool_move.source_handle = pool_handle;
    pool_move.source = address;
    pool_move.destination_handle = 0;
    pool_move.destination = (unsigned long)block;
    return xms_move();
}

/* [247E:0F45] The pool pointer for an address in part `index`. */
void far *far pool_pointer_make(int index, unsigned long address)
{
    union pool_pointer p;
    p.value = address - pools[index].base;
    p.bytes[3] |= 0xf0 | index;
    return p.pointer;
}

/* [247E:0F7D] The part that a pool pointer belongs to. */
int far pool_index(const void far *pointer)
{
    union pool_pointer p;
    p.pointer = (void far *)pointer;
    return p.bytes[3] & 15;
}

/* [247E:0F9D] Go once round the ring of free blocks in part `index`.
 *
 *   total    0 for the size of the largest block, else of all together */
unsigned long far pool_free_space(register int index, int total)
{
    struct pool_descriptor far *pool = &pools[index];
    unsigned long capacity, position, start;
    struct pool_block block;
    if (!xms_entry || !pool->handle || index >= 2 ||
        pool->free_head == POOL_NONE)
        return 0;
    start = position = pool->free_head;
    capacity = 0;
    do {
        pool_block_read(&block, position);
        position = block.next;
        if (!total) {
            if (capacity < block.size) capacity = block.size;
        } else
            capacity += block.size;
    } while (start != position);
    return capacity;
}

/* [247E:1075] Show an error of the driver on the monochrome screen
 * (monotext.asm), wait a moment and then for a key. Codes below 80h and
 * XMS_NO_MEMORY are passed over. */
void far pool_error_report(register int error)
{
    const char far *message;
    if (error < 0x80 || error == XMS_NO_MEMORY) return;
    message = pool_error_message; /* EXACT: the local */
    sprintf(text_buffer, pool_error_format, error, message);
    console_print_at(text_buffer, 0, 0, 2);
    clock_wait(60);
    input_queue_reset();
    input_key_read();
}
