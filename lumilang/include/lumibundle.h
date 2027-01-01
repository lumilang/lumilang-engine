#pragma once
/* lumibundle - a LumiLang bundle read in place (a mapped partition or a PSRAM block): entries found by name in O(log n),
 * handed out as pointers into the bundle or decoded into the caller's buffer; nothing allocated. Layout:
 *     [header 48][index n*56, sorted by name][names][data, 4-aligned][signature block?][sha256 of header+index+names]
 * The bytes come from the network: every length and offset is checked, in 64 bits, before it is used, and every stored
 * byte is hashed against the index before it is handed out or inflated. tools/lumilangpack/lumibundle.py writes the format.
 * @req FMT-14 @req SEC-2 @req SEC-21 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define LUMIBUNDLE_MAGIC "FBND"
#define LUMIBUNDLE_MAJOR 1
#define LUMIBUNDLE_HEADER 48u
#define LUMIBUNDLE_ENTRY 56u
#define LUMIBUNDLE_DIGEST 32u
#define LUMIBUNDLE_MAX_ENTRIES 256u
#define LUMIBUNDLE_MAX_NAME 200u

typedef enum {
    LUMIBUNDLE_OK = 0,
    LUMIBUNDLE_ERR_ARG,       /* a NULL or a zero-length name */
    LUMIBUNDLE_ERR_SHORT,     /* fewer bytes than a header and a trailer */
    LUMIBUNDLE_ERR_MAGIC,     /* not a bundle, or a major version this reader does not know */
    LUMIBUNDLE_ERR_LAYOUT,    /* a header length or offset disagrees with the bytes */
    LUMIBUNDLE_ERR_LIMIT,     /* over the caller's byte, entry or decoded-entry limit */
    LUMIBUNDLE_ERR_ENTRY,     /* an index entry out of bounds, out of order or unreadable */
    LUMIBUNDLE_ERR_DIGEST,    /* the trailer is not the sha256 of the content */
    LUMIBUNDLE_ERR_CODEC,     /* a codec this build cannot decode */
    LUMIBUNDLE_ERR_SPACE,     /* the caller's buffer is smaller than the entry, or the decoder found no memory */
    LUMIBUNDLE_ERR_CORRUPT,   /* a compressed entry is not its sha256, or decoded to another length */
    LUMIBUNDLE_ERR_NOT_FOUND,
    LUMIBUNDLE_ERR_REFUSED,   /* lumibundle_pour()'s sink refused the decoded bytes; the sink says why */
} lumibundle_err_t;

typedef enum { LUMIBUNDLE_CODEC_NONE = 0, LUMIBUNDLE_CODEC_DEFLATE = 1 } lumibundle_codec_t;
typedef enum {
    LUMIBUNDLE_ROLE_MANIFEST = 1, LUMIBUNDLE_ROLE_DOCUMENT = 2, LUMIBUNDLE_ROLE_STATE = 3, LUMIBUNDLE_ROLE_BINDINGS = 4,
    LUMIBUNDLE_ROLE_IMAGE = 5, LUMIBUNDLE_ROLE_THEME = 6, LUMIBUNDLE_ROLE_NOTES = 7,
    LUMIBUNDLE_ROLE_INDEX = 8, LUMIBUNDLE_ROLE_FRAGMENT = 9,   /* a split document's doc/index and pieces (lumilazy.h) */
    LUMIBUNDLE_ROLE_SCRIPT = 10,                            /* a Python app's script (PLG-126) */
} lumibundle_role_t;

/* Where lumibundle_pour() hands decoded bytes; false refuses them and stops the decoder. */
typedef bool (*lumibundle_sink_t)(void *context, const char *bytes, size_t length);

/* What a poured entry may reach back for: the decoder holds this much of its past, and one step more. Every port
 * refuses a farther distance as corrupt, so no sender's window can decode to other bytes. @req FMT-14 */
#define LUMIBUNDLE_WINDOW 4096u
#define LUMIBUNDLE_WINDOW_STEP 1024u

/* What the platform lends: sha256 over one span, and a raw deflate decoder (RFC 1951, no zlib wrapper; NULL: such
 * entries answer LUMIBUNDLE_ERR_CODEC) returning the bytes decoded, or a negated lumibundle_err_t. It writes `raw` bytes
 * into `dst`, or with no `dst` hands them to `sink` through a window of its own. It is handed only hashed bytes. */
