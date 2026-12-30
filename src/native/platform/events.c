#include "events.h"

#ifdef _WIN32
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3native.h>

static void dispatch(GLFWwindow *window, const MSG *msg, EventStats *stats) {
    double start = glfwGetTime();
    if (msg->message == WM_QUIT)
        glfwSetWindowShouldClose(window, GLFW_TRUE);
    else {
        TranslateMessage(msg);
        DispatchMessageW(msg);
    }
    double elapsed = glfwGetTime() - start;
    if (elapsed > stats->dispatch_peak) {
        stats->dispatch_peak = elapsed;
        stats->slow_message = msg->message;
    }
}
#endif

EventStats poll_window_events(GLFWwindow *window) {
    EventStats stats = {0};
#ifdef _WIN32
    // GLFW drains until empty. Leave time to render even if Windows keeps
    // supplying messages. The budget cannot interrupt a single system call.
    double deadline = glfwGetTime() + .002;
    HWND target = glfwGetWin32Window(window);
    MSG pending = {0};
    for (;;) {
        MSG msg;
        double start = glfwGetTime();
        if (stats.messages && (stats.messages >= 512 || start >= deadline)) {
            stats.limited = true;
            break;
        }
        // PeekMessage itself may run sent messages synchronously.
        BOOL found = PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE);
        double elapsed = glfwGetTime() - start;
        if (elapsed > stats.peek_peak)
            stats.peek_peak = elapsed;
        if (!found)
            break;
        stats.messages++;
        if (msg.hwnd == target && msg.message == WM_MOUSEMOVE) {
            if (pending.hwnd)
                stats.merged++;
            pending = msg;
            continue;
        }
        // Never merge across a button, key, leave, or another window.
        if (pending.hwnd) {
            dispatch(window, &pending, &stats);
            pending.hwnd = NULL;
        }
        dispatch(window, &msg, &stats);
    }
    if (pending.hwnd)
        dispatch(window, &pending, &stats);
#else
    (void)window;
    glfwPollEvents();
#endif
    return stats;
}

// Windows accounts CPU time in coarse increments. Compare long stalls
// or many frames, not individual short polls.
double thread_cpu_ms(void) {
#ifdef _WIN32
    FILETIME creation, exit_time, kernel, user;
    if (GetThreadTimes(GetCurrentThread(), &creation, &exit_time, &kernel, &user)) {
        ULARGE_INTEGER k, u;
        k.LowPart = kernel.dwLowDateTime;
        k.HighPart = kernel.dwHighDateTime;
        u.LowPart = user.dwLowDateTime;
        u.HighPart = user.dwHighDateTime;
        return (k.QuadPart + u.QuadPart) / 10000.;
    }
#endif
    return 0;
}
