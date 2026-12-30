/* Scripts: input at given times, pictures and their checksums.
 *
 * One command a line, done in order; # starts a comment. Times are those of
 * the machine in seconds, with up to nine decimals; a script is asked once
 * in a millisecond. Only at, wait, tick, ticks, until, exit and the presses of
 * key, type, answer, unit and click let time go by.
 *
 *   at S              wait until the time S
 *   wait S            wait S seconds
 *   tick N            wait until the clock of the program counts N
 *   ticks N           wait for N of its ticks (60 in a second)
 *   key NAME...       press and release a key: a, L, Return, shift+Tab
 *   down NAME, up NAME
 *   type TEXT         press the keys for the rest of the line
 *   scan XX...        bytes of the keyboard as they are, hexadecimal
 *   mouse X Y [BUTTONS]        move; 1 left, 2 right, 4 middle held
 *   press [BUTTON], release [BUTTON]   left, right or middle
 *   click X Y [BUTTON]         move there, press, release
 *   frame [FILE]      write a line with the checksums of the picture; to
 *                     FILE goes the picture as a PPM
 *   look              write the picture as 20 by 10 fields, the brightness of
 *                     each as a digit 0..F: what is seen, not each pixel
 *   facts             write the number of the mission, the house, the level of
 *                     the campaign, the input mode (gui.h, 0 outside the map),
 *                     whether a question of the manual waits, and the
 *                     structures and units of the player by type, and where
 *                     the first 20 units are: TYPE@X.Y, * for the selected one
 *   until FACT OP VALUE S      wait until a fact is so (OP is = or >=); after S
 *                     seconds the script has failed. FACT is mission, house,
 *                     level, mode, credits, asked, builtN, readyN, unitsN or
 *                     seenN, with N the type; ready: the product can be
 *                     placed; seen: units on the map in the view
 *   unit TYPE         click the player's first unit of the type in the view
 *   answer            type the right answer to the question of the manual
 *   window            compare the picture in the window with the machine's
 *   echo TEXT         write TEXT
 *   samples FILE      from now on write the clocks and the random numbers
 *                     there at every tick, as dos_probe.py does for DOS:
 *                     milliseconds, clock_ticks, clock_ui_ticks,
 *                     clock_game_ticks, state of rand, of random_next,
 *                     view_origin (the tile in the corner of the view), passes
 *                     of the main loop, cycles for other work (cost.h);
 *                     with the real clock also the milliseconds of the host's
 *   exit S [STATUS]   the program has to end within S seconds, with that
 *                     status or 0; the last command
 *   quit              leave
 *
 * Names of keys are those of X11, as in the session files of
 * tools/dune2_play_session.py, which xdotool gets on DOS.
 *
 * ANSWERS go to the standard output, a line each:
 *   frame N at S mode M pixels SUM palette SUM state SUM
 *                     (state: a sum of the game's state, facts.c; not in a
 *                     program without the game)
 *   look FIELDS       200 digits
 *   facts NAME=VALUE...
 *   window WxH equal | different
 *   echo TEXT
 *   console TEXT      a line that the program printed
 *   exit N at S       the program has ended with status N
 * So another program can write commands to a pipe and wait for answers
 * (tests/native/dos/host_session.py). While the script waits for a line
 * the machine stands still.
 *
 * At the end of the file a program without a window is left as by quit;
 * with a window the user goes on. The status is 0 when all commands have
 * been done, 2 for a mistake in the script, 3 when the program ended before
 * the script, with another status, or not where it had to. */
#include "host.h"
#include "dos_rtl.h"
#include "facts.h"
#include "../cost.h"
#include "../machine/host_clock.h"

#include <ctype.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

extern uint32_t clock_ticks; /* engine/time/clock.c */
extern int32_t clock_ui_ticks, clock_game_ticks;
extern int16_t view_origin; /* game/globals.c */
extern int32_t random_generator_state; /* engine/time/random.c */

#define SECOND 1000000000u
#define HOLD_NS 30000000u   /* a key stays down */
#define SETTLE_NS 50000000u /* the pointer rests before a button */
#define STEPS 2048

