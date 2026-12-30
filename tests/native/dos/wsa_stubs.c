/* What the stand-in build of wsa.c takes from other modules, for
 * wsa_inline_check.py: files held in memory, one block for memory_allocate,
 * the page slots, and a log of these calls. */
#include <stdint.h>

uint32_t dos_cycles; /* cost.h */
#include <string.h>

void *dos_mk_fp(uint16_t segment, uint16_t offset);

int16_t page_selected;
uint8_t screen_windows[0x10000];
static uint16_t row_offsets[0x8000];
uint16_t *page_row_offsets = row_offsets;
uint16_t raster_lookup_a, raster_lookup_b, page_segments[16];

int32_t stub_log[4096][4];
int stub_logged;
int32_t stub_largest_free;
uint16_t stub_block;
static const uint8_t *file_bytes;
static uint32_t file_size, file_at;

static void note(int32_t what, int32_t a, int32_t b, int32_t c)
{
    int32_t *row = stub_log[stub_logged++ % 4096];
    row[0] = what;
    row[1] = a;
    row[2] = b;
    row[3] = c;
}

void stub_setup(const uint16_t *rows, unsigned count, const uint8_t *file,
                uint32_t size)
{
    for (unsigned i = 0; i < count; i++) row_offsets[i] = rows[i];
    file_bytes = file;
    file_size = size;
}

int16_t file_open(const char *name, int16_t mode)
{
    (void)name;
    file_at = 0;
    note('o', mode, 0, 0);
    return 5;
}

void file_close(int16_t handle) { note('c', handle, 0, 0); }

int32_t file_seek(int16_t handle, int32_t offset, int16_t origin)
{
    file_at = (uint32_t)offset + (origin == 0 ? 0 : origin == 1 ? file_at : file_size);
    note('s', handle, offset, origin);
    return (int32_t)file_at;
}

uint32_t file_read(int16_t handle, void *buffer, uint32_t size)
{
    uint32_t n = file_at < file_size ? file_size - file_at : 0;

    if (n > size) n = size;
    if (n) memcpy(buffer, file_bytes + file_at, n);
    file_at += n;
    note('r', handle, (int32_t)size, (int32_t)n);
    return n;
}

int32_t memory_largest_free(void)
{
    note('f', 0, 0, 0);
    return stub_largest_free;
}

void *memory_allocate(uint32_t size, int16_t mode)
{
    void *block = dos_mk_fp(stub_block, 0);

    note('a', (int32_t)size, mode, 0);
    memset(block, 0, size);
    return block;
}

void memory_release(void *block)
{
    void *given = dos_mk_fp(stub_block, 0);

    note('x', block == given, 0, 0);
}

void *resource_slot_even(uint16_t index)
{
    return dos_mk_fp(page_segments[index & 14], 0);
}
