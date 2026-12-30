/* The PC that the recovered program expects: clock and IRQ 0, VGA, ports
 * and the input queue. machine.h describes the interface; docs/classic.md
 * says how time passes.
 *
 * run() is the only place where time passes: it does what is due up to a
 * moment, in the order of time. host_service, machine_advance and the
 * retrace port only decide how far to go. */
#include "machine.h"
#include "host_clock.h"
#include "../cost.h"
#include <stdio.h>
#include <string.h>

#define SECOND 1000000000u

/* The interval timer counts at 14.31818 MHz / 12. */
#define PIT_HZ 1193182u
#define PIT_WHOLE 65536u
#define BIOS_PERIOD 54925u /* microseconds; divisor 0 (audiodrv.asm) */

/* driver_initialize [1B3C:0395] asks for 60 Hz: timer_set_frequency gives
 * 1000000 / 60 = 16666 microseconds, timer_set_tick [258B:06DC] the divisor
 * 16666 * 10000 / 8380 = 19887, that is 59.998 Hz. */
#ifndef CLOCK_PERIOD
#define CLOCK_PERIOD 16666u
#endif
#define CLOCK_DIVISOR 19887u

/* Mode 13h: 449 lines of 800 dots at 25.175 MHz, 70.086 Hz. The retrace bit
 * is set in lines 412 and 413. */
#define FRAME_NS 14268123u
#define RETRACE_START 13092354u
#define RETRACE_END 13155909u

#define PORT_NS 1000u      /* one read of the retrace port */
#define EARLY_NS 1000000u  /* ahead of the host by more: sleep */
#define LATE_NS 250000000u /* behind it by more: drop the rest */

#define DISPLAY_MODE 0x13
#define TEXT_MODE 3

#define VIDEO_BYTES 0x10000u /* A000h */
#define TEXT_BYTES 0x8000u   /* B800h */
#define BIOS_BYTES 0x100u    /* 40h */

/* BIOS variables of the keyboard, offsets in segment 40h. */
#define SHIFT_STATE 0x17
#define KEYS_HELD 0x18
#define KEYBOARD_STATE 0x96
#define AFTER_E0 0x02
#define AFTER_E1 0x01
#define ENHANCED 0x10

/* An event of the input queue. */
typedef struct {
    uint64_t time;
    int16_t x, y;
    uint16_t buttons;
    uint8_t code;
    bool mouse;
    bool move; /* the buttons are those of the mouse event before */
} Event;

#define EVENTS 256
#define REPORTS 32

static struct {
    MachineConfig config;
    uint64_t now;
    uint64_t base; /* the host's time at machine time 0 */
    bool running;  /* inside run() */

    /* The interval timer. */
    void (*irq0)(void);
    uint64_t pit_start, irq_next;
    uint64_t irq_count; /* since pit_start */
    uint64_t irqs;      /* since the start */
    uint32_t divisor;   /* 1 to 65536 */
    uint32_t period;    /* microseconds, as audiodrv.asm counts */
    uint32_t elapsed;   /* of the slot of clock_advance */
    uint8_t pit_low;
    bool pit_second; /* the high byte comes next */

    uint64_t retrace_next, poll_next;
    uint64_t due; /* due_again() */

    /* The VGA. */
    uint8_t dac[768], dac_buffer[3];
    uint8_t dac_write, dac_read, dac_write_part, dac_read_part, dac_state;
    uint8_t crtc_index;
    uint16_t start_wanted, start; /* in units of 4 bytes */
    uint8_t mode;
    uint32_t retraces;

    uint32_t cycles_paid; /* of dos_cycles */
    uint64_t bit_since, bit_change; /* input_status: the bit holds from the one moment to the other */
    uint8_t bit;

    /* Keyboard and mouse. */
    Event events[EVENTS];
    unsigned event_first, event_count;
    uint8_t scancode, control;
    bool extended; /* the scan code before was E0h */
    int left, top, right, bottom;
    uint16_t buttons; /* of the mouse event queued last */

    uint32_t reported[REPORTS];
    unsigned reports;
} m;

/* The replacement of what a machine does for itself when it is switched on;
 * also lets a program run that never calls machine_init. The start stands in
 * a function of its own: ready() is part of what the program calls millions
 * of times, and with -fsanitize=address each call of a function that has a
 * variable with an address costs as much as all else in it. */
__attribute__((noinline)) static void start(void)
{
    MachineConfig config = machine_defaults();

    machine_init(&config);
}

