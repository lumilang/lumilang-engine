#pragma once
/* The size-class cascade a `when` selects, P()/bound()/truthy(), and the table
 * a state change is patched from. A part of lumilang.c. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* A colour: a token or `#rrggbb` as written, or what a value gives, a number 0xRRGGBB or a name; false, `*now` not
 * written, where it gives none. */
/* @cost O(program + keys + tokens) per read; as value_read; bounded: a program runs once */
static bool value_color(const ctx_t *c, lumiv_t v, lv_color_t *now)
{
    if (!value_is(v)) return *now = token_of(v), true;
#if LUMILANG_COLOR_VALUES
    value_context_t x;
    value_result_t r;
    if (!value_read(c, v, repeat_i_of(c), repeat_total_of(c), &x, &r, NULL, value_lookup, NULL) || r.absent || (r.is_text && !r.length)) return false;
    *now = color_of_result(r.chars, r.length, r.number);
    return true;
#else
    char line[48];
    const char *name = value_name(c, v, line, sizeof line);
    if (name) *now = token_named(name, (unsigned) strlen(name));
    return name != NULL;
#endif
}

/* value_color(), black where a value gives none. */
/* @cost O(program + keys + tokens) per read; as value_color */
static lv_color_t color_of(const ctx_t *c, lumiv_t v)
{
    lv_color_t color = { 0 };
    value_color(c, v, &color);
    return color;
}

/* ------------------------------------------------------- property lookup --- */

/* CLASS_IDX1 (generated/lumilang_tables.h) indexes a `when` patch's layout keys;
 * bit position is the index. @req UI-19 */
/* One-based, so an unstated key is a zero and needs no range designator. */
static inline int class_key_index(int key)
{
    return (key > LUMIK_UNKNOWN && key < LUMIK__COUNT)
         ? (int) CLASS_IDX1[key] - 1 : -1;
}

#define CLASS_COLOR_VALUE (1u << 31)   /* in a class's key mask, past its layout keys: it states a colour that is a value */

/* Whether a class of document `d` may state a colour that is a value: the parser saw one. */
#define CLASS_VALUES_SEEN(d) (LUMILANG_COLOR_VALUES && ((d)->keys_seen & LUMINODE_SEEN_COLOR_VALUE))

/* CLASS_COLOR_VALUE where `value`, a class's member `key`, is a value in a key that takes `#rrggbb`. */
static uint32_t class_color_bit(lumiv_t value, int key)
{
    return (lumilang_key_classes(key) & LUMIC_HEX) && value_is(value) ? CLASS_COLOR_VALUE : 0u;
}

/* The bits a class's member `value` under `key` adds to its key mask; `live`: CLASS_VALUES_SEEN() of its document. */
LUMIV_INLINE uint32_t class_key_bits(lumiv_t value, int key, bool live)
{
    int index = class_key_index(key);
    return index >= 0 ? 1u << index : live ? class_color_bit(value, key) : 0u;
}

/* The slot a `when` member's name is for when it applies, else -1. Every reader of a `when` asks this one helper. */
static inline int when_slot(const ctx_t *context, lumiv_t member)
{
    unsigned slot = (unsigned) (lumiv_key(member) - LUMIK_CLASS_FIRST);
    return slot < N_CLASSES && (context->active >> slot & 1u) ? (int) slot : -1;
}

/* The patch `when` holds for slot `slot`, or none. */
static inline lumiv_t when_patch(lumiv_t when, int slot)
{
    return lumiv_get(when, LUMIK_CLASS_FIRST + slot);
}

/* The patch of `key` in `when` whose class applies and comes last, else none: the walk is last-down. @req UI-19 */
/* @cost O(1) per lookup; bounded: N_CLASSES 6 fixed */
LUMILANG_HOT static lumiv_t when_get(const ctx_t *context, lumiv_t when, int key)
{
    for (int slot = N_CLASSES - 1; slot >= 0; slot--) {
        if (!(context->active >> slot & 1u)) continue;
        lumiv_t value = lumiv_get(when_patch(when, slot), key);
        if (lumiv_ok(value)) return value;
    }
    return lumiv_none();
}

/* The most specific ACTIVE size class's patch of the key, else the
 * declaration's own value. @req UI-19 */
