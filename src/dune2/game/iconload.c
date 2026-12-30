/* Loading and release of the map icons: the file ICON.ICN with the images
 * of the tiles (chunk SSET), sets of 16 colours (RPAL) and for each tile the
 * number of its set (RTBL).
 *
 * Resident segment 1331 (directory row 27), 000C..03BF, one original
 * source file; the names are assigned, not historical.
 *
 * Main data: icon_palettes and icon_indices, the two tables, which stand in
 * the resource slot of the tiles or in blocks of their own; icon_used, the
 * bytes taken in the slot.
 *
 * Build: -ml -i64. */

#include "dune2.h"
#include "g_tiles.h"
#include "g_saves.h"
#include "e_data.h"
#include "e_video.h"
#include "e_files.h"
#include "e_memory.h"

/* [DS:57FE] Bytes used in the slot of the tiles: tiles and tables. */
unsigned long icon_used = 0;
/* [DS:5802] The table RPAL. */
void far *icon_palettes = 0;
/* [DS:5806] 1: the table is not an allocated block, do not release it. */
int icon_palettes_borrowed = 1;
/* [DS:5808] The table RTBL. */
void far *icon_indices = 0;
/* [DS:580C] As icon_palettes_borrowed. */
int icon_indices_borrowed = 1;

/* The chunk tags of the file, as double words. */
#define SINF 0x464e4953UL
#define SSET 0x54455353UL
#define RPAL 0x4c415052UL
#define RTBL 0x4c425452UL

/* The start of the segment of a far pointer: the offset made 0. */
#define PARAGRAPH(p)                                                          \
    ((void far *)((unsigned long)(unsigned)((unsigned long)(p) >> 16) << 16))

/* [1331:000C] Load the icons of a file and give them to the tile routines of
 * the graphics library.
 *
 *   scratch  slot in whose end the packed tiles are read
 *   output   slot that receives the tiles and, if they fit, the tables
 *   returns  the number of tiles; 0 if the scratch slot is too small
 *
 * DEFECT: if RTBL does not fit into the slot, size still holds the length
 * of SSET, and that many bytes are allocated for the palettes. */
unsigned far icon_load(const char far *name, unsigned scratch, unsigned output)
{
    unsigned long size;
    unsigned char far *tiles, far *source;
    unsigned stride;
    signed char info[4];
    register unsigned count;
    register int handle;

    count = 0;
    tiles = resource_slot(output);
    source = resource_slot(scratch);
    handle = chunk_open(name);
    /* SINF describes a tile: info[0] and info[1] are its two sizes in
     * units of 8 pixels, info[3] the bits of a pixel (2, 2 and 4 in
     * ICON.ICN). stride is the bytes of one tile. */
    chunk_read(handle, SINF, info, 4UL);
    tile_size_set(info[0], info[1], 0UL);
    stride = info[1] * (info[0] << 3) * info[3];
    size = chunk_length(handle, SSET);
    if (page_sizes[scratch] > size) {
        /* Read the packed tiles to the end of the scratch slot and unpack
         * them to the start of the output slot. */
        source = (unsigned char far *)((unsigned long)page_segments[scratch]
                                       << 16);
        /* Only the low word of the size of the slot counts. */
        source += (unsigned)page_sizes[scratch] - ((unsigned)size + 8);
        source = memory_normalize(source);
        source = PARAGRAPH(source);
        chunk_read(handle, SSET, source, size);
        count = resource_unpack(source, tiles) / stride;
        icon_used = (unsigned long)count * stride;

        /* Release the tables of an earlier load. */
        if (icon_indices && !icon_indices_borrowed) {
            memory_release(icon_indices);
            icon_indices_borrowed = 1;
        }
        if (icon_palettes && !icon_palettes_borrowed) {
            memory_release(icon_palettes);
            icon_palettes_borrowed = 1;
        }

        /* Find room for the tables: behind the tiles, or else in blocks. */
        if (count < page_sizes[output] - icon_used) {
            icon_indices = (void far *)((unsigned long)tiles + icon_used);
            icon_indices = memory_normalize(icon_indices);
            /* The room for the indices is whole paragraphs. */
            icon_used += ((unsigned long)count + 15) & ~15UL;
            size = chunk_length(handle, RPAL);
            if (page_sizes[output] - icon_used > size) {
                icon_palettes = (void far *)((unsigned long)tiles + icon_used);
                icon_palettes = memory_normalize(icon_palettes);
                icon_palettes = PARAGRAPH(icon_palettes);
                icon_used += size;
            } else {
                icon_palettes =
                    memory_allocate(size, MEMORY_CLEAR | MEMORY_ALIGNED);
                icon_palettes_borrowed = 0;
            }
        } else {
            icon_indices =
                memory_allocate(count, MEMORY_CLEAR | MEMORY_ALIGNED);
            icon_indices_borrowed = 0;
            icon_palettes =
                memory_allocate(size, MEMORY_CLEAR | MEMORY_ALIGNED);
            icon_palettes_borrowed = 0;
        }

        /* Read the tables and hand all to the graphics library. */
        chunk_read(handle, RTBL, icon_indices, count);
        chunk_read(handle, RPAL, icon_palettes, size);
        tile_source_set(output, icon_palettes, icon_indices, count);
    }
    chunk_close(handle);
    return count;
}

/* [1331:0370] Release the tables that are allocated blocks. The pointers are
 * left as they are. Nothing in the program calls it. */
void far icon_release(void)
{
    if (icon_palettes && !icon_palettes_borrowed) {
        memory_release(icon_palettes);
        icon_palettes_borrowed = 1;
    }
    if (icon_indices && !icon_indices_borrowed) {
        memory_release(icon_indices);
        icon_indices_borrowed = 1;
    }
}
