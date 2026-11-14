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

#define XP_DEPTH  8     /* SPEC: components nest at most 8 deep */
#define XP_PREFIX 96    /* the longest scope prefix, "ch1.eq.lo." */
#define LUMIS_MAX    2047  /* an ease slot keys a scope in 11 bits */

typedef struct {                  /* 16 B; index 0 is the document scope */
    uint16_t node, def, params;   /* instance node, its definition's root and `params`; a copy: its repeat, 0, 0 */
    uint16_t classes;             /* its definition's `classes`, 0 none @req UI-69 */
    uint16_t caller, pre;         /* the enclosing scope; the prefix's offset in the table's text */
    uint8_t  plen;                /* < XP_PREFIX */
    uint8_t  sub, total;          /* an unrolled copy's index and count, valid only while `copy` */
    uint8_t  depth : 4;           /* <= XP_DEPTH */
    uint8_t  bare : 1;            /* made inside a param's default: its caller reads no param */
    uint8_t  copy : 1;            /* `sub`/`total` hold a repeat-of-instances' own copy: no sign bit is left to say so */
} lumilang_scope_t;
_Static_assert(sizeof(lumilang_scope_t) == 16, "lumilang_scope_t is 16 B on every target");  /* LUMILANG_REPEAT_MAX_COUNT's uint8_t fit is asserted once, at its #define (lumilang_internal.h) */

/* An `expr` or value program compiled once per distinct text of the document - its pool offset `text`, as luminode interns
 * equal strings - and read by every node, instance and line point with that text; sorted by text and form. `keep`: read
 * after the build, so lumis_trim() leaves it. @req UI-58 @req UI-44 */
#define LUMIS_FORM_LINE 1u   /* compiled with a line's units (lumilang_line_expr.inc) */
#define LUMIS_FORM_BARE 2u   /* a kept `expr`, one expression: a program's equal text is pooled at the same offset */
typedef struct { uint16_t text; uint8_t form; bool keep; value_code_t e; } lumis_expr_t;

/* What a name read in a scope resolved to, kept once per (scope, name id) for every table expression that reads it:
 * a resolution depends on nothing else. Entries live in chunks that never move, so a slot handed out stays put across
 * a nested lookup that adds one; `idx` is an open-addressed index of entry number + 1. Every id here is held by a
 * template of this table's expressions, which the table outlives none of. @req UI-84 */
#define LUMIS_MEMO_CHUNK 4
typedef struct { lumis_pm_t pm; uint16_t s, id; } lumis_memo_t;
typedef struct { uint16_t n, n_chunk, cap; uint16_t *idx; lumis_memo_t **chunk; } lumis_memos_t;

/* The member param `name` resolved to for instance scope `owner` (lumis_member()): `h` of the document, 0 when none;
 * `own`: the instance's own value, read in its caller, else the default, read in the asking scope. By owner, so every
 * unrolled copy of one instance shares it. `def`: `owner` is a definition's `params` node and `h` its default, 0 when
 * it declares none. `used`: asked more lately than the other place its name may sit in. */
#define LUMIS_FINDS_BITS 5
#define LUMIS_FINDS (1u << LUMIS_FINDS_BITS)
typedef struct { const char *name; uint16_t owner, h, len; uint8_t own : 1, used : 1, def : 1; } lumis_find_t;

/* A member `h` in scope `s` as lumis_param_in() answered it (itself when it names no param): `rh` in scope `rs`, 0 for none. */
#define LUMIS_REFS 32
typedef struct { uint16_t h, s, rh, rs; } lumis_ref_t;

/* One heap block per document: `n` scopes, then their prefixes from byte `text`;
 * `u` the compiles its readers share (grown on use, trimmed after a build: the
 * mutable part). `rewrites`: the document has `components`, so its
 * names are spelled by their scopes; else scope 0 alone and names read as written. */
typedef struct lumilang_scopes_s {
    uint16_t n, text, n_u;        /* u holds n_u rounded up to its step (lumis_grow()) */
    bool rewrites;
    bool sizes_own;               /* proven: no class of the document states a size (shapes_drop_defaults()) */
    uint32_t names;               /* the arena bytes the names its scopes compose take */
    lumiv_t globals;                 /* the document's `globals`: the host keys it reads (UI-89) */
    lumis_expr_t **u;                /* the compiles, n_u of them, by key; each its own block: a line and an eval in flight hold one */
    lumis_memos_t *memo;             /* the name memo, made on first use */
    lumilang_scope_t s[];
} lumilang_scopes_t;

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
static const luminode_doc_t *s_state_building;   /* the state it is built from: a look an event turns mid-build reads it */

/* A verb bound from an each item points into the state, so the state lives as
 * long as the widgets that can emit it. */
static luminode_doc_t *s_doc_owned, *s_state_owned;
static lv_obj_t *s_tracked_scr;   // namecheck: ok moved from lumilang_screen.inc with its uses; the screen the held document built, NULL with none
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

