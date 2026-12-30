/* Tests of the machine layer on its own: clock, retrace, DAC, start address,
 * input, ports, both clocks. The input package is replaced by handlers that
 * write down what they get. machine_check.py builds and runs this.
 *
 *   machine_test [picture.ppm]
 */
#include "../../../src/native/dos/machine/machine.h"
#include "../../../src/native/dos/machine/host_clock.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FRAME 14268123u
#define MS 1000000u

uint8_t dos_memory[0x110000]; /* farptr.c in the program */
extern uint32_t clock_ticks;
extern int32_t clock_countdown, clock_ui_ticks;
extern uint16_t clock_flags;
void retrace_wait(int16_t status);
int16_t retrace_read(void);

static int failures, checks;

#define CHECK(condition)                                                  \
    do {                                                                  \
        checks++;                                                         \
        if (!(condition)) {                                               \
            failures++;                                                   \
            printf("FAILED line %d: %s\n", __LINE__, #condition);         \
        }                                                                 \
    } while (0)

/* What the handlers and callbacks saw. */
static char events[4096];
static unsigned polls, presents, inner;
static MachineFrame shown;

static void note(const char *text)
{
    if (strlen(events) + strlen(text) < sizeof events) strcat(events, text);
}

void dos_keyboard_scancode(uint8_t code)
{
    char text[64];
    uint64_t before = machine_time();

    /* Calls from inside a handler are ignored. */
    host_service();
    machine_advance(MS);
    machine_run_irqs(1);
    if (machine_time() == before) inner++;
    snprintf(text, sizeof text, "K%02X/%02X@%llu ", code, dos_inportb(0x60),
             (unsigned long long)(before / MS));
    note(text);
}

void dos_mouse_event(int16_t x, int16_t y, uint16_t buttons)
{
    char text[64];

    snprintf(text, sizeof text, "M%d,%d,%u ", x, y, buttons);
    note(text);
}

static void poll(void *context)
{
    polls++;
    if (context) machine_key(0x1e);
}

static void present(void *context, const MachineFrame *frame)
{
    (void)context;
    presents++;
    shown = *frame;
}

static void start(MachineConfig config)
{
    machine_init(&config);
    clock_ticks = 0;
    clock_countdown = 0;
    clock_ui_ticks = 0;
    clock_flags = 0;
    events[0] = 0;
    polls = presents = inner = 0;
}

static MachineConfig virtual(uint32_t call_ns)
{
    MachineConfig config = machine_defaults();

    config.virtual_clock = true;
    config.call_ns = call_ns;
    return config;
}

static void test_ticks(void)
{
    uint64_t one = 19887ull * 1000000000 / 1193182;

    /* The machine keeps to its own parts of the memory. */
    memset(dos_memory, 0xa5, sizeof dos_memory);
    start(virtual(0));
    CHECK(dos_memory[0x3ff] == 0xa5 && dos_memory[0x400] == 0);
    CHECK(dos_memory[0x4ff] == 0 && dos_memory[0x500] == 0xa5);
    CHECK(dos_memory[0x9ffff] == 0xa5 && dos_memory[0xa0000] == 0);
    CHECK(dos_memory[0xaffff] == 0 && dos_memory[0xb0000] == 0xa5);
    CHECK(dos_memory[0xb7fff] == 0xa5 && dos_memory[0xb8000] == ' ');
    CHECK(dos_memory[0xbffff] == 7 && dos_memory[0xc0000] == 0xa5);
    host_service();
    CHECK(machine_time() == 0 && clock_ticks == 0);
    machine_advance(one - 1);
    CHECK(clock_ticks == 0);
    machine_advance(1);
    CHECK(clock_ticks == 1);
    machine_run_irqs(9);
    CHECK(clock_ticks == 10);
    /* No error adds up: an hour in one move, and in steps of 1 ms. */
    machine_advance(3600ull * 1000000000 - machine_time());
    CHECK(clock_ticks == 3600ull * 1193182 / 19887);
    start(virtual(MS));
    for (int i = 0; i < 60000; i++)
        host_service();
    CHECK(clock_ticks == 60ull * 1193182 / 19887);

    /* The flags and the countdown, and a wait as the program writes it. */
    start(virtual(30000));
    clock_flags = 1;
    clock_countdown = 15;
    while (host_service(), clock_countdown)
        ;
    CHECK(clock_ticks == 15 && clock_ui_ticks == 15);

    /* A sound driver at 72 Hz: 1000 interrupts give 833 ticks. */
    start(virtual(0));
    dos_outportb(0x43, 0x36);
    dos_outportb(0x40, 16572 & 255);
    dos_outportb(0x40, 16572 >> 8);
    machine_run_irqs(1000);
    CHECK(clock_ticks == 1000 * 13888 / 16666);
    CHECK(machine_time() == 1000ull * 16572 * 1000000000 / 1193182);
    CHECK(dos_timer_counts() <= 1);
    machine_advance(5000000); /* 5 ms are 5965.9 counts */
    CHECK(dos_timer_counts() >= 5965 && dos_timer_counts() <= 5966);
    machine_run_irqs(1);
    CHECK(dos_timer_counts() <= 1);
    CHECK(machine_unknown_ports() == 0);
}

static unsigned own_irqs;

static void own_irq0(void)
{
    own_irqs++;
    dos_outportb(0x20, 0x20);
}

static void test_irq0(void)
{
    start(virtual(0));
    machine_set_irq0(own_irq0);
    machine_run_irqs(5);
    CHECK(own_irqs == 5 && clock_ticks == 0);
    machine_set_irq0(NULL);
    machine_run_irqs(5);
    CHECK(own_irqs == 5 && clock_ticks == 5);
}

static void test_retrace(void)
{
    uint64_t first, second, end;
    unsigned set = 0, all = 0;

    start(virtual(0));
    retrace_wait(1);
    first = machine_time();
    CHECK(retrace_read() == 8);
    retrace_wait(0);
    end = machine_time();
    CHECK(end - first > 60000 && end - first < 68000);
    CHECK(retrace_read() == 0);
    retrace_wait(1);
    second = machine_time();
    CHECK(second - first > FRAME - 2000 && second - first < FRAME + 2000);
    for (int i = 0; i < 70; i++)
        retrace_wait(1);
    CHECK(machine_time() - second > 70ull * FRAME - 2000 &&
          machine_time() - second < 70ull * FRAME + 2000);
    /* 70 frames are about a second; the ticks went on meanwhile. */
    CHECK(clock_ticks == machine_time() * 1193182 / 19887 / 1000000000);
    /* As retrace_classify: the bit is clear most of the time. */
    clock_countdown = 15;
    while (clock_countdown) {
        all++;
        set += retrace_read() != 0;
    }
    CHECK(set > 0 && set * 100 < all);
}

static void color(uint8_t index, uint8_t red, uint8_t green, uint8_t blue)
{
    dos_outportb(0x3c8, index);
    dos_outportb(0x3c9, red);
    dos_outportb(0x3c9, green);
    dos_outportb(0x3c9, blue);
}

static void test_dac(void)
{
    static MachineFrame f;

    start(virtual(0));
    color(0, 1, 2, 3);
    /* The index goes on by itself and wraps; two bits are dropped. */
    dos_outportb(0x3c8, 254);
    for (int i = 0; i < 9; i++)
        dos_outportb(0x3c9, (uint8_t)(0xc0 | (i + 10)));
    machine_frame(&f);
    CHECK(!memcmp(f.dac + 762, "\12\13\14\15\16\17", 6));
    CHECK(!memcmp(f.dac, "\20\21\22", 3));
    CHECK(dos_inportb(0x3c8) == 1);
    /* Two bytes do not change a colour yet, and a new index drops them. */
    dos_outportb(0x3c8, 0);
    dos_outportb(0x3c9, 63);
    dos_outportb(0x3c9, 63);
    machine_frame(&f);
    CHECK(!memcmp(f.dac, "\20\21\22", 3));
    color(5, 63, 32, 0);
    machine_frame(&f);
    CHECK(!memcmp(f.dac, "\20\21\22", 3) && !memcmp(f.dac + 15, "\77\40\0", 3));
    CHECK(f.rgb[15] == 255 && f.rgb[16] == 130 && f.rgb[17] == 0);
    /* Reading, from an index of its own. */
    dos_outportb(0x3c7, 255);
    CHECK(dos_inportb(0x3c9) == 13 && dos_inportb(0x3c9) == 14);
    CHECK(dos_inportb(0x3c9) == 15 && dos_inportb(0x3c9) == 16);
    CHECK(dos_inportb(0x3c8) == 6);
}

static void set_start(unsigned address)
{
    dos_outportb(0x3d4, 0x0c);
    dos_outportb(0x3d5, (uint8_t)(address >> 8));
    dos_outportb(0x3d4, 0x0d);
    dos_outportb(0x3d5, (uint8_t)address);
}

static void test_display(const char *path)
{
    MachineConfig config = virtual(0);
    static MachineFrame f;
    char head[32];
    FILE *file;

    config.present = present;
    start(config);
    CHECK(dos_bios_video(0x0f00) == (80 << 8 | 3));
    dos_video_memory[0] = 7;
    machine_frame(&f);
    CHECK(f.mode == 3 && f.pixels[0] == 0);
    dos_bios_video(0x13);
    CHECK(dos_bios_video(0x0f00) == (40 << 8 | 0x13) && dos_video_memory[0] == 0);
    CHECK((dos_memory[0x463] | dos_memory[0x464] << 8) == 0x3d4);
    CHECK(dos_memory[0x449] == 0x13);

    for (int i = 0; i < 256; i++)
        color((uint8_t)i, (uint8_t)(i >> 2), (uint8_t)((i & 15) << 2), (uint8_t)(63 - (i >> 2)));
    for (int y = 0; y < 200; y++)
        for (int x = 0; x < 320; x++)
            dos_video_memory[y * 320 + x] = (uint8_t)(x / 20 + y / 13 * 16);

    /* One picture for each retrace, one for a long move of the clock. */
    machine_advance(FRAME);
    CHECK(presents == 1 && shown.number == 1);
    CHECK(!memcmp(shown.pixels, dos_video_memory, MACHINE_PIXELS));
    machine_advance(10 * FRAME);
    CHECK(presents == 2 && shown.number == 11);

    /* screen_shake: the address counts from the next retrace, for two. */
    retrace_wait(0);
    set_start(0x140);
    machine_frame(&f);
    CHECK(!memcmp(f.pixels, dos_video_memory, MACHINE_PIXELS));
    retrace_wait(0);
    CHECK(!memcmp(shown.pixels, dos_video_memory + 1280, MACHINE_PIXELS - 1280));
    CHECK(shown.pixels[MACHINE_PIXELS - 1] == 0);
    retrace_wait(0);
    CHECK(!memcmp(shown.pixels, dos_video_memory + 1280, 1280));
    set_start(0);
    retrace_wait(0);
    CHECK(!memcmp(shown.pixels, dos_video_memory, MACHINE_PIXELS));

    machine_frame(&f);
    CHECK(!machine_write_ppm(&f, "/nonexistent/picture.ppm"));
    CHECK(machine_write_ppm(&f, path));
    file = fopen(path, "rb");
    CHECK(file && fread(head, 1, 15, file) == 15 && !memcmp(head, "P6\n320 200\n255\n", 15));
    if (file) {
        long at = 15 + 3 * (100 * 320 + 77);
        uint8_t rgb[3];

        CHECK(!fseek(file, at, SEEK_SET) && fread(rgb, 1, 3, file) == 3);
        CHECK(!memcmp(rgb, f.rgb + 3 * dos_video_memory[100 * 320 + 77], 3));
        CHECK(!fseek(file, 0, SEEK_END) && ftell(file) == 15 + 192000);
        fclose(file);
    }
    CHECK(machine_unknown_ports() == 0);
}

static void test_input(void)
{
    MachineConfig config = virtual(MS);

    config.poll = poll;
    config.poll_ns = 4 * MS;
    start(config);
    machine_key(0xe0);
    machine_key(0x48);
    machine_mouse(10, 20, 0);
    machine_mouse(11, 21, 0);
    machine_mouse(11, 21, 1);
    machine_mouse(400, -5, 1);
    machine_key_at(5 * MS, 0xc8);
    CHECK(events[0] == 0);
    host_service();
    CHECK(!strcmp(events, "KE0/E0@0 K48/48@0 M11,21,0 M11,21,1 M319,0,1 "));
    CHECK(inner == 2 && polls == 1);
    for (int i = 0; i < 3; i++)
        host_service();
    CHECK(strstr(events, "KC8") == NULL && polls == 2);
    host_service();
    CHECK(strstr(events, "KC8/C8@5 ") != NULL);

    /* The limits hold when the event comes out. */
    events[0] = 0;
    machine_mouse(0, 199, 0);
    machine_mouse_limits(16, 40, 239, 100);
    host_service();
    CHECK(!strcmp(events, "M16,100,0 "));

    /* A full queue refuses. */
    start(virtual(0));
    for (int i = 0; i < 256; i++)
        CHECK(machine_key(0x1e));
    CHECK(!machine_key(0x1e) && !machine_mouse(1, 1, 0));
    host_service();
    CHECK(machine_key(0x1e));

    /* Keys queued by the poll itself come out. */
    config.context = &config;
    start(config);
    machine_advance(20 * MS);
    CHECK(polls == 6 && !strncmp(events, "K1E/1E@0 K1E/1E@4 ", 18));
}

/* The keyboard bytes of the BIOS after a series of scan codes. */
static bool bios_is(const char *codes, uint8_t shift, uint8_t held, uint8_t state)
{
    for (; *codes; codes++)
        machine_key((uint8_t)*codes);
    host_service();
    return dos_memory[0x417] == shift && dos_memory[0x418] == held &&
           dos_memory[0x496] == state;
}

static void test_bios(void)
{
    start(virtual(0));
    CHECK(bios_is("", 0, 0, 0x10));
    CHECK(bios_is("\x3a", 0x40, 0x40, 0x10)); /* Caps Lock, a repeat, up */
    CHECK(bios_is("\x3a\x3a", 0x40, 0x40, 0x10));
    CHECK(bios_is("\xba", 0x40, 0, 0x10));
    CHECK(bios_is("\x3a\xba", 0, 0, 0x10));
    CHECK(bios_is("\x45\xc5", 0x20, 0, 0x10));     /* Num Lock */
    CHECK(bios_is("\xe1\x1d", 0x20, 0, 0x11));     /* Pause is no Num Lock */
    CHECK(bios_is("\x45\xe1\x9d\xc5", 0x20, 0, 0x10));
    CHECK(bios_is("\x2a\x36", 0x23, 0, 0x10));     /* both Shift keys */
    CHECK(bios_is("\xaa\xb6", 0x20, 0, 0x10));
    CHECK(bios_is("\xe0", 0x20, 0, 0x12));
    dos_memory[0x496] &= 0xfd;                     /* as irq_swallow does */
    CHECK(bios_is("\x2a", 0x20, 0, 0x10));         /* no Shift behind E0h */
    CHECK(bios_is("\x1d", 0x24, 1, 0x10));         /* left, right Ctrl */
    CHECK(bios_is("\x45\xc5", 0x24, 1, 0x10));
    CHECK(bios_is("\xe0\x1d", 0x24, 1, 0x14));
    CHECK(bios_is("\x9d", 0x24, 0, 0x14));
    CHECK(bios_is("\xe0\x9d", 0x20, 0, 0x10));
    CHECK(bios_is("\x38\xe0\x38", 0x28, 2, 0x18)); /* left, right Alt */
    CHECK(bios_is("\xb8\xe0\xb8", 0x20, 0, 0x10));
    CHECK(bios_is("\x1e\x9e", 0x20, 0, 0x10));     /* A */
}

static void test_ports(void)
{
    start(virtual(0));
    dos_outportb(0x3b4, 14);
    dos_outportb(0x61, 0x80);
    CHECK(dos_inportb(0x61) == 0x80 && machine_unknown_ports() == 0);
    dos_outportb(0x388, 1);
    dos_outportb(0x388, 2);
    CHECK(machine_unknown_ports() == 1);
    CHECK(dos_inportb(0x388) == 0xff && machine_unknown_ports() == 2);
    dos_outportb(0x43, 0xb6);
    CHECK(machine_unknown_ports() == 3);
}

/* The same run twice: a program that polls, waits and gets input. */
static uint64_t scripted(void)
{
    uint64_t hash = 14695981039346656037u;

    start(virtual(30000));
    for (int i = 0; i < 20; i++)
        machine_key_at((uint64_t)i * 37 * MS, (uint8_t)i);
    for (int i = 0; i < 50; i++) {
        clock_countdown = i % 4;
        while (host_service(), clock_countdown)
            ;
        retrace_wait(0);
        hash = (hash ^ machine_time()) * 1099511628211u;
        hash = (hash ^ clock_ticks) * 1099511628211u;
        hash = (hash ^ strlen(events)) * 1099511628211u;
    }
    return hash;
}

/* A host whose time a test sets. */
static uint64_t fake_time, slept;
static unsigned naps;

static uint64_t fake_now(void *context)
{
    (void)context;
    return fake_time;
}

static void fake_sleep(void *context, uint64_t ns)
{
    (void)context;
    naps++;
    slept += ns;
    fake_time += ns;
}

static void test_real(void)
{
    MachineConfig config = machine_defaults();
    uint64_t begin, before;
    unsigned calls = 0;

    /* A host that needs no time for the program: the wait sleeps. */
    config.now = fake_now;
    config.sleep = fake_sleep;
    fake_time = 12345;
    start(config);
    clock_countdown = 60;
    while (host_service(), clock_countdown)
        calls++;
    CHECK(calls < 60ull * 16667000 / config.call_ns + 100 && naps > 900);
    CHECK(slept > 995ull * MS && slept < 1001ull * MS);
    CHECK(machine_time() - (fake_time - 12345) <= MS);

    /* A late host: up to a quarter of a second is made up, no more. */
    before = clock_ticks;
    fake_time += 100 * MS;
    host_service();
    CHECK(clock_ticks - before >= 5 && clock_ticks - before <= 7);
    before = machine_time();
    fake_time += 5000ull * MS;
    host_service();
    CHECK(machine_time() - before == 250ull * MS + config.call_ns);
    before = machine_time();
    host_service();
    CHECK(machine_time() - before == config.call_ns);

    /* A loop on the retrace bit sees each change, however slow the host. */
    retrace_wait(0);
    for (int i = 0; i < 20; i++) {
        fake_time += 30 * MS;
        CHECK(retrace_read() == (i & 1 ? 0 : 8));
    }
    retrace_wait(1);
    retrace_wait(0);

    /* The clock of this host. */
    start(machine_defaults());
    begin = host_clock_now(NULL);
    clock_countdown = 30;
    while (host_service(), clock_countdown)
        ;
    begin = host_clock_now(NULL) - begin;
    printf("half a second with the real clock: %.1f ms\n", (double)begin / MS);
    CHECK(begin > 495ull * MS && begin < 700ull * MS);
}

int main(int argc, char **argv)
{
    test_ticks();
    test_irq0();
    test_retrace();
    test_dac();
    test_display(argc > 1 ? argv[1] : "machine_test.ppm");
    test_input();
    test_bios();
    test_ports();
    CHECK(scripted() == scripted());
    test_real();
    printf("machine_test: %d checks, %d failed\n", checks, failures);
    return failures != 0;
}
