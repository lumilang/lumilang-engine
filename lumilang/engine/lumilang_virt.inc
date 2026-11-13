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
static lv_obj_t          *s_virt_objs[LUMILANG_VIRT_MAX];
static lumilang_virt_state_t *s_virt_states[LUMILANG_VIRT_MAX];
static int s_n_virt;

static void virt_free_cb(lv_event_t *e)
{
    free(lv_event_get_user_data(e));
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
/* @cost O(i) per item; i = the item's index, lumiv_at() walking i siblings of the list's array */
static void virt_ctx(ctx_t *c, lumilang_virt_state_t *vt, int i)
{
    *c = (ctx_t) { .doc = vt->doc, .styles = lumiv_of(vt->doc, vt->styles), .scopes = lumis_table_of(vt->doc),
                   .fs = LUMIS_INDEX(vt->at.fs), .state = vt->state, .names = vt->names,
                   .rep = &vt->rep_scratch, .hug_w = vt->at.hug_w, .hug_h = vt->at.hug_h,
                   .depth = vt->at.depth };
    memcpy(c->active, vt->active, sizeof(c->active));
    c->scope = lumiv_at(vt->arr, (unsigned) i);
    c->scope_idx = i;
}

/* `at` built into `parent` as build() first would have, the rest of `c` the caller's. */
/* @cost O(nodes x (cls x keys + pts x count x instr)) per item; nodes = the template's subtree, each built as build() */
static lv_obj_t *later_build(ctx_t *c, const later_t *at, lv_obj_t *parent)
{
    c->depth = at->depth;
    c->hug_w = at->hug_w;
    c->hug_h = at->hug_h;
    c->kids_chain = at->chain;
    lv_obj_t *root = build(c, parent, lumiv_at_scope(c->doc, at->node, at->fs), (flow_t) at->flow);
    look_first_frames(lv_tick_get());   /* @req UI-66: its looks on before the frame that shows it */
    look_stop();
    return root;
}

static later_t later_of(const ctx_t *c, lumiv_t node, flow_t flow)
{
    return (later_t) { .node = node.h, .fs = node.s, .flow = (uint8_t) flow, .depth = c->depth,
                       .hug_w = c->hug_w, .hug_h = c->hug_h, .chain = c->kids_chain };
}

/* `i` is the item's LOGICAL index, never the slot. */
/* @cost O(i + nodes x (cls x keys + pts x count x instr)) per item; as virt_ctx and later_build */
static lv_obj_t *virt_build_item(lumilang_virt_state_t *vt, lv_obj_t *parent, int i)
{
    ctx_t c;
    virt_ctx(&c, vt, i);
    c.keyed = vt->keyed;
    lv_obj_t *root = later_build(&c, &vt->at, parent);
    if (root) mark_item(root, i);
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
/* @cost O(nodes x (cls x keys + pts x count x instr)) per list; item 0 built once, nodes = the template's subtree */
static lv_obj_t *virt_template(lumilang_virt_state_t *vt, lv_obj_t *holder)
{
    if (lumiv_len(vt->arr) == 0) return NULL;
    ctx_t c;
    virt_ctx(&c, vt, 0);
    c.template_mode = true;
    batch_begin();
    lv_obj_t *item = build(&c, holder, lumiv_at_scope(vt->doc, vt->at.node, vt->at.fs), (flow_t) vt->at.flow);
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

/* The template's extent along and across the flow with its margin, as the flow spaces it, at least a pixel each. */
static void virt_item_size(lv_obj_t *item, bool row, int32_t *main, int32_t *cross)
{
    int32_t width = item ? lv_obj_get_width(item) + lv_obj_get_style_margin_left(item, LV_PART_MAIN) + lv_obj_get_style_margin_right(item, LV_PART_MAIN) : 1;
    int32_t height = item ? lv_obj_get_height(item) + lv_obj_get_style_margin_top(item, LV_PART_MAIN) + lv_obj_get_style_margin_bottom(item, LV_PART_MAIN) : 1;
    if (width < 1) width = 1;
    if (height < 1) height = 1;
    *main = row ? width : height;
    *cross = row ? height : width;
}

/* A virtualised row has no size until one copy is laid out, so one is. */
/* @cost O(nodes x (cls x keys + pts x count x instr)) per list; as virt_template, once a list */
static void virt_measure(lv_obj_t *o, lumilang_virt_state_t *vt)
{
    vt->holder = virt_holder(o);
    lv_obj_t *item = virt_template(vt, vt->holder);
    vt->tmpl_root = item;
    lv_obj_update_layout(vt->holder);

    bool row = vt->at.flow == FLOW_ROW;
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
/* @cost O(rows x (i + nodes x (cls x keys + pts x count x instr))) per list; rows = the window (real_n, <= each.limit), as virt_build_item */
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
/* @cost O(rows x (i + nodes x (cls x keys + pts x count x instr))) per scroll; as virt_rebuild, after virt_measure once */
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

/* The lists a scroll moved while focus shows its node, resynced after: a rebuild mid-scroll frees that node. */
static struct { bool held; int count; lv_obj_t *lists[LUMILANG_VIRT_MAX]; } s_held_lists;

/* @cost O(LUMILANG_VIRT_MAX) per scroll event; bounded: 8 slots */
static void virt_scroll_cb(lv_event_t *e)
{
    lv_obj_t *o = lv_event_get_target_obj(e);
    lumilang_virt_state_t *vt = (lumilang_virt_state_t *) lv_event_get_user_data(e);
    if (s_held_lists.held) {
        int at = 0;
        while (at < s_held_lists.count && s_held_lists.lists[at] != o) at++;
        if (at < LUMILANG_VIRT_MAX) {
            s_held_lists.lists[at] = o;
            if (at == s_held_lists.count) s_held_lists.count++;
            return;
        }
    }
    virt_resync(o, vt);
}

/* A virtualised list's state, NULL for any other object: the scroll callback is the tag (see on_tap). */
static lumilang_virt_state_t *virtual_list_state(lv_obj_t *list)
{
    if (!OBJECT_PATH) return NULL;
    return event_user_data(list, virt_scroll_cb);
}

const lumilang_virt_t *lumilang_node_virt(lv_obj_t *obj)
{
    lumilang_virt_state_t *state = virtual_list_state(obj);
    return state ? &state->pub : NULL;
}

lv_obj_t *lumilang_node_template(lv_obj_t *obj)
{
    lumilang_virt_state_t *state = virtual_list_state(obj);
    return state ? state->tmpl_root : NULL;
}

static void list_resync_hold(void) { s_held_lists.held = true; }

/* Innermost first, as the scroll reached them: a list's rebuild deletes the lists inside it, never one outside. */
/* @cost O(LUMILANG_VIRT_MAX) resyncs per focus move; bounded: 8 slots */
static void list_resync_release(void)
{
    if (!OBJECT_PATH) return;
    int count = s_held_lists.count;
    lv_obj_t *lists[LUMILANG_VIRT_MAX];
    memcpy(lists, s_held_lists.lists, sizeof lists);
    s_held_lists.held = false;
    s_held_lists.count = 0;
    for (int slot = 0; slot < count; slot++) virt_resync(lists[slot], virtual_list_state(lists[slot]));
}

/* Whether value text `src` reads its item's fields alone (`.key`), no state key, no clock: a row's own. @req FMT-29 */
/* @cost O(len) per value; len <= 255 */
static bool value_reads_item_only(const char *src, unsigned len)
{
    value_code_t code;
    if (!src || !memchr(src, '{', len) || value_compile(src, len, &code, false) != VALUE_OK) return false;
    bool only = !code.uses_tick;
    for (unsigned k = 0; only && k < code.n_names; k++) only = *value_key(&code, k, NULL) == '.';
    value_free(&code);
    return only;
}

/* Whether a list's template reads nothing but its item: no state key, expression, param, component or bound
 * picture, so a patch that leaves the list's array alone leaves its rows as built. @req DEV-3 */
/* @cost O(nodes) per list; nodes = the template's subtree, walked once in preorder; bounded: a value's text is at most 255 bytes, compiled once */
static bool template_reads_item_only(lumiv_t row)
{
    const luminode_doc_t *doc = row.d;
    if (!luminode_container(luminode_meta(doc, row.h))) return true;   /* a scalar child reads nothing; its size is no subtree's */
    uint16_t end = (uint16_t) (row.h + luminode_at(doc, row.h)->pl);
    for (uint16_t node = row.h; node < end; node = luminode_step(doc, node)) {
        int key = luminode_key(doc, node);
        unsigned length = 0, name_length = 0;
        const char *program = luminode_program_text(doc, node, &length), *name = key == LUMIK__ ? luminode_span(doc, node, &name_length) : NULL;
        if ((program && !value_reads_item_only(program, length)) || key == LUMIK_PARAM || (key == LUMIK__ && (!name_length || name[0] != '.'))
            || (key == LUMIK_TYPE && luminode_vocab(doc, node) == LUMIVV_FREE)
            || (key == LUMIK_SRC && luminode_type(doc, node) == LUMIN_OBJECT)) return false;
    }
    return true;
}

/* `list` as one LUMIP_LIST entry, when its rows read only their item from `items`, an array of the state. */
/* @cost O(nodes) per list; as template_reads_item_only */
static bool list_record(ctx_t *context, lv_obj_t *list, lumiv_t items, lumiv_t row, lumiv_t each)
{
    if (items.d != context->state.d || !template_reads_item_only(row)) return false;
    return lumip_add(context, list, each, LUMIP_LIST, false) != NULL;
}

/* Whether a template holds a `set`, which an unrecorded row would ignore. */
/* @cost O(nodes) per list; nodes = the template's subtree, walked once in preorder */
static bool template_writes(lumiv_t row)
{
    const luminode_doc_t *doc = row.d;
    if (!luminode_container(luminode_meta(doc, row.h))) return false;
    uint16_t end = (uint16_t) (row.h + luminode_at(doc, row.h)->pl);
    for (uint16_t node = row.h; node < end; node = luminode_step(doc, node))
        if (luminode_key(doc, node) == LUMIK_SET) return true;
    return false;
}

/* A list built in place (build_each_in_place()): the array its rows were built from, its row template and how many
 * rows it builds at most. Tagged by list_place_tag. */
typedef struct { lumiv_t items; later_t at; int cap; } list_place_t;
static void list_place_tag(lv_event_t *event) { (void) event; }

/* A list built in place as one LUMIP_LIST entry, its rows then built unrecorded as a virtualised list's are; false when
 * its rows read the state or write it (a `set` is recorded only on the screen's own build). @req UI-15 @req DEV-3 */
/* @cost O(nodes) per list; as template_reads_item_only */
static __attribute__((noinline)) bool list_place_record(ctx_t *context, lv_obj_t *list, lumiv_t items, lumiv_t row, lumiv_t each,
                                                        flow_t flow, int cap)
{
    if (template_writes(row) || !list_record(context, list, items, row, each)) return false;
    list_place_t *place = lumilang_calloc(1, sizeof *place);
    if (!place) return false;   /* counted: the build is refused */
    place->items = items;
    place->at = later_of(context, row, flow);
    place->cap = cap;
    lv_obj_add_event_cb(list, list_place_tag, LV_EVENT_DELETE, place);
    lv_obj_add_event_cb(list, virt_free_cb, LV_EVENT_DELETE, place);
    return true;
}

/* The array `list`'s rows were built from, virtualised or in place; NULL for any other object. */
static lumiv_t *list_items(lv_obj_t *list)
{
    lumilang_virt_state_t *view = virtual_list_state(list);
    if (view) return &view->arr;
    list_place_t *place = event_user_data(list, list_place_tag);
    return place ? &place->items : NULL;
}

/* Whether a patch can keep `list` in place: `array` is an array of `state`; rows it moved are built again (list_restate()). */
static bool list_holds(lv_obj_t *list, lumiv_t array, lumiv_t state)
{
    return list_items(list) && lumiv_is_arr(array) && array.d == state.d;
}

/* A list built in place, its rows built again from its new array as build_each_in_place() built them, unrecorded;
 * `active` the screen classes in force (classes_of()). */
/* @cost O(rows x nodes x (cls x keys + pts x count x instr)) per list; rows <= its cap (each.limit), nodes = the template's, each built as later_build */
static void list_place_rows(lv_obj_t *list, const list_place_t *place, lumiv_t state, const bool active[N_CLASSES])
{
    lumilang_report_t scratch = { 0 };
    ctx_t context = { .doc = s_doc_owned, .scopes = s_scopes_owned, .fs = LUMIS_INDEX(place->at.fs), .state = state,
                      .names = s_names_owned, .rep = &scratch, .keyed = true,
                      .styles = lumiv_get(lumiv_of(s_doc_owned, luminode_root(s_doc_owned)), LUMIK_CLASSES) };
    memcpy(context.active, active, sizeof(context.active));
    lv_obj_clean(list);
    int built = 0;
    batch_begin();
    LUMIV_FOREACH(item, place->items) {
        if (built == place->cap) break;
        context.scope = item;
        context.scope_idx = built++;
        later_build(&context, &place->at, list);
    }
    batch_end();
}

/* `list` reads `array` of the state a patch adopts (the old state is freed next): its rows kept while the array
 * reads the same, else measured and realised again from it where the list stands, as a scroll realises them. */
/* @cost O(rows x nodes x (cls x keys + pts x count x instr)) per list; as list_place_rows and virt_rebuild, after one luminode_same_value over the array; bounded: rows <= the list's cap or window (each.limit, 16 by default), only when its array moved */
static void list_restate(lv_obj_t *list, lumiv_t array, lumiv_t state, const bool active[N_CLASSES], int *moved)
{
    lumilang_virt_state_t *view = virtual_list_state(list);
    lumiv_t *items = list_items(list);
    if (!items) return;
    bool same = luminode_same_value(items->d, items->h, array.d, array.h);
    if (view) view->state = state;
    *items = array;
    if (same) return;
    if (!view) {
        list_place_rows(list, event_user_data(list, list_place_tag), state, active);
        (*moved)++;
        return;
    }
    if (!view->measured) return;
    if (view->holder) lv_obj_delete(view->holder);
    lv_obj_clean(list);   /* rows and sizer: a list sized by its rows measures empty, as a build first lays it out */
    lv_obj_update_layout(list);
    view->holder = view->tmpl_root = view->sizer = NULL;
    view->measured = false;
    view->pub.real_first = view->pub.real_n = -1;
    virt_resync(list, view);
    (*moved)++;
}

/* Whether a gate's entries hold a list: a flip builds it again with no rows realised, a park keeps them reading a freed state. */
/* @cost O(entries) per gate; entries = the gate's own, nested gates' not walked */
static bool gate_has_list(const lumip_entry_t *entries, int count)
{
    for (int at = 0; at < count; at++)
        if (!lumip_gated(&entries[at]) && entries[at].kind == LUMIP_LIST) return true;
    return false;
}

/* After the whole tree has one layout pass, so every virtualised container's
 * own box is a real number, and before any remembered scroll is restored. */
/* @cost O(nodes x (cls x keys + pts x count x instr) + rows x i) per build; nodes = the realised rows' nodes over its lists (<= LUMILANG_VIRT_MAX, 8); bounded: virt_resync()'s rows x template nodes, summed over the lists, is nodes */
static void settle_virt(void)
{
    if (!OBJECT_PATH) return;
    for (int i = 0; i < s_n_virt; i++) {
        virt_resync(s_virt_objs[i], s_virt_states[i]);
    }
}

/* ------------------------------------------------------------------ gates -- */
/* A subtree holding a COND no gate below took is a gate, unless it is the root or sits in a grid, repeat or arc, or in a box
 * its children size where one of them, or of a box above it so sized, can stretch (hosts_gates()). @req UI-15 */
/* hid: build_hidden()'s COND is its first entry, the node built with `runs` animations running */
typedef struct { int at, conds, nodes; uint16_t kids, runs; gate_t *prev; bool swapped, hid; } gate_mark_t;

/* The screen's table (or a gate build's) while the first gate below it records into a block of its own. */
static lumip_entry_t *s_top_fp;
static uint16_t *s_top_scope;
static int s_top_cap;

/* LVGL's animations: a subtree whose build adds one has something that would run on while parked. LumiLang's timers
 * (looks, settling) are one each per screen, never a subtree's. */
/* @cost O(anims) per call; bounded: a screen's running animations */
static uint32_t runs_now(void) { return lv_anim_count_running(); }

/* Whether `m`'s gate, anchored at `a`, may be parked rather than torn down when its `hidden` hides it. */
/* @cost O(anims) per gate; as runs_now */
static uint8_t gate_parks(const gate_mark_t *m, int a, int first)
{
    return m->hid && a == first && (uint16_t) runs_now() == m->runs ? PARK_OK : 0;
}

/* Whether `o` hugs its content on one axis: no size of its own there, nor one a grid cell stretches it to. */
static bool hugs_axis_of(const lv_obj_t *o, bool w)
{
    if ((w ? lv_obj_get_style_width(o, LV_PART_MAIN) : lv_obj_get_style_height(o, LV_PART_MAIN)) != LV_SIZE_CONTENT
        && (w ? lv_obj_get_style_min_width(o, LV_PART_MAIN) : lv_obj_get_style_min_height(o, LV_PART_MAIN)) != LV_SIZE_CONTENT)
        return false;
    const lv_obj_t *p = lv_obj_get_parent(o);
    return !(p && lv_obj_get_style_layout(p, LV_PART_MAIN) == LV_LAYOUT_GRID
             && (w ? lv_obj_get_style_grid_cell_x_align(o, LV_PART_MAIN) : lv_obj_get_style_grid_cell_y_align(o, LV_PART_MAIN)) == LV_GRID_ALIGN_STRETCH);
}

/* Whether a child `k` of a box that hugs the axis `key` names can stretch into it: a `%` or `fill` there, a binding
 * (which may be a percent), or nothing stated on a node that holds others (a container stretches across, and what
 * it holds may). A leaf with no size there hugs its own content. An instance is the root it builds, as the
 * written-out document states it (UI-58). */
/* @cost O(cls) per core child, O(scopes) per instance; cls <= 8, scopes <= 2047 (lumis_find searches linearly) */
static bool stretches_into(ctx_t *c, lumiv_t k, int key)
{
    uint16_t scope = lumiv_vocab(lumiv_get(k, LUMIK_TYPE)) == LUMIVV_FREE ? lumis_find(c->scopes, k.h, LUMIS_INDEX(k.s)) : 0;
    if (scope) k = lumiv_at_scope(c->doc, c->scopes->s[scope].def, scope);
    lumiv_t v = P(c, k, key);
    bool leaf = lumiv_vocab(P(c, k, LUMIK_TYPE)) != LUMIVV_FREE && !lumiv_ok(lumiv_get(k, LUMIK_CHILDREN));
    if (!lumiv_ok(v)) return !leaf;
    if (!lumiv_is_str(v)) return lumiv_is_bound(v);
    unsigned len = 0;
    const char *t = lumiv_span(v, &len);
    return (len && t[len - 1] == '%') || (len == 4 && !memcmp(t, "fill", 4)) || (!leaf && len == 3 && !memcmp(t, "hug", 3));
}

/* stretches_into() of `child`; a repeat of instances is the copies build_copies() unrolls it into (UI-58). */
/* @cost O(copies x kids x scopes) per repeat of instances, as stretches_into otherwise; copies <= 127, scopes <= 2047 */
static bool child_stretches_into(ctx_t *context, lumiv_t child, int key)
{
    uint16_t at = LUMIS_INDEX(child.s);
    uint16_t copy = lumiv_vocab(lumiv_get(child, LUMIK_TYPE)) == LUMIVV_REPEAT ? lumis_copy(context->scopes, child.h, at, 0) : 0;
    if (!copy) return stretches_into(context, child, key);
    for (int32_t index = 0; copy; copy = lumis_copy(context->scopes, child.h, at, ++index)) {
        lumiv_t kids = lumiv_get(child, LUMIK_CHILDREN);
        kids.s = (uint16_t) (copy | (child.s & LUMIS_BARE));
        LUMIV_FOREACH(kid, kids) {
            if (stretches_into(context, kid, key)) return true;
        }
    }
    return false;
}

/* What `o`, built for `node`, is to its children (ctx_t kids_chain): sized by itself, or, when `chain` says so of its
 * parent, by children none of which can stretch on an axis it hugs. LVGL measures a box its children size from them
 * as last laid out, so a stretch would hold it at a size a build would not give it once a gate changed what it holds. */
/* @cost O(children x (cls + scopes)) per box its children size, O(1) otherwise; bounded: a repeat of instances is <= 127 copies */
static bool kids_chain_of(ctx_t *c, const lv_obj_t *o, lumiv_t node, bool chain)
{
    bool hw = hugs_axis_of(o, true), hh = hugs_axis_of(o, false);
    if (!hw && !hh) return true;
    if (!chain) return false;
    LUMIV_FOREACH(k, lumiv_get(node, LUMIK_CHILDREN)) {
        if ((hw && child_stretches_into(c, k, LUMIK_WIDTH)) || (hh && child_stretches_into(c, k, LUMIK_HEIGHT))) return false;
    }
    return true;
}

/* Whether a gate may come and go among the children of `o`, laid out with `flow`: a row, a column or a box, sized by
 * itself, or by its children when they and those of every box above it up to one sized by itself cannot stretch (it
 * is then laid out again around the change, as around a label whose text changed); a grid places each child by its
 * index, so a cell is not one. @req UI-15 */
static bool hosts_gates(const ctx_t *c, const lv_obj_t *o, flow_t flow)
{
    return (flow == FLOW_NONE || flow == FLOW_ROW || flow == FLOW_COL) && (c->kids_chain || (!hugs_axis_of(o, true) && !hugs_axis_of(o, false)));
}

static __attribute__((noinline)) bool gate_open(const ctx_t *c, lv_obj_t *parent, flow_t pflow, gate_mark_t *m)
{
    if (!c->record || s_lumip_unpatchable || c->in_repeat || !c->depth || !hosts_gates(c, parent, pflow)) return false;
    *m = (gate_mark_t) { s_n_fp, s_n_cond, c->rep->nodes, (uint16_t) lv_obj_get_child_count(parent), 0, NULL, false, false };
    return true;
}

static gate_mark_t *s_mark;   /* build()'s for the node build_node() is building */

/* Whether a child under `node` has a `hidden` or a `class` that can be a condition: one its CONDs may come from. */
/* @cost O(nodes) per gate; nodes = the node's subtree, each child once */
static bool conds_below(lumiv_t node)
{
    LUMIV_FOREACH(k, lumiv_get(node, LUMIK_CHILDREN)) {
        lumiv_t cls = lumiv_get(k, LUMIK_CLASS);
        if (lumiv_is_bound(lumiv_get(k, LUMIK_HIDDEN)) || (lumiv_ok(cls) && !lumiv_is_str(cls)) || conds_below(k)) return true;
    }
    return false;
}

/* A node that recorded a COND of its own, or that is `flat` (its children's CONDs are its own) with a condition below,
 * records its children into a gate block, so a gate's entries are never held twice; one that ends no gate hands them back. */
static bool gate_flat(const ctx_t *c, const lv_obj_t *o, flow_t flow)
{
    return flow != FLOW_SHAPES && !hosts_gates(c, o, flow);
}

/* `c->kids_chain` already says what `o` is to its children. */
/* @cost O(entries + nodes) per gate; entries <= LUMILANG_FAST_ENTRIES (256), nodes = conds_below()'s walk of the node's subtree */
static __attribute__((noinline)) void gate_swap(const ctx_t *c, lumiv_t node, const lv_obj_t *o, flow_t flow)
{
    gate_mark_t *m = s_mark;
    if (!m || m->swapped || s_lumip_unpatchable || (s_n_cond == m->conds && !(gate_flat(c, o, flow) && conds_below(node)))) return;
    int own = s_n_fp - m->at, cap = own + GATE_GROW;
    gate_t *g = lumilang_malloc(sizeof *g + (size_t) cap * (sizeof *g->e + sizeof *s_lumip_scope));
    if (!g) return;   /* counted: the build is refused */
    uint16_t *sc = (uint16_t *) (g->e + cap);
    if (own) memcpy(g->e, s_fp + m->at, (size_t) own * sizeof *g->e);
    for (int i = 0; i < cap; i++) sc[i] = s_lumip_scope && i < own ? s_lumip_scope[m->at + i] : 0;
    if (!s_rec) {
        s_top_fp = s_fp;
        s_top_scope = s_lumip_scope;
        s_top_cap = s_cap_fp;
    }
    g->n = (uint16_t) cap;
    m->prev = s_rec;   /* now, not at gate_open(): the node's own entries may have moved the block since */
    m->swapped = true;
    s_rec = g;
    s_fp = g->e;
    s_lumip_scope = sc;
    s_n_fp = own;
    s_cap_fp = cap;
}

/* The table recording goes back to once `m`'s block is closed: its parent gate's block, else the top one. */
static gate_t *gate_unswap(const gate_mark_t *m, int *n)
{
    gate_t *g = s_rec;
    *n = s_n_fp;
    s_rec = m->prev;
    s_fp = s_rec ? s_rec->e : s_top_fp;
    s_cap_fp = s_rec ? s_rec->n : s_top_cap;
    s_lumip_scope = s_rec ? (uint16_t *) (s_rec->e + s_cap_fp) : s_top_scope;
    s_n_fp = m->at;
    return g;
}

/* A block that is no gate: its `n` entries appended to the table recording resumed in, as if never apart. */
/* @cost O(entries) per gate; entries <= LUMILANG_FAST_ENTRIES (256), the grow loop adding LUMILANG_FAST_GROW a pass */
static void gate_hand_back(gate_t *g, int n)
{
    uint16_t *sc = (uint16_t *) (g->e + g->n);
    bool scoped = false;
    for (int i = 0; i < n; i++) scoped |= sc[i] != 0;
    if (!n) {
        free(g);
        return;
    }
    while (s_n_fp + n > s_cap_fp && lumip_grow()) {}
    if (s_n_fp + n > s_cap_fp || (scoped && !lumip_scoped())) {
        lumip_drop(g->e, n);
        lumip_stop_recording();   /* no room: the document rebuilds, as a full table does */
    } else {
        memcpy(s_fp + s_n_fp, g->e, (size_t) n * sizeof *g->e);
        if (s_lumip_scope) memcpy(s_lumip_scope + s_n_fp, sc, (size_t) n * sizeof *sc);
        s_n_fp += n;
    }
    free(g);
}

/* `g`'s own `n` entries, the anchor `a` taken out, the scopes kept beside them only when one is set, no slack. */
/* @cost O(entries) per gate; entries <= LUMILANG_FAST_ENTRIES (256) */
static gate_t *gate_fit(gate_t *g, int n, int a, lumip_entry_t *anchor, uint16_t *anchor_scope)
{
    uint16_t *sc = (uint16_t *) (g->e + g->n);
    *anchor = g->e[a];
    *anchor_scope = sc[a];
    memmove(g->e + a, g->e + a + 1, (size_t) (n - a - 1) * sizeof *g->e);
    memmove(sc + a, sc + a + 1, (size_t) (n - a - 1) * sizeof *sc);
    n--;
    bool scoped = false;
    for (int i = 0; i < n; i++) scoped |= sc[i] != 0;
    if (scoped) memmove(g->e + n, sc, (size_t) n * sizeof *sc);
    gate_t *t = lumilang_trim(g, sizeof *g + (size_t) n * sizeof *g->e + (scoped ? (size_t) n * sizeof *sc : 0));
    if (t) g = t;
    g->n = (uint16_t) n;
    g->bits = scoped ? GATE_SCOPED : 0;
    return g;
}

/* Gates in `t` built into `parent`: the siblings before one, as entries precede it. */
/* @cost O(entries) per gate; entries = the table's, <= LUMILANG_FAST_ENTRIES (256) */
static uint32_t gate_built_before(const lumip_entry_t *t, int n, const lv_obj_t *parent)
{
    uint32_t k = 0;
    for (const lumip_entry_t *e = t; e < t + n; e++) k += lumip_gated(e) && (e->gate->bits & GATE_UP) && gate_parent(e->gate) == parent;
    return k;
}

/* The entries [`from`, `to`) of the table but `skip`, into `e` and (when there are scopes) after it. */
/* @cost O(entries) per gate; entries <= LUMILANG_FAST_ENTRIES (256) */
static void gate_take(lumip_entry_t *e, uint16_t *scope, int from, int to, int skip)
{
    for (int i = from, k = 0; i < to; i++) {
        if (i == skip) continue;
        if (scope) scope[k] = s_lumip_scope[i];
        e[k++] = s_fp[i];
    }
}

/* @cost O(entries) per gate; as gate_built_before */
static void gate_head(const ctx_t *c, const gate_mark_t *m, gate_t *g, lv_obj_t *parent, lumiv_t node, flow_t pflow, lv_obj_t *o)
{
    g->obj = o ? o : parent;
    g->node = node.h;
    g->fs = node.s;
    g->base = (uint16_t) (m->kids - gate_built_before(s_fp, m->at, parent));
    g->nodes = (uint16_t) (c->rep->nodes - m->nodes);
    g->route_gap = (int16_t) c->route_gap;
    g->depth = c->depth;
    g->bits |= (uint8_t) (pflow | (c->hug_w ? GATE_HUG_W : 0) | (c->hug_h ? GATE_HUG_H : 0) | (c->in_drag ? GATE_DRAG : 0) | (o ? GATE_UP : 0)
                         | (c->kids_chain ? GATE_CHAIN : 0));
}

static void gate_anchor(const gate_mark_t *m, gate_t *g, lumip_entry_t anchor, uint16_t anchor_scope)
{
#ifdef LUMILANG_PATCH_WHY
    g->park |= anchor.obj ? 0 : PARK_HID;   /* a `hidden` records no widget */
#endif
    anchor.gate = g;
    anchor.flags |= LUMIP_GATED;
    s_fp[m->at] = anchor;
    if (s_lumip_scope) s_lumip_scope[m->at] = anchor_scope;
    s_n_fp = m->at + 1;
    s_n_cond = m->conds;
}

/* After build() of `node`: what it recorded becomes a gate when a COND no gate below took is among it. */
/* @cost O(entries) per gate; entries = the gate's own, <= LUMILANG_FAST_ENTRIES (256), the rest as gate_fit */
static void gate_close_swapped(const ctx_t *c, const gate_mark_t *m, lv_obj_t *parent, lumiv_t node, flow_t pflow, lv_obj_t *o)
{
    int n, a = 0;
    gate_t *g = gate_unswap(m, &n);
    if (s_lumip_unpatchable) {   /* a refused recording keeps nothing */
        lumip_drop(g->e, n);
        free(g);
        s_n_cond = m->conds;
        return;
    }
    if (s_n_cond == m->conds) {   /* no gate: its entries back where they would have been */
        gate_hand_back(g, n);
        return;
    }
    if (gate_has_list(g->e, n)) {
        lumip_drop(g->e, n);
        free(g);
        s_n_cond = m->conds;
        lumip_stop_recording();
        return;
    }
    while (g->e[a].kind != LUMIP_COND || lumip_gated(&g->e[a])) a++;   /* the anchor: a COND no gate below took */
    bool scoped = ((uint16_t *) (g->e + g->n))[a] != 0;
    if ((s_n_fp == s_cap_fp && !lumip_grow()) || (scoped && !lumip_scoped())) {   /* no slot for the anchor, or its scope */
        lumip_drop(g->e, n);
        free(g);
        lumip_stop_recording();
        return;
    }
    lumip_entry_t anchor;
    uint16_t anchor_scope;
    g = gate_fit(g, n, a, &anchor, &anchor_scope);
    gate_head(c, m, g, parent, node, pflow, o);
    g->park = gate_parks(m, a, 0);
    gate_anchor(m, g, anchor, anchor_scope);
}

/* @cost O(entries) per gate; entries = the gate's own, <= LUMILANG_FAST_ENTRIES (256), the anchor searched once */
static __attribute__((noinline)) void gate_close(const ctx_t *c, const gate_mark_t *m, lv_obj_t *parent, lumiv_t node, flow_t pflow, lv_obj_t *o)
{
    if (m->swapped) {
        gate_close_swapped(c, m, parent, node, pflow, o);
        return;
    }
    if (s_n_cond == m->conds || s_lumip_unpatchable) return;
    if (gate_has_list(s_fp + m->at, s_n_fp - m->at)) {
        lumip_stop_recording();
        return;
    }
    int a = m->at;
    while (s_fp[a].kind != LUMIP_COND || lumip_gated(&s_fp[a])) a++;   /* the anchor: a COND no gate below took */
    int n = s_n_fp - m->at - 1;
    size_t scope = s_lumip_scope ? (size_t) n * sizeof *s_lumip_scope : 0;
    gate_t *g = lumilang_malloc(sizeof *g + (size_t) n * sizeof *g->e + scope);
    if (!g) return;   /* counted: the build is refused */
    *g = (gate_t) { .n = (uint16_t) n, .bits = scope ? GATE_SCOPED : 0 };
    gate_head(c, m, g, parent, node, pflow, o);
    g->park = gate_parks(m, a, m->at);
    lumip_entry_t anchor = s_fp[a];
    uint16_t anchor_scope = s_lumip_scope ? s_lumip_scope[a] : 0;
    gate_take(g->e, gate_scope(g), m->at, s_n_fp, a);
    gate_anchor(m, g, anchor, anchor_scope);
}
