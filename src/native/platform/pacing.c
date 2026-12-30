// Render on the game's 60 Hz clock even when swap interval 1 is ignored.
// Use absolute game ticks so a slow swap consumes the wait budget and a
// missed frame never schedules a burst of catch-up presentations.
#define _POSIX_C_SOURCE 200809L
#include "video.h"
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#ifdef _WIN32
#include <windows.h>
static HANDLE timer;
#else
#include <time.h>
#endif

void pacing_init(void) {
#ifdef _WIN32
    timer = CreateWaitableTimerExW(NULL, NULL, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
                                   TIMER_MODIFY_STATE | SYNCHRONIZE);
    if (!timer)
        timer = CreateWaitableTimerW(NULL, FALSE, NULL);
#endif
}

void pacing_shutdown(void) {
#ifdef _WIN32
    if (timer)
        CloseHandle(timer);
    timer = NULL;
#endif
}

double wait_for_tick(double origin, uint64_t tick) {
    double now = glfwGetTime();
    while ((now - origin) * 60 < tick) {
        double seconds = origin + tick / 60.0 - now;
        if (seconds <= 0)
            return glfwGetTime();
#ifdef _WIN32
        LARGE_INTEGER delay;
        delay.QuadPart = -(LONGLONG)(seconds * 10000000) - 1;
        if (timer && SetWaitableTimer(timer, &delay, 0, NULL, NULL, FALSE))
            WaitForSingleObject(timer, INFINITE);
        else
            Sleep((DWORD)(seconds * 1000) + 1);
#else
        struct timespec delay = {(time_t)seconds, (long)((seconds - (time_t)seconds) * 1e9)};
        nanosleep(&delay, NULL);
#endif
        now = glfwGetTime();
    }
    return now;
}
