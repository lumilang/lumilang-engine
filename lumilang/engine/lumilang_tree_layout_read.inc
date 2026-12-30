/* POC, not for merge. The record path, what layout reads off a node beyond its sizes: `at`, a bound percent's
 * hundredths and px, a border's inset, a label's lines, overflow and reserved width, an image's fit, a grid's columns,
 * a child's cell and margins and a two-way scroller's other axis, kept in a block beside the records that state one; a
 * label's alignment, on its record. Included by lumilang_tree.inc ahead of the build. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* ------------------------------------------------------------------------------------------- what layout reads -- */

enum { TL_AT = 1, TL_AT_READS = 2, TL_ROWS_CONTENT = 4, TL_ROUTE = 8, TL_AT_EASED = 16 };
#define TREE_LINES_ANY 0xFF   /* a wrapping label with no `max-lines` */
_Static_assert(ALIGN_STRETCH <= 3 && ALIGN_CENTER <= 3, "a cell's alignment is held in two bits");

/* What only some records state: one block each, by tree_node_t.lay - 1. Compared whole (tree_box_differs). */
LUMILANG_UNPADDED_BEGIN
typedef struct tree_lay {
    uint32_t at;          /* at_pos()'s packed position */
    int16_t pct100[2];    /* width, height: a bound percent in hundredths but a bare 100 %; 0: none (a written one is its spec) */
    int16_t px[2];        /* values: the px a bound size adds to its percent ("50% - 8"); 0 on a written one */
    uint8_t flags;        /* TL_* */
    uint8_t columns;      /* a grid's column count, 1..LUMILANG_GRID_MAX_COLS; 0: not a grid */
    uint8_t place;        /* a grid's `justify` and `align` as its children's alignment in a cell: x | y << 2 */
    uint8_t cell;         /* a grid child's span, and its alignment in the cell: x << 4 | y << 6 */
    union {               /* by kind: a label's or an image's, or a container's */
        struct {
            uint8_t lines;        /* the most lines a label shows; 0: one; TREE_LINES_ANY: as many as its text wraps to */
            uint8_t overflow;     /* a label's LUMIVV_CLIP or LUMIVV_WRAP; 0: an ellipsis */
            uint8_t fit;          /* an image's `fit` as lv_image's alignment; 0: contained */
            uint8_t spare;
            int16_t wrap_w;       /* the width the last layout gave a label of more than one line; 0: none yet; an image's `object-position` x, as object_y */
        };
        tree_scroll_t other;      /* a two-way scroller's axis its slot does not hold */
    };
    int16_t margin[4];    /* `margin`: the room a row, col or grid keeps around the record; top, right, bottom, left */
    int16_t object_y;     /* an image's `object-position` in tenths of a percent from the centre (x: wrap_w); 0: centred */
} tree_lay_t;
LUMILANG_UNPADDED_END
_Static_assert(offsetof(tree_lay_t, wrap_w) + sizeof(int16_t) == offsetof(tree_lay_t, margin), "the union's first member covers it");
_Static_assert(sizeof(tree_lay_t) == 32, "a block's index scales by a shift, not a multiply");

static const tree_lay_t *tree_lay(const tree_node_t *r) { return record_get_layout(r) ? &s_tree.lay[record_get_layout(r) - 1] : NULL; }

/* The room kept on one side of the record, and on both sides of an axis. */
static int32_t tree_margin(const tree_node_t *r, int side) { return record_get_layout(r) ? s_tree.lay[record_get_layout(r) - 1].margin[side] : 0; }
static int32_t tree_margin_sum(const tree_node_t *r, bool horizontal)
{
    return horizontal ? tree_margin(r, 3) + tree_margin(r, 1) : tree_margin(r, 0) + tree_margin(r, 2);
}

/* Whether `at` takes the record out of its box's flow and measure (the objects' LV_OBJ_FLAG_FLOATING); in place where
 * a leaf asks (tree_rest()), else one copy (tree_floats()). */
LUMIV_INLINE bool tree_floats_in_place(const tree_node_t *record) { return record_get_layout(record) && (s_tree.lay[record_get_layout(record) - 1].flags & TL_AT); }
static bool tree_floats(const tree_node_t *record) { return tree_floats_in_place(record); }

static bool tree_scrolls(const tree_node_t *record) { return record->flags & (TF_SCROLL_X | TF_SCROLL_Y); }
static bool tree_scrolls_both(const tree_node_t *record) { return (record->flags & (TF_SCROLL_X | TF_SCROLL_Y)) == (TF_SCROLL_X | TF_SCROLL_Y); }

