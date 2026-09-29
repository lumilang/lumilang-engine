/*
 * luminode — LwJSON's stream parser to a flat typed node array. See luminode.h.
 *
 * @req FMT-2
 * @req CAP-3
 * @req SEC-7
 * @req CAP-6
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "luminode.h"
#if defined(ESP_PLATFORM) || __has_include("esp_heap_caps.h")
#define LUMINODE_HEAP_CAPS 1   /* the device, or the host's shim and its settable heap */
#include "esp_heap_caps.h"
#endif

/* LwJSON's stream parser is one file with no other dependency, compiled into
 * this translation unit so a recipe that builds luminode.c needs only its
 * include path (panel/main/deps/lwjson.json, REG-7). */
#define LWJSON_IGNORE_USER_OPTS
#define LWJSON_CFG_STREAM_STACK_SIZE        (2 * LUMINODE_MAX_DEPTH + 2)
#define LWJSON_CFG_STREAM_KEY_MAX_LEN       1   /* names are read from the input, not its stack */
#define LWJSON_CFG_STREAM_STRING_MAX_LEN    128
#define LWJSON_CFG_STREAM_PRIMITIVE_MAX_LEN LUMINODE_MAX_NUMBER
#include "../lwjson/lwjson_stream.c"

/* The generated header sizes `key` and `vocab` at one byte each. If the schema
 * ever outgrows that, this fails at compile time rather than silently
 * truncating an id. */
#if LUMIK__COUNT > 255 || LUMIVV__COUNT > 255
#error "lumilang_ids.h has outgrown luminode_t's one-byte key/vocab fields"
#endif

const char *luminode_strerror(luminode_err_t e)
{
    switch (e) {
    case LUMINODE_OK:        return "ok";
    case LUMINODE_E_SYNTAX:  return "not well-formed JSON";
    case LUMINODE_E_TOO_BIG: return "over a documented limit (text or value count)";
    case LUMINODE_E_TOO_DEEP:return "nested deeper than LUMINODE_MAX_DEPTH";
    case LUMINODE_E_NOMEM:   return "out of memory";
    }
    return "?";
}

/* ------------------------------------------------ what LwJSON does not check */

static int hex4(const char *p, unsigned *out);

/* The low half of a surrogate pair after a high one at s[i]: 12, or 0. */
static unsigned pair_len(const char *s, unsigned len, unsigned i)
{
    unsigned lo;
    if (i + 12 > len || s[i + 6] != '\\' || s[i + 7] != 'u' || !hex4(s + i + 8, &lo)) return 0;
    return lo >= 0xDC00 && lo <= 0xDFFF ? 12u : 0u;
}

/* One escape at s[i]: its length, or 0. \u0000 and an unpaired surrogate are
 * refused, a pair is one escape of twelve bytes. @req SEC-7 */
static unsigned escape_len(const char *s, unsigned len, unsigned i)
{
    unsigned cp;
    if (i + 1 >= len) return 0;
    if (s[i + 1] != 'u') return s[i + 1] && strchr("\"\\/bfnrt", s[i + 1]) ? 2u : 0u;
    if (i + 6 > len || !hex4(s + i + 2, &cp) || cp == 0 || (cp >= 0xDC00 && cp <= 0xDFFF)) return 0;
    return cp >= 0xD800 && cp <= 0xDBFF ? pair_len(s, len, i) : 6u;
}

/* One UTF-8 sequence at p[i]: its length, or 0 for a truncated, overlong,
 * surrogate or past-U+10FFFF encoding (RFC 3629). @req SEC-7 */
static unsigned utf8_len(const unsigned char *p, unsigned len, unsigned i)
{
    unsigned c = p[i], n, lo = 0x80, hi = 0xBF;
    if (c >= 0xC2 && c <= 0xDF) n = 1;
    else if (c >= 0xE0 && c <= 0xEF) { n = 2; lo = c == 0xE0 ? 0xA0 : 0x80; hi = c == 0xED ? 0x9F : 0xBF; }
    else if (c >= 0xF0 && c <= 0xF4) { n = 3; lo = c == 0xF0 ? 0x90 : 0x80; hi = c == 0xF4 ? 0x8F : 0xBF; }
    else return 0;
    if (i + n >= len) return 0;
    for (unsigned k = 1; k <= n; k++) {
        if (p[i + k] < lo || p[i + k] > hi) return 0;
        lo = 0x80; hi = 0xBF;
    }
    return n + 1;
}

/* A string body as it appears between the quotes: no control byte, no NUL,
 * valid escapes, valid UTF-8. The index of the first byte that breaks that,
 * or `len`. The span is kept raw. @req SEC-7 */
static unsigned string_bad(const char *s, unsigned len)
{
    const unsigned char *p = (const unsigned char *) s;
    for (unsigned i = 0; i < len;) {
        unsigned n = 1;
        if (p[i] < 0x20) return i;
        if (p[i] == '\\') n = escape_len(s, len, i);
        else if (p[i] >= 0x80) n = utf8_len(p, len, i);
        if (!n) return i;
        i += n;
    }
    return len;
}

static unsigned digits(const char *p, unsigned len, unsigned i)
{
    while (i < len && p[i] >= '0' && p[i] <= '9') i++;
    return i;
}

/* RFC 8259's number grammar; LwJSON takes any run of non-delimiters. */
static int number_ok(const char *p, unsigned len)
{
    unsigned i = len && p[0] == '-', d;
    if (i >= len || p[i] < '0' || p[i] > '9') return 0;
    i = p[i] == '0' ? i + 1 : digits(p, len, i);
    if (i < len && p[i] == '.') {
        d = digits(p, len, ++i);
        if (d == i) return 0;
        i = d;
    }
    if (i < len && (p[i] | 0x20) == 'e') {
        if (++i < len && (p[i] == '+' || p[i] == '-')) i++;
        d = digits(p, len, i);
        if (d == i) return 0;
        i = d;
    }
    return i == len;
}

/* A JSON number is an integer for our purposes when it has no '.', no
 * exponent, and fits in int32_t. Everything else keeps its span and no
 * floating point is touched. */
