/* A `bar` record's fill: the part of its track its value fills, drawn with lv_draw_rect or the paint kernel's ramp, through a
 * masked layer where a ramp along it or a rounder track has to clip it. A part of lumilang.c. @req UI-124 */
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

/* A fill's two-stop ramp from its colour to `to`: `direction` LV_GRAD_DIR_NONE for a flat one. */
typedef struct { lv_color_t to; uint8_t direction; } bar_ramp_t;

/* A fill lv_bar drew on a layer of its own: `clipped` to the track `box`'s rounding, or a `ramp` laid over the whole of
 * `inner` (the track less its padding) and masked to the fill's own rounding; `striped`: its colours are the ramp's, which
 * the fill's rounding masks as well. */
/* @cost O(w) or O(h) per draw; as paint_ramp_strips */
static void bar_draw_masked(lv_layer_t *layer, const lv_draw_rect_dsc_t *paint, const bar_ramp_t *stops, const lv_area_t *fill, const lv_area_t *box,
                            const lv_area_t *inner, bool along, int32_t track_radius, int32_t fill_radius, bool clipped, bool striped, bool ramp)
{
    lv_draw_rect_dsc_t body = *paint;   /* no shadow, border or outline is drawn here: tree_draw_reading() gives a fill none */
    lv_area_t drawn = *fill;
    if (ramp) {   /* the ramp over the fill's whole travel, cut to the fill below */
        if (along) {
            drawn.x1 = inner->x1;
            drawn.x2 = inner->x2;
        } else {
            drawn.y1 = inner->y1;
            drawn.y2 = inner->y2;
        }
    }
    lv_layer_t *own = lv_draw_layer_create(layer, LV_COLOR_FORMAT_ARGB8888, &drawn);
    if (striped) paint_ramp_strips(own, paint->bg_color, stops->to, stops->direction, paint->bg_opa, &drawn);
    else lv_draw_rect(own, &body, &drawn);
    lv_draw_mask_rect_dsc_t mask;
    lv_draw_mask_rect_dsc_init(&mask);
    if (clipped) {
        mask.area = *box;
        mask.radius = track_radius;
        lv_draw_mask_rect(own, &mask);
    }
    if (striped) {
        mask.area = *fill;
        mask.radius = fill_radius;
        lv_draw_mask_rect(own, &mask);
    }
    lv_draw_image_dsc_t blit;
    lv_draw_image_dsc_init(&blit);
    blit.src = own;
    lv_draw_layer(layer, &blit, &drawn);
}

/* A `fill` with `paint` (its colour, or the ramp's near stop, and radius) in a track `box` rounded by `radius` as stated,
 * its padding leaving `inner`, drawn directly unless lv_bar gave it a layer: a fill rounder than its track, or a ramp along it. */
/* @cost O(w x h) per draw; as paint_draw */
static void bar_draw_in(lv_layer_t *layer, const lv_draw_rect_dsc_t *paint, const bar_ramp_t *stops, const lv_area_t *fill, const lv_area_t *box,
                        const lv_area_t *inner, bool along, int32_t radius)
{
    int32_t track_radius = LV_MIN(radius, LV_MIN(lv_area_get_width(box), lv_area_get_height(box)) >> 1);
    int32_t fill_radius = LV_MIN(paint->radius, LV_MIN(lv_area_get_width(fill), lv_area_get_height(fill)) >> 1);
    bool striped = stops->direction != LV_GRAD_DIR_NONE;
    bool ramp = along ? stops->direction == LV_GRAD_DIR_HOR : stops->direction == LV_GRAD_DIR_VER;
    bool clipped = fill_radius < track_radius && !lv_area_is_in(fill, box, track_radius);
    if (striped && !clipped) {   /* the ramp over the fill's whole travel, drawn within the fill's own rounding */
        lv_area_t travel = *fill;
        if (ramp && along) travel.x1 = inner->x1, travel.x2 = inner->x2;
        else if (ramp) travel.y1 = inner->y1, travel.y2 = inner->y2;
        paint_ramp_draw(layer, paint->bg_color, stops->to, stops->direction, paint->bg_opa, fill, &travel, fill_radius);
    } else if (!clipped && !ramp) lv_draw_rect(layer, paint, fill);
    else bar_draw_masked(layer, paint, stops, fill, box, inner, along, track_radius, fill_radius, clipped, striped, ramp);
}
