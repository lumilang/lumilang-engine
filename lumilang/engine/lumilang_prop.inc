#pragma once
/* The size-class cascade a `when` selects, P()/bound()/truthy(), and the table
 * a state change is patched from. A part of lumilang.c. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* ------------------------------------------------------- property lookup --- */

/* CLASS_IDX1 (generated/lumilang_tables.h) indexes a `when` patch's layout keys;
 * bit position is the index. @req UI-19 */
/* One-based, so an unstated key is a zero and needs no range designator. */
static inline int class_key_index(int key)
{
    return (key > LUMIK_UNKNOWN && key < LUMIK__COUNT)
         ? (int) CLASS_IDX1[key] - 1 : -1;
}

/* The most specific ACTIVE size class's patch of the key, else the
 * declaration's own value. A later class wins, so the walk is last-down.
 * @req UI-19 */
/* @cost O(1) per lookup; bounded: N_CLASSES 6 fixed */
LUMILANG_HOT static lumiv_t patched_in(const ctx_t *c, lumiv_t obj, lumiv_t when, int key)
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
static bool bound_group(const ctx_t *c, lumiv_t v, double *out);

/* A conditional class: `$` or, since UI-59, `expr`. */
LUMILANG_HOT static bool is_cond_ref(lumiv_t ref)
{
    return lumiv_is_obj(ref) && (lumiv_ok(lumiv_get(ref, LUMIK__)) || lumiv_is_expr_binding(ref));
}

/* The class `name` names, in the scope it was written in; out of line, not at each caller. */
static __attribute__((noinline)) lumiv_t class_named(const ctx_t *context, lumiv_t name)
{
    return lumis_style_at(context->scopes, lumiv_scope(name), context->styles, name);
}

/* Flatten one `class` entry onto `out`, in application order: last named wins. A
 * style name stays a by-name lookup, because the document invents it.
 * @req UI-8 @req UI-19 */
/* @cost O(1) per call; bounded: class_get indexed */
static void flatten_ref(ctx_t *c, lumiv_t ref, uint16_t *out, int *n, int depth)
{
    if (depth > LUMILANG_NODE_CLASSES) return;   /* a condition nested past reason */
    ref = lumiv_val(ref);   /* an array's param element, UI-58 */
    if (lumiv_is_str(ref)) {
        unsigned len = 0;
        const char *nm = lumiv_span(ref, &len);
        lumiv_t st = class_named(c, ref);
        if (!lumiv_ok(st)) {
            LUMILOG(W, 49, "style '%.*s' is not in the document", (int) len, nm);
            return;
        }
        if (*n >= LUMILANG_NODE_CLASSES) {
            LUMILOG(W, 50, "'%.*s' is past the %d classes one node may name; "
                          "it is not applied", (int) len, nm, LUMILANG_NODE_CLASSES);
            return;
        }
        out[(*n)++] = st.h;
    } else if (lumiv_is_arr(ref)) {
        LUMIV_FOREACH(r, ref) flatten_ref(c, r, out, n, depth + 1);
    } else if (is_cond_ref(ref)) {
        bool t = truthy(c, ref);
        c->cls_picks = c->cls_picks & 0x8000u ? 0 : (uint16_t) (c->cls_picks << 1 | t);
        lumiv_t branch = lumiv_get(ref, t ? LUMIK_THEN : LUMIK_ELSE);
        if (lumiv_ok(branch)) flatten_ref(c, branch, out, n, depth + 1);
    }
}

/* The branch each condition in `ref` takes, in flatten_ref()'s order and as it records them in `cls_picks`, a bit each
 * under a leading 1: two equal answers flatten to the same classes. 0 past 15 conditions. @req UI-59 */
/* @cost O(texts + instr) per call; as truthy */
LUMILANG_HOT static uint16_t picks_of(ctx_t *c, lumiv_t ref, uint16_t sig, int depth)
{
    if (!sig || depth > LUMILANG_NODE_CLASSES) return sig;
    ref = lumiv_val(ref);
    if (lumiv_is_arr(ref)) {
        LUMIV_FOREACH(r, ref) sig = picks_of(c, r, sig, depth + 1);
        return sig;
    }
    if (!is_cond_ref(ref)) return sig;
    if (sig & 0x8000u) return 0;
    bool t = truthy(c, ref);
    lumiv_t branch = lumiv_get(ref, t ? LUMIK_THEN : LUMIK_ELSE);
    sig = (uint16_t) (sig << 1 | t);
    return lumiv_ok(branch) ? picks_of(c, branch, sig, depth + 1) : sig;
}

/* resolve_node_classes()'s `class`, as picks_of() answers it. */
/* @cost O(texts + instr) per node; as picks_of */
static uint16_t class_picks(ctx_t *c, lumiv_t node)
{
    lumiv_t sref = lumiv_ok(c->styles) || c->scopes->rewrites ? patched(c, node, LUMIK_CLASS) : lumiv_none();
    return picks_of(c, sref, 1, 0);
}

/* The keys a pick may move in place (LUMIP_REPAINT), as bits: first the paint apply_paint_in() writes, then the box keys
 * apply_shape_in() writes again, then a font, as one bit per ROLE_LADDER_V role and one for any other. */
static const unsigned char REPAINT_KEY[] = {
    LUMIK_BACKGROUND_COLOR, LUMIK_BACKGROUND_OPACITY, LUMIK_COLOR, LUMIK_TINT, LUMIK_BORDER_COLOR, LUMIK_OPACITY,
    LUMIK_BORDER_WIDTH, LUMIK_BORDER_RADIUS, LUMIK_GRADIENT_TO, LUMIK_GRADIENT_DIRECTION, LUMIK_FONT,
};
#define REPAINT_PAINT_KEY_COUNT 6
#define N_REPAINT_KEY (sizeof REPAINT_KEY / sizeof REPAINT_KEY[0])
#define REPAINT_PAINT_BITS ((1 << REPAINT_PAINT_KEY_COUNT) - 1)
#define REPAINT_BOX_BITS (0xF << REPAINT_PAINT_KEY_COUNT)
#define REPAINT_FONT_SHIFT (N_REPAINT_KEY - 1)
#define REPAINT_FONT_OTHER (1 << (REPAINT_FONT_SHIFT + N_ROLES))   /* not a ladder role: two of them may differ */
#define REPAINT_FONT_BITS ((REPAINT_FONT_OTHER << 1) - (1 << REPAINT_FONT_SHIFT))
#define REPAINT_RESHAPE (1 << 7)   /* an LUMIP_REPAINT entry's keys: its classes' box keys written again, its box laid out */

