/* Explosions: the damage an explosion does, the deviator cloud, and the
 * interpreter of the effect streams that show explosions on the map.
 *
 * Resident segment 04F2 (directory row 2), 0007..0BCB. One original
 * source file; the names are assigned, not historical.
 *
 * Main data
 *   effect_records     the 32 running effects (Explosion, map.h); a
 *                      record is free while its stream is null
 *   explosion_streams  one effect stream for each explosion number
 *   effect_dispatch    the handler of each command of a stream
 *   effect_next        no effect has work before this tick
 *
 * How the routines relate
 *   explosion_start damages what stands near the place and hands the
 *   stream of the explosion to effect_start; deviation_area does the
 *   same with a try to deviate in place of the damage. The map painter
 *   (mapview.c) calls effect_update each time; that runs the next
 *   command of every effect that is due, through the handlers at the
 *   end of this file, and then draws the image of each effect.
 *   effect_cancel stops the effects of one tile.
 *
 * Build: bcc -ml -y. */
#include "dune2.h"
#include "g_data.h"
#include "g_flow.h"
#include "g_units.h"
#include "g_struct.h"
#include "g_houses.h"
#include "g_tiles.h"
#include "g_view.h"
#include "g_sounds.h"
#include "e_video.h"
#include "e_time.h"

#define TYPE(u) unit_types[(u)->type]
#define WALL_HEALTH (structure_types[STRUCTURE_WALL].hitpoints)

typedef int(far *EffectCommand)(Explosion far *, unsigned);

/* The commands of an effect stream. A command is one word: the number
 * of its handler in the upper four bits (the index of effect_dispatch)
 * and an operand in the lower twelve. The streams below do not use the
 * numbers 5, 6, 12 and 14. */
#define STOP 0x0000                     /* the effect is over */
#define IMAGE(n) (0x1000 | (n))         /* show sprite n from now on */
#define DELAY(ticks) (0x2000 | (ticks))
#define RANDOM_DELAY(ticks) (0x3000 | (ticks)) /* 0 up to this many */
#define IMAGE_LAYER1(n) (0x4000 | (n))  /* the same, in layer 1 */
#define MOVE_Y(n) (0x7000 | ((n) & 0x0fff)) /* n / 256 tile, down is + */
#define CRATER 0x8000                   /* leave a crater on the tile */
#define SOUND(n) (0x9000 | (n))         /* play sound effect n */
#define SHAKE 0xa000                    /* shake the screen */
#define MARK(set) (0xb000 | (set))      /* leave the wreck of a 'thopter
                                         * (0) or a carryall (4) */
#define BLOOM 0xd000                    /* open a spice bloom here */

/* The initialized data of this file: the far streams, each in a
 * segment of its own (2AEE..2B17), and DS:2880..2915. */

long effect_next = 0; /* [DS:2880] tick of the next work */

/* unit_move masks ordinary impacts to 0..3, even for the minirocket
 * whose type names 18. The shipped UNIT.EMC passes 4, 6, 9, 10, 16
 * and 17 to vm_explode. No direct use of streams 5, 12 or 18 found. */

/* clang-format off */

/* [2AEE:0000] Explosion 0. Also shown by unit_damage below 25 damage. */
static unsigned far stream_hit_light[] = {
    IMAGE(152), DELAY(3), BLOOM, IMAGE_LAYER1(152), DELAY(3), STOP
};

/* [2AEF:0000] Explosion 1. Also shown by unit_damage from 25 damage. */
static unsigned far stream_hit_heavy[] = {
    IMAGE(153), BLOOM, DELAY(3), IMAGE_LAYER1(152), DELAY(3),
    IMAGE(153), DELAY(3), STOP
};

/* [2AF0:0000] Explosion 2. Two images with 15-tick delays. */
static unsigned far stream_small[] = {
    IMAGE(182), SOUND(EFFECT_EXPLOSION_SMALL), BLOOM, CRATER, DELAY(15),
    IMAGE(183), DELAY(15), STOP
};

/* [2AF1:0000] Explosion 3. The same images with 3-tick delays. */
static unsigned far stream_small_fast[] = {
    IMAGE(182), SOUND(EFFECT_EXPLOSION_MEDIUM_2), BLOOM, CRATER, DELAY(3),
    IMAGE(183), DELAY(3), STOP
};

