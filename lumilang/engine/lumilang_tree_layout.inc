/* POC, not for merge. The record path, layout: text and content sizes, tracks, wrap, grow, a grid's cells and
 * alignment down to every record's box on the screen. Included by lumilang_tree.inc. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* ------------------------------------------------------------------------------------------------------- layout -- */

/* @cost O(bytes + depth) per call; bytes = the text measured, depth as tree_font */
/* @lv-obj-del FX1 text_size_at,text_attributes: lv_obj_get_style_text_font lv_obj_get_style_text_letter_space -> tree_text_size */
/* @lv-obj-del FX1 text_size_at,text_attributes: lv_obj_get_style_text_line_space -> tree_text_size */
/* @lv-obj-del FX1 text_attributes,text_self_size: lv_obj_get_style_width*2 lv_obj_get_style_max_width*2 -> tree_text_size */
/* @lv-obj-del FX1 text_self_size: lv_obj_get_content_width lv_obj_get_style_max_height -> tree_text_size */
/* @lv-obj-del D2b run_font: lv_obj_get_style_text_font -> tree_text_size */
/* @lv-obj-del D2b run_attributes: lv_obj_get_style_text_letter_space lv_obj_get_style_text_line_space -> tree_text_size */
/* @lv-obj-del D2b runs_measured_in: lv_obj_get_style_text_font lv_obj_get_style_text_letter_space lv_obj_get_style_text_line_space -> tree_text_size */
static lv_point_t tree_text_size(const tree_node_t *r)
{
    lv_text_attributes_t attributes = { 0 };
    attributes.max_width = LV_COORD_MAX;
    attributes.text_flags = LV_TEXT_FLAG_FIT;
    lv_point_t size;
    lv_text_get_size_attributes(&size, record_get_text(r) ? record_get_text(r) : "", tree_font(r), &attributes);
    return size;
}

/* A bound percent the layout block carries, in px of `room` by size_px(), the objects' rounding; -1 when the record
 * carries none on this axis. */
static int32_t tree_carried_px(const tree_node_t *r, bool horizontal, int32_t room)
{
    const tree_lay_t *lay = tree_lay(r);
    int16_t pct100 = lay ? lay->pct100[horizontal ? 0 : 1] : 0;
    return pct100 ? size_px((size_val_t) { lay->px[horizontal ? 0 : 1], pct100, true }, room) : -1;   /* values: with a bound size's px */
}

/* LVGL's division to the closest whole number, as lv_flex.c and lv_grid.c share out a track. */
static int32_t tree_round_closest(int32_t dividend, int32_t divisor) { return (dividend + divisor / 2) / divisor; }

static int32_t tree_spec_px(int16_t spec, int32_t room)
{
    if (spec >= 0) return spec;
    if (spec > TS_PCT) return -1;
    int32_t pct100 = TS_PCT - spec;   /* a whole percent is LVGL's, which truncates, a fraction is LumiLang's, which rounds */
    return pct100 % 100 ? size_px((size_val_t) { 0, pct100, true }, room) : room * pct100 / 10000;
}

/* Whether `r` lays its children out along this axis, and its padding across it. */
static bool tree_flows_along(const tree_node_t *r, bool horizontal) { return (r->kind == TK_ROW) == horizontal && (r->kind == TK_ROW || r->kind == TK_COL); }

/* Whether a layout gives the record its size on an axis, whatever it states: a weight of its parent's flow, or a
 * grid's stretch over its cell (the object's w_layout and h_layout). */
static bool tree_layout_sizes(const tree_node_t *r, bool horizontal)
{
    const tree_node_t *parent = r->parent == TREE_NONE ? NULL : &s_tree.n[r->parent];
    return parent && ((tree_flows_along(parent, horizontal) && record_get_grow(r)) || tree_stretched(r, horizontal));
}

/* The border a record's box has on every side, as LVGL draws it and its layout counts it (tree_border_read). */
static int32_t tree_border_width(const tree_node_t *record) { return record_get_border(record); }

/* The border a record's box draws: a field's widens while the keys type into it, as its object's edited look outranks a
 * class, and its layout stays the one it was built with. */
static int32_t tree_edge_width(const tree_node_t *record)
{
    return record->kind == TK_INPUT && (record->state & TST_EDITED) ? LV_MAX(2, mm_milli_px(500)) : tree_border_width(record);
}

/* What a side takes off the content box: the padding and the border, as LVGL's space of a side. */
static int32_t tree_inset(const tree_node_t *record, int side) { return record_get_side_padding(record, side) + tree_border_width(record); }
static int32_t tree_pad_sum(const tree_node_t *r, bool horizontal) { return horizontal ? tree_inset(r, 1) + tree_inset(r, 3) : tree_inset(r, 0) + tree_inset(r, 2); }

/* A floor or a ceiling in px: a percent (a size spec's code) is its share of the parent's content box less the record's margins; a root has none. */
static int32_t tree_limit(const tree_node_t *record, bool horizontal, bool maximum)
{
    int32_t bound = maximum ? (horizontal ? record->max_w : record->max_h) : (horizontal ? record->min_w : record->min_h);
    if (bound >= 0) return bound;
    if (record->parent == TREE_NONE) return maximum ? INT16_MAX : 0;
    const tree_node_t *parent = &s_tree.n[record->parent];
    int32_t room = (horizontal ? parent->w : parent->h) - tree_pad_sum(parent, horizontal);
    return LV_MAX(tree_spec_px((int16_t) bound, LV_MAX(room, 0)) - tree_margin_sum(record, horizontal), 0);
}

/* Whether a label's width is its text's: stated as content and given by no flow's share or grid's cell (the text
 * object's LV_SIZE_CONTENT with no w_layout). */
static bool tree_text_hugs(const tree_node_t *r)
{
    return r->w_spec == TS_HUG && !tree_layout_sizes(r, true);
}

/* text_attributes() on a label's record: a text as wide as itself with no maximum never wraps, a clip never does,
 * anything else wraps at `max_width`. */
static void tree_label_attributes(const tree_node_t *r, lv_text_attributes_t *attributes, int32_t max_width)
{
    *attributes = (lv_text_attributes_t) { 0 };
    attributes->max_width = max_width;
    if (tree_text_hugs(r) && record_get_max_width(r) == INT16_MAX) attributes->text_flags = LV_TEXT_FLAG_FIT;
    if (tree_text_mode(r) == LUMIVV_CLIP) attributes->text_flags |= LV_TEXT_FLAG_EXPAND;
}

/* Whether a label's height is measured at its box's width. Not where it is as wide as its text, and not in a cell the
 * grid stretches both ways: that one keeps its first height, taken before the grid gave it a width (lv_obj_refr_size
 * leaves a box alone that a layout sized on both axes). */
static bool tree_wraps_at_box(const tree_node_t *r)
{
    return !tree_text_hugs(r) && !(tree_stretched(r, true) && tree_stretched(r, false));
}

/* A label's height, text_self_size(): one line; with more allowed, its text wrapped at the width the last layout gave
 * its box (at no width before the first, at its maximum where it hugs), no higher than its lines. */
/* @cost O(bytes + depth) per call; as tree_text_size */
static int32_t tree_label_height(const tree_node_t *r)
{
    const lv_font_t *font = tree_font(r);
    int32_t line = lv_font_get_line_height(font), lines = tree_text_lines(r);
    if (lines == 1) return line;
    int16_t kept = s_tree.lay[record_get_layout(r) - 1].wrap_w;
    int32_t given = !tree_wraps_at_box(r) || !kept ? LV_COORD_MAX : LV_MAX(kept, 0);
    lv_text_attributes_t attributes;
    tree_label_attributes(r, &attributes, LV_MIN(given, record_get_max_width(r) == INT16_MAX ? LV_COORD_MAX : record_get_max_width(r)));
    lv_point_t size;
    lv_text_get_size_attributes(&size, record_get_text(r), font, &attributes);
    return lines ? LV_MIN(size.y, lines * line) : size.y;
}

/* A label's width, text_self_size(): its text's on one line; one as wide as its text with a maximum stated wraps at
 * that maximum, padding and all, and is as wide as its widest line. */
/* @cost O(bytes + depth) per call; as tree_text_size */
static int32_t tree_label_width(const tree_node_t *r)
{
    if (!tree_text_hugs(r) || record_get_max_width(r) == INT16_MAX) return tree_text_size(r).x;
    lv_text_attributes_t attributes;
    tree_label_attributes(r, &attributes, record_get_max_width(r));
    lv_point_t size;
    lv_text_get_size_attributes(&size, record_get_text(r), tree_font(r), &attributes);
    return size.x;
}

/* @cost O(bytes + depth) per call; as tree_text_size */
static int32_t tree_text_extent(const tree_node_t *r, bool horizontal)
{
    if (!record_get_text(r) || (r->kind != TK_LABEL && r->kind != TK_BUTTON) || record_scrolls(r)) return 0;
    if (r->kind == TK_LABEL) return horizontal ? tree_label_width(r) : tree_label_height(r);
    lv_point_t size = tree_text_size(r);
    return horizontal ? size.x : size.y;
}

/* The text a label shows in `box`, its content: its own, or cut with "..." where an ellipsis text is taller than the
 * box (text_dots_in()); *attributes and *size as measured. The draw and the dump read it. */