/* The REPAINT_KEY bits `st` states; with `only`, -1 if it states any other key. */
/* @cost O(keys) per class; keys <= 48 */
static int repaint_bits(lumiv_t st, bool only)
{
    int bits = 0;
    LUMIV_FOREACH(value, st) {
        int key = lumiv_key(value);
        unsigned key_index = 0, role = 0;
        while (key_index < N_REPAINT_KEY && REPAINT_KEY[key_index] != key) key_index++;
        if (key == LUMIK_FONT)
            while (role < N_ROLES && ROLE_LADDER_V[role] != lumiv_vocab(value)) role++;
        if (key_index < N_REPAINT_KEY) bits |= 1 << (key_index + role);
        else if (only) return -1;
    }
    return bits;
}

/* What every class `reference` can name, down both branches of each condition, states; -1 past paint. `*every`: what
 * each way it resolves states. */
/* @cost O(cls) per call; cls <= 8 a node's classes (LUMILANG_NODE_CLASSES), each branch walked once */
static int pick_bits(ctx_t *context, lumiv_t reference, int depth, int *every)
{
    *every = 0;
    if (depth > LUMILANG_NODE_CLASSES) return -1;
    reference = lumiv_val(reference);
    if (lumiv_is_str(reference)) {
        lumiv_t style = class_named(context, reference);
        return *every = lumiv_ok(style) ? repaint_bits(style, true) : 0;
    }
    int bits = 0, each;
    if (lumiv_is_arr(reference)) {
        LUMIV_FOREACH(named, reference) {
            int named_bits = pick_bits(context, named, depth + 1, &each);
            if (named_bits < 0) return -1;
            bits |= named_bits;
            *every |= each;
        }
    } else if (is_cond_ref(reference)) {
        *every = -1;
        for (int branch = 0; branch < 2; branch++) {
            lumiv_t chosen = lumiv_get(reference, branch ? LUMIK_ELSE : LUMIK_THEN);
            int chosen_bits = lumiv_ok(chosen) ? pick_bits(context, chosen, depth + 1, &each) : (each = 0);
            if (chosen_bits < 0) return -1;
            bits |= chosen_bits;
            *every &= each;
        }
    }
    return bits;
}

/* The REPAINT_KEY bits a pick may set that no class the node always has sets: a text, tint or border colour, which a
 * patch puts back as the build left it before the classes painted (none, or the theme's `fg` text every container
 * carries), then paints the classes again. Not a fill or an opacity, whose writes reach other properties. */
#define REPAINT_UNSETTABLE 0x1C
#define REPAINT_TEXT_FOREGROUND (1 << 6)   /* with the text colour unset: it was the theme's `fg` before the classes */
static const lv_style_prop_t REPAINT_PROPERTY[REPAINT_PAINT_KEY_COUNT] = {
    LV_STYLE_BG_COLOR, LV_STYLE_BG_OPA, LV_STYLE_TEXT_COLOR, LV_STYLE_IMAGE_RECOLOR, LV_STYLE_BORDER_COLOR, LV_STYLE_OPA,
};

/* `unset` as `widget` can be put back to before its classes (plus REPAINT_TEXT_FOREGROUND), or -1: a value of its own the patch
 * cannot name, or a `while` look that could move it. */
/* @cost O(cls) per node; cls <= 8 (LUMILANG_NODE_CLASSES) */
static int repaint_unsettable(const ctx_t *context, lv_obj_t *widget, lumiv_t node, lumiv_t one, int unset)
{
    if (!widget || lumiv_ok(lumiv_get(node, LUMIK_WHILE))) return -1;
    LUMIV_FOREACH(named, lumiv_is_arr(one) ? one : lumiv_none()) {
        lumiv_t value = lumiv_val(named), style = lumiv_is_str(value) ? class_named(context, value) : lumiv_none();
        if (lumiv_ok(lumiv_get(style, LUMIK_WHILE))) return -1;
    }
    lv_style_value_t held;
    for (unsigned key_index = 0; key_index < REPAINT_PAINT_KEY_COUNT; key_index++) {
        if (!(unset >> key_index & 1) || lv_obj_get_local_style_prop(widget, REPAINT_PROPERTY[key_index], &held, LV_PART_MAIN) != LV_STYLE_RES_FOUND)
            continue;
        if (REPAINT_KEY[key_index] != LUMIK_COLOR || !lv_color_eq(held.color, lumilang_token("fg"))) return -1;
        unset |= REPAINT_TEXT_FOREGROUND;
    }
    return unset;
}

/* Whether the font a pick may name never moves: every way its classes resolve (`every`) names one ladder role, alike
 * with the classes the node always has, on a widget that takes a font (`texted`); or it names none. */
static bool repaint_font_held(int picked, int base, int every, bool texted)
{
    int fonts = (picked | base) & REPAINT_FONT_BITS;
    return !(picked & REPAINT_FONT_BITS) || (texted && !(fonts & (fonts - 1)) && !(fonts & (~every | REPAINT_FONT_OTHER)));
}

/* repaint_pick()'s answer for the keys a pick names (`picked`) over those the node always has (`base`) and those each way
 * its classes resolve state (`every`): a box key every way states moves in place on a box, row or column, the classes
 * writing it again; a font only when every way names one ladder role, which a label takes too. */
/* @cost O(cls) per node; as repaint_unsettable */
static int repaint_verdict(ctx_t *context, lv_obj_t *widget, lumiv_t node, lumiv_t one, int picked, int base, int every, int *unset)
{
    int extra = picked & ~base & REPAINT_PAINT_BITS, rewrite = picked & REPAINT_BOX_BITS;
    int type = lumiv_vocab(patched(context, node, LUMIK_TYPE));
    bool boxed = type == LUMIVV_BOX || type == LUMIVV_ROW || type == LUMIVV_COL;   /* nothing else sized off its border */
    if (!picked || (extra & ~REPAINT_UNSETTABLE) || (rewrite & ~every) || (rewrite && !boxed)
        || !repaint_font_held(picked, base, every, boxed || type == LUMIVV_LABEL))
        return 0;
    int back = extra ? repaint_unsettable(context, widget, node, one, extra) : 0;
    if (back < 0) return 0;
    *unset = back;
    return ((base | extra) & REPAINT_PAINT_BITS) | (rewrite ? REPAINT_RESHAPE : 0);
}

/* Whether `node`'s conditions only pick paint that a class it always has (or its own `style`) states too, or that
 * `widget` can be put back to (repaint_unsettable()), or a box key or font repaint_verdict() admits: then a pick is
 * patched in place. The REPAINT_KEY bits it writes, or 0; `*unset` the ones a patch takes off first. */
