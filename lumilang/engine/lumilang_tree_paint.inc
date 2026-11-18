/* POC, not for merge. The record path, paint: a record and its subtree drawn into a layer (fill, ramp, border, text,
 * picture, slider, hosted group, scrollbar), the recolour and the grow a look lays on it, and the one object's draw
 * event. Included by lumilang_tree.inc. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* -------------------------------------------------------------------------------------------------------- paint -- */

/* The darken a record's looks put over it and its children (a built-in button's press and disabled looks), none while
 * its own colour looks hide it. */
/* @cost O(tracks) per call; tracks <= LP__N, as tlook_filtered and tlook_drawn */
static tree_recolor_t tlook_darken_of(const tree_node_t *record)
{
    tree_recolor_t darken = { 0 };
    if (record->kind == TK_TOGGLE) return (record->state & TST_DISABLED) ? (tree_recolor_t) { lv_color_make(0xE0, 0xE0, 0xE0), LV_OPA_50 } : darken;   /* controls: a disabled toggle greyed, half over; its shade row is its track's */
    if (!record_get_look(record)) return darken;
    const tlook_t *look = s_tree.look[record_get_look(record) - 1];
    if (!look->kind_count || tlook_filtered(look)) return darken;
    return (tree_recolor_t) { tlook_drawn(look, LP_SHADE).color, (lv_opa_t) tree_clamp(0, tlook_drawn(look, LP_SHADE_OPA).num, 255) };
}

/* A child's recolour under its parent's: LVGL stacks a child layer's recolor over the parent's (lv_color_over32). */
static tree_recolor_t tree_recolor_under(tree_recolor_t parent, tree_recolor_t own)
{
    if (!own.opa) return parent;
    if (!parent.opa) return own;
    lv_color32_t over = lv_color_over32(lv_color_to_32(parent.color, parent.opa), lv_color_to_32(own.color, own.opa));
    return (tree_recolor_t) { lv_color_make(over.red, over.green, over.blue), over.alpha };
}

/* @cost O(bytes + depth x tracks) per draw; as tree_text_size and tlook_fade_text */
static void tree_draw_text(lv_layer_t *layer, const tree_node_t *r, const lv_area_t *box, bool centre, tree_recolor_t rc)
{
    if (!record_get_text(r) || !record_get_text(r)[0]) return;
    lv_draw_label_dsc_t label;
    lv_draw_label_dsc_init(&label);
    label.base.layer = layer;
    label.font = tree_font(r);
    label.color = tree_recolored(record_get_color(r), rc);
    label.opa = tlook_fade_text(r, label.opa);
    label.text = record_get_text(r);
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
    lv_area_t cut;   /* and a child of its button: cut at the button's box, not at what the press look grows that by */
    if (lv_area_intersect(&cut, &at, box) && lv_area_intersect(&layer->_clip_area, &clip_was, &cut)) lv_draw_label(layer, &label, &at);
    layer->_clip_area = clip_was;
}

/* Whether the border is drawn after the record's children, as the theme's card draws it (border_post), and a field's
 * edge after its ring and its text. */
static bool tree_border_after(const tree_node_t *r) { return tree_card(r) || r->kind == TK_INPUT; }

/* LVGL's two-stop ramp over a fill, as lv_obj_init_draw_rect_dsc() sets it from `bg_grad_dir` and `bg_grad_color`: the
 * fill's colour to `to`, both under the recolour. */
static void tree_ramp_stops(lv_draw_rect_dsc_t *paint, lv_grad_dir_t direction, lv_color_t to, tree_recolor_t recolor)
{
    paint->bg_grad.dir = direction;
    paint->bg_grad.stops[0] = (lv_grad_stop_t) { .color = paint->bg_color, .opa = LV_OPA_COVER, .frac = 0 };
    paint->bg_grad.stops[1] = (lv_grad_stop_t) { .color = tree_recolored(to, recolor), .opa = LV_OPA_COVER, .frac = 255 };
}

/* A bar's or a slider's value over its ground: the fill its reading reaches inside the ground's padding
 * (lumilang_bar.inc's bar_fill_in() and bar_draw_in()) within the ground's rounding, a `gradient-to` ramping it, and a
 * slider's knob on the fill's end (lumilang_slider.inc's slider_knob_in()). */
/* @cost O(readings + depth x tracks) per draw; as tree_reading_of and tlook_fade */
/* Out of line: inlined, its locals would widen every level of tree_draw()'s recursion. */
static __attribute__((noinline)) void tree_draw_reading(lv_layer_t *layer, const tree_node_t *r, const lv_area_t *box, tree_recolor_t rc)
{
    uint16_t at = (uint16_t) (r - s_tree.n);
    const tree_reading_t *reading = tree_reading_of(at);
    if (!reading) return;
    lv_draw_rect_dsc_t paint;
    lv_draw_rect_dsc_init(&paint);
    paint.base.layer = layer;
    int32_t track_radius = record_get_radius(r);
    if (r->kind == TK_SLIDER && (r->state & TST_EDITED) && !tree_focus_ringed(at)) {   /* controls: the outline that shows a key editing it where no ring does (the ring outranks it) */
        paint.bg_opa = LV_OPA_TRANSP;
        paint.radius = track_radius;
        paint.outline_color = tree_recolored(lv_palette_main(LV_PALETTE_RED), rc);
        paint.outline_width = LUMILANG_PX(lv_dpx(3));
        paint.outline_opa = tlook_fade(r, LV_OPA_50);
        lv_draw_rect(layer, &paint, box);
        paint.outline_opa = LV_OPA_TRANSP;
    }
    paint.bg_opa = tlook_fade(r, LV_OPA_COVER);
    int32_t padding = record_get_padding(r);
    lv_area_t inner = { box->x1 + padding, box->y1 + padding, box->x2 - padding, box->y2 - padding };
    bool along;
    lv_area_t fill = bar_fill_in(&inner, reading->value, reading->min, reading->max, reading->reversed, &along);
    paint.bg_color = tree_recolored(token_by_id(LUMIVV_ACCENT), rc);
    paint.radius = LV_RADIUS_CIRCLE;
    const tree_paint_t *keys = tree_paint_of(r);
    if (keys && keys->ramp != LV_GRAD_DIR_NONE) tree_ramp_stops(&paint, (lv_grad_dir_t) keys->ramp, keys->ramp_to, rc);
    if ((along ? lv_area_get_width(&fill) : lv_area_get_height(&fill)) > 1)
        bar_draw_in(layer, &paint, &fill, box, &inner, along, track_radius);
    if (r->kind != TK_SLIDER) return;
    paint.bg_grad.dir = LV_GRAD_DIR_NONE;
    int32_t grow = tlook_grow_of(r);   /* looks: the press look's, on the knob alone */
    lv_area_t knob = slider_knob_in(*box, &fill, reading->reversed, grow);
    paint.bg_color = tree_recolored(token_by_id(LUMIVV_FG), rc);
    lv_draw_rect(layer, &paint, &knob);
}

