#pragma once
/* What a style class paints onto a widget, the value a node's classes leave for one paint key, and the
 * style-refresh batching a build runs inside. A part of lumilang.c. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* --------------------------------------------------------------- styles --- */

/* @req HW-33 @req UI-101. The keypad's focus ring, `fg`, opaque, drawn inside the node's own box so no clip cuts it:
 * 0.6 mm and at least 2 px (whole pixels: no grey on e-paper), 1.2 mm while a slider is edited or a key is held.
 * On 1-bit glass a `bg` band of the same width sits inside it on a node whose fill is not paper (ring_band_draw). */
#define RING_PAPER_GAP 64   /* brightness steps (0..255) a fill must be from paper before the ring needs its band */
static lv_style_t s_ring, s_ring_edit;
static bool s_ring_ready, s_ring_seen = true, s_ring_hold;

static int32_t ring_width(bool edited)
#if LUMILANG_RECORDS
{
    int32_t width = mm_milli_px(edited || s_ring_hold ? 1200 : 600);
    return width < 2 ? 2 : width;
}

/* The ring's width: 1.2 mm while a slider is edited or a key is held, else 0.6 mm; whole pixels, at least 2. */
static int32_t ring_width(bool edited)
{
    return ring_px(edited || s_ring_hold ? 1200 : 600);
}
#else
{
    int32_t width = mm_milli_px(edited || s_ring_hold ? 1200 : 600);
    return width < 2 ? 2 : width;
}
#endif

static void ring_set(lv_style_t *st, int32_t w, lv_color_t c)
{
    lv_style_set_outline_width(st, w);
    lv_style_set_outline_pad(st, -w);
    lv_style_set_outline_opa(st, s_ring_seen ? LV_OPA_COVER : LV_OPA_TRANSP);
    lv_style_set_outline_color(st, c);
}

static void ring_values(void)
{
    lv_color_t foreground = token_by_id(LUMIVV_FG);   /* the theme of the document being built */
    ring_set(&s_ring, ring_width(false), foreground);
    ring_set(&s_ring_edit, ring_width(true), foreground);
}

/* Restyles every node wearing the ring: for a change after the build, not once per node. */
static void ring_paint(void)
{
    ring_values();
    lv_obj_report_style_change(&s_ring);
    lv_obj_report_style_change(&s_ring_edit);
}

/* The fill a focused node shows against: its own or its nearest opaque ancestor's, else the page.
 * @cost O(depth) per draw; depth <= LUMILANG_MAX_DEPTH */
static lv_color_t ring_fill(lv_obj_t *node)
{
    for (; node; node = lv_obj_get_parent(node)) {
        if (lv_obj_get_style_bg_opa(node, LV_PART_MAIN) >= LV_OPA_50) return lv_obj_get_style_bg_color(node, LV_PART_MAIN);
    }
    return token_by_id(LUMIVV_BG);
}

/* Shrinks the caller's `box`, the ring's own, to the band's place. `paper` is const: copied, it cost the host build two saved registers on every DRAW_POST. */
static void ring_band_in(lv_layer_t *layer, lv_area_t *box, int32_t radius, int32_t width, const lv_color_t paper)
{
    lv_draw_rect_dsc_t band;
    lv_draw_rect_dsc_init(&band);
    band.bg_opa = LV_OPA_TRANSP;
    band.border_opa = LV_OPA_COVER;
    band.border_color = paper;
    band.border_width = width;
    band.border_side = LV_BORDER_SIDE_FULL;
    band.radius = radius >= LV_RADIUS_CIRCLE ? LV_RADIUS_CIRCLE : LV_MAX(radius - width, 0);
    box->x1 += width;
    box->y1 += width;
    box->x2 -= width;
    box->y2 -= width;
    lv_draw_rect(layer, &band, box);
}

/* Draws inside the node's own box, so the state change dirties no more than the ring did.
 * @cost O(depth) per draw of a focused node; depth <= LUMILANG_MAX_DEPTH */
static void ring_band_draw(lv_event_t *event)
{
#if !LUMILANG_RECORDS
    lv_obj_t *node = lv_event_get_target_obj(event);
    int32_t width = lv_obj_get_style_outline_width(node, LV_PART_MAIN);
    if (!lv_obj_has_state(node, LV_STATE_FOCUS_KEY) || width <= 0 || lv_obj_get_style_outline_opa(node, LV_PART_MAIN) == LV_OPA_TRANSP) return;
#endif
    lv_color_t paper = token_by_id(LUMIVV_BG);
    if (LV_ABS((int) lv_color_brightness(ring_fill(node)) - (int) lv_color_brightness(paper)) < RING_PAPER_GAP) return;
    int32_t radius = lv_obj_get_style_radius(node, LV_PART_MAIN);
    lv_area_t box;
    lv_obj_get_coords(node, &box);
    ring_band_in(lv_event_get_layer(event), &box, radius, width, paper);
}