/* @cost O(cls x keys) per node; cls <= 8 (LUMILANG_NODE_CLASSES), keys <= 48 */
static int repaint_pick(ctx_t *context, lv_obj_t *widget, lumiv_t node, lumiv_t reference, int *unset)
{
    *unset = 0;
    if (context->in_repeat || context->template_mode || !lumilang_theme_has_ladder()) return 0;   /* the hairline is not a key */
    int picked = 0, base = 0, every = 0, each;
    lumiv_t one = lumiv_val(reference);
    bool arr = lumiv_is_arr(one);
    LUMIV_FOREACH(r, arr ? one : lumiv_none()) {
        lumiv_t v = lumiv_val(r);
        if (lumiv_is_str(v)) {
            lumiv_t style = class_named(context, v);
            if (lumiv_ok(style)) base |= repaint_bits(style, false);
        } else {
            int bits = pick_bits(context, v, 1, &each);
            if (bits < 0) return 0;
            picked |= bits;
            every |= each;
        }
    }
    if (!arr) {
        int bits = pick_bits(context, one, 0, &each);
        if (bits < 0) return 0;
        picked = bits;
        every = each;
    }
    lumiv_t own = lumiv_get(node, LUMIK_STYLE);
    if (lumiv_is_obj(own)) base |= repaint_bits(own, false);
    return repaint_verdict(context, widget, node, one, picked, base, every | base, unset);
}

/* Which layout keys one class states. Inactive `when` patches are left out
 * because P() would not read them either. @req UI-19 */
/* @cost O(keys) per class; keys <= 48 over its body and its active `when` patches (<= N_CLASSES, 6), each read once */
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
/* @cost O(masks) per call; masks = cached class-key masks */
static uint32_t class_keys_cached(ctx_t *c, lumiv_t st)
{
    for (int i = 0; i < c->n_masks; i++)
        if (c->masks[i].of == st.h) return c->masks[i].keys;
    return class_key_mask(c, st);
}

static uint32_t s_class_resolves;   /* test-only: lumilang_class_debug_count() */

/* The instance a resolution holds for: per scope (UI-58), and per outer index in a nested repeat. */
static int32_t class_instance(const ctx_t *context, lumiv_t node)
{
    return (context->in_repeat ? context->repeat_i : -1) + ((int32_t) node.s << 8) + ((int32_t) context->outer_i << 16);
}

/* Whether `context` holds `node`'s classes resolved in this instance. */
static bool classes_held(const ctx_t *context, lumiv_t node)
{
    return context->cls_valid && context->cls_node == node.h && context->cls_inst == class_instance(context, node)
        && context->cls_scope.d == context->scope.d && context->cls_scope.h == context->scope.h;
}

/* ONE resolution read by both halves: two walks of the same `class` could disagree
 * about which branch a condition picked, and a node painted by one class and
 * sized by another is a failure no check here would name. @req UI-19 */
/* @cost O(cls) per call; cls <= 8 a node's classes (LUMILANG_NODE_CLASSES); bounded: class_get is indexed */
static void resolve_node_classes(ctx_t *c, lumiv_t node)
{
    if (classes_held(c, node)) return;
    c->cls_node = node.h;
    c->cls_inst = class_instance(c, node);
    c->cls_scope = c->scope;
    c->cls_valid = true;
    s_class_resolves++;
    c->n_cls = 0;
    c->cls_picks = 1;
    c->cls_keys = 0;
    c->cls_ref = 0;
    /* `class` is not a class key, so this cannot recurse. */
    lumiv_t sref = lumiv_ok(c->styles) || c->scopes->rewrites ? patched(c, node, LUMIK_CLASS) : lumiv_none();
    if (lumiv_ok(sref)) {
        c->cls_ref = sref.h;
        c->cls_ref_s = sref.s;
        flatten_ref(c, sref, c->cls, &c->n_cls, 0);
    }
    /* A nameless class, last so it wins; never read from a `when`. @req UI-52 */
    lumiv_t own = lumiv_get(node, LUMIK_STYLE);
    c->cls_own = lumiv_is_obj(own);
    c->cls_own_s = own.s;
    if (c->cls_own) c->cls[c->n_cls++] = own.h;
    for (int i = 0; i < c->n_cls; i++)
        c->cls_keys |= class_keys_cached(c, cls_node(c, i));
}

/* One `when` probe per node, since the calls arrive grouped by node. A handle,
 * so it cannot alias a node of a freed document; cleared per render anyway. */
static uint32_t s_when_memo_node;   /* handle, then the scope it is read in above it */
static lumiv_t s_when_memo_when;
static const luminode_doc_t *s_when_memo_doc;

static void when_memo_clear(void)
{
    s_when_memo_node = 0;
    s_when_memo_when = lumiv_none();
    s_when_memo_doc = NULL;
}

/* patched(), for the one declaration P() reads on every call. @req CAP-3 */
/* `node`'s own `key`: an instance's placement overrides its definition root's. @req UI-58 */
LUMIV_INLINE lumiv_t node_member(lumiv_t node, int key)
{
    lumiv_t v = node.s ? lumis_placed(node, key) : lumiv_none();
    return lumiv_ok(v) ? v : lumiv_get(node, key);
}

LUMILANG_HOT static lumiv_t patched_node(const ctx_t *c, lumiv_t node, int key)
{
    uint32_t key32 = node.h | (uint32_t) node.s << 16;
    if (node.d != s_when_memo_doc || key32 != s_when_memo_node) {
        s_when_memo_doc = node.d;
        s_when_memo_node = key32;
        s_when_memo_when = node_member(node, LUMIK_WHEN);
    }
    if (lumiv_ok(s_when_memo_when)) {
        for (int i = N_CLASSES - 1; i >= 0; i--) {
            if (!c->active[i]) continue;
            lumiv_t v = lumiv_get(lumiv_get(s_when_memo_when, LUMIK_CLASS_FIRST + i), key);
            if (lumiv_ok(v)) return v;
        }
    }
    return node_member(node, key);
}

/* SPEC.md section 5's four levels: the node's `when` patch, its own value, then
 * each class it names - `when` then value - from the LAST name in `class` back.
 * Only the eighteen class keys reach the class walk. @req UI-19 */
/* @cost O(1) per lookup; bounded: a node's classes <= 8 and class_get indexed (#1682) */
static lumiv_t P(ctx_t *c, lumiv_t node, int key)
{
    lumiv_t v = patched_node(c, node, key);
    if (lumiv_ok(v)) return v;
    /* Cheap test first: most nodes name no class. @req CAP-3 */
    int idx = class_key_index(key);
    if (idx < 0) return lumiv_none();
    resolve_node_classes(c, node);
    if (!(c->cls_keys & (1u << idx))) return lumiv_none();
    for (int i = c->n_cls - 1; i >= 0; i--) {
        v = patched(c, cls_node(c, i), key);
        if (lumiv_ok(v)) return v;
    }
    return lumiv_none();
}

