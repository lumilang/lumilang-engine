/* A `toggle`: a plain object that draws its track and knob itself (lv_draw_rect) and slides the knob when it is
 * checked or unchecked, repainting the knob's travel only. A part of lumilang.c. @req UI-124 */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

#ifndef LUMILANG_LVGL_MOCK   /* lvmock has no object classes: there a toggle is the mock's switch */

enum { TOGGLE_AT_REST = -1, TOGGLE_TRAVEL = 256 };   /* lv_switch's anim_state: none running, and its end */

typedef struct {
    lv_obj_t base;
    int32_t travel;   /* the knob's way across while it slides, 0..TOGGLE_TRAVEL; TOGGLE_AT_REST when it does not */
} lumilang_toggle_t;

/* lv_theme_default's switch look as constant added styles in its order, so a class or `while` look still outranks
 * it. Not here: colours LumiLang sets locally, the FOCUS_KEY outline (the focus ring outranks it), and what nothing in
 * LumiLang sets, the knob's padding and the slide's time, kept as constants. One transition serves both track states. */
enum { TOGGLE_SLIDE_MS = 120 };   /* the theme's anim_fast */

static const lv_style_prop_t TOGGLE_EASED[] = {   /* the theme's trans_props */
    LV_STYLE_BG_OPA, LV_STYLE_BG_COLOR, LV_STYLE_TRANSFORM_WIDTH, LV_STYLE_TRANSFORM_HEIGHT, LV_STYLE_TRANSLATE_Y,
    LV_STYLE_TRANSLATE_X, LV_STYLE_TRANSFORM_ROTATION, LV_STYLE_TRANSFORM_SCALE_X, LV_STYLE_TRANSFORM_SCALE_Y,
    LV_STYLE_RECOLOR_OPA, LV_STYLE_RECOLOR, 0,
};
static const lv_style_transition_dsc_t TOGGLE_EASE = {   /* transition_normal */
    .props = TOGGLE_EASED, .path_xcb = lv_anim_path_linear, .time = LV_THEME_DEFAULT_TRANSITION_TIME,
};

static const lv_style_const_prop_t TOGGLE_ROUND_FILLED[] = {   /* bg_color_grey and circle; knob and bg_color_white */
    LV_STYLE_CONST_BG_OPA(LV_OPA_COVER), LV_STYLE_CONST_RADIUS(LV_RADIUS_CIRCLE), LV_STYLE_CONST_PROPS_END,
};
static const lv_style_const_prop_t TOGGLE_DISABLED[] = {   /* disabled: GREY lightened (darkened, dark theme) by 2 */
#if LV_THEME_DEFAULT_DARK
    LV_STYLE_CONST_RECOLOR(LV_COLOR_MAKE(0x61, 0x61, 0x61)),
#else
    LV_STYLE_CONST_RECOLOR(LV_COLOR_MAKE(0xE0, 0xE0, 0xE0)),
#endif
    LV_STYLE_CONST_RECOLOR_OPA(LV_OPA_50), LV_STYLE_CONST_PROPS_END,
};
static const lv_style_const_prop_t TOGGLE_TRACK_ON[] = {   /* bg_color_primary */
    LV_STYLE_CONST_BG_OPA(LV_OPA_COVER), LV_STYLE_CONST_PROPS_END,
};
static const lv_style_const_prop_t TOGGLE_TRACK[] = {   /* circle and transition_normal */
    LV_STYLE_CONST_RADIUS(LV_RADIUS_CIRCLE),
#if LV_THEME_DEFAULT_TRANSITION_TIME
    LV_STYLE_CONST_TRANSITION(&TOGGLE_EASE),
#endif
    LV_STYLE_CONST_PROPS_END,
};
static LV_STYLE_CONST_INIT(s_toggle_round_filled, TOGGLE_ROUND_FILLED);
static LV_STYLE_CONST_INIT(s_toggle_disabled, TOGGLE_DISABLED);
static LV_STYLE_CONST_INIT(s_toggle_track_on, TOGGLE_TRACK_ON);
static LV_STYLE_CONST_INIT(s_toggle_track, TOGGLE_TRACK);

/* The knob's padding, the theme's switch_knob: negative, so the knob sits inside the track; doubled where the host
 * draws at density 2 (density_theme.c's twin). */
static int32_t toggle_knob_pad(void)
{
    return -LUMILANG_PX(lv_dpx(4));
}

