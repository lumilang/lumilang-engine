/* A `slider`: a bar (lumilang_bar.inc) with a knob at the fill's end that a finger drags along the track. It draws the
 * knob itself (lv_draw_rect), takes the value from the finger, and repaints only the stretch the fill and the knob
 * moved over. A part of lumilang.c. @req UI-124 */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

#ifndef LUMILANG_LVGL_MOCK   /* lvmock has no object classes: there a slider is the mock's */

typedef struct {
    lumilang_bar_t bar;
    lv_area_t knob;          /* the knob as last drawn: what a press must land on */
    lv_point_t pressed_at;   /* where the press began, in the slider's own frame */
    bool dragging;           /* past the scroll limit (or let go): the finger writes the value */
} lumilang_slider_t;

/* lv_theme_default's slider look beyond the bar's: a round knob, grown while pressed and eased both ways, and the
 * red outline while edited, as added styles in its order. Not here: colours LumiLang sets locally, the FOCUS_KEY outline
 * the focus ring outranks, and the knob's padding, which nothing in LumiLang sets: slider_knob_pad(). */
static const lv_style_prop_t SLIDER_EASED[] = {   /* the theme's trans_props */
    LV_STYLE_BG_OPA, LV_STYLE_BG_COLOR, LV_STYLE_TRANSFORM_WIDTH, LV_STYLE_TRANSFORM_HEIGHT, LV_STYLE_TRANSLATE_Y,
    LV_STYLE_TRANSLATE_X, LV_STYLE_TRANSFORM_ROTATION, LV_STYLE_TRANSFORM_SCALE_X, LV_STYLE_TRANSFORM_SCALE_Y,
    LV_STYLE_RECOLOR_OPA, LV_STYLE_RECOLOR, 0,
};
static const lv_style_transition_dsc_t SLIDER_EASE_BACK = {   /* transition_delayed */
    .props = SLIDER_EASED, .path_xcb = lv_anim_path_linear, .time = LV_THEME_DEFAULT_TRANSITION_TIME, .delay = 70,
};
static const lv_style_transition_dsc_t SLIDER_EASE = {   /* transition_normal */
    .props = SLIDER_EASED, .path_xcb = lv_anim_path_linear, .time = LV_THEME_DEFAULT_TRANSITION_TIME,
};
static const lv_style_const_prop_t SLIDER_KNOB[] = {   /* knob's rounding; transition_delayed */
    LV_STYLE_CONST_RADIUS(LV_RADIUS_CIRCLE), LV_STYLE_CONST_TRANSITION(&SLIDER_EASE_BACK), LV_STYLE_CONST_PROPS_END,
};
static LV_STYLE_CONST_INIT(s_slider_knob, SLIDER_KNOB);

static struct {
    lv_style_t edited;   /* outline_secondary: seen while a key edits a slider focused other than by a key */
    lv_style_t grow;     /* grow and transition_normal, while pressed */
    int32_t key;         /* the scale they were made at: lv_dpx(100) x lumilang_density() */
} s_slider_look;

/* The theme's lengths at this display's dpi, doubled where the host draws at density 2 (density_theme.c's twin). */
static void slider_look_made(void)
{
    int32_t key = lv_dpx(100) * lumilang_density();
    if (s_slider_look.key == key) return;
    bool again = s_slider_look.key != 0;
    s_slider_look.key = key;
    if (again) {
        lv_style_reset(&s_slider_look.edited);
        lv_style_reset(&s_slider_look.grow);
    }
    lv_style_init(&s_slider_look.edited);
    lv_style_set_outline_color(&s_slider_look.edited, lv_palette_main(LV_PALETTE_RED));
    lv_style_set_outline_width(&s_slider_look.edited, LUMILANG_PX(lv_dpx(3)));
    lv_style_set_outline_opa(&s_slider_look.edited, LV_OPA_50);
    lv_style_init(&s_slider_look.grow);
#if LV_THEME_DEFAULT_GROW
    lv_style_set_transform_width(&s_slider_look.grow, LUMILANG_PX(lv_dpx(3)));
    lv_style_set_transform_height(&s_slider_look.grow, LUMILANG_PX(lv_dpx(3)));
#endif
    lv_style_set_transition(&s_slider_look.grow, &SLIDER_EASE);
    if (again) lv_obj_report_style_change(NULL);
}

/* The knob's padding, the theme's knob: it stands this far past the track. */
static int32_t slider_knob_pad(void)
{
    return LUMILANG_PX(lv_dpx(6));
}

/* As lv_slider: along its width when at least as wide as tall. */
static bool slider_across(lv_obj_t *object)
{
    return lv_obj_get_width(object) >= lv_obj_get_height(object);
}

/* The fill runs from the far end: a range given high to low, or right to left. */
static bool slider_backwards(lv_obj_t *object)
{
    return ((lumilang_bar_t *) object)->reversed
           != (slider_across(object) && lv_obj_get_style_base_dir(object, LV_PART_MAIN) == LV_BASE_DIR_RTL);
}

/* The knob on a fill, as lv_slider's draw_knob() and position_knob() place it: a disc as thick as the slider, centred
 * on the fill's moving end, out by its padding and grown by its transform. */
static lv_area_t slider_knob_at(lv_obj_t *object, const lv_area_t *fill)
{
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
    lv_area_increase(&knob, slider_knob_pad() + lv_obj_get_style_transform_width(object, LV_PART_KNOB),
                     slider_knob_pad() + lv_obj_get_style_transform_height(object, LV_PART_KNOB));
    return knob;
}

