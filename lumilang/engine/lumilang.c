/*
 * LumiLang renderer.
 *
 * The device owns layout; the document owns intent. There are no coordinates
 * in a LumiLang document — position falls out of the tree and the sizing rules,
 * which is what lets one document be correct on panels of different sizes.
 *
 * Everything unknown is reported rather than ignored quietly. That is the
 * whole design stance: this codebase has already produced three silent
 * failures (a parser that accepted nonsense, a widget pool that truncated,
 * an ACL that denied without saying so) and none of them were found by the
 * thing that broke.
 */
#include "lumilang.h"
/* @req UI-1 */
/* @req FMT-1 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "esp_log.h"
#include "luminode.h"

#include "theme/lumilang_fonts.h"
#include "theme/lumilang_theme.h"

static const char *TAG = "lumilang";

/* --------------------------------------------------------- a value ------- */

/* A parsed value is a document and an index into it, and it has to be both.
 *
 * `bound()` is the whole of "named state bound to widgets" and its return
 * value comes out of one of two separately parsed documents - the document
 * for a literal, the state for a `{"$": ...}` binding - and every caller
 * type-tests and reads the result without knowing which. With cJSON that was
 * free, because a handle was an absolute pointer. With luminode a handle is a
 * `uint16_t` into one particular node array, so the array has to travel with
 * it or the two would be silently interchangeable. Eight bytes on the
 * target's 32-bit pointers, on the stack, and it makes the mistake a compile
 * error rather than a wrong read.
 *
 * The one place a bare index is used instead is `lumip_entry_t.spec`, and it is
 * sound for a stated reason: `state_binding()` is true only of a binding IN
 * THE DOCUMENT, so every entry in that table indexes the one retained
 * document, whose identity the fast path already checks. See there.
 * @req FMT-2 @req CAP-3 */
typedef struct { const luminode_doc_t *d; uint16_t h; } lumiv_t;

static inline lumiv_t lumiv_none(void) { lumiv_t v = { NULL, 0 }; return v; }
static inline lumiv_t lumiv_of(const luminode_doc_t *d, uint16_t h)
{ lumiv_t v; v.d = h ? d : NULL; v.h = h; return v; }

static inline bool lumiv_ok(lumiv_t v)   { return v.d != NULL && v.h != 0; }
static inline int  lumiv_type(lumiv_t v) { return lumiv_ok(v) ? v.d->node[v.h].type : (int) LUMIN_NONE; }
static inline bool lumiv_is_str(lumiv_t v)  { return lumiv_type(v) == LUMIN_STRING; }
static inline bool lumiv_is_obj(lumiv_t v)  { return lumiv_type(v) == LUMIN_OBJECT; }
static inline bool lumiv_is_arr(lumiv_t v)  { return lumiv_type(v) == LUMIN_ARRAY; }
static inline bool lumiv_is_true(lumiv_t v) { return lumiv_type(v) == LUMIN_TRUE; }
static inline bool lumiv_is_bool(lumiv_t v) { int t = lumiv_type(v); return t == LUMIN_TRUE || t == LUMIN_FALSE; }
static inline bool lumiv_is_num(lumiv_t v)  { int t = lumiv_type(v); return t == LUMIN_INT || t == LUMIN_NUMBER; }
static inline int  lumiv_vocab(lumiv_t v)   { return lumiv_ok(v) ? v.d->node[v.h].vocab : (int) LUMIVV_FREE; }
static inline int  lumiv_key(lumiv_t v)     { return lumiv_ok(v) ? v.d->node[v.h].key : (int) LUMIK_NONE; }

/* A member of an object, by the key id the schema gave it. One integer
 * compare per member and no string anywhere: this is the operation the whole
 * representation exists for, and it replaces jget(), which was the hottest
 * string operation in a build (#183). */
static inline lumiv_t lumiv_get(lumiv_t obj, int key)
{
    if (!lumiv_ok(obj)) return lumiv_none();
    return lumiv_of(obj.d, luminode_get(obj.d, obj.h, key));
}

/* A member by NAME, for the two namespaces a schema structurally cannot
 * close: a style name, which the document invents, and a state key, which
 * the plugin invents. Matched on the document's own raw bytes.
 *
 * CASE-SENSITIVE, where cJSON's lookup was case-insensitive. That is the
 * stricter side and no document or state in this tree has two keys differing
 * only in case (panel/test/test_luminode.py's 79 documents are the corpus
 * that would have to hold one), but it
 * is a behaviour change and it is stated in the PR rather than discovered. */
static lumiv_t lumiv_get_name(lumiv_t obj, const char *name, unsigned len)
{
    if (!lumiv_ok(obj) || obj.d->node[obj.h].type != LUMIN_OBJECT || !name) return lumiv_none();
    for (uint16_t k = obj.d->node[obj.h].kid; k; k = obj.d->node[k].sib) {
        unsigned klen = 0;
        const char *ks = luminode_key_span(obj.d, k, &klen);
        if (ks && klen == len && !memcmp(ks, name, len)) return lumiv_of(obj.d, k);
    }
    return lumiv_none();
}

static inline lumiv_t lumiv_first(lumiv_t v)
{ return lumiv_ok(v) ? lumiv_of(v.d, v.d->node[v.h].kid) : lumiv_none(); }
static inline lumiv_t lumiv_next(lumiv_t v)
{ return lumiv_ok(v) ? lumiv_of(v.d, v.d->node[v.h].sib) : lumiv_none(); }

#define LUMIV_FOREACH(it, parent) \
    for (lumiv_t it = lumiv_first(parent); lumiv_ok(it); it = lumiv_next(it))

static unsigned lumiv_len(lumiv_t v)
{ return lumiv_ok(v) ? luminode_len(v.d, v.h) : 0u; }

static lumiv_t lumiv_at(lumiv_t v, unsigned i)
{
    if (!lumiv_ok(v)) return lumiv_none();
    for (uint16_t k = v.d->node[v.h].kid; k; k = v.d->node[k].sib)
        if (i-- == 0) return lumiv_of(v.d, k);
    return lumiv_none();
}

/* The raw span of a string value. NOT NUL-terminated and not escape-decoded:
 * every caller here either compares it, measures it, or hands it to
 * lumiv_text() below. */
static const char *lumiv_span(lumiv_t v, unsigned *len)
{
    if (!lumiv_ok(v)) { if (len) *len = 0; return NULL; }
    return luminode_span(v.d, v.h, len);
}

/* A string value, decoded and NUL-terminated into the caller's buffer.
 * Returns "" rather than NULL for anything that is not a string, so a caller
 * that is about to hand it to LVGL does not need a second test. */
static const char *lumiv_text(lumiv_t v, char *buf, size_t cap)
{
    if (cap == 0) return "";
    buf[0] = '\0';
    if (!lumiv_is_str(v)) return buf;
    if (luminode_str_copy(v.d, v.h, buf, cap) < 0) {
        /* Longer than the buffer: truncated on a whole character rather than
         * refused, which is what lumilang_json_escape() already does one layer
         * out and for the same reason - half a UTF-8 sequence is worse than a
         * short string. */
        unsigned len = 0;
        const char *p = luminode_span(v.d, v.h, &len);
        size_t n = len < cap - 1 ? len : cap - 1;
        while (n > 0 && (((unsigned char) p[n]) & 0xC0) == 0x80) n--;
        memcpy(buf, p, n);
        buf[n] = '\0';
    }
    return buf;
}

/* The one place a double survives, and it is not the document's fault: the
 * other side of the comparison is a state value, which has no schema and may
 * be fractional. truthy() is the only caller. */
static double lumiv_dbl(lumiv_t v)
{
    if (!lumiv_ok(v)) return 0;
    const luminode_t *n = &v.d->node[v.h];
    if (n->type == LUMIN_INT) return (double) n->v.num;
    if (n->type == LUMIN_NUMBER) {
        char buf[32];
        unsigned len = 0;
        const char *p = luminode_span(v.d, v.h, &len);
        if (!p || len >= sizeof buf) return 0;
        memcpy(buf, p, len);
        buf[len] = '\0';
        return strtod(buf, NULL);
    }
    return 0;
}

/* An integer. Every number this renderer reads is one - all 27 of them are
 * cast to an integer type immediately today, and the whole corpus holds one
 * fractional literal, on a `motion` node nothing implements. So the read path
 * carries no floating point at all. */
static int32_t lumiv_int(lumiv_t v, int32_t dflt)
{
    if (!lumiv_ok(v)) return dflt;
    const luminode_t *n = &v.d->node[v.h];
    if (n->type == LUMIN_INT) return n->v.num;
    /* Not an integer: fractional, or out of int32_t range. No document in
     * this tree holds one that this renderer reads, but a plugin's STATE may,
     * and a bound `value` truncated exactly this way before. */
    if (n->type == LUMIN_NUMBER) return (int32_t) lumiv_dbl(v);
    return dflt;
}

/* Size classes, in application order - a later class overrides an earlier
 * one. They are key ids because a `when` patch names them as keys, and the
 * generated header happens to number them contiguously, so the block below
 * is an index rather than a table walk. */
#define LUMIK_CLASS_FIRST LUMIK_ROUND
#define N_CLASSES 6
static const char *CLASS_NAMES[N_CLASSES] = {"round", "compact", "regular",
                                             "wide", "portrait", "landscape"};
/* The generator numbers `round`..`landscape` consecutively. If it stops doing
 * so this stops compiling rather than resolving the wrong breakpoint. */
_Static_assert(LUMIK_LANDSCAPE - LUMIK_ROUND == N_CLASSES - 1,
               "the six size-class keys are no longer contiguous in lumilang_ids.h");

/* How many style classes one node's `s` may resolve to. A list, a condition's
 * branches and any nesting of the two all flatten into this; past it the tail
 * is dropped and NAMED IN THE LOG rather than counted in `ignored_props` -
 * the resolution is memoised per node and a build can evict and refill that
 * memo (a parent, then its children, then the parent again), so a counter
 * here would report a number that depends on traversal order. Eight is well
 * past anything in the tree: the busiest `s` in a shipped document names two.
 * @req UI-19 */
/* The longest label text this renderer will draw, and why there is a bound at
 * all now when there was not one before.
 *
 * With cJSON the document owned a NUL-terminated copy of every string and a
 * label's text was handed on by pointer. An luminode string is a span, so the
 * text is decoded into a stack buffer for the one call that consumes it -
 * LVGL copies it into the label - and a stack buffer needs a size.
 *
 * 256 rather than a round 1024 because issue #76 is an open stack-overflow
 * bug on this firmware and build() is already the deepest recursion here. The
 * longest label in any tracked document is 46 bytes; the longest a plugin
 * composes is a Wi-Fi SSID at 32 plus chrome. Past it the text is truncated
 * on a whole UTF-8 character rather than refused - see lumiv_text() - which is
 * what lumilang_json_escape() already does one layer out. */
#define LUMILANG_TEXT_MAX 256

#define LUMILANG_NODE_CLASSES 8

/* How many classes' key masks one render keeps.
 *
 * It is a bound on STACK, not on the heap or the pool: the cache lives in the
 * ctx_t that render_tree() and virt_build_item() hold as locals, which is why
 * it is eight and not a round thirty-two. Eight masks are 64 bytes on the
 * target's 32-bit pointers, and the whole of ctx_t's growth for UI-19 - the
 * masks, the resolved class list and the memo keys - is about 150 bytes of
 * one stack frame. Every document in this tree declares two or three classes;
 * going past eight costs a recomputation per node and nothing else, so the
 * bound is a size/speed trade with no correctness in it. */
#define LUMILANG_STYLE_MASKS 8

typedef struct {
    /* The document being rendered. Every bare handle in this struct indexes
     * it; the state has its own and travels as an lumiv_t. */
    const luminode_doc_t *doc;
    lumiv_t styles;
    lumiv_t state;
    /* The item an `each` template is being built for, and its index, so a
     * binding written `{"$": ".name"}` reads the item rather than the state.
     * Absent outside a list, where a dotted key resolves to nothing - loudly,
     * see bound(). It is an lumiv_t and not a document handle because an `each`
     * array comes out of the STATE. */
    lumiv_t scope;
    int scope_idx;
    /* Where the next child lands in the grid its parent declared, how many
     * columns that grid has, and where a child sits inside its cell. Saved and
     * restored round build_children() exactly as `scope` is, so a grid nested
     * inside a grid does not finish its parent's line for it. `grid_cols` of 0
     * means the parent is not a grid, which is every other container. */
    int grid_cols, grid_col, grid_row;
    lv_grid_align_t grid_x, grid_y;
    bool active[N_CLASSES];
    /* The style classes a node names, resolved once for the node rather than
     * once per property. P() is asked for every property a node might carry
     * and a node carries many, so walking the `s` list on every miss would put
     * a flatten of that list on the hot path of every render. `cls_node` and
     * `cls_scope` are the key: the item is part of it because a conditional
     * `s` can read the item (`{"$": ".on", ...}`), so the same node inside an
     * `each` resolves differently per row. @req UI-19
     *
     * `cls_node` is a document handle and `cls_scope` a state one, and the
     * pair is what the memo is keyed on - which is also #183's
     * pointer-to-index change, taken here rather than deferred: a uint16_t
     * key cannot be confused with a live pointer into a document that has
     * been freed, which is the hazard the old comment on lumip_entry_t was
     * about. */
    uint16_t cls_node;
    lumiv_t cls_scope;
    /* The `s` that resolution read, kept so apply_styles() can record its
     * conditional branches without asking the node for `s` a second time. */
    uint16_t cls_ref;
    uint16_t cls[LUMILANG_NODE_CLASSES];
    int n_cls;
    bool cls_valid;
    /* Which of the eighteen layout keys any of `cls` states, as a bitmask, so
     * that P() can answer "no class of this node carries `align`" with one
     * test instead of a walk of every class. Without it the class walk was
     * 2-4% of a build's instructions on every document in the suite,
     * class-carried layout or not. @req CAP-3 @req UI-19 */
    uint32_t cls_keys;
    /* One mask per class, computed once per render rather than once per node
     * that names it: a keypad's twenty-four keys name the same class, and the
     * mask depends only on the class and on which size classes are active,
     * both of which are fixed for a render. Overflowing means a document with
     * more than LUMILANG_STYLE_MASKS classes in play recomputes rather than
     * caches - slower, never wrong. */
    struct { uint16_t of; uint32_t keys; } masks[LUMILANG_STYLE_MASKS];
    int n_masks;
    lumilang_report_t *rep;
    /* Where a name a widget keeps has been copied to. See name_of(). */
    struct names_s *names;
    /* Building the one hidden copy of an `each` template that the tree dump
     * shows as `@@TEMPLATE`/`@@TW` (lumilang/TREEDUMP.md, @req UI-15). It binds
     * item 0 like any other instance - the template's ids do not, because the
     * block describes the template itself and not a realised copy of it. */
    bool template_mode;
    /* Whether this build is the one that produces the active screen, and so
     * the one whose state reads are worth recording for a later patch. False
     * for a sheet (lumilang_render_into), whose widgets are somebody else's
     * container and are not what lumilang_render() would be patching. See "a
     * state change, patched in" below. */
    bool record;
} ctx_t;

/* A node of the document being rendered, as a value. */
static inline lumiv_t N(const ctx_t *c, uint16_t h) { return lumiv_of(c->doc, h); }

/* ---------------------------------------------------------------- theme --- */

/* A token is a name, and the model behind lumilang_theme.h decides what it is.
 *
 * There used to be seven colours written out here, one dark theme, and no way
 * for a panel to be anything else - which is why the same seven greys and the
 * same LVGL blue are on every device in this category. What replaced them is
 * sixteen names derived from a seed, in three modes, for four kinds of glass.
 * The names are the interface; the colours are nobody's business, including
 * this function's. @req UI-11
 *
 * The `#rrggbb` escape stays, for the one thing that genuinely is a colour
 * rather than a role - a brand mark, a photograph's mount. It is also the only
 * way a document can look wrong at night, which is why lumilangcheck.py warns on
 * it. */
lv_color_t lumilang_token(const char *name)
{
    if (name && name[0] == '#')
        return lv_color_hex((uint32_t) strtoul(name + 1, NULL, 16));
    return lv_color_hex(lumilang_theme_rgb(name));
}

bool lumilang_token_known(const char *name)
{
    return name && (name[0] == '#' || lumilang_theme_is_token(name));
}

/* Copy `in` into `out` as the body of a JSON string. lumilang.h says why this is
 * the renderer's business and not each caller's. Truncates rather than
 * overrunning, and truncates on a whole escape: half a
 * six-character \u sequence is a document that does not parse, which is the failure this exists to prevent. */
void lumilang_json_escape(char *out, size_t n, const char *in)
{
    size_t at = 0;
    if (!out || n == 0) return;
    for (const unsigned char *p = (const unsigned char *) (in ? in : ""); *p; p++) {
        char esc[8];
        int len;
        if (*p == '"' || *p == '\\') {
            esc[0] = '\\'; esc[1] = (char) *p; len = 2;
        } else if (*p < 0x20) {
            len = snprintf(esc, sizeof(esc), "\\u%04x", *p);
        } else {
            esc[0] = (char) *p; len = 1;
        }
        if (at + (size_t) len + 1 > n) break;
        memcpy(out + at, esc, (size_t) len);
        at += (size_t) len;
    }
    out[at] = '\0';
}

/* Whether a finger is on the glass. See lumilang.h. */
bool lumilang_touch_down(void)
{
    for (lv_indev_t *d = lv_indev_get_next(NULL); d; d = lv_indev_get_next(d)) {
        if (lv_indev_get_type(d) == LV_INDEV_TYPE_POINTER &&
            lv_indev_get_state(d) == LV_INDEV_STATE_PRESSED) {
            return true;
        }
    }
    return false;
}

/* Font *roles*, never pixel sizes: a document cannot ask for a face the
 * device does not carry.
 *
 * Six roles, because six is what a screen at arm's length actually uses: a
 * caption under a tile, a label on a control, body text, a title, a numeral in
 * a dial, and the display face on an idle clock. They are one family at fixed
 * sizes rather than a scale a document may sample from, so two documents
 * written by two people still look like one product.
 *
 * `xs`..`xl` are the names documents used before the roles existed and are
 * kept mapped onto them. Retiring them would break every document already in
 * the field to save one strcmp, which is not a trade this change is entitled
 * to make; they are aliases and they are cheap. @req UI-11 */
static const lv_font_t *font_role(const char *role)
{
    if (!role) return NULL;
    /* The faces below are theme/lumilang_fonts.c's wrappers, not the generated
     * tables directly: same glyphs, plus a fallback behind each so a codepoint
     * the subset does not carry resolves instead of drawing a hollow box. Every
     * LV_SYMBOL_* on this panel is a Font Awesome codepoint in 0xF0xx that no
     * Hearth or Phosphor subset has, which is what "the icons are just
     * rectangles" was. lumilang/glyphcheck.py is what keeps it fixed. */
    lumilang_fonts_ready();
    if (!strcmp(role, "display"))                        return &lumilang_display_62;
    if (!strcmp(role, "numeral"))                        return &lumilang_numeral_44;
    if (!strcmp(role, "title")   || !strcmp(role, "xl")) return &lumilang_title_22;
    if (!strcmp(role, "body")    || !strcmp(role, "md")) return &lumilang_body_17;
    if (!strcmp(role, "label")   || !strcmp(role, "sm")) return &lumilang_label_14;
    if (!strcmp(role, "caption") || !strcmp(role, "xs")) return &lumilang_caption_12;
    if (!strcmp(role, "icon"))                           return &lumilang_icon_24;
    if (!strcmp(role, "icon_fill"))                      return &lumilang_icon_fill_24;
    /* `lg` sat between title and body and there is no face between them; it
     * reads as a title, which is what it was used for. */
    if (!strcmp(role, "lg"))                             return &lumilang_title_22;
    return &lumilang_body_17;
}

/* The role a face answers to, for anything that has a font and needs to say
 * which of the six it is. The tree dump is the caller: a contrast floor is
 * stated per role (body text wants APCA Lc 75, a title 60, a numeral 45) and
 * a consumer that had only the laid-out box height would be guessing at the
 * boundary between them. Reversing the map here is exact, and it keeps the
 * roles' definition in the one place that has it. @req UI-11 */
const char *lumilang_font_role(const lv_font_t *f)
{
    if (f == &lumilang_display_62)   return "display";
    if (f == &lumilang_numeral_44)   return "numeral";
    if (f == &lumilang_title_22)     return "title";
    if (f == &lumilang_body_17)      return "body";
    if (f == &lumilang_label_14)     return "label";
    if (f == &lumilang_caption_12)   return "caption";
    if (f == &lumilang_icon_24)      return "icon";
    if (f == &lumilang_icon_fill_24) return "icon_fill";
    return "";
}

/* A text-size preference is a step along the role ladder, never a pixel
 * size: the ladder is the only vocabulary a document has for text, so it is
 * the only thing a preference can act on without giving documents a second
 * one. font_role() decides what a role looks like and is not consulted here;
 * this only decides which role it is asked for. 1.25 per step because that is
 * roughly the ratio between neighbouring roles (14, 20, 28 are 1.4 apart, and
 * the smaller roles share a face today), so one step of preference is one
 * visible step of text. Clamped to the ends of the ladder: `xl` at 2.0 is
 * still `xl`, which is honest - there is nothing bigger to give. @req UI-7 */
static float s_scale = 1.0f;

void lumilang_set_scale(float scale)
{
    if (scale >= 0.5f && scale <= 2.0f) {
        s_scale = scale;
    }
}

float lumilang_scale(void)
{
    return s_scale;
}

/* The one source of randomness a document may draw on. Ambient motion - a
 * `motion` node, once a kind of it exists - takes its jitter from here and
 * from nowhere else, so that a render at tick N is the same picture on every
 * run: the harness seeds it, the tree dump carries the seed, and a test that
 * fails at tick 1200 can be re-run at tick 1200. A renderer that called
 * rand() would be untestable in exactly the place motion needs testing. The
 * generator is xorshift32, which is small and is not being asked to be more
 * than reproducible. */
static uint32_t s_seed = 1, s_rng = 1;

void lumilang_set_seed(uint32_t seed)
{
    s_seed = seed ? seed : 1;
    s_rng = s_seed;
}

uint32_t lumilang_seed(void)
{
    return s_seed;
}

uint32_t lumilang_rand(void)
{
    uint32_t x = s_rng;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return s_rng = x;
}

/* The ladder a text-size preference walks. It is the six roles in size order,
 * with the old xs..xl names folded onto the rungs they always meant, so a
 * preference set on a device running old documents still steps the same
 * distance. `display` is on the ladder but `numeral` is deliberately not the
 * rung below it: they are 62 px and 44 px of the same face and a round panel
 * wants both at once, which is why they are two roles rather than one scaled
 * twice (decisions.md section 7, open question 3). @req UI-11 */
static const char *ROLE_LADDER[] = {"caption", "label", "body", "title",
                                    "numeral", "display"};
#define N_ROLES (sizeof(ROLE_LADDER) / sizeof(ROLE_LADDER[0]))

static const struct { const char *from, *to; } ROLE_ALIASES[] = {
    {"xs", "caption"}, {"sm", "label"}, {"md", "body"},
    {"lg", "title"},   {"xl", "title"},
};

static const char *scaled_role(const char *role)
{
    if (!role || s_scale == 1.0f) return role;
    for (unsigned i = 0; i < sizeof(ROLE_ALIASES) / sizeof(ROLE_ALIASES[0]); i++)
        if (!strcmp(role, ROLE_ALIASES[i].from)) { role = ROLE_ALIASES[i].to; break; }
    int at = -1;
    for (int i = 0; i < (int) N_ROLES; i++) {
        if (!strcmp(role, ROLE_LADDER[i])) { at = i; break; }
    }
    if (at < 0) return role;                /* not a ladder role: leave it */
    /* round(log(scale) / log(1.25)) without <math.h>: count 1.25 steps. */
    int step = 0;
    float s = s_scale;
    while (s >= 1.118f) { s /= 1.25f; step++; }      /* sqrt(1.25) is the rounding boundary */
    while (s <= 0.894f) { s *= 1.25f; step--; }
    at += step;
    if (at < 0) at = 0;
    if (at >= (int) N_ROLES) at = (int) N_ROLES - 1;
    return ROLE_LADDER[at];
}

/* The same three lookups, keyed on the value id the parser already resolved.
 *
 * These are the "keyword scans" a string-free representation removes rather
 * than shrinks: `bg`, `color` and `border` each cost a walk of a colour token
 * table, `font` a walk of a role table plus its five legacy aliases, and
 * every one of them ran on every styled node of every render. The parser has
 * already answered the question - `lumilang_classify()` resolved the span to an
 * `LUMIVV_*` at parse time, once - so what is left here is an index.
 *
 * `lumilang_token()` and `font_role()` themselves are unchanged and still take a
 * name: they are the theme's and the font table's interface, and one of them
 * is public (ui_wifi.c, panel_gesture.c and lvglcmp all call it). What has
 * gone is deciding WHICH name by comparing characters. @req UI-11 */
static lv_color_t token_of(lumiv_t v)
{
    int voc = lumiv_vocab(v);
    if (voc > LUMIVV_FREE && voc < LUMIVV_PX) {
        const char *n = lumilang_value_name(voc);
        if (n) return lumilang_token(n);
    }
    /* `#rrggbb`, or a name the schema does not know - which lumilang_token()
     * reports for itself. Both are rare and both need a C string. */
    char buf[32];
    return lumilang_token(lumiv_text(v, buf, sizeof buf));
}

/* A font role, as a value id. The alias rungs (`xs`..`xl`) are ids like any
 * other, so the fold that used to be five strcmps is a switch arm. */
static const lv_font_t *font_role_v(int voc)
{
    lumilang_fonts_ready();
    switch (voc) {
    case LUMIVV_DISPLAY:   return &lumilang_display_62;
    case LUMIVV_NUMERAL:   return &lumilang_numeral_44;
    case LUMIVV_TITLE:
    case LUMIVV_XL:
    case LUMIVV_LG:        return &lumilang_title_22;   /* `lg` sat between title and
                                                     body and there is no face
                                                     between them */
    case LUMIVV_BODY:
    case LUMIVV_MD:        return &lumilang_body_17;
    case LUMIVV_LABEL:
    case LUMIVV_SM:        return &lumilang_label_14;
    case LUMIVV_CAPTION:
    case LUMIVV_XS:        return &lumilang_caption_12;
    case LUMIVV_ICON:      return &lumilang_icon_24;
    case LUMIVV_ICON_FILL: return &lumilang_icon_fill_24;
    default:            return &lumilang_body_17;
    }
}

/* The role ladder, as ids. Same six rungs in the same order as ROLE_LADDER
 * above, which font_role_v() and this share; the alias fold is the switch. */
static const unsigned char ROLE_LADDER_V[N_ROLES] = {
    LUMIVV_CAPTION, LUMIVV_LABEL, LUMIVV_BODY, LUMIVV_TITLE, LUMIVV_NUMERAL, LUMIVV_DISPLAY,
};

static int scaled_role_v(int voc)
{
    if (s_scale == 1.0f) return voc;
    switch (voc) {                              /* the aliases, onto their rung */
    case LUMIVV_XS: voc = LUMIVV_CAPTION; break;
    case LUMIVV_SM: voc = LUMIVV_LABEL;   break;
    case LUMIVV_MD: voc = LUMIVV_BODY;    break;
    case LUMIVV_LG:
    case LUMIVV_XL: voc = LUMIVV_TITLE;   break;
    default: break;
    }
    int at = -1;
    for (int i = 0; i < (int) N_ROLES; i++)
        if (ROLE_LADDER_V[i] == voc) { at = i; break; }
    if (at < 0) return voc;                     /* not a ladder role: leave it */
    int step = 0;
    float sc = s_scale;
    while (sc >= 1.118f) { sc /= 1.25f; step++; }
    while (sc <= 0.894f) { sc *= 1.25f; step--; }
    at += step;
    if (at < 0) at = 0;
    if (at >= (int) N_ROLES) at = (int) N_ROLES - 1;
    return ROLE_LADDER_V[at];
}

/* ------------------------------------------------------- property lookup --- */

/* The layout keys a style class may carry: the keys a `when` patch takes
 * other than `t`, `s`, `hidden` and `pad`. lumilang/test_lumilang.py holds this
 * table, `$defs/style` and `$defs/patch` equal in all directions, the way it
 * already does for KNOWN_PROPS. SPEC.md section 5 says why those four are
 * out: `t` and `hidden` are the document's structure and the widget budget
 * counts structure without resolving classes; `s` would make a class
 * reference a class; `pad` is already a style key. @req UI-19
 *
 * It is a table indexed BY KEY ID now, not a list to be searched. The lookup
 * under it, `class_key_index()`, was a linear scan with a first-character
 * shortcut on the hot path of every render (#183 put the shortcut there); an
 * id makes it one load. The eighteen names are kept in CLASS_LAYOUT_KEYS
 * beside it because lumilang/test_lumilang.py reads them and because a person
 * reading the mask wants to know which bit is which. */
/* Where a key sits in that set, or -1 if a class may not carry it. The
 * eighteen names are gone: a designated initialiser over key ids says the
 * same thing once instead of twice, and lumilang/test_lumilang.py reads THIS
 * against `$defs/patch` (through the spellings lumilang_ids.h carries beside
 * every id) rather than a second list that could drift from it.
 *
 * The bit position is the index, so the mask in ctx_t.cls_keys is eighteen
 * bits wide and its bit N is the Nth key below. */
static const unsigned char CLASS_IDX1[LUMIK__COUNT] = {
    [LUMIK_W] = 1,  [LUMIK_H] = 2,  [LUMIK_MIN_W] = 3,  [LUMIK_MIN_H] = 4,
    [LUMIK_MAX_W] = 5, [LUMIK_MAX_H] = 6, [LUMIK_GROW] = 7, [LUMIK_SPAN] = 8,
    [LUMIK_GAP] = 9, [LUMIK_ALIGN] = 10, [LUMIK_JUSTIFY] = 11, [LUMIK_WRAP] = 12,
    [LUMIK_COLS] = 13, [LUMIK_LINES] = 14, [LUMIK_TEXT_ALIGN] = 15,
    [LUMIK_OVERFLOW] = 16, [LUMIK_SCROLL] = 17, [LUMIK_SNAP] = 18,
};

/* One-based, so an unstated key is a zero rather than needing a range
 * designator (a GCC extension this tree does not otherwise use). */
static inline int class_key_index(int key)
{
    return (key > LUMIK_UNKNOWN && key < LUMIK__COUNT)
         ? (int) CLASS_IDX1[key] - 1 : -1;
}

/* One declaration - a node, or one class - read for one key: the most
 * specific active size class's patch of it, otherwise its own value.
 *
 * Size classes are additive and a later one wins (SPEC.md section 4), so the
 * walk is from the last class down. @req UI-19 */
static lumiv_t patched_in(const ctx_t *c, lumiv_t obj, lumiv_t when, int key)
{
    if (lumiv_ok(when)) {
        for (int i = N_CLASSES - 1; i >= 0; i--) {
            if (!c->active[i]) continue;
            lumiv_t v = lumiv_get(lumiv_get(when, LUMIK_CLASS_FIRST + i), key);
            if (lumiv_ok(v)) return v;
        }
    }
    return lumiv_get(obj, key);
}

/* The same, finding the `when` block itself. A caller reading several keys off
 * one declaration should find it once and use patched_in(). @req CAP-3 */
static lumiv_t patched(const ctx_t *c, lumiv_t obj, int key)
{
    return patched_in(c, obj, lumiv_get(obj, LUMIK_WHEN), key);
}

static bool truthy(const ctx_t *c, lumiv_t v);

/* Flatten one `s` entry - a name, a list, or a condition on state - onto the
 * end of `out`, in application order: first named, first applied, so the last
 * one named is the one that wins. @req UI-8 @req UI-19
 *
 * A style name is the first of the two namespaces a schema cannot close: the
 * document invents it, so it stays a by-name lookup into the top-level
 * `styles` map, from a node at any depth and after the whole document has
 * been parsed. That is inventory section 7.2, unchanged. */