/* [2AF2:0000] Explosion 18. The row of UNIT_MINIROCKET names it, but
 * unit_move keeps only the lowest two bits of the sum, so 18 never comes
 * out. */
static unsigned far stream_minirocket[] = {
    IMAGE(182), SOUND(EFFECT_EXPLOSION_TINY),
    BLOOM, DELAY(3), IMAGE(183), DELAY(3), STOP
};

/* [2AF3:0000] Explosion 7, the cloud of a deviator rocket. */
static unsigned far stream_gas[] = {
    IMAGE(207), SOUND(EFFECT_EXPLOSION_GAS), DELAY(15), IMAGE(208), DELAY(15),
    IMAGE(209), DELAY(15), IMAGE(210), DELAY(15),
    IMAGE(211), DELAY(15), STOP
};

/* [2AF5:0000] Explosion 8, of a shot that ends on sand. */
static unsigned far stream_sand[] = {
    IMAGE(155), SOUND(EFFECT_EXPLOSION_SAND),
    BLOOM, DELAY(7), IMAGE(156), DELAY(3),
    IMAGE(157), DELAY(3), IMAGE(156), DELAY(3), CRATER, STOP
};

/* [2AF7:0000] Explosion 4, of a saboteur and of a vehicle that dies. */
static unsigned far stream_large[] = {
    IMAGE(202), SOUND(EFFECT_EXPLOSION_LARGE), BLOOM, CRATER, DELAY(7),
    IMAGE(203), DELAY(3), IMAGE(204), DELAY(3), IMAGE(205), DELAY(3),
    IMAGE(206), DELAY(3), STOP
};

/* [2AF9:0000] Explosion 5. Like 4 with a random wait and another sound. */
static unsigned far stream_large_delayed[] = {
    RANDOM_DELAY(60), IMAGE(202), SOUND(EFFECT_EXPLOSION_MEDIUM),
    BLOOM, CRATER, DELAY(7),
    IMAGE(203), DELAY(3), IMAGE(204), DELAY(3), IMAGE(205), DELAY(3),
    IMAGE(206), DELAY(3), STOP
};

/* [2AFB:0000] Explosion 6, behind 4 for a vehicle that dies. */
static unsigned far stream_vehicle_second[] = {
    IMAGE(197), SOUND(EFFECT_EXPLOSION_LARGE), BLOOM, CRATER, DELAY(7),
    IMAGE(198), DELAY(3), IMAGE(199), DELAY(3), IMAGE(200), DELAY(3),
    IMAGE(201), DELAY(3), STOP
};

/* [2AFD:0000] Explosion 11, the large one: radius 32 pixels, not 16. Of
 * the Death Hand and of a devastator that blows up (vm_barrage). */
static unsigned far stream_barrage[] = {
    RANDOM_DELAY(60), IMAGE(187), SOUND(EFFECT_EXPLOSION_LARGE),
    BLOOM, CRATER, DELAY(7),
    IMAGE(188), DELAY(3), IMAGE(189), DELAY(3), IMAGE(190), DELAY(3),
    IMAGE(191), DELAY(3), STOP
};

/* [2AFF:0000] Explosion 14, on each tile of a destroyed structure. */
static unsigned far stream_collapse[] = {
    RANDOM_DELAY(60), IMAGE(187), SOUND(EFFECT_EXPLOSION_LARGE), DELAY(7),
    IMAGE(188), BLOOM, SHAKE, DELAY(3), IMAGE(189), DELAY(3),
    IMAGE(190), DELAY(3), IMAGE(191), DELAY(3), STOP
};

/* [2B01:0000] Explosion 10, of a trike or quad that dies. */
static unsigned far stream_wheeled[] = {
    IMAGE(150), SOUND(EFFECT_EXPLOSION_MEDIUM_2), BLOOM, CRATER, DELAY(7),
    IMAGE(151), DELAY(7), STOP
};

/* [2B02:0000] Explosion 9, of a vehicle that dies: smoke rises after it.
 * The script shows either this one and the wreck images or 4 and 6. */
