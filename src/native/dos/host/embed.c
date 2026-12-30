/* The entry of an engine inside the launcher (embed.h).
 *
 * A FRESH PROGRAM FOR EVERY RUN. The program and the library keep all they
 * know in static data, much of it inside functions, and nothing sets it back.
 * So the linker is given the objects of an engine in one row between two
 * fences (fence.c), and everything the engine can change lies between the
 * marks of the fences in .data and in .bss. Before the first run the .data
 * part is copied; before each later run it is put back and .bss is cleared.
 * GNU ld and its relatives place the sections in the order of the command
 * line, for ELF and for PE; tests/native/dos/launcher_check.py reads the map
 * to see that all of an engine and nothing else lies there.
 *
 * What a run leaves behind: memory from malloc (the pool of extended memory
 * is freed here) and, after a script, its open file.
 *
 * THE END. leave() in main.c ends the process; here it jumps back to
 * host_play from wherever the program stands. This file is not between the
 * fences. */
#include "embed.h"
#include <setjmp.h>
#include <stdlib.h>

extern char host_data_begin[], host_data_end[];
extern char host_bss_begin[], host_bss_end[];
extern uint8_t *dos_pool_memory; /* engine/memory/xms.c */
extern uint8_t dos_memory[];
extern int16_t dos_errno;

int host_main(int argc, char **argv); /* main.c */
int host_run(const HostCall *call, int (*program)(int argc, char **argv)); /* backdrop.c too */

const HostCall *host_call;

static char *linked; /* .data as it was linked */
static jmp_buf end;
static volatile int result;

/* Not memcpy: with AddressSanitizer the gaps between the variables may not
 * be touched by it. */
#if defined(__GNUC__)
__attribute__((no_sanitize_address))
#endif
static void copy(char *to, const char *from, size_t size)
{
    volatile char *t = to;

    while (size--) *t++ = from ? *from++ : 0;
}

/* Variables of the first, a middle and the last kind of file. */
static int fenced(void)
{
    const char *clear[] = {(char *)dos_memory, (char *)&dos_errno, (char *)&dos_pool_memory};
    uintptr_t from = (uintptr_t)host_bss_begin, to = (uintptr_t)host_bss_end;

    if ((uintptr_t)host_data_end <= (uintptr_t)host_data_begin || to <= from)
        return 0;
    for (int i = 0; i < 3; i++)
        if ((uintptr_t)clear[i] <= from || (uintptr_t)clear[i] >= to) return 0;
    return 1;
}

_Noreturn void host_exit(int status)
{
    result = status;
    longjmp(end, 1);
}

int host_run(const HostCall *call, int (*program)(int argc, char **argv))
{
    size_t size = (size_t)((uintptr_t)host_data_end - (uintptr_t)host_data_begin);

    if (!fenced()) return -1;
    if (linked) {
#ifndef EMBED_NO_RESET /* for backdrop_check.py, which has to notice it */
        copy(host_data_begin, linked, size);
        copy(host_bss_begin, NULL,
             (size_t)((uintptr_t)host_bss_end - (uintptr_t)host_bss_begin));
#endif
    } else {
        linked = malloc(size);
        if (!linked) return -1;
        copy(linked, host_data_begin, size);
    }
    host_call = call;
    if (!setjmp(end)) result = program(call->argc, call->argv);
    host_call = NULL;
    free(dos_pool_memory);
    dos_pool_memory = NULL;
    return result;
}

int host_play(const HostCall *call)
{
    return host_run(call, host_main);
}