/* An input that belongs to a command begun already. */
typedef struct {
    uint64_t time;
    bool mouse;
    uint8_t code;
    int x, y;
    unsigned buttons;
} Step;

/* facts.c sets it before main. Among the data with a value: that is what
 * embed.c puts back for a later run, and the rest it clears. */
__attribute__((section(".data"))) const HostFacts *host_facts;

static struct {
    FILE *file, *samples;
    char fact[24]; /* of until, or empty */
    bool at_least;
    int32_t wanted;
    uint64_t limit;
    const char *path;
    unsigned line;
    char text[1024], *rest;
    char console[256];
    size_t console_used;

    Step steps[STEPS];
    unsigned step, step_count;
    uint64_t resume;
    bool ticking; /* wait for clock_ticks to reach tick */
    uint32_t tick;
    bool ending;  /* the command exit waits */
    int status;   /* with which the program has to end */
    bool done;    /* no more commands */
    int x, y; /* the mouse as the steps so far leave it */
    unsigned buttons;
} s;

static _Noreturn void mistake(const char *why)
{
    fprintf(stderr, "%s:%u: %s\n", s.path, s.line, why);
    host_end(2);
}

static void print_time(uint64_t time)
{
    printf("%" PRIu64 ".%09" PRIu64, time / SECOND, time % SECOND);
}

/* ---- Keys ---- */

#define E0 0x100
#define SHIFT 0x200

static const struct {
    const char *name;
    uint16_t code;
} names[] = {
    {"Escape", 0x01},     {"BackSpace", 0x0e},  {"Tab", 0x0f},
    {"Return", 0x1c},     {"Control_L", 0x1d},  {"ctrl", 0x1d},
    {"Shift_L", 0x2a},    {"shift", 0x2a},      {"Shift_R", 0x36},
    {"KP_Multiply", 0x37}, {"Alt_L", 0x38},     {"alt", 0x38},
    {"space", 0x39},      {"Caps_Lock", 0x3a},  {"F1", 0x3b},
    {"F2", 0x3c},         {"F3", 0x3d},         {"F4", 0x3e},
    {"F5", 0x3f},         {"F6", 0x40},         {"F7", 0x41},
    {"F8", 0x42},         {"F9", 0x43},         {"F10", 0x44},
    {"Num_Lock", 0x45},   {"Scroll_Lock", 0x46}, {"KP_Home", 0x47},
    {"KP_Up", 0x48},      {"KP_Prior", 0x49},   {"KP_Subtract", 0x4a},
    {"KP_Left", 0x4b},    {"KP_Begin", 0x4c},   {"KP_Right", 0x4d},
    {"KP_Add", 0x4e},     {"KP_End", 0x4f},     {"KP_Down", 0x50},
    {"KP_Next", 0x51},    {"KP_Insert", 0x52},  {"KP_Delete", 0x53},
    {"F12", 0x58},        {"KP_Enter", E0 | 0x1c}, {"Control_R", E0 | 0x1d},
    {"KP_Divide", E0 | 0x35}, {"Alt_R", E0 | 0x38}, {"Home", E0 | 0x47},
    {"Up", E0 | 0x48},    {"Prior", E0 | 0x49}, {"Left", E0 | 0x4b},
    {"Right", E0 | 0x4d}, {"End", E0 | 0x4f},   {"Down", E0 | 0x50},
    {"Next", E0 | 0x51},  {"Insert", E0 | 0x52}, {"Delete", E0 | 0x53},
    {"minus", 0x0c},      {"equal", 0x0d},      {"bracketleft", 0x1a},
    {"bracketright", 0x1b}, {"semicolon", 0x27}, {"apostrophe", 0x28},
    {"grave", 0x29},      {"backslash", 0x2b},  {"comma", 0x33},
    {"period", 0x34},     {"slash", 0x35},      {"plus", SHIFT | 0x0d},
    {"exclam", SHIFT | 0x02}, {"question", SHIFT | 0x35},
};

