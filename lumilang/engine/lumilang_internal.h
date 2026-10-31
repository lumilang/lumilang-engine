#pragma once
/*
 * lumilang's own header: the value handle, the size classes and the ctx_t every
 * part of lumilang.c's amalgamation is written against. lumilang.c #includes this
 * first and then the parts in the order the file itself lists.
 *
 * NOTHING HERE IS PUBLIC. lumilang.h is this module's surface and did not change
 * when lumilang.c was split; a declaration a caller outside lumilang.c needs belongs
 * there and not here.
 */
#include "lumilang.h"
#include "lumilang_assets.h"
#include "lumilang_colors.h"
#include "lumilang_debug.h"
#include "lumilang_doc.h"
#include "lumilang_expr.h"
#include "lumilang_input.h"
#include "lumilang_math.h"
#include "luminode.h"

#if LUMILANG_DENSITY   /* the engine reads the variable, not lumilang_density(): LUMILANG_PX sits in every layout path */
extern int lumilang_density_d;
#undef LUMILANG_PX
#undef LUMILANG_UNPX
#define LUMILANG_PX(v)   ((v) * lumilang_density_d)
#define LUMILANG_UNPX(v) ((v) / lumilang_density_d)
#endif

/* LUMILOG(W, n, "text", ...): a numbered port (LUMILANG_LOG_NUMBERED) prints `F<n>` and the values, others the
 * text; tools/lumilanglog.py decodes a device log and checks n is used once.
 * @req DEV-15 */
#if LUMILANG_LOG_NUMBERED
#include "lumilang_msgs.h"
#define LUMILOG(lvl, n, text, ...) LUMILANG_LOG(lvl, TAG, LUMILANG_MSG_##n, ##__VA_ARGS__)
#else
#define LUMILOG(lvl, n, text, ...) LUMILANG_LOG(lvl, TAG, text, ##__VA_ARGS__)
#endif

/* The renderer's per-document memory, as malloc/calloc/realloc, where the
 * parser's goes (luminode_mem(): PSRAM where the board has it, else internal RAM)
 * and under its rule: NULL rather than cut into LUMINODE_HEAP_RESERVE, every NULL
 * counted, so a build that met one is refused whole (mem_verdict()).
 * lumilang_trim() only shrinks and is never counted. Freed with free().
 * @req CAP-6 @req DEV-24 */
static unsigned s_mem_refused;
static size_t s_mem_refused_need;

static inline void *lumilang_mem(void *p, size_t n)
{
    void *t = n ? luminode_mem(p, n, true) : NULL;
    if (!t && n) {
        s_mem_refused++;
        s_mem_refused_need = n;
    }
    return t;
}

static inline void *lumilang_mem_zero(size_t k, size_t n)
{
    void *p = k && n && k <= SIZE_MAX / n ? lumilang_mem(NULL, k * n) : NULL;
    if (p) memset(p, 0, k * n);
    return p;
}

#define lumilang_malloc(n)     lumilang_mem(NULL, (n))
#define lumilang_realloc(p, n) lumilang_mem((p), (n))
#define lumilang_calloc(k, n)  lumilang_mem_zero((k), (n))
#define lumilang_trim(p, n)    luminode_mem((p), (n), false)

/* lumilazy.h's hooks (lumilang.c): told the id of every document-scope node a build builds, run after that build when it
 * asked, and set while a split document's grown version is adopted. @req FMT-15 */
static bool (*s_reach_hook)(const char *id, unsigned len);
static bool s_grown;

/* --------------------------------------------------------- a value ------- */

/* A document AND an index into it: a handle indexes one particular node array,
 * so the array travels with it or document and state handles are silently
 * interchangeable. `lumip_entry_t.binding` is the one bare index. `s`: the
 * component scope it is read in (lumilang_scope.inc), 0 the document; a member
 * inherits it, and one that is `{"param": ...}` reads as the value it names.
 * @req FMT-2 @req CAP-3 @req UI-58 */
typedef struct { const luminode_doc_t *d; uint16_t h, s; } lumiv_t;
#define LUMIS_BARE 0x8000u                         /* read in a param's default: no other param resolves */
#define LUMIS_INDEX(s) ((uint16_t) ((s) & 0x7FFu))
_Static_assert(sizeof(void *) != 4 || sizeof(lumiv_t) == 8,
               "lumiv_t is 8 B on a 32-bit target (esp32s3, wasm32): the scope fills what was padding");

/* LUMILANG_LEAN (CMakeLists.txt, a board built -O2): lumilang.c is -Os after this header but for the parts a frame, a drag
 * step or an evaluation runs, LUMILANG_HOT_BEGIN/END, and the functions marked LUMILANG_HOT. */
#ifdef LUMILANG_LEAN
#define LUMILANG_HOT __attribute__((optimize("O2")))
#define LUMILANG_HOT_BEGIN _Pragma("GCC push_options") _Pragma("GCC reset_options")
#define LUMILANG_HOT_END _Pragma("GCC pop_options")
#else
#define LUMILANG_HOT
#define LUMILANG_HOT_BEGIN
#define LUMILANG_HOT_END
#endif

/* Forced: -Os outlines them once the scope is set, +0.3 % build ir (lvglcmp). */
#define LUMIV_INLINE static inline __attribute__((always_inline))
/* Part of a stackbound.json level's frame, merged by decision: such a frame calls only these, noinline helpers
 * and LUMIV_INLINE accessors, or what GCC inlines into it moves with lumilang.c's size (#1780). @req DEV-21 */
#define LEVEL_PART static inline __attribute__((always_inline))
LUMIV_INLINE lumiv_t lumiv_none(void) { lumiv_t v = { NULL, 0, 0 }; return v; }
LUMIV_INLINE lumiv_t lumiv_of(const luminode_doc_t *d, uint16_t h)
{ lumiv_t v = { h ? d : NULL, h, 0 }; return v; }
/* Handle `h` of `in`'s document, read in `in`'s scope. */
LUMIV_INLINE lumiv_t lumiv_in(lumiv_t in, uint16_t h)
{ lumiv_t v = { h ? in.d : NULL, h, in.s }; return v; }
/* `h` of `d` read in scope `s`: a handle kept apart from its value, taken up again. */
LUMIV_INLINE lumiv_t lumiv_at_scope(const luminode_doc_t *d, uint16_t h, uint16_t s)
{ lumiv_t v = { h ? d : NULL, h, s }; return v; }
static inline uint16_t lumiv_scope(lumiv_t v) { return LUMIS_INDEX(v.s); }
/* Defined in lumilang_scope.inc: the value a `{"param"}` names, read in its scope. */
static lumiv_t lumis_param(lumiv_t v);
/* `v`, or the value it names when it is a param read in an instance. */
LUMIV_INLINE lumiv_t lumiv_val(lumiv_t v) { return v.s && v.d && v.h && luminode_type(v.d, v.h) == LUMIN_OBJECT ? lumis_param(v) : v; }

