/* Extended memory on the host: replaces engine/memory/xms.asm
 * [2A1E:0002..025E], and with DOS_HOST_POOL engine/memory/xmspool.c
 * [247E:000E..10DD]. XMS_BREAK and POOL_BREAK are for
 * tests/native/dos/xms_check.py, which has to notice them. */
#include "xms.h"

/* ---- xms.asm, on a machine without a driver ----------------------------
 *
 * xms_driver_find answers as the original does, and then the program calls
 * no other routine of the file. Should one be called all the same, it does
 * what it does with a driver that refuses everything: AX = 0, BL = 80h (not
 * implemented), DX = 0. */

#define NOT_IMPLEMENTED 0x80

static int16_t refused(void)
{
    pool_error_report(NOT_IMPLEMENTED);
    return 0;
}

void *xms_driver_find(void)
{
#ifdef XMS_BREAK
    xms_entry = 1;
#else
    xms_entry = 0;
#endif
    return 0;
}

uint16_t xms_version(void) { return (uint16_t)refused(); }

uint16_t xms_free_query(int16_t total)
{
    refused();
    (void)total; /* the answer is AX = 0 or DX = 0 */
    return 0;
}

uint16_t xms_allocate(uint16_t kilobytes)
{
    (void)kilobytes;
    return (uint16_t)refused();
}

int16_t xms_move(void) { return refused(); }

int16_t xms_release(uint16_t handle)
{
    (void)handle;
    return refused();
}

/* A refused high memory area is not reported; nor is the answer "off". */
int16_t xms_hma_request(void) { return 0; }
int16_t xms_a20_query(void) { return 0; }

int16_t xms_hma_release(void) { return refused(); }
int16_t xms_a20_global_enable(void) { return refused(); }
int16_t xms_a20_global_disable(void) { return refused(); }
int16_t xms_a20_local_enable(void) { return refused(); }
int16_t xms_a20_local_disable(void) { return refused(); }

/* DEFECT: the low word is the error code, not 0. */
uint32_t xms_lock(uint16_t handle)
{
    (void)handle;
    refused();
    return NOT_IMPLEMENTED;
}

int16_t xms_unlock(uint16_t handle)
{
    (void)handle;
    return refused();
}

/* The three values are stored after a failure too. */
int16_t xms_handle_info(uint16_t handle)
{
    (void)handle;
    refused();
    pool_handle_info[0] = 0;
    pool_handle_info[1] = NOT_IMPLEMENTED;
    pool_handle_info[2] = 0;
    pool_handle_info[3] = 0;
    return 0;
}

int16_t xms_resize(uint16_t kilobytes, uint16_t handle)
{
    (void)kilobytes;
    (void)handle;
    return refused();
}

int16_t xms_umb_request(uint16_t paragraphs)
{
    (void)paragraphs;
    xms_umb_paragraphs = 0;
    xms_umb_address = NOT_IMPLEMENTED;
    return refused();
}

int16_t xms_umb_release(uint16_t segment)
{
    (void)segment;
    return refused();
}

#ifdef DOS_HOST_POOL
/* ---- the pool of xmspool.c on a buffer of the host ----------------------
 *
 * The buffer stands for the one block of the driver. The headers, the ring
 * of free blocks, first fit and joining are those of the original, so that
 * sizes and free figures are its own. A pool pointer is a host pointer into
 * the buffer; no token, no segment. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define POOL_HEADER 16u
#define ROUNDED_UP(size) (((size) + 15u) & ~15u)
#define POOL_NONE 1u /* no block; addresses are multiples of 16 */
#define POOL_FILES 1

struct pool_descriptor {
    uint16_t handle;
    uint32_t base, size, free_head;
};

/* The header of a block, 16 bytes, as it lies in the pool. */
struct pool_block {
    uint32_t size, previous_block, next, previous;
};