/* The rows of a US keyboard, plain and with Shift. */
static const struct {
    uint8_t first;
    const char *plain, *shifted;
} rows[] = {{0x02, "1234567890-=", "!@#$%^&*()_+"},
            {0x10, "qwertyuiop[]", "QWERTYUIOP{}"},
            {0x1e, "asdfghjkl;'`", "ASDFGHJKL:\"~"},
            {0x2b, "\\zxcvbnm,./", "|ZXCVBNM<>?"},
            {0x39, " ", ""}};

static uint16_t character_code(char c)
{
    const char *at;

    if (!c) return 0;
    for (size_t i = 0; i < sizeof rows / sizeof *rows; i++) {
        if ((at = strchr(rows[i].plain, c)))
            return (uint16_t)(rows[i].first + (at - rows[i].plain));
        if ((at = strchr(rows[i].shifted, c)))
            return (uint16_t)(SHIFT | (rows[i].first + (at - rows[i].shifted)));
    }
    return 0;
}

static uint16_t key_code(const char *name)
{
    uint16_t code = name[0] && !name[1] ? character_code(name[0]) : 0;

    for (size_t i = 0; !code && i < sizeof names / sizeof *names; i++)
        if (!strcmp(name, names[i].name)) code = names[i].code;
    if (!code) mistake("no such key");
    return code;
}

/* ---- Steps of a command ---- */

static Step *step(bool mouse)
{
    Step *new;

    if (s.step_count == STEPS) mistake("too much for one line");
    new = &s.steps[s.step_count++];
    *new = (Step){.time = s.resume, .mouse = mouse};
    return new;
}

static void key_step(uint8_t code)
{
    step(false)->code = code;
}

/* Shift comes first both ways, and shift+Tab lets go of Shift first: so
 * xdotool does it, which sends the keys of a session to DOS. */
static void key_change(uint16_t code, bool down)
{
    uint8_t up = down ? 0 : 0x80;

    if (code & SHIFT) key_step(0x2a | up);
    if (code & E0) key_step(0xe0);
    key_step((uint8_t)(code & 0x7f) | up);
}

static void key_press(uint16_t code)
{
    key_change(code, true);
    s.resume += HOLD_NS;
    key_change(code, false);
    s.resume += HOLD_NS;
}

static void mouse_step(int x, int y, unsigned buttons)
{
    Step *new = step(true);

    new->x = s.x = x;
    new->y = s.y = y;
    new->buttons = s.buttons = buttons;
}

/* ---- Commands ---- */

static char *word(void)
{
    char *text = strtok(s.rest, " \t");

    s.rest = NULL;
    return text;
}

static char *need_word(void)
{
    char *text = word();

    if (!text) mistake("something is missing");
    return text;
}

static long number(const char *text, long most)
{
    char *end;
    long value = strtol(text, &end, 10);

    if (end == text || *end || value < 0 || value > most)
        mistake("not a number that is allowed here");
    return value;
}

/* Seconds as nanoseconds, without rounding. */
static uint64_t seconds(const char *text)
{
    uint64_t value = 0, unit = SECOND;
    bool any = false;

    for (; isdigit((unsigned char)*text); text++, any = true) {
        value = value * 10 + (uint64_t)(*text - '0');
        if (value > 100000000u) mistake("a time that is too long");
    }
    value *= SECOND;
    if (*text == '.')
        for (text++; isdigit((unsigned char)*text) && unit; text++, any = true)
            value += (uint64_t)(*text - '0') * (unit /= 10);
    if (*text || !any) mistake("not a time in seconds");
    return value;
}

static unsigned button(const char *name)
{
    if (!name || !strcmp(name, "left")) return 1;
    if (!strcmp(name, "right")) return 2;
    if (!strcmp(name, "middle")) return 4;
    mistake("no such button");
}

static void command_key(void)
{
    for (char *name = need_word(); name; name = word()) {
        uint16_t held[4];
        int count = 0;
        char *plus;

        while ((plus = strchr(name, '+')) && plus != name && plus[1]) {
            *plus = 0;
            if (count == 4) mistake("too many keys at once");
            held[count] = key_code(name);
            key_change(held[count++], true);
            name = plus + 1;
        }
        key_change(key_code(name), true);
        s.resume += HOLD_NS;
        for (int i = 0; i < count; i++) key_change(held[i], false);
        key_change(key_code(name), false);
        s.resume += HOLD_NS;
    }
}