/* @cost O(bytes) per call; bytes = the text, measured where it can wrap or clip and, where it is cut, read by text_dots_in */
/* @lv-obj-del FL1 text_dots_of: lv_obj_get_style_text_font lv_obj_get_content_height lv_obj_get_content_width -> tree_label_text */
/* @lv-obj-del FL1 text_dots_of: lv_obj_calculate_style_text_align lv_obj_get_style_pad_left lv_obj_get_style_pad_top -> tree_label_text */
static const char *tree_label_text(const tree_node_t *r, const lv_font_t *font, lv_text_align_t align, const lv_area_t *box,
                                   lv_text_attributes_t *attributes, lv_point_t *size)
{
    int32_t width = lv_area_get_width(box), height = lv_area_get_height(box);
    int mode = tree_text_mode(r);
    tree_label_attributes(r, attributes, width);
    bool one_line = (attributes->text_flags & LV_TEXT_FLAG_FIT) && !strchr(record_get_text(r), '\n');   /* never cut: not measured */
    if (mode != LUMIVV_WRAP && !one_line) lv_text_get_size_attributes(size, record_get_text(r), font, attributes);
    if (mode != LUMIVV_ELLIPSIS || one_line || text_whole(record_get_text(r), font, height, *size)) return record_get_text(r);
    text_box_t text_box = { record_get_text(r), font, width, height, align == LV_TEXT_ALIGN_AUTO ? LV_TEXT_ALIGN_LEFT : align };
    lv_text_attributes_t cut = *attributes;   /* text_dots_in() changes the flags it measures with; the draw keeps these */
    return text_cut(record_get_text(r), text_dots_in(&text_box, &cut, (lv_point_t) { record_get_padding(r), record_get_padding(r) }));
}

/* A record's text in `box`: wrapped at its box unless it never wraps, "..." where an ellipsis
 * text is taller than its box (text_dots_in()), clipped at the box's foot, on every side for a clip. */
/* @cost O(bytes) per draw; bytes = the text, measured where it can wrap or clip and, where it is cut, read by text_dots_in */
/* @lv-obj-del FX1 text_draw,text_event: lv_obj_get_content_width lv_obj_get_content_coords lv_obj_init_draw_label_dsc lv_obj_event_base -> tree_label_draw */
/* @lv-obj-del D2b run_align: lv_obj_calculate_style_text_align -> tree_label_draw */
/* @lv-obj-del D2b run_draw: lv_obj_init_draw_label_dsc lv_obj_get_style_text_opa lv_obj_get_style_text_color -> tree_label_draw */
/* @lv-obj-del D2b run_draw: lv_obj_get_style_text_letter_space lv_obj_get_style_text_line_space lv_obj_get_style_text_decor -> tree_label_draw */
/* @lv-obj-del D2b run_draw: lv_obj_get_style_text_align -> tree_label_draw */
/* @lv-obj-del D2b runs_draw: lv_obj_redraw lv_obj_has_flag lv_obj_get_ext_draw_size*2 -> tree_label_draw */
/* @lv-obj-del D2b run_move: lv_obj_invalidate_area*2 -> tree_label_draw */
static void tree_label_draw(lv_layer_t *layer, const tree_node_t *r, lv_draw_label_dsc_t *label, const lv_area_t *box)
{
    lv_area_t clip;
    if (!lv_area_intersect(&clip, box, &layer->_clip_area)) return;
    int mode = tree_text_mode(r);
    lv_text_attributes_t attributes;
    const char *shown = tree_label_text(r, label->font, label->align, box, &attributes, &label->text_size);
    label->flag = attributes.text_flags;
    if (shown != record_get_text(r)) {
        label->text = shown;
        label->text_static = 0;
        label->text_local = 1;   /* the draw task outlives the next cut text */
    }
    const lv_area_t clip_was = layer->_clip_area;
    if (mode == LUMIVV_CLIP) layer->_clip_area = clip;
    else layer->_clip_area.y2 = clip.y2;
    lv_draw_label(layer, label, box);
    layer->_clip_area = clip_was;
}

/* A label's text in the record's box inside its padding and border (tree_label_draw). False: `r` is no label and the
 * caller draws its text. */
/* @cost O(bytes) per draw; as tree_label_draw */
/* @lv-obj-del FX1 text_is: lv_obj_check_type -> tree_draw_label */
/* @lv-obj-del D2b text_run_is: lv_obj_check_type -> tree_draw_label */
static bool tree_draw_label(lv_layer_t *layer, const tree_node_t *r, lv_draw_label_dsc_t *label, const lv_area_t *outer)
{
    if (r->kind != TK_LABEL) return false;
    int32_t inset = record_get_padding(r) + tree_border_width(r);
    lv_area_t content = { outer->x1 + inset, outer->y1 + inset, outer->x2 - inset, outer->y2 - inset };
    tree_label_draw(layer, r, label, &content);
    return true;
}
static bool tree_flexible(int16_t spec) { return spec == TS_FILL || spec <= TS_PCT; }
static bool tree_shown(const tree_node_t *r) { return !(r->flags & TF_HIDDEN); }
static const tree_node_t *tree_parent(const tree_node_t *r) { return r->parent == TREE_NONE ? NULL : &s_tree.n[r->parent]; }

/* `cut` cut by record `r`'s box and every box above it, as a draw clips a container's children; false when one of them
 * is hidden or nothing is left. A NULL `r`: the root's parent, nothing to cut. */
/* @cost O(depth) per call; depth <= LUMILANG_MAX_DEPTH */
static bool tree_cut_up(const tree_node_t *r, lv_area_t *cut)
{
    for (; r; r = tree_parent(r)) {
        const lv_area_t box = { r->x, r->y, r->x + r->w - 1, r->y + r->h - 1 };
        if (!tree_shown(r) || !lv_area_intersect(cut, cut, &box)) return false;
    }
    return true;
}

/* Whether record `at` and every record above it is shown: what the object path has built and has not parked. */
/* @cost O(depth) per call; depth <= LUMILANG_MAX_DEPTH */
static bool tree_shown_up(uint16_t at)
{
    for (; at != TREE_NONE; at = s_tree.n[at].parent)
        if (!tree_shown(&s_tree.n[at])) return false;
    return true;
}

/* A worked-out size held between the record's min and max (lv_obj_refr_size's clamp). */
/* @cost O(depth) per call; as tree_font, for a label's line height */
static int32_t tree_bounded(const tree_node_t *r, bool horizontal, int32_t size)
{
    int32_t min = horizontal ? r->min_w : r->min_h, max = horizontal ? r->max_w : r->max_h;
    if ((min | max) < 0) {   /* a percent */
        min = tree_limit(r, horizontal, false);
        max = tree_limit(r, horizontal, true);
    }
    int32_t lines = horizontal || r->kind != TK_LABEL ? 0 : tree_text_lines(r);
    if (lines) max = LV_MIN(max, lines * lv_font_get_line_height(tree_font(r)) + 2 * (record_get_padding(r) + tree_border_width(r)));   /* label_max_lines(): its lines' height, whatever it states */
    return tree_clamp(min, size, max);
}

/* Whether a record hugs its content on an axis, up the tree: a stated length never does, content does
 * unless it takes a share of a flow or a grid's cell, a percent, a fill, a share or a cell does when its parent does. */
/* @cost O(depth) per call; depth <= LUMILANG_MAX_DEPTH, the record's ancestors */
static bool tree_hugs(const tree_node_t *r, bool horizontal)
{
    int16_t spec = horizontal ? r->w_spec : r->h_spec;
    if (spec >= 0) return false;
    if (spec == TS_HUG && !tree_layout_sizes(r, horizontal)) return true;
    return r->parent != TREE_NONE && tree_hugs(&s_tree.n[r->parent], horizontal);
}

/* percent_asked() on a record: its size on one axis as a percent of its parent's side, written, carried as a fraction,
 * or a `fill` that is no weight of the parent's flow. False: a length, content or a weight. */
static bool tree_percent(const tree_node_t *parent, const tree_node_t *r, bool horizontal, size_val_t *size)
{
    int16_t spec = horizontal ? r->w_spec : r->h_spec;
    bool fills = spec == TS_FILL && !tree_flows_along(parent, horizontal);
    if (!fills && spec > TS_PCT) return false;
    int16_t fraction = record_get_layout(r) ? s_tree.lay[record_get_layout(r) - 1].pct100[horizontal ? 0 : 1] : 0;
    *size = (size_val_t) { 0, fraction ? fraction : fills ? 10000 : TS_PCT - spec, true };
    return true;
}

/* A percent asked of a parent that hugs the axis, percent_of_hug()'s question: *size is what is asked. */
/* @cost O(depth) per call; as tree_hugs */
static bool tree_asks(const tree_node_t *parent, const tree_node_t *r, bool horizontal, size_val_t *size)
{
    return tree_percent(parent, r, horizontal, size) && tree_hugs(parent, horizontal);
}

/* Whether the objects size the record by its content on this axis (LV_SIZE_CONTENT): content as stated, a weight of
 * its parent's flow, or a percent asked of a wrapping parent that hugs. */
/* @cost O(depth) per call; as tree_hugs */
static bool tree_content_sized(const tree_node_t *r, bool horizontal)
{
    int16_t spec = horizontal ? r->w_spec : r->h_spec;
    if (spec >= 0 || r->parent == TREE_NONE) return spec == TS_HUG;
    const tree_node_t *parent = &s_tree.n[r->parent];
    size_val_t size;
    if (!tree_percent(parent, r, horizontal, &size)) return true;
    return (parent->flags & TF_WRAP) && tree_hugs(parent, horizontal);
}

/* lagging_place() on a record: a row or col given its size on this axis that places its tracks off the start. */
/* @cost O(depth) per call; as tree_content_sized */
static bool tree_lags(const tree_node_t *box, bool horizontal)
{
    bool flows = (box->kind == TK_ROW || box->kind == TK_COL) && !tree_grid(box);
    return flows && record_get_align(box) != 0xFF && record_get_align(box) != ALIGN_START && !tree_content_sized(box, horizontal);
}

/* share_of() on a record that asks its hugging parent for `size`: a share, worked out of the parent's side once that
 * is fixed, by size_px(). A grid has no across. In a wrapping parent a `%` is content, as share_of() has it. */
/* @cost O(depth) per call; as tree_lags */
static bool tree_share(const tree_node_t *parent, bool horizontal, size_val_t size)
{
    bool main = tree_grid(parent) || tree_flows_along(parent, horizontal);
    return share_asks(size_whole(size), main, tree_lags(parent, horizontal)) && !(parent->flags & TF_WRAP);
}

