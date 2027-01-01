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

enum { BAR_LAYER_SPARE = 2048 };   /* what the pool keeps beside a fill's layer: its draw tasks and mask rows */

/* A `fill` cut to the rounding `radius` of its track `box`, on ARGB8888 layers of as many rows as the LVGL pool takes now; a
 * ramp is laid over `travel` and masked to the fill's own rounding too. False: no room for a row, its masks' circles and the
 * ramp's colours, and `layer` is clipped to the rows not drawn. An allocator may round a large request up by a sixteenth. */
/* @cost O(blocks + w x h) per draw; blocks = the pool's, walked by lv_mem_monitor(); bounded: the layers share out the fill's rows */
static __attribute__((noinline)) bool bar_draw_cut(lv_layer_t *layer, const lv_draw_rect_dsc_t *paint, const ramp_t *stops, const lv_area_t *fill,
                                                   const lv_area_t *travel, const lv_area_t *box, int32_t radius)
{
    lv_area_t shown;
    if (!lv_area_intersect(&shown, fill, &layer->_clip_area)) return true;
    lv_draw_mask_rect_dsc_t mask;
    lv_draw_mask_rect_dsc_init(&mask);
    lv_draw_image_dsc_t blit;
    lv_draw_image_dsc_init(&blit);
    for (const int32_t bottom = shown.y2; shown.y1 <= bottom; shown.y1 = shown.y2 + 1) {
        lv_mem_monitor_t pool;
        lv_mem_monitor(&pool);   /* for every layer: what a layer leaves behind, such as a mask's circle, can split the free part */
        int32_t room = (int32_t) (pool.free_biggest_size - pool.free_biggest_size / 16) - BAR_LAYER_SPARE - 32 * radius
                     - 2 * (travel->x2 - travel->x1 + travel->y2 - travel->y1);
        if (!pool.total_size) room = INT32_MAX;   /* no LVGL pool to ask */
        const int32_t rows = room / ((shown.x2 - shown.x1 + 1) * 4);
        if (rows <= 0) {
            layer->_clip_area.y1 = shown.y1;   /* the rows above are drawn */
            return false;
        }
        shown.y2 = LV_MIN(bottom, shown.y1 + rows - 1);
        lv_layer_t *own = lv_draw_layer_create(layer, LV_COLOR_FORMAT_ARGB8888, &shown);
        mask.area = *box;
        mask.radius = radius;
        if (stops->direction != LV_GRAD_DIR_NONE) {
            paint_ramp_strips(own, paint->bg_color, stops, paint->bg_opa, travel);
            lv_draw_mask_rect(own, &mask);
            mask.area = *fill;
            mask.radius = paint->radius;
        } else lv_draw_rect(own, paint, fill);   /* no shadow, border or outline: tree_draw_reading() gives a fill none */
        lv_draw_mask_rect(own, &mask);
        blit.src = own;
        lv_draw_layer(layer, &blit, &shown);
        lv_draw_dispatch();   /* the layer goes down, */
        lv_draw_dispatch();   /* and its memory goes back before anything else is drawn */
    }
    return true;
}

/* A `fill` with `paint` (its colour, or the ramp's near stop, and radius) in a track `box` rounded by `radius` as stated, its
 * padding leaving `inner`: cut to the track's rounding where that reaches it, or uncut when memory is short. */
/* @cost O(w x h) per draw; as paint_draw */
static void bar_draw_in(lv_layer_t *layer, const lv_draw_rect_dsc_t *paint, const ramp_t *stops, const lv_area_t *fill, const lv_area_t *box,
                        const lv_area_t *inner, bool along, int32_t radius)
{
    int32_t track_radius = box_radius_drawn(radius, lv_area_get_width(box), lv_area_get_height(box));
    int32_t fill_radius = box_radius_drawn(paint->radius, lv_area_get_width(fill), lv_area_get_height(fill));
    lv_area_t travel = *fill;   /* what a ramp along the bar is laid over: the fill's whole travel */
    if (along && stops->direction == LV_GRAD_DIR_HOR) travel.x1 = inner->x1, travel.x2 = inner->x2;
    else if (!along && stops->direction == LV_GRAD_DIR_VER) travel.y1 = inner->y1, travel.y2 = inner->y2;
    const int32_t top = layer->_clip_area.y1;
    if (fill_radius < track_radius && !lv_area_is_in(fill, box, track_radius)
        && bar_draw_cut(layer, paint, stops, fill, &travel, box, track_radius)) return;
    if (stops->direction != LV_GRAD_DIR_NONE) paint_ramp_draw(layer, paint->bg_color, stops, paint->bg_opa, fill, &travel, fill_radius);
    else lv_draw_rect(layer, paint, fill);
    layer->_clip_area.y1 = top;
}
