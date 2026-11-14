/* The native object base: a class made from one kind record, routed through one event handler and read and set through
 * one value interface; no kind is made any more (an arc is a record), so it answers for no object until lumilang_focus.inc's
 * object stops go; and the eases and press look every control record shares. A part of lumilang.c. @req UI-124 */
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

/* @lv-obj-del FA1 native_is: lv_obj_check_type -> native_kind_of */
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

/* @lv-obj-del WG1 native_look_made,native_range_set: lv_obj_check_type*12 lv_obj_is_editable lv_obj_report_style_change -> native_holds_value */
static bool native_holds_value(const lv_obj_t *object)
{
    const native_kind_t *kind = native_kind_of(object);
    return kind && kind->value;
}

/* A value a key edits: a kind with a value whose class says editable. */
static bool native_editable(lv_obj_t *object)
{
    return native_holds_value(object) && lv_obj_is_editable(object);
}

/* The three below take only an object native_holds_value() said yes to. */
static int32_t native_value(lv_obj_t *object) { return native_kind_of(object)->value(object); }
static void native_value_set(lv_obj_t *object, int32_t value) { native_kind_of(object)->value_set(object, value); }
static void native_range(lv_obj_t *object, int32_t *min, int32_t *max) { native_kind_of(object)->range(object, min, max); }