static unsigned far stream_vehicle_smoke[] = {
    IMAGE(182), SOUND(EFFECT_EXPLOSION_MEDIUM), BLOOM, CRATER, DELAY(3),
    IMAGE(202), DELAY(3), MOVE_Y(-80), IMAGE(167), DELAY(15),
    IMAGE(168), DELAY(15), IMAGE(169), DELAY(15),
    IMAGE(167), DELAY(15), IMAGE(168), DELAY(15),
    IMAGE(169), DELAY(15), IMAGE(167), DELAY(15),
    IMAGE(168), DELAY(15), IMAGE(169), DELAY(15),
    IMAGE(167), DELAY(15), IMAGE(168), DELAY(15),
    IMAGE(169), DELAY(15), IMAGE(167), DELAY(15),
    IMAGE(168), DELAY(15), IMAGE(169), DELAY(15), STOP
};

/* [2B07:0000] Explosion 12. Five images with the timing of 13. */
static unsigned far stream_unused_12[] = {
    IMAGE(212), DELAY(15), IMAGE(213), DELAY(15),
    IMAGE(214), DELAY(15), IMAGE(215), DELAY(15),
    IMAGE(216), DELAY(30), STOP
};

/* [2B09:0000] Explosion 13, of a sandworm that swallows a unit. */
static unsigned far stream_swallow[] = {
    IMAGE(217), DELAY(15), IMAGE(218), DELAY(15),
    IMAGE(219), DELAY(15), IMAGE(220), DELAY(15),
    IMAGE(221), DELAY(30), STOP
};

/* [2B0B:0000] Explosion 15, takes the place of 2 on a damaged structure. */
static unsigned far stream_structure_smoke[] = {
    IMAGE(182), SOUND(EFFECT_EXPLOSION_MEDIUM_2), MOVE_Y(-80), DELAY(3),
    IMAGE(183), DELAY(3), IMAGE(179), DELAY(15), IMAGE(180), DELAY(15),
    IMAGE(181), DELAY(15), IMAGE(180), DELAY(15),
    IMAGE(179), DELAY(15), IMAGE(180), DELAY(15),
    IMAGE(181), DELAY(15), IMAGE(180), DELAY(15),
    IMAGE(179), DELAY(15), IMAGE(180), DELAY(15),
    IMAGE(181), DELAY(15), IMAGE(180), DELAY(15),
    IMAGE(179), DELAY(15), IMAGE(180), DELAY(15),
    IMAGE(181), DELAY(15), IMAGE(180), DELAY(15),
    IMAGE(179), DELAY(15), IMAGE(180), DELAY(15),
    IMAGE(181), DELAY(15), IMAGE(180), DELAY(15),
    IMAGE(179), DELAY(15), IMAGE(180), DELAY(15),
    IMAGE(181), DELAY(15), IMAGE(180), DELAY(15), STOP
};

/* [2B12:0000] Explosion 16, of a 'thopter that is shot down. */
static unsigned far stream_thopter[] = {
    IMAGE(202), SOUND(EFFECT_EXPLOSION_MEDIUM_2), BLOOM, MARK(0), DELAY(3),
    IMAGE(203), IMAGE(206), DELAY(3), STOP
};

/* [2B14:0000] Explosion 17, of a carryall that is shot down. */
static unsigned far stream_carryall[] = {
    IMAGE(202), SOUND(EFFECT_EXPLOSION_MEDIUM_2), BLOOM, MARK(4), DELAY(3),
    IMAGE(203), IMAGE(206), DELAY(3), STOP
};

/* [2B16:0000] Explosion 19, of a spice bloom that opens. */
static unsigned far stream_bloom[] = {
    IMAGE(155), SOUND(EFFECT_EXPLOSION_SAND), SHAKE, DELAY(7), SHAKE,
    IMAGE(156), DELAY(3), SHAKE, IMAGE(157), DELAY(3), SHAKE,
    IMAGE(156), DELAY(3), SHAKE, CRATER, STOP
};