static void ready(void)
{
    if (!m.config.now) start();
}

/* Until m.due nothing falls due, and time may go on by adding to m.now: the
 * earliest of the moments that run() looks at, or 0 while time cannot go on
 * so (inside run(), with the real clock, before machine_init). To be called
 * whenever one of them has changed. The program asks for the time some two
 * million times a second of the machine while it waits: that is most of what
 * a script without a window costs. */
static void due_again(void)
{
    uint64_t due = m.irq_next;

    if (m.retrace_next < due) due = m.retrace_next;
    if (m.event_count && m.events[m.event_first].time < due)
        due = m.events[m.event_first].time;
    if (m.config.poll && m.poll_next < due) due = m.poll_next;
    m.due = m.running || !m.config.virtual_clock ? 0 : due;
}

/* ---- IRQ 0 ---- */

/* The moment of interrupt n after the timer was set. */
static uint64_t irq_time(uint64_t n)
{
    uint64_t counts = n * m.divisor;

    return m.pit_start + counts / PIT_HZ * SECOND +
           counts % PIT_HZ * SECOND / PIT_HZ;
}

/* Port 43h restarts the counter, so the first interrupt comes a whole
 * period later. The callers in audiodrv.asm clear the elapsed time of
 * their slots with each change (timer_recompute [258B:0750]). The period is
 * the one that timer_set_tick turned into this divisor. */
static void pit_program(uint32_t divisor)
{
    m.divisor = divisor ? divisor : PIT_WHOLE;
    m.period = divisor ? (divisor * 8380u + 9999u) / 10000u : BIOS_PERIOD;
    m.elapsed = 0;
    m.pit_start = m.now;
    m.irq_count = 0;
    m.irq_next = irq_time(1);
    due_again();
}

/* What timer_irq [258B:0519] does for the slot of clock_advance: add the
 * period of the interrupt, and call when the slot's own is over. When a
 * sound driver has set a higher rate, the ticks come after unequal numbers
 * of interrupts. */
static void clock_slot(void)
{
    m.elapsed += m.period;
    if (m.elapsed >= CLOCK_PERIOD) {
        m.elapsed -= CLOCK_PERIOD;
        dos_timer_tick();
    }
}

/* A handler that runs late does not see more than its own period. */
uint32_t dos_timer_counts(void)
{
    uint64_t since, counts;

    ready();
    since = irq_time(m.irq_count);
    since = m.now > since ? m.now - since : 0;
    counts = since / SECOND * PIT_HZ + since % SECOND * PIT_HZ / SECOND;
    return counts < m.divisor ? (uint32_t)counts : m.divisor - 1;
}

void machine_set_irq0(void (*handler)(void))
{
    ready();
    m.irq0 = handler ? handler : clock_slot;
}

/* ---- Input ---- */

static int limit(int value, int low, int high)
{
    return value < low ? low : value > high ? high : value;
}

/* A move takes the place of the move before it. A change of the buttons
 * keeps its own place on the screen. */
static bool queue(const Event *event)
{
    if (event->move && m.event_count) {
        Event *last = &m.events[(m.event_first + m.event_count - 1) % EVENTS];

        if (last->move && last->time == event->time) {
            *last = *event;
            return true;
        }
    }
    if (m.event_count == EVENTS) return false;
    m.events[(m.event_first + m.event_count++) % EVENTS] = *event;
    if (event->mouse) m.buttons = event->buttons;
    due_again();
    return true;
}

bool machine_key_at(uint64_t time, uint8_t scancode)
{
    ready();
    return queue(&(Event){.time = time, .code = scancode});
}

bool machine_mouse_at(uint64_t time, int x, int y, unsigned buttons)
{
    ready();
    return queue(&(Event){.time = time,
                          .mouse = true,
                          .move = (uint16_t)buttons == m.buttons,
                          .x = (int16_t)limit(x, 0, MACHINE_WIDTH - 1),
                          .y = (int16_t)limit(y, 0, MACHINE_HEIGHT - 1),
                          .buttons = (uint16_t)buttons});
}

bool machine_key(uint8_t scancode)
{
    return machine_key_at(0, scancode);
}

bool machine_mouse(int x, int y, unsigned buttons)
{
    return machine_mouse_at(0, x, y, buttons);
}

static void bios_bit(int at, uint8_t bit, bool on)
{
    dos_bios_data[at] =
        (uint8_t)(on ? dos_bios_data[at] | bit : dos_bios_data[at] & ~bit);
}

