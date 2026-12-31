/* POC, not for merge. The record path, building: a node's bounds, sizes and spacing read into one record,
 * and a subtree's records added to the entered tree, which grows as they come; a build a limit turns back is counted
 * by name (tree_reason_once()). Included by lumilang_tree.inc. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* ----------------------------------------------------------------------------------------------------- building -- */

/* An image with no stated size takes its first picture's, IMAGE_SIDE with none: fixed at the build, so a picture that
 * arrives moves no sibling (size_default()). Its picture and tint are the bound table's (lumilang_tree_values_bound.inc). */
static void tree_image(tree_node_t *r)
{
    const lv_image_dsc_t *picture = tree_picture_of(r);
    if (r->w_spec == TS_HUG) r->w_spec = (int16_t) LUMILANG_PX(picture ? PIC_SIDE(picture, w) : IMAGE_SIDE);
    if (r->h_spec == TS_HUG) r->h_spec = (int16_t) LUMILANG_PX(picture ? PIC_SIDE(picture, h) : IMAGE_SIDE);
}

/* Whether an image's picture lies in its box at its own size wherever the layout puts it: no picture yet, a fit of
 * none, or a fixed box of the picture's size that no grid stretches over its cell (an axis of `size` stating none,
 * tree_cell_read()); without LUMILANG_IMAGE_TRANSFORM any other is refused. @req UI-208 */
static bool tree_image_unscaled(ctx_t *c, const tree_node_t *r, lumiv_t node, const lumiv_t size[2])
{
    const lv_image_dsc_t *picture = tree_picture_of(r);
    if (!picture || image_fit_of(P(c, node, LUMIK_FIT)) == LV_IMAGE_ALIGN_CENTER) return true;
    int32_t width = picture->header.w, height = picture->header.h;
    bool cell = r->parent != TREE_NONE && tree_grid(&s_tree.n[r->parent]);
    return r->w_spec == width && r->h_spec == height && !(r->bound & 3u) && !record_get_grow(r)   /* rows 0 and 1: a bound size */
           && record_get_min_width(r) <= width && record_get_min_height(r) <= height
           && record_get_max_width(r) >= width && record_get_max_height(r) >= height
           && !(cell && (grid_cell_align(size[0], ALIGN_START) == ALIGN_STRETCH || grid_cell_align(size[1], ALIGN_START) == ALIGN_STRETCH));
}

/* `min_*` and `max_*`: a floor and a ceiling on a worked-out size. */
static void tree_bounds(ctx_t *c, tree_node_t *r, lumiv_t node)
{
    record_set_min_width(r, tree_size_spec(P(c, node, LUMIK_MIN_WIDTH), 0));
    record_set_min_height(r, tree_size_spec(P(c, node, LUMIK_MIN_HEIGHT), 0));
    record_set_max_width(r, tree_size_spec(P(c, node, LUMIK_MAX_WIDTH), INT16_MAX));
    record_set_max_height(r, tree_size_spec(P(c, node, LUMIK_MAX_HEIGHT), INT16_MAX));
}

/* `grow` as a flex weight along the parent's flow; `fill` along it is a weight of 1, as is a spacer's. */
static void tree_grow(ctx_t *c, tree_node_t *r, lumiv_t node, int pkind)
{
    lumiv_t grow = P(c, node, LUMIK_GROW);
    int16_t *along = pkind == TK_ROW ? &r->w_spec : &r->h_spec;
    bool fills = *along == TS_FILL;
    int32_t weight = fills;
    if (lumiv_ok(grow)) {   /* only a stated grow can take a fill's weight away */
        weight = lumiv_int(grow, 0);
        if (fills && !weight && r->kind != TK_SPACER && (pkind == TK_ROW || pkind == TK_COL)) *along = TS_HUG;   /* `grow: 0` on a fill: it hugs */
    }
    record_set_grow(r, (uint8_t) tree_clamp(0, weight, 255));
    if (r->kind == TK_SPACER && fills) record_set_grow(r, 1);
}