uint32_t xms_entry;
uint16_t xms_umb_address, xms_umb_paragraphs;
uint8_t pool_handle_info[4];
int16_t pool_a20_enabled;
char pool_error_message[] = "Run setup and remove XMS and HMA usage.";
char pool_error_format[] = "HIMEM.SYS error %x -- %s";
uint16_t pool_handle;
uint32_t pool_capacity;
static struct pool_descriptor pools[3]; /* [2] stays empty: see contains */

/* What DOSBox has free with memsize=16. The pool takes only what it needs of
 * it, 4.4 MB; with less, other archives stay on the disk, and a loose file in
 * place of a member is then taken or passed over in other cases. */
uint16_t dos_pool_kilobytes = 15296;
uint8_t *dos_pool_memory;
static uint32_t pool_bytes_allocated;

/* A copy by the driver fails outside the block; so does this one. */
static void block_write(const struct pool_block *block, uint32_t address)
{
    if (address <= pool_bytes_allocated - POOL_HEADER)
        memcpy(dos_pool_memory + address, block, POOL_HEADER);
}

static void block_read(struct pool_block *block, uint32_t address)
{
    if (address <= pool_bytes_allocated - POOL_HEADER)
        memcpy(block, dos_pool_memory + address, POOL_HEADER);
}

uint32_t pool_detect(void)
{
    memset(pools, 0, sizeof(pools));
    xms_entry = dos_pool_kilobytes != 0;
    if (!xms_entry) return 0;
    pool_capacity = dos_pool_kilobytes * 1024u;
    return pool_capacity - 1072;
}

int16_t pool_initialize(uint32_t requested)
{
    uint32_t kilobytes, remaining = 0;
    struct pool_block block;

    if (!xms_entry && !pool_detect()) return 0;
    requested = ROUNDED_UP(requested) + POOL_HEADER;
    if (requested > pool_capacity)
        requested = pool_capacity;
    else {
        remaining = pool_capacity - (requested + POOL_HEADER);
        if ((int32_t)remaining < 0) remaining = 0;
        remaining = file_preload_size(remaining);
        remaining = ROUNDED_UP(remaining);
        if (remaining) remaining += POOL_HEADER;
    }
    kilobytes = (requested + remaining + 1023) >> 10;
    free(dos_pool_memory);
    dos_pool_memory = 0;
    pool_handle = 0;
    if (kilobytes && kilobytes <= dos_pool_kilobytes) {
        pool_bytes_allocated = kilobytes * 1024u;
        dos_pool_memory = calloc(1, pool_bytes_allocated);
        if (dos_pool_memory) pool_handle = 1;
    }
    if (!pool_handle) {
        xms_entry = 0;
        return 0;
    }
    pool_capacity = requested + remaining;
    if (requested) {
        pools[0].handle = pool_handle;
        pools[0].base = 0;
        pools[0].size = requested;
        pools[0].free_head = 0;
        block.size = requested - POOL_HEADER;
        block.previous_block = POOL_NONE;
        block.next = 0;
        block.previous = 0;
        block_write(&block, 0);
    }
    if (remaining) {
        pools[1].handle = pool_handle;
        pools[1].base = requested;
        pools[1].size = remaining;
        pools[1].free_head = requested;
        block.size = remaining - POOL_HEADER;
        block.previous_block = POOL_NONE;
        block.next = requested;
        block.previous = requested;
        block_write(&block, requested);
    }
    return 1;
}

uint32_t pool_largest_free(int16_t index) { return pool_free_space(index, 0); }
uint32_t pool_total_free(int16_t index) { return pool_free_space(index, 1); }

/* There is no high memory area to take. Nothing calls these two. */
int16_t pool_a20_enable(void) { return pool_a20_enabled; }
void pool_a20_disable(void) {}

