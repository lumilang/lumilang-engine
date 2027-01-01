/* lumibundle - the LumiLang bundle reader; lumibundle.h says what it checks. Every offset is summed in 64 bits before it is
 * compared, so no field can wrap past a check. @req FMT-14 @req SEC-2 @req SEC-21 */
#include <stdint.h>
#include <string.h>

#include "lumibundle.h"

#define ALIGN 4u
#define FLAG_SIGNED 1u

static uint32_t read32(const uint8_t *p) { return (uint32_t) p[0] | (uint32_t) p[1] << 8 | (uint32_t) p[2] << 16 | (uint32_t) p[3] << 24; }
static uint16_t read16(const uint8_t *p) { return (uint16_t) (p[0] | p[1] << 8); }

const char *lumibundle_err_name(lumibundle_err_t err)
{
    static const char *const names[] = { "ok", "arg", "short", "magic", "layout", "limit", "entry", "digest",
                                         "codec", "space", "corrupt", "not-found", "refused" };
    return (unsigned) err < sizeof names / sizeof names[0] ? names[err] : "?";
}

static const uint8_t *index_at(const lumibundle_t *b, uint32_t i) { return b->base + LUMIBUNDLE_HEADER + (size_t) i * LUMIBUNDLE_ENTRY; }

static bool name_char(uint8_t c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '_'
        || c == '-' || c == '/';
}

static bool sha_matches(const lumibundle_ops_t *ops, const void *data, size_t len, const uint8_t want[LUMIBUNDLE_DIGEST])
{
    uint8_t got[LUMIBUNDLE_DIGEST];
    ops->sha256(data, len, got);
    return memcmp(got, want, LUMIBUNDLE_DIGEST) == 0;
}

/* Entry `e`'s fields against the header: in bounds, aligned, a known codec, under the caller's decoded limit. */
static lumibundle_err_t entry_bounds(const lumibundle_t *b, const uint8_t *e, const lumibundle_limits_t *limits)
{
    uint32_t name_off = read32(e), off = read32(e + 8), stored = read32(e + 12), raw = read32(e + 16);
    uint16_t name_len = read16(e + 4);
    if (read32(e + 20) || name_len == 0 || name_len > LUMIBUNDLE_MAX_NAME || (uint64_t) name_off + name_len > b->names_len
        || off % ALIGN || (uint64_t) off + stored > b->data_len || raw > b->max_raw) return LUMIBUNDLE_ERR_ENTRY;
    if (e[7] == LUMIBUNDLE_CODEC_NONE ? stored != raw : e[7] != LUMIBUNDLE_CODEC_DEFLATE) return LUMIBUNDLE_ERR_ENTRY;
    return limits && limits->max_raw && raw > limits->max_raw ? LUMIBUNDLE_ERR_LIMIT : LUMIBUNDLE_OK;
}

/* Entry `i`'s name: only name characters, and after entry i-1's, strictly. */
static bool name_ok(const lumibundle_t *b, uint32_t i)
{
    const uint8_t *e = index_at(b, i), *name = b->base + b->names_off + read32(e);
    uint16_t len = read16(e + 4);
    for (uint16_t k = 0; k < len; k++)
        if (!name_char(name[k])) return false;
    if (i == 0) return true;
    const uint8_t *p = index_at(b, i - 1), *prev = b->base + b->names_off + read32(p);
    uint16_t prev_len = read16(p + 4);
    int c = memcmp(prev, name, prev_len < len ? prev_len : len);
    return c < 0 || (c == 0 && prev_len < len);
}

/* The index, names and data end to end after the header, then the signature block the flag says, then the digest. */
static bool layout_ok(const lumibundle_t *b)
{
    uint64_t content = (uint64_t) b->data_off + b->data_len;
    if (LUMIBUNDLE_HEADER + (uint64_t) b->count * LUMIBUNDLE_ENTRY != b->names_off
        || (uint64_t) b->names_off + b->names_len != b->data_off || b->data_off % ALIGN
        || content + LUMIBUNDLE_DIGEST > b->len) return false;
    uint64_t tail = b->len - LUMIBUNDLE_DIGEST - content;
    if (!(b->flags & FLAG_SIGNED)) return tail == 0;
    return tail >= 4 && read16(b->base + b->len - LUMIBUNDLE_DIGEST - 2) + 4u == tail;
}

/* Over the format's entry count, or the caller's bytes or entries. */
static bool over_limits(const lumibundle_t *b, const lumibundle_limits_t *limits)
{
    if (b->count > LUMIBUNDLE_MAX_ENTRIES) return true;
    return limits && ((limits->max_bytes && b->len > limits->max_bytes) || (limits->max_entries && b->count > limits->max_entries));
}