/* Its sizes as stated, else the defaults: a container stretches across its parent's flow, the rest hugs (a root too,
 * as apply_size() leaves LV_SIZE_CONTENT where none is stated), a spacer fills along it, a slider is 14 px high;
 * `min_*`/`max_*` bound a worked-out size; `grow` is a flex weight, `fill` along the flow is a weight of 1; `wrap`
 * breaks a row or col into tracks. `size` gets the stated `width` and `height`, read once for the readers after it. */
static void tree_sizes(ctx_t *c, tree_node_t *r, lumiv_t node, int pkind, lumiv_t size[2])
{
    bool box = r->kind <= TK_COL || r->kind == TK_BUTTON;   /* a container stretches across the flow (apply_size()'s cross_default), a button too */
    int16_t cross = box ? TS_FILL : TS_HUG;
    size[0] = P(c, node, LUMIK_WIDTH);
    size[1] = P(c, node, LUMIK_HEIGHT);
    r->w_spec = tree_size_spec(size[0], pkind == TK_COL ? cross : TS_HUG);
    r->h_spec = tree_size_spec(size[1], pkind == TK_ROW ? cross : TS_HUG);
    if (r->kind == TK_SPACER) {   /* spacer_defaults(): 1 px where no size is stated, growing along the flow */
        if (!lumiv_ok(size[0])) r->w_spec = pkind == TK_ROW ? TS_FILL : (int16_t) LUMILANG_PX(1);
        if (!lumiv_ok(size[1])) r->h_spec = pkind == TK_COL ? TS_FILL : (int16_t) LUMILANG_PX(1);
    }
    if (r->kind == TK_SLIDER && r->h_spec == TS_HUG) r->h_spec = (int16_t) LUMILANG_PX(14);
    tree_kind_sizes(r, size, pkind);   /* kinds: a group's and a bar's default sizes */
    tree_bounds(c, r, node);
    tree_grow(c, r, node, pkind);
    if (r->kind <= TK_COL && r->kind != TK_BOX && lumiv_is_true(P(c, node, LUMIK_WRAP))) r->flags |= TF_WRAP;
}

/* A scroller that states `overscroll: bounce` (tree_bounces()), or `on.pull`, which bounces too (tree_pulls()). @req UI-198 @req UI-207 */
#if LUMILANG_OVERSCROLL
/* @cost O(classes) per node; as tree_length; bounded: tree_action_fires() reads one action, at most 16 keys */
static void tree_overscroll_read(ctx_t *context, tree_node_t *record, lumiv_t node)
{
    if (!(record->flags & (TF_SCROLL_X | TF_SCROLL_Y))) return;
    lumiv_t overscroll = P(context, node, LUMIK_OVERSCROLL);
    if (tree_action_fires(lumiv_get(P(context, node, LUMIK_ON), LUMIK_PULL))) record->justify |= TREE_PULL | TREE_OVERSCROLL;
    else if (lumiv_is_str(overscroll) && lumiv_vocab(overscroll) == LUMIVV_BOUNCE) record->justify |= TREE_OVERSCROLL;
}
#else
#define tree_overscroll_read(context, record, node) ((void) 0)
#endif

/* Padding, gap, placement, and a scroller's 2.5 mm scrollbar lane added to its padding (apply_scroll()): a box, row,
 * col, uncaptioned button or, from a class, shapes group scrolls. */