void *pool_allocate(uint32_t size, int16_t index)
{
    struct pool_descriptor *pool = &pools[index];
    uint32_t start, position, end;
    struct pool_block block = {0, 0, 0, 0}, other = {0, 0, 0, 0};

    if (!xms_entry || !size || !pool->handle || pool->free_head == POOL_NONE)
        return 0;
    size = ROUNDED_UP(size);
    start = position = pool->free_head;
    for (;;) {
        block_read(&block, position);
        if (block.size >= size) break;
        position = block.next;
        if (start == position) return 0;
    }
#ifdef POOL_BREAK
    if (size + 63 >= block.size) size = block.size;
#else
    if (size + 64 >= block.size) size = block.size;
#endif
    if (size == block.size) {
        /* Take the block out of the ring. */
        if (block.previous == position)
            pool->free_head = POOL_NONE;
        else {
            block_read(&other, block.previous);
            other.next = block.next;
            block_write(&other, block.previous);
            block_read(&other, block.next);
            other.previous = block.previous;
            block_write(&other, block.next);
            pool->free_head = block.next;
        }
        block.next = POOL_NONE;
        block_write(&block, position);
    } else {
        /* Cut the new block off at the end. */
        block.size -= size + POOL_HEADER;
        block_write(&block, position);
        other.size = size;
        other.previous_block = position;
        other.next = POOL_NONE;
        position += block.size + POOL_HEADER;
        block_write(&other, position);
        end = position + other.size + POOL_HEADER;
        if (pool->base + pool->size > end) {
            block_read(&block, end);
            block.previous_block = position;
            block_write(&block, end);
        }
    }
    return pool_pointer_make(index, position + POOL_HEADER);
}

void pool_release(void *pointer)
{
    struct pool_descriptor *pool;
    uint32_t position, next, next_next;
    struct pool_block block = {0, 0, 0, 0}, after = {0, 0, 0, 0};
    struct pool_block before = {0, 0, 0, 0}, after_after = {0, 0, 0, 0};

    if (!pool_contains(pointer)) return;
    if (pool_address(pointer) < POOL_HEADER) return; /* no header there */
    position = pool_address(pointer) - POOL_HEADER;
    pool = &pools[pool_index(pointer)];
    block_read(&block, position);
    if (block.next != POOL_NONE) return;
    if (block.previous_block == POOL_NONE)
        before.next = POOL_NONE;
    else
        block_read(&before, block.previous_block);
    next = position + block.size + POOL_HEADER;
    if (pool->base + pool->size <= next) {
        after.next = POOL_NONE;
        next = POOL_NONE;
        next_next = POOL_NONE;
    } else {
        block_read(&after, next);
        next_next = next + after.size + POOL_HEADER;
        if (pool->base + pool->size > next_next)
            block_read(&after_after, next_next);
        else
            next_next = POOL_NONE;
    }
    if (before.next == POOL_NONE && after.next == POOL_NONE) {
        /* Nothing to join: into the ring in front of the head. */
        if (pool->free_head == POOL_NONE) {
            pool->free_head = position;
            block.next = block.previous = position;
        } else {
            block.next = pool->free_head;
            block_read(&after, block.next);
            block.previous = after.previous;
            after.previous = position;
            if (pool->free_head == after.next)
                before = after; /* a ring of one */
            else {
                block_write(&after, block.next);
                block_read(&before, block.previous);
            }
            before.next = position;
            block_write(&before, block.previous);
        }
        block_write(&block, position);
    } else if (before.next == POOL_NONE) {
        /* Join with the free block behind and take its place. */
        block.size += after.size + POOL_HEADER;
        if (after.next == next)
            block.next = block.previous = position;
        else {
            block.next = after.next;
            block.previous = after.previous;
            block_read(&after, block.next);
            after.previous = position;
            block_write(&after, block.next);
            block_read(&before, block.previous);
            before.next = position;
            block_write(&before, block.previous);
        }
        block_write(&block, position);
        if (pool->free_head == next) pool->free_head = position;
        if (next_next != POOL_NONE) {
            after_after.previous_block = position;
            block_write(&after_after, next_next);
        }
    } else if (after.next == POOL_NONE) {
        /* Join with the free block in front. */
        if (next != POOL_NONE) {
            after.previous_block = block.previous_block;
            block_write(&after, next);
        }
        before.size += block.size + POOL_HEADER;
        block_write(&before, block.previous_block);
    } else {
        /* Join all three. */
        before.size += block.size + after.size + 2 * POOL_HEADER;
        block_write(&before, block.previous_block);
        if (pool->free_head == next) pool->free_head = block.previous_block;
        if (next_next != POOL_NONE) {
            after_after.previous_block = block.previous_block;
            block_write(&after_after, next_next);
        }
        block = after;
        block_read(&before, block.previous);
        before.next = block.next;
        block_write(&before, block.previous);
        block_read(&after, block.next);
        after.previous = block.previous;
        block_write(&after, block.next);
    }
}

