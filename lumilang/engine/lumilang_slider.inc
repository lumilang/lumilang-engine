/* A `slider`: a bar (lumilang_bar.inc) with a knob at the fill's end that a finger drags along the track. It draws the
 * knob itself (lv_draw_rect), takes the value from the finger, and repaints only the stretch the fill and the knob
 * moved over. A part of lumilang.c. @req UI-124 */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* As lv_slider: along its width when at least as wide as tall. */
static bool slider_across(lv_obj_t *object)
{
    return lv_obj_get_width(object) >= lv_obj_get_height(object);
}

#ifndef LUMILANG_LVGL_MOCK   /* lvmock has no object classes: there a slider is the mock's */

typedef struct {
    lumilang_bar_t bar;
    lv_area_t knob;          /* the knob as last drawn: what a press must land on */
    lv_point_t pressed_at;   /* where the press began, in the slider's own frame */
    bool dragging;           /* past the scroll limit (or let go): the finger writes the value */
} lumilang_slider_t;

/* lv_theme_default's slider look beyond the bar's: a round knob, grown while pressed and eased both ways, and the
 * red outline while edited, as added styles in its order (the grow and the outline are the native look's). Not here:
 * colours LumiLang sets locally, the FOCUS_KEY outline the focus ring outranks, and the knob's padding, which nothing in
 * LumiLang sets: slider_knob_pad(). */
static const lv_style_const_prop_t SLIDER_KNOB[] = {   /* knob's rounding; transition_delayed */
    LV_STYLE_CONST_RADIUS(LV_RADIUS_CIRCLE), LV_STYLE_CONST_TRANSITION(&NATIVE_EASE_BACK), LV_STYLE_CONST_PROPS_END,
};
static LV_STYLE_CONST_INIT(s_slider_knob, SLIDER_KNOB);

/* The knob's padding, the theme's knob: it stands this far past the track. */
static int32_t slider_knob_pad(void)
{
    return LUMILANG_PX(lv_dpx(6));
}

/* The fill runs from the far end: a range given high to low, or right to left. */
static bool slider_backwards(lv_obj_t *object)
{
    return ((lumilang_bar_t *) object)->reversed
           != (slider_across(object) && lv_obj_get_style_base_dir(object, LV_PART_MAIN) == LV_BASE_DIR_RTL);
}

#if LUMILANG_RECORDS
/* The knob on a fill, as lv_slider's draw_knob() and position_knob() place it: a disc as thick as the slider (`knob`
 * comes in as the slider's box), centred on the fill's moving end, out by its padding and grown by its transform. No
 * object: a slider object and a slider record both place their knob here. */
static lv_area_t slider_knob_in(lv_area_t knob, const lv_area_t *fill, bool backwards, int32_t grow_w, int32_t grow_h)
#else
/* The knob on a fill, as lv_slider's draw_knob() and position_knob() place it: a disc as thick as the slider, centred
 * on the fill's moving end, out by its padding and grown by its transform. */
static lv_area_t slider_knob_at(lv_obj_t *object, const lv_area_t *fill)
#endif
{
#if LUMILANG_RECORDS
    if (lv_area_get_width(&knob) >= lv_area_get_height(&knob)) {
        int32_t size = lv_area_get_height(&knob);
        knob.x1 = (backwards ? fill->x1 : fill->x2) - (size >> 1);
        knob.x2 = knob.x1 + size - 1;
    } else {
        int32_t size = lv_area_get_width(&knob);
        knob.y1 = (backwards ? fill->y2 : fill->y1) - (size >> 1);
        knob.y2 = knob.y1 + size - 1;
    }
#else
    lv_area_t knob = object->coords;
    bool backwards = slider_backwards(object);
    if (slider_across(object)) {
        int32_t size = lv_obj_get_height(object);
        knob.x1 = (backwards ? fill->x1 : fill->x2) - (size >> 1);
        knob.x2 = knob.x1 + size - 1;
    } else {
        int32_t size = lv_obj_get_width(object);
        knob.y1 = (backwards ? fill->y2 : fill->y1) - (size >> 1);
        knob.y2 = knob.y1 + size - 1;
    }
#endif
#if LUMILANG_RECORDS
    lv_area_increase(&knob, slider_knob_pad() + grow_w, slider_knob_pad() + grow_h);
#else
    lv_area_increase(&knob, slider_knob_pad() + lv_obj_get_style_transform_width(object, LV_PART_KNOB),
                     slider_knob_pad() + lv_obj_get_style_transform_height(object, LV_PART_KNOB));
#endif
    return knob;
}