/* The axis a scroller's slot holds, which a drag moves: across where it scrolls across, else down; a two-way one's
 * is the axis it was last dragged along (tree_scroll_axis()), the other kept in its block (tree_layout_read()):
 * TREE_SLOT_ACROSS on its justify, which tree_spacing() sets with TF_SCROLL_X. */
static bool tree_scroll_down(const tree_node_t *record)
{
    return !(record->justify & TREE_SLOT_ACROSS);
}

/* A two-way scroller's offset and content length on the axis its slot does not hold. */
static tree_scroll_t *tree_other(const tree_node_t *record) { return &s_tree.lay[record_get_layout(record) - 1].other; }

/* A scroller's offset and content length across (`down` false) or down, on an axis it scrolls. */
LUMIV_INLINE tree_scroll_t *tree_axis(const tree_node_t *record, bool down)
{
    return tree_scroll_down(record) == down ? (tree_scroll_t *) &record->slot.scroller : tree_other(record);
}

/* How far a scroller's offsets move its content box across and down. */
static lv_point_t tree_scroll_shift(const tree_node_t *record)
{
    int32_t slot = record_get_scroll(record), other = tree_scrolls_both(record) ? tree_other(record)->scroll : 0;
    return tree_scroll_down(record) ? (lv_point_t) { other, slot } : (lv_point_t) { slot, other };
}

/* motion: whether the record is a routed line: over its parent's content, out of its flow, cells and measure, as
 * build_line_route() takes the line's object out of the layout at all of its parent. */
static bool tree_routed(const tree_node_t *r) { return record_get_layout(r) && (s_tree.lay[record_get_layout(r) - 1].flags & TL_ROUTE); }

/* Whether the record is a grid: a row whose `columns` apply_cols() took. */
static bool tree_grid(const tree_node_t *r) { return LUMILANG_GRID && record_get_layout(r) && s_tree.lay[record_get_layout(r) - 1].columns; }

/* A grid child's alignment in its cell on one axis, grid_cell_align()'s; ALIGN_STRETCH takes the cell's size. */
static align_t tree_cell_fit(const tree_node_t *r, bool horizontal)
{
    return (align_t) (record_get_layout(r) ? (s_tree.lay[record_get_layout(r) - 1].cell >> (horizontal ? 4 : 6)) & 3 : ALIGN_START);
}

/* Whether a grid stretches the record over its cell on this axis. */
static bool tree_stretched(const tree_node_t *r, bool horizontal)
{
    return r->parent != TREE_NONE && tree_grid(&s_tree.n[r->parent]) && tree_cell_fit(r, horizontal) == ALIGN_STRETCH;
}

/* The record's block, made at its first use; NULL with no room for one, and the document is built as objects. */
static tree_lay_t *tree_lay_make(tree_node_t *r)
{
    if (record_get_layout(r)) return &s_tree.lay[record_get_layout(r) - 1];
    tree_lay_t *lay = tree_block_add(&s_tree.lay, &s_tree.n_lay, &s_tree.cap_lay, sizeof *lay);
    if (lay) record_set_layout(r, s_tree.n_lay);
    return lay;
}

/* A line whose points a route gives it (line_is_route(), the objects' test) keeps that in its block. False: no room for one. */
static bool tree_route_read(ctx_t *c, tree_node_t *r, lumiv_t node)
{
    if (r->kind != TK_LINE || !line_is_route(c, node)) return true;
    tree_lay_t *lay = tree_lay_make(r);
    if (lay) lay->flags |= TL_ROUTE;
    return lay != NULL;
}

/* `at` on a record: the position apply_at() holds, read by the same at_pos(), and refused under a row, a col or a
 * grid as there. One that reads state is read again at a patch. False: no room for its block. */
