/* POC, not for merge. The record path, paint: a record and its subtree drawn into a layer (fill, ramp, border, text,
 * picture, slider, hosted group, scrollbar), the recolour and the grow a look lays on it, and the one object's draw
 * event. Included by lumilang_tree.inc. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* -------------------------------------------------------------------------------------------------------- paint -- */

/* A recolour over a subtree, as a layer's recolor is: nothing at alpha 0. */
typedef struct { lv_color_t color; lv_opa_t opa; } tree_recolor_t;

static lv_color_t tree_recolored(lv_color_t c, tree_recolor_t rc)
{
    return rc.opa ? lv_color_mix(rc.color, c, rc.opa) : c;   /* normal_apply_layer_recolor() */
}

/* The darken a record's looks put over it and its children (a native button's press and disabled looks). */
/* @cost O(tracks) per call; tracks <= TLP__N */
static tree_recolor_t tlook_darken_of(const tree_node_t *r)
{
    tree_recolor_t rc = { lv_color_black(), 0 };
    if (!r->look) return rc;
    const tlook_t *l = s_tree.look[r->look - 1];
    for (uint8_t i = 0; i < l->n_tracks; i++)
        if (l->track[i].lp == TLP_DARKEN) { rc.color = l->track[i].drawn.color; rc.opa = (lv_opa_t) tree_clamp(0, l->track[i].drawn.num, 255); }
    return rc;
}

/* @cost O(tracks) per call; tracks <= TLP__N */
static int32_t tlook_grow_of(const tree_node_t *r)
{
    if (!r->look) return 0;
    const tlook_t *l = s_tree.look[r->look - 1];
    for (uint8_t i = 0; i < l->n_tracks; i++)
        if (l->track[i].lp == TLP_GROW) return l->track[i].drawn.num;
    return 0;
}

/* How far a slider's knob stands past its box beside the grow of its press look: its padding and half its thickness. */
static int32_t tree_knob_draw_reach(const tree_node_t *r)
{
    return r->kind == TK_SLIDER ? LUMILANG_PX(lv_dpx(6)) + LV_MIN(r->w, r->h) / 2 : 0;
}

/* A child's recolour under its parent's: LVGL stacks a child layer's recolor over the parent's (lv_color_over32). */
static tree_recolor_t tree_recolor_under(tree_recolor_t parent, tree_recolor_t own)
{
    if (!own.opa) return parent;
    if (!parent.opa) return own;
    lv_color32_t over = lv_color_over32(lv_color_to_32(parent.color, parent.opa), lv_color_to_32(own.color, own.opa));
    return (tree_recolor_t) { lv_color_make(over.red, over.green, over.blue), over.alpha };
}

static lv_opa_t tlook_fade(const tree_node_t *r, lv_opa_t opa);
static lv_opa_t tlook_fade_text(const tree_node_t *r, lv_opa_t opa);
static void tree_draw_line(lv_layer_t *layer, uint16_t at, lv_color32_t recolor);   /* shapes */
static void tree_draw_arc(lv_layer_t *layer, uint16_t at, const lv_area_t *box, tree_recolor_t rc);
static int32_t tree_shape_reach(uint16_t at);

/* @cost O(bytes + depth x tracks) per draw; as tree_text_size and tlook_fade_text */
static void tree_draw_text(lv_layer_t *layer, const tree_node_t *r, const lv_area_t *box, bool centre, tree_recolor_t rc)
{
    if (!r->text || !r->text[0]) return;
    lv_draw_label_dsc_t label;
    lv_draw_label_dsc_init(&label);
    label.base.layer = layer;
    label.font = tree_font(r);
    label.color = tree_recolored(r->color, rc);
    label.opa = tlook_fade_text(r, label.opa);
    label.text = r->text;
    label.text_static = 1;
    label.flag = LV_TEXT_FLAG_FIT;
    label.align = tree_text_align(r);
    if (!centre && tree_draw_label(layer, r, &label, box)) return;
    lv_area_t at = *box;
    if (!centre) {
        lv_draw_label(layer, &label, &at);
        return;
    }
    lv_point_t size = tree_text_size(r);
    at.x1 = box->x1 + lv_area_get_width(box) / 2 - size.x / 2;   /* lv_obj_center()'s halves, each truncated */
    at.y1 = box->y1 + lv_area_get_height(box) / 2 - size.y / 2;
    at.x2 = at.x1 + size.x - 1;
    at.y2 = at.y1 + size.y - 1;
    const lv_area_t clip_was = layer->_clip_area;   /* the objects' caption is a label of the text's size: a glyph past its advance is cut at its box */
    if (lv_area_intersect(&layer->_clip_area, &clip_was, &at)) lv_draw_label(layer, &label, &at);
    layer->_clip_area = clip_was;
}

