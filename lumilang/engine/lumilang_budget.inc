#pragma once
/* What a document costs before anything is built, and what happens when the
 * pool cannot afford it. A part of lumilang.c. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* --------------------------------------------------------------- budget --- */

/* What a document is charged before anything is built, in ONE WALK: its widgets (against the records' ceiling), its
 * depth and its pages. A record keeps a widget in LumiLang's heap, not in LVGL's pool, so the walk charges no bytes: the
 * pool is charged LUMILANG_RECORDS_POOL_BYTES whatever the document, and the heap refuses in place (F110).
 * lumilangcheck's checkBudget() counts the same walk and charges the same pool figure (lumilang/test_lumilangcheck.mjs).
 * It counts the DOCUMENT and not the size class, so the count is the same on every panel. @req CAP-1 */

/* Its own property `key` or any `when` patch's, whatever size class, stated as `true` and not mere presence: a
 * document writing `wrap: false` says it does not wrap. @req CAP-1 @req UI-15 */
/* @cost O(patches) per node; patches <= 48 (a node's `when` keys) */
static __attribute__((noinline)) bool states_wrap(lumiv_t node)
{
    if (lumiv_is_true(lumiv_get(node, LUMIK_WRAP))) return true;
    LUMIV_FOREACH(patch, lumiv_get(node, LUMIK_WHEN))
        if (lumiv_is_obj(patch) && lumiv_is_true(lumiv_get(patch, LUMIK_WRAP))) return true;
    return false;
}

/* `any_wrap` caches a question about the `classes` MAP, not about any node, so one answer serves the whole walk.
 * @req CAP-3 */
typedef struct {
    lumiv_t styles;
    bool any_wrap;
    const lumilang_scopes_t *t;   /* the scope an instance is counted in, as written out @req UI-58 */
    uint16_t fs;
} cost_ctx_t;

/* EVERY branch of a conditional reference, not the one the state picks: a
 * ceiling that depended on the state would not be a ceiling.
 * @req CAP-1 @req UI-19 */
/* @cost O(refs) per node; refs <= LUMILANG_NODE_CLASSES (8), depth <= 8; reads one class body each, as states_wrap */
static bool any_class_wraps(const cost_ctx_t *cc, lumiv_t ref, int depth)
{
    if (!lumiv_ok(ref) || depth > LUMILANG_NODE_CLASSES) return false;
    if (lumiv_is_str(ref)) {
        lumiv_t st = lumis_style_at(cc->t, cc->fs, cc->styles, ref);
        return lumiv_ok(st) && states_wrap(st);
    }
    if (lumiv_is_arr(ref)) {
        LUMIV_FOREACH(r, ref)
            if (any_class_wraps(cc, r, depth + 1)) return true;
    }
    return false;   /* a class value names its class at run time */
}

/* @cost O(classes) per document; classes = its `classes` (voxel 130), as states_wrap */
static bool any_class_states_wrap(lumiv_t styles)
{
    LUMIV_FOREACH(st, styles)
        if (lumiv_is_obj(st) && states_wrap(st)) return true;
    return false;
}

/* @cost O(classes + components x classes) per document; a component's own classes count too: its body reads them @req UI-69 */
static void cost_ctx_init(cost_ctx_t *cc, lumiv_t doc)
{
    cc->styles = lumiv_get(doc, LUMIK_CLASSES);
    cc->any_wrap = any_class_states_wrap(cc->styles);
    LUMIV_FOREACH(comp, lumiv_get(doc, LUMIK_COMPONENTS))
        cc->any_wrap = cc->any_wrap || any_class_states_wrap(lumiv_get(comp, LUMIK_CLASSES));
}

/* Whether a virtualised `each` could put more than one item on a line, in which case it keeps the `max` charge: the
 * node and every class it names, one a `when` patch swaps in too. Counts the branch NOT taken, the safe direction.
 * @req UI-15 @req CAP-1 @req UI-19 @req UI-52 */