/* A literal or a {"$": key} binding; a "." key reads the `each` item, and
 * outside a template resolves to nothing, logged as a document error; a key
 * naming an entry of the enclosing repeat's `binding` reads its array at `i`.
 * WHERE THE TWO DOCUMENTS MEET: every lookup returns a node of the STATE.
 * @req DEV-3 @req UI-51 */
/* @cost O(keys) per call; keys = a state object's names (turntable 22) */
static lumiv_t bound(const ctx_t *c, lumiv_t v)
{
    if (!lumiv_is_obj(v)) return v;
    lumiv_t key = lumiv_get(v, LUMIK__);
    if (!lumiv_is_str(key)) return v;
    unsigned len = 0;
    const char *k = lumiv_span(key, &len);
    if (len && k[0] == '.') {
        if (!lumiv_ok(c->scope)) {
            LUMILOG(W, 51, "binding '%.*s' outside an each: nothing to read",
                     (int) len, k);
            return lumiv_none();
        }
        return lumiv_get_name(c->scope, k + 1, len - 1);
    }
    lumiv_t entry, el = ctx_binding_el(c, k, len, &entry);
    double g;
    if (lumiv_ok(entry)) return el;   /* absent -> caller keeps its default */
    return lumis_state(c->state, c->scopes, v.s, k, len, ctx_group_local(c, v.s) && shapes_bind_lookup(c->shapes, k, len, &g));
}

/* A flag's value: a `$` binding or an `expr`, then its comparison if it has one. */
/* @cost O(texts + instr) per eval; texts as expr_compiled, instr <= 64 */
LUMILANG_HOT static bool truthy(const ctx_t *c, lumiv_t v)
{
    if (lumiv_is_bool(v)) return lumiv_is_true(v);
    if (!lumiv_is_obj(v)) return false;
    double n = 0;
    bool known;
    if (lumiv_is_expr_binding(v)) {
        known = expr_binding_eval(c, v, repeat_i_of(c), repeat_total_of(c), &n, NULL);
    } else {
        lumiv_t val = bound(c, v);
        known = lumiv_is_num(val);
        n = known ? lumiv_dbl(val) : 0;
    }
    if (bound_group(c, v, &n)) known = true;
    if (!known) n = 0;
    lumiv_t t;
    if (lumiv_ok(t = lumiv_get(v, LUMIK_EQ))) return n == lumiv_dbl(t);
    if (lumiv_ok(t = lumiv_get(v, LUMIK_NE))) return n != lumiv_dbl(t);
    if (lumiv_ok(t = lumiv_get(v, LUMIK_GT))) return n >  lumiv_dbl(t);
    if (lumiv_ok(t = lumiv_get(v, LUMIK_LT))) return n <  lumiv_dbl(t);
    if (lumiv_ok(t = lumiv_get(v, LUMIK_GE))) return n >= lumiv_dbl(t);
    if (lumiv_ok(t = lumiv_get(v, LUMIK_LE))) return n <= lumiv_dbl(t);
    return known && n != 0;
}

/* Whether an `expr` binding reads the state (or `tick`), so a patch must re-read it. */
/* @cost O(texts + instr) per call; as truthy */
static bool expr_reads(const ctx_t *c, lumiv_t v)
{
    double r;
    bool reads = false;
    if (lumiv_is_expr_binding(v)) expr_binding_eval(c, v, repeat_i_of(c), repeat_total_of(c), &r, &reads);
    return reads;
}

/* A `line`'s tick/resize re-evaluation
 * (lumilang_line_frame.inc) has no ctx_t of its own and reads the screen's live
 * state (live_state_doc()) instead. Both triggers
 * recompute EVERY dynamic run on the line: through a flat state lookup, a
 * binding name read 0 on every frame once another point used `progress` or
 * a geometry name. @req UI-43 @req UI-51 */
/* @cost O(names) per read; names = state names (turntable 22), as lumiv_get_name and lumis_state_num */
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

/* ----------------------------------------- a state change, patched in ----- */

/* A state change patches the widgets it moved instead of rebuilding the tree.
 *
 * build() RECORDS, as a side effect of building, every place it resolved a
 * value out of the state; a second traversal mirroring build() would have to
 * agree with it forever, and this cannot drift because build() populates it.
 *
 * A COND entry cannot be patched - a different answer is a different tree - so
 * every COND is re-resolved FIRST: a moved one builds its gate again, or the
 * screen. @req DEV-3 @req UI-15 */

/* Heap, sized to the screen as its build records it and freed with it. A cap
 * or a failed grow turns the whole build's recording off rather than
 * truncating (a partial table would leave widgets stale): the screen rebuilds
 * on each state change and a drag on it repaints only on release. It caps the
 * entries live on the screen, every gate's counted; lumilangcheck's
 * FAST_PATCH_ENTRIES matches it (test_lumilangcheck.mjs). @req UI-57 */
#define LUMILANG_FAST_ENTRIES 256
#define LUMILANG_FAST_GROW    16

typedef enum {
    LUMIP_TEXT = 1,    /* a label's own text                                    */
    LUMIP_TEXT_SUB,    /* the label build() makes for an arc's or button's text */
    LUMIP_VALUE_ARC, LUMIP_VALUE_BAR, LUMIP_VALUE_SLIDER, LUMIP_VALUE_TOGGLE,
    LUMIP_VALUE_LINE_NEEDLE,   /* a `line`'s bound needle tip, @req UI-30       */
    LUMIP_VALUE_LINE_FLOW,     /* a `line`'s flow magnitude, @req UI-36         */
    LUMIP_VALUE_LINE_TREND,    /* a `line`'s newest sample, @req UI-38          */
    /* a `line`'s `{"expr":...}` points that reference a named binding but
     * never `tick`: `e->binding` is unused (lumiv_none()) - which of possibly
     * several names moved is not tracked, the whole line's points are
     * simply recomputed. A line with any tick-referencing point instead
     * runs line_pt_expr_run()'s own per-frame anim, which already
     * recomputes every point of that line, so this kind is never added for
     * one. @req UI-43 */
    LUMIP_VALUE_LINE_POINTS,
    LUMIP_HEIGHT,      /* a bound `height`, @req UI-41                          */
    LUMIP_WIDTH,       /* a bound `width`, @req UI-55                           */
    LUMIP_AT,          /* an `at` that reads state: placed again, @req UI-55    */
    LUMIP_VALUE_LINE_ROTATE,   /* a shape's `rotate` that reads state, @req UI-50 */
    LUMIP_DISABLED,    /* LV_STATE_DISABLED                                     */
    LUMIP_CHECKED,     /* LV_STATE_CHECKED, @req UI-56                          */
    LUMIP_VERB,        /* structural: a bound `emit` must resolve to the same verb, @req UI-57 */
    LUMIP_COND,        /* structural: this must resolve the same way again      */
    LUMIP_SHAPES,      /* a `shapes` group, updated as one, @req UI-59          */
    LUMIP_IMAGE,       /* an image's bound `src`; anim_target holds `alt`, or in a repeat its instance and `alt` rides on the widget (alt_carrier), @req UI-60 */
    LUMIP_TINT,        /* an image's bound or conditional `tint`, @req UI-60 */
    LUMIP_PICK,        /* a label's `text` or an image's `src` a condition picks, faded in place, @req UI-66 */
    LUMIP_REPAINT,     /* a node's paint-only class pick, painted again in place; binding: the node, anim_target: its picks, @req UI-92 */
    LUMIP_INPUT,       /* a text field's bound `value`, shown while nobody types, @req UI-106 */
    LUMIP_LIST,        /* an `each` whose rows read only their item: kept, or its rows realised again when its array moved; structural when it is no array, @req DEV-3 */
} lumip_kind_t;

