#include "blur.h"
#include <math.h>
#include <stddef.h>

enum { REACH = BLUR_BLOCK, ONE = 1 << 14 };

typedef struct {
    const uint8_t *in;
    uint8_t *out;
    int width, height, reach, weights[REACH + 1];
} Blur;

static Blur prepare(const uint8_t *in, uint8_t *out, int width, int height, float sigma) {
    Blur b = {.in = in, .out = out, .width = width, .height = height};
    int rest = ONE;
    float sum = 1, share[REACH + 1] = {1};
    for (int i = 1; i <= REACH; i++) {
        share[i] = expf(-(float)(i * i) / (2 * sigma * sigma));
        sum += 2 * share[i];
    }
    for (int i = REACH; i; i--) {
        b.weights[i] = (int)(share[i] / sum * ONE + .5f);
        rest -= 2 * b.weights[i];
        if (b.weights[i] && !b.reach)
            b.reach = i;
    }
    b.weights[0] = rest; // white stays white
    return b;
}

// One row from left up to right: first the columns into a line, with what lies
// beside it, then along that line.
static void part(const Blur *b, int y, int left, int right) {
    const int row = 3 * b->width, reach = b->reach, *weights = b->weights;
    const int from = left < reach ? 0 : 3 * (left - reach);
    const int to = right + reach > b->width ? row : 3 * (right + reach);
    int line[3 * (BLUR_WIDTH + 2 * REACH)], total[3 * BLUR_WIDTH], *middle = line + 3 * REACH;
    const uint8_t *at = b->in + (size_t)y * row;
    for (int i = from; i < to; i++)
        middle[i] = at[i] * weights[0];
    for (int k = 1; k <= reach; k++) {
        const uint8_t *above = b->in + (size_t)(y < k ? 0 : y - k) * row;
        const uint8_t *below = b->in + (size_t)(y + k < b->height ? y + k : b->height - 1) * row;
        for (int i = from; i < to; i++)
            middle[i] += (above[i] + below[i]) * weights[k];
    }
    for (int i = from; i < to; i++) // 7 bits stay behind the point
        middle[i] >>= 7;
    for (int i = 0; i < 3 * reach; i++) {
        if (!from)
            middle[-1 - i] = middle[2 - i % 3];
        if (to == row)
            middle[row + i] = middle[row - 3 + i % 3];
    }
    for (int i = 3 * left; i < 3 * right; i++)
        total[i] = middle[i] * weights[0] + (1 << 20);
    for (int k = 1; k <= reach; k++)
        for (int i = 3 * left; i < 3 * right; i++)
            total[i] += (middle[i - 3 * k] + middle[i + 3 * k]) * weights[k];
    for (int i = 3 * left; i < 3 * right; i++)
        b->out[(size_t)y * row + i] = (uint8_t)(total[i] >> 21);
}

void blur(const uint8_t *in, uint8_t *out, int width, int height, float sigma) {
    const Blur b = prepare(in, out, width, height, sigma);
    if (width <= BLUR_WIDTH)
        for (int y = 0; y < height; y++)
            part(&b, y, 0, width);
}

void blur_changed(const uint8_t *in, uint8_t *out, int width, int height, float sigma,
                  const uint8_t *changed) {
    const Blur b = prepare(in, out, width, height, sigma);
    const int across = width / BLUR_BLOCK, down = height / BLUR_BLOCK;
    if (width > BLUR_WIDTH)
        return;
    for (int y = 0; y < down; y++) {
        // What has changed reaches into the blocks around it, no further.
        uint8_t near[BLUR_WIDTH / BLUR_BLOCK + 2] = {0}, *again = near + 1;
        for (int row = y ? y - 1 : 0; row <= y + 1 && row < down; row++)
            for (int x = 0; x < across; x++)
                if (changed[row * across + x])
                    again[x - 1] = again[x] = again[x + 1] = 1;
        for (int x = 0, end; x < across; x = end + 1) {
            for (end = x; end < across && again[end]; end++)
                ;
            for (int i = 0; end > x && i < BLUR_BLOCK; i++)
                part(&b, y * BLUR_BLOCK + i, x * BLUR_BLOCK, end * BLUR_BLOCK);
        }
    }
}