/* The border's width LVGL draws: `border-width` as the layout keeps it, or the no-ladder hairline. */
static int32_t tree_border_width(const tree_node_t *r)
{
    const tree_paint_t *paint = tree_paint_of(r);
    if (paint && (paint->flags & TP_HAIRLINE)) return LUMILANG_PX(1);
    return r->lay ? s_tree.lay[r->lay - 1].border : 0;
}

/* The border's colour: `border-color`, the hairline's `outline`, else what LVGL gives the kind (the card's grey, black). */
static lv_color_t tree_border_color(const tree_node_t *r)
{
    const tree_paint_t *paint = tree_paint_of(r);
    if (paint && (paint->flags & TP_BORDER_COLOR)) return paint->border;
    if (paint && (paint->flags & TP_HAIRLINE)) return token_by_id(LUMIVV_OUTLINE);
    return tree_card(r) ? tree_card_look(LV_STYLE_BORDER_COLOR).color : lv_style_prop_get_default(LV_STYLE_BORDER_COLOR).color;
}

/* Whether the border is drawn after the record's children, as the theme's card draws it (border_post). */
static bool tree_border_after(const tree_node_t *r) { return tree_card(r) && tree_card_look(LV_STYLE_BORDER_POST).num; }

/* LVGL's two-stop ramp over a fill, as lv_obj_init_draw_rect_dsc() sets it from `bg_grad_dir` and `bg_grad_color`: the
 * fill's colour to `to`, both under the recolour. */
static void tree_ramp_stops(lv_draw_rect_dsc_t *paint, lv_grad_dir_t direction, lv_color_t to, tree_recolor_t recolor)
{
    paint->bg_grad.dir = direction;
    paint->bg_grad.stops[0] = (lv_grad_stop_t) { .color = paint->bg_color, .opa = LV_OPA_COVER, .frac = 0 };
    paint->bg_grad.stops[1] = (lv_grad_stop_t) { .color = tree_recolored(to, recolor), .opa = LV_OPA_COVER, .frac = 255 };
}

/* A bar's or a slider's track, the fill its reading reaches (lumilang_bar.inc's bar_fill_in() and bar_draw_in(), which
 * the bar object draws with) and a slider's knob (lumilang_slider.inc's slider_knob_in()), in the kinds' default paints:
 * a stated `background-color` and `border-radius` are the track's, a `gradient-to` ramps the fill. */
/* @cost O(readings + depth x tracks) per draw; as tree_reading_of and tlook_fade */
static void tree_draw_reading(lv_layer_t *layer, const tree_node_t *r, const lv_area_t *box, tree_recolor_t rc)
{
    const tree_reading_t *reading = tree_reading_of((uint16_t) (r - s_tree.n));
    if (!reading) return;
    lv_draw_rect_dsc_t paint;
    lv_draw_rect_dsc_init(&paint);
    paint.base.layer = layer;
    int32_t track_radius = reading->own_radius ? r->radius : LV_RADIUS_CIRCLE;
    paint.bg_color = tree_recolored(r->bg_opa > LV_OPA_MIN ? r->bg : token_by_id(LUMIVV_SURFACE_3), rc);
    paint.bg_opa = tlook_fade(r, paint.bg_opa);
    paint.radius = track_radius;
    lv_draw_rect(layer, &paint, box);
    tree_draw_ring(layer, (uint16_t) (r - s_tree.n), box, 0, tree_recolored(token_by_id(LUMIVV_FG), rc), true);   /* focus: the ring over the track */
    static const int32_t no_padding[4] = { 0, 0, 0, 0 };
    bool along;
    lv_area_t fill = bar_fill_in(box, *box, no_padding, reading->value, reading->min, reading->max, reading->reversed, false, &along);
    paint.bg_color = tree_recolored(token_by_id(LUMIVV_ACCENT), rc);
    paint.radius = LV_RADIUS_CIRCLE;
    if (reading->ramp) tree_ramp_stops(&paint, (lv_grad_dir_t) reading->ramp, reading->ramp_to, rc);
    if ((along ? lv_area_get_width(&fill) : lv_area_get_height(&fill)) > 1)
        bar_draw_in(layer, &paint, &fill, box, box, along, track_radius);
    if (r->kind != TK_SLIDER) return;
    paint.bg_grad.dir = LV_GRAD_DIR_NONE;
    int32_t grow = tlook_grow_of(r);   /* looks: the press look's, on the knob alone */
    lv_area_t knob = slider_knob_in(*box, &fill, reading->reversed, grow, grow);
    paint.bg_color = tree_recolored(token_by_id(LUMIVV_FG), rc);
    lv_draw_rect(layer, &paint, &knob);
}