static int int_of_span(const char *p, unsigned len, int32_t *out)
{
    unsigned i = 0;
    int neg = 0;
    long long v = 0;
    if (len == 0 || len > 11) return 0;
    if (p[0] == '-') { neg = 1; i = 1; if (len == 1) return 0; }
    if (p[i] == '0' && len - i > 1) return 0;        /* JSON forbids 007 */
    for (; i < len; i++) {
        if (p[i] < '0' || p[i] > '9') return 0;      /* '.', 'e', 'E', junk */
        v = v * 10 + (p[i] - '0');
        if (v > 2147483648LL) return 0;
    }
    if (neg) v = -v;
    if (v < -2147483648LL || v > 2147483647LL) return 0;
    *out = (int32_t) v;
    return 1;
}

/* "N[.fff]mm" as thousandths of a millimetre; false when it has more than
 * three decimals or does not fit, and the span is kept instead. */
static int mm_milli(const char *p, unsigned len, uint32_t *out)
{
    uint64_t v = 0;
    unsigned i = 0, dec = 0;
    for (; i < len && p[i] >= '0' && p[i] <= '9'; i++) {
        v = v * 10u + (unsigned) (p[i] - '0');
        if (v > 4294967u) return 0;
    }
    v *= 1000u;
    if (i < len && p[i] == '.') {
        unsigned scale = 100;
        for (i++; i < len && p[i] >= '0' && p[i] <= '9'; i++, dec++) {
            if (dec == 3) return 0;
            v += (uint64_t) (p[i] - '0') * scale;
            scale /= 10;
        }
    }
    if (v > 0x7fffffffu) return 0;
    *out = (uint32_t) v;
    return 1;
}

static unsigned hex_digit(char ch)
{
    return ch <= '9' ? (unsigned) (ch - '0') : (unsigned) ((ch | 0x20) - 'a' + 10);
}

/* A classified string's value goes in the node where it fits: a word as its
 * id, a length as a number, a colour as RGB. Returns 1 when held so; 0 when
 * the span is pooled under *type. */
static int held_in_node(int vkey, const char *p, unsigned len, unsigned *type, uint32_t *v)
{
    int vocab = vkey > LUMIK_UNKNOWN ? lumilang_classify(vkey, p, len) : LUMIVV_FREE;
    *v = 0;
    *type = LUMIN_STRING;
    if (vocab > LUMIVV_FREE && vocab < LUMIVV_PX) { *v = (uint32_t) vocab; *type = LUMINODE_STRING_WORD; return 1; }
    if (vocab == LUMIVV_MM && mm_milli(p, len - 2, v)) { *type = LUMINODE_STRING_MM; return 1; }
    if (vocab == LUMIVV_PCT) {
        for (unsigned i = 0; i + 1 < len; i++) *v = *v * 10u + (unsigned) (p[i] - '0');
        *type = LUMINODE_STRING_PCT;
        return 1;
    }
    if (vocab == LUMIVV_HEX) {
        for (unsigned i = 1; i < len; i++) *v = (*v << 4) | hex_digit(p[i]);
        *type = LUMINODE_STRING_HEX;
        return 1;
    }
    if (vocab == LUMIVV_PX) *type = LUMINODE_STRING_PX;
    else if (vocab == LUMIVV_MM) *type = LUMINODE_STRING_MM_SPAN;
    return 0;
}

/* ------------------------------------------------------------ the builder */

/* An open object or array. */
typedef struct {
    uint16_t h, prev;
    uint8_t  obj, vkey;
} frame_t;

typedef struct { uint16_t off, len; } slot_t;   /* len == 0xFFFF: empty */

#define POOL_BLOCK_MAX (4096u >> LUMINODE_POOL_SHIFT)   /* chunks in a shared pool block */

/* Everything a parse holds that the document does not keep. The document is
 * built in place, chunk by chunk, and nothing is copied at the end. @req CAP-6 */
struct luminode_stream {
    lwjson_stream_parser_t jsp;
    luminode_doc_t   *doc;
    luminode_err_t    err;
    luminode_pos_t    at, str_at, err_at;   /* the byte being read, the open quote, the refusal */
    char           last;                 /* the last byte seen between tokens */
    unsigned       node_tab, pool_tab, unk_cap;
    unsigned       blk_chunks, packed;      /* the last pool block's size; pool bytes without padding */
    slot_t        *slot;
    unsigned       nslot, used;
    char          *s;                    /* a key or string that came in parts */
    unsigned       s_len, s_cap;
    int            depth, root_seen, have_key, key_id, key_esc, cur_vkey;
    uint16_t       key_pool, key_len;
    frame_t        st[LUMINODE_MAX_DEPTH];
};

/* The first refusal, and where it was: the byte being read unless told. */
static int fail_at(luminode_stream_t *b, luminode_err_t e, luminode_pos_t at)
{
    if (!b->err) { b->err = e; b->err_at = at; }
    return 0;
}

static int fail(luminode_stream_t *b, luminode_err_t e) { return fail_at(b, e, b->at); }

/* `pos` moved `n` bytes along one line. */
static luminode_pos_t along(luminode_pos_t pos, long n)
{
    pos.col = (unsigned) ((long) pos.col + n);
    pos.offset = (size_t) ((long) pos.offset + n);
    return pos;
}

/* A key's or string's bytes refused where the first bad one sits: strings hold
 * no raw newline, so it is on the open quote's line. */
static int text_ok(luminode_stream_t *b, const char *p, unsigned n)
{
    unsigned bad = string_bad(p, n);
    return bad == n || fail_at(b, LUMINODE_E_SYNTAX, along(b->str_at, (long) bad + 1));
}

static size_t heap_free_now(void)
{
#ifdef LUMINODE_HEAP_CAPS
    return heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
#else
    return SIZE_MAX;
#endif
}

size_t (*luminode_heap_free)(void) = heap_free_now;

/* Room for `n` more bytes above the reserve, or a refusal: the document
 * gives way, never the connection or the renderer. @req CAP-6 */
static int mem_ok(luminode_stream_t *b, size_t n)
{
    size_t free_now = luminode_heap_free();
    return (free_now > n && free_now - n >= LUMINODE_HEAP_RESERVE) || fail(b, LUMINODE_E_NOMEM);
}

/* Doubles `*tab` (entries of `size` bytes) until it holds `need`. */
static int grow(luminode_stream_t *b, void *tab, unsigned *cap, unsigned need, size_t size)
{
    if (need <= *cap) return 1;
    unsigned c = *cap ? *cap : 4u;
    while (c < need) c *= 2u;
    void *t = mem_ok(b, c * size) ? realloc(*(void **) tab, c * size) : NULL;   /* a move holds both */
    if (!t) return fail(b, LUMINODE_E_NOMEM);
    *(void **) tab = t;
    *cap = c;
    return 1;
}