static void command_type(const char *text)
{
    if (!*text) mistake("something is missing");
    for (; *text; text++) {
        uint16_t code = character_code(*text);

        if (!code) mistake("no key for this character");
        key_press(code);
    }
}

static void command_mouse(void)
{
    int x = (int)number(need_word(), MACHINE_WIDTH - 1);
    int y = (int)number(need_word(), MACHINE_HEIGHT - 1);
    char *buttons = word();

    mouse_step(x, y, buttons ? (unsigned)number(buttons, 7) : s.buttons);
}

static void click(int x, int y, unsigned bit)
{
    mouse_step(x, y, s.buttons);
    s.resume += SETTLE_NS;
    mouse_step(x, y, s.buttons | bit);
    s.resume += SETTLE_NS;
    mouse_step(x, y, s.buttons & ~bit);
    s.resume += SETTLE_NS;
}

static void command_click(void)
{
    int x = (int)number(need_word(), MACHINE_WIDTH - 1);
    int y = (int)number(need_word(), MACHINE_HEIGHT - 1);

    click(x, y, button(word()));
}

static void command_scan(void)
{
    for (char *text = need_word(); text; text = word()) {
        char *end;
        unsigned long value = strtoul(text, &end, 16);

        if (!isxdigit((unsigned char)*text) || *end || value > 0xff)
            mistake("not a byte");
        key_step((uint8_t)value);
    }
}

/* FNV-1a, 64 bits. */
static uint64_t checksum(const uint8_t *data, size_t count)
{
    uint64_t sum = 0xcbf29ce484222325u;

    while (count--) sum = (sum ^ *data++) * 0x100000001b3u;
    return sum;
}

/* The file has this picture already, from this program, and nobody has
 * touched it since. A test that watches the screen asks for it seventy times
 * in a second, and mostly nothing has changed. */
static bool written(const MachineFrame *frame, const char *path)
{
    static char last[1000];
    static uint8_t pixels[MACHINE_PIXELS], dac[768];
    static struct stat made;
    struct stat now;
    bool same = !strcmp(path, last) && !stat(path, &now) && now.st_size == made.st_size &&
                now.st_mtime == made.st_mtime && now.st_ino == made.st_ino &&
                !memcmp(pixels, frame->pixels, sizeof pixels) && !memcmp(dac, frame->dac, sizeof dac);

    if (same) return true;
    last[0] = 0;
    if (!machine_write_ppm(frame, path)) return false;
    if (strlen(path) < sizeof last && !stat(path, &made)) {
        strcpy(last, path);
        memcpy(pixels, frame->pixels, sizeof pixels);
        memcpy(dac, frame->dac, sizeof dac);
    }
    return true;
}

static void command_frame(const char *path)
{
    const MachineFrame *frame = host_frame();

    if (*path && !written(frame, path)) {
        perror(path);
        host_end(2);
    }
    printf("frame %" PRIu32 " at ", frame->number);
    print_time(machine_time());
    printf(" mode %02X pixels %016" PRIx64 " palette %016" PRIx64,
           (unsigned)frame->mode, checksum(frame->pixels, sizeof frame->pixels),
           checksum(frame->dac, sizeof frame->dac));
    if (host_facts) printf(" state %016" PRIx64, host_facts->state());
    printf("\n");
}

static void command_look(void)
{
    enum { WIDE = 16, HIGH = 20 };
    const MachineFrame *frame = host_frame();

    printf("look ");
    for (int y = 0; y < 200; y += HIGH)
        for (int x = 0; x < 320; x += WIDE) {
            unsigned long sum = 0;

            for (int i = 0; i < WIDE * HIGH; i++) {
                const uint8_t *rgb = frame->dac + 3 * frame->pixels[(y + i / WIDE) * 320 + x + i % WIDE];

                sum += 3u * rgb[0] + 6u * rgb[1] + rgb[2]; /* 6 bits each */
            }
            printf("%X", (unsigned)(sum / (WIDE * HIGH) * 16 / 640));
        }
    printf("\n");
}

static void need_facts(void)
{
    if (!host_facts) mistake("this program tells no facts");
}