static void flatten_ref(ctx_t *c, lumiv_t ref, uint16_t *out, int *n, int depth)
{
    if (depth > LUMILANG_NODE_CLASSES) return;   /* a condition nested past reason */
    if (lumiv_is_str(ref)) {
        unsigned len = 0;
        const char *nm = lumiv_span(ref, &len);
        lumiv_t st = lumiv_get_name(c->styles, nm, len);
        if (!lumiv_ok(st)) {
            ESP_LOGW(TAG, "style '%.*s' is not in the document", (int) len, nm);
            return;
        }
        if (*n >= LUMILANG_NODE_CLASSES) {
            ESP_LOGW(TAG, "'%.*s' is past the %d classes one node may name; "
                          "it is not applied", (int) len, nm, LUMILANG_NODE_CLASSES);
            return;
        }
        out[(*n)++] = st.h;
    } else if (lumiv_is_arr(ref)) {
        LUMIV_FOREACH(r, ref) flatten_ref(c, r, out, n, depth + 1);
    } else if (lumiv_is_obj(ref) && lumiv_ok(lumiv_get(ref, LUMIK__))) {
        lumiv_t branch = lumiv_get(ref, truthy(c, ref) ? LUMIK_THEN : LUMIK_ELSE);
        if (lumiv_ok(branch)) flatten_ref(c, branch, out, n, depth + 1);
    }
}

/* Which layout keys one class states: its own, and those in the `when`
 * patches for the size classes this panel is actually in. The inactive
 * patches are left out because P() would not read them either. @req UI-19 */
static uint32_t class_key_mask(const ctx_t *c, lumiv_t st)
{
    uint32_t m = 0;
    LUMIV_FOREACH(v, st) {
        int i = class_key_index(lumiv_key(v));
        if (i >= 0) m |= 1u << i;
    }
    lumiv_t when = lumiv_get(st, LUMIK_WHEN);
    if (!lumiv_ok(when)) return m;
    for (int k = 0; k < N_CLASSES; k++) {
        if (!c->active[k]) continue;
        lumiv_t patch = lumiv_get(when, LUMIK_CLASS_FIRST + k);
        LUMIV_FOREACH(v, patch) {
            int i = class_key_index(lumiv_key(v));
            if (i >= 0) m |= 1u << i;
        }
    }
    return m;
}

/* count_ignored_styles() fills the cache for every class in the document at
 * the top of the render, so this is a lookup. It recomputes only for a
 * document with more classes than the cache holds, which is slower and never
 * wrong. */
static uint32_t class_keys_of(ctx_t *c, lumiv_t st)
{
    for (int i = 0; i < c->n_masks; i++)
        if (c->masks[i].of == st.h) return c->masks[i].keys;
    return class_key_mask(c, st);
}

/* The classes this node names, resolved once and kept until the node or the
 * `each` item changes.
 *
 * ONE resolution, read by both halves: apply_styles() paints from this list
 * and P() sizes from it. Two walks of the same `s` could disagree about which
 * classes a conditional reference picked, or about where the eight-class
 * bound fell, and a node painted by one class and sized by another is not a
 * failure any check in this tree would name. @req UI-19 */
static void resolve_node_classes(ctx_t *c, lumiv_t node)
{
    if (c->cls_valid && c->cls_node == node.h &&
        c->cls_scope.d == c->scope.d && c->cls_scope.h == c->scope.h) return;
    c->cls_node = node.h;
    c->cls_scope = c->scope;
    c->cls_valid = true;
    c->n_cls = 0;
    c->cls_keys = 0;
    c->cls_ref = 0;
    if (!lumiv_ok(c->styles)) return;
    /* `s` itself is not a class key, so this cannot recurse: patched() reads
     * the node's own `s` and the `s` a `when` patch may swap in, and stops. */
    lumiv_t sref = patched(c, node, LUMIK_S);
    if (!lumiv_ok(sref)) return;
    c->cls_ref = sref.h;
    flatten_ref(c, sref, c->cls, &c->n_cls, 0);
    for (int i = 0; i < c->n_cls; i++)
        c->cls_keys |= class_keys_of(c, N(c, c->cls[i]));
}

/* The last node P() was asked about and the `when` it carries.
 *
 * P() is called once per property and a node has ten to twenty of them, so
 * the `when` probe used to be repeated ten to twenty times per node. The
 * calls arrive grouped by node, so remembering the last answer turns that
 * into one probe per node. This is #183's memo, kept, and it is the half of
 * #183 that survives the representation change.
 *
 * The other half does NOT, and dropping it is a decision rather than an
 * omission: `s_p_first` was one bit per first character of a key the node
 * carries, and it existed because a probe that MISSED cost a walk of the
 * node's keys with a strcmp at each. An luminode walk of the same node is four
 * or five `uint8_t` compares down a sibling chain, so the mask would cost a
 * scan of the node to build and save less than the walk it replaced. #183's
 * measured -3.3% was against cJSON's per-character compare, and that compare
 * no longer exists to be avoided.
 *
 * A node handle rather than a pointer, which is also #183's own stated
 * follow-up (the comment on lumip_entry_t tied the two together): a uint16_t
 * cannot alias a node of a document that has since been freed, so the
 * address-reuse hazard p_forget() guards against stops being reachable. It is
 * still cleared per render, because a handle is only meaningful against the
 * document it indexes and that is what changes between two renders. */
static uint16_t s_p_node;
static uint16_t s_p_when;
static const luminode_doc_t *s_p_doc;

static void p_forget(void)
{
    s_p_node = 0;
    s_p_when = 0;
    s_p_doc = NULL;
}

/* patched(), for the one declaration P() reads on every call: the node. Same
 * answer, with the `when` found once per node rather than once per property.
 * @req CAP-3 */
static lumiv_t patched_node(const ctx_t *c, lumiv_t node, int key)
{
    if (node.d != s_p_doc || node.h != s_p_node) {
        s_p_doc = node.d;
        s_p_node = node.h;
        s_p_when = lumiv_get(node, LUMIK_WHEN).h;
    }
    if (s_p_when) {
        for (int i = N_CLASSES - 1; i >= 0; i--) {
            if (!c->active[i]) continue;
            lumiv_t v = lumiv_get(lumiv_get(lumiv_of(node.d, s_p_when), LUMIK_CLASS_FIRST + i), key);
            if (lumiv_ok(v)) return v;
        }
    }
    return lumiv_get(node, key);
}

/* A node's effective property, over the four levels SPEC.md section 5 states:
 *
 *   1. the node's own `when` patch, most specific active size class
 *   2. the node's own property
 *   3. the `when` patch of a class the node names, same rule
 *   4. that class's own property
 *
 * 3 and 4 are read per class from the last name in the `s` list to the first,
 * so a later class beats an earlier one whether or not either wrote its value
 * inside a `when`. A `when` is a refinement of the declaration it sits in and
 * not a claim on the declarations beside it.
 *
 * Only the eighteen keys a class may carry reach the class walk at all. That
 * is what keeps `t`, `id`, `text`, `hidden` and the rest reading exactly as
 * they did. @req UI-19 */
static lumiv_t P(ctx_t *c, lumiv_t node, int key)
{
    lumiv_t v = patched_node(c, node, key);
    if (lumiv_ok(v) || !lumiv_ok(c->styles)) return v;
    /* The order is the cheap test first: most nodes name no class at all, and
     * those that do state a handful of the eighteen keys. @req CAP-3 */
    int idx = class_key_index(key);
    if (idx < 0) return lumiv_none();
    resolve_node_classes(c, node);
    if (!(c->cls_keys & (1u << idx))) return lumiv_none();
    for (int i = c->n_cls - 1; i >= 0; i--) {
        v = patched(c, N(c, c->cls[i]), key);
        if (lumiv_ok(v)) return v;
    }
    return lumiv_none();
}

/* Resolve a value that may be a literal or a {"$": key} binding.
 *
 * This is the whole of "named state, bound to widgets": a node names a key
 * and reads whatever the state document carries under it, so a value can
 * change without the layout being rewritten. @req DEV-3
 *
 * A key beginning with "." reads the current `each` item instead of the
 * state: `{"$": ".name"}` inside a template is the item's `name`. Outside a
 * template there is no item, and the lookup resolves to nothing, which the
 * caller turns into its default. It is logged rather than silent because a
 * template binding that landed outside a list is a document error.
 *
 * THIS IS WHERE THE TWO DOCUMENTS MEET, and it is why a value carries the
 * document it came from. The literal returns are in the DOCUMENT; both
 * lookups return a node of the STATE. With cJSON that was invisible because a
 * handle was an absolute pointer; here the type says it. A state key is the
 * second namespace a schema cannot close - the plugin invents it - so it
 * stays a by-name lookup on the state's own raw bytes. */
static lumiv_t bound(const ctx_t *c, lumiv_t v)
{
    if (!lumiv_is_obj(v)) return v;
    lumiv_t key = lumiv_get(v, LUMIK__);
    if (!lumiv_is_str(key)) return v;
    unsigned len = 0;
    const char *k = lumiv_span(key, &len);
    if (len && k[0] == '.') {
        if (!lumiv_ok(c->scope)) {
            ESP_LOGW(TAG, "binding '%.*s' outside an each: nothing to read",
                     (int) len, k);
            return lumiv_none();
        }
        return lumiv_get_name(c->scope, k + 1, len - 1);
    }
    return lumiv_get_name(c->state, k, len);   /* absent -> caller keeps its default */
}

static bool truthy(const ctx_t *c, lumiv_t v)
{
    if (lumiv_is_bool(v)) return lumiv_is_true(v);
    if (!lumiv_is_obj(v)) return false;
    lumiv_t val = bound(c, v);
    double n = lumiv_is_num(val) ? lumiv_dbl(val) : 0;
    lumiv_t t;
    if (lumiv_ok(t = lumiv_get(v, LUMIK_EQ))) return n == lumiv_dbl(t);
    if (lumiv_ok(t = lumiv_get(v, LUMIK_NE))) return n != lumiv_dbl(t);
    if (lumiv_ok(t = lumiv_get(v, LUMIK_GT))) return n >  lumiv_dbl(t);
    if (lumiv_ok(t = lumiv_get(v, LUMIK_LT))) return n <  lumiv_dbl(t);
    return lumiv_is_num(val) && lumiv_dbl(val) != 0;
}

/* ----------------------------------------- a state change, patched in ----- */

/* A state change should not rebuild the tree.
 *
 * `lumilang_render()` skips only when the document text AND the state text are
 * byte-identical. Everything else - a clock ticking, a keypad digit, a
 * progress percentage - re-parsed the document, tore the screen down and
 * built every widget again. Measured on the host with real LVGL linked
 * (~/research/lumilang-host-profile.md): one render of a 38-widget keypad is
 * 8.2 M instructions and `build_screen` is 93% of it, with
 * `lv_obj_get_style_prop` alone at 42.7%. The cost is *building the tree*,
 * not deciding what to build, so the win is not doing it.
 *
 * The mechanism, and why it is this one. A second traversal that mirrored
 * build()'s structure would be a second function that has to agree with the
 * first forever, and build() does not emit one widget per node - a button is
 * a button wrapping a label. Two walks that must agree is a bug this project
 * already has a name for. So build() RECORDS, as a side effect of building,
 * every place it resolved a value out of the state: the widget, what it set,
 * and the document node that carries the binding. A later render with the
 * same document text re-resolves that flat list against the new state, and
 * calls only the setters whose values moved.
 *
 * It cannot drift from build(), because build() is what populates it.
 *
 * Two kinds of entry, and the difference is the whole safety story:
 *
 *   a VALUE entry can be patched - a label's text, a bar's reading, a
 *     disabled state. The tree is the same shape either way.
 *   a COND entry cannot. A `hidden` binding, a conditional style, an `each`
 *     array: a different answer means a different tree. Every one of these is
 *     re-resolved first, and if any of them moved, nothing is touched and the
 *     caller takes the full rebuild, unchanged.
 *
 * And some builds record nothing patchable at all - `lumip_off()` - because
 * something in them cannot be reasoned about this cheaply: an `each` (whose
 * items are realised lazily by lumilang_virt_*, outside build()), a document
 * with layers, a verb bound out of the state (the string the widget holds
 * points into a state this path would free), or more bindings than the table
 * holds. Those documents keep the behaviour they had.
 *
 * A missed fast path costs some instructions. A wrong one puts a stale screen
 * in front of a person. Everything above is written the first way round.
 *
 * @req DEV-3 - "updating a subject redraws only the widgets bound to it".
 * That line was accepted on ui-client/, the reference firmware, and was not
 * true of this renderer: until this existed, panel/ answered every named-state
 * change by rebuilding the document. This is where it becomes true here, for
 * the structure-stable case, and says out loud where it is still not.
 */

/* A bound on bound *properties*, not on nodes, and it is sized to what the
 * documents in this tree actually ask for rather than to a round number.
 * Counted over every `*.lumi.json` here and every screen the panel builds
 * for itself: the widest is a remote's key pad at 21 (12 bound texts and 9
 * bound `hidden`), the panel's own screens peak at 5, a clock is 6 and a
 * keypad is 1. Thirty-two is half as much again as the widest, and the cost
 * of being wrong about that is a screen that rebuilds the way it always did.
 *
 * The cost of being right is 32 x sizeof(lumip_entry_t) of **static internal
 * DRAM**, always resident: 12 bytes an entry on the target's 32-bit
 * pointers, so 384 bytes. It is deliberately not the heap and not the LVGL
 * pool - a render must not be able to fail for want of this, and the pool is
 * the scarcest thing on the board (`CLAUDE.md`, "Internal RAM is scarce").
 * ~/research/lumilang-fastpath.md carries the link-time measurement.
 *
 * Overflowing is a FALLBACK, never a truncation: lumip_add() turns the whole
 * build's recording off rather than recording a prefix of it, because a
 * table that held some of a screen's bindings and not the rest would patch
 * some widgets and leave others stale, which is the one outcome this whole
 * path is written to avoid. */
#define LUMILANG_FAST_ENTRIES 32

typedef enum {
    LUMIP_TEXT = 1,    /* a label's own text                                    */
    LUMIP_TEXT_SUB,    /* the label build() makes for an arc's or button's text */
    LUMIP_VALUE_ARC, LUMIP_VALUE_BAR, LUMIP_VALUE_SLIDER, LUMIP_VALUE_TOGGLE,
    LUMIP_DISABLED,    /* LV_STATE_DISABLED                                     */
    LUMIP_COND,        /* structural: this must resolve the same way again      */
} lumip_kind_t;

/* `spec` is a HANDLE into the retained document, and it is eight bytes.
 *
 * This used to be a `const cJSON *` and this comment used to be twenty-five
 * lines explaining what would have to happen before the parsed document could
 * be freed - the entries had to become self-contained, at about +500 bytes of
 * static DRAM for the resolved keys. That whole argument is gone rather than
 * satisfied: `spec` is now a `uint16_t` index, the entry is 8 bytes instead
 * of 12 on the target's 32-bit pointers, and the table is 256 bytes instead
 * of 384. **-128 bytes, not +500.** #183's `P()` memo took the same
 * pointer-to-index change in the same commit, which is what that comment
 * asked for when it said the two had to be retired together.
 *
 * A bare index and not an `lumiv_t`, and the reason is a property of what gets
 * recorded rather than a saving: `state_binding()` is true only of a
 * `{"$": ...}` object IN THE DOCUMENT, so every entry here indexes the one
 * retained document. `fast_patch()` walks these handles against a freshly
 * parsed STATE - `ctx_t c = { .doc = s_doc_owned, .state = st }` - and the
 * two never mix, because `bound()` returns the state's own handle and the
 * caller reads it through the `lumiv_t` that carries the state's node array.
 * Which document `spec` indexes is checked before any of this runs: the fast
 * path requires `doc_same` (the document text is byte-identical) and
 * `s_lumip_valid` (this table describes the screen on the glass). @req DEV-3 */
typedef struct {
    lv_obj_t    *obj;    /* NULL for a COND on a node that was not built */
    uint16_t     spec;   /* the binding, in the retained document        */
    uint8_t      kind;
    bool         was;    /* LUMIP_COND: how it resolved when it was built   */
} lumip_entry_t;

static lumip_entry_t s_fp[LUMILANG_FAST_ENTRIES];
static int  s_n_fp;
static bool s_lumip_broken;   /* this build holds something not patchable  */
static bool s_lumip_valid;    /* the table describes the screen on the glass */

/* Whether `v` is a binding that reads the *state*, rather than a literal or a
 * `.item` binding (which reads an `each` scope, and an `each` takes the whole
 * document off this path anyway). This is the one predicate that decides
 * whether a resolution is worth recording, and it is deliberately the same
 * question bound() asks. */
static bool state_binding(lumiv_t v)
{
    if (!lumiv_is_obj(v)) return false;
    lumiv_t k = lumiv_get(v, LUMIK__);
    unsigned len = 0;
    const char *p = lumiv_span(k, &len);
    return lumiv_is_str(k) && len > 0 && p[0] != '.';
}

/* This build cannot be patched. Not a warning: for a document with a list or
 * a layer it is the normal and correct answer, on every render. */
static void lumip_off(void)
{
    s_lumip_broken = true;
}

static void lumip_add(ctx_t *c, lv_obj_t *o, lumiv_t spec, lumip_kind_t kind, bool was)
{
    if (!c->record || s_lumip_broken) return;
    if (s_n_fp >= LUMILANG_FAST_ENTRIES) {
        ESP_LOGD(TAG, "more than %d bound properties: this document rebuilds",
                 LUMILANG_FAST_ENTRIES);
        lumip_off();
        return;
    }
    s_fp[s_n_fp].obj = o;
    s_fp[s_n_fp].spec = spec.h;
    s_fp[s_n_fp].kind = (uint8_t) kind;
    s_fp[s_n_fp].was = was;
    s_n_fp++;
}

/* ------------------------------------------------------------- sizing ----- */

/* "fill" -> take the space, "hug" -> fit the content, N -> pixels, "N%". */
/* "rect" until told otherwise. See lumilang.h for why a shape cannot be derived
 * from a resolution and therefore has to be told. */
static char s_shape[8] = "rect";

void lumilang_set_shape(const char *shape)
{
    if (shape && (!strcmp(shape, "rect") || !strcmp(shape, "round"))) {
        snprintf(s_shape, sizeof(s_shape), "%s", shape);
    }
}

const char *lumilang_shape(void)
{
    return s_shape;
}

/* 150 dpi until told otherwise - mid-range for the rectangular boards here.
 * See lumilang.h for why this is a stated default rather than a silent one. */
static int s_dpi = 150;

void lumilang_set_dpi(int dpi)
{
    /* A density outside this range is a measurement gone wrong rather than an
     * unusual panel: 60 dpi is a television and 700 is a phone nobody is
     * touching at arm's length. Refusing keeps one bad board file from
     * shrinking every target on the panel. */
    if (dpi >= 60 && dpi <= 700) {
        s_dpi = dpi;
    }
}

int lumilang_dpi(void)
{
    return s_dpi;
}

/* Millimetres to device pixels, rounded *up*, and this is the third answer
 * to the same question rather than a tidy-up.
 *
 * Truncation was wrong: 7 mm at 167 dpi is 46.02 px, and cutting it to 46
 * would have shaved a pixel off every target. Rounding to nearest fixed that
 * case and left the one next to it - 7 mm at 165 dpi is 45.47 px, rounds to
 * 45, and 45 px at 165 dpi is 6.93 mm. A document that asked for the floor
 * came out under the floor, on a board this project owns, and uicheck.py
 * rounded the same way so it agreed. Two halves of the same guide, wrong in
 * the same direction, is worse than either being wrong alone: it produces a
 * green run on a screen that does not meet its own rule.
 *
 * A minimum rounds up. The tolerance is what keeps that from being silly:
 * 7 mm at 167 dpi is 46.02 px and demanding 47 would call a twentieth of a
 * pixel a violation, so anything within 0.05 px of the integer below is that
 * integer. With it, this reproduces every figure in TOUCH.md rule 1's table
 * exactly - 46, 45->46, 37, 73, 127 - and rounds up in the one case where the
 * old arithmetic went under.
 *
 * uicheck.py's Panel.px does the same thing with the same tolerance and says
 * so, and lumilang/test_uicheck.py checks it against that table. The two agreeing
 * is now a decision with a test behind it rather than a coincidence.
 */
/* One rounding rule, shared with uicheck.py's Panel.mm: up, past a 5% slack,
 * so a 7 mm floor is never 6.9 mm after the trip through a framebuffer.
 * @req UI-7 */
static int32_t mm_to_px(double mm)
{
    double px = mm * s_dpi / 25.4;
    int32_t down = (int32_t) px;
    return (px - down <= 0.05) ? down : down + 1;
}

/* The number in front of an `mm` suffix. The parser has already established
 * the shape - `LUMIVV_MM` means the span matched `[0-9]+(\.[0-9]+)?mm`, from the
 * schema's own regex - so this reads digits and cannot fail, and it does not
 * need strtod() on a span that is not NUL-terminated. */
static double mm_of(lumiv_t v)
{
    unsigned len = 0, i = 0;
    const char *p = lumiv_span(v, &len);
    double whole = 0, frac = 0, scale = 1;
    if (!p) return 0;
    for (; i < len && p[i] >= '0' && p[i] <= '9'; i++)
        whole = whole * 10 + (p[i] - '0');
    if (i < len && p[i] == '.') {
        for (i++; i < len && p[i] >= '0' && p[i] <= '9'; i++) {
            frac = frac * 10 + (p[i] - '0');
            scale *= 10;
        }
    }
    return whole + frac / scale;
}

/* Two return domains, and they are two functions now. That is issue #65.
 *
 * `size_of()` returns an LVGL *coordinate*, not a pixel count:
 * `lv_pct(50)` is `50 | (1 << LV_COORD_TYPE_SHIFT)` and
 * LV_COORD_TYPE_SHIFT is 29, so `size_of("50%")` is 536,870,962. LVGL
 * decodes those bits for width, height, x/y, translate, min/max width and
 * height, and pivot - and nowhere else. So the eleven call sites this one
 * function had split into six that decode the bits and five that take the
 * result as a raw `int32_t`: `border_w`, `radius`, a style's `pad`, a node's
 * `gap` and a node's `pad`. Those five turned `"50%"` into a half-billion
 * pixel inset, silently and with nothing in the report.
 *
 * The schema has always separated them - `pad` and `gap` are `$defs/length`
 * (an integer 0..4096 or "Nmm"), only `w`/`h` are `$defs/size`, which is the
 * one domain that admits `%` - and `lumilangcheck` has always refused
 * `{"pad": "50%"}`. What was missing was the renderer refusing it too. Typed
 * parsing is what supplies that, in two places rather than one:
 *
 *   1. the PARSER no longer classifies `"50%"` as a percentage under a key
 *      whose schema class does not admit one (tools/lumilanggen.py's
 *      LUMIDIM_SUFFIX gained the FC_* bit its pattern came from), so
 *      `pad: "50%"` arrives here as LUMIVV_FREE rather than LUMIVV_PCT;
 *   2. `length_of()` below admits only the value ids a length may be, and
 *      NAMES the node and the property when it refuses.
 *
 * The second is what closes #65's third ask - the renderer must not merely
 * fail to honour it, it must say so - and the first is what makes the refusal
 * come from the schema rather than from a list in this file. @req UI-7 */
static int32_t size_of(lumiv_t v, int32_t dflt)
{
    if (lumiv_type(v) == LUMIN_INT) return v.d->node[v.h].v.num;   /* px */
    if (lumiv_is_str(v)) {
        switch (lumiv_vocab(v)) {
        case LUMIVV_FILL: return lv_pct(100);
        case LUMIVV_HUG:  return LV_SIZE_CONTENT;
        case LUMIVV_PCT: {
            unsigned len = 0;
            const char *p = lumiv_span(v, &len);
            int n = 0;
            for (unsigned i = 0; i < len && p[i] >= '0' && p[i] <= '9'; i++)
                n = n * 10 + (p[i] - '0');
            return lv_pct(n);
        }
        case LUMIVV_MM:   return mm_to_px(mm_of(v));
        default: break;
        }
    }
    return dflt;
}

/* A LENGTH: pixels or millimetres, and nothing else. The five call sites
 * above whose destination is a raw int32_t take this one. @req UI-7 */
static int32_t length_of(ctx_t *c, lumiv_t v, int key, const char *what,
                         int32_t dflt)
{
    if (lumiv_type(v) == LUMIN_INT) return v.d->node[v.h].v.num;   /* px */
    if (lumiv_is_str(v)) {
        if (lumiv_vocab(v) == LUMIVV_MM) return mm_to_px(mm_of(v));
        unsigned len = 0;
        const char *p = lumiv_span(v, &len);
        /* Named, because a document that wrote it meant something by it and
         * the alternative is the half-billion-pixel inset of issue #65. */
        ESP_LOGW(TAG, "'%s' on a %s is a length - device pixels or \"Nmm\" - "
                      "and '%.*s' is neither; %d used instead",
                 lumilang_key_name(key) ? lumilang_key_name(key) : "?",
                 what, (int) len, p, (int) dflt);
        if (c && c->rep) c->rep->ignored_props++;
        return dflt;
    }
    if (lumiv_ok(v)) {
        ESP_LOGW(TAG, "'%s' on a %s is not a length; %d used instead",
                 lumilang_key_name(key) ? lumilang_key_name(key) : "?", what,
                 (int) dflt);
        if (c && c->rep) c->rep->ignored_props++;
    }
    return dflt;
}

static lv_flex_align_t flex_align(lumiv_t v, lv_flex_align_t dflt)
{
    if (!lumiv_is_str(v)) return dflt;
    switch (lumiv_vocab(v)) {
    case LUMIVV_CENTER:  return LV_FLEX_ALIGN_CENTER;
    case LUMIVV_END:     return LV_FLEX_ALIGN_END;
    case LUMIVV_BETWEEN: return LV_FLEX_ALIGN_SPACE_BETWEEN;
    default:          return LV_FLEX_ALIGN_START;
    }
}

typedef enum { FLOW_NONE, FLOW_ROW, FLOW_COL, FLOW_GRID } flow_t;

/* The bound an `each` takes when the document states none. Up here because
 * grid_row_count() below has to count the cells an `each` will fill, and it
 * has to count them exactly as build_children() will fill them. */
#define LUMILANG_EACH_DEFAULT_MAX 16

/* ----------------------------------------------------------------- grid --- */

/* @req UI-16 */
/* `cols` on a row: the document states how many columns there are, instead of
 * the count being whatever `usable width / child width` happens to come to.
 *
 * That difference is the entire feature. A wrapping keypad's column count is a
 * property of the glass: the densest screen in this tree came up three across
 * in six rows at 320x240/167dpi - `7 8 9` / `/ 4 5` / `6 * 1`, which is not a
 * keypad - six on the first line at 480x320, and four across only at the one
 * geometry somebody happened to check. Two separate fixes moved the millimetres
 * and each was correct on one panel. That a keypad is four columns is a fact
 * about the document and not about the panel, and until `cols` the language had
 * no way to say it. lumilang/SPEC.md section 3 has the worked example, where
 * naming a plugin is allowed and here it is not.
 *
 * LVGL's grid takes its track descriptors BY POINTER and does not copy them:
 * lv_obj_set_grid_dsc_array() calls lv_obj_set_style_grid_column_dsc_array(),
 * which stores the pointer in the style, and lv_grid.c dereferences it on every
 * layout pass for as long as the object lives. A descriptor on the stack, or
 * one freed with the render that built it, is a use-after-free that surfaces as
 * layout corruption several frames later in something unrelated.
 *
 * So every track array this renderer hands out is a slice of one of the two
 * tables below: `static const`, in flash, outliving every object by
 * construction. There is no lifetime to manage, no pool to account for and no
 * RAM to spend - which is a better answer than owning the arrays carefully,
 * because carefully is a thing that stops being true when somebody edits this.
 *
 * Every column is one free unit, so the content box divides evenly after the
 * gaps are taken out. That is the arithmetic `%` cannot do: SPEC.md section 3
 * records that percent is of the content box and gaps are added after it, so
 * four 25% children with any gap at all overflow their row and the fourth is
 * cut off at the edge. lv_grid.c's calc_cols() subtracts `pad_column *
 * (col_num - 1)` before it divides, which is the same thing `fill` does on a
 * row and the reason `cols` composes with the `gap` the language already has.
 *
 * GT(n) expands to n free units followed by the terminator and GC(n) to n
 * content tracks. Entry n starts at (n-1)(n+2)/2 in the flat table, which is
 * the length of entries 1..n-1 including their terminators. */

/* Twelve columns, because a thirteenth on the widest panel in lumilang/TOUCH.md
 * section 13 - 800 px at 133 dpi - is 4.6 mm before any gap, and the touch
 * floor is 7 mm (TOUCH.md rule 1). A grid wider than this cannot hold a target
 * on any panel in the fleet. */
#define LUMILANG_GRID_MAX_COLS 12
/* Sixteen rows, for the same reason at the other end: the shortest panel is
 * 240 px and gives a document 187 of them under a 53 px button bar, so sixteen
 * rows are 11 px each against a 46 px target. Deeper than this is refused
 * rather than laid out. lumilang/lumilangcheck.py carries the same number and refuses
 * the document before it ever reaches a panel. */
#define LUMILANG_GRID_MAX_ROWS 16

#define GT1  LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST
#define GT2  LV_GRID_FR(1), GT1
#define GT3  LV_GRID_FR(1), GT2
#define GT4  LV_GRID_FR(1), GT3
#define GT5  LV_GRID_FR(1), GT4
#define GT6  LV_GRID_FR(1), GT5
#define GT7  LV_GRID_FR(1), GT6
#define GT8  LV_GRID_FR(1), GT7
#define GT9  LV_GRID_FR(1), GT8
#define GT10 LV_GRID_FR(1), GT9
#define GT11 LV_GRID_FR(1), GT10
#define GT12 LV_GRID_FR(1), GT11
#define GT13 LV_GRID_FR(1), GT12
#define GT14 LV_GRID_FR(1), GT13
#define GT15 LV_GRID_FR(1), GT14
#define GT16 LV_GRID_FR(1), GT15

#define GC1  LV_GRID_CONTENT, LV_GRID_TEMPLATE_LAST
#define GC2  LV_GRID_CONTENT, GC1
#define GC3  LV_GRID_CONTENT, GC2
#define GC4  LV_GRID_CONTENT, GC3
#define GC5  LV_GRID_CONTENT, GC4
#define GC6  LV_GRID_CONTENT, GC5
#define GC7  LV_GRID_CONTENT, GC6
#define GC8  LV_GRID_CONTENT, GC7
#define GC9  LV_GRID_CONTENT, GC8
#define GC10 LV_GRID_CONTENT, GC9
#define GC11 LV_GRID_CONTENT, GC10
#define GC12 LV_GRID_CONTENT, GC11
#define GC13 LV_GRID_CONTENT, GC12
#define GC14 LV_GRID_CONTENT, GC13
#define GC15 LV_GRID_CONTENT, GC14
#define GC16 LV_GRID_CONTENT, GC15

static const int32_t GRID_FR[] = {
    GT1, GT2, GT3, GT4, GT5, GT6, GT7, GT8,
    GT9, GT10, GT11, GT12, GT13, GT14, GT15, GT16,
};
static const int32_t GRID_CONTENT_TRACKS[] = {
    GC1, GC2, GC3, GC4, GC5, GC6, GC7, GC8,
    GC9, GC10, GC11, GC12, GC13, GC14, GC15, GC16,
};
#define GRID_TRACK(tbl, n) (&(tbl)[((n) - 1) * ((n) + 2) / 2])

/* How many columns this child covers. Columns only: a row span would let a
 * child occupy cells that later children have to walk around, which turns
 * placement into a cursor with backtracking, and the failure mode of getting
 * that wrong is a key laid out somewhere nobody can see it was laid out. A
 * column span never leaves a hole a later child could have filled. */
static int grid_span_of(ctx_t *c, lumiv_t node, int cols)
{
    lumiv_t sv = P(c, node, LUMIK_SPAN);
    if (!lumiv_is_num(sv)) return 1;
    int v = lumiv_int(sv, 1);
    if (v < 1) v = 1;
    if (v > cols) v = cols;
    return v;
}

/* Place a child of `span` columns at the cursor, report the cell it landed in,
 * and advance the cursor past it.
 *
 * The one hole this can leave is deliberate and stated: a child whose span does
 * not fit what is left of the line starts the next line, and the tail of the
 * line it left stays empty. lumilangcheck.py warns when a document does that,
 * because it is nearly always a span somebody did not mean. */
