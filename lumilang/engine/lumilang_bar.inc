/* A `bar` record's fill: the part of its track its value fills, drawn with lv_draw_rect, through a masked layer where a
 * gradient or a rounder track has to clip it. A part of lumilang.c. @req UI-124 */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

enum { BAR_THINNEST = 4 };   /* lv_bar's LV_BAR_SIZE_MIN: a fill drawn at least this thick */

/* The box the fill takes in `box` (the track less its padding) at `value` over `min`..`max`, as lv_bar's draw_indic()
 * placed it: at least BAR_THINNEST thick about its middle, from the low end (the high one when `reversed`) to the value.
 * `*along`: it runs along the width. */
/* @lv-obj-del WG1 bar_bounds,bar_draw,bar_event,bar_far_ends,bar_fill_at,bar_init: lv_obj_add_style*2 lv_obj_calculate_ext_draw_size*2 -> bar_fill_in */
/* @lv-obj-del WG1 bar_range_set,bar_repaint,bar_round_of,bar_value,bar_value_set: lv_obj_get_style_base_dir lv_obj_get_style_pad_bottom*3 -> bar_fill_in */
/* @lv-obj-del WG1 bar_value_set: lv_obj_get_style_pad_left*3 lv_obj_get_style_pad_right*3 lv_obj_get_style_pad_top*3 -> bar_fill_in */
/* @lv-obj-del WG1 bar_value_set: lv_obj_get_style_radius*3 lv_obj_get_style_transform_height*2 lv_obj_get_style_transform_width*2 -> bar_fill_in */
/* @lv-obj-del WG1 bar_value_set: lv_obj_init_draw_rect_dsc lv_obj_invalidate lv_obj_invalidate_area*2 lv_obj_send_event lv_obj_set_checkable -> bar_fill_in */
/* @lv-obj-del WG1 bar_value_set: lv_obj_set_scrollable -> bar_fill_in */
static lv_area_t bar_fill_in(const lv_area_t *box, int32_t value, int32_t min, int32_t max, bool reversed, bool *along)
{
    int32_t width = lv_area_get_width(box), height = lv_area_get_height(box);
    bool horizontal = width >= height;
    *along = horizontal;
    lv_area_t fill = *box;
    if (horizontal && height < BAR_THINNEST) {   /* a padding past half the box leaves it below 0: >>, not /, keeps the box's middle */
        fill.y1 = box->y1 + (height >> 1) - BAR_THINNEST / 2;
        fill.y2 = fill.y1 + BAR_THINNEST;
    } else if (!horizontal && width < BAR_THINNEST) {
        fill.x1 = box->x1 + (width >> 1) - BAR_THINNEST / 2;
        fill.x2 = fill.x1 + BAR_THINNEST;
    }
    int32_t span = horizontal ? lv_area_get_width(&fill) : lv_area_get_height(&fill);
    int32_t reach = lumim_scale_truncated(span, value - min, LV_MAX(max - min, 1)) - 1;   /* 0 is {x1, x1 - 1}: none */
    if (horizontal && reversed) fill.x1 = fill.x2 - reach;
    else if (horizontal) fill.x2 = fill.x1 + reach;
    else if (reversed) fill.y2 = fill.y1 + reach;
    else fill.y1 = fill.y2 - reach;
    return fill;
}

/* A fill lv_bar drew on a layer of its own: `clipped` to the track `box`'s rounding, or a `ramp` laid over the whole of
 * `inner` (the track less its padding) and masked to the fill's own rounding. */
static void bar_draw_masked(lv_layer_t *layer, lv_draw_rect_dsc_t paint, const lv_area_t *fill, const lv_area_t *box,
                            const lv_area_t *inner, bool along, int32_t track_radius, int32_t fill_radius, bool clipped, bool ramp)
{
    if (!clipped) {   /* the shadow alone, at the fill */
        lv_draw_rect_dsc_t shadow = paint;
        shadow.border_opa = shadow.outline_opa = shadow.bg_opa = shadow.bg_image_opa = 0;
        lv_draw_rect(layer, &shadow, fill);
    } else {
        paint.border_opa = paint.outline_opa = 0;
    }
    paint.shadow_opa = 0;
    lv_draw_rect_dsc_t body = paint;
    body.border_opa = body.outline_opa = body.shadow_opa = 0;
    lv_area_t drawn = *fill;
    if (ramp) {   /* the ramp over the fill's whole travel, cut to the fill below */
        if (along) {
            drawn.x1 = inner->x1;
            drawn.x2 = inner->x2;
        } else {
            drawn.y1 = inner->y1;
            drawn.y2 = inner->y2;
        }
        body.radius = 0;
    }
    lv_layer_t *own = lv_draw_layer_create(layer, LV_COLOR_FORMAT_ARGB8888, &drawn);
    lv_draw_rect(own, &body, &drawn);
    lv_draw_mask_rect_dsc_t mask;
    lv_draw_mask_rect_dsc_init(&mask);
    if (clipped) {
        mask.area = *box;
        mask.radius = track_radius;
        lv_draw_mask_rect(own, &mask);
    }
    if (ramp) {
        mask.area = *fill;
        mask.radius = fill_radius;
        lv_draw_mask_rect(own, &mask);
    }
    lv_draw_image_dsc_t blit;
    lv_draw_image_dsc_init(&blit);
    blit.src = own;
    lv_draw_layer(layer, &blit, &drawn);
    body = paint;   /* the border and outline, at the fill */
    body.bg_opa = body.bg_image_opa = 0;
    lv_draw_rect(layer, &body, fill);
}

/* A `fill` with `paint` in a track `box` rounded by `radius` as stated, its padding leaving `inner`, drawn directly
 * unless lv_bar gave it a layer: a fill rounder than its track, or a gradient along it. */
static void bar_draw_in(lv_layer_t *layer, const lv_draw_rect_dsc_t *paint, const lv_area_t *fill, const lv_area_t *box,
                        const lv_area_t *inner, bool along, int32_t radius)
{
    int32_t track_radius = LV_MIN(radius, LV_MIN(lv_area_get_width(box), lv_area_get_height(box)) >> 1);
    int32_t fill_radius = LV_MIN(paint->radius, LV_MIN(lv_area_get_width(fill), lv_area_get_height(fill)) >> 1);
    bool ramp = (along ? paint->bg_grad.dir == LV_GRAD_DIR_HOR : paint->bg_grad.dir == LV_GRAD_DIR_VER) || paint->bg_image_src;
    bool clipped = fill_radius < track_radius && !lv_area_is_in(fill, box, track_radius);
    if (!clipped && !ramp) lv_draw_rect(layer, paint, fill);
    else bar_draw_masked(layer, *paint, fill, box, inner, along, track_radius, fill_radius, clipped, ramp);
}