static void focus_ring(lv_obj_t *o)
{
    if (!s_ring_ready) {
        s_ring_ready = true;
        lv_style_init(&s_ring);
        lv_style_init(&s_ring_edit);
    }
    ring_values();
    /* FOCUS_KEY too: the theme's blue ring sits there, and a more specific selector is what outranks it. */
    lv_obj_add_style(o, &s_ring, LV_PART_MAIN | LV_STATE_FOCUSED | LV_STATE_FOCUS_KEY);
    lv_obj_add_style(o, &s_ring_edit, LV_PART_MAIN | LV_STATE_FOCUSED | LV_STATE_FOCUS_KEY | LV_STATE_EDITED);
    if (lumilang_theme_cfg()->display == LUMILANG_DISPLAY_MONO) lv_obj_add_event_cb(o, ring_band_draw, LV_EVENT_DRAW_POST, NULL);
}

static bool hairline_wanted(int background_word)
{
    if (lumilang_theme_has_ladder()) return false;
    if (background_word == LUMIVV_FREE || background_word == LUMIVV_HEX) return false;
    return background_word != LUMIVV_BG;                  /* the page is not a card */
}

/* Depth is a tint, and a panel with no `surface-2` has none. The substitute is a
 * hairline, put on HERE because a document that had to know its panel would not
 * be a LumiLang document. Skipped if the document set a border. @req UI-11 */
#if LUMILANG_RECORDS
static bool hairline_wanted(const ctx_t *context, lumiv_t style, lumiv_t when, int background_word)
{
    if (lumilang_theme_has_ladder()) return false;
    if (background_word == LUMIVV_FREE || background_word == LUMIVV_HEX) return false;
    if (background_word == LUMIVV_BG) return false;                  /* the page is not a card */
    if (lumiv_ok(style) && lumiv_ok(patched_in(context, style, when, LUMIK_BORDER_WIDTH))) return false;
#if LUMILANG_FILL
    if (lumiv_ok(patched_in(context, style, when, LUMIK_FILL_GLOW))) return false;   /* a glow is light, not a card */
#endif
    return true;
}

#endif
static void hairline_if_no_ladder(const ctx_t *c, lv_obj_t *o, lumiv_t st,
                                  lumiv_t when, int bg_vocab)
{
    if (!hairline_wanted(bg_vocab)) return;
    if (text_is(o)) return;   /* a label node is text, not a card */
#if LUMILANG_RECORDS
    if (!hairline_wanted(c, st, when, bg_vocab)) return;
#else
    if (lumiv_ok(st) && lumiv_ok(patched_in(c, st, when, LUMIK_BORDER_WIDTH))) return;
#if LUMILANG_FILL
    if (lumiv_ok(patched_in(c, st, when, LUMIK_FILL_GLOW))) return;   /* a glow is light, not a card */
#endif
#endif
    lv_obj_set_style_border_width(o, LUMILANG_PX(1), LV_PART_MAIN);
    lv_obj_set_style_border_color(o, token_by_id(LUMIVV_OUTLINE), LV_PART_MAIN);
    lv_obj_set_style_border_opa(o, LV_OPA_COVER, LV_PART_MAIN);
}

/* One list, so the writer below and count_ignored_styles() cannot disagree
 * about what a class may say. lumilang/test_lumilang.py holds them equal. @req UI-19
 */
