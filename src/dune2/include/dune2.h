/* All record types and constants of the game.
 *
 * Order of a source file:
 *   #include <...>            Borland headers
 *   #include "dune2.h"        types and constants: declares nothing with
 *                             storage or linkage, so it can stand first
 *   the file's own uninitialized variables, highest address first
 *   #include "g_data.h" ...   the declaration headers the file needs
 *   initialized data and routines
 * The declaration headers give the routines and the shared variables of
 * the source files, one header for each part of the program: those of the
 * game begin with g, those of the engine library with e. README.txt,
 * section 11, says which header has which files. A file includes the one
 * that has its own section, so that the compiler compares definition and
 * declaration, and those of which it uses something, in the order of that
 * list. Initialized data that needs no declaration may stand in front of
 * them too.
 * An overlay file has, in front of the declaration headers, the prototypes
 * of its own public routines in the order of the entries of its overlay,
 * which need not be that of their definitions. In the declaration headers
 * no line has a place that matters.
 *
 * The reason is the compiler. Borland C++ 3.1 lays out the
 * uninitialized variables of a file in the reverse order of their first
 * declaration, and lists the public routines of a file in that order
 * too, from which the linker numbers the entries of an overlay; an
 * extern line or a prototype counts as a declaration. Whatever a file
 * defines without an initializer must therefore be defined before the
 * declaration headers are read, and an overlay file must declare its
 * routines before they do. Initialized variables are laid out in the
 * order of their definitions, and the order of the routines of a resident
 * file has no effect on the program: they need no such care.
 * docs/building.md says what else the bytes depend on.
 *
 * All header names are DOS 8.3 names; the build stages
 * them under the same names in upper case. */
#ifndef DUNE2_H
#define DUNE2_H

#include "types.h"
#include "text.h"
#include "script.h"
#include "object.h"
#include "unit.h"
#include "structur.h"
#include "team.h"
#include "house.h"
#include "map.h"
#include "scenario.h"
#include "gui.h"
#include "file.h"
#include "sound.h"

/* Bytes requested for SLOT_GAME before graphics_initialize rounds up.
 * Follow initialize_game in order, including the leading marker and the
 * skipped structure after the pool. Both versions request 12 more bytes
 * than these records occupy. Their purpose is unknown. */
#define GAME_BUFFER_BYTES \
    (sizeof(long) + MAP_TILES * sizeof(Tile) + UNIT_POOL * sizeof(Unit) + \
     TEAM_POOL * sizeof(Team) + HOUSE_TYPES * sizeof(House) + \
     (STRUCTURE_POOL + 1) * sizeof(Structure) + STAMP_POOL * sizeof(Stamp) + \
     EXPLOSION_POOL * sizeof(Explosion) + 12L)

#endif
