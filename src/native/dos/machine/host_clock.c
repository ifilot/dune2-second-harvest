/* The clock of the host. The only part of the machine that knows the
 * operating system. */
#define _POSIX_C_SOURCE 200809L
#include "host_clock.h"

#ifdef _WIN32
#include <windows.h>

uint64_t host_clock_now(void *context)
{
    static LARGE_INTEGER rate;
    LARGE_INTEGER count;

    (void)context;
    if (!rate.QuadPart) QueryPerformanceFrequency(&rate);
    QueryPerformanceCounter(&count);
    return (uint64_t)(count.QuadPart / rate.QuadPart) * 1000000000u +
           (uint64_t)(count.QuadPart % rate.QuadPart) * 1000000000u /
               (uint64_t)rate.QuadPart;
}

/* As pacing.c: a timer of high resolution where Windows has one. */
void host_clock_sleep(void *context, uint64_t ns)
{
    static HANDLE timer;
    LARGE_INTEGER delay;

    (void)context;
#ifdef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
    if (!timer)
        timer = CreateWaitableTimerExW(NULL, NULL,
                                       CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
                                       TIMER_MODIFY_STATE | SYNCHRONIZE);
#endif
    if (!timer) timer = CreateWaitableTimerW(NULL, FALSE, NULL);
    delay.QuadPart = -(LONGLONG)(ns / 100) - 1;
    if (timer && SetWaitableTimer(timer, &delay, 0, NULL, NULL, FALSE))
        WaitForSingleObject(timer, INFINITE);
    else
        Sleep((DWORD)(ns / 1000000) + 1);
}
#else
#include <time.h>

uint64_t host_clock_now(void *context)
{
    struct timespec time;

    (void)context;
    clock_gettime(CLOCK_MONOTONIC, &time);
    return (uint64_t)time.tv_sec * 1000000000u + (uint64_t)time.tv_nsec;
}

void host_clock_sleep(void *context, uint64_t ns)
{
    struct timespec delay = {(time_t)(ns / 1000000000u),
                             (long)(ns % 1000000000u)};

    (void)context;
    nanosleep(&delay, NULL);
}
#endif