/* @cost O(classes) per node; as tree_length */
static void tree_spacing(ctx_t *c, tree_node_t *r, lumiv_t node)
{
    int32_t inset = r->kind == TK_INPUT ? mm_milli_px(1500) : 0;   /* controls: a field's 1.5 mm */
    record_set_padding(r, tree_length(c, node, LUMIK_PADDING, inset));
    record_set_gap(r, tree_length(c, node, LUMIK_GAP, s_tree.theme_gap));
    record_set_justify(r, tree_place(P(c, node, LUMIK_JUSTIFY), ALIGN_START));
    record_set_align(r, tree_place(P(c, node, LUMIK_ALIGN), 0xFF));   /* 0xFF: unstated, items centre in a track at the start */
    lumiv_t scroll = P(c, node, LUMIK_SCROLL);
    if (!lumiv_is_str(scroll) || (r->kind > TK_COL && r->kind != TK_BUTTON && r->kind != TK_SHAPES)) return;
    if (r->kind == TK_SHAPES && lumiv_ok(patched_node(c, node, LUMIK_SCROLL))) return;   /* a group reads it from a class only (kind-keys.json) */
    if (r->kind == TK_BUTTON && lumiv_ok(P(c, node, LUMIK_TEXT))) return;   /* its slot holds the caption: no scroll */
    int voc = lumiv_vocab(scroll);
    if (!LUMILANG_SCROLL && (voc == LUMIVV_X || voc == LUMIVV_Y || voc == LUMIVV_BOTH)) r->flags |= TF_SCROLL_LEFT_OUT;   /* the part is left out @req UI-208 */
    if (voc == LUMIVV_X || voc == LUMIVV_BOTH) {   /* its slot starts across */
        r->flags |= TF_SCROLL_X;
        r->justify |= TREE_SLOT_ACROSS;
    }
    if (voc == LUMIVV_Y || voc == LUMIVV_BOTH) r->flags |= TF_SCROLL_Y;
    if (r->flags & (TF_SCROLL_X | TF_SCROLL_Y)) s_scroll_lane = (int16_t) (mm_milli_px(1500) + mm_milli_px(1000));
    tree_overscroll_read(c, r, node);
}

/* What a kind reads beyond its box: a text, an icon, a bound value, a tap's or a hold's `set`, its states, its looks;
 * its `hidden` is read before this (tree_add, tree_patch_one). False: its picture or a bound size refused the build. */
/* @cost O(classes x items x keys + looks x entries x tracks x node_sets) per node; as tlook_collect and tree_states */
static bool tree_kind_read(ctx_t *c, tree_node_t *r, lumiv_t node, const lumiv_t size[2])
{
    if (!tree_bound_build(c, r, node, size)) return false;   /* values: the keys a state change reads again */
    if (r->kind == TK_IMAGE) tree_image(r);
    if (s_tree_trial) return true;
    if (!LUMILANG_IMAGE_TRANSFORM && r->kind == TK_IMAGE && !tree_image_unscaled(c, r, node, size))
        return tree_reason_once("part", "image-transform"), false;   /* the part is left out @req UI-208 */
    if (r->kind == TK_LABEL || tree_captioned(r->kind)) tree_text(c, r, node, NULL);
    lumiv_t on = P(c, node, LUMIK_ON);
    if (tree_action_fires(lumiv_get(on, LUMIK_TAP))) r->flags |= TF_TAP;     /* values: a `set` to write or a verb to report */
    if (tree_action_fires(lumiv_get(on, LUMIK_HOLD))) r->flags |= TF_HOLD;
    tree_input_read(c, r, node);
    if (!LUMILANG_DRAG && lumiv_ok(P(c, node, LUMIK_DRAG))) return tree_reason_once("part", "drag"), false;   /* the part is left out @req UI-208 */
    if (!LUMILANG_DRAG && (r->kind == TK_SLIDER || r->kind == TK_ARC) && lumiv_ok(P(c, node, LUMIK_BIND))) return tree_reason_once("part", "drag"), false;   /* a finger moves a bound control through it */
#if LUMILANG_DRAG && !DRAG_PARTS_KEPT
    if (!LUMILANG_DRAG_POLAR && r->kind == TK_ARC && lumiv_ok(P(c, node, LUMIK_BIND))) return tree_reason_once("part", "drag-polar"), false;   /* a bound arc turns by angle */
    lumiv_t drag = P(c, node, LUMIK_DRAG);
    const char *left_out = drag_part_left_out(node, drag);
    if (left_out) return tree_reason_once("part", left_out), false;
#endif
    tree_states(c, r, node, false);
    tlook_collect(c, r, node);
    if (r->kind == TK_INPUT) return tree_field_build(c, (uint16_t) (r - s_tree.n), node);   /* controls: a field's block, its look */
    return r->kind != TK_TOGGLE || tree_toggle_build(c, (uint16_t) (r - s_tree.n), node);   /* controls: its block, its state */
}

/* Room for one more record: doubled as it fills, so a build holds at most twice its records; by a quarter while a
 * first show adds to an array the build fitted. False: no memory, the records as they were. */