/* A BARE HANDLE, the one place a handle travels without its array, sound
 * because `state_binding()` is true only of a binding IN THE DOCUMENT. Which
 * document is checked first, by `doc_same` and `s_lumip_describes_screen`.
 * @req DEV-3 */
#define LUMIP_BUILT_AS 1u
#define LUMIP_SNAP     2u   /* `motion: {"kind": "none"}` - this value never eases */
#define LUMIP_GATED    4u   /* a COND anchoring a gate (`gate`): its subtree's entries are the gate's, @req UI-15 */
#define LUMIP_DIRTY    8u   /* a gate whose COND moved: the patch pass builds it again */

/* Twelve bytes on the target, held there by the CAP-3 ratchet. */
typedef struct {
    union {
        lv_obj_t *obj;           /* unused by a COND */
        struct gate_s *gate;     /* LUMIP_GATED's */
    };
    uint16_t     binding;
    uint16_t     kind : 5, flags : 4;
    uint16_t     keys : 7;       /* what its last patch read, as s_rd_keys; 0 unknown: read it again @req UI-57 */
    /* @req UI-28 - the value a sweep was asked to reach, so a patch of some
     * unrelated field mid-flight is not read as this value moving again. */
    /* The lumip_kind_in_scope() kinds repurpose these bytes (UI-51):
     * their patches never read them (the only reader, entry_live()'s default case, sits
     * behind LUMIP_VALUE_ARC/LINE_NEEDLE's own retarget path), so
     * lumip_repeat_pack()/_unpack() below carry a `repeat` instance's own
     * `i`/`total` and `repeat.binding` instead of growing this struct. 0
     * unpacks to `i=total=0` and no binding, a plain bound `height`. */
    int32_t      anim_target;
} lumip_entry_t;
_Static_assert(LUMIP_LIST < 32 && LUMIP_DIRTY < 16, "a kind fits 5 bits, the flags 4");
_Static_assert(sizeof(void *) != 4 || sizeof(lumip_entry_t) == 12, "an entry is 12 B on a 32-bit target");

/* `i` and `total` fit a byte each ($defs/node_repeat caps count at LUMILANG_REPEAT_MAX_COUNT, asserted
 * to fit a uint8_t at its #define); the binding handle takes the top half. @req UI-49 @req UI-51 */
static inline int32_t lumip_repeat_pack(int32_t i, int32_t total, uint16_t binding)
{
    return (int32_t) ((uint32_t) (uint8_t) i | (uint32_t) (uint8_t) total << 8
                      | (uint32_t) binding << 16);
}

static inline void lumip_repeat_unpack(int32_t packed, int32_t *i, int32_t *total,
                                    uint16_t *binding)
{
    uint32_t u = (uint32_t) packed;
    *i = (int32_t) (u & 0xFFu);
    *total = (int32_t) (u >> 8 & 0xFFu);
    *binding = (uint16_t) (u >> 16);
}

/* The theme directory is LVGL-free, so a role's curve is a LUMILANG_CURVE_*
 * token. LUMILANG_LV_PATH() pastes it at compile time, for the const
 * descriptors; anim_path_of() below is the same map at runtime. */
#define LUMILANG_LV_PATH_LUMILANG_CURVE_LINEAR      lv_anim_path_linear
#define LUMILANG_LV_PATH_LUMILANG_CURVE_EASE_IN     lv_anim_path_ease_in
#define LUMILANG_LV_PATH_LUMILANG_CURVE_EASE_OUT    lv_anim_path_ease_out
#define LUMILANG_LV_PATH_LUMILANG_CURVE_EASE_IN_OUT lv_anim_path_ease_in_out
#define LUMILANG_LV_PATH_LUMILANG_CURVE_STEP        lv_anim_path_step
#define LUMILANG_LV_PATH_(c) LUMILANG_LV_PATH_##c
#define LUMILANG_LV_PATH(c)  LUMILANG_LV_PATH_(c)

static lv_anim_path_cb_t anim_path_of(lumilang_curve_t c)
{
    switch (c) {
    case LUMILANG_CURVE_EASE_IN:     return lv_anim_path_ease_in;
    case LUMILANG_CURVE_EASE_OUT:    return lv_anim_path_ease_out;
    case LUMILANG_CURVE_EASE_IN_OUT: return lv_anim_path_ease_in_out;
    case LUMILANG_CURVE_STEP:        return lv_anim_path_step;
    case LUMILANG_CURVE_OVERSHOOT:   return lv_anim_path_overshoot;
    case LUMILANG_CURVE_BOUNCE:      return lv_anim_path_bounce;
    default:                      return lv_anim_path_linear;
    }
}

/* The follow role's period from the last two retarget intervals; 0 until they agree. */
static uint32_t follow_step(uint32_t *last_ms, uint16_t *interval_ms)
{
    uint32_t now = lv_tick_get();
    uint32_t gap = now - *last_ms;
    uint32_t period = lumilang_motion_follow_period(*interval_ms, gap);
    *last_ms = now;
    *interval_ms = gap > 0xFFFFu ? 0xFFFFu : (uint16_t) gap;
    return period;
}

/* LVGL's paths multiply step * jump in int32 and wrap from a jump of 2^21 (#3657): from 2^20 the curve is asked on a 2^20 unit. @req SEC-22 */
#define ANIMATION_WIDE_SHIFT 20

static int32_t animation_wide(const lv_anim_t *animation, lv_anim_path_cb_t path)
{
    lv_anim_t unit = *animation;
    unit.start_value = 0;
    unit.end_value = 1 << ANIMATION_WIDE_SHIFT;
    int64_t along = path(&unit);
    int64_t jump = (int64_t) animation->end_value - animation->start_value;
    return (int32_t) (animation->start_value + ((along * jump) >> ANIMATION_WIDE_SHIFT));
}

static int32_t animation_wide_value(const lv_anim_t *animation)
{
    return animation_wide(animation, LUMILANG_LV_PATH(LUMILANG_ROLE_VALUE_CURVE));
}

