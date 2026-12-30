/* What the code that tools/dune2_port_lower.py generates needs on the
 * host: the fixed-width types, the operations of the 8086 that C on a
 * 64-bit host does not have, and the hooks into the DOS machine layer.
 *
 * The generated code computes what Borland C++ 3.1 computed in the large
 * model. It relies on these properties of the host compiler, which GCC
 * and Clang have on x86-64 and which are asserted below: int is 32 bits,
 * a conversion to a signed type that cannot hold the value wraps, and a
 * right shift of a negative number keeps the sign. It is built with
 * -fsigned-char -fno-strict-aliasing -fno-aggressive-loop-optimizations
 * -fno-delete-null-pointer-checks -fwrapv-pointer (the reason for each is
 * in docs/classic.md).
 *
 * The rules are compared with the compiler itself by tests/native/lower
 * (docs/classic.md). */
#ifndef DOS_LOWER_H
#define DOS_LOWER_H

#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>

_Static_assert(sizeof(int) == 4 && sizeof(void *) == 8, "the lowered code needs a 32-bit int and 64-bit pointers");
_Static_assert((int16_t)40000 == -25536 && (int8_t)200 == -56, "conversion to a signed type must wrap");
_Static_assert((int32_t)0x80000000u < 0, "conversion to a signed type must wrap");
_Static_assert((-2 >> 1) == -1, "right shift of a negative number must keep the sign");
_Static_assert((char)0xff < 0, "char must be signed: build with -fsigned-char");

/* A record with bit-fields: GCC's own layout also where the target's
 * default is Microsoft's (MinGW). */
#if defined(__MINGW32__) || defined(_WIN32)
#define DOS_BITS_RECORD __attribute__((gcc_struct))
#else
#define DOS_BITS_RECORD
#endif

/* An integer that a pointer points at. The records of the program are
 * packed, so it may lie at any address: the type has no alignment, and
 * the compiler may not assume one (it would, for loops that it turns
 * into vector instructions). */
typedef int16_t dos_int16_t __attribute__((aligned(1)));
typedef uint16_t dos_uint16_t __attribute__((aligned(1)));
typedef int32_t dos_int32_t __attribute__((aligned(1)));
typedef uint32_t dos_uint32_t __attribute__((aligned(1)));

/* An index of type unsigned (16 bits) that is added to a pointer. DOS
 * adds it to the offset alone, which wraps at 64 KiB: p[u] with u =
 * 0xFFFF is p[-1] there, unless p stands at offset 0. The host adds the
 * number as it is. With -DDOS_LOWER_CHECK_INDEX every such index of
 * 0x8000 or more is reported to dos_index_report with the file and line
 * of the source, so that the places can be found and adapted. With
 * -DDOS_LOWER_LOG_INDEX as well the report is one of this file's own,
 * for a test run: each place once on stderr, "dos index FILE:LINE: N"
 * (tests/native/lower/index_run.py). */
#ifdef DOS_LOWER_CHECK_INDEX
#ifdef DOS_LOWER_LOG_INDEX
#include <stdio.h>
static void dos_index_report(const char *file, int line, unsigned index)
{
    static struct { const char *file; int line; } seen[64];
    static int count;
    int i;
    for (i = 0; i < count; i++)
        if (seen[i].file == file && seen[i].line == line) return;
    if (count < 64) seen[count].file = file, seen[count++].line = line;
    fprintf(stderr, "dos index %s:%d: %u\n", file, line, index);
}
#else
void dos_index_report(const char *file, int line, unsigned index);
#endif
static inline uint16_t lower_index_check(uint16_t index, const char *file, int line)
{
    if (index >= 0x8000u) dos_index_report(file, line, index);
    return index;
}
#define LOWER_INDEX(u) lower_index_check((u), __FILE__, __LINE__)
#else
#define LOWER_INDEX(u) (u)
#endif

/* An index into an object whose size the translator knows: a declared
 * array (global, static, member or local), an object cast to another type
 * or taken by its address, a pointer whose dimension the configuration
 * gives (pointer_dimensions), the count of a block routine. DOS does not
 * check it, and the game reads and writes other objects through such
 * indexes in places. The translator writes these checks only with
 * --bounds. Normally the index itself. With
 * -DDOS_LOWER_CHECK_BOUNDS every index below 0 or not below the dimension
 * is reported to dos_bound_report with the file and line of the source,
 * and the program goes on with the index as it is. With
 * -DDOS_LOWER_LOG_INDEX as well the report is one of this file's own:
 * each index of a place once on stderr, "dos bound FILE:LINE: index N
 * dimension M" (tests/native/lower/bounds_run.py, bounds_play.py). */