static uint32_t span_hash(const char *p, unsigned n)
{
    uint32_t h = 2166136261u;
    for (unsigned i = 0; i < n; i++) h = (h ^ (unsigned char) p[i]) * 16777619u;
    return h;
}

/* The slot holding this span, or the empty one it would go in; NULL past a
 * short probe, so crafted collisions cost a missed dedup, not O(n^2) time. */
static slot_t *slot_find(const luminode_doc_t *d, slot_t *tab, unsigned nslot, const char *p, unsigned n)
{
    unsigned at = span_hash(p, n) & (nslot - 1u);
    for (unsigned probe = 0; tab[at].len != 0xFFFF; at = (at + 1u) & (nslot - 1u)) {
        if (tab[at].len == n && !memcmp(luminode_pool_at(d, tab[at].off), p, n)) break;
        if (++probe == 32) return NULL;
    }
    return &tab[at];
}

static int slots_grow(luminode_stream_t *b)
{
    unsigned n = b->nslot ? b->nslot * 2u : 64u;
    slot_t *t = mem_ok(b, n * sizeof *t) ? malloc(n * sizeof *t) : NULL;
    if (!t) return fail(b, LUMINODE_E_NOMEM);
    memset(t, 0xFF, n * sizeof *t);
    for (unsigned i = 0; i < b->nslot; i++) {
        if (b->slot[i].len == 0xFFFF) continue;
        slot_t *s = slot_find(b->doc, t, n, luminode_pool_at(b->doc, b->slot[i].off), b->slot[i].len);
        if (s) *s = b->slot[i];
    }
    free(b->slot);
    b->slot = t;
    b->nslot = n;
    return 1;
}

/* A new pool block after the last: twice the last (256 B .. 4 KB), or what
 * `n` needs. The last block's unused tail is padding. */
static int pool_block(luminode_stream_t *b, unsigned n)
{
    luminode_doc_t *d = b->doc;
    unsigned k = d->pool_chunks, m = b->blk_chunks ? b->blk_chunks * 2u : 1u;
    if (m > POOL_BLOCK_MAX) m = POOL_BLOCK_MAX;
    if (m << LUMINODE_POOL_SHIFT < n) m = (n + LUMINODE_POOL_CHUNK - 1u) >> LUMINODE_POOL_SHIFT;
    if ((k + m) << LUMINODE_POOL_SHIFT > LUMINODE_MAX_POOL + 1u) return fail(b, LUMINODE_E_TOO_BIG);
    if (!grow(b, &d->pool, &b->pool_tab, k + m, sizeof *d->pool)) return 0;
    char *block = mem_ok(b, (size_t) m << LUMINODE_POOL_SHIFT) ? calloc(m, LUMINODE_POOL_CHUNK) : NULL;
    if (!block) return fail(b, LUMINODE_E_NOMEM);
    for (unsigned j = 0; j < m; j++) d->pool[k + j] = block + (j << LUMINODE_POOL_SHIFT) + !j;
    d->pool_chunks = (uint16_t) (k + m);
    d->text_len = (uint16_t) (k << LUMINODE_POOL_SHIFT);
    b->blk_chunks = m;
    return 1;
}

/* `n` contiguous pool bytes. A string never leaves its block, so a pointer
 * into the pool is a C string; it may cross a chunk inside one. */
static int pool_place(luminode_stream_t *b, unsigned n, uint16_t *off)
{
    luminode_doc_t *d = b->doc;
    if (d->text_len + n > (unsigned) d->pool_chunks << LUMINODE_POOL_SHIFT && !pool_block(b, n)) return 0;
    if (d->text_len + n > LUMINODE_MAX_POOL) return fail(b, LUMINODE_E_TOO_BIG);
    *off = d->text_len;
    d->text_len = (uint16_t) (d->text_len + n);
    b->packed += n;
    return 1;
}

/* One span's pool offset: the first equal span's, or a new NUL-terminated
 * copy. @req CAP-5 */
static int pool_ref(luminode_stream_t *b, const char *p, unsigned n, uint16_t *off)
{
    if ((b->used + 1u) * 4u > b->nslot * 3u && !slots_grow(b)) return 0;
    slot_t *s = slot_find(b->doc, b->slot, b->nslot, p, n);
    if (s && s->len != 0xFFFF) { *off = s->off; return 1; }
    if (!pool_place(b, n + 1u, off)) return 0;
    char *dst = (char *) luminode_pool_at(b->doc, *off);
    memcpy(dst, p, n);
    dst[n] = '\0';
    if (s) { *s = (slot_t) { *off, (uint16_t) n }; b->used++; }
    return 1;
}

static int unknown_add(luminode_stream_t *b, uint16_t h, uint16_t off, uint16_t len)
{
    luminode_doc_t *d = b->doc;
    if (!grow(b, &d->unknown, &b->unk_cap, d->n_unknown + 1u, sizeof *d->unknown)) return 0;
    d->unknown[d->n_unknown++] = (luminode_unknown_t) { h, off, len };
    return 1;
}

/* Why a value may not start here, or LUMINODE_OK. */
static luminode_err_t value_refused(const luminode_stream_t *b, const frame_t *f)
{
    if ((!f && b->root_seen) || (f && f->obj && !b->have_key)) return LUMINODE_E_SYNTAX;
    if (b->depth >= LUMINODE_MAX_DEPTH) return LUMINODE_E_TOO_DEEP;
    return b->doc->n > LUMINODE_MAX_NODES ? LUMINODE_E_TOO_BIG : LUMINODE_OK;
}

/* Node `h`, allocating its chunk when it is the first of one. */
static luminode_t *node_new(luminode_stream_t *b, uint16_t h)
{
    luminode_doc_t *d = b->doc;
    unsigned k = (unsigned) h >> LUMINODE_NODE_SHIFT;
    if (k == d->node_chunks) {
        if (!grow(b, &d->node, &b->node_tab, k + 1u, sizeof *d->node)) return NULL;
        if (!mem_ok(b, LUMINODE_NODE_CHUNK * sizeof(luminode_t))) return NULL;
        if (!(d->node[k] = calloc(LUMINODE_NODE_CHUNK, sizeof(luminode_t)))) { fail(b, LUMINODE_E_NOMEM); return NULL; }
        d->node_chunks++;
    }
    luminode_t *n = luminode_nd(d, h);
    memset(n, 0, sizeof *n);
    return n;
}

