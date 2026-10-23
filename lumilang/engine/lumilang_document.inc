#pragma once
/* The documents the renderer holds: the screen's with its state and scopes, the one being built, a sheet's, and
 * what reads them. A part of lumilang.c. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* The strings a widget keeps OUTLIVE THE BUILD - an `id`, a `note`, an `emit`,
 * a `nav.` verb, a numbered instance id, a layer's scrim and sheet ids. A
 * plain document string is already one NUL-terminated copy in the document's
 * pool and is kept by pointer; only what the document does not spell - an
 * escaped string, decoded, and the formatted names - goes in this per-document
 * arena. @req CAP-5 */
typedef struct names_s { char *buf; size_t cap, at; unsigned numbered; } names_t;

/* An luminode document owns its compact strings, so a parsed_t is self-contained.
 * Everything that can refuse a document without looking at the pool happens in
 * adopt_doc(), because lumilang_load() has to know before it has given anything
 * up; the live check stays in budget_check(). */
typedef struct {
    luminode_doc_t *doc, *state;
    names_t     *names;         /* the ids, notes and verbs the widgets keep */
    struct lumilang_scopes_s *scopes;   /* its scopes: the document's, then its instances'. @req UI-58 */
    size_t pool_bytes;
    int node_count;
    int depth;                  /* the widget levels cost_walk() counted, at most LUMILANG_MAX_DEPTH */
    uint64_t doc_fingerprint;
    size_t doc_len;
    bool local;                 /* shipped with the host: lumilang_load_local(). @req SEC-20 */
} parsed_t;

/* The document being built (s_doc_building, lumilang_internal.h) and its table, until adopted: a group laid out before
 * then reads through it. */
static const lumilang_scopes_t *s_scopes_building;

/* A verb bound from an each item points into the state, so the state lives as
 * long as the widgets that can emit it. */
static luminode_doc_t *s_doc_owned, *s_state_owned;
static names_t *s_names_owned;   /* one lifetime with the trees: parsed_t */
static lumilang_scopes_t *s_scopes_owned;
/* The globals the document on the glass declares (UI-89). */
static lumiv_t owned_globals(void) { return lumis_globals(s_scopes_owned); }
static size_t s_pool_bytes;
static int s_node_count;
static uint64_t s_doc_fingerprint;
static size_t s_doc_len;
/* The screen's document shipped with the host, and so does the one being loaded now. @req SEC-20 */
static bool s_doc_local, s_loading_local;
/* What the renderer refused or held of a document since boot (lumilang_guard()). */
static lumilang_guard_t s_guard;

/* @cost O(len) per document; len = the document's bytes (kusama 498,713) */
static uint64_t fingerprint(const char *text, size_t len)
{
    uint64_t fp = 1469598103934665603ULL;
    for (size_t i = 0; i < len; i++) fp = (fp ^ (unsigned char) text[i]) * 1099511628211ULL;
    return fp;
}

/* fast_patch()'s state until its caller commits it: what it lays out inside reads this, not the old one (#3091). */
static const luminode_doc_t *s_state_patching;
static bool s_patching;

/* The screen's live state: the committed one, or fast_patch()'s while it runs. */
static const luminode_doc_t *live_state_doc(void)
{
    return s_patching ? s_state_patching : s_state_owned;
}

/* A `line`'s tick/resize re-evaluation
 * (lumilang_line_frame.inc) has no ctx_t of its own and reads the screen's live
 * state (live_state_doc()) instead. Both triggers
 * recompute EVERY dynamic run on the line: through a flat state lookup, a
 * binding name read 0 on every frame once another point used `progress` or
 * a geometry name. @req UI-43 @req UI-51 */
static double lumilang_live_state_lookup(lumiv_t binding, int32_t repeat_i,
                                      const char *name, unsigned len, bool *found)
{
    const luminode_doc_t *live = live_state_doc();
    lumiv_t state = live ? lumiv_of(live, luminode_root(live)) : lumiv_none();
    bool local = false;
    *found = false;
    if (!s_scopes_owned) return 0.0;   /* no screen: nothing to read */
    if (lumiv_ok(binding)) {
        double v = repeat_binding_lookup(binding, repeat_i, state, s_scopes_owned, name, len, found);
        if (*found) return v;
        local = lumiv_ok(lumiv_get_name(binding, name, len));
    }
    double v;
    *found = lumis_state_num(state, s_scopes_owned, binding.s, name, len, local, NULL, &v);
    return v;
}

/* The live state (live_state_doc()) when `doc` is the screen's document, else `fallback`. */
static lumiv_t lumilang_live_state(const luminode_doc_t *doc, const luminode_doc_t *fallback)
{
    const luminode_doc_t *st = doc == s_doc_owned ? live_state_doc() : fallback;
    return st ? lumiv_of(st, luminode_root(st)) : lumiv_none();
}

/* Documents rendered into somebody else's container. Keyed by the CONTAINER,
 * because a container is reused across renders where a screen is not. */
#define LUMILANG_SHEETS 3
static struct { lv_obj_t *at; parsed_t p; } s_sheets[LUMILANG_SHEETS];

/* The table that indexes `doc`: the screen's, or a sheet's. @req UI-58 */
static const lumilang_scopes_t *lumis_table_of(const luminode_doc_t *doc)
{
    if (doc == s_doc_owned) return s_scopes_owned;
    if (doc == s_doc_building) return s_scopes_building;
    for (int i = 0; i < LUMILANG_SHEETS; i++)
        if (s_sheets[i].at && s_sheets[i].p.doc == doc) return s_sheets[i].p.scopes;
    return NULL;
}

/* The screen document read against its state, in scope `fs`; the local-state parts below use it. */
static ctx_t screen_ctx(uint16_t fs)
{
    return (ctx_t) { .doc = s_doc_owned, .scopes = s_scopes_owned, .fs = fs, .names = s_names_owned,
                     .state = s_state_owned ? lumiv_of(s_state_owned, luminode_root(s_state_owned)) : lumiv_none() };
}