typedef struct {
    void (*sha256)(const void *data, size_t len, uint8_t out[LUMIBUNDLE_DIGEST]);
    long (*inflate)(void *dst, size_t raw, const void *src, size_t src_len, lumibundle_sink_t sink, void *context);
} lumibundle_ops_t;

/* Refused past, each one counted in the error and named by the caller's log (no silent limits). 0 is no limit
 * beyond the format's own. */
typedef struct {
    uint32_t max_bytes;     /* the device class's bundle budget */
    uint32_t max_entries;   /* at most LUMIBUNDLE_MAX_ENTRIES */
    uint32_t max_raw;       /* the largest decoded entry the device can hold */
} lumibundle_limits_t;

typedef struct {
    const uint8_t *base;
    uint32_t len, count, names_off, names_len, data_off, data_len, max_raw, raw_total;
    uint16_t flags;
    uint8_t minor;
    const lumibundle_ops_t *ops;
} lumibundle_t;

typedef struct {
    const char *name;      /* not NUL-terminated */
    uint32_t name_len;
    uint8_t role, codec;
    uint32_t stored_len, raw_len;
    const uint8_t *stored; /* inside the bundle */
    const uint8_t *sha256; /* 32 bytes, of the stored bytes */
} lumibundle_entry_t;

/* The platform's ops: lumilang/ports/esp-idf answers PSA and ROM tinfl. A host passes its own to lumibundle_open(). */
const lumibundle_ops_t *lumibundle_port_ops(void);
/* Where a chip's image defines them, its decoder (11 KB, poured 16 KB) works in a block lumibundle_borrow() lends, NULL for
 * none, and lumibundle_return() gets back; else in the document heap. @req FMT-31 */
void *lumibundle_borrow(size_t bytes) __attribute__((weak));
void lumibundle_return(void *block) __attribute__((weak));

const char *lumibundle_err_name(lumibundle_err_t err);

/* Check `bytes` as a bundle and its digest; `*b` is usable only on LUMIBUNDLE_OK. `bytes` must outlive `b`. */
lumibundle_err_t lumibundle_open(lumibundle_t *b, const void *bytes, size_t len, const lumibundle_ops_t *ops,
                           const lumibundle_limits_t *limits);
/* The entry named `name`, or -1. */
int lumibundle_find(const lumibundle_t *b, const char *name, size_t name_len);
/* The picture a document names `sha256:<64 hex>`, stored as `assets/<hex>`, or -1. */
int lumibundle_find_sha(const lumibundle_t *b, const char *src, size_t src_len);
bool lumibundle_entry(const lumibundle_t *b, int i, lumibundle_entry_t *out);
/* An entry stored uncompressed, in place (the open checked it); NULL for a compressed one. */
const void *lumibundle_view(const lumibundle_t *b, int i, size_t *len);
/* The entry into `out`: a compressed one hashed before it is inflated, then checked against its decoded length. */
lumibundle_err_t lumibundle_read(const lumibundle_t *b, int i, void *out, size_t cap, size_t *got);
/* The entry `name` of the bundle `bytes` (NULL: its only one), neither longer than `limit`, handed to `sink` piece by
 * piece, so the decoded entry is never held whole. NULL `bytes`, a bundle there was no memory to hold, is
 * LUMIBUNDLE_ERR_SPACE. A decoder that ran may have handed bytes over before it found the entry corrupt: only
 * LUMIBUNDLE_OK makes them good. */
lumibundle_err_t lumibundle_pour_named(const void *bytes, size_t len, const lumibundle_ops_t *ops, uint32_t limit, const char *name,
                                       lumibundle_sink_t sink, void *context);
static inline lumibundle_err_t lumibundle_pour(const void *bytes, size_t len, const lumibundle_ops_t *ops, uint32_t limit,
                                               lumibundle_sink_t sink, void *context)
{
    return lumibundle_pour_named(bytes, len, ops, limit, NULL, sink, context);
}
/* The signature block, when the bundle carries one: its algorithm and bytes, over lumibundle_digest(), the bundle's id. */
bool lumibundle_signature(const lumibundle_t *b, uint16_t *algorithm, const uint8_t **signature, size_t *signature_len);
const uint8_t *lumibundle_digest(const lumibundle_t *b);