#if LUMILANG_RECORDS
/* slider_knob_in() for a slider object: its box, its direction and its knob's transform. */
static lv_area_t slider_knob_at(lv_obj_t *object, const lv_area_t *fill)
{
    return slider_knob_in(object->coords, fill, slider_backwards(object), lv_obj_get_style_transform_width(object, LV_PART_KNOB),
                          lv_obj_get_style_transform_height(object, LV_PART_KNOB));
}

#endif
/* A value moved from `was`: the bar repaints its fill (bar_repaint()); this, the knob where it was and where it is. */
static void slider_knob_repaint(lv_obj_t *object, int32_t was)
{
    bool along;
    lv_area_t before = bar_fill_at(object, was, &along), after = bar_fill_at(object, bar_value(object), &along);
    native_repaint(object, slider_knob_at(object, &before), slider_knob_at(object, &after),
                   lv_obj_calculate_ext_draw_size(object, LV_PART_KNOB));
}

#if LUMILANG_RECORDS
/* How far along its track a finger at `at` is, and the track's `length`, as lv_slider's update_knob_pos() reads them
 * off `box` less its padding (`pad`: left, right, top, bottom): from the far end when `backwards`. No object: a slider
 * object and a slider record both read the finger here. */
static int32_t slider_reach_in(const lv_area_t *box, const int32_t pad[4], lv_point_t at, bool backwards, int32_t *length)
{
    if (lv_area_get_width(box) >= lv_area_get_height(box)) {
        *length = lv_area_get_width(box) - pad[0] - pad[1];
        return backwards ? box->x2 - pad[1] - at.x : at.x - (box->x1 + pad[0]);
    }
    *length = lv_area_get_height(box) - pad[2] - pad[3];
    return backwards ? at.y - (box->y1 + pad[2]) : (box->y2 + pad[3]) - at.y;   /* lv_slider's own + */
}

/* The value `reach` px along a track of `length` asks for, in 32 bits (lumim_scale_rounded()): the reach is held to the
 * track first, where the value is held to its range anyway. No length counts as one pixel. */
static int32_t slider_value_at(int32_t reach, int32_t length, int32_t min, int32_t max)
{
    length = LV_MAX(length, 1);
    return min + lumim_scale_rounded(LV_CLAMP(0, reach, length), max - min, length);
}

/* slider_reach_in() and slider_value_at() for a slider object: its box, its padding, its direction and its range. */
static int32_t slider_value_under(lv_obj_t *object, lv_point_t at)
{
    lumilang_bar_t *bar = (lumilang_bar_t *) object;
    const int32_t pad[4] = { lv_obj_get_style_pad_left(object, LV_PART_MAIN), lv_obj_get_style_pad_right(object, LV_PART_MAIN),
                             lv_obj_get_style_pad_top(object, LV_PART_MAIN), lv_obj_get_style_pad_bottom(object, LV_PART_MAIN) };
    int32_t length, reach = slider_reach_in(&object->coords, pad, at, slider_backwards(object), &length);
    return slider_value_at(reach, length, bar->min, bar->max);
}
#else
/* In 64 bits until #4055: a finger far past a short track times a wide range overflows int32. No length counts as one pixel. */
static inline __attribute__((always_inline)) int32_t slider_value_at(int32_t reach, int32_t length, int32_t min, int32_t max)   /* FMT-30: its int64 stays in slider_follow */
{
    int64_t range = (int64_t) max - min;
    length = LV_MAX(length, 1);
    int64_t value = (reach * range + length / 2) / length + min;
    return (int32_t) LV_CLAMP((int64_t) min, value, (int64_t) max);
}

