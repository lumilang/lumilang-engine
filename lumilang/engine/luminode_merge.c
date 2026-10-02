/*
 * luminode_merge - a document written back as JSON, and two merged, for a state
 * and a patch that arrive as trees. Only luminode.h's public API; linked where
 * plug_doc.c is, so the renderer alone carries none of it.
 *
 * @req CAP-6
 */
#include <stdio.h>
#include <string.h>

#include "luminode.h"


/* JSON out through a small buffer to a sink, never whole. */
typedef struct {
    luminode_sink_fn sink;
    void *ctx;
    int ok;
    unsigned n;
    char buf[64];
} out_t;

static void out_flush(out_t *o)
{
    if (o->ok && o->n && !o->sink(o->ctx, o->buf, o->n)) o->ok = 0;
    o->n = 0;
}

static void out_put(out_t *o, const char *p, size_t n)
{
    if (n > sizeof o->buf - o->n) {
        out_flush(o);
        if (n > sizeof o->buf) {
            if (o->ok && !o->sink(o->ctx, p, n)) o->ok = 0;
            return;
        }
    }
    memcpy(o->buf + o->n, p, n);
    o->n += (unsigned) n;
}

static void out_str(out_t *o, const char *s) { out_put(o, s, strlen(s)); }

static void out_quoted(out_t *o, const char *p, unsigned n)
{
    out_put(o, "\"", 1);
    out_put(o, p, n);   /* the span as read: its escapes are still in it */
    out_put(o, "\"", 1);
}

static void write_value(out_t *o, const luminode_doc_t *d, uint16_t h);

static void write_member(out_t *o, const luminode_doc_t *d, uint16_t h)
{
    unsigned len = 0;
    const char *k = luminode_key_span(d, h, &len);
    out_quoted(o, k ? k : "", k ? len : 0u);
    out_put(o, ":", 1);
    write_value(o, d, h);
}

static void write_string(out_t *o, const luminode_doc_t *d, uint16_t h)
{
    char held[24];
    unsigned len = 0;
    const char *s = luminode_span(d, h, &len);
    if (luminode_is_value(d, h)) {
        int n = luminode_str_copy(d, h, held, sizeof held);
        s = held;
        len = n < 0 ? 0u : (unsigned) n;
    }
    out_quoted(o, s ? s : "", s ? len : 0u);
}

/* A packed pair's coordinate: hundredths as `W` or `W.FF`. */
static void write_hundredths(out_t *o, unsigned v)
{
    char num[12];
    int n = v % 100u ? snprintf(num, sizeof num, "%u.%02u", v / 100u, v % 100u) : snprintf(num, sizeof num, "%u", v / 100u);
    out_put(o, num, (size_t) n);
}

static void write_packed(out_t *o, const luminode_doc_t *d, uint16_t h)
{
    out_put(o, "[", 1);
    for (unsigned k = 0; k < luminode_packed_len(d, h); k++) {
        uint16_t x, y;
        luminode_packed_pair(d, h, k, &x, &y);
        out_put(o, k ? ",[" : "[", k ? 2 : 1);
        write_hundredths(o, x);
        out_put(o, ",", 1);
        write_hundredths(o, y);
        out_put(o, "]", 1);
    }
    out_put(o, "]", 1);
}

static void write_container(out_t *o, const luminode_doc_t *d, uint16_t h, bool obj)
{
    if (!obj && luminode_packed(d, h)) { write_packed(o, d, h); return; }
    out_put(o, obj ? "{" : "[", 1);
    for (uint16_t k = luminode_first(d, h); k; k = luminode_next(d, k)) {
        if (k != luminode_first(d, h)) out_put(o, ",", 1);
        if (obj) write_member(o, d, k);
        else write_value(o, d, k);
    }
    out_put(o, obj ? "}" : "]", 1);
}