#ifdef DOS_LOWER_CHECK_BOUNDS
#ifdef DOS_LOWER_LOG_INDEX
#include <stdio.h>
#include <stdlib.h>
static void dos_bound_report(const char *file, int line, long index, long dimension)
{
    /* A bit for each index of a place from -32768 to 65535; one further
     * out counts as the nearest of them. Without memory for the bits the
     * place is named once. */
    static struct { const char *file; int line; unsigned char *named; } seen[256];
    static int count;
    long bit = index < -32768 ? 0 : index > 65535 ? 98303 : index + 32768;
    int i;
    for (i = 0; i < count; i++)
        if (seen[i].file == file && seen[i].line == line) break;
    if (i == count) {
        if (count == 256) return;
        seen[count].file = file, seen[count].line = line;
        seen[count].named = (unsigned char *)calloc(98304 / 8, 1);
        count++;
        if (!seen[i].named) goto name;
    }
    if (!seen[i].named || seen[i].named[bit >> 3] & 1 << (bit & 7)) return;
    seen[i].named[bit >> 3] |= (unsigned char)(1 << (bit & 7));
name:
    fprintf(stderr, "dos bound %s:%d: index %ld dimension %ld\n", file, line, index, dimension);
}
#else
void dos_bound_report(const char *file, int line, long index, long dimension);
#endif
#define LOWER_BOUND_CHECK(name, type) \
    static inline type name(type index, long dimension, const char *file, int line) \
    { \
        if ((long)index < 0 || (long)index >= dimension) dos_bound_report(file, line, (long)index, dimension); \
        return index; \
    }
LOWER_BOUND_CHECK(lower_bound_i16, int16_t)
LOWER_BOUND_CHECK(lower_bound_u16, uint16_t)
LOWER_BOUND_CHECK(lower_bound_i32, int32_t)
LOWER_BOUND_CHECK(lower_bound_u32, uint32_t)
#define LOWER_BOUND_I16(i, n) lower_bound_i16((i), (n), __FILE__, __LINE__)
#define LOWER_BOUND_U16(i, n) lower_bound_u16((i), (n), __FILE__, __LINE__)
#define LOWER_BOUND_I32(i, n) lower_bound_i32((i), (n), __FILE__, __LINE__)
#define LOWER_BOUND_U32(i, n) lower_bound_u32((i), (n), __FILE__, __LINE__)
#else
#define LOWER_BOUND_I16(i, n) (i)
#define LOWER_BOUND_U16(i, n) (i)
#define LOWER_BOUND_I32(i, n) (i)
#define LOWER_BOUND_U32(i, n) (i)
#endif

/* An index on a pointer whose object the translator does not know: a
 * variable, a parameter, a member. Normally the index itself. With
 * -DDOS_LOWER_CHECK_BOUNDS and -DDOS_LOWER_LOG_INDEX, in a program for
 * Linux, the pointer is looked up among the named objects of the program
 * (globals and statics); if it stands in one, the element indexed (AT) or
 * the pointer made (TO: pointer + index, BACK: pointer - index, which may
 * stand just behind the object) or the bytes a block routine is given
 * (RUN: the count) must be in the same one. Else the place
 * is reported on stderr, once and again when it reaches further out than
 * before (at most 64 times): "dos reach FILE:LINE: index N by M bytes
 * from OBJECT+K (S bytes)". The objects are read from the file that the
 * environment variable DOS_LOWER_OBJECTS names: the output of nm -S on
 * the program itself, which holds dos_lower_anchor to find where the
 * program was loaded. Without that file nothing is checked. Not seen: a
 * pointer into the heap or the stack, a pointer that stepped out of its
 * object before (p++, p += n), and one member reached through another of
 * the same object. */
