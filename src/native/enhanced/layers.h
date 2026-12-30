// Brings the layers of a view into the window, with OpenGL 3.3.
#pragma once
#include "view.h"

bool layers_init(void); // the context of the window is current
void layers_shutdown(void);
bool layers_show(const View *v);
// What is in the window now is what view_compose gives. For the checks.
bool layers_right(const View *v);
