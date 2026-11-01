#pragma once
/* What a document costs before anything is built, and what happens when the
 * pool cannot afford it. A part of lumilang.c. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* --------------------------------------------------------------- budget --- */

/* ONE WALK produces both the count and the bytes, because two functions over
 * the same tree can disagree - and the count and bytes also have to agree with
 * lumilang-tools/packages/lumilangcheck/lumilangcheck.js's cost(), whose table
 * lumilang/test_lumilangcheck.mjs holds to node_bytes() below. It counts the
 * DOCUMENT and not the size class, so the budget is the same number on every
 * panel. @req CAP-1 */

/* Pool bytes per widget kind at its build peak, LUMILANG_BYTES(32-bit board, 64-bit host): the board column is
 * the styled peak on esp32c3 under QEMU plus 1/8 (benchmarks/cap1-rv32-costs.yml; a label: own-text-object.yml), the host one from
 * `python3 plugin/host/harness.py render APP --doc DOC --no-tree --size 480x320 --nav buttons`.
 * lumilangcheck holds the same two tables; an under-charge halts the panel in LV_ASSERT_MALLOC. @req CAP-1 */
static size_t node_bytes(int t)
{
    switch (t) {
    case LUMIVV_SPACER: return LUMILANG_BYTES(384, 384);   /* 338; host 328 */
    case LUMIVV_ROW: case LUMIVV_COL:
                     return LUMILANG_BYTES(384, 416);   /* 340; host 360 - a row's flex costs more than a box */
    case LUMIVV_BOX:    return LUMILANG_BYTES(368, 416);   /* 317; host 312 */
    case LUMIVV_SHAPES: return LUMILANG_BYTES(432, 416);   /* 371 */
    case LUMIVV_LABEL:  return LUMILANG_BYTES(384, 512);   /* 336 as lumilang_text.inc's object, plus the text below; host 448 */
    case LUMIVV_BUTTON: return LUMILANG_BYTES(480, 640);   /* 415; host 565. The label it centres is a widget
                                                        of its own and is charged as one */
    case LUMIVV_BAR:    return LUMILANG_BYTES(576, 704);   /* 504; host 615 */
    case LUMIVV_ARC:    return LUMILANG_BYTES(576, 736);   /* 507; host 668 */
    case LUMIVV_TOGGLE: return LUMILANG_BYTES(640, 800);   /* 562; host 735 */
    case LUMIVV_SLIDER: return LUMILANG_NODE_BYTES_MAX;    /* 582; host 804 */
    case LUMIVV_SCALE:  return LUMILANG_BYTES(560, 896);   /* 489 @req UI-31 */
    case LUMIVV_INPUT:  return LUMILANG_BYTES(512, 448);   /* 445: one box that draws its own text; the text is on
                                                        the lumilang heap @req UI-106 */
    default:
        /* A document written against a newer renderer is exactly the case where
         * guessing low is unaffordable. */
        return LUMILANG_NODE_BYTES_MAX;
    }
}

/* A text list is charged its literals, a key a line's worth and an expression a number's, at most its longest line and
 * its end (TEXT_LIST_MAX); lumilangcheck's listBytes() charges the same. @req CAP-1 @req UI-132 */
#define LUMILANG_TEXT_EXPRESSION_BYTES 20
#define LUMILANG_TEXT_LIST_MAX_BYTES 129
_Static_assert(LUMILANG_TEXT_LIST_MAX_BYTES == TEXT_LIST_MAX + 1, "a text list is charged its longest line and its end");
/* @cost O(parts) per list; parts <= TEXT_LIST_PARTS */
static size_t text_list_bytes(lumiv_t list)
{
    size_t bytes = 1;
    int parts = 0;
    LUMIV_FOREACH(part, list) {
        unsigned length = 0;
        if (++parts > TEXT_LIST_PARTS) break;
        if (lumiv_is_str(part)) { lumiv_span(part, &length); bytes += length; }
        else if (lumiv_is_expr_binding(part)) bytes += LUMILANG_TEXT_EXPRESSION_BYTES;
        else if (lumiv_is_obj(part)) bytes += 64;
    }
    return bytes < LUMILANG_TEXT_LIST_MAX_BYTES ? bytes : LUMILANG_TEXT_LIST_MAX_BYTES;
}

/* A label copies its text into the pool. A binding is charged a line's worth,
 * because its value is not known until the state arrives. The span's length
 * over-estimates a string carrying escapes, which is the direction CAP-1
 * requires. */
/* @cost O(parts) per text; as text_list_bytes */
static size_t text_bytes(lumiv_t text)
{
    if (lumiv_is_str(text)) {
        unsigned len = 0;
        lumiv_span(text, &len);
        return (size_t) len + 1;
    }
    if (lumiv_is_arr(text)) return text_list_bytes(text);
    return lumiv_ok(text) ? 64 : 0;
}

/* A cell is NOT A WIDGET: lv_obj_set_grid_cell() creates nothing and writes six
 * local style properties on the child already there, so the object count does
 * not move. (4 + 2) x 6 = 36 bytes on a 32-bit target before the allocator
 * rounds; charged rather than absorbed by the table's margin. @req CAP-1 */
#define LUMILANG_GRID_CELL_BYTES 64
/* A node that states a fill: 32-40 B measured on QEMU c3 and s3; the host column is inferred, not measured. @req UI-134 */
#define LUMILANG_FILL_BYTES LUMILANG_BYTES(40, 64)
/* A node that states a shadow: one event in the pool, 28 to 56 B measured on QEMU c3 (the order of the pool's allocations moves it); the host column is inferred. @req UI-137 */
#define LUMILANG_SHADOW_BYTES LUMILANG_BYTES(56, 96)

