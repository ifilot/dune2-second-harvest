#pragma once
#include <stdbool.h>
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

typedef struct {
    unsigned messages, merged, slow_message;
    bool limited;
    double peek_peak, dispatch_peak;
} EventStats;

EventStats poll_window_events(GLFWwindow *window);
double thread_cpu_ms(void);