static void tree_draw_scrollbar_down(lv_layer_t *layer, const tree_node_t *r);
static lv_opa_t tree_bar_opacity(const tree_node_t *r, lv_opa_t rest);
static void tree_bar_hold(int32_t low, int32_t high, int32_t least, int32_t *from, int32_t *to);

/* @cost O(depth x tracks) per draw; as tlook_fade */
static void tree_draw_scrollbar(lv_layer_t *layer, const tree_node_t *r)
{
    /* lv_obj_get_scrollbar_area() with the default theme's scrollbar (its pad 7 and width 5 at LV_DPI_DEF) */
    int32_t content = r->extent + r->pad[1] + r->pad[3];
    if (!(r->flags & TF_SCROLL_X) || content <= r->w) return;
    int32_t space = LV_DPX_CALC(LV_DPI_DEF, 7), thick = LV_DPX_CALC(LV_DPI_DEF, 5);
    int32_t len = LV_MIN(LV_MAX((int32_t) ((int64_t) (r->w - 2 * space) * r->w / content), LV_DPX(10)), r->w);
    int32_t rem = r->w - 2 * space - len, right = content - r->w - r->scroll;
    int32_t x = r->x + space + rem - (int32_t) ((int64_t) rem * right / (content - r->w));
    lv_area_t a = { x, r->y + r->h - space - thick, x + len - 1, r->y + r->h - 1 - space };
    tree_bar_hold(r->x + space, r->x + r->w - 1 - space, LV_DPX(10), &a.x1, &a.x2);
    lv_draw_rect_dsc_t paint;
    lv_draw_rect_dsc_init(&paint);
    paint.bg_color = token_by_id(LUMIVV_MUTED);
    paint.bg_opa = lumilang_theme_inks_only() ? LV_OPA_COVER : LV_OPA_70;
    paint.bg_opa = tlook_fade(r, tree_bar_opacity(r, paint.bg_opa));
    paint.radius = LV_RADIUS_CIRCLE;
    lv_draw_rect(layer, &paint, &a);
}

/* The box lv_obj_draw() gives the record's object, as lv_obj_init_draw_rect_dsc() fills it: its colour under its
 * `background-opacity`, its ramp, its radius and its border, each faded by its looks and under the recolour. A card's
 * border (box, row, col, spacer) is drawn after its children (the theme's border_post): the first draw keeps the
 * border's width, which insets a rounded fill by a pixel, and draws none; `after` draws the border alone. */
/* @cost O(depth x tracks) per call; as tlook_fade */
static void tree_box_paint(lv_draw_rect_dsc_t *paint, const tree_node_t *record, tree_recolor_t recolor, bool after)
{
    const tree_paint_t *keys = tree_paint_of(record);
    lv_draw_rect_dsc_init(paint);
    paint->radius = record->radius;
    paint->bg_opa = after ? LV_OPA_TRANSP : tlook_fade(record, record->bg_opa);
    if (paint->bg_opa > LV_OPA_MIN) {
        paint->bg_color = tree_recolored(record->bg, recolor);
        if (keys && keys->ramp != LV_GRAD_DIR_NONE) tree_ramp_stops(paint, (lv_grad_dir_t) keys->ramp, keys->ramp_to, recolor);
    }
    paint->border_width = tree_border_width(record);
    if (paint->border_width) {
        paint->border_opa = tlook_fade(record, LV_OPA_COVER);
        paint->border_color = tree_recolored(tree_border_color(record), recolor);
        paint->border_post = !after && tree_border_after(record);
    }
}

/* A record's own box, grown by its press look (transform_width/height: the fill grows, the children stay): its fill
 * from the paint kernel where a class states a fill key (paint_draw, as the object's DRAW_MAIN_BEGIN), then LVGL's
 * rectangle: its colour or ramp, and its border unless that comes after the children. A label has none; a bar and a
 * slider draw theirs as their track. */