/* [DS:2884] The stream of each explosion number. */
unsigned far *explosion_streams[EXPLOSION_TYPES] = {
    stream_hit_light,
    stream_hit_heavy,
    stream_small,
    stream_small_fast,
    stream_large,
    stream_large_delayed,
    stream_vehicle_second,
    stream_gas,
    stream_sand,
    stream_vehicle_smoke,
    stream_wheeled,
    stream_barrage,
    stream_unused_12,
    stream_swallow,
    stream_collapse,
    stream_structure_smoke,
    stream_thopter,
    stream_carryall,
    stream_minirocket,
    stream_bloom,
};

/* [DS:28D4] The handler of each command. */
EffectCommand effect_dispatch[15] = {
    effect_stop,            /*  0 STOP */
    effect_image,           /*  1 IMAGE */
    effect_delay,           /*  2 DELAY */
    effect_random_delay,    /*  3 RANDOM_DELAY */
    effect_overlay,         /*  4 IMAGE_LAYER1 */
    effect_restart,         /*  5 */
    effect_x,               /*  6 */
    effect_y,               /*  7 MOVE_Y */
    effect_terrain,         /*  8 CRATER */
    effect_sound,           /*  9 SOUND */
    effect_pulse,           /* 10 SHAKE */
    effect_stamp,           /* 11 MARK */
    effect_end,             /* 12 */
    effect_trigger,         /* 13 BLOOM */
    effect_end              /* 14 */
};
/* clang-format on */

/* [DS:2910] The icon group of the craters, by Landscape.crater; -1:
 * this ground takes none. */
int effect_group[3] = {-1, ICON_GROUP_CRATERS_SAND, ICON_GROUP_CRATERS_ROCK};

/* [04F2:0007] An explosion: damage the units, the structure and the
 * wall at a place, let computer units react, and show it.
 *
 *   effect  number of the explosion, index of explosion_streams
 *   damage  at the centre; 0 only shows the explosion
 *   source  reference of the unit that fired, or 0
 *
 * - Every unit closer than 16 pixels (32 for explosion 11) takes the
 *   damage, halved for each 4 pixels of distance. A sandworm is spared
 *   by explosion 13.
 * - A unit that is not the player's and was hit by a unit of an enemy
 *   reacts. With a team: it leaves a team with TEAM_ACTION_STAGING and
 *   hunts; any other team turns on the attacker if its present target
 *   is a unit that cannot shoot. Without one: a harvester with no
 *   destination drives at an attacker on foot, to run it over; an armed
 *   unit hunts if it was on guard and has UNIT_FLAG_NOT_BUILT, and aims
 *   at the attacker if it has no target, or if it hunts and its target
 *   is not a unit or is out of range.
 * - The structure on the tile takes the full damage and its house is
 *   alerted.
 * - A wall falls if the damage reaches its strength, else by chance in
 *   proportion to the damage. explosion_harmless, which stops the
 *   other damage, does not protect it.
 *
 * ORIGINAL: the effect number is not checked.
 * DEFECT: nor is the place. A Death Hand that comes down near the lower
 * edge of a full-size map has explosions in row 64, which is behind the
 * map in memory (the first two units of the pool). effect_start sets
 * TILE_EXPLOSION in a byte there and effect_stop clears it. */