/* @cost O(texts + instr) per node; as at_pos */
static bool tree_at_read(ctx_t *c, tree_node_t *r, lumiv_t node, int pkind)
{
    lumiv_t at = P(c, node, LUMIK_AT);
    if (!lumiv_ok(at) && (!GROUPS_AS_BOXES || pkind != TK_SHAPES)) return true;
    if (!lumiv_ok(at)) {   /* a group's box with no `at` is centred in it, as shape_at_box() places it */
        tree_lay_t *lay = tree_lay_make(r);
        if (!lay) return false;
        _Static_assert(50u * AT_UNIT <= 0xFFFFu, "a centre packs into at_pos()'s 16 bits a coordinate");
        lay->at = 50u * AT_UNIT << 16 | 50u * AT_UNIT;
        lay->flags |= TL_AT;
        return true;
    }
    if (pkind == TK_ROW || pkind == TK_COL) {
        at_refused(c);
        return true;
    }
    bool reads = false;
    uintptr_t pos = at_pos(c, at, repeat_i_of(c), repeat_total_of(c), &reads);
    tree_lay_t *lay = tree_lay_make(r);
    if (!lay) return false;
    lay->at = (uint32_t) pos;
    lay->flags |= TL_AT;
    if (reads) {
        lay->flags |= TL_AT_READS;
        r->flags |= TF_DYN;
        lumiv_t comp[2];
        (void) line_pt_comps(at, comp);
        if (lumiv_eased(comp[0]) || lumiv_eased(comp[1])) {   /* its sweep: tree_at_eased() */
            lay->flags |= TL_AT_EASED;
            s_tree.eased_at = true;
        }
    }
    return true;
}

/* The border width that applies on every side, which insets the content: `border-width`, or the no-ladder hairline
 * (hairline_if_no_ladder()'s 1 px border) the record's paint carries, read after its paint. */
/* @cost O(classes) per node; as tree_length */
static void tree_border_read(ctx_t *context, tree_node_t *record, lumiv_t node)
{
    int32_t border = tree_length(context, node, LUMIK_BORDER_WIDTH, record->kind == TK_INPUT);   /* read under a hairline too: a width from a param marks the record; a field's edge is 1 px */
    record_set_border(record, (uint8_t) (tree_hairline(record) ? LUMILANG_PX(1) : tree_clamp(0, border, UINT8_MAX)));
}

/* The border, and `text-align` on a label, which places its text in a box wider than it: kept in the label's `justify`,
 * which places no children. */
/* @cost O(classes) per node; as tree_length */
static void tree_box_read(ctx_t *context, tree_node_t *record, lumiv_t node)
{
    tree_border_read(context, record, node);
    if (record->kind != TK_LABEL) return;
    lumiv_t align = P(context, node, LUMIK_TEXT_ALIGN);
    record_set_justify(record, (uint8_t) (lumiv_is_str(align) ? text_align_of(align) : LV_TEXT_ALIGN_AUTO));
}

static lv_text_align_t tree_text_align(const tree_node_t *record) { return (lv_text_align_t) record_get_justify(record); }

/* `max-lines` and `text-overflow` on a label, build_label_text()'s reading by its label_lines_of() and
 * label_mode_of(); one line with an ellipsis, the default, needs no block. False: no room for its block. */
static bool tree_overflow_read(ctx_t *c, tree_node_t *r, lumiv_t node)
{
    if (r->kind != TK_LABEL) return true;
    lumiv_t overflow = P(c, node, LUMIK_TEXT_OVERFLOW), max_lines = P(c, node, LUMIK_MAX_LINES);
    if (!lumiv_ok(overflow) && !lumiv_ok(max_lines)) return true;
    int lines = label_lines_of(max_lines), mode = label_mode_of(overflow, lines);
    if (lines <= 1 && mode == LUMIVV_ELLIPSIS) return true;
    tree_lay_t *lay = tree_lay_make(r);
    if (!lay) return false;
    lay->overflow = (uint8_t) (mode == LUMIVV_ELLIPSIS ? 0 : mode);
    lay->lines = (uint8_t) (lines > 1 ? lines : lines == 0 && mode == LUMIVV_WRAP ? TREE_LINES_ANY : 0);
    return true;
}

/* A label's overflow as the objects' text holds it, and the most lines it shows (label_max_lines()'s height in
 * lines); 0 lines: no bound. */
static int tree_text_mode(const tree_node_t *r) { return record_get_layout(r) && s_tree.lay[record_get_layout(r) - 1].overflow ? s_tree.lay[record_get_layout(r) - 1].overflow : (int) LUMIVV_ELLIPSIS; }
static int tree_text_lines(const tree_node_t *r)
{
    int lines = record_get_layout(r) ? s_tree.lay[record_get_layout(r) - 1].lines : 0;
    return lines == TREE_LINES_ANY ? 0 : LV_MAX(lines, 1);
}

/* A label's `reserve`, else the wider end of a number bound with `min` and `max`: the width it keeps at every value,
 * its minimum as label_reserve() sets it, padding and border included, measured by the same reserve_width(). */
