/* What a bundle reader borrows on ESP-IDF: PSA's sha256 (the chip's SHA engine) and the ROM's tinfl, so deflate
 * costs no flash. tinfl's decoder is ~11 KB, so it is taken from the document heap per read, never the stack: the
 * LVGL task has ~12 KB in all. @req FMT-14 */
#include <stdlib.h>
#include <string.h>

#include "miniz.h"
#include "psa/crypto.h"

#include "lumilang_port.h"
#include "lumibundle.h"

/* The SHA engine through PSA; a failed compute leaves zeros, which match no digest. */
static void sha256(const void *data, size_t len, uint8_t out[LUMIBUNDLE_DIGEST])
{
    size_t n = 0;
    if (psa_hash_compute(PSA_ALG_SHA_256, data, len, out, LUMIBUNDLE_DIGEST, &n) != PSA_SUCCESS || n != LUMIBUNDLE_DIGEST)
        memset(out, 0, LUMIBUNDLE_DIGEST);
}

static long inflate_rom(void *dst, size_t dst_len, const void *src, size_t src_len, void *ctx)
{
    (void) ctx;
    tinfl_decompressor *r = lumilang_port_realloc(NULL, sizeof *r, LUMILANG_MEM_DOCUMENT);
    if (!r) return -1;
    tinfl_init(r);
    size_t in = src_len, out = dst_len;
    tinfl_status st = tinfl_decompress(r, src, &in, dst, dst, &out,
                                       TINFL_FLAG_PARSE_ZLIB_HEADER | TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF);
    free(r);
    return st == TINFL_STATUS_DONE ? (long) out : -1;
}

const lumibundle_ops_t *lumibundle_port_ops(void)
{
    static const lumibundle_ops_t ops = { sha256, inflate_rom, NULL };
    return &ops;
}