/* percent_of_hug()'s count on a record built and shown: each axis it asks its hugging parent for a share of, or in a
 * wrapping one for its content, counted in percent_of_content (SEC-22). */
/* @cost O(depth) per call; as tree_hugs and tree_share */
static void tree_percent_count(const tree_node_t *record)
{
    if (record->parent == TREE_NONE || (record->flags & TF_HIDDEN)) return;
    const tree_node_t *parent = &s_tree.n[record->parent];
    for (int axis = 0; axis < 2; axis++) {
        size_val_t size;
        bool counts = tree_percent(parent, record, axis == 0, &size) && ((parent->flags & TF_WRAP) || tree_share(parent, axis == 0, size));
        s_guard.percent_of_content += counts && tree_hugs(parent, axis == 0);   /* the walk up last: a fill across a parent placing from its start is no share */
    }
}

/* floor_axis() on a record: a stretch across the flow of a row or col that hugs there (`fill`, 100%, a container's
 * default) is a part of a size that does not count it, so its own content is its floor, unless a minimum is stated. */
/* @cost O(depth) per call; as tree_hugs */
static bool tree_floored(const tree_node_t *r, bool horizontal)
{
    if (r->parent == TREE_NONE) return false;
    const tree_node_t *parent = &s_tree.n[r->parent];
    bool flows = (parent->kind == TK_ROW || parent->kind == TK_COL) && !tree_grid(parent);   /* a grid stretches by its cells */
    size_val_t size;
    if (!flows || tree_flows_along(parent, horizontal) || (parent->flags & TF_WRAP) || !tree_asks(parent, r, horizontal, &size)) return false;
    return floor_stretches(size_whole(size), tree_limit(r, horizontal, false));
}

/* A grid child's span, held to the grid's columns; 1 for a record with no cell read. */
static int tree_span(const tree_node_t *q, int columns)
{
    int span = record_get_layout(q) ? s_tree.lay[record_get_layout(q) - 1].cell & 15 : 1;
    return tree_clamp(1, span, columns);
}

/* FR tracks of one weight, lv_grid's calc_cols() and calc_rows(): what the gaps leave of `room`, each track in turn
 * the rounded share of what is left, so the last takes the rounding. */
/* @cost O(tracks) per call; tracks <= LUMILANG_GRID_MAX_ROWS */
static void tree_equal_tracks(int32_t room, int32_t gap, int count, int32_t *size)
{
    int32_t left = LV_MAX(room - gap * (count - 1), 0);
    for (int track = 0; track < count; track++) {
        size[track] = tree_round_closest(left, count - track);
        left -= size[track];
    }
}

/* Where track `index` starts, and what `span` tracks from `first` cover with the gaps between them. */
/* @cost O(tracks) per call; tracks <= LUMILANG_GRID_MAX_ROWS */
static int32_t tree_tracks_span(const int32_t *size, int first, int span, int32_t gap)
{
    int32_t total = span > 0 ? (span - 1) * gap : 0;
    for (int track = first; track < first + span; track++) total += size[track];
    return total;
}
/* @cost O(tracks) per call; as tree_tracks_span */
static int32_t tree_track_start(const int32_t *size, int index, int32_t gap) { return tree_tracks_span(size, 0, index, gap) + (index ? gap : 0); }

/* tree_measure() measures its content and the content its children by it: they reach it by this pointer, set below it. */
typedef int32_t (*tree_measure_function)(uint16_t at, bool horizontal, int32_t room);
static const tree_measure_function s_tree_measure;

/* Whether a flow or a grid places the record: shown, and no routed line (motion). */
static bool tree_placed(const tree_node_t *r) { return tree_shown(r) && !tree_routed(r); }

/* A grid's rows: every placed child given its cell in turn by grid_place(), as the objects' build gives it; content
 * rows as high as their tallest child, FR rows sharing `room`, a grid whose height is its content's content rows too
 * (DEC-265 4b). With `room` < 0 the grid is being measured: content rows whatever it states, a percent child counting
 * nothing. The row count. */
/* @cost O(nodes x depth) per call; as tree_measure of each child */
static int tree_grid_rows(uint16_t at, int32_t room, int32_t *height)
{
    const tree_node_t *r = &s_tree.n[at];
    const tree_lay_t *grid = tree_lay(r);
    bool content = room < 0 || (grid->flags & TL_ROWS_CONTENT) || tree_hugs(r, false);
    int row = 0, column = 0, placed_row = 0, placed_column = 0;
    memset(height, 0, sizeof(int32_t) * LUMILANG_GRID_MAX_ROWS);
    for (uint16_t k = r->first; k != TREE_NONE; k = s_tree.n[k].next) {
        const tree_node_t *q = &s_tree.n[k];
        if (!tree_placed(q)) continue;
        grid_place(&row, &column, tree_span(q, grid->columns), grid->columns, &placed_row, &placed_column);
        if (!content || placed_row >= LUMILANG_GRID_MAX_ROWS || (room < 0 && tree_flexible(q->h_spec))) continue;
        height[placed_row] = LV_MAX(height[placed_row], s_tree_measure(k, false, LV_MAX(room, 0)));
    }
    int rows = tree_clamp(1, column ? row + 1 : row, LUMILANG_GRID_MAX_ROWS);
    if (!content) tree_equal_tracks(room, record_get_gap(r), rows, height);
    return rows;
}

/* A grid's content: down, its content rows and the gaps; along, its equal columns each as wide as the widest placed
 * child spread over its span, and the gaps (SPEC section 3: columns divide the content box evenly; a node that hugs is
 * exactly its content, a stretched child its own). */
/* @cost O(nodes x depth) per measure; as tree_grid_rows */
static int32_t tree_grid_content(uint16_t at, bool horizontal)
{
    const tree_node_t *r = &s_tree.n[at];
    int32_t height[LUMILANG_GRID_MAX_ROWS];
    if (!horizontal) {
        int rows = tree_grid_rows(at, -1, height);
        return tree_tracks_span(height, 0, rows, record_get_gap(r));
    }
    int columns = tree_lay(r)->columns;
    int32_t widest = 0;
    for (uint16_t k = r->first; k != TREE_NONE; k = s_tree.n[k].next) {
        const tree_node_t *q = &s_tree.n[k];
        if (!tree_placed(q)) continue;
        int span = tree_span(q, columns);
        widest = LV_MAX(widest, (s_tree_measure(k, true, 0) + tree_margin_sum(q, true) - (span - 1) * r->gap + span - 1) / span);
    }
    return columns * widest + (columns - 1) * record_get_gap(r);
}

/* How a child counts in its parent's content on one axis: not at all (hidden, placed by `at`, a share of a parent that
 * measures itself without its shares), by its measure (a stated or hugging size, a percent a wrapping parent makes
 * content), by its content (a floored stretch), or by its stated minimum (any other flexible size: lv_obj_refr_size
 * counts a percent of a hugging parent only where a length bounds it). */
typedef enum { TREE_COUNTS_NOT, TREE_COUNTS_MEASURE, TREE_COUNTS_CONTENT, TREE_COUNTS_MINIMUM } tree_counts_t;

/* @cost O(depth) per call; as tree_floored */
static tree_counts_t tree_counts(const tree_node_t *r, const tree_node_t *q, bool horizontal)
{
    if (!tree_shown(q) || tree_floats(q) || tree_routed(q)) return TREE_COUNTS_NOT;
    if (tree_flows_along(r, horizontal) && record_get_grow(q)) return TREE_COUNTS_MINIMUM;   /* a weight takes what is left: lv_flex counts its minimum */
    if (!tree_flexible(horizontal ? q->w_spec : q->h_spec)) return TREE_COUNTS_MEASURE;
    size_val_t size;
    bool asks = tree_asks(r, q, horizontal, &size);
    if (asks && (r->flags & TF_WRAP)) return TREE_COUNTS_MEASURE;
    if (tree_floored(q, horizontal)) return TREE_COUNTS_CONTENT;
    return asks && tree_share(r, horizontal, size) ? TREE_COUNTS_NOT : TREE_COUNTS_MINIMUM;
}

/* A child's length along a wrapping flow as the wrap measure counts it: a weight its minimum, a flexible size nothing,
 * else its measure. */
/* @cost O(nodes) per call; as tree_measure */
static int32_t tree_child_along(uint16_t k, bool horizontal)
{
    const tree_node_t *q = &s_tree.n[k];
    if (record_get_grow(q)) return tree_limit(q, horizontal, false);
    return tree_flexible(horizontal ? q->w_spec : q->h_spec) ? 0 : s_tree_measure(k, horizontal, 0);
}

/* A child's extent across a wrapping flow as its parent's content counts it (tree_counts()), with its margins: a
 * weight or a part its minimum, a floored stretch, measured in no room, its content. False: it counts nothing. */
/* @cost O(nodes) per call; as tree_measure */
static bool tree_child_across(const tree_node_t *r, uint16_t k, bool horizontal, int32_t *extent)
{
    const tree_node_t *q = &s_tree.n[k];
    tree_counts_t counts = tree_counts(r, q, horizontal);
    if (counts == TREE_COUNTS_NOT) return false;
    *extent = (counts == TREE_COUNTS_MINIMUM ? tree_limit(q, horizontal, false) : s_tree_measure(k, horizontal, 0)) + tree_margin_sum(q, horizontal);
    return true;
}

/* Whether a wrapping container broke its children into more than one track since tree_measure_kids() asked. */
static bool s_tree_tracks_broke;

/* A wrapping container's extent across its flow: its children broken into tracks over its length along the flow (a
 * stated length, else the one its parent measured first), each track as tall as its tallest child as tree_counts()
 * counts it, the gap between them (lv_flex's wrap, then lv_obj_refr_size over the laid-out children); -1 when the
 * length is not known yet. */