/* @cost O(depth) per node; as reserve_width and tree_font */
static void tree_reserve_read(ctx_t *c, tree_node_t *r, lumiv_t node)
{
    if (r->kind != TK_LABEL) return;
    char scratch[LUMILANG_TEXT_MAX];
    int32_t width = reserve_width(c, node, P(c, node, LUMIK_TEXT), tree_font(r), 0, scratch, sizeof scratch);
    int32_t chrome = 2 * (record_get_padding(r) + record_get_border(r));
    if (width >= 0) record_set_min_width(r, (int16_t) tree_clamp(0, width + chrome, INT16_MAX));
}

_Static_assert(LV_IMAGE_ALIGN_CENTER && LV_IMAGE_ALIGN_STRETCH && LV_IMAGE_ALIGN_COVER, "a kept fit is never 0");

/* An image's `fit`, read by the objects' image_fit_of(); contained, the default, needs no block. False: no room for
 * its block. */
static bool tree_fit_read(ctx_t *c, tree_node_t *r, lumiv_t node)
{
    lv_image_align_t fit = r->kind == TK_IMAGE ? image_fit_of(P(c, node, LUMIK_FIT)) : LV_IMAGE_ALIGN_CONTAIN;
    if (fit == LV_IMAGE_ALIGN_CONTAIN) return true;
    tree_lay_t *lay = tree_lay_make(r);
    if (!lay) return false;
    lay->fit = (uint8_t) fit;
    return true;
}

/* How an image record's picture lies in its box, as lv_image's alignment. */
static lv_image_align_t tree_fit(const tree_node_t *r)
{
    return record_get_layout(r) && s_tree.lay[record_get_layout(r) - 1].fit ? (lv_image_align_t) s_tree.lay[record_get_layout(r) - 1].fit : LV_IMAGE_ALIGN_CONTAIN;
}

static flow_t tree_flow_of(int kind) { return kind == TK_ROW ? FLOW_ROW : kind == TK_COL ? FLOW_COL : FLOW_NONE; }

/* A grid child's cell, apply_cell()'s reading: its span, and on each axis the cell's size where it states none or
 * `fill`, else the grid's alignment; a grid has no flow to grow along. `span` under anything else is refused as there.
 * False: no room for its block. */
static bool tree_cell_read(ctx_t *c, tree_node_t *r, lumiv_t node, flow_t parent_flow, const lumiv_t size[2])
{
    if (parent_flow != FLOW_GRID) {
        if (lumiv_ok(P(c, node, LUMIK_SPAN))) span_refused(c, parent_flow);
        return true;
    }
    if (tree_routed(r)) return true;   /* motion: a connector fills its grid outside the flow, it never takes a cell (SPEC section 5) */
    const tree_node_t *parent = &s_tree.n[r->parent];
    uint8_t columns = tree_lay(parent)->columns, place = tree_lay(parent)->place;   /* read ahead of the blocks moving */
    tree_lay_t *lay = tree_lay_make(r);
    if (!lay) return false;
    align_t fit_x = grid_cell_align(size[0], (align_t) (place & 3));
    align_t fit_y = grid_cell_align(size[1], (align_t) (place >> 2));
    lay->cell = (uint8_t) (grid_span_of(c, node, columns) | fit_x << 4 | fit_y << 6);
    record_set_grow(r, 0);
    if (fit_x == ALIGN_STRETCH && r->w_spec == TS_FILL) r->w_spec = TS_HUG;   /* its content until the cell stretches it */
    if (fit_y == ALIGN_STRETCH && r->h_spec == TS_FILL) r->h_spec = TS_HUG;
    return true;
}

/* Whether every child of `node` fits a grid of `columns`, hidden ones counted: what a later state can show never
 * needs a row past the bound (the objects count again at the rebuild a shown child takes). */
/* @cost O(children) per grid; the node's children */
static bool tree_grid_holds(ctx_t *c, lumiv_t node, int columns)
{
    int row = 0, column = 0, placed_row, placed_column;
    LUMIV_FOREACH(child, P(c, node, LUMIK_CHILDREN))
        if (!line_is_route(c, child)) grid_place(&row, &column, grid_span_of(c, child, columns), columns, &placed_row, &placed_column);
    return row + (column ? 1 : 0) <= LUMILANG_GRID_MAX_ROWS;
}