/* The value a finger at `at` asks for, as lv_slider's update_knob_pos() reads it off the track. */
static int32_t slider_value_under(lv_obj_t *object, lv_point_t at)
{
    lumilang_bar_t *bar = (lumilang_bar_t *) object;
    int32_t reach, length;
    bool backwards = slider_backwards(object);
    if (slider_across(object)) {
        int32_t left = lv_obj_get_style_pad_left(object, LV_PART_MAIN), right = lv_obj_get_style_pad_right(object, LV_PART_MAIN);
        length = lv_obj_get_width(object) - left - right;
        reach = backwards ? object->coords.x2 - right - at.x : at.x - (object->coords.x1 + left);
    } else {
        int32_t top = lv_obj_get_style_pad_top(object, LV_PART_MAIN), bottom = lv_obj_get_style_pad_bottom(object, LV_PART_MAIN);
        length = lv_obj_get_height(object) - top - bottom;
        reach = backwards ? at.y - (object->coords.y1 + top) : (object->coords.y2 + bottom) - at.y;   /* lv_slider's own + */
    }
    return slider_value_at(reach, length, bar->min, bar->max);
}
#endif

/* A finger on the slider: nothing until it has moved the scroll limit along the axis (unless `now`), then the value
 * under it, the axis's scroll chain released for as long as it holds. */
static void slider_follow(lv_obj_t *object, bool now)
{
    if (lv_obj_has_flag(object, LV_OBJ_FLAG_USER_1)) return;   /* `bind`: the drag has the finger */
    lumilang_slider_t *slider = (lumilang_slider_t *) object;
    lv_indev_t *indev = lv_indev_active();
    if (!indev || lv_indev_get_type(indev) != LV_INDEV_TYPE_POINTER) return;
    if (lv_indev_get_scroll_obj(indev) && !slider->dragging) return;
    lv_point_t at;
    lv_indev_get_point(indev, &at);
    lv_obj_transform_point(object, &at, LV_OBJ_POINT_TRANSFORM_FLAG_INVERSE_RECURSIVE);
    bool across = slider_across(object);
    if (!now && !slider->dragging &&
        LV_ABS(across ? at.x - slider->pressed_at.x : at.y - slider->pressed_at.y) < indev->scroll_limit) return;
    slider->dragging = true;
    lumilang_bar_t *bar = &slider->bar;
    int32_t value = slider_value_under(object, at);
    if (value == bar->value) return;
    int32_t was = bar->value;
    bar->value = value;
    if (across) lv_obj_set_scroll_chain_ver(object, false);
    else lv_obj_set_scroll_chain_hor(object, false);
    bar_repaint(object, was);
    slider_knob_repaint(object, was);
    lv_obj_send_event(object, LV_EVENT_VALUE_CHANGED, NULL);
}

static void slider_draw_knob(lv_obj_t *object, lv_layer_t *layer)
{
    lumilang_slider_t *slider = (lumilang_slider_t *) object;
    lv_draw_rect_dsc_t paint;
    lv_draw_rect_dsc_init(&paint);
    paint.base.layer = layer;
    lv_obj_init_draw_rect_dsc(object, LV_PART_KNOB, &paint);
    slider->knob = slider_knob_at(object, &slider->bar.fill);   /* the fill bar_draw() just drew */
    lv_draw_rect(layer, &paint, &slider->knob);
}

/* The axis's scroll chain: a page scrolls on across the slider, never along it while a finger holds it. */
static void slider_chain(lv_obj_t *object)
{
    bool across = slider_across(object);
    lv_obj_set_scroll_chain_ver(object, across);
    lv_obj_set_scroll_chain_hor(object, !across);
}

static void slider_init(const lv_obj_class_t *object_class, lv_obj_t *object)
{
    (void) object_class;
    native_look_made();
    lv_obj_add_style(object, &s_native_look.edited, LV_STATE_EDITED);
    lv_obj_add_style(object, &s_slider_knob, LV_PART_KNOB);
    lv_obj_add_style(object, &s_native_look.grow, LV_PART_KNOB | LV_STATE_PRESSED);
    lv_obj_set_scroll_chain_hor(object, false);
    lv_obj_set_scrollable(object, false);
    lv_obj_set_scroll_on_focus(object, true);
    lv_obj_set_ext_click_area(object, LV_DPX(8));
}

