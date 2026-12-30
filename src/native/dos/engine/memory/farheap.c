/* The far heap of Borland C++ 3.1 on dos_memory. It does what the library's
 * routines in the resident image do ([0000:1601..1E5B]: farheap, brk,
 * farcoreleft, heapcheck, heapwalk), header word for header word, so that a
 * bad pointer of the program has the effect it has in DOS.
 *
 * A block is a whole number of paragraphs and starts on one:
 *   +0 size in paragraphs, with this header
 *   +2 segment of the block below; 0 marks a free block
 *   +4 previous and +6 next free block (free blocks only)
 *   +8 segment of the block below (free blocks only)
 * A block in use gives its caller offset 4; its data runs over +4..+9. The
 * free blocks form a ring, searched from dos_heap_rover: first fit, cut from
 * the upper end. A freed block is joined with its neighbours; the topmost is
 * handed back to the memory above the heap.
 *
 * The program's DOS block: Borland's start-up shrinks it to the program and
 * brk grows it with the heap, in steps of 64 paragraphs from the PSP, never
 * shrinking below a step. Its size is kept in dos_rtl_program_paragraphs,
 * which main reads with peek (main.c:67).
 *
 * FARHEAP_BREAK is for tests/native/dos/farheap_check.py. */
#include "farheap.h"
#include "farptr.h"

#ifdef FARHEAP_BREAK
#define ROUNDING 0x14u
#else
#define ROUNDING 0x13u /* 4 header bytes and 15 */
#endif

uint16_t dos_heap_first, dos_heap_last, dos_heap_rover;
uint32_t dos_heap_break;
static uint32_t heap_base, heap_top;
static uint16_t psp, block_steps; /* brk's note of the block, in 64s */

static uint16_t get(uint16_t segment, unsigned offset)
{
    const uint8_t *p = dos_memory + 16u * segment + offset;

    return (uint16_t)(p[0] | p[1] << 8);
}

static void put(uint16_t segment, unsigned offset, uint16_t value)
{
    uint8_t *p = dos_memory + 16u * segment + offset;

    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8);
}

static void *user(uint16_t segment)
{
    return dos_memory + 16u * segment + 4;
}

void dos_heap_initialize(uint16_t first_segment, uint16_t paragraphs)
{
    heap_base = dos_heap_break = 16u * first_segment;
    heap_top = heap_base + 16u * paragraphs;
    dos_heap_first = dos_heap_last = dos_heap_rover = 0;
    psp = (uint16_t)(first_segment - DOS_PROGRAM_PARAGRAPHS);
    block_steps = 0;
    dos_rtl_program_paragraphs = DOS_PROGRAM_PARAGRAPHS;
}

/* brk and sbrk: the break moves between the base and the top of the heap,
 * and the DOS block is resized when it enters another step ([0000:1A33]). */
static int set_break(uint32_t linear)
{
    uint16_t steps, paragraphs, most;

    if (linear < heap_base || linear > heap_top) return 0;
    steps = (uint16_t)((uint16_t)((linear >> 4) - psp + 0x40) >> 6);
    if (steps != block_steps) {
        paragraphs = (uint16_t)(steps << 6);
        most = (uint16_t)((heap_top >> 4) - psp);
        if (paragraphs > most) paragraphs = most;
        dos_rtl_program_paragraphs = paragraphs;
        block_steps = (uint16_t)(paragraphs >> 6);
    }
    dos_heap_break = linear;
    return 1;
}

/* Returns the old break, or 0xffffffff. */
static uint32_t move_break(uint32_t bytes)
{
    uint32_t old = dos_heap_break;

    if (old + bytes > 0xfffffu || !set_break(old + bytes)) return 0xffffffffu;
    return old;
}

/* Put a block into the ring, behind the rover. */
static void ring_insert(uint16_t block)
{
    uint16_t rover = dos_heap_rover, next;

    if (!rover) {
        dos_heap_rover = block;
        put(block, 4, block);
        put(block, 6, block);
        return;
    }
    next = get(rover, 6);
    put(rover, 6, block);
    put(block, 4, rover);
    put(next, 4, block);
    put(block, 6, next);
}

/* Take a block out of the ring; the rover goes to the one before it. */
static void ring_remove(uint16_t block)
{
    uint16_t next = get(block, 6), previous;

    if (block == next) {
        dos_heap_rover = 0;
        return;
    }
    previous = get(block, 4);
    put(previous, 6, next);
    put(next, 4, previous);
    dos_heap_rover = previous;
}

