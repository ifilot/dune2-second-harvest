// A small interpreter of 8086 code for ALFX.DRV, the FM driver of the game. The
// driver itself is not here: its 6517 bytes come out of the player's SOUND.PAK
// and are read as instructions. Known are the instructions that the driver has
// (tests/native/dos/alfx_check.py compares with the same bytes under an
// emulator of a whole processor); any other ends the call with -1.
// Only three disjoint segments exist here. No host memory is addressable
// by DOS pointers and only the YM3812 address and data ports are wired.
#include "alfx.h"
#include <stddef.h>

enum { IMAGE = 0x1000, STACK = 0x3000, TOP = 0xff00 };
// The driver is two jumps, its data and its code. The calls start where the
// jumps lead: the jumps can be written to, like the data, and the code cannot.
enum { CODE = 0x6bd, COMMAND = 0x18d3, TIMER = 0xb4e };

static uint8_t *location(Alfx *d, uint16_t segment, uint16_t index, bool writing) {
    if (segment == IMAGE && index < (writing ? CODE : sizeof d->image))
        return d->image + index;
    if (segment == ALFX_BANK && index < d->bank_length)
        return d->bank + index;
    if (segment == STACK && index >= TOP - sizeof d->stack && index < TOP)
        return d->stack + (index - (TOP - sizeof d->stack));
    d->failed = true;
    return NULL;
}
static uint8_t read8(Alfx *d, uint16_t segment, uint16_t at) {
    // DUNE17.ADL uses a missing instrument (FFFF). At ALFX:0D13
    // LODSB reads one byte outside the file, then SI wraps to zero.
    // As in the independent 16-bit fixture, unused RAM starts cleared.
    if (segment == ALFX_BANK && at == UINT16_MAX)
        return 0;
    const uint8_t *p = location(d, segment, at, false);
    return p ? *p : 0;
}
static uint16_t read16(Alfx *d, uint16_t segment, uint16_t at) {
    uint16_t low = read8(d, segment, at);
    return low | (read8(d, segment, at + 1) << 8);
}
static void write8(Alfx *d, uint16_t segment, uint16_t at, uint8_t v) {
    uint8_t *p = location(d, segment, at, true);
    if (p)
        *p = v;
}
static void write16(Alfx *d, uint16_t segment, uint16_t at, uint16_t v) {
    write8(d, segment, at, v);
    write8(d, segment, at + 1, v >> 8);
}
static uint8_t lo(uint16_t word) { return word; }
static uint8_t hi(uint16_t word) { return word >> 8; }
static void set_lo(uint16_t *word, uint8_t v) { *word = (*word & 0xff00) | v; }
static void set_hi(uint16_t *word, uint8_t v) { *word = (*word & 255) | (v << 8); }
static void port_write(Alfx *d, uint16_t port, uint8_t value) {
    if (port == 0x388)
        d->latch = value;
    else if (port == 0x389)
        d->write(d->context, d->latch, value);
    else
        d->failed = true;
}

typedef struct {
    bool carry, zero, sign, overflow;
} Flags;
enum Operation {
    ADD_OP,
    ADC_OP,
    INC_OP,
    SUB_OP,
    DEC_OP,
    CMP_OP,
    AND_OP,
    OR_OP,
    XOR_OP,
    TEST_OP,
    SHL_OP,
    SHR_OP,
    ROR_OP
};

// Only flags consumed by this driver. INC/DEC preserve carry, and the
// three one-bit rotates of the random seed preserve zero and sign.
static uint16_t alu(Flags *f, enum Operation op, uint32_t a, uint32_t b, int bits) {
    uint32_t sign = 1u << (bits - 1), mask = 2 * sign - 1, v = 0;
    a &= mask;
    b &= mask;
    switch (op) {
    case ROR_OP:
        f->carry = a & 1;
        v = (a >> 1) | (f->carry ? sign : 0);
        f->overflow = ((v ^ (v << 1)) & sign) != 0;
        return v;
    case ADD_OP:
    case ADC_OP:
    case INC_OP:
        v = a + b + (op == ADC_OP && f->carry);
        if (op != INC_OP)
            f->carry = v > mask;
        f->overflow = (~(a ^ b) & (v ^ a) & sign) != 0;
        break;
    case SUB_OP:
    case DEC_OP:
    case CMP_OP:
        v = a - b;
        if (op != DEC_OP)
            f->carry = a < b;
        f->overflow = ((a ^ b) & (v ^ a) & sign) != 0;
        break;
    case SHL_OP:
    case SHR_OP:
        b &= 31;
        if (!b)
            return a;
        if (op == SHL_OP) {
            v = a << b;
            f->carry = (v & (mask + 1)) != 0;
            f->overflow = ((v ^ a) & sign) != 0;
        } else {
            v = a >> b;
            f->carry = (a >> (b - 1)) & 1;
            f->overflow = (a & sign) != 0;
        }
        break;
    default:
        f->carry = f->overflow = false;
        v = op == OR_OP ? a | b : op == XOR_OP ? a ^ b : a & b;
        break;
    }
    v &= mask;
    f->zero = v == 0;
    f->sign = (v & sign) != 0;
    return v;
}