static int32_t animation_wide_follow(const lv_anim_t *animation)
{
    return animation_wide(animation, LUMILANG_LV_PATH(LUMILANG_ROLE_FOLLOW_CURVE));
}

/* Only a bound value's sweep spans millions, and it runs the value or the follow role's curve; any other keeps LVGL's path. */
static lv_anim_path_cb_t animation_wide_path_of(lumilang_curve_t curve)
{
    if (curve == LUMILANG_ROLE_FOLLOW_CURVE) return animation_wide_follow;
    return curve == LUMILANG_ROLE_VALUE_CURVE ? animation_wide_value : NULL;
}

static void anim_run(void *var, lv_anim_exec_xcb_t cb, int32_t from, int32_t to,
                     lumilang_motion_t m, uint32_t delay_ms)
{
    int64_t jump = (int64_t) to - from;
    bool millions = jump >= 1 << ANIMATION_WIDE_SHIFT || jump <= -(1 << ANIMATION_WIDE_SHIFT);
    lv_anim_path_cb_t wide = millions ? animation_wide_path_of(m.curve) : NULL;
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, var);
    lv_anim_set_exec_cb(&a, cb);
    lv_anim_set_values(&a, from, to);
    lv_anim_set_duration(&a, m.ms);
    lv_anim_set_delay(&a, delay_ms);
    lv_anim_set_path_cb(&a, wide ? wide : anim_path_of(m.curve));
    lv_anim_start(&a);
}

/* What builds a node again outside the recursion that first built it: a list's item, a gate. @req UI-15 */
typedef struct {
    uint16_t node, fs;     /* the node, and the scope it is read in */
    uint8_t flow, depth;   /* its parent's flow; build()'s depth at it */
    bool hug_w, hug_h, chain;
} later_t;

/* A subtree its conditions build or remove alone (#1604): what builds it again and the entries it recorded, but
 * the COND anchoring it in its parent's table; 20 B on the target. @req UI-15 */
#define GATE_FLOW   3u    /* bits: its parent's flow_t */
#define GATE_HUG_W  4u
#define GATE_HUG_H  8u
#define GATE_DRAG   16u   /* inside a `drag` node */
#define GATE_UP     32u   /* built: `obj` is its root, else the parent it is built into */
#define GATE_SCOPED 64u   /* a scope per entry follows `e` */
#define GATE_CHAIN  128u  /* its parent may hold gates (ctx_t kids_chain) */
/* `park` bits: a gate its own `hidden` hides keeps its widgets under LV_OBJ_FLAG_HIDDEN, unread, till it shows (#1769). */
#define PARK_OK     1u    /* its anchor is its node's own `hidden`, and its build started no animation */
#define PARK_ON     2u    /* parked: up, its root hidden by flag, its entries unread */
/* Set only under LUMILANG_PATCH_WHY: an anchor that is a `hidden`; a flip a COND inside the gate made, a hidden one. */
#define PARK_HID    4u
#define PARK_INNER  8u
#define PARK_INNER_HID 16u
#define PARK_INNER_REBUILD 32u
/* A gate build was short of pool or heap: parked gates were torn down, and none parks till the next screen (#1809). */
static bool s_park_short;
typedef struct gate_s {
    lv_obj_t *obj;
    uint16_t node, fs;    /* the node, and the scope it is read in */
    uint16_t base;        /* the parent's children before it that no gate builds */
    uint16_t n, nodes;    /* entries; widgets its build counted */
    int16_t route_gap;
    uint8_t depth, bits, park;
    lumip_entry_t e[];
} gate_t;
_Static_assert(sizeof(void *) != 4 || sizeof(gate_t) == 20, "a gate head is 20 B on a 32-bit target");

static lv_obj_t *gate_parent(const gate_t *g) { return g->bits & GATE_UP ? lv_obj_get_parent(g->obj) : g->obj; }
static uint16_t *gate_scope(gate_t *g) { return g->bits & GATE_SCOPED ? (uint16_t *) (g->e + g->n) : NULL; }
static bool lumip_gated(const lumip_entry_t *e) { return e->flags & LUMIP_GATED; }

/* The table being recorded into: the screen's, or a gate's while it builds. */
static lumip_entry_t *s_fp;
static int  s_n_fp, s_cap_fp;
/* The scope each entry reads in, beside `s_fp`; only a document with scopes has one. @req UI-58 */
static uint16_t *s_lumip_scope;
static int s_n_cond;     /* COND entries in s_fp not yet inside a gate */
static int s_lumip_live;    /* entries on the screen, every gate's included */

/* The table a pass walks, for lumip_scope_of(). */
static const lumip_entry_t *s_walk_e;
static const uint16_t *s_walk_scope;

static uint16_t lumip_scope_of(const lumip_entry_t *e) { return s_walk_scope ? s_walk_scope[e - s_walk_e] : 0; }

typedef struct { const lumip_entry_t *e; const uint16_t *scope; } lumip_walk_t;

/* `t` the table lumip_scope_of() reads until lumip_walk_end() puts the one before back. */
static lumip_walk_t lumip_walk(const lumip_entry_t *t, const uint16_t *scope)
{
    lumip_walk_t was = { s_walk_e, s_walk_scope };
    s_walk_e = t;
    s_walk_scope = scope;
    return was;
}

static void lumip_walk_end(lumip_walk_t was)
{
    s_walk_e = was.e;
    s_walk_scope = was.scope;
}

/* One slot per eased binding per `repeat` instance, heap-allocated as a build
 * tracks it so a document without `ease` pays nothing; past LUMILANG_EASE_SLOTS
 * it snaps. @req UI-49 */
#define LUMILANG_EASE_SLOTS 16
#define EASE_SPAN 1024
typedef struct {
    float    from, to;
    uint32_t last_ms;
    uint16_t binding, interval_ms;
    int16_t  p;          /* 0..EASE_SPAN along the curve; overshoot passes the end */
    uint16_t inst;       /* ease_key(); EASE_NAME: a `repeat.binding` entry, read by name in expressions */
} ease_slot_t;
#define EASE_NAME 0x8000u
static ease_slot_t *s_ease;
static uint8_t s_n_ease;
/* A sheet's handles index another document: its build must not touch the screen's slots. */
enum { EASE_READ, EASE_TRACK, EASE_OFF, EASE_FRAME };
static uint8_t s_ease_mode;
static bool s_ease_missed;   /* an eased binding a build could not track */

/* @cost O(eases) per call; eases <= 16 (LUMILANG_EASE_SLOTS) */
static ease_slot_t *ease_find(uint16_t binding, int32_t inst)
{
    for (int slot = 0; slot < s_n_ease; slot++) {   /* indexed: s_ease is NULL while none is held */
        ease_slot_t *s = &s_ease[slot];
        if (s->binding == binding && (s->inst & ~EASE_NAME) == (uint16_t) inst) return s;
    }
    return NULL;
}