/* The buffer stays, so that old pointers can still be read. */
void pool_shutdown(void) { xms_entry = 0; }

uint16_t pool_handle_of(const void *p) { return pools[pool_index(p)].handle; }

uint32_t pool_address(const void *p)
{
    return (uint32_t)((const uint8_t *)p - dos_pool_memory);
}

uint32_t pool_block_size(const void *p)
{
    struct pool_block block = {0, 0, 0, 0};

    if (!pool_contains(p)) return 0;
    block_read(&block, pool_address(p) - POOL_HEADER);
    return block.size;
}

int16_t pool_contains(const void *p)
{
    uintptr_t address = (uintptr_t)p - (uintptr_t)dos_pool_memory;
    const struct pool_descriptor *pool;

    if (!p || !dos_pool_memory || address >= pool_bytes_allocated) return 0;
    pool = &pools[pool_index(p)];
    return address >= pool->base && address - pool->base < pool->size;
}

/* The driver copies; the caller of memory_copy sees exactly `size` bytes
 * arrive, odd or even. */
static int16_t copy(const void *source, void *destination, uint32_t size)
{
    memmove(destination, source, size);
    return 1;
}

int16_t pool_copy_to(const void *source, void *destination, uint32_t size)
{
    return copy(source, destination, size);
}

int16_t pool_copy_from(const void *source, void *destination, uint32_t size)
{
    return copy(source, destination, size);
}

int16_t pool_copy_between(const void *source, void *destination, uint32_t size)
{
    return copy(source, destination, size);
}

void *pool_far_pointer_add(void *p, int32_t offset)
{
    return (uint8_t *)p + offset;
}

void *pool_pointer_make(int16_t index, uint32_t address)
{
    (void)index; /* the address says which part */
    return dos_pool_memory + address;
}

int16_t pool_index(const void *pointer)
{
    return pools[POOL_FILES].size &&
           (uintptr_t)pointer - (uintptr_t)dos_pool_memory >=
               pools[POOL_FILES].base;
}

uint32_t pool_free_space(int16_t index, int16_t total)
{
    struct pool_descriptor *pool;
    uint32_t capacity = 0, position, start;
    struct pool_block block = {0, 0, 0, 0};

    if (index < 0 || index >= 2) return 0;
    pool = &pools[index];
    if (!xms_entry || !pool->handle || pool->free_head == POOL_NONE) return 0;
    start = position = pool->free_head;
    do {
        block_read(&block, position);
        position = block.next;
        if (!total) {
            if (capacity < block.size) capacity = block.size;
        } else
            capacity += block.size;
    } while (start != position);
    return capacity;
}

/* A host pool has no driver errors; the message is for the services above. */
void pool_error_report(int16_t error)
{
    if (error < 0x80 || error == 0xa0) return;
    fprintf(stderr, pool_error_format, (unsigned)error, pool_error_message);
    fputc('\n', stderr);
}
#endif