/* @cost O(nodes x depth) per measure; each child measured once on each axis, counted as tree_counts */
static int32_t tree_measure_tracks(uint16_t at, bool horizontal)
{
    const tree_node_t *r = &s_tree.n[at];
    bool row = r->kind == TK_ROW;
    int16_t spec = row ? r->w_spec : r->h_spec;
    int32_t along = spec >= 0 ? spec : row ? r->w : r->h;
    if (along <= 0) return -1;
    along -= tree_pad_sum(r, row);
    int32_t used = 0, track = 0, total = 0, count = 0, tracks = 0;
    for (uint16_t k = r->first; k != TREE_NONE; k = s_tree.n[k].next) {
        int32_t cross;
        if (!tree_child_across(r, k, horizontal, &cross)) continue;
        int32_t main = tree_child_along(k, row) + tree_margin_sum(&s_tree.n[k], row);
        int32_t need = main + (count ? record_get_gap(r) : 0);
        if (count && used + need > along) {
            s_tree_tracks_broke = true;
            total += track + (tracks ? record_get_gap(r) : 0);
            tracks++;
            used = main;
            track = cross;
            count = 1;
            continue;
        }
        used += need;
        track = LV_MAX(track, cross);
        count++;
    }
    if (count) { total += track + (tracks ? record_get_gap(r) : 0); }
    return total;
}

/* A record's content on one axis: its text, a grid's tracks, a wrapping container's tracks across its flow (as one
 * track where its length is not known: lv_flex's calc_min_size cannot wrap), else its children with the gap, and the
 * padding. `at` children never size their box; a share counts as nothing; a floored stretch counts its content. */
/* @cost O(nodes x depth) per measure; nodes = the record's subtree, each once, as tree_hugs */
static int32_t tree_content(uint16_t at, bool horizontal)
{
    const tree_node_t *r = &s_tree.n[at];
    if (r->kind == TK_LABEL) return tree_text_extent(r, horizontal) + 2 * (record_get_padding(r) + tree_border_width(r));
    if (tree_grid(r)) return tree_grid_content(at, horizontal) + tree_pad_sum(r, horizontal);
    if ((r->flags & TF_WRAP) && !tree_flows_along(r, horizontal)) {
        int32_t tracks = tree_measure_tracks(at, horizontal);
        if (tracks >= 0) return tracks + tree_pad_sum(r, horizontal);
    }
    int32_t along = 0, across = tree_text_extent(r, horizontal), count = 0;
    for (uint16_t k = r->first; k != TREE_NONE; k = s_tree.n[k].next) {
        const tree_node_t *q = &s_tree.n[k];
        tree_counts_t counts = tree_counts(r, q, horizontal);
        if (counts == TREE_COUNTS_NOT) continue;
        int32_t size = tree_margin_sum(q, horizontal);
        if (counts == TREE_COUNTS_MEASURE) size += s_tree_measure(k, horizontal, 0);
        else if (counts == TREE_COUNTS_CONTENT) size += tree_content(k, horizontal);
        else size += tree_limit(q, horizontal, false);
        along += size;
        across = LV_MAX(across, size);
        count++;
    }
    if (count > 1) along += (count - 1) * record_get_gap(r);
    return (tree_flows_along(r, horizontal) ? along : across) + tree_pad_sum(r, horizontal);
}

/* A record's size on one axis in `room`: stated, a part of it (a share and a fraction of a percent by size_px(), all
 * of it for a fill), else its content, as a percent asked of a wrapping parent that hugs is; then its bounds. A floored
 * stretch is at least its content, whatever its maximum says. */
/* @cost O(nodes x depth) per measure; as tree_content */
static int32_t tree_measure(uint16_t at, bool horizontal, int32_t room)
{
    tree_node_t *r = &s_tree.n[at];
    int16_t spec = horizontal ? r->w_spec : r->h_spec;
    const tree_node_t *parent = r->parent == TREE_NONE ? NULL : &s_tree.n[r->parent];
    size_val_t size;
    bool asks = parent && tree_asks(parent, r, horizontal, &size);
    room = LV_MAX(room, 0);   /* padding wider than its box leaves no room: a part of it is the minimum, never the content */
    if (asks && (parent->flags & TF_WRAP)) return tree_bounded(r, horizontal, tree_content(at, horizontal));
    if (asks && tree_share(parent, horizontal, size)) {   /* percent_box(): the part in pixels, margins beside it */
        int32_t share = tree_bounded(r, horizontal, size_px(size, room));
        return tree_floored(r, horizontal) ? LV_MAX(share, tree_content(at, horizontal)) : share;
    }
    int32_t px = tree_carried_px(r, horizontal, room);
    if (px < 0) px = tree_spec_px(spec, room);
    if (px < 0 && spec == TS_FILL) px = room;
    if (px < 0) return tree_bounded(r, horizontal, tree_content(at, horizontal));
    if (spec < 0) px -= tree_margin_sum(r, horizontal);   /* a percent of the room is the box with its margins */
    px = tree_bounded(r, horizontal, px);
    return tree_floored(r, horizontal) ? LV_MAX(px, tree_content(at, horizontal)) : px;
}

static const tree_measure_function s_tree_measure = tree_measure;

/* A container's content box, measured once per layout. */
typedef struct {
    int32_t cx, cy, cw, ch;   /* content box */
    bool row;
} tree_flow_t;

/* One track of a flow: its first and last child (exclusive), what the fixed children take along it, the grow weights,
 * its size across. */
typedef struct {
    uint16_t first, end;
    int32_t fixed, cross, n;
    uint32_t grow;
} tree_track_t;

/* A row's weight that wraps and is as high as its tracks: its height follows from the width its share deals it, or
 * its bound holds it at (`flows`: its parent's row deals shares). */
static bool tree_rewraps(const tree_node_t *q, bool flows) { return flows && record_get_grow(q) && q->kind == TK_ROW && (q->flags & TF_WRAP) && q->h_spec < 0; }

/* A record's height in `room` were it `width` wide: what a wrapping row breaks its tracks over. */
/* @cost O(nodes x depth) per measure; as tree_measure */
static int32_t tree_height_at(uint16_t at, int32_t width, int32_t room)
{
    tree_node_t *q = &s_tree.n[at];
    int16_t own = q->w;
    q->w = (int16_t) width;
    int32_t height = tree_measure(at, false, room);
    q->w = own;
    return height;
}

/* Where the layout runs once more, as LVGL lays out again: the record above a height this pass measured over a width
 * that has moved since, whose own height reads none; 0 the whole tree (that reached a root, or two such records), and
 * TREE_NONE nowhere. */
static uint16_t s_tree_relayout;

/* Whether a record's height is its content's, as tree_measure() works it out: a stated one or a weight of a col never
 * is, a percent, a fill or a share only where a wrapping parent or a floor makes it content. */
/* @cost O(depth) per call; as tree_floored */
static bool tree_height_reads(uint16_t at)
{
    const tree_node_t *r = &s_tree.n[at];
    const tree_node_t *parent = r->parent == TREE_NONE ? NULL : &s_tree.n[r->parent];
    if (parent && record_get_grow(r) && tree_flows_along(parent, false)) return false;   /* a col deals a weight its share, counting its minimum */
    if (!tree_flexible(r->h_spec)) return r->h_spec < 0;
    size_val_t size;
    return (parent && (parent->flags & TF_WRAP) && tree_asks(parent, r, false, &size)) || tree_floored(r, false);
}

/* Asks for the layout once more over record `from`, which measured a height over a moved width, or over the record
 * above it whose box that height cannot move: up while each record's own height is its content's, the whole tree where
 * that reaches a root. */
/* @cost O(depth x depth) per call; as tree_height_reads up the ancestors */
static void tree_relayout_from(uint16_t from)
{
    if (s_tree_relayout == 0) return;
    while (from != TREE_NONE && s_tree.n[from].parent != TREE_NONE && tree_height_reads(from)) from = s_tree.n[from].parent;
    if (from == TREE_NONE || s_tree.n[from].parent == TREE_NONE) from = 0;
    s_tree_relayout = s_tree_relayout == TREE_NONE || s_tree_relayout == from ? from : 0;
}

/* Whether record `at`'s height, which read its children's tracks over the widths they had before, is another at the
 * widths this layout gave them; a room it gives a wrapping row stretches that row, so the row's own height hides it. */
/* @cost O(nodes x depth) per call; as tree_content */
static bool tree_content_moved(uint16_t at)
{
    const tree_node_t *record = &s_tree.n[at];
    return tree_height_reads(at) && tree_bounded(record, false, tree_content(at, false)) != record->h;
}

/* Whether a wrapping row's new width moves its parent's height, which read its tracks over the width before. With no
 * width before it read one track, so only a row its new width broke into more can. */
/* @cost O(nodes x depth) per call; as tree_content_moved, for a wrapping row whose width moved */
static bool tree_tracks_moved(uint16_t at, int16_t before)
{
    const tree_node_t *row = &s_tree.n[at];
    if (row->kind != TK_ROW || row->w == before || row->w_spec >= 0 || !s_tree_relayout || (!before && !s_tree_tracks_broke)) return false;
    return tree_content_moved(row->parent);
}

/* Record `r`'s content box, where its children are placed; inlined, as each layout of a box reads it. */
static inline __attribute__((always_inline)) tree_flow_t tree_content_flow(const tree_node_t *r)
{
    return (tree_flow_t) { .cx = r->x + tree_inset(r, 3), .cy = r->y + tree_inset(r, 0), .cw = r->w - tree_pad_sum(r, true), .ch = r->h - tree_pad_sum(r, false) };
}

/* Every shown child sized in the content box; a weight that wraps is as high as the width the layout before dealt it
 * makes it (none at first: one track), and tree_rewrapped() asks for the layout again where its share moved; another
 * wrapping row asks for it where its new width moves its tracks (tree_tracks_moved()). */