/* @cost O(w x h) per draw; as paint_draw, the fill's pixels in the band */
static void tree_draw_fill(lv_layer_t *layer, const tree_node_t *record, const lv_area_t *box, int32_t grow, tree_recolor_t recolor)
{
    if (record->kind == TK_LABEL || record->kind == TK_SLIDER || record->kind == TK_BAR) return;
    lv_area_t grown = *box;
    lv_area_increase(&grown, grow, grow);
#if LUMILANG_FILL
    const tree_paint_t *keys = tree_paint_of(record);
    if (keys && keys->fill) {
        paint_t faded = *keys->fill;   /* paint_draw() fades by the paint's own opacity: a look's fade goes into a copy */
        faded.opacity = tlook_fade(record, keys->fill->opacity);
        paint_draw(layer, &faded, &grown, record->radius);
    }
#endif
    lv_draw_rect_dsc_t paint;
    tree_box_paint(&paint, record, recolor, false);
    if (paint.bg_opa > LV_OPA_MIN || (paint.border_width && !paint.border_post)) lv_draw_rect(layer, &paint, &grown);
}

/* A card's border over its children, as lv_obj_draw()'s DRAW_POST draws it after the scrollbar. */
/* @cost O(depth x tracks) per call; as tree_box_paint */
static void tree_draw_border_after(lv_layer_t *layer, const tree_node_t *record, const lv_area_t *box, int32_t grow, tree_recolor_t recolor)
{
    if (!tree_border_width(record) || !tree_border_after(record)) return;
    lv_draw_rect_dsc_t paint;
    tree_box_paint(&paint, record, recolor, true);
    lv_area_t grown = *box;
    lv_area_increase(&grown, grow, grow);
    lv_draw_rect(layer, &paint, &grown);
}

/* An image record's picture, fitted in its box as the image object's is (picture_fit(), picture_describe()): scaled
 * about its corner and placed by its fit, in the record's tint. */
/* @cost O(depth x tracks) per draw; as tlook_fade and tlook_fade_text */
static void tree_draw_image(lv_layer_t *layer, const tree_node_t *r, tree_recolor_t rc)
{
    lv_draw_image_dsc_t image;
    lv_draw_image_dsc_init(&image);   /* the pivot the corner, as picture_fit() sets it */
    image.base.layer = layer;
    image.src = r->pic;
    int32_t iw = LV_MAX((int32_t) r->pic->header.w, 1), ih = LV_MAX((int32_t) r->pic->header.h, 1);
    lv_area_t box;
    tree_area(r, &box);
    tree_fit_scales(r, &image.scale_x, &image.scale_y);   /* layout: by its fit */
    if (!image.scale_x || !image.scale_y) return;
    picture_place(&box, iw, ih, tree_fit(r), image.scale_x, (lv_point_t) { 0, 0 }, &image.image_area);
    image.recolor = tree_recolored(r->color, rc);
    image.opa = tlook_fade_text(r, image.opa);   /* values: a swap's while its picture fades through */
    image.antialias = PICTURE_ANTIALIAS;
    image.clip_radius = r->radius;   /* compose: the corners cut round, as picture_describe() takes the object's radius */
    lv_draw_image(layer, &image, &image.image_area);
}

/* What a record's kind draws over its fill: a text, a value on its track, a hosted group, a picture. */
/* @cost O(bytes + depth + readings + log hosts + shapes x pts x rows x w) per draw; as tree_draw_text, tree_draw_reading and tree_draw_group */
static void tree_draw_kind(lv_layer_t *layer, uint16_t at, const lv_area_t *box, tree_recolor_t rc)
{
    const tree_node_t *r = &s_tree.n[at];
    if (r->kind == TK_LABEL) tree_draw_text(layer, r, box, false, rc);
    else if (r->kind == TK_BUTTON) tree_draw_text(layer, r, box, true, rc);
    else if (r->kind == TK_SLIDER || r->kind == TK_BAR) tree_draw_reading(layer, r, box, rc);
    else if (r->kind == TK_SHAPES) tree_draw_group(layer, at, lv_color_to_32(rc.color, rc.opa));
    else if (TK_SHAPE_KIND(r->kind)) tree_draw_line(layer, at, lv_color_to_32(rc.color, rc.opa));   /* shapes */
    else if (r->kind == TK_ARC) tree_draw_arc(layer, at, box, rc);
    else if (r->kind == TK_IMAGE && r->pic) tree_draw_image(layer, r, rc);
}

