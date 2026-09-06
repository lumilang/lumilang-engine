/* LumiLang renderer: an LVGL widget tree built from a document this firmware did
 * not compile in. FMT-1 states what the format promises. */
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

/* A document AND an index into it: a handle indexes one particular node array,
 * so the array travels with it or document and state handles are silently
 * interchangeable. `lumip_entry_t.binding` is the one bare index.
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

static inline lumiv_t lumiv_get(lumiv_t obj, int key)
{
    if (!lumiv_ok(obj)) return lumiv_none();
    return lumiv_of(obj.d, luminode_get(obj.d, obj.h, key));
}

/* A member by NAME, for the two namespaces a schema cannot close: a style
 * name and a state key. CASE-SENSITIVE. */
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

/* NOT NUL-terminated and not escape-decoded. */
static const char *lumiv_span(lumiv_t v, unsigned *len)
{
    if (!lumiv_ok(v)) { if (len) *len = 0; return NULL; }
    return luminode_span(v.d, v.h, len);
}

/* Returns "" and not NULL for a non-string, so an LVGL caller needs no test. */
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

/* The one place a double survives: the other side of the comparison is a state
 * value, which has no schema. truthy() is the only caller. */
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

static int32_t lumiv_int(lumiv_t v, int32_t dflt)
{
    if (!lumiv_ok(v)) return dflt;
    const luminode_t *n = &v.d->node[v.h];
    if (n->type == LUMIN_INT) return n->v.num;
    /* Fractional, or out of int32_t range. A plugin's STATE can hold one. */
    if (n->type == LUMIN_NUMBER) return (int32_t) lumiv_dbl(v);
    return dflt;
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

/* Past this the tail of `s` is NAMED IN THE LOG rather than counted: the memo a
 * build evicts and refills would make a counter depend on traversal order.
 * @req UI-19 */
#define LUMILANG_NODE_CLASSES 8

/* A bound on STACK - the cache is a ctx_t local - not on the heap or the pool.
 * Past it a render recomputes rather than caches: slower, never wrong. */
#define LUMILANG_STYLE_MASKS 8

typedef struct {
    /* Every bare handle in this struct indexes it. */
    const luminode_doc_t *doc;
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
    bool active[N_CLASSES];
    /* Resolved once per node, not once per property. Keyed on the PAIR, because
     * a conditional `s` can read the item, so the same node inside an `each`
     * resolves differently per row. @req UI-19 */
    uint16_t cls_node;
    lumiv_t cls_scope;
    /* The `s` resolution read, so apply_styles() need not ask twice. */
    uint16_t cls_ref;
    uint16_t cls[LUMILANG_NODE_CLASSES];
    int n_cls;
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
    /* Building the hidden `@@TEMPLATE` copy (lumilang/TREEDUMP.md). It binds item
     * 0; the template's ids do not. @req UI-15 */
    bool template_mode;
    /* Whether this build produces the active screen, and so the one whose state
     * reads are worth recording. False for a sheet. */
    bool record;
} ctx_t;

static inline lumiv_t doc_node(const ctx_t *c, uint16_t h)
{ return lumiv_of(c->doc, h); }

/* ---------------------------------------------------------------- theme --- */

/* A token is a NAME; lumilang_theme.h decides the colour. `#rrggbb` is the escape
 * for a real colour rather than a role, and the only way a document can look
 * wrong at night - lumilangcheck.py warns on it. @req UI-11 */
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

/* Truncates on a WHOLE escape: half a six-character \u sequence is a document
 * that does not parse, which is the failure this exists to prevent. */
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

/* Font *roles*, never pixel sizes. `xs`..`xl` are pre-role names kept mapped
 * on: retiring them would break every document in the field. @req UI-11 */
static const lv_font_t *font_role(const char *role)
{
    if (!role) return NULL;
    /* A fallback behind each face, so a codepoint the subset lacks is a glyph
     * at the wrong size and not a hollow box. A FLOOR under
     * lumilang/glyphcheck.py, not a replacement. @req UI-14 */
    lumilang_fonts_ready();
    if (!strcmp(role, "display"))                        return &lumilang_display_62;
    if (!strcmp(role, "numeral"))                        return &lumilang_numeral_44;
    if (!strcmp(role, "title")   || !strcmp(role, "xl")) return &lumilang_title_22;
    if (!strcmp(role, "body")    || !strcmp(role, "md")) return &lumilang_body_17;
    if (!strcmp(role, "label")   || !strcmp(role, "sm")) return &lumilang_label_14;
    if (!strcmp(role, "caption") || !strcmp(role, "xs")) return &lumilang_caption_12;
    if (!strcmp(role, "icon"))                           return &lumilang_icon_24;
    if (!strcmp(role, "icon_fill"))                      return &lumilang_icon_fill_24;
    /* No face sits between title and body; `lg` reads as a title. */
    if (!strcmp(role, "lg"))                             return &lumilang_title_22;
    return &lumilang_body_17;
}

/* The tree dump is the caller: uicheck states a contrast floor per role, and
 * reversing the map here keeps the roles defined in one place. @req UI-11 */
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

/* Steps the role ladder, never a pixel size; font_role() still decides what a
 * role looks like. Clamped to the ends of the ladder. @req UI-7 */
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

/* The renderer's ONLY randomness: the harness seeds it and the dump carries the
 * seed, so a render at tick N is the same picture every run. @req UI-9 */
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

/* `display` and `numeral` are both rungs and neither is a scaled copy of the
 * other: a round panel wants both at once. @req UI-11 */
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

/* Keyed on the value id the parser resolved. lumilang_token() and font_role()
 * still take a NAME: that is the theme's and the font table's interface, and
 * one of them is public. @req UI-11 */
static lv_color_t token_of(lumiv_t v)
{
    int voc = lumiv_vocab(v);
    if (voc > LUMIVV_FREE && voc < LUMIVV_PX) {
        const char *n = lumilang_value_name(voc);
        if (n) return lumilang_token(n);
    }
    /* `#rrggbb`, or a name the schema does not know. Both need a C string. */
    char buf[32];
    return lumilang_token(lumiv_text(v, buf, sizeof buf));
}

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

/* A `when` patch's keys other than `t`, `s`, `hidden` and `pad` (SPEC.md
 * section 5). lumilang/test_lumilang.py reads THIS against `$defs/patch`, so no
 * second list of names can drift from it; bit position is the index.
 * @req UI-19 */
static const unsigned char CLASS_IDX1[LUMIK__COUNT] = {
    [LUMIK_W] = 1,  [LUMIK_H] = 2,  [LUMIK_MIN_W] = 3,  [LUMIK_MIN_H] = 4,
    [LUMIK_MAX_W] = 5, [LUMIK_MAX_H] = 6, [LUMIK_GROW] = 7, [LUMIK_SPAN] = 8,
    [LUMIK_GAP] = 9, [LUMIK_ALIGN] = 10, [LUMIK_JUSTIFY] = 11, [LUMIK_WRAP] = 12,
    [LUMIK_COLS] = 13, [LUMIK_LINES] = 14, [LUMIK_TEXT_ALIGN] = 15,
    [LUMIK_OVERFLOW] = 16, [LUMIK_SCROLL] = 17, [LUMIK_SNAP] = 18,
};

/* One-based, so an unstated key is a zero and needs no range designator. */
static inline int class_key_index(int key)
{
    return (key > LUMIK_UNKNOWN && key < LUMIK__COUNT)
         ? (int) CLASS_IDX1[key] - 1 : -1;
}

/* The most specific ACTIVE size class's patch of the key, else the
 * declaration's own value. A later class wins, so the walk is last-down.
 * @req UI-19 */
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

/* The same, finding the `when` itself. A caller reading several keys off one
 * declaration should find it once and use patched_in(). @req CAP-3 */
static lumiv_t patched(const ctx_t *c, lumiv_t obj, int key)
{
    return patched_in(c, obj, lumiv_get(obj, LUMIK_WHEN), key);
}

static bool truthy(const ctx_t *c, lumiv_t v);

/* Flatten one `s` entry onto `out`, in application order: last named wins. A
 * style name stays a by-name lookup, because the document invents it.
 * @req UI-8 @req UI-19 */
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

/* Which layout keys one class states. Inactive `when` patches are left out
 * because P() would not read them either. @req UI-19 */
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

/* count_ignored_styles() fills the cache at the top of the render. A document
 * with more classes than it holds recomputes: slower, never wrong. */
static uint32_t class_keys_cached(ctx_t *c, lumiv_t st)
{
    for (int i = 0; i < c->n_masks; i++)
        if (c->masks[i].of == st.h) return c->masks[i].keys;
    return class_key_mask(c, st);
}

/* ONE resolution read by both halves: two walks of the same `s` could disagree
 * about which branch a condition picked, and a node painted by one class and
 * sized by another is a failure no check here would name. @req UI-19 */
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
    /* `s` is not a class key, so this cannot recurse. */
    lumiv_t sref = patched(c, node, LUMIK_S);
    if (!lumiv_ok(sref)) return;
    c->cls_ref = sref.h;
    flatten_ref(c, sref, c->cls, &c->n_cls, 0);
    for (int i = 0; i < c->n_cls; i++)
        c->cls_keys |= class_keys_cached(c, doc_node(c, c->cls[i]));
}

/* One `when` probe per node, since the calls arrive grouped by node. A handle,
 * so it cannot alias a node of a freed document; cleared per render anyway. */
static uint16_t s_when_memo_node;
static uint16_t s_when_memo_when;
static const luminode_doc_t *s_when_memo_doc;

static void when_memo_clear(void)
{
    s_when_memo_node = 0;
    s_when_memo_when = 0;
    s_when_memo_doc = NULL;
}

/* patched(), for the one declaration P() reads on every call. @req CAP-3 */
static lumiv_t patched_node(const ctx_t *c, lumiv_t node, int key)
{
    if (node.d != s_when_memo_doc || node.h != s_when_memo_node) {
        s_when_memo_doc = node.d;
        s_when_memo_node = node.h;
        s_when_memo_when = lumiv_get(node, LUMIK_WHEN).h;
    }
    if (s_when_memo_when) {
        for (int i = N_CLASSES - 1; i >= 0; i--) {
            if (!c->active[i]) continue;
            lumiv_t v = lumiv_get(lumiv_get(lumiv_of(node.d, s_when_memo_when),
                                   LUMIK_CLASS_FIRST + i), key);
            if (lumiv_ok(v)) return v;
        }
    }
    return lumiv_get(node, key);
}

/* SPEC.md section 5's four levels: the node's `when` patch, its own value, then
 * each class it names - `when` then value - from the LAST name in `s` back.
 * Only the eighteen class keys reach the class walk. @req UI-19 */