void far explosion_start(int effect, Position center, register unsigned damage,
                         unsigned source)
{
    PoolSearch cursor;
    UnitType far *row;
    Unit far *unit, far *attacker;
    Team far *team;
    Structure far *building;
    int distance, radius;
    register int tile;
    radius = effect == EXPLOSION_BARRAGE ? 32 : 16; /* in pixels */
    tile = position_tile(center);

    /* The units near the place. */
    if (!explosion_harmless && damage) {
        for (unit = unit_first(&cursor, -1, -1); unit;
             unit = unit_next(&cursor)) {
            row = &TYPE(unit);
            distance = (int)position_distance(center, unit->position) >> 4;
            if (distance >= radius) continue;
            if (unit->type != UNIT_SANDWORM || effect != EXPLOSION_SWALLOW)
                unit_damage(unit, damage >> (distance >> 2), 0);

            /* Does the unit strike back? Only one of the computer does. */
            if (unit->owner == player_house) continue;
            attacker = reference_unit(source);
            if (!attacker) continue;
            if (attacker == unit) continue;
            if (allied(unit_house(attacker), unit_house(unit))) continue;
            /* one in a team */
            team = unit_team(unit);
            if (team) {
                if (team->action == TEAM_ACTION_STAGING) {
                    team_leave(unit);
                    unit_set_action(unit, ACTION_HUNT);
                } else if (reference_unit(team->target) &&
                           TYPE(reference_unit(team->target)).projectile == -1)
                    team->target = source;
                continue;
            }
            /* a harvester shot at by men */
            if (unit->type == UNIT_HARVESTER &&
                TYPE(attacker).movement == MOVEMENT_FOOT &&
                !unit->target_move) {
                if (unit->action != ACTION_MOVE)
                    unit_set_action(unit, ACTION_MOVE);
                unit->target_move = source;
                continue;
            }
            /* any other that can shoot */
            if (TYPE(unit).projectile == -1) continue;
            /* EXACT: the owner is tested again */
            if (unit->owner != player_house && unit->action == ACTION_GUARD &&
                (unit->flags & UNIT_FLAG_NOT_BUILT))
                unit_set_action(unit, ACTION_HUNT);
            if ((unit->target_attack && unit->action == ACTION_HUNT) ||
                !unit->target_attack) {
                if (!reference_unit(unit->target_attack) ||
                    (int)tile_distance(reference_tile(unit->target_attack),
                                       position_tile(unit->position)) >
                        row->range)
                    unit_set_target(unit, source);
            }
        }
    }

    /* The structure on the tile.
     * EXACT: the same test again. */
    if (!explosion_harmless && damage) {
        building = Cell_Building(tile);
        if (building) {
            if (effect == EXPLOSION_SMALL &&
                (structure_types[building->type].hitpoints >> 1) >
                    building->hitpoints)
                effect = EXPLOSION_STRUCTURE_SMOKE; /* below half strength */
            house_alert(building->owner);
            structure_damage(building, damage, 0);
        }
    }

    /* The wall on the tile. */
    if (Terrain_Type(tile) == LANDSCAPE_WALL && damage) {
        int destroy = WALL_HEALTH <= damage;
        if (!destroy) {
            unsigned chance = Cardinal_To_Fixed(WALL_HEALTH, damage);
            destroy = random_next() <= chance;
        }
        if (destroy) {
            map_records[tile].ground = ground_images[tile] & GROUND_IMAGE_MASK;
            /* this overlay makes the ground LANDSCAPE_DESTROYED_WALL */
            if (Is_Mapped(tile)) map_records[tile].overlay = wall_image;
            wall_connect(tile, 1);
            Refresh_Cell(tile, 0, 0);
        }
    }

    effect_start(explosion_streams[effect], center);
}

/* [04F2:045D] The cloud of a deviator rocket: show an explosion and try
 * to deviate every unit closer than the radius, which is in pixels. */
void far deviation_area(int effect, Position center, int radius)
{
    PoolSearch cursor;
    Unit far *unit;
    int distance;

    effect_start(explosion_streams[effect], center);
    for (unit = unit_first(&cursor, -1, -1); unit; unit = unit_next(&cursor)) {
        distance = (int)position_distance(center, unit->position) >> 4;
        if (distance < radius) deviate(unit, 0);
    }
}

/* [04F2:04EE] Start an effect at a place, after stopping the ones that
 * run on its tile.
 *
 *   returns  1, or 0 for a null stream or when no record is free
 *
 * DEFECT: owner and layer of the record are not set. No code sets
 * the owner, so it stays what clearing the records made it: 0. */
int far effect_start(const unsigned far *stream, unsigned long position)
{
    Explosion far *record;
    register int i, tile;
    if (!stream) return 0;
    tile = position_tile(position);
    effect_cancel(tile);
    for (i = 0; i < EXPLOSION_POOL; i++) {
        if (effect_records[i].stream) continue;
        record = &effect_records[i];
        record->index = i;
        record->stream = stream;
        record->cursor = 0;
        record->image = 0;
        record->position = position;
        record->dirty = 0;
        record->deadline = clock_ui_ticks;
        effect_next = 0;
        map_records[tile].flags |= TILE_EXPLOSION;
        return 1;
    }
    return 0;
}

/* [04F2:05D7] Stop every effect on a tile.
 *
 *   returns  1 when the tile had TILE_EXPLOSION, even if no record was
 *            found for it, else 0 */