/* @cost O(1) per lookup; bounded: as when_get */
LUMILANG_HOT static lumiv_t patched_in(const ctx_t *c, lumiv_t obj, lumiv_t when, int key)
{
    lumiv_t patched = lumiv_ok(when) ? when_get(c, when, key) : lumiv_none();   /* most declarations have no `when`: no call */
    return lumiv_ok(patched) ? patched : lumiv_get(obj, key);
}

/* The same, finding the `when` itself. A caller reading several keys off one
 * declaration should find it once and use patched_in(). @req CAP-3 */
static lumiv_t patched(const ctx_t *c, lumiv_t obj, int key)
{
    return patched_in(c, obj, lumiv_get(obj, LUMIK_WHEN), key);
}

static bool truthy(const ctx_t *c, lumiv_t v);
static bool bound_group(const ctx_t *c, lumiv_t v, double *out);

/* A watched value: `$` or `expr`, a value string among them. */
LUMILANG_HOT static bool is_cond_ref(lumiv_t ref)
{
    return lumiv_is_bound(ref) && (lumiv_ok(lumiv_get(ref, LUMIK__)) || lumiv_is_expr_binding(ref));
}

/* The class `name` names, in the scope it was written in; out of line, not at each caller. */
static __attribute__((noinline)) lumiv_t class_named(const ctx_t *context, lumiv_t name)
{
    return lumis_style_at(context->scopes, lumiv_scope(name), context->styles, name, NULL, 0);
}

/* The pick signature once a class value picks class handle `handle`: 1 under the leading bit, 33 times the last. */
static inline uint16_t pick_mix(uint16_t signature, uint16_t handle) { return (uint16_t) ((signature * 33u ^ handle) | 1u); }

/* The picks kept while a class states a colour that is a value: even and never 0, so no fold (odd) equals them. */
static inline uint16_t picks_live(uint16_t fold) { return fold & (uint16_t) ~1u ? (uint16_t) (fold & ~1u) : 2u; }

#if LUMILANG_TEST_HOOKS
uint32_t lumilang_picks_differ;   /* test: classes taken from class_picks() that a read of the value now names otherwise */
#endif
/* A `class` entry's classes in application order, last named wins, onto the node's when `put`; the branch each condition
 * takes is folded onto `cls_picks`: two equal answers flatten to the same classes. A style name stays a by-name lookup,
 * because the document invents it. @req UI-8 @req UI-19 @req UI-59 */
/* @cost O(texts + instr) per call; as value_class; depth <= LUMILANG_NODE_CLASSES */
static void class_walk(ctx_t *c, lumiv_t ref, int depth, bool put)
{
    if (depth > LUMILANG_NODE_CLASSES) return;   /* a condition nested past reason */
    ref = lumiv_val(ref);   /* an array's param element, UI-58 */
    if (lumiv_is_str(ref)) {
        if (!put) return;
        unsigned len = 0;
        const char *nm = lumiv_span(ref, &len);
        class_put(c, class_named(c, ref), nm, len);
    } else if (lumiv_is_arr(ref)) {
        LUMIV_FOREACH(element, ref) class_walk(c, element, depth + 1, put);
    } else if (value_is(ref)) {   /* a value string names the class @req FMT-29 */
        class_ref_t picked;
        if (put && s_class_picked.next < s_class_picked.count) {
            picked = s_class_picked.picked[s_class_picked.next++];
#if LUMILANG_TEST_HOOKS
            lumiv_t named = value_class(c, ref, NULL);
            lumilang_picks_differ += named.h != picked.handle || (picked.handle && named.s != picked.scope);
#endif
            if (picked.handle && c->n_cls < LUMILANG_NODE_CLASSES) c->cls[c->n_cls++] = picked;
            else if (picked.handle) value_class(c, ref, c);   /* past the limit: said */
        } else {
            lumiv_t named = value_class(c, ref, put ? c : NULL);
            picked = (class_ref_t) { named.h, named.s };
            if (!put && s_class_picked.count < LUMILANG_NODE_CLASSES) s_class_picked.picked[s_class_picked.count++] = picked;
        }
        c->cls_picks = pick_mix(c->cls_picks, picked.handle);
    }
}

/* class_walk()'s answer over the values that read the state, an array's param element as written: the record tree's
 * re-read check. @req UI-59 */
