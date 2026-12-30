/* The block of pointers handed to the graphics driver at its start.
 * Replaces src/dune2/engine/video/gfxptrs.asm, data DS:6632..6719.
 * graphics_driver_start ignores it and nothing reads it. On the host the
 * seven pointers are 8 bytes each, so the block is larger than the 232
 * bytes of DOS. C cannot initialize the byte array the header declares
 * with addresses, so it is filled before main. */
#include <string.h>

#include "../../dos.h"
#include "../input/mouse.h"     /* mouse_record_get, mouse_record_set */

#define DRIVER_ENTRIES 51
#ifndef GFXPTRS_MUTATE_FIRST
#define GFXPTRS_MUTATE_FIRST 0      /* -D for the rejection check */
#endif

/* [DS:6632] Seven pointers, then 51 unused entries of 4 bytes. */
unsigned char graphics_driver_state[7 * sizeof(void *) + 4 * DRIVER_ENTRIES];

__attribute__((constructor)) static void graphics_driver_state_fill(void)
{
    const void *pointers[7] = {
        &font_current, page_segments, &page_selected,
        (const void *)(uintptr_t)memory_allocate,
        (const void *)(uintptr_t)memory_release,
        (const void *)(uintptr_t)mouse_record_get,
        (const void *)(uintptr_t)mouse_record_set
    };

    memcpy(graphics_driver_state, pointers + GFXPTRS_MUTATE_FIRST,
           sizeof pointers - GFXPTRS_MUTATE_FIRST * sizeof *pointers);
}
