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
#include "lumilang_imath.h"
#include "lumilang_port.h"

/* The tokenizer below reads a document's bytes as RFC 8259 with LwJSON's own quirks kept (what it let through, where
 * it refused and as which error: a first byte that is no `{` or `[`, a comma before a close, a number held whole up to
 * LUMINODE_MAX_NUMBER bytes); the bytes it takes in runs it does not look at one by one. LwJSON's stream parser was this
 * file's byte-at-a-time reader until then; panel/components/json_stream still compiles its own copy (REG-7). */
#define TOK_PART  128u                    /* a key or string is handed on in parts of at most this many bytes */
#define TOK_PRIM  LUMINODE_MAX_NUMBER        /* a number, `true`, `false` or `null` is held whole up to this */
#define TOK_STACK (2 * LUMINODE_MAX_DEPTH + 2)   /* an object is an entry, and so is each of its names until its value ends */
_Static_assert(TOK_PART == LUMINODE_MAX_NUMBER, "tbuf holds a part of a string or a primitive");

/* The generated header sizes `key` and `vocab` at one byte each. If the schema
 * ever outgrows that, this fails at compile time rather than silently
 * truncating an id. */
#if LUMIK__COUNT > 255 || LUMIVV__COUNT > 255
#error "lumilang_ids.h has outgrown luminode_t's one-byte key/vocab fields"
#endif

uint64_t lumilang_fnv64(uint64_t hash, const void *bytes, size_t length)
{
    for (size_t index = 0; index < length; index++) hash = (hash ^ ((const uint8_t *) bytes)[index]) * 1099511628211ULL;
    return hash;
}