/* Its own property or any `when` patch, whatever size class: the budget counts
 * the document, not the panel. Reading the patches is a DELIBERATE behaviour
 * change - a `columns` under a breakpoint used to buy its cells for nothing - so
 * some documents cost more and none costs less. @req CAP-1 */
/* @cost O(patches) per node; patches <= 48 (a node's `when` keys) */
static bool states_cols(lumiv_t obj)
{
    if (lumiv_is_num(lumiv_get(obj, LUMIK_COLUMNS))) return true;
    LUMIV_FOREACH(patch, lumiv_get(obj, LUMIK_WHEN))
        if (lumiv_is_obj(patch) && lumiv_is_num(lumiv_get(patch, LUMIK_COLUMNS)))
            return true;
    return false;
}

/* `true` and not mere presence: a document writing `wrap: false` says it does
 * not wrap, and charging it `max` would refuse long lists for nothing.
 * @req CAP-1 @req UI-15 */
/* @cost O(patches) per node; patches <= 48 (a node's `when` keys) */
static bool states_wrap(lumiv_t obj)
{
    if (lumiv_is_true(lumiv_get(obj, LUMIK_WRAP))) return true;
    LUMIV_FOREACH(patch, lumiv_get(obj, LUMIK_WHEN))
        if (lumiv_is_obj(patch) && lumiv_is_true(lumiv_get(patch, LUMIK_WRAP)))
            return true;
    return false;
}

/* `any_cols`/`any_wrap` are a cache of a question about the `classes` MAP, not
 * about any node, which is why one answer serves the whole walk: no class in
 * this tree states either today, so the class walk is skipped entirely.
 * @req CAP-3 */
typedef struct {
    lumiv_t styles;
    bool any_cols, any_wrap;
    bool any_fill, any_shadow;
    const lumilang_scopes_t *t;   /* the scope an instance is costed in, as written out @req UI-58 */
    uint16_t fs;
} cost_ctx_t;

/* EVERY branch of a conditional reference, not the one the state picks: a
 * ceiling that depended on the state would not be a ceiling.
 * @req CAP-1 @req UI-19 */
/* @cost O(refs) per node; refs <= LUMILANG_NODE_CLASSES (8), depth <= 8; pred reads one class body, as states_cols */
static bool any_class_named_by(const cost_ctx_t *cc, lumiv_t ref, int depth,
                               bool (*pred)(lumiv_t))
{
    if (!lumiv_ok(ref) || depth > LUMILANG_NODE_CLASSES) return false;
    if (lumiv_is_str(ref)) {
        lumiv_t st = lumis_style_at(cc->t, cc->fs, cc->styles, ref);
        return lumiv_ok(st) && pred(st);
    }
    if (lumiv_is_arr(ref)) {
        LUMIV_FOREACH(r, ref)
            if (any_class_named_by(cc, r, depth + 1, pred)) return true;
        return false;
    }
    if (is_cond_ref(ref))
        return any_class_named_by(cc, lumiv_get(ref, LUMIK_THEN), depth + 1, pred)
            || any_class_named_by(cc, lumiv_get(ref, LUMIK_ELSE), depth + 1,
                                  pred);
    return false;
}

/* The node and every class it names, including one a `class` inside a `when` patch
 * swaps in. Reading the node alone would charge a four-column grid nothing the
 * moment a document moved `columns` into a class - CAP-1's two counts diverging
 * toward admitting a document the pool cannot hold. `any` false skips the class
 * walk; an inline style is read regardless. @req CAP-1 @req UI-19 @req UI-52 */
/* @cost O(patches x refs) per node; patches <= 48, refs <= 8; as any_class_named_by */
static bool node_or_class_states(const cost_ctx_t *cc, bool any, lumiv_t node,
                                 bool (*pred)(lumiv_t))
{
    if (pred(node) || pred(lumiv_get(node, LUMIK_STYLE))) return true;
    if (!any) return false;
    if (any_class_named_by(cc, lumiv_get(node, LUMIK_CLASS), 0, pred)) return true;
    LUMIV_FOREACH(patch, lumiv_get(node, LUMIK_WHEN))
        if (lumiv_is_obj(patch) &&
            any_class_named_by(cc, lumiv_get(patch, LUMIK_CLASS), 0, pred))
            return true;
    return false;
}

/* @cost O(classes) per document; classes = its `classes` (voxel 130); pred reads one class body, as states_cols */
static bool any_class_states(lumiv_t styles, bool (*pred)(lumiv_t))
{
    LUMIV_FOREACH(st, styles)
        if (lumiv_is_obj(st) && pred(st)) return true;
    return false;
}

/* A component's own classes count too: its body reads them. @req UI-69 */
/* @cost O(components x classes) per document; classes = one component's own, as any_class_states */
static bool any_component_class_states(lumiv_t doc, bool (*pred)(lumiv_t))
{
    LUMIV_FOREACH(comp, lumiv_get(doc, LUMIK_COMPONENTS))
        if (any_class_states(lumiv_get(comp, LUMIK_CLASSES), pred)) return true;
    return false;
}

/* @cost O(classes + components x classes) per document; as any_class_states and any_component_class_states, for three predicates */
static void cost_ctx_init(cost_ctx_t *cc, lumiv_t doc)
{
    cc->styles = lumiv_get(doc, LUMIK_CLASSES);
    cc->any_cols = any_class_states(cc->styles, states_cols) || any_component_class_states(doc, states_cols);
    cc->any_wrap = any_class_states(cc->styles, states_wrap) || any_component_class_states(doc, states_wrap);
    cc->any_fill = any_class_states(cc->styles, fill_states) || any_component_class_states(doc, fill_states);
    cc->any_shadow = any_class_states(cc->styles, shadow_states) || any_component_class_states(doc, shadow_states);
}