static void grid_place(int *row, int *col, int span, int cols,
                       int *at_row, int *at_col)
{
    if (*col + span > cols) { (*row)++; *col = 0; }
    *at_row = *row;
    *at_col = *col;
    *col += span;
    if (*col >= cols) { *col = 0; (*row)++; }
}

/* How many rows this container's children will need. Walked before the tracks
 * are set because the row descriptor has to state a count, and counted the same
 * way build() will place them - hidden children take no cell, an `each` builds
 * its template once per item up to `max` - or the tracks and the placement
 * disagree and the last row is laid out into a track that is not there. */
static int grid_row_count(ctx_t *c, lumiv_t node, int cols)
{
    lumiv_t kids = lumiv_get(node, LUMIK_CHILDREN);
    lumiv_t each = lumiv_get(node, LUMIK_EACH);
    int row = 0, col = 0, ar, ac;

    if (lumiv_is_obj(each)) {
        lumiv_t tmpl = lumiv_is_arr(kids) ? lumiv_at(kids, 0) : lumiv_none();
        if (!lumiv_ok(tmpl)) return 1;
        lumiv_t arr = bound(c, each);
        lumiv_t mx = lumiv_get(each, LUMIK_MAX);
        int max = lumiv_is_num(mx) ? lumiv_int(mx, LUMILANG_EACH_DEFAULT_MAX)
                                : LUMILANG_EACH_DEFAULT_MAX;
        int n = lumiv_is_arr(arr) ? (int) lumiv_len(arr) : 0;
        if (n > max) n = max;
        int span = grid_span_of(c, tmpl, cols);
        for (int i = 0; i < n; i++) grid_place(&row, &col, span, cols, &ar, &ac);
    } else {
        LUMIV_FOREACH(k, kids) {
            lumiv_t hid = P(c, k, LUMIK_HIDDEN);
            if (lumiv_ok(hid) && (lumiv_is_true(hid) || truthy(c, hid))) continue;
            grid_place(&row, &col, grid_span_of(c, k, cols), cols, &ar, &ac);
        }
    }
    int rows = col ? row + 1 : row;
    return rows < 1 ? 1 : rows;
}

/* Uniform rows or content rows, decided by a property the document already
 * writes rather than by a new one.
 *
 * A grid whose height is definite - `fill`, a percentage, millimetres, pixels,
 * or the stretch a container gets on its parent's cross axis - divides that
 * height into equal rows, so a keypad that fills its panel has equal keys and
 * no dead strip under the last one. A grid that hugs has rows as tall as their
 * tallest child and is the sum of them. Nothing in between, and nothing new to
 * write: `h` already decides exactly this for a column.
 *
 * A scrolling grid takes content rows whatever its height says, and that is the
 * one place the rule is not simply `h`. A scrolling container's height is its
 * viewport and not its content, so equal rows would divide the viewport, fit it
 * exactly, and leave nothing to scroll to - `scroll` on a grid would be a
 * property that did nothing. Content rows are what makes it mean something: the
 * children state a row height, the rows are that tall, and what does not fit
 * the viewport is one drag away. That is also the only way a keypad keeps 7 mm
 * rows on a panel too short for four of them, which is the case the bench
 * actually is at 320x240 under a button bar.
 *
 * A grid never grows a row to rescue a cell whose content is too tall for it.
 * With equal rows the row cannot grow and the content is clipped, which is what
 * SPEC.md section 3 says every pinned container does with content that does not
 * fit; with content rows the row grows, the grid grows with it, and whichever
 * ancestor has a definite height clips that instead. */
static const int32_t *grid_rows_dsc(ctx_t *c, lumiv_t node, flow_t pflow, int rows)
{
    lumiv_t sc = P(c, node, LUMIK_SCROLL);
    if (lumiv_is_str(sc) && lumiv_vocab(sc) != LUMIVV_NONE)
        return GRID_TRACK(GRID_CONTENT_TRACKS, rows);

    lumiv_t h = P(c, node, LUMIK_H);
    bool hug;
    if (lumiv_is_num(h)) hug = false;
    else if (lumiv_is_str(h)) hug = lumiv_vocab(h) == LUMIVV_HUG;
    else hug = !(pflow == FLOW_ROW || pflow == FLOW_GRID);
    return GRID_TRACK(hug ? GRID_CONTENT_TRACKS : GRID_FR, rows);
}

/* Where a child sits inside its cell, on one axis.
 *
 * `between` has nothing left to do in a grid - the columns are already even,
 * which is the point of declaring them - so it is reported rather than quietly
 * read as something else. */
static lv_grid_align_t grid_align_of(ctx_t *c, lumiv_t v)
{
    switch (lumiv_is_str(v) ? lumiv_vocab(v) : (int) LUMIVV_FREE) {
    case LUMIVV_START: return LV_GRID_ALIGN_START;
    case LUMIVV_END:   return LV_GRID_ALIGN_END;
    case LUMIVV_BETWEEN:
        ESP_LOGW(TAG, "'between' on a grid: its columns are already even");
        c->rep->ignored_props++;
        break;
    default: break;
    }
    return LV_GRID_ALIGN_CENTER;
}

/* A child that says nothing about its size on an axis, or says `fill`, is
 * stretched to its cell; one that states a size keeps it and is placed inside
 * the cell. LV_GRID_ALIGN_STRETCH overwrites the item's width outright
 * (lv_grid.c, item_repos), so this is the only way a stated size survives. */
static lv_grid_align_t grid_cell_align(lumiv_t size, lv_grid_align_t stated)
{
    if (!lumiv_ok(size)) return LV_GRID_ALIGN_STRETCH;
    if (lumiv_is_str(size) && lumiv_vocab(size) == LUMIVV_FILL) return LV_GRID_ALIGN_STRETCH;
    return stated;
}

/* ---------------------------------------------------------- scrolling ----- */

/* LVGL decides a drag from a tap at a fixed 10 device pixels, and that number
 * is wrong here in both directions:
 *
 *   320x240 @ 167 dpi    10 px = 1.5 mm
 *   800x480 @ 133 dpi    10 px = 1.9 mm
 *   240x240 @ 265 dpi    10 px = 1.0 mm
 *   466x466 @ 461 dpi    10 px = 0.55 mm   <- a finger's own tremor
 *
 * On the densest panel a press that wobbles by half a millimetre becomes a
 * scroll, and LVGL suppresses the click once a scroll has started - so the
 * tap is never delivered and the button reads as dead. The threshold is
 * therefore stated in millimetres, like everything else a finger touches.
 *
 * 2 mm is chosen against its neighbours rather than in isolation. It is
 * comfortably above the wobble of a deliberate press with a wet or gloved
 * finger (rule 10), and under a third of the 7 mm floor, which matters in the
 * other direction: a threshold approaching the height of a row means half a
 * row of dead travel before anything moves, and the list feels stuck rather
 * than pinned.
 *
 * It is *not* chosen to stay clear of the system edge gesture, and the
 * comment here used to say it was. It cannot be: a gesture is claimed after
 * GEST_CLAIM_MM of inward travel, which is 4, and 2 is less than 4, so on any
 * screen with a scrolling container at the bottom the scroll wins the race and
 * the panel's only guaranteed way home is swallowed. Two numbers cannot be
 * ordered out of that; the strip has to belong to one recogniser. It belongs
 * to the gesture layer, and gest_scroll_allowed() in panel/main/gesture.c is
 * where that is decided and panel_gesture.c is where it is enforced -
 * TOUCH.md rule 20's last paragraph is the argument. @req UI-5
 */
#define SCROLL_LIMIT_MM 2.0

static void apply_scroll_threshold(void)
{
    int32_t px = mm_to_px(SCROLL_LIMIT_MM);
    if (px < 1)   px = 1;
    if (px > 255) px = 255;                 /* LVGL keeps it in a uint8_t */
    lv_indev_t *indev = NULL;
    while ((indev = lv_indev_get_next(indev)) != NULL) {
        if (lv_indev_get_type(indev) == LV_INDEV_TYPE_POINTER) {
            lv_indev_set_scroll_limit(indev, (uint8_t) px);
        }
    }
}

/* `"scroll": "y"` - the one node that may move under the finger.
 *
 * Everything else stays pinned. LVGL's default is a scrollable card and this
 * renderer takes that away from every container, deliberately: a layout that
 * can slide is a layout whose screenshot is not a fact, and a panel where any
 * container might move under a finger is one where a mis-aimed tap scrolls
 * something instead of missing visibly. Opt-in per node keeps that true
 * everywhere a document did not ask otherwise, which is everywhere written so
 * far.
 *
 * What a node gets when it does ask, and why none of it is negotiable:
 *
 * A visible affordance. The scrollbar is AUTO - in LVGL, shown whenever there
 * is something to scroll - and restyled to a width in millimetres, because
 * the stock bar is a few pixels wide and vanishes on a dense panel. There is
 * no hover here to reveal it (rule 5) and a mounted panel gives no other hint
 * that content continues; a person who cannot see that there is more does not
 * go looking for it. The bar's lane is *reserved* rather than drawn over the
 * content, so it never sits on top of a label.
 *
 * No momentum and no rubber band, both removed. The first reason is that
 * SPEC.md section 9 and TOUCH.md rule 11 require a document plus a state to
 * produce identical pixels every time: a view that keeps moving after the
 * finger has left has no settled state to screenshot, and the screenshot
 * oracle that every assertion in this tree leans on stops working. The second
 * is the hardware - some panels here are resistive, where a flick is a scrape
 * and the glide after it feels broken rather than fluid. The lists this
 * format describes are a screenful or two; nobody needs to throw one.
 *
 * No chaining. A scroll that runs out does not hand the rest of the stroke to
 * a parent. Nothing above a scrolling node scrolls, so chaining could only
 * ever move the screen itself, which is the one thing that must not move.
 */
static void apply_scroll(ctx_t *c, lv_obj_t *o, lumiv_t node)
{
    lumiv_t v = P(c, node, LUMIK_SCROLL);
    if (!lumiv_is_str(v)) return;
    lv_dir_t dir = 0;
    /* `scroll` is a closed set read by character - "x", "y", "xy" - so the
     * value id answers it outright and the two strchr()s go. */
    switch (lumiv_vocab(v)) {
    case LUMIVV_X:  dir = LV_DIR_HOR; break;
    case LUMIVV_Y:  dir = LV_DIR_VER; break;
    case LUMIVV_XY: dir = LV_DIR_HOR | LV_DIR_VER; break;
    default: break;
    }
    if (!dir) return;                       /* "none", and anything unknown */

    lv_obj_add_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(o, dir);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLL_MOMENTUM |
                          LV_OBJ_FLAG_SCROLL_ELASTIC |
                          LV_OBJ_FLAG_SCROLL_CHAIN);

    int32_t bar = mm_to_px(1.5), clear = mm_to_px(1.0);
    lv_obj_set_scrollbar_mode(o, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_style_bg_color(o, lumilang_token("muted"), LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(o, LV_OPA_70, LV_PART_SCROLLBAR);
    lv_obj_set_style_radius(o, LV_RADIUS_CIRCLE, LV_PART_SCROLLBAR);
    if (dir & LV_DIR_VER) {
        lv_obj_set_style_width(o, bar, LV_PART_SCROLLBAR);
        lv_obj_set_style_pad_right(o,
            lv_obj_get_style_pad_right(o, LV_PART_MAIN) + bar + clear,
            LV_PART_MAIN);
    }
    if (dir & LV_DIR_HOR) {
        lv_obj_set_style_height(o, bar, LV_PART_SCROLLBAR);
        lv_obj_set_style_pad_bottom(o,
            lv_obj_get_style_pad_bottom(o, LV_PART_MAIN) + bar + clear,
            LV_PART_MAIN);
    }

    /* `"snap": "child"` - the view settles on a child's leading edge, and
     * moves at most one child per stroke.
     *
     * Both halves are about the same thing as the missing momentum above: a
     * view whose rest position is a function of the stroke's speed has no
     * rest position to screenshot or to hit-test. With snapping, the set of
     * positions the view can be left in is the set of children, which is
     * finite, stated by the document, and reachable one stroke at a time.
     * SCROLL_ONE is what makes "one stroke, one page" true on a resistive
     * panel where a long scrape could otherwise skip three.
     *
     * START rather than CENTER because a paged view is a stack of pages and a
     * page starts at the top; centring the middle page of three would leave
     * half a page showing above and below it. */
    lumiv_t snap = P(c, node, LUMIK_SNAP);
    if (lumiv_is_str(snap) && lumiv_vocab(snap) == LUMIVV_CHILD) {
        if (dir & LV_DIR_VER) lv_obj_set_scroll_snap_y(o, LV_SCROLL_SNAP_START);
        if (dir & LV_DIR_HOR) lv_obj_set_scroll_snap_x(o, LV_SCROLL_SNAP_START);
        lv_obj_add_flag(o, LV_OBJ_FLAG_SCROLL_ONE);
    }

    apply_scroll_threshold();
}

static int32_t size_of(lumiv_t v, int32_t dflt);

/* --------------------------------------------------------------- styles --- */

/* A card on a panel with no tones between paper and ink.
 *
 * Depth in this design language is a tint - `surface2` on `bg` and the eye
 * reads a card. On 1-bit e-paper and on a fixed colour palette there is no
 * `surface2`: every neutral is the paper, so the fill says nothing and the
 * card disappears, which is exactly what the first mono render showed. The
 * substitute is the one thing those panels do have, a hairline, and it is put
 * on here rather than asked of every document - a document that had to know
 * which panel it was on would not be a LumiLang document. decisions.md section 7
 * calls this "elevation by outline and hairline"; this is that sentence.
 *
 * Skipped when the document set its own border, because then it has said what
 * it wants and this would be arguing with it. @req UI-11 */
static void hairline_if_no_ladder(const ctx_t *c, lv_obj_t *o, lumiv_t st,
                                  lumiv_t when, int bg_vocab)
{
    if (lumilang_theme_has_ladder()) return;
    if (bg_vocab == LUMIVV_FREE || bg_vocab == LUMIVV_HEX) return;
    if (bg_vocab == LUMIVV_BG) return;                  /* the page is not a card */
    /* A hairline round a run of text is not elevation, it is a box round some
     * text. It matters here because a button with a `text` property gets its
     * style applied twice - once to the button and once to the label lumilang.c
     * makes for it - so without this the first mono render came out with every
     * digit in its own little frame inside its own key. */
    if (lv_obj_check_type(o, &lv_label_class)) return;
    if (lumiv_ok(st) && lumiv_ok(patched_in(c, st, when, LUMIK_BORDER_W))) return;
    lv_obj_set_style_border_width(o, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(o, lumilang_token("outline"), LV_PART_MAIN);
    lv_obj_set_style_border_opa(o, LV_OPA_COVER, LV_PART_MAIN);
}

/* The paint keys a class carries, as one list, so that the writer below and
 * count_ignored_styles() cannot disagree about what a class is allowed to
 * say. lumilang/test_lumilang.py holds the two equal. @req UI-19 */
static const unsigned char STYLE_PAINT_ID[] = {
    LUMIK_BG, LUMIK_COLOR, LUMIK_BORDER, LUMIK_BORDER_W, LUMIK_RADIUS, LUMIK_PAD, LUMIK_OPA, LUMIK_FONT,
};
#define N_STYLE_PAINT (sizeof(STYLE_PAINT_ID) / sizeof(STYLE_PAINT_ID[0]))

static bool is_style_paint_key(int key)
{
    for (unsigned i = 0; i < N_STYLE_PAINT; i++)
        if (STYLE_PAINT_ID[i] == key) return true;
    return false;
}

/* One class's paint onto one object.
 *
 * Every read goes through patched(), so a class carries its own breakpoints
 * the way a node does: SPEC.md section 5's level 3 for paint as well as for
 * shape. The layout half of a class does not come through here at all - it
 * reaches the object through P(), which is what keeps a class's `w` and a
 * node's `w` written by exactly the same code as before. @req UI-19 */
static void apply_style_obj(ctx_t *c, lv_obj_t *o, lumiv_t st)
{
    lumiv_t when = lumiv_get(st, LUMIK_WHEN);
    lumiv_t v;
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_BG))) {
        lv_obj_set_style_bg_color(o, token_of(v), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(o, LV_OPA_COVER, LV_PART_MAIN);
        hairline_if_no_ladder(c, o, st, when, lumiv_vocab(v));
    }
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_COLOR)))
        lv_obj_set_style_text_color(o, token_of(v), LV_PART_MAIN);
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_BORDER)))
        lv_obj_set_style_border_color(o, token_of(v), LV_PART_MAIN);
    /* Every length in a style is a length: device pixels or millimetres, and
     * never a percentage. `radius` and `border_w` were raw pixel counts while
     * `pad` was not, which meant a card's corner was 8 px on the bench and
     * 8 px on a panel with three times the density. All three go through
     * length_of() now, which is also what refuses the percentage issue #65 is
     * about - see there. */
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_BORDER_W)))
        lv_obj_set_style_border_width(o, length_of(c, v, LUMIK_BORDER_W, "style", 0),
                                      LV_PART_MAIN);
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_RADIUS)))
        lv_obj_set_style_radius(o, length_of(c, v, LUMIK_RADIUS, "style", 0),
                                LV_PART_MAIN);
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_PAD)))
        lv_obj_set_style_pad_all(o, length_of(c, v, LUMIK_PAD, "style", 0),
                                 LV_PART_MAIN);
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_OPA)))
        lv_obj_set_style_opa(o, (lv_opa_t) lumiv_int(v, 0), LV_PART_MAIN);
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_FONT))) {
        const lv_font_t *f = font_role_v(scaled_role_v(lumiv_vocab(v)));
        if (f) lv_obj_set_style_text_font(o, f, LV_PART_MAIN);
    }
}

/* One entry of `s`: a style name, or a condition choosing between two.
 *
 * `{"$": "on", "eq": 1, "then": "lit", "else": "dim"}` is the whole of
 * conditional styling, and it is deliberately not more than that. The
 * alternative - a document that mutates its own styles, or a `set` action
 * that flips a class locally - would give a document a second source of
 * truth beside the state, and the same document plus the same state would no
 * longer produce the same pixels (SPEC.md section 9). A condition on the
 * state keeps the screen a pure function of its inputs; the plugin changes
 * the state and the style follows. Either branch may be absent, in which
 * case that branch applies nothing. A branch may itself be a name or an
 * array of names, so a condition can swap a whole look, not just one key. */
/* Record every conditional `s` entry this node resolves through, so that a
 * state change which would pick the other branch rebuilds rather than being
 * patched.
 *
 * Structural, not a value. Swapping `lit` for `dim` in place would mean
 * unsetting whatever the branch that is going out had set, and a style does
 * not record what it set - and since UI-19 the branch that is going out may
 * have sized the node as well as painted it, so the same argument now covers
 * geometry. A condition that resolves differently rebuilds.
 *
 * It walks the `s` list rather than living inside flatten_ref() because
 * flatten_ref() runs under a memo that a build evicts and refills - a parent,
 * then its children, then the parent again - and recording there would enter
 * one condition several times into a table sized to the document's real
 * bindings. This runs once per built object, which is where the recording
 * was before an `s` list was resolved in one place. @req UI-8 @req DEV-3 */
static void record_cond_refs(ctx_t *c, lv_obj_t *o, lumiv_t ref, int depth)
{
    if (!lumiv_ok(ref) || depth > LUMILANG_NODE_CLASSES) return;
    if (lumiv_is_arr(ref)) {
        LUMIV_FOREACH(r, ref) record_cond_refs(c, o, r, depth + 1);
    } else if (lumiv_is_obj(ref) && lumiv_ok(lumiv_get(ref, LUMIK__))) {
        bool on = truthy(c, ref);
        if (state_binding(ref)) lumip_add(c, o, ref, LUMIP_COND, on);
        record_cond_refs(c, o, lumiv_get(ref, on ? LUMIK_THEN : LUMIK_ELSE), depth + 1);
    }
}

/* @req UI-8 @req UI-19
 *
 * The list this paints from is the list P() sizes from - resolve_node_classes()
 * resolves the three shapes of `s` once and both halves read the result, in
 * application order here so that the last class named is the one whose paint
 * survives, and in reverse there so that the same class wins a property. */
static void apply_styles(ctx_t *c, lv_obj_t *o, lumiv_t node)
{
    if (!lumiv_ok(c->styles)) return;
    resolve_node_classes(c, node);
    record_cond_refs(c, o, N(c, c->cls_ref), 0);
    for (int i = 0; i < c->n_cls; i++) apply_style_obj(c, o, N(c, c->cls[i]));
}

/* What a `styles` map says that this renderer will not do.
 *
 * SPEC.md section 10 has promised since it was written that a document is
 * told what the device dropped, and until now this was the one place nothing
 * did: apply_style_obj() read eight keys and anything else fell off the end
 * without a log line, without a count, and without the schema being the only
 * thing standing between a typo and a screen that silently ignores it. A
 * document that hoists `w` into a class against a renderer too old to read it
 * is exactly that case, and it is the case this whole change creates.
 *
 * Once per render over the map, not once per reference: a class named by
 * forty nodes says the same wrong thing once. @req UI-19 */
static void count_ignored_style_body(ctx_t *c, lumiv_t body, const char *name,
                                     int namelen, bool in_when, bool active,
                                     uint32_t *mask)
{
    LUMIV_FOREACH(v, body) {
        int key = lumiv_key(v);
        if (key == LUMIK_NONE) continue;
        if (key == LUMIK_WHEN) {
            /* A `when` inside a `when` is the only thing a class cannot
             * nest, and saying so by name beats reporting its contents as
             * eighteen unknown keys. */
            if (in_when) {
                c->rep->ignored_props++;
                ESP_LOGW(TAG, "style '%.*s': a `when` inside a `when` is not read here",
                         namelen, name);
                continue;
            }
            LUMIV_FOREACH(patch, v) {
                if (!lumiv_is_obj(patch)) continue;
                /* Which size class this patch is for decides only whether its
                 * keys enter the mask; whether they are READ by this
                 * renderer at all does not depend on the panel. */
                int pk = lumiv_key(patch);
                bool on = false;
                if (pk >= LUMIK_CLASS_FIRST && pk < LUMIK_CLASS_FIRST + N_CLASSES)
                    on = c->active[pk - LUMIK_CLASS_FIRST];
                count_ignored_style_body(c, patch, name, namelen, true, on, mask);
            }
            continue;
        }
        int idx = class_key_index(key);
        bool known = idx >= 0;
        if (known) {
            /* The same classification the mask wants, so it is made once. A
             * key inside an INACTIVE `when` is counted as read - the document
             * is not wrong, this panel is simply not in that size class - but
             * it must not enter the mask, which has to describe what the walk
             * under P() would actually find. */
            if (mask && !(in_when && !active)) *mask |= 1u << idx;
        } else {
            known = is_style_paint_key(key);
        }
        if (!known) {
            unsigned klen = 0;
            const char *ks = luminode_key_span(v.d, v.h, &klen);
            c->rep->ignored_props++;
            ESP_LOGW(TAG, "'%.*s' in style '%.*s' is not read here",
                     (int) klen, ks ? ks : "", namelen, name);
        }
    }
}

/* One pass over the document's `styles` map: what it says that this renderer
 * will not read, and - for the keys it will - which of the eighteen layout
 * keys each class states. The two questions ask the same thing of the same
 * key, so they are asked together and the answer is kept for the render.
 * @req UI-19 @req CAP-3 */
static void count_ignored_styles(ctx_t *c, lumiv_t styles)
{
    LUMIV_FOREACH(st, styles) {
        if (!lumiv_is_obj(st)) continue;
        uint32_t m = 0;
        unsigned nlen = 0;
        const char *nm = luminode_key_span(st.d, st.h, &nlen);
        count_ignored_style_body(c, st, nm ? nm : "?", nm ? (int) nlen : 1,
                                 false, true, &m);
        if (c->n_masks < LUMILANG_STYLE_MASKS) {
            c->masks[c->n_masks].of = st.h;
            c->masks[c->n_masks].keys = m;
            c->n_masks++;
        }
    }
}

/* --------------------------------------------------------------- actions -- */

/* Whoever wants to hear about emits. NULL in lumilang-render/, where the harness
 * reads @@FEV off the console and nothing else needs to know. */
static lumilang_emit_cb_t s_emit_cb;

void lumilang_set_emit_cb(lumilang_emit_cb_t cb)
{
    s_emit_cb = cb;
}

/* Two callbacks with one body, and the split is not cosmetic: LVGL publishes
 * no getter for an event descriptor's filter, so the only way a reader can
 * tell a tap verb from a value-change verb is which function is registered.
 * lumilang_node_verbs() below is that reader. */
static void on_tap(lv_event_t *e)
{
    const char *emit = lv_event_get_user_data(e);
    lv_obj_t *obj = lv_event_get_target_obj(e);
    const char *id = (const char *) lv_obj_get_user_data(obj);
    printf("@@FEV {\"verb\":\"%s\",\"from\":\"%s\"}\n", emit ? emit : "?", id ? id : "");
    fflush(stdout);
    if (s_emit_cb) {
        s_emit_cb(emit ? emit : "", id ? id : "");
    }
}

static void on_change(lv_event_t *e)
{
    on_tap(e);
}

/* `on.hold`: LVGL's long press, which it recognises after 400 ms of a press
 * that has not moved past the scroll threshold. A third function for the
 * same reason there are two above - it is how lumilang_node_hold_verb() reads
 * the verb back for the tree dump. A hold is delivered once; LVGL's repeat
 * event is not registered because a document has no way to say how often it
 * wants to be told, and an unasked-for stream of emits is not a feature. */
static void on_hold(lv_event_t *e)
{
    on_tap(e);
}

const char *lumilang_node_hold_verb(lv_obj_t *obj)
{
    if (!obj) return NULL;
    uint32_t n = lv_obj_get_event_count(obj);
    for (uint32_t i = 0; i < n; i++) {
        lv_event_dsc_t *d = lv_obj_get_event_dsc(obj, i);
        if (d && lv_event_dsc_get_cb(d) == on_hold) {
            return (const char *) lv_event_dsc_get_user_data(d);
        }
    }
    return NULL;
}

/* The carrier for a node's `note`. It does nothing and is never expected to
 * run for any reason but the object going away; what it is for is being a
 * distinct function pointer with a string attached, which is the same trick
 * on_tap/on_change play above and is documented there. DELETE is the filter
 * because it is the one event every object gets exactly once and no document
 * can ask for, so nothing else is ever competing to be found here. */
static void note_carrier(lv_event_t *e)
{
    (void) e;
}

const char *lumilang_node_note(lv_obj_t *obj)
{
    if (!obj) return NULL;
    uint32_t n = lv_obj_get_event_count(obj);
    for (uint32_t i = 0; i < n; i++) {
        lv_event_dsc_t *d = lv_obj_get_event_dsc(obj, i);
        if (d && lv_event_dsc_get_cb(d) == note_carrier) {
            return (const char *) lv_event_dsc_get_user_data(d);
        }
    }
    return NULL;
}

void lumilang_node_verbs(lv_obj_t *obj, const char **tap, const char **change)
{
    if (tap) *tap = NULL;
    if (change) *change = NULL;
    if (!obj) return;
    uint32_t n = lv_obj_get_event_count(obj);
    for (uint32_t i = 0; i < n; i++) {
        lv_event_dsc_t *d = lv_obj_get_event_dsc(obj, i);
        if (!d) continue;
        lv_event_cb_t cb = lv_event_dsc_get_cb(d);
        const char *verb = (const char *) lv_event_dsc_get_user_data(d);
        if (cb == on_tap && tap) *tap = verb;
        else if (cb == on_change && change) *change = verb;
    }
}

/* ----------------------------------------------------------------- build -- */

/* ------------------------------------------------- one refresh per object --
 *
 * `lv_obj_set_style_*()` is a setter that is also a notification.  Each one
 * ends in `lv_obj_refresh_style(obj, selector, prop)`, which invalidates the
 * object twice, sends `LV_EVENT_STYLE_CHANGED`, marks the object's and its
 * parent's layout dirty, recomputes the cached layer type and the extended
 * draw area, and walks the whole subtree telling the children.  build() writes
 * about twenty local style properties per node - 761 of them for a 39-object
 * keypad - and during a build every one of those notifications is thrown away
 * by the next one, on a screen that is not even loaded yet.
 *
 * LVGL solves exactly this problem in its own constructor path
 * (`lv_obj_class_init_obj()`, lv_obj_class.c): disable refreshing, write, and
 * refresh once when the object is finished.  This is that, moved out one
 * level - across a whole build instead of across one constructor - and the
 * measurements are in ~/research/lumilang-style-batch.md.
 *
 * Three things about LVGL 9.4's mechanism decide the shape of the code below,
 * and all three are read out of the pinned source rather than assumed:
 *
 * 1. `lv_obj_enable_style_refresh()` writes ONE GLOBAL BOOL - `style_refr` is
 *    `LV_GLOBAL_DEFAULT()->style_refresh` (lv_obj_style.c:22).  It is not per
 *    display and not per object, and LVGL offers no getter, so this file has
 *    to carry its own idea of whether it is inside a batch: s_batch_depth.
 *
 * 2. LVGL RE-ENABLES IT UNCONDITIONALLY, in two places: at the end of
 *    `lv_obj_class_init_obj()` (every object creation) and at the end of
 *    `lv_obj_destructor()` (every object deletion).  Those two are the
 *    complete list in 9.4.  So a batch has to be re-armed after every create
 *    and every delete inside it - which is what batch_rearm() is for, and why
 *    forgetting one is a performance bug rather than a correctness bug.
 *
 * 3. ONE REFRESH AT THE TOP IS NOT ENOUGH.  `lv_obj_refresh_style(scr,
 *    LV_PART_ANY, LV_STYLE_PROP_ANY)` does recurse into the children - but
 *    `refresh_children_style()` (lv_obj_style.c) only invalidates them and
 *    sends them `LV_EVENT_STYLE_CHANGED`.  It does NOT call
 *    `lv_obj_refresh_ext_draw_size()` or `lv_obj_update_layer_type()` on a
 *    descendant, and those two are the state a tree dump cannot see.  So the
 *    refresh is done PER OBJECT - the same call LVGL makes per object, just
 *    after this file's writes instead of after the constructor's.  That is 39
 *    refreshes for the keypad in place of 761, not 1 in place of 761, and it
 *    costs about 3% of a render (~/research/lumilang-style-batch.md §2).
 *
 *    Be honest about what that 3% currently buys, because the first version
 *    of this comment was not: NOTHING IN THIS TREE CAN OBSERVE THE
 *    DIFFERENCE.  A control arm with batch_finish() reduced to a no-op draws
 *    131 of 131 framebuffers byte-identically to main, over every document in
 *    the tree at three geometries.  The extended draw size is refreshed by
 *    the layout pass anyway (lv_obj_pos.c:220), and the layer type cannot go
 *    stale because calculate_layer_type() (lv_obj_style.c:1047) keys off
 *    transforms, `opa_layered`, `bitmap_mask_src` and `blend_mode` - and this
 *    file writes none of them; a document's `opa` is LV_STYLE_OPA, which is
 *    not in that list.  The per-object refresh is kept as the shape that
 *    stays correct when one of those properties IS written, not as a bug it
 *    has been shown to prevent.  ~/research/lumilang-style-batch.md §3.
 *
 * The rule the rest of the file has to keep: a batch is a span of style
 * WRITES with no geometry READ inside it.  Anything that reads computed
 * geometry mid-build - virt_measure(), virt_resync() - ends its batch first,
 * which is why batch_end() re-enables and refreshes even when it is nested
 * inside an outer batch, and re-suppresses afterwards. */

static int s_batch_depth;

/* Put the suppression back after an LVGL call that lifted it. Cheap enough
 * (one global store) to be unconditional, but the guard keeps it a no-op
 * outside a batch, where LVGL's own state is the one that must win. */
static inline lv_obj_t *batch_rearm(lv_obj_t *o)
{
    if (s_batch_depth) lv_obj_enable_style_refresh(false);
    return o;
}

static void batch_begin(void)
{
    s_batch_depth++;
    lv_obj_enable_style_refresh(false);
}

