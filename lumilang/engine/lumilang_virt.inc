#pragma once
/* A container bound to a list realises only what its
 * viewport shows.
 *
 * A PART OF panel/main/lumilang.c, #included by it and never compiled on its own:
 * every symbol here is `static` and stays that way. `#pragma once` and the
 * guard below are what say so - a part reached any other way is a link-time
 * pile of duplicate symbols, and this turns that into one error here. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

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

