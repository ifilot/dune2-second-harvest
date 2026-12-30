/* The shared game variables that have no value in the program file,
 * [DS:82C2] to [DS:8EF6] (3125 bytes). scenname.c includes this file,
 * as it does globals.c, and the three are one object (directory
 * row 23); the names are assigned, not historical.
 *
 * Main data: the tile bit sets of the map view and the minimap, the
 * scenario record and the lines of the factory and starport window.
 *
 * EXACT: include it in front of everything that declares these names.
 * The compiler lays such variables out in the reverse order of their
 * first declaration, so the order here is the reverse of the order in
 * memory and must not change. */

/* [DS:8EC1] units the starport can deliver, by type: 0 not offered, -1
 * sold out */
int starport_stock[UNIT_TYPES];

/* [DS:8EBF] text number of the label of the build button (side panel) */
int panel_button_text;

/* The next five are sets of one bit for each tile of the map. */

/* [DS:8CBF] under the selection frame */
unsigned char tile_selected[TILE_SET];

/* [DS:8ABF] under the view rectangle of the minimap */
unsigned char tile_outlined[TILE_SET];

/* [DS:88BF] to be drawn on the minimap */
unsigned char minimap_pending[TILE_SET];

/* [DS:86BF] overpainted: draw what stands on it again */
unsigned char tile_dirty[TILE_SET];

/* [DS:84BF] draw the ground of the tile again */
unsigned char tile_repaint[TILE_SET];

/* [DS:84BD] DRAW_... flags of the picture the map view draws */
unsigned image_flags;

/* [DS:83D7] the mission; saved as one block */
Scenario scenario;

/* [DS:82C4] lines of the factory and starport window */
FactoryOrder factory_orders[25];

/* [DS:82C2] not 0: that window lists structures, not units */
int factory_structures;