/* Node `h` made, keyed and linked under its parent. */
static int node_link(luminode_stream_t *b, frame_t *f, uint16_t h, int key)
{
    luminode_t *n = node_new(b, h);
    if (!n) return 0;
    b->doc->n++;
    n->key = (uint8_t) key;
    if (b->have_key && b->key_esc) n->meta = LUMINODE_F_KEY_ESC;
    if (f && f->prev) luminode_nd(b->doc, f->prev)->sib = h;
    else if (f) {
        luminode_t *parent = luminode_nd(b->doc, f->h);
        parent->meta |= LUMINODE_F_CHILD;
        parent->payload = h;
    }
    if (f) f->prev = h;
    return 1;
}

/* A value starts: depth, count, link to its parent, its key. 0 on failure. */
static uint16_t value_begin(luminode_stream_t *b)
{
    frame_t *f = b->depth ? &b->st[b->depth - 1] : NULL;
    luminode_err_t why = b->err ? b->err : value_refused(b, f);
    if (why) return (uint16_t) fail(b, why);
    uint16_t h = b->doc->n;
    int key = f && f->obj ? b->key_id : LUMIK_NONE;
    if (!node_link(b, f, h, key)) return 0;
    /* Entered as its value starts, so the table stays sorted by node. */
    if (key == LUMIK_UNKNOWN && !unknown_add(b, h, b->key_pool, b->key_len)) return 0;
    b->cur_vkey = f ? (f->obj ? b->key_id : f->vkey) : LUMIK_NONE;
    b->have_key = 0;
    b->root_seen = 1;
    return h;
}

static void value_set(luminode_stream_t *b, uint16_t h, unsigned type, uint32_t payload)
{
    luminode_t *n = luminode_nd(b->doc, h);
    n->meta = (uint8_t) ((n->meta & ~LUMINODE_TYPE_MASK) | type);
    n->payload = payload;
}

static void on_container(luminode_stream_t *b, int obj)
{
    uint16_t h = value_begin(b);
    if (!h) return;
    luminode_nd(b->doc, h)->meta |= obj ? LUMIN_OBJECT : LUMIN_ARRAY;
    b->st[b->depth++] = (frame_t) { h, 0, (uint8_t) obj, (uint8_t) b->cur_vkey };
}

static void on_end(luminode_stream_t *b)
{
    if (!b->depth || b->have_key) { fail(b, LUMINODE_E_SYNTAX); return; }
    b->depth--;
}

static void on_key(luminode_stream_t *b, const char *p, unsigned n)
{
    if (!b->depth || !b->st[b->depth - 1].obj || b->have_key) {
        fail(b, LUMINODE_E_SYNTAX);
        return;
    }
    if (!text_ok(b, p, n)) return;
    b->key_id = lumilang_key_id(p, n);
    b->key_esc = memchr(p, '\\', n) != NULL;
    b->key_len = (uint16_t) n;
    if (b->key_id == LUMIK_UNKNOWN && !pool_ref(b, p, n, &b->key_pool)) return;
    b->have_key = 1;
}

static void on_string(luminode_stream_t *b, const char *p, unsigned n)
{
    if (!text_ok(b, p, n)) return;
    uint16_t h = value_begin(b), off;
    unsigned type;
    uint32_t v;
    if (!h) return;
    if (memchr(p, '\\', n)) {                 /* kept raw and flagged, never classified */
        if (pool_ref(b, p, n, &off)) value_set(b, h, LUMIN_STRING | LUMINODE_F_ESCAPED, off | ((uint32_t) n << 16));
        return;
    }
    if (held_in_node(b->cur_vkey, p, n, &type, &v)) { value_set(b, h, type, v); return; }
    if (pool_ref(b, p, n, &off)) value_set(b, h, type, off | ((uint32_t) n << 16));
}

static void on_number(luminode_stream_t *b, const char *p, unsigned n)
{
    int32_t v;
    uint16_t off;
    if (!number_ok(p, n)) { fail_at(b, LUMINODE_E_SYNTAX, along(b->at, -(long) n)); return; }
    uint16_t h = value_begin(b);
    if (!h) return;
    if (int_of_span(p, n, &v)) value_set(b, h, LUMIN_INT, (uint32_t) v);
    else if (pool_ref(b, p, n, &off)) value_set(b, h, LUMIN_NUMBER, off | ((uint32_t) n << 16));
}

static void on_literal(luminode_stream_t *b, unsigned type)
{
    uint16_t h = value_begin(b);
    if (h) value_set(b, h, type, 0);
}

/* ------------------------------------------------------- driving LwJSON */

/* A key or string arrives in LwJSON-buffer-sized parts; it is gathered here
 * whole, because a piece boundary may fall anywhere in it. */
static int gather(luminode_stream_t *b, const char *p, unsigned n)
{
    if (b->s_len + n > LUMINODE_MAX_POOL) return fail(b, LUMINODE_E_TOO_BIG);
    if (b->s_len + n > b->s_cap) {
        unsigned cap = b->s_cap ? b->s_cap * 2u : 2u * sizeof b->jsp.data.str.buff;
        while (cap < b->s_len + n) cap *= 2u;
        char *t = mem_ok(b, cap) ? realloc(b->s, cap) : NULL;
        if (!t) return fail(b, LUMINODE_E_NOMEM);
        b->s = t;
        b->s_cap = cap;
    }
    memcpy(b->s + b->s_len, p, n);
    b->s_len += n;
    return 1;
}

static void on_text(luminode_stream_t *b, const lwjson_stream_parser_t *jsp, int key)
{
    const char *p = jsp->data.str.buff;
    unsigned n = (unsigned) jsp->data.str.buff_pos;
    if (b->s_len || !jsp->data.str.is_last) {       /* in parts: gather it whole */
        if (!gather(b, p, n) || !jsp->data.str.is_last) return;
        p = b->s;
        n = b->s_len;
        b->s_len = 0;
    }
    if (key) on_key(b, p, n);
    else on_string(b, p, n);
}