/* @cost O(nodes) per layout; nodes = the record's subtree, each child's subtree measured once per axis; bounded: tree_measure's walk is the subtree's */
static tree_flow_t tree_measure_kids(tree_node_t *r)
{
    tree_flow_t f = tree_content_flow(r);
    f.row = r->kind == TK_ROW;
    bool flow = tree_flows_along(r, f.row);
    for (uint16_t k = r->first; k != TREE_NONE; k = s_tree.n[k].next) {
        tree_node_t *q = &s_tree.n[k];
        if (!tree_shown(q)) continue;
        if (tree_repeat_measure(k, &f)) continue;   /* repeat: a TK_REPEAT measures its template once, its instances by index */
        if (tree_routed(q)) {   /* motion: a routed line is its parent's content box */
            q->x = (int16_t) f.cx;
            q->y = (int16_t) f.cy;
            q->w = (int16_t) f.cw;
            q->h = (int16_t) f.ch;
            continue;
        }
        int16_t dealt = q->w;
        q->w = (int16_t) tree_measure(k, true, f.cw);
        q->flags = (uint8_t) (q->flags & ~TF_GROW);
        if (flow && record_get_grow(q)) q->flags |= TF_GROW;
        if (!(q->flags & TF_WRAP)) {
            q->h = (int16_t) tree_measure(k, false, f.ch);
            continue;
        }
        bool rewraps = tree_rewraps(q, f.row && flow);
        s_tree_tracks_broke = false;
        q->h = (int16_t) tree_height_at(k, rewraps ? dealt : q->w, f.ch);
        if (!rewraps && tree_tracks_moved(k, dealt)) tree_relayout_from(r->parent);
    }
    return f;
}

/* at_place() on a record: its centre at `at`'s position of the box's content, which is LVGL's centre alignment plus
 * the offset at_offset() works out. */
static void tree_centre(tree_node_t *q, const tree_flow_t *f, int32_t dx, int32_t dy)
{
    q->x = (int16_t) (f->cx + f->cw / 2 - q->w / 2 + dx);
    q->y = (int16_t) (f->cy + f->ch / 2 - q->h / 2 + dy);
}

static void tree_at_place(tree_node_t *q, const tree_flow_t *f)
{
    int32_t dx, dy;
    at_offset(tree_lay(q)->at, f->cw, f->ch, &dx, &dy);
    tree_centre(q, f, dx, dy);
}

/* The next shown child after `k` its flow places, or TREE_NONE. */
/* @cost O(children) per call; bounded: skips hidden children and routed lines only */
static uint16_t tree_next_shown(uint16_t k)
{
    for (k = k == TREE_NONE ? TREE_NONE : s_tree.n[k].next; k != TREE_NONE && !tree_placed(&s_tree.n[k]); k = s_tree.n[k].next) {}
    return k;
}

/* A container's first shown child its flow places, or TREE_NONE. */
/* @cost O(children) per call; as tree_next_shown */
static uint16_t tree_first_shown(const tree_node_t *r)
{
    return r->first != TREE_NONE && tree_placed(&s_tree.n[r->first]) ? r->first : tree_next_shown(r->first);
}

/* A grid's children in turn, each with the cell grid_place() gives it. */
typedef struct {
    int row, column, placed_row, placed_column, span;
} tree_cells_t;

/* The grid's shown child after `k`, its first for TREE_NONE, and its cell in `cells`. */
/* @cost O(children) per call; as tree_next_shown; a whole walk visits each child once */
static uint16_t tree_cell_walk(const tree_node_t *r, uint16_t k, int columns, tree_cells_t *cells)
{
    k = k == TREE_NONE ? tree_first_shown(r) : tree_next_shown(k);
    if (k == TREE_NONE) return k;
    cells->span = tree_span(&s_tree.n[k], columns);
    grid_place(&cells->row, &cells->column, cells->span, columns, &cells->placed_row, &cells->placed_column);
    return k;
}

/* A child's place in its cell: at its start, its end, or centred, its margins `before` and `after` it. */
static int32_t tree_cell_offset(align_t fit, int32_t cell, int32_t size, int32_t before, int32_t after)
{
    if (fit == ALIGN_CENTER) return (cell - size) / 2 + (before - after) / 2;
    return fit == ALIGN_END ? cell - size - after : before;
}

/* Whether a row scrolls down alone, across its flow: a list's wrapping lines (tree_virt_add()). */
static bool tree_scrolls_across(const tree_node_t *r) { return r->kind == TK_ROW && (r->flags & (TF_SCROLL_X | TF_SCROLL_Y)) == TF_SCROLL_Y; }

/* A scroller's content across or down: its shown children's far edge with their margins from its content's start, the
 * offset already in it (lv_obj_get_scroll_right() and _bottom() read the objects' the same way); `at` adds none. */
/* @cost O(children) per layout; bounded: tree_next_shown skips hidden children only */
static int32_t tree_content_reach(const tree_node_t *record, const tree_flow_t *flow, bool down)
{
    int32_t reach = 0;
    for (uint16_t child_at = tree_first_shown(record); child_at != TREE_NONE; child_at = tree_next_shown(child_at)) {
        const tree_node_t *child = &s_tree.n[child_at];
        if (!tree_floats(child)) reach = LV_MAX(reach, (down ? child->y + child->h - flow->cy : child->x + child->w - flow->cx) + tree_margin(child, down ? 2 : 1));
    }
    return reach;
}

/* A scroller's content length on each axis it scrolls: `placed`, a flow's longest track, along its flow, else its
 * children's reach; a two-way one repaints whole where its other axis's moved (tree_relayout() compares the slot's). */
/* @cost O(children + areas x areas) per layout of a scroller and axis; as tree_content_reach and tree_invalidate */
static void tree_lengths_keep(tree_node_t *record, const tree_flow_t *flow, int32_t placed)
{
    for (int down = 0; down < 2; down++) {
        if (!(record->flags & (down ? TF_SCROLL_Y : TF_SCROLL_X))) continue;
        tree_scroll_t *axis = tree_axis(record, down);
        int32_t length = placed >= 0 && flow->row != down ? placed : tree_content_reach(record, flow, down);
        if (axis != &record->slot.scroller && axis->extent != length) s_tree_looks.invalidate(record, 0);
        axis->extent = (int16_t) length;
    }
}

/* A box's or a button's children at its content's start, as the objects stack them (a button centres its own text,
 * not its children), one with `at` where that puts it; an arc's centred, as lv_obj_center() puts them (shapes). */
/* @cost O(children) per layout */
static void tree_place_box(const tree_node_t *record, const tree_flow_t *flow)
{
    for (uint16_t child_at = record->first; child_at != TREE_NONE; child_at = s_tree.n[child_at].next) {
        tree_node_t *child = &s_tree.n[child_at];
        if (!tree_shown(child)) continue;
        if (tree_floats(child)) {
            tree_at_place(child, flow);
            continue;
        }
        if (record->kind == TK_ARC) {
            tree_centre(child, flow, 0, 0);
            continue;
        }
        child->x = (int16_t) flow->cx;
        child->y = (int16_t) flow->cy;
    }
}

/* A grid's placement: equal columns over the content's width, each shown child in the cell grid_place() gives it,
 * as wide as its cell where it stretches; then the rows (tree_grid_rows), each child as high as its row where it
 * stretches, else placed in the cell by the grid's alignment. A stretch is the cell's size whatever a bound says. The tracks start at the content's start. */
/* @cost O(nodes x depth) per layout; as tree_grid_rows; the children walked twice; bounded: tree_measure walks each child's subtree, together the grid's */
static void tree_place_grid(tree_node_t *r, const tree_flow_t *f)
{
    int columns = tree_lay(r)->columns;
    int32_t width[LUMILANG_GRID_MAX_COLS], height[LUMILANG_GRID_MAX_ROWS];
    tree_equal_tracks(f->cw, record_get_gap(r), columns, width);
    tree_cells_t widths = { 0 }, cells = { 0 };
    for (uint16_t k = tree_cell_walk(r, TREE_NONE, columns, &widths); k != TREE_NONE; k = tree_cell_walk(r, k, columns, &widths)) {
        tree_node_t *q = &s_tree.n[k];   /* widths first: a height may follow from one */
        if (tree_cell_fit(q, true) == ALIGN_STRETCH)
            q->w = (int16_t) (tree_tracks_span(width, widths.placed_column, widths.span, record_get_gap(r)) - tree_margin_sum(q, true));
    }
    int rows = tree_grid_rows((uint16_t) (r - s_tree.n), f->ch, height);
    for (uint16_t k = tree_cell_walk(r, TREE_NONE, columns, &cells); k != TREE_NONE; k = tree_cell_walk(r, k, columns, &cells)) {
        tree_node_t *q = &s_tree.n[k];
        int placed_row = LV_MIN(cells.placed_row, rows - 1);
        int32_t cell_w = tree_tracks_span(width, cells.placed_column, cells.span, record_get_gap(r)), cell_h = height[placed_row];
        q->h = (int16_t) (tree_cell_fit(q, false) == ALIGN_STRETCH ? cell_h - tree_margin_sum(q, false) : tree_measure(k, false, f->ch));
        q->x = (int16_t) (f->cx + tree_track_start(width, cells.placed_column, record_get_gap(r))
                          + tree_cell_offset(tree_cell_fit(q, true), cell_w, q->w, tree_margin(q, 3), tree_margin(q, 1)));
        q->y = (int16_t) (f->cy + tree_track_start(height, placed_row, record_get_gap(r))
                          + tree_cell_offset(tree_cell_fit(q, false), cell_h, q->h, tree_margin(q, 0), tree_margin(q, 2)));
    }
}

/* lv_flex's one-item fallback in a wrapping flow: a weight whose minimum alone is past the room is a track of its own,
 * at no length and with no share. Both passes over the tracks answer the same: the weight and the minimum stay. */