/* @cost O(patches x refs) per node; patches <= 48, refs <= 8; as any_class_wraps */
static bool each_may_wrap(const cost_ctx_t *cc, lumiv_t node)
{
    if (states_wrap(node) || states_wrap(lumiv_get(node, LUMIK_STYLE))) return true;
    if (!cc->any_wrap) return false;
    if (any_class_wraps(cc, lumiv_get(node, LUMIK_CLASS), 0)) return true;
    LUMIV_FOREACH(patch, lumiv_get(node, LUMIK_WHEN))
        if (lumiv_is_obj(patch) && any_class_wraps(cc, lumiv_get(patch, LUMIK_CLASS), 0)) return true;
    return false;
}

static void cost_walk(const cost_ctx_t *cc, lumiv_t node, int *nodes);

/* An `ease` keeps one LVGL animation in the pool while it sweeps: lv_anim_start()'s list node, lv_anim_t (136 B on the
 * 64-bit host, 96 B on esp32c3 and esp32s3), two links and the pool's block header; sunburst's 16 hold 2,560 B [host].
 * lumilangcheck's EASE_POOL_BYTES. @req CAP-1 @req UI-49 */
#define LUMILANG_EASE_POOL_BYTES LUMILANG_BYTES(108, 160)

/* The values the walk has met that an `ease` sweeps, once a copy they are built in, held at LUMILANG_EASE_SLOTS: past it
 * they snap, so no more sweep at once. */
static int s_cost_eases;

/* @cost O(1) per call */
static void eases_add(int n)
{
    s_cost_eases = s_cost_eases + n < LUMILANG_EASE_SLOTS ? s_cost_eases + n : LUMILANG_EASE_SLOTS;
}

/* What the walk met since `from`, `times` over: held at the slots at every step, the sum is the held count. */
/* @cost O(1) per call */
static void eases_times(int from, int times)
{
    int met = s_cost_eases - from;
    s_cost_eases = from;
    eases_add(met * (times < LUMILANG_EASE_SLOTS ? times : LUMILANG_EASE_SLOTS));
}

/* A node's own eased values: any of its keys, each binding and `at` entry, a needle's value. lumilangcheck's nodeEases(). */
/* @cost O(keys + entries) per node; keys = its members, entries = its `binding` and `at` members */
static int node_eases(lumiv_t node)
{
    int n = 0;
    LUMIV_FOREACH(v, node) {
        int key = lumiv_key(v);
        if (key == LUMIK_BINDING || key == LUMIK_AT) {
            LUMIV_FOREACH(entry, v) n += lumiv_is_obj(entry) && lumiv_eased(entry);
            continue;
        }
        lumiv_t value = key == LUMIK_NEEDLE ? lumiv_get(v, LUMIK_VALUE) : v;
        n += lumiv_is_obj(value) && lumiv_eased(value);
    }
    return n;
}

/* A `repeat` is no widget: its children, `count` times. @req UI-51 */
/* @cost O(subtree) per repeat; its children walked once by cost_walk(), the count multiplies and walks nothing */
static void cost_repeat(const cost_ctx_t *cc, lumiv_t node, lumiv_t kids, int *nodes)
{
    int one = 0, eases = s_cost_eases, count = repeat_count(node);
    eases_add(node_eases(node));   /* its own `binding`, once a copy */
    cost_ctx_t copy = *cc;   /* a repeat of instances: its copies count as copy 0 does */
    uint16_t c0 = lumis_copy(cc->t, node.h, cc->fs, 0);
    if (c0) copy.fs = c0;
    LUMIV_FOREACH(k, kids) cost_walk(&copy, k, &one);
    *nodes += one * count;
    eases_times(eases, count);
}

/* The realised window, not `max`, and IT CANNOT UNDER-ESTIMATE: DECLARED by virt_window(), ENFORCED by virt_resync().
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

/* A page: `hidden: {"expr": "KEY != N"}` and no `when`, shown only while KEY is N, so siblings on one
 * KEY with a different N each show one at a time (page_t: lumilang_build.inc). lumilangcheck's pageOf()
 * reads the same. @req CAP-1 */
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

