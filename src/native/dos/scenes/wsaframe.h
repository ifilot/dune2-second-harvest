/* Host replacement of src/dune2/scenes/wsaframe.asm. */
#ifndef DUNE2_PORT_WSAFRAME_H
#define DUNE2_PORT_WSAFRAME_H

#include <stdint.h>

/* The picture lies in dos_memory, at image_segment:image_offset. */
void wsa_frame_placement(int16_t x, int16_t y, uint16_t width, uint16_t height,
                         uint16_t window_number, uint16_t flags,
                         uint16_t image_offset, uint16_t image_segment,
                         uint16_t threshold);

#endif