static void write_value(out_t *o, const luminode_doc_t *d, uint16_t h)
{
    static const char *const literal[] = { [LUMIN_NULL] = "null", [LUMIN_TRUE] = "true", [LUMIN_FALSE] = "false" };
    char num[16];
    unsigned len = 0;
    int type = luminode_type(d, h);
    if (type == LUMIN_STRING) write_string(o, d, h);
    else if (type == LUMIN_ARRAY || type == LUMIN_OBJECT) write_container(o, d, h, type == LUMIN_OBJECT);
    else if (type == LUMIN_NUMBER) {
        const char *s = luminode_span(d, h, &len);
        out_put(o, s, len);
    } else if (type == LUMIN_INT) {
        snprintf(num, sizeof num, "%ld", (long) luminode_int(d, h));
        out_str(o, num);
    } else if (type == LUMIN_NULL || type == LUMIN_TRUE || type == LUMIN_FALSE) out_str(o, literal[type]);
}

bool luminode_write(const luminode_doc_t *d, luminode_sink_fn sink, void *ctx)
{
    out_t o = { sink, ctx, 1, 0, { 0 } };
    if (!d || !luminode_root(d)) return false;
    write_value(&o, d, luminode_root(d));
    out_flush(&o);
    return o.ok;
}

/* Member `h` of `a` and member `k` of `b` have the same name. */
static bool same_key(const luminode_doc_t *a, uint16_t h, const luminode_doc_t *b, uint16_t k)
{
    if (luminode_key(a, h) != luminode_key(b, k)) return false;
    if (luminode_key(a, h) != LUMIK_UNKNOWN) return true;
    unsigned la = 0, lb = 0;
    const char *sa = luminode_key_span(a, h, &la), *sb = luminode_key_span(b, k, &lb);
    return la == lb && sa && sb && !memcmp(sa, sb, la);
}

/* `d`'s top-level member named as `a`'s member `h`, before `stop`; 0 if none. */
static uint16_t member_like(const luminode_doc_t *d, const luminode_doc_t *a, uint16_t h, uint16_t stop)
{
    if (!d) return 0;
    for (uint16_t k = luminode_first(d, luminode_root(d)); k && k != stop; k = luminode_next(d, k))
        if (same_key(d, k, a, h)) return k;
    return 0;
}

static bool is_object(const luminode_doc_t *d)
{
    return !d || luminode_type(d, luminode_root(d)) == LUMIN_OBJECT;
}

static bool feed_sink(void *s, const char *p, size_t n) { return luminode_stream_feed(s, p, n); }

static void merged_member(out_t *o, bool *first, const luminode_doc_t *d, uint16_t h, bool keep_nulls)
{
    if (!keep_nulls && luminode_type(d, h) == LUMIN_NULL) return;
    if (!*first) out_put(o, ",", 1);
    *first = false;
    write_member(o, d, h);
}

/* Written through the parser, so a merge meets every limit and the reserve a
 * parse does, and a refusal frees all it built. @req CAP-6 */
luminode_doc_t *luminode_merge(const luminode_doc_t *base, const luminode_doc_t *over, bool keep_nulls,
                         luminode_err_t *err)
{
    luminode_err_t dummy;
    if (!err) err = &dummy;
    if (!is_object(base) || !is_object(over)) { *err = LUMINODE_E_SYNTAX; return NULL; }
    luminode_stream_t *s = luminode_stream_new();
    if (!s) { *err = LUMINODE_E_NOMEM; return NULL; }
    out_t o = { feed_sink, s, 1, 0, { 0 } };
    bool first = true;
    out_put(&o, "{", 1);
    if (base)
        for (uint16_t h = luminode_first(base, luminode_root(base)); h; h = luminode_next(base, h)) {
            uint16_t k = member_like(over, base, h, 0);
            if (k) merged_member(&o, &first, over, k, keep_nulls);
            else merged_member(&o, &first, base, h, true);
        }
    if (over)
        for (uint16_t k = luminode_first(over, luminode_root(over)); k; k = luminode_next(over, k))
            if (!member_like(base, over, k, 0) && !member_like(over, over, k, k))
                merged_member(&o, &first, over, k, keep_nulls);
    out_put(&o, "}", 1);
    out_flush(&o);
    return luminode_stream_finish(s, err);
}
