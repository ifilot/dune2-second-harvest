/* Timed map images ("image stamps"): animations of the tiles of a
 * structure and marks on the ground that change and vanish.
 *
 * Resident segment 12C5 (directory row 26), 0002..06CC. One original
 * source file; the names are assigned, not historical.
 *
 * Main data
 *   image_stamp_records    the 110 stamps at work (Stamp, map.h); a
 *                          record is free while its stream is null.
 *                          kind is the layout of the tiles it covers
 *                          (layout_tile_offsets), image_kind the group
 *                          of icon numbers in ICON.MAP (stamp_images)
 *   image_stamp_commands   the handler of each command of a stream
 *   image_stamp_next_time  no stamp has work before this tick
 *
 * A stream is a list of words: the number of the command in the upper
 * four bits, a signed operand in the lower twelve. The streams are in
 * strudata.c (structures) and tileanim.c (tracks, dead units, marks of
 * explosions).
 *
 * How the routines relate
 *   image_stamp_start gives a record a stream. The map painter
 *   (mapview.c) calls image_stamp_update each time; that runs the next
 *   command of every stamp that is due, through the handlers at the
 *   end of this file. image_stamp_cancel removes the stamp of a tile.
 *
 * Build: bcc -ml -y. */
#include "dune2.h"
#include "g_data.h"
#include "g_struct.h"
#include "g_tiles.h"
#include "g_view.h"
#include "g_sounds.h"
#include "e_time.h"

typedef int(far *image_stamp_command)(Stamp far *, int);

long image_stamp_next_time = 0; /* [DS:57D2] tick of the next work */

/* [DS:57D6] The handler of each command. */
/* clang-format off */
image_stamp_command image_stamp_commands[10] = {
    image_stamp_remove,         /* 0 */
    image_stamp_finish,         /* 1 */
    image_stamp_overlay,        /* 2 */
    image_stamp_wait,           /* 3 */
    image_stamp_restart,        /* 4 */
    image_stamp_sound,          /* 5 */
    image_stamp_ground,         /* 6 */
    image_stamp_jump,           /* 7 */
    image_stamp_set_group,      /* 8 */
    image_stamp_fallback        /* 9, and every higher number */
};
/* clang-format on */

/* [12C5:0002] Start a stamp, after removing the one that runs on the
 * tile.
 *
 *   kind        layout of the tiles it covers, 0 for one tile
 *   owner       house the tile is given to
 *   image_kind  group of the images
 *   returns     1, or 0 when no record is free */
int far image_stamp_start(const unsigned far *stream, unsigned long position,
                          int kind, int owner, unsigned image_kind)
{
    Stamp far *record;
    register int i;
    register int tile = position_tile(position);
    image_stamp_cancel(tile);
    for (i = 0; i < STAMP_POOL; i++) {
        if (image_stamp_records[i].stream) continue;
        record = &image_stamp_records[i];
        record->stream = stream;
        record->cursor = 0;
        record->owner = owner;
        record->image_kind = image_kind;
        record->position = position;
        record->kind = kind;
        record->deadline = clock_ui_ticks;
        image_stamp_next_time = 0;
        map_records[tile].flags &= ~TILE_HOUSE;
        map_records[tile].flags |= owner;
        map_records[tile].flags |= TILE_ANIMATION;
        return 1;
    }
    return 0;
}

/* [12C5:0108] Remove the stamp whose anchor is a tile.
 *
 *   returns  1 when there was one, else 0 */
int far image_stamp_cancel(register int tile)
{
    Stamp far *record;
    register int i;
    if (map_records[tile].flags & TILE_ANIMATION) {
        for (i = 0; i < STAMP_POOL; i++) {
            record = &image_stamp_records[i];
            if (record->stream &&
                position_tile(record->position) == tile) {
                image_stamp_remove(record, 0);
                return 1;
            }
        }
    }
    return 0;
}

/* [12C5:018A] Run one command of each stamp that is due, and set
 * image_stamp_next_time to the earliest deadline, or to 10000 ticks after
 * its old value if that is sooner.
 *
 *   returns  image_stamp_next_time; the caller does not use it
 *
 * ORIGINAL: image_stamp_start sets it to 0, so later in the game it lies
 * in the past for some calls, as in effect_update (explosn.c). */
long far image_stamp_update(void)
{
    unsigned word;
    int opcode;
    Stamp far *record;
    register int i;
    register int operand;
    if (image_stamp_next_time <= clock_ui_ticks) {
        image_stamp_next_time += 10000L;
        for (i = 0; i < STAMP_POOL; i++) {
            record = &image_stamp_records[i];
            if (record->stream && record->deadline <= clock_ui_ticks) {
                word = record->stream[record->cursor++];
                operand = word & 0x0fff;
                if (operand & 0x0800) operand |= 0xf000; /* extend the sign */
                opcode = (word >> 12) & 15; /* EXACT: the mask */
                if (opcode > 9) opcode = 9;
                image_stamp_commands[opcode](record, operand);
            }
            if (record->stream && record->deadline < image_stamp_next_time)
                image_stamp_next_time = record->deadline;
        }
    }
    return image_stamp_next_time;
}