/* A value moved from `was`: the bar repaints its fill (bar_repaint()); this, the knob's way from one end to the other. */
static void slider_knob_repaint(lv_obj_t *object, int32_t was)
{
    bool along;
    lv_area_t before = bar_fill_at(object, was, &along), after = bar_fill_at(object, bar_value(object), &along);
    before = slider_knob_at(object, &before);
    after = slider_knob_at(object, &after);
    lv_area_t moved;
    lv_area_join(&moved, &before, &after);
    int32_t edge = lv_obj_calculate_ext_draw_size(object, LV_PART_KNOB);
    lv_area_increase(&moved, edge, edge);
    lv_obj_invalidate_area(object, &moved);
}

/* The value a finger at `at` asks for, as lv_slider's update_knob_pos() reads it off the track. */
static int32_t slider_value_under(lv_obj_t *object, lv_point_t at)
{
    lumilang_bar_t *bar = (lumilang_bar_t *) object;
    int32_t range = bar->max - bar->min, reach, length;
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
    if (!length) return reach;
    return (int32_t) (((int64_t) reach * range + length / 2) / length) + bar->min;
}

/* A finger on the slider: nothing until it has moved the scroll limit along the axis (unless `now`), then the value
 * under it, the axis's scroll chain released for as long as it holds. */
static void slider_follow(lv_obj_t *object, bool now)
{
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
    int32_t value = LV_CLAMP(bar->min, slider_value_under(object, at), bar->max);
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
    slider_look_made();
    lv_obj_add_style(object, &s_slider_look.edited, LV_STATE_EDITED);
    lv_obj_add_style(object, &s_slider_knob, LV_PART_KNOB);
    lv_obj_add_style(object, &s_slider_look.grow, LV_PART_KNOB | LV_STATE_PRESSED);
    lv_obj_set_scroll_chain_hor(object, false);
    lv_obj_set_scrollable(object, false);
    lv_obj_set_scroll_on_focus(object, true);
    lv_obj_set_ext_click_area(object, LV_DPX(8));
}

/* No LV_EVENT_KEY or _ROTARY, which lv_slider steps on: LumiLang's keys edit a slider themselves (lumilang_focus.inc) and
 * hand LVGL nothing but ENTER for a node that is not editable, and no board has an encoder. */
static void slider_event(const lv_obj_class_t *object_class, lv_event_t *event)
{
    if (lv_obj_event_base(object_class, event) != LV_RESULT_OK) return;   /* the bar's track and fill first */
    lv_event_code_t code = lv_event_get_code(event);
    lv_obj_t *object = lv_event_get_current_target(event);
    lumilang_slider_t *slider = (lumilang_slider_t *) object;
    if (code == LV_EVENT_HIT_TEST) {   /* the knob only, with the click area round it */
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
    } else if (code == LV_EVENT_DRAW_MAIN) {
        slider_draw_knob(object, lv_event_get_layer(event));
    }
}

static const lv_obj_class_t lumilang_slider_class = {
    .base_class = &lumilang_bar_class,
    .constructor_cb = slider_init,
    .event_cb = slider_event,
    .editable = LV_OBJ_CLASS_EDITABLE_TRUE,
    .group_def = LV_OBJ_CLASS_GROUP_DEF_TRUE,
    .instance_size = sizeof(lumilang_slider_t),
    .name = "lumilang_slider",
};

static bool slider_is(const lv_obj_t *object) { return object && lv_obj_check_type(object, &lumilang_slider_class); }

static lv_obj_t *slider_create(lv_obj_t *parent)
{
    lv_obj_t *object = lv_obj_class_create_obj(&lumilang_slider_class, parent);
    lv_obj_class_init_obj(object);
    return object;
}

static int32_t slider_value(lv_obj_t *object) { return bar_value(object); }

/* As lv_slider_get_min_value() and _max_value(): a range given high to low reads back that way. */
static int32_t slider_min(lv_obj_t *object)
{
    lumilang_bar_t *bar = (lumilang_bar_t *) object;
    return bar->reversed ? bar->max : bar->min;
}

static int32_t slider_max(lv_obj_t *object)
{
    lumilang_bar_t *bar = (lumilang_bar_t *) object;
    return bar->reversed ? bar->min : bar->max;
}

static void slider_value_set(lv_obj_t *object, int32_t value)
{
    int32_t was = bar_value(object);
    bar_value_set(object, value);
    if (bar_value(object) != was) slider_knob_repaint(object, was);
}

static void slider_range_set(lv_obj_t *object, int32_t min, int32_t max) { bar_range_set(object, min, max); }

#else

static bool slider_is(const lv_obj_t *object) { return object && lv_obj_check_type(object, &lv_slider_class); }
static lv_obj_t *slider_create(lv_obj_t *parent) { return lv_slider_create(parent); }
static int32_t slider_value(lv_obj_t *object) { return lv_slider_get_value(object); }
static int32_t slider_min(lv_obj_t *object) { return lv_slider_get_min_value(object); }
static int32_t slider_max(lv_obj_t *object) { return lv_slider_get_max_value(object); }
static void slider_value_set(lv_obj_t *object, int32_t value) { lv_slider_set_value(object, value, LV_ANIM_OFF); }
static void slider_range_set(lv_obj_t *object, int32_t min, int32_t max) { lv_slider_set_range(object, min, max); }

#endif

bool lumilang_slider_is(lv_obj_t *object) { return slider_is(object); }
int32_t lumilang_slider_value(lv_obj_t *object) { return slider_value(object); }
