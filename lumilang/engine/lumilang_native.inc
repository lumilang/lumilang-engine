/* The native object base: every kind LumiLang draws itself (arc, bar, slider, toggle, button) is a class made from one
 * kind record, routed through one event handler, read and set through one value interface, repainted by one helper,
 * and given its press look and eases from one table. A part of lumilang.c. @req UI-124 */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* The eases and the press look the kinds share, as lv_theme_default gave them; LumiLang's own numbers now. */
enum {
    NATIVE_EASE_MS = 80,          /* transition_normal: into a state */
    NATIVE_EASE_BACK_DELAY = 70,  /* transition_delayed: back out of it, after this */
    NATIVE_DARKEN = 35,           /* pressed: black over the object and its children */
};

typedef struct {
    lv_obj_class_t object_class;   /* first: an object's class is its kind */
    void (*draw)(lv_obj_t *object, lv_layer_t *layer);
    void (*event)(lv_obj_t *object, lv_event_t *event);   /* every other event, after the base class's */
    int32_t (*value)(lv_obj_t *object);                   /* NULL for a kind with no value */
    void (*value_set)(lv_obj_t *object, int32_t value);
    void (*range)(lv_obj_t *object, int32_t *min, int32_t *max);   /* as the document gave it, in steps of 2^-shift */
    void (*range_set)(lv_obj_t *object, bound_range_t range);
} native_kind_t;

static void native_event(const lv_obj_class_t *object_class, lv_event_t *event)
{
    if (lv_obj_event_base(object_class, event) != LV_RESULT_OK) return;
    const native_kind_t *kind = (const native_kind_t *) object_class;
    lv_obj_t *object = lv_event_get_current_target(event);
    if (lv_event_get_code(event) == LV_EVENT_DRAW_MAIN && kind->draw) kind->draw(object, lv_event_get_layer(event));
    else if (kind->event) kind->event(object, event);
}

static lv_obj_t *native_create(const native_kind_t *kind, lv_obj_t *parent)
{
    lv_obj_t *object = lv_obj_class_create_obj(&kind->object_class, parent);
    lv_obj_class_init_obj(object);
    return object;
}

static bool native_is(const lv_obj_t *object, const native_kind_t *kind)
{
    return object && lv_obj_check_type(object, &kind->object_class);
}

/* What moved from `was` to `now`, each grown by `edge`: one area where the two meet, else each on its own. */
static void native_repaint(lv_obj_t *object, lv_area_t was, lv_area_t now, int32_t edge)
{
    lv_area_increase(&was, edge, edge);
    lv_area_increase(&now, edge, edge);
    if (lv_area_is_on(&was, &now)) {
        lv_area_join(&was, &was, &now);
        lv_obj_invalidate_area(object, &was);
        return;
    }
    lv_obj_invalidate_area(object, &was);
    lv_obj_invalidate_area(object, &now);
}

static const native_kind_t *native_kind_of(const lv_obj_t *object)
{
    const lv_obj_class_t *object_class = object ? lv_obj_get_class(object) : NULL;
    return object_class && object_class->event_cb == native_event ? (const native_kind_t *) object_class : NULL;
}

/* lv_map() with its difference and product in 64 bits: its (value - in_min) * (out_max - out_min) wraps int32 past a few million. @req SEC-22 */
static int32_t native_value_map(int32_t value, int32_t in_min, int32_t in_max, int32_t out_min, int32_t out_max)
{
    if (in_max == in_min) return out_min;
    bool rising = in_max > in_min;
    if (rising ? value >= in_max : value <= in_max) return out_max;
    if (rising ? value <= in_min : value >= in_min) return out_min;
    return (int32_t) (((int64_t) value - in_min) * ((int64_t) out_max - out_min) / ((int64_t) in_max - in_min) + out_min);
}

#ifndef LUMILANG_LVGL_MOCK   /* the kinds' own value interface and repaint; lvmock's bar, slider and arc are its widgets, read by class */

static bool native_holds_value(const lv_obj_t *object)
{
    const native_kind_t *kind = native_kind_of(object);
    return kind && kind->value;
}

/* A value a key edits: a kind with a value whose class says editable (arc, slider). */
static bool native_editable(lv_obj_t *object)
{
    return native_holds_value(object) && lv_obj_is_editable(object);
}

/* The four below take only an object native_holds_value() said yes to. */
static int32_t native_value(lv_obj_t *object) { return native_kind_of(object)->value(object); }
static void native_value_set(lv_obj_t *object, int32_t value) { native_kind_of(object)->value_set(object, value); }
static void native_range(lv_obj_t *object, int32_t *min, int32_t *max) { native_kind_of(object)->range(object, min, max); }
static void native_range_set(lv_obj_t *object, bound_range_t range) { native_kind_of(object)->range_set(object, range); }

#endif

static const lv_style_prop_t NATIVE_EASED[] = {   /* what the eases move */
    LV_STYLE_BG_OPA, LV_STYLE_BG_COLOR, LV_STYLE_TRANSFORM_WIDTH, LV_STYLE_TRANSFORM_HEIGHT, LV_STYLE_TRANSLATE_Y,
    LV_STYLE_TRANSLATE_X, LV_STYLE_TRANSFORM_ROTATION, LV_STYLE_TRANSFORM_SCALE_X, LV_STYLE_TRANSFORM_SCALE_Y,
    LV_STYLE_RECOLOR_OPA, LV_STYLE_RECOLOR, 0,
};
static const lv_style_transition_dsc_t NATIVE_EASE = {
    .props = NATIVE_EASED, .path_xcb = lv_anim_path_linear, .time = NATIVE_EASE_MS,
};
static const lv_style_transition_dsc_t NATIVE_EASE_BACK = {
    .props = NATIVE_EASED, .path_xcb = lv_anim_path_linear, .time = NATIVE_EASE_MS, .delay = NATIVE_EASE_BACK_DELAY,
};