// In the order in which an instruction numbers them.
enum { AX, CX, DX, BX, SP, BP, SI, DI };
enum { ES, CS, SS, DS };

typedef struct {
    Alfx *d;
    uint16_t r[8], segment[4], ip;
    int override; // the segment that a prefix names, or -1
    Flags flags;
} Cpu;

// An operand: a register, or a place in memory.
typedef struct {
    bool memory;
    uint8_t number;
    uint16_t segment, at;
} Place;

static uint8_t fetch8(Cpu *c) {
    if (c->ip < sizeof c->d->image)
        return c->d->image[c->ip++];
    c->d->failed = true;
    return 0;
}
static uint16_t fetch16(Cpu *c) {
    const uint16_t low = fetch8(c);
    return low | (fetch8(c) << 8);
}
static uint16_t fetch_signed(Cpu *c) { return (uint16_t)(int8_t)fetch8(c); }

// Byte registers 0 to 3 are AL CL DL BL, 4 to 7 are AH CH DH BH.
static uint16_t get(Cpu *c, Place p, int bits) {
    if (p.memory)
        return bits == 8 ? read8(c->d, p.segment, p.at) : read16(c->d, p.segment, p.at);
    if (bits == 16)
        return c->r[p.number];
    return p.number < 4 ? lo(c->r[p.number]) : hi(c->r[p.number - 4]);
}
static void set(Cpu *c, Place p, int bits, uint16_t v) {
    if (p.memory && bits == 8)
        write8(c->d, p.segment, p.at, v);
    else if (p.memory)
        write16(c->d, p.segment, p.at, v);
    else if (bits == 16)
        c->r[p.number] = v;
    else if (p.number < 4)
        set_lo(&c->r[p.number], v);
    else
        set_hi(&c->r[p.number - 4], v);
}
static Place in_register(int number) { return (Place){.number = number}; }
static uint16_t data_segment(const Cpu *c, int usual) {
    return c->segment[c->override < 0 ? usual : c->override];
}

// The byte behind the operation: an operand, and a register or more of the
// operation in *middle.
static Place operand(Cpu *c, int *middle) {
    static const int8_t base[8] = {BX, BX, BP, BP, SI, DI, BP, BX};
    static const int8_t index[8] = {SI, DI, SI, DI, -1, -1, -1, -1};
    const uint8_t byte = fetch8(c);
    const int mode = byte >> 6, number = byte & 7;
    *middle = byte >> 3 & 7;
    if (mode == 3)
        return in_register(number);
    uint16_t at = 0;
    bool stack = false;
    if (mode == 0 && number == 6) {
        at = fetch16(c);
    } else {
        at = c->r[base[number]] + (index[number] < 0 ? 0 : c->r[index[number]]);
        stack = base[number] == BP;
        at += mode == 1 ? fetch_signed(c) : mode == 2 ? fetch16(c) : 0;
    }
    return (Place){true, 0, data_segment(c, stack ? SS : DS), at};
}

static void push(Cpu *c, uint16_t v) {
    c->r[SP] -= 2;
    write16(c->d, c->segment[SS], c->r[SP], v);
}
static uint16_t pop(Cpu *c) {
    const uint16_t v = read16(c->d, c->segment[SS], c->r[SP]);
    c->r[SP] += 2;
    return v;
}

// Conditions 0 to 15 of the short jumps; the odd ones are the opposites.
static bool holds(const Flags *f, int condition) {
    bool is = false;
    switch (condition >> 1) {
    case 0: is = f->overflow; break;
    case 1: is = f->carry; break;
    case 2: is = f->zero; break;
    case 3: is = f->carry || f->zero; break;
    case 4: is = f->sign; break;
    case 6: is = f->sign != f->overflow; break;
    case 7: is = f->zero || f->sign != f->overflow; break;
    }
    return is != (condition & 1);
}