/* @cost O(len) per document; len = the document's bytes (kusama 498,713) */
static uint64_t fingerprint(const char *text, size_t len)
{
    return lumilang_fnv64(LUMILANG_FNV64_BASIS, text, len);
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
#define LUMILANG_SHEETS 4   /* the FPS graph (UI-33) holds one while it is on; the other sheets keep theirs */
static struct sheet_slot {
    lv_obj_t *at;
    luminode_doc_t *later;   /* a set's state only a build takes, built after the press (patch_flip()): it still walks the old records */
    parsed_t p;   // namecheck: ok an existing field, read as s_sheets[].p in lumilang.c and lumilang_report.inc
    lv_area_t room;   /* the container's content box its records were laid out in */
} s_sheets[LUMILANG_SHEETS];

/* The host's layers over the app's document, bottom to top (lumilang_layers_name()): a document up in one is a sheet slot
 * whose records LVGL's system layer draws and presses through layer_plane_event(), with no object of their own. */
#define LUMILANG_LAYERS 6   /* the panel's six parts (UI-162) */
static struct {
    const char *const *name;   /* the host's table, which outlives every layer */
    const char *label[LUMILANG_LAYERS];   /* what the tree dump calls the document up */
    uint8_t slot[LUMILANG_LAYERS];   /* its sheet slot plus one; 0: none up */
    uint8_t count, pressed, into, loading;   /* plus one each: the layer a press went to, render_into()'s slot, the layer building */
    uint8_t glass;   /* a bit a layer: loaded while the bar inset was 0 (the bar's own), its room the whole glass */
    lv_obj_t *plane;   /* the system layer, hooked from the first load until its display goes */
} s_layers;

/* @cost O(layers x len) per call; layers <= LUMILANG_LAYERS */
static int layer_named(const char *name)
{
    for (int layer = 0; name && layer < s_layers.count; layer++)
        if (!strcmp(s_layers.name[layer], name)) return layer;
    LUMILOG(W, 228, "no layer is named %s", name ? name : "(none)");
    return -1;
}

/* Whether `doc`, a layer's document, keeps the whole glass rather than stopping above the bar; while a layer builds, its own. */
/* @cost O(layers) per call; layers <= LUMILANG_LAYERS */
static bool layer_on_glass(const luminode_doc_t *doc)
{
    if (s_layers.loading) return s_layers.glass >> (s_layers.loading - 1) & 1;
    for (int layer = 0; layer < s_layers.count; layer++)
        if (s_layers.slot[layer] && s_sheets[s_layers.slot[layer] - 1].p.doc == doc) return s_layers.glass >> layer & 1;
    return false;
}

/* The sheet slot holding `doc`, or NULL. */
/* @cost O(1) per call; bounded: LUMILANG_SHEETS sheets */
static struct sheet_slot *sheet_of(const luminode_doc_t *doc)
{
    for (int slot = 0; slot < LUMILANG_SHEETS; slot++)
        if (s_sheets[slot].at && s_sheets[slot].p.doc == doc) return &s_sheets[slot];
    return NULL;
}

/* Whether a layer holds `doc` up; a closed layer's document waits for layer_free(). */
/* @cost O(layers) per call; layers <= LUMILANG_LAYERS */
static bool layer_holds(const luminode_doc_t *doc)
{
    for (int layer = 0; layer < s_layers.count; layer++)
        if (s_layers.slot[layer] && s_sheets[s_layers.slot[layer] - 1].p.doc == doc) return true;
    return false;
}

/* The table that indexes `doc`: the screen's, a sheet's, or a widget's own document's. @req UI-58 */
/* @cost O(1) per call; bounded: LUMILANG_SHEETS sheets */
static const lumilang_scopes_t *lumis_table_of(const luminode_doc_t *doc)
{
    if (doc == s_doc_owned) return s_scopes_owned;
    if (doc == s_doc_building) return s_scopes_building;
    const struct sheet_slot *sheet = sheet_of(doc);
    return sheet ? sheet->p.scopes : NULL;
}

/* The parsed set a sheet holds `doc` in, or NULL. */
/* @cost O(1) per call; bounded: LUMILANG_SHEETS sheets */
static const parsed_t *sheet_holding(const luminode_doc_t *doc)
{
    const struct sheet_slot *sheet = sheet_of(doc);
    return sheet ? &sheet->p : NULL;
}

/* The room the sheet holding `doc` was laid out in, or NULL before its slot holds it: layers share one container. */
/* @cost O(1) per call; bounded: LUMILANG_SHEETS sheets */
static lv_area_t *sheet_room(const luminode_doc_t *doc)
{
    struct sheet_slot *sheet = sheet_of(doc);
    return sheet ? &sheet->room : NULL;
}

/* The context `doc` is read in: the screen's names and state when it is the owned document, a sheet's when a sheet
 * holds it, the building table and the state it is built from for the one being built (a look or a focus move during a
 * build). */
static ctx_t doc_ctx(const luminode_doc_t *doc, uint16_t fs)
{
    bool held = doc == s_doc_owned;
    const parsed_t *sheet = held ? NULL : sheet_holding(doc);
    const luminode_doc_t *state = held ? s_state_owned : doc == s_doc_building ? s_state_building : sheet ? sheet->state : NULL;
    return (ctx_t) { .doc = doc, .scopes = lumis_table_of(doc), .fs = fs, .names = held ? s_names_owned : sheet ? sheet->names : NULL,
                     .state = state ? lumiv_of(state, luminode_root(state)) : lumiv_none() };
}

/* The screen's document: the owned one, else the one being built. */
static ctx_t screen_ctx(uint16_t fs) { return doc_ctx(s_doc_owned ? s_doc_owned : s_doc_building, fs); }