/* The bar of a record that scrolls across, lv_obj_get_scrollbar_area()'s horizontal one with the default theme's
 * scrollbar (its pad 7 and width 5 at LV_DPI_DEF, x density as the theme's), `axis` its offset and content length
 * across; false: none. */
static bool tree_scrollbar_across(const tree_node_t *record, const tree_scroll_t *axis, lv_area_t *bar)
{
    int32_t content = axis->extent + record_get_side_padding(record, 1) + record_get_side_padding(record, 3);
    if (content <= record->w) return false;
    int32_t space = tree_bar_space(record), thick = LUMILANG_PX(LV_DPX_CALC(LV_DPI_DEF, 5));
    int32_t length = LV_MIN(LV_MAX((record->w - 2 * space) * record->w / content, LV_DPX(10)), record->w);
    int32_t room = record->w - 2 * space - length, right = content - record->w - axis->scroll;
    int32_t x = record->x + space + room - lumim_scale_truncated(room, right, content - record->w);
    *bar = (lv_area_t) { x, record->y + record->h - space - thick, x + length - 1, record->y + record->h - 1 - space };
    tree_bar_hold(record->x + space, record->x + record->w - 1 - space, LV_DPX(10), &bar->x1, &bar->x2);
    return true;
}

/* A scroller's bar on each axis it scrolls, across first as lv_obj.c's draw_scrollbar() does: across faded by its
 * looks, down tree_scrollbar_down()'s. */
/* @cost O(depth x tracks) per draw; as tlook_fade */
static TREE_LEAF void tree_draw_scrollbar(lv_layer_t *layer, const tree_node_t *record)
{
    for (int down = 0; down < 2; down++) {
        lv_area_t bar;
        if (!(record->flags & (down ? TF_SCROLL_Y : TF_SCROLL_X))) continue;
        const tree_scroll_t *axis = tree_axis(record, down);
        if (!(down ? tree_scrollbar_down(record, axis, &bar) : tree_scrollbar_across(record, axis, &bar))) continue;
        lv_draw_rect_dsc_t paint;
        lv_draw_rect_dsc_init(&paint);
        paint.bg_color = token_by_id(LUMIVV_MUTED);
        lv_opa_t rest = lumilang_theme_inks_only() ? LV_OPA_COVER : LV_OPA_70;
        paint.bg_opa = record->kind == TK_BUTTON ? rest : tree_bar_opacity(record, rest);   /* a button's object takes no theme scrolled bar */
        if (!down) paint.bg_opa = tlook_fade(record, paint.bg_opa);
        paint.radius = LV_RADIUS_CIRCLE;
        lv_draw_rect(layer, &paint, &bar);
    }
}


/* The box lv_obj_draw() gives the record's object, as lv_obj_init_draw_rect_dsc() fills it: its colour under its
 * `background-opacity`, its ramp (a bar's or a slider's is its value fill's), its radius and its border, each faded by its looks and under the recolour. A card's
 * border (box, row, col, spacer) is drawn after its children (the theme's border_post): the first draw keeps the
 * border's width, which insets a rounded fill by a pixel, and draws none (tree_draw_border_after() draws it). */
/* @cost O(depth x tracks) per call; as tlook_fade */
static void tree_box_paint(lv_draw_rect_dsc_t *paint, const tree_node_t *record, tree_recolor_t recolor)
{
    const tree_paint_t *keys = tree_paint_of(record);
    lv_draw_rect_dsc_init(paint);
    paint->radius = record_get_radius(record);
    paint->bg_opa = tlook_fade(record, record_get_background_opacity(record));
    if (paint->bg_opa > LV_OPA_MIN) {
        paint->bg_color = tree_recolored(record_get_background(record), recolor);
        if (keys && keys->ramp != LV_GRAD_DIR_NONE && !tree_valued(record)) tree_ramp_stops(paint, (lv_grad_dir_t) keys->ramp, keys->ramp_to, recolor);
    }
    paint->border_width = tree_edge_width(record);
    if (paint->border_width) {
        paint->border_opa = tlook_fade(record, LV_OPA_COVER);
        paint->border_color = tree_recolored(tree_border_color(record), recolor);
        paint->border_post = tree_border_after(record);
    }
}

/* Whether a record's box paints: a fill key, a colour over LV_OPA_MIN or a border; its looks only fade them. */
static bool tree_box_paints(const tree_node_t *record)
{
#if LUMILANG_FILL
    if (record_get_paint(record) && tree_paint_of(record)->fill) return true;
#endif
    return record_get_background_opacity(record) > LV_OPA_MIN || tree_border_width(record);
}