// The eight operations of two operands; the driver never subtracts with borrow.
enum { NO_OP = -1, COMPARE = 7 };
static const int8_t pairs[8] = {ADD_OP, OR_OP, ADC_OP, NO_OP, AND_OP, SUB_OP, XOR_OP, CMP_OP};

static bool two(Cpu *c, int which, Place to, uint16_t value, int bits) {
    if (pairs[which] == NO_OP)
        return false;
    const uint16_t v = alu(&c->flags, pairs[which], get(c, to, bits), value, bits);
    if (which != COMPARE)
        set(c, to, bits, v);
    return true;
}

// One instruction, prefixes and all. False: it is none of the driver's.
static bool step(Cpu *c) {
    uint8_t code = fetch8(c);
    bool repeat = false;
    for (c->override = -1;; code = fetch8(c)) {
        if ((code & 0xe7) == 0x26)
            c->override = code >> 3 & 3;
        else if (code == 0xf2)
            repeat = true;
        else
            break;
    }
    uint16_t *const r = c->r;
    // Of most operations the lowest bit says whether they are of bytes or words.
    const int bits = code & 1 ? 16 : 8, number = code & 7;
    const Place accumulator = in_register(AX);
    int middle;
    Place p;

    if (code < 0x40 && number < 6) { // two operands
        const int which = code >> 3;
        if (number >= 4)
            return two(c, which, accumulator, bits == 8 ? fetch8(c) : fetch16(c), bits);
        p = operand(c, &middle);
        if (number < 2)
            return two(c, which, p, get(c, in_register(middle), bits), bits);
        return two(c, which, in_register(middle), get(c, p, bits), bits);
    }
    switch (code) {
    case 0x06: case 0x0e: case 0x16: case 0x1e: push(c, c->segment[code >> 3]); return true;
    case 0x07: case 0x1f: c->segment[code >> 3] = pop(c); return true;

    case 0x80: case 0x81: case 0x83: // with a number behind
        p = operand(c, &middle);
        return two(c, middle, p, code == 0x80 ? fetch8(c) : code == 0x81 ? fetch16(c) : fetch_signed(c), bits);
    case 0x86: { // XCHG
        p = operand(c, &middle);
        const uint16_t v = get(c, p, 8);
        set(c, p, 8, get(c, in_register(middle), 8));
        set(c, in_register(middle), 8, v);
        return true;
    }
    case 0x88: case 0x89:
        p = operand(c, &middle);
        set(c, p, bits, get(c, in_register(middle), bits));
        return true;
    case 0x8a: case 0x8b:
        p = operand(c, &middle);
        set(c, in_register(middle), bits, get(c, p, bits));
        return true;
    case 0x8c:
        p = operand(c, &middle);
        set(c, p, 16, c->segment[middle & 3]);
        return true;
    case 0x8e:
        p = operand(c, &middle);
        if (middle != ES && middle != DS)
            return false;
        c->segment[middle] = get(c, p, 16);
        return true;
    case 0xa0: case 0xa1: case 0xa2: case 0xa3: // the accumulator and a fixed place
        p = (Place){true, 0, data_segment(c, DS), fetch16(c)};
        if (code < 0xa2)
            set(c, accumulator, bits, get(c, p, bits));
        else
            set(c, p, bits, get(c, accumulator, bits));
        return true;
    case 0xaa: case 0xab: // STOS; string operations run forward (CLD)
        for (; !repeat || r[CX]; r[CX]--) {
            set(c, (Place){true, 0, c->segment[ES], r[DI]}, bits, get(c, accumulator, bits));
            r[DI] += bits / 8;
            if (!repeat || c->d->failed)
                break;
        }
        return true;
    case 0xac: case 0xad: // LODS
        set(c, accumulator, bits, get(c, (Place){true, 0, data_segment(c, DS), r[SI]}, bits));
        r[SI] += bits / 8;
        return true;
    case 0xc3: c->ip = pop(c); return true;
    case 0xcb: case 0xcf: // RETF, IRET
        c->ip = pop(c);
        c->segment[CS] = pop(c);
        if (code == 0xcf) {
            const uint16_t f = pop(c);
            c->flags = (Flags){.carry = f & 1, .zero = f >> 6 & 1, .sign = f >> 7 & 1, .overflow = f >> 11 & 1};
        }
        return true;
    case 0xc5: { // LDS
        p = operand(c, &middle);
        if (!p.memory)
            return false;
        r[middle] = read16(c->d, p.segment, p.at);
        c->segment[DS] = read16(c->d, p.segment, p.at + 2);
        return true;
    }
    case 0xc6: case 0xc7:
        p = operand(c, &middle);
        set(c, p, bits, bits == 8 ? fetch8(c) : fetch16(c));
        return true;
    case 0xd0: case 0xd1: case 0xd2: case 0xd3: { // shifts by 1 or CL
        p = operand(c, &middle);
        const int count = code & 2 ? lo(r[CX]) : 1;
        if (middle != 4 && middle != 5 && !(middle == 1 && count == 1))
            return false;
        const enum Operation op = middle == 4 ? SHL_OP : middle == 5 ? SHR_OP : ROR_OP;
        set(c, p, bits, alu(&c->flags, op, get(c, p, bits), count, bits));
        return true;
    }
    case 0xd7: set_lo(&r[AX], read8(c->d, data_segment(c, DS), r[BX] + lo(r[AX]))); return true;
    case 0xe2: { // LOOP
        const uint16_t to = fetch_signed(c);
        if (--r[CX])
            c->ip += to;
        return true;
    }
    case 0xe8: case 0xe9: {
        const uint16_t to = fetch16(c);
        if (code == 0xe8)
            push(c, c->ip);
        c->ip += to;
        return true;
    }
    case 0xeb: {
        const uint16_t to = fetch_signed(c);
        c->ip += to;
        return true;
    }
    case 0xec: set_lo(&r[AX], 0); return true; // reads that only wait; nobody looks at the value
    case 0xee: port_write(c->d, r[DX], lo(r[AX])); return true;
    case 0xf6: case 0xf7: // TEST, NOT
        p = operand(c, &middle);
        if (middle == 0)
            alu(&c->flags, TEST_OP, get(c, p, bits), bits == 8 ? fetch8(c) : fetch16(c), bits);
        else if (middle == 2)
            set(c, p, bits, ~get(c, p, bits));
        else
            return false;
        return true;
    case 0xfc: return true; // CLD
    case 0xfe: case 0xff:
        p = operand(c, &middle);
        if (middle < 2) {
            set(c, p, bits, alu(&c->flags, middle ? DEC_OP : INC_OP, get(c, p, bits), 1, bits));
            return true;
        }
        if (code == 0xfe || (middle != 2 && middle != 4))
            return false;
        const uint16_t to = get(c, p, 16);
        if (middle == 2)
            push(c, c->ip);
        c->ip = to;
        return true;
    }
    p = in_register(number);
    switch (code >> 3) {
    case 0x40 >> 3: r[number] = alu(&c->flags, INC_OP, r[number], 1, 16); return true;
    case 0x48 >> 3: r[number] = alu(&c->flags, DEC_OP, r[number], 1, 16); return true;
    case 0x50 >> 3: push(c, r[number]); return true;
    case 0x58 >> 3: r[number] = pop(c); return true;
    case 0x70 >> 3: case 0x78 >> 3: {
        const uint16_t to = fetch_signed(c);
        if (holds(&c->flags, code & 15))
            c->ip += to;
        return true;
    }
    case 0xb0 >> 3: set(c, p, 8, fetch8(c)); return true;
    case 0xb8 >> 3: r[number] = fetch16(c); return true;
    }
    return false;
}