/* The first block, when there is none. */
static void *heap_start(uint16_t paragraphs)
{
    uint32_t old;
    uint16_t segment;

    old = move_break(0);
    if (old & 15 && move_break(16 - (old & 15)) == 0xffffffffu) return 0;
    old = move_break(16u * paragraphs);
    if (old == 0xffffffffu) return 0;
    segment = (uint16_t)(old >> 4);
    dos_heap_first = dos_heap_last = segment;
    put(segment, 0, paragraphs);
    put(segment, 2, segment);
    return user(segment);
}

/* A new block on top. */
static void *heap_grow(uint16_t paragraphs)
{
    uint32_t old = move_break(16u * paragraphs);
    uint16_t segment, below;

    if (old == 0xffffffffu) return 0;
    if (old & 15) {
        if (move_break(16 - (old & 15)) == 0xffffffffu) return 0;
        old += 16;
    }
    segment = (uint16_t)(old >> 4);
    below = dos_heap_last;
    dos_heap_last = segment;
    put(segment, 0, paragraphs);
    put(segment, 2, below);
    return user(segment);
}

/* The upper end of a free block that is larger than asked for. */
static void *split(uint16_t block, uint16_t paragraphs)
{
    uint16_t cut, above;

    put(block, 0, (uint16_t)(get(block, 0) - paragraphs));
    cut = (uint16_t)(block + get(block, 0));
    put(cut, 0, paragraphs);
    put(cut, 2, block);
    above = (uint16_t)(cut + get(cut, 0));
    put(above, 2, cut);
    return user(cut);
}

void *dos_farmalloc(uint32_t size)
{
    uint16_t paragraphs, block;

    if (!size) return 0;
    if (size > 0xffffffffu - ROUNDING || (size + ROUNDING) & 0xfff00000u)
        return 0;
    paragraphs = (uint16_t)((size + ROUNDING) >> 4);
    if (!dos_heap_first) return heap_start(paragraphs);
    block = dos_heap_rover;
    if (block) {
        do {
            if (get(block, 0) >= paragraphs) {
                if (get(block, 0) > paragraphs) return split(block, paragraphs);
                ring_remove(block);
                put(block, 2, get(block, 8));
                return user(block);
            }
            block = get(block, 6);
        } while (block != dos_heap_rover);
    }
    return heap_grow(paragraphs);
}

void *dos_malloc(uint16_t size) { return dos_farmalloc(size); }

/* Free the topmost block, and with it a free block below it. */
static void free_last(uint16_t block)
{
    uint16_t below, under;

    if (block != dos_heap_first) {
        below = get(block, 2);
        if (get(below, 2)) {
            dos_heap_last = below;
            set_break(16u * block);
            return;
        }
        if (below != dos_heap_first) {
            under = get(below, 8);
            dos_heap_last = under;
            ring_remove(below);
            set_break(16u * below);
            return;
        }
        block = below;
    }
    dos_heap_first = dos_heap_last = dos_heap_rover = 0;
    set_break(16u * block);
}

/* Free any other block and join it with free neighbours. */
static void free_inside(uint16_t block)
{
    uint16_t below = get(block, 2), freed = block, above, size;

    put(block, 2, 0);
    put(block, 8, below);
    if (block == dos_heap_first || get(below, 2)) {
        ring_insert(block);
    } else {
        /* into the free block below */
        size = get(block, 0);
        put(below, 0, (uint16_t)(get(below, 0) + size));
        above = (uint16_t)(block + size);
        if (!get(above, 2))
            put(above, 8, below);
        else
            put(above, 2, below);
        freed = below;
    }
    above = (uint16_t)(freed + get(freed, 0));
    if (get(above, 2)) return;
    /* the free block above into this one */
    put(freed, 0, (uint16_t)(get(freed, 0) + get(above, 0)));
    put((uint16_t)(above + get(above, 0)), 2, freed);
    ring_remove(above);
}

/* The segment that the DOS library would see; 0 for a pointer that cannot
 * be one of this heap. */
static uint16_t segment_of(const void *block)
{
    if (!block ||
        (uintptr_t)block - (uintptr_t)dos_memory >= DOS_MEMORY_BYTES)
        return 0;
    return dos_fp_seg(block);
}

static void free_segment(uint16_t segment)
{
    if (!segment) return;
    if (segment == dos_heap_last)
        free_last(segment);
    else
        free_inside(segment);
}

