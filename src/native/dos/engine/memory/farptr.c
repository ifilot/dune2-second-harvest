/* The far pointer library on the host: replaces engine/memory/farptr.asm
 * [21F8:0008..03D7]. FARPTR_BREAK is for tests/native/dos/farptr_check.py:
 * it spoils every routine, and the check has to notice. */
#include "farptr.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef FARPTR_BREAK
#define BREAK 1
#else
#define BREAK 0
#endif

_Alignas(16) uint8_t dos_memory[DOS_MEMORY_BYTES];

static uint32_t linear_address(const void *pointer)
{
    uintptr_t linear;

    if (!pointer) return 0;
    linear = (uintptr_t)pointer - (uintptr_t)dos_memory;
    if (linear >= DOS_MEMORY_BYTES) {
        fprintf(stderr, "segment of a pointer outside dos_memory: %p\n",
                pointer);
        abort();
    }
    return (uint32_t)linear;
}

uint16_t dos_fp_seg(const void *pointer)
{
    return (uint16_t)((linear_address(pointer) >> 4) + BREAK);
}

uint16_t dos_fp_off(const void *pointer)
{
    return (uint16_t)((linear_address(pointer) + BREAK) & 15);
}

void *dos_mk_fp(uint16_t segment, uint16_t offset)
{
    if (!segment && !offset) return 0;
    return dos_memory + 16u * segment + offset + BREAK;
}

/* [21F8:001C] The same address: only its DOS form changed. */
void *pointer_normalize(void *pointer)
{
    return (char *)pointer + BREAK;
}

/* [21F8:0032] The same address, in DOS with a high offset. */
void *pointer_alias(void *pointer)
{
    return (char *)pointer + BREAK;
}

/* [21F8:0077] The sum is one of 32 bits: a negative long moves down. */
void *pointer_add(void *pointer, uint32_t displacement)
{
    return (char *)pointer + (int32_t)(displacement + BREAK);
}

/* [21F8:00B2] first less second, as a long. */
int32_t pointer_difference(const void *first, const void *second)
{
    return (int32_t)(uint32_t)((uintptr_t)first - (uintptr_t)second + BREAK);
}

/* [21F8:00F3] Copy that allows the blocks to overlap.
 * DEFECT: a length of 1 copies one byte between the pointers of the last
 * call with a length of 2 or more; before there was one, the assembly copies
 * the byte at 0000:0000 onto itself. A length of 0 does nothing. */
void pointer_move(void *destination, const void *source, int32_t length)
{
    static uint8_t *last_destination;
    static const uint8_t *last_source;

    if ((uint32_t)length < 2) {
        if (length == 1 && last_source) {
            if (!BREAK) *last_destination = *last_source;
        }
        return;
    }
    last_source = source;
    last_destination = destination;
    memmove(destination, source, (uint32_t)length - BREAK);
}

/* [21F8:03BE] The four bytes in reverse order. */
uint32_t pointer_swap32(uint32_t value)
{
    return (value << 24 | (value & 0xff00u) << 8 | (value >> 8 & 0xff00u)
            | value >> 24) + BREAK;
}

/* [21F8:03CD] The two bytes exchanged. */
uint16_t pointer_swap16(uint16_t value)
{
    return (uint16_t)((value << 8 | value >> 8) + BREAK);
}