static bool tree_record_room(void)
{
    if (s_tree.count < s_tree.cap) return true;
    uint32_t room = LV_MIN(s_tree_showing ? s_tree.cap + LV_MAX(s_tree.cap / 4u, 8u) : s_tree.cap * 2u, TREE_MAX);
    tree_node_t *more = lumilang_realloc(s_tree.n, sizeof(tree_node_t) * room);
    if (!more) return false;
    s_tree.n = more;
    s_tree.cap = (uint16_t) room;
    return true;
}

/* A placeholder's record, as build_placeholder() makes its object: LVGL's default card of 24 px filled `danger`, with
 * the theme card's radius and border (s_box keeps both); no key of its node is read. Its warning and the
 * report's count are filed when it is built to be shown, as the object's are. False: no room for the block its border
 * is kept in. */
static bool tree_placeholder_read(ctx_t *c, tree_node_t *r, lumiv_t node)
{
    r->w_spec = r->h_spec = (int16_t) LUMILANG_PX(24);
    record_set_max_width(r, INT16_MAX);
    record_set_max_height(r, INT16_MAX);
    record_set_justify(r, ALIGN_START);
    record_set_align(r, 0xFF);
    record_set_background(r, token_by_id(LUMIVV_DANGER));
    record_set_background_opacity(r, LV_OPA_COVER);
    record_set_radius(r, s_box.card_radius);
    bool cell = r->parent != TREE_NONE && tree_grid(&s_tree.n[r->parent]);
    uint8_t place = cell ? tree_lay(&s_tree.n[r->parent])->place : 0;   /* read ahead of the blocks moving */
    record_set_border(r, s_box.card_border);
    if (cell) {
        tree_lay_t *lay = tree_lay_make(r);
        if (!lay) return false;
        lay->cell = (uint8_t) (1 | (place & 3) << 4 | (place >> 2) << 6);   /* DEC-265 1: its own cell, the card that states its size placed in it (SPEC section 3, Grid) */
    }
    if (s_tree_trial) return true;
    unsigned length = 0;
    const char *name = lumiv_span(P(c, node, LUMIK_TYPE), &length);
    placeholder_filed(c, name, length);
    return true;
}

/* Record `at`'s node read into it, all but its `hidden` and its children: its sizes, spacing and paint, what its
 * kind reads and keeps beside it, its copy, clip and shadow, its place. False: the document has what this POC does
 * not draw, or a limit turned the read back. */
/* @cost O(classes x items x keys + shapes x (pts x count x instr + ptx x len) + binds x (texts + instr)) per node; as tree_kind_read and tree_kind_build */
static bool tree_read(ctx_t *c, uint16_t at, lumiv_t node, int pkind)
{
    tree_node_t *r = &s_tree.n[at];
    if (s_reach_hook && !s_tree_trial && !(r->flags & TF_HIDDEN)) reach(node);   /* a split document's screen reached (lumilazy.h) */
    record_set_color(r, r->parent == TREE_NONE ? s_tree.color : tree_color_down(&s_tree.n[r->parent]));
    if (record_get_press_kind(r) & TREE_PLACEHOLDER) return tree_placeholder_read(c, r, node);
    lumiv_t size[2];
    tree_sizes(c, r, node, pkind, size);
    tree_spacing(c, r, node);
    if (r->flags & TF_SCROLL_LEFT_OUT) return tree_reason_once("part", "scroll"), false;
    if (s_tree_trial) tree_font_read(c, r, node);
    else {
        tree_paint(c, r, node);
        tree_picks_read(c, r, node);
    }
    if (!tree_kind_read(c, r, node, size)) return false;
    if (!tree_kind_build(c, at, node)) return false;   /* kinds: a group hosted, a bar's or a slider's value and range */
    arc_look_rebase(&s_tree.n[at], false);   /* looks: an arc's strokes exist only now */
    if (!s_tree_trial && !tree_compose_read(c, at, node)) return false;   /* compose: `cache`, a surface in the cache's store; `clip` */
    bool read = tree_layout_read(c, &s_tree.n[at], node, pkind, size);
    if (s_param_read) s_tree.n[at].bound |= TREE_READS_PARAM;
    return read;
}

