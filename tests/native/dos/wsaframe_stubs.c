/* What wsaframe.c takes from other modules, for wsaframe_check.py. */
#include <stdint.h>

int16_t page_selected;
uint8_t screen_windows[0x10000];
static uint16_t row_offsets[0x8000];
uint16_t *page_row_offsets = row_offsets;
uint16_t raster_lookup_a, raster_lookup_b;
static uint8_t *pages[16];

void *resource_slot_even(uint16_t index) { return pages[(index & 15) & ~1]; }

void stub_setup(const uint16_t *rows, unsigned count, uint8_t *page, unsigned slot,
                uint16_t priority, uint16_t cover)
{
    for (unsigned i = 0; i < count; i++) row_offsets[i] = rows[i];
    pages[slot] = page;
    raster_lookup_a = priority;
    raster_lookup_b = cover;
}
