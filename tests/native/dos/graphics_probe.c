/* For graphics_check.py: the graphics library of the port in one shared object
 * with what the check needs to see and to give. */
#include "../../../src/native/dos/engine/video/graphics.c"

uint8_t dos_memory[0x110000] __attribute__((aligned(16)));
int16_t page_selected;
uint16_t page_segments[32];
uint8_t *font_current;
uint32_t dos_cycles;

/* The machine layer. The retrace bit comes from a list of status bytes; each
 * read and write of a port is kept as (port << 8 | value), reads with bit 31
 * set. */
const uint8_t *probe_status;
uint32_t probe_status_count, probe_status_at;
uint32_t *probe_ports;
uint32_t probe_port_count;
uint32_t probe_service_calls;

void host_service(void) { probe_service_calls++; }

uint8_t dos_inportb(uint16_t port)
{
    uint8_t value = probe_status[probe_status_at++ % probe_status_count];

    probe_ports[probe_port_count++] = 0x80000000u | (uint32_t)port << 8 | value;
    return value;
}

void dos_outportb(uint16_t port, uint8_t value)
{
    probe_ports[probe_port_count++] = (uint32_t)port << 8 | value;
}

/* The line on the selected page; 0 for a divide error. */
int probe_line(int16_t x1, int16_t y1, int16_t x2, int16_t y2, int16_t color)
{
    return line_core(page_drawn(), x1, y1, x2, y2, (uint8_t)color);
}

/* The variables of the library at their offsets in segment 200A; known gets 1
 * for each byte written. The pointers come separately. */
static uint8_t *image, *known;

static void put(unsigned at, const void *data, unsigned size)
{
    unsigned i;

    for (i = 0; i < size; i++) {
        image[at + i] = ((const uint8_t *)data)[i];
        known[at + i] = 1;
    }
}

void probe_state(uint8_t *bytes, uint8_t *mask, const uint8_t **pointers)
{
    image = bytes;
    known = mask;
    put(0x002f, &graphics_flag_byte, 1);
    put(0x0030, page_current, 8);
    put(0x003a, &graphics_fill_color, 1);
    put(0x003b, page_saved, 8);
    put(0x0072, &line_clip_xmin, 2);
    put(0x0074, &line_clip_ymin, 2);
    put(0x0076, &line_clip_xmax, 2);
    put(0x0078, &line_clip_ymax, 2);
    put(0x007c, &font_info_offset, 2);
    put(0x007e, &font_glyph_offsets, 2);
    put(0x0080, &font_width_offsets, 2);
    put(0x0084, &font_row_offsets, 2);
    put(0x0091, graphics_glyph_colors, 0xf1); /* then variables in DOS */
    put(0x0187, graphics_row_offsets, 414);
    put(0x032f, &tile_segment, 2);
    put(0x0343, &tile_row_gap, 2);
    put(0x0345, &tile_row_count, 2);
    put(0x0347, &tile_pairs_per_row, 2);
    put(0x0349, &tile_dispatch, 2);
    put(0x034b, &tile_paragraphs, 2);
    put(0x12bd, graphics_remap_table, 256);
    pointers[0] = font_buffer;
    pointers[1] = tile_palettes;
    pointers[2] = tile_palette_numbers;
}