static const unsigned char STYLE_PAINT_ID[] = {
    LUMIK_BACKGROUND_COLOR, LUMIK_BACKGROUND_OPACITY, LUMIK_WHILE, LUMIK_GRADIENT_TO, LUMIK_GRADIENT_DIRECTION, LUMIK_COLOR,
    LUMIK_TINT, LUMIK_BORDER_COLOR, LUMIK_BORDER_WIDTH, LUMIK_BORDER_RADIUS,
    LUMIK_PADDING, LUMIK_OPACITY, LUMIK_FONT,
    LUMIK_ARC_COLOR, LUMIK_TRACK_COLOR, LUMIK_ARC_WIDTH, LUMIK_FROM, LUMIK_TO, LUMIK_ARC_KNOB,
    LUMIK_ARC_MODE,
    LUMIK_SCALE_COLOR, LUMIK_SCALE_WIDTH, LUMIK_SCALE_TICK_LENGTH,
    LUMIK_STROKE_COLOR, LUMIK_STROKE_WIDTH, LUMIK_FILL_COLOR,
    LUMIK_GRADIENT_SHAPE, LUMIK_GRADIENT_VIA, LUMIK_GRADIENT_VIA_AT, LUMIK_FILL_DITHER, LUMIK_FILL_GRAIN, LUMIK_FILL_SEED, LUMIK_FILL_PATTERN,
    LUMIK_FILL_LEVEL, LUMIK_FILL_PITCH, LUMIK_FILL_ANGLE, LUMIK_FILL_JITTER, LUMIK_FILL_ALPHA, LUMIK_FILL_COUNT, LUMIK_FILL_GLOW, LUMIK_FILL_BLUR,
    LUMIK_FILL_GLOW_AT, LUMIK_SHADOW_X, LUMIK_SHADOW_Y, LUMIK_SHADOW_BLUR, LUMIK_SHADOW_SPREAD, LUMIK_SHADOW_COLOR, LUMIK_SHADOW_OPACITY,
};
#define N_STYLE_PAINT (sizeof(STYLE_PAINT_ID) / sizeof(STYLE_PAINT_ID[0]))

/* A class key that is neither paint nor layout: read into the build context
 * and inherited by the subtree, costing no lv_style_t property at all.
 * @req UI-37 */
static const unsigned char STYLE_CTX_ID[] = {
    LUMIK_ROUTE_GAP, LUMIK_CLIP,
};
#define N_STYLE_CTX (sizeof(STYLE_CTX_ID) / sizeof(STYLE_CTX_ID[0]))

/* @cost O(ids) per call; ids <= 48, the longest list passed (STYLE_PAINT_ID is 48) */
static bool key_in(const unsigned char *ids, size_t n, int key)
{
    for (size_t i = 0; i < n; i++)
        if (ids[i] == key) return true;
    return false;
}

/* @cost O(ids) per call; two fixed lists, 48 and 2 ids, as key_in */
static bool is_style_paint_key(int key)
{
    return key_in(STYLE_PAINT_ID, N_STYLE_PAINT, key) || key_in(STYLE_CTX_ID, N_STYLE_CTX, key);
}

/* `*direction` is LV_GRAD_DIR_NONE, and `*to` unset, where the class states no ramp or the panel draws it flat. The handles are const: copied, they cost the host build two moves a class. */
static void apply_gradient_read(ctx_t *c, const lumiv_t st, const lumiv_t when, lv_color_t *to, lv_grad_dir_t *direction)   // namecheck: ok lumilang/test_lumilang.py reads the paint path in this shape
{
    *direction = LV_GRAD_DIR_NONE;
    lumiv_t stated = patched_in(c, st, when, LUMIK_GRADIENT_TO);
    if (!lumiv_ok(stated)) return;

    /* A panel with only its inks (1-bit, fixed palette) has no value between them, so the ramp is a flat fill
     * there and SPEC.md section 10 requires that be named, not taken quietly.
     * `grey` keeps it - it has levels to spend. @req UI-40 */
    if (lumilang_theme_inks_only()) {
        LUMILOG(W, 55, "gradient-to: this panel has no ramp to draw; "
                      "the fill is flat");
#if LUMILANG_RECORDS
        context->rep->ignored_props++;
#else
        c->rep->ignored_props++;
#endif
        return;
    }

    lumiv_t axis = patched_in(c, st, when, LUMIK_GRADIENT_DIRECTION);
    *to = token_of(stated);
    *direction = lumiv_ok(axis) && lumiv_vocab(axis) == LUMIVV_TO_BOTTOM ? LV_GRAD_DIR_VER : LV_GRAD_DIR_HOR;
}

/* A two-stop fill gradient, written as `bg_grad_color`/`bg_grad_dir` - style
 * values - rather than the `bg_grad` descriptor LVGL would have to own, which
 * is what holds the cost to two properties on the object. On a `bar` or
 * `slider` it paints the INDICATOR, the fill whose extent is the value; `background-color`
 * goes on painting the box behind it (SPEC.md section 5). @req UI-40 */
static void apply_grad_style(ctx_t *c, lv_obj_t *o, lumiv_t st, lumiv_t when)
{
    lv_color_t to;
    lv_grad_dir_t direction;
    apply_gradient_read(c, st, when, &to, &direction);
    if (direction == LV_GRAD_DIR_NONE) return;
    lv_style_selector_t part = bar_is(o) ? LV_PART_INDICATOR : LV_PART_MAIN;
    lv_obj_set_style_bg_grad_color(o, to, part);
    lv_obj_set_style_bg_grad_dir(o, direction, part);
}