/* A lock key: it turns when it goes down, not while it repeats. */
static void bios_lock(uint8_t state, uint8_t held, bool down)
{
    if (down && !(dos_bios_data[KEYS_HELD] & held))
        dos_bios_data[SHIFT_STATE] ^= state;
    bios_bit(KEYS_HELD, held, down);
}

/* The part of the BIOS handler of INT 9 that the program can see, written
 * from its documentation. The program passes the lock, Shift, Ctrl and Alt
 * keys on to the BIOS in every case (input_filtered_keys [2814:0262]), and
 * other keys change nothing here. The prefix E0h is remembered apart,
 * because the handler of the program clears its bit in 96h when it keeps a
 * key for itself. */
static void bios_keyboard(uint8_t code)
{
    bool down = !(code & 0x80), extended = m.extended;
    uint8_t *shift = &dos_bios_data[SHIFT_STATE];
    uint8_t *held = &dos_bios_data[KEYS_HELD];
    uint8_t *state = &dos_bios_data[KEYBOARD_STATE];

    m.extended = code == 0xe0;
    bios_bit(KEYBOARD_STATE, AFTER_E0, m.extended);
    if (m.extended) return;
    if (code == 0xe1) {
        *state |= AFTER_E1;
        return;
    }
    if (*state & AFTER_E1) { /* Pause: E1 1D 45, E1 9D C5 */
        if ((code & 0x7f) != 0x1d) *state &= (uint8_t)~AFTER_E1;
        return;
    }
    switch (code & 0x7f) {
    case 0x2a: /* behind E0h the keyboard adds these two by itself */
        if (!extended) bios_bit(SHIFT_STATE, 0x02, down);
        break;
    case 0x36:
        if (!extended) bios_bit(SHIFT_STATE, 0x01, down);
        break;
    case 0x1d:
        if (extended)
            bios_bit(KEYBOARD_STATE, 0x04, down);
        else
            bios_bit(KEYS_HELD, 0x01, down);
        bios_bit(SHIFT_STATE, 0x04, (*held & 0x01) || (*state & 0x04));
        break;
    case 0x38:
        if (extended)
            bios_bit(KEYBOARD_STATE, 0x08, down);
        else
            bios_bit(KEYS_HELD, 0x02, down);
        bios_bit(SHIFT_STATE, 0x08, (*held & 0x02) || (*state & 0x08));
        break;
    case 0x3a: bios_lock(0x40, 0x40, down); break;
    case 0x45: /* with Ctrl it is the Pause key of the older keyboard */
        if (!(*shift & 0x04)) bios_lock(0x20, 0x20, down);
        break;
    }
}

static void deliver(void)
{
    Event event = m.events[m.event_first];

    m.event_first = (m.event_first + 1) % EVENTS;
    m.event_count--;
    if (event.mouse)
        dos_mouse_event((int16_t)limit(event.x, m.left, m.right),
                        (int16_t)limit(event.y, m.top, m.bottom),
                        event.buttons);
    else {
        m.scancode = event.code;
        dos_keyboard_scancode(event.code);
        bios_keyboard(event.code);
    }
}

void machine_mouse_position(int x, int y)
{
    ready();
    if (m.config.pointer)
        m.config.pointer(m.config.context, limit(x, m.left, m.right),
                         limit(y, m.top, m.bottom));
}

void machine_mouse_limits(int left, int top, int right, int bottom)
{
    ready();
    m.left = limit(left, 0, MACHINE_WIDTH - 1);
    m.top = limit(top, 0, MACHINE_HEIGHT - 1);
    m.right = limit(right, m.left, MACHINE_WIDTH - 1);
    m.bottom = limit(bottom, m.top, MACHINE_HEIGHT - 1);
}

/* ---- The display ---- */

void machine_frame(MachineFrame *frame)
{
    ready();
    if (m.mode == DISPLAY_MODE) {
        /* The 64 KB of the page go round: the part up to its end, then the
         * rest from its beginning. */
        unsigned from = (m.start * 4u) & 0xffff;
        unsigned first = 0x10000 - from < MACHINE_PIXELS ? 0x10000 - from : MACHINE_PIXELS;

        memcpy(frame->pixels, dos_video_memory + from, first);
        memcpy(frame->pixels + first, dos_video_memory, MACHINE_PIXELS - first);
    } else
        memset(frame->pixels, 0, sizeof frame->pixels);
    memcpy(frame->dac, m.dac, sizeof frame->dac);
    for (int i = 0; i < 768; i++)
        frame->rgb[i] = (uint8_t)(m.dac[i] << 2 | m.dac[i] >> 4);
    frame->mode = m.mode;
    frame->number = m.retraces;
}