static void on_event(lwjson_stream_parser_t *jsp, lwjson_stream_type_t type)
{
    luminode_stream_t *b = lwjson_stream_get_user_data(jsp);
    if (b->err) return;
    switch (type) {
    case LWJSON_STREAM_TYPE_OBJECT: on_container(b, 1); break;
    case LWJSON_STREAM_TYPE_ARRAY:  on_container(b, 0); break;
    case LWJSON_STREAM_TYPE_OBJECT_END:
    case LWJSON_STREAM_TYPE_ARRAY_END: on_end(b); break;
    case LWJSON_STREAM_TYPE_KEY:    on_text(b, jsp, 1); break;
    case LWJSON_STREAM_TYPE_STRING: on_text(b, jsp, 0); break;
    case LWJSON_STREAM_TYPE_NUMBER: on_number(b, jsp->data.prim.buff, (unsigned) jsp->data.prim.buff_pos); break;
    case LWJSON_STREAM_TYPE_TRUE:  on_literal(b, LUMIN_TRUE); break;
    case LWJSON_STREAM_TYPE_FALSE: on_literal(b, LUMIN_FALSE); break;
    case LWJSON_STREAM_TYPE_NULL:  on_literal(b, LUMIN_NULL); break;
    default: break;
    }
}

/* What LwJSON lets through between tokens: a form feed, which RFC 8259 does
 * not count as white space, and a comma just before a close. @req SEC-7 */