static inline bool lumiv_ok(lumiv_t v)   { return v.d != NULL && v.h != 0; }
static inline int  lumiv_type(lumiv_t v) { return lumiv_ok(v) ? luminode_type(v.d, v.h) : (int) LUMIN_NONE; }
static inline bool lumiv_is_str(lumiv_t v)  { return lumiv_type(v) == LUMIN_STRING; }
static inline bool lumiv_is_obj(lumiv_t v)  { return lumiv_type(v) == LUMIN_OBJECT; }
/* A `points` array the parser packed (luminode_pack_points): its pair count, else 0; the pairs are luminode_packed_pair()'s. */
static inline unsigned lumiv_packed_len(lumiv_t v) { return lumiv_ok(v) && luminode_packed(v.d, v.h) ? luminode_packed_len(v.d, v.h) : 0u; }
static inline bool lumiv_is_arr(lumiv_t v)  { return lumiv_type(v) == LUMIN_ARRAY; }
static inline bool lumiv_is_true(lumiv_t v) { return lumiv_type(v) == LUMIN_TRUE; }
static inline bool lumiv_is_bool(lumiv_t v) { int t = lumiv_type(v); return t == LUMIN_TRUE || t == LUMIN_FALSE; }
static inline bool lumiv_is_num(lumiv_t v)  { int t = lumiv_type(v); return t == LUMIN_INT || t == LUMIN_NUMBER; }
static inline int  lumiv_vocab(lumiv_t v)   { return lumiv_ok(v) ? luminode_vocab(v.d, v.h) : (int) LUMIVV_FREE; }
static inline int  lumiv_key(lumiv_t v)     { return lumiv_ok(v) ? luminode_key(v.d, v.h) : (int) LUMIK_NONE; }

#ifdef LUMILANG_KEY_TRACE
/* Host only (render_harness-trace): told of every member lumiv_get() finds; no image defines it. @req FMT-24 */
void lumilang_key_trace(int key);
#endif

static inline lumiv_t lumiv_get(lumiv_t obj, int key)
{
    if (!lumiv_ok(obj)) return lumiv_none();
    uint16_t h = luminode_get(obj.d, obj.h, key);
    if (!h) return lumiv_none();
#ifdef LUMILANG_KEY_TRACE
    lumilang_key_trace(key);
#endif
    lumiv_t v = { obj.d, h, obj.s };
    /* in a component scope the member inherits it, and a param reads as its value */
    return obj.s && luminode_type(obj.d, h) == LUMIN_OBJECT ? lumis_param(v) : v;
}

/* lumiv_get() for a level's frame (LEVEL_PART). */
static __attribute__((noinline)) lumiv_t lumiv_get_out(lumiv_t obj, int key) { return lumiv_get(obj, key); }

/* A member by NAME, for the two namespaces a schema cannot close: a style
 * name and a state key. CASE-SENSITIVE. */
/* @cost O(keys) per call; keys <= 48 for a style, a document's state names for state (turntable 22) */
static lumiv_t lumiv_get_name(lumiv_t obj, const char *name, unsigned len)
{
    if (!lumiv_ok(obj) || luminode_type(obj.d, obj.h) != LUMIN_OBJECT || !name) return lumiv_none();
    for (uint16_t k = luminode_first(obj.d, obj.h); k; k = luminode_next(obj.d, k)) {
        unsigned klen = 0;
        const char *ks = luminode_key_span(obj.d, k, &klen);
        if (ks && klen == len && !memcmp(ks, name, len)) return lumiv_in(obj, k);
    }
    return lumiv_none();
}

/* A member or element with its own key, not yet resolved: lumiv_val() reads a param member's value. */
LUMIV_INLINE lumiv_t lumiv_first_pinned(lumiv_t v)
{ return lumiv_ok(v) ? lumiv_in(v, luminode_first(v.d, v.h)) : lumiv_none(); }
LUMIV_INLINE lumiv_t lumiv_next_pinned(lumiv_t v)
{ return lumiv_ok(v) ? lumiv_in(v, luminode_next(v.d, v.h)) : lumiv_none(); }
static inline lumiv_t lumiv_first(lumiv_t v) { return lumiv_first_pinned(v); }
static inline lumiv_t lumiv_next(lumiv_t v) { return lumiv_next_pinned(v); }

#define LUMIV_FOREACH(it, parent) \
    for (lumiv_t it = lumiv_first(parent); lumiv_ok(it); it = lumiv_next(it))
/* LUMIV_FOREACH in a level's frame (LEVEL_PART); forced inline everywhere, the two cost 4.3 KB of s3 text. */
#define LEVEL_FOREACH(it, parent) \
    for (lumiv_t it = lumiv_first_pinned(parent); lumiv_ok(it); it = lumiv_next_pinned(it))

static unsigned lumiv_len(lumiv_t v)
{ return lumiv_ok(v) ? luminode_len(v.d, v.h) : 0u; }

/* @cost O(i) per call; i < an array's length (points <= 32, a group's children <= 1024) */
static lumiv_t lumiv_at(lumiv_t v, unsigned i)
{
    if (!lumiv_ok(v)) return lumiv_none();
    for (uint16_t k = luminode_first(v.d, v.h); k; k = luminode_next(v.d, k))
        if (i-- == 0) return lumiv_in(v, k);
    return lumiv_none();
}

/* NOT NUL-terminated and not escape-decoded. */
static const char *lumiv_span(lumiv_t v, unsigned *len)
{
    if (!lumiv_ok(v)) { if (len) *len = 0; return NULL; }
    return luminode_span(v.d, v.h, len);
}

/* A member named by a string of the SAME document - a `class` naming one of
 * `classes`. The pool holds one copy of each string, so an unknown member
 * name matches by address and a known one by key id: no bytes compared.
 * @req CAP-5 */
static uint32_t s_name_probes;   /* test-only: members a lookup by name compared, lumilang_class_debug_probes() */
/* @cost O(1) per call; bounded: a node's keys <= 48 (the schema's widest object) */
static lumiv_t lumiv_get_ref(lumiv_t obj, lumiv_t name)
{
    unsigned len = 0;
    const char *sp = lumiv_span(name, &len);
    if (!sp || name.d != obj.d || (luminode_flags(name.d, name.h) & LUMINODE_F_ESCAPED))
        return lumiv_get_name(obj, sp, len);
    if (!lumiv_ok(obj) || luminode_type(obj.d, obj.h) != LUMIN_OBJECT) return lumiv_none();
    int key = lumilang_key_id(sp, len);
    /* A vocabulary word's span is the word table's, never the pool's: its bytes are compared (#3103). */
    bool word = (luminode_meta(name.d, name.h) & LUMINODE_TYPE_MASK) == LUMINODE_STRING_WORD;
    for (uint16_t k = luminode_first(obj.d, obj.h); k; k = luminode_next(obj.d, k)) {
        s_name_probes++;
        if (luminode_key(obj.d, k) != key) continue;
        if (key != LUMIK_UNKNOWN) return lumiv_in(obj, k);
        unsigned klen = 0;
        const char *ks = luminode_key_span(obj.d, k, &klen);
        if (word ? ks && klen == len && !memcmp(ks, sp, len) : ks == sp) return lumiv_in(obj, k);
    }
    return lumiv_none();
}