/* Opacity is a percentage; clamped, since the cast to lv_opa_t would wrap. */
static lv_opa_t opa_of_percent(int32_t pct)
{
    return (lv_opa_t) (((pct < 0 ? 0 : pct > 100 ? 100 : pct) * 255 + 50) / 100);
}

/* A class's box colours: its fill and border colour. */
static void apply_box_paint(ctx_t *c, lv_obj_t *o, lumiv_t st, lumiv_t when)   // namecheck: ok lumilang/test_lumilang.py reads the paint path in this shape
{
    lumiv_t value;
    if (lumiv_ok(value = patched_in(c, st, when, LUMIK_BACKGROUND_COLOR))) {
        lv_obj_set_style_bg_color(o, token_of(value), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(o, LV_OPA_COVER, LV_PART_MAIN);
        hairline_if_no_ladder(c, o, st, when, lumiv_vocab(value));
    }
    if (lumiv_ok(value = patched_in(c, st, when, LUMIK_BACKGROUND_OPACITY)))
        lv_obj_set_style_bg_opa(o, opa_of_percent(lumiv_int(value, 100)), LV_PART_MAIN);
    if (lumiv_ok(value = patched_in(c, st, when, LUMIK_BORDER_COLOR)))
        lv_obj_set_style_border_color(o, token_of(value), LV_PART_MAIN);
}

/* A class's paint, onto the object's own look; `while` looks move it from
 * there (lumilang_look.inc). A node's text label takes none of the box, which
 * would cover the node's border and focus ring. @req UI-19 */
static void apply_paint_in(ctx_t *c, lv_obj_t *o, lumiv_t st, lumiv_t when)
{
    lv_style_selector_t sel = LV_PART_MAIN;
    lumiv_t v;
    if (!c->text_label) apply_box_paint(c, o, st, when);
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_COLOR)))
        lv_obj_set_style_text_color(o, token_of(v), sel);
    /* An image's only: a label sharing the class would carry a property it never draws. @req UI-60 */
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_TINT)) && picture_is(o))
        lv_obj_set_style_image_recolor(o, token_of(v), sel);
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_OPACITY)))
        lv_obj_set_style_opa(o, opa_of_percent(lumiv_int(v, 100)), sel);
    /* Guarded on the class: the label an `arc` centres takes the same class. @req UI-26 */
    if (!arc_is(o)) return;
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_ARC_COLOR)))
        lv_obj_set_style_arc_color(o, token_of(v), LV_PART_INDICATOR);
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_TRACK_COLOR)))
        lv_obj_set_style_arc_color(o, token_of(v), sel);
}

/* A class's border width, corner radius and gradient; `again` (patch_repaint()): a ramp an inks-only panel drew flat
 * stays flat, unreported twice. length_of(): device pixels or millimetres, never a percentage. #65. */
/* @cost O(1) per class; bounded: length_of reads one value */
static void apply_shape_in(ctx_t *c, lv_obj_t *o, lumiv_t st, lumiv_t when, bool again)   // namecheck: ok lumilang/test_lumilang.py reads the paint path in this shape
{
    lumiv_t value;
    if (lumiv_ok(value = patched_in(c, st, when, LUMIK_BORDER_WIDTH)))
        lv_obj_set_style_border_width(o, length_of(c, value, LUMIK_BORDER_WIDTH, "style", 0), LV_PART_MAIN);
    if (lumiv_ok(value = patched_in(c, st, when, LUMIK_BORDER_RADIUS)))
        lv_obj_set_style_radius(o, length_of(c, value, LUMIK_BORDER_RADIUS, "style", 0), LV_PART_MAIN);
    if (shadow_states(st)) apply_shadow(c, o, st, when);   /* UI-137: before the fill's callback, which a shadow lies under */
    if (fill_states(st)) apply_fill(c, o, st, when);   /* UI-134: the node paints its own ramp */
    else if (!again || !lumilang_theme_inks_only()) apply_grad_style(c, o, st, when);
}

/* A class's box shape. */
/* @cost O(1) per class; bounded: length_of reads one value */
static void apply_box_shape(ctx_t *c, lv_obj_t *o, lumiv_t st, lumiv_t when)   // namecheck: ok lumilang/test_lumilang.py reads the paint path in this shape
{
    lumiv_t value;
    apply_shape_in(c, o, st, when, false);
    if (lumiv_ok(value = patched_in(c, st, when, LUMIK_PADDING)))
        lv_obj_set_style_pad_all(o, length_of(c, value, LUMIK_PADDING, "style", 0), LV_PART_MAIN);
}