#if defined(DOS_LOWER_CHECK_BOUNDS) && defined(DOS_LOWER_LOG_INDEX) && defined(__ELF__)
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
struct lower_object { uintptr_t first, size; char name[48]; };
__attribute__((weak)) char dos_lower_anchor = 1;
__attribute__((weak)) int lower_object_order(const void *a, const void *b)
{
    uintptr_t x = ((const struct lower_object *)a)->first, y = ((const struct lower_object *)b)->first;
    return x < y ? -1 : x > y;
}
__attribute__((weak)) const struct lower_object *lower_object_find(uintptr_t address)
{
    static struct lower_object *objects;
    static long count = -1;
    long low, high;
    if (count < 0) {
        const char *path = getenv("DOS_LOWER_OBJECTS");
        FILE *file = path ? fopen(path, "r") : NULL;
        char line[512], name[256], kind;
        unsigned long long first, size, anchor = 0;
        long room = 0, i, kept;
        count = 0;
        while (file && fgets(line, sizeof line, file)) {
            if (sscanf(line, "%llx %llx %c %255s", &first, &size, &kind, name) != 4 || !size) continue;
            if (!strcmp(name, "dos_lower_anchor")) anchor = first;
            if (!strchr("bBdDrRVvC", kind)) continue;
            if (count == room) {
                room = room ? 2 * room : 1024;
                objects = (struct lower_object *)realloc(objects, room * sizeof *objects);
            }
            objects[count].first = (uintptr_t)first;
            objects[count].size = (uintptr_t)size;
            strncpy(objects[count].name, name, sizeof objects[count].name - 1);
            objects[count].name[sizeof objects[count].name - 1] = 0;
            count++;
        }
        if (file) fclose(file);
        if (!anchor) {
            if (path) fprintf(stderr, "dos reach: %s has no dos_lower_anchor; nothing is checked\n", path);
            count = 0;
        }
        for (i = 0; i < count; i++) objects[i].first += (uintptr_t)&dos_lower_anchor - (uintptr_t)anchor;
        if (count) qsort(objects, count, sizeof *objects, lower_object_order);
        /* Two names of one place: the first stays. */
        for (i = kept = 0; i < count; i++)
            if (!kept || objects[i].first >= objects[kept - 1].first + objects[kept - 1].size)
                objects[kept++] = objects[i];
        count = kept;
        if (path) fprintf(stderr, "dos reach: %ld objects of the program are known\n", count);
    }
    low = 0, high = count;
    while (low < high) {
        long middle = (low + high) / 2;
        if (objects[middle].first + objects[middle].size <= address) low = middle + 1;
        else high = middle;
    }
    return low < count && objects[low].first <= address ? &objects[low] : NULL;
}
__attribute__((weak)) void lower_reach_check(const char *file, int line, const void *pointer, long long index,
                                             long step, int how)
{
    /* Named again when it reaches further out than every time before. */
    static struct { const char *file; int line, lines; long long low, high; } seen[1024];
    static int count;
    const struct lower_object *object = lower_object_find((uintptr_t)pointer);
    long long at;
    int i;
    if (!object) return;
    at = (long long)((uintptr_t)pointer - object->first) + (how < 0 ? -index : index) * step;
    if (at >= 0 && at + (how ? 0 : step) <= (long long)object->size) return;
    for (i = 0; i < count; i++)
        if (seen[i].file == file && seen[i].line == line) break;
    if (i == count) {
        if (count == 1024) return;
        seen[count].file = file, seen[count].line = line, seen[count].lines = 0;
        seen[count].low = seen[count].high = at;
        count++;
    } else if (at >= seen[i].low && at <= seen[i].high || seen[i].lines >= 64)
        return;
    if (at < seen[i].low) seen[i].low = at;
    if (at > seen[i].high) seen[i].high = at;
    seen[i].lines++;
    fprintf(stderr, "dos reach %s:%d: index %lld by %ld bytes from %s+%ld (%ld bytes)\n", file, line,
            how < 0 ? -index : index, step, object->name, (long)((uintptr_t)pointer - object->first),
            (long)object->size);
}
#define LOWER_REACH_CHECK(name, type) \
    static inline type name(type index, const void *pointer, long step, int how, const char *file, int line) \
    { \
        lower_reach_check(file, line, pointer, (long long)index, step, how); \
        return index; \
    }