/* Returns "" and not NULL for a non-string, so an LVGL caller needs no test. */
/* @cost O(1) per call; bounded: backs over at most 3 UTF-8 continuation bytes */
static const char *lumiv_text(lumiv_t v, char *buf, size_t cap)
{
    if (cap == 0) return "";
    buf[0] = '\0';
    if (!lumiv_is_str(v)) return buf;
    if (luminode_str_copy(v.d, v.h, buf, cap) < 0) {
        /* Truncated on a whole character rather than refused: half a UTF-8
         * sequence is worse than a short string. */
        unsigned len = 0;
        const char *p = luminode_span(v.d, v.h, &len);
        size_t n = len < cap - 1 ? len : cap - 1;
        while (n > 0 && (((unsigned char) p[n]) & 0xC0) == 0x80) n--;
        memcpy(buf, p, n);
        buf[n] = '\0';
    }
    return buf;
}

/* strtod() of a number's text, bit for bit: an exact decimal in one division, strtod() itself for the rest (an
 * exponent, past 2^31 or 9 decimals). `text` is NUL-terminated. */
static LUMIM_LEAN double text_number(const char *text, unsigned length)
{
    lumilang_decimal_t number;
    bool negative;
    return lumilang_decimal_span(text, length, &number, &negative) ? lumilang_decimal_nearest(number, negative)
                                                                 : strtod(text, NULL);
}

/* text_number() of a number's span, the last two answers kept by their text: a drag's key is read by every point that
 * reads it, a thousand and more parses of one span a step. The text is compared, so a reused span cannot hit. @req UI-84 */
static uint32_t s_number_parses;   /* test-only: parses, lumilang_eval_debug_parses() */
static double num_of(const char *p, unsigned len)
{
    static struct { const char *p; double v; uint8_t len; char text[23]; } memo[2];
    static uint8_t next;
    for (int k = 0; k < 2; k++)
        if (memo[k].p == p && memo[k].len == len && !memcmp(memo[k].text, p, len)) return memo[k].v;
    double value = text_number(p, len);   /* the pool keeps a span NUL-terminated, whatever its length (LUMINODE_MAX_NUMBER) */
    s_number_parses++;
    if (len <= sizeof memo[0].text) {
        memo[next].p = p;
        memo[next].len = (uint8_t) len;
        memcpy(memo[next].text, p, len);
        memo[next].v = value;
        next ^= 1;
    }
    return value;
}

static double lumiv_dbl(lumiv_t v)
{
    unsigned len = 0;
    const char *p = lumiv_ok(v) && luminode_type(v.d, v.h) == LUMIN_NUMBER ? luminode_span(v.d, v.h, &len) : NULL;
    if (lumiv_ok(v) && luminode_type(v.d, v.h) == LUMIN_INT) return (double) luminode_int(v.d, v.h);
    return p ? num_of(p, len) : 0;
}

/* A whole number: a decimal is cut (a plugin's STATE holds readings like 23.7, so it cannot be a warning) and one
 * past int32 saturates, where a bare cast is undefined. */
static int32_t lumiv_int(lumiv_t v, int32_t dflt)
{
    if (!lumiv_ok(v)) return dflt;
    if (luminode_type(v.d, v.h) == LUMIN_INT) return luminode_int(v.d, v.h);
    if (luminode_type(v.d, v.h) != LUMIN_NUMBER) return dflt;
    double x = lumiv_dbl(v);
    return x >= 2147483647.0 ? INT32_MAX : x <= -2147483648.0 ? INT32_MIN : (int32_t) x;
}

