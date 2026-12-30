/* The DOS hook of dosprint.c, for dosprint_check.py. */
#include <stdint.h>

uint8_t printed[0x20000];
uint32_t printed_count;

void dos_direct_console(uint8_t character)
{
    if (printed_count < sizeof printed) printed[printed_count++] = character;
}
