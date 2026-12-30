/* Entry of the port: reads the command line, connects the DOS library, the
 * machine and the window or script with each other, and runs the program.
 *
 * EXIT. The program ends in three ways: its main returns, or it calls exit
 * (both run its exit functions), or _exit. All come through program_exit.
 * The window's close button and the command quit of a script leave through
 * host_end while the program stands inside host_service(); its exit
 * functions are not called then, because they could wait for a clock that
 * does not move there. */
#include "host.h"
#include "dos_rtl.h"
#ifdef HOST_SOUND
#include "../sound/output.h"
#endif

#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#include <fcntl.h>
#include <io.h>
#endif

#ifdef HOST_EMBEDDED
/* Inside the launcher: embed.c calls host_main, and the end jumps back. */
extern const HostCall *host_call;
_Noreturn void host_exit(int status);
int host_main(int argc, char **argv);
#define main host_main
#define exit host_exit
#endif

/* Borland's time() takes the clock of DOS for the time of New York when the
 * variable TZ is not set, five hours behind. From April to October it takes
 * off an hour for summer time, which is not done here: use a winter date to
 * have the random numbers of DOS (host_clock_check.py). */
#define BORLAND_ZONE (5 * 3600)

/* How often a script is asked, and so how exact its times are. */
#define SCRIPT_POLL_NS 1000000u

static const char usage[] =
    "usage: %s [options] [GAME-DIRECTORY] [-- arguments of the program]\n"
    "  --saves DIR      where files are written (default: saves)\n"
    "  --headless       no window; needs --script\n"
    "  --script FILE    commands for input and pictures; - is standard input\n"
    "  --virtual-clock  do not wait for the host's clock\n"
    "  --clock 'YYYY-MM-DD HH:MM:SS'  the date and time the program sees\n"
    "  --cycles N       speed of the processor, N instructions in a\n"
    "                   millisecond (default: 20000)\n"
    "  --mute           no sound\n"
    "  --no-manual-questions  leave out the questions about the manual\n"
    "  --repeating-reinforcements  v1.07 as 1.0.7+: a + repeats a reinforcement\n"
    "  --slabs-stop-decay          v1.07 as 1.0.7+: no decay wholly on slabs\n"
    "  --sound-log FILE  write down each event for the sound card\n"
    "  --wav FILE       write the sound to a file, not to the device\n"
    "  --scale N        size of the window, N pixels for one\n"
    "  --tall           4:3 picture instead of square pixels\n"
    "  --record FILE    write the input down as a script\n";

static struct {
    bool headless, virtual_clock, mute, script;
    const char *data, *saves;
    const char *sound_log, *wav;
    unsigned cycles; /* in a millisecond, 0 for the default */
    int32_t start; /* what time() gives at the start */
    bool fixed_time;
    WindowOptions window;
    FILE *record;
    int x, y; /* of the input passed on last */
    unsigned buttons;
    MachineFrame frame;
    char **arguments; /* of the program */
} host = {.data = ".",
          .saves = "saves",
          .x = MACHINE_WIDTH / 2,
          .y = MACHINE_HEIGHT / 2};

/* ---- Input ---- */

static void record_time(void)
{
    uint64_t now = machine_time();

    fprintf(host.record, "at %" PRIu64 ".%09" PRIu64 "\n",
            now / 1000000000u, now % 1000000000u);
}

void host_key(uint8_t scancode)
{
    if (host.record) {
        record_time();
        fprintf(host.record, "scan %02X\n", scancode);
    }
    if (!machine_key(scancode)) fprintf(stderr, "host: a key was lost\n");
}

void host_mouse(int x, int y, unsigned buttons)
{
    if (host.record) {
        record_time();
        fprintf(host.record, "mouse %d %d %u\n", x, y, buttons);
    }
    if (!machine_mouse(x, y, buttons)) {
        fprintf(stderr, "host: a mouse event was lost\n");
        return;
    }
    host.x = x;
    host.y = y;
    host.buttons = buttons;
}

void host_pointer(int *x, int *y, unsigned *buttons)
{
    *x = host.x;
    *y = host.y;
    *buttons = host.buttons;
}

bool host_real_clock(void)
{
    return !host.virtual_clock;
}

bool host_has_window(void)
{
    return !host.headless;
}

/* ---- What the machine calls ---- */

const MachineFrame *host_frame(void)
{
    return &host.frame;
}

