/*
 * luminode — jsmn tokens to a flat typed node array. See luminode.h for the design.
 *
 * @req FMT-2
 * @req CAP-3
 */
#include <stdlib.h>
#include <string.h>

#define JSMN_STATIC
#define JSMN_STRICT       /* without this jsmn accepts `{"a" t "b" f "c" [1 2}}` */
#include "jsmn/jsmn.h"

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
    const jsmntok_t *tok;
    int              ntok;
    luminode_doc_t     *doc;
    unsigned         cap;        /* nodes allocated */
    unsigned         ucap;       /* unknown-member slots allocated */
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
        n->type = LUMIN_OBJECT;
        uint16_t prev = 0;
        for (int m = 0; m < t->size; m++) {
            if (i >= c->ntok) { c->err = LUMINODE_E_SYNTAX; c->depth--; return -1; }
            const jsmntok_t *kt = &c->tok[i];
            if (kt->type != JSMN_STRING) { c->err = LUMINODE_E_SYNTAX; c->depth--; return -1; }
            const char *kp = c->text + kt->start;
            unsigned klen = (unsigned) (kt->end - kt->start);
            int kid_id = lumilang_key_id(kp, klen);
            uint16_t child = 0;
            i = conv(c, i + 1, kid_id, kid_id, &child);
            if (i < 0) { c->depth--; return -1; }
            /* A member the schema does not name is not an error - section 10
             * requires it to be reported BY NAME, so keep the span. */
            if (kid_id == LUMIK_UNKNOWN && c->doc->n_unknown < c->ucap) {
                luminode_unknown_t *u = &c->doc->unknown[c->doc->n_unknown++];
                u->node = child;
                u->off = (uint16_t) kt->start;
                u->len = (uint16_t) klen;
            }
            if (span_has_escape(kp, klen))
                c->doc->node[child].flags |= LUMINODE_F_KEY_ESC;
            if (prev) c->doc->node[prev].sib = child;
            else      c->doc->node[h].kid = child;
            prev = child;
        }
        break;
    }
    case JSMN_ARRAY: {
        n->type = LUMIN_ARRAY;
        uint16_t prev = 0;
        for (int m = 0; m < t->size; m++) {
            uint16_t child = 0;
            i = conv(c, i, LUMIK_NONE, vkey, &child);
            if (i < 0) { c->depth--; return -1; }
            if (prev) c->doc->node[prev].sib = child;
            else      c->doc->node[h].kid = child;
            prev = child;
        }
        break;
    }
    case JSMN_STRING: {
        n->type = LUMIN_STRING;
        n->v.span.off = (uint16_t) start;
        n->v.span.len = (uint16_t) (end - start);
        const char *p = c->text + start;
        unsigned len = end - start;
        if (span_has_escape(p, len)) n->flags |= LUMINODE_F_ESCAPED;
        /* An escaped span is never classified: every word and every value
         * syntax the schema states is plain ASCII, so an escape cannot be
         * one, and decoding it here would mean a copy on the hot path. */
        else if (vkey > LUMIK_UNKNOWN)
            n->vocab = (uint8_t) lumilang_classify(vkey, p, len);
        break;
    }
    case JSMN_PRIMITIVE: {
        const char *p = c->text + start;
        unsigned len = end - start;
        if (len == 4 && !memcmp(p, "true", 4))       n->type = LUMIN_TRUE;
        else if (len == 5 && !memcmp(p, "false", 5)) n->type = LUMIN_FALSE;
        else if (len == 4 && !memcmp(p, "null", 4))  n->type = LUMIN_NULL;
        else {
            int32_t v;
            if (int_of_span(p, len, &v)) { n->type = LUMIN_INT; n->v.num = v; }
            else {
                n->type = LUMIN_NUMBER;
                n->v.span.off = (uint16_t) start;
                n->v.span.len = (uint16_t) len;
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

    /* 3. one allocation for everything retained: the header, the nodes and
     *    the unknown-member list, both sized by count_caps() to what this
     *    document holds rather than to an upper bound. @req CAP-3 */
    unsigned ucap;
    unsigned cap = count_caps(text, tok, ntok, &ucap);

    size_t sz = sizeof(luminode_doc_t)
              + (size_t) cap * sizeof(luminode_t)
              + (size_t) ucap * sizeof(luminode_unknown_t);
    unsigned char *block = calloc(1, sz);
    if (!block) { free(tok); *err = LUMINODE_E_NOMEM; return NULL; }

    luminode_doc_t *d = (luminode_doc_t *) block;
    d->text     = text;
    d->text_len = (uint16_t) len;
    d->node     = (luminode_t *) (block + sizeof(luminode_doc_t));
    d->unknown  = (luminode_unknown_t *) (block + sizeof(luminode_doc_t)
                                       + (size_t) cap * sizeof(luminode_t));
    d->n = 1;                                     /* index 0 is LUMIN_NONE */

    conv_t c = { text, tok, ntok, d, cap, ucap, 0, LUMINODE_OK };
    uint16_t root = 0;
    int rc = conv(&c, 0, LUMIK_NONE, LUMIK_NONE, &root);
    free(tok);                                    /* the tokens are scratch */

    if (rc < 0) { free(block); *err = c.err ? c.err : LUMINODE_E_SYNTAX; return NULL; }
    return d;
}

void luminode_free(luminode_doc_t *d) { free(d); }

/* --------------------------------------------------------------- accessors */

const char *luminode_span(const luminode_doc_t *d, uint16_t h, unsigned *len)
{
    const luminode_t *n = &d->node[h];
    if (n->type != LUMIN_STRING && n->type != LUMIN_NUMBER) { if (len) *len = 0; return NULL; }
    if (len) *len = n->v.span.len;
    return d->text + n->v.span.off;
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
    for (unsigned i = 0; i < d->n_unknown; i++)
        if (d->unknown[i].node == h) {
            if (len) *len = d->unknown[i].len;
            return d->text + d->unknown[i].off;
        }
    if (len) *len = 0;
    return NULL;
}

uint16_t luminode_get(const luminode_doc_t *d, uint16_t obj, int key)
{
    if (d->node[obj].type != LUMIN_OBJECT) return 0;
    for (uint16_t k = d->node[obj].kid; k; k = d->node[k].sib)
        if (d->node[k].key == key) return k;
    return 0;
}

unsigned luminode_len(const luminode_doc_t *d, uint16_t h)
{
    unsigned c = 0;
    for (uint16_t k = d->node[h].kid; k; k = d->node[k].sib) c++;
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

int luminode_str_copy(const luminode_doc_t *d, uint16_t h, char *buf, size_t cap)
{
    const luminode_t *n = &d->node[h];
    if (n->type != LUMIN_STRING) return -1;
    return decode(d->text + n->v.span.off, n->v.span.len, buf, cap);
}

int luminode_key_copy(const luminode_doc_t *d, uint16_t h, char *buf, size_t cap)
{
    unsigned len = 0;
    const char *s = luminode_key_span(d, h, &len);
    if (!s) return -1;
    return decode(s, len, buf, cap);
}