/* A record's own box, grown by its press look (transform_width/height: the fill grows, the children stay): its fill
 * from the paint kernel where a class states a fill key (paint_draw, as the object's DRAW_MAIN_BEGIN), then LVGL's
 * rectangle: its colour or ramp, and its border unless that comes after the children. A label's is its text object's
 * box, its text inside the padding; a control's is its ground, under what its kind draws over it. */
/* @cost O(w x h) per draw; as paint_draw, the fill's pixels in the band */
static TREE_LEAF void tree_draw_fill(lv_layer_t *layer, const tree_node_t *record, const lv_area_t *box, int32_t grow, tree_recolor_t recolor)
{
    lv_area_t grown = *box;
    lv_area_increase(&grown, grow, grow);
#if LUMILANG_FILL
    const tree_paint_t *keys = tree_paint_of(record);
    if (keys && keys->fill) {   /* the fill's own opacity under the node's, mixed once: a second mix by a whole 255 drops a level */
        lv_opa_t opa_was = layer->opa;
        layer->opa = tlook_layer_opa(layer, record);
        paint_draw(layer, keys->fill, &grown, record_get_radius(record));
        layer->opa = opa_was;
    }
#endif
    lv_draw_rect_dsc_t paint;
    tree_box_paint(&paint, record, recolor);
    if (paint.bg_opa > LV_OPA_MIN || (paint.border_width && !paint.border_post)) lv_draw_rect(layer, &paint, &grown);
}


/* `list` (`count` rectangles) less `cut`: each rectangle `cut` meets becomes up to four bands. With more than TREE_SEEN_MAX left the list is
 * left whole, which only draws more than it needs. */
/* @cost O(count) per call; count <= TREE_SEEN_MAX */
static int tree_seen_less(lv_area_t *list, int count, const lv_area_t *cut)
{
    lv_area_t out[2 * TREE_SEEN_MAX + 2];
    int made = 0;
    for (int one = 0; one < count; one++) {
        const lv_area_t v = list[one];
        if (v.x2 < cut->x1 || v.x1 > cut->x2 || v.y2 < cut->y1 || v.y1 > cut->y2) { out[made++] = v; continue; }
        if (v.y1 < cut->y1) out[made++] = (lv_area_t) { v.x1, v.y1, v.x2, cut->y1 - 1 };
        if (v.y2 > cut->y2) out[made++] = (lv_area_t) { v.x1, cut->y2 + 1, v.x2, v.y2 };
        const int32_t top = v.y1 > cut->y1 ? v.y1 : cut->y1, bottom = v.y2 < cut->y2 ? v.y2 : cut->y2;
        if (v.x1 < cut->x1) out[made++] = (lv_area_t) { v.x1, top, cut->x1 - 1, bottom };
        if (v.x2 > cut->x2) out[made++] = (lv_area_t) { cut->x2 + 1, top, v.x2, bottom };
        if (made > TREE_SEEN_MAX) return count;
    }
    if (made > TREE_SEEN_MAX) return count;
    for (int one = 0; one < made; one++) list[one] = out[one];
    return made;
}

/* The next record in draw order after `at`, its subtree skipped when `skip`. */
/* @cost O(depth) per call */
static uint16_t tree_next_drawn(uint16_t at, bool skip)
{
    const tree_node_t *r = &s_tree.n[at];
    if (!skip && r->first != TREE_NONE) return r->first;
    while (r->next == TREE_NONE) {
        if (r->parent == TREE_NONE) return TREE_NONE;
        r = &s_tree.n[r->parent];
    }
    return r->next;
}

/* The rectangle a later record `q` hides, in `cut`: it holds an opaque, unfaded box fill, is shown through every ancestor, and its
 * box lies inside its rounding and every ancestor's box. */
/* @cost O(depth x tracks) per call; as tlook_fade and tree_cut_up */
static bool tree_cover_of(const tree_node_t *q, lv_area_t *cut)
{
    if (!tree_box_paints(q) || !tree_fill_opaque(q) || (s_tree.fades && tlook_fade(q, LV_OPA_COVER) != LV_OPA_COVER)) return false;
    const int32_t inset = record_get_radius(q) > 0 ? record_get_radius(q) * 3 / 10 + 1 : 0;
    *cut = (lv_area_t) { q->x + inset, q->y + inset, q->x + q->w - 1 - inset, q->y + q->h - 1 - inset };
    return cut->x2 >= cut->x1 && cut->y2 >= cut->y1 && tree_cut_up(q, cut);
}

/* Whether `at` or an ancestor is a repeat, whose instances are drawn by index. */
/* @cost O(depth) per call */
static bool tree_in_repeat(uint16_t at)
{
    for (; at != TREE_NONE; at = s_tree.n[at].parent)
        if (s_tree.n[at].kind == TK_REPEAT) return true;
    return false;
}

/* What of `list[0]` (the clip `here` of record `at`) no record drawn later hides: the later records that tree_cover_of() says cover it.
 * A scaled look, a copy and a repeat leave it whole; a record under an opacity hides nothing. */
/* @cost O(nodes x depth) per call; one pass over the records after `at`; bounded: a record's cover reads its ancestors and their looks, depth <= LUMILANG_MAX_DEPTH */
static TREE_LEAF int tree_seen(uint16_t at, lv_area_t *list)
{
    int count = 1;
    if ((s_tree.fades & TREE_SCALES) || s_tree.copy_count || tree_in_repeat(at)) return count;
    for (uint16_t later = tree_next_drawn(at, false); later != TREE_NONE && count;) {
        const tree_node_t *q = &s_tree.n[later];
        const bool whole = !tree_shown(q) || q->kind == TK_REPEAT;
        lv_area_t cut;
        if (!whole && tree_cover_of(q, &cut)) count = tree_seen_less(list, count, &cut);
        later = tree_next_drawn(later, whole);
    }
    return count;
}