/* Whether a node draws a shadow: the keys live in a style, so a document no class states one in asks only the node's own. */
/* @cost O(classes x keys) per node; classes <= 8 a node names, keys <= 48 a style; as node_or_class_states */
static bool cost_shadow(const cost_ctx_t *costs, lumiv_t node)
{
    if (!costs->any_shadow) return shadow_states(lumiv_get(node, LUMIK_STYLE));
    return node_or_class_states(costs, true, node, shadow_states);
}

/* @cost O(patches x refs) per node; as node_or_class_states */
static bool cost_cols(const cost_ctx_t *cc, lumiv_t node)
{
    return node_or_class_states(cc, cc->any_cols, node, states_cols);
}

/* Whether a virtualised `each` could put more than one item on a line, in which
 * case it keeps the `max` charge. Counts the branch NOT taken, the safe
 * direction here. (Contrast `type`, where reading the document rather than the
 * patch under-charges.) @req UI-15 @req CAP-1 @req UI-19 */
/* @cost O(patches x refs) per node; as node_or_class_states */
static bool each_may_wrap(const cost_ctx_t *cc, lumiv_t node)
{
    return node_or_class_states(cc, cc->any_wrap, node, states_wrap);
}

/* One node's own widgets and bytes. A `button` or an `arc` carrying `text`
 * is TWO widgets: build() centres a label inside it and the pool pays for
 * both, even when the text is a binding that may resolve to nothing. */
/* @cost O(parts) per node; as text_bytes */
static size_t own_cost(int type, lumiv_t text, int *nodes)
{
    *nodes += 1;
    size_t own = node_bytes(type);
    if (type == LUMIVV_LABEL) own += text_bytes(text);
    if (lumiv_ok(text) && (type == LUMIVV_BUTTON || type == LUMIVV_ARC)) {
        *nodes += 1;
        own += node_bytes(LUMIVV_LABEL) + text_bytes(text);
    }
    return own;
}

/* A hit shape: its two event records, and the most a piece can take (8 points); lumilangcheck's hitBytes() charges the same. @req CAP-1 @req UI-88 */
#define LUMILANG_HIT_BYTES_BASE 48
#define LUMILANG_HIT_PIECE_BYTES 36
static size_t hit_bytes(lumiv_t hit)
{
    return lumiv_ok(hit) ? LUMILANG_HIT_BYTES_BASE + LUMILANG_HIT_PIECE_BYTES * (lumiv_is_arr(hit) ? lumiv_len(hit) : 1) : 0;
}

/* `at`: apply_at()'s carrier, an event record, and on a kind built without one the spec attr it allocates; once a
 * box, the box's resize record. Each the dearest kind measured, plus 1/8 (benchmarks/at-carrier.yml); lumilangcheck
 * charges the same (#3360). @req CAP-1 */
#define LUMILANG_AT_BYTES           LUMILANG_BYTES(64, 112)    /* a kind that holds a spec attr already */
#define LUMILANG_AT_ATTRIBUTE_BYTES LUMILANG_BYTES(128, 224)   /* label, spacer, bar, toggle and any kind not measured */
#define LUMILANG_AT_BOX_BYTES       LUMILANG_BYTES(80, 96)     /* box_resized on the box, once */
static bool s_at_box_charged;   /* the box whose children are walked has paid LUMILANG_AT_BOX_BYTES */

/* The box record a walk of copies is about to pay, and once walked, whether it did: the record is paid once, not
 * once a copy. at_box_paid(at_box_due()) around the copy walked. */
static size_t at_box_due(void) { return s_at_box_charged ? 0 : LUMILANG_AT_BOX_BYTES; }
static size_t at_box_paid(size_t due) { return s_at_box_charged ? due : 0; }

/* Whether a kind is built with a spec attr already, so `at` adds its carrier alone. */
static bool at_kind_holds_attribute(int type)
{
    switch (type) {
    case LUMIVV_BOX: case LUMIVV_ROW: case LUMIVV_COL: case LUMIVV_BUTTON: case LUMIVV_ARC: case LUMIVV_SCALE:
    case LUMIVV_INPUT: case LUMIVV_SHAPES: case LUMIVV_SLIDER: case LUMIVV_IMAGE:
        return true;
    default:
        return false;
    }
}

/* What `at` adds to `node`, placed in any size class: its own, or a `when` patch's (patched_node()). */
/* @cost O(N_CLASSES) per node; bounded: N_CLASSES is 6 */
static size_t at_bytes(lumiv_t node, int type)
{
    bool placed = lumiv_ok(lumiv_get(node, LUMIK_AT));
    lumiv_t when = lumiv_get(node, LUMIK_WHEN);
    for (int class_index = 0; !placed && lumiv_ok(when) && class_index < N_CLASSES; class_index++)
        placed = lumiv_ok(lumiv_get(lumiv_get(when, LUMIK_CLASS_FIRST + class_index), LUMIK_AT));
    if (!placed) return 0;
    size_t bytes = at_box_due();
    s_at_box_charged = true;
    return bytes + (at_kind_holds_attribute(type) ? LUMILANG_AT_BYTES : LUMILANG_AT_ATTRIBUTE_BYTES);
}

static size_t cost_walk(const cost_ctx_t *cc, lumiv_t node, int *nodes);

/* The cells a grid child takes: build places every widget a repeat makes in a
 * cell of its own, so a repeat takes count x its children's. @req CAP-1 */
/* @cost O(subtree) per grid child; the repeats under it, each child once */
static size_t grid_cells(lumiv_t node)
{
    lumiv_t t = lumiv_get(node, LUMIK_TYPE);
    if (!lumiv_is_str(t) || lumiv_vocab(t) != LUMIVV_REPEAT) return 1;
    size_t n = 0;
    LUMIV_FOREACH(k, lumiv_get(node, LUMIK_CHILDREN)) n += grid_cells(k);
    return (size_t) repeat_count(node) * n;
}