/* Whether every record from `first` on has been read: none is a part hidden as the build came to it. */
/* @cost O(nodes) per run; nodes = the records of one row of a list */
static bool tree_run_built(uint16_t first)
{
    for (uint16_t at = first; at < s_tree.count; at++)
        if (!tree_built(&s_tree.n[at])) return false;
    return true;
}

/* The rows a list's array asks: its items, held to the list's room (each_room()); -1 for a record that is no list, or
 * not read yet. */
/* @cost O(keys) per patch of a list; as bound */
static int tree_rows_listed(ctx_t *context, const tree_node_t *record, lumiv_t node)
{
    lumiv_t each = record->kind <= TK_COL && tree_built(record) ? lumiv_get_out(node, LUMIK_EACH) : lumiv_none();
    if (!lumiv_is_obj(each)) return -1;
    lumiv_t items = bound(context, each);
    int listed = lumiv_is_arr(items) ? (int) lumiv_len(items) : 0;
    return LV_MIN(listed, each_room(each, lumiv_is_true(P(context, node, LUMIK_WRAP))));
}

/* Record `at` as a list realised as it scrolls: its items held to `limit` (named as each_list() names them), its slots
 * the window's most (virt_window()), a wrapping list's every item (virt_clamp() keeps its window whole); 0 for an empty
 * one. -1, named: a ninth list on one tree, one in a hidden part, or no memory for its window. */
/* @cost O(reasons x len) per list; as tree_reason_once; one realloc of the tree's windows a list */
static int tree_virt_add(ctx_t *c, uint16_t at, lumiv_t each, int listed, bool wrap)
{
    bool paged;
    int margin, max = each_params(each, &paged, &margin);
    bool full = s_tree.virt_count >= LUMILANG_VIRT_MAX;
    if (full || s_tree_tried.record || s_tree_showing) {   /* a part hidden at the build is tried and dropped, then read anew at its first show */
        tree_reason_once("key", full ? "each=lists" : "each=hidden");
        return -1;
    }
    tree_virt_t *v = lumilang_realloc(s_tree.virt, sizeof *v * (s_tree.virt_count + 1u));
    if (!v) {
        tree_refused("memory");
        return -1;
    }
    s_tree.virt = v;
    v += s_tree.virt_count++;
    if (listed > max) {
        c->rep->truncated += listed - max;
        LUMILOG(W, 225, "each: %d item(s) past limit %d were dropped", listed - max, max);
    }
    int items = LV_MIN(listed, max);
    *v = (tree_virt_t) { .record = at, .slots = (uint16_t) (wrap ? items : LV_MIN(items, virt_window(margin))),
                         .wrap = wrap, .ipl = 1, .pub = { .paged = paged, .items = items, .margin = margin } };
    return v->slots;
}

/* How many rows record `at`'s list of `listed` items builds: a list that scrolls along them its window's slots
 * (tree_virt_add()), any other its room (each_in_place_count() counts and names the rest); -1, named: none can be. */
/* @cost O(reasons x len) per list; as tree_virt_add and each_in_place_count */
static int tree_rows_count(ctx_t *c, uint16_t at, lumiv_t node, lumiv_t each, int listed)
{
    if (tree_list_scrolls(c, node, s_tree.n[at].kind)) return tree_virt_add(c, at, each, listed, tree_scrolls_across(&s_tree.n[at]));
    return each_in_place_count(c, node, listed, each_room(each, lumiv_is_true(P(c, node, LUMIK_WRAP))));   /* the room is the limit at most: one count and one line for both of the objects' */
}

/* An `each` built in place (build_each_in_place()): record `at`'s one template child once per item of its array from
 * item `from`, at most the list's room (each_in_place_count() counts and names the rest), each row read in its item's
 * scope and its run of records noted; a list realised as it scrolls builds its window's slots (tree_virt_add()). False,
 * by name: the list is in a row or a repeat instance, has not the one template, or a row holds a repeat or a part
 * hidden at the build, or refused it. */
