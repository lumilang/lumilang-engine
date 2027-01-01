/* What a bundle reader borrows on a host: sha256 from the host's libcrypto and raw deflate from its zlib, opened at
 * run time so no headers or link flags are needed (-ldl). lumibundle_port_ops() answers NULL when there is neither libcrypto
 * nor bundle_sha256_fallback() (the reader cannot check a digest without one), and ops with no inflate when zlib is absent,
 * so deflate entries read `codec`. @req FMT-14 */
#include <dlfcn.h>
#include <stddef.h>
#include <stdint.h>

#include "lumibundle.h"

/* zlib 1.x's z_stream; inflateInit2_() refuses a layout of another size, so a mismatch reads as a failed inflate. */
typedef struct {
    const unsigned char *next_in;
    unsigned avail_in;
    unsigned long total_in;
    unsigned char *next_out;
    unsigned avail_out;
    unsigned long total_out;
    const char *msg;   // namecheck: ok zlib's z_stream field
    void *state, *zalloc, *zfree, *opaque;
    int data_type;
    unsigned long adler, reserved;   // namecheck: ok zlib's z_stream field
} inflate_stream_t;

enum { Z_SYNC_FLUSH = 2, Z_FINISH = 4, Z_STREAM_END = 1, RAW_WINDOW = -15, POUR_WINDOW = -12 };
_Static_assert(1u << -POUR_WINDOW == LUMIBUNDLE_WINDOW, "zlib keeps the window the chip keeps");

typedef unsigned char *(*sha256_fn)(const unsigned char *, size_t, unsigned char *);
static sha256_fn s_sha256;
static struct {
    const char *(*version)(void);
    int (*init)(inflate_stream_t *, int, const char *, int);
    int (*run)(inflate_stream_t *, int);
    int (*end)(inflate_stream_t *);
} s_inflate;

static void sha256(const void *data, size_t len, uint8_t out[LUMIBUNDLE_DIGEST]) { s_sha256(data, len, out); }

/* A host with no libcrypto to open, an Android app, defines this. @req APP-16 */
__attribute__((weak)) void bundle_sha256_fallback(const void *data, size_t length, uint8_t out[LUMIBUNDLE_DIGEST]);

/* Poured, zlib keeps LUMIBUNDLE_WINDOW of its past and decodes a step at a time, so it refuses the distances the chip's
 * decoder refuses (lumibundle_esp.c). @req FMT-14 */
static long inflate_raw(void *destination, size_t raw, const void *source, size_t source_size, lumibundle_sink_t sink, void *context)
{
    if (raw > UINT32_MAX || source_size > UINT32_MAX) return -LUMIBUNDLE_ERR_CORRUPT;
    unsigned char step[LUMIBUNDLE_WINDOW_STEP];
    inflate_stream_t stream = { .next_in = source, .avail_in = (unsigned) source_size };
    if (s_inflate.init(&stream, destination ? RAW_WINDOW : POUR_WINDOW, s_inflate.version(), (int) sizeof stream) != 0)
        return -LUMIBUNDLE_ERR_SPACE;
    int status = 0;
    bool taken = true;
    do {
        unsigned room = destination ? (unsigned) raw : sizeof step;
        stream.next_out = destination ? destination : step;
        stream.avail_out = room;
        status = s_inflate.run(&stream, destination ? Z_FINISH : Z_SYNC_FLUSH);
        if (!destination) taken = sink(context, (const char *) step, room - stream.avail_out);
    } while (taken && !destination && status == 0 && stream.avail_out == 0 && stream.total_out < raw);
    long written = status == Z_STREAM_END && !stream.avail_in ? (long) stream.total_out : -LUMIBUNDLE_ERR_CORRUPT;
    s_inflate.end(&stream);
    return taken ? written : -LUMIBUNDLE_ERR_REFUSED;
}

const lumibundle_ops_t *lumibundle_port_ops(void)
{
    static lumibundle_ops_t operations;
    if (!operations.sha256) {
        void *crypto = dlopen("libcrypto.so.3", RTLD_NOW);
        if (!crypto) crypto = dlopen("libcrypto.so.1.1", RTLD_NOW);
        s_sha256 = crypto ? (sha256_fn) dlsym(crypto, "SHA256") : NULL;
        operations.sha256 = s_sha256 ? sha256 : bundle_sha256_fallback;
        void *library = dlopen("libz.so.1", RTLD_NOW);
        if (!library) library = dlopen("libz.so", RTLD_NOW);   /* Android's name for it */
        if (library) {
            *(void **) &s_inflate.version = dlsym(library, "zlibVersion");
            *(void **) &s_inflate.init = dlsym(library, "inflateInit2_");
            *(void **) &s_inflate.run = dlsym(library, "inflate");
            *(void **) &s_inflate.end = dlsym(library, "inflateEnd");
        }
        operations.inflate = s_inflate.version && s_inflate.init && s_inflate.run && s_inflate.end ? inflate_raw : NULL;
    }
    return operations.sha256 ? &operations : NULL;
}

const lumibundle_ops_t *lumibundle_port_ops_in(void *(*take)(size_t bytes), void (*give)(void *block))
{
    (void) take, (void) give;   /* zlib takes its own */
    return lumibundle_port_ops();
}
