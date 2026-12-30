/* Helper for the asm block of Refresh_Cell in src/dune2/game/map.c.
 *
 * The block is the loop over tile_neighbors at map.c lines 136..162 (the
 * two asm blocks with the label neighbor between them). The translated
 * Refresh_Cell keeps its own C statements and calls this helper in place
 * of those lines (adaptations.json).
 *
 * Data of the game, with the mapped types (defined by the translated map.c).
 */
#include "../../dos.h"
#include "../../cost.h"

/* Mark the tile index and its eight neighbors for the painter. For each of
 * the nine offsets of tile_neighbors (the last one is 0, the tile itself):
 * the tile is index + offset, wrapped to 12 bits; its byte is tile >> 3 and
 * its bit 1 << (tile & 7). That bit is set in tile_dirty, and the bit that
 * tile_selected also has is set in selection_frame_redraw. After the loop
 * the bit of the tile itself is set in tile_repaint. */
void map_refresh_mark_neighbors(int16_t index)
{
    int i;
    uint16_t byte = 0;
    uint8_t mask = 0;

    dos_cycles += 230; /* with the C code around it */

    for (i = 0; i < 9; i++) {
        uint16_t tile = (uint16_t)(((uint16_t)tile_neighbors[i] + (uint16_t)index) & 0x0fffu);
        uint8_t bit = (uint8_t)(1u << (tile & 7u));

        byte = (uint16_t)(tile >> 3);
        mask = bit;
        tile_dirty[byte] |= bit;
#ifdef MUTATE
        /* MUTATE: the selected byte is not masked with the bit. */
        selection_frame_redraw = (int16_t)((uint16_t)selection_frame_redraw |
                                           (uint16_t)tile_selected[byte]);
#else
        selection_frame_redraw = (int16_t)((uint16_t)selection_frame_redraw |
                                           (uint16_t)(bit & tile_selected[byte]));
#endif
    }
    tile_repaint[byte] |= mask;
}