/* @cost O(rows x count x nodes x classes x items x keys) per list; rows <= LUMILANG_EACH_ITEMS and the heap's room, as tree_add_child for each row */
static bool tree_add_rows(ctx_t *context, uint16_t at, lumiv_t node, lumiv_t each, int from, uint16_t *last)
{
    if (!LUMILANG_LISTS) return tree_reason_once("part", "lists"), false;   /* the part is left out @req UI-208 */
    lumiv_t kids = P(context, node, LUMIK_CHILDREN), items = bound(context, each);
    if (context->scope.d || context->in_repeat || !lumiv_is_arr(kids) || lumiv_len(kids) != 1) {
        tree_reason_once("key", "each=nested");
        return false;
    }
    s_tree.n[at].flags |= TF_DYN;
    s_tree.n[at].bound |= TREE_LIST;
    if (!lumiv_is_arr(items)) return true;   /* no items: an empty list; with no array the objects keep no window either, and a patch that brings one reads its rows in (tree_rows_fit()) */
    int count = tree_rows_count(context, at, node, each, (int) lumiv_len(items));
    if (count < from) return false;
    bool added = true;
    int built = from;
    for (lumiv_t item = lumiv_at(items, (unsigned) from); lumiv_ok(item); item = lumiv_next(item)) {
        if (built == count || !added) break;
        uint16_t first = s_tree.count, frames = s_tree_shapes.frames;
        context->scope = item;
        context->scope_idx = built;
        added = tree_add_child(context, lumiv_at(kids, 0), at, s_tree.n[at].kind, last);
        if (added && (s_tree_shapes.frames != frames || !tree_run_built(first) || !tree_row_note(first, s_tree.count, built))) {
            tree_reason_once("key", "each=nested");
            added = false;
        }
        built++;
    }
    context->scope = lumiv_none();
    context->scope_idx = 0;
    return added;
}

/* Record `at`'s list in place, whose array grew: the build's rows for the items past its last (SPEC section 6, Lists:
 * a length change is a state update). */
/* @cost O(children + rows x count x nodes x classes x items x keys) per list; as tree_add_rows */
static bool tree_rows_more(ctx_t *context, uint16_t at, lumiv_t node)
{
    int rows = 0;
    uint16_t last = TREE_NONE;
    for (uint16_t row = s_tree.n[at].first; row != TREE_NONE; row = s_tree.n[row].next, rows++) last = row;
    return tree_add_rows(context, at, node, lumiv_get_out(node, LUMIK_EACH), rows, &last);
}

/* Record `at`'s children added as records, depth first, at the records' end. False: one refused the build. */
/* @cost O(nodes x classes x items x keys) per record; nodes = its subtree, as tree_add_child and tree_add_rows; bounded: tree_add_child recurses into tree_add once per record, which the nodes factor counts */
static bool tree_children(ctx_t *c, uint16_t at, lumiv_t node)
{
    int kind = s_tree.n[at].kind;
    if (!tree_container(&s_tree.n[at]) || kind == TK_SPACER) return true;
    uint16_t last = TREE_NONE;
    lumiv_t each = lumiv_get_out(node, LUMIK_EACH);
    if (lumiv_is_obj(each) && kind != TK_ARC) return tree_add_rows(c, at, node, each, 0, &last);   /* shapes: an arc's `each` is read by neither path */
    if (GROUPS_AS_BOXES) kind = tree_flow_kind(c, at);   /* shapes: a group's boxes read as its shapes */
    LUMIV_FOREACH(child, P(c, node, LUMIK_CHILDREN))
        if (!tree_add_child(c, child, at, kind, &last)) return false;   /* shapes: linked after the last; a repeat's children once per instance */
    return true;
}

/* The kind of the record `node` becomes under record `parent`, by its type (tree_kind()). A type no kind answers to at
 * all is build_placeholder()'s card: a spacer, *marks TREE_PLACEHOLDER, in a grid a cell of its own (DEC-265 1). -1,
 * named: the records do not draw it. */