/* A `repeat` is no widget: its children, `count` times. @req UI-51 */
/* @cost O(subtree) per repeat; its children walked once by cost_walk(), the count multiplies and walks nothing */
static size_t cost_repeat(const cost_ctx_t *cc, lumiv_t node, lumiv_t kids, int *nodes)
{
    int one = 0;
    size_t each_bytes = 0;
    cost_ctx_t copy = *cc;   /* a repeat of instances: its copies cost as copy 0 does */
    uint16_t c0 = lumis_copy(cc->t, node.h, cc->fs, 0);
    if (c0) copy.fs = c0;
    size_t box = at_box_due();
    LUMIV_FOREACH(k, kids) each_bytes += cost_walk(&copy, k, &one);
    box = at_box_paid(box);
    *nodes += one * repeat_count(node);
    return (size_t) repeat_count(node) * (each_bytes - box) + box;   /* wraps a 32-bit size_t only past lumilang_max_nodes(), refused first */
}

/* The realised window, not `max`, and IT CANNOT UNDER-ESTIMATE: it cannot be
 * measured before a build, and a low bound admits a document that exhausts the
 * pool while drawing. DECLARED by virt_window(), ENFORCED by virt_resync().
 * @req UI-15 @req CAP-1 */
/* @cost O(patches x refs) per each; as each_may_wrap */
static int each_charge(const cost_ctx_t *cc, lumiv_t node, lumiv_t each)
{
    bool paged;
    int margin, max = each_params(each, &paged, &margin);
    if (max < 0) max = 0;
    if (each_may_wrap(cc, node)) return max;
    int win = virt_window(margin);
    return win < max ? win : max;
}

static size_t cost_node(const cost_ctx_t *cc, lumiv_t node, int *nodes);

/* A page: `hidden: {"expr": "KEY != N"}` and no `when`, shown only while KEY is N, so siblings on one
 * KEY with a different N each show one at a time (page_t: lumilang_build.inc). lumilangcheck's pageOf()
 * reads the same. @req CAP-1 */
static bool is_digit(char ch) { return ch >= '0' && ch <= '9'; }
static bool is_word(char ch) { return is_digit(ch) || ch == '_' || ch == '.' || ((ch | 32) >= 'a' && (ch | 32) <= 'z'); }

/* @cost O(len) per call; len <= 200 (a `hidden` expression's text) */
static const char *spaces(const char *s, const char *end)
{
    while (s < end && *s == ' ') s++;
    return s;
}

/* `[-]digits` to the end, at most six digits. */
/* @cost O(len) per call; at most six digits, then spaces() over the rest, len <= 200 */
static bool page_n(const char *s, const char *end, long *out)
{
    bool neg = s < end && *s == '-';
    unsigned digits = 0;
    long n = 0;
    for (s += neg; s < end && is_digit(*s) && digits < 6; s++, digits++) n = n * 10 + (*s - '0');
    *out = neg ? -n : n;
    return digits && spaces(s, end) == end;
}

/* While set, every page is charged, as if none were one. @req CAP-1 */
static bool s_cost_summed;

/* The `hidden` expr text of a node that may be a page: no `when`, not a repeat. */
static lumiv_t page_expr(lumiv_t node)
{
    if (s_cost_summed || !lumiv_is_obj(node) || lumiv_ok(lumiv_get(node, LUMIK_WHEN))) return lumiv_none();
    lumiv_t t = lumiv_get(node, LUMIK_TYPE);
    if (lumiv_is_str(t) && lumiv_vocab(t) == LUMIVV_REPEAT) return lumiv_none();
    return lumis_expr_src(lumiv_get(node, LUMIK_HIDDEN));
}

/* @cost O(len) per call; len <= 200 (a `hidden` expression's text) */
static bool page_of(lumiv_t node, page_t *pg)
{
    lumiv_t e = page_expr(node);
    if (!lumiv_is_str(e)) return false;
    unsigned len = 0;
    const char *s = lumiv_span(e, &len), *end = s + len;
    pg->key = s = spaces(s, end);
    while (s < end && is_word(*s)) s++;
    pg->len = (unsigned) (s - pg->key);
    s = spaces(s, end);
    if (!pg->len || is_digit(*pg->key) || end - s < 2 || s[0] != '!' || s[1] != '=') return false;
    return page_n(spaces(s + 2, end), end, &pg->n);
}

static bool same_key(const page_t *a, const page_t *b)
{
    return a->len == b->len && !memcmp(a->key, b->key, a->len);
}

/* @cost O(subtree) per child; as cost_walk() and grid_cells() */
static size_t cost_kid(const cost_ctx_t *cc, lumiv_t k, size_t cell, int *nodes)
{
    return cost_walk(cc, k, nodes) + cell * grid_cells(k);
}

/* Whether `k` is the first of `kids` that is a page on pg's KEY. */
/* @cost O(kids x len) per page child; kids = its siblings up to itself, len <= 200, as page_of */
static bool page_first(lumiv_t kids, lumiv_t k, const page_t *pg)
{
    LUMIV_FOREACH(j, kids) {
        page_t b;
        if (j.h == k.h) return true;
        if (page_of(j, &b) && same_key(&b, pg)) return false;
    }
    return true;
}