int far effect_cancel(register int tile)
{
    register int i;
    if (map_records[tile].flags & TILE_EXPLOSION) {
        for (i = 0; i < EXPLOSION_POOL; i++) {
            if (effect_records[i].stream &&
                position_tile(effect_records[i].position) == tile)
                effect_stop(&effect_records[i], 0);
        }
        return 1;
    }
    return 0;
}

/* [04F2:065D] Run one command of each effect that is due, and set
 * effect_next to the earliest deadline, or to 10000 ticks after its old
 * value if that is sooner.
 *
 *   returns  effect_next; the caller does not use it
 *
 * ORIGINAL: effect_start sets effect_next to 0. Once the clock is above
 * 10000 the sum lies in the past, and the records are looked at in every
 * call until it has caught up. That only takes time. */
long far effect_update(void)
{
    unsigned operand, word;
    Explosion far *record;
    register int i;
    register int opcode;
    if (effect_next <= clock_ui_ticks) {
        effect_next += 10000L;
        for (i = 0; i < EXPLOSION_POOL; i++) {
            record = &effect_records[i];
            if (!record->stream) continue;
            if (record->deadline <= clock_ui_ticks) {
                word = record->stream[record->cursor++];
                operand = word & 0xfff;
                opcode = (word >> 12) & 15; /* EXACT: the mask */
                if (opcode > 14) /* the last entry: effect_end */
                    opcode = 14;
                effect_dispatch[opcode](record, operand);
            }
            if (record->stream && record->deadline < effect_next)
                effect_next = record->deadline;
        }
    }
    return effect_next;
}

/* The commands. Each takes the effect and the operand; what they return
 * is not used by effect_update. */

/* [04F2:076E] Commands 12 and 14: the same as STOP. */
int far effect_end(Explosion far *record, unsigned operand)
{
    return effect_stop(record, 0);
}

/* [04F2:0786] CRATER: put a crater on the tile, or change the one that
 * is there, and take away one step of spice.
 *
 *   returns  1 when a crater was drawn
 *
 * Nothing happens on a tile the player does not see clearly, under a
 * structure, on a destroyed wall, or on ground without crater images
 * (Landscape.crater is 0: mountains and walls). A slab is replaced by the
 * ground below it. The first crater is image 0 or 1 of its group, at random;
 * each further one on the tile is two images on, up to 4 or 5. A spice
 * bloom opens instead.
 *
 * The two images of a pair have the same craters in another place. On rock
 * the pairs show one, two and three small craters; on sand a small one, a
 * large one and two. */
int far effect_terrain(Explosion far *record, unsigned operand)
{
    const unsigned far *images;
    int group;
    register int tile;
    register unsigned index;
    tile = position_tile(record->position);
    if (!Is_Mapped(tile)) return 0;
    if (Terrain_Type(tile) == LANDSCAPE_DESTROYED_WALL ||
        Terrain_Type(tile) == LANDSCAPE_STRUCTURE)
        return 0;
    if (Terrain_Type(tile) == LANDSCAPE_SLAB) {
        map_records[tile].ground = ground_images[tile] & GROUND_IMAGE_MASK;
        Refresh_Cell(tile, 0, 0);
    }
    group = effect_group[landscapes[Terrain_Type(tile)].crater];
    if (group == -1) return 0;
    index = map_records[tile].overlay;
    /* The edge of the unexplored area. Is_Mapped has ruled it out
     * except in the editor. */
    if ((unsigned)fog_image - 16 < index && index <= fog_image) return 0;
    images = &stamp_images[stamp_images[group]];
    if (images[0] > index || images[5] < index)
        index = random_next() & 1;
    else {
        index -= images[0];
        if (index < 4) index += 2;
    }
    Spice_Adjust(tile, -1);
    if (map_records[tile].ground == bloom_image) {
        Spice_Bloom(tile, player_house);
        return 0;
    }
    map_records[tile].overlay = index + images[0];
    Refresh_Cell(tile, 0, 0);
    return 1;
}

/* [04F2:0918] SOUND: play a sound effect at the place. */
int far effect_sound(Explosion far *record, unsigned operand)
{
    audio_effect_play(operand, record->position);
    return 1;
}