static const lv_style_const_prop_t NATIVE_BACK[] = { LV_STYLE_CONST_TRANSITION(&NATIVE_EASE_BACK), LV_STYLE_CONST_PROPS_END };
static const lv_style_const_prop_t NATIVE_PRESSED[] = {
    LV_STYLE_CONST_RECOLOR(LV_COLOR_MAKE(0, 0, 0)), LV_STYLE_CONST_RECOLOR_OPA(NATIVE_DARKEN), LV_STYLE_CONST_PROPS_END,
};
static const lv_style_const_prop_t NATIVE_DISABLED[] = {   /* grey lightened twice, half over */
    LV_STYLE_CONST_RECOLOR(LV_COLOR_MAKE(0xE0, 0xE0, 0xE0)), LV_STYLE_CONST_RECOLOR_OPA(LV_OPA_50), LV_STYLE_CONST_PROPS_END,
};
static LV_STYLE_CONST_INIT(s_native_back, NATIVE_BACK);
static LV_STYLE_CONST_INIT(s_native_pressed, NATIVE_PRESSED);
static LV_STYLE_CONST_INIT(s_native_disabled, NATIVE_DISABLED);

static struct {
    lv_style_t grow;     /* grown by 3 dpx and eased in, while pressed */
    lv_style_t edited;   /* the red outline while a key edits a value */
    int32_t key;         /* the scale they were made at: lv_dpx(100) x lumilang_density() */
} s_native_look;

/* The look's lengths at this display's dpi, doubled where the host draws at density 2 (density_theme.c's twin). */
static void native_look_made(void)
{
    int32_t key = lv_dpx(100) * lumilang_density();
    if (s_native_look.key == key) return;
    bool again = s_native_look.key != 0;
    s_native_look.key = key;
    if (again) {
        lv_style_reset(&s_native_look.grow);
        lv_style_reset(&s_native_look.edited);
    }
    lv_style_init(&s_native_look.grow);
    lv_style_set_transform_width(&s_native_look.grow, LUMILANG_PX(lv_dpx(3)));
    lv_style_set_transform_height(&s_native_look.grow, LUMILANG_PX(lv_dpx(3)));
    lv_style_set_transition(&s_native_look.grow, &NATIVE_EASE);
    lv_style_init(&s_native_look.edited);
    lv_style_set_outline_color(&s_native_look.edited, lv_palette_main(LV_PALETTE_RED));
    lv_style_set_outline_width(&s_native_look.edited, LUMILANG_PX(lv_dpx(3)));
    lv_style_set_outline_opa(&s_native_look.edited, LV_OPA_50);
    if (again) lv_obj_report_style_change(NULL);
}

#ifndef LUMILANG_LVGL_MOCK

/* The LumiLang type of a native object or a scale's (lumilang_dial.inc), as the tree dump names it; NULL for any other. */
const char *lumilang_native_type(lv_obj_t *object)
{
#if LUMILANG_RECORDS
    (void) object;
    return NULL;   /* a slider, a bar or a scale is a record here */
#else
    const native_kind_t *kind = native_kind_of(object);
    return kind ? kind->object_class.name : scale_is(object) ? lumilang_scale_class.name : NULL;
#endif
}

#else

static bool native_holds_value(const lv_obj_t *object)
{
    if (native_kind_of(object)) return native_kind_of(object)->value;
    return object && (lv_obj_check_type(object, &lv_slider_class) || lv_obj_check_type(object, &lv_arc_class) ||
                      lv_obj_check_type(object, &lv_bar_class));
}

static bool native_editable(lv_obj_t *object)
{
    if (native_kind_of(object)) return native_kind_of(object)->value && lv_obj_is_editable(object);
    return object && (lv_obj_check_type(object, &lv_slider_class) || lv_obj_check_type(object, &lv_arc_class));
}

static int32_t native_value(lv_obj_t *object)
{
    if (native_kind_of(object)) return native_kind_of(object)->value(object);
    if (lv_obj_check_type(object, &lv_slider_class)) return lv_slider_get_value(object);
    return lv_obj_check_type(object, &lv_arc_class) ? lv_arc_get_value(object) : lv_bar_get_value(object);
}

static void native_value_set(lv_obj_t *object, int32_t value)
{
    if (native_kind_of(object)) native_kind_of(object)->value_set(object, value);
    else if (lv_obj_check_type(object, &lv_slider_class)) lv_slider_set_value(object, value, LV_ANIM_OFF);
    else if (lv_obj_check_type(object, &lv_arc_class)) lv_arc_set_value(object, value);
    else lv_bar_set_value(object, value, LV_ANIM_OFF);
}

static void native_range(lv_obj_t *object, int32_t *min, int32_t *max)
{
    if (native_kind_of(object)) {
        native_kind_of(object)->range(object, min, max);
        return;
    }
    bool slider = lv_obj_check_type(object, &lv_slider_class);
    *min = slider ? lv_slider_get_min_value(object) : lv_arc_get_min_value(object);
    *max = slider ? lv_slider_get_max_value(object) : lv_arc_get_max_value(object);
}

static void native_range_set(lv_obj_t *object, bound_range_t range)
{
    if (native_kind_of(object)) native_kind_of(object)->range_set(object, range);
    else if (lv_obj_check_type(object, &lv_slider_class)) lv_slider_set_range(object, range.min, range.max);
    else if (lv_obj_check_type(object, &lv_arc_class)) lv_arc_set_range(object, range.min, range.max);
    else lv_bar_set_range(object, range.min, range.max);
}

#endif