/* @cost O(eases) per tracked binding; as ease_find */
static void ease_track(uint16_t binding, int32_t inst, double v, bool name)
{
    if (ease_find(binding, inst)) return;
    if (s_n_ease >= LUMILANG_EASE_SLOTS) {
        LUMILOG(D, 47, "more than %d eased bindings: the rest snap", LUMILANG_EASE_SLOTS);
        return;
    }
    /* Moves every slot, an animation's var: only a recording build, after lumip_anims_stop(). */
    if (s_ease_mode != EASE_TRACK) {
        s_ease_missed = true;   /* a gate built in a patch cannot have it: gate_flip() refuses */
        return;
    }
    ease_slot_t *grown = lumilang_realloc(s_ease, (s_n_ease + 1u) * sizeof *s_ease);
    if (!grown) {
        LUMILOG(W, 48, "no memory for an eased binding: it snaps");
        return;
    }
    s_ease = grown;
    s_ease[s_n_ease++] = (ease_slot_t) {
        .from = (float) v, .to = (float) v, .last_ms = lv_tick_get(),
        .binding = binding, .p = EASE_SPAN, .inst = (uint16_t) ((uint32_t) inst | (name ? EASE_NAME : 0u)) };
}

/* A patch for a value the device wrote itself (a drag, a `set`): what it moves lands now, past any role. @req UI-57 */
static bool s_local_pass;
/* ... and past an `ease` too when a finger writes it; a tap's `set` is timed by the `ease` it names. */
static bool s_local_finger;
/* A patch left a gate holding the pressed or dragged widget as it was: the lift flips it (zone_read). */
static bool s_flip_held;
/* A finger's or a server's pass (s_wr_on): the key buckets it moved; an entry whose `keys` miss them all is passed over. @req UI-57 */
static bool s_wr_on;
static bool s_server_pass;   /* kind_read_by_server()'s kinds are read whatever moved */
static uint8_t s_wr_mask;
static const luminode_doc_t *s_write_was, *s_write_now;   /* both alive until write_mask() has diffed them or the pass ends */
static uint32_t s_keys_skipped, s_keys_missed;   /* test-only: lumilang_keys_debug_counts() */
static bool s_keys_verify;                       /* test-only: lumilang_keys_debug_verify() */
static bool s_lumip_unpatchable;
static bool s_lumip_describes_screen;
static void lumip_anims_stop(void);
static void ease_exec_cb(void *var, int32_t p);

/* Whether `v` reads the STATE rather than a literal or a `.item`. The one
 * predicate deciding what is recorded, and the same question bound() asks. */
LUMILANG_HOT static bool state_binding(lumiv_t v)
{
    if (!lumiv_is_obj(v)) return false;
    lumiv_t k = lumiv_get(v, LUMIK__);
    unsigned len = 0;
    const char *p = lumiv_span(k, &len);
    return lumiv_is_str(k) && len > 0 && p[0] != '.';
}

/* state_binding() plus its EXPR-arm sibling (lumilang_internal.h) - the one
 * predicate resolve_h() (lumilang_build.inc) asks to decide whether a `height` is a
 * binding at all, either arm, rather than a literal $defs/size. No other
 * state_binding() call site needs this: the schema scopes the `expr` arm to
 * $defs/bound_size alone, so `text`/`value`/`hidden`/`disabled`/`on.*.emit`
 * never see this shape and stay on state_binding() unchanged. @req UI-41 */
static bool h_binding(lumiv_t v)
{
    return state_binding(v) || lumiv_is_expr_binding(v);
}

/* Not a warning: for a document with a list or a layer this is the normal
 * answer, on every render. */
static void lumip_stop_recording(void)
{
    s_lumip_unpatchable = true;
}

/* Whether `v` is a `$` naming an entry of this build's repeat.binding. @req UI-51 */
/* @cost O(keys) per call; keys <= 48 */
static bool repeat_bound(const ctx_t *c, lumiv_t v)
{
    if (lumiv_is_expr_binding(v)) return c->in_repeat;
    unsigned len = 0;
    const char *k = state_binding(v) ? lumiv_span(lumiv_get(v, LUMIK__), &len) : NULL;
    lumiv_t entry;
    ctx_binding_el(c, k, len, &entry);
    return lumiv_ok(entry);
}

/* repeat_bound() of a recorded binding: a text list reads a repeat's index or `binding` when a part does. @req UI-132 */
/* @cost O(8 x keys) per call; parts <= TEXT_LIST_PARTS (8), keys <= 48 (repeat_bound's); bounded: a constant number of parts, repeat_bound() reads one name each */
static bool binding_in_repeat(const ctx_t *context, lumiv_t binding, lumip_kind_t kind)
{
    if (!lumiv_is_arr(binding) || (kind != LUMIP_TEXT && kind != LUMIP_TEXT_SUB)) return repeat_bound(context, binding);
    LUMIV_FOREACH(part, binding) if (repeat_bound(context, part)) return true;
    return false;
}

/* A `$` naming the shapes group's `binding`, which bound() cannot return; a repeat's own name wins. @req UI-59 */
/* @cost O(binds) per call; binds = a group's bindings (heatpump 10) */
LUMILANG_HOT static bool bound_group(const ctx_t *c, lumiv_t v, double *out)
{
    unsigned glen = 0;
    const char *name = state_binding(v) && ctx_group_local(c, v.s) && !repeat_bound(c, v) ? binding_key(v, &glen) : NULL;
    return name && shapes_bind_lookup(c->shapes, name, glen, out);
}

/* The kinds whose anim_target packs their repeat instance instead of a sweep. */
static bool lumip_kind_in_scope(lumip_kind_t k)
{
    return k == LUMIP_HEIGHT || k == LUMIP_WIDTH || k == LUMIP_AT || k == LUMIP_VALUE_LINE_ROTATE;
}

/* A finger-held widget is put back, a list re-pointed at the new state, a trend takes its per-patch sample. */
static bool kind_read_by_server(lumip_kind_t kind)
{
    return kind == LUMIP_VALUE_SLIDER || kind == LUMIP_VALUE_TOGGLE || kind == LUMIP_CHECKED || kind == LUMIP_INPUT || kind == LUMIP_LIST
           || kind == LUMIP_VALUE_LINE_TREND;
}

/* @cost O(length) per moved member; a written-out key */
static void moved_bucket(void *keys, const char *name, unsigned length)
{
    *(uint8_t *) keys |= (uint8_t) (1u << key_hash_bucket(NULL, 0, name, length));
}