#if LUMILANG_FILL
/* Whether a fill costs enough a pixel for the cover walk to pay (PROFILE: a flat or down ramp 1.6 to 1.9 Ir, the rest 10 to 105). */
static bool tree_fill_dear(const paint_t *fill)
{
    const paint_recipe_t *recipe = &fill->recipe;
    return (recipe->ramp != PAINT_RAMP_FLAT && recipe->ramp != PAINT_RAMP_LINEAR_Y) || recipe->mark || recipe->grain || recipe->light.glow;
}

/* Whether `record`'s fill in `here` is worth the cover walk: a dear kernel fill of TREE_SEEN_MIN_PX or more. */
static inline bool tree_fill_walks(const tree_node_t *record, const lv_area_t *here)
{
    const tree_paint_t *keys = tree_paint_of(record);
    return keys && keys->fill && tree_fill_dear(keys->fill) && lv_area_get_size(here) >= TREE_SEEN_MIN_PX;
}

/* A record's fill, in each rectangle of `here` that a later opaque record leaves visible (a dear kernel fill of some size only: its pixels cost). */
/* @cost O(nodes x depth) per kernel fill of TREE_SEEN_MIN_PX or more, else O(1); as tree_seen; bounded: at most TREE_SEEN_MAX rectangles are drawn */
static TREE_LEAF void tree_draw_fill_seen(lv_layer_t *layer, uint16_t at, const tree_node_t *record, const lv_area_t *box, int32_t grow, tree_recolor_t recolor,
                                          const lv_area_t *here)
{
    lv_area_t seen[TREE_SEEN_MAX];
    seen[0] = *here;
    const int count = tree_seen(at, seen);
    for (int one = 0; one < count; one++) {
        layer->_clip_area = seen[one];
        tree_draw_fill(layer, record, box, grow, recolor);
    }
    layer->_clip_area = *here;
}
/* A record's fill: in the rectangles a later opaque record leaves, or whole. */
/* @cost O(nodes x depth) per kernel fill of TREE_SEEN_MIN_PX or more, else O(1); as tree_draw_fill_seen */
static inline __attribute__((always_inline)) void tree_draw_fill_in(lv_layer_t *layer, uint16_t at, const tree_node_t *record, const lv_area_t *box, int32_t grow,
                                                                     tree_recolor_t recolor, const lv_area_t *here)
{
    if (tree_fill_walks(record, here)) tree_draw_fill_seen(layer, at, record, box, grow, recolor, here);
    else tree_draw_fill(layer, record, box, grow, recolor);
}
#else
static inline void tree_draw_fill_in(lv_layer_t *layer, uint16_t at, const tree_node_t *record, const lv_area_t *box, int32_t grow, tree_recolor_t recolor,
                                     const lv_area_t *here)
{
    (void) at; (void) here;
    tree_draw_fill(layer, record, box, grow, recolor);
}
#endif

/* A bordered card's border over its children, as lv_obj_draw()'s DRAW_POST draws it after the scrollbar: the border
 * task lv_draw_rect() would add for it alone. */
/* @cost O(depth x tracks) per call; as tlook_fade */
static TREE_LEAF void tree_draw_border_after(lv_layer_t *layer, const tree_node_t *record, const lv_area_t *box, int32_t grow, tree_recolor_t recolor)
{
    if (!tree_border_after(record) || !tree_edge_width(record)) return;
    lv_draw_border_dsc_t border;
    lv_draw_border_dsc_init(&border);
    border.radius = record_get_radius(record);
    border.width = tree_edge_width(record);
    border.opa = tlook_fade(record, LV_OPA_COVER);
    border.color = tree_recolored(tree_border_color(record), recolor);
    lv_area_t grown = *box;
    lv_area_increase(&grown, grow, grow);
    lv_draw_border(layer, &border, &grown);
}

/* An image record's picture, fitted in its box as lv_image fitted its own: scaled
 * about its corner and placed by its fit, or turned and scaled as a look has it (tree_picture_place()), in the
 * record's tint. */
/* @cost O(depth x tracks) per draw; as tlook_fade and tlook_fade_text */
/* @lv-obj-del WG1 lumilang_image_get_scale,lumilang_image_set_rotation: lv_obj_event_base lv_obj_get_click_area lv_obj_get_height*3 -> tree_draw_image */
/* @lv-obj-del WG1 lumilang_image_set_scale,picture_cache_source,picture_cover: lv_obj_get_style_image_opa lv_obj_get_style_radius -> tree_draw_image */
/* @lv-obj-del WG1 picture_describe,picture_draw,picture_event,picture_hit: lv_obj_get_width*3 lv_obj_init_draw_image_dsc -> tree_draw_image */
/* @lv-obj-del WG1 picture_init,picture_release,picture_scale,picture_scaled: lv_obj_refresh_ext_draw_size*2 lv_obj_set_adv_hittest -> tree_draw_image */
/* @lv-obj-del WG1 picture_scaled: lv_obj_set_clickable -> tree_draw_image */
/* @lv-obj-del PI1 picture_align,picture_box_area,picture_fit,picture_fitted: lv_obj_get_display lv_obj_get_height*2 lv_obj_get_width*2 -> tree_draw_image */
/* @lv-obj-del PI1 picture_forget_source,picture_invalidate_box,picture_pivot: lv_obj_invalidate*5 lv_obj_invalidate_area -> tree_draw_image */
/* @lv-obj-del PI1 picture_rotation,picture_scale_to,picture_set_align: lv_obj_refresh_ext_draw_size*2 lv_obj_refresh_self_size*2 -> tree_draw_image */
/* @lv-obj-del PI1 picture_set_offset_x,picture_set_offset_y,picture_set_pivot: lv_obj_update_layout*4 -> tree_draw_image */
static void tree_draw_image(lv_layer_t *layer, const tree_node_t *r, tree_recolor_t rc)
{
    lv_draw_image_dsc_t image;
    lv_draw_image_dsc_init(&image);
    image.base.layer = layer;
    image.src = record_get_picture(r);
    tree_picture_place(r, &image);   /* layout: by its fit; motion: by its look's turn and scale */
    if (!image.scale_x || !image.scale_y) return;
    image.recolor = tree_recolored(record_get_color(r), rc);
    image.opa = tlook_fade_text(r, image.opa);   /* values: a swap's while its picture fades through */
    image.antialias = PICTURE_ANTIALIAS;
    image.clip_radius = record_get_radius(r);   /* compose: the corners cut round by the record's radius */
    lv_draw_image(layer, &image, &image.image_area);
}