const char *luminode_strerror(luminode_err_t e)
{
    switch (e) {
    case LUMINODE_OK:        return "ok";
    case LUMINODE_E_SYNTAX:  return "not well-formed JSON";
    case LUMINODE_E_TOO_BIG: return "over a documented limit (text or value count)";
    case LUMINODE_E_TOO_DEEP:return "nested deeper than LUMINODE_MAX_DEPTH";
    case LUMINODE_E_NOMEM:   return "out of memory";
    case LUMINODE_E_DUPLICATE: return "a member name appears twice in one object";
    case LUMINODE_E_OLD_FORM: return "an old value form: write it as a value string, \"{key}\"";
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

/* "N[.fff...]" (the schema's millimetres, its "mm" cut) as thousandths of a millimetre: rounded half up past three
 * decimals, held to INT32_MAX. */
static uint32_t millimetre_thousandths(const char *text, unsigned length)
{
    uint32_t whole = 0, milli = 0, scale = 100;
    unsigned at = 0;
    for (; at < length && text[at] >= '0' && text[at] <= '9'; at++)
        if (whole <= 2147483u) whole = whole * 10u + (unsigned) (text[at] - '0');
    if (at < length && text[at] == '.')
        for (at++; at < length && text[at] >= '0' && text[at] <= '9'; at++, scale /= 10u) {
            if (!scale) { milli += text[at] >= '5'; break; }
            milli += (unsigned) (text[at] - '0') * scale;
        }
    return whole > 2147483u || whole * 1000u + milli > 0x7fffffffu ? 0x7fffffffu : whole * 1000u + milli;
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
    if (vocab == LUMIVV_MM) { *v = millimetre_thousandths(p, len - 2); *type = LUMINODE_STRING_MM; return 1; }
    if (vocab == LUMIVV_PCT) {
        int hundredths = luminode_decimal_hundredths(p, len - 1);
        *v = (uint32_t) hundredths;
        if (hundredths > 0) { *type = LUMINODE_STRING_PCT; return 1; }
    }
    if (vocab == LUMIVV_HEX) {
        for (unsigned i = 1; i < len; i++) *v = (*v << 4) | hex_digit(p[i]);
        *type = LUMINODE_STRING_HEX;
        return 1;
    }
    return 0;   /* LUMIVV_PX too: a bare integer string reads as text */
}

/* ------------------------------------------------------------ the builder */

/* An open object or array; an object's member names are members[base..]. */
typedef struct {
    uint16_t h, prev, base;
    uint8_t  obj, vkey;   /* obj: 1 an object, OLD_* above it in a document */
} frame_t;

/* The keys a `$` stays a reference under, a control writing back (a `binding`: its entries); with a `$` or an `expr`
 * carrying `min`, `max` or `ease` (UI-49), the only old forms a document holds. This list only shrinks;
 * tools/valuemigrate.py reads it. @req FMT-29 */
static const uint8_t VALUE_REFERENCES[] = { LUMIK_VALUE, LUMIK_CHECKED, LUMIK_SRC, LUMIK_BINDING, LUMIK_EACH, LUMIK_EMIT, LUMIK_CHANGE };
enum { OLD_REF = 2, OLD_EXPR = 4, OLD_KEPT = 8, OLD_NEVER = 16 };

/* A document's member `id` as an old form's part: `$`, `expr`, an option kept, a compare or a pick's branch. */
static unsigned old_bits(int id)
{
    return id == LUMIK__ ? OLD_REF : id == LUMIK_EXPR ? OLD_REF | OLD_EXPR : id == LUMIK_MIN || id == LUMIK_MAX || id == LUMIK_EASE ? OLD_KEPT
         : (id >= LUMIK_EQ && id <= LUMIK_LE) || id == LUMIK_THEN || id == LUMIK_ELSE ? OLD_NEVER : 0;
}

/* One member name of an open object, decoded: a known key's id with MEMBER_KNOWN, else its text's pool offset. */
typedef uint32_t member_t;
#define MEMBER_KNOWN 0x10000u

typedef struct { uint16_t off, len; } slot_t;   /* len == 0xFFFF: empty */

#define POOL_BLOCK_MAX (4096u >> LUMINODE_POOL_SHIFT)   /* chunks in a shared pool block */

/* Everything a parse holds that the document does not keep. The document is
 * built in place, chunk by chunk, and nothing is copied at the end. @req CAP-6 */
struct luminode_stream {
    uint8_t        ts, escaped, sp;      /* what the next byte may be (TS_*); a string's last byte was a backslash; the stack's depth */
    uint16_t       tn;                   /* bytes held in tbuf: the part of a key or string, or the primitive, read so far */
    uint8_t        stack[TOK_STACK];     /* the open objects, arrays and names, innermost last (TY_*) */
    char           tbuf[TOK_PART];
    luminode_doc_t   *doc;
    luminode_err_t    err;
    luminode_pos_t    at, str_at, err_at;   /* the byte being read, the open quote, the refusal */
    char           last;                 /* the last byte seen between tokens */
    uint8_t        whole;                /* a text fed whole and shorter than a chunk: its length while the first pool block is cut to it */
    unsigned       node_tab, pool_tab, unk_cap;
    unsigned       blk_chunks, packed;      /* the last pool block's size; pool bytes without padding */
#if defined(LUMILANG_RECORDS) && LUMILANG_RECORDS
    uint16_t       gap_off, gap_len;        /* the largest tail an earlier block left: a short string goes there */
#endif
    slot_t        *slot;
    unsigned       nslot, used;
    char          *s;                    /* a key or string that came in parts */
    unsigned       s_len, s_cap;
    int            depth, root_seen, have_key, key_id, key_esc, cur_vkey;
    bool           document;             /* luminode_stream_document(): strings holding a brace are value programs */
    int            skip;                 /* a `_` member's value: 1 awaited, then 1 + its open containers */
    bool           replaying;            /* luminode_stream_member(): text a parse checked once, names unique already */
    bool           plain;                /* every byte of the open key or string came through string_run() */
    uint16_t       key_pool, key_len;
    member_t      *members;              /* the names of every open object, innermost last */
    unsigned       n_members, members_cap;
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
    if (b->replaying || b->plain) return 1;   /* tok_string() saw no byte string_bad() refuses */
    unsigned bad = string_bad(p, n);
    return bad == n || fail_at(b, LUMINODE_E_SYNTAX, along(b->str_at, (long) bad + 1));
}

static size_t heap_free_now(void)
{
    return lumilang_port_mem_free(LUMILANG_MEM_INTERNAL);
}

size_t (*luminode_heap_free)(void) = heap_free_now;
size_t (*luminode_heap_reclaim)(size_t need);

size_t luminode_mem_free(void)
{
    if (lumilang_port_has_external_ram()) return lumilang_port_mem_free(LUMILANG_MEM_DOCUMENT);
    return luminode_heap_free();
}

/* Whether `n` more bytes leave LUMINODE_HEAP_RESERVE free where luminode_mem()
 * allocates, after one reclaim if not. */
static bool room(size_t n)
{
    /* Wi-Fi, TLS and LVGL keep their reserve: short of memory, the parse is refused, not them. @req DEV-24 */
    size_t want = n + LUMINODE_HEAP_RESERVE, free_now = luminode_mem_free();
    if (free_now >= want) return true;
    return luminode_heap_reclaim && luminode_heap_reclaim(want - free_now) && luminode_mem_free() >= want;
}

void *luminode_mem(void *p, size_t n, bool checked)
{
    if (!n || n > SIZE_MAX - LUMINODE_HEAP_RESERVE) return NULL;
    if (lumilang_port_has_external_ram()) return room(n) ? lumilang_port_realloc(p, n, LUMILANG_MEM_DOCUMENT) : NULL;
    return !checked || room(n) ? lumilang_port_realloc(p, n, LUMILANG_MEM_DOCUMENT) : NULL;
}

void *luminode_mem_zero(size_t k, size_t n, bool checked)
{
    void *p = n && k <= SIZE_MAX / n ? luminode_mem(NULL, k * n, checked) : NULL;
    if (p) memset(p, 0, k * n);
    return p;
}

/* Room for `n` more bytes, or a refusal: the document gives way, never the
 * connection or the renderer. @req CAP-6 */
static void *mem(luminode_stream_t *b, void *p, size_t n)
{
    void *t = luminode_mem(p, n, true);
    if (!t) fail(b, LUMINODE_E_NOMEM);
    return t;
}

/* Doubles `*tab` (entries of `size` bytes) until it holds `need`. */
static int grow(luminode_stream_t *b, void *tab, unsigned *cap, unsigned need, size_t size)
{
    if (need <= *cap) return 1;
    unsigned c = *cap ? *cap : 4u;
    while (c < need) c *= 2u;
    void *t = mem(b, *(void **) tab, c * size);   /* a move holds both */
    if (t) {
        *(void **) tab = t;
        *cap = c;
    }
    return t != NULL;
}

/* The slot holding this span, or the empty one it would go in; NULL past a
 * short probe, so crafted collisions cost a missed dedup, not O(n^2) time. */
static slot_t *slot_find(const luminode_doc_t *d, slot_t *tab, unsigned nslot, const char *p, unsigned n)
{
    unsigned at = lumim_fnv(LUMIM_FNV0, p, n) & (nslot - 1u);
    for (unsigned probe = 0; tab[at].len != 0xFFFF; at = (at + 1u) & (nslot - 1u)) {
        if (tab[at].len == n && !memcmp(luminode_pool_at(d, tab[at].off), p, n)) break;
        if (++probe == 32) return NULL;
    }
    return &tab[at];
}

static int slots_grow(luminode_stream_t *b)
{
    unsigned n = b->nslot ? b->nslot * 2u : 64u;
    slot_t *t;
    if (!(t = mem(b, NULL, n * sizeof *t))) return 0;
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

/* The pool bytes its blocks hold: whole chunks, or a first block cut to a short whole text. */
static unsigned pool_cap(const luminode_stream_t *b)
{
    return b->whole && b->doc->pool_chunks == 1 ? b->whole + 1u : (unsigned) b->doc->pool_chunks << LUMINODE_POOL_SHIFT;
}

/* A first block cut short, made a whole chunk before anything follows it (an escaped name pools raw and decoded, so a
 * text can outgrow it): a block's padding is read chunk by chunk (luminode_same). */
static int pool_widen(luminode_stream_t *b)
{
    unsigned had = b->whole + 1u;
    char *base = b->doc->pool[0] - 1, *t = luminode_mem(base, LUMINODE_POOL_CHUNK, true);
    if (!t) return fail(b, LUMINODE_E_NOMEM);
    memset(t + had, 0, LUMINODE_POOL_CHUNK - had);
    b->doc->pool[0] = t + 1;
    b->whole = 0;
    return 1;
}

/* The last block's tail, from the text's end to `end`, kept when it is the largest left (records): a short string goes
 * there before a new block's bytes. */
static inline void pool_gap_keep(luminode_stream_t *b, unsigned end)
{
#if defined(LUMILANG_RECORDS) && LUMILANG_RECORDS
    if (end - b->doc->text_len > b->gap_len) {
        b->gap_off = b->doc->text_len;
        b->gap_len = (uint16_t) (end - b->doc->text_len);
    }
#else
    (void) b;
    (void) end;
#endif
}

/* A new pool block after the last: twice the last (256 B .. 4 KB), or what
 * `n` needs; a first block only as long as a short whole text (#3139): a string pools in the bytes it is written in,
 * its NUL in a quote's or a delimiter's place. The last block's unused tail is padding. @req CAP-5 */
static int pool_block(luminode_stream_t *b, unsigned n)
{
    luminode_doc_t *d = b->doc;
    unsigned k = d->pool_chunks, m = b->blk_chunks ? b->blk_chunks * 2u : 1u;
    if (b->whole && k == 1) {
        if (!pool_widen(b)) return 0;
        if (d->text_len + n <= LUMINODE_POOL_CHUNK) return 1;
    }
    if (m > POOL_BLOCK_MAX) m = POOL_BLOCK_MAX;
    if (m << LUMINODE_POOL_SHIFT < n) m = (n + LUMINODE_POOL_CHUNK - 1u) >> LUMINODE_POOL_SHIFT;
    if ((k + m) << LUMINODE_POOL_SHIFT > LUMINODE_MAX_POOL + 1u) return fail(b, LUMINODE_E_TOO_BIG);
    if (!grow(b, &d->pool, &b->pool_tab, k + m, sizeof *d->pool)) return 0;
    if (k || n > b->whole + 1u) b->whole = 0;
    char *block = luminode_mem_zero(1, b->whole ? b->whole + 1u : m << LUMINODE_POOL_SHIFT, true);
    if (!block) return fail(b, LUMINODE_E_NOMEM);
    for (unsigned j = 0; j < m; j++) d->pool[k + j] = block + (j << LUMINODE_POOL_SHIFT) + !j;
    d->pool_chunks = (uint16_t) (k + m);
    pool_gap_keep(b, k << LUMINODE_POOL_SHIFT);
    d->text_len = (uint16_t) (k << LUMINODE_POOL_SHIFT);
    b->blk_chunks = m;
    return 1;
}

/* `n` contiguous pool bytes. A string never leaves its block, so a pointer
 * into the pool is a C string; it may cross a chunk inside one. */
static int pool_place(luminode_stream_t *b, unsigned n, uint16_t *off)
{
    luminode_doc_t *d = b->doc;
#if defined(LUMILANG_RECORDS) && LUMILANG_RECORDS
    if (n <= b->gap_len) {
        *off = b->gap_off;
        b->gap_off = (uint16_t) (b->gap_off + n);
        b->gap_len = (uint16_t) (b->gap_len - n);
        b->packed += n;
        return 1;
    }
#endif
    if (d->text_len + n > pool_cap(b) && !pool_block(b, n)) return 0;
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
        if (!(d->node[k] = luminode_mem_zero(LUMINODE_NODE_CHUNK, sizeof(luminode_t), true))) { fail(b, LUMINODE_E_NOMEM); return NULL; }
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
    luminode_set_ky(n, (unsigned) key);
    b->doc->keys_seen |= (uint16_t) (key == LUMIK_TRANSITION_PROPERTY ? LUMINODE_SEEN_TRANSITION : 0u);
    luminode_set_mt(n, (b->have_key && b->key_esc ? LUMINODE_F_KEY_ESC : 0u) | (f ? 0u : LUMINODE_F_LAST));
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

/* Whether a value of this type needs a second node for its high half. */
static bool is_wide(unsigned type, uint32_t v)
{
    if ((type & LUMINODE_TYPE_MASK) == LUMIN_INT) return (int32_t) v != (int16_t) v;
    return v > 0xFFFFu && (type == LUMINODE_STRING_MM || type == LUMINODE_STRING_HEX);
}

/* The value of node `h`, the last made; a wide one takes the next node too. */
static void value_set(luminode_stream_t *b, uint16_t h, unsigned type, uint32_t payload)
{
    luminode_t *n = luminode_nd(b->doc, h);
    if (is_wide(type, payload)) {
        luminode_t *hi = b->doc->n > LUMINODE_MAX_NODES ? NULL : node_new(b, b->doc->n);
        if (!hi) { fail(b, LUMINODE_E_TOO_BIG); return; }   /* a refused node_new() has already said why */
        b->doc->n++;
        n = luminode_nd(b->doc, h);
        hi->pl = (uint16_t) (payload >> 16);
        type |= LUMINODE_F_WIDE;
    }
    luminode_set_mt(n, (luminode_mt(n) & ~LUMINODE_TYPE_MASK) | type);
    n->pl = (uint16_t) payload;
}

static void on_container(luminode_stream_t *b, int obj)
{
    uint16_t h = value_begin(b);
    if (!h) return;
    luminode_set_mt(luminode_nd(b->doc, h), luminode_mt(luminode_nd(b->doc, h)) | (obj ? LUMIN_OBJECT : LUMIN_ARRAY));
    b->st[b->depth++] = (frame_t) { h, 0, (uint16_t) b->n_members, (uint8_t) obj, (uint8_t) b->cur_vkey };
}

bool luminode_pack_points;

/* Node chunks past the one `d->n` ends in: trim() reallocs the last chunk to the nodes in it, and none is not a size. */
static void drop_chunks(luminode_doc_t *d)
{
    while (d->node_chunks > 1 && ((unsigned) (d->node_chunks - 1) << LUMINODE_NODE_SHIFT) >= d->n) free(d->node[--d->node_chunks]);
}

/* Up to `max` digits of p[at..len) added to *v: how many. Out of line: inlined at both calls it costs the S3 69 B. */
__attribute__((noinline)) static unsigned take_digits(const char *p, unsigned len, unsigned at, unsigned max, unsigned *v)
{
    unsigned n = 0;
    for (; n < max && at + n < len && p[at + n] >= '0' && p[at + n] <= '9'; n++) *v = *v * 10 + (unsigned) (p[at + n] - '0');
    return n;
}

/* See luminode.h. */
int luminode_decimal_hundredths(const char *p, unsigned len)
{
    unsigned whole = 0, frac = 0, a = take_digits(p, len, 0, 3, &whole), b = 0;
    if (a && a + 2 <= len && p[a] == '.') b = take_digits(p, len, a + 1, 2, &frac);
    if ((b ? a + 1 + b : a) != len || whole > 100) return -1;
    frac = whole * 100 + frac * (b == 1 ? 10u : 1u);
    return frac > 10000 ? -1 : (int) frac;
}

/* An LUMIN_NUMBER read as a coordinate of a `points` pair holds its value in hundredths, not a pool offset, until the
 * array closes: packed, the pool never sees it; not packed, unpend() writes the text it was read as. Bit 15: it was
 * written with one decimal. The flag exists only between the number and its array's close. */
#define LUMINODE_F_PENDING LUMINODE_F_ESCAPED
#define PENDING_ONE     0x8000u
#define PENDING_VALUE   0x3FFFu

static bool pending(const luminode_t *n)
{
    return (luminode_mt(n) & (LUMINODE_TYPE_MASK | LUMINODE_F_PENDING)) == (LUMIN_NUMBER | LUMINODE_F_PENDING);
}

/* A coordinate of a `points` pair in hundredths: an integer 0-100 or a decimal; else -1. */
static int hundredths(const luminode_doc_t *d, uint16_t h)
{
    if (pending(luminode_at(d, h))) return luminode_at(d, h)->pl & PENDING_VALUE;
    unsigned len = 0;
    const char *p = luminode_span(d, h, &len);
    int32_t v = luminode_int(d, h);
    unsigned type = luminode_meta(d, h) & LUMINODE_TYPE_MASK;
    if (type == LUMIN_INT) return v >= 0 && v <= 100 ? v * 100 : -1;
    return p && type == LUMIN_NUMBER ? luminode_decimal_hundredths(p, len) : -1;
}

/* The pairs of `points` array `arr`, every item a literal [x, y]: how many, or 0 if any item is not one. With `store`
 * pair k lands in hundredths as node arr + 1 + k. A pair's three nodes are read before it is written, and node
 * 1 + k is at or before the pair's own first, 1 + 3k, so the writing may overlap what is read. */
static unsigned pack_pairs(luminode_doc_t *d, uint16_t arr, bool store)
{
    unsigned n = 0;
    for (uint16_t k = luminode_first(d, arr), next; k; k = next, n++) {
        uint16_t a = luminode_type(d, k) == LUMIN_ARRAY ? luminode_first(d, k) : 0, c = a ? luminode_next(d, a) : 0;
        int u = c && !luminode_next(d, c) ? hundredths(d, a) : -1, v = u < 0 ? -1 : hundredths(d, c);
        next = luminode_next(d, k);
        if (v < 0) return 0;
        if (store) *luminode_nd(d, (uint16_t) (arr + 1u + n)) = (luminode_t) { (uint16_t) u, (uint16_t) v };
    }
    return n;
}

/* Whether a number read now is a coordinate of a `points` pair that pack_points() may pack. */
static bool in_packable_pair(const luminode_stream_t *b)
{
    if (!luminode_pack_points || b->depth < 3) return false;
    const frame_t *pair = &b->st[b->depth - 1], *arr = &b->st[b->depth - 2], *obj = &b->st[b->depth - 3];
    return !pair->obj && !arr->obj && arr->vkey == LUMIK_POINTS && obj->obj && obj->vkey != LUMIK_HIT;
}

/* The pending numbers of array `arr` (it did not pack), written to the pool as the text they were read as. They sit
 * only directly in its pairs: an item's own subtree may hold a packed array, whose data nodes are not numbers. */
static void unpend(luminode_stream_t *b, uint16_t arr)
{
    luminode_doc_t *d = b->doc;
    for (uint16_t k = luminode_first(d, arr); k; k = luminode_next(d, k)) {
        for (uint16_t h = luminode_type(d, k) == LUMIN_ARRAY ? luminode_first(d, k) : 0; h; h = luminode_next(d, h)) {
            luminode_t *n = luminode_nd(d, h);
            if (!pending(n)) continue;
            unsigned v = n->pl & PENDING_VALUE;
            char s[8];   /* at most "100.00" */
            int len = n->pl & PENDING_ONE ? snprintf(s, sizeof s, "%u.%u", v / 100u, v % 100u / 10u)
                                          : snprintf(s, sizeof s, "%u.%02u", v / 100u, v % 100u);
            uint16_t off;
            if (!pool_ref(b, s, (unsigned) len, &off)) return;
            n = luminode_nd(d, h);
            luminode_set_mt(n, luminode_mt(n) & ~LUMINODE_F_PENDING);
            n->pl = off;
        }
    }
}

/* `points` closed with every item a literal pair: the pairs become words of data nodes right after it. */
static void pack_points(luminode_stream_t *b, const frame_t *f)
{
    luminode_doc_t *d = b->doc;
    if (!luminode_pack_points || f->obj || f->vkey != LUMIK_POINTS || !b->depth || !b->st[b->depth - 1].obj) return;
    if (b->st[b->depth - 1].vkey == LUMIK_HIT) return;   /* a hit shape's points run -100 to 200 and are read as items */
    unsigned n = pack_pairs(d, f->h, false);
    if (!n) { unpend(b, f->h); return; }
    uint16_t old_end = d->n;
    pack_pairs(d, f->h, true);
    d->n = (uint16_t) (f->h + 1u + n);
    for (uint16_t h = d->n; h < old_end; h++) memset(luminode_nd(d, h), 0, sizeof(luminode_t));
    drop_chunks(d);
    luminode_t *arr = luminode_nd(d, f->h);
    luminode_set_mt(arr, luminode_mt(arr) | LUMINODE_F_PACKED);
    arr->pl = (uint16_t) (n + 1u);   /* the array with its pairs */
}

/* ------------------------------------------------- a member name once */

unsigned luminode_duplicates_refused;

static int decode(const char *p, unsigned len, char *buf, size_t cap);

static const char *member_text(const luminode_doc_t *d, const member_t *m)
{
    return *m & MEMBER_KNOWN ? lumilang_key_name((int) (*m & 0xFFFFu)) : luminode_pool_at(d, (uint16_t) *m);
}

/* A total order: the known names by id, then the unknown ones by text. Comparing a known name by its text against an unknown
 * one, and two known ones by id, is no order at all, and a heapsort under it leaves equal names apart. @req SEC-7 */
static int member_order(const luminode_doc_t *d, const member_t *a, const member_t *b)
{
    bool known = *a & MEMBER_KNOWN;
    if (known != (bool) (*b & MEMBER_KNOWN)) return known ? -1 : 1;
    if (known) return *a < *b ? -1 : *a > *b;
    return strcmp(member_text(d, a), member_text(d, b));
}

static void member_sift(const luminode_doc_t *d, member_t *m, unsigned at, unsigned n)
{
    for (unsigned child; (child = 2u * at + 1u) < n; at = child) {
        if (child + 1u < n && member_order(d, &m[child], &m[child + 1u]) < 0) child++;
        if (member_order(d, &m[at], &m[child]) >= 0) return;
        member_t t = m[at];
        m[at] = m[child];
        m[child] = t;
    }
}

/* Whether no two of `n` names are equal: heapsorted, O(n log n) compares however the names are chosen. */
/* @cost O(n log n) per object; n = its members */
static bool members_unique(const luminode_doc_t *d, member_t *m, unsigned n)
{
    for (unsigned at = n / 2u; at-- > 0;) member_sift(d, m, at, n);
    for (unsigned end = n; end-- > 1;) {
        member_t t = m[0];
        m[0] = m[end];
        m[end] = t;
        member_sift(d, m, 0, end);
    }
    for (unsigned at = 1; at < n; at++)
        if (!member_order(d, &m[at - 1u], &m[at])) return false;
    return true;
}

/* The member name just read, decoded, among its object's: `"ty\u0070e"` is a second `type`. @req SEC-7 */
static void member_add(luminode_stream_t *b, const char *p, unsigned n)
{
    char *text = NULL;
    int id = b->key_id;
    uint16_t off = b->key_pool;
    if (b->key_esc) {
        if (!(text = mem(b, NULL, n + 1u))) return;
        int len = decode(p, n, text, n + 1u);
        if (len < 0) { free(text); fail(b, LUMINODE_E_SYNTAX); return; }
        p = text;
        n = (unsigned) len;
        if ((id = lumilang_key_id(p, n)) == LUMIK_UNKNOWN && !pool_ref(b, p, n, &off)) { free(text); return; }
    }
    member_t m = id != LUMIK_UNKNOWN ? MEMBER_KNOWN | (uint32_t) id : off;
    free(text);
    if (b->replaying) return;   /* a merge's members come from objects whose names were unique */
    if (grow(b, &b->members, &b->members_cap, b->n_members + 1u, sizeof *b->members)) b->members[b->n_members++] = m;
}

#define MEMBERS_FEW 8u   /* an object of at most this many names is checked pair by pair; a larger one is heapsorted */

/* Whether no two of the `count` names are equal: a known name is its id, an unknown one equals another only in text. */
/* @cost O(n^2) per object; n <= MEMBERS_FEW */
static bool members_unique_few(const luminode_doc_t *document, const member_t *names, unsigned count)
{
    for (unsigned first = 0; first + 1u < count; first++) {
        for (unsigned second = first + 1u; second < count; second++) {
            if (names[first] == names[second]) return false;
            if (!((names[first] | names[second]) & MEMBER_KNOWN) && !strcmp(member_text(document, &names[first]), member_text(document, &names[second])))
                return false;
        }
    }
    return true;
}

/* An object's names checked as it closes, then let go. */
static void members_close(luminode_stream_t *b, const frame_t *f)
{
    unsigned n = b->n_members - f->base;
    b->n_members = f->base;
    if (n < 2u) return;   /* before the pointer is formed: `{}` leaves b->members NULL, and NULL + 0 is undefined (UBSan, the nightly fuzz) */
    member_t *names = b->members + f->base;
    if (n <= MEMBERS_FEW ? members_unique_few(b->doc, names, n) : members_unique(b->doc, names, n)) return;
    __atomic_add_fetch(&luminode_duplicates_refused, 1u, __ATOMIC_RELAXED);
    fail(b, LUMINODE_E_DUPLICATE);
}

static void on_end(luminode_stream_t *b)
{
    if (!b->depth || b->have_key) { fail(b, LUMINODE_E_SYNTAX); return; }
    b->depth--;
    const frame_t *f = &b->st[b->depth];
    if (f->obj) members_close(b, f);
    if (f->prev) luminode_set_mt(luminode_nd(b->doc, f->prev), luminode_mt(luminode_nd(b->doc, f->prev)) | LUMINODE_F_LAST);
    luminode_nd(b->doc, f->h)->pl = (uint16_t) (b->doc->n - f->h);   /* its subtree: the next sibling is that far on */
    pack_points(b, f);
    unsigned o = f->obj;   /* an old read form: a compare or a pick, else an `expr` or a `$` no reference, none kept */
    const frame_t *up = b->depth ? f - 1 : NULL;
    if ((o & OLD_REF) && ((o & OLD_NEVER) || (!(o & OLD_KEPT) && ((o & OLD_EXPR) || (!memchr(VALUE_REFERENCES, f->vkey, sizeof VALUE_REFERENCES)
                                                                                   && !(up && up->obj && up->vkey == LUMIK_BINDING))))))
        fail(b, LUMINODE_E_OLD_FORM);
}

/* Member name `text`, whose id is `id`. */
static void on_key_id(luminode_stream_t *stream, const char *text, unsigned length, int id)
{
    if (!stream->depth || !stream->st[stream->depth - 1].obj || stream->have_key) {
        fail(stream, LUMINODE_E_SYNTAX);
        return;
    }
    if (!text_ok(stream, text, length)) return;
    if (length && text[0] == '_') { stream->skip = 1; return; }
    stream->key_id = id;
    stream->key_esc = memchr(text, '\\', length) != NULL;
    stream->key_len = (uint16_t) length;
    if (stream->key_id == LUMIK_UNKNOWN && !pool_ref(stream, text, length, &stream->key_pool)) return;
    member_add(stream, text, length);
    stream->have_key = 1;
}

static void on_key(luminode_stream_t *b, const char *p, unsigned n)
{
    int id = lumilang_key_id(p, n);
    if (b->document && b->depth && b->st[b->depth - 1].obj) b->st[b->depth - 1].obj |= (uint8_t) old_bits(id);
    on_key_id(b, p, n, id);
}

/* A string holding a brace under root, components, layers, classes or `on` is a value; a root member (the script), a
 * `globals` default, `meta` and an `expr`'s own text are text. @req FMT-29 */
static bool value_string(const luminode_stream_t *stream, const char *text, unsigned length)
{
    if (!stream->document || stream->depth < 2 || (stream->have_key && stream->key_id == LUMIK_EXPR)) return false;
    unsigned top = stream->st[1].vkey;   /* the root member it is under */
    return memchr(text, '{', length) && (top - LUMIK_CLASSES <= LUMIK_ON - LUMIK_CLASSES || top == LUMIK_COMPONENTS);
}
_Static_assert(LUMIK_CLASSES + 1 == LUMIK_ROOT && LUMIK_ROOT + 1 == LUMIK_LAYERS && LUMIK_LAYERS + 1 == LUMIK_ON, "value_string() reads one range");

/* Node `handle` a value program of `text`: decoded, or with LUMINODE_F_ESCAPED its raw span. */
static void program_set(luminode_stream_t *stream, uint16_t handle, const char *text, unsigned length, unsigned flags)
{
    uint16_t offset;
    if (handle && pool_ref(stream, text, length, &offset)) value_set(stream, handle, LUMIN_PROGRAM | flags, offset);
}

static void on_string(luminode_stream_t *b, const char *p, unsigned n)
{
    if (!text_ok(b, p, n)) return;
    if (value_string(b, p, n)) {
        char text[256];   /* decoded, so the compile reads it from the pool as it is: no escape left to undo */
        bool escaped = memchr(p, '\\', n) != NULL;
        int m = escaped ? decode(p, n, text, sizeof text) : -1;
        program_set(b, value_begin(b), m >= 0 ? text : p, m >= 0 ? (unsigned) m : n, escaped && m < 0 ? LUMINODE_F_ESCAPED : 0u);
        return;
    }
    uint16_t h = value_begin(b), off;
    unsigned type;
    uint32_t v;
    if (!h) return;
    if (memchr(p, '\\', n)) {                 /* kept raw and flagged, never classified */
        if (pool_ref(b, p, n, &off)) value_set(b, h, LUMIN_STRING | LUMINODE_F_ESCAPED, off);
        return;
    }
    if (held_in_node(b->cur_vkey, p, n, &type, &v)) { value_set(b, h, type, v); return; }
    if (pool_ref(b, p, n, &off)) value_set(b, h, type, off);
}

static void on_number(luminode_stream_t *b, const char *p, unsigned n)
{
    int32_t v;
    uint16_t off;
    if (!number_ok(p, n)) { fail_at(b, LUMINODE_E_SYNTAX, along(b->at, -(long) n)); return; }
    uint16_t h = value_begin(b);
    if (!h) return;
    int c;
    if (int_of_span(p, n, &v)) value_set(b, h, LUMIN_INT, (uint32_t) v);
    else if (in_packable_pair(b) && (c = luminode_decimal_hundredths(p, n)) >= 0)
        value_set(b, h, LUMIN_NUMBER | LUMINODE_F_PENDING, (uint32_t) c | (p[n - 2] == '.' ? PENDING_ONE : 0u));
    else if (pool_ref(b, p, n, &off)) value_set(b, h, LUMIN_NUMBER, off);
}

static void on_literal(luminode_stream_t *b, unsigned type)
{
    uint16_t h = value_begin(b);
    if (h) value_set(b, h, type, 0);
}

/* --------------------------------------------- a tree fed as its text */

/* The first entry of the sorted `unknown[]` table at or after node `node`: value_begin() appends in preorder. */
/* @cost O(log names) per call */
static const luminode_unknown_t *unknown_from(const luminode_doc_t *doc, uint16_t node)
{
    unsigned low = 0, high = doc->n_unknown;
    while (low < high) {
        unsigned middle = (low + high) / 2u;
        if (doc->unknown[middle].node < node) low = middle + 1u;
        else high = middle;
    }
    return doc->unknown + low;
}

/* Leaf `node` of `doc`: the event a parse of luminode_write()'s text for it raises, from its span or, for a value held in
 * the node, the text luminode_str_copy() spells; an integer is set as on_number() sets one. */
static void replay_leaf(luminode_stream_t *stream, const luminode_doc_t *doc, uint16_t node)
{
    char held[24];
    unsigned length = 0;
    int type = luminode_type(doc, node);
    const char *text = type == LUMIN_STRING || type == LUMIN_NUMBER ? luminode_span(doc, node, &length) : NULL;
    if (type == LUMIN_STRING && luminode_is_value(doc, node)) {
        int written = luminode_str_copy(doc, node, held, sizeof held);
        text = held;
        length = written < 0 ? 0u : (unsigned) written;
    }
    if (type == LUMIN_INT) {
        uint16_t made = value_begin(stream);
        if (made) value_set(stream, made, LUMIN_INT, (uint32_t) luminode_int(doc, node));
    } else if (type == LUMIN_PROGRAM) {
        text = luminode_program(doc, node);
        program_set(stream, value_begin(stream), text, (unsigned) strlen(text), luminode_meta(doc, node) & LUMINODE_F_ESCAPED);
    } else if (type == LUMIN_NUMBER) on_number(stream, text, length);
    else if (type == LUMIN_STRING) on_string(stream, text ? text : "", length);
    else on_literal(stream, (unsigned) type);
}

/* A packed `points` array as the pairs luminode_write() spells, in hundredths, packed again as it closes. */
static void replay_packed(luminode_stream_t *stream, const luminode_doc_t *doc, uint16_t node)
{
    on_container(stream, 0);
    for (unsigned pair = 0; pair < luminode_packed_len(doc, node) && !stream->err; pair++) {
        uint16_t axis[2];
        luminode_packed_pair(doc, node, pair, &axis[0], &axis[1]);
        on_container(stream, 0);
        for (unsigned which = 0; which < 2u; which++) {
            char digits[12];
            unsigned value = axis[which];
            int written = value % 100u ? snprintf(digits, sizeof digits, "%u.%02u", value / 100u, value % 100u)
                                       : snprintf(digits, sizeof digits, "%u", value / 100u);
            on_number(stream, digits, (unsigned) written);
        }
        on_end(stream);
    }
    on_end(stream);
}

/* The member name of node `at`, fed by its id; `name` walks the sorted unknown names and is returned moved on. */
static const luminode_unknown_t *replay_key(luminode_stream_t *stream, const luminode_doc_t *doc, uint16_t at,
                                         const luminode_unknown_t *name, const luminode_unknown_t *names_end)
{
    int key = luminode_key(doc, at);
    if (key == LUMIK_UNKNOWN) {
        while (name < names_end && name->node < at) name++;
        bool found = name < names_end && name->node == at;
        on_key_id(stream, found ? luminode_pool_at(doc, name->off) : "", found ? name->len : 0u, key);
    } else if (key != LUMIK_NONE) {
        const char *text = lumilang_key_name(key);
        on_key_id(stream, text ? text : "", text ? (unsigned) strlen(text) : 0u, key);
    }
    return name;
}

/* Member `member` of `doc` and its subtree raised in preorder as a parse of its text raises them, so the tree built is
 * the one that parse builds, node for node and pool byte for pool byte, with no text written or tokenised. */
/* @cost O(nodes + text) per member; nodes = its subtree's, text = the pool bytes they name, hashed once */
static void replay(luminode_stream_t *stream, const luminode_doc_t *doc, uint16_t member)
{
    uint16_t end[LUMINODE_MAX_DEPTH];
    unsigned depth = 0;
    uint16_t stop = luminode_container(luminode_meta(doc, member)) ? (uint16_t) (member + luminode_at(doc, member)->pl)
                                                              : luminode_step(doc, member);
    const luminode_unknown_t *name = unknown_from(doc, member), *names_end = doc->unknown + doc->n_unknown;   /* walked along */
    for (uint16_t at = member; at < stop && !stream->err;) {
        for (; depth && at >= end[depth - 1u]; depth--) on_end(stream);
        name = replay_key(stream, doc, at, name, names_end);
        unsigned meta = luminode_meta(doc, at);
        if (luminode_container(meta) && !luminode_packed(doc, at)) {
            on_container(stream, (meta & LUMINODE_TYPE_MASK) == LUMIN_OBJECT);
            end[depth++] = (uint16_t) (at + luminode_at(doc, at)->pl);
            at++;
            continue;
        }
        if (luminode_packed(doc, at)) replay_packed(stream, doc, at);
        else replay_leaf(stream, doc, at);
        at = luminode_step(doc, at);
    }
    for (; depth && !stream->err; depth--) on_end(stream);
}

bool luminode_stream_member(luminode_stream_t *stream, const luminode_doc_t *doc, uint16_t member)
{
    if (stream->err) return false;
    if (stream->depth != 1 || !stream->st[0].obj || stream->have_key || stream->skip || !doc || !member
        || luminode_key(doc, member) == LUMIK_NONE)
        return fail(stream, LUMINODE_E_SYNTAX);
    stream->replaying = true;
    replay(stream, doc, member);
    stream->replaying = false;
    return !stream->err;
}

/* ------------------------------------------------------- the tokenizer */

enum { TY_NONE, TY_OBJECT, TY_ARRAY, TY_KEY };                                   /* what an open stack entry is */
enum { TS_FIRST, TS_VALUE, TS_STRING, TS_PRIM, TS_AFTER, TS_COLON };             /* what the next byte may be */
enum { EV_OBJECT, EV_OBJECT_END, EV_ARRAY, EV_ARRAY_END, EV_KEY, EV_STRING, EV_NUMBER, EV_TRUE, EV_FALSE, EV_NULL };

static int note_ok(luminode_stream_t *b, const char *p, unsigned type, unsigned n)
{
    if (type == EV_STRING || type == EV_KEY) return text_ok(b, p, n);
    return type != EV_NUMBER || number_ok(p, n) || fail_at(b, LUMINODE_E_SYNTAX, along(b->at, -(long) n));
}

/* Inside a `_` member: its depth is counted and its text and numbers are read
 * for syntax, as anywhere; nothing is built and nothing is counted. */
static void in_note(luminode_stream_t *b, unsigned type, unsigned n, const char *p)
{
    if (!note_ok(b, p, type, n)) return;
    switch (type) {
    case EV_OBJECT_END:
    case EV_ARRAY_END:
        if (b->skip < 2) fail(b, LUMINODE_E_SYNTAX);
        else if (--b->skip == 1) b->skip = 0;
        break;
    case EV_OBJECT:
    case EV_ARRAY:
        if (b->depth + b->skip > LUMINODE_MAX_DEPTH) fail(b, LUMINODE_E_TOO_DEEP);
        else b->skip++;
        break;
    case EV_KEY:
        if (b->skip == 1) fail(b, LUMINODE_E_SYNTAX);
        break;
    default:
        if (b->skip == 1) b->skip = 0;
    }
}

/* A key or string arrives in parts of at most TOK_PART bytes; it is gathered here
 * whole, because a piece boundary may fall anywhere in it. */
static int gather(luminode_stream_t *b, const char *p, unsigned n)
{
    if (b->s_len + n > LUMINODE_MAX_POOL) return fail(b, LUMINODE_E_TOO_BIG);
    if (b->s_len + n > b->s_cap) {
        unsigned cap = b->s_cap ? b->s_cap * 2u : 2u * TOK_PART;
        while (cap < b->s_len + n) cap *= 2u;
        char *t = mem(b, b->s, cap);
        if (!t) return 0;
        b->s = t;
        b->s_cap = cap;
    }
    memcpy(b->s + b->s_len, p, n);
    b->s_len += n;
    return 1;
}

/* A key or string, or a part of one (`last` unset), as the builder reads it. */
static void on_text(luminode_stream_t *b, const char *p, unsigned n, bool last, bool key)
{
    if (b->err) return;
    if (b->s_len || !last) {       /* in parts: gather it whole */
        if (!gather(b, p, n) || !last) return;
        p = b->s;
        n = b->s_len;
        b->s_len = 0;
    }
    if (b->skip) in_note(b, key ? EV_KEY : EV_STRING, n, p);
    else if (key) on_key(b, p, n);
    else on_string(b, p, n);
}

static void on_event(luminode_stream_t *b, unsigned type, const char *p, unsigned n)
{
    if (b->err) return;
    if (b->skip) {
        in_note(b, type, n, p);
        return;
    }
    switch (type) {
    case EV_OBJECT: on_container(b, 1); break;
    case EV_ARRAY:  on_container(b, 0); break;
    case EV_OBJECT_END:
    case EV_ARRAY_END: on_end(b); break;
    case EV_NUMBER: on_number(b, p, n); break;
    case EV_TRUE:  on_literal(b, LUMIN_TRUE); break;
    case EV_FALSE: on_literal(b, LUMIN_FALSE); break;
    case EV_NULL:  on_literal(b, LUMIN_NULL); break;
    default: break;
    }
}

LUMINODE_INLINE unsigned tok_top(const luminode_stream_t *b) { return b->sp ? b->stack[b->sp - 1] : (unsigned) TY_NONE; }

LUMINODE_INLINE bool tok_push(luminode_stream_t *b, unsigned type)
{
    if (b->sp >= sizeof b->stack) return false;
    b->stack[b->sp++] = (uint8_t) type;
    return true;
}

/* A `}` or `]`: the open object or array ends. */
static void tok_close(luminode_stream_t *b, char ch)
{
    unsigned top = tok_top(b);
    if (b->ts == TS_COLON || b->ts == TS_FIRST || top != (ch == '}' ? TY_OBJECT : TY_ARRAY)) { fail(b, LUMINODE_E_SYNTAX); return; }
    b->sp--;
    on_event(b, ch == '}' ? EV_OBJECT_END : EV_ARRAY_END, NULL, 0);
    if (tok_top(b) == TY_KEY) b->sp--;
    b->ts = b->sp ? TS_AFTER : TS_FIRST;
}

/* A `{` or `[`: a value, which the name before it, or a comma, has made due. */
static void tok_open(luminode_stream_t *b, char ch)
{
    if (b->ts == TS_COLON || b->ts == TS_AFTER || (b->ts == TS_VALUE && tok_top(b) == TY_OBJECT)) { fail(b, LUMINODE_E_SYNTAX); return; }
    on_event(b, ch == '{' ? EV_OBJECT : EV_ARRAY, NULL, 0);
    if (!tok_push(b, ch == '{' ? TY_OBJECT : TY_ARRAY)) { fail(b, LUMINODE_E_TOO_DEEP); return; }
    b->ts = TS_VALUE;
}

/* A byte that begins a number, `true`, `false` or `null`. */
static void tok_scalar(luminode_stream_t *b, char ch)
{
    if (b->ts != TS_VALUE || tok_top(b) == TY_OBJECT || !(ch == '-' || (ch >= '0' && ch <= '9') || ch == 't' || ch == 'f' || ch == 'n')) { fail(b, LUMINODE_E_SYNTAX); return; }
    b->ts = TS_PRIM;
    b->tbuf[0] = ch;
    b->tn = 1;
}

/* One byte that is no blank, in a state that takes no string or number's: the byte that starts a token, or
 * `,` `:` `}` `]`. Every refusal is where LwJSON's was, as it was: a byte the state does not take, a first byte that
 * is no `{` or `[`, a value before its name, a name or value where a comma or a close was due. */
static void tok_byte(luminode_stream_t *b, char ch)
{
    if (ch == '}' || ch == ']') tok_close(b, ch);
    else if (ch == '{' || ch == '[') tok_open(b, ch);
    else if (ch == ',' || ch == ':') {
        if (b->ts != (ch == ',' ? TS_AFTER : TS_COLON)) fail(b, LUMINODE_E_SYNTAX);
        else b->ts = TS_VALUE;
    } else if (ch == '"' && b->ts == TS_VALUE) {
        b->ts = TS_STRING;
        b->escaped = 0;
        b->tn = 0;
        b->str_at = b->at;
        b->plain = true;
    } else tok_scalar(b, ch);
}

/* The primitive in tbuf ends at the byte now being read (never taken): `true`, `false`, `null` or a number. */
static void tok_prim_end(luminode_stream_t *b)
{
    unsigned n = b->tn;
    const char *s = b->tbuf;
    unsigned top = tok_top(b);
    if (n == 4 && !memcmp(s, "true", 4)) on_event(b, EV_TRUE, NULL, 0);
    else if (n == 4 && !memcmp(s, "null", 4)) on_event(b, EV_NULL, NULL, 0);
    else if (n == 5 && !memcmp(s, "false", 5)) on_event(b, EV_FALSE, NULL, 0);
    else if (s[0] == '-' || (s[0] >= '0' && s[0] <= '9')) on_event(b, EV_NUMBER, s, n);
    else fail(b, n >= TOK_PRIM ? LUMINODE_E_TOO_BIG : LUMINODE_E_SYNTAX);   /* a name that is none of the three, or one too long */
    if (top == TY_KEY) b->sp--;
    b->ts = TS_AFTER;
}

/* `n` bytes of a key or string taken, none of them a newline unless `lines`: where the next byte is. */
static void tok_along(luminode_stream_t *b, const char *p, size_t n, bool lines)
{
    if (!lines) { b->at = along(b->at, (long) n); return; }
    for (size_t k = 0; k < n; k++) b->at = p[k] == '\n' ? (luminode_pos_t) { b->at.line + 1, 1, b->at.offset + 1 } : along(b->at, 1);
}

/* A string ends: its last part is `text`. */
static void tok_string_end(luminode_stream_t *b, const char *text, unsigned length)
{
    unsigned top = tok_top(b);
    on_text(b, text, length, true, top == TY_OBJECT);
    if (top == TY_OBJECT) {
        if (!tok_push(b, TY_KEY)) fail(b, LUMINODE_E_TOO_DEEP);
        b->ts = TS_COLON;
    } else {
        if (top == TY_KEY) b->sp--;
        b->ts = TS_AFTER;
    }
}

/* The run of an open key or string's bytes from `q`, at most `limit`: how many belong to it before its closing quote (`*closed`) or the limit; whether a
 * newline is among them (`*lines`); a backslash at the limit is left open (`escaped`). A printable ASCII byte is never looked at twice and needs no SEC-7 check. */
/* @cost O(limit) per call */
static size_t tok_scan(luminode_stream_t *b, const unsigned char *q, size_t limit, bool *closed, bool *lines)
{
    size_t j = 0;
    if (b->escaped) {                /* the byte after a backslash is part of the text whatever it is */
        b->escaped = 0;
        *lines = q[0] == '\n';
        j = 1;
    }
    for (;;) {
        while (j < limit && q[j] >= 0x20 && q[j] < 0x7F && q[j] != '"' && q[j] != '\\') j++;
        if (j == limit) break;
        if (q[j] == '"') { *closed = true; break; }
        b->plain = false;
        if (q[j] == '\\' && j + 1 == limit) { b->escaped = 1; j++; break; }
        if (q[j] == '\\') j++;       /* its escaped byte goes with it */
        *lines |= q[j] == '\n';
        j++;
    }
    return j;
}

/* The bytes of an open key or string, from `p`: taken up to and with its closing quote, or all of them. How many. A
 * part of TOK_PART bytes is handed on as it fills; the rest stays where it is read, or in tbuf across a piece. */
/* @cost O(n) per call; n = the bytes */
static size_t tok_string(luminode_stream_t *b, const char *p, size_t n)
{
    size_t i = 0;
    while (i < n && !b->err) {
        size_t room = TOK_PART - b->tn, limit = n - i < room ? n - i : room;
        const unsigned char *q = (const unsigned char *) p + i;
        bool closed = false, lines = false;
        size_t j = tok_scan(b, q, limit, &closed, &lines);
        const char *text = (const char *) q;
        unsigned length = (unsigned) j;
        bool full = !closed && b->tn + j == TOK_PART;
        if (b->tn && (closed || full)) {   /* the part's first bytes came in an earlier piece: one run with them */
            memcpy(b->tbuf + b->tn, q, j);
            text = b->tbuf;
            length += b->tn;
        }
        if (closed) {
            tok_along(b, (const char *) q, j, lines);
            tok_string_end(b, text, length);
            b->tn = 0;
            b->at = along(b->at, 1);   /* the quote */
            return i + j + 1u;
        }
        if (full) {                    /* the part fills at its last byte: where a refusal of it is */
            tok_along(b, (const char *) q, j - 1u, lines);
            on_text(b, text, length, false, tok_top(b) == TY_OBJECT);
            tok_along(b, (const char *) q + j - 1u, 1, lines);
            b->tn = 0;
        } else {                       /* the piece ends in it: kept for the next */
            memcpy(b->tbuf + b->tn, q, j);
            b->tn = (uint16_t) (b->tn + j);
            tok_along(b, (const char *) q, j, lines);
        }
        i += j;
    }
    return i;
}

/* ----------------------------------------------------------- the stream */

static uint32_t s_serial;

luminode_stream_t *luminode_stream_new(void)
{
    luminode_stream_t *b = luminode_mem_zero(1, sizeof *b, true);
    luminode_doc_t *d = b ? luminode_mem_zero(1, sizeof *d, true) : NULL;
    if (!b || !d) { free(b); free(d); return NULL; }
    b->doc = d;
    d->serial = __atomic_add_fetch(&s_serial, 1u, __ATOMIC_RELAXED);
    d->n = 1;                                   /* index 0 is LUMIN_NONE */
    b->at = (luminode_pos_t) { 1, 1, 0 };
    return b;
}

/* The space, tab, return and newline bytes that start `bytes` between tokens, taken as LwJSON takes them: a byte
 * that LwJSON ignored in every state but a string's and a number's, and that is no refusal. About half of a document's bytes are such runs: indentation. A form feed stays LwJSON's. */
/* @cost O(n) per call; n = the run */
static size_t blank_run(luminode_stream_t *b, const char *bytes, size_t count)
{
    size_t run = 0;
    unsigned lines = 0;
    size_t last_line = 0;
    for (; run < count; run++) {
        char ch = bytes[run];
        if (ch == ' ') continue;   /* indentation: most of them */
        if (ch == '\n') { lines++; last_line = run + 1u; }
        else if (ch != '\t' && ch != '\r') break;
    }
    if (!run) return 0;
    b->at.offset += run;
    if (lines) { b->at.line += lines; b->at.col = (unsigned) (run - last_line) + 1u; }
    else b->at.col += (unsigned) run;
    return run;
}

/* The bytes of a primitive open in tbuf, from `p`: how many are taken. It ends at a byte that is no part of it (not taken: the structure
 * reads it next, and `last` is the byte before) or when it holds one byte more than it may; a form feed is no white space and refuses. */
/* @cost O(n) per call; n = the bytes, at most TOK_PRIM */
static size_t tok_prim(luminode_stream_t *b, const char *p, size_t n)
{
    size_t i = 0;
    bool ended = false;
    for (; i < n; i++) {
        char ch = p[i];
        ended = ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n' || ch == '\f' || ch == ',' || ch == ']' || ch == '}';
        if (ended || b->tn >= TOK_PRIM) break;
        b->tbuf[b->tn++] = ch;
    }
    if (i) b->last = p[i - 1u];
    b->at = along(b->at, (long) i);
    if (i == n) return i;
    if (!ended) fail(b, LUMINODE_E_TOO_BIG);
    else if (p[i] == '\f') fail(b, LUMINODE_E_SYNTAX);
    else tok_prim_end(b);
    return i;
}

/* Refuses as early as the bytes allow: a limit, a syntax error or a SEC-7
 * refusal stops the feed, and every later call returns false at once. */
bool luminode_stream_feed(luminode_stream_t *b, const char *p, size_t n)
{
    if (b->err) return false;
    for (size_t i = 0; i < n && !b->err;) {
        if (b->ts == TS_STRING) { i += tok_string(b, p + i, n - i); continue; }
        if (b->ts == TS_PRIM) { i += tok_prim(b, p + i, n - i); continue; }
        char ch = p[i];
        if (ch <= ' ') {
            size_t blank = blank_run(b, p + i, n - i);
            if (blank) {
                i += blank;
                continue;
            }
        }
        if ((ch == '}' || ch == ']') && b->last == ',') return fail(b, LUMINODE_E_SYNTAX);   /* a comma before a close: what LwJSON lets through @req SEC-7; a form feed is no token, tok_byte() refuses it */
        b->last = ch;
        tok_byte(b, ch);
        b->at = along(b->at, 1);
        i++;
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
    char *base = d->pool[k] - 1, *t = luminode_mem(base, d->text_len - (k << LUMINODE_POOL_SHIFT), false);
    if (!t || t == base) return;
    for (unsigned j = k; j < used; j++) d->pool[j] = t + ((j - k) << LUMINODE_POOL_SHIFT) + (j == k);
}

/* Tables, the last node chunk, the pool and the unknown list, trimmed to
 * what the document holds. */
static void trim(luminode_doc_t *d)
{
    void *t;
    unsigned last = d->node_chunks - 1u, used = d->n - (last << LUMINODE_NODE_SHIFT);
    if ((t = luminode_mem(d->node[last], used * sizeof(luminode_t), false))) d->node[last] = t;
    trim_pool(d);
    if ((t = luminode_mem(d->node, d->node_chunks * sizeof *d->node, false))) d->node = t;
    if (d->pool_chunks && (t = luminode_mem(d->pool, d->pool_chunks * sizeof *d->pool, false))) d->pool = t;
    if (d->n_unknown && (t = luminode_mem(d->unknown, d->n_unknown * sizeof *d->unknown, false))) d->unknown = t;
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
    free(b->members);
    free(b);
    if (*err) { luminode_free(d); return NULL; }
    trim(d);
    return d;
}

luminode_doc_t *luminode_stream_finish(luminode_stream_t *b, luminode_err_t *err)
{
    return luminode_stream_finish_at(b, err, NULL);
}

/* The stream parser fed the whole text in one piece. The input may leave as
 * soon as this returns. @req FMT-2 @req CAP-3 @req CAP-5 */
void luminode_stream_document(luminode_stream_t *s)
{
    s->document = true;
}

static luminode_doc_t *parse_whole(const char *text, size_t len, luminode_err_t *err, luminode_pos_t *at, bool document)
{
    luminode_err_t dummy;
    if (!err) err = &dummy;
    if (!text) { *err = LUMINODE_E_SYNTAX; return NULL; }
    luminode_stream_t *b = luminode_stream_new();
    if (b) {
        b->whole = len < LUMINODE_POOL_CHUNK ? (uint8_t) len : 0;
        b->document = document;
        luminode_stream_feed(b, text, len);
    }
    return luminode_stream_finish_at(b, err, at);
}

luminode_doc_t *luminode_parse_at(const char *text, size_t len, luminode_err_t *err, luminode_pos_t *at)
{
    return parse_whole(text, len, err, at, false);
}

luminode_doc_t *luminode_parse_document_at(const char *text, size_t len, luminode_err_t *err, luminode_pos_t *at)
{
    return parse_whole(text, len, err, at, true);
}

luminode_doc_t *luminode_parse(const char *text, size_t len, luminode_err_t *err)
{
    return parse_whole(text, len, err, NULL, false);
}

/* The name hash of the last big root read: one at a time, keyed by the document and its parse. */
static struct { const luminode_doc_t *doc; uint32_t serial; uint16_t *slot; uint16_t cap, have; } s_names;

void luminode_names_release(void)
{
    free(s_names.slot);
    memset(&s_names, 0, sizeof s_names);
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

typedef struct { uint16_t at, end, last; } drop_open_t;   /* a container being copied: new handle, old end, last member */

/* The containers luminode_drop() has copied up to old node `h`: their sizes, and the last member's flag. */
static void drop_close(luminode_doc_t *d, drop_open_t *open, unsigned *depth, unsigned h, unsigned w)
{
    while (*depth && (h >= d->n || h >= open[*depth - 1u].end)) {
        drop_open_t *o = &open[--*depth];
        luminode_nd(d, o->at)->pl = (uint16_t) (w - o->at);
        if (o->last) luminode_set_mt(luminode_nd(d, o->last), luminode_mt(luminode_nd(d, o->last)) | LUMINODE_F_LAST);
    }
}

/* The unknown-name entries from `*u` before old node `end` dropped, and one at `h` kept as new node `w`. */
static void drop_unknown(luminode_doc_t *d, unsigned *u, unsigned *uw, unsigned h, unsigned end, unsigned w)
{
    for (; *u < d->n_unknown && d->unknown[*u].node < end; ++*u) {
        if (d->unknown[*u].node != h) continue;
        d->unknown[*uw] = d->unknown[*u];
        d->unknown[(*uw)++].node = (uint16_t) w;
    }
}

/* The nodes old node `h` takes: a container's subtree, a wide value's two, else one. */
static unsigned drop_span(const luminode_doc_t *doc, unsigned old_node)
{
    const luminode_t *node = luminode_nd(doc, (uint16_t) old_node);
    return luminode_container(luminode_mt(node)) ? node->pl : 1u + luminode_mt(node) / LUMINODE_F_WIDE;
}

/* `copy` nodes from old node `old_node` kept as new node `new_node` (moved once something has gone), and the member of
 * the innermost open container that is its last so far. */
static void drop_keep(luminode_doc_t *doc, drop_open_t *open, unsigned depth, unsigned new_node, unsigned old_node, unsigned copy, bool moved)
{
    for (unsigned offset = 0; moved && offset < copy; offset++)
        *luminode_nd(doc, (uint16_t) (new_node + offset)) = *luminode_nd(doc, (uint16_t) (old_node + offset));
    if (!depth) return;
    luminode_t *member = luminode_nd(doc, (uint16_t) new_node);
    luminode_set_mt(member, luminode_mt(member) & ~LUMINODE_F_LAST);
    open[depth - 1u].last = (uint16_t) new_node;
}

unsigned luminode_drop(luminode_doc_t *d, const uint8_t *drop)
{
    drop_open_t open[LUMINODE_MAX_DEPTH];
    unsigned depth = 0, w = 1, h = 1, gone = 0, u = 0, uw = 0;
    for (drop_close(d, open, &depth, h, w); h < d->n; drop_close(d, open, &depth, h, w)) {
        unsigned sub = drop_span(d, h);
        bool dropped = h > 1 && (drop[h >> 3] >> (h & 7u) & 1u), opens = !dropped && luminode_first(d, (uint16_t) h);
        drop_unknown(d, &u, &uw, dropped ? ~0u : h, dropped ? h + sub : h + 1u, w);
        if (dropped) {
            h += sub;
            gone += sub;
            continue;
        }
        unsigned copy = opens ? 1u : sub;   /* a packed array's pairs and a wide value's high half go with it */
        drop_keep(d, open, depth, w, h, copy, gone != 0);
        if (opens) open[depth++] = (drop_open_t) { (uint16_t) w, (uint16_t) (h + sub), 0 };
        w += copy;
        h += copy;
    }
    if (!gone) return 0;
    d->serial = __atomic_add_fetch(&s_serial, 1u, __ATOMIC_RELAXED);   /* the handles moved: caches keyed on it forget */
    d->n_unknown = (uint16_t) uw;
    d->n = (uint16_t) w;
    drop_chunks(d);
    trim(d);
    return gone;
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

/* Two spans, either NULL, with the same bytes. */
static bool same_bytes(const char *first, unsigned first_length, const char *second, unsigned second_length)
{
    return first_length == second_length && (!first_length || (first && second && !memcmp(first, second, first_length)));
}

/* A leaf's text: its span, or a value program's; NULL for a container and a value held in the node. */
static const char *node_text(const luminode_doc_t *doc, uint16_t node, unsigned *length)
{
    const char *program = luminode_program(doc, node);
    if (!program) return luminode_container(luminode_meta(doc, node)) ? NULL : luminode_span(doc, node, length);
    *length = (unsigned) strlen(program);
    return program;
}

/* Node `first_node` of `a` and `second_node` of `b` alike past their km: an unknown key's name (`named`), text or payload,
 * and the nodes luminode_step() passes over (a packed array's pairs, a wide value's high half). */
/* @cost O(pairs) per node; pairs = a packed array's, else at most one */
static bool same_node(const luminode_doc_t *first, uint16_t first_node, const luminode_doc_t *second, uint16_t second_node, bool named)
{
    const luminode_t *first_at = luminode_at(first, first_node), *second_at = luminode_at(second, second_node);
    unsigned first_length = 0, second_length = 0;
    if (named && luminode_ky(first_at) == LUMIK_UNKNOWN) {   /* a known key is its id, which km held */
        const char *first_key = luminode_key_span(first, first_node, &first_length), *second_key = luminode_key_span(second, second_node, &second_length);
        if (!same_bytes(first_key, first_length, second_key, second_length)) return false;
    }
    const char *first_text = node_text(first, first_node, &first_length), *second_text = node_text(second, second_node, &second_length);
    if (first_text || second_text) return same_bytes(first_text, first_length, second_text, second_length);
    if (first_at->pl != second_at->pl) return false;
    for (uint16_t extra = 1; extra < luminode_step(first, first_node) - first_node; extra++) {
        const luminode_t *first_more = luminode_at(first, (uint16_t) (first_node + extra)), *second_more = luminode_at(second, (uint16_t) (second_node + extra));
        if (first_more->km != second_more->km || first_more->pl != second_more->pl) return false;
    }
    return true;
}

/* @cost O(nodes) per call; nodes = the value's subtree, walked once in preorder */
bool luminode_same_value(const luminode_doc_t *first, uint16_t first_root, const luminode_doc_t *second, uint16_t second_root)
{
    if (!first_root || !second_root) return first_root == second_root;
    /* the value's own member name and place among its siblings are not the value */
    unsigned outside = (LUMINODE_F_LAST | LUMINODE_F_KEY_ESC) << 8 | 0xFFu;
    if ((luminode_at(first, first_root)->km ^ luminode_at(second, second_root)->km) & ~outside) return false;
    uint16_t end = (uint16_t) (luminode_container(luminode_meta(first, first_root)) ? first_root + luminode_at(first, first_root)->pl : luminode_step(first, first_root));
    for (uint16_t first_node = first_root, second_node = second_root; first_node < end; first_node = luminode_step(first, first_node), second_node = luminode_step(second, second_node)) {
        bool inside = first_node != first_root;
        if ((inside && luminode_at(first, first_node)->km != luminode_at(second, second_node)->km) || !same_node(first, first_node, second, second_node, inside)) return false;
    }
    return true;
}

/* --------------------------------------------------------------- accessors */

const char *luminode_span(const luminode_doc_t *d, uint16_t h, unsigned *len)
{
    const luminode_t *n = luminode_at(d, h);
    unsigned raw_type = luminode_mt(n) & LUMINODE_TYPE_MASK;
    int type = luminode_type(d, h);
    if ((type != LUMIN_STRING && type != LUMIN_NUMBER) || luminode_is_value(d, h)) {
        if (len) *len = 0;
        return NULL;
    }
    const char *s = raw_type == LUMINODE_STRING_WORD ? lumilang_value_name((int) n->pl) : luminode_pool_at(d, n->pl);
    if (len) *len = s ? (unsigned) strlen(s) : 0u;
    return s;
}

/* Member `h`'s entry in the sorted `unknown[]` table, or NULL. */
static const luminode_unknown_t *unknown_of(const luminode_doc_t *d, uint16_t h)
{
    const luminode_unknown_t *entry = unknown_from(d, h);
    return entry < d->unknown + d->n_unknown && entry->node == h ? entry : NULL;
}

const char *luminode_key_span(const luminode_doc_t *d, uint16_t h, unsigned *len)
{
    const luminode_t *n = luminode_at(d, h);
    if (luminode_ky(n) == LUMIK_NONE) { if (len) *len = 0; return NULL; }
    if (luminode_ky(n) != LUMIK_UNKNOWN) {
        const char *s = lumilang_key_name((int) luminode_ky(n));
        if (len) *len = s ? (unsigned) strlen(s) : 0u;
        return s;
    }
    const luminode_unknown_t *u = unknown_of(d, h);
    if (len) *len = u ? u->len : 0u;
    return u ? luminode_pool_at(d, u->off) : NULL;
}

bool luminode_key_off(const luminode_doc_t *d, uint16_t h, uint16_t *off)
{
    const luminode_unknown_t *u = luminode_ky(luminode_at(d, h)) == LUMIK_UNKNOWN ? unknown_of(d, h) : NULL;
    if (u) *off = u->off;
    return u != NULL;
}

static bool name_is(const luminode_doc_t *d, uint16_t k, const char *pre, unsigned plen, const char *name, unsigned len)
{
    unsigned kl = 0;
    const char *ks = luminode_key_span(d, k, &kl);
    return ks && kl == plen + len && !memcmp(ks, pre, plen) && !memcmp(ks + plen, name, len);
}

/* An unknown name is read off `*cursor`, which only moves forward: walk members in node order. */
/* @cost O(1) per member, amortised: the cursor passes each unknown[] entry once a walk */
static const char *name_at(const luminode_doc_t *doc, const luminode_t *node, uint16_t handle, const luminode_unknown_t **cursor,
                           unsigned *length)
{
    if (luminode_ky(node) != LUMIK_UNKNOWN) return luminode_key_span(doc, handle, length);
    const luminode_unknown_t *end = doc->unknown + doc->n_unknown;
    while (*cursor < end && (*cursor)->node < handle) (*cursor)++;
    bool named = *cursor < end && (*cursor)->node == handle;
    *length = named ? (*cursor)->len : 0u;
    return named ? luminode_pool_at(doc, (*cursor)->off) : NULL;
}

/* luminode_next() off a node already read. */
static uint16_t member_after(const luminode_t *node, uint16_t handle)
{
    unsigned meta = luminode_mt(node);
    return meta & LUMINODE_F_LAST ? 0u : (uint16_t) (handle + (luminode_container(meta) ? node->pl : 1u + meta / LUMINODE_F_WIDE));
}

/* luminode_same_value() of two same-named members, a leaf compared in place: half its cost on a state's members. */
/* @cost O(nodes of a container + bytes of a span) per member pair */
static bool member_same(const luminode_doc_t *was, const luminode_t *was_node, uint16_t was_handle, const luminode_doc_t *now,
                        const luminode_t *now_node, uint16_t now_handle)
{
    unsigned meta = luminode_mt(was_node), type = meta & LUMINODE_TYPE_MASK;
    if ((meta ^ luminode_mt(now_node)) & (LUMINODE_TYPE_MASK | LUMINODE_F_ESCAPED | LUMINODE_F_WIDE)) return false;   /* ESCAPED is PACKED on an array */
    if (luminode_container(meta) || (meta & LUMINODE_F_WIDE)) return luminode_same_value(was, was_handle, now, now_handle);
    if (type == LUMIN_NUMBER || type == LUMIN_STRING || type == LUMIN_PROGRAM)
        return !strcmp(luminode_pool_at(was, was_node->pl), luminode_pool_at(now, now_node->pl));   /* pooled spans end in a NUL */
    return was_node->pl == now_node->pl;
}

typedef struct {
    const luminode_doc_t *doc;
    uint16_t handle;   /* 0 past the last member */
    const luminode_t *node;
    const luminode_unknown_t *cursor;
    const char *name;
    unsigned length;
} member_walk_t;

static member_walk_t member_walk(const luminode_doc_t *doc)
{
    return (member_walk_t) { doc, luminode_first(doc, luminode_root(doc)), NULL, doc->unknown, NULL, 0 };
}

/* @cost O(1) per member, amortised, as name_at */
static bool member_named(member_walk_t *walk)
{
    walk->node = luminode_nd(walk->doc, walk->handle);
    walk->name = name_at(walk->doc, walk->node, walk->handle, &walk->cursor, &walk->length);
    return walk->name != NULL;
}

static void member_step(member_walk_t *walk) { walk->handle = member_after(walk->node, walk->handle); }

/* @cost O(members + unknowns + nodes of the containers and bytes of the spans compared) per call */
bool luminode_members_moved(const luminode_doc_t *was, const luminode_doc_t *now,
                         void (*moved)(void *context, const char *name, unsigned length), void *context)
{
    if (!luminode_root(was) || !luminode_root(now) || luminode_type(was, luminode_root(was)) != LUMIN_OBJECT
        || luminode_type(now, luminode_root(now)) != LUMIN_OBJECT) return false;
    member_walk_t old_walk = member_walk(was), new_walk = member_walk(now);
    for (; old_walk.handle && new_walk.handle; member_step(&old_walk), member_step(&new_walk)) {
        if (!member_named(&old_walk) || !member_named(&new_walk)
            || !same_bytes(old_walk.name, old_walk.length, new_walk.name, new_walk.length)) return false;
        if (!member_same(was, old_walk.node, old_walk.handle, now, new_walk.node, new_walk.handle))
            moved(context, new_walk.name, new_walk.length);
    }
    for (member_walk_t *rest = old_walk.handle ? &old_walk : &new_walk; rest->handle; member_step(rest)) {
        if (!member_named(rest)) return false;
        moved(context, rest->name, rest->length);   /* a member only one of them holds */
    }
    return true;
}

/* s_names' `cap` slots, every member of `root` at its name's, a repeated name's first only. */
/* @cost O(members + unknowns) once a parse; members <= LUMINODE_MAX_NODES */
static void names_fill(const luminode_doc_t *d, uint16_t root, unsigned cap)
{
    memset(s_names.slot, 0, cap * sizeof *s_names.slot);
    const luminode_unknown_t *cursor = d->unknown;
    for (uint16_t member = luminode_first(d, root), next; member; member = next) {
        const luminode_t *node = luminode_nd(d, member);
        unsigned key_length = 0;
        const char *key = name_at(d, node, member, &cursor, &key_length);
        next = member_after(node, member);
        if (!key) continue;
        unsigned slot = lumim_fnv(LUMIM_FNV0, key, key_length) & (cap - 1u);
        while (s_names.slot[slot] && !name_is(d, s_names.slot[slot], key, key_length, "", 0)) slot = (slot + 1u) & (cap - 1u);
        if (!s_names.slot[slot]) s_names.slot[slot] = member;
    }
    s_names.cap = (uint16_t) cap;
}

/* `d`'s root in s_names: every member's handle at its slot, a repeated name's first only; false when it is too small
 * to index or memory is short, and the caller walks. */
/* @cost O(members) once a parse; members <= LUMINODE_MAX_NODES */
static bool names_of(const luminode_doc_t *d)
{
    if (s_names.doc == d && s_names.serial == d->serial) return s_names.cap != 0;
    unsigned n = 0, cap = 2;
    uint16_t root = luminode_root(d);
    for (uint16_t k = luminode_first(d, root); k; k = luminode_next(d, k)) n++;
    while (cap < 2u * n) cap <<= 1;
    s_names.doc = d;
    s_names.serial = d->serial;
    s_names.cap = 0;
    if (n < LUMINODE_NAMES_MIN || cap > UINT16_MAX) return false;
    if (cap > s_names.have) {
        uint16_t *t = luminode_mem(s_names.slot, cap * sizeof *t, true);   /* where the documents live, past the reserve */
        if (!t) return false;
        s_names.slot = t;
        s_names.have = (uint16_t) cap;
    }
    names_fill(d, root, cap);
    return true;
}

/* @cost O(plen + len) per lookup at an indexed root, else O(members); members <= LUMINODE_MAX_NODES */
uint16_t luminode_find_name(const luminode_doc_t *d, uint16_t obj, const char *pre, unsigned plen, const char *name, unsigned len)
{
    if (!d || !obj || luminode_type(d, obj) != LUMIN_OBJECT) return 0;
    if (obj == luminode_root(d) && d->n > LUMINODE_NAMES_MIN && names_of(d)) {   /* fewer nodes hold fewer members */
        unsigned m = s_names.cap - 1u, i = lumim_fnv(lumim_fnv(LUMIM_FNV0, pre, plen), name, len) & m;
        for (; s_names.slot[i]; i = (i + 1u) & m)
            if (name_is(d, s_names.slot[i], pre, plen, name, len)) return s_names.slot[i];
        return 0;
    }
    for (uint16_t k = luminode_first(d, obj); k; k = luminode_next(d, k)) {
        unsigned kl = 0;
        const char *ks = luminode_key_span(d, k, &kl);
        if (ks && kl == plen + len && !memcmp(ks, pre, plen) && !memcmp(ks + plen, name, len)) return k;
    }
    return 0;
}

_Static_assert(LUMINODE_F_WIDE == 0x80u, "a leaf steps 1 + meta / LUMINODE_F_WIDE: the wide bit is the meta byte's top bit");

/* One loop over the members' nodes, no call a member: most lookups find their key, or miss, within two or three.
 * Given `keys`, it walks on to the last member and sets each member's key's bit there. @req UI-163 */
/* @cost O(members) per lookup; members <= 48 */
uint16_t luminode_get_keys(const luminode_doc_t *d, uint16_t obj, int key, uint32_t *keys)
{
    const luminode_t *n = luminode_nd(d, obj);
    if ((luminode_mt(n) & LUMINODE_TYPE_MASK) != LUMIN_OBJECT || n->pl <= 1u) return 0;
    uint16_t found = 0;
    for (unsigned k = obj + 1u;;) {
        const luminode_t *c = luminode_nd(d, (uint16_t) k);
        unsigned m = luminode_mt(c), member_key = luminode_ky(c);
        if ((int) member_key == key && !found) {
            found = (uint16_t) k;
            if (!keys) return found;
        }
        if (keys) keys[member_key >> 5] |= 1u << (member_key & 31u);
        if (m & LUMINODE_F_LAST) return found;
        k += luminode_container(m) ? c->pl : 1u + m / LUMINODE_F_WIDE;
    }
}

uint16_t luminode_get(const luminode_doc_t *d, uint16_t obj, int key) { return luminode_get_keys(d, obj, key, NULL); }

/* luminode_get() for a name the document may spell itself: an unknown name compared as text along the sorted unknown
 * names, which one search finds and the loop walks forward, so a member costs no call. */
/* @cost O(members + names) per lookup; members <= 48; bounded: the names are walked forward once */
uint16_t luminode_get_named(const luminode_doc_t *d, uint16_t obj, int key, const char *name, unsigned len)
{
    if (key != LUMIK_UNKNOWN) return luminode_get(d, obj, key);
    const luminode_t *n = luminode_nd(d, obj);
    if ((luminode_mt(n) & LUMINODE_TYPE_MASK) != LUMIN_OBJECT || n->pl <= 1u) return 0;
    const luminode_unknown_t *named = unknown_from(d, (uint16_t) (obj + 1u)), *end = d->unknown + d->n_unknown;
    for (unsigned k = obj + 1u;;) {
        const luminode_t *c = luminode_nd(d, (uint16_t) k);
        unsigned m = luminode_mt(c);
        if (luminode_ky(c) == LUMIK_UNKNOWN) {
            while (named < end && named->node < k) named++;
            if (named < end && named->node == k && named->len == len && !memcmp(luminode_pool_at(d, named->off), name, len))
                return (uint16_t) k;
        }
        if (m & LUMINODE_F_LAST) return 0;
        k += luminode_container(m) ? c->pl : 1u + m / LUMINODE_F_WIDE;
    }
}

uint16_t luminode_first(const luminode_doc_t *d, uint16_t h)
{
    const luminode_t *n = luminode_at(d, h);
    return luminode_container(luminode_mt(n)) && !(luminode_mt(n) & LUMINODE_F_PACKED) && n->pl > 1u ? (uint16_t) (h + 1u) : 0u;
}

uint16_t luminode_next(const luminode_doc_t *d, uint16_t h)
{
    return member_after(luminode_at(d, h), h);
}

unsigned luminode_len(const luminode_doc_t *d, uint16_t h)
{
    unsigned k = 0;
    for (uint16_t c = luminode_first(d, h); c; c = luminode_next(d, c)) k++;
    return k;
}

int32_t luminode_int(const luminode_doc_t *d, uint16_t h)
{
    const luminode_t *n = luminode_at(d, h);
    unsigned m = luminode_mt(n);
    if (m & LUMINODE_F_WIDE) return (int32_t) (n->pl | (uint32_t) luminode_at(d, (uint16_t) (h + 1u))->pl << 16);
    return (m & LUMINODE_TYPE_MASK) == LUMIN_INT ? (int16_t) n->pl : (int32_t) n->pl;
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

/* The character `\<escape>` stands for, or -1 (`u` is escape_hex's). */
static int escape_simple(char escape)
{
    switch (escape) {
    case '"':  return '"';
    case '\\': return '\\';
    case '/':  return '/';
    case 'b':  return '\b';
    case 'f':  return '\f';
    case 'n':  return '\n';
    case 'r':  return '\r';
    case 't':  return '\t';
    default:   return -1;
    }
}

/* The `\u` escape's digits at `text` (`left` bytes to the end; a high surrogate takes a following low one) as UTF-8 in `utf`:
 * the bytes made, 0 refused, and the input taken in `*used`. */
static int escape_hex(const char *text, unsigned left, unsigned *used, char *utf)
{
    unsigned point, low;
    if (left < 4 || !hex4(text, &point)) return 0;
    *used = 4;
    if (point >= 0xD800 && point <= 0xDBFF && left >= 10 && text[4] == '\\' && text[5] == 'u'
        && hex4(text + 6, &low) && low >= 0xDC00 && low <= 0xDFFF) {   /* surrogate pair */
        point = 0x10000u + ((point - 0xD800u) << 10) + (low - 0xDC00u);
        *used = 10;
    }
    return utf8(point, utf);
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
        if (e == 'u') {
            char utf[4];
            unsigned used = 0;
            int made = escape_hex(p + i, len - i, &used, utf);
            if (!made || o + (size_t) made >= cap) return -1;
            memcpy(buf + o, utf, (size_t) made);
            o += (size_t) made;
            i += used;
            continue;
        }
        int literal = escape_simple(e);
        if (literal < 0 || o + 1 >= cap) return -1;
        buf[o++] = (char) literal;
    }
    buf[o] = 0;
    return (int) o;
}

/* A value kept in the node, written back in its canonical spelling. */
static int value_copy(const luminode_doc_t *d, uint16_t h, char *buf, size_t cap)
{
    uint32_t v = (uint32_t) luminode_int(d, h);
    unsigned type = luminode_meta(d, h) & LUMINODE_TYPE_MASK;
    const char *unit = "mm";
    int n;
    if (type == LUMINODE_STRING_HEX) {
        n = snprintf(buf, cap, "#%06x", (unsigned) v);
    } else {
        char frac[8] = "";
        if (type == LUMINODE_STRING_PCT) { v *= 10u; unit = "%"; }   /* hundredths, as thousandths */
        unsigned f = (unsigned) (v % 1000u);
        if (f) {
            snprintf(frac, sizeof frac, ".%03u", f);
            for (size_t e = strlen(frac) - 1; frac[e] == '0'; e--) frac[e] = '\0';
        }
        n = snprintf(buf, cap, "%u%s%s", (unsigned) (v / 1000u), frac, unit);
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
