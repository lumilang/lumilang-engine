/* A container bound to a list realises only what its viewport shows. A part of
 * lumilang.c. */
#ifndef LUMILANG_AMALGAMATION
#error "lumilang_virt.inc is a part of lumilang.c, not a unit of its own"
#endif

/* ------------------------------------------------------- virtualised each -- */
/* A container bound to a list builds what its viewport shows plus `margin`
 * items either side. Its state is hung on the CONTAINER, freed with the widget,
 * because a table keyed by lv_obj_t* would need invalidating on every screen
 * replacement. `pub` is the stable view lumilang_dump.c may read. @req UI-15 */
typedef struct {
    lumilang_virt_t pub;

    /* `classes` and `tmpl` are the DOCUMENT's, `arr` the STATE's. Handles, not
      * pointers, because virt_build_item() re-runs build() at an arbitrary
      * index at an arbitrary later time - a freed document is a NULL `doc`. */
    const luminode_doc_t *doc;
    uint16_t styles;
    uint16_t tmpl;               /* the each's one template child */
    lumiv_t state;
    lumiv_t arr;                    /* the bound array, in the state */
    struct names_s *names;
    bool active[N_CLASSES];
    uint16_t fs;                  /* the component scope it was built in, UI-58: in padding */

    flow_t flow;
    bool wrap;
    bool keyed;                   /* the screen's list, not a sheet's: its items' looks carry across a rebuild */
    uint8_t depth;                /* its items' build() depth: the list's own (LUMILANG_MAX_DEPTH) */
    bool hug_w, hug_h;            /* the list hugs that axis: its items' stretch is built as build() would (#1117) */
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
    lumilang_virt_state_t *vt = event_user_data(obj, virt_scroll_cb);
    return vt ? &vt->pub : NULL;
}

lv_obj_t *lumilang_node_template(lv_obj_t *obj)
{
    lumilang_virt_state_t *vt = event_user_data(obj, virt_scroll_cb);
    return vt ? vt->tmpl_root : NULL;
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
    return (int) (intptr_t) event_user_data(obj, virt_item_cb) - 1;
}

/* The context item `i` of the list builds in: the list's own, as build_each() left it. */
static void virt_ctx(ctx_t *c, lumilang_virt_state_t *vt, int i)
{
    *c = (ctx_t) { .doc = vt->doc, .styles = lumiv_of(vt->doc, vt->styles), .scopes = lumis_table_of(vt->doc),
                   .fs = LUMIS_INDEX(vt->fs), .state = vt->state, .names = vt->names,
                   .rep = &vt->rep_scratch, .hug_w = vt->hug_w, .hug_h = vt->hug_h,
                   .depth = vt->depth };
    memcpy(c->active, vt->active, sizeof(c->active));
    c->scope = lumiv_at(vt->arr, (unsigned) i);
    c->scope_idx = i;
}

/* `i` is the item's LOGICAL index, never the slot. */
static lv_obj_t *virt_build_item(lumilang_virt_state_t *vt, lv_obj_t *parent, int i)
{
    ctx_t c;
    virt_ctx(&c, vt, i);
    c.keyed = vt->keyed;
    lv_obj_t *root = build(&c, parent, lumiv_at_scope(vt->doc, vt->tmpl, vt->fs), vt->flow);
    if (root) mark_item(root, i);
    look_first_frames(lv_tick_get());   /* @req UI-66: its looks on before the frame that shows it */
    look_stop();
    return root;
}