static void poll(void *context)
{
    (void)context;
#ifndef HOST_NO_WINDOW
    if (!host.headless && !window_poll()) host_end(0);
#endif
    capture_poll();
    if (host.script) script_poll();
}

static void present(void *context, const MachineFrame *frame)
{
    (void)context;
    host.frame = *frame;
#ifndef HOST_NO_WINDOW
    if (!host.headless) window_present(frame);
#endif
}

static void pointer(void *context, int x, int y)
{
    (void)context;
    host.x = x;
    host.y = y;
#ifndef HOST_NO_WINDOW
    if (!host.headless) window_pointer(x, y);
#endif
}

/* ---- What the DOS library calls ---- */

static void video_mode(uint8_t mode)
{
    dos_bios_video(mode); /* AH = 0 */
}

static int32_t program_time(void)
{
    return host.start + (int32_t)(machine_time() / 1000000000u);
}

static void console(const char *text, uint32_t count)
{
    if (host.script)
        script_console(text, count);
    else {
        fwrite(text, 1, count, stdout);
        fflush(stdout);
    }
}

/* ---- The end ---- */

static _Noreturn void leave(int status)
{
    static bool leaving;

    if (!leaving) {
        leaving = true;
        dos_rtl_close_all();
#ifdef HOST_SOUND
        if (!host.mute) sound_device_close();
#endif
#ifndef HOST_NO_WINDOW
        if (!host.headless) window_close();
#endif
        if (!capture_close() && !status) status = 1;
        if (host.record && fclose(host.record)) {
            perror("host: --record");
            if (!status) status = 1;
        }
    }
    exit(status);
}

void host_end(int status)
{
    leave(status);
}

static void program_exit(int status)
{
    leave(host.script ? script_end(status) : status);
}

/* ---- The command line ---- */

/* Seconds since 1970 of a date and time, both of the same zone. */
static bool read_clock(const char *text, int32_t *seconds)
{
    static const int before[12] = {0,   31,  59,  90,  120, 151,
                                   181, 212, 243, 273, 304, 334};
    int year, month, day, hour, minute, second, days, used = 0;

    if (sscanf(text, "%4d-%2d-%2d %2d:%2d:%2d%n", &year, &month, &day, &hour,
               &minute, &second, &used) != 6 ||
        text[used] || year < 1980 || year > 2037 || month < 1 || month > 12 ||
        day < 1 || day > 31 || hour < 0 || hour > 23 || minute < 0 ||
        minute > 59 || second < 0 || second > 59)
        return false;
    days = (year - 1970) * 365 + (year - 1969) / 4 + before[month - 1] + day - 1;
    if (month > 2 && year % 4 == 0) days++;
    *seconds = days * 86400 + hour * 3600 + minute * 60 + second;
    return true;
}

static _Noreturn void refuse(const char *program, const char *why)
{
    fprintf(stderr, "%s\n", why);
    fprintf(stderr, usage, program);
    exit(2);
}

static const char *value(int argc, char **argv, int *i)
{
    if (*i + 1 >= argc) refuse(argv[0], "An option lacks its value.");
    return argv[++*i];
}