static int between_tokens_ok(char ch, char *last)
{
    if (ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r') return 1;
    if (ch == '\f' || ((ch == '}' || ch == ']') && *last == ',')) return 0;
    *last = ch;
    return 1;
}

static luminode_err_t stream_error(const lwjson_stream_parser_t *jsp, lwjsonr_t r)
{
    if (r == lwjsonERRMEM) return LUMINODE_E_TOO_DEEP;
    if (jsp->parse_state == LWJSON_STREAM_STATE_PARSING_PRIMITIVE
        && jsp->data.prim.buff_pos + 1 >= sizeof jsp->data.prim.buff) return LUMINODE_E_TOO_BIG;
    return LUMINODE_E_SYNTAX;
}

/* ----------------------------------------------------------- the stream */

luminode_stream_t *luminode_stream_new(void)
{
    if (luminode_heap_free() < LUMINODE_HEAP_RESERVE + sizeof(luminode_stream_t) + sizeof(luminode_doc_t)) return NULL;
    luminode_stream_t *b = calloc(1, sizeof *b);
    luminode_doc_t *d = calloc(1, sizeof *d);
    if (!b || !d) { free(b); free(d); return NULL; }
    b->doc = d;
    d->n = 1;                                   /* index 0 is LUMIN_NONE */
    b->at = (luminode_pos_t) { 1, 1, 0 };
    lwjson_stream_init(&b->jsp, on_event);
    lwjson_stream_set_user_data(&b->jsp, b);
    return b;
}

/* Refuses as early as the bytes allow: a limit, a syntax error or a SEC-7
 * refusal stops the feed, and every later call returns false at once. */
bool luminode_stream_feed(luminode_stream_t *b, const char *p, size_t n)
{
    if (b->err) return false;
    for (size_t i = 0; i < n && !b->err; i++) {
        bool in_str = b->jsp.parse_state == LWJSON_STREAM_STATE_PARSING_STRING;
        if (!in_str && !between_tokens_ok(p[i], &b->last)) return fail(b, LUMINODE_E_SYNTAX);
        if (!in_str && p[i] == '"') b->str_at = b->at;
        lwjsonr_t r = lwjson_stream_parse(&b->jsp, p[i]);
        if (r != lwjsonSTREAMINPROG && r != lwjsonSTREAMDONE && r != lwjsonSTREAMWAITFIRSTCHAR)
            fail(b, stream_error(&b->jsp, r));
        b->at = p[i] == '\n' ? (luminode_pos_t) { b->at.line + 1, 1, b->at.offset + 1 } : along(b->at, 1);
    }
    return !b->err;
}

/* The pool's last allocation, cut to the bytes used: an in-place shrink,
 * so nothing is copied. */
static void trim_pool(luminode_doc_t *d)
{
    unsigned used = (d->text_len + LUMINODE_POOL_CHUNK - 1u) >> LUMINODE_POOL_SHIFT, k = used;
    if (!used) return;
    d->pool_chunks = (uint16_t) used;
    while (!((uintptr_t) d->pool[--k] & 1u)) {}
    char *base = d->pool[k] - 1, *t = realloc(base, d->text_len - (k << LUMINODE_POOL_SHIFT));
    if (!t || t == base) return;
    for (unsigned j = k; j < used; j++) d->pool[j] = t + ((j - k) << LUMINODE_POOL_SHIFT) + (j == k);
}

/* Tables, the last node chunk, the pool and the unknown list, trimmed to
 * what the document holds. */
static void trim(luminode_doc_t *d)
{
    void *t;
    unsigned last = d->node_chunks - 1u, used = d->n - (last << LUMINODE_NODE_SHIFT);
    if ((t = realloc(d->node[last], used * sizeof(luminode_t)))) d->node[last] = t;
    trim_pool(d);
    if ((t = realloc(d->node, d->node_chunks * sizeof *d->node))) d->node = t;
    if (d->pool_chunks && (t = realloc(d->pool, d->pool_chunks * sizeof *d->pool))) d->pool = t;
    if (d->n_unknown && (t = realloc(d->unknown, d->n_unknown * sizeof *d->unknown))) d->unknown = t;
}

luminode_doc_t *luminode_stream_finish_at(luminode_stream_t *b, luminode_err_t *err, luminode_pos_t *at)
{
    luminode_err_t dummy;
    luminode_pos_t where;
    if (!err) err = &dummy;
    if (!at) at = &where;
    *at = (luminode_pos_t) { 0, 0, 0 };
    if (!b) { *err = LUMINODE_E_NOMEM; return NULL; }
    if (!b->err && (b->depth || !b->root_seen)) fail(b, LUMINODE_E_SYNTAX);
    luminode_doc_t *d = b->doc;
    *err = b->err;
    if (b->err) *at = b->err_at;
    free(b->slot);
    free(b->s);
    free(b);
    if (*err) { luminode_free(d); return NULL; }
    trim(d);
    return d;
}

luminode_doc_t *luminode_stream_finish(luminode_stream_t *b, luminode_err_t *err)
{
    return luminode_stream_finish_at(b, err, NULL);
}

void luminode_stream_abort(luminode_stream_t *b)
{
    luminode_err_t ignored;
    if (b) { fail(b, LUMINODE_E_SYNTAX); luminode_stream_finish(b, &ignored); }
}

/* The stream parser fed the whole text in one piece. The input may leave as
 * soon as this returns. @req FMT-2 @req CAP-3 @req CAP-5 */
luminode_doc_t *luminode_parse_at(const char *text, size_t len, luminode_err_t *err, luminode_pos_t *at)
{
    luminode_err_t dummy;
    if (!err) err = &dummy;
    if (!text) { *err = LUMINODE_E_SYNTAX; return NULL; }
    luminode_stream_t *b = luminode_stream_new();
    if (b) luminode_stream_feed(b, text, len);
    return luminode_stream_finish_at(b, err, at);
}

luminode_doc_t *luminode_parse(const char *text, size_t len, luminode_err_t *err)
{
    return luminode_parse_at(text, len, err, NULL);
}

void luminode_free(luminode_doc_t *d)
{
    if (!d) return;
    for (unsigned k = 0; k < d->node_chunks; k++) free(d->node[k]);
    for (unsigned k = 0; k < d->pool_chunks; k++)
        if ((uintptr_t) d->pool[k] & 1u) free(d->pool[k] - 1);
    free(d->node);
    free(d->pool);
    free(d->unknown);
    free(d);
}

/* Two parses of one text are the same document: same nodes, pool, names. */
bool luminode_same(const luminode_doc_t *a, const luminode_doc_t *b)
{
    if (a->n != b->n || a->n_unknown != b->n_unknown || a->text_len != b->text_len) return false;
    for (unsigned h = 0; h < a->n; h += LUMINODE_NODE_CHUNK) {
        unsigned k = a->n - h < LUMINODE_NODE_CHUNK ? a->n - h : LUMINODE_NODE_CHUNK;
        if (memcmp(luminode_nd(a, (uint16_t) h), luminode_nd(b, (uint16_t) h), k * sizeof(luminode_t))) return false;
    }
    for (unsigned o = 0; o < a->text_len; o += LUMINODE_POOL_CHUNK) {
        unsigned k = a->text_len - o < LUMINODE_POOL_CHUNK ? a->text_len - o : LUMINODE_POOL_CHUNK;
        if (memcmp(luminode_pool_at(a, (uint16_t) o), luminode_pool_at(b, (uint16_t) o), k)) return false;
    }
    return !a->n_unknown || !memcmp(a->unknown, b->unknown, a->n_unknown * sizeof *a->unknown);
}

/* ----------------------------------------------------------------- sharing */

/* Nodes [start, end) go; `before` went ahead of `start`. */
typedef struct { uint16_t start, end, before; } cut_t;

static bool is_container(const luminode_t *n)
{
    unsigned t = n->meta & LUMINODE_TYPE_MASK;
    return t == LUMIN_ARRAY || t == LUMIN_OBJECT;
}

/* The node past h's subtree, from the layout as parsed: sharing moves no node
 * until compact(). */
static uint16_t subtree_end(const luminode_doc_t *d, uint16_t h)
{
    while (luminode_at(d, h)->meta & LUMINODE_F_CHILD) {
        h = (uint16_t) (h + 1u);
        while (luminode_at(d, h)->sib) h = luminode_at(d, h)->sib;
    }
    return (uint16_t) (h + 1u);
}

/* Node `h` inside a subtree, as sharing compares it: what it holds, not where. */
static uint32_t share_word(const luminode_t *n, uint16_t h, uint32_t *payload)
{
    *payload = is_container(n) ? 0u : n->payload;
    return (uint32_t) n->key | (uint32_t) n->meta << 8 | (n->sib ? (uint32_t) (n->sib - h) : 0u) << 16;
}

static uint32_t subtree_hash(const luminode_doc_t *d, uint16_t r, uint16_t end)
{
    uint32_t hash = 2166136261u ^ (uint32_t) (end - r), payload;
    for (uint16_t h = (uint16_t) (r + 1u); h < end; h++) {
        hash = (hash ^ share_word(luminode_at(d, h), h, &payload)) * 16777619u;
        hash = (hash ^ payload) * 16777619u;
    }
    return hash;
}

/* Two subtrees of one length hold the same children. */
static bool subtree_same(const luminode_doc_t *d, uint16_t a, uint16_t b, uint16_t len)
{
    if ((luminode_at(d, a)->meta ^ luminode_at(d, b)->meta) & LUMINODE_TYPE_MASK) return false;
    for (uint16_t i = 1; i < len; i++) {
        uint32_t pa, pb;
        uint16_t ha = (uint16_t) (a + i), hb = (uint16_t) (b + i);
        if (share_word(luminode_at(d, ha), ha, &pa) != share_word(luminode_at(d, hb), hb, &pb) || pa != pb)
            return false;
    }
    return true;
}

/* One walk in preorder: each node's subtree end off a stack of its
 * ancestors', and the next pinned member ahead, so a container is judged
 * without reading its subtree. */
typedef struct {
    const luminode_doc_t *d;
    const uint32_t *pinned;
    uint16_t pin, next_pin, depth;
    bool full;
    uint16_t end[LUMINODE_MAX_DEPTH + 2];
} share_walk_t;

/* An unknown member's name is not in its node: two compare alike whatever they say. */
static bool is_pinned(const uint32_t *pinned, unsigned key)
{
    return key == LUMIK_UNKNOWN || (pinned[key >> 5] >> (key & 31u) & 1u);
}

/* h's subtree end when its children may be shared, else 0; `h` only grows. */
static uint16_t shareable(share_walk_t *w, uint16_t h)
{
    const luminode_t *n = luminode_at(w->d, h);
    while (w->depth && w->end[w->depth - 1u] <= h) w->depth--;
    uint16_t end = n->sib ? n->sib : w->depth ? w->end[w->depth - 1u] : w->d->n;
    if (n->meta & LUMINODE_F_CHILD) {
        if (w->depth == LUMINODE_MAX_DEPTH + 2) {   /* past the parser's bound: stop sharing */
            w->full = true;
            return 0;
        }
        w->end[w->depth++] = end;
    }
    while (w->next_pin <= h) {
        w->next_pin++;
        while (w->next_pin < w->d->n && !is_pinned(w->pinned, luminode_at(w->d, w->next_pin)->key)) w->next_pin++;
    }
    if (h < w->pin) return 0;
    if (is_pinned(w->pinned, n->key)) { w->pin = end; return 0; }
    /* two nodes or more, and none pinned */
    return is_container(n) && end >= h + 3u && w->next_pin >= end ? end : 0u;
}

static uint16_t cut_remap(const cut_t *cut, unsigned n_cut, uint16_t h)
{
    unsigned lo = 0, hi = n_cut;
    while (lo < hi) {
        unsigned mid = (lo + hi) / 2u;
        if (cut[mid].start <= h) lo = mid + 1u;
        else hi = mid;
    }
    return lo ? (uint16_t) (h - cut[lo - 1u].before - (cut[lo - 1u].end - cut[lo - 1u].start)) : h;
}

/* The cut nodes gone, every handle renumbered, the freed chunks returned. */
static void compact(luminode_doc_t *d, const cut_t *cut, unsigned n_cut)
{
    uint16_t j = 1;
    for (unsigned c = 0, h = 1; h < d->n; h++) {
        if (c < n_cut && h >= cut[c].start) {
            if (h + 1u == cut[c].end) c++;
            continue;
        }
        luminode_t n = *luminode_at(d, (uint16_t) h);
        if (n.sib) n.sib = cut_remap(cut, n_cut, n.sib);
        if (n.meta & LUMINODE_F_CHILD) n.payload = cut_remap(cut, n_cut, (uint16_t) n.payload);
        *luminode_nd(d, j++) = n;
    }
    uint16_t u = 0;
    for (uint16_t k = 0; k < d->n_unknown; k++) {   /* none is cut: LUMIK_UNKNOWN is pinned */
        d->unknown[u] = d->unknown[k];
        d->unknown[u++].node = cut_remap(cut, n_cut, d->unknown[k].node);
    }
    unsigned chunks = (j + LUMINODE_NODE_CHUNK - 1u) >> LUMINODE_NODE_SHIFT;
    for (unsigned k = chunks; k < d->node_chunks; k++) free(d->node[k]);
    d->n = j;
    d->node_chunks = (uint16_t) chunks;
    void *t = realloc(d->node[chunks - 1u], (j - ((chunks - 1u) << LUMINODE_NODE_SHIFT)) * sizeof(luminode_t));
    if (t) d->node[chunks - 1u] = t;
    if ((t = realloc(d->node, chunks * sizeof *d->node))) d->node = t;
}

/* The containers seen, by what they hold: a slot is the hash's top half and a
 * handle. It doubles at half full. */
typedef struct { uint32_t *slot; unsigned mask, used; } share_tab_t;

static void tab_put(share_tab_t *t, uint32_t hash, uint16_t h)
{
    unsigned at = hash & t->mask;
    while (t->slot[at]) at = (at + 1u) & t->mask;
    t->slot[at] = (hash & 0xFFFF0000u) | h;
    t->used++;
}

static bool tab_grow(const luminode_doc_t *d, share_tab_t *t)
{
    share_tab_t g = { calloc(2u * (t->mask + 1u), sizeof *g.slot), 2u * t->mask + 1u, 0 };
    if (!g.slot) return false;
    for (unsigned k = 0; k <= t->mask; k++) {
        uint16_t h = (uint16_t) t->slot[k];
        if (h) tab_put(&g, subtree_hash(d, h, subtree_end(d, h)), h);
    }
    free(t->slot);
    *t = g;
    return true;
}

/* The earlier container holding what h's does, or 0 with h entered. */
static uint16_t share_find(const luminode_doc_t *d, share_tab_t *t, uint16_t h, uint16_t end)
{
    uint32_t hash = subtree_hash(d, h, end);
    for (unsigned at = hash & t->mask; t->slot[at]; at = (at + 1u) & t->mask) {
        uint16_t o = (uint16_t) t->slot[at];
        if ((t->slot[at] ^ hash) >> 16 == 0 && subtree_end(d, o) - o == end - h && subtree_same(d, o, h, (uint16_t) (end - h)))
            return o;
    }
    tab_put(t, hash, h);
    return 0;
}

/* luminode.h. @req UI-58 */
unsigned luminode_share(luminode_doc_t *d, const uint32_t pinned[8])
{
    unsigned removed = 0, n_cut = 0, cap = 0;
    share_walk_t w = { .d = d, .pinned = pinned };
    share_tab_t tab = { calloc(64, sizeof *tab.slot), 63, 0 };
    cut_t *cut = NULL;
    for (uint16_t h = 1, end; tab.slot && !w.full && h < d->n; h = end ? end : (uint16_t) (h + 1u)) {
        if (2u * tab.used > tab.mask && !tab_grow(d, &tab)) break;
        if (n_cut == cap) {
            cut_t *more = realloc(cut, (cap = cap ? 2u * cap : 16u) * sizeof *cut);
            if (!more) break;
            cut = more;
        }
        uint16_t donor = (end = shareable(&w, h)) ? share_find(d, &tab, h, end) : 0;
        if (!donor) { end = 0; continue; }
        luminode_nd(d, h)->payload = (uint32_t) donor + 1u;   /* the donor's first child */
        cut[n_cut++] = (cut_t) { (uint16_t) (h + 1u), end, (uint16_t) removed };
        removed += end - h - 1u;
    }
    if (n_cut) compact(d, cut, n_cut);
    free(tab.slot);
    free(cut);
    return removed;
}

/* --------------------------------------------------------------- accessors */

const char *luminode_span(const luminode_doc_t *d, uint16_t h, unsigned *len)
{
    const luminode_t *n = luminode_at(d, h);
    unsigned raw_type = n->meta & LUMINODE_TYPE_MASK;
    int type = luminode_type(d, h);
    if ((type != LUMIN_STRING && type != LUMIN_NUMBER) || luminode_is_value(d, h)) {
        if (len) *len = 0;
        return NULL;
    }
    if (raw_type == LUMINODE_STRING_WORD) {
        const char *name = lumilang_value_name((int) n->payload);
        if (len) *len = name ? (unsigned) strlen(name) : 0u;
        return name;
    }
    if (len) *len = n->payload >> 16;
    return luminode_pool_at(d, (uint16_t) n->payload);
}

const char *luminode_key_span(const luminode_doc_t *d, uint16_t h, unsigned *len)
{
    const luminode_t *n = luminode_at(d, h);
    if (n->key == LUMIK_NONE) { if (len) *len = 0; return NULL; }
    if (n->key != LUMIK_UNKNOWN) {
        const char *s = lumilang_key_name(n->key);
        if (len) *len = s ? (unsigned) strlen(s) : 0u;
        return s;
    }
    /* conv() appends in preorder, so the table is sorted by node. */
    unsigned lo = 0, hi = d->n_unknown;
    while (lo < hi) {
        unsigned mid = (lo + hi) / 2u;
        if (d->unknown[mid].node < h) lo = mid + 1u;
        else hi = mid;
    }
    if (lo < d->n_unknown && d->unknown[lo].node == h) {
        if (len) *len = d->unknown[lo].len;
        return luminode_pool_at(d, d->unknown[lo].off);
    }
    if (len) *len = 0;
    return NULL;
}

uint16_t luminode_get(const luminode_doc_t *d, uint16_t obj, int key)
{
    if (luminode_type(d, obj) != LUMIN_OBJECT) return 0;
    for (uint16_t k = luminode_first(d, obj); k; k = luminode_next(d, k))
        if (luminode_key(d, k) == key) return k;
    return 0;
}

unsigned luminode_len(const luminode_doc_t *d, uint16_t h)
{
    unsigned c = 0;
    for (uint16_t k = luminode_first(d, h); k; k = luminode_next(d, k)) c++;
    return c;
}

/* ------------------------------------------------- the one function that copies */

static int hex4(const char *p, unsigned *out)
{
    unsigned v = 0;
    for (int i = 0; i < 4; i++) {
        char ch = p[i];
        unsigned dv;
        if      (ch >= '0' && ch <= '9') dv = (unsigned) (ch - '0');
        else if (ch >= 'a' && ch <= 'f') dv = (unsigned) (ch - 'a' + 10);
        else if (ch >= 'A' && ch <= 'F') dv = (unsigned) (ch - 'A' + 10);
        else return 0;
        v = v * 16 + dv;
    }
    *out = v;
    return 1;
}

static int utf8(unsigned cp, char *o)
{
    if (cp < 0x80)    { o[0] = (char) cp; return 1; }
    if (cp < 0x800)   { o[0] = (char) (0xC0 | (cp >> 6));
                        o[1] = (char) (0x80 | (cp & 0x3F)); return 2; }
    if (cp < 0x10000) { o[0] = (char) (0xE0 | (cp >> 12));
                        o[1] = (char) (0x80 | ((cp >> 6) & 0x3F));
                        o[2] = (char) (0x80 | (cp & 0x3F)); return 3; }
    o[0] = (char) (0xF0 | (cp >> 18));
    o[1] = (char) (0x80 | ((cp >> 12) & 0x3F));
    o[2] = (char) (0x80 | ((cp >> 6) & 0x3F));
    o[3] = (char) (0x80 | (cp & 0x3F));
    return 4;
}

static int decode(const char *p, unsigned len, char *buf, size_t cap)
{
    unsigned i = 0;
    size_t o = 0;
    if (cap == 0) return -1;

    while (i < len) {
        if (p[i] != '\\') {
            if (o + 1 >= cap) return -1;
            buf[o++] = p[i++];
            continue;
        }
        if (i + 1 >= len) return -1;
        char e = p[i + 1];
        i += 2;
        char c;
        switch (e) {
        case '"':  c = '"';  break;
        case '\\': c = '\\'; break;
        case '/':  c = '/';  break;
        case 'b':  c = '\b'; break;
        case 'f':  c = '\f'; break;
        case 'n':  c = '\n'; break;
        case 'r':  c = '\r'; break;
        case 't':  c = '\t'; break;
        case 'u': {
            unsigned cp;
            if (i + 4 > len || !hex4(p + i, &cp)) return -1;
            i += 4;
            if (cp >= 0xD800 && cp <= 0xDBFF) {          /* surrogate pair */
                unsigned lo;
                if (i + 6 <= len && p[i] == '\\' && p[i + 1] == 'u'
                    && hex4(p + i + 2, &lo) && lo >= 0xDC00 && lo <= 0xDFFF) {
                    cp = 0x10000u + ((cp - 0xD800u) << 10) + (lo - 0xDC00u);
                    i += 6;
                }
            }
            char tmp[4];
            int nb = utf8(cp, tmp);
            if (o + (size_t) nb >= cap) return -1;
            memcpy(buf + o, tmp, (size_t) nb);
            o += (size_t) nb;
            continue;
        }
        default: return -1;
        }
        if (o + 1 >= cap) return -1;
        buf[o++] = c;
    }
    buf[o] = 0;
    return (int) o;
}

/* A value kept in the node, written back in its canonical spelling. */
static int value_copy(const luminode_doc_t *d, uint16_t h, char *buf, size_t cap)
{
    uint32_t v = luminode_at(d, h)->payload;
    int n;
    switch (luminode_at(d, h)->meta & LUMINODE_TYPE_MASK) {
    case LUMINODE_STRING_PCT: n = snprintf(buf, cap, "%u%%", (unsigned) v); break;
    case LUMINODE_STRING_HEX: n = snprintf(buf, cap, "#%06x", (unsigned) v); break;
    default: {
        char frac[8] = "";
        unsigned f = (unsigned) (v % 1000u);
        if (f) {
            snprintf(frac, sizeof frac, ".%03u", f);
            for (size_t e = strlen(frac) - 1; frac[e] == '0'; e--) frac[e] = '\0';
        }
        n = snprintf(buf, cap, "%u%smm", (unsigned) (v / 1000u), frac);
        break;
    }
    }
    return (n < 0 || (size_t) n >= cap) ? -1 : n;
}

int luminode_str_copy(const luminode_doc_t *d, uint16_t h, char *buf, size_t cap)
{
    if (luminode_type(d, h) != LUMIN_STRING) return -1;
    if (luminode_is_value(d, h)) return value_copy(d, h, buf, cap);
    unsigned len = 0;
    const char *text = luminode_span(d, h, &len);
    return text ? decode(text, len, buf, cap) : -1;
}

int luminode_key_copy(const luminode_doc_t *d, uint16_t h, char *buf, size_t cap)
{
    unsigned len = 0;
    const char *s = luminode_key_span(d, h, &len);
    if (!s) return -1;
    return decode(s, len, buf, cap);
}
