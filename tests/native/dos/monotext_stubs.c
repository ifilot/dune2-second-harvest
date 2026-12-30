/* What monotext.c takes from other modules, for monotext_check.py. */
#include <stdint.h>

_Alignas(16) uint8_t dos_memory[0x110000];
uint32_t port_log[0x100000];
uint32_t port_count;

void dos_outportb(uint16_t port, uint8_t value)
{
    if (port_count < sizeof port_log / sizeof *port_log)
        port_log[port_count++] = (uint32_t)port << 8 | value;
}