/* The one refresh an object gets, standing in for every notification
 * suppressed while this file was writing that object's styles. It is the
 * same call lv_obj_class_init_obj() makes; the only thing that has moved is
 * WHEN - after lumilang's writes instead of after the constructor's.
 *
 * Where it is called from matters as much as that it is called. build() calls
 * it at the point where a node's own styling is complete and BEFORE
 * build_children() has made any children, which is also where LVGL calls it.
 * `lv_obj_refresh_style(o, LV_PART_ANY, LV_STYLE_PROP_ANY)` ends in
 * refresh_children_style(), a walk of the whole subtree; done from every
 * ancestor of a finished tree that walk runs once per level and re-measures
 * every label under it each time, which measured 8.4% of a keypad render for
 * nothing. Done before the children exist it is free, and each child pays its
 * own when its turn comes. So the invariant build() has to keep is: a node's
 * style writes all happen before its children are built. They do today - the
 * last write to `o` is apply_motion()'s, and build_children() is the line
 * after this call. */
static void batch_finish(lv_obj_t *o)
{
    if (!o) return;
    lv_obj_enable_style_refresh(true);
    lv_obj_refresh_style(o, LV_PART_ANY, LV_STYLE_PROP_ANY);
    batch_rearm(NULL);
}

/* Close a batch: put the switch back the way the enclosing scope had it.
 *
 * There is deliberately no sweep of the built tree here, and the reason is
 * worth stating because a sweep looks like cheap insurance and is not. The
 * only sweep the public API offers is
 * `lv_obj_refresh_style(root, LV_PART_ANY, LV_STYLE_PROP_ANY)`, and what it
 * does to a DESCENDANT is invalidate it and send it LV_EVENT_STYLE_CHANGED -
 * not lv_obj_refresh_ext_draw_size(), not lv_obj_update_layer_type(). Those
 * two are exactly the state that goes wrong when a batch_finish() is missed,
 * so a sweep would cost a walk of the whole tree per render and would not
 * rescue the one failure it appears to insure against.
 *
 * What catches a missed batch_finish() today is lvmock's refresh account in
 * panel/test/test_lumilang_algo.c, and only that. A pixel comparison does not:
 * an arm that never refreshes at all draws this tree's documents identically
 * (~/research/lumilang-style-batch.md §3). Anything that makes the layer type
 * reachable - writing `opa_layered`, a `blend_mode` or a transform - has to
 * bring its own pixel test with it, because none of the existing ones would
 * go red.
 *
 * Nesting: the depth counter is what stops an inner batch from un-suppressing
 * an outer one. An inner batch exists so that something can read geometry out
 * of what it just built (virt_measure), and its objects have each been
 * finished by then, so re-enabling here is all that is owed. */
static void batch_end(void)
{
    if (s_batch_depth > 0) s_batch_depth--;
    lv_obj_enable_style_refresh(true);
    batch_rearm(NULL);
}

static lv_obj_t *build(ctx_t *c, lv_obj_t *parent, lumiv_t node, flow_t pflow);

/* ------------------------------------------------------- names that stay -- */

/* The three strings a widget keeps a bare `const char *` to, and where they
 * live now.
 *
 * A node's `id` goes to `lv_obj_set_user_data()` and is read back by
 * `lumilang_dump.c`, `ctrl_channel.c`, `plugin/host/os/host_scenario.c` and by
 * `collect_scroll()` here; a `note` and an `emit` verb are hung on an event
 * callback the same way. All three outlive the build.
 *
 * With cJSON they were pointers into the parsed document, because cJSON owned
 * a NUL-terminated copy of every string in it. An luminode string is a span into
 * the document TEXT and is not NUL-terminated, so those three - and only
 * those three - are copied out.
 *
 * Not by punching a NUL over each closing quote, which costs nothing and
 * breaks both readers of the retained text: `same_txt()`'s byte comparison
 * (#190) and DEV-9's restore, which re-parses `s_doc_txt` and would meet a
 * truncated document. Not into a static pool either, because `.bss` is the
 * scarce thing on this board and this is not a fixed cost.
 *
 * One heap block per parsed document instead, sized EXACTLY by a walk of the
 * node array before anything is built, and freed with the document it belongs
 * to. The widest document in this tree needs 851 bytes; a screen's is a few
 * hundred, against the 5-25 KB the cJSON tree held. There is no bound to
 * overflow: the arena is as big as the document's names and cannot be asked
 * for more than it was sized for. */
typedef struct names_s { char *buf; size_t cap, at; } names_t;

/* The ARENA ITSELF is on the heap, not inside parsed_t, and that is a
 * correctness requirement rather than a style choice.
 *
 * `lumilang_virt_state_t` keeps a pointer to it for the life of the container -
 * `virt_build_item()` re-enters build() on every scroll, long after
 * lumilang_render() has returned - and parsed_t is a STACK LOCAL of
 * lumilang_render(). A pointer into it is dangling the moment that function
 * returns, and the first scroll then writes a decoded name through a garbage
 * `buf` and `at`: an arbitrary heap write, which lands in the LVGL pool and
 * surfaces as a segfault inside lv_obj_get_parent() several frames later.
 * Measured, on a 40-row list scrolled to 800 px, before this was a pointer.
 *
 * Everything else a virtualised container keeps is already stable for the
 * same reason - `doc`, `state` and `arr` hold pointers to heap luminode_doc_t
 * whose VALUE moves to a static on adoption but does not change. This was the
 * one field that pointed INTO the transient struct rather than at something
 * it owned. */
static size_t names_needed(const luminode_doc_t *d)
{
    size_t n = 0;
    for (uint16_t h = 1; h < d->n; h++) {
        const luminode_t *v = &d->node[h];
        if (v->type != LUMIN_STRING) continue;
        if (v->key == LUMIK_ID || v->key == LUMIK_NOTE || v->key == LUMIK_EMIT)
            n += (size_t) v->v.span.len + 1;
    }
    return n;
}

static void names_free(names_t **n)
{
    if (!*n) return;
    free((*n)->buf);
    free(*n);
    *n = NULL;
}

/* NULL when the document names nothing, and when there is no room - both of
 * which name_of() answers with NULL, which every caller already handles. */
static names_t *names_new(size_t cap)
{
    names_t *n;
    if (cap == 0) return NULL;
    n = calloc(1, sizeof *n);
    if (!n) return NULL;
    n->buf = malloc(cap);
    if (!n->buf) { free(n); return NULL; }
    n->cap = cap;
    return n;
}

/* `v` as a C string that outlives the build, or NULL.
 *
 * A NAME ALREADY IN THE ARENA IS RETURNED RATHER THAN COPIED AGAIN, and that
 * is not a saving - it is what makes the sizing correct. The arena is sized by
 * ONE walk of the node array, and `build()` is not called once per node:
 * `virt_build_item()` re-enters it over the same `each` template on every
 * window move, for the screen's life (inventory section 7.1). A template
 * carrying a `note` or a literal `emit` asks for the same bytes again on every
 * scroll, and without this it exhausts the arena on the second item - which
 * reads as a tap handler and an exemption that were simply absent. Measured
 * against `main` on a 40-row list: six rows with no verb and no note against
 * six with both.
 *
 * THE LOOKUP IS BEFORE THE COPY, not after, and that is the whole of the fix:
 * a trial copy into the remaining room is what exhausts the arena, so asking
 * "is it already here" afterwards answers only while there is still room to
 * ask. An unescaped name is compared against the arena's entries directly -
 * the span is the value. An escaped one is rare (nothing in this tree has
 * one), needs decoding to compare, and so is copied first and de-duplicated
 * after; that path can still run out, and returns NULL rather than a
 * half-written name.
 *
 * A node's `id` inside an `each` does not come here at all - it is numbered
 * into s_inst_ids - which is why the shipped documents never reached this. */
static const char *name_of(ctx_t *c, lumiv_t v)
{
    if (!lumiv_is_str(v) || !c->names || !c->names->buf) return NULL;
    names_t *n = c->names;
    unsigned len = 0;
    const char *sp = lumiv_span(v, &len);
    if (!sp) return NULL;

    if (!(v.d->node[v.h].flags & LUMINODE_F_ESCAPED)) {
        for (size_t at = 0; at < n->at; at += strlen(n->buf + at) + 1) {
            size_t have = strlen(n->buf + at);
            if (have == len && !memcmp(n->buf + at, sp, len)) return n->buf + at;
        }
    }

    int w = luminode_str_copy(v.d, v.h, n->buf + n->at, n->cap - n->at);
    if (w < 0) return NULL;
    for (size_t at = 0; at < n->at; at += strlen(n->buf + at) + 1) {
        if (!strcmp(n->buf + at, n->buf + n->at)) return n->buf + at;
    }
    const char *out = n->buf + n->at;
    n->at += (size_t) w + 1;
    return out;
}

/* The verb an action emits, or NULL for an action that emits nothing here.
 *
 * `emit` is the one action kind this renderer performs. The verb may be a
 * binding - `{"emit": {"$": ".verb"}}` inside an each template is how a list
 * item says which room it is.
 *
 * `nav` is delivered as the verb `nav.<target>`: the runtime's navigation
 * stack is per app (plug.c), and which of its pages an app shows is the
 * app's state, so a nav is a request to the app and not a thing the
 * renderer can do alone. `set` is not performed at all - a document that
 * writes its own state is the second source of truth SPEC.md section 9
 * forbids - and is counted as ignored, so the report says it was asked for.
 *
 * Three verbs, three lifetimes, and the object is a parameter because of the
 * third:
 *
 *   a LITERAL `emit` is a document string, and the name arena is sized for it;
 *   a `nav` is composed here and goes in the per-render pool it always did;
 *   a BOUND `emit` resolves out of the state or out of an `each` item, and
 *     neither is a document string. It used to be a `char *` into the retained
 *     cJSON state and cost nothing; an luminode value is a span, so it has to be
 *     copied, and the copy is hung on the widget and freed with it - the same
 *     construction free_transition() and virt_free_cb() use here already.
 *     That is what makes it survive a virtualised list: virt_build_item()
 *     rebuilds an item on every window move, for the screen's life, and a
 *     per-render pool would be exhausted by scrolling. @req UI-15
 */
#define LUMILANG_NAV_VERBS 16
static char s_navs[LUMILANG_NAV_VERBS][40];
static int  s_n_navs;

static void free_verb(lv_event_t *e)
{
    free(lv_event_get_user_data(e));
}

static const char *action_verb(ctx_t *c, lv_obj_t *o, lumiv_t act)
{
    if (!lumiv_is_obj(act)) return NULL;
    lumiv_t emit = lumiv_get(act, LUMIK_EMIT);
    if (lumiv_ok(emit)) {
        /* A verb bound out of the state is read on every state change by a
         * path that adopts a new state and frees the old one, and nothing
         * here can go back and re-point the callback - so a document that
         * binds a verb keeps the full rebuild, which is what keeps the
         * callback and the state the same age. */
        if (c->record && state_binding(emit)) lumip_off();
        lumiv_t v = bound(c, emit);
        unsigned len = 0;
        const char *sp = lumiv_is_str(v) ? lumiv_span(v, &len) : NULL;
        if (sp && len) {
            if (v.d == c->doc) return name_of(c, v);   /* a document literal */
            char *own = malloc((size_t) len + 1);      /* the state, or an item */
            if (!own) return NULL;
            memcpy(own, sp, len);
            own[len] = '\0';
            if (o) lv_obj_add_event_cb(o, free_verb, LV_EVENT_DELETE, own);
            return own;
        }
        ESP_LOGW(TAG, "emit resolves to no verb");
        c->rep->ignored_props++;
        return NULL;
    }
    lumiv_t nav = lumiv_get(act, LUMIK_NAV);
    if (lumiv_is_str(nav)) {
        unsigned len = 0;
        const char *sp = lumiv_span(nav, &len);
        /* The verb string has to outlive the build; a fixed pool per render,
         * bounded and loud, like the instance ids below. */
        if (s_n_navs >= LUMILANG_NAV_VERBS) {
            ESP_LOGW(TAG, "nav: no room for '%.*s'; %d is the bound",
                     (int) len, sp, LUMILANG_NAV_VERBS);
            c->rep->ignored_props++;
            return NULL;
        }
        char *slot = s_navs[s_n_navs++];
        snprintf(slot, sizeof(s_navs[0]), "nav.%.*s", (int) len, sp);
        return slot;
    }
    if (lumiv_ok(lumiv_get(act, LUMIK_SET))) {
        ESP_LOGW(TAG, "set: a document does not write its own state; ignored");
        c->rep->ignored_props++;
    }
    return NULL;
}

/* Which node kinds read a property. A property on a kind that does not read
 * it is counted in `ignored_props` and named in the log, which is the
 * renderer's half of SPEC.md section 8: a document that says something the
 * device will not do must be told so, because the alternative was found the
 * hard way - `wrap` sat in the schema for months, no renderer ever read it,
 * and the report said nothing. lumilang/test_lumilang.py holds this table against
 * the schema in both directions. */
enum { K_BOX = 1, K_SPACER = 2, K_LABEL = 4, K_BUTTON = 8, K_ARC = 16,
       K_BAR = 32, K_SLIDER = 64, K_TOGGLE = 128, K_ANY = 255 };
#define K_VALUE (K_ARC | K_BAR | K_SLIDER | K_TOGGLE)

/* The same thirty-five entries, indexed by key id rather than searched.
 *
 * It was a table of `{const char *key, unsigned kinds}` walked for EVERY KEY
 * OF EVERY NODE purely to decide whether to warn - thirty-five entries, a
 * first-character gate and a strcmp behind it (#183 put the gate there). A
 * key id indexes straight into this, so the walk and its comparison are both
 * gone; a key the schema does not name is LUMIK_UNKNOWN, which is 1, and 1 is
 * not in the list, so it is reported exactly as it was. 75 bytes of flash.
 *
 * `cols` is a row's - a col or a box carrying it is told so by name in
 * build(), which gives a better message than this table can. `span` is a
 * child's, on any kind, and is likewise reported when its parent turns out
 * not to be a grid. */
static const unsigned char KNOWN_KINDS[LUMIK__COUNT] = {
    [LUMIK_T] = K_ANY, [LUMIK_ID] = K_ANY, [LUMIK_S] = K_ANY,
    [LUMIK_W] = K_ANY, [LUMIK_H] = K_ANY,
    [LUMIK_MIN_W] = K_ANY, [LUMIK_MIN_H] = K_ANY,
    [LUMIK_MAX_W] = K_ANY, [LUMIK_MAX_H] = K_ANY,
    [LUMIK_GROW] = K_ANY, [LUMIK_HIDDEN] = K_ANY, [LUMIK_DISABLED] = K_ANY,
    [LUMIK_ON] = K_ANY, [LUMIK_WHEN] = K_ANY, [LUMIK_NOTE] = K_ANY,
    [LUMIK_GESTURE] = K_ANY,
    [LUMIK_GAP] = K_BOX | K_BUTTON, [LUMIK_PAD] = K_BOX | K_BUTTON,
    [LUMIK_ALIGN] = K_BOX, [LUMIK_JUSTIFY] = K_BOX, [LUMIK_WRAP] = K_BOX,
    [LUMIK_COLS] = K_BOX, [LUMIK_SPAN] = K_ANY,
    [LUMIK_SCROLL] = K_BOX, [LUMIK_SNAP] = K_BOX,
    [LUMIK_CHILDREN] = K_BOX | K_BUTTON, [LUMIK_EACH] = K_BOX,
    [LUMIK_TEXT] = K_LABEL | K_BUTTON | K_ARC,
    [LUMIK_OVERFLOW] = K_LABEL, [LUMIK_LINES] = K_LABEL, [LUMIK_TEXT_ALIGN] = K_LABEL,
    [LUMIK_VALUE] = K_VALUE,
    [LUMIK_TRANSITION] = K_ANY, [LUMIK_MOTION] = K_ANY,
};

/* The widget kind a `t` names, as a value id. Ten strcmps become a switch on
 * the number the parser already resolved. */
static unsigned kind_of(int voc)
{
    switch (voc) {
    case LUMIVV_ROW: case LUMIVV_COL: case LUMIVV_BOX: return K_BOX;
    case LUMIVV_SPACER: return K_SPACER;
    case LUMIVV_LABEL:  return K_LABEL;
    case LUMIVV_BUTTON: return K_BUTTON;
    case LUMIVV_ARC:    return K_ARC;
    case LUMIVV_BAR:    return K_BAR;
    case LUMIVV_SLIDER: return K_SLIDER;
    case LUMIVV_TOGGLE: return K_TOGGLE;
    default: return 0;
    }
}

static void count_ignored(ctx_t *c, lumiv_t obj, unsigned kind, const char *t)
{
    LUMIV_FOREACH(v, obj) {
        int key = lumiv_key(v);
        if (key == LUMIK_NONE) continue;
        bool read = key > LUMIK_UNKNOWN && key < LUMIK__COUNT
                 && (KNOWN_KINDS[key] & kind) != 0;
        if (!read) {
            unsigned klen = 0;
            const char *ks = luminode_key_span(v.d, v.h, &klen);
            c->rep->ignored_props++;
            ESP_LOGW(TAG, "'%.*s' on a %s is not read here",
                     (int) klen, ks ? ks : "", t);
        }
    }
}

/* `each` (@req UI-8): the container's one child is a template, built once per item of
 * the bound array.
 *
 * The array lives in the state and the template in the document, which is
 * the split SPEC.md section 6 already makes for every other value: a list
 * that gains a room is a state update, and the document that shows rooms
 * does not change. The bound is the document's - `max` - because a budget
 * has to be checkable before anything is rendered, and a checker can only
 * count template nodes times a number the document states. Items past it
 * are dropped and counted in `truncated`, never silently: a list that shows
 * eight of nine rooms and says nothing is the widget-pool truncation this
 * file's header complains about, one layer up.
 *
 * Instance ids are the template's with `_N` appended, from a fixed pool:
 * the id has to outlive the state (it is the widget's name in the dump and
 * the `from` of every emit), and the state is freed after the build. */
#define LUMILANG_INSTANCE_IDS 64
static char s_inst_ids[LUMILANG_INSTANCE_IDS][24];
static int  s_n_inst_ids;

/* ------------------------------------------------------- virtualised each -- */
/* @req UI-15
 *
 * A container bound to a list with `each` does not build the list; it builds
 * what its viewport shows plus `margin` items either side, and rebinds that
 * window as the viewport moves. Building all N and letting most of it sit off
 * the glass was the renderer's behaviour before this existed, and it is what
 * requirements.yml UI-15 measured as unusable: a ten-room document that costs
 * 45 widgets to show four of them, refused outright past fifty rooms.
 *
 * The state a virtualised container needs outlives any one loop: the bound
 * array, the template, the styles and classes a rebuild needs to call
 * build() again, and the window last realised, so a scroll that lands where
 * it already was does nothing. It is hung on the container the same way a
 * transition descriptor is hung on a widget (see free_transition() above) -
 * allocated once, found again by the event callback that owns it, freed when
 * the widget is - because a table keyed by lv_obj_t* elsewhere would have to
 * be invalidated every time a screen was replaced, and the first thing it
 * would hold after a re-render is a pointer to a deleted widget.
 *
 * `pub` is the small, stable view lumilang_dump.c is allowed to read
 * (lumilang_node_virt(), declared in lumilang.h); everything after it is this
 * file's own bookkeeping and never crosses the header. */
typedef struct {
    lumilang_virt_t pub;

    /* Handles into the document and the state this render parsed, both of
      * which outlive the container - see lumilang_render()'s s_doc_owned /
      * s_state_owned. `styles` and `tmpl` are the DOCUMENT's; `arr` is the
      * STATE's, because an each's items are state. That difference used to be
      * invisible - four pointers of the same type - and is now in the types.
      *
      * The document must be randomly re-readable long after the build:
      * virt_build_item() re-runs the whole of build() over `tmpl` at an
      * arbitrary index at an arbitrary later time, for the screen's life
      * (inventory section 7.1). An luminode handle is exactly that, and it
      * cannot dangle the way a pointer could - a freed document is a NULL
      * `doc`, not a stale address. */
    const luminode_doc_t *doc;
    uint16_t styles;
    uint16_t tmpl;               /* the each's one template child */
    lumiv_t state;
    lumiv_t arr;                    /* the bound array, in the state */
    struct names_s *names;
    bool active[N_CLASSES];

    flow_t flow;
    bool wrap;
    bool scroll_x;                /* which axis the container scrolls on */
    int max;

    bool measured;
    bool clamped;                 /* the budgeted window was reached and the
                                    * container under-filled - reported once,
                                    * see virt_window() */
    int pitch;                    /* item extent along the scroll axis, +gap */
    int ipl;                      /* items realised per line across it */
    int total_lines;
    int total_extent;             /* the scrollable range LVGL is told the
                                    * list has - see virt_measure() on why
                                    * this is not simply the content height
                                    * when the container pages */
    int viewport;                 /* content extent along the scroll axis;
                                    * fixed once the container has a layout */
    int page_items, page_count;   /* only meaningful when pub.paged */

    lv_obj_t *holder;             /* hidden, holds the template item */
    lv_obj_t *tmpl_root;          /* the template item itself, item 0 */
    lv_obj_t *sizer;              /* invisible child at the list's true end, so
                                    * LVGL's own scroll bound is the whole list
                                    * and not just what happens to be realised */

    lumilang_report_t rep_scratch;   /* a rebuild past the first has no caller-
                                    * owned report left to add to */
} lumilang_virt_state_t;

#define LUMILANG_LAZY_MARGIN_ROWS 1

/* The realised window: the most items a virtualised container will ever hold
 * at once, whatever the length of the list behind it. @req UI-15 @req CAP-1
 *
 * This is the number cost_walk() charges an `each` instead of `each.max`, and
 * it is the number virt_resync() below refuses to exceed. Those are the same
 * call, deliberately - see the note above cost_walk() for why the bound has to
 * be declared here and enforced there rather than predicted, and why that is
 * the only shape that cannot under-estimate.
 *
 * Its two terms, in the units this file states everything a finger touches in:
 *
 *   LUMILANG_VIRT_VIEW_LINES  how many items can span a viewport. A list row is
 *      at least a touch target tall - the 7 mm floor, TOUCH.md rule 1 - and
 *      resolve_classes() already counts a panel's long side in units of that
 *      floor, its top boundary being CLASS_WIDE_MM / 7 mm = fourteen targets.
 *      So fourteen rows span any viewport the size-class ladder describes.
 *      The `+ 1` after it is the straddle: a viewport that starts mid-row
 *      touches one line more than it spans.
 *
 *   2 * margin             what virt_resync() realises either side of the
 *      viewport, from the document's own `each.margin`. Read from the
 *      document rather than assumed, because the document sets it.
 *
 * A wrapping container is not bounded here and is charged `max` as before:
 * its window is items-per-line x lines, and items-per-line is a second
 * unknown of exactly the kind this bound exists to avoid guessing at. */
#define LUMILANG_VIRT_VIEW_LINES 14

static int virt_window(int margin)
{
    if (margin < 0) margin = 0;
    return LUMILANG_VIRT_VIEW_LINES + 1 + 2 * margin;
}

#define LUMILANG_VIRT_MAX 8
static lv_obj_t          *s_virt_objs[LUMILANG_VIRT_MAX];
static lumilang_virt_state_t *s_virt_states[LUMILANG_VIRT_MAX];
static int s_n_virt;

static void virt_free_cb(lv_event_t *e)
{
    free(lv_event_get_user_data(e));
}

/* Two functions with one job each, in the on_tap/note_carrier tradition
 * above: a distinct callback pointer is how lumilang_node_virt() and
 * lumilang_node_item() find what was hung on a widget from another file. */
static void virt_scroll_cb(lv_event_t *e);

const lumilang_virt_t *lumilang_node_virt(lv_obj_t *obj)
{
    if (!obj) return NULL;
    uint32_t n = lv_obj_get_event_count(obj);
    for (uint32_t i = 0; i < n; i++) {
        lv_event_dsc_t *d = lv_obj_get_event_dsc(obj, i);
        if (d && lv_event_dsc_get_cb(d) == virt_scroll_cb) {
            lumilang_virt_state_t *vt = (lumilang_virt_state_t *) lv_event_dsc_get_user_data(d);
            return vt ? &vt->pub : NULL;
        }
    }
    return NULL;
}

lv_obj_t *lumilang_node_template(lv_obj_t *obj)
{
    if (!obj) return NULL;
    uint32_t n = lv_obj_get_event_count(obj);
    for (uint32_t i = 0; i < n; i++) {
        lv_event_dsc_t *d = lv_obj_get_event_dsc(obj, i);
        if (d && lv_event_dsc_get_cb(d) == virt_scroll_cb) {
            lumilang_virt_state_t *vt = (lumilang_virt_state_t *) lv_event_dsc_get_user_data(d);
            return vt ? vt->tmpl_root : NULL;
        }
    }
    return NULL;
}

/* A realised item root's logical index, encoded straight into the DELETE
 * callback's user data - one word, no allocation, freed with the object it
 * marks. Never on a template node: the template's item is a property of the
 * `@@TEMPLATE` block, not of any one widget in it. */
static void virt_item_cb(lv_event_t *e) { (void) e; }

static void mark_item(lv_obj_t *o, int item)
{
    lv_obj_add_event_cb(o, virt_item_cb, LV_EVENT_DELETE, (void *) (intptr_t) (item + 1));
}

int lumilang_node_item(lv_obj_t *obj)
{
    if (!obj) return -1;
    uint32_t n = lv_obj_get_event_count(obj);
    for (uint32_t i = 0; i < n; i++) {
        lv_event_dsc_t *d = lv_obj_get_event_dsc(obj, i);
        if (d && lv_event_dsc_get_cb(d) == virt_item_cb) {
            return (int) (intptr_t) lv_event_dsc_get_user_data(d) - 1;
        }
    }
    return -1;
}

/* Item `i` of `vt->arr`, built fresh under `parent`. Numbered `<id>_<i>` by
 * the same machinery build() already uses inside an each - `i` is the
 * item's logical index, never the slot - and marked with it so
 * lumilang_node_item() can read it back for the dump. */
static lv_obj_t *virt_build_item(lumilang_virt_state_t *vt, lv_obj_t *parent, int i)
{
    ctx_t c = { .doc = vt->doc, .styles = lumiv_of(vt->doc, vt->styles),
                .state = vt->state, .names = vt->names, .rep = &vt->rep_scratch };
    memcpy(c.active, vt->active, sizeof(c.active));
    c.scope = lumiv_at(vt->arr, (unsigned) i);
    c.scope_idx = i;
    lv_obj_t *root = build(&c, parent, lumiv_of(vt->doc, vt->tmpl), vt->flow);
    if (root) mark_item(root, i);
    return root;
}

/* Measured once, from a template item built at index 0 in a hidden holder
 * parented on the document's own screen - its own origin, per
 * lumilang/TREEDUMP.md, so it is byte-identical at every scroll offset. This is
 * also where the pitch comes from: a virtualised row has no size until one
 * copy of it has been laid out, so one copy is what gets laid out, off the
 * screen the person sees. */
