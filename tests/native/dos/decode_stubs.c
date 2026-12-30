/* dos_memory and dos_mk_fp of engine/memory/farptr.c, for the checks of this package. */
#include <stdint.h>

uint32_t dos_cycles;
_Alignas(16) uint8_t dos_memory[0x110000];

void *dos_mk_fp(uint16_t segment, uint16_t offset)
{
    return dos_memory + 16u * segment + offset;
}
