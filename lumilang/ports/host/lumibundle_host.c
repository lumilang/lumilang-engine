/* What a bundle reader borrows on a host: sha256 from the host's libcrypto and deflate from its zlib, opened at run
 * time so no headers or link flags are needed (-ldl). lumibundle_port_ops() answers NULL when libcrypto is absent (the
 * reader cannot check a digest without it) and ops with no inflate when zlib is, so deflate entries read `codec`.
 * @req FMT-14 */
#include <dlfcn.h>
#include <stddef.h>
#include <stdint.h>

#include "lumibundle.h"

typedef unsigned char *(*sha256_fn)(const unsigned char *, size_t, unsigned char *);
typedef int (*uncompress_fn)(unsigned char *, unsigned long *, const unsigned char *, unsigned long);
static sha256_fn s_sha256;
static uncompress_fn s_uncompress;

static void sha256(const void *data, size_t len, uint8_t out[LUMIBUNDLE_DIGEST]) { s_sha256(data, len, out); }

static long inflate_z(void *dst, size_t dst_len, const void *src, size_t src_len, void *ctx)
{
    (void) ctx;
    unsigned long n = dst_len;
    return s_uncompress(dst, &n, src, src_len) == 0 ? (long) n : -1;
}

const lumibundle_ops_t *lumibundle_port_ops(void)
{
    static lumibundle_ops_t ops = { sha256, NULL, NULL };
    if (!s_sha256) {
        void *crypto = dlopen("libcrypto.so.3", RTLD_NOW);
        if (!crypto) crypto = dlopen("libcrypto.so.1.1", RTLD_NOW);
        s_sha256 = crypto ? (sha256_fn) dlsym(crypto, "SHA256") : NULL;
        void *z = dlopen("libz.so.1", RTLD_NOW);
        s_uncompress = z ? (uncompress_fn) dlsym(z, "uncompress") : NULL;
        ops.inflate = s_uncompress ? inflate_z : NULL;
    }
    return s_sha256 ? &ops : NULL;
}