/* The pages of `kids` on pg's KEY: the dearest, in widgets and in bytes, or every one when two share an N. */
/* @cost O(kids^2 x len + subtree) per page group; kids = the parent's children, each page asks page_of() of every sibling before it, len <= 200 */
static size_t cost_pages(const cost_ctx_t *cc, lumiv_t kids, const page_t *pg, size_t cell, int *nodes)
{
    size_t sum = 0, most = 0;
    int sum_n = 0, most_n = 0;
    bool distinct = true, entry_box = s_at_box_charged, any_box = entry_box;
    LUMIV_FOREACH(k, kids) {
        page_t a;
        if (!page_of(k, &a) || !same_key(&a, pg)) continue;
        LUMIV_FOREACH(j, kids) {
            page_t b;
            if (j.h == k.h) break;
            if (page_of(j, &b) && same_key(&b, pg) && b.n == a.n) distinct = false;
        }
        int n = 0;
        s_at_box_charged = entry_box;   /* the dearest page is picked, so each pays the box record itself */
        size_t bytes = cost_kid(cc, k, cell, &n);
        any_box |= s_at_box_charged;
        sum += bytes;
        sum_n += n;
        if (sum_n > LUMILANG_COUNT_HELD) sum_n = LUMILANG_COUNT_HELD;
        if (bytes > most) most = bytes;
        if (n > most_n) most_n = n;
    }
    s_at_box_charged = any_box;
    *nodes += distinct ? most_n : sum_n;
    return distinct ? most : sum;
}

/* Nesting past LUMILANG_MAX_DEPTH is not walked, and marks the document refused. @req DEV-21 */
static int s_cost_depth, s_cost_most;
static bool s_cost_deep;

static size_t cost_walk(const cost_ctx_t *cc, lumiv_t node, int *nodes)
{
    if (s_cost_depth >= LUMILANG_MAX_DEPTH) {
        s_cost_deep = true;
        return 0;
    }
    if (!s_cost_depth) s_at_box_charged = false;   /* a walk from the top: its box has paid nothing yet */
    if (++s_cost_depth > s_cost_most) s_cost_most = s_cost_depth;
    size_t n = cost_node(cc, node, nodes);
    if (*nodes > LUMILANG_COUNT_HELD) *nodes = LUMILANG_COUNT_HELD;   /* so a parent's count times its own fits int32 */
    s_cost_depth--;
    return n;
}

/* A widget's children: an `each`'s window of its first, or every child, a run of pages as cost_pages() charges it. */
/* @cost O(subtree + pages x kids x len) per call; each child walked once by cost_walk(), a page child asks page_first() for its siblings up to itself, len <= 200 */
static size_t cost_children(const cost_ctx_t *cc, lumiv_t node, lumiv_t kids, int *nodes)   // namecheck: ok cc, the cost context every cost_* function takes
{
    lumiv_t each = lumiv_get(node, LUMIK_EACH);
    if (lumiv_is_obj(each) && lumiv_is_arr(kids) && lumiv_len(kids)) {
        int charged = each_charge(cc, node, each);
        int one = 0;
        size_t box = at_box_due();
        size_t each_bytes = cost_walk(cc, lumiv_at(kids, 0), &one);
        box = at_box_paid(box);
        if (cost_cols(cc, node))
            each_bytes += LUMILANG_GRID_CELL_BYTES;
        *nodes += one * charged;
        return (size_t) charged * (each_bytes - box) + box;
    }

    /* Off the document's `columns`, not the resolved size class: a ceiling that
     * moved with the geometry would not be a ceiling. */
    size_t cell = cost_cols(cc, node) ? LUMILANG_GRID_CELL_BYTES : 0;
    size_t bytes = 0;
    LUMIV_FOREACH(k, kids) {
        page_t pg;
        if (!page_of(k, &pg)) bytes += cost_kid(cc, k, cell, nodes);
        else if (page_first(kids, k, &pg)) bytes += cost_pages(cc, kids, &pg, cell, nodes);
    }
    return bytes;
}

/* @cost O(patches x refs + subtree) per node; its own charge as node_or_class_states, its children walked once by cost_children() */
static size_t cost_node(const cost_ctx_t *cc, lumiv_t node, int *nodes)
{
    if (!lumiv_is_obj(node)) return 0;
    uint16_t s = lumis_find(cc->t, node.h, cc->fs);
    if (s) {   /* an instance costs what its definition's root does, in its scope @req UI-58 */
        cost_ctx_t in = *cc;
        in.fs = s;
        return cost_walk(&in, lumiv_of(node.d, cc->t->s[s].def), nodes);
    }
    lumiv_t t = lumiv_get(node, LUMIK_TYPE);
    int type = lumiv_is_str(t) ? lumiv_vocab(t) : -1;
    lumiv_t text = lumiv_get(node, LUMIK_TEXT);
    if (cc->fs && lumiv_ok(text)) text = lumis_param_in(cc->t, lumiv_at_scope(text.d, text.h, cc->fs));   /* a param's value, as written out */
    lumiv_t kids = lumiv_get(node, LUMIK_CHILDREN);

    if (type == LUMIVV_REPEAT) return cost_repeat(cc, node, kids, nodes);

    size_t own = own_cost(type, text, nodes) + hit_bytes(lumiv_get(node, LUMIK_HIT)) + at_bytes(node, type);
    if (node_or_class_states(cc, cc->any_fill, node, fill_states)) own += LUMILANG_FILL_BYTES;
    if (cost_shadow(cc, node)) own += LUMILANG_SHADOW_BYTES;
    if (type == LUMIVV_SHAPES) return own;   /* @req UI-59 */
    bool outer_box = s_at_box_charged;   /* this node is the box its children's `at` pay a record to */
    s_at_box_charged = false;
    own += cost_children(cc, node, kids, nodes);
    s_at_box_charged = outer_box;
    return own;
}