LOWER_REACH_CHECK(lower_reach_i16, int16_t)
LOWER_REACH_CHECK(lower_reach_u16, uint16_t)
LOWER_REACH_CHECK(lower_reach_i32, int32_t)
LOWER_REACH_CHECK(lower_reach_u32, uint32_t)
#define LOWER_REACH(name, p, i, how) name((i), (p), (long)sizeof *(p), (how), __FILE__, __LINE__)
#define LOWER_RUN(name, p, n) name((n), (p), 1, 1, __FILE__, __LINE__)
#else
#define LOWER_REACH(name, p, i, how) (i)
#define LOWER_RUN(name, p, n) (n)
#endif
/* RUN: n bytes from the pointer, the count of a block routine. */
#define LOWER_REACH_RUN_I16(p, n) LOWER_RUN(lower_reach_i16, p, n)
#define LOWER_REACH_RUN_U16(p, n) LOWER_RUN(lower_reach_u16, p, n)
#define LOWER_REACH_RUN_I32(p, n) LOWER_RUN(lower_reach_i32, p, n)
#define LOWER_REACH_RUN_U32(p, n) LOWER_RUN(lower_reach_u32, p, n)
#define LOWER_REACH_AT_I16(p, i) LOWER_REACH(lower_reach_i16, p, i, 0)
#define LOWER_REACH_AT_U16(p, i) LOWER_REACH(lower_reach_u16, p, i, 0)
#define LOWER_REACH_AT_I32(p, i) LOWER_REACH(lower_reach_i32, p, i, 0)
#define LOWER_REACH_AT_U32(p, i) LOWER_REACH(lower_reach_u32, p, i, 0)
#define LOWER_REACH_TO_I16(p, i) LOWER_REACH(lower_reach_i16, p, i, 1)
#define LOWER_REACH_TO_U16(p, i) LOWER_REACH(lower_reach_u16, p, i, 1)
#define LOWER_REACH_TO_I32(p, i) LOWER_REACH(lower_reach_i32, p, i, 1)
#define LOWER_REACH_TO_U32(p, i) LOWER_REACH(lower_reach_u32, p, i, 1)
#define LOWER_REACH_BACK_I16(p, i) LOWER_REACH(lower_reach_i16, p, i, -1)
#define LOWER_REACH_BACK_U16(p, i) LOWER_REACH(lower_reach_u16, p, i, -1)
#define LOWER_REACH_BACK_I32(p, i) LOWER_REACH(lower_reach_i32, p, i, -1)
#define LOWER_REACH_BACK_U32(p, i) LOWER_REACH(lower_reach_u32, p, i, -1)

/* ---- hooks: implemented by the DOS machine layer (src/native/dos) */

/* Runs the work that interrupt handlers did in DOS. The generated code
 * calls it in front of every read of a variable named under
 * service_reads in src/native/dos/adaptations.json. */
void host_service(void);

/* Interrupt 0: a division by zero, or a quotient that does not fit. The
 * Borland library ends the program with "Divide error". If this returns,
 * the generated code goes on with a quotient and remainder of 0. */
void dos_divide_error(void);

/* Far pointers (src/native/dos/engine/memory/farptr.h declares the same
 * three): segment and offset of a host pointer into conventional memory,
 * and back. */
uint16_t dos_fp_seg(const void *pointer);
uint16_t dos_fp_off(const void *pointer);
void *dos_mk_fp(uint16_t segment, uint16_t offset);

/* A far pointer converted to a 32-bit number that the program then keeps
 * or computes with, segment in the high word, and back. The translator
 * emits these where it cannot keep the pointer whole; every use is in its
 * report of pointer sites. */
static inline uint32_t dos_ptr_to_long(const void *pointer)
{
    return (uint32_t)dos_fp_seg(pointer) << 16 | dos_fp_off(pointer);
}

static inline void *dos_long_to_ptr(uint32_t value)
{
    return dos_mk_fp((uint16_t)(value >> 16), (uint16_t)value);
}

/* ---- shifts by a count that is not a constant below the width
 *
 * Borland's code shifts 16 bits with SHL/SHR/SAR by CL and 32 bits with
 * the helpers N_LXLSH@, N_LXURSH@ and N_LXRSH@, which shift by CL, and for
 * 16 or more move a word and shift the other by CL - 16. From the 80186
 * on the processor takes the count of a shift modulo 32. So the low byte
 * of the count decides; a 16-bit shift by 32 changes nothing, and a
 * 32-bit shift by 48 shifts by 16. */