/* An image record's `alt` where it has no picture, as the caption image_placeholder() puts on the object: one line of
 * the caption role in `muted`, centred, cut with dots, as wide as the box and centred in it, inside the box. */
/* @cost O(bytes + depth x tracks) per draw; as tree_label_draw and tlook_fade_text */
static void tree_draw_alt(lv_layer_t *layer, const tree_node_t *r, const lv_area_t *box, tree_recolor_t rc)
{
    lv_draw_label_dsc_t label;
    lv_draw_label_dsc_init(&label);
    label.base.layer = layer;
    label.font = font_role_v(LUMIVV_CAPTION);
    label.color = tree_recolored(token_by_id(LUMIVV_MUTED), rc);
    label.opa = tlook_fade_text(r, label.opa);
    label.text = record_get_text(r);
    label.text_static = 1;
    label.align = LV_TEXT_ALIGN_CENTER;
    int32_t line = lv_font_get_line_height(label.font), top = box->y1 + lv_area_get_height(box) / 2 - line / 2;   /* lv_obj_center()'s halves, each truncated */
    lv_area_t caption = { box->x1, top, box->x2, top + line - 1 };
    const lv_area_t clip_was = layer->_clip_area;
    if (lv_area_intersect(&layer->_clip_area, &clip_was, box)) tree_label_draw(layer, r, &label, &caption);
    layer->_clip_area = clip_was;
}

/* What a record's kind draws over its fill: a text, a value on its track, a hosted group, a picture or its `alt`. */
/* @cost O(bytes + depth + readings + log hosts + shapes x pts x rows x w) per draw; as tree_draw_text, tree_draw_reading, tlook_layer_opa and tree_draw_group */
static TREE_LEAF void tree_draw_kind(lv_layer_t *layer, uint16_t at, const lv_area_t *box, tree_recolor_t recolor)
{
    const tree_node_t *record = &s_tree.n[at];
    if (record->kind == TK_LABEL) tree_draw_text(layer, record, box, false, recolor);
    else if (record->kind == TK_BUTTON) {
        if (!record_scrolls(record)) tree_draw_text(layer, record, box, true, recolor);
    }
    else if (tree_valued(record)) tree_draw_reading(layer, record, box, recolor);
    else if (record->kind == TK_SHAPES) tree_draw_group(layer, at, lv_color_to_32(recolor.color, recolor.opa), tlook_layer_opa(layer, record));   /* compose: under its ancestors' opacity */
    else if (TK_SHAPE_KIND(record->kind)) tree_draw_line(layer, at, lv_color_to_32(recolor.color, recolor.opa));   /* shapes */
    else if (record->kind == TK_ARC) {
        tree_draw_arc(layer, at, box, recolor);
        tree_draw_text(layer, record, box, true, recolor);   /* controls: its `text`, centred, under its children */
    }
    else if (record->kind == TK_TOGGLE) tree_draw_toggle(layer, at, box, recolor);   /* controls */
    else if (record->kind == TK_INPUT) tree_draw_field(layer, at, recolor);
    else if (record->kind == TK_IMAGE && record_get_picture(record)) {   /* its picture, or its caption in the same slot */
        if (record_get_press_kind(record) & TREE_IMAGE_CAPTION) tree_draw_alt(layer, record, box, recolor);
        else tree_draw_image(layer, record, recolor);
    }
}

/* How far record `at` draws: its box grown by its press look's `grow` and by what it draws past its box. */
/* @cost O(log shadows + trees x hosts) per call; as tree_shape_reach and tree_reach_past */
static void tree_reach(uint16_t at, const lv_area_t *box, int32_t grow, lv_area_t *reach)
{
    int32_t past = tree_reach_past(at, grow + tree_shape_reach(at));   /* shapes: a line's caps or a group's overflow */
    *reach = *box;
    lv_area_increase(reach, past, past);
}

static bool tree_container(const tree_node_t *r) { return r->kind <= TK_SPACER || r->kind == TK_BUTTON || r->kind == TK_ARC; }   /* shapes: an arc centres its children */

/* The layer `inner` drawn into `layer`, scaled by `scale` about `box`'s centre, its picture `reach`, clipped to `area`. */
static TREE_LEAF void tree_layer_down(lv_layer_t *layer, lv_layer_t *inner, const lv_area_t *box, const lv_area_t *reach,
                                      const lv_area_t *area, int32_t scale)
{
    lv_draw_image_dsc_t image;
    lv_draw_image_dsc_init(&image);
    image.pivot.x = box->x1 + lv_area_get_width(box) / 2 - inner->buf_area.x1;
    image.pivot.y = box->y1 + lv_area_get_height(box) / 2 - inner->buf_area.y1;
    image.scale_x = image.scale_y = scale;
    image.antialias = lv_display_get_antialiasing(layer->display);
    image.image_area = *reach;
    image.src = inner;
    lv_draw_layer(layer, &image, area);
}

