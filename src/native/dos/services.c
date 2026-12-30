/* What joins the packages of the library: the start, and the services of DOS
 * and of the start-up code that no other package has. */
#include "dos.h"
#include "cost.h"

#include <string.h>

#include "engine/memory/farheap.h"
#include "machine/machine.h"
#include "rtl/dos_rtl.h"
#include "sound/audiodrv.h"

/* The hooks of dos_rtl.h are the host's (host/main.c). From here on the clock
 * stands until driver_initialize gives clock_advance its timer, as in DOS. */
void dos_library_initialize(void)
{
    dos_heap_initialize(DOS_HEAP_FIRST, 0xa000 - DOS_HEAP_FIRST);
    /* What Borland's start-up holds when main
     * begins: the environment pointers, the buffer of stdout and the overlay
     * buffer, in the order DOS has them in its heap. Nothing is kept in them
     * here; they make the free memory and the program's block, which main
     * reads, those of DOS. */
    dos_farmalloc(18704);
    dos_farmalloc(512);
    dos_farmalloc(28);
    machine_set_irq0(timer_interrupt);
}

void dos_direct_console(uint8_t character)
{
    char text = (char)character;

    /* FFh asks for a key; its caller, dos_print, does not look at the
     * answer. */
    if (character != 0xff && dos_rtl_stdout) dos_rtl_stdout(&text, 1);
}

/* [0000:0174], [0000:0280]: the text on handle 2, then _exit(3), which does
 * not call the atexit functions. */
void dos_divide_error(void)
{
    static const char text[] = "Divide error\r\n";

    if (dos_rtl_stdout) dos_rtl_stdout(text, sizeof text - 1);
    dos__exit(3);
}

/* Work that costs time where nobody may look at the clock. */
void dos_charge(int16_t cycles)
{
    dos_cycles += (uint16_t)cycles;
}

/* The map: MAP_TILES tiles, and behind them room for the tile numbers that an
 * explosion below or above the map can have (up to 3FFFh). In front of them are
 * 4096 tiles of zero (P13): spice_edge and map_fog_edge look at the northern
 * neighbor of a tile of row 0, Search_For_Spice up to 20 rows above the map.
 * In DOS the offset wraps there, to memory behind the slot: sound data in the
 * games looked at. map_records[-1] is the mark that initialize_game puts at the start of
 * its slot (R1). */
void *dos_map_room(void)
{
    static uint32_t room[4096 + 4 * 4096];

    memset(room, 0, sizeof room);
    room[4095] = 0x12345678;
    return room + 4096;
}

/* A row of a type table that DOS read in memory that is always zero (P9). */
const void *dos_zero_record(void)
{
    static const uint64_t zero[32];

    return zero;
}

/* The bit of a tile in tile_dirty, also for a tile number behind the map: an
 * explosion below the last row or above the first one (up to 3FFFh). In DOS
 * the four sets follow each other, DS:86BF, 88BF, 8ABF and 8CBF (P12). */
int16_t dos_tile_dirty(uint16_t tile)
{
    static uint8_t *const sets[4] = {tile_dirty, minimap_pending, tile_outlined, tile_selected};

    return (int16_t)(sets[tile >> 12 & 3][tile >> 3 & 511] & 1 << (tile & 7));
}

void dos_work_time(int32_t cycles)
{
    dos_cycles += (uint32_t)cycles;
    host_service();
}

/* What a pass of the main loop costs beside the drawing (cost.h) and the waits
 * for the retrace, which have their own time. */
#ifndef PASS_CYCLES
#define PASS_CYCLES 5650u
#define UNIT_CYCLES 287u
#define STRUCTURE_CYCLES 108u
#endif

void dos_pass_time(int16_t units, int16_t structures)
{
    uint32_t cycles = PASS_CYCLES + UNIT_CYCLES * (uint16_t)units +
                      STRUCTURE_CYCLES * (uint16_t)structures;

    dos_passes++;
    dos_pass_cycles += cycles;
    dos_cycles += cycles;
    host_service();
}

void overlay_interrupt(void) {}
