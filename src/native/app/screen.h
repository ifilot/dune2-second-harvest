// The launcher's picture on the window, in two layers: behind, the battle over
// the whole window, scaled smoothly; before it the menu in whole multiples of
// its pixels, sharp. It needs OpenGL 3.3.
#pragma once
#include "ui/surface.h"

bool screen_init(void);
void screen_shutdown(void);
// Another picture for the back, width * height * 3 bytes. It takes the place
// of the last one, but fresh ones, of another battle, come up slowly over it.
// Without any there is a plain ground.
void screen_back(const uint8_t *rgb, int width, int height, bool fresh);
// The part of the back that fills the window, in its pixels. The place has a
// fraction, and the back is sampled so that it glides at any size.
void screen_camera(float x, float y, float width, float height);
// now is the time in seconds. colors are those of look_colors; light is how
// bright the back is, and level how bright everything, 0 to 1.
bool screen_draw(int width, int height, Surface menu, const uint8_t colors[1024],
                 const uint8_t ground[3], float light, float level, double now);