/* Every read goes through patched(), so a class carries its own breakpoints as
 * a node does. The LAYOUT half of a class reaches the object through P()
 * instead. @req UI-19 */
/* @cost O(roles) per class applied; as scaled_role_v */
static void apply_style_obj(ctx_t *c, lv_obj_t *o, lumiv_t st)
{
    lumiv_t when = lumiv_get(st, LUMIK_WHEN);
    lumiv_t v;
    apply_paint_in(c, o, st, when);
    if (!c->text_label) apply_box_shape(c, o, st, when);
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_FONT))) {
        const lv_font_t *f = font_role_v(scaled_role_v(lumiv_vocab(v)));
        if (f) lv_obj_set_style_text_font(o, f, LV_PART_MAIN);
    }
    apply_arc_style(c, o, st, when);
    apply_scale_style(c, o, st, when);
    apply_line_style(c, o, st, when);
}

static void record_cond_refs(ctx_t *c, lv_obj_t *o, lumiv_t ref, int depth);
/* Structural, not a value: a style does not record what the outgoing branch set -
 * unless a class the node always has sets each key again, or repaint_pick() can put
 * it back or finds it held: then one LUMIP_REPAINT entry repaints it in place.
 * ONCE PER BUILT OBJECT, not inside flatten_ref(), which runs under a memo a
 * build evicts and refills. @req UI-8 @req DEV-3 @req UI-92 */
/* @cost O(cls x keys) per node; as repaint_pick */
static void record_class_pick(ctx_t *c, lv_obj_t *o, lumiv_t node, lumiv_t ref)
{
    uint16_t picks = lumiv_ok(ref) ? class_picks(c, node) : 0;
    int unset = 0;
    int keys = picks > 1 ? repaint_pick(c, o, node, ref, &unset) : 0;
    if (!keys) {
        record_cond_refs(c, o, ref, 0);
        return;
    }
    lumip_entry_t *e = lumip_add(c, o, node, LUMIP_REPAINT, false);
    if (e) e->anim_target = (int32_t) ((uint32_t) unset << 24 | (uint32_t) keys << 16 | picks);
}

/* @cost O(refs x (texts + instr)) per class list; refs = its entries, each visited once, nested at most LUMILANG_NODE_CLASSES deep, truthy as O(texts + instr) */
static void record_cond_refs(ctx_t *c, lv_obj_t *o, lumiv_t ref, int depth)
{
    if (!lumiv_ok(ref) || depth > LUMILANG_NODE_CLASSES) return;
    if (lumiv_is_arr(ref)) {
        LUMIV_FOREACH(r, ref) record_cond_refs(c, o, r, depth + 1);
    } else if (value_is(ref) && value_string_reads(c, ref)) {   /* a patch compares the style it picks */
        lumip_entry_t *e = lumip_add(c, o, ref, LUMIP_COND, true);
        if (!e) return;
        if (e->anim_target >> 16) {   /* a repeat.binding takes the half the style goes in */
            lumip_stop_recording();
            return;
        }
        e->flags |= LUMIP_NAMED;
        e->anim_target |= (int32_t) ((uint32_t) value_class_sig(c, ref) << 16);
    }
}

/* STYLE_CTX_ID's half of a class: not written to the object at all, but into
 * the build context, where the subtree inherits it (build() restores it on the
 * way out). Deliberately not on apply_style_obj()'s (c, o, st, when) chain -
 * that chain is the paint path lumilang/test_lumilang.py holds lumilangcheck's LVGL
 * pool model to. @req UI-37 */
static void apply_style_ctx(ctx_t *c, lumiv_t st)
{
    lumiv_t when = lumiv_get(st, LUMIK_WHEN), v;
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_ROUTE_GAP)))
        c->route_gap = length_of(c, v, LUMIK_ROUTE_GAP, "style", c->route_gap);
    /* `clip_want` alone - no lv_style_t property, no `o` needed here; build()
     * reads it back once every class in this node's own `class` list has
     * applied, and turns it into a flag on `o` (set_clip_flag()). @req
     * UI-48 */
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_CLIP)))
        c->clip_want = lumiv_is_true(v);
}