/* @cost O(subtree + classes + components x classes) per document; the screen's and each layer's subtree walked once by cost_walk(), the rest as cost_ctx_init */
static size_t cost_doc(lumiv_t doc, const lumilang_scopes_t *t, int *nodes)
{
    *nodes = 0;
    s_cost_deep = false;
    s_cost_most = 0;
    cost_ctx_t cc = { .t = t };
    cost_ctx_init(&cc, doc);
    size_t bytes = LUMILANG_SCREEN_BYTES
                 + cost_walk(&cc, lumiv_get(doc, LUMIK_ROOT), nodes);
    LUMIV_FOREACH(l, lumiv_get(doc, LUMIK_LAYERS)) {
        *nodes += 3;
        bytes += 3 * node_bytes(LUMIVV_BOX)
               + cost_walk(&cc, lumiv_get(l, LUMIK_ROOT), nodes);
    }
    return bytes;
}

/* Test-only (test_lumilang_scope): the widget levels `d` nests as cost_walk() counts them, an instance one,
 * or minus lumis_build()'s refusal. No production caller. @req DEV-21 */
/* @cost O(nodes + instances x defs x nodes) per call; as lumis_build, test-only */
int lumilang_doc_depth(const luminode_doc_t *d)
{
    lumilang_scopes_t *t;
    int err = lumis_build(d, &t, NULL), nodes;
    if (err) return -err;
    cost_doc(lumiv_of(d, luminode_root(d)), t, &nodes);
    lumis_free(&t);
    return s_cost_deep ? LUMILANG_MAX_DEPTH + 1 : s_cost_most;
}

static int s_max_nodes;

