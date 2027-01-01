/* What a bundle reader borrows on ESP-IDF: PSA's sha256 (the chip's SHA engine) and the ROM's tinfl, so deflate
 * costs no flash. tinfl's decoder is ~11 KB, so it is taken from the document heap per read, never the stack: the
 * LVGL task has ~12 KB in all. @req FMT-14 */
#include <stdlib.h>
#include <string.h>

#include "miniz.h"
#include "psa/crypto.h"

#include "lumibundle.h"
#include "luminode.h"

enum { POURED_ROOM = LUMIBUNDLE_WINDOW + LUMIBUNDLE_WINDOW_STEP };

/* The SHA engine through PSA; a failed compute leaves zeros, which match no digest. */
static void sha256(const void *data, size_t len, uint8_t out[LUMIBUNDLE_DIGEST])
{
    size_t n = 0;
    if (psa_hash_compute(PSA_ALG_SHA_256, data, len, out, LUMIBUNDLE_DIGEST, &n) != PSA_SUCCESS || n != LUMIBUNDLE_DIGEST)
        memset(out, 0, LUMIBUNDLE_DIGEST);
}

typedef struct { tinfl_decompressor decoder; uint8_t window[]; } work_t;

/* Poured, the window is one flat block that slides a step whenever it is full: tinfl checks each distance against what the
 * block holds, but only where a match starts, so one cut by the full block must still reach it after the slide. @req FMT-14 */
static long inflate_in(work_t *work, void *dst, size_t raw, const void *src, size_t src_len, lumibundle_sink_t sink, void *context)
{
    if (!work) return -LUMIBUNDLE_ERR_SPACE;
    tinfl_init(&work->decoder);
    uint8_t *out = dst ? dst : work->window;
    size_t at = 0, room = dst ? raw : POURED_ROOM;
    long total = 0;
    for (;;) {
        size_t in = src_len, made = room - at;
        tinfl_status status = tinfl_decompress(&work->decoder, src, &in, out, out + at, &made, TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF);
        src = (const uint8_t *) src + in;
        src_len -= in;
        total += (long) made;
        if (!dst && !sink(context, (const char *) out + at, made)) total = -LUMIBUNDLE_ERR_REFUSED;
        else if (status == TINFL_STATUS_HAS_MORE_OUTPUT && (size_t) total < raw && work->decoder.m_dist <= LUMIBUNDLE_WINDOW) {   /* full, so `at` is the window again */
            memmove(out, out + LUMIBUNDLE_WINDOW_STEP, LUMIBUNDLE_WINDOW);
            work->decoder.m_dist_from_out_buf_start -= LUMIBUNDLE_WINDOW_STEP;   /* a match cut by the end resumes from it */
            at = LUMIBUNDLE_WINDOW;
            continue;
        } else if (status != TINFL_STATUS_DONE || src_len) total = -LUMIBUNDLE_ERR_CORRUPT;
        return total;
    }
}

static long inflate_rom(void *dst, size_t raw, const void *src, size_t src_len, lumibundle_sink_t sink, void *context)
{
    work_t *work = luminode_mem(NULL, sizeof *work + (dst ? 0 : POURED_ROOM), !dst);   /* poured: the parse's rule @req DEV-24 */
    long total = inflate_in(work, dst, raw, src, src_len, sink, context);
    free(work);
    return total;
}

static void *(*s_take)(size_t bytes);
static void (*s_give)(void *block);

static long inflate_lent(void *dst, size_t raw, const void *src, size_t src_len, lumibundle_sink_t sink, void *context)
{
    work_t *work = s_take(sizeof *work + POURED_ROOM);
    long total = inflate_in(work, dst, raw, src, src_len, sink, context);
    s_give(work);
    return total;
}

const lumibundle_ops_t *lumibundle_port_ops(void)
{
    static const lumibundle_ops_t ops = { sha256, inflate_rom };
    return &ops;
}

const lumibundle_ops_t *lumibundle_port_ops_in(void *(*take)(size_t bytes), void (*give)(void *block))
{
    static const lumibundle_ops_t ops = { sha256, inflate_lent };
    s_take = take;
    s_give = give;
    return &ops;
}
