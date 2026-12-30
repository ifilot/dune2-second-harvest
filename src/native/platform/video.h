#pragma once
#include "ui/surface.h"

void pacing_init(void);
void pacing_shutdown(void);
double wait_for_tick(double origin, uint64_t tick);

bool video_init(void);
void video_shutdown(void);
// A second picture over the first, in RGB: numbers for the developer.
enum { OVERLAY_X = 4, OVERLAY_Y = 22, OVERLAY_W = 192, OVERLAY_H = 88 };
bool present(Surface s, int width, int height, const uint8_t *rgb, const uint8_t *overlay,
             bool verify);