/* apply_styles()'s value for paint key `key`: the last class of `node` stating it, patched for the size classes. */
/* @cost O(cls) per key; cls <= 8 (LUMILANG_NODE_CLASSES) */
static lumiv_t class_paint_key(ctx_t *context, lumiv_t node, int key)
{
    lumiv_t winner = lumiv_none();
    resolve_node_classes(context, node);
    for (int class_index = context->n_cls - 1; class_index >= 0; class_index--) {
        lumiv_t value = patched(context, cls_node(context, class_index), key);
        if (!lumiv_ok(value)) continue;
        if (!lumiv_ok(winner)) winner = value;
        else if (key == LUMIK_COLOR) (void) token_of(value);   /* an overridden hex still makes a theme change rebuild, as under apply_styles() */
    }
    return winner;
}

/* Application order here so the last class named wins the paint, and in reverse
 * in P() so the same class wins a property. @req UI-8 @req UI-19
 * @cost O(cls x keys) per node; cls <= 8 (LUMILANG_NODE_CLASSES), keys <= 48 (apply_style_obj, apply_style_ctx) */
static void apply_styles(ctx_t *c, lv_obj_t *o, lumiv_t node)
{
    /* Fresh per node, THIS node's own classes only - apply_style_ctx() may
     * set it true again below; build() reads it back once this whole call
     * returns. @req UI-48 */
    c->clip_want = false;
    c->base_fill = false;
    resolve_node_classes(c, node);
    record_class_pick(c, o, node, c->cls_ref ? lumiv_at_scope(c->doc, c->cls_ref, c->cls_ref_s) : lumiv_none());
    lumiv_t opa = lumiv_none();
    for (int i = 0; i < c->n_cls; i++) {
        lumiv_t st = cls_node(c, i);
        apply_style_obj(c, o, st);
        apply_style_ctx(c, st);
        lumiv_t v = patched(c, st, LUMIK_BACKGROUND_OPACITY);
        if (lumiv_ok(v)) opa = v;
        c->base_fill |= lumiv_ok(v) || lumiv_ok(patched(c, st, LUMIK_BACKGROUND_COLOR));
    }
    /* A later class's background-color paints opaque; an earlier opacity still holds. @req UI-54 */
    if (lumiv_ok(opa) && !c->text_label) lv_obj_set_style_bg_opa(o, opa_of_percent(lumiv_int(opa, 100)), LV_PART_MAIN);
    if (!c->text_label) paint_settle(c, o, lumiv_ok(opa) ? opa_of_percent(lumiv_int(opa, 100)) : LV_OPA_COVER);
    if (!c->text_label) shadow_settle(o);
}

/* One key already past the `when`/`while` special cases: counted into the mask
 * when it should read, or logged once as unread. @req FMT-1 @req UI-19
 * @cost O(1) per key; bounded: is_style_paint_key walks two short fixed lists */
static void classify_style_key(ctx_t *c, lumiv_t v, int key, const char *name,
                                int namelen, bool in_when, bool active,
                                uint32_t *mask)
{
    int idx = class_key_index(key);
    bool known = idx >= 0;
    if (known) {
        /* A key inside an INACTIVE `when` counts as read - this panel is
         * simply not in that class - but must not enter the mask, which
         * describes what P()'s walk would find. */
        if (mask && !(in_when && !active)) *mask |= 1u << idx;
    } else {
        known = is_style_paint_key(key);
    }
    if (!known) {
        unsigned klen = 0;
        const char *ks = luminode_key_span(v.d, v.h, &klen);
        c->rep->ignored_props++;
        LUMILOG(W, 57, "'%.*s' in style '%.*s' is not read here",
                 (int) klen, ks ? ks : "", namelen, name);
    }
}

/* A class is where an unread key is least visible: nothing in the schema stands
 * between a typo and a screen that ignores it. @req FMT-1 @req UI-19
 * @cost O(keys) per style; keys <= 48 (schema $defs/style), one `when` level; bounded: the patch loop runs for the one `when` member and its patches' keys are counted in keys */
static void count_ignored_style_body(ctx_t *c, lumiv_t body, const char *name,
                                     int namelen, bool in_when, bool active,
                                     uint32_t *mask)
{
    LUMIV_FOREACH(v, body) {
        int key = lumiv_key(v);
        if (key == LUMIK_NONE) continue;
        if (key == LUMIK_WHEN) {
            /* Naming it beats reporting its contents as eighteen unknown keys.
             */
            if (in_when) {
                c->rep->ignored_props++;
                LUMILOG(W, 56, "style '%.*s': a `when` inside a `when` is not read here",
                         namelen, name);
                continue;
            }
            LUMIV_FOREACH(patch, v) {
                if (!lumiv_is_obj(patch)) continue;
                /* Which size class a patch is for decides only whether its keys
                 * enter the mask, not whether they are READ at all. */
                int pk = lumiv_key(patch);
                bool on = false;
                if (pk >= LUMIK_CLASS_FIRST && pk < LUMIK_CLASS_FIRST + N_CLASSES)
                    on = c->active[pk - LUMIK_CLASS_FIRST];
                count_ignored_style_body(c, patch, name, namelen, true, on, mask);
            }
            continue;
        }
        if (key == LUMIK_WHILE && in_when) {
            c->rep->ignored_props++;
            LUMILOG(W, 59, "style '%.*s': `while` inside a `when` is not read", namelen, name);
            continue;
        }
        classify_style_key(c, v, key, name, namelen, in_when, active, mask);
    }
}

