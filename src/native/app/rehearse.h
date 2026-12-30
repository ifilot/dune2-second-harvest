// The menus without a person, for the checks: dune2 --rehearse FILE. The
// window stays hidden and does not go to full screen: it says so instead. A line of the file is one
// of
//   wait N         frames of the launcher; each is one tick of the menu, however
//                  long it takes, so that a picture depends on the file alone
//   stall N        N milliseconds in which nothing goes on, as on a busy machine
//   key NAME       Up Down Left Right Enter Escape Backspace Q F11
//   type TEXT      letter by letter
//   paste          Ctrl+V
//   drop PATH      as if dropped on the window
//   picture FILE   the menu as it is now, on the plain ground, PPM; the same
//                  on every machine
//   window FILE    all of the window, with the battle, as OpenGL drew it, PPM
// and the program ends at the last one. Keys, letters and drops go to the
// functions that are set for the window. An engine that a line starts plays
// --script and gives the window back.
#pragma once
#include "ui/surface.h"
#include <stdbool.h>
typedef struct GLFWwindow GLFWwindow;

bool rehearse_open(const char *file);
bool rehearse_active(void);
// Once for each frame. False: this was the last line, or a wrong one.
bool rehearse_step(GLFWwindow *window, Surface screen, const uint8_t colors[1024],
                   const uint8_t ground[3]);
bool rehearse_failed(void);
