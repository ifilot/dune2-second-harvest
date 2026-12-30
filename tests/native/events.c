// Exercise the real Win32 queue without moving the system cursor.
#include "platform/events.h"
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3native.h>
#include <stdio.h>

static int last_x, at_key;

static void moved(GLFWwindow *window, double x, double y) {
    (void)window;
    (void)y;
    last_x = (int)x;
}

static void key(GLFWwindow *window, int code, int scan, int action, int mods) {
    (void)window;
    (void)scan;
    (void)mods;
    if (code == GLFW_KEY_F3 && action == GLFW_PRESS) {
        at_key = last_x;
        Sleep(25); // A slow callback must yield before the next queued message.
    }
}

static bool check(GLFWwindow *window) {
    HWND hwnd = glfwGetWin32Window(window);
    glfwSetCursorPosCallback(window, moved);
    glfwSetKeyCallback(window, key);
    glfwPollEvents();
    for (int i = 0; i < 2048; i++) {
        if (!PostMessageW(hwnd, WM_MOUSEMOVE, 0, MAKELPARAM(i % 300, 10)))
            return false;
        if (i == 1217 && !PostMessageW(hwnd, WM_KEYDOWN, VK_F3, 0x003d0001))
            return false;
    }
    unsigned merged = 0, limited = 0;
    bool yielded = false;
    for (int i = 0; i < 2049; i++) {
        EventStats p = poll_window_events(window);
        merged += p.merged;
        limited += p.limited;
        if (p.messages > 512)
            return false;
        if (p.slow_message == WM_KEYDOWN && p.dispatch_peak >= .015)
            yielded = p.limited && last_x == at_key;
        if (!p.limited)
            break;
    }
    printf("merged=%u limited=%u at_key=%d last=%d yielded=%d\n", merged, limited, at_key, last_x,
           yielded);
    return merged && limited >= 4 && at_key == 1217 % 300 && last_x == 2047 % 300 && yielded;
}

int main(void) {
    if (!glfwInit())
        return 1;
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
    GLFWwindow *window = glfwCreateWindow(320, 200, "Input test", NULL, NULL);
    bool ok = window && check(window);
    if (window)
        glfwDestroyWindow(window);
    glfwTerminate();
    return ok ? 0 : 1;
}