/* Both questions ask the same thing of the same key, so they are asked together
 * and the mask is kept for the render. @req UI-19 @req CAP-3
 * @cost O(classes x keys) per build; classes <= ~130 (measured, kusama_house), keys <= 48 */
static void count_ignored_styles(ctx_t *c, lumiv_t styles)
{
    LUMIV_FOREACH(st, styles) {
        if (!lumiv_is_obj(st)) continue;
        uint32_t m = 0;
        unsigned nlen = 0;
        const char *nm = luminode_key_span(st.d, st.h, &nlen);
        count_ignored_style_body(c, st, nm ? nm : "?", nm ? (int) nlen : 1,
                                 false, true, &m);
        if (c->n_masks < LUMILANG_STYLE_MASKS) {
            c->masks[c->n_masks].of = st.h;
            c->masks[c->n_masks].keys = m;
            c->n_masks++;
        }
    }
}

/* `styles`, then each component's own `classes`, which the document as sent still holds. @req UI-69
 * @cost O(comps x classes x keys) per build; comps = a document's component definitions */
static void count_ignored_all(ctx_t *c, lumiv_t styles)
{
    count_ignored_styles(c, styles);
    LUMIV_FOREACH(comp, lumiv_get(lumiv_of(c->doc, luminode_root(c->doc)), LUMIK_COMPONENTS))
        if (lumiv_is_obj(comp)) count_ignored_styles(c, lumiv_get(comp, LUMIK_CLASSES));
}

/* ------------------------------------------------- reshaped boxes --- */

#ifndef LUMILANG_LVGL_MOCK
extern bool (*lv_obj_reshape_hook)(lv_obj_t *obj, const lv_area_t *from, const lv_area_t *to, bool after);   /* patches/lvgl/0004 */

/* Whether `o` paints across its box: a gradient the change stretches, an image, a shadow, or its own drawing. */
/* @cost O(1) per call; bounded: as draw_hooked */
static bool paints_across(lv_obj_t *o, const lv_area_t *a, const lv_area_t *b)
{
    const lv_part_t m = LV_PART_MAIN;
    return draw_hooked(o) || !grad_holds(lv_obj_get_style_bg_grad_dir(o, m), a, b) || lv_obj_get_style_bg_image_src(o, m)
        || (lv_obj_get_style_shadow_width(o, m) && lv_obj_get_style_shadow_opa(o, m) > LV_OPA_MIN)
        || lv_obj_get_style_bitmap_mask_src(o, m);
}

/* Whether `o` is rotated, scaled or skewed: drawn over LVGL's transformed area, not its box. */
static bool transformed(lv_obj_t *o)
{
    const lv_part_t m = LV_PART_MAIN;
    return lv_obj_get_style_transform_rotation(o, m) || lv_obj_get_style_transform_scale_x(o, m) != LV_SCALE_NONE
        || lv_obj_get_style_transform_scale_y(o, m) != LV_SCALE_NONE || lv_obj_get_style_transform_skew_x(o, m)
        || lv_obj_get_style_transform_skew_y(o, m);
}

/* Whether `o` is drawn through a transform, a layer or a blend, which spread a change past its edges. */
static bool drawn_through(lv_obj_t *o)
{
    const lv_part_t m = LV_PART_MAIN;
    return transformed(o) || lv_obj_get_style_opa_layered(o, m) < LV_OPA_MAX
        || lv_obj_get_style_blend_mode(o, m) != LV_BLEND_MODE_NORMAL;
}

/* How far in from an edge a plain box's pixels depend on where that edge is: its corner and border. 0: not a plain
 * box. */