bool machine_write_ppm(const MachineFrame *frame, const char *path)
{
    static uint8_t text[32 + 3 * MACHINE_PIXELS];
    FILE *file = fopen(path, "wb");
    size_t size;
    bool good;

    if (!file) return false;
    size = (size_t)snprintf((char *)text, 32, "P6\n%d %d\n255\n", MACHINE_WIDTH, MACHINE_HEIGHT);
    for (int i = 0; i < MACHINE_PIXELS; i++, size += 3)
        memcpy(text + size, frame->rgb + 3 * frame->pixels[i], 3);
    good = fwrite(text, 1, size, file) == size;
    return fclose(file) == 0 && good;
}

/* The start address counts from here on. */
static void retrace(bool show)
{
    m.start = m.start_wanted;
    m.retraces++;
    if (show && m.config.present) {
        static MachineFrame frame;

        machine_frame(&frame);
        m.config.present(m.config.context, &frame);
    }
}

/* The text screen gets spaces, grey on black. */
static void screen_clear(void)
{
    memset(dos_video_memory, 0, VIDEO_BYTES);
    for (unsigned i = 0; i < TEXT_BYTES; i += 2) {
        dos_text_memory[i] = ' ';
        dos_text_memory[i + 1] = 7;
    }
}

uint16_t dos_bios_video(uint16_t ax)
{
    ready();
    switch (ax >> 8) {
    case 0x00:
        m.mode = ax & 0x7f;
        dos_bios_data[0x49] = m.mode;
        if (!(ax & 0x80)) screen_clear();
        /* The colours of the BIOS are not known here: black. */
        memset(m.dac, 0, sizeof m.dac);
        m.start = m.start_wanted = 0;
        break;
    case 0x0f: return (uint16_t)((m.mode == DISPLAY_MODE ? 40 : 80) << 8 | m.mode);
    default: fprintf(stderr, "machine: INT 10h, AX=%04Xh is not modelled\n", ax);
    }
    return ax;
}

/* ---- The passage of time ---- */

#ifdef MACHINE_MANUAL
void pin_service(void *caller);
#endif

/* Do what is due up to the moment `end`. */
static void run(uint64_t end)
{
    if (m.running) return;
    m.running = true;
    m.due = 0;
    for (;;) {
        enum { IRQ, RETRACE, INPUT, POLL } what = IRQ;
        uint64_t next = m.irq_next;
#ifdef MACHINE_MANUAL
        next = UINT64_MAX;
#endif

        if (m.retrace_next < next) what = RETRACE, next = m.retrace_next;
        if (m.event_count && m.events[m.event_first].time < next)
            what = INPUT, next = m.events[m.event_first].time;
        if (m.config.poll && m.poll_next < next) what = POLL, next = m.poll_next;
        if (next > end) break;
        if (next > m.now) m.now = next;
        switch (what) {
        case IRQ:
            /* The handler may set the timer anew: count first. */
            m.irqs++;
            m.irq_next = irq_time(++m.irq_count + 1);
            m.irq0();
            break;
        case RETRACE:
            m.retrace_next += FRAME_NS;
            retrace(m.retrace_next > end);
            break;
        case INPUT: deliver(); break;
        case POLL:
            m.poll_next += m.config.poll_ns;
            if (!m.config.virtual_clock && m.poll_next <= end)
                m.poll_next = end + 1;
            m.config.poll(m.config.context);
            break;
        }
    }
    if (end > m.now) m.now = end;
    m.running = false;
    due_again();
}

/* The moment to go to when the program asks for `end`: with the real clock
 * sleep when that is early, and the present when it is late, but not beyond
 * `most`. */
static uint64_t pace(uint64_t end, uint64_t most)
{
    uint64_t host;

    if (m.config.virtual_clock) return end;
    host = m.config.now(m.config.context) - m.base;
    if (host <= end) {
        if (end - host > EARLY_NS)
            m.config.sleep(m.config.context, end - host);
        return end;
    }
    if (host - end > LATE_NS) {
        m.base += host - end - LATE_NS;
        host = end + LATE_NS;
    }
    if (host > most) host = most;
    return host > end ? host : end;
}