/* The `hidden` value of a node that may be a page: no `when`, not a repeat. */
static lumiv_t page_hidden(lumiv_t node)
{
    if (!lumiv_is_obj(node) || lumiv_ok(lumiv_get(node, LUMIK_WHEN))) return lumiv_none();
    lumiv_t t = lumiv_get(node, LUMIK_TYPE);
    if (lumiv_is_str(t) && lumiv_vocab(t) == LUMIVV_REPEAT) return lumiv_none();
    return lumiv_get(node, LUMIK_HIDDEN);
}

/* @cost O(len) per call; len <= 200 (a `hidden` expression's text) */
static bool page_of(lumiv_t node, page_t *pg)
{
    lumiv_t hidden = page_hidden(node);
    unsigned len = 0;
    const char *s = lumiv_is_bound(hidden) ? lumis_expr_text(hidden, &len) : NULL;
    if (!s) return false;
    const char *end = s + len;
    if (len > 1 && *s == '{' && end[-1] == '}') s++, end--;   /* a value string: its one expression @req FMT-29 */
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

/* The pages of `kids` on pg's KEY: the one with the most widgets, or every one when two share an N. */
/* @cost O(kids^2 x len + subtree) per page group; kids = the parent's children, each page asks page_of() of every sibling before it, len <= 200 */
static void cost_pages(const cost_ctx_t *cc, lumiv_t kids, const page_t *pg, int *nodes)
{
    int sum_n = 0, most_n = 0;
    bool distinct = true;
    LUMIV_FOREACH(k, kids) {
        page_t a;
        if (!page_of(k, &a) || !same_key(&a, pg)) continue;
        LUMIV_FOREACH(j, kids) {
            page_t b;
            if (j.h == k.h) break;
            if (page_of(j, &b) && same_key(&b, pg) && b.n == a.n) distinct = false;
        }
        int n = 0;
        cost_walk(cc, k, &n);
        sum_n += n;
        if (sum_n > LUMILANG_COUNT_HELD) sum_n = LUMILANG_COUNT_HELD;
        if (n > most_n) most_n = n;
    }
    *nodes += distinct ? most_n : sum_n;
}

/* Nesting past LUMILANG_MAX_DEPTH is not walked, and marks the document refused. @req DEV-21 */
static int s_cost_depth, s_cost_most;
static bool s_cost_deep;

/* Whether `kids`, which holds a page, has more than LUMILANG_PAGE_KIDS_MAX children: the page walk below is not run for it,
 * and adopt_doc() refuses the document. Said and counted once a parent. @req CAP-1 */
/* @cost O(kids) per call; kids = the parent's children, counted */
static bool pages_crowded(lumiv_t kids)
{
    if (lumiv_len(kids) <= LUMILANG_PAGE_KIDS_MAX) return false;
    s_guard.pages_refused++;
    LUMILOG(E, 189, "refusing the document: a parent that holds a page has more than %d children. "
                 "Nothing was drawn and the screen that is up stays up.", LUMILANG_PAGE_KIDS_MAX);
    return true;
}

static void cost_node(const cost_ctx_t *cc, lumiv_t node, int *nodes);

static void cost_walk(const cost_ctx_t *cc, lumiv_t node, int *nodes)
{
    if (s_cost_depth >= LUMILANG_MAX_DEPTH) {
        s_cost_deep = true;
        return;
    }
    if (++s_cost_depth > s_cost_most) s_cost_most = s_cost_depth;
    cost_node(cc, node, nodes);
    if (*nodes > LUMILANG_COUNT_HELD) *nodes = LUMILANG_COUNT_HELD;   /* so a parent's count times its own fits int32 */
    s_cost_depth--;
}

/* A widget's children: an `each`'s window of its first, or every child, a run of pages as cost_pages() counts it.
 * A parent that holds a page and more than LUMILANG_PAGE_KIDS_MAX children is not walked past its first page: the page
 * walk asks every sibling about every page, so the document is refused for it (adopt_doc), said and counted. */
/* @cost O(subtree + pages x kids x len) per call; each child walked once by cost_walk(), a page child asks page_first() for its siblings up to itself, len <= 200; bounded: kids <= LUMILANG_PAGE_KIDS_MAX (128) wherever a page is walked */
static void cost_children(const cost_ctx_t *cc, lumiv_t node, lumiv_t kids, int *nodes)   // namecheck: ok cc, the cost context every cost_* function takes
{
    lumiv_t each = lumiv_get(node, LUMIK_EACH);
    if (lumiv_is_obj(each) && lumiv_is_arr(kids) && lumiv_len(kids)) {
        int one = 0, eases = s_cost_eases, items = each_charge(cc, node, each);
        cost_walk(cc, lumiv_at(kids, 0), &one);
        *nodes += one * items;
        eases_times(eases, items);
        return;
    }
    LUMIV_FOREACH(k, kids) {
        page_t pg;
        if (!page_of(k, &pg)) cost_walk(cc, k, nodes);
        else if (pages_crowded(kids)) break;
        else if (page_first(kids, k, &pg)) cost_pages(cc, kids, &pg, nodes);
    }
}

/* One node's widgets: a `button` or an `arc` carrying `text` is TWO, build() centres a text inside it. */
/* @cost O(subtree) per node; its children walked once by cost_children() */
static void cost_node(const cost_ctx_t *cc, lumiv_t node, int *nodes)
{
    if (!lumiv_is_obj(node)) return;
    uint16_t s = lumis_find(cc->t, node.h, cc->fs);
    if (s) {   /* an instance counts what its definition's root does, in its scope @req UI-58 */
        cost_ctx_t in = *cc;
        in.fs = s;
        cost_walk(&in, lumiv_of(node.d, cc->t->s[s].def), nodes);
        return;
    }
    lumiv_t t = lumiv_get(node, LUMIK_TYPE);
    int type = lumiv_is_str(t) ? lumiv_vocab(t) : -1;
    lumiv_t kids = lumiv_get(node, LUMIK_CHILDREN);
    if (type == LUMIVV_REPEAT) {
        cost_repeat(cc, node, kids, nodes);
        return;
    }
    eases_add(node_eases(node));
    *nodes += 1 + (lumiv_ok(lumiv_get(node, LUMIK_TEXT)) && (type == LUMIVV_BUTTON || type == LUMIVV_ARC));
    if (type != LUMIVV_SHAPES) cost_children(cc, node, kids, nodes);   /* @req UI-59 */
}

/* Records hold no widget in the pool, only the screen and its hooks, beside the running eases charged apiece
 * (LUMILANG_EASE_POOL_BYTES); their blocks are the heap's, refused whole there (F110). The corpus' largest hold with no ease
 * running plus 1/8 (984 B wasm32, 1,688 B host). lumilangcheck charges the same. @req CAP-1 @req UI-157 */
#define LUMILANG_RECORDS_POOL_BYTES LUMILANG_BYTES(1120, 1904)

/* The document's widgets in `*nodes`, and its pool charge: the records' own and one animation a value its eases can sweep
 * at once. */
/* @cost O(subtree + classes + components x classes) per document; the screen's and each layer's subtree walked once by cost_walk(), the rest as cost_ctx_init */
static size_t cost_doc(lumiv_t doc, const lumilang_scopes_t *t, int *nodes)
{
    *nodes = 0;
    s_cost_deep = false;
    s_cost_most = 0;
    s_cost_eases = 0;
    cost_ctx_t cc = { .t = t };
    cost_ctx_init(&cc, doc);
    cost_walk(&cc, lumiv_get(doc, LUMIK_ROOT), nodes);
    LUMIV_FOREACH(l, lumiv_get(doc, LUMIK_LAYERS)) {
        *nodes += 3;
        cost_walk(&cc, lumiv_get(l, LUMIK_ROOT), nodes);
    }
    return LUMILANG_RECORDS_POOL_BYTES + (size_t) s_cost_eases * LUMILANG_EASE_POOL_BYTES;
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
    /* The records' own ceiling, not the pool's: a widget is a record in LumiLang's heap, which F110 refuses in. A BOUND
     * and not a budget. @req CAP-1 @req UI-157 */
    return s_max_nodes > 0 ? s_max_nodes : LUMILANG_RECORDS_MAX_NODES;
}

int lumilang_fit_nodes(void)
{
    /* The pool keeps no widget: a document of any size up to the ceiling fits it while it holds the records' charge. */
    lv_mem_monitor_t m;
    lv_mem_monitor(&m);
    return m.free_size >= LUMILANG_RECORDS_POOL_BYTES + LUMILANG_POOL_RESERVE ? lumilang_max_nodes() : 0;
}

/* The document budget_check() last refused and the pool it wanted: the same one is not built again until
 * that much is free, so a state that moves every second does not rebuild and refuse it every second. @req CAP-1 */
static uint64_t s_refused_fingerprint;
static size_t s_refused_want;
static const lv_obj_t *s_built_screen;   /* fresh_screen()'s screen, made before the check and charged in its `need` */
static size_t s_built_from;              /* the pool before it was made */

static void budget_screen(const lv_obj_t *screen, size_t free_before)
{
    s_built_screen = screen;
    s_built_from = free_before;
}

static bool refused_again(uint64_t fingerprint)
{
    if (!fingerprint || fingerprint != s_refused_fingerprint) return false;
    lv_mem_monitor_t memory;
    lv_mem_monitor(&memory);
    return memory.free_size < s_refused_want;
}

/* Refuse a document that will not fit, before anything is built. The STATED
 * ceiling does not move and adopt_doc() asks it; this is the LIVE headroom.
 * THE RESERVE IS NOT PADDING: this returns with the widgets built and the frame
 * not yet drawn, so a document admitted with nothing to spare would build and
 * then halt in the draw. @req CAP-1 */
/* @cost O(subtree + components x classes) per document; the second cost_doc() pass with every page charged, as cost_doc */
static lumilang_err_t budget_check(const parsed_t *p, const lv_obj_t *parent)
{
    int nodes = p->node_count;
    size_t need = p->pool_bytes, want = need + LUMILANG_POOL_RESERVE;

    lv_mem_monitor_t m;
    lv_mem_monitor(&m);
    /* The screen this build made is in `need` and already out of the pool: held against the pool before it, as
     * lumilangcheck holds the charge against the board's free pool, not counted twice. */
    size_t made = parent == s_built_screen && s_built_from > m.free_size ? s_built_from - m.free_size : 0;
    s_built_screen = NULL;
    want = want > made ? want - made : 0;
    /* Frees pool only where the icon store keeps its bytes in it. @req UI-71 */
    if (want > m.free_size && icons_reclaim(want - m.free_size)) lv_mem_monitor(&m);
    if (want > m.free_size) {
        LUMILOG(E, 15, "refusing a %d-node document: needs %u B of pool, %u B "
                      "free (%u%% used, largest block %u B, %u B reserved). "
                      "The screen stays.",
                 nodes, (unsigned) need, (unsigned) m.free_size,
                 (unsigned) m.used_pct, (unsigned) m.free_biggest_size,
                 (unsigned) LUMILANG_POOL_RESERVE);
        s_refused_fingerprint = p->doc_fingerprint;
        s_refused_want = want;
        return LUMILANG_ERR_NO_MEM;
    }
    if (p->doc_fingerprint == s_refused_fingerprint) s_refused_fingerprint = 0;   /* not the screen restored after it */
    return LUMILANG_OK;
}