/* @cost O(texts + instr) per call; as truthy; depth <= LUMILANG_NODE_CLASSES, as value_string_reads */
static uint16_t picks_read(const ctx_t *context, lumiv_t entry, uint16_t signature, int depth)
{
    if (!lumiv_ok(entry) || depth > LUMILANG_NODE_CLASSES) return signature;
    if (lumiv_is_arr(entry)) {
        LUMIV_FOREACH(element, entry) signature = picks_read(context, element, signature, depth + 1);
        return signature;
    }
    return value_is(entry) && value_string_reads(context, entry) ? pick_mix(signature, value_class(context, entry, NULL).h) : signature;
}

/* A node's `class`, as the active size class patches it. */
/* @cost O(1) per lookup; as patched */
static inline lumiv_t class_of(const ctx_t *c, lumiv_t node)
{
    return lumiv_ok(c->styles) || c->scopes->rewrites ? patched(c, node, LUMIK_CLASS) : lumiv_none();
}

/* resolve_node_classes()'s picks of a node whose `class` is `sref`, its classes noted for the resolution that follows. */
/* @cost O(texts + instr) per node; as class_walk */
static uint16_t class_picks_of(ctx_t *c, lumiv_t sref)
{
    s_class_picked.count = s_class_picked.next = 0;
    if (!lumiv_ok(sref) || lumiv_is_str(sref)) return 1;   /* most name one class: no walk */
    uint16_t held = c->cls_picks;   /* the resolution `c` still holds keeps its own */
    c->cls_picks = 1;
    class_walk(c, sref, 0, false);
    uint16_t picks = c->cls_picks;
    c->cls_picks = held;
    return picks;
}

/* class_picks_of() of `node`'s own `class`. */
/* @cost O(texts + instr) per node; as class_walk */
static inline uint16_t class_picks(ctx_t *c, lumiv_t node) { return class_picks_of(c, class_of(c, node)); }

/* The keys a pick may move in place, as bits: first the paint apply_paint_in() writes, then the box keys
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
#define REPAINT_RESHAPE (1 << 7)   /* a repaint's keys: its classes' box keys written again, its box laid out */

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

/* pick_bits()'s fold over the names a class value can give. */
typedef struct { ctx_t *c; lumiv_t v; int bits, every; bool past; } pick_names_t;

/* @cost O(keys) per name; keys = a styles object's names */
static bool pick_name_bits(void *user, const char *name, unsigned len)
{
    pick_names_t *p = user;
    lumiv_t style = len ? class_by_name(p->c, p->v, name, len) : lumiv_none();
    int bits = lumiv_ok(style) ? repaint_bits(style, true) : 0;
    p->past |= bits < 0;
    p->bits |= bits;
    p->every &= bits;
    return bits >= 0;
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
    } else if (value_is(reference)) {   /* a pick between names written out: each name's, as a branch's @req FMT-29 */
        pick_names_t names = { context, reference, 0, -1, false };
        if (!value_names_each(context, reference, pick_name_bits, &names) || names.past) return -1;
        *every = names.every;
        return names.bits;
    }
    return bits;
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
/* A pick that sets a key no class the node always has sets is built again: a patch could not put that key back. */
/* @lv-obj-del FP1 repaint_unsettable: lv_obj_get_local_style_prop -> repaint_verdict */
static int repaint_verdict(ctx_t *context, lumiv_t node, int picked, int base, int every)
{
    int extra = picked & ~base & REPAINT_PAINT_BITS, rewrite = picked & REPAINT_BOX_BITS;
    int type = lumiv_vocab(patched(context, node, LUMIK_TYPE));
    bool boxed = type == LUMIVV_BOX || type == LUMIVV_ROW || type == LUMIVV_COL;   /* nothing else sized off its border */
    if (!picked || extra || (rewrite & ~every) || (rewrite && !boxed)
        || !repaint_font_held(picked, base, every, boxed || type == LUMIVV_LABEL))
        return 0;
    return (base & REPAINT_PAINT_BITS) | (rewrite ? REPAINT_RESHAPE : 0);
}

/* Whether `node`'s conditions only pick paint that a class it always has (or its own `style`) states too, or that
 * a box key or font repaint_verdict() admits: then a pick is patched in place. The REPAINT_KEY bits it writes, or 0. */
