/* A `toggle` record's knob: where it sits on its track at rest or in its slide. A part of lumilang.c. @req UI-124 */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

enum { TOGGLE_AT_REST = -1, TOGGLE_TRAVEL = 256 };   /* lv_switch's anim_state: none running, and its end */
enum { TOGGLE_SLIDE_MS = 120 };   /* the theme's anim_fast */

/* The knob's padding, the theme's switch_knob: negative, so the knob sits inside the track; doubled where the host
 * draws at density 2 (density_theme.c's twin). */
static int32_t toggle_knob_pad(void)
{
    return -LUMILANG_PX(lv_dpx(4));
}

/* Where the knob sits in a toggle whose box is `knob`: a disc as tall as the toggle (as wide, upright), across by
 * `travel` (at rest: by `checked`), inside its padding. */
/* @lv-obj-del WG1 toggle_draw,toggle_event,toggle_init,toggle_knob_area: lv_obj_add_style*5 lv_obj_calculate_ext_draw_size*3 -> toggle_knob_in */
/* @lv-obj-del WG1 toggle_landed,toggle_release,toggle_slid,toggle_slide: lv_obj_get_content_coords lv_obj_get_state -> toggle_knob_in */
/* @lv-obj-del WG1 toggle_slide: lv_obj_get_style_base_dir*2 lv_obj_has_state*3 lv_obj_init_draw_rect_dsc*2 lv_obj_invalidate -> toggle_knob_in */
/* @lv-obj-del WG1 toggle_slide: lv_obj_set_checkable lv_obj_set_scroll_on_focus lv_obj_set_scrollable -> toggle_knob_in */
static lv_area_t toggle_knob_in(lv_area_t knob, int32_t travel, bool checked)
{
    int32_t width = lv_area_get_width(&knob), height = lv_area_get_height(&knob);
    bool across = width >= height;
    int32_t size = across ? height : width, way = (across ? width : height) - size;
    int32_t at = travel == TOGGLE_AT_REST ? (checked ? way : 0) : way * travel / TOGGLE_TRAVEL;
    if (across) {
        knob.x1 += at;
        knob.x2 = knob.x1 + (size > 0 ? size - 1 : 0);
    } else {
        knob.y2 -= at;
        knob.y1 = knob.y2 - (size > 0 ? size - 1 : 0);
    }
    lv_area_increase(&knob, toggle_knob_pad(), toggle_knob_pad());
    return knob;
}
