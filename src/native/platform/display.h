#pragma once
#include "dos/host/embed.h"
typedef struct GLFWwindow GLFWwindow;

// To the whole screen, or back to the place kept.
void switch_display(GLFWwindow *window, HostPlace *place);
