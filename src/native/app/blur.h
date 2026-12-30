// A Gaussian filter for the battle behind the menu.
#pragma once
#include <stdint.h>

// Pictures of width * height * 3 bytes, at most BLUR_WIDTH wide. sigma is in
// pixels, up to 3. The edge goes on outside as it is.
enum { BLUR_WIDTH = 1024, BLUR_BLOCK = 8 };
void blur(const uint8_t *in, uint8_t *out, int width, int height, float sigma);
// The same picture again, of which only some blocks have changed: one byte for
// each, row after row, and both sizes are multiples of BLUR_BLOCK.
void blur_changed(const uint8_t *in, uint8_t *out, int width, int height, float sigma,
                  const uint8_t *changed);