void dos_farfree(void *block) { free_segment(segment_of(block)); }
void dos_free(void *block) { dos_farfree(block); }

/* Give the top part of a block in use back. */
static void *shrink(uint16_t block, uint16_t paragraphs)
{
    uint16_t old = get(block, 0), rest, above;

    if (block == dos_heap_last) {
        put(block, 0, paragraphs);
        set_break(16u * (uint16_t)(block + paragraphs));
        return user(block);
    }
    rest = (uint16_t)(block + paragraphs);
    put(rest, 0, (uint16_t)(old - paragraphs));
    put(rest, 2, block);
    put(block, 0, paragraphs);
    above = (uint16_t)(block + old);
    if (get(above, 2))
        put(above, 2, rest);
    else
        put(above, 8, rest);
    free_segment(rest);
    return user(block);
}

/* A new block, the old data copied, the old block freed. */
static void *move(uint16_t block, uint32_t size)
{
    uint8_t *result = dos_farmalloc(size);
    const uint8_t *from;
    uint8_t *to;
    uint32_t bytes, i;

    if (!result) return 0;
    from = dos_memory + 16u * block + 4;
    to = result;
    /* what is left of the first paragraph, then the other paragraphs */
    bytes = 12 + 16u * (uint16_t)(get(block, 0) - 1);
    for (i = 0; i < bytes; i++) to[i] = from[i];
    free_segment(block);
    return result;
}

void *dos_farrealloc(void *block, uint32_t size)
{
    uint16_t segment = segment_of(block), paragraphs, old;

    if (!segment) return dos_farmalloc(size);
    if (!size) {
        free_segment(segment);
        return 0;
    }
    if (size > 0xffffffffu - ROUNDING || (size + ROUNDING) & 0xfff00000u)
        return 0;
    paragraphs = (uint16_t)((size + ROUNDING) >> 4);
    old = get(segment, 0);
    if (old < paragraphs) return move(segment, size);
    if (old > paragraphs) return shrink(segment, paragraphs);
    return user(segment);
}

uint32_t dos_farcoreleft(void)
{
    uint32_t left = heap_top - dos_heap_break;

    if (left > 16) left -= 16;
    return left & ~15u;
}

int16_t dos_farheapcheck(void)
{
    uint16_t block, above, first = dos_heap_first, last = dos_heap_last;
    uint16_t free_walked = 0, free_ring = 0;

    if (!first) return DOS_HEAPEMPTY;
    if (dos_heap_break & 15 ||
        (uint16_t)(last + get(last, 0)) != dos_heap_break >> 4)
        return DOS_HEAPCORRUPT;
    /* The blocks in their order. */
    block = first;
    above = (uint16_t)(first + get(first, 0));
    for (;;) {
        if (!get(block, 2)) {
            free_walked = (uint16_t)(free_walked + get(block, 0));
            if (block == last) break;
            if (!get(above, 2)) return DOS_HEAPCORRUPT; /* two free */
        }
        if (block == last) break;
        if (block == above || !get(block, 0) || above <= first ||
            above > last)
            return DOS_HEAPCORRUPT;
        if (get(above, get(above, 2) ? 2 : 8) != block)
            return DOS_HEAPCORRUPT;
        block = above;
        above = (uint16_t)(above + get(block, 0));
    }
    /* The ring of free blocks. */
    block = dos_heap_rover;
    if (block) {
        for (;;) {
            if (get(block, 2) || block < first || block >= last)
                return DOS_HEAPCORRUPT;
            free_ring = (uint16_t)(free_ring + get(block, 0));
            above = get(block, 6);
            if (above == dos_heap_rover) break;
            if (block == above || get(above, 4) != block)
                return DOS_HEAPCORRUPT;
            block = above;
        }
    }
    return free_walked == free_ring ? DOS_HEAPOK : DOS_HEAPCORRUPT;
}

int16_t dos_heapcheck(void) { return dos_farheapcheck(); }

/* As in the library only the segment of info->ptr counts. */
int16_t dos_farheapwalk(struct dos_farheapinfo *info)
{
    uint16_t block = segment_of(info->ptr);

    if (block && block == dos_heap_last) return DOS_HEAPEND;
    if (block) {
        block = (uint16_t)(block + get(block, 0));
    } else {
        block = dos_heap_first;
        if (!block) return DOS_HEAPEMPTY;
    }
    info->ptr = user(block);
    info->size = 16u * get(block, 0);
    info->in_use = get(block, 2) != 0;
    return DOS_HEAPOK;
}