void lumilang_set_max_nodes(int n)
{
    s_max_nodes = clampi(n, 0, LUMILANG_COUNT_HELD - 1);   /* a held count stays over it */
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

/* plug.c and lumilang_load() leave nothing cached; the exception is a container
 * a screen builds once and only ever HIDES, a real resident cost this file has
 * no business naming. A screen that owns one registers an evictor here. The
 * callback must free only what it can without disturbing a view in front of the
 * user, which is why ui_settings.c's acts only while its sheet is hidden. */
#define LUMILANG_EVICTABLE_MAX 4
static struct { const char *name; void (*evict)(void); } s_evictable[LUMILANG_EVICTABLE_MAX];
static int s_n_evictable;

/* @cost O(evictables) per registration; evictables <= LUMILANG_EVICTABLE_MAX (4) */
void lumilang_register_evictable(const char *name, void (*evict)(void))
{
    if (!evict) return;
    for (int i = 0; i < s_n_evictable; i++) {
        if (s_evictable[i].evict == evict) return;   /* already registered */
    }
    if (s_n_evictable >= LUMILANG_EVICTABLE_MAX) {
        LUMILOG(E, 13, "no evictable slot left for %s; %d is the bound",
                 name ? name : "?", LUMILANG_EVICTABLE_MAX);
        return;
    }
    s_evictable[s_n_evictable].name = name;
    s_evictable[s_n_evictable].evict = evict;
    s_n_evictable++;
}

/* @cost O(evictables) per call; evictables <= LUMILANG_EVICTABLE_MAX (4) */
static void evictables_run(void)
{
    for (int slot = 0; slot < s_n_evictable; slot++) s_evictable[slot].evict();
}

/* A build about to show `k`, a page, when an earlier sibling page on its KEY shows too (KEY absent or
 * not a number): the pages are not exclusive, so the document gets the verdict budget_check() gave it
 * charged every page, and short of that the build is refused whole and the previous screen goes back.
 * Decided at admission, not against a pool half built: the table is no ceiling on a 64-bit host.
 * Out of line: build()'s recursion keeps its frame (DEV-21). @req CAP-1 */
static bool s_page_refused;   /* the refusal is F111's, not F110's */
static bool s_all_pages_fit;
static size_t s_all_pages_bytes;
static int s_all_pages_nodes;

/* @cost O(texts + instr) per call; as truthy */
static bool page_shown(ctx_t *c, lumiv_t node)
{
    lumiv_t hid = P(c, node, LUMIK_HIDDEN);
    return !lumiv_is_true(hid) && !truthy(c, hid);
}

/* @cost O(kids x len + kids x instr) per shown page; kids = its siblings before the first shown page on its KEY, len <= 200, instr <= 64 as truthy; nothing when every page fits */
__attribute__((noinline)) static bool page_room(ctx_t *c, lumiv_t kids, lumiv_t k)
{
    page_t pg, b;
    if (s_all_pages_fit || !page_of(k, &pg) || !page_shown(c, k)) return true;
    if (s_page_refused) return false;
    LUMIV_FOREACH(j, kids) {
        if (j.h == k.h) return true;
        if (page_of(j, &b) && same_key(&b, &pg) && page_shown(c, j)) break;
    }
    LUMILOG(E, 111, "refusing the build: page '%.*s' shows with the others, %d widgets and about %u B of pool "
                 "in all. The screen that was up comes back.",
         (int) pg.len, pg.key, s_all_pages_nodes, (unsigned) s_all_pages_bytes);
    s_page_refused = true;
    s_mem_refused++;
    return false;
}

/* The document budget_check() last refused and the pool it wanted: the same one is not built again until
 * that much is free, so a state that moves every second does not rebuild and refuse it every second. @req CAP-1 */
static uint64_t s_refused_fingerprint;
static size_t s_refused_want;
static size_t s_admitted_free;   /* the pool budget_check() last admitted a document against */

static bool refused_again(uint64_t fingerprint)
{
    /* An evictor may free a sheet hidden since the refusal; only budget_check() asks it. */
    if (!fingerprint || fingerprint != s_refused_fingerprint || s_n_evictable) return false;
    lv_mem_monitor_t memory;
    lv_mem_monitor(&memory);
    return memory.free_size < s_refused_want;
}

/* Refuse a document that will not fit, before anything is built. The STATED
 * ceiling does not move and adopt_doc() asks it; this is the LIVE headroom.
 * THE RESERVE IS NOT PADDING: this returns with the widgets built and the frame
 * not yet drawn, so a document admitted with nothing to spare would build and
 * then halt in the draw. @req CAP-1 */
/* @cost O(subtree + components x classes) per document; the second cost_doc() pass with every page charged, as cost_doc, evictors <= 4 */
static lumilang_err_t budget_check(const parsed_t *p)
{
    int nodes = p->node_count;
    size_t need = p->pool_bytes, want = need + LUMILANG_POOL_RESERVE;

    lv_mem_monitor_t m;
    lv_mem_monitor(&m);
    /* Frees pool only where the icon store keeps its bytes in it. @req UI-71 */
    if (want > m.free_size && icons_reclaim(want - m.free_size)) lv_mem_monitor(&m);
    bool evicted = false;
    if (want > m.free_size && s_n_evictable > 0) {
        /* Measured again ONCE, not in a loop: an evictor that cannot help this
         * document will not start on a second call. */
        LUMILOG(W, 14, "tight on pool for a %d-node document (%u needed, "
                      "%u free): trying %d registered evictor(s) before "
                      "refusing",
                 nodes, (unsigned) need, (unsigned) m.free_size,
                 s_n_evictable);
        evictables_run();
        lv_mem_monitor(&m);
        evicted = true;
    }
    if (want > m.free_size) {
        LUMILOG(E, 15, "refusing a %d-node document: needs %u B of pool, %u B "
                      "free (%u%% used, largest block %u B, %u B reserved). "
                      "The screen stays; there is room for about %d more widgets.",
                 nodes, (unsigned) need, (unsigned) m.free_size,
                 (unsigned) m.used_pct, (unsigned) m.free_biggest_size,
                 (unsigned) LUMILANG_POOL_RESERVE, lumilang_fit_nodes());
        s_refused_fingerprint = p->doc_fingerprint;
        s_refused_want = want;
        return LUMILANG_ERR_NO_MEM;
    }
    if (p->doc_fingerprint == s_refused_fingerprint) s_refused_fingerprint = 0;   /* not the screen restored after it */
    s_admitted_free = m.free_size;
    s_page_refused = false;
    s_cost_summed = true;
    s_all_pages_bytes = cost_doc(lumiv_of(p->doc, luminode_root(p->doc)), p->scopes, &s_all_pages_nodes);
    s_cost_summed = false;
    s_all_pages_fit = s_all_pages_bytes + LUMILANG_POOL_RESERVE <= m.free_size && s_all_pages_nodes <= lumilang_max_nodes();
    if (evicted) {
        LUMILOG(I, 16, "eviction freed enough pool for the %d-node document: "
                      "%u now free", nodes, (unsigned) m.free_size);
    }
    return LUMILANG_OK;
}

/* ------------------------------------------------------------ draw room --- */

/* LVGL's software radius masks grow with the screen and no widget charge covers them: the circle cache keeps
 * radius*6+6 B per radius drawn (kept between refreshes, patches/lvgl/0007), and computing one takes (radius+1)*16 B
 * in one block. Radii exist only after the layout, so the laid-out tree is read (#3358). @req CAP-1 */
#ifndef LUMILANG_LVGL_MOCK   /* lvmock draws nothing: no mask, no cache */
#define MASK_RADII LV_DRAW_SW_CIRCLE_CACHE_SIZE
typedef struct { int32_t radius[MASK_RADII]; int count; } mask_radii_t;

/* `radius` kept among the MASK_RADII largest distinct ones, largest first: the cache never holds more than these. */
/* @cost O(MASK_RADII) per call */
static void radius_note(mask_radii_t *radii, int32_t radius)
{
    if (radius <= 0) return;
    int slot = 0;
    while (slot < radii->count && radii->radius[slot] > radius) slot++;
    if (slot >= MASK_RADII || (slot < radii->count && radii->radius[slot] == radius)) return;
    int last = radii->count < MASK_RADII ? radii->count++ : MASK_RADII - 1;
    memmove(&radii->radius[slot + 1], &radii->radius[slot], (size_t) (last - slot) * sizeof radii->radius[0]);
    radii->radius[slot] = radius;
}

/* A rounded box as lv_draw_rect() draws it: the border's two edges, and a fill a border past 1 px shrinks. */
/* @cost O(MASK_RADII) per call; three radius_note()s */
static void box_radii(mask_radii_t *radii, int32_t radius, int32_t half, int32_t border)
{
    radius = LV_MIN(radius, half);
    if (radius <= 0) return;
    radius_note(radii, radius);
    if (border <= 0) return;
    radius_note(radii, radius - border);
    if (border > 1) radius_note(radii, LV_MIN(radius, half - 1));
}

/* A part's fill and border, and its outline's two edges. */
/* @cost O(MASK_RADII) per call; box_radii() and two radius_note()s */
static void part_radii(mask_radii_t *radii, lv_obj_t *widget, lv_part_t part, int32_t half)
{
    int32_t radius = LV_MIN(lv_obj_get_style_radius(widget, part), half);
    if (radius <= 0) return;
    box_radii(radii, radius, half, lv_obj_get_style_border_width(widget, part));
    int32_t outline = lv_obj_get_style_outline_width(widget, part);
    if (outline <= 0) return;
    int32_t outer = radius + lv_obj_get_style_outline_pad(widget, part) + outline;
    radius_note(radii, outer);
    radius_note(radii, outer - outline);
}

/* A scale's part: its two edges and, rounded, its ends. */
/* @cost O(MASK_RADII) per call; three radius_note()s */
static void arc_radii(mask_radii_t *radii, lv_obj_t *widget, lv_part_t part, int32_t radius)
{
    int32_t width = lv_obj_get_style_arc_width(widget, part);
    radius_note(radii, radius);
    radius_note(radii, radius - width);
    if (lv_obj_get_style_arc_rounded(widget, part)) radius_note(radii, width / 2);
}

/* A shapes group's shown boxes, as shape_draw_box() draws them. */
/* @cost O(shapes x MASK_RADII) per call; shapes <= LUMILANG_SHAPES_MAX (1024); bounded: MASK_RADII is 16 */
static void shapes_radii(mask_radii_t *radii, const shapes_t *group)
{
    for (uint16_t order = 0; order < group->n; order++) {
        lv_area_t box;
        int32_t radius, border;
        if (group->ord[order] & ORD_DYN) {
            const shape_t *shape = &group->dyn[group->ord[order] & ~ORD_DYN];
            if (shape->ld || shape->hidden) continue;
            box = shape->box, radius = shape->paint.radius, border = shape->paint.border_w;
        } else {
            const shape_st_t *shape = &group->st[group->ord[order]];
            if (!st_box(shape) || (shape->flags & ST_HIDDEN)) continue;
            box = (lv_area_t) { shape->x1, shape->y1, shape->x2, shape->y2 }, radius = shape->b.radius, border = shape->b.border_w;
        }
        box_radii(radii, radius, LV_MIN(lv_area_get_width(&box), lv_area_get_height(&box)) / 2, border);
    }
}

/* One widget's radii, for lv_obj_tree_walk(): a hidden one draws nothing, nor does what it holds. */
/* @cost O(shapes x MASK_RADII) per widget; bounded: MASK_RADII is 16 */
static lv_obj_tree_walk_res_t widget_radii(lv_obj_t *widget, void *data)
{
    if (lv_obj_is_hidden(widget)) return LV_OBJ_TREE_WALK_SKIP_CHILDREN;
    mask_radii_t *radii = data;
    int32_t half = LV_MIN(lv_obj_get_width(widget), lv_obj_get_height(widget)) / 2;
    if (half <= 0) return LV_OBJ_TREE_WALK_NEXT;
    part_radii(radii, widget, LV_PART_MAIN, half);
    part_radii(radii, widget, LV_PART_INDICATOR, half);
    part_radii(radii, widget, LV_PART_KNOB, half);
    if (arc_is(widget)) {
        /* lumilang_arc.inc strokes track and swept part on one ring, rounded, and its knob is a disc as wide as the stroke */
        lv_point_t centre;
        int32_t radius = arc_centre(widget, &centre), width = ((const lumilang_arc_t *) widget)->width;
        radius_note(radii, radius);
        radius_note(radii, radius - width);
        radius_note(radii, width / 2);
    } else if (scale_is(widget)) {
        /* a scale sits on the content box; the count of distinct radii matters, not their last pixel */
        int32_t radius = LV_MIN(lv_obj_get_content_width(widget), lv_obj_get_content_height(widget)) / 2;
        arc_radii(radii, widget, LV_PART_MAIN, radius);
    }
    const shapes_t *group = shapes_of(widget);
    if (group) shapes_radii(radii, group);
    return LV_OBJ_TREE_WALK_NEXT;
}

/* The pool drawing the tree under `screen` takes for its masks: the cache entries it lacks, and the largest circle's computation. */
/* @cost O(widgets x MASK_RADII + shapes x MASK_RADII) per build; bounded: MASK_RADII and the cache's entries are 16 each */
static size_t mask_bytes(lv_obj_t *screen)
{
    mask_radii_t radii = { .count = 0 };
    lv_obj_tree_walk(screen, widget_radii, &radii);
    size_t bytes = radii.count ? ((size_t) radii.radius[0] + 1) * 16 : 0;
    for (int kept = 0; kept < radii.count; kept++) {
        bool cached = false;
        for (int entry = 0; entry < LV_DRAW_SW_CIRCLE_CACHE_SIZE; entry++)
            cached |= LV_GLOBAL_DEFAULT()->sw_circle_cache[entry].buf && LV_GLOBAL_DEFAULT()->sw_circle_cache[entry].radius == radii.radius[kept];
        if (!cached) bytes += (size_t) radii.radius[kept] * 6 + 6;
    }
    return bytes;
}
#else
static size_t mask_bytes(lv_obj_t *screen) { (void) screen; return 0; }
#endif

/* The laid-out tree under `screen` refused when its masks would cut into LUMILANG_POOL_RESERVE; a radius a later state
 * patch grows is not seen. @req CAP-1 */
/* @cost O(widgets x MASK_RADII + shapes x MASK_RADII) per build; as mask_bytes() */
static lumilang_err_t draw_room(lv_obj_t *screen, const parsed_t *parsed, int nodes)
{
    size_t masks = mask_bytes(screen);
    if (!masks) return LUMILANG_OK;
    lv_mem_monitor_t pool;
    lv_mem_monitor(&pool);
    /* the largest block, not the free sum: a circle is computed in one allocation */
    if (masks + LUMILANG_POOL_RESERVE <= pool.free_biggest_size) return LUMILANG_OK;
    size_t short_by = masks + LUMILANG_POOL_RESERVE - pool.free_biggest_size;
    LUMILOG(E, 165, "refusing a %d-node document: drawing its circles and rounded corners needs %u B of pool, %u B more "
                 "than it can spare. Use fewer or smaller circles.", nodes, (unsigned) masks, (unsigned) short_by);
    s_refused_fingerprint = parsed->doc_fingerprint;
    s_refused_want = s_admitted_free + short_by;   /* refused_again(): not rebuilt until the pool has what it lacked */
    return LUMILANG_ERR_NO_MEM;
}