/* @cost O(1) per call; bounded: as draw_hooked */
static int32_t plain_reach(lv_obj_t *o, const lv_area_t *a, const lv_area_t *b)
{
    if (!lv_obj_check_type(o, &lv_obj_class) || lv_obj_has_flag(o, LV_OBJ_FLAG_SCROLLABLE) || paints_across(o, a, b)
        || drawn_through(o)) return 0;
    int32_t r = held_radius(lv_obj_get_style_radius(o, LV_PART_MAIN), a, b);
    return r < 0 ? 0 : LV_MAX(r, lv_obj_get_style_border_width(o, LV_PART_MAIN)) + 1;
}

/* A plain box resized or moved repaints only along the edges that moved; each call's invalidation is clipped to the
 * area the box holds then, so the two cover both sides. @req UI-92 */
/* @cost O(1) per call; bounded: four edges */
static bool reshape_box(lv_obj_t *o, const lv_area_t *from, const lv_area_t *to, bool after)
{
    (void) after;
    if (lv_area_get_width(from) <= 1 || lv_area_get_height(from) <= 1) return false;   /* a first layout: nothing to save */
    int32_t reach = plain_reach(o, from, to);
    if (!reach) return false;
    int32_t out = lv_obj_get_style_outline_width(o, LV_PART_MAIN) + LV_MAX(lv_obj_get_style_outline_pad(o, LV_PART_MAIN), 0) + 1;
    lv_area_t e[4];
    for (int i = 0, n = edge_strips(from, to, reach, out, e); i < n; i++) lv_obj_invalidate_area(o, &e[i]);
    return true;
}

static void reshape_hook(void)
{
    lv_obj_reshape_hook = reshape_box;
}
#else
static void reshape_hook(void) {}
#endif

/* ------------------------------------------------- one refresh per object -- */
/* `lv_obj_set_style_*()` also notifies and a build throws each away with the next, so refresh is suppressed and done once per object. */
/* LVGL 9.4: `style_refr` is one global bool with no getter (lv_obj_style.c:22), so s_batch_depth is this file's own. */
/* LVGL re-enables it at the end of lv_obj_class_init_obj() and lv_obj_destructor(), so every create and delete re-arms a batch. */
/* refresh_children_style() only invalidates a descendant: no ext draw size or layer type update there. */
/* No test sees a missed refresh (an arm with batch_finish() stubbed draws the same): a write of a transform, `opa_layered` or `blend_mode` brings its own pixel test. */
/* The rule: a batch is a span of style writes with no geometry read inside it. */

static int s_batch_depth;

/* A no-op outside a batch, where LVGL's own state must win. */
static inline lv_obj_t *batch_rearm(lv_obj_t *o)
{
    if (s_batch_depth) lv_obj_enable_style_refresh(false);
    return o;
}

static void batch_begin(void)
{
    s_batch_depth++;
    lv_obj_enable_style_refresh(false);
}

/* THE INVARIANT: a node's style writes all happen BEFORE its children are
 * built - `lv_obj_refresh_style()` walks the whole subtree, so from an ancestor
 * of a finished tree it runs once per level. */
static void batch_finish(lv_obj_t *o)
{
    if (!o) return;
    lv_obj_enable_style_refresh(true);
    lv_obj_refresh_style(o, LV_PART_ANY, LV_STYLE_PROP_ANY);
    batch_rearm(NULL);
}

/* NO SWEEP OF THE BUILT TREE: the only sweep the public API offers does not
 * call lv_obj_refresh_ext_draw_size() or lv_obj_update_layer_type() on a
 * descendant, which are exactly the two that go wrong when a batch_finish() is
 * missed. The depth counter stops an inner batch un-suppressing an outer one.
 */
static void batch_end(void)
{
    if (s_batch_depth > 0) s_batch_depth--;
    lv_obj_enable_style_refresh(true);
    batch_rearm(NULL);
}

static lv_obj_t *build(ctx_t *c, lv_obj_t *parent, lumiv_t node, flow_t pflow);

/* A sheet's container is themed exactly like a screen. */
/* @cost O(roles) per screen or sheet built; as scaled_role_v */
static void style_ground(lv_obj_t *o)
{
    lv_obj_set_style_bg_color(o, token_by_id(LUMIVV_BG), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, LV_PART_MAIN);
    /* LVGL's theme grey would otherwise win, and a label that named no style
     * rendered dim - which reads as a bug in the document. */
    lv_obj_set_style_text_color(o, token_by_id(LUMIVV_FG), LV_PART_MAIN);
    lv_obj_set_style_text_font(o, font_role_v(scaled_role_v(LUMIVV_BODY)), LV_PART_MAIN);
    lv_obj_set_style_border_width(o, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(o, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(o, 0, LV_PART_MAIN);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
}