/* How far record `at` draws: its box grown by its press look, a slider's knob, a line's or an arc's edge and a fitted
 * picture's overhang, or by its shadow's room where that is more, as its object's ext draw size has it. */
/* @cost O(log shadows + trees x hosts) per call; as tree_shape_reach and tree_shadow_reach */
static void tree_reach(uint16_t at, const lv_area_t *box, int32_t grow, lv_area_t *reach)
{
    const tree_node_t *record = &s_tree.n[at];
    int32_t own = grow + tree_knob_draw_reach(record) + tree_shape_reach(at) + tree_fit_reach(record);   /* shapes: a line's or an arc's ext draw size; layout: a fitted picture's */
    int32_t past = LV_MAX(own, tree_shadow_reach(at));   /* compose: a shadow's */
    *reach = *box;
    lv_area_increase(reach, past, past);
}

/* A record and its subtree into `layer`, clipped: its fill (grown by its press look), what its kind draws, its
 * children, its scrollbar; a darken over all of it as LVGL's recolor layers it. */
/* @cost O(nodes x tracks + shapes x pts x rows x w) per draw; nodes = the records whose box meets the clip, as tlook_darken_of; a hosted group as tree_draw_kind */
static void tree_draw(lv_layer_t *layer, ctx_t *c, uint16_t at, const lv_area_t *clip, tree_recolor_t rc)
{
    const tree_node_t *r = &s_tree.n[at];
    if (!tree_shown(r)) return;
    if (!tlook_fade(r, LV_OPA_COVER)) return;
    lv_area_t box, here;
    tree_area(r, &box);
    rc = tree_recolor_under(rc, tlook_darken_of(r));
    int32_t grow = tlook_grow_of(r);
    lv_area_t reach;
    tree_reach(at, &box, grow, &reach);
    if (!lv_area_intersect(&here, &reach, clip)) return;
    if (tree_copy_shown(layer, c, at, &box, &reach, &here, lv_color_to_32(rc.color, rc.opa))) return;   /* compose: a `cache` record from its copy */
    const lv_area_t clip_was = layer->_clip_area;
    layer->_clip_area = here;
    tree_shadow_draw(layer, at, &box, lv_color_to_32(rc.color, rc.opa));   /* compose: its shadow, under all it paints */
    tree_draw_fill(layer, r, &box, grow, rc);
    tree_draw_ring(layer, at, &box, r->kind == TK_SLIDER ? 0 : grow, tree_recolored(token_by_id(LUMIVV_FG), rc), false);   /* focus: the keypad's ring */
    tree_draw_kind(layer, at, &box, rc);
    if (tree_container(r)) {
        lv_area_t kids;
        if (lv_area_intersect(&kids, &box, clip))
            for (uint16_t k = r->first; k != TREE_NONE; k = s_tree.n[k].next) tree_draw(layer, c, k, &kids, rc);
        layer->_clip_area = here;
        tree_draw_scrollbar(layer, r);
        tree_draw_scrollbar_down(layer, r);
    }
    tree_draw_border_after(layer, r, &box, grow, rc);
    tree_draw_ring_band(layer, at, &box);   /* focus: the ring's paper band on 1-bit glass */
    layer->_clip_area = clip_was;
}

static lumilang_report_t s_tree_rep;

/* The screen document read against its state (screen_ctx()), with its classes and this part's report. */
/* The entered tree's document read as the records read it: owned, or still being built (a stop found at settle). */
static ctx_t tree_ctx(void)
{
    const luminode_doc_t *doc = s_tree.doc ? s_tree.doc : s_doc_owned;
    ctx_t c = doc_ctx(doc, 0);
    c.styles = lumiv_get(lumiv_of(doc, luminode_root(doc)), LUMIK_CLASSES);
    c.rep = &s_tree_rep;
    return c;
}

/* The screen's DRAW_MAIN: LVGL's refresh walking the one object, when this file does not own the refresh. */
/* @cost O(nodes x tracks + shapes x pts x rows x w) per draw event; as tree_draw */
static void tree_draw_cb(lv_event_t *e)
{
    if (!tree_active() || !s_doc_owned) return;
    lv_layer_t *layer = lv_event_get_layer(e);
    ctx_t c = tree_ctx();
    tree_draw(layer, &c, 0, &layer->_clip_area, (tree_recolor_t) { lv_color_black(), 0 });
}
