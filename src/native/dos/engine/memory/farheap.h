/* The far heap of the Borland library on the host: blocks in dos_memory,
 * laid out as the original library lays them out (farheap.c).
 *
 * In the large model malloc and free are the same heap: dos_malloc and
 * dos_free. */
#ifndef DUNE2_PORT_FARHEAP_H
#define DUNE2_PORT_FARHEAP_H

#include <stdint.h>

#include "../../rtl/dos_rtl.h"  /* dos_farmalloc, dos_farheapwalk, ... */

/* The original program's DOS block at start-up: PSP, the image of the EXE
 * (247200 bytes with BSS; SS:SP 3C52:0080 is its end) and what Borland's
 * start-up adds: it asks for 3D63h paragraphs. */
#define DOS_PROGRAM_PARAGRAPHS 0x3d63u
/* Where the host puts that program. The PSP segment is a choice; DOS would
 * give some such low segment. */
#define DOS_HEAP_PSP 0x0800u
#define DOS_HEAP_FIRST (DOS_HEAP_PSP + DOS_PROGRAM_PARAGRAPHS) /* 4563h */

/* The heap is `paragraphs` blocks of 16 bytes from first_segment:0; call it
 * before anything is allocated. It must lie below A000:0 (video memory).
 * The integration's call:
 *   dos_heap_initialize(DOS_HEAP_FIRST, 0xa000 - DOS_HEAP_FIRST);
 * first_segment must not be below DOS_PROGRAM_PARAGRAPHS. */
void dos_heap_initialize(uint16_t first_segment, uint16_t paragraphs);

int16_t dos_farheapcheck(void);     /* the program does not call it */

/* The state of the library's heap, for the check: the segments of the first
 * and last block and of the roving free block, and the linear break. */
extern uint16_t dos_heap_first, dos_heap_last, dos_heap_rover;
extern uint32_t dos_heap_break;

#endif