/* No LV_EVENT_KEY or _ROTARY, which lv_slider steps on: LumiLang's keys edit a slider themselves (lumilang_focus.inc) and
 * hand LVGL nothing but ENTER for a node that is not editable, and no board has an encoder. */
static void slider_event(lv_obj_t *object, lv_event_t *event)
{
    lv_event_code_t code = lv_event_get_code(event);
    lumilang_slider_t *slider = (lumilang_slider_t *) object;
    if (code == LV_EVENT_HIT_TEST) {   /* the knob only, with the click area round it; a drag's zone then widens it */
        lv_hit_test_info_t *info = lv_event_get_param(event);
        lv_area_t knob = slider->knob;
        int32_t pad = object->spec_attr ? object->spec_attr->ext_click_pad : 0;
        lv_area_increase(&knob, pad, pad);
        info->res = lv_area_is_point_on(&knob, info->point, 0);
    } else if (code == LV_EVENT_PRESSED) {
        lv_indev_t *indev = lv_event_get_indev(event);
        slider->pressed_at = (lv_point_t) { 0, 0 };
        if (indev) lv_indev_get_point(indev, &slider->pressed_at);
        lv_obj_transform_point(object, &slider->pressed_at, LV_OBJ_POINT_TRANSFORM_FLAG_INVERSE_RECURSIVE);
    } else if (code == LV_EVENT_PRESSING) {
        slider_follow(object, false);
    } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        slider_follow(object, true);
        slider->dragging = false;
        lv_obj_invalidate(object);
        lv_indev_t *indev = lv_event_get_indev(event);
        if (indev && lv_indev_get_type(indev) == LV_INDEV_TYPE_POINTER) {
            if (slider_across(object)) lv_obj_set_scroll_chain_ver(object, true);
            else lv_obj_set_scroll_chain_hor(object, true);
        }
    } else if (code == LV_EVENT_SIZE_CHANGED) {
        slider_chain(object);
        lv_obj_refresh_ext_draw_size(object);
    } else if (code == LV_EVENT_REFR_EXT_DRAW_SIZE) {   /* half the knob past the track, as lv_slider reserves it */
        int32_t grow_w = lv_obj_get_style_transform_width(object, LV_PART_KNOB);
        int32_t grow_h = lv_obj_get_style_transform_height(object, LV_PART_KNOB);
        int32_t reach = (LV_MIN(lv_obj_get_width(object) + 2 * grow_w, lv_obj_get_height(object) + 2 * grow_h) >> 1)
                        + slider_knob_pad() + 2 + lv_obj_calculate_ext_draw_size(object, LV_PART_KNOB);
        int32_t *size = lv_event_get_param(event);
        *size = LV_MAX(*size, reach);
    }
}

static void slider_value_set(lv_obj_t *object, int32_t value)
{
    int32_t was = bar_value(object);
    bar_value_set(object, value);
    if (bar_value(object) != was) slider_knob_repaint(object, was);
}

static const native_kind_t lumilang_slider_kind = {   /* the bar's track and fill first, through its base class */
    .object_class = {
        .base_class = &lumilang_bar_kind.object_class,
        .constructor_cb = slider_init,
        .event_cb = native_event,
        .editable = LV_OBJ_CLASS_EDITABLE_TRUE,
        .group_def = LV_OBJ_CLASS_GROUP_DEF_TRUE,
        .instance_size = sizeof(lumilang_slider_t),
        .name = "slider",
    },
    .draw = slider_draw_knob,
    .event = slider_event,
    .value = bar_value,
    .value_set = slider_value_set,
    .range = bar_bounds,
    .range_set = bar_range_set,
};

static lv_obj_t *slider_create(lv_obj_t *parent) { return native_create(&lumilang_slider_kind, parent); }

#else

static lv_obj_t *slider_create(lv_obj_t *parent) { return lv_slider_create(parent); }

#endif
