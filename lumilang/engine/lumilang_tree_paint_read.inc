/* POC, not for merge. The record path, what paint reads off a node's classes beyond its colours, radius and font: a
 * border's colour, LVGL's two-stop ramp, the fill the paint kernel draws and `background-opacity`, read by the object
 * path's own class readers (lumilang_style.inc, lumilang_paint.inc) and kept in a block beside the records that state one.
 * Included by lumilang_tree.inc ahead of the reads; what is drawn of them is lumilang_tree_paint.inc's. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* -------------------------------------------------------------------------------------------- what paint reads -- */

enum { TP_BORDER_COLOR = 1, TP_HAIRLINE = 2 };   /* `border-color` stated; the no-ladder hairline is the border */

/* What only some records state: one block each, by tree_node_t.paint - 1. */
typedef struct tree_paint {
    lv_color_t border;      /* `border-color`; without TP_BORDER_COLOR the kind's own, as LVGL has it */
    lv_color_t ramp_to;     /* `gradient-to`: the far stop of LVGL's two-stop ramp over the record's fill */
    uint8_t ramp;           /* LV_GRAD_DIR_NONE, or the way that ramp runs */
    uint8_t flags;          /* TP_* */
#if LUMILANG_FILL
    paint_t *fill;          /* the paint kernel's recipe where a class states a fill key (apply_fill_to); NULL: LVGL's own fill */
#endif
} tree_paint_t;

/* @lv-obj-del FV1 paint_draw_callback: lv_obj_get_coords lv_obj_get_style_radius -> tree_paint_of */
static const tree_paint_t *tree_paint_of(const tree_node_t *record) { return record_get_paint(record) ? &s_tree.paint[record_get_paint(record) - 1] : NULL; }
static bool tree_hairline(const tree_node_t *record) { const tree_paint_t *paint = tree_paint_of(record); return paint && (paint->flags & TP_HAIRLINE); }

/* Whether the record's own fill is opaque where it paints: its paint's fill, else its colour. */
static bool tree_fill_opaque(const tree_node_t *record)
{
#if LUMILANG_FILL
    const tree_paint_t *paint = tree_paint_of(record);
    if (paint && paint->fill) return paint_covers(paint->fill);
#endif
    return record_get_background_opacity(record) >= LV_OPA_MAX;
}

/* Whether the record's own fill hides all that lies under its box: cache_opaque()'s question of a record. */
/* @lv-obj-del CA1 cache_opaque,paint_opaque: lv_obj_get_ext_draw_size*2 lv_obj_get_style_radius*2 lv_obj_get_style_bg_opa -> tree_fill_covers */
/* @lv-obj-del CA1 cache_opaque: lv_obj_get_style_bg_grad_dir lv_obj_get_style_bg_grad_opa lv_obj_get_style_bg_main_opa -> tree_fill_covers */
static bool tree_fill_covers(const tree_node_t *record) { return !record_get_radius(record) && tree_fill_opaque(record); }

/* The record's block, made at its first use; NULL with no room for one. */
static tree_paint_t *tree_paint_make(tree_node_t *record)
{
    if (record_get_paint(record)) return &s_tree.paint[record_get_paint(record) - 1];
    tree_paint_t *block = tree_block_add(&s_tree.paint, &s_tree.n_paint, &s_tree.cap_paint, sizeof *block);
    if (block) record_set_paint(record, s_tree.n_paint);
    return block;
}

/* The kinds whose box paints a border, a ramp or a fill a class states: a card (box, row, col, spacer), a button, a
 * label, whose box is its text's, and an arc, whose box lies behind its ring (SPEC.md section 5: a class paints the node
 * it is on); an image, a line and a polygon where a class of the document paints their box (tree_walk_paints()), as any object
 * takes apply_box_paint(). A card and a button start from a look of their kind; the others from none. A bar takes none. */
static bool tree_card(const tree_node_t *record) { return record->kind <= TK_SPACER; }
static bool tree_boxed(const tree_node_t *record) { return tree_card(record) || record->kind == TK_BUTTON; }
static bool tree_painted(const tree_node_t *record)
{
    return tree_boxed(record) || record->kind == TK_LABEL || record->kind == TK_ARC || ((s_tree.marks & TREE_BOX_PAINT) && (record->kind == TK_IMAGE || record->kind == TK_LINE || record->kind == TK_POLYGON));
}