/* @cost O(kinds + rows + reasons x len + children x inner x keys) per node; as tree_node_kind, node_kind_known and tree_reason_once */
static int tree_add_kind(ctx_t *c, lumiv_t node, uint16_t parent, uint8_t *marks)
{
    lumiv_t type = P(c, node, LUMIK_TYPE);
    int kind = tree_node_kind(c, node, type);
    (void) parent;
    if (kind >= 0) return kind;
    if (lumiv_is_str(type) && !node_kind_known(lumiv_vocab(type))) {
        *marks = TREE_PLACEHOLDER;
        return TK_SPACER;
    }
    tree_reason_once("kind", lumiv_is_str(type) ? lumilang_value_name(lumiv_vocab(type)) : NULL);
    return -1;
}

/* One more record at the records' end, blank but for its node, its links and its kind. -1, counted by name: TREE_MAX
 * records (a trial's let go of among them), or no memory. */
/* @cost O(reasons x len) per record; as tree_refused, where there is no room */
static int tree_record_add(lumiv_t node, uint16_t parent, int kind)
{
    if ((uint32_t) s_tree.count + s_tree_tried.dropped >= (uint32_t) lumilang_max_nodes() || ++s_tree_read > TREE_READ_MAX) {
        LUMILOG(E, 243, "a tree holds at most %d records and a build reads at most %u: this document's are not built.",
             lumilang_max_nodes(), (unsigned) TREE_READ_MAX);
        tree_refused_size("records");
        return -1;
    }
    if (!tree_record_room()) {
        tree_refused("memory");
        return -1;
    }
    tree_node_t *r = &s_tree.n[s_tree.count];
    memset(r, 0, sizeof *r);
    r->node = node.h;
    r->scope = node.s;
    r->parent = parent;
    r->first = r->next = TREE_NONE;
    r->kind = (uint8_t) kind;
    return s_tree.count++;
}

/* Record `record`'s key buckets (not 0): one in its byte, several in a slot of the tree's key sets, which every record
 * reading the same buckets shares (a repeat's instances read alike: one slot, not one each), a record older than the
 * shown page only one before its mark; with no such slot, no slot left or no memory, every bucket from then on (a later
 * patch may read fewer keys than its build did). */
/* @cost O(sets) per call; sets < UINT8_MAX - TREE_KEYS_SLOT (223); bounded: the newest first, where a run's last instance left it */
static void record_set_keys(tree_node_t *record, uint32_t keys)
{
    if (!(keys & (keys - 1u))) {
        record->keys = (uint8_t) (1 + __builtin_ctz(keys));
        return;
    }
    uint16_t page = s_tree.page, at = (uint16_t) (record - s_tree.n);
    bool older = page && at < s_tree.page_mark.mark.count && at + 1u != page;   /* its slot past the mark would go with the page's cut */
    uint16_t slot = older ? s_tree.page_mark.key_sets : s_tree.key_set_count;
    while (slot && s_tree.key_sets[slot - 1] != keys) slot--;
    if (!slot) {
        uint32_t *kept = !older && s_tree.key_set_count < UINT8_MAX - TREE_KEYS_SLOT ? tree_block_add(&s_tree.key_sets, &s_tree.key_set_count, &s_tree.key_set_room, sizeof *kept) : NULL;
        s_tree.page = page;   /* the page's own slot goes with its cut */
        if (!kept) {
            record->keys = UINT8_MAX;
            return;
        }
        *kept = keys;
        slot = s_tree.key_set_count;
    }
    record->keys = (uint8_t) (TREE_KEYS_SLOT - 1u + slot);
}

/* The key buckets a record's build or patch reads are noted from here (KEYS_NOTING) until tree_keys_close(); what was
 * being noted comes back for it. @req DEV-3 */
LUMIV_INLINE uint32_t tree_keys_open(void)
{
    uint32_t outer = s_rd_keys;
    s_rd_keys = KEYS_NOTING;
    return outer;
}

/* The buckets read since tree_keys_open() join record `at`'s (joined, not replaced, as a condition's entry keeps the
 * keys it read before), and the noting goes on as it was (`outer`): a child's reads stay the child's. */
/* @cost O(sets) per call; as record_set_keys */
static void tree_keys_close(uint16_t at, uint32_t outer)
{
    uint32_t was = record_get_keys(&s_tree.n[at]), read = s_rd_keys & LUMIP_KEYS_ALL;
    if ((was | read) != was) record_set_keys(&s_tree.n[at], was | read);
    s_rd_keys = outer;
}