/* The header's fields into `*b`, each length and offset checked against `len` and each other. */
static lumibundle_err_t read_header(lumibundle_t *b, const uint8_t *h, size_t len, const lumibundle_limits_t *limits)
{
    if (len < LUMIBUNDLE_HEADER + LUMIBUNDLE_DIGEST) return LUMIBUNDLE_ERR_SHORT;
    if (memcmp(h, LUMIBUNDLE_MAGIC, 4) || h[4] != LUMIBUNDLE_MAJOR) return LUMIBUNDLE_ERR_MAGIC;
#if SIZE_MAX > UINT32_MAX   /* a 64-bit host: lengths are 32 bits in the format */
    if (len > UINT32_MAX) return LUMIBUNDLE_ERR_LIMIT;
#endif
    *b = (lumibundle_t) { .base = h, .len = read32(h + 8), .count = read32(h + 12), .names_off = read32(h + 20),
                       .names_len = read32(h + 24), .data_off = read32(h + 28), .data_len = read32(h + 32),
                       .max_raw = read32(h + 36), .raw_total = read32(h + 40), .flags = read16(h + 6), .minor = h[5] };
    if (b->len != len || read32(h + 16) != LUMIBUNDLE_HEADER || read32(h + 44)) return LUMIBUNDLE_ERR_LAYOUT;
    if (over_limits(b, limits)) return LUMIBUNDLE_ERR_LIMIT;
    return layout_ok(b) ? LUMIBUNDLE_OK : LUMIBUNDLE_ERR_LAYOUT;
}

/* Every uncompressed entry against its sha256, once the index itself is trusted; lumibundle_read() hashes the others. */
static bool stored_ok(const lumibundle_t *b)
{
    for (uint32_t i = 0; i < b->count; i++) {
        lumibundle_entry_t e;
        lumibundle_entry(b, (int) i, &e);
        if (e.codec == LUMIBUNDLE_CODEC_NONE && !sha_matches(b->ops, e.stored, e.stored_len, e.sha256)) return false;
    }
    return true;
}

lumibundle_err_t lumibundle_open(lumibundle_t *b, const void *bytes, size_t len, const lumibundle_ops_t *ops,
                           const lumibundle_limits_t *limits)
{
    if (!b || !bytes || !ops || !ops->sha256) return LUMIBUNDLE_ERR_ARG;
    memset(b, 0, sizeof *b);
    lumibundle_err_t err = read_header(b, bytes, len, limits);
    b->ops = ops;
    for (uint32_t i = 0; i < b->count && err == LUMIBUNDLE_OK; i++) {
        err = entry_bounds(b, index_at(b, i), limits);
        if (err == LUMIBUNDLE_OK && !name_ok(b, i)) err = LUMIBUNDLE_ERR_ENTRY;
    }
    if (err == LUMIBUNDLE_OK && !sha_matches(ops, b->base, b->data_off, b->base + b->len - LUMIBUNDLE_DIGEST)) err = LUMIBUNDLE_ERR_DIGEST;
    if (err == LUMIBUNDLE_OK && !stored_ok(b)) err = LUMIBUNDLE_ERR_ENTRY;
    if (err != LUMIBUNDLE_OK) memset(b, 0, sizeof *b);
    return err;
}

bool lumibundle_entry(const lumibundle_t *b, int i, lumibundle_entry_t *out)
{
    if (!b || !b->base || i < 0 || (uint32_t) i >= b->count || !out) return false;
    const uint8_t *e = index_at(b, (uint32_t) i);
    *out = (lumibundle_entry_t) { .name = (const char *) b->base + b->names_off + read32(e), .name_len = read16(e + 4),
                               .role = e[6], .codec = e[7], .stored_len = read32(e + 12), .raw_len = read32(e + 16),
                               .stored = b->base + b->data_off + read32(e + 8), .sha256 = e + 24 };
    return true;
}

/* @cost O(log n) name compares */
int lumibundle_find(const lumibundle_t *b, const char *name, size_t name_len)
{
    if (!b || !b->base || !name || name_len == 0 || name_len > LUMIBUNDLE_MAX_NAME) return -1;
    uint32_t low = 0, high = b->count;
    while (low < high) {
        uint32_t mid = low + (high - low) / 2;
        lumibundle_entry_t e;
        lumibundle_entry(b, (int) mid, &e);
        int c = memcmp(e.name, name, e.name_len < name_len ? e.name_len : name_len);
        if (c == 0) c = e.name_len < name_len ? -1 : e.name_len > name_len;
        if (c == 0) return (int) mid;
        if (c < 0) low = mid + 1;
        else high = mid;
    }
    return -1;
}