static void command_facts(void)
{
    char line[600];

    need_facts();
    host_facts->line(line, sizeof line);
    printf("facts %s\n", line);
}

static void command_until(void)
{
    char *name = need_word(), *op = need_word();
    int32_t value;

    need_facts();
    if (strlen(name) >= sizeof s.fact || !host_facts->value(name, &value)) mistake("no such fact");
    if (strcmp(op, "=") && strcmp(op, ">=")) mistake("neither = nor >=");
    s.at_least = op[0] == '>';
    s.wanted = (int32_t)number(need_word(), 65535);
    s.limit = machine_time() + seconds(need_word());
    strcpy(s.fact, name);
}

static void command_unit(void)
{
    int type = (int)number(need_word(), 26), x, y;

    need_facts();
    if (!host_facts->unit(type, &x, &y)) mistake("no such unit in the view");
    click(x, y, button(NULL));
}

static void command_answer(void)
{
    char text[1000];

    need_facts();
    if (!host_facts->answer(text)) mistake("no question is asked");
    command_type(text);
}

static void command_window(void)
{
#ifdef HOST_NO_WINDOW
    mistake("built without a window");
#else
    int width = 0, height = 0;
    bool good;

    if (!host_has_window()) mistake("there is no window");
    good = window_check(&width, &height);

    printf("window %dx%d %s\n", width, height, good ? "equal" : "different");
#endif
}

/* These take the rest of the line as it is. */
static bool obey_text(const char *command, const char *text)
{
    if (!strcmp(command, "type"))
        command_type(text);
    else if (!strcmp(command, "frame"))
        command_frame(text);
    else if (!strcmp(command, "echo"))
        printf("echo %s\n", text);
    else if (!strcmp(command, "samples")) {
        if (!(s.samples = fopen(text, "w"))) mistake("cannot be written");
    } else
        return false;
    return true;
}

static void obey(const char *command)
{
    if (!strcmp(command, "at"))
        s.resume = seconds(need_word());
    else if (!strcmp(command, "wait"))
        s.resume += seconds(need_word());
    else if (!strcmp(command, "tick") || !strcmp(command, "ticks")) {
        s.tick = (uint32_t)number(need_word(), 0x7fffffff);
        if (command[4]) s.tick += clock_ticks;
        s.ticking = true;
    } else if (!strcmp(command, "key"))
        command_key();
    else if (!strcmp(command, "down"))
        key_change(key_code(need_word()), true);
    else if (!strcmp(command, "up"))
        key_change(key_code(need_word()), false);
    else if (!strcmp(command, "scan"))
        command_scan();
    else if (!strcmp(command, "mouse"))
        command_mouse();
    else if (!strcmp(command, "press"))
        mouse_step(s.x, s.y, s.buttons | button(word()));
    else if (!strcmp(command, "release"))
        mouse_step(s.x, s.y, s.buttons & ~button(word()));
    else if (!strcmp(command, "click"))
        command_click();
    else if (!strcmp(command, "look"))
        command_look();
    else if (!strcmp(command, "facts"))
        command_facts();
    else if (!strcmp(command, "until"))
        command_until();
    else if (!strcmp(command, "unit"))
        command_unit();
    else if (!strcmp(command, "answer"))
        command_answer();
    else if (!strcmp(command, "window"))
        command_window();
    else if (!strcmp(command, "exit")) {
        char *status;

        s.resume += seconds(need_word());
        status = word();
        s.status = status ? (int)number(status, 255) : 0;
        s.ending = true;
    } else if (!strcmp(command, "quit"))
        host_end(0);
    else
        mistake("no such command");
    if (word()) mistake("too much on this line");
}

/* Read the next command, and give the rest of its line; null at the end of
 * the file. */
static const char *read_command(char **text)
{
    char *command;

    do {
        size_t length;

        if (!fgets(s.text, sizeof s.text, s.file)) return NULL;
        s.line++;
        length = strcspn(s.text, "\r\n");
        if (length == sizeof s.text - 1) mistake("the line is too long");
        s.text[length] = 0;
        command = s.text + strspn(s.text, " \t");
    } while (!*command || *command == '#');
    *text = command + strcspn(command, " \t");
    if (**text) *(*text)++ = 0;
    *text += strspn(*text, " \t");
    return command;
}