/* An empty diff of two states luminode_same() parts (a host global) reads every bucket. */
/* @cost O(members + unknowns) per server pass, as luminode_members_moved, at its first call; O(1) after */
static uint8_t write_mask(void)
{
    if (s_write_now) {
        uint8_t keys = 0;
        s_wr_mask |= luminode_members_moved(s_write_was, s_write_now, moved_bucket, &keys) && keys ? keys : LUMIP_KEYS_ALL;
        s_write_now = NULL;
    }
    return s_wr_mask;
}

/* The kinds whose patch can change a widget's own measured size. */
static bool kind_resizes_widget(lumip_kind_t kind)
{
    return kind == LUMIP_TEXT || kind == LUMIP_TEXT_SUB || kind == LUMIP_HEIGHT || kind == LUMIP_WIDTH || kind == LUMIP_IMAGE
        || kind == LUMIP_PICK || kind == LUMIP_INPUT;
}

/* The kinds patch_one() re-reads through bound()/truthy() in their instance
 * (entry_enter() in lumilang.c); anim_target is theirs to pack it in. */
static bool lumip_kind_scoped(lumip_kind_t k)
{
    return k == LUMIP_TEXT || k == LUMIP_TEXT_SUB || k == LUMIP_DISABLED || k == LUMIP_CHECKED
        || k == LUMIP_COND || k == LUMIP_VERB || k == LUMIP_TINT || k == LUMIP_PICK || k == LUMIP_IMAGE || k == LUMIP_INPUT;
}

/* The gate block being recorded into (gate_swap()): its `n` holds the capacity, its scopes follow it. Blocks are
 * many and open at once while they build, so they grow by little. */
#define GATE_GROW 4
static gate_t *s_rec;

/* A recording gate block grown; its scopes moved up past the new capacity. */
static bool gate_grow(int cap)
{
    gate_t *g = lumilang_realloc(s_rec, sizeof *g + (size_t) cap * (sizeof *g->e + sizeof *s_lumip_scope));
    if (!g) return false;
    uint16_t *sc = (uint16_t *) (g->e + cap);
    memmove(sc, g->e + s_cap_fp, (size_t) s_cap_fp * sizeof *sc);
    memset(sc + s_cap_fp, 0, (size_t) (cap - s_cap_fp) * sizeof *sc);
    s_rec = g;
    s_fp = g->e;
    s_lumip_scope = sc;
    s_cap_fp = g->n = (uint16_t) cap;
    return true;
}

/* Moves every entry, an animation's var: only a recording build, after lumip_anims_stop(). */
static bool lumip_grow(void)
{
    if (s_rec) return gate_grow(s_cap_fp + GATE_GROW);
    int cap = s_cap_fp + LUMILANG_FAST_GROW;
    uint16_t *sc = s_lumip_scope ? lumilang_realloc(s_lumip_scope, (size_t) cap * sizeof *sc) : NULL;
    if (s_lumip_scope && !sc) return false;
    if (sc) s_lumip_scope = sc;
    lumip_entry_t *grown = lumilang_realloc(s_fp, (size_t) cap * sizeof *grown);
    if (!grown) return false;
    s_fp = grown;
    s_cap_fp = cap;
    return true;
}

/* The scope array, made the first time an entry reads in a component scope. @req UI-58 */
static bool lumip_scoped(void)
{
    if (s_lumip_scope) return true;
    s_lumip_scope = lumilang_calloc((size_t) s_cap_fp, sizeof *s_lumip_scope);
    return s_lumip_scope != NULL;
}

/* Defined in lumilang_motion.inc: a patch table's animations stopped, before a rebuild frees what they touch. */
static void lumip_drop(lumip_entry_t *t, int n);

/* Whether one more entry fits: under the cap, in the table (grown when full) and, for a scoped binding, in the scope table. */
static bool patch_entry_room(lumiv_t binding)
{
    return s_lumip_live < LUMILANG_FAST_ENTRIES && (s_n_fp != s_cap_fp || lumip_grow()) && (!binding.s || lumip_scoped());
}

/* NULL when this build records nothing - do not write past a refusal. */
/* @cost O(keys) per entry; keys <= 48, as binding_in_repeat */
static lumip_entry_t *lumip_add(ctx_t *c, lv_obj_t *o, lumiv_t binding, lumip_kind_t kind,
                          bool built_as)
{
    if (!c->record || s_lumip_unpatchable) return NULL;
    bool scoped = binding_in_repeat(c, binding, kind);
    /* A value kind's anim_target holds its sweep, not the instance a patch must read in. */
    if (scoped && !lumip_kind_scoped(kind) && !lumip_kind_in_scope(kind)) {
        lumip_stop_recording();
        return NULL;
    }
    if (!patch_entry_room(binding)) {
        LUMILOG(W, 52, "no room to record past %d bound properties (the cap, or no heap): this document rebuilds",
             s_lumip_live);
        lumip_stop_recording();
        return NULL;
    }
    if (s_lumip_scope) s_lumip_scope[s_n_fp] = binding.s;   /* the scope the binding reads in, a param's its caller's */
    lumip_entry_t *e = &s_fp[s_n_fp++];
    memset(e, 0, sizeof(*e));
    e->obj = o;
    e->binding = binding.h;
    e->kind = (uint8_t) kind;
    e->flags = built_as ? LUMIP_BUILT_AS : 0;
    s_lumip_live++;
    s_n_cond += kind == LUMIP_COND;
    if (scoped && lumip_kind_scoped(kind))
        e->anim_target = lumip_repeat_pack(c->repeat_i, c->repeat_total, c->repeat_binding.h);
    return e;
}

/* lumip_add() plus the bridge's seed for a bound value; an eased one snaps to
 * its slot, which does the easing. @req UI-28 @req UI-49 */
/* @cost O(1) per call; bounded: ease slots <= 16 (LUMILANG_EASE_SLOTS) */
static void lumip_add_value(ctx_t *c, lv_obj_t *o, lumiv_t val, lumip_kind_t k, int32_t v)
{
    lumip_entry_t *e = lumip_add(c, o, val, k, false);
    if (!e) return;
    e->anim_target = v;
    if (lumiv_eased(val) && k != LUMIP_VALUE_LINE_FLOW && k != LUMIP_VALUE_LINE_TREND) {
        ease_track(val.h, ease_of(val, 0), v, false);
        e->flags |= LUMIP_SNAP;
    }
}

/* `motion: {"kind": "none"}` on a node: its bound value snaps from now on. */
/* @cost O(fp) per call; fp = patch entries (one per bound property) */
static void lumip_mark_snap(lv_obj_t *o)
{
    for (int i = 0; i < s_n_fp; i++) {
        if (s_fp[i].obj == o && s_fp[i].kind >= LUMIP_VALUE_ARC
            && s_fp[i].kind <= LUMIP_VALUE_LINE_TREND) {
            s_fp[i].flags |= LUMIP_SNAP;
        }
    }
}