/* @cost O(cls x keys) per node; cls <= 8 (LUMILANG_NODE_CLASSES), keys <= 48 */
static int repaint_pick(ctx_t *context, lumiv_t node, lumiv_t reference)
{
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
    return repaint_verdict(context, node, picked, base, every | base);
}

/* Which layout keys one class states. Inactive `when` patches are left out
 * because P() would not read them either. @req UI-19 */
/* @cost O(keys) per class; bounded: keys <= 48 over its body and its active `when` patches (<= N_CLASSES, 6), each read once */
static uint32_t class_key_mask(const ctx_t *c, lumiv_t st)
{
    uint32_t mask = 0;
    bool live = CLASS_VALUES_SEEN(st.d);   /* the colour bit is asked only in a document with a colour that is a value */
    lumiv_t when = lumiv_get(st, LUMIK_WHEN), members = st;   /* lumiv_get() indexes `st`, which the node's next reads ask */
    for (int slot = 0;; members = when_patch(when, slot++)) {
        for (uint16_t member = luminode_first(st.d, members.h); member; member = luminode_next(st.d, member))
            mask |= class_key_bits(lumiv_in(st, member), luminode_key(st.d, member), live);
        if (!lumiv_ok(when)) return mask;
        while (slot < N_CLASSES && !(c->active >> slot & 1u)) slot++;
        if (slot == N_CLASSES) return mask;
    }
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

#if LUMILANG_TEST_COUNTERS
static uint32_t s_class_resolves;   /* test-only: lumilang_class_debug_count() */
#endif

/* The instance a resolution holds for: per scope (UI-58), and per outer index in a nested repeat. */
static int32_t class_instance(const ctx_t *context, lumiv_t node)
{
    return (context->in_repeat ? context->repeat_i : -1) + ((int32_t) node.s << 8) + ((int32_t) context->outer_i << 16);
}

/* Whether `context` holds `node`'s classes resolved in this instance. */
static inline bool classes_held(const ctx_t *context, lumiv_t node)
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
    LUMILANG_COUNT(s_class_resolves++);
    c->n_cls = 0;
    c->cls_picks = 1;
    c->cls_keys = 0;
    c->cls_ref = 0;
    /* `class` is not a class key, so this cannot recurse. */
    lumiv_t sref = class_of(c, node);
    if (lumiv_ok(sref)) {
        c->cls_ref = sref.h;
        c->cls_ref_s = sref.s;
        class_walk(c, sref, 0, true);
    }
    /* A nameless class, last so it wins; never read from a `when`. @req UI-52 */
    lumiv_t own = lumiv_get(node, LUMIK_STYLE);
    if (lumiv_is_obj(own)) c->cls[c->n_cls++] = (class_ref_t) { own.h, own.s };
    for (int i = 0; i < c->n_cls; i++)
        c->cls_keys |= class_keys_cached(c, cls_node(c, i));
    if (c->cls_keys & CLASS_COLOR_VALUE) c->cls_picks = picks_live(c->cls_picks);   /* its paint is read again whatever its picks */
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

/* `node`'s own `key`: an instance's placement overrides its definition root's. @req UI-58 */
LUMIV_INLINE lumiv_t node_member(lumiv_t node, int key)
{
    lumiv_t v = node.s ? lumis_placed(node, key) : lumiv_none();
    return lumiv_ok(v) ? v : lumiv_get(node, key);
}

/* patched(), for the one declaration P() reads on every call. @req CAP-3 */
LUMILANG_HOT static lumiv_t patched_node(const ctx_t *c, lumiv_t node, int key)
{
    uint32_t key32 = node.h | (uint32_t) node.s << 16;
    if (node.d != s_when_memo_doc || key32 != s_when_memo_node) {
        s_when_memo_doc = node.d;
        s_when_memo_node = key32;
        s_when_memo_when = node_member(node, LUMIK_WHEN);
    }
    lumiv_t patched = lumiv_ok(s_when_memo_when) ? when_get(c, s_when_memo_when, key) : lumiv_none();
    return lumiv_ok(patched) ? patched : node_member(node, key);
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

/* A flag's value: a `$` binding or an `expr`, then its comparison if it has one. */
/* @cost O(texts + instr) per eval; texts as expr_compiled, instr <= 64 */
LUMILANG_HOT static bool truthy(const ctx_t *c, lumiv_t v)
{
    if (lumiv_is_bool(v)) return lumiv_is_true(v);
    if (!lumiv_is_bound(v)) return false;
    if (value_is(v)) return value_flag(c, v);   /* @req FMT-29 */
    if (lumiv_is_expr_binding(v)) {   /* an `expr` object: false while a key it reads is absent */
        float number = 0.0f;
        return value_number(c, v, repeat_i_of(c), repeat_total_of(c), &number, NULL) && number_nonzero(number);
    }
    lumiv_t val = bound(c, v);
    bool known = read_as_number(val);
    double n = known ? lumiv_dbl(val) : 0;
    if (bound_group(c, v, &n)) known = true;
    return known && n != 0;   /* a compare is a value string: "{x == 0}" */
}

/* Whether an `expr` binding reads the state (or `tick`), so a patch must re-read it. */
/* @cost O(texts + instr) per call; as truthy */
static bool expr_reads(const ctx_t *c, lumiv_t v)
{
    return lumiv_is_expr_binding(v) && value_string_reads(c, v);
}

/* A `line`'s tick/resize re-evaluation
 * (lumilang_line_frame.inc) has no ctx_t of its own and reads the screen's
 * state (s_state_owned) instead. Both triggers
 * recompute EVERY dynamic run on the line: through a flat state lookup, a
 * binding name read 0 on every frame once another point used `progress` or
 * a geometry name. @req UI-43 @req UI-51 */
/* @cost O(names) per read; names = state names (turntable 22), as lumiv_get_name and lumis_state_num */
static bool lumilang_live_state_lookup(lumiv_t binding, int32_t repeat_i, const char *name, unsigned len, float *out)
{
    lumiv_t state = s_state_owned ? lumiv_of(s_state_owned, luminode_root(s_state_owned)) : lumiv_none();
    bool local = false;
    if (!s_scopes_owned) return false;   /* no screen: nothing to read */
    if (lumiv_ok(binding)) {
        if (repeat_binding_number(binding, repeat_i, state, s_scopes_owned, name, len, out)) return true;
        local = lumiv_ok(lumiv_get_name(binding, name, len));
    }
    return lumis_state_num(state, s_scopes_owned, binding.s, name, len, local, NULL, out);
}

/* ----------------------------------------- a state change, patched in ----- */

/* Heap, sized to the screen as its build records it and freed with it. A cap
 * or a failed grow turns the whole build's recording off rather than
 * truncating (a partial table would leave widgets stale): the screen rebuilds
 * on each state change and a drag on it repaints only on release. It caps the
 * entries live on the screen, every gate's counted; lumilangcheck's
 * FAST_PATCH_ENTRIES matches it (test_lumilangcheck.mjs). @req UI-57 */
#define LUMILANG_FAST_ENTRIES 256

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

/* The `repeat` instance `packed` names (lumip_repeat_pack()) put into `c`; none for 0. What repeat_scope_swap() takes to
 * leave it. The binding handle is one of `c->doc`: no other document may read it. @req UI-49 @req UI-50 @req UI-51 */
static repeat_scope_t repeat_enter_packed(int32_t packed, ctx_t *c)
{
    int32_t instance, total;
    uint16_t binding;
    lumip_repeat_unpack(packed, &instance, &total, &binding);
    repeat_scope_t scope = { total != 0 || binding != 0, instance, total, lumiv_of(c->doc, binding) };
    scope.binding.s = c->fs;
    repeat_scope_swap(c, &scope);
    return scope;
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
    uint32_t jump = to >= from ? (uint32_t) to - (uint32_t) from : (uint32_t) from - (uint32_t) to;
    bool millions = jump >= 1u << ANIMATION_WIDE_SHIFT;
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


/* One slot per eased binding per `repeat` instance, heap-allocated as a build
 * tracks it so a document without `ease` pays nothing; past LUMILANG_EASE_SLOTS
 * it snaps. @req UI-49 */
#define LUMILANG_EASE_SLOTS 16
#define EASE_SPAN 1024
#define EASE_TICKS 0xFFFFFFu
typedef struct {
    int32_t  from, to;   /* steps x 2^-shift of the reader's unit (fixed_sweep()) */
    uint32_t last_ms : 24;   /* the tick's low 24 bits (EASE_TICKS), read back by ease_motion() */
    int8_t   shift;      /* 0: a whole-number reader's (ease_whole()); else the finest both ends keep (ease_live()) */
    uint16_t binding, interval_ms;
    int16_t  p;          /* 0..EASE_SPAN along the curve; overshoot passes the end */
    uint16_t inst;       /* ease_key(); EASE_NAME: a `repeat.binding` entry, read by name in expressions */
} ease_slot_t;
_Static_assert(sizeof(ease_slot_t) == 20, "the shift sits in last_ms's spare byte");
#define EASE_NAME 0x8000u
static ease_slot_t *s_ease;
static uint8_t s_n_ease;
/* A walk every EASE_HELD ms or more holds each slot's gap at EASE_HELD at most, so its 24 bits never wrap; a held gap
 * still reads as no follow period (follow_step()). */
#define EASE_HELD 0x400000u
static uint32_t s_ease_walked;

/* The tick, once every slot's gap is held. */
/* @cost O(eases) per walk, once in EASE_HELD ms (70 min); eases <= 16 (LUMILANG_EASE_SLOTS) */
static uint32_t ease_tick(void)
{
    uint32_t now = lv_tick_get(), since = now - s_ease_walked;
    if (since < EASE_HELD) return now;
    s_ease_walked = now;
    for (int slot = 0; slot < s_n_ease; slot++) {   /* from 3 x EASE_HELD on, every gap is longer than EASE_HELD */
        ease_slot_t *s = &s_ease[slot];
        if (since > EASE_TICKS - EASE_HELD || ((now - s->last_ms) & EASE_TICKS) > EASE_HELD)
            s->last_ms = (now - EASE_HELD) & EASE_TICKS;
    }
    return now;
}
/* A sheet's handles index another document: its build must not touch the screen's slots. */
enum { EASE_READ, EASE_TRACK, EASE_OFF, EASE_FRAME };
static uint8_t s_ease_mode;
static bool s_ease_missed;   /* an eased binding a build could not track */

static bool s_layer_entered;   /* the records entered are a layer's: tree_enter() and tree_leave() say */

/* @cost O(eases) per call; eases <= 16 (LUMILANG_EASE_SLOTS) */
static ease_slot_t *ease_find(uint16_t binding, int32_t inst)
{
    if (s_layer_entered) return NULL;   /* a slot is the screen's: its handle indexes that document alone @req SEC-32 */
    for (int slot = 0; slot < s_n_ease; slot++) {   /* indexed: s_ease is NULL while none is held */
        ease_slot_t *s = &s_ease[slot];
        if (s->binding == binding && (s->inst & ~EASE_NAME) == (uint16_t) inst) return s;
    }
    return NULL;
}

/* @cost O(eases) per tracked binding; as ease_find */
static void ease_keep(uint16_t binding, int32_t inst, int32_t steps, int shift, bool name)
{
    if (ease_find(binding, inst)) return;
    if (s_n_ease >= LUMILANG_EASE_SLOTS) {
        LUMILOG(D, 47, "more than %d eased bindings: the rest snap", LUMILANG_EASE_SLOTS);
        return;
    }
    /* Moves every slot, an animation's var: only a recording build, after eases_stop(). */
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
        .from = steps, .to = steps, .last_ms = ease_tick() & EASE_TICKS, .binding = binding, .p = EASE_SPAN,
        .inst = (uint16_t) ((uint32_t) inst | (name ? EASE_NAME : 0u)), .shift = (int8_t) shift };
}

/* A reader in double: `v` as steps at the finest shift its value keeps. */
/* @cost O(eases) per tracked binding; as ease_keep */
static void ease_track(uint16_t binding, int32_t inst, double v, bool name)
{
    float value = number_of_double(v);
    int shift = fixed_sweep_shift(value);
    ease_keep(binding, inst, number_scaled(value, 1, shift), shift, name);
}

/* A patch for a value the device wrote itself (a drag, a `set`): what it moves lands now, past any role. @req UI-57 */
static bool s_local_pass;
/* ... and past an `ease` too when a finger writes it; a tap's `set` is timed by the `ease` it names. */
static bool s_local_finger;
/* A finger's or a server's pass (s_wr_on): the key buckets it moved; an entry whose `keys` miss them all is passed over. @req UI-57 */
static bool s_wr_on;
static bool s_server_pass;   /* kind_read_by_server()'s kinds are read whatever moved */
static uint32_t s_wr_mask;
static const luminode_doc_t *s_write_was, *s_write_now;   /* both alive until write_mask() has diffed them or the pass ends */
#if LUMILANG_TEST_COUNTERS
static uint32_t s_keys_skipped, s_keys_missed;   /* test-only: lumilang_keys_debug_counts() */
static bool s_keys_verify;                       /* test-only: lumilang_keys_debug_verify() */
#else
#define s_keys_verify false                      /* a board image never verifies a skipped entry */
#endif
static bool s_screen_described;   /* the records on the glass are this document's: a patch may move them */

/* Whether `v` reads the STATE rather than a literal or a `.item`. The one
 * predicate deciding what is recorded, and the same question bound() asks. */
/* @cost O(len + params) per call; as binding_key */
LUMILANG_HOT static bool state_binding(lumiv_t v)
{
    unsigned len;
    const char *p = binding_key(v, &len);
    return p && len > 0 && p[0] != '.';
}

/* state_binding() plus its EXPR-arm sibling (lumilang_internal.h) - the one
 * predicate resolve_h() (lumilang_build.inc) asks to decide whether a `height` is a
 * binding at all, either arm, rather than a literal $defs/size. No other
 * state_binding() call site needs this: the schema scopes the `expr` arm to
 * $defs/bound_size alone, so `text`/`value`/`hidden`/`disabled`/`on.*.emit`
 * never see this shape and stay on state_binding() unchanged. @req UI-41 */
/* @cost O(len + params) per call; as state_binding */
static bool h_binding(lumiv_t v)
{
    return state_binding(v) || lumiv_is_expr_binding(v);
}

/* Whether `v` is a `$` naming an entry of this build's repeat.binding. @req UI-51 */
/* @cost O(keys) per call; keys <= 48 */
static bool repeat_bound(const ctx_t *c, lumiv_t v)
{
    if (lumiv_is_expr_binding(v)) return c->in_repeat;
    unsigned len = 0;
    const char *k = state_binding(v) ? binding_key(v, &len) : NULL;
    lumiv_t entry;
    ctx_binding_el(c, k, len, &entry);
    return lumiv_ok(entry);
}

/* A `$` naming the shapes group's `binding`, which bound() cannot return; a repeat's own name wins. @req UI-59 */
/* @cost O(binds) per call; binds = a group's bindings (heatpump 10) */
LUMILANG_HOT static bool bound_group(const ctx_t *c, lumiv_t v, double *out)
{
    unsigned glen = 0;
    const char *name = state_binding(v) && ctx_group_local(c, v.s) && !repeat_bound(c, v) ? binding_key(v, &glen) : NULL;
    return name && group_bind_lookup(c, name, glen, out);
}

/* @cost O(length) per moved member; a written-out key */
static void moved_bucket(void *keys, const char *name, unsigned length)
{
    *(uint32_t *) keys |= 1u << key_hash_bucket(NULL, 0, name, length);
}

/* An empty diff of two states luminode_same() parts (a host global) reads every bucket. */
/* @cost O(members + unknowns) per server pass, as luminode_members_moved, at its first call; O(1) after */
static uint32_t write_mask(void)
{
    if (s_write_now) {
        uint32_t keys = 0;
        uint16_t first = luminode_first(s_write_now, luminode_root(s_write_now));
        bool one = first && !luminode_next(s_write_now, first);   /* its one member moved: no diff can pass over what reads it */
        s_wr_mask |= !one && luminode_members_moved(s_write_was, s_write_now, moved_bucket, &keys) && keys ? keys : LUMIP_KEYS_ALL;
        s_write_now = NULL;
    }
    return s_wr_mask;
}

/* The gate block being recorded into (gate_swap()): its `n` holds the capacity, its scopes follow it. Blocks are
 * many and open at once while they build, so they grow by little. */
#define GATE_GROW 4