static void begin_command(void)
{
    char *text;
    const char *command = read_command(&text);

    if (!command) {
        s.done = true;
        if (!host_has_window()) host_end(0);
        return;
    }
    s.resume = machine_time();
    s.step = s.step_count = 0;
    host_pointer(&s.x, &s.y, &s.buttons);
    if (!obey_text(command, text)) {
        s.rest = text;
        obey(command);
    }
    fflush(stdout);
}

/* ---- What main.c calls ---- */

bool script_open(const char *path)
{
    s.path = path;
    s.file = strcmp(path, "-") ? fopen(path, "r") : stdin;
    if (!s.file) perror(path);
    return s.file != NULL;
}

static void sample(void)
{
    static uint32_t last;

    if (last == clock_ticks) return;
    last = clock_ticks;
    fprintf(s.samples, "%" PRIu64 " %u %d %d %u %u %d %u %u", machine_time() / 1000000,
            (unsigned)clock_ticks, (int)clock_ui_ticks, (int)clock_game_ticks,
            (unsigned)dos_rand_state(), (unsigned)random_generator_state, view_origin,
            (unsigned)dos_passes, (unsigned)(dos_cycles - dos_pass_cycles));
    if (host_real_clock()) fprintf(s.samples, " %" PRIu64, host_clock_now(NULL) / 1000000);
    putc('\n', s.samples);
}

void script_poll(void)
{
    uint64_t now = machine_time();

    if (s.samples) sample();

    for (;;) {
        for (; s.step < s.step_count && s.steps[s.step].time <= now; s.step++) {
            const Step *due = &s.steps[s.step];

            if (due->mouse)
                host_mouse(due->x, due->y, due->buttons);
            else
                host_key(due->code);
        }
        if (s.done || s.step < s.step_count || now < s.resume) return;
        if (s.ending) {
            fprintf(stderr, "%s:%u: the program did not end\n", s.path, s.line);
            host_end(3);
        }
        if (s.ticking && (int32_t)(clock_ticks - s.tick) < 0) return;
        s.ticking = false;
        if (s.fact[0]) {
            int32_t value = 0;

            host_facts->value(s.fact, &value);
            if (value != s.wanted && !(s.at_least && value > s.wanted)) {
                if (now < s.limit) return;
                fprintf(stderr, "%s:%u: %s is %d, not %d, in the time given\n", s.path, s.line, s.fact, (int)value,
                        (int)s.wanted);
                host_end(3);
            }
            s.fact[0] = 0;
        }
        begin_command();
    }
}

static void console_line(void)
{
    printf("console ");
    for (size_t i = 0; i < s.console_used; i++) {
        unsigned char c = (unsigned char)s.console[i];

        if (c >= ' ' && c < 0x7f && c != '\\')
            putchar(c);
        else
            printf("\\x%02X", c);
    }
    putchar('\n');
    fflush(stdout);
    s.console_used = 0;
}

void script_console(const char *text, uint32_t count)
{
    for (; count; count--, text++) {
        if (*text == '\n' || s.console_used == sizeof s.console) console_line();
        if (*text != '\n' && *text != '\r') s.console[s.console_used++] = *text;
    }
}

/* The program may end by the key of the command in work, before exit has
 * been read. */
static bool exit_follows(void)
{
    char *text;
    const char *command;

    if (s.ending) return true;
    command = read_command(&text);
    if (!command) return true;
    if (strcmp(command, "exit")) return false;
    s.rest = text;
    obey(command);
    return true;
}

int script_end(int status)
{
    if (s.console_used) console_line();
    printf("exit %d at ", status);
    print_time(machine_time());
    putchar('\n');
    fflush(stdout);
    if (s.done) return status;
    if (!exit_follows()) {
        fprintf(stderr, "%s:%u: the program ended before the script\n", s.path,
                s.line);
        return 3;
    }
    if (status != s.status) {
        fprintf(stderr, "%s:%u: the program had to end with status %d\n",
                s.path, s.line, s.status);
        return 3;
    }
    return 0;
}
