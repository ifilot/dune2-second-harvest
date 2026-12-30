/* Helpers of the adaptations of src/dune2/scenes/wsa.c (W1 to W17 of
 * adaptations.json). wsa.c itself is translated.
 *
 * The playback buffer keeps its DOS layout: the record at its start is 32
 * bytes, and frame_data and offset_table hold the distance of their target
 * from the record, not a far pointer. Both always point into the buffer.
 *
 * WSA_BREAK is for tests/native/dos/wsa_inline_check.py. */
#include "../../dos.h"

/* wsa_add_far_offset [332A:06C9]: the pointer `amount` bytes on. DOS adds
 * the paragraphs to the segment and the rest to the offset, which gives the
 * same address unless the offset overflows; the program's offsets are too
 * small for that. */
void *wsa_far_add(const void *pointer, int32_t amount)
{
    return (uint8_t *)pointer + amount;
}

/* What a pointer field of the record holds for `pointer`. */
uint32_t wsa_record_field(const void *record, const void *pointer)
{
#ifdef WSA_BREAK
    return (uint32_t)((const uint8_t *)pointer - (const uint8_t *)record) + 1;
#else
    return (uint32_t)((const uint8_t *)pointer - (const uint8_t *)record);
#endif
}

/* The pointer that such a field stands for. */
void *wsa_record_pointer(const void *record, uint32_t field)
{
    return (uint8_t *)record + field;
}