typedef void tree_draw_fn(lv_layer_t *layer, ctx_t *c, uint16_t at, const lv_area_t *clip, tree_recolor_t rc);

/* looks: record `at`, scaled by a look and no picture, drawn through a transform layer as refr_obj_layered() draws an
 * object with a transform style (SPEC section 5): the layer holds what of its box and ext draw size the scaled record
 * shows in `clip`, mapped back and 5 px wider (layer_get_area()), ARGB unless its fill covers it; `draw` fills it,
 * marked by the layer's user data, and it goes down scaled about the box's centre (draw_layered()). False: drawn
 * directly, as the panel draws a node whose layer finds no room. */
/* @cost O(nodes x tracks + shapes x pts x rows x w) per draw; as `draw` of the record's subtree, once a scaled record */
static __attribute__((noinline)) bool tree_draw_layered(lv_layer_t *layer, ctx_t *c, uint16_t at, const lv_area_t *clip, tree_recolor_t rc,
                                                        tree_draw_fn *draw)
{
    const tree_node_t *r = &s_tree.n[at];
    if (!record_get_look(r) || layer->user_data == (void *) (uintptr_t) (at + 1u)) return false;
    const tlook_t *l = s_tree.look[record_get_look(r) - 1];
    int32_t scale = tlook_layer_scale(l);
    if (scale == LV_SCALE_NONE) return false;
    if (scale <= 0) return true;   /* lv_obj_refr() draws nothing scaled to nothing */
    lv_area_t box, reach, area, covered;
    tree_area(r, &box);
    int32_t grow = tlook_grow_of(r);
    tree_reach(at, &box, grow, &reach);
    area = reach;
    tree_scaled_area(r, scale, false, &area);
    if (!lv_area_intersect(&area, clip, &area)) return true;
    tree_scaled_area(r, scale, true, &area);
    if (!lv_area_intersect(&area, &area, &reach)) return true;
    lv_area_increase(&area, 5, 5);
    covered = box;
    lv_area_increase(&covered, grow, grow);
    const look_track_t *fade = tlook_own_track(l, LP_OPA);
    int32_t own = fade && (fade->flags & LT_DRAWN) ? fade->drawn.num : l->opa;
    bool alpha = !lv_area_is_on(&area, &box) || !lv_area_is_in(&area, &covered, record_get_radius(r)) || record_get_background_opacity(r) < LV_OPA_MAX || own < LV_OPA_MAX;
    lv_layer_t *inner = lv_draw_layer_create(layer, alpha ? LV_COLOR_FORMAT_ARGB8888 : LV_COLOR_FORMAT_DEFAULT, &area);
    if (!inner) return false;
    inner->user_data = (void *) (uintptr_t) (at + 1u);
    draw(inner, c, at, &area, rc);
    tree_layer_down(layer, inner, &box, &reach, &area, scale);
    return true;
}

/* What record `at` draws over its children: a scroller's bar, a placeholder's bars, a card's border after them and the
 * ring's paper band; each out-of-line leaf is called only for a record that has one. Inlined: no frame of its own. */
/* @cost O(depth x tracks) per draw; as tree_draw_scrollbar and tree_draw_ring_band */
static inline void tree_draw_over(lv_layer_t *layer, uint16_t at, const tree_node_t *r, bool container,
                                                                lv_area_t *box, int32_t grow, tree_recolor_t rc)
{
    if (container && tree_scrolls(r)) tree_draw_scrollbar(layer, r);
    if (container && (record_get_press_kind(r) & TREE_PLACEHOLDER)) tree_draw_placeholder_bars(layer, r);
    if (tree_border_width(r)) tree_draw_border_after(layer, r, box, grow, rc);
    if (tree_focus_ringed(at)) tree_draw_ring_band(layer, at, box);   /* focus: the ring's paper band on 1-bit glass */
}

/* focus: the keypad's ring under what its kind draws, for a ringed record only; its descriptor stays out of line. */
/* @cost O(nodes x depth) per draw of the focused record that paints nothing, else O(1); as tree_draw_ring */
static inline void tree_draw_ring_if_ringed(lv_layer_t *layer, uint16_t at, const lv_area_t *box, int32_t grow, tree_recolor_t rc)
{
    if (tree_focus_ringed(at)) tree_draw_ring(layer, at, box, grow, tree_recolored(token_by_id(LUMIVV_FG), rc));
}

/* A record and its subtree into `layer`, clipped: its fill (grown by its press look), what its kind draws, its
 * children, its scrollbar; a darken over all of it as LVGL's recolor layers it. */