uint64_t machine_time(void)
{
    ready();
    return m.now;
}

uint32_t dos_cycles, dos_passes, dos_pass_cycles;

#ifdef COST_OFF /* for scroll_check.py: only the passes cost time */
#define dos_cycles dos_pass_cycles
#endif

/* The time of the work since the last call (cost.h). */
static uint64_t worked(void)
{
    uint32_t cycles = dos_cycles - m.cycles_paid;

    m.cycles_paid = dos_cycles;
#ifdef MACHINE_MANUAL
    return 0;
#endif
    if (!cycles) return 0; /* as nearly always: a division less */
    return (uint64_t)cycles * 1000000u / m.config.cycles;
}

void machine_advance(uint64_t ns)
{
    uint64_t end;

    ready();
    if (m.running) return;
    end = m.now + worked() + ns;
#ifndef MACHINE_MANUAL
    if (end < m.due) {
        m.now = end;
        return;
    }
#endif
    run(pace(end, UINT64_MAX));
}

void host_service(void)
{
#ifndef MACHINE_MANUAL
    /* As nearly always: no work was charged and nothing falls due. Then
     * machine_advance does no more than this. */
    if (dos_cycles == m.cycles_paid && m.now + m.config.call_ns < m.due) {
        m.now += m.config.call_ns;
        return;
    }
#endif
    ready();
#ifdef MACHINE_MANUAL
    pin_service(__builtin_return_address(0));
    machine_advance(50000);
#else
    machine_advance(m.config.call_ns);
#endif
}

void machine_run_irqs(unsigned n)
{
    uint64_t goal;

    ready();
    if (!m.running) run(pace(m.now + worked(), m.irq_next));
    goal = m.irqs + n;
#ifdef MACHINE_MANUAL
    while (m.irqs < goal && !m.running) pin_service(__builtin_return_address(0));
#endif
    while (m.irqs < goal && !m.running)
        run(pace(m.irq_next, m.irq_next));
}

#ifdef MACHINE_MANUAL
/* For tests/native/dos/pin.c: the interrupts come from a recording. */
void machine_irq_now(void)
{
    m.running = true;
    m.irqs++;
    m.irq0();
    m.running = false;
}

void machine_mouse_now(int x, int y, unsigned buttons)
{
    m.running = true;
    dos_mouse_event((int16_t)x, (int16_t)y, buttons);
    m.running = false;
}

void machine_key_now(uint8_t code)
{
    m.running = true;
    m.scancode = code;
    dos_keyboard_scancode(code);
    bios_keyboard(code);
    m.running = false;
}
#endif

/* ---- Ports ---- */

static void unknown(uint16_t port, bool out, uint8_t value)
{
    uint32_t key = (uint32_t)out << 16 | port;

    for (unsigned i = 0; i < m.reports; i++)
        if (m.reported[i] == key) return;
    if (m.reports == REPORTS) return;
    m.reported[m.reports++] = key;
    if (out)
        fprintf(stderr, "machine: OUT %Xh, %02Xh is not modelled\n", port, value);
    else
        fprintf(stderr, "machine: IN from %Xh is not modelled\n", port);
}

unsigned machine_unknown_ports(void)
{
    return m.reports;
}

/* The retrace bit at a moment, and the next moment it changes. */
static uint8_t retrace_state(uint64_t time, uint64_t *change)
{
    uint64_t frame = time - time % FRAME_NS;
    uint64_t phase = time - frame;

    *change = frame + (phase < RETRACE_START ? RETRACE_START
                       : phase < RETRACE_END ? RETRACE_END
                                             : FRAME_NS + RETRACE_START);
    return phase >= RETRACE_START && phase < RETRACE_END ? 8 : 0;
}

/* Only bit 3 is given. A host that is late does not make the clock jump over
 * a change of the bit, which lasts 64 microseconds: a loop on it sees each
 * one. In a handler time goes on without the work that falls due. */
__attribute__((noinline)) static uint8_t input_status_late(void)
{
    uint64_t change;

    retrace_state(m.now, &change);
    if (m.running)
        m.now += PORT_NS;
    else
        run(pace(m.now + worked() + PORT_NS, change));
    m.bit = retrace_state(m.now, &change);
    m.bit_since = m.now;
    m.bit_change = change;
    return m.bit;
}