#ifdef LOWER_WRONG_SHIFT
/* Rejection check of tests/native/lower: the count is used as C has it. */
#define LOWER_COUNT(count) ((count) & 15)
#else
#define LOWER_COUNT(count) ((count) & 31)
#endif

static inline uint16_t lower_shl16(uint16_t value, uint16_t count)
{
    unsigned n = LOWER_COUNT(count);
    return n < 16 ? (uint16_t)((uint32_t)value << n) : 0;
}

static inline uint16_t lower_shr16(uint16_t value, uint16_t count)
{
    unsigned n = LOWER_COUNT(count);
    return n < 16 ? (uint16_t)(value >> n) : 0;
}

static inline int16_t lower_sar16(int16_t value, uint16_t count)
{
    unsigned n = LOWER_COUNT(count);
    return (int16_t)(value >> (n < 16 ? n : 15));
}

static inline uint32_t lower_shl32(uint32_t value, uint16_t count)
{
    unsigned n = count & 0xff;
    if (n < 16) return value << n;
    return (uint32_t)lower_shl16((uint16_t)value, (uint16_t)(n - 16)) << 16;
}

static inline uint32_t lower_shr32(uint32_t value, uint16_t count)
{
    unsigned n = count & 0xff;
    if (n < 16) return value >> n;
    return lower_shr16((uint16_t)(value >> 16), (uint16_t)(n - 16));
}

static inline int32_t lower_sar32(int32_t value, uint16_t count)
{
    unsigned n = count & 0xff;
    if (n < 16) return value >> n;
    return (int32_t)lower_sar16((int16_t)(value >> 16), (uint16_t)(n - 16));
}

/* ---- division by a divisor that is not a constant
 *
 * 16 bits: DIV and IDIV raise interrupt 0 for a divisor of 0, and IDIV
 * for -32768 / -1. 32 bits: the helpers N_LDIV@, N_LUDIV@, N_LMOD@ and
 * N_LUMOD@; for a divisor of 0 see the notes. */
static inline int16_t lower_div16(int16_t a, int16_t b)
{
    if (b == 0 || (a == INT16_MIN && b == -1)) {
        dos_divide_error();
        return 0;
    }
    return (int16_t)(a / b);
}

static inline int16_t lower_mod16(int16_t a, int16_t b)
{
    if (b == 0 || (a == INT16_MIN && b == -1)) {
        dos_divide_error();
        return 0;
    }
    return (int16_t)(a % b);
}

static inline uint16_t lower_udiv16(uint16_t a, uint16_t b)
{
    if (b == 0) {
        dos_divide_error();
        return 0;
    }
    return (uint16_t)(a / b);
}

static inline uint16_t lower_umod16(uint16_t a, uint16_t b)
{
    if (b == 0) {
        dos_divide_error();
        return 0;
    }
    return (uint16_t)(a % b);
}

static inline uint32_t lower_udiv32(uint32_t a, uint32_t b)
{
    if (b == 0) {
        dos_divide_error();
        return 0;
    }
    return a / b;
}

static inline uint32_t lower_umod32(uint32_t a, uint32_t b)
{
    if (b == 0) {
        dos_divide_error();
        return 0;
    }
    return a % b;
}

/* The signed helpers divide the magnitudes and then set the sign: the
 * quotient has the sign of a ^ b, the remainder that of a, and
 * -2147483648 / -1 wraps to -2147483648 without an interrupt. */
static inline int32_t lower_div32(int32_t a, int32_t b)
{
    uint32_t ua = a < 0 ? 0u - (uint32_t)a : (uint32_t)a;
    uint32_t ub = b < 0 ? 0u - (uint32_t)b : (uint32_t)b;
    uint32_t q = lower_udiv32(ua, ub);
    return (int32_t)((a < 0) != (b < 0) ? 0u - q : q);
}

static inline int32_t lower_mod32(int32_t a, int32_t b)
{
    uint32_t ua = a < 0 ? 0u - (uint32_t)a : (uint32_t)a;
    uint32_t ub = b < 0 ? 0u - (uint32_t)b : (uint32_t)b;
    uint32_t r = lower_umod32(ua, ub);
    return (int32_t)(a < 0 ? 0u - r : r);
}

#endif
