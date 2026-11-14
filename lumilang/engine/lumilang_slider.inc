/* A `slider` record's arithmetic: a bar (lumilang_bar.inc) with a knob at the fill's end that a finger drags along the
 * track; where the knob sits and which value a finger asks for. A part of lumilang.c. @req UI-124 */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* As lv_slider: along its width when at least as wide as tall. */
static bool slider_across(lv_obj_t *object)
{
    return lv_obj_get_width(object) >= lv_obj_get_height(object);
}

/* The knob's padding, the theme's knob: it stands this far past the track. */
static int32_t slider_knob_pad(void)
{
    return LUMILANG_PX(lv_dpx(6));
}

/* The knob on a fill, as lv_slider's draw_knob() and position_knob() placed it: a disc as thick as the slider (`knob`
 * comes in as its box), centred on the fill's moving end, out by its padding and grown by `grow` each way. */
/* @lv-obj-del D1 slider_knob_at: lv_obj_get_height lv_obj_get_width lv_obj_get_style_transform_width lv_obj_get_style_transform_height -> slider_knob_in */
static lv_area_t slider_knob_in(lv_area_t knob, const lv_area_t *fill, bool backwards, int32_t grow)
{
    if (lv_area_get_width(&knob) >= lv_area_get_height(&knob)) {
        int32_t size = lv_area_get_height(&knob);
        knob.x1 = (backwards ? fill->x1 : fill->x2) - (size >> 1);
        knob.x2 = knob.x1 + size - 1;
    } else {
        int32_t size = lv_area_get_width(&knob);
        knob.y1 = (backwards ? fill->y2 : fill->y1) - (size >> 1);
        knob.y2 = knob.y1 + size - 1;
    }
    lv_area_increase(&knob, slider_knob_pad() + grow, slider_knob_pad() + grow);
    return knob;
}

/* How far along the track `box` a finger at `at` is, and the track's `length`, as lv_slider's update_knob_pos() read
 * them: from the far end when `backwards`. */
/* @lv-obj-del D1 slider_value_under: lv_obj_get_style_pad_left lv_obj_get_style_pad_right lv_obj_get_width -> slider_reach_in */
/* @lv-obj-del D1 slider_value_under: lv_obj_get_style_pad_top lv_obj_get_style_pad_bottom lv_obj_get_height -> slider_reach_in */
static int32_t slider_reach_in(const lv_area_t *box, lv_point_t at, bool backwards, int32_t *length)
{
    if (lv_area_get_width(box) >= lv_area_get_height(box)) {
        *length = lv_area_get_width(box);
        return backwards ? box->x2 - at.x : at.x - box->x1;
    }
    *length = lv_area_get_height(box);
    return backwards ? at.y - box->y1 : box->y2 - at.y;
}

/* The value `reach` px along a track of `length` asks for, in 32 bits (lumim_scale_rounded()): the reach is held to the
 * track first, where the value is held to its range anyway. No length counts as one pixel. */
/* @lv-obj-del WG1 slider_backwards,slider_chain,slider_create,slider_draw_knob: lv_obj_add_style*3 lv_obj_calculate_ext_draw_size*2 -> slider_value_at */
/* @lv-obj-del WG1 slider_event,slider_follow,slider_init,slider_knob_at: lv_obj_get_height lv_obj_get_style_base_dir -> slider_value_at */
/* @lv-obj-del WG1 slider_knob_repaint,slider_value_set,slider_value_under: lv_obj_get_style_pad_bottom lv_obj_get_style_pad_left -> slider_value_at */
/* @lv-obj-del WG1 slider_value_under: lv_obj_get_style_pad_right lv_obj_get_style_pad_top lv_obj_get_style_transform_height*2 -> slider_value_at */
/* @lv-obj-del WG1 slider_value_under: lv_obj_get_style_transform_width*2 lv_obj_get_width lv_obj_has_flag lv_obj_init_draw_rect_dsc -> slider_value_at */
/* @lv-obj-del WG1 slider_value_under: lv_obj_invalidate lv_obj_refresh_ext_draw_size lv_obj_send_event lv_obj_set_ext_click_area -> slider_value_at */
/* @lv-obj-del WG1 slider_value_under: lv_obj_set_scroll_chain_hor*4 lv_obj_set_scroll_chain_ver*3 lv_obj_set_scroll_on_focus -> slider_value_at */
/* @lv-obj-del WG1 slider_value_under: lv_obj_set_scrollable lv_obj_transform_point*2 -> slider_value_at */
static int32_t slider_value_at(int32_t reach, int32_t length, int32_t min, int32_t max)
{
    length = LV_MAX(length, 1);
    return min + lumim_scale_rounded(LV_CLAMP(0, reach, length), max - min, length);
}