/* @cost O(nodes x tracks + shapes x pts x rows x w) per draw; nodes = the records whose box meets the clip, as tlook_darken_of; a hosted group as tree_draw_kind */
static void tree_draw(lv_layer_t *layer, ctx_t *c, uint16_t at, const lv_area_t *clip, tree_recolor_t rc)
{
    const tree_node_t *r = &s_tree.n[at];
    if (tree_repeat_draw(layer, c, at, clip, rc)) return;   /* repeat: a TK_REPEAT draws the band's index window */
    if (s_tree.fades && (!tlook_fade(r, LV_OPA_COVER) || ((s_tree.fades & TREE_SCALES) && tree_draw_layered(layer, c, at, clip, rc, tree_draw)))) return;   /* looks: under an opacity, or through a box's layer */
    lv_area_t box, here;
    tree_area(r, &box);
    int32_t grow = tlook_grow_of(r);
    lv_area_t reach;
    tree_reach(at, &box, grow, &reach);
    if (!lv_area_intersect(&here, &reach, clip)) return;
    rc = tree_recolor_under(rc, tlook_darken_of(r));
    if (s_tree_compose.copy_shown(layer, c, at, &box, &reach, &here, lv_color_to_32(rc.color, rc.opa))) return;   /* compose: a `cache` record from its copy */
    const lv_area_t clip_was = layer->_clip_area;
    layer->_clip_area = here;
    s_tree_compose.shadow_draw(layer, at, &box, lv_color_to_32(rc.color, rc.opa));   /* compose: its shadow, under all it paints */
    int32_t box_grow = r->kind == TK_SLIDER ? 0 : grow;   /* looks: a slider's press look grows its knob alone */
    if (tree_box_paints(r)) tree_draw_fill_in(layer, at, r, &box, box_grow, rc, &here);
    tree_draw_ring_if_ringed(layer, at, &box, box_grow, rc);
    if (r->kind > TK_SPACER) tree_draw_kind(layer, at, &box, rc);   /* a box, row, col or spacer draws only its fill */
    bool container = tree_container(r);
    if (container) {
        lv_area_t kids;
        if (lv_area_intersect(&kids, &box, clip))
            for (uint16_t child = r->first; child != TREE_NONE; child = s_tree.n[child].next)
                if (tree_shown(&s_tree.n[child])) tree_draw(layer, c, child, &kids, rc);
        layer->_clip_area = here;
    }
    tree_draw_over(layer, at, r, container, &box, grow, rc);
    layer->_clip_area = clip_was;
}

/* The screen document read against its state (screen_ctx()), with its classes; its reads' report is the sink nobody reads. */
/* The entered tree's document read as the records read it: owned, or still being built (a stop found at settle). */
static ctx_t tree_ctx(void)
{
    const luminode_doc_t *doc = s_tree.doc ? s_tree.doc : s_doc_owned;
    ctx_t c = doc_ctx(doc, 0);
    c.styles = lumiv_get(lumiv_of(doc, luminode_root(doc)), LUMIK_CLASSES);
    c.rep = &s_report_sink;
    return c;
}

#define TREE_FILL_ROOT (TREE_NONE - 1)   /* tree_t.fill_from: the root alone holds a fill */

/* Whether record `r`'s box holds all of `clip`, read in place (tree_area() is out of line). */
LUMIV_INLINE bool tree_holds(const tree_node_t *r, const lv_area_t *clip)
{
    return clip->x1 >= r->x && clip->y1 >= r->y && clip->x2 < r->x + r->w && clip->y2 < r->y + r->h;
}

/* Whether record `r`, whose box holds `clip`, hides all of it with its own fill: a filled kind, its fill opaque
 * (tree_fill_opaque()), its rounded corners outside `clip`, grown by its press look. */
/* @cost O(tracks) per call; as tlook_grow_of */
static bool tree_fill_hides(const tree_node_t *r, const lv_area_t *clip)
{
    if (!tree_fill_opaque(r)) return false;
    if (!record_get_look(r) && !record_get_radius(r)) return true;   /* no press grow, no corners: its box is its fill */
    lv_area_t box;
    tree_area(r, &box);
    int32_t grow = tlook_grow_of(r), radius = record_get_radius(r);
    lv_area_increase(&box, grow, grow);
    bool corner = (clip->x1 == box.x1 || clip->x2 == box.x2) && (clip->y1 == box.y1 || clip->y2 == box.y2);
    if (corner && radius > 0 && box.x2 > box.x1 && box.y2 > box.y1) return false;   /* the corner pixel lies outside any rounding, as lv_area_is_in() finds */
    return lv_area_is_in(clip, &box, radius);
}

/* Whether record `r` holds an opaque colour or a paint block: a fill that may hide what lies under it. */
LUMIV_INLINE bool tree_filled(const tree_node_t *r) { return record_get_background_opacity(r) >= LV_OPA_MAX || record_get_paint(r); }

/* tree_t.fill_from found: the first record after the root that holds a fill (tree_filled()); past them all, the root's
 * own (TREE_FILL_ROOT) or TREE_NONE. */
/* @cost O(nodes) per scan; once a build or a cut, up to the first record holding a fill */
static void tree_fill_scan(void)
{
    uint16_t at = 1;
    while (at < s_tree.count && !tree_filled(&s_tree.n[at])) at++;
    s_tree.fill_from = at < s_tree.count ? at : s_tree.count && tree_filled(s_tree.n) ? TREE_FILL_ROOT : TREE_NONE;
}

/* Whether tree_draw() reaches record `r` with all of `clip`, as far as `r` decides: its box holds `clip`, it is shown,
 * no repeat, unscaled (its fade is asked of the hider and its ancestors at once, tree_hider_walk()). */
static bool tree_reaches_whole(const tree_node_t *r, const lv_area_t *clip)
{
    return tree_holds(r, clip) && tree_shown(r) && r->kind != TK_REPEAT && !((s_tree.fades & TREE_SCALES) && record_get_look(r));
}

/* Whether a scroller's bar, drawn over its children, stays out of `clip`: `clip` clear of the strip by its bottom edge
 * a bar across is drawn in, and of the strip by its right edge for a bar down (tree_draw_scrollbar()). */
static bool tree_bar_clear(const tree_node_t *r, const lv_area_t *clip)
{
    int32_t space = LUMILANG_PX(LV_DPX_CALC(LV_DPI_DEF, 7));
    if ((r->flags & TF_SCROLL_X) && clip->y2 >= r->y + r->h - space - LUMILANG_PX(LV_DPX_CALC(LV_DPI_DEF, 5))) return false;
    return !(r->flags & TF_SCROLL_Y) || clip->x2 < r->x + r->w - space - mm_milli_px(1500);
}