static int invoke(Alfx *d, uint16_t ip, uint16_t ax, uint16_t bx, uint16_t cx, uint16_t dx) {
    enum { BACK = 0xffff, MOST = 300000 }; // where a call ends; its instructions, 24000 at most
    Cpu c = {.d = d, .ip = ip, .r = {[AX] = ax, [BX] = bx, [CX] = cx, [DX] = dx, [SP] = TOP},
             .segment = {[ES] = IMAGE, [CS] = IMAGE, [SS] = STACK, [DS] = IMAGE}};
    // Command entry uses a simulated interrupt frame. Timer entry is a far call.
    if (ip == COMMAND)
        push(&c, 2);
    push(&c, 0);
    push(&c, BACK);
    for (int i = 0; i < MOST && !d->failed; i++) {
        if (c.ip == BACK)
            return c.r[SP] == TOP ? c.r[AX] : -1;
        // A jump to anything but code, or an instruction that is not known.
        if (c.ip < CODE || c.ip >= sizeof d->image || !step(&c))
            break;
    }
    return -1;
}

int alfx_command(Alfx *d, unsigned command, uint16_t ax, uint16_t cx, uint16_t dx) {
    return invoke(d, COMMAND, ax, command, cx, dx);
}
int alfx_tick(Alfx *d) { return invoke(d, TIMER, 0, 0, 0, 0); }