/* Whether the record's object has a text colour of its own where the node states none: a card, a shapes group and a
 * button start from the theme's (s_box, container_defaults()), so no colour above passes through one. */
static bool tree_color_stops(const tree_node_t *record) { return tree_boxed(record) || record->kind == TK_SHAPES; }

/* The text colour a record hands to what is under it: its own, but a checked button that states a `color` hands down
 * the checked style's white, which outranks the class on the object while its caption keeps the class's. */
static lv_color_t tree_color_down(const tree_node_t *record)
{
    bool checked = record->kind == TK_BUTTON && (record->state & (TST_OWN_COLOR | TST_CHECKED)) == (TST_OWN_COLOR | TST_CHECKED);
    return checked ? lv_color_white() : record_get_color(record);
}

/* The card's colours and border order (s_box): white under a grey border drawn over the children. */
static lv_style_value_t tree_card_look(lv_style_prop_t property)
{
    if (property == LV_STYLE_BORDER_POST) return (lv_style_value_t) { .num = 1 };
    return (lv_style_value_t) { .color = lv_color_hex(property == LV_STYLE_BG_COLOR ? 0xFFFFFF : 0xE0E0E0) };
}

/* A look's `border-color` laid over the record (tlook_field_set). */
static void tree_border_set(tree_node_t *record, lv_color_t color)
{
    tree_paint_t *paint = tree_paint_make(record);
    if (!paint) return;
    paint->border = color;
    paint->flags |= TP_BORDER_COLOR;
}

#if LUMILANG_FILL
/* Whether a fill's recipe moved: what paint_draw() reads of it. */
static bool tree_fill_differs(const paint_t *was, const paint_t *now)
{
    return memcmp(&was->recipe, &now->recipe, sizeof was->recipe) || !lv_color_eq(was->ink, now->ink) || was->opacity != now->opacity
        || !lv_color_eq(was->stop[0], now->stop[0]) || !lv_color_eq(was->stop[1], now->stop[1]) || !lv_color_eq(was->stop[2], now->stop[2]);
}
#endif

/* What the classes of one record say, read in order. */
typedef struct {
    tree_paint_t keys;
    paint_t *spare;     /* the read before's fill, reset: the first class stating a fill takes it */
    lumiv_t opacity;       /* `background-opacity` of the last class stating it */
    bool coloured;      /* a class states `background-color` */
} tree_paint_read_t;

enum { TPC_NONE, TPC_BOX, TPC_FILL };   /* what a class states of the paint keys: none; a colour, its opacity or a ramp; a fill key */

/* What a class states of the keys tree_paint_class() reads, in one pass over it and over its size classes' patches: a
 * fill key (fill_states()'s answer), else a colour, its opacity or a ramp, else none, as most classes of a text. */
/* @cost O(keys) per class; keys <= 48, as fill_states; bounded: the outer loop is the class and its six size classes' patches, whose keys are counted in keys */
static int tree_class_paints(lumiv_t style, lumiv_t when)
{
    int states = TPC_NONE;
    for (int patch = -1; patch < (lumiv_ok(when) ? N_CLASSES : 0); patch++) {
        lumiv_t body = patch < 0 ? style : lumiv_get(when, LUMIK_CLASS_FIRST + patch);
        LUMIV_FOREACH(value, body) {
            int key = lumiv_key(value);
#if LUMILANG_FILL
            if ((key >= LUMIK_GRADIENT_SHAPE && key <= LUMIK_FILL_BLUR) || key == LUMIK_FILL_GLOW_AT) return TPC_FILL;
#endif
            if (key == LUMIK_BACKGROUND_COLOR || key == LUMIK_BACKGROUND_OPACITY || key == LUMIK_GRADIENT_TO) states = TPC_BOX;
        }
    }
    return states;
}

/* One class onto the read, over an earlier class's, as apply_style_obj() lays it on the object: a class with a fill key
 * goes to the paint kernel (apply_fill_to, as apply_fill), else its `gradient-to` is LVGL's ramp (apply_gradient_read,
 * as apply_grad_style); the no-ladder hairline where a card colour has no border (hairline_wanted). */