static bool tree_track_alone(tree_node_t *q, bool row, int32_t room)
{
    if (!record_get_grow(q) || tree_limit(q, row, false) <= room) return false;
    q->flags = (uint8_t) (q->flags & ~TF_GROW);
    if (row) q->w = 0;
    else q->h = 0;
    return true;
}

/* The track starting at `first` (lv_flex's find_track_end): children taken until one would not fit a wrapping flow,
 * a grow child counting its minimum; at least one child a track. */
/* @cost O(children) per track; each child read once over all the tracks of a layout; bounded: tree_next_shown skips hidden children only */
static tree_track_t tree_track(const tree_node_t *r, const tree_flow_t *f, uint16_t first, int32_t room)
{
    tree_track_t t = { .first = first, .end = TREE_NONE };
    bool wrap = r->flags & TF_WRAP;
    for (uint16_t k = first; k != TREE_NONE; k = tree_next_shown(k)) {
        tree_node_t *q = &s_tree.n[k];
        int32_t min = tree_limit(q, f->row, false);
        bool alone = wrap && !t.n && tree_track_alone(q, f->row, room);
        int32_t size = (q->flags & TF_GROW) ? min : f->row ? q->w : q->h;
        int32_t need = size + tree_margin_sum(q, f->row) + (t.n ? record_get_gap(r) : 0);
        if (wrap && t.n && t.fixed + need > room) { t.end = k; break; }
        t.fixed += need;
        if (q->flags & TF_GROW) t.grow += record_get_grow(q);
        t.cross = LV_MAX(t.cross, (f->row ? q->h : q->w) + tree_margin_sum(q, !f->row));
        t.n++;
        if (alone) { t.end = tree_next_shown(k); break; }
    }
    return t;
}

/* lv_flex's grow loop: each growing child in turn takes the rounded share, by its weight of the weights left, of what
 * is left of the track; one its bounds hold is fixed at the bound and the shares are worked out again without it. On
 * a display without antialiasing every share is the whole part of its weight of the room (UI-96). The track's
 * length along the flow. */
/* @cost O(children x children) per track; a pass over the track for every child a bound holds; bounded: tree_next_shown skips hidden children only */
static int32_t tree_grow_shares(const tree_flow_t *f, const tree_track_t *t, int32_t room)
{
    int32_t fixed = t->fixed;
    if (!t->grow) return fixed;
    for (uint16_t k = t->first; k != t->end; k = tree_next_shown(k))
        if (s_tree.n[k].flags & TF_GROW) fixed -= tree_limit(&s_tree.n[k], f->row, false);   /* the minimum counted in fixed */
    bool whole = !lv_display_get_antialiasing(surface_display());
    for (bool held_one = true; held_one;) {
        held_one = false;
        int32_t left = room - fixed, weights = 0;
        for (uint16_t k = t->first; k != t->end; k = tree_next_shown(k))
            if (s_tree.n[k].flags & TF_GROW) weights += record_get_grow(&s_tree.n[k]);
        int32_t whole_left = left, whole_weights = weights;
        for (uint16_t k = t->first; k != t->end; k = tree_next_shown(k)) {
            tree_node_t *q = &s_tree.n[k];
            if (!(q->flags & TF_GROW)) continue;
            int32_t share = whole ? whole_left * record_get_grow(q) / whole_weights : tree_round_closest(left * record_get_grow(q), weights);
            int32_t size = tree_bounded(q, f->row, share);
            if (size != share) {   /* fixed at its bound: no longer a share of the next pass */
                q->flags = (uint8_t) (q->flags & ~TF_GROW);
                fixed += size;
                held_one = true;
            }
            if (f->row) q->w = (int16_t) size; else q->h = (int16_t) size;
            weights -= record_get_grow(q);
            left -= size;
        }
    }
    return room;
}

/* Whether a share moved a wrapping weight's tracks: its height, and its row's where that reads them, were measured over
 * the width before, so the layout runs once more, as for a wrapped label (LVGL lays the weight out again at its share,
 * then the row around it). */
/* @cost O(children x nodes x depth) per track; each wrapping weight measured as tree_measure, its row as tree_content_moved; bounded: tree_next_shown skips hidden children only */
static void tree_rewrapped(const tree_flow_t *f, const tree_track_t *t)
{
    for (uint16_t child = t->first; child != t->end; child = tree_next_shown(child)) {
        const tree_node_t *weight = &s_tree.n[child];
        if (!tree_rewraps(weight, f->row) || !s_tree_relayout) continue;
        if (tree_measure(child, false, f->ch) != weight->h || tree_content_moved(weight->parent)) {
            tree_relayout_from(weight->parent);
            return;   /* the track's other weights ask over the same row */
        }
    }
}

static int32_t tree_cross_offset(align_t cross, int32_t track, int32_t size, int32_t before, int32_t after)
{
    if (cross == ALIGN_CENTER) return (((track + 1) & ~1) - size) / 2 + (before - after) / 2;
    return cross == ALIGN_END ? track - size - after : before;
}

/* One track placed: justify along the flow from `start`, each child across its track by `cross` at `track_at`. The
 * length the children took with the gaps between them: more than `extent` where clamped grow children overflow. */
/* @cost O(children) per track; bounded: tree_next_shown skips hidden children only */
static int32_t tree_place_track(const tree_node_t *r, const tree_flow_t *f, const tree_track_t *t, int32_t extent, int32_t start,
                                int32_t track_at, align_t cross)
{
    int32_t gap = 0;
    runs_place((align_t) (record_get_justify(r) & ~TREE_JUSTIFY_FLAGS), f->row ? f->cw : f->ch, extent, t->n, &start, &gap);
    gap += record_get_gap(r);
    int32_t from = start;
    for (uint16_t k = t->first; k != t->end; k = tree_next_shown(k)) {
        tree_node_t *q = &s_tree.n[k];
        int32_t before = tree_margin(q, f->row ? 0 : 3), after = tree_margin(q, f->row ? 2 : 1);
        int32_t place = track_at + tree_cross_offset(cross, t->cross, f->row ? q->h : q->w, before, after);
        int32_t at = start + tree_margin(q, f->row ? 3 : 0);
        q->x = (int16_t) (f->row ? at : place);
        q->y = (int16_t) (f->row ? place : at);
        start += (f->row ? q->w : q->h) + tree_margin_sum(q, f->row) + gap;
    }
    return t->n ? start - gap - from : 0;
}

/* The tracks' extent across the flow with the gaps between them, and how many there are. */
/* @cost O(children) per layout; as tree_track over the tracks; bounded: tree_track reads each child once over all tracks */
static int32_t tree_tracks_total(const tree_node_t *r, const tree_flow_t *f, uint16_t first, int32_t room, int32_t *count)
{
    int32_t total = 0;
    for (uint16_t head = first; head != TREE_NONE;) {
        tree_track_t t = tree_track(r, f, head, room);
        total += t.cross + (*count ? record_get_gap(r) : 0);
        (*count)++;
        head = t.end;
    }
    return total;
}

/* Every track placed in turn from `track_at`, the gap between them; the longest track's extent along the flow. */
/* @cost O(children) per layout; as tree_track, tree_grow_shares and tree_place_track over the tracks; bounded: each child is in one track */
static int32_t tree_place_tracks(const tree_node_t *r, const tree_flow_t *f, uint16_t first, int32_t room, int32_t start, int32_t track_at,
                                 int32_t track_gap, align_t cross)
{
    int32_t extent_max = 0;
    for (uint16_t head = first; head != TREE_NONE;) {
        tree_track_t t = tree_track(r, f, head, room);
        int32_t extent = t.grow ? tree_grow_shares(f, &t, room) : t.fixed;
        if (t.grow) tree_rewrapped(f, &t);
        int32_t placed = tree_place_track(r, f, &t, extent, start, track_at, cross);   /* a scroller's content: the children as placed */
        extent_max = LV_MAX(extent_max, LV_MAX(extent, placed));
        track_at += t.cross + track_gap;
        head = t.end;
    }
    return extent_max;
}

/* A scroller that is a list realised as it scrolls, measured: its window's first row lies where its item's line starts,
 * and its length is the whole list's (tree_virt_length()); NULL for any other record. */
/* @cost O(LUMILANG_VIRT_MAX) per call; as tree_virt_of, for a scroller alone */
static const tree_virt_t *tree_virt_measured(const tree_node_t *r)
{
    const tree_virt_t *v = (r->flags & (TF_SCROLL_X | TF_SCROLL_Y)) ? tree_virt_of((uint16_t) (r - s_tree.n)) : NULL;
    return v && v->pitch ? v : NULL;
}

/* List `v` on record `r` as virt_measure() leaves the objects' state: lines of `ipl` items `pitch` apart, the view's
 * extent along the scroll, the scroll range line by line or a whole number of views when paged (virt_extent()). */
/* @cost O(1) per call */
static lumilang_virt_state_t tree_virt_state(const tree_virt_t *v, const tree_node_t *r)
{
    bool down = !(r->flags & TF_SCROLL_X);
    int ipl = LV_MAX(1, v->ipl);
    lumilang_virt_state_t vt = { .pub = v->pub, .pitch = v->pitch, .items_per_line = ipl, .total_lines = (v->pub.items + ipl - 1) / ipl,
                              .max = v->slots, .wrap = v->wrap, .underfill_logged = v->logged,
                              .viewport = LV_MAX(1, (down ? r->h : r->w) - tree_pad_sum(r, !down)) };
    virt_extent(&vt, v->row);
    return vt;
}

/* A list realised as it scrolls: where its window's first line lies (virt_lead()) into `lead`, and its scroll range;
 * apart from the recursive layout, so the state stays off its frames. */
/* @cost O(1) per call */
__attribute__((noinline)) static int32_t tree_virt_place(const tree_virt_t *v, const tree_node_t *r, int32_t *lead)
{
    lumilang_virt_state_t vt = tree_virt_state(v, r);
    *lead = v->pub.real_n ? virt_lead(&vt, v->pub.view_first, v->pub.real_first) : 0;
    return vt.total_extent;
}