static int32_t clampi(int32_t v, int32_t lo, int32_t hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

/* $defs/node_repeat's and $defs/shape_repeat's `count` maximum, restated: a build does not trust that
 * every document it is handed passed lumilangcheck. 255: lumip_repeat_pack() (lumilang_prop.inc), shape_t.total
 * (lumilang_shapes.inc) and lumilang_scope_t.sub/.total (lumilang_scope.inc, a repeat of component instances,
 * UI-58, whose `copy` bit replaced a sign) all fit a uint8_t - the one assert below catches a raise
 * past it. @req UI-51 @req UI-58 @req UI-59 */
#define LUMILANG_REPEAT_MAX_COUNT 255
_Static_assert(LUMILANG_REPEAT_MAX_COUNT <= UINT8_MAX, "lumip_repeat_pack(), shape_t.total and lumilang_scope_t.sub/.total pack a count into a uint8_t - widen them before raising this");

/* A `repeat` node's literal `count`, clamped into [0, LUMILANG_REPEAT_MAX_COUNT]:
 * the build, the budget and the scopes read one count. @req UI-51 @req UI-75 */
static int32_t repeat_count(lumiv_t node)
{
    return clampi(lumiv_int(lumiv_get(node, LUMIK_COUNT), 0), 0, LUMILANG_REPEAT_MAX_COUNT);
}

/* In application order - a later class wins. Key ids: a `when` names them. */
#define LUMIK_CLASS_FIRST LUMIK_ROUND
#define N_CLASSES 6
static const char *CLASS_NAMES[N_CLASSES] = {"round", "compact", "regular",
                                             "wide", "portrait", "landscape"};
_Static_assert(LUMIK_LANDSCAPE - LUMIK_ROUND == N_CLASSES - 1,
               "the six size-class keys are no longer contiguous in lumilang_ids.h");

/* 256 and not a round 1024: issue #76 is an open stack-overflow bug on this
 * firmware and build() is already the deepest recursion here. */
#define LUMILANG_TEXT_MAX 256

/* Past this the tail of `class` is NAMED IN THE LOG rather than counted: the memo a
 * build evicts and refills would make a counter depend on traversal order.
 * @req UI-19 */
#define LUMILANG_NODE_CLASSES 8

/* A bound on STACK - the cache is a ctx_t local - not on the heap or the pool.
 * Past it a render recomputes rather than caches: slower, never wrong. */
#define LUMILANG_STYLE_MASKS 8

struct shapes_s;
struct lumilang_scopes_s;

/* A group reading `tick` eases a named value itself off lv_tick: an lv_anim slot retargeted every frame drifts. @req UI-59 */
typedef struct { float from, to; uint32_t start, last_ms, ms; uint16_t interval; uint8_t curve; bool self, seeded; } shapes_ease_t;

/* One named value of the group's `binding`: the node, its name, its value this update and its ease. */
/* `raw`: an eased value's target as the last update that read the state found it, at the ease's own float precision;
 * a frame reads the state again only in a group reading `tick`. `read` and `raw` sit in what was tail padding. */
typedef struct {
    double v;        // namecheck: ok the existing field
    shapes_ease_t ease;
    const char *name;
    uint16_t h;      // namecheck: ok the existing field
    uint8_t len;     // namecheck: ok the existing field
    bool read;
    float raw;
} shapes_bind_t;

/* The names of the shapes group a context reads for, as a lower part looks them up: its component scope and its
 * `binding` slots, which sit in the group's block (context_group_set(), lumilang_shapes.inc). */
typedef struct { const shapes_bind_t *bind; uint16_t scope; uint8_t count; } shapes_names_t;

typedef struct {
    /* Every bare handle in this struct indexes it. */
    const luminode_doc_t *doc;
    /* `doc`'s scopes (never NULL; `rewrites` only with `components`); `fs` the one being built. @req UI-58 */
    const struct lumilang_scopes_s *scopes;
    uint16_t fs;
    uint8_t depth;   /* build() calls open on this path, at most LUMILANG_MAX_DEPTH */
    /* A shapes group's own `binding` being read: in a scope with a prefix its names are not local. */
    bool group_own;
    lumiv_t styles;
    lumiv_t state;
    /* The `each` item being built for. An lumiv_t and not a handle, because an
     * `each` array comes out of the STATE. */
    lumiv_t scope;
    int scope_idx;
    /* Saved and restored round build_children(), so a grid nested in a grid
     * does not finish its parent's line. `grid_cols` 0 means the parent is no
     * grid. */
    int grid_cols, grid_col, grid_row;
    lv_grid_align_t grid_x, grid_y;
    /* The parent now building its children hugs that axis, so a stretch into it hugs too (#1117). */
    bool hug_w, hug_h;
    /* The parent now building its children is sized by itself, or by children none of which can stretch into it, and so is
     * each box above it up to one sized by itself: a gate may come and go in it (hosts_gates()). @req UI-15 */
    bool kids_chain;
    bool active[N_CLASSES];
    /* Resolved once per node, not once per property. Keyed on the PAIR, because
     * a conditional `class` can read the item, so the same node inside an `each`
     * resolves differently per row. @req UI-19 */
    uint16_t cls_node;
    int32_t cls_inst;   /* the repeat instance, -1 outside one: a condition may read `i` */
    lumiv_t cls_scope;
    /* The `class` resolution read, so apply_styles() need not ask twice, and the scope it reads in. */
    uint16_t cls_ref, cls_ref_s;
    /* The last of `cls` is the node's own `style`, read in the node's scope. @req UI-58 */
    bool cls_own;
    uint16_t cls_own_s;
    /* +1: the inline style, which the name limit does not crowd out. */
    uint16_t cls[LUMILANG_NODE_CLASSES + 1];
    int n_cls;
    uint16_t cls_picks;   /* the branches that resolution's conditions took, as class_picks() answers */
    bool cls_valid;
    /* Which of the eighteen layout keys any of `cls` states, so P() can answer
     * "no class here carries `align`" with one test. @req CAP-3 @req UI-19 */
    uint32_t cls_keys;
    /* One mask per class per render. Overflow recomputes rather than caches:
     * slower, never wrong. */
    struct { uint16_t of; uint32_t keys; } masks[LUMILANG_STYLE_MASKS];
    int n_masks;
    lumilang_report_t *rep;
    /* Where a name a widget keeps has been copied to. See name_of(). */
    struct names_s *names;
    /* The `repeat` instance being built (UI-51), saved and restored round
     * build_repeat() as the grid cursor is; apart from `scope`, an `each`
     * item realised outside this recursion. `repeat_binding` is its
     * `binding` dict, lumiv_none() when it has none. */
    bool in_repeat;
    int32_t repeat_i, repeat_total;
    uint32_t repeat_path;          /* every enclosing repeat instance, hashed: a node instance's key (node_key) */
    lumiv_t repeat_binding;
    /* A shapes group's outer repeat: its `as` node (0 outside one), index and count. @req UI-59 */
    uint16_t outer_as;
    uint8_t outer_i, outer_total;
    /* Building the hidden `@@TEMPLATE` copy (lumilang/TREEDUMP.md). It binds item
     * 0; the template's ids do not. @req UI-15 */
    bool template_mode;
    /* Whether this build produces the active screen, and so the one whose state
     * reads are worth recording. False for a sheet. */
    bool record;
    bool keyed;                    /* a screen's `each` item: its looks carry across a rebuild as the screen's do */
    /* px between connectors, inherited down the tree from the class that set
     * `route_gap`; 0 until one does, and a `route` then takes the design
     * default (lumilang-tools/packages/lumilangcheck/route.json). @req UI-37 */
    int32_t route_gap;
    /* This node's OWN last-class-wins `clip` (apply_style_obj(),
     * lumilang_style.inc), reset per node at the top of apply_styles().
     * Build-time-only scratch: build() converts it straight into an
     * LV_OBJ_FLAG_USER_3 on the box (set_clip_flag()) rather than
     * threading it to draw time as ambient state the way `route_gap` is -
     * a `line` child's own draw callback reads the flag off its real
     * parent object instead. @req UI-48 */
    bool clip_want;
    /* A class gives this node a fill (colour or opacity). @req UI-54 */
    bool base_fill;
    /* Styling the label a node made for its `text`: it takes the class's text paint and no box. @req UI-19 */
    bool text_label;
    /* Inside a `drag` node: a press on any of it bubbles to the drag. @req UI-57 */
    bool in_drag;
    /* The `shapes` group being built or updated: its named values and compiled expressions. @req UI-59 */
    const struct shapes_s *shapes;
    shapes_names_t group_names;   /* the names of `shapes`; context_group_set() writes both */
    /* `tick` for a binding's expression: the frame's clock inside a group, else 0. @req UI-59 */
    uint32_t tick;
} ctx_t;

/* Defined in lumilang_image.inc, and in lumilang.c. @req UI-60 */
static void image_build(ctx_t *c, lv_obj_t *o, lumiv_t node, lumiv_t wv, lumiv_t hv, int32_t *w, int32_t *h);

/* Defined in lumilang_scope.inc; test-only. @req UI-58 */
int lumilang_scope_debug(const luminode_doc_t *d, const luminode_doc_t *state, unsigned at,
                      const char *name, char *out, size_t cap);
/* Defined in lumilang.c and lumilang_drag.inc; test-only. */
int lumilang_fast_debug(int *eases);
int lumilang_drag_debug(lv_obj_t *o, char *out, size_t cap);

/* Defined in lumilang_shapes.inc. @req UI-59 */
static void shapes_build(ctx_t *c, lv_obj_t *o, lumiv_t node);
static void s3_build(ctx_t *c, lv_obj_t *o, lumiv_t node);   /* lumilang_scene3d.inc: a group with a `camera` */
static void scale_build(ctx_t *context, lv_obj_t *object, lumiv_t node);   /* lumilang_scale.inc: a `scale` written as a group */
/* lumilang_scene3d.inc's press test, set once a scene is built: whether (x, y) lands on a 3D item `names` lists. */
static __attribute__((unused)) bool (*s_scene_hit)(lumiv_t names, int32_t x, int32_t y);
/* lumilang_scene3d.inc's retheme, set once a scene is built: whether `o` is a scene, its paint then resolved again. */
static bool (*s_scene_retheme)(lv_obj_t *o);
static bool s3_patch(lv_obj_t *o, lumiv_t state, int *moved);
static void shapes_track(const ctx_t *c, lumiv_t v, double now);
/* Defined in lumilang_motion.inc: a binding's `ease` as a motion, its follow period stepped. @req UI-49 */
static lumilang_motion_t ease_motion_of(lumiv_t spec, uint32_t *last_ms, uint16_t *interval_ms);
static lumilang_curve_t ease_curve_of(lumiv_t spec);
static void shapes_snap_forget(struct shapes_s *g);

/* Defined in lumilang_scope.inc: a name read in a component scope. @req UI-58 */
static const char *lumis_prefix(const struct lumilang_scopes_s *t, uint16_t s, unsigned *len);
static lumiv_t lumis_state(lumiv_t state, const struct lumilang_scopes_s *t, uint16_t s, const char *name, unsigned len, bool local);
static const lumiexpr_t *lumis_expr_compile(const struct lumilang_scopes_s *ct, lumiv_t v);
/* What a name of a compiled expression read in one scope resolved to (kept in the shared table, see lumilang_scope.inc):
 * `st` 0 not yet, 1 a param at `h`/`s` (3: a whole number there), 2 no param; `sh` the key it read in read epoch `ep`
 * (lumis_read_epoch()), in the state document or, with `inl`, in the device keys' document. */
typedef struct { uint32_t ep; uint16_t h, s, sh; uint8_t st; uint8_t loc : 1, inl : 1, bk : 3; } lumis_pm_t;   /* bk: key_bucket(), KEY_NO_BUCKET unknown */
_Static_assert(sizeof(lumis_pm_t) == 12, "a memo slot is 12 B");
static bool lumiexpr_name_hold(uint16_t id);   /* lumilang_expr.inc: one more reference to a name's id */
static void lumiexpr_name_drop(uint16_t id);
static lumis_pm_t *lumis_pm_slot(const struct lumilang_scopes_s *t, const lumiexpr_t *x, uint16_t s, const char *name);
/* Defined in lumilang_expr.inc: an expression's literals kept in its owner's block. */
static unsigned lumiexpr_n_lit(const lumiexpr_t *e);
static void lumiexpr_lit_inline(lumiexpr_t *e, lumiexpr_lit_t *room);
static uint16_t lumiexpr_name_id(const lumiexpr_t *e, unsigned k);
static bool lumis_state_num(lumiv_t state, const struct lumilang_scopes_s *t, uint16_t s, const char *name, unsigned len,
                         bool local, lumis_pm_t *pm, double *v);
/* Defined in lumilang_document.inc: the screen's or a sheet's table, by its document. */
static const struct lumilang_scopes_s *lumis_table_of(const luminode_doc_t *doc);

/* An ease slot's key: the scope, then the repeat instance. @req UI-49 @req UI-58 */
static inline int32_t ease_key(uint16_t s, int32_t i) { return (int32_t) ((uint32_t) s << 4 | ((uint32_t) i & 15u)); }
/* The slot key of eased binding `v`, read in its own scope. */
static inline int32_t ease_of(lumiv_t v, int32_t i) { return ease_key(lumiv_scope(v), i); }

/* A `repeat` instance's identity, swapped into a patch pass's shared ctx_t and back. */
typedef struct { bool in; int32_t i, total; lumiv_t binding; } repeat_scope_t;

/* Out of line: inlined into build() it holds a second instance on every level of the build recursion (tools/stackbound.json). */
__attribute__((noinline)) static void repeat_scope_swap(ctx_t *c, repeat_scope_t *s)
{
    repeat_scope_t was = { c->in_repeat, c->repeat_i, c->repeat_total, c->repeat_binding };
    c->in_repeat = s->in;
    c->repeat_i = s->i;
    c->repeat_total = s->total;
    c->repeat_binding = s->binding;
    *s = was;
}

/* Class `i` of the node being resolved: a named class is the document's, its own `style` its scope's. */
LUMIV_INLINE lumiv_t cls_node(const ctx_t *c, int i)
{ return lumiv_at_scope(c->doc, c->cls[i], c->cls_own && i == c->n_cls - 1 ? c->cls_own_s : 0); }

/* The `dragging` interaction state: LVGL's first user state. @req UI-57 */
#define LUMILANG_STATE_DRAGGING LV_STATE_USER_1
/* Defined in lumilang_local.inc: a key the device wrote itself, read before the
 * server's state. @req UI-57 */
static lumiv_t local_get(const char *name, unsigned len);
#ifndef LUMILANG_READ_TRACE
static const luminode_doc_t *local_doc(void);   /* the device's own keys as one document, NULL with none */
#endif
static void local_clear(void);
static void local_on_server(const luminode_doc_t *st);
/* What the parts below ask of lumilang.c's patch pass: lumilang.c fills the table, so none of them calls up into it. @req CI-31 */
typedef struct {
    bool (*local_patch)(bool finger, bool flips);   /* patch_local() */
    void (*local_flip)(void *unused);               /* patch_flip() */
    void (*ease_frame)(void *slot, int32_t eased);  /* ease_exec_cb() */
} patch_hooks_t;
static const patch_hooks_t s_patch_hooks;   /* defined in lumilang.c, once its functions are */
/* Defined in lumilang_stamp.inc: the `shared` keys of the document on the glass and what was admitted for them. @req PRO-7 */
static void shared_set(lumiv_t arr);
static bool shared_pending(void);
/* Defined in lumilang_global.inc: a name a document declares in `globals`, read from the host. @req UI-89 */
static bool global_of(lumiv_t decl, const char *name, unsigned len, lumiv_t *out);
static bool global_is(lumiv_t decl, const char *name, unsigned len);
static void global_before_build(lumiv_t decl, uint64_t fp, bool screen);
#if PANEL_PYTHON
/* The document's `script` (lumilang_python.inc), passed in by lumilang_python_up(); NULL until then. @req PLG-102 */
typedef enum { PYTHON_STOP, PYTHON_START, PYTHON_VERB } python_event_t;
static void (*s_python_hook)(python_event_t event, const char *verb);
static bool s_python_emitting;   /* a script's own emit: never dispatched back to it */
static bool s_python_pending;    /* a new document is going up: its script starts once it is adopted */
#endif
/* Defined in lumilang_set.inc. @req UI-57 */
static void on_set(lv_event_t *e);
static bool set_report(lv_obj_t *obj, lv_event_code_t code, const char *verb);
static bool swipe_set(uintptr_t ud, const char *verb);
/* Defined in lumilang_drag.inc. */
static void drag_stop(void);
static bool apply_drag(ctx_t *c, lv_obj_t *o, lumiv_t node);
static bool drag_readout(const ctx_t *c, lumiv_t binding, double v, char *buf, size_t cap);
/* Defined in lumilang_hit.inc. @req UI-88 */
static void apply_hit(ctx_t *c, lv_obj_t *o, lumiv_t node);
/* Defined in lumilang_zone.inc. */
static void apply_zone(ctx_t *c, lv_obj_t *o, lumiv_t zone);
static void zone_install(void);
/* Defined in lumilang_press.inc. */
static bool press_answer(lv_event_t *e);

/* A host test's record of every state key read, prefix then name; nothing else defines it. @req UI-58 */
#ifdef LUMILANG_READ_TRACE
void lumilang_read_trace(const char *pre, unsigned plen, const char *name, unsigned len);
#define LUMILANG_TRACE_READ(pre, plen, name, len) lumilang_read_trace(pre, plen, name, len)
#else
#define LUMILANG_TRACE_READ(pre, plen, name, len) ((void) 0)
#endif

/* A binding carrying its own `ease` (UI-49). */
static inline bool lumiv_eased(lumiv_t v) { return lumiv_ok(lumiv_get(v, LUMIK_EASE)); }

/* Defined in lumilang_motion.inc: an eased binding's value now, retargeted on a new `raw`. @req UI-49 */
static double ease_live(uint16_t binding, int32_t inst, double raw);
static double ease_name(uint16_t entry, int32_t inst, lumiv_t el);

/* The state key a `$` binding names, else NULL with `*len` 0. */
static const char *binding_key(lumiv_t v, unsigned *len)
{
    lumiv_t key = lumiv_get(v, LUMIK__);
    *len = 0;
    return lumiv_is_str(key) ? lumiv_span(key, len) : NULL;
}

/* A repeat's `binding` entry named `name`, and its `$` array's element at
 * `i`, of any type; `*entry` is lumiv_none() when no entry has that name. @req UI-51 */
/* @cost O(1) per call; bounded: a repeat entry's members, small and per node */
static lumiv_t repeat_binding_el(lumiv_t binding, const char *name, unsigned len,
                              lumiv_t state, const struct lumilang_scopes_s *t, int32_t i, lumiv_t *entry)
{
    *entry = lumiv_get_name(binding, name, len);
    if (!lumiv_ok(*entry)) return lumiv_none();
    unsigned klen;
    const char *k = binding_key(*entry, &klen);
    return lumiv_at(k ? lumis_state(state, t, binding.s, k, klen, false) : lumiv_none(), (unsigned) i);
}

/* repeat_binding_el() as a number, for an expression. Fields, not a ctx_t,
 * so lumilang_live_state_lookup() can call it from a line's own build-time
 * capture. @req UI-51 */
/* @cost O(1) per call; bounded: a repeat entry's members */
static double repeat_binding_lookup(lumiv_t binding, int32_t repeat_i, lumiv_t state,
                                    const struct lumilang_scopes_s *t,
                                    const char *name, unsigned len, bool *found)
{
    lumiv_t entry;
    lumiv_t el = repeat_binding_el(binding, name, len, state, t, repeat_i, &entry);
    *found = lumiv_is_num(el);
    if (!*found) return 0.0;
    return lumiv_eased(entry) ? ease_name(entry.h, ease_key(binding.s, repeat_i), el) : lumiv_dbl(el);
}

/* repeat_binding_el() in this build's instance; no entry outside a repeat. @req UI-51 */
/* @cost O(1) per call; bounded: a repeat entry's members */
static lumiv_t ctx_binding_el(const ctx_t *c, const char *name, unsigned len, lumiv_t *entry)
{
    *entry = lumiv_none();
    if (!c->in_repeat || !lumiv_ok(c->repeat_binding)) return lumiv_none();
    return repeat_binding_el(c->repeat_binding, name, len, c->state, c->scopes, c->repeat_i, entry);
}

/* Whether a shapes group's names are local where `c` reads: in the group's own
 * scope, and in its own `binding` only where that scope has no prefix. @req UI-58 @req UI-59 */
static inline bool ctx_group_local(const ctx_t *c, uint16_t s)
{
    if (!c->shapes || c->group_names.scope != LUMIS_INDEX(s)) return false;
    unsigned plen;
    lumis_prefix(c->scopes, LUMIS_INDEX(s), &plen);
    return !(c->group_own && plen);
}

/* Defined below: a param's value as an expression reads it, a number. @req UI-58 */
static bool expr_param(const ctx_t *c, uint16_t s, const char *name, unsigned len, double *v, bool *found,
                       lumis_pm_t *pm);
/* Defined in lumilang_scope.inc: an unrolled copy's numbers. */
static bool lumis_counted(const struct lumilang_scopes_s *t, uint16_t s, int32_t *i, int32_t *total);
#define LUMIS_EXPR_DEPTH 8   /* params within params, as components nest */

#ifndef LUMILANG_READ_TRACE
/* One number per run of reads against the same state and device-key parses: a new one whenever either changes. */
static inline uint32_t lumis_read_epoch(const luminode_doc_t *state, const luminode_doc_t *ld)
{
    static uint32_t ss, ls, ep;
    uint32_t s = state->serial, l = ld ? ld->serial : 0u;
    if (s != ss || l != ls || !ep) {
        ss = s;
        ls = l;
        if (!++ep) ep = 1;
    }
    return ep;
}
#endif

/* The node a memo slot kept: held inline in the device-key parse, else in `state`; none when it kept none. */
LUMIV_INLINE lumiv_t lumis_memo_node(const lumis_pm_t *memo, lumiv_t state, const luminode_doc_t *device_keys)
{
    return memo->sh ? lumiv_of(memo->inl ? device_keys : state.d, memo->sh) : lumiv_none();
}

/* A state name's memoised number, read in line (the hit of lumis_state_num), or false when the memo cannot say. @req UI-84 */
static inline bool ctx_memo_num(const ctx_t *c, const lumis_pm_t *pm, bool local, bool *found, double *v)
{
#ifdef LUMILANG_READ_TRACE
    (void) c; (void) pm; (void) local; (void) found; (void) v;
    return false;
#else
    const luminode_doc_t *ld = local_doc();
    if (!pm || !lumiv_ok(c->state) || pm->ep != lumis_read_epoch(c->state.d, ld) || pm->loc != local) return false;
    lumiv_t node = lumis_memo_node(pm, c->state, ld);
    *found = lumiv_is_num(node);
    *v = *found ? lumiv_dbl(node) : 0.0;
    return true;
#endif
}

/* The state keys an entry read, as one bit per key_bucket() (LUMIP_KEYS_ALL: anything, a global among them); noted while
 * s_rd_on, so a finger's write passes over entries that read none of the keys it wrote. @req UI-57 */
#define KEY_BUCKETS 7u
#define KEY_NO_BUCKET 7u
#define LUMIP_KEYS_ALL 0x7Fu
static bool s_rd_on;
static uint8_t s_rd_keys;
/* The key_bucket()s written since the last local or server pass, as s_wr_mask reads them: bucket 1, or all for a key made or dropped. */
static uint8_t s_local_keys;

static inline void rd_bucket(uint8_t bk) { s_rd_keys |= (uint8_t) (bk < KEY_BUCKETS ? 1u << bk : LUMIP_KEYS_ALL); }

/* The shapes group whose shape is being read: every state key it reads is noted (lumilang_shapes.inc). @req UI-59 */
static struct shapes_s *s_tr_g;
/* How a key read notes itself into s_tr_g: set by the shapes part, which this layer may not call (a read of the key
 * it hashes is the cycle this breaks). @req CI-31 */
static void (*s_trace_key_read)(uint16_t s, const char *name, unsigned len, bool local);
static uint8_t s_tr_bits;   /* what the shape being read read, SHAPES_KEY_* */
#define SHAPES_KEY_BIND  0x80u      /* it read a name of the group's `binding` */
static uint8_t s_names_read;  /* which of its group's `binding` names it read, a bit each (0xFF: unknown) */

static uint8_t bind_bit(uint8_t index) { return index < 8 ? (uint8_t) (1u << index) : 0xFFu; }

/* The value of the group's `binding` named `name`, noting the read when the group is the one traced. @req UI-59 */
/* @cost O(binds) per lookup; binds <= 8 (the schema's shapes binding maxProperties) */
LUMILANG_HOT static bool group_bind_lookup(const ctx_t *context, const char *name, unsigned length, double *value)
{
    const shapes_names_t *names = &context->group_names;
    for (uint8_t slot = 0; slot < names->count; slot++) {
        if (names->bind[slot].len == length && !memcmp(names->bind[slot].name, name, length)) {
            *value = names->bind[slot].v;
            if (s_tr_g == context->shapes) {
                s_tr_bits |= SHAPES_KEY_BIND;
                s_names_read |= bind_bit(slot);
            }
            return true;
        }
    }
    return false;
}

/* Whether `name` is `<as>` or (`*total`) `<as>_total` of the outer repeat whose `as` is node `as`. @req UI-59 */
static bool outer_name(const luminode_doc_t *d, uint16_t as, const char *name, unsigned len, bool *total)
{
    unsigned al = 0;
    const char *s = as ? lumiv_span(lumiv_of(d, as), &al) : NULL;
    if (!s || len < al || memcmp(name, s, al)) return false;
    *total = len == al + 6 && !memcmp(name + al, "_total", 6);
    return len == al || *total;
}

/* The shared lookup a build's or a patch's own `ctx_t` resolves an expr name
 * against, read in scope `s`: a shapes group's outer repeat index, a param, this instance's own repeat.binding slot, a
 * shapes binding, then state (lumis_state). A binding name is local only where it is
 * declared. `ctx_expr_lookup()` is the `lumiexpr_lookup_fn` (lumilang_expr.h) wrapping it;
 * `expr_binding_lookup()` wraps it too, adding an `unresolved` flag. @req UI-43 @req UI-51 @req UI-58 @req UI-59 */
/* @cost O(1) per lookup; bounded: per-node members and one memo probe run */
static double ctx_lookup_in(const ctx_t *c, uint16_t s, const char *name, unsigned len, bool *found,
                            const lumiexpr_t *tx)
{
    double pv;
    bool tot;
    if (outer_name(c->doc, c->outer_as, name, len, &tot)) {   /* hides any other name */
        *found = true;
        return tot ? c->outer_total : c->outer_i;
    }
    lumis_pm_t *pm = tx ? lumis_pm_slot(c->scopes, tx, s, name) : NULL;
    if ((!pm || pm->st != 2) && expr_param(c, s, name, len, &pv, found, pm)) return pv;   /* st 2: known not a param */
    bool local = false;
    if (c->in_repeat && lumiv_ok(c->repeat_binding)) {
        double v = repeat_binding_lookup(c->repeat_binding, c->repeat_i, c->state, c->scopes, name, len, found);
        if (*found) return v;
        local = lumiv_ok(lumiv_get_name(c->repeat_binding, name, len));
    }
    double v;
    if (ctx_group_local(c, s) && (*found = group_bind_lookup(c, name, len, &v))) return v;
    if (ctx_memo_num(c, pm, local, found, &v)) {
        if (s_tr_g) s_trace_key_read(s, name, len, local);   /* answered without a key read */
        if (s_rd_on) rd_bucket(pm->bk);
        return v;
    }
    *found = lumis_state_num(c->state, c->scopes, s, name, len, local, pm, &v);
    return v;
}

/* `tx`: the table expression `name` is one of the names of, whose params memoise per scope; else NULL. */
/* @cost O(1) per lookup; bounded: as ctx_lookup_in */
static double ctx_or_binding_lookup(const ctx_t *c, uint16_t s, const char *name, unsigned len, bool *found)
{
    return ctx_lookup_in(c, s, name, len, found, NULL);
}

/* @cost O(1) per lookup; bounded: as ctx_lookup_in */
static double ctx_expr_lookup(void *user, const char *name, unsigned len, bool *found)
{
    const ctx_t *c = (const ctx_t *) user;
    return ctx_or_binding_lookup(c, c->fs, name, len, found);
}

/* $defs/binding's EXPR arm - {"expr": "...", min, max, eq, ne, gt, lt, ge, le}.
 * Schema-scoped to $defs/bound_size (a box's own `height`) and $defs/flag
 * (`hidden`, `disabled`), which truthy() reads. @req UI-41 */
static inline bool lumiv_is_expr_binding(lumiv_t v)
{
    if (!lumiv_is_obj(v)) return false;
    lumiv_t e = lumiv_get(v, LUMIK_EXPR);
    if (!lumiv_is_str(e)) return false;
    unsigned len = 0;
    lumiv_span(e, &len);
    return len > 0;
}

/* expr_binding_lookup()'s own closure: `unresolved` is set the moment ANY
 * name the expression references is not in the state, so the whole result
 * can fall back to the binding's own `min` - the same "absent -> min"
 * contract the `$` arm already has, rather than lumiexpr_eval()'s own
 * per-name "unresolved -> 0.0", which would only equal `min` by
 * coincidence when `min` is 0. @req UI-41 */
typedef struct { const ctx_t *c; uint16_t s; bool unresolved; const lumiexpr_t *tx; } expr_binding_lookup_t;

/* @cost O(1) per lookup; bounded: as ctx_lookup_in */
static double expr_binding_lookup(void *user, const char *name, unsigned len, bool *found)
{
    expr_binding_lookup_t *lc = (expr_binding_lookup_t *) user;
    double v = ctx_lookup_in(lc->c, lc->s, name, len, found, lc->tx);
    if (!*found) lc->unresolved = true;
    return v;
}

/* A text list's expressions are kept from the build: every patch reads them again, and a build that dropped them compiles each twice. @req UI-132 */
static bool s_keep_compile;

/* A binding's `expr`: the group's compile when it holds one, else compiled
 * into `scratch`, which the caller frees; NULL on a compile error. @req UI-59 */
/* READ_STATE | READ_TICK for `x` read in scope `s`: a param that is a number
 * reads nothing, as it is a literal in the written-out text. @req UI-58 */
#define READ_STATE 1u
#define READ_TICK  2u
static unsigned expr_reads_in(const ctx_t *c, const lumiexpr_t *x, uint16_t s, int depth);

/* @cost O(texts) per call; texts = a scope table's compiled texts */
static const luminode_doc_t *s_doc_building;   /* lumilang_document.inc */

/* @cost O(log xrefs + texts) per call; as lumis_expr_compile */
static const lumiexpr_t *expr_compiled(const ctx_t *c, lumiv_t v, lumiexpr_t *scratch)
{
    /* Kept where it is read again: a group every frame, a patch, an ease or a drag step each time (and its names'
     * memo with it); a build reads most expressions once. */
    bool keep = c->shapes || c->doc != s_doc_building || s_keep_compile;
    const lumiexpr_t *hit = keep ? lumis_expr_compile(c->scopes, v) : NULL;
    if (hit) return hit->valid ? hit : NULL;
    unsigned len = 0;
    const char *src = lumiv_span(lumiv_get(v, LUMIK_EXPR), &len);
    if (lumiexpr_compile(src, len, scratch) == LUMIEXPR_OK) return scratch;
    lumiexpr_free(scratch);
    return NULL;
}

/* The EXPR arm as a double, through expr_compiled(); false on a compile
 * error or an unresolved name, which falls back to the binding's `min`.
 * `i`/`total` are 0 outside a `repeat`; `tick` is always 0.
 * `*reads` (may be NULL) whether it names anything, so a patch must re-read it.
 * @req UI-41 */
/* @cost O(texts + instr) per eval; texts as expr_compiled, instr <= 64 */
static bool expr_binding_eval(const ctx_t *c, lumiv_t v, int32_t i, int32_t total,
                              double *out, bool *reads)
{
    lumiexpr_t e = {0};
    const lumiexpr_t *x = expr_compiled(c, v, &e);
    if (!x) return false;
    if (!c->in_repeat) lumis_counted(c->scopes, lumiv_scope(v), &i, &total);   /* read in a copy: its own numbers, UI-58 */
    expr_binding_lookup_t lc = { c, v.s, false, x == &e ? NULL : x };
    *out = lumiexpr_eval(x, i, total, c->tick, expr_binding_lookup, &lc);
    if (reads) *reads = expr_reads_in(c, x, v.s, 0) != 0;
    lumiexpr_free(&e);
    return !lc.unresolved;
}



/* A point-expression's raw evaluated result, clamped to the 0-100 percentage
 * scale a literal point coordinate is already schema-bound to - the range
 * check `lumiexpr_eval()` itself never gives a device-side caller (a NaN or an
 * out-of-range result, from a document that skipped or outran lumilangcheck's
 * own budget/parity checks, is otherwise UB the moment it reaches lround()).
 * The double-negation catches NaN too: `NaN >= 0.0` is false, so `!(...)`
 * is true, same as any other out-of-range value. @req UI-43 */
static inline double line_pt_clamp_pct(double pct)
{
    if (!(pct >= 0.0)) return 0.0;
    if (!(pct <= 100.0)) return 100.0;
    return pct;
}

/* An object's event descriptors as lv_obj_get_event_count()/lv_obj_get_event_dsc() count them, read in place on LVGL. */
#ifndef LUMILANG_LVGL_MOCK
static inline uint32_t event_dsc_count(const lv_obj_t *obj)
{
    return obj && obj->spec_attr ? obj->spec_attr->event_list.array.size : 0;
}

static inline lv_event_dsc_t *event_dsc_at(const lv_obj_t *obj, uint32_t index)
{
    return ((lv_event_dsc_t **) obj->spec_attr->event_list.array.data)[index];
}

static inline lv_event_cb_t event_dsc_cb(const lv_event_dsc_t *d)
{
    return d->cb;
}
#else
static inline uint32_t event_dsc_count(lv_obj_t *obj)
{
    return obj ? lv_obj_get_event_count(obj) : 0;
}

static inline lv_event_dsc_t *event_dsc_at(lv_obj_t *obj, uint32_t index)
{
    return lv_obj_get_event_dsc(obj, index);
}

static inline lv_event_cb_t event_dsc_cb(lv_event_dsc_t *d)
{
    return lv_event_dsc_get_cb(d);
}
#endif

/* THE CALLBACK POINTER IS THE TAG: LVGL publishes no getter for an event
 * descriptor's filter, so which FUNCTION is registered is the only way to read
 * back a verb, a `note`, an item index or a line's draw state. */
/* @cost O(1) per call; bounded: a widget's event callbacks, a handful lumilang adds */
static inline lv_event_dsc_t *event_dsc_of(lv_obj_t *obj, lv_event_cb_t cb)
{
    uint32_t count = event_dsc_count(obj);
    for (uint32_t index = 0; index < count; index++) {
        lv_event_dsc_t *d = event_dsc_at(obj, index);
        if (d && event_dsc_cb(d) == cb) return d;
    }
    return NULL;
}

/* @cost O(1) per call; bounded: event_dsc_of's handful */
static inline void *event_user_data(lv_obj_t *obj, lv_event_cb_t cb)
{
    lv_event_dsc_t *d = event_dsc_of(obj, cb);
    return d ? lv_event_dsc_get_user_data(d) : NULL;
}