/* Returns the place of the first argument for the program. */
static int read_options(int argc, char **argv, const char **script)
{
    bool directory = false;
    int i;

    for (i = 1; i < argc; i++) {
        const char *word = argv[i];

        if (!strcmp(word, "--")) return i + 1;
        if (!strcmp(word, "--help")) {
            printf(usage, argv[0]);
            exit(0);
        } else if (!strcmp(word, "--headless"))
            host.headless = true;
        else if (!strcmp(word, "--virtual-clock"))
            host.virtual_clock = true;
        else if (!strcmp(word, "--mute"))
            host.mute = true;
        else if (!strcmp(word, "--no-manual-questions"))
            dos_leave_out_questions();
        else if (!strcmp(word, "--repeating-reinforcements"))
            dos_repeat_reinforcements();
        else if (!strcmp(word, "--slabs-stop-decay"))
            dos_stop_decay_on_slabs();
        else if (!strcmp(word, "--tall"))
            host.window.tall = true;
        else if (!strcmp(word, "--saves"))
            host.saves = value(argc, argv, &i);
        else if (!strcmp(word, "--sound-log"))
            host.sound_log = value(argc, argv, &i);
        else if (!strcmp(word, "--wav")) {
            host.wav = value(argc, argv, &i);
            host.mute = true; /* there is one queue for one renderer */
        } else if (!strcmp(word, "--script"))
            *script = value(argc, argv, &i);
        else if (!strcmp(word, "--record")) {
            const char *path = value(argc, argv, &i);

            host.record = fopen(path, "w");
            if (!host.record) {
                perror(path);
                exit(2);
            }
        } else if (!strcmp(word, "--scale")) {
            char *end;
            long scale = strtol(value(argc, argv, &i), &end, 10);

            if (*end || scale < 1 || scale > 16)
                refuse(argv[0], "--scale takes a number from 1 to 16.");
            host.window.scale = (int)scale;
        } else if (!strcmp(word, "--cycles")) {
            char *end;
            long cycles = strtol(value(argc, argv, &i), &end, 10);

            if (*end || cycles < 500 || cycles > 1000000)
                refuse(argv[0], "--cycles takes a number from 500 to 1000000.");
            host.cycles = (unsigned)cycles;
        } else if (!strcmp(word, "--clock")) {
            if (!read_clock(value(argc, argv, &i), &host.start))
                refuse(argv[0], "--clock takes 'YYYY-MM-DD HH:MM:SS'.");
            host.start += BORLAND_ZONE;
            host.fixed_time = true;
        } else if (word[0] == '-' || directory)
            refuse(argv[0], "Unknown argument.");
        else {
            host.data = word;
            directory = true;
        }
    }
    return argc;
}

int main(int argc, char **argv)
{
    static char name[] = "C:\\DUNE2.EXE";
    const char *script = NULL;
    int first = read_options(argc, argv, &script);
    MachineConfig config = machine_defaults();
    struct stat folder;

#ifdef HOST_NO_WINDOW
    host.headless = true;
#endif
    if (host.headless && !script)
        refuse(argv[0], "Without a window a script is needed.");
#ifdef HOST_EMBEDDED
    dos_rtl_set_files(host_call->files, host_call->file_count);
    host.window.given = host_call->window;
    host.window.place = host_call->place;
#endif
    if (stat(host.data, &folder) || !S_ISDIR(folder.st_mode)) {
        fprintf(stderr, "%s: no such directory\n", host.data);
        return 2;
    }
#ifdef _WIN32
    _setmode(_fileno(stdout), _O_BINARY);
    if (_mkdir(host.saves) && errno != EEXIST) {
#else
    if (mkdir(host.saves, 0777) && errno != EEXIST) {
#endif
        perror(host.saves);
        return 2;
    }
    if (script && !script_open(script)) return 2;
    host.script = script != NULL;
    /* Nothing of the host may reach a program on the virtual clock. */
    if (host.virtual_clock) {
        if (!host.fixed_time && read_clock("1992-12-01 12:00:00", &host.start))
            host.start += BORLAND_ZONE;
        host.fixed_time = true;
        host.mute = true;
    }

#ifndef HOST_NO_WINDOW
    if (!host.headless && !window_open(&host.window)) {
        fprintf(stderr, "Cannot open a window with OpenGL 3.3.\n");
        return 1;
    }
#endif
    if (!capture_open(host.sound_log, host.wav)) return 2;
    config.virtual_clock = host.virtual_clock;
    if (host.cycles) config.cycles = host.cycles;
    config.poll = poll;
    if (host.script) config.poll_ns = SCRIPT_POLL_NS;
    config.present = present;
    config.pointer = pointer;
    machine_init(&config);
    dos_library_initialize();
#ifdef HOST_SOUND
    if (!host.mute && !sound_device_open()) {
        fprintf(stderr, "No sound device, going on without sound.\n");
        host.mute = true;
    }
#endif

    dos_rtl_set_directories(host.data, host.saves);
    dos_rtl_exit_hook = program_exit;
    dos_rtl_video_mode_hook = video_mode;
    dos_rtl_stdout = console;
    if (host.fixed_time) dos_rtl_time_hook = program_time;

    host.arguments = calloc((size_t)(argc - first) + 2, sizeof(char *));
    if (!host.arguments) leave(1);
    host.arguments[0] = name;
    for (int i = first; i < argc; i++)
        host.arguments[i - first + 1] = argv[i];
    dos_exit(HOST_PROGRAM((int16_t)(argc - first + 1), host.arguments));
    return 0; /* not reached; needed when main has another name */
}