/* The commands. Each takes the stamp and the operand; what they return
 * is not used by image_stamp_update. */

/* [12C5:02A4] Command 9: the same as command 0. */
int far image_stamp_fallback(Stamp far *record, int operand)
{
    return image_stamp_remove(record, operand);
}

/* [12C5:02BC] Command 5: play a sound effect at the place. */
int far image_stamp_sound(Stamp far *record, int operand)
{
    audio_effect_play(operand, record->position);
    return 1;
}

/* [12C5:02DC] Command 4: go back to the start of the stream. */
int far image_stamp_restart(Stamp far *record, int operand)
{
    record->cursor = 0;
    return 1;
}

/* [12C5:02EE] Command 7: move the cursor by the operand, counted from
 * this command (the cursor stands behind it already). */
int far image_stamp_jump(Stamp far *record, int operand)
{
    record->cursor += (unsigned char)(operand - 1U); /* EXACT */
    return 1;
}

/* [12C5:0304] Command 0: end the stamp and remove its images. The
 * overlays of its tiles are cleared where the player sees them clearly;
 * a layout of more than one tile also gets the ground back that
 * ground_images holds. */
int far image_stamp_remove(Stamp far *record, int unused)
{
    int tile;
    int far *offsets;
    register int index, i;
    tile = position_tile(record->position);
    map_records[tile].flags &= ~TILE_ANIMATION;
    offsets = layout_tile_offsets[record->kind];
    for (i = 0; i < layout_tile_counts[record->kind]; i++) {
        index = tile + *offsets++;
        if (record->kind)
            map_records[index].ground =
                ground_images[index] & GROUND_IMAGE_MASK;
        if (Is_Mapped(index)) map_records[index].overlay = 0;
        Refresh_Cell(index, 0, 0);
    }
    record->stream = 0;
    return 0;
}

/* [12C5:03E1] Command 1: end the stamp and leave its images. */
int far image_stamp_finish(Stamp far *record, int operand)
{
    register int tile = position_tile(record->position);
    map_records[tile].flags &= ~TILE_ANIMATION;
    Refresh_Cell(tile, 0, 0);
    record->stream = 0;
    return 0;
}

/* [12C5:042F] Command 3: wait the operand in ticks, plus 0 to 3 at
 * random. */
int far image_stamp_wait(Stamp far *record, int operand)
{
    record->deadline = clock_ui_ticks + (unsigned)operand +
                       (random_next() & 3);
    return 1;
}

/* [12C5:0463] Command 2: show an image of the group as overlay of the
 * anchor tile and give the tile to the owner. Nothing happens on a tile
 * the player does not see clearly. */
int far image_stamp_overlay(Stamp far *record, int operand)
{
    const unsigned far *images;
    register int tile;
    tile = position_tile(record->position);
    if (Is_Mapped(tile)) {
        images = stamp_images + stamp_images[record->image_kind];
        map_records[tile].overlay = images[operand];
        map_records[tile].flags &= ~TILE_HOUSE;
        map_records[tile].flags |= record->owner;
        Refresh_Cell(tile, 0, 0);
    }
    return 1;
}

/* [12C5:051A] Command 6: show a frame of the group as the ground of all
 * tiles of the layout.
 *
 *   operand  number of the frame; a frame has one image for each tile
 *
 * A changed tile is given to the owner, loses its overlay where the
 * player sees it clearly, and is queued for the minimap. For the two
 * turret groups a frame above 1 is the image of the direction the
 * turret stands in (Structure.image_offset).
 *
 * DEFECT: that image is one word, but the loop reads one for each
 * tile of the layout, so a layout of more than one tile would read past
 * it. */
int far image_stamp_ground(Stamp far *record, int operand)
{
    const int far *offsets;
    int offset;
    unsigned image;
    const unsigned far *images;
    int count;
    register int tile;
    register int i;
    count = layout_tile_counts[record->kind];
    tile = position_tile(record->position);
    images = stamp_images + stamp_images[record->image_kind];
    images += count * operand;
    if ((unsigned)operand > 1 &&
        (record->image_kind == ICON_GROUP_TURRET ||
         record->image_kind == ICON_GROUP_ROCKET_TURRET)) {
        image = Cell_Building(tile)->image_offset +
                stamp_images[stamp_images[record->image_kind]] + 2;
        images = &image;
    }
    offsets = layout_tile_offsets[record->kind];
    for (i = 0; i < count; i++) {
        offset = *offsets++;
        tile = position_tile(record->position) + offset;
        image = *images++;
        if (map_records[tile].ground != image) {
            map_records[tile].ground = image;
            map_records[tile].flags &= ~TILE_HOUSE;
            map_records[tile].flags |= record->owner;
            if (Is_Mapped(tile)) map_records[tile].overlay = 0;
            Refresh_Cell(tile, 0, 0);
            minimap_queue_add(tile);
        }
    }
    return 1;
}

/* [12C5:06B8] Command 8: change the group of the images. */
int far image_stamp_set_group(Stamp far *record, int operand)
{
    record->image_kind = operand;
    return 1;
}