/* `columns` on a row: a grid, taken or refused by apply_cols(), its rows shares or content by grid_rows_content(), its
 * children's alignment by grid_align_of(); one as wide as its content is as wide as tree_grid_content() finds. False:
 * no room for its block, or a grid that could need more rows than the bound once a hidden child shows. */
/* @cost O(children x (texts + instr)) per node; as apply_cols and tree_grid_holds */
static bool tree_grid_read(ctx_t *context, tree_node_t *record, lumiv_t node, const char *type_name, flow_t parent_flow)
{
    if (record->kind > TK_COL || !lumiv_ok(P(context, node, LUMIK_COLUMNS))) return true;
    flow_t flow = tree_flow_of(record->kind);
    if (!LUMILANG_GRID && flow == FLOW_ROW) return tree_reason_once("part", "grid"), false;   /* the part is left out @req UI-208 */
    if (!LUMILANG_GRID) return true;   /* `columns` off a row is unread, as apply_cols() has it */
    int columns = 0, rows = 0;
    apply_cols(context, node, type_name, (unsigned) strlen(type_name), &flow, &columns, &rows);
    if (flow != FLOW_GRID) return true;
    if (!tree_grid_holds(context, node, columns)) return false;
    tree_lay_t *lay = tree_lay_make(record);
    if (!lay) return false;
    grid_wrap_refused(context, node);
    record->flags = (uint8_t) (record->flags & ~TF_WRAP);
    lay->columns = (uint8_t) columns;
    lay->place = (uint8_t) (grid_align_of(context, P(context, node, LUMIK_JUSTIFY)) | grid_align_of(context, P(context, node, LUMIK_ALIGN)) << 2);
    if (grid_rows_content(context, node, parent_flow)) lay->flags |= TL_ROWS_CONTENT;
    return true;
}

/* `margin`, as margin_kept() reads and refuses it. False: no room for its block. */
/* @cost O(1) per node; bounded: five keys */
static bool tree_margin_read(ctx_t *c, tree_node_t *r, lumiv_t node, const char *type_name, flow_t parent_flow)
{
    int32_t side[4];
    if (!margin_kept(c, node, type_name, parent_flow, record_get_grow(r) != 0, side)) return true;
    tree_lay_t *lay = tree_lay_make(r);
    if (!lay) return false;
    for (int side_index = 0; side_index < 4; side_index++) lay->margin[side_index] = (int16_t) tree_clamp(INT16_MIN, side[side_index], INT16_MAX);
    return true;
}

/* What layout reads off `node` into `r`'s block, after its sizes (`size`, as tree_sizes() read them). False: no room,
 * or a grid past the row bound. */
/* @cost O(children x (texts + instr)) per node; as tree_at_read and tree_grid_read */
static bool tree_layout_read(ctx_t *c, tree_node_t *r, lumiv_t node, int pkind, const lumiv_t size[2])
{
    tree_box_read(c, r, node);
    if (tree_scrolls_both(r) && !tree_lay_make(r)) return false;   /* a two-way scroller's other axis */
    tree_reserve_read(c, r, node);
    if (!tree_at_read(c, r, node, pkind) || !tree_route_read(c, r, node)
        || !tree_overflow_read(c, r, node) || !tree_fit_read(c, r, node)) return false;
    const char *type_name = TREE_KIND[r->kind].name;   /* its `type` as the document writes it: the word its kind was found by */
    flow_t parent_flow = r->parent != TREE_NONE && tree_grid(&s_tree.n[r->parent]) ? FLOW_GRID : tree_flow_of(pkind);
    return tree_cell_read(c, r, node, parent_flow, size) && tree_grid_read(c, r, node, type_name, parent_flow)
        && tree_margin_read(c, r, node, type_name, parent_flow);
}

/* A state change on a record whose layout reads state: an `at` read again. True when it moved, and the tree is laid
 * out again (patch_at() moves the one object; here every box is worked out again). */
/* @cost O(texts + instr) per record; as at_pos */
static bool tree_layout_patch(ctx_t *c, tree_node_t *r, lumiv_t node)
{
    if (!record_get_layout(r) || !(s_tree.lay[record_get_layout(r) - 1].flags & TL_AT_READS)) return false;
    tree_lay_t *lay = &s_tree.lay[record_get_layout(r) - 1];
    uint32_t pos = (uint32_t) at_pos(c, P(c, node, LUMIK_AT), repeat_i_of(c), repeat_total_of(c), NULL);
    if (pos == lay->at) return false;
    lay->at = pos;
    return true;
}