/* Where the knob sits: a disc as tall as the toggle (as wide, upright), across by `travel`, inside its padding. */
static lv_area_t toggle_knob_area(lv_obj_t *object, int32_t travel)
{
    lv_area_t knob = object->coords;
    int32_t w = lv_area_get_width(&object->coords), h = lv_area_get_height(&object->coords);
    bool across = w >= h;
    int32_t size = across ? h : w, way = (across ? w : h) - size;
    int32_t at = travel == TOGGLE_AT_REST ? (lv_obj_has_state(object, LV_STATE_CHECKED) ? way : 0)
                                          : way * travel / TOGGLE_TRAVEL;
    if (lv_obj_get_style_base_dir(object, LV_PART_MAIN) == LV_BASE_DIR_RTL) at = way - at;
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

static void toggle_draw(lv_obj_t *object, lv_layer_t *layer)
{
    lv_area_t track;
    lv_obj_get_content_coords(object, &track);
    lv_draw_rect_dsc_t paint;
    lv_draw_rect_dsc_init(&paint);
    paint.base.layer = layer;
    lv_obj_init_draw_rect_dsc(object, LV_PART_INDICATOR, &paint);
    lv_draw_rect(layer, &paint, &track);
    lv_area_t knob = toggle_knob_area(object, ((lumilang_toggle_t *) object)->travel);
    lv_draw_rect_dsc_init(&paint);
    paint.base.layer = layer;
    lv_obj_init_draw_rect_dsc(object, LV_PART_KNOB, &paint);
    lv_draw_rect(layer, &paint, &knob);
}

/* One frame of the slide: only the knob's way from where it was to where it is, and what its edge blends into. */
static void toggle_slid(void *var, int32_t travel)
{
    lv_obj_t *object = var;
    lumilang_toggle_t *toggle = var;
    lv_area_t was = toggle_knob_area(object, toggle->travel);
    toggle->travel = travel;
    lv_area_t now = toggle_knob_area(object, travel);
    int32_t edge = lv_obj_calculate_ext_draw_size(object, LV_PART_KNOB);
    lv_area_t moved = { LV_MIN(was.x1, now.x1) - edge, LV_MIN(was.y1, now.y1) - edge,
                        LV_MAX(was.x2, now.x2) + edge, LV_MAX(was.y2, now.y2) + edge };
    lv_obj_invalidate_area(object, &moved);
}

static void toggle_landed(lv_anim_t *slide)
{
    toggle_slid(slide->var, TOGGLE_AT_REST);
}

/* As lv_switch: a toggle not yet drawn shows its new state at once; one in a slide turns from where it is. */
static void toggle_slide(lv_obj_t *object)
{
    lumilang_toggle_t *toggle = (lumilang_toggle_t *) object;
    if (!object->rendered) return;
    bool on = lv_obj_has_state(object, LV_STATE_CHECKED);
    int32_t end = on ? TOGGLE_TRAVEL : 0;
    int32_t start = toggle->travel != TOGGLE_AT_REST ? toggle->travel : on ? 0 : TOGGLE_TRAVEL;
    lv_anim_delete(toggle, NULL);
    lv_anim_t slide;
    lv_anim_init(&slide);
    lv_anim_set_var(&slide, toggle);
    lv_anim_set_exec_cb(&slide, toggle_slid);
    lv_anim_set_values(&slide, start, end);
    lv_anim_set_completed_cb(&slide, toggle_landed);
    lv_anim_set_duration(&slide, TOGGLE_SLIDE_MS * (uint32_t) LV_ABS(start - end) / TOGGLE_TRAVEL);
    lv_anim_start(&slide);
}

static void toggle_init(const lv_obj_class_t *object_class, lv_obj_t *object)
{
    (void) object_class;
    ((lumilang_toggle_t *) object)->travel = TOGGLE_AT_REST;
    lv_obj_add_style(object, &s_toggle_round_filled, 0);
    lv_obj_add_style(object, &s_toggle_disabled, LV_STATE_DISABLED);
    lv_obj_add_style(object, &s_toggle_track_on, LV_PART_INDICATOR | LV_STATE_CHECKED);
    lv_obj_add_style(object, &s_toggle_track, LV_PART_INDICATOR);
    lv_obj_add_style(object, &s_toggle_round_filled, LV_PART_KNOB);
    lv_obj_set_scrollable(object, false);
    lv_obj_set_checkable(object, true);
    lv_obj_set_scroll_on_focus(object, true);
}

static void toggle_release(const lv_obj_class_t *object_class, lv_obj_t *object)
{
    (void) object_class;
    lv_anim_delete(object, NULL);
}

static void toggle_event(const lv_obj_class_t *object_class, lv_event_t *event)
{
    if (lv_obj_event_base(object_class, event) != LV_RESULT_OK) return;
    lv_event_code_t code = lv_event_get_code(event);
    lv_obj_t *object = lv_event_get_current_target(event);
    if (code == LV_EVENT_REFR_EXT_DRAW_SIZE) {   /* the knob past the track, as lv_switch reserves it */
        int32_t *size = lv_event_get_param(event);
        *size = LV_MAX(*size, toggle_knob_pad() + 2 + lv_obj_calculate_ext_draw_size(object, LV_PART_KNOB));   /* lv_switch's +2 */
        *size = LV_MAX(*size, lv_obj_calculate_ext_draw_size(object, LV_PART_INDICATOR));
    } else if (code == LV_EVENT_STATE_CHANGED) {
        if ((lv_event_get_prev_state(event) ^ lv_obj_get_state(object)) & LV_STATE_CHECKED) {
            toggle_slide(object);
            lv_obj_invalidate(object);
        }
    } else if (code == LV_EVENT_DRAW_MAIN) {
        toggle_draw(object, lv_event_get_layer(event));
    }
}

static const lv_obj_class_t lumilang_toggle_class = {
    .base_class = &lv_obj_class,
    .constructor_cb = toggle_init,
    .destructor_cb = toggle_release,
    .event_cb = toggle_event,
    .width_def = (4 * LV_DPI_DEF) / 10,
    .height_def = (4 * LV_DPI_DEF) / 17,
    .group_def = LV_OBJ_CLASS_GROUP_DEF_TRUE,
    .instance_size = sizeof(lumilang_toggle_t),
    .name = "lumilang_toggle",
};

static bool toggle_is(const lv_obj_t *object) { return object && lv_obj_check_type(object, &lumilang_toggle_class); }

static lv_obj_t *toggle_create(lv_obj_t *parent)
{
    lv_obj_t *object = lv_obj_class_create_obj(&lumilang_toggle_class, parent);
    lv_obj_class_init_obj(object);
    return object;
}

#else

static bool toggle_is(const lv_obj_t *object) { return object && lv_obj_check_type(object, &lv_switch_class); }
static lv_obj_t *toggle_create(lv_obj_t *parent) { return lv_switch_create(parent); }

#endif

bool lumilang_toggle_is(lv_obj_t *object) { return toggle_is(object); }