static lumiv_t P(ctx_t *c, lumiv_t node, int key)
{
    lumiv_t v = patched_node(c, node, key);
    if (lumiv_ok(v) || !lumiv_ok(c->styles)) return v;
    /* Cheap test first: most nodes name no class. @req CAP-3 */
    int idx = class_key_index(key);
    if (idx < 0) return lumiv_none();
    resolve_node_classes(c, node);
    if (!(c->cls_keys & (1u << idx))) return lumiv_none();
    for (int i = c->n_cls - 1; i >= 0; i--) {
        v = patched(c, doc_node(c, c->cls[i]), key);
        if (lumiv_ok(v)) return v;
    }
    return lumiv_none();
}

/* A literal or a {"$": key} binding; a "." key reads the `each` item, and
 * outside a template resolves to nothing, logged as a document error. WHERE THE
 * TWO DOCUMENTS MEET: both lookups return a node of the STATE. @req DEV-3 */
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

/* A state change patches the widgets it moved instead of rebuilding the tree.
 *
 * build() RECORDS, as a side effect of building, every place it resolved a
 * value out of the state; a second traversal mirroring build() would have to
 * agree with it forever, and this cannot drift because build() populates it.
 *
 * A VALUE entry can be patched. A COND entry cannot - a different answer means
 * a different tree - so every COND is re-resolved FIRST and any movement forces
 * the full rebuild with nothing touched. @req DEV-3 */

/* Static internal DRAM, deliberately not the heap or the pool - a render must
 * not fail for want of it. Overflow turns the whole build's recording off
 * rather than truncating: a partial table would leave some widgets stale. */
#define LUMILANG_FAST_ENTRIES 32

typedef enum {
    LUMIP_TEXT = 1,    /* a label's own text                                    */
    LUMIP_TEXT_SUB,    /* the label build() makes for an arc's or button's text */
    LUMIP_VALUE_ARC, LUMIP_VALUE_BAR, LUMIP_VALUE_SLIDER, LUMIP_VALUE_TOGGLE,
    LUMIP_DISABLED,    /* LV_STATE_DISABLED                                     */
    LUMIP_COND,        /* structural: this must resolve the same way again      */
} lumip_kind_t;

/* A BARE HANDLE, the one place a handle travels without its array, sound
 * because `state_binding()` is true only of a binding IN THE DOCUMENT. Which
 * document is checked first, by `doc_same` and `s_lumip_describes_screen`.
 * @req DEV-3 */
typedef struct {
    lv_obj_t    *obj;    /* NULL for a COND on a node that was not built */
    uint16_t     binding;
    uint8_t      kind;
    bool         built_as;
} lumip_entry_t;

static lumip_entry_t s_fp[LUMILANG_FAST_ENTRIES];
static int  s_n_fp;
static bool s_lumip_unpatchable;
static bool s_lumip_describes_screen;

/* Whether `v` reads the STATE rather than a literal or a `.item`. The one
 * predicate deciding what is recorded, and the same question bound() asks. */
static bool state_binding(lumiv_t v)
{
    if (!lumiv_is_obj(v)) return false;
    lumiv_t k = lumiv_get(v, LUMIK__);
    unsigned len = 0;
    const char *p = lumiv_span(k, &len);
    return lumiv_is_str(k) && len > 0 && p[0] != '.';
}

/* Not a warning: for a document with a list or a layer this is the normal
 * answer, on every render. */
static void lumip_stop_recording(void)
{
    s_lumip_unpatchable = true;
}

static void lumip_add(ctx_t *c, lv_obj_t *o, lumiv_t binding, lumip_kind_t kind,
                   bool built_as)
{
    if (!c->record || s_lumip_unpatchable) return;
    if (s_n_fp >= LUMILANG_FAST_ENTRIES) {
        ESP_LOGD(TAG, "more than %d bound properties: this document rebuilds",
                 LUMILANG_FAST_ENTRIES);
        lumip_stop_recording();
        return;
    }
    s_fp[s_n_fp].obj = o;
    s_fp[s_n_fp].binding = binding.h;
    s_fp[s_n_fp].kind = (uint8_t) kind;
    s_fp[s_n_fp].built_as = built_as;
    s_n_fp++;
}

/* ------------------------------------------------------------- sizing ----- */

/* See lumilang.h: a shape cannot be derived from a resolution. */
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

/* See lumilang.h: a stated default rather than a silent one. */
static int s_dpi = 150;

void lumilang_set_dpi(int dpi)
{
    /* Outside this range is a measurement gone wrong, not an unusual panel;
     * refusing keeps one bad board file from shrinking every target. */
    if (dpi >= 60 && dpi <= 700) {
        s_dpi = dpi;
    }
}

int lumilang_dpi(void)
{
    return s_dpi;
}

/* Rounded UP past a slack, so a stated floor is never under it. THE HAZARD IS
 * THE SECOND COPY: uicheck.py's Panel.px rounds the same way, so both can be
 * wrong in the same direction and agree. @req UI-7 */
static int32_t mm_to_px(double mm)
{
    double px = mm * s_dpi / 25.4;
    int32_t down = (int32_t) px;
    return (px - down <= 0.05) ? down : down + 1;
}

/* LUMIVV_MM means the span already matched the schema's regex, so this reads
 * digits, cannot fail, and needs no strtod() on a span with no NUL. */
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

/* An LVGL *coordinate*, not a pixel count: LVGL decodes those bits for w/h,
 * x/y, translate, min/max and pivot AND NOWHERE ELSE, so every other caller
 * takes length_of(). Issue #65. @req UI-7 */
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

/* A LENGTH: pixels or millimetres. Every caller whose destination is a raw
 * int32_t takes this one, never size_of(). @req UI-7 */
