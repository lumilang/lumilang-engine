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
/* The globals the document on the glass declares (UI-89); a field read, so this part calls nothing of lumilang_scope.inc. */
LUMIV_INLINE lumiv_t owned_globals(void) { return s_scopes_owned ? s_scopes_owned->globals : lumiv_none(); }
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

/* A document a widget writes for itself and builds from, and its table: a scale's ticks and numbers (lumilang_scale.inc).
 * One for every widget that wrote the same text, its compiled expressions with it; freed with the last. @req UI-31 */
typedef struct lumilang_fragment_entry {
    luminode_doc_t *doc;
    lumilang_scopes_t *scopes;
    struct lumilang_fragment_entry *next;
    uint64_t print;                /* the text's fingerprint() */
    uint32_t length;               /* and its length */
    uint16_t holders;
} lumilang_fragment_t;
static lumilang_fragment_t *s_fragments;

#ifndef LUMILANG_LVGL_MOCK   /* lvmock writes no scale */
/* The document already made of a text of fingerprint() `print`, `len` bytes long, held once more; NULL if none. */
/* @cost O(fragments) per call; fragments = the distinct scales on screen, a linked list */
static lumilang_fragment_t *fragment_find(uint64_t print, size_t length)
{
    for (lumilang_fragment_t *fragment = s_fragments; fragment; fragment = fragment->next) {
        if (fragment->print != print || fragment->length != length || fragment->holders == UINT16_MAX) continue;
        fragment->holders++;
        return fragment;
    }
    return NULL;
}

/* `doc` made of a text of fingerprint() `print` and its table, held by one; NULL when memory is short, and the caller
 * frees them. */
static lumilang_fragment_t *fragment_hold(luminode_doc_t *doc, lumilang_scopes_t *scopes, uint64_t print, size_t length)
{
    lumilang_fragment_t *fragment = lumilang_calloc(1, sizeof *fragment);
    if (!fragment) return NULL;
    *fragment = (lumilang_fragment_t) { .doc = doc, .scopes = scopes, .next = s_fragments, .print = print,
                             .length = (uint32_t) length, .holders = 1 };
    s_fragments = fragment;
    return fragment;
}

/* The fragment made of `text`: one already made, held once more, or parsed and indexed now; NULL with `*err` why. */
/* @cost O(len + lumis_build) per call; bounded: the text, parsed and indexed once for every scale that writes it */
static lumilang_fragment_t *fragment_make(const char *text, size_t length, luminode_err_t *error)
{
    uint64_t print = fingerprint(text, length);
    lumilang_fragment_t *fragment = fragment_find(print, length);
    if (fragment) return fragment;
    luminode_doc_t *doc = luminode_parse(text, length, error);
    lumilang_scopes_t *scopes = NULL;
    if (doc && (*error = lumis_build(doc, &scopes, NULL)) == LUMINODE_OK && !(fragment = fragment_hold(doc, scopes, print, length)))
        *error = LUMINODE_E_NOMEM;
    if (!fragment) {
        lumis_free(&scopes);
        luminode_free(doc);
    }
    return fragment;
}

/* A build context over `fragment`'s document and table, with no state; returns its root object. */
static lumiv_t fragment_context(const lumilang_fragment_t *fragment, ctx_t *context)
{
    memset(context, 0, sizeof *context);
    lumiv_t top = lumiv_of(fragment->doc, luminode_root(fragment->doc));
    context->doc = fragment->doc;
    context->styles = lumiv_get(top, LUMIK_CLASSES);
    context->state = lumiv_none();
    context->scopes = fragment->scopes;
    context->tick = lv_tick_get();
    return top;
}

/* One holder fewer: the last frees the document and its table. */
/* @cost O(fragments + lumis_free) per call; bounded: the last holder frees the table once, at lumis_free()'s cost */
static void fragment_drop(lumilang_fragment_t *fragment)
{
    if (--fragment->holders) return;
    for (lumilang_fragment_t **at = &s_fragments; *at; at = &(*at)->next) {
        if (*at != fragment) continue;
        *at = fragment->next;
        break;
    }
    lumis_free(&fragment->scopes);
    luminode_free(fragment->doc);
    free(fragment);
}
#endif

/* The table that indexes `doc`: the screen's, a sheet's, or a widget's own document's. @req UI-58 */
/* @cost O(1) per call; bounded: LUMILANG_SHEETS sheets, then one fragment per distinct scale on the screen (fragment_find()) */
static const lumilang_scopes_t *lumis_table_of(const luminode_doc_t *doc)
{
    if (doc == s_doc_owned) return s_scopes_owned;
    if (doc == s_doc_building) return s_scopes_building;
    for (int i = 0; i < LUMILANG_SHEETS; i++)
        if (s_sheets[i].at && s_sheets[i].p.doc == doc) return s_sheets[i].p.scopes;
    for (const lumilang_fragment_t *fragment = s_fragments; fragment; fragment = fragment->next)
        if (fragment->doc == doc) return fragment->scopes;
    return NULL;
}

/* The screen document read against its state, in scope `fs`; the local-state parts below use it. */
static ctx_t screen_ctx(uint16_t fs)
{
    return (ctx_t) { .doc = s_doc_owned, .scopes = s_scopes_owned, .fs = fs, .names = s_names_owned,
                     .state = s_state_owned ? lumiv_of(s_state_owned, luminode_root(s_state_owned)) : lumiv_none() };
}
