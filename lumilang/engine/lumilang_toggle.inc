/* A `toggle`: a plain object that draws its track and knob itself (lv_draw_rect) and slides the knob when it is
 * checked or unchecked, repainting the knob's travel only. A part of lumilang.c. @req UI-124 */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

enum { TOGGLE_AT_REST = -1, TOGGLE_TRAVEL = 256 };   /* lv_switch's anim_state: none running, and its end */

typedef struct {
    lv_obj_t base;
    int32_t travel;   /* the knob's way across while it slides, 0..TOGGLE_TRAVEL; TOGGLE_AT_REST when it does not */
} lumilang_toggle_t;

/* lv_theme_default's switch look as constant added styles in its order, so a class or `while` look still outranks
 * it. Not here: colours LumiLang sets locally, the FOCUS_KEY outline (the focus ring outranks it), and what nothing in
 * LumiLang sets, the knob's padding and the slide's time, kept as constants. One transition serves both track states. */
enum { TOGGLE_SLIDE_MS = 120 };   /* the theme's anim_fast */

static const lv_style_const_prop_t TOGGLE_ROUND_FILLED[] = {   /* bg_color_grey and circle; knob and bg_color_white */
    LV_STYLE_CONST_BG_OPA(LV_OPA_COVER), LV_STYLE_CONST_RADIUS(LV_RADIUS_CIRCLE), LV_STYLE_CONST_PROPS_END,
};
static const lv_style_const_prop_t TOGGLE_TRACK_ON[] = {   /* bg_color_primary */
    LV_STYLE_CONST_BG_OPA(LV_OPA_COVER), LV_STYLE_CONST_PROPS_END,
};
static const lv_style_const_prop_t TOGGLE_TRACK[] = {   /* circle and transition_normal */
    LV_STYLE_CONST_RADIUS(LV_RADIUS_CIRCLE), LV_STYLE_CONST_TRANSITION(&NATIVE_EASE), LV_STYLE_CONST_PROPS_END,
};
static LV_STYLE_CONST_INIT(s_toggle_round_filled, TOGGLE_ROUND_FILLED);
static LV_STYLE_CONST_INIT(s_toggle_track_on, TOGGLE_TRACK_ON);
static LV_STYLE_CONST_INIT(s_toggle_track, TOGGLE_TRACK);

/* The knob's padding, the theme's switch_knob: negative, so the knob sits inside the track; doubled where the host
 * draws at density 2 (density_theme.c's twin). */
static int32_t toggle_knob_pad(void)
{
    return -LUMILANG_PX(lv_dpx(4));
}

/* The end of both builds' knob functions, one text: `knob` moved `at` along a toggle that lies `across` (else stands),
 * a disc `size` wide, grown by the knob's padding. A macro, so that the shipped build's function is the code it was. */
#define TOGGLE_KNOB_PLACE(knob, across, at, size) \
    { \
        if (across) { \
            (knob).x1 += (at); \
            (knob).x2 = (knob).x1 + ((size) > 0 ? (size) - 1 : 0); \
        } else { \
            (knob).y2 -= (at); \
            (knob).y1 = (knob).y2 - ((size) > 0 ? (size) - 1 : 0); \
        } \
        lv_area_increase(&(knob), toggle_knob_pad(), toggle_knob_pad()); \
    }

#if LUMILANG_RECORDS
/* Where the knob sits in a toggle whose box is `knob`: a disc as tall as the toggle (as wide, upright), across by
 * `travel` (at rest: by `checked`), from the far end where `backwards`, inside its padding. No object: a toggle object
 * and a toggle record both place their knob here. */
static lv_area_t toggle_knob_in(lv_area_t knob, int32_t travel, bool checked, bool backwards)
{
    int32_t w = lv_area_get_width(&knob), h = lv_area_get_height(&knob);
    bool across = w >= h;
    int32_t size = across ? h : w, way = (across ? w : h) - size;
    int32_t at = travel == TOGGLE_AT_REST ? (checked ? way : 0) : way * travel / TOGGLE_TRAVEL;
    if (backwards) at = way - at;
    TOGGLE_KNOB_PLACE(knob, across, at, size);
    return knob;
}

/* toggle_knob_in() for a toggle object: its box, its state and its base direction. */
static lv_area_t toggle_knob_area(lv_obj_t *object, int32_t travel)
{
    return toggle_knob_in(object->coords, travel, lv_obj_has_state(object, LV_STATE_CHECKED),
                          lv_obj_get_style_base_dir(object, LV_PART_MAIN) == LV_BASE_DIR_RTL);
}
#else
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
    TOGGLE_KNOB_PLACE(knob, across, at, size);
    return knob;
}
#endif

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
    native_repaint(object, was, toggle_knob_area(object, travel), lv_obj_calculate_ext_draw_size(object, LV_PART_KNOB));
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
    lv_obj_add_style(object, &s_native_disabled, LV_STATE_DISABLED);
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

static void toggle_event(lv_obj_t *object, lv_event_t *event)
{
    lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_REFR_EXT_DRAW_SIZE) {   /* the knob past the track, as lv_switch reserves it */
        int32_t *size = lv_event_get_param(event);
        *size = LV_MAX(*size, toggle_knob_pad() + 2 + lv_obj_calculate_ext_draw_size(object, LV_PART_KNOB));   /* lv_switch's +2 */
        *size = LV_MAX(*size, lv_obj_calculate_ext_draw_size(object, LV_PART_INDICATOR));
    } else if (code == LV_EVENT_STATE_CHANGED) {
        if ((lv_event_get_prev_state(event) ^ lv_obj_get_state(object)) & LV_STATE_CHECKED) {
            toggle_slide(object);
            lv_obj_invalidate(object);
        }
    }
}

static const native_kind_t lumilang_toggle_kind = {
    .object_class = {
        .base_class = &lv_obj_class,
        .constructor_cb = toggle_init,
        .destructor_cb = toggle_release,
        .event_cb = native_event,
        .width_def = (4 * LV_DPI_DEF) / 10,
        .height_def = (4 * LV_DPI_DEF) / 17,
        .group_def = LV_OBJ_CLASS_GROUP_DEF_TRUE,
        .instance_size = sizeof(lumilang_toggle_t),
        .name = "toggle",
    },
    .draw = toggle_draw,
    .event = toggle_event,
};

static bool toggle_is(const lv_obj_t *object) { return native_is(object, &lumilang_toggle_kind); }
static lv_obj_t *toggle_create(lv_obj_t *parent) { return native_create(&lumilang_toggle_kind, parent); }