static int32_t length_of(ctx_t *c, lumiv_t v, int key, const char *what,
                         int32_t dflt)
{
    if (lumiv_type(v) == LUMIN_INT) return v.d->node[v.h].v.num;   /* px */
    if (lumiv_is_str(v)) {
        if (lumiv_vocab(v) == LUMIVV_MM) return mm_to_px(mm_of(v));
        unsigned len = 0;
        const char *p = lumiv_span(v, &len);
        /* Named, because the alternative is issue #65's silent inset. */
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

/* Up here because grid_row_count() has to count the cells an `each` will fill
 * exactly as build_children() will fill them. */
#define LUMILANG_EACH_DEFAULT_MAX 16

/* ----------------------------------------------------------------- grid --- */

/* `cols`: the document states the column count, instead of it being whatever
 * `usable width / child width` comes to on this panel. @req UI-16
 *
 * LVGL'S GRID TAKES ITS TRACK DESCRIPTORS BY POINTER and does not copy them -
 * lv_grid.c dereferences them on every layout pass for as long as the object
 * lives, so a stack descriptor is a use-after-free surfacing as layout
 * corruption somewhere unrelated. Every track array handed out here is a slice
 * of a `static const` table below; entry n starts at (n-1)(n+2)/2. */

/* The widest and deepest grid that can still hold a touch target on any panel
 * (TOUCH.md rule 1, section 13). lumilangcheck.py carries the same two numbers.
 * @req UI-1 @req UI-7 */
#define LUMILANG_GRID_MAX_COLS 12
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

/* Columns only: a row span would let a child occupy cells later children have
 * to walk around, which turns placement into a cursor with backtracking. */
static int grid_span_of(ctx_t *c, lumiv_t node, int cols)
{
    lumiv_t sv = P(c, node, LUMIK_SPAN);
    if (!lumiv_is_num(sv)) return 1;
    int v = lumiv_int(sv, 1);
    if (v < 1) v = 1;
    if (v > cols) v = cols;
    return v;
}

/* A child whose span does not fit starts the next line and leaves the tail
 * empty. lumilangcheck.py warns: it is nearly always a span nobody meant. */
static void grid_place(int *row, int *col, int span, int cols,
                       int *at_row, int *at_col)
{
    if (*col + span > cols) { (*row)++; *col = 0; }
    *at_row = *row;
    *at_col = *col;
    *col += span;
    if (*col >= cols) { *col = 0; (*row)++; }
}

/* Counted the same way build() will place them - hidden children take no cell,
 * an `each` counts once per item - or the last row lands in a track that is
 * not there. */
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

/* Decided by `h`. A SCROLLING grid takes content rows whatever `h` says: its
 * height is its VIEWPORT, so equal rows would fit exactly and leave nothing to
 * scroll to. A grid never grows a row to rescue content too tall for it. */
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

/* `between` has nothing left to distribute in a grid - the columns are already
 * even - so it is reported rather than quietly read as something else. */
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

/* LV_GRID_ALIGN_STRETCH overwrites the item's width outright (lv_grid.c,
 * item_repos), so stretching only when no size was stated is the only way a
 * stated size survives. */
static lv_grid_align_t grid_cell_align(lumiv_t size, lv_grid_align_t stated)
{
    if (!lumiv_ok(size)) return LV_GRID_ALIGN_STRETCH;
    if (lumiv_is_str(size) && lumiv_vocab(size) == LUMIVV_FILL) return LV_GRID_ALIGN_STRETCH;
    return stated;
}

/* ---------------------------------------------------------- scrolling ----- */

/* LVGL decides a drag at a fixed count of DEVICE PIXELS, under a still
 * finger's tremor on the densest panel - so a wobble becomes a scroll, the
 * click is suppressed and the button reads as dead. IT DOES NOT ALSO CLEAR THE
 * EDGE GESTURE and cannot, being well under GEST_CLAIM_MM: the strip belongs to
 * ONE recogniser, gest_scroll_allowed(). @req UI-5 */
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

/* Opt-in per node, and what a node gets is fixed; UI-5's `need` is why. The
 * scrollbar's lane is RESERVED out of the padding, and momentum, elastic and
 * chaining go together - without that there is no settled state to screenshot.
 * @req UI-5 @req UI-9 */
static void apply_scroll(ctx_t *c, lv_obj_t *o, lumiv_t node)
{
    lumiv_t v = P(c, node, LUMIK_SCROLL);
    if (!lumiv_is_str(v)) return;
    lv_dir_t dir = 0;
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

    /* The set of rest positions becomes the set of children: finite, stated,
     * screenshot-able. START not CENTER, because a page starts at the top. */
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

/* Depth is a tint, and a panel with no `surface2` has none. The substitute is a
 * hairline, put on HERE because a document that had to know its panel would not
 * be a LumiLang document. Skipped if the document set a border. @req UI-11 */
static void hairline_if_no_ladder(const ctx_t *c, lv_obj_t *o, lumiv_t st,
                                  lumiv_t when, int bg_vocab)
{
    if (lumilang_theme_has_ladder()) return;
    if (bg_vocab == LUMIVV_FREE || bg_vocab == LUMIVV_HEX) return;
    if (bg_vocab == LUMIVV_BG) return;                  /* the page is not a card */
    /* A button with `text` gets its style applied twice, to the button and to
     * the label build() makes for it - so without this every digit gets a
     * frame. */
    if (lv_obj_check_type(o, &lv_label_class)) return;
    if (lumiv_ok(st) && lumiv_ok(patched_in(c, st, when, LUMIK_BORDER_W))) return;
    lv_obj_set_style_border_width(o, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(o, lumilang_token("outline"), LV_PART_MAIN);
    lv_obj_set_style_border_opa(o, LV_OPA_COVER, LV_PART_MAIN);
}

/* One list, so the writer below and count_ignored_styles() cannot disagree
 * about what a class may say. lumilang/test_lumilang.py holds them equal. @req UI-19
 */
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

/* Every read goes through patched(), so a class carries its own breakpoints as
 * a node does. The LAYOUT half of a class reaches the object through P()
 * instead. @req UI-19 */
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
    /* length_of(): device pixels or millimetres, never a percentage. #65. */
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

/* Structural, not a value: swapping `lit` for `dim` in place would mean
 * unsetting what the outgoing branch set, and a style does not record that.
 * ONCE PER BUILT OBJECT, not inside flatten_ref(), which runs under a memo a
 * build evicts and refills. @req UI-8 @req DEV-3 */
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

/* Application order here so the last class named wins the paint, and in reverse
 * in P() so the same class wins a property. @req UI-8 @req UI-19 */
static void apply_styles(ctx_t *c, lv_obj_t *o, lumiv_t node)
{
    if (!lumiv_ok(c->styles)) return;
    resolve_node_classes(c, node);
    record_cond_refs(c, o, doc_node(c, c->cls_ref), 0);
    for (int i = 0; i < c->n_cls; i++)
        apply_style_obj(c, o, doc_node(c, c->cls[i]));
}

/* A class is where an unread key is least visible: nothing in the schema stands
 * between a typo and a screen that ignores it. @req FMT-1 @req UI-19 */
static void count_ignored_style_body(ctx_t *c, lumiv_t body, const char *name,
                                     int namelen, bool in_when, bool active,
                                     uint32_t *mask)
{
    LUMIV_FOREACH(v, body) {
        int key = lumiv_key(v);
        if (key == LUMIK_NONE) continue;
        if (key == LUMIK_WHEN) {
            /* Naming it beats reporting its contents as eighteen unknown keys.
             */
            if (in_when) {
                c->rep->ignored_props++;
                ESP_LOGW(TAG, "style '%.*s': a `when` inside a `when` is not read here",
                         namelen, name);
                continue;
            }
            LUMIV_FOREACH(patch, v) {
                if (!lumiv_is_obj(patch)) continue;
                /* Which size class a patch is for decides only whether its keys
                 * enter the mask, not whether they are READ at all. */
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
            /* A key inside an INACTIVE `when` counts as read - this panel is
             * simply not in that class - but must not enter the mask, which
             * describes what P()'s walk would find. */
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

/* Both questions ask the same thing of the same key, so they are asked together
 * and the mask is kept for the render. @req UI-19 @req CAP-3 */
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

/* NULL in lumilang-render/, where the harness reads @@FEV off the console. */
static lumilang_emit_cb_t s_emit_cb;

void lumilang_set_emit_cb(lumilang_emit_cb_t cb)
{
    s_emit_cb = cb;
}

/* THE CALLBACK POINTER IS THE TAG: LVGL publishes no getter for an event
 * descriptor's filter, so which FUNCTION is registered is the only way another
 * file can read back a verb, a `note` or an item index. */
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

/* A hold is delivered ONCE: LVGL's repeat event is not registered, because a
 * document cannot say how often it wants to be told. */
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

/* Empty body, present only to be a distinct pointer (see on_tap). DELETE is the
 * filter: every object gets it once and no document can ask for it. */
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
 * `lv_obj_set_style_*()` is a setter that is also a NOTIFICATION, and a build
 * throws every one away with the next - so refreshing is suppressed and done
 * once per object. ~/research/lumilang-style-batch.md.
 *
 * THREE FACTS ABOUT LVGL 9.4, read out of the pinned source:
 *
 * 1. `lv_obj_enable_style_refresh()` writes ONE GLOBAL BOOL (`style_refr`,
 *    lv_obj_style.c:22) with no getter, so s_batch_depth is this file's own.
 * 2. LVGL RE-ENABLES IT UNCONDITIONALLY at the end of
 *    `lv_obj_class_init_obj()` and `lv_obj_destructor()` - the complete list -
 *    so a batch is re-armed after every create and delete.
 * 3. `refresh_children_style()` only INVALIDATES a descendant; it does not call
 *    `lv_obj_refresh_ext_draw_size()` or `lv_obj_update_layer_type()` there.
 *
 * NOTHING IN THIS TREE CAN SEE A MISSED REFRESH - an arm with batch_finish()
 * stubbed out draws every framebuffer identically - so anything that writes a
 * transform, `opa_layered` or a `blend_mode` must bring its own pixel test.
 *
 * THE RULE THE REST OF THE FILE KEEPS: a batch is a span of style WRITES with
 * no geometry READ inside it. */

static int s_batch_depth;

/* A no-op outside a batch, where LVGL's own state must win. */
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

/* THE INVARIANT: a node's style writes all happen BEFORE its children are
 * built - `lv_obj_refresh_style()` walks the whole subtree, so from an ancestor
 * of a finished tree it runs once per level. */
static void batch_finish(lv_obj_t *o)
{
    if (!o) return;
    lv_obj_enable_style_refresh(true);
    lv_obj_refresh_style(o, LV_PART_ANY, LV_STYLE_PROP_ANY);
    batch_rearm(NULL);
}

/* NO SWEEP OF THE BUILT TREE: the only sweep the public API offers does not
 * call lv_obj_refresh_ext_draw_size() or lv_obj_update_layer_type() on a
 * descendant, which are exactly the two that go wrong when a batch_finish() is
 * missed. The depth counter stops an inner batch un-suppressing an outer one.
 */
static void batch_end(void)
{
    if (s_batch_depth > 0) s_batch_depth--;
    lv_obj_enable_style_refresh(true);
    batch_rearm(NULL);
}

static lv_obj_t *build(ctx_t *c, lv_obj_t *parent, lumiv_t node, flow_t pflow);

/* ------------------------------------------------------- names that stay -- */

/* A node's `id`, a `note` and an `emit` verb OUTLIVE THE BUILD, and an luminode
 * string is a span with no NUL, so these three and only these are copied out.
 * Not by punching a NUL over the closing quote, which breaks same_txt() and
 * DEV-9's re-parse; not into `.bss`, which is scarce here. */
typedef struct names_s { char *buf; size_t cap, at; } names_t;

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

/* THE ARENA IS ITS OWN HEAP BLOCK and not a member of parsed_t, which is
 * correctness: lumilang_virt_state_t holds a pointer for the container's life, and
 * parsed_t is a STACK LOCAL of lumilang_render() - a pointer into that dangles on
 * return, and the first scroll writes a name through a garbage `buf`. */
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

/* A NAME ALREADY IN THE ARENA IS RETURNED, NOT COPIED AGAIN, which is what
 * makes the sizing correct: the arena is sized by ONE walk, but
 * virt_build_item() re-enters build() over the same template on every window
 * move. THE LOOKUP IS BEFORE THE COPY, because a trial copy into the remaining
 * room is what exhausts the arena. */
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

/* `nav` is delivered as the verb `nav.<target>`, because the navigation stack
 * is per app; `set` is not performed at all and is counted as ignored. THREE
 * LIFETIMES, which is why the object is a parameter: a literal `emit` is a
 * document string the arena is sized for, a `nav` goes in the per-render pool
 * below, and a BOUND `emit` is copied and hung on the widget - which is what
 * makes it survive a virtualised list. @req UI-15 */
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
        /* Nothing here can re-point the callback when the state it read is
         * freed, so a document binding a verb keeps the full rebuild. */
        if (c->record && state_binding(emit)) lumip_stop_recording();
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
        /* The verb has to outlive the build: a fixed pool per render. */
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

/* Which node kinds read a property; anything else is counted and named. `wrap`
 * sat in the schema for months with no renderer reading it and nothing in the
 * report. lumilang/test_lumilang.py holds this against the schema. @req FMT-1 */
enum { K_BOX = 1, K_SPACER = 2, K_LABEL = 4, K_BUTTON = 8, K_ARC = 16,
       K_BAR = 32, K_SLIDER = 64, K_TOGGLE = 128, K_ANY = 255 };
#define K_VALUE (K_ARC | K_BAR | K_SLIDER | K_TOGGLE)

/* A key the schema does not name arrives as LUMIK_UNKNOWN and is reported. `cols`
 * and `span` are deliberately absent: build() names them itself, better. */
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

/* The array is STATE and the template DOCUMENT; `max` is the document's,
 * because a budget must be checkable before anything is rendered. Instance ids
 * come from a fixed pool, because an id outlives the state. @req UI-8 */
#define LUMILANG_INSTANCE_IDS 64
static char s_inst_ids[LUMILANG_INSTANCE_IDS][24];
static int  s_n_inst_ids;

/* ------------------------------------------------------- virtualised each -- */
/* A container bound to a list builds what its viewport shows plus `margin`
 * items either side. Its state is hung on the CONTAINER, freed with the widget,
 * because a table keyed by lv_obj_t* would need invalidating on every screen
 * replacement. `pub` is the stable view lumilang_dump.c may read. @req UI-15 */
typedef struct {
    lumilang_virt_t pub;

    /* `styles` and `tmpl` are the DOCUMENT's, `arr` the STATE's. Handles, not
      * pointers, because virt_build_item() re-runs build() at an arbitrary
      * index at an arbitrary later time - a freed document is a NULL `doc`. */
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
    bool underfill_logged;        /* the clamp in virt_resync() warns once */
    int pitch;                    /* item extent along the scroll axis, +gap */
    int items_per_line;
    int total_lines;
    int total_extent;             /* the scrollable range LVGL is told the list
                                    * has; not the content extent when paged -
                                    * see virt_measure() */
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

/* The most items a virtualised container ever holds at once. cost_walk()
 * CHARGES this instead of `each.max` and virt_resync() REFUSES TO EXCEED it -
 * one number with two callers, which is what makes the charge sound. A wrapping
 * container keeps the `max` charge. @req UI-15 @req CAP-1 */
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

/* See on_tap: the pointer is the tag. */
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

/* The item's logical index in the DELETE callback's user data - one word, no
 * allocation, freed with the object. Never on a template node. */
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

/* `i` is the item's LOGICAL index, never the slot. */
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

/* A virtualised row has no size until one copy is laid out, so one is - in a
 * hidden holder on the document's own screen, its own origin per TREEDUMP.md,
 * so it is byte-identical at every scroll offset. */
static void virt_measure(lv_obj_t *o, lumilang_virt_state_t *vt)
{
    lv_obj_t *scr = lv_obj_get_screen(o);
    lv_obj_t *holder = lv_obj_create(scr);
    /* LV_OBJ_FLAG_USER_2: not a document node, so lumilang_dump.c skips it and
     * everything under it; the dump reaches it through lumilang_node_template().
     */
    lv_obj_add_flag(holder, LV_OBJ_FLAG_HIDDEN | LV_OBJ_FLAG_IGNORE_LAYOUT
                          | LV_OBJ_FLAG_USER_2);
    lv_obj_remove_flag(holder, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_pad_all(holder, 0, LV_PART_MAIN);
    lv_obj_set_style_border_width(holder, 0, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(holder, LV_OPA_TRANSP, LV_PART_MAIN);
    /* The container's inner box, so a `%` size resolves the same number. */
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
        /* Closed BEFORE the layout below: a style write with refreshing
         * suppressed does not mark the layout dirty, so measuring inside the
         * batch would read the size the item had before styling. */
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
        /* Wrapping: as many items per line as the main axis holds, and the
         * scroll axis moves a line at a time. lumilang/fixtures/each_paged. */
        vt->items_per_line = (content_main + gap) / (item_main + gap);
        if (vt->items_per_line < 1) vt->items_per_line = 1;
        vt->pitch = item_cross + gap;
    } else {
        /* One item per line, scrolling the axis they stack on. */
        vt->items_per_line = 1;
        vt->pitch = item_main + gap;
    }
    if (vt->pitch < 1) vt->pitch = 1;

    vt->pub.items = (int) lumiv_len(vt->arr);
    if (vt->pub.items > vt->max) vt->pub.items = vt->max;
    vt->total_lines = vt->pub.items > 0
        ? (vt->pub.items + vt->items_per_line - 1) / vt->items_per_line : 0;
    vt->viewport = vt->scroll_x ? lv_obj_get_content_width(o)
                                 : lv_obj_get_content_height(o);
    if (vt->viewport < 1) vt->viewport = 1;

    if (!vt->pub.paged) {
        vt->total_extent = vt->total_lines > 0
            ? (vt->total_lines - 1) * vt->pitch + (scroll_is_main ? item_main : item_cross)
            : 0;
    } else {
        /* A page turn moves exactly one viewport, so the range LVGL is told
         * must be a whole number of viewports; the line-by-line extent
         * disagrees by up to a line, putting the last page out of reach. */
        int lines_per_page = vt->viewport / vt->pitch;
        if (lines_per_page < 1) lines_per_page = 1;
        vt->page_items = lines_per_page * vt->items_per_line;
        vt->page_count = vt->pub.items > 0
            ? (vt->pub.items + vt->page_items - 1) / vt->page_items : 0;
        vt->total_extent = vt->page_count * vt->viewport;
    }

    /* LVGL derives its scroll bound from the children actually PRESENT, so an
     * invisible child at the true end is what makes it the whole list's extent.
     * USER_2 keeps it out of the dump. */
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

/* An item outside the window has no LVGL object at all, not a hidden one, so
 * deleting it is what returns its widgets to the pool. Rebuilding also keeps
 * "no state travels" true: a fresh object has no press and no focus. */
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
            view_first = first_line * vt->items_per_line;
            int view_end = (last_line + 1) * vt->items_per_line;
            if (view_end > items) view_end = items;
            view_n = view_end - view_first;
            offset = px;
            offset_max = vt->total_extent > viewport ? vt->total_extent - viewport : 0;
        } else {
            /* Pixels are what the container physically scrolls, but a page turn
             * is exactly one viewport, computed once so this and the sizer
             * agree on where the last page is. */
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

    /* The ceiling budget_check() charged, ENFORCED. Clamping UNDER-FILLS the
     * viewport, and the dump's view_n/real_n shows the shortfall: a short list
     * is recoverable, an exhausted pool is LV_ASSERT_MALLOC's `while (1)`.
     * @req CAP-1 @req UI-15 */
    if (!vt->wrap) {
        int win = virt_window(margin);
        if (vt->max < win) win = vt->max;
        if (real_n > win) {
            /* Only the visible defect: a clamp that still reaches `view_n`
             * costs prefetch and nothing the viewer can see, and the dump's
             * view_n/real_n pair reports it anyway. */
            if (win < view_n && !vt->underfill_logged) {
                vt->underfill_logged = true;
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
    /* Closed before the layout the caller reads. Nested inside render_tree()'s
     * batch when a scroll fires from within a build; the depth counter is what
     * stops this batch_end() un-suppressing that one. */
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

/* After the whole tree has one layout pass, so every virtualised container's
 * own box is a real number, and before any remembered scroll is restored. */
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
    /* A list is off the patch path entirely: its items are realised and freed
     * long after build() has returned, so a recorded widget pointer inside one
     * has a lifetime this file does not control. @req UI-15 */
    if (c->record) lumip_stop_recording();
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

    /* Neither goes through P(): they describe how the list behaves, not a
     * per-class presentation choice. @req UI-15 */
    lumiv_t ov = lumiv_get(each, LUMIK_OVERFLOW);
    bool paged = lumiv_is_str(ov) && lumiv_vocab(ov) == LUMIVV_PAGE;
    lumiv_t mg = lumiv_get(each, LUMIK_MARGIN);
    int margin = lumiv_is_num(mg) ? lumiv_int(mg, 0)
               : (paged ? 0 : LUMILANG_LAZY_MARGIN_ROWS);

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

    /* Realisation happens in settle_virt() and on every scroll, programmatic
     * ones included: both go through lv_obj_scroll_to_y/x(). */
    lv_obj_add_event_cb(o, virt_scroll_cb, LV_EVENT_SCROLL, vt);
    lv_obj_add_event_cb(o, virt_free_cb, LV_EVENT_DELETE, vt);

    s_virt_objs[s_n_virt] = o;
    s_virt_states[s_n_virt] = vt;
    s_n_virt++;
}

/* Saved and restored round the children exactly as `scope` is: without it a
 * grid nested in a grid carries on filling its parent's line, and every cell
 * after is one out - a defect that looks like an off-by-one and is not. */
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

/* `transition` is FINITE and is rendered, off lv_tick - the clock the harness
 * owns - so `render --tick N` is the picture at N ms. `motion` is AMBIENT and
 * never settles; the slot exists so the report can tell "not rendered" from
 * "not understood". @req UI-9 */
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
            /* Descriptor and the property list it points at, freed together. */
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
    const int t = lumiv_vocab(tv);
    unsigned tlen = 0;
    const char *tname = lumiv_span(tv, &tlen);

    /* Recorded BEFORE the early return: a node hidden right now builds nothing,
     * so a later state that unhides it is a widget appearing out of nothing. */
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

        /* A row's and nowhere else: on a `col` it would mean a second fill
         * order, and a language with two of those is one where a reader has to
         * work out which this node is in. lumilangcheck.py refuses it earlier. */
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
                /* Refused, not clamped: clamping would stack every child past
                 * the last row on top of the ones in it, which reads as a fault
                 * somewhere else. The dump reports cols 0. */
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
        /* A `t` the schema does not know arrives as LUMIVV_FREE: a visible
         * placeholder, named, rather than dropped. */
        ESP_LOGW(TAG, "unknown node type '%.*s' — placeholder", (int) tlen, tname);
        c->rep->unknown_types++;
        o = batch_rearm(lv_obj_create(parent));
        lv_obj_set_size(o, 24, 24);
        lv_obj_set_style_bg_color(o, lumilang_token("danger"), LV_PART_MAIN);
        batch_finish(o);
        return o;
    }

    /* Every lv_*_create() ends in lv_obj_class_init_obj(), which turns style
     * refreshing back on; one re-arm covers all of them. */
    batch_rearm(o);

    c->rep->nodes++;

    /* An arc's track, a slider's knob and a switch's indicator are LVGL PARTS,
     * which lv_theme_default reaches directly - styling the container does not
     * touch them. apply_style_obj() runs after this. @req UI-11 */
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
        /* On e-paper the pressed state is the ONLY tap feedback there is - a
         * partial refresh into this exact style - so it is set here rather than
         * left to a document that might forget. */
        lv_obj_set_style_bg_color(o, lumilang_token("surface3"),
                                  LV_PART_MAIN | LV_STATE_PRESSED);
        hairline_if_no_ladder(c, o, lumiv_none(), lumiv_none(), LUMIVV_SURFACE2);
    }

    /* Before anything else, so the log reads top-down like the document. The
     * `when` patches too: a key nobody reads is just as unread inside one. */
    unsigned kind = kind_of(t);
    char tbuf[24];
    const char *tstr = lumiv_text(tv, tbuf, sizeof tbuf);
    count_ignored(c, node, kind, tstr);
    LUMIV_FOREACH(patch, lumiv_get(node, LUMIK_WHEN)) {
        if (lumiv_is_obj(patch)) count_ignored(c, patch, kind, tstr);
    }

    /* LVGL sets SCROLLABLE in the base constructor, so a LABEL carries it too,
     * and every leaf reported `"scroll":"xy"` to the dump - telling a checker
     * that a clipped label is one drag from readable. @req UI-5 */
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);

    /* LVGL's container default is a scrollable card. */
    if (container) {
        lv_obj_set_style_bg_opa(o, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_style_border_width(o, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_all(o, 0, LV_PART_MAIN);
        lv_obj_set_style_radius(o, 0, LV_PART_MAIN);
        lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
        /* LVGL hit-tests the TOPMOST clickable object, so a row arranging an
         * icon beside a label inside a button ate the tap: the button
         * highlighted, the row consumed the click, no emit reached the plugin.
         * The `on` handling below puts CLICKABLE back where it was asked for.
         */
        lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);
        /* LVGL's theme sets text colour on every lv_obj, blocking inheritance
         * from the screen, so an unstyled label came out theme grey. */
        lv_obj_set_style_text_color(o, lumilang_token("fg"), LV_PART_MAIN);
    }

    lumiv_t idv = P(c, node, LUMIK_ID);
    if (lumiv_is_str(idv)) {
        const char *id = NULL;
        if (c->scope.d && !c->template_mode) {
            /* A pool that runs out leaves the template's own id on the widget,
             * which uicheck's check_ids then sees as a duplicate. */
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

    /* The dump reports `enabled:false`, which is what lets uicheck tell a
     * control that is deliberately off from one that is broken. */
    lumiv_t dis = P(c, node, LUMIK_DISABLED);
    bool is_disabled = lumiv_ok(dis) && (lumiv_is_true(dis) || truthy(c, dis));
    if (is_disabled) {
        lv_obj_add_state(o, LV_STATE_DISABLED);
    }
    /* A value and not structure: the node stays where it is either way. */
    if (state_binding(dis)) lumip_add(c, o, dis, LUMIP_DISABLED, is_disabled);

    /* --- layout --- */
    if (flow == FLOW_GRID) {
        /* The columns are equal by construction, so `justify` and `align` are
         * free to place a child inside its CELL. `wrap` beside `cols` is
         * reported rather than resolved by precedence: `cols` IS the wrap
         * point. @req UI-16 */
        if (lumiv_ok(P(c, node, LUMIK_WRAP))) {
            ESP_LOGW(TAG, "wrap beside cols: the column count is the wrap point");
            c->rep->ignored_props++;
        }
        lv_obj_set_grid_dsc_array(o, GRID_TRACK(GRID_FR, grid_cols),
                                  grid_rows_dsc(c, node, pflow, grid_rows));
    } else if (flow != FLOW_NONE) {
        /* LVGL SPLITS THE CROSS AXIS IN TWO - `cross_place` within the track,
         * `track_cross_place` for the track itself - and one `align` drives
         * both. Driving only the first made `align: center` on a single-track
         * column centre nothing. The fallbacks differ ON PURPOSE. */
        bool wraps = lumiv_is_true(P(c, node, LUMIK_WRAP));
        lv_obj_set_flex_flow(o, flow == FLOW_ROW
            ? (wraps ? LV_FLEX_FLOW_ROW_WRAP : LV_FLEX_FLOW_ROW)
            : (wraps ? LV_FLEX_FLOW_COLUMN_WRAP : LV_FLEX_FLOW_COLUMN));
        lv_obj_set_flex_align(o,
            flex_align(P(c, node, LUMIK_JUSTIFY), LV_FLEX_ALIGN_START),
            flex_align(P(c, node, LUMIK_ALIGN), LV_FLEX_ALIGN_CENTER),
            flex_align(P(c, node, LUMIK_ALIGN), LV_FLEX_ALIGN_START));
    }
    /* LENGTHS, so TOUCH.md rule 3's minimum gap between two tappable edges is
     * something a document can express. A bare number is device pixels.
     * @req UI-7 */
    lumiv_t gap = P(c, node, LUMIK_GAP);
    if (lumiv_ok(gap)) {
        int32_t g = length_of(c, gap, LUMIK_GAP, tstr, 0);
        lv_obj_set_style_pad_column(o, g, LV_PART_MAIN);
        lv_obj_set_style_pad_row(o, g, LV_PART_MAIN);
    }
    lumiv_t pad = P(c, node, LUMIK_PAD);
    if (lumiv_ok(pad))
        lv_obj_set_style_pad_all(o, length_of(c, pad, LUMIK_PAD, tstr, 0), LV_PART_MAIN);

    /* Cross axis: containers stretch, leaves hug. Main axis: `fill` is
     * flex-grow - read as 100% the first child consumes the row. */
    lumiv_t wv = P(c, node, LUMIK_W), hv = P(c, node, LUMIK_H);
    bool w_is_main = (pflow == FLOW_ROW), h_is_main = (pflow == FLOW_COL);
    bool w_fill = lumiv_is_str(wv) && lumiv_vocab(wv) == LUMIVV_FILL;
    bool h_fill = lumiv_is_str(hv) && lumiv_vocab(hv) == LUMIVV_FILL;
    bool grow_from_fill = (w_fill && w_is_main) || (h_fill && h_is_main);

    int32_t cross_default = container ? lv_pct(100) : LV_SIZE_CONTENT;
    int32_t wd = LV_SIZE_CONTENT, hd = LV_SIZE_CONTENT;
    if (pflow == FLOW_ROW) hd = cross_default;
    else if (pflow == FLOW_COL) wd = cross_default;

    /* In a grid `fill` means "fill your cell", applied below by
     * LV_GRID_ALIGN_STRETCH. pct(100) here would claim the whole grid's width
     * for the pass before the grid repositions it, against a container that may
     * be sizing to its content - the circular case LVGL resolves by guessing.
     */
    bool fill_is_cell = (pflow == FLOW_GRID);
    int32_t w = (w_fill && (w_is_main || fill_is_cell)) ? LV_SIZE_CONTENT : size_of(wv, wd);
    int32_t h = (h_fill && (h_is_main || fill_is_cell)) ? LV_SIZE_CONTENT : size_of(hv, hd);
    if ((t == LUMIVV_SLIDER || t == LUMIVV_BAR) && !lumiv_ok(hv)) h = 14;
    if (t == LUMIVV_TOGGLE) { if (!lumiv_ok(wv)) w = 52; if (!lumiv_ok(hv)) h = 28; }
    lv_obj_set_size(o, w, h);

    /* A floor under whatever the flow works out, for TOUCH.md rule 1: without
     * it a document cannot say "share the space, and never come out smaller
     * than a finger". A minimum and not a fixed height, which is the other
     * failure - dead space at the bottom of a taller panel. @req UI-7 */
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

    /* lv_obj_set_grid_cell() writes six local style properties and creates
     * NOTHING: a cell is not a widget, so a grid costs less than the nested
     * rows it replaces. */
    if (pflow == FLOW_GRID && c->grid_cols > 0) {
        int span = grid_span_of(c, node, c->grid_cols);
        int cell_row = 0, cell_col = 0;
        grid_place(&c->grid_row, &c->grid_col, span, c->grid_cols,
                   &cell_row, &cell_col);
        lv_obj_set_grid_cell(o, grid_cell_align(wv, c->grid_x), cell_col, span,
                                grid_cell_align(hv, c->grid_y), cell_row, 1);
    } else if (lumiv_ok(P(c, node, LUMIK_SPAN))) {
        /* Reported rather than ignored: a document that says `span` has a shape
         * in mind, and without `cols` on the parent it gets a plain row. */
        ESP_LOGW(TAG, "'span' on a child of a %s: only a grid has cells",
                 pflow == FLOW_ROW ? "row" : pflow == FLOW_COL ? "col" : "non-container");
        c->rep->ignored_props++;
    }

    /* After `pad`: the lane is added to the document's padding, not instead. */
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
        /* Only when a widget actually took the number. The range is the
         * document's and does not move, so the patch re-sets the value alone.
         */
        if (k && state_binding(val)) lumip_add(c, o, val, k, false);
    }

    lumiv_t txt = P(c, node, LUMIK_TEXT);
    if (lumiv_ok(txt)) {
        lumiv_t sv = lumiv_is_obj(txt) ? bound(c, txt) : txt;
        bool has_str = lumiv_is_str(sv);
        /* LVGL copies the text, so a stack buffer is its whole lifetime. */
        char tb[LUMILANG_TEXT_MAX];
        const char *str = has_str ? lumiv_text(sv, tb, sizeof tb) : NULL;
        if (t == LUMIVV_LABEL) {
            lv_label_set_text(o, str ? str : "");
            /* A label always exists whatever the state resolves to, so this is
             * a value entry with no condition on it. */
            if (state_binding(txt)) lumip_add(c, o, txt, LUMIP_TEXT, false);

            /* LVGL's default is to wrap forever, drawing the second line over
             * the row below. `lines` is expressed as a HEIGHT because LVGL has
             * no line count: DOTS truncates to the height the object has, so a
             * max height of N lines is exactly "N lines, then dots". */
            lumiv_t ov = P(c, node, LUMIK_OVERFLOW), ln = P(c, node, LUMIK_LINES);
            int lines = lumiv_is_num(ln) && lumiv_int(ln, 0) >= 1 ? lumiv_int(ln, 0) : 0;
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
                /* The OBJECT's height, not the text's: a padded label capped at
                 * one bare line height left no room, and DOTS then drew
                 * nothing at all. */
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
            /* The one place a child is positioned rather than flowed. */
            lv_obj_t *l = batch_rearm(lv_label_create(o));
            lv_label_set_text(l, str);
            lv_obj_center(l);
            apply_styles(c, l, node);
            batch_finish(l);
            c->rep->nodes++;
            /* This label exists only because the text resolved to a string, and
             * the patch keeps that side condition. */
            if (state_binding(txt)) lumip_add(c, l, txt, LUMIP_TEXT_SUB, true);
        } else if (state_binding(txt)) {
            /* Resolved to nothing, so no label was made. A later state with a
             * string is a widget APPEARING, which the recording cannot express:
             * there is no widget to hang the entry on. */
            if (c->record) lumip_stop_recording();
        }
    }

    /* --- actions --- */
    lumiv_t on = P(c, node, LUMIK_ON);
    if (lumiv_ok(on)) {
        const char *tap = action_verb(c, o, lumiv_get(on, LUMIK_TAP));
        const char *hold = action_verb(c, o, lumiv_get(on, LUMIK_HOLD));
        const char *chg = action_verb(c, o, lumiv_get(on, LUMIK_CHANGE));
        if (tap || hold) {
            /* Including a bare row or box the document hung an action on. */
            lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE);
        }
        if (tap)  lv_obj_add_event_cb(o, on_tap, LV_EVENT_CLICKED, (void *) tap);
        if (hold) lv_obj_add_event_cb(o, on_hold, LV_EVENT_LONG_PRESSED, (void *) hold);
        if (chg)  lv_obj_add_event_cb(o, on_change, LV_EVENT_VALUE_CHANGED, (void *) chg);
    }

    /* A value DISPLAY takes no press. LVGL makes arc, bar and slider clickable
     * in their constructors, SPEC.md section 2 divides them the way LVGL does
     * not, and no document property says "not a control". Only when the node
     * carries no action of its own. @req UI-2 @req UI-10 */
    if ((t == LUMIVV_BAR || t == LUMIVV_ARC) && !lumiv_ok(P(c, node, LUMIK_ON))) {
        lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);
    }

    /* --- the system gesture strips --- @req UI-4
     *
     * A node whose whole interaction is a drag against the panel's edge may ask
     * for its rectangle back; this only MARKS it, and gesture.c holds the rule.
     * The recogniser honours the mark on the left and right strips and IGNORES
     * it on top and bottom, because home and settings are how a person leaves
     * an app that has gone wrong. An LVGL FLAG and not a table of rectangles,
     * which would need invalidating on every screen replacement. */
    /* A `note` is read off `node`, not through P(): a `when` patch swapping one
     * class's stated reason for another's would make the exemption harder to
     * audit than no exemption. @req UI-5 */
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

    /* NOTHING BELOW MAY WRITE A STYLE TO `o`. */
    batch_finish(o);

    if (container && t != LUMIVV_SPACER) build_children(c, o, node, flow);
    return o;
}

/* ------------------------------------------------------------- entry ------ */

/* A size class is a PHYSICAL size, in units of TOUCH.md rule 1's 7 mm floor.
 * UI-5's `need` is the argument and is worth reading before moving a boundary.
 * A panel told no density is graded against lumilang.h's default.
 * @req UI-5 @req UI-7 */
#define CLASS_COMPACT_MM  42.0
#define CLASS_WIDE_MM    100.0

static void resolve_classes(ctx_t *c, int32_t w, int32_t h)
{
    int32_t lo = w < h ? w : h, hi = w > h ? w : h;
    /* `round` is the one class that is not a function of the resolution, and
     * for a long time nothing set it: a 466x466 round panel came out
     * regular,landscape. */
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

/* The width of the system gesture strips, applied to the root of EVERY document
 * by default: a plugin author does not opt in and need not have heard of
 * gestures. The alternative is the version where the newest plugin decides
 * whether the panel's escapes work. `"bleed": true` opts out. @req UI-4 */
static int32_t s_safe_inset;

/* ------------------------------------------- what survives a rebuild ------ */

/* Where each scrolling view was left. A render builds a whole new tree, so
 * without this a plugin republishing on a timer makes a scrolling view
 * unusable. THE OFFSET BELONGS TO THE PERSON, not to the document, so it is
 * carried across BY ID - which is also why a scrolling node needs one. */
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
            /* The id points into a document about to be freed. */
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
            /* Bounded by LVGL: a list that got shorter lands at its new end. */
            lv_obj_scroll_to_x(o, s_keep[i].x, LV_ANIM_OFF);
            lv_obj_scroll_to_y(o, s_keep[i].y, LV_ANIM_OFF);
            break;
        }
    }
    uint32_t n = lv_obj_get_child_count(o);
    for (uint32_t i = 0; i < n; i++) restore_scroll(lv_obj_get_child(o, i));
}

/* ------------------------------------- a refresh that changed nothing ----- */

/* What produced the screen that is up, so rendering it again can be nothing.
 *
 * A rebuild landing between a press and its release LOSES THE TAP: the object
 * the press went to is gone when the release arrives, which presents as "the
 * button did nothing" while the screen looks correct.
 *
 * The retained TEXT has a second job, which is why it and not the parsed
 * document is kept: DEV-9's restore re-parses it. */
static lv_obj_t *s_tracked_scr;        /* NULL when this file has no screen */
static char *s_doc_txt, *s_state_txt;
static int32_t s_key_w, s_key_h, s_key_bar;
static int s_key_dpi;
static float s_key_scale;
static char s_key_shape[8];

static void layers_clear(void);

static void forget_document(void);

/* The tracked screen was deleted by somebody who is not lumilang_render(); a
 * render never reaches this body, because both orderings clear s_tracked_scr
 * before deleting the old screen.
 *
 * Releasing the retained set here is safe because nothing that outlives this
 * callback points into it: every LV_EVENT_DELETE callback this file installs
 * was read and none reads the document, so LVGL's callback ordering does not
 * matter. s_last_report is NOT cleared - it holds no pointer into it. */
static void on_screen_deleted(lv_event_t *e)
{
    if (lv_event_get_target(e) == s_tracked_scr) {
        s_tracked_scr = NULL;
        /* A layer left on the top layer over a screen the core loaded would be
         * an overlay with nothing under it. */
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

/* A copy and not the caller's pointer: the caller owns a stack variable, gone
 * by the time a dump is taken. */
static lumilang_report_t s_last_report;
static bool s_have_last_report;

const lumilang_report_t *lumilang_last_report(void)
{
    return s_have_last_report ? &s_last_report : NULL;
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

/* Told, like the shape: the renderer cannot derive it and a checker has to know
 * whether the bottom of the glass is a bar, a pill or strips. */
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

/* A document's overlays: a sheet on lv_layer_top() with a scrim behind it, the
 * construction ui_settings.c uses - it survives the screen being replaced.
 * UI-8's `need` says what a layer promises; two consequences are decided HERE.
 *
 * A layer is MODAL, not the document's to choose, and showing and dismissing
 * are STATE CHANGES - a layer that hid itself locally would be a screen the
 * state does not describe. UI-8's "a modal never blocks the system's way out"
 * holds by CONSTRUCTION: the recogniser wraps the pointer BELOW LVGL. */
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

/* For the tree dump, so uicheck can tell a modal's deliberate blocking from a
 * row that swallows a tap. */
static const char *SCRIM_NOTE_NONE   = "layer scrim: modal, dismiss none";
static const char *SCRIM_NOTE_BUTTON = "layer scrim: modal, dismiss by a button in the sheet";
static const char *SCRIM_NOTE_TAP    = "layer scrim: modal, tap outside emits the dismiss verb";

/* @req UI-8 */
static void build_layers(ctx_t *c, lumiv_t doc, int32_t disp_w, int32_t disp_h,
                         int32_t inset)
{
    lumiv_t layers = lumiv_get(doc, LUMIK_LAYERS);
    if (!lumiv_is_arr(layers)) return;
    /* Layers are off the patch path too: their widgets are on lv_layer_top()
     * and not on the screen, so "the screen we built is on the glass" says
     * nothing about whether they are still there. */
    if (c->record) lumip_stop_recording();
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
        /* Used four times below, so decoded once. */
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

        /* The glass a layer may use - the panel minus the navigation bar - and
         * inside it the safe-area inset, so a sheet's controls land out of the
         * strips the way an app's do. */
        lv_obj_t *hold = batch_rearm(lv_obj_create(lv_layer_top()));
        lv_obj_remove_style_all(hold);
        lv_obj_set_pos(hold, 0, 0);
        lv_obj_set_size(hold, disp_w, disp_h - s_bar_inset);
        lv_obj_set_style_pad_all(hold, inset, LV_PART_MAIN);
        lv_obj_remove_flag(hold, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
        /* From the name arena like a node's: the tree dump reads it back off
         * the widget long after this returns. */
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

        /* A centred sheet takes 80% of the width, because a hugging sheet with
         * a filling root is a circular size LVGL resolves to nothing. */
        lv_obj_t *sheet = batch_rearm(lv_obj_create(hold));
        style_ground(sheet);
        /* Clickable, deliberately, against the rule for every other container:
         * a press on the sheet's own padding has to stop AT the sheet. Without
         * it a finger landing a few pixels beside a key, well inside the
         * sheet, fell through to the scrim and dismissed the whole thing. */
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

/* ONE WALK produces both the count and the bytes, because two functions over
 * the same tree can disagree - and this count also has to agree with
 * lumilang/lumilangcheck.py's count_nodes(). It counts the DOCUMENT and not the size
 * class, so the budget is the same number on every panel. @req CAP-1 */

/* Bytes of pool one widget of each kind occupies - measured, not averaged;
 * CAP-1's `note` says what one number for every kind cost. The recipe, so the
 * table can be re-taken rather than trusted:
 *
 *   python3 plugin/host/harness.py render APP --doc DOC --no-tree \
 *           --size 480x320 --nav buttons
 *
 * The host is 64-bit, so each OVER-estimates a 32-bit target - the safe
 * direction. @req CAP-1 */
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
        /* A document written against a newer renderer is exactly the case where
         * guessing low is unaffordable. */
        return LUMILANG_NODE_BYTES_MAX;
    }
}

/* A label copies its text into the pool. A binding is charged a line's worth,
 * because its value is not known until the state arrives. The span's length
 * over-estimates a string carrying escapes, which is the direction CAP-1
 * requires. */
static size_t text_bytes(lumiv_t text)
{
    if (lumiv_is_str(text)) {
        unsigned len = 0;
        lumiv_span(text, &len);
        return (size_t) len + 1;
    }
    return lumiv_ok(text) ? 64 : 0;
}

/* A cell is NOT A WIDGET: lv_obj_set_grid_cell() creates nothing and writes six
 * local style properties on the child already there, so the object count does
 * not move. (4 + 2) x 6 = 36 bytes on a 32-bit target before the allocator
 * rounds; charged rather than absorbed by the table's margin. @req CAP-1 */
#define LUMILANG_GRID_CELL_BYTES 64

/* Its own property or any `when` patch, whatever size class: the budget counts
 * the document, not the panel. Reading the patches is a DELIBERATE behaviour
 * change - a `cols` under a breakpoint used to buy its cells for nothing - so
 * some documents cost more and none costs less. @req CAP-1 */
static bool states_cols(lumiv_t obj)
{
    if (lumiv_is_num(lumiv_get(obj, LUMIK_COLS))) return true;
    LUMIV_FOREACH(patch, lumiv_get(obj, LUMIK_WHEN))
        if (lumiv_is_obj(patch) && lumiv_is_num(lumiv_get(patch, LUMIK_COLS)))
            return true;
    return false;
}

/* `true` and not mere presence: a document writing `wrap: false` says it does
 * not wrap, and charging it `max` would refuse long lists for nothing.
 * @req CAP-1 @req UI-15 */
static bool states_wrap(lumiv_t obj)
{
    if (lumiv_is_true(lumiv_get(obj, LUMIK_WRAP))) return true;
    LUMIV_FOREACH(patch, lumiv_get(obj, LUMIK_WHEN))
        if (lumiv_is_obj(patch) && lumiv_is_true(lumiv_get(patch, LUMIK_WRAP)))
            return true;
    return false;
}

/* EVERY branch of a conditional reference, not the one the state picks: a
 * ceiling that depended on the state would not be a ceiling.
 * @req CAP-1 @req UI-19 */
static bool any_class_named_by(lumiv_t styles, lumiv_t ref, int depth,
                               bool (*pred)(lumiv_t))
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
            if (any_class_named_by(styles, r, depth + 1, pred)) return true;
        return false;
    }
    if (lumiv_is_obj(ref) && lumiv_ok(lumiv_get(ref, LUMIK__)))
        return any_class_named_by(styles, lumiv_get(ref, LUMIK_THEN), depth + 1, pred)
            || any_class_named_by(styles, lumiv_get(ref, LUMIK_ELSE), depth + 1,
                                  pred);
    return false;
}

/* The node and every class it names, including one an `s` inside a `when` patch
 * swaps in. Reading the node alone would charge a four-column grid nothing the
 * moment a document moved `cols` into a class - CAP-1's two counts diverging
 * toward admitting a document the pool cannot hold. @req CAP-1 @req UI-19 */
static bool node_or_class_states(lumiv_t styles, lumiv_t node, bool (*pred)(lumiv_t))
{
    if (pred(node)) return true;
    if (!lumiv_ok(styles)) return false;
    if (any_class_named_by(styles, lumiv_get(node, LUMIK_S), 0, pred)) return true;
    LUMIV_FOREACH(patch, lumiv_get(node, LUMIK_WHEN))
        if (lumiv_is_obj(patch) &&
            any_class_named_by(styles, lumiv_get(patch, LUMIK_S), 0, pred))
            return true;
    return false;
}

/* `any_cols`/`any_wrap` are a cache of a question about the `styles` MAP, not
 * about any node, which is why one answer serves the whole walk: no class in
 * this tree states either today, so the class walk is skipped entirely.
 * @req CAP-3 */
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
    return cc->any_cols && node_or_class_states(cc->styles, node, states_cols);
}

/* Whether a virtualised `each` could put more than one item on a line, in which
 * case it keeps the `max` charge. Counts the branch NOT taken, the safe
 * direction here. (Contrast `t`, where reading the document rather than the
 * patch under-charges.) @req UI-15 @req CAP-1 @req UI-19 */
static bool each_may_wrap(const cost_ctx_t *cc, lumiv_t node)
{
    if (states_wrap(node)) return true;
    return cc->any_wrap && node_or_class_states(cc->styles, node, states_wrap);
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

    /* A `button` or an `arc` carrying `text` is TWO widgets: build() centres a
     * label inside it and the pool pays for both. Counted even when the text is
     * a binding that may resolve to nothing - a ceiling that depended on the
     * state would not be a ceiling. */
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

        /* The realised window, not `max`, and IT CANNOT UNDER-ESTIMATE: the
         * window cannot be measured before anything is built, and a bound that
         * predicted low would admit a document that exhausts the pool while
         * drawing. DECLARED by virt_window(), ENFORCED by virt_resync().
         * @req UI-15 @req CAP-1 */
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

    /* Off the document's `cols`, not the resolved size class: a ceiling that
     * moved with the geometry would not be a ceiling. */
    size_t cell = cost_cols(cc, node) ? LUMILANG_GRID_CELL_BYTES : 0;

    LUMIV_FOREACH(k, kids) own += cost_walk(cc, k, nodes) + cell;
    return own;
}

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
    /* Derived ONCE and then kept: lv_mem_monitor()'s total_size is NOT constant
     * - it shrinks as the pool fills, so re-deriving gave a "stated ceiling"
     * that wandered while nothing about the board changed. A BOUND and not a
     * budget; the byte check below decides. @req CAP-1 */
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

/* An luminode document is a node array OVER a text it does not own, so text and
 * tree are ONE UNIT and this struct is where that becomes true. Everything that
 * can refuse a document without looking at the pool happens in parse_doc(),
 * because lumilang_render() has to know before it has given anything up; the live
 * check stays in budget_check(). */
typedef struct {
    char        *doc_txt, *state_txt;   /* owned; the trees point into them */
    luminode_doc_t *doc, *state;
    names_t     *names;         /* the ids, notes and verbs the widgets keep */
    size_t pool_bytes;
    int node_count;
} parsed_t;

/* plug.c and lumilang_render() leave nothing cached; the exception is a container
 * a screen builds once and only ever HIDES, a real resident cost this file has
 * no business naming. A screen that owns one registers an evictor here. The
 * callback must free only what it can without disturbing a view in front of the
 * user, which is why ui_settings.c's acts only while its sheet is hidden. */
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

/* Refuse a document that will not fit, before anything is built. The STATED
 * ceiling does not move and parse_doc() asks it; this is the LIVE headroom.
 * THE RESERVE IS NOT PADDING: this returns with the widgets built and the frame
 * not yet drawn, so a document admitted with nothing to spare would build and
 * then halt in the draw. @req CAP-1 */
static esp_err_t budget_check(const parsed_t *p)
{
    int nodes = p->node_count;
    size_t need = p->pool_bytes;

    lv_mem_monitor_t m;
    lv_mem_monitor(&m);
    bool evicted = false;
    if (need + LUMILANG_POOL_RESERVE > m.free_size && s_n_evictable > 0) {
        /* Measured again ONCE, not in a loop: an evictor that cannot help this
         * document will not start on a second call. */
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

/* A sheet's container is themed exactly like a screen. */
static void style_ground(lv_obj_t *o)
{
    lv_obj_set_style_bg_color(o, lumilang_token("bg"), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, LV_PART_MAIN);
    /* LVGL's theme grey would otherwise win, and a label that named no style
     * rendered dim - which reads as a bug in the document. */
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
        /* luminode separates "not well-formed" from "over a documented limit", so
         * a document that is valid JSON and simply too large says which. */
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

    p->pool_bytes = cost_doc(doc, &p->node_count);
    int limit = lumilang_max_nodes();
    if (p->node_count > limit) {
        ESP_LOGE(TAG, "refusing a %d-node document: this panel builds at most "
                      "%d widgets on one screen. Nothing was drawn and the "
                      "screen that is up stays up.",
                 p->node_count, limit);
        parsed_free(p);
        return ESP_ERR_NO_MEM;
    }

    /* Sized after the ceiling check, so a document refused outright never
     * allocates it; a document with no id, note or verb gets nothing. */
    {
        size_t want = names_needed(p->doc);
        if (want) {
            p->names = names_new(want);
            if (!p->names) { parsed_free(p); return ESP_ERR_NO_MEM; }
        }
    }

    /* A state that will not parse is an ABSENT state, decided in exactly one
     * place because lumilang_render() leans on that. */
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

/* The state's root is an object of a SECOND document, which is the whole reason
 * a value carries the array it indexes. */
static lumiv_t parsed_doc(const parsed_t *p)
{ return p->doc ? lumiv_of(p->doc, luminode_root(p->doc)) : lumiv_none(); }

static lumiv_t parsed_state(const parsed_t *p)
{ return p->state ? lumiv_of(p->state, luminode_root(p->state)) : lumiv_none(); }

/* The parsed document stays the CALLER's: the widgets point into it for their
 * ids, so on success the caller keeps it alive as long as they are. */
static esp_err_t render_tree(lv_obj_t *parent, const parsed_t *p,
                             lumilang_report_t *report, int32_t inset,
                             bool with_layers, bool record)
{
    memset(report, 0, sizeof(*report));
    s_n_inst_ids = 0;
    s_n_navs = 0;
    s_n_virt = 0;
    /* The memo still holds the handle it answered for the PREVIOUS render's
     * document, and a handle means nothing against another node array. Not "the
     * previous document is gone by now" - under the non-restorable ordering it
     * is still alive here. */
    when_memo_clear();
    /* Screen path only. A sheet leaves the recording alone: clearing it here
     * would mean pulling down the settings sheet cost the screen its fast
     * path. */
    if (record) {
        s_n_fp = 0;
        s_lumip_unpatchable = false;
    }

    int32_t disp_w = lv_display_get_horizontal_resolution(NULL);
    int32_t disp_h = lv_display_get_vertical_resolution(NULL);

    /* Before anything is built, so a refusal costs a log line. Whether the
     * screen on the glass is still up here is lumilang_render()'s decision.
     * @req CAP-1 */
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

    /* Nothing in this span reads computed geometry: the `each` branch only
     * REGISTERS a container, and settle_virt() realises it after this. */
    batch_begin();

    bool wants_bleed = lumiv_is_true(lumiv_get(doc, LUMIK_BLEED));
    report->inset = wants_bleed ? 0 : inset;
    /* Before the children, so the flow lays out inside the padding rather than
     * being pushed around by one that arrived afterwards. The navigation bar
     * comes off the bottom whether or not the document bleeds: bleeding is
     * permission to draw under the TRANSPARENT strips, and the bar is not. */
    lv_obj_set_style_pad_all(parent, report->inset, LV_PART_MAIN);
    lv_obj_set_style_pad_bottom(parent, report->inset + s_bar_inset, LV_PART_MAIN);
    /* The parent has no children yet, so this is its batch_finish() and costs a
     * childless refresh rather than a walk of the finished tree. */
    batch_finish(parent);

    lumiv_t root = lumiv_get(doc, LUMIK_ROOT);
    lv_obj_t *built = lumiv_ok(root) ? build(&c, parent, root, FLOW_NONE) : NULL;

    /* A payload that produced no nodes is what a silently-rejected document
     * looks like; showing it would replace a working screen with a blank one.
     * @req DEV-5 */
    if (!built || report->nodes == 0) {
        /* The refusal path still closes the batch: what build() managed before
         * giving up must not be handed back with refreshing switched off.
         * @req DEV-9 */
        batch_end();
        return ESP_ERR_INVALID_RESPONSE;         /* refuse to show nothing */
    }
    if (with_layers) {
        /* Past the budget check, so a render refused for budget leaves the
         * document on the glass WITH its overlays - a modal taken away by a
         * render that never happened is the half-state DEV-9 is about. */
        layers_clear();
        build_layers(&c, doc, disp_w, disp_h, report->inset);
    } else if (lumiv_ok(lumiv_get(doc, LUMIK_LAYERS))) {
        /* A sheet is already on the top layer; a layer over a sheet is a stack
         * nothing here would order. */
        ESP_LOGW(TAG, "layers on a document rendered into a sheet are not built");
        report->ignored_props++;
    }
    batch_end();
    return ESP_OK;
}

/* A verb bound from an each item points into the state, so the state lives as
 * long as the widgets that can emit it. */
static luminode_doc_t *s_doc_owned, *s_state_owned;
static names_t *s_names_owned;   /* one lifetime with the trees: parsed_t */

/* on_screen_deleted() is the only caller and carries the argument for why each
 * of these is safe to let go there. NOT used by lumilang_render(), which frees the
 * same things in a different order and keeps the text: on that path the text is
 * what DEV-9 rebuilds the previous screen from. */
static void forget_document(void)
{
    luminode_free(s_doc_owned);
    luminode_free(s_state_owned);
    s_doc_owned = s_state_owned = NULL;
    names_free(&s_names_owned);
    free(s_doc_txt);
    free(s_state_txt);
    s_doc_txt = s_state_txt = NULL;
    s_lumip_describes_screen = false;
}

/* The screen is the caller's - loaded or not, kept or deleted - and on failure
 * may hold whatever build() managed before it gave up. */
static esp_err_t build_screen(lv_obj_t *scr, const parsed_t *p, lumilang_report_t *report)
{
    esp_err_t err = render_tree(scr, p, report, s_safe_inset, true, true);
    if (err != ESP_OK) return err;
    /* Layout first: scrolling to an offset means nothing until the content has
     * a height. */
    lv_obj_update_layout(scr);
    settle_virt();
    if (s_n_keep) restore_scroll(scr);
    return ESP_OK;
}

/* Called once the screen is loaded and built, never before. build() hands each
 * node's id straight to lv_obj_set_user_data() and the dump reads it back, so
 * THE DOCUMENT MUST OUTLIVE THE CALL - freeing it at the end of the render
 * leaves those dangling, and it reads fine until something else allocates in
 * between: `espsim tree` reported names like "$E?$E?tle". */
static void adopt_screen(lv_obj_t *scr, parsed_t *p, const lumilang_report_t *report)
{
    lv_obj_add_event_cb(scr, on_screen_deleted, LV_EVENT_DELETE, NULL);
    s_tracked_scr = scr;

    /* Worth something only once the tree it describes is the tree on the glass.
     * A build that gave up halfway never reaches this line. */
    s_lumip_describes_screen = !s_lumip_unpatchable;

    /* Tree, text and names move across together: ONE LIFETIME, see parsed_t. */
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

    s_last_report = *report;
    s_have_last_report = true;

    s_key_w = lv_display_get_horizontal_resolution(NULL);
    s_key_h = lv_display_get_vertical_resolution(NULL);
    s_key_dpi = s_dpi;
    s_key_bar = s_bar_inset;
    s_key_scale = s_scale;
    snprintf(s_key_shape, sizeof(s_key_shape), "%s", s_shape);
}

/* The floor under DEV-9: the screen that was up is gone, its replacement was
 * refused, and the previous document would not go back up either. Two objects,
 * which is what an all-but-empty pool can still afford. What a technician reads
 * instead of a dead device. */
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

/* Exactly as build() computes it. The range is the document's and does not move
 * between two renders of the same text, so the patch never re-sets it. */
static int32_t bound_value(const ctx_t *c, lumiv_t val)
{
    lumiv_t n = bound(c, val);
    lumiv_t a = lumiv_get(val, LUMIK_MIN);
    int32_t min = lumiv_ok(a) ? lumiv_int(a, 0) : 0;
    return lumiv_is_num(n) ? lumiv_int(n, min) : min;
}

/* Re-resolve what the last build read out of the state and move only what
 * moved. Returns false having changed NOTHING, so the caller can fall back with
 * the glass as it found it - which is why it is TWO PASSES.
 *
 * The previous value is read off the WIDGET, not kept in the entry: a second
 * copy can disagree, and a slider a finger has dragged has moved away from what
 * the state says - a rebuild would snap it back, so this does too. */
static bool fast_patch(luminode_doc_t *state, int *moved)
{
    /* The document is the RETAINED one, whose text the caller has just checked
     * is byte-identical. Two fields and not one, which is what makes `binding`
     * safe as a bare index. */
    ctx_t c = { .doc = s_doc_owned,
                .state = state ? lumiv_of(state, luminode_root(state)) : lumiv_none() };
    *moved = 0;

    for (int i = 0; i < s_n_fp; i++) {
        const lumip_entry_t *e = &s_fp[i];
        lumiv_t binding = lumiv_of(s_doc_owned, e->binding);
        if (e->kind == LUMIP_COND) {
            if (truthy(&c, binding) != e->built_as) return false;
        } else if (e->kind == LUMIP_TEXT_SUB) {
            /* If the text is not a string now, a rebuild would not make this
             * label at all - and a patch cannot delete a widget it was told to
             * write to. */
            if (!lumiv_is_str(bound(&c, binding))) return false;
        }
    }

    for (int i = 0; i < s_n_fp; i++) {
        const lumip_entry_t *e = &s_fp[i];
        lumiv_t binding = lumiv_of(s_doc_owned, e->binding);
        switch (e->kind) {
        case LUMIP_TEXT:
        case LUMIP_TEXT_SUB: {
            lumiv_t v = bound(&c, binding);
            char tb[LUMILANG_TEXT_MAX];
            const char *str = lumiv_is_str(v) ? lumiv_text(v, tb, sizeof tb) : "";
            if (strcmp(lv_label_get_text(e->obj), str)) {
                lv_label_set_text(e->obj, str);
                (*moved)++;
            }
            break;
        }
        case LUMIP_VALUE_ARC: {
            int32_t v = bound_value(&c, binding);
            if (lv_arc_get_value(e->obj) != v) {
                lv_arc_set_value(e->obj, v);
                (*moved)++;
            }
            break;
        }
        case LUMIP_VALUE_BAR: {
            int32_t v = bound_value(&c, binding);
            if (lv_bar_get_value(e->obj) != v) {
                lv_bar_set_value(e->obj, v, LV_ANIM_OFF);
                (*moved)++;
            }
            break;
        }
        case LUMIP_VALUE_SLIDER: {
            int32_t v = bound_value(&c, binding);
            if (lv_slider_get_value(e->obj) != v) {
                lv_slider_set_value(e->obj, v, LV_ANIM_OFF);
                (*moved)++;
            }
            break;
        }
        case LUMIP_VALUE_TOGGLE: {
            bool on = bound_value(&c, binding) != 0;
            if (lv_obj_has_state(e->obj, LV_STATE_CHECKED) != on) {
                lv_obj_set_state(e->obj, LV_STATE_CHECKED, on);
                (*moved)++;
            }
            break;
        }
        case LUMIP_DISABLED: {
            bool on = truthy(&c, binding);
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

/* The document arrives as a STRING this firmware did not compile in, and the
 * widget tree is instantiated from it. @req DEV-2 */
esp_err_t lumilang_render(const char *doc_json, const char *state_json,
                       lumilang_report_t *report)
{
    /* A public entry point that writes through `report` from its first line
     * says so rather than dereferencing NULL. @req DEV-2 */
    if (!report) {
        return ESP_ERR_INVALID_ARG;
    }

    int32_t disp_w = lv_display_get_horizontal_resolution(NULL);
    int32_t disp_h = lv_display_get_vertical_resolution(NULL);

    /* Nothing changed, so nothing is built. Geometry and density are part of
     * the comparison because they are not properties of the document: one
     * process renders the same document at three sizes.
     *
     * HERE and not in render_tree(), whose second caller draws the settings
     * sheet: a skip there would answer a sheet with "the screen is already
     * correct" - true, and useless. */
    memset(report, 0, sizeof(*report));
    /* This path can patch or skip without ever reaching render_tree(), so the
     * memo is cleared here too. */
    when_memo_clear();

    /* Both guards below ask this, and it is the one comparison here whose cost
     * is the LENGTH OF THE DOCUMENT rather than a word. */
    const bool doc_same = same_txt(s_doc_txt, doc_json);

    if (s_tracked_scr && s_tracked_scr == lv_screen_active() &&
        s_have_last_report &&
        s_key_w == disp_w && s_key_h == disp_h && s_key_dpi == s_dpi &&
        s_key_bar == s_bar_inset && s_key_scale == s_scale &&
        !strcmp(s_key_shape, s_shape) &&
        doc_same && same_txt(s_state_txt, state_json)) {
        *report = s_last_report;
        return ESP_OK;
    }

    /* The same document, a different state: patch what moved rather than build
     * the tree again. Everything the skip above compares is compared here too,
     * because geometry, density, scale, bar and shape are what `when` patches
     * resolve off; only the state comparison is dropped and
     * `s_lumip_describes_screen` added. The document is NOT re-parsed, so the
     * widgets' `user_data` ids stay exactly as valid as they were. @req DEV-3
     */
    if (s_lumip_describes_screen && s_doc_owned &&
        s_tracked_scr && s_tracked_scr == lv_screen_active() &&
        s_have_last_report &&
        s_key_w == disp_w && s_key_h == disp_h && s_key_dpi == s_dpi &&
        s_key_bar == s_bar_inset && s_key_scale == s_scale &&
        !strcmp(s_key_shape, s_shape) && doc_same) {
        /* An luminode tree points into the text it was parsed from, and that text
         * is what s_state_txt has to be from here on. One copy, not two. */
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
                /* Settle now, so a dump taken straight after a render describes
                 * it; LVGL lays out only what was invalidated. Not at all when
                 * no setter fired, which is a render with no work in it. */
                if (moved) lv_obj_update_layout(s_tracked_scr);
                /* What a build would have returned: the fallbacks above are
                 * exactly the cases where a rebuild could have counted
                 * differently. */
                *report = s_last_report;
                return ESP_OK;
            }
            luminode_free(st);
        }
        /* Only reached when the patch was refused; the success path adopted
         * `st_txt` and returned. */
        free(st_txt);
    }

    /* Before anything on the glass is touched, so a document that fits no panel
     * costs a log line in either ordering below. */
    parsed_t p;
    esp_err_t err = parse_doc(doc_json, state_json, &p);
    if (err != ESP_OK) return err;

    s_n_keep = 0;
    if (lv_screen_active()) collect_scroll(lv_screen_active());

    lv_obj_t *old = lv_screen_active();
    lv_obj_t *scr = lv_obj_create(NULL);
    style_ground(scr);

    /* Two orderings, and ONE QUESTION decides which: can this file put the
     * screen on the glass back if the replacement is refused?
     *
     * IT CAN when the screen is one it built and it still holds the text it was
     * built from. The old tree is then deleted FIRST, into a pool that no
     * longer holds it - two trees resident at once peaked well above what the
     * finished screen needs, and deleting the old out from under the new
     * fragmented what was left. A refusal rebuilds from the held text.
     *
     * IT CANNOT for somebody else's screen, or when dup_txt() ran out of heap;
     * then the replacement is built beside it. @req CAP-1 @req DEV-9 */
    bool restorable = old && old == s_tracked_scr && s_doc_txt;
    if (!restorable) {
        err = build_screen(scr, &p, report);
        if (err != ESP_OK) {
            parsed_free(&p);
            lv_obj_delete(scr);
            return err;
        }
        /* The old screen stops being the tracked one here: on_screen_deleted()
         * clears whatever layers exist when a tracked screen dies, and those
         * are now the new document's. */
        s_tracked_scr = NULL;
        lv_screen_load(scr);
        if (old && old != scr) lv_obj_delete(old);
    } else {
        /* Loaded BEFORE the old screen goes: LVGL answers a deleted active
         * screen by setting it to NULL, and nothing below wants to meet that.
         */
        s_tracked_scr = NULL;
        lv_screen_load(scr);
        lv_obj_delete(old);
        layers_clear();
        /* The trees go; the TEXT stays, because DEV-9's restore below re-parses
         * it - the one place the two halves of a parsed document are
         * deliberately not one lifetime, and it works because luminode_free()
         * does not touch the text it was handed. */
        luminode_free(s_doc_owned);
        luminode_free(s_state_owned);
        s_doc_owned = s_state_owned = NULL;
        names_free(&s_names_owned);

        err = build_screen(scr, &p, report);
        if (err != ESP_OK) {
            parsed_free(&p);
            /* The previous document goes back up in its place, laid out and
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
                s_have_last_report = false;
                s_lumip_describes_screen = false;
                lv_obj_add_event_cb(scr, on_screen_deleted, LV_EVENT_DELETE, NULL);
                s_tracked_scr = scr;
            }
            return err;
        }
    }

    adopt_screen(scr, &p, report);
    return ESP_OK;
}

/* Documents rendered into somebody else's container. Keyed by the CONTAINER,
 * because a container is reused across renders where a screen is not. */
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
    /* render_tree() memsets `report` first and every counter writes through it,
     * so a NULL here is an error rather than a crash in somebody's plugin. */
    if (!parent || !report) {
        return ESP_ERR_INVALID_ARG;
    }
    /* Before the new document is parsed, so a sheet that fails to render leaves
     * an empty container rather than widgets pointing into a freed document. */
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
    /* A virtualised container's own box has to be a real number before its
     * window can be realised. */
    lv_obj_update_layout(parent);
    settle_virt();

    for (int i = 0; i < LUMILANG_SHEETS; i++) {
        if (s_sheets[i].at == parent || s_sheets[i].at == NULL) {
            if (s_sheets[i].at == NULL) {
                /* The slot follows the container out: the host harness opens a
                 * display per geometry, and the top layer goes with the old
                 * one, so three geometries would otherwise use three slots on
                 * containers that no longer exist. */
                lv_obj_add_event_cb(parent, on_sheet_deleted, LV_EVENT_DELETE, NULL);
            }
            s_sheets[i].at = parent;
            /* The whole parsed set: a sheet's widgets point into its text and
             * its name arena exactly as a screen's do. */
            parsed_free(&s_sheets[i].p);
            s_sheets[i].p = p;
            return ESP_OK;
        }
    }
    /* Rendering anyway would leave widgets pointing into a document nothing
     * owns - the dangling-id bug above, reintroduced. */
    ESP_LOGE(TAG, "no sheet slot left; %d is the bound", LUMILANG_SHEETS);
    lv_obj_clean(parent);
    parsed_free(&p);
    return ESP_ERR_NO_MEM;
}
