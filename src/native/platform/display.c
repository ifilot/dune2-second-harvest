#include "display.h"
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

// Prefer the monitor containing most of the window, including desktops
// whose secondary display has a negative origin.
static GLFWmonitor *window_monitor(GLFWwindow *window) {
    int count, x, y, w, h;
    glfwGetWindowPos(window, &x, &y);
    glfwGetWindowSize(window, &w, &h);
    GLFWmonitor **list = glfwGetMonitors(&count);
    GLFWmonitor *best = glfwGetPrimaryMonitor();
    int area = 0;
    for (int i = 0; i < count; i++) {
        const GLFWvidmode *mode = glfwGetVideoMode(list[i]);
        if (!mode)
            continue;
        int mx, my;
        glfwGetMonitorPos(list[i], &mx, &my);
        int right = x + w < mx + mode->width ? x + w : mx + mode->width;
        int bottom = y + h < my + mode->height ? y + h : my + mode->height;
        int dx = right - (x > mx ? x : mx), dy = bottom - (y > my ? y : my);
        if (dx > 0 && dy > 0 && dx * dy > area) {
            area = dx * dy;
            best = list[i];
        }
    }
    return best;
}

void switch_display(GLFWwindow *window, HostPlace *r) {
    if (glfwGetWindowMonitor(window)) {
        glfwSetWindowMonitor(window, NULL, r->x, r->y, r->w, r->h, GLFW_DONT_CARE);
        if (r->maximized)
            glfwMaximizeWindow(window);
    } else {
        GLFWmonitor *monitor = window_monitor(window);
        const GLFWvidmode *mode = monitor ? glfwGetVideoMode(monitor) : NULL;
        if (!mode)
            return;
        r->maximized = glfwGetWindowAttrib(window, GLFW_MAXIMIZED);
        if (r->maximized)
            glfwRestoreWindow(window);
        glfwGetWindowPos(window, &r->x, &r->y);
        glfwGetWindowSize(window, &r->w, &r->h);
        glfwSetWindowMonitor(window, monitor, 0, 0, mode->width, mode->height, mode->refreshRate);
    }
    glfwSwapInterval(1);
}