static uint8_t input_status(void)
{
#ifdef MACHINE_MANUAL
    /* A wait for the retrace takes no time of its own. */
    static bool on;

    if ((on = !on)) return 0;
    m.now = m.now - m.now % FRAME_NS + FRAME_NS + RETRACE_START;
    run(m.now);
    return 8;
#endif
    /* A loop that waits for the bit reads the port some thousand times a
     * frame. While no work was charged, nothing falls due before the end of
     * this read and the bit does not change before it, the read does what
     * input_status_late does, without its two divisions: the time goes on by
     * PORT_NS and the bit is the one of the last read. */
    if (dos_cycles == m.cycles_paid) {
        uint64_t end = m.now + PORT_NS;

        if (m.now >= m.bit_since && end < m.bit_change && end < m.due) {
            m.now = end;
            return m.bit;
        }
    }
    return input_status_late();
}

uint8_t dos_inportb(uint16_t port)
{
    uint8_t value;

    ready();
    switch (port) {
    case 0x60: return m.scancode;
    case 0x61: return m.control;
    case 0x3c7: return m.dac_state;
    case 0x3c8: return m.dac_write;
    case 0x3c9:
        value = m.dac[3 * m.dac_read + m.dac_read_part];
        if (++m.dac_read_part == 3) m.dac_read_part = 0, m.dac_read++;
        return value;
    case 0x3d4: return m.crtc_index;
    case 0x3da: return input_status();
    }
    unknown(port, false, 0);
    return 0xff;
}

void dos_outportb(uint16_t port, uint8_t value)
{
    ready();
    switch (port) {
    case 0x20: /* end of interrupt */
        if (value != 0x20) break;
        return;
    case 0x43: /* channel 0, two bytes, mode 3 */
        if (value != 0x36) break;
        m.pit_second = false;
        return;
    case 0x40:
        if (!m.pit_second)
            m.pit_low = value;
        else
            pit_program((uint32_t)value << 8 | m.pit_low);
        m.pit_second = !m.pit_second;
        return;
    case 0x61: m.control = value; return;
    case 0x3b4: /* the cursor of a monochrome adapter */
    case 0x3b5: return;
    case 0x3c7:
        m.dac_read = value;
        m.dac_read_part = 0;
        m.dac_state = 3;
        return;
    case 0x3c8:
        m.dac_write = value;
        m.dac_write_part = 0;
        m.dac_state = 0;
        return;
    case 0x3c9: /* a colour changes with its third byte */
        m.dac_buffer[m.dac_write_part++] = value & 63;
        if (m.dac_write_part == 3) {
            memcpy(m.dac + 3 * m.dac_write, m.dac_buffer, 3);
            m.dac_write_part = 0;
            m.dac_write++;
        }
        return;
    case 0x3d4: m.crtc_index = value; return;
    case 0x3d5:
        if (m.crtc_index == 0x0c)
            m.start_wanted = (uint16_t)(value << 8 | (m.start_wanted & 0xff));
        else if (m.crtc_index == 0x0d)
            m.start_wanted = (uint16_t)((m.start_wanted & 0xff00) | value);
        else
            break;
        return;
    }
    unknown(port, true, value);
}

/* ---- Start ---- */

MachineConfig machine_defaults(void)
{
    return (MachineConfig){.cycles = 20000,
                           .call_ns = 500,
                           .poll_ns = 4000000,
                           .now = host_clock_now,
                           .sleep = host_clock_sleep};
}

void machine_init(const MachineConfig *config)
{
    memset(&m, 0, sizeof m);
    m.config = *config;
    if (!m.config.now) m.config.now = host_clock_now;
    if (!m.config.cycles) m.config.cycles = machine_defaults().cycles;
    if (!m.config.sleep) m.config.sleep = host_clock_sleep;
    if (!m.config.poll_ns) m.config.poll_ns = 1;
    if (!m.config.virtual_clock) m.base = m.config.now(m.config.context);
    m.irq0 = clock_slot;
    pit_program(CLOCK_DIVISOR);
    m.retrace_next = RETRACE_START;
    m.mode = TEXT_MODE;
    m.right = MACHINE_WIDTH - 1;
    m.bottom = MACHINE_HEIGHT - 1;
    screen_clear();
    memset(dos_bios_data, 0, BIOS_BYTES);
    dos_bios_data[0x49] = TEXT_MODE;
    dos_bios_data[0x63] = 0xd4;
    dos_bios_data[0x64] = 0x03;
    dos_bios_data[KEYBOARD_STATE] = ENHANCED;
    due_again();
}