/* lv_flex's placement: the children broken into tracks (one unless `wrap`), the tracks placed across by `align`
 * (start when unstated, and start on a container hugging across its flow) with the gap between them, each child in its
 * track by `align` (centred when unstated, on lv_flex.c's even track), `justify` along the flow, from a content box a
 * scroller's offset moved (tree_layout()). Its longest track's extent; -1 for a list realised as it scrolls, which keeps
 * its whole length. */
/* @cost O(children) per layout; the children walked twice, once per pass over the tracks; bounded: tree_track reads each child once a pass */
/* @lv-obj-del D2b runs_gap: lv_obj_get_style_pad_column lv_obj_get_style_pad_row -> tree_place_flow */
/* @lv-obj-del D2b runs_track_place: lv_obj_get_style_height lv_obj_get_style_width lv_obj_get_style_flex_track_place -> tree_place_flow */
/* @lv-obj-del D2b runs_lay: lv_obj_get_content_coords lv_obj_get_style_flex_main_place lv_obj_get_style_flex_cross_place -> tree_place_flow */
static int32_t tree_place_flow(tree_node_t *record, const tree_flow_t *flow)
{
    int32_t room = flow->row ? flow->cw : flow->ch, cross_room = flow->row ? flow->ch : flow->cw;
    bool unstated = record_get_align(record) == 0xFF;
    align_t cross = unstated ? ALIGN_CENTER : (align_t) record_get_align(record);
    bool hugs_across = (flow->row ? record->h_spec : record->w_spec) == TS_HUG && !tree_layout_sizes(record, !flow->row);   /* as lv_flex reads w_layout */
    align_t tracks_place = unstated || hugs_across ? ALIGN_START : cross;
    int32_t count = 0;
    uint16_t first = tree_first_shown(record);
    int32_t total = tree_tracks_total(record, flow, first, room, &count);
    int32_t track_at = flow->row ? flow->cy : flow->cx, track_gap = 0;
    runs_place(tracks_place, cross_room, total, count, &track_at, &track_gap);
    track_gap += record_get_gap(record);
    const tree_virt_t *list = tree_virt_measured(record);
    int32_t lead = 0, start = flow->row ? flow->cx : flow->cy;
    if (list) {   /* the window's first line, down a wrapping list's lines; its length is the whole list's, not its window's reach */
        record_set_extent(record, (int16_t) LV_MIN(tree_virt_place(list, record, &lead), INT16_MAX));
        if (tree_scrolls_across(record)) track_at += lead;
        else start += lead;
    }
    int32_t placed = tree_place_tracks(record, flow, first, room, start, track_at, track_gap, cross);
    return list ? -1 : placed;
}

/* The content width a label of more than one line was given, kept for the next measure of its height: -1 for none,
 * since 0 is none yet, and a label laid out with no room wraps at every glyph as the object's does. Where it moves, the
 * height its parent measured read the width before, so the layout runs once more above it (its text is long to measure
 * again: no check that the height moved). */
/* @cost O(depth x depth) per call; as tree_relayout_from */
static void tree_wrap_keep(uint16_t at)
{
    const tree_node_t *r = &s_tree.n[at];
    if (r->kind != TK_LABEL || tree_text_lines(r) == 1 || !tree_wraps_at_box(r)) return;
    int32_t width = r->w - tree_pad_sum(r, true);
    int16_t kept = (int16_t) (width > 0 ? width : -1);
    if (s_tree.lay[record_get_layout(r) - 1].wrap_w == kept) return;
    s_tree.lay[record_get_layout(r) - 1].wrap_w = kept;
    if (tree_height_reads(at)) tree_relayout_from(r->parent);
}

/* A scroller's content moved by (dx, dy): each shown record under it, all it holds with it, but not what a scroll leaves
 * where the layout put it: a box's `at` child and a routed line a flow or a grid passes over (tree_measure_kids() lays
 * it on the box itself). The one place a scroller's offset reaches a box: a layout puts them down unscrolled and carries
 * them by -offset, a scroll step by the offset's change. (tree_shift() moves a record and repaints it: not this.) */
/* @cost O(nodes) per call; nodes = the scroller's subtree, walked once without recursion; bounded: the climb takes each record's parent once, as the descent did */
__attribute__((noinline)) static void tree_scroll_carry(uint16_t at, int32_t dx, int32_t dy)
{
    tree_node_t *nodes = s_tree.n;
    if (!(dx | dy) || !tree_scrolls(&nodes[at])) return;
    int exempt = nodes[at].kind == TK_ROW || nodes[at].kind == TK_COL ? TL_ROUTE : TL_AT;
    for (uint16_t child_at = nodes[at].first; child_at != TREE_NONE;) {
        tree_node_t *record = &nodes[child_at];
        if (tree_shown(record) && !(record->parent == at && record_get_layout(record) && (s_tree.lay[record_get_layout(record) - 1].flags & exempt))) {
            record->x = (int16_t) (record->x + dx);
            record->y = (int16_t) (record->y + dy);
            if (record->first != TREE_NONE) {
                child_at = record->first;
                continue;
            }
        }
        while (record->next == TREE_NONE && record->parent != at) record = &nodes[record->parent];
        child_at = record->next;
    }
}

/* @cost O(nodes x depth) per layout; nodes = the record's subtree, as tree_place_grid; a scroller's children once more per axis (tree_lengths_keep) and once to carry them */
static void tree_layout(uint16_t at)
{
    tree_node_t *r = &s_tree.n[at];
    tree_wrap_keep(at);
    if (r->first == TREE_NONE) return;
    tree_flow_t f = tree_measure_kids(r);
    int32_t placed = -2;   /* tree_lengths_keep(): a flow's longest track, -1 a list's own, -2 none */
    if (tree_grid(r)) tree_place_grid(r, &f);
    else if (tree_flows_along(r, f.row) && !tree_repeat_place_flow(r, &f)) placed = tree_place_flow(r, &f);   /* repeat: a flow holding a TK_REPEAT places its instances by pitch, from the unscrolled box */
    else tree_place_box(r, &f);
    bool scrolls = tree_scrolls(r);
    if (scrolls && placed != -1) tree_lengths_keep(r, &f, placed);
    for (uint16_t k = r->first; k != TREE_NONE; k = s_tree.n[k].next)
        if (tree_shown(&s_tree.n[k])) tree_layout(k);
    if (scrolls) {   /* its content box moved by its offsets */
        lv_point_t shift = tree_scroll_shift(r);
        tree_scroll_carry(at, -shift.x, -shift.y);
    }
}

/* A document root's box: its own size against its room (`fill` is the room), placed where it floats. The room is the
 * screen above the bar, or the whole glass for a layer (its slot keeps it: tree_container_follow). */
/* @cost O(nodes x depth) per layout; as tree_measure */
static void tree_root_size(void)
{
    tree_node_t *root = &s_tree.n[0];
    lv_area_t room = { 0, 0, surface_width() - 1, surface_height() - s_bar_inset - 1 };
    if (tree_contained(&s_tree)) room = surface_area();
    room.x1 += s_tree.page_shift;   /* a page drag: a layout while the finger is down keeps the screen under it */
    room.x2 += s_tree.page_shift;
    int32_t room_width = room.x2 - room.x1 + 1, room_height = room.y2 - room.y1 + 1;
    root->x = (int16_t) room.x1;
    root->y = (int16_t) room.y1;
    root->w = (int16_t) tree_measure(0, true, room_width);
    root->h = (int16_t) tree_measure(0, false, room_height);
    if (tree_floats(root)) tree_at_place(root, &(tree_flow_t) { .cx = room.x1, .cy = room.y1, .cw = room_width, .ch = room_height });
}

/* layers: each layer's scrim laid out over the panel (its box is the build's), then its sheet moved to its anchor: at the
 * panel's top where the layout put it, its centre on the panel's (each half rounded down), or its end at the panel's;
 * what it holds is laid out again from there. */
/* @cost O(layers x nodes x depth) per layout; layers <= LUMILANG_MAX_LAYERS, as tree_layout */
static void tree_layers_layout(void)
{
    if (!LUMILANG_DOC_LAYERS) return;
    for (uint16_t scrim = s_tree.n[0].next; scrim != TREE_NONE; scrim = s_tree.n[scrim].next) {
        tree_layout(scrim);
        const tree_node_t *over = &s_tree.n[scrim];
        tree_node_t *sheet = &s_tree.n[over->first];
        if (record_get_justify(sheet) == ALIGN_START) continue;
        bool centred = record_get_justify(sheet) == ALIGN_CENTER;
        sheet->x = (int16_t) (centred ? over->w / 2 - sheet->w / 2 : 0);
        sheet->y = (int16_t) (centred ? over->h / 2 - sheet->h / 2 : over->h - sheet->h);
        tree_layout(over->first);
    }
}

/* Every box worked out from the root's (a document's against the screen; an island's root holds its host's box), then
 * once more over what tree_relayout_from() asked for, since a height there was measured from a width that has moved
 * (LVGL lays out again the same way). A width that follows from such a height is not followed further. */
/* @cost O(nodes x depth) per layout; as tree_layout, twice at most; bounded: the layers' records are the tree's, counted in nodes */
static void tree_layout_twice(bool root_against_screen)
{
    s_tree_relayout = TREE_NONE;
    for (int pass = 0;; pass++) {
        if (root_against_screen) tree_root_size();
        tree_layout(0);
        tree_layers_layout();
        uint16_t from = s_tree_relayout;
        s_tree_relayout = 0;   /* no third pass: what the second moves is not asked for */
        if (pass || from == TREE_NONE) return;
        if (from) {
            tree_layout(from);
            return;
        }
    }
}

/* @cost O(nodes x depth) per layout; as tree_layout_twice */
static void tree_layout_all(void)
{
    LUMILANG_FRAME_STAMP(LUMILANG_FRAME_LAYOUT_BEGIN, 0, NULL);
    tree_layout_twice(true);
    LUMILANG_FRAME_STAMP(LUMILANG_FRAME_LAYOUT_END, 0, NULL);
}