/* Whether record `r`'s border stays out of `clip`: none, or `clip` lies in by the border and the rounding of a box no
 * press look grows. */
static bool tree_border_clear(const tree_node_t *r, const lv_area_t *clip)
{
    int32_t in = tree_edge_width(r);
    if (!in) return true;
    if (record_get_look(r) || (in += record_get_radius(r)) > LV_MIN(r->w, r->h) / 2) return false;
    return clip->x1 >= r->x + in && clip->y1 >= r->y + in && clip->x2 < r->x + r->w - in && clip->y2 < r->y + r->h - in;
}

/* Whether record `r` (`at`) draws nothing over its children within `clip` and recolours none of them, as
 * tree_draw_over() and its press darken would: no placeholder's bars or focus ring band, a scroller's bar and a border
 * only outside `clip`. */
/* @cost O(tracks) per call; as tlook_darken_of */
static bool tree_plain_over(const tree_node_t *r, uint16_t at, const lv_area_t *clip)
{
    if ((tree_scrolls(r) && !tree_bar_clear(r, clip)) || (record_get_press_kind(r) & TREE_PLACEHOLDER) || (s_tree_focus.record == at && tree_focus_ringed(at))) return false;
    if (!tree_border_clear(r, clip)) return false;
    return !(record_get_look(r) || r->kind == TK_TOGGLE) || !tlook_darken_of(r).opa;   /* only a look or a disabled toggle darkens */
}

/* Whether record `r` (`at`), above a hider in `clip`, leaves it as drawn: it draws nothing over it (tree_plain_over())
 * and draws it from no `cache` copy. */
/* @cost O(tracks + copies) per call; as tree_plain_over and tree_copy_held */
static bool tree_keeps_hider(const tree_node_t *r, uint16_t at, const lv_area_t *clip)
{
    return tree_plain_over(r, at, clip) && !(s_tree.copy_count && s_tree_compose.copy_held(at));
}

/* Whether hider `found` (TREE_NONE: none) or an ancestor of it fades (tlook_fade()). */
/* @cost O(depth x tracks) per call; as tlook_fade */
static bool tree_hider_faded(uint16_t found)
{
    return found != TREE_NONE && s_tree.fades && tlook_fade(&s_tree.n[found], LV_OPA_COVER) < LV_OPA_MAX;
}

/* Among record `at` (whose paint area `clip` is; TREE_NONE: the root) and its ancestors, the deepest whose own fill
 * hides all of `clip` (tree_fill_hides()), reached with all of it (tree_reaches_whole()) through ancestors that draw
 * nothing over it and draw it from no `cache` copy (tree_plain_over()); TREE_NONE for none, or under a layer. What
 * lies under it is not drawn, as LVGL starts a refresh at its top object. */
/* @cost O(depth x tracks) per area; depth <= LUMILANG_MAX_DEPTH */
static uint16_t tree_hider_walk(uint16_t at, const lv_area_t *clip)
{
    uint16_t found = TREE_NONE, top = TREE_NONE;
    for (; at != TREE_NONE; top = at, at = s_tree.n[at].parent) {
        if (found == TREE_NONE && at < s_tree.fill_from) at = 0;   /* no fill below the first filled record but the root's */
        const tree_node_t *r = &s_tree.n[at];
        if (found == TREE_NONE && !tree_filled(r)) continue;   /* no fill to hide with, and no hider to keep */
        bool whole = tree_reaches_whole(r, clip);
        if (found != TREE_NONE && !(whole && tree_keeps_hider(r, at, clip))) found = TREE_NONE;   /* it hides less or draws over the hider */
        if (found == TREE_NONE && whole && tree_fill_hides(r, clip)) found = at;
    }
    return top == 0 && !tree_hider_faded(found) ? found : TREE_NONE;
}

/* tree_hider_walk() for invalid area `clip`, from the deepest record holding every record that made this refresh's areas
 * dirty (s_dirty.from), or from the root where no record on its way up holds a fill (tree_t.fill_from); TREE_NONE
 * at once where no record does. */
/* @cost O(depth x tracks) per area; as tree_hider_walk */
LUMIV_INLINE uint16_t tree_hider(const lv_area_t *clip)
{
    if (s_tree.fill_from == TREE_NONE) return TREE_NONE;
    uint16_t at = s_dirty.from;
    return tree_hider_walk(at >= s_tree.count || at < s_tree.fill_from ? 0 : at, clip);
}

/* The entered tree into `layer`, in the document's order: from `hider` on, a record under the root that hides all of
 * `clip` (tree_hider(); TREE_NONE: the root), and what lies beside it after it and beside each of its ancestors after
 * them, then each layer that is up over the root. None of the hider's ancestors draws over it, and each holds `clip`. */
/* @cost O(nodes x tracks + shapes x pts x rows x w) per draw; as tree_draw; bounded: the loops climb the hider's ancestors (depth <= LUMILANG_MAX_DEPTH) and walk what lies beside them and at most LUMILANG_MAX_LAYERS scrims, all counted in nodes */
static void tree_draw_all(lv_layer_t *layer, ctx_t *c, const lv_area_t *clip, uint16_t hider)
{
    uint16_t at = hider == TREE_NONE ? 0 : hider;
    for (uint16_t sibling = at;;) {
        for (; sibling != TREE_NONE; sibling = s_tree.n[sibling].next)
            if (tree_shown(&s_tree.n[sibling])) tree_draw(layer, c, sibling, clip, (tree_recolor_t) { 0 });
        if (!at) break;   /* the layers were beside the root */
        at = s_tree.n[at].parent;
        sibling = s_tree.n[at].next;
    }
    tree_keyboard_draw(layer, clip);   /* controls: the keyboard over every layer, as on the top layer */
}