/* @cost O(keys) per class; keys <= 48, as apply_fill_to */
static void tree_paint_class(ctx_t *context, lumiv_t style, tree_paint_read_t *read)
{
    lumiv_t when = lumiv_get(style, LUMIK_WHEN), value;
    int states = tree_class_paints(style, when);
    if (states == TPC_NONE) return;
    lv_color_t to;
    lv_grad_dir_t direction;
#if LUMILANG_FILL
    if (states == TPC_FILL) {
        if (!read->keys.fill) read->keys.fill = read->spare ? read->spare : paint_new();
        if (read->keys.fill) apply_fill_to(context, read->keys.fill, style, when);
    } else
#endif
    {
        apply_gradient_read(context, style, when, &to, &direction);
        if (direction != LV_GRAD_DIR_NONE) {
            read->keys.ramp_to = to;
            read->keys.ramp = (uint8_t) direction;
        }
    }
    if (lumiv_ok(value = patched_in(context, style, when, LUMIK_BACKGROUND_COLOR))) {
        read->coloured = true;
        bool card = hairline_wanted(lumiv_vocab(value)) && !lumiv_ok(patched_in(context, style, when, LUMIK_BORDER_WIDTH));   /* hairline_if_no_ladder()'s tests */
#if LUMILANG_FILL
        card = card && !lumiv_ok(patched_in(context, style, when, LUMIK_FILL_GLOW));
#endif
        if (card) read->keys.flags |= TP_HAIRLINE;
    }
    if (lumiv_ok(value = patched(context, style, LUMIK_BACKGROUND_OPACITY))) read->opacity = value;
}

/* apply_styles()' end: `background-opacity` of the last class stating it holds over a later class's opaque colour; a
 * card or a button with an opacity and no colour shows its kind's own colour; a fill keeps the opacity and the box
 * draws no LVGL fill under it (paint_settle). The record's `bg_opa`. */
static lv_opa_t tree_paint_opacity(ctx_t *context, tree_node_t *record, tree_paint_read_t *read)
{
    lv_opa_t box_opacity = lumiv_ok(read->opacity) ? opa_of_percent(lumiv_int(read->opacity, 100)) : record_get_background_opacity(record);
    if (lumiv_ok(read->opacity) && !read->coloured && (record->kind == TK_ARC || record->kind == TK_LABEL)) box_opacity = LV_OPA_TRANSP;   /* an arc's or a label's ground is its `background-color`'s; an opacity alone colours none (DEC-265 3) */
    else if (lumiv_ok(read->opacity) && !read->coloured)
        record_set_background(record, tree_card(record) ? tree_card_look(LV_STYLE_BG_COLOR).color : token_by_id(LUMIVV_SURFACE_2));
#if LUMILANG_FILL
    if (read->keys.fill) {
        paint_settle_in(context, read->keys.fill, lumiv_ok(read->opacity) ? box_opacity : LV_OPA_COVER);
        record_set_background(record, read->keys.fill->stop[0]);
        box_opacity = LV_OPA_TRANSP;
    }
#endif
    return box_opacity;
}

/* The read written to the record's block (made where it states a key); whether what is drawn moved. */
static bool tree_paint_store(tree_node_t *record, const tree_paint_t *was, const tree_paint_t *now, bool moved)
{
    bool stated = now->flags || now->ramp != LV_GRAD_DIR_NONE;
#if LUMILANG_FILL
    stated |= now->fill != NULL;
#endif
    if (!stated && !record_get_paint(record)) return moved;
    tree_paint_t *block = tree_paint_make(record);
    if (!block) {
#if LUMILANG_FILL
        if (now->fill && !was->fill) free(now->fill);
#endif
        return moved;
    }
    *block = *now;
    return moved || !lv_color_eq(was->border, now->border) || !lv_color_eq(was->ramp_to, now->ramp_to) || was->ramp != now->ramp
        || was->flags != now->flags;
}