static void virt_measure(lv_obj_t *o, lumilang_virt_state_t *vt)
{
    lv_obj_t *scr = lv_obj_get_screen(o);
    lv_obj_t *holder = lv_obj_create(scr);
    /* LV_OBJ_FLAG_USER_2: not a document node, so lumilang_dump.c's dump_obj()
     * skips it and everything under it - it is reached for the dump through
     * lumilang_node_template() instead, once, as `@@TEMPLATE`/`@@TW`. */
    lv_obj_add_flag(holder, LV_OBJ_FLAG_HIDDEN | LV_OBJ_FLAG_IGNORE_LAYOUT
                          | LV_OBJ_FLAG_USER_2);
    lv_obj_remove_flag(holder, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_pad_all(holder, 0, LV_PART_MAIN);
    lv_obj_set_style_border_width(holder, 0, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(holder, LV_OPA_TRANSP, LV_PART_MAIN);
    /* Matches the real container's inner box, so a template that reads a `%`
     * size resolves the same number a realised copy would. */
    lv_obj_set_size(holder, lv_obj_get_content_width(o), lv_obj_get_content_height(o));
    lv_obj_set_pos(holder, 0, 0);
    vt->holder = holder;

    lv_obj_t *item = NULL;
    if (lumiv_len(vt->arr) > 0) {
        ctx_t c = { .doc = vt->doc, .styles = lumiv_of(vt->doc, vt->styles),
                    .state = vt->state, .names = vt->names,
                    .rep = &vt->rep_scratch, .template_mode = true };
        memcpy(c.active, vt->active, sizeof(c.active));
        c.scope = lumiv_at(vt->arr, 0);
        c.scope_idx = 0;
        /* A batch of its own, closed before the layout below, because the
         * whole point of this function is to READ the size the template
         * came out. A style write with refreshing suppressed does not mark
         * the object's layout dirty, so laying out inside the batch would
         * measure the item at whatever size it had before this file styled
         * it - a stale pitch, which is a layout bug rather than a crash. */
        batch_begin();
        item = build(&c, holder, lumiv_of(vt->doc, vt->tmpl), vt->flow);
        batch_end();
    }
    vt->tmpl_root = item;
    lv_obj_update_layout(holder);

    int32_t item_w = item ? lv_obj_get_width(item)  : 1;
    int32_t item_h = item ? lv_obj_get_height(item) : 1;
    if (item_w < 1) item_w = 1;
    if (item_h < 1) item_h = 1;
    int32_t item_main  = (vt->flow == FLOW_ROW) ? item_w : item_h;
    int32_t item_cross = (vt->flow == FLOW_ROW) ? item_h : item_w;
    int32_t gap = lv_obj_get_style_pad_row(o, LV_PART_MAIN);

    int32_t content_main = (vt->flow == FLOW_ROW) ? lv_obj_get_content_width(o)
                                                   : lv_obj_get_content_height(o);

    lv_dir_t dir = lv_obj_get_scroll_dir(o);
    vt->scroll_x = (dir & LV_DIR_HOR) != 0 && !(dir & LV_DIR_VER);
    bool scroll_is_main = (vt->flow == FLOW_ROW) == vt->scroll_x;

    if (vt->wrap && !scroll_is_main) {
        /* A wrapping grid, paging or scrolling across the lines: as many
         * items fit on one line as the container's main axis holds, and the
         * scroll axis moves a line at a time. lumilang/fixtures/each_paged. */
        vt->ipl = (content_main + gap) / (item_main + gap);
        if (vt->ipl < 1) vt->ipl = 1;
        vt->pitch = item_cross + gap;
    } else {
        /* The ordinary case: one item per line, scrolling along the same
         * axis the items stack on. lumilang/fixtures/each. */
        vt->ipl = 1;
        vt->pitch = item_main + gap;
    }
    if (vt->pitch < 1) vt->pitch = 1;

    vt->pub.items = (int) lumiv_len(vt->arr);
    if (vt->pub.items > vt->max) vt->pub.items = vt->max;
    vt->total_lines = vt->pub.items > 0
        ? (vt->pub.items + vt->ipl - 1) / vt->ipl : 0;
    vt->viewport = vt->scroll_x ? lv_obj_get_content_width(o)
                                 : lv_obj_get_content_height(o);
    if (vt->viewport < 1) vt->viewport = 1;

    if (!vt->pub.paged) {
        vt->total_extent = vt->total_lines > 0
            ? (vt->total_lines - 1) * vt->pitch + (scroll_is_main ? item_main : item_cross)
            : 0;
    } else {
        /* A page turn moves exactly one viewport, so the pixel range LVGL is
         * told the list has must be a whole number of viewports too - the
         * continuous, line-by-line extent above disagrees with that by up
         * to one line, which is enough for the last page to be past
         * whatever LVGL will actually let this container scroll to.
         * `--scroll ID=999999` landing one page short of the true end is
         * this bug; computed here instead. */
        int lines_per_page = vt->viewport / vt->pitch;
        if (lines_per_page < 1) lines_per_page = 1;
        vt->page_items = lines_per_page * vt->ipl;
        vt->page_count = vt->pub.items > 0
            ? (vt->pub.items + vt->page_items - 1) / vt->page_items : 0;
        vt->total_extent = vt->page_count * vt->viewport;
    }

    /* An invisible child at the true end of the list, so
     * lv_obj_get_scroll_bottom()/_right() - which LVGL derives from the
     * children actually present, not from a number this file could hand it -
     * reports the whole list's extent rather than whatever is realised right
     * now. LV_OBJ_FLAG_USER_2 excludes it from the tree dump: it is not a
     * document node. */
    lv_obj_t *sizer = lv_obj_create(o);
    lv_obj_remove_flag(sizer, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(sizer, LV_OBJ_FLAG_IGNORE_LAYOUT | LV_OBJ_FLAG_USER_2);
    lv_obj_set_style_bg_opa(sizer, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(sizer, 0, LV_PART_MAIN);
    lv_obj_set_size(sizer, 1, 1);
    int32_t end = vt->total_extent > 0 ? vt->total_extent - 1 : 0;
    if (vt->scroll_x) lv_obj_set_pos(sizer, end, 0);
    else               lv_obj_set_pos(sizer, 0, end);
    vt->sizer = sizer;

    vt->measured = true;
}

/* Recomputes the realised window from the container's current scroll
 * position and, if it moved, deletes what fell out of it and builds what
 * fell in - which is where recycled pool space actually comes from
 * (UI-15): an item outside the window has no LVGL object at all, not a
 * hidden one, so deleting it is what returns its widgets to the pool.
 * Rebuilding rather than patching also keeps "no state travels" true by
 * construction: a fresh object has no press, no focus, nothing left over
 * from whatever item last used it. */
static void virt_resync(lv_obj_t *o, lumilang_virt_state_t *vt)
{
    if (!vt->measured) virt_measure(o, vt);

    int32_t px = vt->scroll_x ? lv_obj_get_scroll_x(o) : lv_obj_get_scroll_y(o);
    if (px < 0) px = -px;      /* LVGL's own sign convention; a defensive floor */
    int32_t viewport = vt->viewport;

    int items = vt->pub.items;
    int view_first = 0, view_n = 0, offset = 0, offset_max = 0;

    if (items > 0 && vt->total_lines > 0) {
        if (!vt->pub.paged) {
            int first_line = px / vt->pitch;
            if (first_line > vt->total_lines - 1) first_line = vt->total_lines - 1;
            int last_line = (px + viewport - 1) / vt->pitch;
            if (last_line > vt->total_lines - 1) last_line = vt->total_lines - 1;
            if (last_line < first_line) last_line = first_line;
            view_first = first_line * vt->ipl;
            int view_end = (last_line + 1) * vt->ipl;
            if (view_end > items) view_end = items;
            view_n = view_end - view_first;
            offset = px;
            offset_max = vt->total_extent > viewport ? vt->total_extent - viewport : 0;
        } else {
            /* Pixels are still what the container physically scrolls -
             * `--scroll ID=PX` and a real drag both move it - but a page
             * turn is exactly one viewport, computed once in virt_measure()
             * so this and the sizer that bounds LVGL's own scroll agree on
             * where the last page is. */
            int cur_page = px / viewport;
            if (cur_page > vt->page_count - 1) cur_page = vt->page_count > 0 ? vt->page_count - 1 : 0;
            if (cur_page < 0) cur_page = 0;
            view_first = cur_page * vt->page_items;
            int view_end = view_first + vt->page_items;
            if (view_end > items) view_end = items;
            view_n = view_end - view_first;
            offset = cur_page;
            offset_max = vt->page_count > 0 ? vt->page_count - 1 : 0;
        }
    }

    int margin = vt->pub.margin;
    int real_first = view_first - margin;
    if (real_first < 0) real_first = 0;
    int real_end = view_first + view_n + margin;
    if (real_end > items) real_end = items;
    int real_n = real_end > real_first ? real_end - real_first : 0;

    /* The ceiling budget_check() charged, enforced - the half that makes the
     * charge sound rather than optimistic. cost_walk() priced this container
     * at virt_window(margin) items and the document was admitted on that
     * basis; realising more would spend pool nobody budgeted for, which is
     * the silent exhaustion CAP-1 exists to prevent.
     *
     * Clamping under-fills the viewport instead: the last rows the glass
     * would have shown are not built, `view_n` still reports what the
     * viewport spans, and `real_n` reports what was realised, so the dump
     * shows the shortfall rather than hiding it. That is the erring
     * direction the budget is required to err in - a short list is visible
     * and recoverable where an exhausted pool is LV_ASSERT_MALLOC's
     * `while (1)`.
     *
     * It can only bite where the bound above is beaten: rows shorter than
     * the 7 mm touch floor, or a panel whose viewport spans more than the
     * size-class ladder's top boundary. Both boards this project owns are
     * `compact`, where the window is over twice what the viewport spans.
     * Not applied to a wrapping container, which is charged `max` and so has
     * no ceiling here to hold it to. */
    if (!vt->wrap) {
        int win = virt_window(margin);
        if (vt->max < win) win = vt->max;
        if (real_n > win) {
            /* Warn on the visible defect and only on it, with the number the
             * sentence names.
             *
             * `real_n` is `view_n` plus the margin either side, so a clamp
             * that still reaches `view_n` costs prefetch and nothing the
             * viewer can see - at `margin: 3` there are four view_n where
             * exactly that happens. Logging "the container under-fills" there
             * would assert something false, and a warning whose number
             * disagrees with its own sentence is the defect this change
             * removed from cost_walk(); it is not worth reintroducing one rung
             * down. A trimmed margin is still visible in the dump's
             * view_n/real_n pair, so it is reported, just not as a fault. */
            if (win < view_n && !vt->clamped) {
                vt->clamped = true;
                ESP_LOGW(TAG, "each: the viewport spans %d items and the "
                              "budgeted window is %d; the container "
                              "under-fills by %d", view_n, win, view_n - win);
            }
            real_n = win;
        }
    }

    vt->pub.view_first = view_first;
    vt->pub.view_n = view_n;
    vt->pub.offset = offset;
    vt->pub.offset_max = offset_max;

    if (real_first == vt->pub.real_first && real_n == vt->pub.real_n) {
        return;                              /* the window did not move */
    }

    uint32_t n = lv_obj_get_child_count(o);
    for (uint32_t i = n; i > 0; i--) {
        lv_obj_t *ch = lv_obj_get_child(o, i - 1);
        if (ch != vt->sizer) lv_obj_delete(ch);
    }
    /* Same shape as virt_measure(): batch the window's worth of items, and
     * close it before the layout that this function's caller reads. Nested
     * inside render_tree()'s batch when a scroll callback fires from within
     * a build; the depth counter is what stops this batch_end() from
     * un-suppressing that one. */
    batch_begin();
    for (int i = real_first; i < real_first + real_n; i++) {
        virt_build_item(vt, o, i);
    }
    batch_end();
    lv_obj_update_layout(o);

    vt->pub.real_first = real_first;
    vt->pub.real_n = real_n;
}

static void virt_scroll_cb(lv_event_t *e)
{
    lv_obj_t *o = lv_event_get_target_obj(e);
    lumilang_virt_state_t *vt = (lumilang_virt_state_t *) lv_event_get_user_data(e);
    virt_resync(o, vt);
}

/* Called once per render, after the whole tree has one layout pass (so every
 * virtualised container's own box - which does not depend on how many of its
 * items are built, only on its own w/h - is a real number) and before any
 * remembered scroll position is restored. Registration happens in
 * build_children() below; this is what turns a registration into an actual
 * realised window. */
static void settle_virt(void)
{
    for (int i = 0; i < s_n_virt; i++) {
        virt_resync(s_virt_objs[i], s_virt_states[i]);
    }
}

static void build_children_inner(ctx_t *c, lv_obj_t *o, lumiv_t node, flow_t flow)
{
    lumiv_t kids = lumiv_get(node, LUMIK_CHILDREN);
    lumiv_t each = lumiv_get(node, LUMIK_EACH);
    if (!lumiv_is_obj(each)) {
        LUMIV_FOREACH(k, kids) build(c, o, k, flow);
        return;
    }
    /* A list is off the patch path entirely, and this is the widest of the
     * fallbacks by design. Every `each` here is virtualised: its items are
     * realised and freed by virt_resync() as the container scrolls, long
     * after build() has returned, so a recorded widget pointer inside one is
     * a pointer with a lifetime this file does not control. @req UI-15 */
    if (c->record) lumip_off();
    unsigned nkids = lumiv_is_arr(kids) ? lumiv_len(kids) : 0;
    lumiv_t tmpl = nkids ? lumiv_at(kids, 0) : lumiv_none();
    if (!lumiv_ok(tmpl) || nkids != 1) {
        ESP_LOGW(TAG, "each needs exactly one template child, has %u", nkids);
        c->rep->ignored_props++;
        return;
    }
    lumiv_t mx = lumiv_get(each, LUMIK_MAX);
    int max = lumiv_is_num(mx) ? lumiv_int(mx, LUMILANG_EACH_DEFAULT_MAX)
                            : LUMILANG_EACH_DEFAULT_MAX;
    lumiv_t arr = bound(c, each);
    if (!lumiv_is_arr(arr)) return;                  /* no items: an empty list */

    /* `overflow`/`margin`: the mechanism this whole file exists for -
     * realise the viewport plus a margin either side, or realise a page,
     * never the list. Neither goes through P(): they describe how the list
     * behaves, not a per-class presentation choice. @req UI-15 */
    lumiv_t ov = lumiv_get(each, LUMIK_OVERFLOW);
    bool paged = lumiv_is_str(ov) && lumiv_vocab(ov) == LUMIVV_PAGE;
    lumiv_t mg = lumiv_get(each, LUMIK_MARGIN);
    int margin = lumiv_is_num(mg) ? lumiv_int(mg, 0)
               : (paged ? 0 : LUMILANG_LAZY_MARGIN_ROWS);

    /* The logical count, and the budget's own truncation notice - unchanged
     * from the eager builder, just no longer paid for by building the items
     * being counted. */
    int total = (int) lumiv_len(arr);
    if (total > max) {
        c->rep->truncated += total - max;
        ESP_LOGW(TAG, "each: %d item(s) past max %d were dropped", total - max, max);
    }

    if (s_n_virt >= LUMILANG_VIRT_MAX) {
        ESP_LOGW(TAG, "each: no room to virtualise a %dth list on one screen",
                 s_n_virt + 1);
        return;
    }
    lumilang_virt_state_t *vt = calloc(1, sizeof(*vt));
    if (!vt) return;
    vt->doc = c->doc;
    vt->styles = c->styles.h;
    vt->state = c->state;
    vt->names = c->names;
    vt->tmpl = tmpl.h;
    vt->arr = arr;
    memcpy(vt->active, c->active, sizeof(vt->active));
    vt->flow = flow;
    lumiv_t wrapv = P(c, node, LUMIK_WRAP);
    vt->wrap = lumiv_is_true(wrapv);
    vt->max = max;
    vt->pub.paged = paged;
    vt->pub.margin = margin;

    /* Realisation happens once the whole tree has a layout - see
     * settle_virt() - and again whenever this container scrolls, including
     * programmatically (render --scroll ID=PX, restore_scroll()): both go
     * through lv_obj_scroll_to_y/x(), which is what fires LV_EVENT_SCROLL. */
    lv_obj_add_event_cb(o, virt_scroll_cb, LV_EVENT_SCROLL, vt);
    lv_obj_add_event_cb(o, virt_free_cb, LV_EVENT_DELETE, vt);

    s_virt_objs[s_n_virt] = o;
    s_virt_states[s_n_virt] = vt;
    s_n_virt++;
}

/* The grid cursor is this container's, so it is saved and restored round its
 * children exactly as `scope` is. Without that, a grid nested inside a grid
 * would carry on filling its parent's line and every cell after it would be one
 * place out - a defect that looks like an off-by-one in the placement rule and
 * is not. */
static void build_children(ctx_t *c, lv_obj_t *o, lumiv_t node, flow_t flow)
{
    int s_cols = c->grid_cols, s_col = c->grid_col, s_row = c->grid_row;
    lv_grid_align_t s_x = c->grid_x, s_y = c->grid_y;

    if (flow == FLOW_GRID) {
        c->grid_cols = lumiv_int(P(c, node, LUMIK_COLS), 0);
        c->grid_col = 0;
        c->grid_row = 0;
        c->grid_x = grid_align_of(c, P(c, node, LUMIK_JUSTIFY));
        c->grid_y = grid_align_of(c, P(c, node, LUMIK_ALIGN));
    } else {
        c->grid_cols = 0;
    }

    build_children_inner(c, o, node, flow);

    c->grid_cols = s_cols;
    c->grid_col = s_col;
    c->grid_row = s_row;
    c->grid_x = s_x;
    c->grid_y = s_y;
}

/* SPEC.md section 9: motion is declared, classed and halted at a tick.
 *
 * `transition` is the finite class: one style property eases to its new
 * value over `ms` and is then settled, and a settled tree is what every
 * check grades. It maps onto LVGL's style transitions, which run off
 * lv_tick - the same clock the host harness owns - so `render --tick N`
 * shows the picture at exactly N ms into the change. The descriptor has to
 * outlive the call; it is hung on the widget and freed with it.
 *
 * `motion` is the ambient class - rain on a weather face, a breathing
 * indicator - which never settles. No kind of it is rendered yet: the slot
 * is here so a document can declare one and the report can say so
 * (`motion_declared`), which is the difference between "not rendered" and
 * "not understood". A kind that does get built takes its jitter from
 * lumilang_rand() and nothing else, for the reason given at lumilang_set_seed().
 */
static void free_transition(lv_event_t *e)
{
    free(lv_event_get_user_data(e));
}

/* @req UI-9 */
static void apply_motion(ctx_t *c, lv_obj_t *o, lumiv_t node)
{
    lumiv_t tr = P(c, node, LUMIK_TRANSITION);
    if (lumiv_is_obj(tr)) {
        lumiv_t prop = lumiv_get(tr, LUMIK_PROP);
        lumiv_t ms = lumiv_get(tr, LUMIK_MS);
        lv_style_prop_t sp = 0;
        switch (lumiv_is_str(prop) ? lumiv_vocab(prop) : (int) LUMIVV_FREE) {
        case LUMIVV_BG:     sp = LV_STYLE_BG_COLOR;     break;
        case LUMIVV_COLOR:  sp = LV_STYLE_TEXT_COLOR;   break;
        case LUMIVV_OPA:    sp = LV_STYLE_OPA;          break;
        case LUMIVV_BORDER: sp = LV_STYLE_BORDER_COLOR; break;
        default: break;
        }
        int32_t msv = lumiv_int(ms, 0);
        if (!sp || !lumiv_is_num(ms) || msv <= 0) {
            unsigned plen = 0;
            const char *pn = lumiv_span(prop, &plen);
            ESP_LOGW(TAG, "transition prop '%.*s' / ms: not a transition here",
                     (int) plen, pn ? pn : "");
            c->rep->ignored_props++;
        } else {
            /* Two allocations in one: the descriptor and the two-entry
             * property list it points at, freed together. */
            struct { lv_style_transition_dsc_t dsc; lv_style_prop_t props[2]; } *t
                = calloc(1, sizeof(*t));
            if (t) {
                t->props[0] = sp;
                t->props[1] = 0;
                lv_style_transition_dsc_init(&t->dsc, t->props, lv_anim_path_ease_out,
                                             (uint32_t) msv, 0, NULL);
                lv_obj_set_style_transition(o, &t->dsc, LV_PART_MAIN);
                lv_obj_add_event_cb(o, free_transition, LV_EVENT_DELETE, t);
            }
        }
    } else if (lumiv_ok(tr)) {
        c->rep->ignored_props++;
    }
    lumiv_t mo = P(c, node, LUMIK_MOTION);
    if (lumiv_is_obj(mo)) {
        lumiv_t kind = lumiv_get(mo, LUMIK_KIND);
        unsigned klen = 0;
        const char *ks = lumiv_is_str(kind) ? lumiv_span(kind, &klen) : NULL;
        ESP_LOGW(TAG, "motion '%.*s' declared; no ambient kind is rendered yet",
                 ks ? (int) klen : 1, ks ? ks : "?");
        c->rep->motion_declared++;
    } else if (lumiv_ok(mo)) {
        c->rep->ignored_props++;
    }
}

static lv_obj_t *build(ctx_t *c, lv_obj_t *parent, lumiv_t node, flow_t pflow)
{
    lumiv_t tv = P(c, node, LUMIK_T);
    if (!lumiv_is_str(tv)) return NULL;
    /* The widget kind is a value id from here down. Ten strcmps per node
     * became one integer, and `t` never becomes a string again except in the
     * two log lines that name it for a person. */
    const int t = lumiv_vocab(tv);
    unsigned tlen = 0;
    const char *tname = lumiv_span(tv, &tlen);

    /* Recorded before the early return, and that is the point: a node that is
     * hidden right now builds nothing, so a later state that unhides it is a
     * widget appearing out of nothing. The entry is what notices. */
    lumiv_t hid = P(c, node, LUMIK_HIDDEN);
    bool is_hidden = lumiv_ok(hid) && (lumiv_is_true(hid) || truthy(c, hid));
    if (state_binding(hid)) lumip_add(c, NULL, hid, LUMIP_COND, is_hidden);
    if (is_hidden) return NULL;

    lv_obj_t *o = NULL;
    bool container = false, is_spacer = false;
    flow_t flow = FLOW_NONE;
    int grid_cols = 0, grid_rows = 0;

    if (t == LUMIVV_ROW || t == LUMIVV_COL || t == LUMIVV_BOX) {
        o = lv_obj_create(parent); container = true;
        if (t == LUMIVV_ROW) flow = FLOW_ROW;
        else if (t == LUMIVV_COL) flow = FLOW_COL;

        /* `cols` turns a row into a grid, and is honoured on a `row` and
         * nowhere else. `row` already means "children advance along x", so
         * `cols: 4` adds only where the line breaks and the reading carries
         * over from `wrap` unchanged. On a `col` it would have to mean a second
         * fill order - down a column and then across - and a language with two
         * of those is one where a reader has to work out which of them this
         * node is in. lumilang/SPEC.md section 3 states the restriction and
         * lumilangcheck.py refuses the document before it ever gets here. */
        lumiv_t cv = P(c, node, LUMIK_COLS);
        if (lumiv_ok(cv) && flow != FLOW_ROW) {
            ESP_LOGW(TAG, "'cols' on a %.*s is not read here; it is a row's",
                     (int) tlen, tname);
            c->rep->ignored_props++;
        } else if (lumiv_ok(cv)) {
            int n = lumiv_int(cv, 0);
            if (n < 1 || n > LUMILANG_GRID_MAX_COLS) {
                ESP_LOGW(TAG, "cols %d is outside 1..%d; laid out as a row",
                         n, LUMILANG_GRID_MAX_COLS);
                c->rep->ignored_props++;
            } else if ((grid_rows = grid_row_count(c, node, n)) > LUMILANG_GRID_MAX_ROWS) {
                /* Refused rather than clamped. Clamping would stack every child
                 * past the last row on top of the ones already in it, which
                 * reads as a fault in something else entirely; falling back to
                 * the flow is at least what the document did before it asked
                 * for a grid, and the dump reports cols 0 so the fallback is
                 * visible rather than inferred. */
                ESP_LOGW(TAG, "cols %d needs %d rows and %d is the bound; "
                         "laid out as a row", n, grid_rows, LUMILANG_GRID_MAX_ROWS);
                c->rep->ignored_props++;
                grid_rows = 0;
            } else {
                grid_cols = n;
                flow = FLOW_GRID;
            }
        }
    } else if (t == LUMIVV_SPACER) {
        o = lv_obj_create(parent); container = true; is_spacer = true;
    } else if (t == LUMIVV_LABEL)  o = lv_label_create(parent);
    else if (t == LUMIVV_BUTTON)   { o = lv_button_create(parent); container = true; }
    else if (t == LUMIVV_ARC)      o = lv_arc_create(parent);
    else if (t == LUMIVV_BAR)      o = lv_bar_create(parent);
    else if (t == LUMIVV_SLIDER)   o = lv_slider_create(parent);
    else if (t == LUMIVV_TOGGLE)   o = lv_switch_create(parent);
    else {
        /* Forward compatibility: a device that meets a newer document renders
         * a visible placeholder and names it, rather than dropping it. A `t`
         * the schema does not know arrives here as LUMIVV_FREE, which is exactly
         * the same question the strcmp chain used to answer. */
        ESP_LOGW(TAG, "unknown node type '%.*s' — placeholder", (int) tlen, tname);
        c->rep->unknown_types++;
        o = batch_rearm(lv_obj_create(parent));
        lv_obj_set_size(o, 24, 24);
        lv_obj_set_style_bg_color(o, lumilang_token("danger"), LV_PART_MAIN);
        batch_finish(o);
        return o;
    }

    /* Every branch above ends in an lv_*_create(), and every lv_*_create()
     * ends in lv_obj_class_init_obj(), which turns style refreshing back on.
     * One re-arm here covers all of them; the placeholder branch above
     * returns early and does its own. Nothing between a create and this line
     * writes a style. */
    batch_rearm(o);

    c->rep->nodes++;

    /* Stock LVGL parts carry lv_theme_default's blue and its greys, and no
     * amount of styling the container fixes that: an arc's track, a slider's
     * knob and a switch's indicator are *parts*, and the theme reaches them
     * directly. Retinting every part from the token table here is what stops a
     * LumiLang document looking like a LumiLang document with LVGL widgets in it,
     * and it is the single most visible half of "not default LVGL" - the
     * #2196F3 arc is the tell everyone in this category has. @req UI-11
     *
     * Depth is the surface ladder, so a track is `surface3` rather than a
     * border, and the indicator is the accent. A document that wants something
     * else says so in its style, and apply_style_obj() runs after this. */
    if (t == LUMIVV_ARC) {
        lv_obj_set_style_arc_color(o, lumilang_token("surface3"), LV_PART_MAIN);
        lv_obj_set_style_arc_color(o, lumilang_token("accent"), LV_PART_INDICATOR);
        lv_obj_set_style_arc_rounded(o, true, LV_PART_MAIN);
        lv_obj_set_style_arc_rounded(o, true, LV_PART_INDICATOR);
        lv_obj_set_style_bg_color(o, lumilang_token("fg"), LV_PART_KNOB);
        lv_obj_set_style_bg_opa(o, LV_OPA_COVER, LV_PART_KNOB);
        lv_obj_set_style_pad_all(o, 0, LV_PART_KNOB);
        lv_obj_set_style_border_width(o, 0, LV_PART_KNOB);
        lv_obj_set_style_shadow_width(o, 0, LV_PART_KNOB);
    } else if (t == LUMIVV_BAR || t == LUMIVV_SLIDER) {
        lv_obj_set_style_bg_color(o, lumilang_token("surface3"), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(o, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_bg_color(o, lumilang_token("accent"), LV_PART_INDICATOR);
        lv_obj_set_style_bg_opa(o, LV_OPA_COVER, LV_PART_INDICATOR);
        lv_obj_set_style_bg_color(o, lumilang_token("fg"), LV_PART_KNOB);
        lv_obj_set_style_bg_opa(o, LV_OPA_COVER, LV_PART_KNOB);
        lv_obj_set_style_border_width(o, 0, LV_PART_KNOB);
        lv_obj_set_style_shadow_width(o, 0, LV_PART_KNOB);
    } else if (t == LUMIVV_TOGGLE) {
        lv_obj_set_style_bg_color(o, lumilang_token("surface3"), LV_PART_MAIN);
        lv_obj_set_style_bg_color(o, lumilang_token("surface3"), LV_PART_INDICATOR);
        lv_obj_set_style_bg_color(o, lumilang_token("accent"),
                                  LV_PART_INDICATOR | LV_STATE_CHECKED);
        lv_obj_set_style_bg_color(o, lumilang_token("muted"), LV_PART_KNOB);
        lv_obj_set_style_bg_color(o, lumilang_token("on_accent"),
                                  LV_PART_KNOB | LV_STATE_CHECKED);
        lv_obj_set_style_border_width(o, 0, LV_PART_MAIN);
        lv_obj_set_style_border_width(o, 0, LV_PART_KNOB);
        lv_obj_set_style_shadow_width(o, 0, LV_PART_KNOB);
    } else if (t == LUMIVV_BUTTON) {
        lv_obj_set_style_bg_color(o, lumilang_token("surface2"), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(o, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_text_color(o, lumilang_token("fg"), LV_PART_MAIN);
        lv_obj_set_style_shadow_width(o, 0, LV_PART_MAIN);
        /* The pressed state is not cosmetic. On an e-paper panel it is the
         * only tap feedback there is - a 0.26 s partial refresh into this
         * exact style - so it is set here rather than left to a document that
         * might forget. decisions.md section 7, e-paper. */
        lv_obj_set_style_bg_color(o, lumilang_token("surface3"),
                                  LV_PART_MAIN | LV_STATE_PRESSED);
        hairline_if_no_ladder(c, o, lumiv_none(), lumiv_none(), LUMIVV_SURFACE2);
    }

    /* What this node says that this renderer will not do, counted and named
     * before anything else so the log reads top-down like the document. The
     * `when` patches are walked too: a patch is the same vocabulary applied
     * later, so a key nobody reads is just as unread inside one. */
    unsigned kind = kind_of(t);
    char tbuf[24];
    const char *tstr = lumiv_text(tv, tbuf, sizeof tbuf);
    count_ignored(c, node, kind, tstr);
    LUMIV_FOREACH(patch, lumiv_get(node, LUMIK_WHEN)) {
        if (lumiv_is_obj(patch)) count_ignored(c, patch, kind, tstr);
    }

    /* Nothing scrolls until a node asks to.
     *
     * LVGL sets LV_OBJ_FLAG_SCROLLABLE in the base widget constructor, so a
     * label carries it as much as a container does. Taking it away from
     * containers only was enough while nothing could scroll - a label has no
     * children to move - but it stops being enough the moment the tree dump
     * reports the flag: every leaf on every screen came out `"scroll":"xy"`,
     * which is a checker being told that a clipped label is one drag from
     * being readable. Off here, and back on in apply_scroll() for the one
     * node that asked.
     */
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);

    /* Containers start neutral: LVGL's defaults are a scrollable card, which
     * is never what a layout node wants. */
    if (container) {
        lv_obj_set_style_bg_opa(o, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_style_border_width(o, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_all(o, 0, LV_PART_MAIN);
        lv_obj_set_style_radius(o, 0, LV_PART_MAIN);
        lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
        /* And not clickable, unless the document gives it something to do -
         * which the `on` handling below puts back.
         *
         * LVGL hit-tests the topmost clickable object, so a row used purely to
         * arrange an icon beside a label inside a button was eating the tap:
         * the button highlighted, the row consumed the click, and no emit ever
         * reached the plugin. The symptom is a button that visibly responds
         * and does nothing, which reads as a broken handler rather than as a
         * layout node standing in front of one. Structure should be
         * transparent to input; only nodes that asked to be tapped are. */
        lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);
        /* LVGL's theme sets text colour on every lv_obj, which blocks
         * inheritance from the screen — so an unstyled label came out in
         * theme grey instead of the document's `fg`. Set it per container. */
        lv_obj_set_style_text_color(o, lumilang_token("fg"), LV_PART_MAIN);
    }

    lumiv_t idv = P(c, node, LUMIK_ID);
    if (lumiv_is_str(idv)) {
        const char *id = NULL;
        if (c->scope.d && !c->template_mode) {
            /* Inside an each: the template's id, numbered. A pool that runs
             * out leaves the template's own id on the widget, which the log
             * says and check_ids in uicheck then sees as a duplicate - loud
             * in two places rather than quiet in one. */
            unsigned ilen = 0;
            const char *isp = lumiv_span(idv, &ilen);
            if (s_n_inst_ids < LUMILANG_INSTANCE_IDS) {
                char *slot = s_inst_ids[s_n_inst_ids++];
                snprintf(slot, sizeof(s_inst_ids[0]), "%.*s_%d",
                         (int) (ilen > 19 ? 19u : ilen), isp, c->scope_idx);
                id = slot;
            } else {
                ESP_LOGW(TAG, "each: no room to number '%.*s'; %d is the bound",
                         (int) ilen, isp, LUMILANG_INSTANCE_IDS);
                id = name_of(c, idv);
            }
        } else {
            id = name_of(c, idv);
        }
        if (id) lv_obj_set_user_data(o, (void *) id);
    }

    apply_styles(c, o, node);

    /* `disabled`: the node stays where it is, drawn in LVGL's disabled
     * state, and answers no press. The tree dump reports it as
     * enabled:false, which is what lets uicheck tell a control that is
     * deliberately off from one that is broken. */
    lumiv_t dis = P(c, node, LUMIK_DISABLED);
    bool is_disabled = lumiv_ok(dis) && (lumiv_is_true(dis) || truthy(c, dis));
    if (is_disabled) {
        lv_obj_add_state(o, LV_STATE_DISABLED);
    }
    /* A value, not structure: the node stays where it is either way, so this
     * one is patched rather than rebuilt. */
    if (state_binding(dis)) lumip_add(c, o, dis, LUMIP_DISABLED, is_disabled);

    /* --- layout --- */
    if (flow == FLOW_GRID) {
        /* @req UI-16
         * The columns are equal by construction, so `justify` and `align` have
         * nothing left to distribute along a track and are free to answer the
         * question a grid actually has: where a child sits inside its cell.
         * `justify` is the horizontal answer and `align` the vertical one -
         * which is what both words already mean on a row, so a document that
         * swaps `wrap: true` for `cols: 4` does not have to relearn either.
         *
         * `wrap` beside `cols` is a contradiction and is reported: `cols` IS
         * the wrap point. It is nearly always a line somebody forgot to delete
         * while migrating, which is why it is said out loud rather than
         * resolved by precedence. */
        if (lumiv_ok(P(c, node, LUMIK_WRAP))) {
            ESP_LOGW(TAG, "wrap beside cols: the column count is the wrap point");
            c->rep->ignored_props++;
        }
        lv_obj_set_grid_dsc_array(o, GRID_TRACK(GRID_FR, grid_cols),
                                  grid_rows_dsc(c, node, pflow, grid_rows));
    } else if (flow != FLOW_NONE) {
        /* `wrap`: a row that runs out of width starts a second line rather
         * than pushing its last child off the glass. The property was in
         * the schema and in no renderer, so a document that asked for it
         * got the overflow it was asking to avoid, with nothing in the
         * report to say so.
         *
         * `align` is the cross axis, and LVGL splits that axis in two:
         * `cross_place` aligns the items within their track, and
         * `track_cross_place` places the track - or the block of tracks, once
         * it wraps - within the container. Both take `align`, which is CSS's
         * `align-items` and `align-content` moving together. Driving only the
         * first is what made `align: center` on a single-track column centre
         * nothing: LVGL sizes the one track to its content, so the items were
         * centred inside a track still pinned to the start, and a column of
         * narrow children stayed at the left edge. One property cannot ask for
         * centred items inside a start-pinned block, and that is the trade a
         * single `align` makes.
         *
         * The two fallbacks differ on purpose. With no `align` the items still
         * centre within their track and the track stays at the start, which is
         * what this has always done, so a document that never mentions `align`
         * lays out exactly as it did before. */
        bool wraps = lumiv_is_true(P(c, node, LUMIK_WRAP));
        lv_obj_set_flex_flow(o, flow == FLOW_ROW
            ? (wraps ? LV_FLEX_FLOW_ROW_WRAP : LV_FLEX_FLOW_ROW)
            : (wraps ? LV_FLEX_FLOW_COLUMN_WRAP : LV_FLEX_FLOW_COLUMN));
        lv_obj_set_flex_align(o,
            flex_align(P(c, node, LUMIK_JUSTIFY), LV_FLEX_ALIGN_START),
            flex_align(P(c, node, LUMIK_ALIGN), LV_FLEX_ALIGN_CENTER),
            flex_align(P(c, node, LUMIK_ALIGN), LV_FLEX_ALIGN_START));
    }
    /* Gaps and padding are LENGTHS: device pixels or millimetres, never a
     * percentage. They were plain numbers, which meant the one measurement
     * TOUCH.md rule 3 states in millimetres - "at least 2 mm between two
     * tappable edges" - was the one measurement a document could not express.
     * 2 mm is 14 px on the bench and 37 px on a 1.43" round panel. A bare
     * number still means pixels, so nothing that already worked changes; what
     * is new is that a percentage is refused and named rather than becoming a
     * 536,870,962-pixel inset. Issue #65; see length_of(). */
    lumiv_t gap = P(c, node, LUMIK_GAP);
    if (lumiv_ok(gap)) {
        int32_t g = length_of(c, gap, LUMIK_GAP, tstr, 0);
        lv_obj_set_style_pad_column(o, g, LV_PART_MAIN);
        lv_obj_set_style_pad_row(o, g, LV_PART_MAIN);
    }
    lumiv_t pad = P(c, node, LUMIK_PAD);
    if (lumiv_ok(pad))
        lv_obj_set_style_pad_all(o, length_of(c, pad, LUMIK_PAD, tstr, 0), LV_PART_MAIN);

    /* Sizing depends on which axis you are on, and the axes swap when a size
     * class flips a row into a column. Two rules make one document survive
     * that:
     *
     *   cross axis  — containers stretch, leaves hug. Structure spans its
     *                 parent; a label is the size of its text.
     *   main axis   — "fill" means *share the space with your siblings*,
     *                 i.e. flex-grow. Read as 100% it makes the first child
     *                 consume the row and push the rest out of the panel,
     *                 which is exactly what happened here.
     */
    lumiv_t wv = P(c, node, LUMIK_W), hv = P(c, node, LUMIK_H);
    bool w_is_main = (pflow == FLOW_ROW), h_is_main = (pflow == FLOW_COL);
    bool w_fill = lumiv_is_str(wv) && lumiv_vocab(wv) == LUMIVV_FILL;
    bool h_fill = lumiv_is_str(hv) && lumiv_vocab(hv) == LUMIVV_FILL;
    bool grow_from_fill = (w_fill && w_is_main) || (h_fill && h_is_main);

    int32_t cross_default = container ? lv_pct(100) : LV_SIZE_CONTENT;
    int32_t wd = LV_SIZE_CONTENT, hd = LV_SIZE_CONTENT;
    if (pflow == FLOW_ROW) hd = cross_default;
    else if (pflow == FLOW_COL) wd = cross_default;

    /* In a grid, `fill` means "fill your cell", and the cell is applied by
     * LV_GRID_ALIGN_STRETCH below rather than by a size set here. Leaving
     * pct(100) on the object would have it claim the whole grid's width for
     * the pass before the grid repositions it - against a container that may
     * be sizing to its own content, which is the circular case LVGL resolves
     * by guessing. */
    bool fill_is_cell = (pflow == FLOW_GRID);
    int32_t w = (w_fill && (w_is_main || fill_is_cell)) ? LV_SIZE_CONTENT : size_of(wv, wd);
    int32_t h = (h_fill && (h_is_main || fill_is_cell)) ? LV_SIZE_CONTENT : size_of(hv, hd);
    if ((t == LUMIVV_SLIDER || t == LUMIVV_BAR) && !lumiv_ok(hv)) h = 14;
    if (t == LUMIVV_TOGGLE) { if (!lumiv_ok(wv)) w = 52; if (!lumiv_ok(hv)) h = 28; }
    lv_obj_set_size(o, w, h);

    /* A floor, in device pixels, under whatever the flow works out.
     *
     * This exists for lumilang/TOUCH.md rule 1. Without it a document can ask for
     * a share of the space (`"h": "fill"`) or a fixed size, but it cannot say
     * "share the space, and never come out smaller than a finger" - and those
     * are different claims. A keypad that fills its panel is right at 480x320
     * and, on a shorter panel with the same document, silently arrives at
     * 30 px keys: correct flow, unusable result, and nothing in the document
     * to catch it.
     *
     * Stated as a minimum rather than a fixed height because a fixed height is
     * the other failure - it was what left 82 px of dead space at the bottom
     * of a 320 px panel. A floor is the constraint that is actually meant:
     * grow freely, never shrink past this. */
    lumiv_t min_w = P(c, node, LUMIK_MIN_W), min_h = P(c, node, LUMIK_MIN_H);
    if (lumiv_ok(min_w))
        lv_obj_set_style_min_width(o, size_of(min_w, 0), LV_PART_MAIN);
    if (lumiv_ok(min_h))
        lv_obj_set_style_min_height(o, size_of(min_h, 0), LV_PART_MAIN);

    lumiv_t max_w = P(c, node, LUMIK_MAX_W), max_h = P(c, node, LUMIK_MAX_H);
    if (lumiv_ok(max_w))
        lv_obj_set_style_max_width(o, size_of(max_w, LV_COORD_MAX), LV_PART_MAIN);
    if (lumiv_ok(max_h))
        lv_obj_set_style_max_height(o, size_of(max_h, LV_COORD_MAX), LV_PART_MAIN);

    lumiv_t grow = P(c, node, LUMIK_GROW);
    if (lumiv_ok(grow)) lv_obj_set_flex_grow(o, (uint8_t) lumiv_int(grow, 0));
    else if (grow_from_fill) lv_obj_set_flex_grow(o, 1);
    if (is_spacer) { lv_obj_set_flex_grow(o, 1); lv_obj_set_size(o, 1, 1); }

    /* This node's cell in the grid its parent declared.
     *
     * lv_obj_set_grid_cell() writes six local style properties on this object
     * and creates nothing: a grid cell is not a widget. So a grid costs the
     * widget pool nothing over the same children in a row, and rather less than
     * the nested rows it replaces - those are one container each, and four of
     * them is four widgets and 1,664 bytes that buy no content. */
    if (pflow == FLOW_GRID && c->grid_cols > 0) {
        int span = grid_span_of(c, node, c->grid_cols);
        int cell_row = 0, cell_col = 0;
        grid_place(&c->grid_row, &c->grid_col, span, c->grid_cols,
                   &cell_row, &cell_col);
        lv_obj_set_grid_cell(o, grid_cell_align(wv, c->grid_x), cell_col, span,
                                grid_cell_align(hv, c->grid_y), cell_row, 1);
    } else if (lumiv_ok(P(c, node, LUMIK_SPAN))) {
        /* A span with no grid over it. Reported rather than ignored because a
         * document that says `span` has a shape in mind, and the shape it gets
         * without a `cols` on the parent is a plain row. */
        ESP_LOGW(TAG, "'span' on a child of a %s: only a grid has cells",
                 pflow == FLOW_ROW ? "row" : pflow == FLOW_COL ? "col" : "non-container");
        c->rep->ignored_props++;
    }

    /* After `pad`, because the scrollbar's lane is added to whatever padding
     * the document asked for rather than replacing it. */
    if (container && !is_spacer) apply_scroll(c, o, node);

    /* --- value and text --- */
    lumiv_t val = P(c, node, LUMIK_VALUE);
    if (lumiv_ok(val)) {
        lumiv_t n = bound(c, val);
        int32_t min = 0, max = 100;
        if (lumiv_is_obj(val)) {
            lumiv_t a = lumiv_get(val, LUMIK_MIN), b = lumiv_get(val, LUMIK_MAX);
            if (lumiv_ok(a)) min = lumiv_int(a, 0);
            if (lumiv_ok(b)) max = lumiv_int(b, 100);
        }
        int32_t v = lumiv_is_num(n) ? lumiv_int(n, min) : min;
        lumip_kind_t k = 0;
        if (t == LUMIVV_ARC)    { lv_arc_set_range(o, min, max);    lv_arc_set_value(o, v); k = LUMIP_VALUE_ARC; }
        if (t == LUMIVV_BAR)    { lv_bar_set_range(o, min, max);    lv_bar_set_value(o, v, LV_ANIM_OFF); k = LUMIP_VALUE_BAR; }
        if (t == LUMIVV_SLIDER) { lv_slider_set_range(o, min, max); lv_slider_set_value(o, v, LV_ANIM_OFF); k = LUMIP_VALUE_SLIDER; }
        if (t == LUMIVV_TOGGLE) { if (v) lv_obj_add_state(o, LV_STATE_CHECKED); k = LUMIP_VALUE_TOGGLE; }
        /* Only when a widget actually took the number: `value` on a kind that
         * does not read it set nothing, so there is nothing to patch and
         * count_ignored() has already said so. The range is the document's
         * and does not move, so the patch re-sets the value alone. */
        if (k && state_binding(val)) lumip_add(c, o, val, k, false);
    }

    lumiv_t txt = P(c, node, LUMIK_TEXT);
    if (lumiv_ok(txt)) {
        lumiv_t sv = lumiv_is_obj(txt) ? bound(c, txt) : txt;
        bool has_str = lumiv_is_str(sv);
        /* A label's text is the one string that is irreducibly free text, and
         * LVGL copies it into the label - so a stack buffer is the whole of
         * its lifetime and nothing here has to outlive the call. */
        char tb[LUMILANG_TEXT_MAX];
        const char *str = has_str ? lumiv_text(sv, tb, sizeof tb) : NULL;
        if (t == LUMIVV_LABEL) {
            lv_label_set_text(o, str ? str : "");
            /* A label always exists, whatever the state resolves to - an
             * absent key is the empty string, not an absent widget - so this
             * is a value entry with no condition attached to it. LVGL copies
             * the text, so nothing here points into the state. */
            if (state_binding(txt)) lumip_add(c, o, txt, LUMIP_TEXT, false);

            /* What a label does with text it has no room for, and how many
             * lines it may take. LVGL's default is to wrap forever, which on
             * a fixed-height row means the second line is drawn over the
             * row below - the Sonos track title did exactly that on the
             * bench. The default here is one line with an ellipsis, which
             * is what a title in a row wants; `lines` above one switches the
             * default to wrapping, because a label that asked for three lines
             * wants to use them. Either default is overridden by `overflow`.
             *
             * `lines` is a height, computed from the font this label ended
             * up with, because LVGL has no line count of its own: DOTS mode
             * truncates to whatever height the object has, so a maximum
             * height of N lines is exactly "at most N lines, then dots".
             *
             * A hug-width label is as wide as its text and never overflows,
             * so none of this shows on one; overflow is a property of a
             * label that was given a width, and SPEC.md says so. */
            lumiv_t ov = P(c, node, LUMIK_OVERFLOW), ln = P(c, node, LUMIK_LINES);
            int lines = lumiv_is_num(ln) && lumiv_int(ln, 0) >= 1 ? lumiv_int(ln, 0) : 0;
            /* The default used to be a string literal compared against
             * another string literal; both sides are ids now. */
            int mode = lumiv_is_str(ov) ? lumiv_vocab(ov)
                     : (lines > 1 ? (int) LUMIVV_WRAP : (int) LUMIVV_ELLIPSIS);
            if (mode == LUMIVV_CLIP)      lv_label_set_long_mode(o, LV_LABEL_LONG_MODE_CLIP);
            else if (mode == LUMIVV_WRAP) lv_label_set_long_mode(o, LV_LABEL_LONG_MODE_WRAP);
            else                       lv_label_set_long_mode(o, LV_LABEL_LONG_MODE_DOTS);
            if (lines > 0 || mode != LUMIVV_WRAP) {
                const lv_font_t *f = lv_obj_get_style_text_font(o, LV_PART_MAIN);
                int32_t lh = lv_font_get_line_height(f) +
                             lv_obj_get_style_text_line_space(o, LV_PART_MAIN);
                int32_t n = lines > 0 ? lines : 1;
                /* The object's height, not the text's: a padded label
                 * capped at one bare line height had no room left for the
                 * line, and DOTS mode, truncating to the height it has,
                 * drew nothing at all. */
                int32_t chrome = lv_obj_get_style_pad_top(o, LV_PART_MAIN) +
                                 lv_obj_get_style_pad_bottom(o, LV_PART_MAIN) +
                                 2 * lv_obj_get_style_border_width(o, LV_PART_MAIN);
                lv_obj_set_style_max_height(o, n * lh + chrome, LV_PART_MAIN);
            }
            lumiv_t ta = P(c, node, LUMIK_TEXT_ALIGN);
            if (lumiv_is_str(ta)) {
                lv_obj_set_style_text_align(o,
                    lumiv_vocab(ta) == LUMIVV_CENTER ? LV_TEXT_ALIGN_CENTER
                  : lumiv_vocab(ta) == LUMIVV_END    ? LV_TEXT_ALIGN_RIGHT
                  : LV_TEXT_ALIGN_LEFT, LV_PART_MAIN);
            }
        } else if (str) {
            /* An arc's reading belongs at its centre; this is the one place a
             * child is positioned rather than flowed. */
            lv_obj_t *l = batch_rearm(lv_label_create(o));
            lv_label_set_text(l, str);
            lv_obj_center(l);
            apply_styles(c, l, node);
            batch_finish(l);
            c->rep->nodes++;
            /* This label exists only because the text resolved to a string.
             * The patch keeps that side condition: a state that resolves it
             * to nothing is a widget that should not be here, and that is a
             * rebuild - see fast_patch(). */
            if (state_binding(txt)) lumip_add(c, l, txt, LUMIP_TEXT_SUB, true);
        } else if (state_binding(txt)) {
            /* Bound, and it resolved to nothing, so no label was made. A
             * later state with a string in it is a widget appearing, which
             * the recording cannot express - there is no widget to hang the
             * entry on. Rebuild. */
            if (c->record) lumip_off();
        }
    }

    /* --- actions --- */
    lumiv_t on = P(c, node, LUMIK_ON);
    if (lumiv_ok(on)) {
        const char *tap = action_verb(c, o, lumiv_get(on, LUMIK_TAP));
        const char *hold = action_verb(c, o, lumiv_get(on, LUMIK_HOLD));
        const char *chg = action_verb(c, o, lumiv_get(on, LUMIK_CHANGE));
        if (tap || hold) {
            /* Whatever this node is, it is tappable now - including a bare
             * row or box the document hung an action on. */
            lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE);
        }
        if (tap)  lv_obj_add_event_cb(o, on_tap, LV_EVENT_CLICKED, (void *) tap);
        if (hold) lv_obj_add_event_cb(o, on_hold, LV_EVENT_LONG_PRESSED, (void *) hold);
        if (chg)  lv_obj_add_event_cb(o, on_change, LV_EVENT_VALUE_CHANGED, (void *) chg);
    }

    /* A value *display* takes no press. SPEC.md section 2 divides the three
     * value types the way LVGL does not: `slider` is also an input, `arc` and
     * `bar` are readings. LVGL makes all three clickable in their
     * constructors, so a progress bar in a document arrived on the glass as a
     * widget that takes a press and does nothing with it - which is exactly
     * the finding uicheck reports as TOUCH-2, on a screen whose document had
     * no way to silence it, because there is no property that says "not a
     * control". Found by grading the clock screen while an update was
     * running (@req UI-10); the same bar has been in every document with a
     * progress reading since layers landed.
     *
     * Only when the node carries no action of its own: a document may hang a
     * tap on anything, and one that did has just had CLICKABLE put back on
     * above. @req UI-2 */
    if ((t == LUMIVV_BAR || t == LUMIVV_ARC) && !lumiv_ok(P(c, node, LUMIK_ON))) {
        lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);
    }

    /* --- the system gesture strips --- @req UI-4
     *
     * A node whose whole interaction is a drag - a slider or an arc against
     * the edge of the panel - is the one thing the gesture strips genuinely
     * take away, because a drag starting in a strip is claimed. Such a node
     * may ask for its rectangle back.
     *
     * The bound is not here; it is in gesture.c, where the host test can see
     * it. This only marks the node. The recogniser honours the mark on the
     * left and right strips and ignores it on the top and bottom ones,
     * because home and settings are how a person leaves an app that has gone
     * wrong and an app that could switch them off could trap somebody.
     *
     * The mark is an LVGL flag rather than an entry in a table of rectangles.
     * A table would have to be invalidated every time a screen was replaced,
     * and the first thing it would hold after a mid-gesture re-render is a
     * pointer to a deleted widget. A flag on the object is true exactly as
     * long as the object is. */
    /* Rule 17's exemption, hung on the widget so the tree dump can carry it
     * to a checker. Read straight off `node` rather than through P(): a note
     * is a statement about this node in the document, and a `when` patch that
     * could silently replace one class's stated reason with another's would
     * make the exemption harder to audit than no exemption at all. @req UI-5 */
    lumiv_t nt = lumiv_get(node, LUMIK_NOTE);
    if (lumiv_is_str(nt)) {
        unsigned nlen = 0;
        lumiv_span(nt, &nlen);
        if (nlen) {
            const char *note = name_of(c, nt);
            if (note)
                lv_obj_add_event_cb(o, note_carrier, LV_EVENT_DELETE, (void *) note);
        }
    }

    lumiv_t gx = P(c, node, LUMIK_GESTURE);
    if (lumiv_is_str(gx) && lumiv_vocab(gx) == LUMIVV_EXCLUDE) {
        lv_obj_add_flag(o, LV_OBJ_FLAG_USER_1);
        c->rep->excluded++;
    }

    apply_motion(c, o, node);

    /* This node's styling is complete and it has no children yet: the one
     * refresh that replaces the ~20 this file suppressed while writing them.
     * Nothing below may write a style to `o`. */
    batch_finish(o);

    if (container && t != LUMIVV_SPACER) build_children(c, o, node, flow);
    return o;
}

/* ------------------------------------------------------------- entry ------ */

/* A size class is a physical size, for the same reason a touch target is.
 *
 * These boundaries were pixel counts - compact below 360 px on the short side
 * - and that is the mistake lumilang/TOUCH.md rule 1 spends a whole table
 * refuting, made a second time in a second place. A pixel boundary is
 * calibrated to whichever panel the author had. It put the 1.43" round AMOLED
 * (466 px, 461 dpi: 26 mm across, room for three targets) in the same class
 * as a 7" dashboard, and it could not tell the 2.4" bench panel from the 3.5"
 * board this project owns:
 *
 *   320x240 @ 167 dpi   short side 36.5 mm    5.2 targets   compact
 *   480x320 @ 165 dpi   short side 49.2 mm    7.0 targets   was compact too
 *   800x480 @ 133 dpi   short side 91.7 mm   13.1 targets   regular + wide
 *   240x240 @ 265 dpi   short side 23.0 mm    3.3 targets   round + compact
 *   466x466 @ 461 dpi   short side 25.7 mm    3.7 targets   was *regular*
 *
 * Both boards this project owns came out `compact`, so every `when` patch a
 * document wrote for a bigger panel was dead on the only bigger panel here.
 * That is measurable rather than theoretical: the Samsung remote asks for
 * 9 mm rows once there is room, gets 7 mm rows at 480x320, and leaves 98 px -
 * 31% of the panel - empty underneath them. The one boundary that would have
 * fired was drawn where no panel is.
 *
 * So the ladder is stated in millimetres, in units of the 7 mm floor:
 *
 *   compact   the short side holds fewer than six targets   (< 42 mm)
 *   regular   six to fourteen                               (42-100 mm)
 *   wide      the long side holds more than fourteen        (> 100 mm)
 *
 * 100 mm is the old 600 px boundary restated at the stated default density,
 * so nothing changes class at the top end. 42 mm is the deliberate move, and
 * the only one: it is where 480x320 stops being a small panel.
 *
 * A panel that was told no density is graded against the 150 dpi default
 * (lumilang.h), which puts both boards on the same side of the boundary as their
 * measured density does - so the default costs a document nothing here.
 */
#define CLASS_COMPACT_MM  42.0
#define CLASS_WIDE_MM    100.0

static void resolve_classes(ctx_t *c, int32_t w, int32_t h)
{
    int32_t lo = w < h ? w : h, hi = w > h ? w : h;
    /* `round` is the one class that is not a function of the resolution, and
     * for a long time it was the one class nothing ever set: it was first in
     * CLASS_ORDER, documents could patch on it, and no display activated it.
     * A 466x466 round panel came out as regular,landscape. */
    c->active[0] = !strcmp(s_shape, "round");   /* round    */
    double lo_mm = lo * 25.4 / s_dpi, hi_mm = hi * 25.4 / s_dpi;
    c->active[1] = lo_mm < CLASS_COMPACT_MM;                     /* compact  */
    c->active[2] = lo_mm >= CLASS_COMPACT_MM && lo_mm <= CLASS_WIDE_MM;
    c->active[3] = hi_mm > CLASS_WIDE_MM;                        /* wide     */
    c->active[4] = h > w;                       /* portrait */
    c->active[5] = w >= h;                      /* landscape*/

    c->rep->classes[0] = '\0';
    for (int i = 0; i < N_CLASSES; i++) {
        if (!c->active[i]) continue;
        if (c->rep->classes[0]) strncat(c->rep->classes, ",", 2);
        strncat(c->rep->classes, CLASS_NAMES[i],
                sizeof(c->rep->classes) - strlen(c->rep->classes) - 1);
    }
}

/* The safe-area inset, in device pixels: the width of the system gesture
 * strips. @req UI-4
 *
 * Applied to the root of every document by default, which is the whole of
 * "defined once so all apps can use them". A plugin author does not opt in,
 * does not declare anything, and does not have to have heard of gestures; a
 * document written before any of this existed keeps its content out of the
 * strips because the renderer puts it there. The alternative - asking every
 * document to pad itself - is the version where the newest plugin decides
 * whether the panel's escapes work.
 *
 * A document that genuinely wants the whole panel says `"bleed": true`. The
 * settings sheet does, because it is not an app and is not competing with the
 * strips for anything. */
static int32_t s_safe_inset;

/* ------------------------------------------- what survives a rebuild ------ */

/* Where each scrolling view was left.
 *
 * A render builds a whole new widget tree, so without this every refresh
 * returns every list to the top. A plugin that republishes on a timer would
 * make a scrolling view unusable by construction: you scroll down, and two
 * seconds later you are back at the first row with no idea why. The offset
 * belongs to the person rather than to the document, so it is carried across
 * by id - which is also why a scrolling node needs one.
 *
 * Eight is not a budget anybody will meet: a screen with nine independent
 * scrolling views is a screen with a different problem.
 */
#define LUMILANG_MAX_SCROLL_KEEP 8
typedef struct { char id[24]; int32_t x, y; } scroll_pos_t;
static scroll_pos_t s_keep[LUMILANG_MAX_SCROLL_KEEP];
static int s_n_keep;

static void collect_scroll(lv_obj_t *o)
{
    const char *id = (const char *) lv_obj_get_user_data(o);
    if (id && *id && lv_obj_has_flag(o, LV_OBJ_FLAG_SCROLLABLE) &&
        s_n_keep < LUMILANG_MAX_SCROLL_KEEP) {
        int32_t x = lv_obj_get_scroll_x(o), y = lv_obj_get_scroll_y(o);
        if (x || y) {
            /* The id points into the document that is about to be freed. */
            snprintf(s_keep[s_n_keep].id, sizeof(s_keep[0].id), "%s", id);
            s_keep[s_n_keep].x = x;
            s_keep[s_n_keep].y = y;
            s_n_keep++;
        }
    }
    uint32_t n = lv_obj_get_child_count(o);
    for (uint32_t i = 0; i < n; i++) collect_scroll(lv_obj_get_child(o, i));
}

static void restore_scroll(lv_obj_t *o)
{
    const char *id = (const char *) lv_obj_get_user_data(o);
    if (id && *id && lv_obj_has_flag(o, LV_OBJ_FLAG_SCROLLABLE)) {
        for (int i = 0; i < s_n_keep; i++) {
            if (strcmp(s_keep[i].id, id)) continue;
            /* Bounded by LVGL: a list that got shorter between renders lands
             * at its new end rather than past it. */
            lv_obj_scroll_to_x(o, s_keep[i].x, LV_ANIM_OFF);
            lv_obj_scroll_to_y(o, s_keep[i].y, LV_ANIM_OFF);
            break;
        }
    }
    uint32_t n = lv_obj_get_child_count(o);
    for (uint32_t i = 0; i < n; i++) restore_scroll(lv_obj_get_child(o, i));
}

/* ------------------------------------- a refresh that changed nothing ----- */

/* What produced the screen that is up, so that rendering it again can be
 * nothing at all.
 *
 * lumilang_render() builds a new tree and deletes the old one every time it is
 * called, and a plugin that republishes on a timer calls it with the same
 * bytes over and over. That is not merely wasted work. If the rebuild lands
 * between a press and its release, the object the press went to no longer
 * exists when the release arrives and the tap is lost - measured at roughly
 * one tap in ten against a two-second republish, and presenting as "the
 * button did nothing" while the screen looked correct. A finger is far slower
 * than an injected click, so a person meets it more often than a test does.
 *
 * The narrow question - does an unchanged refresh need to rebuild at all -
 * has a clean answer here, and SPEC.md section 9 is what makes it clean: the
 * same document and the same state must produce identical pixels. So if the
 * document, the state, the geometry and the density are all unchanged and the
 * screen we built is still the one on the glass, the correct new screen is
 * the one already up, and the cheapest way to draw it is not to. That closes
 * the whole class of timer republishes, which is where this was measured.
 *
 * It does not close the general case, and saying so is part of the fix: a
 * refresh whose state genuinely changed still rebuilds and can still eat a
 * tap in flight. The remaining answers are to update bound values in place
 * instead of rebuilding, or to defer a rebuild while a press is unreleased,
 * and both are larger than this. This is the half that is certain.
 *
 * The retained text has a second job since the double-tree fix: it is what
 * lumilang_render() rebuilds the previous screen from when it has deleted that
 * screen to make room for a replacement and the replacement is then refused.
 * That makes it load-bearing for DEV-9 and not only a skip optimisation, and
 * it is why the text - and not the parsed document, which the widgets point
 * into and which goes with them - is what is kept. It lives on the system
 * heap, so holding it costs the LVGL pool nothing.
 */
static lv_obj_t *s_scr;                 /* the screen we loaded, or NULL */
static char *s_doc_txt, *s_state_txt;
static int32_t s_key_w, s_key_h, s_key_bar;
static int s_key_dpi;
static float s_key_scale;
static char s_key_shape[8];

static void layers_clear(void);

/* Defined beside the two statics it owns, several hundred lines below: the
 * parsed document and the parsed state. Everything else it releases is
 * declared above. */
static void forget_document(void);

/* The tracked screen has been deleted by somebody who is not lumilang_render():
 * the core loading a screen of its own at boot, or ui_wifi.c putting its
 * hand-built password page up over an app. A render never reaches this body -
 * both orderings in lumilang_render() clear s_scr before they delete the old
 * screen, exactly so that the swap stays adopt_screen()'s to make.
 *
 * So this is the one path on which the whole retained set stops describing
 * anything, and until DEV-3 it was also the one path that kept it anyway: the
 * live allocation set with no screen up was byte-identical to the set with the
 * screen up. That is 3-37 KB of internal DRAM held for a screen nobody is
 * looking at, and the worst case is the one that matters - ui_wifi's password
 * page comes up over an app at the moment of peak pool pressure.
 *
 * Safe because nothing that outlives this callback points into what it frees:
 *
 *  - the widgets do - build() hands a node's `id` straight to
 *    lv_obj_set_user_data() - and they are being deleted. Every
 *    LV_EVENT_DELETE callback this file installs was read and none of them
 *    reads the document: virt_free_cb() and free_transition() free their own
 *    user_data, note_carrier() and virt_item_cb() are `(void) e`, and
 *    on_layer_deleted() touches only s_layer_objs. So the order LVGL runs a
 *    screen's callback in relative to its children's does not matter here.
 *    The only reader of those ids is the tree dump, and it walks
 *    lv_screen_active(), which by now is somebody else's screen;
 *  - lumilang_render()'s DEV-9 restore path needs s_doc_txt, and it is reached
 *    only when `old == s_scr`, which is already false here: s_scr is NULL and
 *    old is not. Freeing the text cannot remove a restore that could have
 *    happened;
 *  - fast_patch()'s table holds pointers into the parsed document, so the
 *    table stops being valid at exactly the moment the document does. Its
 *    guard already tests s_doc_owned; s_lumip_valid is cleared as well because
 *    the invariant is "this table describes the screen on the glass" and there
 *    is no longer a screen;
 *  - s_last is not cleared: lumilang_report_t holds no pointer into the document
 *    (`classes` is an inline array), so the last report stays true, and a dump
 *    of a screen that is gone is a separate question from this one.
 */
static void on_screen_deleted(lv_event_t *e)
{
    if (lv_event_get_target(e) == s_scr) {
        s_scr = NULL;
        /* The layers belong to the document that just went; a layer left on
         * the top layer over a screen the core loaded would be an overlay
         * with nothing under it. */
        layers_clear();
        forget_document();
    }
}

static bool same_txt(const char *a, const char *b)
{
    if (!a || !b) return a == b;
    return !strcmp(a, b);
}

static char *dup_txt(const char *s)
{
    if (!s) return NULL;
    size_t n = strlen(s) + 1;
    char *c = malloc(n);
    if (c) memcpy(c, s, n);
    return c;                            /* NULL on failure: no skip, no harm */
}

/* The last successful render's report, for whoever has to describe the screen
 * afterwards. A copy rather than the caller's pointer: the caller owns a
 * stack variable and it is gone by the time a dump is taken. */
static lumilang_report_t s_last;
static bool s_have_last;

const lumilang_report_t *lumilang_last_report(void)
{
    return s_have_last ? &s_last : NULL;
}

void lumilang_set_safe_inset(int px)
{
    s_safe_inset = px > 0 ? px : 0;
}

int lumilang_safe_inset(void)
{
    return (int) s_safe_inset;
}

static int32_t s_bar_inset;

void lumilang_set_bar_inset(int px)
{
    s_bar_inset = px > 0 ? px : 0;
}

int lumilang_bar_inset(void)
{
    return (int) s_bar_inset;
}

/* Told, like the shape, because the renderer cannot derive it and the dump
 * has to report it: a checker grading a screen has to know whether the
 * bottom of the glass is a bar, a pill, or strips. */
static char s_nav[8] = "gesture";

void lumilang_set_nav(const char *mode)
{
    if (mode && (!strcmp(mode, "gesture") || !strcmp(mode, "buttons") ||
                 !strcmp(mode, "edge"))) {
        snprintf(s_nav, sizeof(s_nav), "%s", mode);
    }
}

const char *lumilang_nav(void)
{
    return s_nav;
}

/* ----------------------------------------------------------- layers ------- */

/* A document's overlays: `layers`, each a sheet on lv_layer_top() with a
 * scrim behind it, the same construction ui_settings.c uses for the panel's
 * own sheet and for the same reasons - it survives the screen being
 * replaced, and an app repainting under it does not disturb it.
 *
 * Two things are decided here rather than left to the document. The first
 * is that a layer is modal: the scrim is clickable, so a press outside the
 * sheet stops at the scrim rather than reaching the app, and that is true
 * whether or not the scrim does anything with the press. The other reading -
 * a layer you can tap through - is a tooltip, and a tooltip on a wall panel
 * is a control somebody will hit by accident. The second is that showing and
 * dismissing a layer are state changes: the layer's `hidden` binding says
 * whether it is up, and the scrim of a `tap-outside` layer emits the layer's
 * dismiss verb for the plugin to answer by changing that state. A layer that
 * hid itself locally would be a screen the state does not describe, which is
 * the section 9 promise broken - and it would come straight back on the next
 * refresh anyway, because the state still says it is up.
 *
 * What the system gestures do over a layer is not decided here at all. The
 * recogniser wraps the pointer below LVGL (panel_gesture.c), so a stroke from
 * an edge is claimed whatever is on the top layer; a modal with
 * `dismiss: none` still lets back and home reach the runtime, and the
 * double-back rule there is what makes that a guarantee rather than a
 * courtesy. TOUCH.md's modal rule is that sentence.
 *
 * Four layers because a document with five stacked overlays has the same
 * problem as one with nine scrolling views. Later layers draw over earlier
 * ones; the panel's own sheet and navigation bar are raised above all of
 * them by their owners. */
#define LUMILANG_MAX_LAYERS 4
static lv_obj_t *s_layer_objs[LUMILANG_MAX_LAYERS];
static void style_ground(lv_obj_t *o);
static int s_n_layers;

static void on_layer_deleted(lv_event_t *e)
{
    lv_obj_t *o = lv_event_get_target_obj(e);
    for (int i = 0; i < LUMILANG_MAX_LAYERS; i++) {
        if (s_layer_objs[i] == o) s_layer_objs[i] = NULL;
    }
}

static void layers_clear(void)
{
    for (int i = 0; i < LUMILANG_MAX_LAYERS; i++) {
        if (s_layer_objs[i]) { lv_obj_delete(s_layer_objs[i]); batch_rearm(NULL); }
        s_layer_objs[i] = NULL;
    }
    s_n_layers = 0;
}

/* The scrim's one-line statement for the tree dump, so uicheck can tell a
 * modal's deliberate blocking from a row that swallows a tap. */
static const char *SCRIM_NOTE_NONE   = "layer scrim: modal, dismiss none";
static const char *SCRIM_NOTE_BUTTON = "layer scrim: modal, dismiss by a button in the sheet";
static const char *SCRIM_NOTE_TAP    = "layer scrim: modal, tap outside emits the dismiss verb";

/* @req UI-8 */
static void build_layers(ctx_t *c, lumiv_t doc, int32_t disp_w, int32_t disp_h,
                         int32_t inset)
{
    lumiv_t layers = lumiv_get(doc, LUMIK_LAYERS);
    if (!lumiv_is_arr(layers)) return;
    /* Layers are off the patch path too. Their widgets are not on the screen
     * - they are on lv_layer_top(), owned by s_layer_objs and torn down by
     * layers_clear() - so "the screen we built is the one on the glass" says
     * nothing about whether they are still there. Their `hidden` binding is
     * state-driven and structural in any case, so most layered documents
     * would fall back on the condition alone; this makes it all of them. */
    if (c->record) lumip_off();
    LUMIV_FOREACH(l, layers) {
        lumiv_t hid = lumiv_get(l, LUMIK_HIDDEN);
        if (lumiv_ok(hid) && (lumiv_is_true(hid) || truthy(c, hid))) continue;
        lumiv_t root = lumiv_get(l, LUMIK_ROOT);
        lumiv_t idv = lumiv_get(l, LUMIK_ID);
        if (!lumiv_is_obj(root) || !lumiv_is_str(idv)) {
            ESP_LOGW(TAG, "a layer needs an id and a root");
            c->rep->ignored_props++;
            continue;
        }
        /* A layer's id is used four times below - the holder's user_data and
         * two composed names - so it is decoded once, into a buffer sized by
         * what those names can hold. */
        char lid[32];
        lumiv_text(idv, lid, sizeof lid);
        if (s_n_layers >= LUMILANG_MAX_LAYERS) {
            ESP_LOGW(TAG, "layer '%s' not built; %d is the bound", lid,
                     LUMILANG_MAX_LAYERS);
            c->rep->ignored_props++;
            continue;
        }
        lumiv_t av = lumiv_get(l, LUMIK_ANCHOR), dv = lumiv_get(l, LUMIK_DISMISS);
        int anchor  = lumiv_is_str(av) ? lumiv_vocab(av) : (int) LUMIVV_CENTER;
        int dismiss = lumiv_is_str(dv) ? lumiv_vocab(dv) : (int) LUMIVV_NONE;

        /* The holder: the glass a layer may use - the panel minus the
         * navigation bar - and, inside it, the safe-area inset, so a sheet's
         * controls land out of the strips the way an app's do. */
        lv_obj_t *hold = batch_rearm(lv_obj_create(lv_layer_top()));
        lv_obj_remove_style_all(hold);
        lv_obj_set_pos(hold, 0, 0);
        lv_obj_set_size(hold, disp_w, disp_h - s_bar_inset);
        lv_obj_set_style_pad_all(hold, inset, LV_PART_MAIN);
        lv_obj_remove_flag(hold, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
        /* The layer's own id, from the name arena like a node's: the tree dump
         * reads it back off the widget long after this returns. */
        const char *hid_name = name_of(c, idv);
        if (hid_name) lv_obj_set_user_data(hold, (void *) hid_name);
        lv_obj_add_event_cb(hold, on_layer_deleted, LV_EVENT_DELETE, NULL);
        batch_finish(hold);
        s_layer_objs[s_n_layers++] = hold;

        lv_obj_t *scrim = batch_rearm(lv_obj_create(hold));
        lv_obj_remove_style_all(scrim);
        lv_obj_set_pos(scrim, -inset, -inset);
        lv_obj_set_size(scrim, disp_w, disp_h - s_bar_inset);
        lv_obj_set_style_bg_color(scrim, lumilang_token("bg"), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(scrim, LV_OPA_60, LV_PART_MAIN);
        lv_obj_add_flag(scrim, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_remove_flag(scrim, LV_OBJ_FLAG_SCROLLABLE);
        const char *note = SCRIM_NOTE_NONE;
        if (dismiss == LUMIVV_TAP_OUTSIDE) {
            lumiv_t on = lumiv_get(l, LUMIK_ON);
            const char *verb = lumiv_ok(on)
                ? action_verb(c, scrim, lumiv_get(on, LUMIK_DISMISS)) : NULL;
            if (verb) {
                lv_obj_add_event_cb(scrim, on_tap, LV_EVENT_CLICKED, (void *) verb);
                note = SCRIM_NOTE_TAP;
            } else {
                ESP_LOGW(TAG, "layer '%s': dismiss tap-outside with no on.dismiss verb",
                         lid);
                c->rep->ignored_props++;
            }
        } else if (dismiss == LUMIVV_BUTTON) {
            note = SCRIM_NOTE_BUTTON;
        }
        lv_obj_add_event_cb(scrim, note_carrier, LV_EVENT_DELETE, (void *) note);
        /* Named after its layer so the dump ties the two together. */
        static char scrim_ids[LUMILANG_MAX_LAYERS][32];
        snprintf(scrim_ids[s_n_layers - 1], 32, "%.25s.scrim", lid);
        lv_obj_set_user_data(scrim, scrim_ids[s_n_layers - 1]);
        batch_finish(scrim);

        /* The sheet: the document's ground, positioned by anchor and nothing
         * else. Top and bottom sheets span the width and hug their content;
         * a centred one takes 80% of the width, because a hugging sheet with
         * a filling root is a circular size LVGL resolves to nothing; fill
         * takes it all. */
        lv_obj_t *sheet = batch_rearm(lv_obj_create(hold));
        style_ground(sheet);
        /* Clickable, and deliberately so: a press on the sheet's own padding
         * has to stop at the sheet. With CLICKABLE stripped - the rule for
         * every other container - it fell through to the scrim, and on a
         * tap-outside layer a finger that landed a few pixels beside a key,
         * well inside the sheet, dismissed the whole sheet. uicheck knows
         * the sheet by its `.sheet` name and does not grade it as the inert
         * clickable container rule 2 is about. */
        lv_obj_add_flag(sheet, LV_OBJ_FLAG_CLICKABLE);
        static char sheet_ids[LUMILANG_MAX_LAYERS][32];
        snprintf(sheet_ids[s_n_layers - 1], 32, "%.25s.sheet", lid);
        lv_obj_set_user_data(sheet, sheet_ids[s_n_layers - 1]);
        if (anchor == LUMIVV_TOP) {
            lv_obj_set_size(sheet, lv_pct(100), LV_SIZE_CONTENT);
            lv_obj_align(sheet, LV_ALIGN_TOP_MID, 0, 0);
        } else if (anchor == LUMIVV_BOTTOM) {
            lv_obj_set_size(sheet, lv_pct(100), LV_SIZE_CONTENT);
            lv_obj_align(sheet, LV_ALIGN_BOTTOM_MID, 0, 0);
        } else if (anchor == LUMIVV_FILL) {
            lv_obj_set_size(sheet, lv_pct(100), lv_pct(100));
            lv_obj_align(sheet, LV_ALIGN_TOP_MID, 0, 0);
        } else {
            lv_obj_set_size(sheet, lv_pct(80), LV_SIZE_CONTENT);
            lv_obj_align(sheet, LV_ALIGN_CENTER, 0, 0);
        }
        lv_obj_set_style_max_height(sheet, lv_pct(100), LV_PART_MAIN);
        batch_finish(sheet);
        build(c, sheet, root, FLOW_NONE);
        c->rep->layers++;
    }
}

/* --------------------------------------------------------------- budget --- */

/* What a document will cost: how many widgets, and how many bytes of pool.
 *
 * The count and the cost come out of one cost_walk on purpose. They were two
 * numbers derived from the same tree by two functions, and the comment on the
 * first one warned that the count had to agree with lumilang/lumilangcheck.py or the
 * check was theatre; a second cost_walk that could disagree with the first would be
 * the same failure one level closer in.
 *
 * The count is lumilangcheck's count_nodes() transliterated - a node is one
 * widget, a template under `each` is built once per item of the realised
 * window (see virt_window() and the note in cost_walk()) because that is what
 * the pool sees, and a layer costs its holder, its scrim and its sheet before
 * its first node.
 *
 * It counts the document rather than the size class, which is deliberately
 * pessimistic: a `when` patch may hide a subtree on this panel, and counting
 * the branch not taken means the budget is the same number on every panel in
 * the fleet. A ceiling that moved with the geometry would be a ceiling nobody
 * could state. @req CAP-1 */

/* Bytes of pool one widget of each kind occupies - measured, not averaged.
 *
 * `800` for every kind was wrong in both directions at once, which is how a
 * safety margin came to cost more than it protected: it is about twice what a
 * label or a container costs, and it is *under* what a fully styled slider
 * costs (804 measured). So the arithmetic, not the pool, is what refused the
 * densest screen in this tree its redraw - a 40-widget keypad charged 32,000
 * bytes against 26,936 free, when the widgets themselves measure 18,712. Every
 * number below is the delta over forty nodes of that kind, on the host tier,
 * with every style property a document may carry set on every one of them:
 *
 *   python3 plugin/host/harness.py render APP --doc DOC --no-tree \
 *           --size 480x320 --nav buttons
 *
 * which prints an @@MEM line before and after the render. Geometry does not
 * move them - the same probe at 320x240 and 466x466 gives the same bytes -
 * and the host is 64-bit, so each is an over-estimate of the same widget on a
 * 32-bit target. Over-estimating is the safe direction and this table keeps
 * about a tenth in hand on top: the cost of refusing a render that would have
 * fitted is a screen that did not change, and the cost of admitting one that
 * does not fit is a panel in LV_ASSERT_MALLOC's `while (1)`. */
static size_t node_bytes(int t)
{
    switch (t) {
    case LUMIVV_SPACER: return 384;   /* 328 measured */
    case LUMIVV_ROW: case LUMIVV_COL: case LUMIVV_BOX:
                     return 416;   /* 360 - a row's flex costs more than a
                                      plain box's 312 */
    case LUMIVV_LABEL:  return 512;   /* 448, plus the text below */
    case LUMIVV_BUTTON: return 640;   /* 565 for the button itself; the label it
                                      centres is a widget of its own and is
                                      charged as one */
    case LUMIVV_BAR:    return 704;   /* 615 */
    case LUMIVV_ARC:    return 736;   /* 668 */
    case LUMIVV_TOGGLE: return 800;   /* 735 */
    case LUMIVV_SLIDER: return LUMILANG_NODE_BYTES_MAX;   /* 804 */
    default:
        /* A type this build does not know, or no `t` at all. build() falls
         * back to a container, but a document written against a newer
         * renderer is exactly the case where guessing low is unaffordable. */
        return LUMILANG_NODE_BYTES_MAX;
    }
}

/* A label copies its text into the pool, so the string is part of the cost.
 * A binding is charged a line's worth because its value is not known here and
 * will not be until the state arrives.
 *
 * The span's length is the byte cost, which is what strlen() answered before -
 * and it is an over-estimate rather than an under-estimate for a string
 * carrying JSON escapes, since `\n` is two bytes in the document and one in
 * the label. Over-estimating is the direction CAP-1 requires. */
static size_t text_bytes(lumiv_t text)
{
    if (lumiv_is_str(text)) {
        unsigned len = 0;
        lumiv_span(text, &len);
        return (size_t) len + 1;
    }
    return lumiv_ok(text) ? 64 : 0;
}

/* What a grid cell costs the pool, over the same child in a row.
 *
 * A cell is not a widget: lv_obj_set_grid_cell() creates nothing and writes six
 * local style properties on the child that is already there. So the measurement
 * is a resize of an allocation, not a new one, and `used_cnt` in the @@MEM line
 * does not move at all - 327 objects either way.
 *
 * Measured the way node_bytes() above was, forty children of one container at
 * 480x320 with `--nav buttons`, once with `cols: 4` and once with `wrap: true`:
 *
 *   wrap   open used 24,144, boot 12,856 -> 11,288 for 41 nodes
 *   cols   open used 26,008, boot 12,856 -> 13,152 for 41 nodes
 *
 * 1,864 bytes over forty cells, so 47 each on the 64-bit host, where a style
 * value is 8 bytes and a property 2: (8 + 2) x 6 is 60 before the allocator
 * rounds and after whatever local style the child already had. On a 32-bit
 * target the same six properties are (4 + 2) x 6 = 36. 64 is the number
 * charged, which keeps the same tenth in hand the rest of this table does.
 *
 * It is charged rather than left to that tenth because the tenth is what the
 * table is careful about, and a grid that quietly spent it would be the same
 * unstated cost this file's header is about. A four-column keypad of sixteen
 * keys is 1,024 bytes of cells - and it saves the four container widgets and
 * 1,664 bytes that four nested rows would have cost, so a grid is cheaper than
 * the arrangement it replaces as well as being the one that survives a
 * different panel. */
#define LUMILANG_GRID_CELL_BYTES 64

/* Does this one declaration - a node, or one style class - state `cols`?
 *
 * Its own property or any of its `when` patches, whatever size class that
 * patch is for, because the budget counts the document and not the panel: a
 * ceiling that moved with the geometry would not be a ceiling anybody could
 * state, which is the same sentence cost_walk()'s header already carries
 * about `when`.
 *
 * Reading the patches is a DELIBERATE behaviour change and not a side effect
 * of UI-19: a `cols` written only under a breakpoint used to buy its grid
 * cells for nothing, and closing that under-charge is the direction CAP-1
 * asks budget_check() to err in. Some documents therefore cost a little more
 * than they did, and none costs less. @req CAP-1 */
static bool states_cols(lumiv_t obj)
{
    if (lumiv_is_num(lumiv_get(obj, LUMIK_COLS))) return true;
    LUMIV_FOREACH(patch, lumiv_get(obj, LUMIK_WHEN))
        if (lumiv_is_obj(patch) && lumiv_is_num(lumiv_get(patch, LUMIK_COLS)))
            return true;
    return false;
}

/* The same question for `wrap`.
 *
 * `true`, matching what build_children_inner() resolves `wrap` with, and not
 * mere presence of the key: a document that writes `wrap: false` says it does
 * not wrap, and charging it `max` for saying so would refuse long lists for
 * nothing. An absent key is LUMIN_NONE, which is not LUMIN_TRUE, so it needs no
 * separate test. @req CAP-1 @req UI-15 */
static bool states_wrap(lumiv_t obj)
{
    if (lumiv_is_true(lumiv_get(obj, LUMIK_WRAP))) return true;
    LUMIV_FOREACH(patch, lumiv_get(obj, LUMIK_WHEN))
        if (lumiv_is_obj(patch) && lumiv_is_true(lumiv_get(patch, LUMIK_WRAP)))
            return true;
    return false;
}

/* Ask `pred` of every class an `s` could name.
 *
 * Every branch of a conditional reference is followed, not the one the state
 * picks: the count has to be the same before the state arrives as after, for
 * exactly the reason cost_walk()'s `each` charge already gives - a ceiling
 * that depended on the state would not be a ceiling. @req CAP-1 @req UI-19 */
static bool ref_any(lumiv_t styles, lumiv_t ref, int depth, bool (*pred)(lumiv_t))
{
    if (!lumiv_ok(ref) || depth > LUMILANG_NODE_CLASSES) return false;
    if (lumiv_is_str(ref)) {
        unsigned len = 0;
        const char *nm = lumiv_span(ref, &len);
        lumiv_t st = lumiv_get_name(styles, nm, len);
        return lumiv_ok(st) && pred(st);
    }
    if (lumiv_is_arr(ref)) {
        LUMIV_FOREACH(r, ref)
            if (ref_any(styles, r, depth + 1, pred)) return true;
        return false;
    }
    if (lumiv_is_obj(ref) && lumiv_ok(lumiv_get(ref, LUMIK__)))
        return ref_any(styles, lumiv_get(ref, LUMIK_THEN), depth + 1, pred)
            || ref_any(styles, lumiv_get(ref, LUMIK_ELSE), depth + 1, pred);
    return false;
}

/* One key as the charge must see it, over the same places SPEC.md section 5
 * says the renderer reads it: the node, and every class the node names -
 * including a class an `s` inside a `when` patch swaps in.
 *
 * This is the half of UI-19 that is not a feature. `cols` and `wrap` became
 * keys a class may carry, and a cost model that kept reading them off the
 * node alone would charge a four-column grid nothing for its cells, and a
 * wrapping list a virtualised window it will never keep to, the moment a
 * document moved the key into a class - CAP-1's two counts diverging again,
 * in the direction that admits a document the pool cannot hold. @req CAP-1
 * @req UI-19 */
static bool cost_states(lumiv_t styles, lumiv_t node, bool (*pred)(lumiv_t))
{
    if (pred(node)) return true;
    if (!lumiv_ok(styles)) return false;
    if (ref_any(styles, lumiv_get(node, LUMIK_S), 0, pred)) return true;
    LUMIV_FOREACH(patch, lumiv_get(node, LUMIK_WHEN))
        if (lumiv_is_obj(patch) &&
            ref_any(styles, lumiv_get(patch, LUMIK_S), 0, pred)) return true;
    return false;
}

/* What cost_walk() needs to know about the document it is walking, worked out
 * once at the top of it.
 *
 * `any_cols`/`any_wrap` are the shortcut that keeps this arithmetic costing
 * what it cost before a class could carry either: no class in any document in
 * this tree states `cols` or `wrap` today, and for such a document the class
 * walk below cannot find anything, so it is not walked. It is a cache of a
 * question about the `styles` map, not about any node, which is why one
 * answer serves the whole walk. @req CAP-3 */
typedef struct {
    lumiv_t styles;
    bool any_cols, any_wrap;
} cost_ctx_t;

static bool any_class_states(lumiv_t styles, bool (*pred)(lumiv_t))
{
    LUMIV_FOREACH(st, styles)
        if (lumiv_is_obj(st) && pred(st)) return true;
    return false;
}

static void cost_ctx_init(cost_ctx_t *cc, lumiv_t styles)
{
    cc->styles = styles;
    cc->any_cols = any_class_states(styles, states_cols);
    cc->any_wrap = any_class_states(styles, states_wrap);
}

static bool cost_cols(const cost_ctx_t *cc, lumiv_t node)
{
    if (states_cols(node)) return true;
    return cc->any_cols && cost_states(cc->styles, node, states_cols);
}

/* Whether a virtualised `each` on this node could put more than one item on a
 * line, in which case its window is not virt_window() and it keeps the `max`
 * charge. `wrap` is reached through P() when the container is built, so a
 * document may set it on one size class only, or on a class the node names;
 * this counts the branch not taken, exactly as the section header says the
 * budget does, and that is the safe direction here - a `wrap` anywhere makes
 * the node dearer, not cheaper. (Contrast `t`, where reading the document
 * rather than the patch under-charges - the seam test_lumilang_algo.c records
 * rather than endorses.) @req UI-15 @req CAP-1 @req UI-19 */
static bool each_may_wrap(const cost_ctx_t *cc, lumiv_t node)
{
    if (states_wrap(node)) return true;
    return cc->any_wrap && cost_states(cc->styles, node, states_wrap);
}

static size_t cost_walk(const cost_ctx_t *cc, lumiv_t node, int *nodes)
{
    if (!lumiv_is_obj(node)) return 0;
    lumiv_t t = lumiv_get(node, LUMIK_T);
    int type = lumiv_is_str(t) ? lumiv_vocab(t) : -1;
    lumiv_t text = lumiv_get(node, LUMIK_TEXT);

    *nodes += 1;
    size_t own = node_bytes(type);
    if (type == LUMIVV_LABEL) own += text_bytes(text);

    /* A `button` or an `arc` carrying `text` is two widgets: build() centres a
     * label inside it and counts it in the report, and the pool pays for both.
     * Counting it as one under-counted a keypad in this tree by 67% - 24
     * document nodes, 40 widgets - which is the shape of screen the budget
     * exists for. Counted even when the text is a binding that may resolve to
     * nothing: a ceiling that depended on the state would not be a ceiling. */
    if (lumiv_ok(text) && (type == LUMIVV_BUTTON || type == LUMIVV_ARC)) {
        *nodes += 1;
        own += node_bytes(LUMIVV_LABEL) + text_bytes(text);
    }

    lumiv_t kids = lumiv_get(node, LUMIK_CHILDREN);
    lumiv_t each = lumiv_get(node, LUMIK_EACH);
    if (lumiv_is_obj(each) && lumiv_is_arr(kids) && lumiv_len(kids)) {
        lumiv_t mx = lumiv_get(each, LUMIK_MAX);
        int max = lumiv_is_num(mx) ? lumiv_int(mx, LUMILANG_EACH_DEFAULT_MAX)
                                : LUMILANG_EACH_DEFAULT_MAX;
        if (max < 0) max = 0;

        /* The realised window, not `max`. This charged `max` because that is
         * what the eager builder built; the virtualised builder never builds
         * `max`, it builds what virt_resync() decides the viewport spans plus
         * `margin` either side, and that window is all the pool ever holds.
         *
         * Why this cannot under-estimate, which is the whole difficulty:
         * budget_check() runs before anything is built, so the window cannot
         * be measured here - `pitch` comes from laying out one template copy
         * and `viewport` from the container's own layout, and neither exists
         * yet. A bound that predicted them and predicted low would admit a
         * document that exhausts the pool while drawing, which is strictly
         * worse than refusing a list. So the window is not predicted: it is
         * declared by virt_window() and *enforced* by virt_resync(), which
         * will not realise more than the same call returns. The charge and
         * the realisation cannot disagree because they are one number with
         * two callers. @req UI-15 @req CAP-1 */
        int charged = max;
        if (!each_may_wrap(cc, node)) {
            lumiv_t ov = lumiv_get(each, LUMIK_OVERFLOW);
            bool paged = lumiv_is_str(ov) && lumiv_vocab(ov) == LUMIVV_PAGE;
            lumiv_t mg = lumiv_get(each, LUMIK_MARGIN);
            int margin = lumiv_is_num(mg) ? lumiv_int(mg, 0)
                       : (paged ? 0 : LUMILANG_LAZY_MARGIN_ROWS);
            int win = virt_window(margin);
            if (win < charged) charged = win;
        }

        int one = 0;
        size_t each_bytes = cost_walk(cc, lumiv_at(kids, 0), &one);
        if (cost_cols(cc, node))
            each_bytes += LUMILANG_GRID_CELL_BYTES;
        *nodes += one * charged;
        return own + (size_t) charged * each_bytes;
    }

    /* Every direct child of a grid carries a cell. Counted off the document's
     * `cols` rather than off the resolved size class, for the reason the
     * header gives: a ceiling that moved with the geometry would not be a
     * ceiling anybody could state. */
    size_t cell = cost_cols(cc, node) ? LUMILANG_GRID_CELL_BYTES : 0;

    LUMIV_FOREACH(k, kids) own += cost_walk(cc, k, nodes) + cell;
    return own;
}

/* The whole document: the screen it is built on, its root, and its layers. */
static size_t cost_doc(lumiv_t doc, int *nodes)
{
    *nodes = 0;
    cost_ctx_t cc;
    cost_ctx_init(&cc, lumiv_get(doc, LUMIK_STYLES));
    size_t bytes = LUMILANG_SCREEN_BYTES
                 + cost_walk(&cc, lumiv_get(doc, LUMIK_ROOT), nodes);
    LUMIV_FOREACH(l, lumiv_get(doc, LUMIK_LAYERS)) {
        *nodes += 3;
        bytes += 3 * node_bytes(LUMIVV_BOX)
               + cost_walk(&cc, lumiv_get(l, LUMIK_ROOT), nodes);
    }
    return bytes;
}

static int s_max_nodes;

void lumilang_set_max_nodes(int n)
{
    s_max_nodes = n > 0 ? n : 0;
}

int lumilang_max_nodes(void)
{
    if (s_max_nodes > 0) {
        return s_max_nodes;
    }
    /* Derived from the pool this build actually has - once, and then kept.
     * A constant here would be a second copy of a number the linker already
     * knows, and the wrong copy on the first board with more memory.
     *
     * Kept rather than re-derived because lv_mem_monitor()'s total_size is not
     * constant: it is the sum of the allocator's blocks and it shrinks as the
     * pool fills, 61,896 bytes on an idle panel against 57,848 with a busy
     * screen up. Re-deriving gave a "stated ceiling" that wandered between 79
     * and 71 while nothing about the board changed, which is not a ceiling.
     *
     * It is the cheapest widget that sets it, so the number means what CAP-1
     * says it means: the maximum widgets a screen can hold, whatever they are.
     * It is a bound and not a budget, and it is deliberately not reachable:
     * the same pool holds the navigation bar, the sheet on the top layer and
     * the transient the draw needs, so nothing gets all of it. The byte check
     * below is what actually decides, and lumilang_fit_nodes() - which sees what
     * that chrome has already taken - is what a document should be written
     * against. */
    static int s_derived;
    if (s_derived == 0) {
        lv_mem_monitor_t m;
        lv_mem_monitor(&m);
        int derived = (int) (m.total_size / LUMILANG_NODE_BYTES_MIN);
        s_derived = derived > 0 ? derived : 1;
    }
    return s_derived;
}

int lumilang_fit_nodes(void)
{
    lv_mem_monitor_t m;
    lv_mem_monitor(&m);
    size_t free_now = m.free_size > LUMILANG_POOL_RESERVE
                          ? m.free_size - LUMILANG_POOL_RESERVE : 0;
    return (int) (free_now / LUMILANG_NODE_BYTES_TYPICAL);
}

/* One parsed document, and what the budget already knows about it.
 *
 * Everything that can refuse a document without looking at the pool happens
 * in parse_doc(): the parse, the version, and CAP-1's stated ceiling. Those
 * refusals are the same on an empty panel as on a busy one, and lumilang_render()
 * needs to know about them before it has given anything up - a document that
 * cannot be built at all must cost a log line and nothing on the glass. The
 * live check, which depends on what is free at that moment, stays in
 * budget_check() and runs where the pool is what it will be when the widgets
 * are made. */
/* An luminode document is a node array OVER a text it does not own, so the text
 * and the tree are one unit and this struct is where that becomes true.
 * cJSON copied every string, so the text was free to go the moment the parse
 * returned and lumilang_render() duplicated it separately, afterwards, for a
 * different reason (#190's skip, and DEV-9's restore). Here it is the parse's
 * own input, kept for as long as the tree is, and duplicated ONCE at the top
 * instead of once at the top and again at the bottom. */
typedef struct {
    char        *doc_txt, *state_txt;   /* owned; the trees point into them */
    luminode_doc_t *doc, *state;
    names_t     *names;         /* the ids, notes and verbs the widgets keep */
    size_t need;                /* what the widgets will cost, in pool bytes */
    int nodes;                  /* how many of them */
} parsed_t;

/* Refuse a document that will not fit, before anything is built.
 *
 * Two questions, and a document has to pass both. The stated ceiling is what
 * CAP-1 asks to be "documented and enforced" and it does not move: a
 * document over it is over it on an empty panel too, and is a bug in whoever
 * sent it - parse_doc() asks that one, before lumilang_render() has touched the
 * glass. The live headroom is what actually failed here - three OS screens
 * that fit, plus a keypad that fits, that did not fit together - and it moves
 * with whatever else is on the glass.
 *
 * The live one is the *effective* ceiling. It used to be roughly half the
 * stated one, because lumilang_render() built the replacement screen before
 * deleting the one it replaced and a document redrawing itself was charged
 * against a pool that still held the copy on the glass. It no longer is:
 * lumilang_render() deletes a screen it can put back before building its
 * replacement, so this check sees the pool without the old tree, and what a
 * redraw has to fit is the chrome plus the reserve - see lumilang_render() for
 * the ordering and what it costs on the refusal path. lumilang_fit_nodes() still
 * answers with what is free *now*, which is the right number for a document
 * going up beside the screen (a sheet) and a conservative one for a redraw.
 *
 * The reserve is not padding. This returns with the widgets built and the
 * frame not yet drawn, and drawing takes pool too - measured at 768 bytes of
 * transient on this tree, near enough independent of what is on the screen. A
 * document admitted with nothing at all to spare would build and then halt in
 * the draw, which is the same `while (1)` reached by a later route. */
/* Screens that would otherwise be torn down whole when navigation replaces
 * them, plug.c and lumilang_render() together leave nothing cached: the
 * outgoing tree is deleted before the new one needs its pool. The one
 * exception is a container a screen builds once and only ever hides -
 * ui_settings.c's pull-down sheet, today - which is a genuine resident cost
 * that this file has no business reaching into by name. A screen that owns
 * one registers an eviction callback here instead; lumilang.c stays the generic
 * side of that relationship and screens stay the specific side, same as
 * every other dependency in this file.
 *
 * The callback's job is to free whatever it can *without* disturbing a view
 * that is actually in front of the user right now - ui_settings.c's own
 * callback only cleans its sheet while the sheet is hidden, which is also
 * why it is safe for ui_settings.c to ask for the sheet's own re-render:
 * lumilang_render_into() has already emptied the container before budget_check()
 * runs, so an evictor that only acts while hidden finds nothing left to do
 * and does not evict the very content the caller is asking for. */
#define LUMILANG_EVICTABLE_MAX 4
static struct { const char *name; void (*evict)(void); } s_evictable[LUMILANG_EVICTABLE_MAX];
static int s_n_evictable;

void lumilang_register_evictable(const char *name, void (*evict)(void))
{
    if (!evict) return;
    for (int i = 0; i < s_n_evictable; i++) {
        if (s_evictable[i].evict == evict) return;   /* already registered */
    }
    if (s_n_evictable >= LUMILANG_EVICTABLE_MAX) {
        ESP_LOGE(TAG, "no evictable slot left for %s; %d is the bound",
                 name ? name : "?", LUMILANG_EVICTABLE_MAX);
        return;
    }
    s_evictable[s_n_evictable].name = name;
    s_evictable[s_n_evictable].evict = evict;
    s_n_evictable++;
}

static esp_err_t budget_check(const parsed_t *p)
{
    int nodes = p->nodes;
    size_t need = p->need;

    lv_mem_monitor_t m;
    lv_mem_monitor(&m);
    bool evicted = false;
    if (need + LUMILANG_POOL_RESERVE > m.free_size && s_n_evictable > 0) {
        /* Getting close is not yet the refusal. Ask everything registered to
         * give back what it is only holding onto as a cache, then measure
         * again once - not in a loop, because an evictor that cannot help
         * this document will not start helping on a second call, and a
         * refusal has to stay a bounded amount of work. */
        ESP_LOGW(TAG, "tight on pool for a %d-node document (%u needed, "
                      "%u free): trying %d registered evictor(s) before "
                      "refusing",
                 nodes, (unsigned) need, (unsigned) m.free_size,
                 s_n_evictable);
        for (int i = 0; i < s_n_evictable; i++) {
            s_evictable[i].evict();
        }
        lv_mem_monitor(&m);
        evicted = true;
    }
    if (need + LUMILANG_POOL_RESERVE > m.free_size) {
        ESP_LOGE(TAG, "refusing a %d-node document: its widgets cost about %u "
                      "bytes of pool and %u are free (%u%% used, largest block "
                      "%u), of which %u is reserved for the draw. This panel "
                      "has room for about %d more widgets right now. Nothing "
                      "was drawn and the screen that is up stays up.",
                 nodes, (unsigned) need, (unsigned) m.free_size,
                 (unsigned) m.used_pct, (unsigned) m.free_biggest_size,
                 (unsigned) LUMILANG_POOL_RESERVE, lumilang_fit_nodes());
        return ESP_ERR_NO_MEM;
    }
    if (evicted) {
        ESP_LOGI(TAG, "eviction freed enough pool for the %d-node document: "
                      "%u now free", nodes, (unsigned) m.free_size);
    }
    return ESP_OK;
}

/* The ground a document is built on: the screen, or the container a sheet is
 * rendered into. Identical either way, so a sheet is themed like a screen. */
static void style_ground(lv_obj_t *o)
{
    lv_obj_set_style_bg_color(o, lumilang_token("bg"), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, LV_PART_MAIN);
    /* Unstyled text takes the document's `fg` token, not LVGL's theme grey.
     * Without this every label that did not name a style rendered dim, which
     * reads as a bug in the document rather than a missing default here. */
    lv_obj_set_style_text_color(o, lumilang_token("fg"), LV_PART_MAIN);
    lv_obj_set_style_text_font(o, font_role(scaled_role("body")), LV_PART_MAIN);
    lv_obj_set_style_border_width(o, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(o, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(o, 0, LV_PART_MAIN);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
}

static void parsed_free(parsed_t *p)
{
    luminode_free(p->doc);
    luminode_free(p->state);
    free(p->doc_txt);
    free(p->state_txt);
    names_free(&p->names);
    memset(p, 0, sizeof(*p));
}

/* @req CAP-1 @req FMT-2 */
static esp_err_t parse_doc(const char *doc_json, const char *state_json, parsed_t *p)
{
    memset(p, 0, sizeof(*p));
    if (!doc_json) return ESP_ERR_INVALID_ARG;

    p->doc_txt = dup_txt(doc_json);
    if (!p->doc_txt) return ESP_ERR_NO_MEM;

    luminode_err_t err = LUMINODE_OK;
    p->doc = luminode_parse(p->doc_txt, strlen(p->doc_txt), &err);
    if (!p->doc) {
        /* Named rather than reported as one undifferentiated refusal: luminode
         * separates "not well-formed" from "over a documented limit", and a
         * document that is 70 KB of valid JSON fails for a reason a person can
         * act on. cJSON answered both with NULL. */
        ESP_LOGE(TAG, "document refused: %s", luminode_strerror(err));
        parsed_free(p);
        return err == LUMINODE_E_NOMEM ? ESP_ERR_NO_MEM : ESP_ERR_INVALID_ARG;
    }

    lumiv_t doc = lumiv_of(p->doc, luminode_root(p->doc));
    lumiv_t ver = lumiv_get(doc, LUMIK_LUMILANG);
    if (lumiv_type(ver) != LUMIN_INT || lumiv_int(ver, 0) != 1) {
        ESP_LOGE(TAG, "unsupported document version");
        parsed_free(p);
        return ESP_ERR_NOT_SUPPORTED;
    }

    p->need = cost_doc(doc, &p->nodes);
    int limit = lumilang_max_nodes();
    if (p->nodes > limit) {
        ESP_LOGE(TAG, "refusing a %d-node document: this panel builds at most "
                      "%d widgets on one screen. Nothing was drawn and the "
                      "screen that is up stays up.",
                 p->nodes, limit);
        parsed_free(p);
        return ESP_ERR_NO_MEM;
    }

    /* Exactly the names this document's widgets will keep, and not a byte
     * more - see name_of(). Sized after the ceiling check, so a document that
     * is refused outright never allocates it. A document with no id, note or
     * verb needs nothing and gets nothing. */
    {
        size_t want = names_needed(p->doc);
        if (want) {
            p->names = names_new(want);
            if (!p->names) { parsed_free(p); return ESP_ERR_NO_MEM; }
        }
    }

    /* A state that will not parse is an absent state, which is what cJSON's
     * NULL already meant here, and lumilang_render() leans on that being decided
     * in exactly one place. */
    if (state_json) {
        p->state_txt = dup_txt(state_json);
        if (p->state_txt) {
            luminode_err_t serr = LUMINODE_OK;
            p->state = luminode_parse(p->state_txt, strlen(p->state_txt), &serr);
            if (!p->state)
                ESP_LOGW(TAG, "state not read: %s", luminode_strerror(serr));
        }
    }
    return ESP_OK;
}

/* The document and the state as values, for a ctx_t. The state's root is an
 * object of a SECOND document, which is the whole reason a value carries the
 * array it indexes. */
static lumiv_t parsed_doc(const parsed_t *p)
{ return p->doc ? lumiv_of(p->doc, luminode_root(p->doc)) : lumiv_none(); }

static lumiv_t parsed_state(const parsed_t *p)
{ return p->state ? lumiv_of(p->state, luminode_root(p->state)) : lumiv_none(); }

/* Build a parsed document into `parent`, insetting by `inset` unless the
 * document asks to bleed. The parsed document stays the caller's: the widgets
 * point into it for their ids, so on success the caller has to keep it alive
 * for as long as the widgets are, and decides where. */
static esp_err_t render_tree(lv_obj_t *parent, const parsed_t *p,
                             lumilang_report_t *report, int32_t inset,
                             bool with_layers, bool record)
{
    memset(report, 0, sizeof(*report));
    /* The per-render pools: instance ids and nav verbs are handed out from
     * the top of each build. */
    s_n_inst_ids = 0;
    s_n_navs = 0;
    s_n_virt = 0;
    /* P()'s one-node memo holds a pointer into the document that was parsed
     * for the *previous* render. What makes that pointer unsafe is address
     * reuse after a free, not the free itself: once the previous document is
     * released the allocator can hand the same address to a node of this one,
     * and a genuinely new node would then be answered from the old node's
     * cached `when` and key mask. Do not read this as "the previous document
     * is gone by now" - under the non-restorable ordering it is still alive
     * here and is released only after the replacement has loaded. Clearing at
     * the top of every build is what makes the memo correct under either
     * ordering without having to know which one is running. */
    p_forget();
    /* And, on the screen path only, the record of what this build resolved
     * out of the state. A sheet leaves it alone: it is not what
     * lumilang_render()'s patch would be patching, and clearing it here would
     * mean pulling down the settings sheet cost the screen its fast path. */
    if (record) {
        s_n_fp = 0;
        s_lumip_broken = false;
    }

    int32_t disp_w = lv_display_get_horizontal_resolution(NULL);
    int32_t disp_h = lv_display_get_vertical_resolution(NULL);

    /* Before anything is built: a refusal here has to cost nothing but a log
     * line. Whether the screen on the glass is still up at this point is
     * lumilang_render()'s decision, not this function's - see there. @req CAP-1 */
    esp_err_t fit = budget_check(p);
    if (fit != ESP_OK) return fit;

    lumiv_t doc = parsed_doc(p);
    ctx_t c = { .doc = p->doc,
                .styles = lumiv_get(doc, LUMIK_STYLES),
                .state = parsed_state(p),
                .names = p->names,
                .rep = report, .record = record };
    resolve_classes(&c, disp_w, disp_h);
    count_ignored_styles(&c, c.styles);

    /* From here to the batch_end() below, every lv_obj_set_style_*() writes
     * the property and sends no notification; the notifications are paid once
     * per object at the end. Nothing in this span reads computed geometry -
     * the `each` branch of build_children() only registers a virtualised
     * container, and realising it (virt_resync, which does read geometry)
     * happens in settle_virt() after this returns. */
    batch_begin();

    bool wants_bleed = lumiv_is_true(lumiv_get(doc, LUMIK_BLEED));
    report->inset = wants_bleed ? 0 : inset;
    /* Before the children are built, so the flow lays out inside it rather
     * than being pushed around by a padding that arrived afterwards. The
     * navigation bar comes off the bottom whether or not the document
     * bleeds: bleeding is permission to draw under the transparent strips,
     * and the bar is not transparent. */
    lv_obj_set_style_pad_all(parent, report->inset, LV_PART_MAIN);
    lv_obj_set_style_pad_bottom(parent, report->inset + s_bar_inset, LV_PART_MAIN);
    /* The screen (or the sheet's container) is a node like any other: these
     * two are the only styles this file writes to it, and it has no children
     * yet, so this is its batch_finish() and it costs a childless refresh
     * rather than a walk of the finished tree. */
    batch_finish(parent);

    lumiv_t root = lumiv_get(doc, LUMIK_ROOT);
    lv_obj_t *built = lumiv_ok(root) ? build(&c, parent, root, FLOW_NONE) : NULL;

    /* A payload that produced no nodes is what a silently-rejected document
     * looks like, and showing it would replace a working screen with a blank
     * one. Refused rather than displayed. @req DEV-5 */
    if (!built || report->nodes == 0) {
        /* The refusal path still closes the batch: whatever build() managed
         * before it gave up is the caller's to clean or delete, and it must
         * not be handed back with the display's style refreshing switched
         * off. @req DEV-9 */
        batch_end();
        return ESP_ERR_INVALID_RESPONSE;         /* refuse to show nothing */
    }
    if (with_layers) {
        /* The layers of the document being replaced come down here, past the
         * budget check, so that a render refused for budget while that
         * document is still on the glass leaves it there *with* its
         * overlays. A modal taken away by a render that never happened is
         * exactly the kind of half-state DEV-9 is about. */
        layers_clear();
        build_layers(&c, doc, disp_w, disp_h, report->inset);
    } else if (lumiv_ok(lumiv_get(doc, LUMIK_LAYERS))) {
        /* A sheet is already on the top layer; a layer over a sheet is a
         * stack nobody has needed and nothing here would order. */
        ESP_LOGW(TAG, "layers on a document rendered into a sheet are not built");
        report->ignored_props++;
    }
    batch_end();
    return ESP_OK;
}

/* The document behind the widgets currently on screen, and the state: a
 * verb bound from an each item points into the state, so it lives as long
 * as the widgets that can emit it. */
static luminode_doc_t *s_doc_owned, *s_state_owned;
/* The names its widgets kept, and the text both trees point into. All four
 * are one lifetime: see parsed_t. */
static names_t *s_names_owned;

/* Release everything the last render kept for a screen that no longer exists.
 * on_screen_deleted() is the only caller and its comment carries the argument
 * for why each of these four is safe to let go of there. Not used by
 * lumilang_render(), which frees the same things in a different order and keeps
 * the text: on that path the text is what DEV-9 rebuilds the previous screen
 * from. */
static void forget_document(void)
{
    luminode_free(s_doc_owned);
    luminode_free(s_state_owned);
    s_doc_owned = s_state_owned = NULL;
    names_free(&s_names_owned);
    free(s_doc_txt);
    free(s_state_txt);
    s_doc_txt = s_state_txt = NULL;
    s_lumip_valid = false;
}

/* Build a document onto `scr`, lay it out, and put each list back where the
 * person left it. The screen is the caller's - loaded or not, kept or
 * deleted - and on failure it may hold whatever build() managed before it
 * gave up, which the caller cleans or deletes. */
static esp_err_t build_screen(lv_obj_t *scr, const parsed_t *p, lumilang_report_t *report)
{
    esp_err_t err = render_tree(scr, p, report, s_safe_inset, true, true);
    if (err != ESP_OK) return err;
    /* Layout first, then put each list back where it was: scrolling to an
     * offset means nothing until the content has a height. */
    lv_obj_update_layout(scr);
    settle_virt();
    if (s_n_keep) restore_scroll(scr);
    return ESP_OK;
}

/* The bookkeeping that makes `scr` the screen this file is tracking: the
 * document its widgets point into, the report a dump reads, the geometry the
 * skip in lumilang_render() compares. Called once the screen is loaded and
 * built, never before.
 *
 * The document outlives the call, because the widgets point into it.
 *
 * build() hands each node's id straight to lv_obj_set_user_data() as a
 * pointer into the parsed document, and the widget tree dump reads it back
 * to name widgets. Freeing the document at the end of the render left every
 * one of those dangling: it happened to survive in lumilang-render/, where the
 * heap was quiet enough that the freed block was still readable, and it came
 * apart here the moment a plugin's init() allocated in between - `espsim
 * tree` reported widget names like "$E?$E?tle". A screen that has been
 * replaced no longer references the previous document, so that one goes. */
static void adopt_screen(lv_obj_t *scr, parsed_t *p, const lumilang_report_t *report)
{
    lv_obj_add_event_cb(scr, on_screen_deleted, LV_EVENT_DELETE, NULL);
    s_scr = scr;

    /* The recording is only worth anything once the tree it describes is the
     * tree on the glass, which is exactly here. A build that gave up halfway
     * left a partial table; it is never marked valid, because this line is
     * not reached. */
    s_lumip_valid = !s_lumip_broken;

    /* The tree, the text it points into and the names its widgets kept move
     * across together, because they are one lifetime - see parsed_t. This is
     * also where lumilang_render()'s second dup_txt() of the same two strings
     * used to happen, at the bottom of the function; there is one copy now
     * and it was made at the parse. */
    luminode_free(s_doc_owned);
    luminode_free(s_state_owned);
    names_free(&s_names_owned);
    free(s_doc_txt);
    free(s_state_txt);
    s_doc_owned   = p->doc;
    s_state_owned = p->state;
    s_doc_txt     = p->doc_txt;
    s_state_txt   = p->state_txt;
    s_names_owned = p->names;
    memset(p, 0, sizeof(*p));

    s_last = *report;
    s_have_last = true;

    s_key_w = lv_display_get_horizontal_resolution(NULL);
    s_key_h = lv_display_get_vertical_resolution(NULL);
    s_key_dpi = s_dpi;
    s_key_bar = s_bar_inset;
    s_key_scale = s_scale;
    snprintf(s_key_shape, sizeof(s_key_shape), "%s", s_shape);
}

/* The floor under DEV-9. The screen that was up has been deleted, its
 * replacement was refused, and the previous document would not go back up
 * either: the one thing left that is not a blank is to say so. Two objects,
 * which is what an all-but-empty pool can still afford, and a wrap so the
 * whole line is readable on a narrow panel. Nothing here is a screen anybody
 * wanted; it is what a technician reads instead of a dead device. */
static void reason_screen(lv_obj_t *scr, esp_err_t refused, esp_err_t restore)
{
    lv_obj_clean(scr);
    layers_clear();
    style_ground(scr);
    lv_obj_t *l = lv_label_create(scr);
    lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(l, LV_PCT(90));
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_label_set_text_fmt(l, "Screen refused: %s\nPrevious screen not restored: %s",
                          esp_err_to_name(refused), esp_err_to_name(restore));
    lv_obj_center(l);
}

/* The number a `value` binding resolves to, exactly as build() computes it:
 * the bound number, or the declared minimum when the state has nothing. The
 * range itself is the document's and does not move between two renders of the
 * same document text, so the patch never re-sets it. */
static int32_t bound_value(const ctx_t *c, lumiv_t val)
{
    lumiv_t n = bound(c, val);
    lumiv_t a = lumiv_get(val, LUMIK_MIN);
    int32_t min = lumiv_ok(a) ? lumiv_int(a, 0) : 0;
    return lumiv_is_num(n) ? lumiv_int(n, min) : min;
}

/* Re-resolve everything the last build read out of the state, and if the tree
 * a rebuild would produce is the same tree that is already up, move the
 * values that moved and nothing else.
 *
 * Returns false having changed NOTHING at all, so the caller can fall back to
 * the full rebuild with the glass exactly as it found it. That is why it is
 * two passes: every structural entry is checked before any setter is called.
 *
 * The previous value is read back off the widget rather than kept in the
 * entry, which is the same argument CAP-1 made when lumilang_report_t stopped
 * carrying a second copy of every node id: the widget already holds it, and a
 * second copy is a copy that can disagree. It is also more correct than a
 * snapshot would be - a slider dragged by a finger, or a switch tapped, has
 * moved away from what the state says, and a rebuild would have snapped it
 * back. Comparing against the widget snaps it back too.
 */
static bool fast_patch(luminode_doc_t *state, int *moved)
{
    /* The document is the RETAINED one, whose text the caller has just
     * checked is byte-identical to the incoming document; the state is the
     * one that was parsed a moment ago. This is the stored-handle-walked-
     * against-a-second-document case from inventory section 7.3, and the two
     * are separate fields rather than one, which is what makes `spec` safe as
     * a bare index. */
    ctx_t c = { .doc = s_doc_owned,
                .state = state ? lumiv_of(state, luminode_root(state)) : lumiv_none() };
    *moved = 0;

    for (int i = 0; i < s_n_fp; i++) {
        const lumip_entry_t *e = &s_fp[i];
        lumiv_t spec = lumiv_of(s_doc_owned, e->spec);
        if (e->kind == LUMIP_COND) {
            if (truthy(&c, spec) != e->was) return false;
        } else if (e->kind == LUMIP_TEXT_SUB) {
            /* This label exists only because the text was a string. If it is
             * not one now, a rebuild would not make the label at all, and a
             * patch cannot delete a widget it was told to write to. */
            if (!lumiv_is_str(bound(&c, spec))) return false;
        }
    }

    for (int i = 0; i < s_n_fp; i++) {
        const lumip_entry_t *e = &s_fp[i];
        lumiv_t spec = lumiv_of(s_doc_owned, e->spec);
        switch (e->kind) {
        case LUMIP_TEXT:
        case LUMIP_TEXT_SUB: {
            lumiv_t v = bound(&c, spec);
            char tb[LUMILANG_TEXT_MAX];
            const char *str = lumiv_is_str(v) ? lumiv_text(v, tb, sizeof tb) : "";
            if (strcmp(lv_label_get_text(e->obj), str)) {
                lv_label_set_text(e->obj, str);
                (*moved)++;
            }
            break;
        }
        case LUMIP_VALUE_ARC: {
            int32_t v = bound_value(&c, spec);
            if (lv_arc_get_value(e->obj) != v) {
                lv_arc_set_value(e->obj, v);
                (*moved)++;
            }
            break;
        }
        case LUMIP_VALUE_BAR: {
            int32_t v = bound_value(&c, spec);
            if (lv_bar_get_value(e->obj) != v) {
                lv_bar_set_value(e->obj, v, LV_ANIM_OFF);
                (*moved)++;
            }
            break;
        }
        case LUMIP_VALUE_SLIDER: {
            int32_t v = bound_value(&c, spec);
            if (lv_slider_get_value(e->obj) != v) {
                lv_slider_set_value(e->obj, v, LV_ANIM_OFF);
                (*moved)++;
            }
            break;
        }
        case LUMIP_VALUE_TOGGLE: {
            bool on = bound_value(&c, spec) != 0;
            if (lv_obj_has_state(e->obj, LV_STATE_CHECKED) != on) {
                lv_obj_set_state(e->obj, LV_STATE_CHECKED, on);
                (*moved)++;
            }
            break;
        }
        case LUMIP_DISABLED: {
            bool on = truthy(&c, spec);
            if (lv_obj_has_state(e->obj, LV_STATE_DISABLED) != on) {
                lv_obj_set_state(e->obj, LV_STATE_DISABLED, on);
                (*moved)++;
            }
            break;
        }
        default:
            break;
        }
    }
    return true;
}

/* The document arrives here as a string this firmware did not compile in, and
 * the widget tree is instantiated from it with no rebuild of anything. On the
 * bench that string comes off the wire (sim_control.c's LUMILANG verb); in the
 * product it is the view a composed plugin returns. @req DEV-2 */
esp_err_t lumilang_render(const char *doc_json, const char *state_json,
                       lumilang_report_t *report)
{
    /* The same contract lumilang_render_into() states: a public entry point that
     * writes through `report` from its first line onwards says so rather than
     * dereferencing NULL. @req DEV-2 */
    if (!report) {
        return ESP_ERR_INVALID_ARG;
    }

    int32_t disp_w = lv_display_get_horizontal_resolution(NULL);
    int32_t disp_h = lv_display_get_vertical_resolution(NULL);

    /* Nothing changed, so nothing is built. The geometry and density are part
     * of the comparison because they are not properties of the document: one
     * process rendering the same document at three sizes is exactly what the
     * host harness does, and a skip that ignored them would answer the second
     * size with the first size's screen.
     *
     * It is here and not in render_tree(), which is the one thing this merge
     * had to decide. render_tree() gained a second caller - lumilang_render_into()
     * draws the settings sheet with it - and a skip inside it answers a sheet
     * with "the screen is already correct", which is true and useless: the
     * sheet's container is a different parent and is still empty. Worse in the
     * other direction, the skip returns before *doc_out is set, so this
     * function would go on to load the blank screen it had just created and
     * delete the one that was on the glass. The skip is a property of *this*
     * path - same document, same state, same screen still loaded - so it lives
     * on this path. */
    memset(report, 0, sizeof(*report));
    /* The same address-reuse argument as render_tree()'s: this path can patch
     * or skip without ever reaching render_tree(), so the memo is cleared
     * here too rather than only where a build happens. */
    p_forget();

    /* "Is this the same document text?" is asked by both guards below - the
     * identical-render skip and the fast patch - and it is the one comparison
     * here whose cost is the length of the document rather than a word. Asked
     * twice it was the whole of the patch path's growth with document size:
     * at 4.7 KB (a 60-key pad) two passes are 1,902 of a 33,427-instruction
     * patched render, and the second pass is pure repetition, because nothing
     * between the two guards can change either side of it.
     *
     * So it is asked once. Measured, host tier, real LVGL, -Os, per
     * lumilang_render() on a state change (~/research/reports/
     * state-change-residual.md): value/1 41,339 -> 41,196, grid/24 29,997 ->
     * 29,526 (-1.57%), grid/60 33,427 -> 32,483 (-2.82%). Builds unchanged.
     * The saving is proportional to the document, so it grows with the
     * documents this renderer is being asked to draw. */
    const bool doc_same = same_txt(s_doc_txt, doc_json);

    if (s_scr && s_scr == lv_screen_active() && s_have_last &&
        s_key_w == disp_w && s_key_h == disp_h && s_key_dpi == s_dpi &&
        s_key_bar == s_bar_inset && s_key_scale == s_scale &&
        !strcmp(s_key_shape, s_shape) &&
        doc_same && same_txt(s_state_txt, state_json)) {
        *report = s_last;
        return ESP_OK;
    }

    /* The same document, a different state: patch the values that moved
     * rather than build the tree again. @req DEV-3
     *
     * Everything the skip above compares is compared here too, and for the
     * same reasons - a different geometry, density, scale, bar or shape is a
     * different screen, and `when` patches resolve off exactly those, so a
     * fast path that ignored them would answer the second size with the first
     * size's layout. What is dropped is only the state comparison, and what
     * is added is `s_lumip_valid`: the last build recorded a complete list of
     * what it read out of the state, and nothing in it was a construct this
     * cannot patch. `fast_patch()` then does the rest, or refuses.
     *
     * The document is NOT re-parsed - `s_doc_owned` is retained and every
     * recorded entry points into it - so the widgets' `user_data` ids stay
     * exactly as valid as they were. The state is parsed, adopted and the old
     * one freed, in the same order and with the same ownership adopt_screen()
     * uses.
     *
     * A malformed state falls through to the full path rather than being
     * treated as an absent one here. parse_doc() does treat it as absent, so
     * the screen comes out the same either way; taking the long way round
     * means there is one place that decides what a state that will not parse
     * means, and it is not this one. */
    if (s_lumip_valid && s_doc_owned && s_scr && s_scr == lv_screen_active() &&
        s_have_last &&
        s_key_w == disp_w && s_key_h == disp_h && s_key_dpi == s_dpi &&
        s_key_bar == s_bar_inset && s_key_scale == s_scale &&
        !strcmp(s_key_shape, s_shape) && doc_same) {
        /* The state's text is parsed into its own copy, because an luminode
         * tree points into the text it was parsed from and that text is what
         * s_state_txt has to be from here on. One copy, not two. */
        char *st_txt = state_json ? dup_txt(state_json) : NULL;
        luminode_doc_t *st = NULL;
        if (st_txt) st = luminode_parse(st_txt, strlen(st_txt), NULL);
        int moved = 0;
        if (st || !state_json) {
            if (fast_patch(st, &moved)) {
                luminode_free(s_state_owned);
                s_state_owned = st;
                free(s_state_txt);
                s_state_txt = st_txt;
                /* The setters marked boxes dirty; settle them now rather
                 * than at the next frame, so a tree dump taken straight after
                 * a render still describes the render that just happened.
                 * Cheap here in a way it is not after a build: LVGL lays out
                 * only what was invalidated, which is the label that changed
                 * and its ancestors.
                 *
                 * And not at all when no setter fired. A state whose changed
                 * keys are ones this document does not bind - a plugin
                 * republishing a big state for one field nobody draws - is a
                 * render with no work in it, and the layout walk is the whole
                 * of what is left to skip: it is a quarter of a patched clock
                 * render and three quarters of a patched keypad one. Nothing
                 * this call dirtied means nothing to settle; whatever an
                 * indev or a scroll dirtied is LVGL's next frame's business,
                 * exactly as it is between two renders today. */
                if (moved) lv_obj_update_layout(s_scr);
                /* The report of the screen that is up, which is what a build
                 * would have returned: the fallbacks above are exactly the
                 * cases in which a rebuild could have counted differently.
                 * See lumilang.h. */
                *report = s_last;
                return ESP_OK;
            }
            luminode_free(st);
        }
        /* Only reached when the patch was refused: the success path above
         * has already adopted `st_txt` and returned. */
        free(st_txt);
    }

    /* Parsed, versioned and counted before anything on the glass is touched:
     * a document that cannot be built on any panel is refused here for a log
     * line, in either ordering below. */
    parsed_t p;
    esp_err_t err = parse_doc(doc_json, state_json, &p);
    if (err != ESP_OK) return err;

    /* Where the person left each list, before the tree carrying it goes. */
    s_n_keep = 0;
    if (lv_screen_active()) collect_scroll(lv_screen_active());

    lv_obj_t *old = lv_screen_active();
    lv_obj_t *scr = lv_obj_create(NULL);
    style_ground(scr);

    /* Two orderings, and which one runs is decided by one question: can this
     * file put the screen on the glass back if the replacement is refused?
     *
     * It can when that screen is one it built and it still holds the text
     * the screen was built from - s_doc_txt and s_state_txt, on the system
     * heap and not in the pool. Then the old tree is deleted *first* and the
     * replacement is built into a pool that no longer holds it. That is the
     * common case - every app on this panel redraws itself on every
     * interaction - and it used to be the expensive one: with the old tree
     * resident while the new one was built, a redraw peaked at 60% more pool
     * than the screen it produced (measured on a 38-node keypad: 51,096 bytes
     * against a finished 31,872, 300 objects held twice), and deleting the
     * old tree out from under the new one left the pool a quarter fragmented
     * (`~/research/lumilang-lvgl-efficiency.md` section 2). If the replacement
     * is refused - which after the delete means it does not fit an all-but-
     * empty pool - the previous document is rebuilt from the held text, so
     * what is on the glass is still the last thing that worked. That keeps
     * DEV-9's guarantee on the retry path at the price of one rebuild, and
     * only a document that fits nowhere pays it. If even that rebuild fails,
     * the panel says so on the glass rather than showing nothing; that path
     * has never been reached, and reason_screen() exists so that it cannot
     * be a blank if it ever is. @req CAP-1 @req DEV-9
     *
     * It cannot when the screen is somebody else's - LVGL's default screen
     * at boot, a hand-built one in main.c - or when the text was not kept
     * (dup_txt() ran out of heap). Then the replacement is built beside the
     * old screen and the old one is deleted only once the new one has
     * loaded, exactly as before: a refusal leaves the glass untouched, and
     * main.c reads the screen's identity across a render to tell a refused
     * picker from a drawn one (the DEV-9 check at its boot), which this
     * ordering is what preserves. */
    bool restorable = old && old == s_scr && s_doc_txt;
    if (!restorable) {
        err = build_screen(scr, &p, report);
        if (err != ESP_OK) {
            parsed_free(&p);
            lv_obj_delete(scr);
            return err;
        }
        /* From here the replacement is going to happen, so the old screen
         * stops being the tracked one: on_screen_deleted() clears whatever
         * layers exist when a tracked screen dies, and the layers that exist
         * now are the new document's. */
        s_scr = NULL;
        lv_screen_load(scr);
        if (old && old != scr) lv_obj_delete(old);
    } else {
        /* The empty replacement is loaded before the old screen goes, so the
         * display is never without an active screen: LVGL answers a deleted
         * active screen by setting it to NULL, and nothing below wants to
         * meet that. The layers and the parsed document belonged to the tree
         * that just went, and nothing points into them any more. */
        s_scr = NULL;
        lv_screen_load(scr);
        lv_obj_delete(old);
        layers_clear();
        /* The trees go; the TEXT stays, because DEV-9's restore below
         * re-parses it. That is the one place the two halves of a parsed
         * document are deliberately not one lifetime, and it works because
         * luminode_free() does not touch the text it was handed. The name arena
         * goes with the tree: the widgets that held pointers into it were
         * deleted one line above. */
        luminode_free(s_doc_owned);
        luminode_free(s_state_owned);
        s_doc_owned = s_state_owned = NULL;
        names_free(&s_names_owned);

        err = build_screen(scr, &p, report);
        if (err != ESP_OK) {
            parsed_free(&p);
            /* Whatever build() managed before it gave up goes, and the
             * previous document goes back up in its place, laid out and
             * scrolled to where the person left it. @req DEV-9 */
            lv_obj_clean(scr);
            layers_clear();
            style_ground(scr);
            parsed_t q;
            lumilang_report_t back;
            esp_err_t restore = parse_doc(s_doc_txt, s_state_txt, &q);
            if (restore == ESP_OK) {
                restore = build_screen(scr, &q, &back);
                if (restore != ESP_OK) parsed_free(&q);
            }
            if (restore == ESP_OK) {
                ESP_LOGW(TAG, "the previous screen is back up (%d nodes) after "
                              "its replacement was refused (%s)",
                         back.nodes, esp_err_to_name(err));
                adopt_screen(scr, &q, &back);   /* the held text is still true */
            } else {
                ESP_LOGE(TAG, "the previous screen would not go back up either "
                              "(%s); saying so on the glass",
                         esp_err_to_name(restore));
                reason_screen(scr, err, restore);
                /* The text no longer describes a screen that fits, and the
                 * report no longer describes the glass. */
                free(s_doc_txt);
                free(s_state_txt);
                s_doc_txt = s_state_txt = NULL;
                s_have_last = false;
                s_lumip_valid = false;
                lv_obj_add_event_cb(scr, on_screen_deleted, LV_EVENT_DELETE, NULL);
                s_scr = scr;
            }
            return err;
        }
    }

    /* The text the skip and DEV-9's restore read is adopted here with the
     * tree it belongs to, rather than duplicated a second time from the
     * caller's strings. It is the same bytes and one fewer copy. */
    adopt_screen(scr, &p, report);
    return ESP_OK;
}

/* Documents rendered into somebody else's container - the settings sheet on
 * the top layer, and the navigation bar's two containers (navbar.c). Keyed by
 * the container, because a container is reused across renders where a screen
 * is not, so this is a fixed three-slot table and not a leak waiting to be
 * found. */
#define LUMILANG_SHEETS 3
static struct { lv_obj_t *at; parsed_t p; } s_sheets[LUMILANG_SHEETS];

static void on_sheet_deleted(lv_event_t *e)
{
    lv_obj_t *o = lv_event_get_target_obj(e);
    for (int i = 0; i < LUMILANG_SHEETS; i++) {
        if (s_sheets[i].at == o) {
            parsed_free(&s_sheets[i].p);
            s_sheets[i].at = NULL;
        }
    }
}

esp_err_t lumilang_render_into(lv_obj_t *parent, const char *doc_json,
                            const char *state_json, lumilang_report_t *report)
{
    /* `report` is checked beside `parent` because render_tree() memsets it
     * before it does anything else and every counter below writes through it:
     * this is a public entry point, and the contract the guard two lines up
     * already states for the container is the same contract for the report.
     * lumilang.h says both are required; this is what makes saying so an error
     * rather than a crash in somebody else's plugin. */
    if (!parent || !report) {
        return ESP_ERR_INVALID_ARG;
    }
    /* The previous contents go before the new document is parsed, so a sheet
     * that fails to render leaves an empty container rather than the last
     * one's widgets pointing into a document about to be freed. */
    lv_obj_clean(parent);
    style_ground(parent);

    parsed_t p;
    esp_err_t err = parse_doc(doc_json, state_json, &p);
    if (err != ESP_OK) {
        memset(report, 0, sizeof(*report));
        return err;
    }
    err = render_tree(parent, &p, report, 0, false, false);
    if (err != ESP_OK) {
        parsed_free(&p);
        return err;
    }
    /* Same as lumilang_render(): a virtualised container's own box has to be a
     * real number before its window can be realised. */
    lv_obj_update_layout(parent);
    settle_virt();

    for (int i = 0; i < LUMILANG_SHEETS; i++) {
        if (s_sheets[i].at == parent || s_sheets[i].at == NULL) {
            if (s_sheets[i].at == NULL) {
                /* The slot follows the container out: the host harness opens
                 * a display per geometry, and the top layer - with the bar on
                 * it - goes with the old one. Three geometries would otherwise
                 * use up three slots on containers that no longer exist. */
                lv_obj_add_event_cb(parent, on_sheet_deleted, LV_EVENT_DELETE, NULL);
            }
            s_sheets[i].at = parent;
            /* The whole parsed set, not just the trees: the sheet's widgets
             * point into its text and its name arena exactly as a screen's
             * do. */
            parsed_free(&s_sheets[i].p);
            s_sheets[i].p = p;
            return ESP_OK;
        }
    }
    /* Nowhere to record it. Refusing is the honest answer: rendering anyway
     * would leave widgets pointing into a document nothing owns, which is the
     * dangling-id bug above, reintroduced. */
    ESP_LOGE(TAG, "no sheet slot left; %d is the bound", LUMILANG_SHEETS);
    lv_obj_clean(parent);
    parsed_free(&p);
    return ESP_ERR_NO_MEM;
}