/* [04F2:0938] SHAKE: shake the screen once if the player sees the tile
 * clearly. */
int far effect_pulse(Explosion far *record, unsigned operand)
{
    if (Is_Mapped(position_tile(record->position))) screen_shake(1);
    return 1;
}

/* [04F2:096E] BLOOM: open the spice bloom on the tile, if there is one.
 * The player is taken as the one who opened it. */
int far effect_trigger(Explosion far *record, unsigned operand)
{
    if (map_records[position_tile(record->position)].ground ==
        bloom_image) {
        Spice_Bloom(position_tile(record->position), player_house);
        return 0;
    }
    return 1;
}

/* [04F2:09C2] MARK: leave the wreck of an aircraft on the tile for a
 * while, unless a structure stands there.
 *
 *   operand  0 or 4, the first animation of the set in effect_streams. A
 *            random bit is added, and 2 off sand
 *
 * ORIGINAL: the tile gets the owner of the effect as its house, which
 * is always 0, HOUSE_HARKONNEN (see effect_start). */
int far effect_stamp(Explosion far *record, unsigned operand)
{
    register int tile = position_tile(record->position);
    if (!Cell_Building(tile)) {
        /* EXACT: the result is tested although nothing depends on it. */
        if (!image_stamp_start(
                effect_streams[operand + (random_next() & 1) +
                               (landscapes[Terrain_Type(tile)].sand ? 0 : 2)],
                record->position, LAYOUT_1X1, record->owner,
                ICON_GROUP_MARKS)) {
        }
    }
    return 1;
}

/* [04F2:0A4F] Command 6: move the effect right by the signed operand, in
 * 1/256 tile. */
int far effect_x(Explosion far *record, register unsigned operand)
{
    register int delta = operand;
    if (operand & 0x800) delta |= 0xf000; /* extend the sign */
    record->position += position_make(delta, 0);
    return 1;
}

/* [04F2:0A82] MOVE_Y: move the effect down by the signed operand, in
 * 1/256 tile.
 *
 * ORIGINAL: TILE_EXPLOSION stays on the tile where the effect began. If
 * the move ends on the tile above, effect_stop clears the bit there, and
 * the first tile keeps it. An explosion that starts on the first tile
 * does not stop this one. */
int far effect_y(Explosion far *record, register unsigned operand)
{
    register int delta = operand;
    if (operand & 0x800) delta |= 0xf000; /* extend the sign */
    record->position += position_make(0, delta);
    return 1;
}

/* [04F2:0AB5] Command 5: go back to the start of the stream. */
int far effect_restart(Explosion far *record, unsigned operand)
{
    record->cursor = 0;
    return 1;
}

/* [04F2:0AC7] STOP: free the record and redraw the place without the
 * effect. */
int far effect_stop(Explosion far *record, unsigned operand)
{
    int tile = position_tile(record->position);
    map_records[tile].flags &= ~TILE_EXPLOSION;
    Mark_Area(MARK_CLEAR, record);
    record->stream = 0;
    return 0;
}

/* [04F2:0B1C] DELAY: wait a number of ticks. */
int far effect_delay(Explosion far *record, unsigned operand)
{
    record->deadline = clock_ui_ticks + operand;
    return 1;
}

/* [04F2:0B3D] RANDOM_DELAY: wait a random number of ticks, at most the
 * operand. */
int far effect_random_delay(Explosion far *record, register unsigned operand)
{
    operand = random_range(0, operand); /* EXACT: by way of operand */
    record->deadline = clock_ui_ticks + operand;
    return 1;
}

/* [04F2:0B6F] IMAGE: show another sprite in layer 0. */
int far effect_image(Explosion far *record, unsigned operand)
{
    record->image = operand;
    record->layer = 0;
    Mark_Area(MARK_REDRAW, record);
    return 1;
}

/* [04F2:0B9D] IMAGE_LAYER1: show another sprite in layer 1. No reader
 * of the layer in the program. */
int far effect_overlay(Explosion far *record, unsigned operand)
{
    record->image = operand;
    record->layer = 1;
    Mark_Area(MARK_REDRAW, record);
    return 1;
}
