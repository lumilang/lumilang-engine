#pragma once
/* What a document costs before anything is built, and what
 * happens when the pool cannot afford it.
 *
 * A PART OF panel/main/lumilang.c, #included by it and never compiled on its own:
 * every symbol here is `static` and stays that way. `#pragma once` and the
 * guard below are what say so - a part reached any other way is a link-time
 * pile of duplicate symbols, and this turns that into one error here. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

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
    case LUMIVV_SCALE:  return 896;   /* @req UI-31 - measured below */
    default:
        /* A document written against a newer renderer is exactly the case where
         * guessing low is unaffordable. */
        return LUMILANG_NODE_BYTES_MAX;
    }
}

/* @req UI-31 - one needle is one plain lv_line, measured the same way and
 * with the same recipe node_bytes()'s own header names. Not folded into
 * node_bytes() because a needle is never a document node in its own right
 * (lumilang.schema.json's `scale_needles`, read directly off the array length
 * below) - cost_walk() charges it here instead, mirroring how a button's or
 * an arc's own implicit label is charged just above. */
#define LUMILANG_SCALE_NEEDLE_BYTES 288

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

/* @req UI-31 - each needle is one more real widget (a plain lv_line, flat
 * sibling of the scale), never a nesting level, so the count is arithmetic
 * off the array length alone - no per-tick term, because ticks cost no
 * widget at all (lumilang_build.inc's own comment says why).
 * `LUMILANG_SCALE_MAX_NEEDLES` bounds it the same way the schema's own
 * `maxItems: 4` does, so a malformed document cannot charge past what the
 * schema would ever admit. Split out of cost_walk() (its own CCN gate). */
static size_t scale_needle_cost(lumiv_t node, int type, int *nodes)
{
    if (type != LUMIVV_SCALE) return 0;
    int n = (int) lumiv_len(lumiv_get(node, LUMIK_SCALE_NEEDLES));
    if (n > LUMILANG_SCALE_MAX_NEEDLES) n = LUMILANG_SCALE_MAX_NEEDLES;
    *nodes += n;
    return (size_t) n * LUMILANG_SCALE_NEEDLE_BYTES;
}

static size_t cost_walk(const cost_ctx_t *cc, lumiv_t node, int *nodes)
{
    if (!lumiv_is_obj(node)) return 0;
    lumiv_t t = lumiv_get(node, LUMIK_T);
    int type = lumiv_is_str(t) ? lumiv_vocab(t) : -1;
    lumiv_t text = lumiv_get(node, LUMIK_TEXT);

    *nodes += 1;
    size_t own = node_bytes(type) + scale_needle_cost(node, type, nodes);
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