/* tree_add() past record `at`'s place: its `hidden`, its read and its children's. */
/* @cost O(nodes x classes x items x keys) per build; as tree_add */
LUMIV_INLINE int tree_add_read(ctx_t *context, uint16_t at, lumiv_t node, uint16_t parent, int parent_kind)
{
    tree_node_t *r = &s_tree.n[at];
    scope_read_in(context, node.s);
    context->cls_valid = false;
    s_param_read = false;   /* its `hidden` and its read, caught at tree_read()'s end */
    if (!tree_hidden(context, r, node) || parent == TREE_NONE || s_tree_trial || (tree_aged(node) && screen_table(context->scopes)))
        return tree_read(context, at, node, parent_kind) && tree_children(context, at, node) ? at : -1;
    if (s_tree_showing || r->bound & TREE_UNBUILT) {   /* under a part first shown, whose build's trial read it; a page the build shows last */
        r->bound = (uint16_t) (TREE_UNBUILT | (s_param_read ? TREE_READS_PARAM : 0u));   /* what its `hidden` read */
        return at;
    }
    s_tree_tried.record = (uint16_t) (at + 1u);
    s_tree_tried.flags = r->flags;
    s_tree_tried.frames = s_tree.shapes.frames;
    s_tree_tried.mark = tree_mark();
    s_tree_trial = true;
    bool read = tree_read(context, at, node, parent_kind) && tree_children(context, at, node);
    s_tree_trial = false;
    if (!read) s_tree_tried.record = 0;   /* nothing to close: the build is turned back */
    return read ? at : -1;
}

/* tree_add()'s levels at `node`: its instance hops and its record. A leaf, so the hop count stays off tree_add's frame. */
/* @cost O(depth x scopes) per node; as tree_instance_hops */
static TREE_LEAF lumiv_t tree_level_enter(const ctx_t *context, lumiv_t node)
{
    uint8_t hops;
    node = tree_instance_hops(context, node, &hops);
    s_tree_depth = (uint8_t) (s_tree_depth + hops + 1u);
    return node;
}

/* One record and, depth first, its children's. A node hidden as the build comes to it (never the root) keeps its
 * record unread (TREE_UNBUILT) until it first shows (tree_show), as the object path builds a hidden node at its first
 * show (build_hidden()); the build reads its subtree once in a trial, which the caller closes (tree_trial_close), so
 * what refuses a document refuses it at the build. -1: what this POC does not draw, or a limit (TREE_MAX records, no
 * memory, a picture it cannot hold). */
/* @cost O(nodes x classes x items x keys) per build; nodes <= TREE_MAX, as tree_read and tree_children; bounded: tree_add_child and tree_add_repeat recurse into tree_add once per record, which the nodes factor counts */
static int tree_add(ctx_t *c, lumiv_t node, uint16_t parent, int pkind)
{
    uint8_t entered = s_tree_depth;
    node = tree_level_enter(c, node);   /* kinds: an instance is its definition's root, in its scope, and a level of its own */
    if (s_tree_depth > LUMILANG_MAX_DEPTH) {
        s_tree_depth = entered;
        LUMILOG(E, 108, "widgets nest more than %d deep: what nests deeper is not built.", LUMILANG_MAX_DEPTH);
        tree_refused_size("depth");
        return -1;
    }
    uint8_t marks = 0;
    int kind = tree_add_kind(c, node, parent, &marks);
    int record = kind < 0 ? -1 : tree_record_add(node, parent, kind);
    if (record < 0) {
        s_tree_depth = entered;
        return -1;
    }
    uint16_t added = (uint16_t) record;
    record_set_press_kind(&s_tree.n[added], marks);
    if (s_tree_depth > s_tree_deepest) s_tree_deepest = s_tree_depth;
    uint32_t noted = tree_keys_open();   /* what its build reads: the first patch passes over what it does not move */
    int built = tree_add_read(c, added, node, parent, pkind);
    tree_keys_close(added, noted);
    s_tree_depth = entered;
    return built;
}

static const tree_add_hooks_t s_tree_add = { .add = tree_add, .repeat = tree_add_repeat };
