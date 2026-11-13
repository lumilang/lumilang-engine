/* What is built later than the screen: the items a list's viewport shows, and
 * a subtree a condition builds or removes. A part of lumilang.c. */
#ifndef LUMILANG_AMALGAMATION
#error "lumilang_virt.inc is a part of lumilang.c, not a unit of its own"
#endif

/* ------------------------------------------------------- virtualised each -- */
/* A container bound to a list that scrolls along it (each_scrolls_along()) builds what its viewport shows plus
 * `margin` items either side. Its state is hung on the CONTAINER, freed with the widget,
 * because a table keyed by lv_obj_t* would need invalidating on every screen
 * replacement. `pub` is the stable view lumilang_dump.c may read. @req UI-15 */
typedef struct {
    lumilang_virt_t pub;

    /* `classes` and `at.node` are the DOCUMENT's, `arr` the STATE's. Handles, not
      * pointers, because virt_build_item() re-runs build() at an arbitrary
      * index at an arbitrary later time - a freed document is a NULL `doc`. */
    const luminode_doc_t *doc;
    uint16_t styles;
    lumiv_t state;
    lumiv_t arr;                    /* the bound array, in the state */
    struct names_s *names;
    bool active[N_CLASSES];
    /* The each's one template child, at the list's own depth (LUMILANG_MAX_DEPTH); a hugging list's
     * items stretch as build() would (#1117). */
    later_t at;

    bool wrap;
    bool keyed;                   /* the screen's list, not a sheet's: its items' looks carry across a rebuild */
    bool scroll_x;                /* which axis the container scrolls on */
    int max;

    bool measured;
    bool underfill_logged;        /* the clamp in virt_resync() warns once */
    int pitch;                    /* item extent along the scroll axis, +gap */
    int gap;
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
 * CHARGES this instead of `each.limit` and virt_resync() REFUSES TO EXCEED it -
 * one number with two callers, which is what makes the charge sound. A wrapping
 * container keeps the `max` charge. @req UI-15 @req CAP-1 */
#define LUMILANG_VIRT_VIEW_LINES 14

static int virt_window(int margin)
{
    if (margin < 0) margin = 0;
    return LUMILANG_VIRT_VIEW_LINES + 1 + 2 * margin;
}

#define LUMILANG_EACH_DEFAULT_MAX 16   /* an `each` without a `limit` */
#define LUMILANG_EACH_LIMIT_MAX 64     /* the schema's `limit` and `overscan` maxima, restated: virt_window()'s sum cannot overflow @req UI-15 */
#define LUMILANG_EACH_MARGIN_MAX 8

/* The three knobs on the `each` object itself. None goes through P(): they
 * describe how the list behaves, not a per-class presentation choice, so a
 * class cannot patch them. @req UI-15 */
static int each_params(lumiv_t each, bool *paged, int *margin)
{
    lumiv_t mx = lumiv_get(each, LUMIK_LIMIT);
    lumiv_t ov = lumiv_get(each, LUMIK_OVERFLOW);
    *paged = lumiv_is_str(ov) && lumiv_vocab(ov) == LUMIVV_PAGE;
    lumiv_t mg = lumiv_get(each, LUMIK_OVERSCAN);
    *margin = lumiv_is_num(mg) ? held_count(mg, 0, LUMILANG_EACH_MARGIN_MAX)
            : (*paged ? 0 : LUMILANG_LAZY_MARGIN_ROWS);
    return held_count(mx, LUMILANG_EACH_DEFAULT_MAX, LUMILANG_EACH_LIMIT_MAX);
}

#define LUMILANG_VIRT_MAX 8
static int s_n_virt;

/* The item's logical index in the DELETE callback's user data - one word, no
 * allocation, freed with the object. Never on a template node. */
static void virt_item_cb(lv_event_t *e) { (void) e; }

int lumilang_node_item(lv_obj_t *obj)
{
    return (int) (intptr_t) event_user_data(obj, virt_item_cb) - 1;
}

/* The scroll range LVGL is told: line by line, or when paged a whole number of
 * viewports, since a page turn moves exactly one and the line extent would put
 * the last page out of reach. */
static void virt_extent(lumilang_virt_state_t *vt, int32_t item_along)
{
    if (!vt->pub.paged) {
        vt->total_extent = vt->total_lines > 0
            ? (vt->total_lines - 1) * vt->pitch + item_along : 0;
        return;
    }
    int lines_per_page = vt->viewport / vt->pitch;
    if (lines_per_page < 1) lines_per_page = 1;
    vt->page_items = lines_per_page * vt->items_per_line;
    vt->page_count = vt->pub.items > 0
        ? (vt->pub.items + vt->page_items - 1) / vt->page_items : 0;
    vt->total_extent = vt->page_count * vt->viewport;
}

/* What the viewport shows at scroll position `px`, as items and as offset. */
typedef struct { int first, n, offset, offset_max; } virt_view_t;

static virt_view_t virt_view_lines(const lumilang_virt_state_t *vt, int32_t px)
{
    int last = vt->total_lines - 1;
    int first_line = px / vt->pitch;
    if (first_line > last) first_line = last;
    int last_line = (px + vt->viewport - 1) / vt->pitch;
    if (last_line > last) last_line = last;
    if (last_line < first_line) last_line = first_line;
    virt_view_t v = { .first = first_line * vt->items_per_line, .offset = px };
    int end = (last_line + 1) * vt->items_per_line;
    v.n = (end > vt->pub.items ? vt->pub.items : end) - v.first;
    v.offset_max = vt->total_extent > vt->viewport ? vt->total_extent - vt->viewport : 0;
    return v;
}

/* Pixels are what the container scrolls; a page turn is exactly one viewport,
 * computed once so this and the sizer agree on where the last page is. */
static virt_view_t virt_view_pages(const lumilang_virt_state_t *vt, int32_t px)
{
    int last = vt->page_count > 0 ? vt->page_count - 1 : 0;
    int cur_page = px / vt->viewport;
    if (cur_page > vt->page_count - 1) cur_page = last;
    if (cur_page < 0) cur_page = 0;
    virt_view_t v = { .first = cur_page * vt->page_items, .offset = cur_page, .offset_max = last };
    int end = v.first + vt->page_items;
    v.n = (end > vt->pub.items ? vt->pub.items : end) - v.first;
    return v;
}

/* The ceiling budget_check() charged, ENFORCED: clamping under-fills the
 * viewport (the dump's view_n/real_n shows it), where an exhausted pool is
 * LV_ASSERT_MALLOC's `while (1)`. @req CAP-1 @req UI-15 */
static int virt_clamp(lumilang_virt_state_t *vt, int view_n, int real_n)
{
    if (vt->wrap) return real_n;
    int win = virt_window(vt->pub.margin);
    if (vt->max < win) win = vt->max;
    if (real_n <= win) return real_n;
    /* Warned only when the viewer can see it: a clamp above view_n costs prefetch. */
    if (win < view_n && !vt->underfill_logged) {
        vt->underfill_logged = true;
        LUMILOG(W, 58, "each: the viewport spans %d items and the "
                      "budgeted window is %d; the container "
                      "under-fills by %d", view_n, win, view_n - win);
    }
    return win;
}

/* Where line-aligned item `first` starts along the scroll axis, counted back
 * from the viewed item `anchor` so a page shown starts at its page. */
static int32_t virt_lead(const lumilang_virt_state_t *vt, int anchor, int first)
{
    int ipl = vt->items_per_line;
    int32_t at = vt->pub.paged ? anchor / vt->page_items * vt->viewport : anchor / ipl * vt->pitch;
    at -= (anchor / ipl - first / ipl) * vt->pitch;
    return at > 0 ? at : 0;
}

/* The lists a scroll moved while focus shows its node, resynced after: a rebuild mid-scroll frees that node. */
const lumilang_virt_t *lumilang_node_virt(lv_obj_t *obj)
{
    (void) obj;   /* records make no object list */
    return NULL;
}

lv_obj_t *lumilang_node_template(lv_obj_t *obj)
{
    (void) obj;
    return NULL;
}

/* A list built in place (build_each_in_place()): the array its rows were built from, its row template and how many
 * rows it builds at most. Tagged by list_place_tag. */
typedef struct { lumiv_t items; later_t at; int cap; } list_place_t;

/* ------------------------------------------------------------------ gates -- */
/* A subtree holding a COND no gate below took is a gate, unless it is the root or sits in a grid, repeat or arc, or in a box
 * its children size where one of them, or of a box above it so sized, can stretch (hosts_gates()). @req UI-15 */
/* hid: build_hidden()'s COND is its first entry, the node built with `runs` animations running */
typedef struct { int at, conds, nodes; uint16_t kids, runs; gate_t *prev; bool swapped, hid; } gate_mark_t;
