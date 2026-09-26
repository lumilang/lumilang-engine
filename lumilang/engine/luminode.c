/*
 * luminode — jsmn tokens to a flat typed node array. See luminode.h for the design.
 *
 * @req FMT-2
 * @req CAP-3
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define JSMN_STATIC
#define JSMN_STRICT       /* without this jsmn accepts `{"a" t "b" f "c" [1 2}}` */
#include "jsmn.h"

#include "luminode.h"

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

/* ------------------------------------------------------------- conversion */

typedef struct {
    const char      *text;
    jsmntok_t       *tok;
    int              ntok;
    luminode_doc_t     *doc;
    unsigned         cap;        /* nodes allocated */
    unsigned         ucap;       /* unknown-member slots allocated */
    unsigned         pool_cap;   /* the planned pool, exact */
    unsigned         pooled;     /* spans written, to hold against the plan */
    int              depth;
    luminode_err_t      err;
} conv_t;

static uint16_t node_new(conv_t *c)
{
    if (c->doc->n >= c->cap) { c->err = LUMINODE_E_TOO_BIG; return 0; }
    uint16_t h = c->doc->n++;
    memset(&c->doc->node[h], 0, sizeof c->doc->node[h]);
    return h;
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

static int span_has_escape(const char *p, unsigned len)
{
    for (unsigned i = 0; i < len; i++) if (p[i] == '\\') return 1;
    return 0;
}

static int token_needs_pool(const char *text, const jsmntok_t *tok, int ti)
{
    const jsmntok_t *t = &tok[ti];
    unsigned len = (unsigned) (t->end - t->start);
    if (t->type == JSMN_STRING)
        return t->size == 0 || lumilang_key_id(text + t->start, len) == LUMIK_UNKNOWN;
    if (t->type != JSMN_PRIMITIVE) return 0;
    const char *p = text + t->start;
    int32_t ignored;
    return !(len == 4 && !memcmp(p, "true", 4))
        && !(len == 5 && !memcmp(p, "false", 5))
        && !(len == 4 && !memcmp(p, "null", 4))
        && !int_of_span(p, len, &ignored);
}

static int mm_milli(const char *p, unsigned len, uint32_t *out);

/* jsmn's `size` on a leaf is spare once the tokens are counted, so the key
 * id and the value's class are worked out once here and read back by
 * conv(): a key's size becomes KEY_CACHED + id, a string value's
 * VOCAB_CACHED - vocabulary. */
#define KEY_CACHED   2
#define VOCAB_CACHED (-2)

/* A string conv_string() will hold in the node under `key`, its class kept in
 * the token for conv() to read back. */
static int held_in_node(const char *text, jsmntok_t *t, int key)
{
    const char *p = text + t->start;
    unsigned len = (unsigned) (t->end - t->start);
    if (t->type != JSMN_STRING || key <= LUMIK_UNKNOWN || span_has_escape(p, len)) return 0;
    int v = lumilang_classify(key, p, len);
    t->size = VOCAB_CACHED - v;
    uint32_t mm;
    return (v > LUMIVV_FREE && v < LUMIVV_PX) || v == LUMIVV_PCT || v == LUMIVV_HEX
        || (v == LUMIVV_MM && mm_milli(p, len - 2, &mm));
}

/* Where the walk is: an open object or array, how many children it has
 * still to start, and the key a value in it is read under. */
typedef struct { int left; int vkey; bool obj, want_key; } plan_frame_t;

/* The key whose vocabulary conv() will apply to token `ti` - its member name
 * for an object member, the enclosing member's for an array element, exactly
 * as conv() passes `vkey` down - or -1 for a member name itself, whose id is
 * cached in its token. -2 when nested past LUMINODE_MAX_DEPTH. */
static int value_key(const char *text, jsmntok_t *tok, int ti,
                     plan_frame_t *st, int *depth)
{
    while (*depth > 0 && st[*depth - 1].left == 0) (*depth)--;
    plan_frame_t *top = *depth ? &st[*depth - 1] : NULL;
    jsmntok_t *t = &tok[ti];
    int key = LUMIK_NONE;
    if (top && top->obj && top->want_key) {
        t->size = KEY_CACHED + lumilang_key_id(text + t->start, (unsigned) (t->end - t->start));
        top->vkey = t->size - KEY_CACHED;
        top->want_key = false;
        return -1;
    }
    if (top) {
        key = top->vkey;
        top->left--;
        top->want_key = top->obj;
    }
    if ((t->type == JSMN_OBJECT || t->type == JSMN_ARRAY) && t->size > 0) {
        if (*depth >= LUMINODE_MAX_DEPTH) return -2;
        st[(*depth)++] = (plan_frame_t) { t->size, key, t->type == JSMN_OBJECT,
                                          t->type == JSMN_OBJECT };
    }
    return key;
}

static uint32_t span_hash(const char *p, unsigned n)
{
    uint32_t h = 2166136261u;
    for (unsigned i = 0; i < n; i++) h = (h ^ (unsigned char) p[i]) * 16777619u;
    return h;
}

/* A pooled token's size becomes POOLED - its offset; below every VOCAB_CACHED. */
#define POOLED (-1000)

/* Marks each token the pool keeps; the count, or -1 nested too deep. */
static int plan_mark(const char *text, jsmntok_t *tok, int ntok)
{
    plan_frame_t st[LUMINODE_MAX_DEPTH];
    int depth = 0, spans = 0;
    for (int ti = 0; ti < ntok; ti++) {
        int needs = token_needs_pool(text, tok, ti);
        int key = value_key(text, tok, ti, st, &depth);
        if (key == -2) return -1;
        if (needs && (key == -1 || !held_in_node(text, &tok[ti], key))) {
            tok[ti].size = POOLED + 1;
            spans++;
        }
    }
    return spans;
}

/* Plans the pool before it exists: each span that is kept is given the offset
 * of the first equal one, so the block is allocated exact and each distinct
 * string, NUL-terminated, is kept once. The table is freed before the block
 * is allocated. Returns the pool's size. @req CAP-5 */
static unsigned pool_plan(const char *text, jsmntok_t *tok, int ntok,
                          unsigned *planned, luminode_err_t *err)
{
    int spans = plan_mark(text, tok, ntok);
    unsigned total = 0, slots = 16;
    if (spans < 0) { *err = LUMINODE_E_TOO_DEEP; return 0; }
    *planned = (unsigned) spans;
    if (!spans) return 0;
    while (slots < (unsigned) spans * 3u / 2u) slots *= 2u;
    uint16_t *hash = calloc(slots, sizeof *hash);   /* token index + 1 */
    if (!hash) { *err = LUMINODE_E_NOMEM; return 0; }
    for (int ti = 0; ti < ntok && !*err; ti++) {
        if (tok[ti].size != POOLED + 1) continue;
        const char *p = text + tok[ti].start;
        unsigned n = (unsigned) (tok[ti].end - tok[ti].start), at = span_hash(p, n) & (slots - 1u);
        for (; hash[at]; at = (at + 1u) & (slots - 1u)) {
            const jsmntok_t *e = &tok[hash[at] - 1u];
            if ((unsigned) (e->end - e->start) == n && !memcmp(text + e->start, p, n)) break;
        }
        if (hash[at]) { tok[ti].size = tok[hash[at] - 1u].size; continue; }
        if (total + n + 1u > LUMINODE_MAX_TEXT) { *err = LUMINODE_E_TOO_BIG; break; }
        hash[at] = (uint16_t) (ti + 1);
        tok[ti].size = POOLED - (int) total;
        total += n + 1u;
    }
    free(hash);
    return *err ? 0 : total;
}

/* The planned span, written at its offset (again, for a repeat - the same
 * bytes). */
static void pool_add(conv_t *c, int ti, uint16_t *off, uint16_t *len)
{
    const jsmntok_t *t = &c->tok[ti];
    unsigned n = (unsigned) (t->end - t->start), o = (unsigned) (POOLED - t->size);
    *off = *len = 0;
    if (t->size > POOLED || o + n + 1u > c->pool_cap) { c->err = LUMINODE_E_TOO_BIG; return; }
    char *pool = (char *) c->doc->text;
    c->pooled++;
    memcpy(pool + o, c->text + t->start, n);
    pool[o + n] = '\0';
    *off = (uint16_t) o;
    *len = (uint16_t) n;
}

static void pool_node_add(conv_t *c, int ti, luminode_t *n)
{
    uint16_t off, len;
    pool_add(c, ti, &off, &len);
    n->payload = (uint32_t) off | ((uint32_t) len << 16);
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
 * id, a length as a number, a colour as RGB. Only free text is pooled. */
static void conv_string(conv_t *c, luminode_t *n, int ti, int vkey,
                        unsigned start, unsigned end)
{
    const char *p = c->text + start;
    unsigned len = end - start;
    n->meta = LUMIN_STRING;
    if (span_has_escape(p, len)) {
        pool_node_add(c, ti, n);
        n->meta |= LUMINODE_F_ESCAPED;
        return;
    }
    int size = c->tok[ti].size;
    int vocab = size <= VOCAB_CACHED && size > POOLED ? VOCAB_CACHED - size
              : vkey > LUMIK_UNKNOWN ? lumilang_classify(vkey, p, len) : LUMIVV_FREE;
    uint32_t v = 0;
    if (vocab > LUMIVV_FREE && vocab < LUMIVV_PX) {
        n->payload = (uint32_t) vocab;
        n->meta = LUMINODE_STRING_WORD;
    } else if (vocab == LUMIVV_MM && mm_milli(p, len - 2, &v)) {
        n->payload = v;
        n->meta = LUMINODE_STRING_MM;
    } else if (vocab == LUMIVV_PCT) {
        for (unsigned i = 0; i + 1 < len; i++) v = v * 10u + (unsigned) (p[i] - '0');
        n->payload = v;
        n->meta = LUMINODE_STRING_PCT;
    } else if (vocab == LUMIVV_HEX) {
        for (unsigned i = 1; i < len; i++) v = (v << 4) | hex_digit(p[i]);
        n->payload = v;
        n->meta = LUMINODE_STRING_HEX;
    } else {
        pool_node_add(c, ti, n);
        if (vocab == LUMIVV_PX) n->meta = LUMINODE_STRING_PX;
        else if (vocab == LUMIVV_MM) n->meta = LUMINODE_STRING_MM_SPAN;
    }
}

/* A member name's id: cached by pool_plan(), or an unknown name it pooled. */
static int member_key(const conv_t *c, const jsmntok_t *kt)
{
    if (kt->size >= KEY_CACHED) return kt->size - KEY_CACHED;
    if (kt->size <= POOLED) return LUMIK_UNKNOWN;
    return lumilang_key_id(c->text + kt->start, (unsigned) (kt->end - kt->start));
}

/* A member the schema does not name is not an error - section 10 requires it
 * to be reported BY NAME, so its span is kept. Entered before its value, whose
 * node is the next one, so the table stays sorted by node for
 * luminode_key_span(). */
static void note_unknown(conv_t *c, int key_ti)
{
    if (c->doc->n_unknown >= c->ucap) return;
    luminode_unknown_t *u = &c->doc->unknown[c->doc->n_unknown++];
    u->node = c->doc->n;
    pool_add(c, key_ti, &u->off, &u->len);
}

/* Convert the value at token index `ti`. `key` is the member id when this
 * value is an object member, and `vkey` is the key whose vocabulary applies —
 * they differ inside an array, where the element has no key of its own but
 * still belongs to the enclosing member. Returns the index of the token after
 * this value's subtree, or -1 on failure. */
static int conv(conv_t *c, int ti, int key, int vkey, uint16_t *out)
{
    if (ti >= c->ntok) { c->err = LUMINODE_E_SYNTAX; return -1; }
    if (++c->depth > LUMINODE_MAX_DEPTH) { c->err = LUMINODE_E_TOO_DEEP; return -1; }

    const jsmntok_t *t = &c->tok[ti];
    uint16_t h = node_new(c);
    if (!h) { c->depth--; return -1; }
    luminode_t *n = &c->doc->node[h];
    n->key = (uint8_t) key;
    *out = h;

    unsigned start = (unsigned) t->start, end = (unsigned) t->end;
    int i = ti + 1;

    switch (t->type) {
    case JSMN_OBJECT: {
        n->meta = LUMIN_OBJECT;
        uint16_t prev = 0;
        for (int m = 0; m < t->size; m++) {
            if (i >= c->ntok) { c->err = LUMINODE_E_SYNTAX; c->depth--; return -1; }
            int key_ti = i;
            const jsmntok_t *kt = &c->tok[i];
            if (kt->type != JSMN_STRING) { c->err = LUMINODE_E_SYNTAX; c->depth--; return -1; }
            const char *kp = c->text + kt->start;
            unsigned klen = (unsigned) (kt->end - kt->start);
            int kid_id = member_key(c, kt);
            if (kid_id == LUMIK_UNKNOWN) note_unknown(c, key_ti);
            uint16_t child = 0;
            i = conv(c, i + 1, kid_id, kid_id, &child);
            if (i < 0) { c->depth--; return -1; }
            if (span_has_escape(kp, klen))
                c->doc->node[child].meta |= LUMINODE_F_KEY_ESC;
            if (prev) c->doc->node[prev].sib = child;
            else      c->doc->node[h].meta |= LUMINODE_F_CHILD;
            prev = child;
        }
        break;
    }
    case JSMN_ARRAY: {
        n->meta = LUMIN_ARRAY;
        uint16_t prev = 0;
        for (int m = 0; m < t->size; m++) {
            uint16_t child = 0;
            i = conv(c, i, LUMIK_NONE, vkey, &child);
            if (i < 0) { c->depth--; return -1; }
            if (prev) c->doc->node[prev].sib = child;
            else      c->doc->node[h].meta |= LUMINODE_F_CHILD;
            prev = child;
        }
        break;
    }
    case JSMN_STRING:
        conv_string(c, n, ti, vkey, start, end);
        break;
    case JSMN_PRIMITIVE: {
        const char *p = c->text + start;
        unsigned len = end - start;
        if (len == 4 && !memcmp(p, "true", 4))       n->meta = LUMIN_TRUE;
        else if (len == 5 && !memcmp(p, "false", 5)) n->meta = LUMIN_FALSE;
        else if (len == 4 && !memcmp(p, "null", 4))  n->meta = LUMIN_NULL;
        else {
            int32_t v;
            if (int_of_span(p, len, &v)) { n->meta = LUMIN_INT; n->payload = (uint32_t) v; }
            else {
                n->meta = LUMIN_NUMBER;
                pool_node_add(c, ti, n);
            }
        }
        break;
    }
    default:
        c->err = LUMINODE_E_SYNTAX; c->depth--; return -1;
    }
    c->depth--;
    return i;
}

/* ------------------------------------------------------------------ parse */

/* How many nodes and how many unknown-key slots this document actually
 * holds. Replaces `ntok + 1` nodes and one slot per member: over the 37
 * documents in this tree that upper bound left 4,407 node slots and 4,329
 * unknown slots never written - 78,858 bytes at the target's pointer size,
 * held for the life of the screen rather than freed with the tokens.
 * @req CAP-3
 *
 * A member NAME is a token that never becomes a node, and jsmn's own test
 * for one is a string with a non-zero `size` (see the strict-mode "must not
 * be keys of the object" check in jsmn.h): it points `toksuper` at the key
 * when it reads the `:`, so the value's arrival is counted on the key and a
 * string that is a value keeps size 0. Classifying each name here is the
 * second lumilang_key_id() call on it, and it is what makes the unknown list
 * exact instead of one slot per member - a well-formed document has almost
 * none. It answers the same bytes conv() will ask about, so the two counts
 * cannot disagree.
 *
 * If that reasoning is ever wrong the existing guards hold: node_new()
 * refuses past `cap` with LUMINODE_E_TOO_BIG and conv() drops an unknown past
 * `ucap`, neither of which writes outside the block. What would say so is
 * test_luminode.c, which holds this tree's whole corpus against cJSON. */
static unsigned count_caps(const char *text, const jsmntok_t *tok, int ntok,
                           unsigned *ucap)
{
    unsigned members = 0;
    *ucap = 0;
    for (int i = 0; i < ntok; i++) {
        if (tok[i].type != JSMN_STRING || tok[i].size == 0) continue;
        members++;
        if (lumilang_key_id(text + tok[i].start,
                         (unsigned) (tok[i].end - tok[i].start)) == LUMIK_UNKNOWN)
            (*ucap)++;
    }
    return (unsigned) ntok - members + 1;         /* +1: the index-0 sentinel */
}

luminode_doc_t *luminode_parse(const char *text, size_t len, luminode_err_t *err)
{
    luminode_err_t dummy;
    if (!err) err = &dummy;
    *err = LUMINODE_OK;

    if (!text) { *err = LUMINODE_E_SYNTAX; return NULL; }
    if (len > LUMINODE_MAX_TEXT) { *err = LUMINODE_E_TOO_BIG; return NULL; }

    /* 1. how many tokens? jsmn answers without allocating anything. */
    jsmn_parser p;
    jsmn_init(&p);
    int ntok = jsmn_parse(&p, text, len, NULL, 0);
    if (ntok < 0) { *err = LUMINODE_E_SYNTAX; return NULL; }
    if (ntok == 0) { *err = LUMINODE_E_SYNTAX; return NULL; }
    if ((unsigned) ntok > LUMINODE_MAX_NODES) { *err = LUMINODE_E_TOO_BIG; return NULL; }

    /* 2. the token array is HEAP and TRANSIENT. Not the stack: 304 tokens for
     *    a 2,756-byte document, and issue #76 is an open stack overflow. */
    jsmntok_t *tok = malloc((size_t) ntok * sizeof *tok);
    if (!tok) { *err = LUMINODE_E_NOMEM; return NULL; }
    jsmn_init(&p);
    if (jsmn_parse(&p, text, len, tok, (unsigned) ntok) < 0) {
        free(tok); *err = LUMINODE_E_SYNTAX; return NULL;
    }

    /* 3. The permanent form owns only data a renderer can still read: typed
     *    nodes, unknown names, and one copy of each distinct string or
     *    non-integer literal. The input may leave as soon as this returns.
     *    @req FMT-2 @req CAP-3 @req CAP-5 */
    unsigned ucap;
    unsigned cap = count_caps(text, tok, ntok, &ucap);
    luminode_err_t perr = LUMINODE_OK;
    unsigned planned = 0;
    unsigned pool = pool_plan(text, tok, ntok, &planned, &perr);
    if (perr) { free(tok); *err = perr; return NULL; }

    size_t head = sizeof(luminode_doc_t) + (size_t) cap * sizeof(luminode_t)
                + (size_t) ucap * sizeof(luminode_unknown_t);
    unsigned char *block = calloc(1, head + pool);
    if (!block) { free(tok); *err = LUMINODE_E_NOMEM; return NULL; }

    luminode_doc_t *d = (luminode_doc_t *) block;
    d->text     = (const char *) (block + head);
    d->text_len = (uint16_t) pool;
    d->node     = (luminode_t *) (block + sizeof(luminode_doc_t));
    d->unknown  = (luminode_unknown_t *) (block + sizeof(luminode_doc_t)
                                       + (size_t) cap * sizeof(luminode_t));
    d->n = 1;                                     /* index 0 is LUMIN_NONE */

    conv_t c = { text, tok, ntok, d, cap, ucap, pool, 0, 0, LUMINODE_OK };
    uint16_t root = 0;
    int rc = conv(&c, 0, LUMIK_NONE, LUMIK_NONE, &root);
    free(tok);                                    /* the tokens are scratch */

    /* The plan and the conversion must agree span for span. */
    if (rc < 0 || c.err || c.pooled != planned) {
        free(block); *err = c.err ? c.err : LUMINODE_E_SYNTAX; return NULL;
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