/* A bar's or a slider's no-ladder hairline: apply_box_paint() puts hairline_if_no_ladder()'s border on any object a class
 * gives a card colour with no border, a valued kind's track too. Records take that flag alone off the classes, as
 * tree_paint_class() reads it; the track's colours stay the reading's (tree_draw_reading()). Whether it moved. */
/* @cost O(cls x keys) per node; cls <= 8 (LUMILANG_NODE_CLASSES), keys <= 48, as tree_paint_keys */
static bool tree_reading_hairline(ctx_t *context, tree_node_t *record, lumiv_t node)
{
    if (record->kind != TK_SLIDER && record->kind != TK_BAR) return false;
    tree_paint_t was = record_get_paint(record) ? s_tree.paint[record_get_paint(record) - 1] : (tree_paint_t) { .ramp = LV_GRAD_DIR_NONE }, now = was;
    now.flags &= (uint8_t) ~TP_HAIRLINE;
    resolve_node_classes(context, node);
    for (int class_index = 0; class_index < context->n_cls; class_index++) {
        lumiv_t style = cls_node(context, class_index), when = lumiv_get(style, LUMIK_WHEN), value = patched_in(context, style, when, LUMIK_BACKGROUND_COLOR);
        bool card = lumiv_ok(value) && hairline_wanted(lumiv_vocab(value)) && !lumiv_ok(patched_in(context, style, when, LUMIK_BORDER_WIDTH));
#if LUMILANG_FILL
        card = card && !lumiv_ok(patched_in(context, style, when, LUMIK_FILL_GLOW));
#endif
        if (card) now.flags |= TP_HAIRLINE;
    }
    return tree_paint_store(record, &was, &now, false);
}

/* The paint keys apply_styles() takes off a node's classes beyond its colours, radius and font: a border's colour, a
 * ramp, a fill and `background-opacity`, each class in order and the last one stating a key winning it. Whether what
 * is drawn moved. */
/* @cost O(cls x keys) per node; cls <= 8 (LUMILANG_NODE_CLASSES), keys <= 48, as apply_styles */
static bool tree_paint_keys(ctx_t *context, tree_node_t *record, lumiv_t node)
{
    if (!tree_painted(record)) return tree_reading_hairline(context, record, node);
    tree_paint_t was = record_get_paint(record) ? s_tree.paint[record_get_paint(record) - 1] : (tree_paint_t) { .ramp = LV_GRAD_DIR_NONE };
    tree_paint_read_t read = { .keys = { .ramp = LV_GRAD_DIR_NONE }, .opacity = lumiv_none() };
#if LUMILANG_FILL
    paint_t fill_was;
    if (was.fill) {   /* a fill is read whole each time: an earlier class's keys never carry over */
        fill_was = *was.fill;
        paint_reset(was.fill);
        read.spare = was.fill;
    }
#endif
    lumiv_t value = tree_key(context, node, LUMIK_BORDER_COLOR);
    if (lumiv_ok(value)) {
        read.keys.border = token_of(value);
        read.keys.flags |= TP_BORDER_COLOR;
    }
    resolve_node_classes(context, node);
    for (int class_index = 0; class_index < context->n_cls; class_index++) tree_paint_class(context, cls_node(context, class_index), &read);
    if (record->kind == TK_LABEL) read.keys.flags &= (uint8_t) ~TP_HAIRLINE;   /* a label is text, not a card: no hairline stands in for its depth (UI-11) */
    lv_opa_t box_opacity = tree_paint_opacity(context, record, &read);
    bool moved = box_opacity != record_get_background_opacity(record);
    record_set_background_opacity(record, box_opacity);
#if LUMILANG_FILL
    if (was.fill && !read.keys.fill) free(was.fill);   /* no class states a fill now */
    moved |= read.keys.fill ? !was.fill || tree_fill_differs(&fill_was, read.keys.fill) : was.fill != NULL;
#endif
    return tree_paint_store(record, &was, &read.keys, moved);
}

/* The blocks from `from` on let go of. */
/* @cost O(blocks) per cut; blocks <= the records that state a paint key */
static void tree_paint_cut(uint16_t from)
{
#if LUMILANG_FILL
    for (uint16_t at = from; at < s_tree.n_paint; at++) free(s_tree.paint[at].fill);
#endif
    s_tree.n_paint = from;
}
