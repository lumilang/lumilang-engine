/*
 * luminode — LwJSON's stream parser to a flat typed node array. See luminode.h.
 *
 * @req FMT-2
 * @req CAP-3
 * @req SEC-7
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "luminode.h"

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
 * valid escapes, valid UTF-8. The span is kept raw. @req SEC-7 */
static int string_ok(const char *s, unsigned len)
{
    const unsigned char *p = (const unsigned char *) s;
    for (unsigned i = 0; i < len;) {
        unsigned n = 1;
        if (p[i] < 0x20) return 0;
        if (p[i] == '\\') n = escape_len(s, len, i);
        else if (p[i] >= 0x80) n = utf8_len(p, len, i);
        if (!n) return 0;
        i += n;
    }
    return 1;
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

typedef struct { uint16_t off, len, pool; } slot_t;   /* pool == 0xFFFF: empty */

/* Counting (doc == NULL) sizes the block and plans the pool: each kept span
 * gets the offset of the first equal one, recorded in seq[]. Filling writes
 * the block, reading seq[] back in the same order. */
typedef struct {
    const char  *text;
    size_t       pos;         /* the byte LwJSON is reading */
    luminode_doc_t *doc;
    luminode_err_t  err;
    unsigned     nodes, nunk, pool;
    slot_t      *slot;
    unsigned     nslot, used;
    uint16_t    *seq;
    unsigned     nseq, capseq, at;
    int          depth, root_seen, have_key, key_id, key_esc, cur_vkey;
    uint16_t     key_pool, key_len;
    frame_t      st[LUMINODE_MAX_DEPTH];
} build_t;

static int fail(build_t *b, luminode_err_t e) { if (!b->err) b->err = e; return 0; }

static uint32_t span_hash(const char *p, unsigned n)
{
    uint32_t h = 2166136261u;
    for (unsigned i = 0; i < n; i++) h = (h ^ (unsigned char) p[i]) * 16777619u;
    return h;
}

/* The slot holding this span, or the empty one it would go in; NULL past a
 * short probe, so crafted collisions cost a missed dedup, not O(n^2) time. */
static slot_t *slot_find(slot_t *tab, unsigned nslot, const char *text, const char *p, unsigned n)
{
    unsigned at = span_hash(p, n) & (nslot - 1u);
    for (unsigned probe = 0; tab[at].pool != 0xFFFF; at = (at + 1u) & (nslot - 1u)) {
        if (tab[at].len == n && !memcmp(text + tab[at].off, p, n)) break;
        if (++probe == 32) return NULL;
    }
    return &tab[at];
}

static int slots_grow(build_t *b)
{
    unsigned n = b->nslot ? b->nslot * 2u : 64u;
    slot_t *t = malloc(n * sizeof *t);
    if (!t) return fail(b, LUMINODE_E_NOMEM);
    memset(t, 0xFF, n * sizeof *t);
    for (unsigned i = 0; i < b->nslot; i++)
        if (b->slot[i].pool != 0xFFFF) {
            slot_t *s = slot_find(t, n, b->text, b->text + b->slot[i].off, b->slot[i].len);
            if (s) *s = b->slot[i];
        }
    free(b->slot);
    b->slot = t;
    b->nslot = n;
    return 1;
}

/* Plans one span's pool offset. @req CAP-5 */
static int pool_plan(build_t *b, const char *p, unsigned n, uint16_t *off)
{
    if ((b->used + 1u) * 4u > b->nslot * 3u && !slots_grow(b)) return 0;
    slot_t *s = slot_find(b->slot, b->nslot, b->text, p, n), fresh;
    if (!s || s->pool == 0xFFFF) {
        if (b->pool + n + 1u > LUMINODE_MAX_TEXT) return fail(b, LUMINODE_E_TOO_BIG);
        fresh = (slot_t) { (uint16_t) (p - b->text), (uint16_t) n, (uint16_t) b->pool };
        if (s) { *s = fresh; b->used++; }
        s = &fresh;
        b->pool += n + 1u;
    }
    if (b->nseq == b->capseq) {
        unsigned c = b->capseq ? b->capseq * 2u : 32u;
        uint16_t *q = realloc(b->seq, c * sizeof *q);
        if (!q) return fail(b, LUMINODE_E_NOMEM);
        b->seq = q;
        b->capseq = c;
    }
    *off = s->pool;
    b->seq[b->nseq++] = s->pool;
    return 1;
}

/* One span into the pool, NUL-terminated; a repeat is written again over the
 * same bytes. */
static int pool_ref(build_t *b, const char *p, unsigned n, uint16_t *off)
{
    if (!b->doc) return pool_plan(b, p, n, off);
    if (b->at >= b->nseq) return fail(b, LUMINODE_E_SYNTAX);
    *off = b->seq[b->at++];
    if ((unsigned) *off + n + 1u > b->doc->text_len) return fail(b, LUMINODE_E_SYNTAX);
    char *pool = (char *) b->doc->text;
    memcpy(pool + *off, p, n);
    pool[*off + n] = '\0';
    return 1;
}

static luminode_t *node_at(build_t *b, uint16_t h) { return &b->doc->node[h]; }

static int unknown_add(build_t *b, uint16_t h, uint16_t off, uint16_t len)
{
    if (b->doc) {
        if (b->doc->n_unknown >= b->nunk) return fail(b, LUMINODE_E_SYNTAX);
        b->doc->unknown[b->doc->n_unknown++] = (luminode_unknown_t) { h, off, len };
    } else {
        b->nunk++;
    }
    return 1;
}

/* Why a value may not start here, or LUMINODE_OK. */
static luminode_err_t value_refused(const build_t *b, const frame_t *f)
{
    if ((!f && b->root_seen) || (f && f->obj && !b->have_key)) return LUMINODE_E_SYNTAX;
    if (b->depth >= LUMINODE_MAX_DEPTH) return LUMINODE_E_TOO_DEEP;
    if (b->doc && b->nodes >= b->doc->n) return LUMINODE_E_SYNTAX;
    return b->nodes > LUMINODE_MAX_NODES ? LUMINODE_E_TOO_BIG : LUMINODE_OK;
}

static void node_link(build_t *b, frame_t *f, uint16_t h, int key)
{
    luminode_t *n = node_at(b, h);
    memset(n, 0, sizeof *n);
    n->key = (uint8_t) key;
    if (b->have_key && b->key_esc) n->meta = LUMINODE_F_KEY_ESC;
    if (f && f->prev) node_at(b, f->prev)->sib = h;
    else if (f) node_at(b, f->h)->meta |= LUMINODE_F_CHILD;
}

/* A value starts: depth, count, link to its parent, its key. 0 on failure. */
static uint16_t value_begin(build_t *b)
{
    frame_t *f = b->depth ? &b->st[b->depth - 1] : NULL;
    luminode_err_t why = b->err ? b->err : value_refused(b, f);
    if (why) return (uint16_t) fail(b, why);
    uint16_t h = (uint16_t) b->nodes++;
    int key = f && f->obj ? b->key_id : LUMIK_NONE;
    if (b->doc) node_link(b, f, h, key);
    if (f) f->prev = h;
    /* Entered as its value starts, so the table stays sorted by node. */
    if (key == LUMIK_UNKNOWN) unknown_add(b, h, b->key_pool, b->key_len);
    b->cur_vkey = f ? (f->obj ? b->key_id : f->vkey) : LUMIK_NONE;
    b->have_key = 0;
    b->root_seen = 1;
    return h;
}

static void value_set(build_t *b, uint16_t h, unsigned type, uint32_t payload)
{
    if (!b->doc) return;
    luminode_t *n = node_at(b, h);
    n->meta = (uint8_t) ((n->meta & ~LUMINODE_TYPE_MASK) | type);
    n->payload = payload;
}

static void on_container(build_t *b, int obj)
{
    uint16_t h = value_begin(b);
    if (!h) return;
    if (b->doc) node_at(b, h)->meta |= obj ? LUMIN_OBJECT : LUMIN_ARRAY;
    b->st[b->depth++] = (frame_t) { h, 0, (uint8_t) obj, (uint8_t) b->cur_vkey };
}

static void on_end(build_t *b)
{
    if (!b->depth || b->have_key) { fail(b, LUMINODE_E_SYNTAX); return; }
    b->depth--;
}

static void on_key(build_t *b, const char *p, unsigned n)
{
    if (!b->depth || !b->st[b->depth - 1].obj || b->have_key || !string_ok(p, n)) {
        fail(b, LUMINODE_E_SYNTAX);
        return;
    }
    b->key_id = lumilang_key_id(p, n);
    b->key_esc = memchr(p, '\\', n) != NULL;
    b->key_len = (uint16_t) n;
    if (b->key_id == LUMIK_UNKNOWN && !pool_ref(b, p, n, &b->key_pool)) return;
    b->have_key = 1;
}

static void on_string(build_t *b, const char *p, unsigned n)
{
    if (!string_ok(p, n)) { fail(b, LUMINODE_E_SYNTAX); return; }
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

static void on_number(build_t *b, const char *p, unsigned n)
{
    int32_t v;
    uint16_t off;
    if (!number_ok(p, n)) { fail(b, LUMINODE_E_SYNTAX); return; }
    uint16_t h = value_begin(b);
    if (!h) return;
    if (int_of_span(p, n, &v)) value_set(b, h, LUMIN_INT, (uint32_t) v);
    else if (pool_ref(b, p, n, &off)) value_set(b, h, LUMIN_NUMBER, off | ((uint32_t) n << 16));
}

static void on_literal(build_t *b, unsigned type)
{
    uint16_t h = value_begin(b);
    if (h) value_set(b, h, type, 0);
}

/* ------------------------------------------------------- driving LwJSON */

static void on_event(lwjson_stream_parser_t *jsp, lwjson_stream_type_t type)
{
    build_t *b = lwjson_stream_get_user_data(jsp);
    const char *end = b->text + b->pos;       /* the byte that ended this token */
    if (b->err) return;
    switch (type) {
    case LWJSON_STREAM_TYPE_OBJECT: on_container(b, 1); break;
    case LWJSON_STREAM_TYPE_ARRAY:  on_container(b, 0); break;
    case LWJSON_STREAM_TYPE_OBJECT_END:
    case LWJSON_STREAM_TYPE_ARRAY_END: on_end(b); break;
    case LWJSON_STREAM_TYPE_KEY:
        if (jsp->data.str.is_last) on_key(b, end - jsp->data.str.buff_total_pos, (unsigned) jsp->data.str.buff_total_pos);
        break;
    case LWJSON_STREAM_TYPE_STRING:
        if (jsp->data.str.is_last) on_string(b, end - jsp->data.str.buff_total_pos, (unsigned) jsp->data.str.buff_total_pos);
        break;
    case LWJSON_STREAM_TYPE_NUMBER: on_number(b, end - jsp->data.prim.buff_pos, (unsigned) jsp->data.prim.buff_pos); break;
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

static void build_run(build_t *b, size_t len)
{
    lwjson_stream_parser_t *jsp = malloc(sizeof *jsp);   /* ~700 B: heap, not the caller's stack */
    char last = 0;
    if (!jsp) { fail(b, LUMINODE_E_NOMEM); return; }
    lwjson_stream_init(jsp, on_event);
    lwjson_stream_set_user_data(jsp, b);
    for (size_t i = 0; i < len && !b->err; i++) {
        if (jsp->parse_state != LWJSON_STREAM_STATE_PARSING_STRING && !between_tokens_ok(b->text[i], &last)) {
            fail(b, LUMINODE_E_SYNTAX);
            break;
        }
        b->pos = i;
        lwjsonr_t r = lwjson_stream_parse(jsp, b->text[i]);
        if (r != lwjsonSTREAMINPROG && r != lwjsonSTREAMDONE && r != lwjsonSTREAMWAITFIRSTCHAR)
            fail(b, stream_error(jsp, r));
    }
    if (!b->err && (b->depth || !b->root_seen)) fail(b, LUMINODE_E_SYNTAX);
    free(jsp);
}

/* ------------------------------------------------------------------ parse */

static luminode_doc_t *block_new(unsigned nodes, unsigned nunk, unsigned pool)
{
    size_t head = sizeof(luminode_doc_t) + (size_t) nodes * sizeof(luminode_t)
                + (size_t) nunk * sizeof(luminode_unknown_t);
    unsigned char *block = calloc(1, head + pool);
    if (!block) return NULL;
    luminode_doc_t *d = (luminode_doc_t *) block;
    d->node     = (luminode_t *) (block + sizeof(luminode_doc_t));
    d->unknown  = (luminode_unknown_t *) (block + sizeof(luminode_doc_t) + (size_t) nodes * sizeof(luminode_t));
    d->text     = (const char *) (block + head);
    d->text_len = (uint16_t) pool;
    d->n        = (uint16_t) nodes;           /* the capacity while filling */
    return d;
}

/* Two passes of the one stream parser over the whole text: the first counts
 * nodes, unknown names and the deduplicated pool, the second fills a block of
 * exactly that size. The input may leave as soon as this returns.
 * @req FMT-2 @req CAP-3 @req CAP-5 */
luminode_doc_t *luminode_parse(const char *text, size_t len, luminode_err_t *err)
{
    luminode_err_t dummy;
    if (!err) err = &dummy;
    *err = LUMINODE_OK;
    if (!text) { *err = LUMINODE_E_SYNTAX; return NULL; }
    if (len > LUMINODE_MAX_TEXT) { *err = LUMINODE_E_TOO_BIG; return NULL; }

    build_t b = { .text = text, .nodes = 1 };
    build_run(&b, len);
    free(b.slot);
    luminode_doc_t *d = b.err ? NULL : block_new(b.nodes, b.nunk, b.pool);
    if (!d) {
        free(b.seq);
        *err = b.err ? b.err : LUMINODE_E_NOMEM;
        return NULL;
    }
    unsigned nodes = b.nodes, nunk = b.nunk, nseq = b.nseq;
    b = (build_t) { .text = text, .doc = d, .nodes = 1, .nunk = nunk, .seq = b.seq, .nseq = nseq };
    build_run(&b, len);
    free(b.seq);
    if (b.err || b.nodes != nodes || d->n_unknown != nunk || b.at != nseq) {
        free(d);
        *err = b.err ? b.err : LUMINODE_E_SYNTAX;
        return NULL;
    }
    return d;
}

void luminode_free(luminode_doc_t *d) { free(d); }

/* --------------------------------------------------------------- accessors */

const char *luminode_span(const luminode_doc_t *d, uint16_t h, unsigned *len)
{
    const luminode_t *n = &d->node[h];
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
    return d->text + (uint16_t) n->payload;
}

const char *luminode_key_span(const luminode_doc_t *d, uint16_t h, unsigned *len)
{
    const luminode_t *n = &d->node[h];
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
        return d->text + d->unknown[lo].off;
    }
    if (len) *len = 0;
    return NULL;
}

uint16_t luminode_get(const luminode_doc_t *d, uint16_t obj, int key)
{
    if (luminode_type(d, obj) != LUMIN_OBJECT) return 0;
    for (uint16_t k = luminode_first(d, obj); k; k = luminode_next(d, k))
        if (d->node[k].key == key) return k;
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
    uint32_t v = d->node[h].payload;
    int n;
    switch (d->node[h].meta & LUMINODE_TYPE_MASK) {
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