static void tree_area(const tree_node_t *r, lv_area_t *a)
{
    lv_area_set(a, r->x, r->y, r->x + r->w - 1, r->y + r->h - 1);
}

/* An image record's scales in its box by its fit (picture_fit_scales()). */
static void tree_fit_scales(const tree_node_t *r, int32_t *scale_x, int32_t *scale_y)
{
    picture_fit_scales(r->w, r->h, LV_MAX((int32_t) record_get_picture(r)->header.w, 1), LV_MAX((int32_t) record_get_picture(r)->header.h, 1), tree_fit(r), scale_x, scale_y);
}

/* ---- motion: a picture its looks turn or scale ---- */

/* The turn an image record's looks keep for it (tlook_turn_t, ahead of its document's entries in its look block); NULL
 * for a record no look turns or scales. */
static const tlook_turn_t *tree_turn_of(const tree_node_t *r)
{
    if (!LUMILANG_IMAGE_TRANSFORM) return NULL;   /* the part is left out: no look turns a picture (tlook_turns()) */
    const tlook_t *l = r->kind == TK_IMAGE && record_get_look(r) ? s_tree.look[record_get_look(r) - 1] : NULL;
    return l && l->turns ? (const tlook_turn_t *) ((const char *) l + l->at_own) - 1 : NULL;
}

/* (float) v as the whole number the float holds, |v| <= 2^27: 24 bits, what is dropped rounded to nearest, ties to even. */
/* @cost O(1) per call; bounded: at most 4 bits are dropped */
static int32_t tree_float_whole(int32_t v)
{
    uint32_t magnitude = v < 0 ? 0u - (uint32_t) v : (uint32_t) v, dropped = 0;
    while (magnitude >> dropped >= 1u << 24) dropped++;
    if (dropped) {
        uint32_t half = 1u << (dropped - 1), rest = magnitude & ((1u << dropped) - 1u);
        magnitude >>= dropped;
        if (rest > half || (rest == half && (magnitude & 1u))) magnitude++;
        magnitude <<= dropped;
    }
    return v < 0 ? -(int32_t) magnitude : (int32_t) magnitude;
}

/* lround((`whole` x 2^27 - (`a` x `sine_a` - `b` x `sine_b`)) / 2^36): a freed picture's offset on one axis, where
 * `whole` 512ths less the half source pixel the whole-pixel pivot misses, turned (the sines of 2^27). The engine calls
 * no 64-bit routine (FMT-30): the sum is two 32-bit words, fixed_cross_wide()'s. */
static int32_t tree_turned_offset(int32_t whole, int32_t a, int32_t sine_a, int32_t b, int32_t sine_b)
{
    uint32_t turned_high, turned_low;
    fixed_cross_wide(a, sine_a, b, sine_b, &turned_high, &turned_low);
    uint32_t low = (uint32_t) whole << 27, high = (uint32_t) (whole >> 5) - turned_high - (low < turned_low);
    low -= turned_low;
    bool negative = (high & 0x80000000u) != 0;
    if (negative) high = ~high + (low == 0);
    int32_t rounded = (int32_t) ((high + 8u) >> 4);   /* + 2^35, >> 36: halves away from zero, as lround() */
    return negative ? -rounded : rounded;
}

/* What `object-position` adds to a centred picture drawn `size`: it puts the point at p % of the picture on the point at
 * p % of the box, as CSS does. `halved`: `fit: none`'s centring halves box and picture apart (picture_place()), which at
 * odd sizes is a px off the halved difference, so 0 and 100 % are exact only less the one that placed it. */
/* @cost O(1) per call; two axes */
static lv_point_t tree_object_offset(const tree_node_t *r, const int32_t size[2], bool halved)
{
    int32_t moved[2] = { 0, 0 };
    if (record_get_layout(r)) {
        const tree_lay_t *lay = &s_tree.lay[record_get_layout(r) - 1];
        const int32_t box[2] = { r->w, r->h }, tenths[2] = { lay->wrap_w, lay->object_y };
        for (int i = 0; i < 2; i++) {
            int32_t across = box[i] - size[i];
            if (tenths[i]) moved[i] = across * (500 + tenths[i]) / 1000 - (halved ? box[i] / 2 - size[i] / 2 : across / 2);
        }
    }
    return (lv_point_t) { moved[0], moved[1] };
}

/* How an image record's picture is drawn: its scales, pivot, turn and area. At rest by its fit about its corner
 * (tree_fit_scales(), picture_place()). Freed by a look (tlook_turn_put()): at its fit's scale times the look's about
 * its source's centre, turned, that centre where the fit drew it; the half source pixel LVGL's whole-pixel pivot
 * misses is carried turned and scaled in the offset (tree_turned_offset()), in whole numbers on 32-bit halves, the
 * sines of 2^27 as tree_float_whole() takes them from fixed_sine_q27(). */
/* @cost O(1) per call; bounded: tree_float_whole drops at most 4 bits */
static void tree_picture_place(const tree_node_t *r, lv_draw_image_dsc_t *draw)
{
    const tlook_turn_t *turn = tree_turn_of(r);
    lv_image_align_t fit = tree_fit(r);
    int32_t picture_width = LV_MAX((int32_t) record_get_picture(r)->header.w, 1), picture_height = LV_MAX((int32_t) record_get_picture(r)->header.h, 1);
    lv_area_t box;
    tree_area(r, &box);
    tree_fit_scales(r, &draw->scale_x, &draw->scale_y);
#ifdef LUMILANG_PAINT_CHECK   /* the host renders set it: a build without the part refused every picture its fit scales */
    assert(LUMILANG_IMAGE_TRANSFORM || (draw->scale_x == LV_SCALE_NONE && draw->scale_y == LV_SCALE_NONE));
#endif
    if (!LUMILANG_IMAGE_TRANSFORM) draw->scale_x = draw->scale_y = LV_SCALE_NONE;   /* the part is left out @req UI-208 */
    draw->rotation = 0;
    draw->pivot = (lv_point_t) { 0, 0 };
    const int32_t drawn[2] = { picture_width * draw->scale_x / LV_SCALE_NONE, picture_height * draw->scale_y / LV_SCALE_NONE };
    lv_point_t moved = tree_object_offset(r, drawn, fit == LV_IMAGE_ALIGN_CENTER && !(turn && turn->freed));   /* a freed one is centred by the difference below */
    if (!turn || (!turn->freed && picture_align_fits(fit))) {
        picture_place(&box, picture_width, picture_height, fit, draw->scale_x, moved, &draw->image_area);
        return;
    }
    draw->rotation = turn->rotation;
    draw->pivot = (lv_point_t) { (picture_width - 1) / 2, (picture_height - 1) / 2 };
    if (!turn->freed) {   /* `fit: none` at rest: where it lies, at the turn and the scale a look left it */
        draw->scale_x = draw->scale_y = turn->scale;
        picture_place(&box, picture_width, picture_height, fit, draw->scale_x, moved, &draw->image_area);
        return;
    }
    int32_t fit_x = draw->scale_x, fit_y = draw->scale_y;
    int32_t whole_x = ((r->w - picture_width * fit_x / LV_SCALE_NONE) / 2 + moved.x - draw->pivot.x) * 512 + (picture_width - 1) * fit_x;   /* the centre less the pivot, in 512ths */
    int32_t whole_y = ((r->h - picture_height * fit_y / LV_SCALE_NONE) / 2 + moved.y - draw->pivot.y) * 512 + (picture_height - 1) * fit_y;
    uint32_t high, low;
    fixed_multiply_signed(turn->scale, fit_x, &high, &low);
    fit_x = fixed_wide_floor(high, low, 8);
    fixed_multiply_signed(turn->scale, fit_y, &high, &low);
    fit_y = fixed_wide_floor(high, low, 8);
    int32_t missed_x = (picture_width - 1) & 1 ? fit_x : 0, missed_y = (picture_height - 1) & 1 ? fit_y : 0;   /* half a source pixel, in 512ths */
    int32_t steps = (turn->rotation * FX_STEPS + 5) / 10;   /* the turn in 1/4096 degrees, as fx_sin_d() rounds it */
    int32_t sine = tree_float_whole(fixed_sine_q27(steps)), cosine = tree_float_whole(fixed_sine_q27((steps + 90 * FX_STEPS) % FX_TURN));
    lv_point_t offset = { tree_turned_offset(whole_x, missed_x, cosine, missed_y, sine), tree_turned_offset(whole_y, missed_x, sine, missed_y, -cosine) };
    draw->scale_x = fit_x ? fit_x : 1;
    draw->scale_y = fit_y ? fit_y : 1;
    picture_place(&box, picture_width, picture_height, LV_IMAGE_ALIGN_TOP_LEFT, draw->scale_x, offset, &draw->image_area);
}

/* How far an image record's picture may draw past its box: nothing at its fit, whose box crops it (`cover` and `none`
 * as CSS's object-fit), else as far as a look's turn and scale about its pivot take it. */
/* @cost O(1) per call; as tree_picture_place */
static int32_t tree_fit_reach(const tree_node_t *r)
{
    if (!LUMILANG_IMAGE_TRANSFORM || r->kind != TK_IMAGE || !tree_picture_of(r)) return 0;   /* unscaled, a picture reaches no further than its box */
    const tlook_turn_t *turn = tree_turn_of(r);
    if (!turn || (!turn->freed && picture_align_fits(tree_fit(r)))) return 0;
    lv_draw_image_dsc_t draw;
    lv_area_t scaled;
    tree_picture_place(r, &draw);
    lv_image_buf_get_transformed_area(&scaled, r->w, r->h, draw.rotation, (uint16_t) draw.scale_x, (uint16_t) draw.scale_y, &draw.pivot);
    return LV_MAX(picture_box_reach(&scaled, r->w, r->h), 0);
}