int lumibundle_find_sha(const lumibundle_t *b, const char *src, size_t src_len)
{
    static const char prefix[] = "sha256:";
    if (!src || src_len != sizeof prefix - 1 + 64 || memcmp(src, prefix, sizeof prefix - 1)) return -1;
    char name[7 + 64] = "assets/";
    memcpy(name + 7, src + sizeof prefix - 1, 64);
    return lumibundle_find(b, name, sizeof name);
}

const void *lumibundle_view(const lumibundle_t *b, int i, size_t *len)
{
    lumibundle_entry_t e;
    if (!lumibundle_entry(b, i, &e) || e.codec != LUMIBUNDLE_CODEC_NONE) return NULL;
    if (len) *len = e.raw_len;
    return e.stored;
}

/* Entry `e` into `out`, or with no `out` to `sink`. Out of line: both readers call the one copy. */
static __attribute__((noinline)) lumibundle_err_t decode(const lumibundle_t *b, const lumibundle_entry_t *e, void *out, lumibundle_sink_t sink, void *context)
{
    if (e->codec == LUMIBUNDLE_CODEC_NONE) {
        if (out) memcpy(out, e->stored, e->raw_len);
        else if (!sink(context, (const char *) e->stored, e->raw_len)) return LUMIBUNDLE_ERR_REFUSED;
        return LUMIBUNDLE_OK;
    }
    if (!b->ops->inflate) return LUMIBUNDLE_ERR_CODEC;
    if (!sha_matches(b->ops, e->stored, e->stored_len, e->sha256)) return LUMIBUNDLE_ERR_CORRUPT;
    long n = b->ops->inflate(out, e->raw_len, e->stored, e->stored_len, sink, context);
    if (n < 0) return (lumibundle_err_t) -n;
    return (uint32_t) n == e->raw_len ? LUMIBUNDLE_OK : LUMIBUNDLE_ERR_CORRUPT;
}

lumibundle_err_t lumibundle_read(const lumibundle_t *b, int i, void *out, size_t cap, size_t *got)
{
    lumibundle_entry_t e;
    if (got) *got = 0;
    if (!out) return LUMIBUNDLE_ERR_ARG;
    if (!lumibundle_entry(b, i, &e)) return LUMIBUNDLE_ERR_NOT_FOUND;
    if (cap < e.raw_len) return LUMIBUNDLE_ERR_SPACE;
    lumibundle_err_t err = decode(b, &e, out, NULL, NULL);
    if (got && err == LUMIBUNDLE_OK) *got = e.raw_len;
    return err;
}

lumibundle_err_t lumibundle_pour_named(const void *bytes, size_t len, const lumibundle_ops_t *ops, uint32_t limit, const char *name,
                                       lumibundle_sink_t sink, void *context)
{
    const lumibundle_limits_t limits = { .max_bytes = limit, .max_raw = limit };
    lumibundle_t b;
    lumibundle_entry_t e;
    lumibundle_err_t err = bytes ? lumibundle_open(&b, bytes, len, ops, &limits) : len > limit ? LUMIBUNDLE_ERR_LIMIT : LUMIBUNDLE_ERR_SPACE;
    if (err != LUMIBUNDLE_OK) return err;
    int index = name ? lumibundle_find(&b, name, strlen(name)) : b.count == 1 ? 0 : -1;
    if (lumibundle_entry(&b, index, &e)) return decode(&b, &e, NULL, sink, context);
    return name ? LUMIBUNDLE_ERR_NOT_FOUND : LUMIBUNDLE_ERR_ENTRY;
}

bool lumibundle_signature(const lumibundle_t *b, uint16_t *algorithm, const uint8_t **signature, size_t *signature_len)
{
    if (!b || !b->base || !(b->flags & FLAG_SIGNED)) return false;
    const uint8_t *foot = b->base + b->len - LUMIBUNDLE_DIGEST - 4;
    size_t n = read16(foot + 2);
    if (algorithm) *algorithm = read16(foot);
    if (signature) *signature = foot - n;
    if (signature_len) *signature_len = n;
    return true;
}

const uint8_t *lumibundle_digest(const lumibundle_t *b)
{
    return b && b->base ? b->base + b->len - LUMIBUNDLE_DIGEST : NULL;
}