/* An invisible child that is no document node: USER_2 keeps it out of the dump. */
static lv_obj_t *virt_blank(lv_obj_t *parent, int32_t width, int32_t height)
{
    lv_obj_t *b = lv_obj_create(parent);
    lv_obj_remove_flag(b, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_SNAPPABLE);
    lv_obj_add_flag(b, LV_OBJ_FLAG_USER_2);
    lv_obj_set_style_bg_opa(b, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(b, 0, LV_PART_MAIN);
    lv_obj_set_size(b, width, height);
    return b;
}

/* The hidden holder the template item is built in, on the document's own
 * screen at its own origin (TREEDUMP.md), sized to the container's inner box so a
 * `%` size resolves the same number. USER_2: not a document node, so
 * lumilang_dump.c skips it; the dump reaches it through lumilang_node_template(). */
static lv_obj_t *virt_holder(lv_obj_t *o)
{
    lv_obj_t *holder = virt_blank(lv_obj_get_screen(o), lv_obj_get_content_width(o), lv_obj_get_content_height(o));
    lv_obj_add_flag(holder, LV_OBJ_FLAG_HIDDEN | LV_OBJ_FLAG_IGNORE_LAYOUT);
    lv_obj_set_style_pad_all(holder, 0, LV_PART_MAIN);
    lv_obj_set_pos(holder, 0, 0);
    return holder;
}

/* Item 0, built in the holder. The batch closes BEFORE the caller's layout: a
 * style write with refreshing suppressed does not mark the layout dirty. */
static lv_obj_t *virt_template(lumilang_virt_state_t *vt, lv_obj_t *holder)
{
    if (lumiv_len(vt->arr) == 0) return NULL;
    ctx_t c;
    virt_ctx(&c, vt, 0);
    c.template_mode = true;
    batch_begin();
    lv_obj_t *item = build(&c, holder, lumiv_at_scope(vt->doc, vt->tmpl, vt->fs), vt->flow);
    batch_end();
    return item;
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

/* LVGL derives its scroll bound from the children PRESENT, so an invisible child
 * at the true end makes it the whole list's extent. */
static lv_obj_t *virt_sizer(lv_obj_t *o, const lumilang_virt_state_t *vt)
{
    lv_obj_t *sizer = virt_blank(o, 1, 1);
    lv_obj_add_flag(sizer, LV_OBJ_FLAG_IGNORE_LAYOUT);
    int32_t end = vt->total_extent > 0 ? vt->total_extent - 1 : 0;
    if (vt->scroll_x) lv_obj_set_pos(sizer, end, 0);
    else               lv_obj_set_pos(sizer, 0, end);
    return sizer;
}

/* The template's extent along and across the flow, at least a pixel each. */
static void virt_item_size(lv_obj_t *item, bool row, int32_t *main, int32_t *cross)
{
    int32_t w = item ? lv_obj_get_width(item) : 1, h = item ? lv_obj_get_height(item) : 1;
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    *main = row ? w : h;
    *cross = row ? h : w;
}

/* A virtualised row has no size until one copy is laid out, so one is. */
static void virt_measure(lv_obj_t *o, lumilang_virt_state_t *vt)
{
    vt->holder = virt_holder(o);
    lv_obj_t *item = virt_template(vt, vt->holder);
    vt->tmpl_root = item;
    lv_obj_update_layout(vt->holder);

    bool row = vt->flow == FLOW_ROW;
    int32_t item_main, item_cross;
    virt_item_size(item, row, &item_main, &item_cross);
    int32_t gap = lv_obj_get_style_pad_row(o, LV_PART_MAIN);
    vt->gap = gap;
    int32_t content_main = row ? lv_obj_get_content_width(o) : lv_obj_get_content_height(o);

    lv_dir_t dir = lv_obj_get_scroll_dir(o);
    vt->scroll_x = (dir & LV_DIR_HOR) != 0 && !(dir & LV_DIR_VER);
    bool scroll_is_main = row == vt->scroll_x;

    /* Wrapping: as many items per line as the main axis holds, a line per
     * scroll step (lumilang/fixtures/each_paged); else one item per line. */
    bool wraps = vt->wrap && !scroll_is_main;
    vt->items_per_line = wraps ? (content_main + gap) / (item_main + gap) : 1;
    if (vt->items_per_line < 1) vt->items_per_line = 1;
    vt->pitch = (wraps ? item_cross : item_main) + gap;
    if (vt->pitch < 1) vt->pitch = 1;

    vt->pub.items = (int) lumiv_len(vt->arr);
    if (vt->pub.items > vt->max) vt->pub.items = vt->max;
    vt->total_lines = vt->pub.items > 0
        ? (vt->pub.items + vt->items_per_line - 1) / vt->items_per_line : 0;
    vt->viewport = vt->scroll_x ? lv_obj_get_content_width(o) : lv_obj_get_content_height(o);
    if (vt->viewport < 1) vt->viewport = 1;

    virt_extent(vt, scroll_is_main ? item_main : item_cross);
    vt->sizer = virt_sizer(o, vt);
    vt->measured = true;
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

/* Every realised item deleted and the window rebuilt behind a spacer as long
 * as the items not realised before it (#186). Nested inside render_tree()'s
 * batch when a scroll fires from a build; the depth counter stops this
 * batch_end() un-suppressing that one. @req UI-15 */
static void virt_rebuild(lv_obj_t *o, lumilang_virt_state_t *vt, int anchor, int real_first, int real_n)
{
    uint32_t n = lv_obj_get_child_count(o);
    for (uint32_t i = n; i > 0; i--) {
        lv_obj_t *ch = lv_obj_get_child(o, i - 1);
        if (ch != vt->sizer) lv_obj_delete(ch);
    }
    int32_t lead = real_n > 0 ? virt_lead(vt, anchor, real_first) : 0;
    if (lead > 0) {
        /* Flex puts a gap after it, and a wrapping list needs it on a track of its own. */
        int32_t along = lead > vt->gap ? lead - vt->gap : 0;
        int32_t across = vt->wrap ? lv_pct(100) : 1;
        if (vt->scroll_x) virt_blank(o, along, across);
        else              virt_blank(o, across, along);
    }
    batch_begin();
    for (int i = real_first; i < real_first + real_n; i++) virt_build_item(vt, o, i);
    batch_end();
    lv_obj_update_layout(o);
    vt->pub.real_first = real_first;
    vt->pub.real_n = real_n;
}

/* An item outside the window has no LVGL object at all, not a hidden one, so
 * deleting it is what returns its widgets to the pool. Rebuilding also keeps
 * "no state travels" true: a fresh object has no press and no focus. */
static void virt_resync(lv_obj_t *o, lumilang_virt_state_t *vt)
{
    if (!vt->measured) virt_measure(o, vt);

    int32_t px = vt->scroll_x ? lv_obj_get_scroll_x(o) : lv_obj_get_scroll_y(o);
    if (px < 0) px = -px;      /* LVGL's own sign convention; a defensive floor */

    virt_view_t v = { 0 };
    if (vt->pub.items > 0 && vt->total_lines > 0)
        v = vt->pub.paged ? virt_view_pages(vt, px) : virt_view_lines(vt, px);

    int margin = vt->pub.margin;
    int real_first = v.first - margin;
    if (real_first < 0) real_first = 0;
    real_first -= real_first % vt->items_per_line;   /* flex starts the window on a line */
    int real_end = v.first + v.n + margin;
    if (real_end > vt->pub.items) real_end = vt->pub.items;
    int real_n = virt_clamp(vt, v.n, real_end > real_first ? real_end - real_first : 0);

    vt->pub.view_first = v.first;
    vt->pub.view_n = v.n;
    vt->pub.offset = v.offset;
    vt->pub.offset_max = v.offset_max;

    if (real_first == vt->pub.real_first && real_n == vt->pub.real_n) {
        return;                              /* the window did not move */
    }
    virt_rebuild(o, vt, v.first, real_first, real_n);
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

