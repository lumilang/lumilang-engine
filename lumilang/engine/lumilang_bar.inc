/* A `bar`: a plain object that draws the part of its track its value fills (lv_draw_rect, through a masked layer where
 * a gradient or a rounder track has to clip it), repainting only the span a value change moves. A part of lumilang.c.
 * @req UI-124 */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

enum { BAR_THINNEST = 4 };   /* lv_bar's LV_BAR_SIZE_MIN: a fill drawn at least this thick */

typedef struct {
    lv_obj_t base;
    int32_t value, min, max;   /* min <= max, in steps of 2^-shift of the document's unit; `reversed` keeps a range given high to low */
    uint8_t shift;
    lv_area_t fill;            /* the fill as last drawn */
    bool reversed;
} lumilang_bar_t;

_Static_assert(offsetof(lumilang_bar_t, value) == sizeof(lv_obj_t), "lvmock's lv_bar_get_value() reads the value that follows the lv_obj_t");

#ifndef LUMILANG_LVGL_MOCK
_Static_assert(offsetof(lumilang_arc_t, arc.shift) == offsetof(lumilang_bar_t, shift) && offsetof(lumilang_arc_t, arc.max) == offsetof(lumilang_bar_t, max), "an arc and a bar keep their grid in one place");

/* The grid of an arc, a bar or a slider (a bar), and its value in the document's unit, for a report. */
static uint8_t native_shift(lv_obj_t *object) { return ((lumilang_bar_t *) object)->shift; }
#else
/* Only a bar is LumiLang's here: the mock's arc and slider keep no grid. */
static uint8_t native_shift(lv_obj_t *object) { return native_kind_of(object) ? ((lumilang_bar_t *) object)->shift : 0; }
#endif

/* lv_theme_default's bar look that LumiLang does not override: a round track and fill, an added (not local) style, so
 * a class or `while` look still outranks it. Not here: colours LumiLang sets locally, and the FOCUS_KEY and EDITED
 * outlines, which the focus ring outranks. */
static const lv_style_const_prop_t BAR_ROUND[] = { LV_STYLE_CONST_RADIUS(LV_RADIUS_CIRCLE), LV_STYLE_CONST_PROPS_END };
static LV_STYLE_CONST_INIT(s_bar_round, BAR_ROUND);

#if LUMILANG_RECORDS
/* The box the fill is drawn in at `value` over `min`..`max`, as lv_bar's draw_indic() places it: the track (`coords`,
 * and `box`, that grown by its transform) less its padding (`pad`: left, right, top, bottom), at least BAR_THINNEST
 * thick, from the low end (the high one when reversed or right to left) to the value. `*along` is the fill's axis:
 * true for a bar at least as wide as it is tall. No object: a bar object and a bar record both place their fill here. */
static lv_area_t bar_fill_in(const lv_area_t *coords, lv_area_t box, const int32_t pad[4], int32_t value, int32_t min,
                             int32_t max, bool reversed, bool right_to_left, bool *along)
#else
/* The box the fill is drawn in at `value`, as lv_bar's draw_indic() places it: the track less its padding, at least
 * BAR_THINNEST thick, from the low end (the high one when reversed or right to left) to the value. `*along` is the
 * fill's axis: true for a bar at least as wide as it is tall. */
static lv_area_t bar_fill_at(lv_obj_t *object, int32_t value, bool *along)
#endif
#if LUMILANG_RECORDS
{
    int32_t w = lv_area_get_width(&box), h = lv_area_get_height(&box), range = LV_MAX(max - min, 1);
    bool hor = w >= h;
    *along = hor;
    lv_area_t fill = box;
    fill.x1 += pad[0];
    fill.x2 -= pad[1];
    fill.y1 += pad[2];
    fill.y2 -= pad[3];
    if (hor && lv_area_get_height(&fill) < BAR_THINNEST) {
        fill.y1 = coords->y1 + h / 2 - BAR_THINNEST / 2;
        fill.y2 = fill.y1 + BAR_THINNEST;
    } else if (!hor && lv_area_get_width(&fill) < BAR_THINNEST) {
        fill.x1 = coords->x1 + w / 2 - BAR_THINNEST / 2;
        fill.x2 = fill.x1 + BAR_THINNEST;
    }
    int32_t span = hor ? lv_area_get_width(&fill) : lv_area_get_height(&fill);
    int32_t reach = (int32_t) (((int64_t) span * (value - min)) / range) - 1;   /* 0 is {x1, x1 - 1}: none */
    bool rtl = hor && right_to_left;
    if (reversed != rtl) reach = -reach;
    int32_t *near = hor ? &fill.x1 : &fill.y2, *far = hor ? &fill.x2 : &fill.y1;
    if (reversed != rtl) {
        int32_t *swap = near;
        near = far;
        far = swap;
    }
    if (hor) *far = *near + reach;
    else *far = *near - reach;
    return fill;
}

/* bar_fill_in() for a bar object: its box grown by its transform, its padding, its range and its base direction. */
static lv_area_t bar_fill_at(lv_obj_t *object, int32_t value, bool *along)
{
    lumilang_bar_t *bar = (lumilang_bar_t *) object;
    lv_area_t box = object->coords;
    lv_area_increase(&box, lv_obj_get_style_transform_width(object, LV_PART_MAIN),
                     lv_obj_get_style_transform_height(object, LV_PART_MAIN));
    const int32_t pad[4] = { lv_obj_get_style_pad_left(object, LV_PART_MAIN), lv_obj_get_style_pad_right(object, LV_PART_MAIN),
                             lv_obj_get_style_pad_top(object, LV_PART_MAIN), lv_obj_get_style_pad_bottom(object, LV_PART_MAIN) };
    return bar_fill_in(&object->coords, box, pad, value, bar->min, bar->max, bar->reversed,
                       lv_obj_get_style_base_dir(object, LV_PART_MAIN) == LV_BASE_DIR_RTL, along);
}
#else
{
    lumilang_bar_t *bar = (lumilang_bar_t *) object;
    lv_area_t box = object->coords;
    lv_area_increase(&box, lv_obj_get_style_transform_width(object, LV_PART_MAIN),
                     lv_obj_get_style_transform_height(object, LV_PART_MAIN));
    int32_t w = lv_area_get_width(&box), h = lv_area_get_height(&box), range = LV_MAX(bar->max - bar->min, 1);
    bool hor = w >= h;
    *along = hor;
    lv_area_t fill = box;
    fill.x1 += lv_obj_get_style_pad_left(object, LV_PART_MAIN);
    fill.x2 -= lv_obj_get_style_pad_right(object, LV_PART_MAIN);
    fill.y1 += lv_obj_get_style_pad_top(object, LV_PART_MAIN);
    fill.y2 -= lv_obj_get_style_pad_bottom(object, LV_PART_MAIN);
    if (hor && lv_area_get_height(&fill) < BAR_THINNEST) {
        fill.y1 = object->coords.y1 + h / 2 - BAR_THINNEST / 2;
        fill.y2 = fill.y1 + BAR_THINNEST;
    } else if (!hor && lv_area_get_width(&fill) < BAR_THINNEST) {
        fill.x1 = object->coords.x1 + w / 2 - BAR_THINNEST / 2;
        fill.x2 = fill.x1 + BAR_THINNEST;
    }
    int32_t span = hor ? lv_area_get_width(&fill) : lv_area_get_height(&fill);
    int32_t reach = (int32_t) (((int64_t) span * (value - bar->min)) / range) - 1;   /* 0 is {x1, x1 - 1}: none */
    bool rtl = hor && lv_obj_get_style_base_dir(object, LV_PART_MAIN) == LV_BASE_DIR_RTL;
    if (bar->reversed != rtl) reach = -reach;
    int32_t *near = hor ? &fill.x1 : &fill.y2, *far = hor ? &fill.x2 : &fill.y1;
    if (bar->reversed != rtl) {
        int32_t *swap = near;
        near = far;
        far = swap;
    }
    if (hor) *far = *near + reach;
    else *far = *near - reach;
    return fill;
}
#endif

/* A fill lv_bar drew on a layer of its own: `clipped` to the track's rounding, or a `ramp` laid over the whole track
 * (`inner`, the track less its padding) and masked to the fill's own rounding. */
static void bar_draw_masked(lv_layer_t *layer, lv_draw_rect_dsc_t paint, const lv_area_t *fill, const lv_area_t *box,
                            const lv_area_t *inner, bool hor, int32_t track_radius, int32_t fill_radius, bool clipped,
                            bool ramp)
{
    if (!clipped) {   /* the shadow alone, at the fill */
        lv_draw_rect_dsc_t shadow = paint;
        shadow.border_opa = shadow.outline_opa = shadow.bg_opa = shadow.bg_image_opa = 0;
        lv_draw_rect(layer, &shadow, fill);
    } else {
        paint.border_opa = paint.outline_opa = 0;
    }
    paint.shadow_opa = 0;
    lv_draw_rect_dsc_t body = paint;
    body.border_opa = body.outline_opa = body.shadow_opa = 0;
    lv_area_t drawn = *fill;
    if (ramp) {   /* the ramp over the whole track, cut to the fill below */
        if (hor) {
            drawn.x1 = inner->x1;
            drawn.x2 = inner->x2;
        } else {
            drawn.y1 = inner->y1;
            drawn.y2 = inner->y2;
        }
        body.radius = 0;
    }
    lv_layer_t *own = lv_draw_layer_create(layer, LV_COLOR_FORMAT_ARGB8888, &drawn);
    lv_draw_rect(own, &body, &drawn);
    lv_draw_mask_rect_dsc_t mask;
    lv_draw_mask_rect_dsc_init(&mask);
    if (clipped) {
        mask.area = *box;
        mask.radius = track_radius;
        lv_draw_mask_rect(own, &mask);
    }
    if (ramp) {
        mask.area = *fill;
        mask.radius = fill_radius;
        lv_draw_mask_rect(own, &mask);
    }
    lv_draw_image_dsc_t blit;
    lv_draw_image_dsc_init(&blit);
    blit.src = own;
    lv_draw_layer(layer, &blit, &drawn);
    body = paint;   /* the border and outline, at the fill */
    body.bg_opa = body.bg_image_opa = 0;
    lv_draw_rect(layer, &body, fill);
}

#if LUMILANG_RECORDS
/* A `fill` with `paint` in a track (`box`, `inner` that less its padding, `radius` its rounding as stated), drawn
 * directly unless lv_bar gave it a layer: a fill rounder than its track, or a gradient along it. No object. */
static void bar_draw_in(lv_layer_t *layer, const lv_draw_rect_dsc_t *paint, const lv_area_t *fill, const lv_area_t *box,
                        const lv_area_t *inner, bool hor, int32_t radius)
{
    int32_t track_radius = LV_MIN(radius, LV_MIN(lv_area_get_width(box), lv_area_get_height(box)) >> 1);
    int32_t fill_radius = LV_MIN(paint->radius, LV_MIN(lv_area_get_width(fill), lv_area_get_height(fill)) >> 1);
    bool ramp = (hor ? paint->bg_grad.dir == LV_GRAD_DIR_HOR : paint->bg_grad.dir == LV_GRAD_DIR_VER) || paint->bg_image_src;
    bool outward = inner->x1 < box->x1 || inner->x2 > box->x2 || inner->y1 < box->y1 || inner->y2 > box->y2;   /* a padding < 0 */
    bool clipped = !outward && fill_radius < track_radius && !lv_area_is_in(fill, box, track_radius);
    if (!clipped && !ramp) lv_draw_rect(layer, paint, fill);
    else bar_draw_masked(layer, *paint, fill, box, inner, hor, track_radius, fill_radius, clipped, ramp);
}

/* A bar object's fill: bar_draw_in() with its box, padding and indicator paint. */
#else
/* The fill, drawn directly unless lv_bar gave it a layer: a fill rounder than its track, or a gradient along it. */
#endif
static void bar_draw(lv_obj_t *object, lv_layer_t *layer)
{
    lumilang_bar_t *bar = (lumilang_bar_t *) object;
    bool hor;
    lv_area_t fill = bar_fill_at(object, bar->value, &hor);
    bar->fill = fill;
    if ((hor ? lv_area_get_width(&fill) : lv_area_get_height(&fill)) <= 1) {
        lv_obj_send_event(object, LV_EVENT_DRAW_TASK_ADDED, NULL);   /* nothing to draw, as lv_bar still says */
        return;
    }
    lv_area_t box = object->coords;
    lv_area_increase(&box, lv_obj_get_style_transform_width(object, LV_PART_MAIN),
                     lv_obj_get_style_transform_height(object, LV_PART_MAIN));
    lv_area_t inner = { box.x1 + lv_obj_get_style_pad_left(object, LV_PART_MAIN), box.y1 + lv_obj_get_style_pad_top(object, LV_PART_MAIN),
                        box.x2 - lv_obj_get_style_pad_right(object, LV_PART_MAIN), box.y2 - lv_obj_get_style_pad_bottom(object, LV_PART_MAIN) };
    lv_draw_rect_dsc_t paint;
    lv_draw_rect_dsc_init(&paint);
    paint.base.layer = layer;
    lv_obj_init_draw_rect_dsc(object, LV_PART_INDICATOR, &paint);
#if LUMILANG_RECORDS
    bar_draw_in(layer, &paint, &fill, &box, &inner, hor, lv_obj_get_style_radius(object, LV_PART_MAIN));
#else
    int32_t track_radius = LV_MIN(lv_obj_get_style_radius(object, LV_PART_MAIN),
                                  LV_MIN(lv_area_get_width(&box), lv_area_get_height(&box)) >> 1);
    int32_t fill_radius = LV_MIN(paint.radius, LV_MIN(lv_area_get_width(&fill), lv_area_get_height(&fill)) >> 1);
    bool ramp = (hor ? paint.bg_grad.dir == LV_GRAD_DIR_HOR : paint.bg_grad.dir == LV_GRAD_DIR_VER) || paint.bg_image_src;
    bool outward = inner.x1 < box.x1 || inner.x2 > box.x2 || inner.y1 < box.y1 || inner.y2 > box.y2;   /* a padding < 0 */
    bool clipped = !outward && fill_radius < track_radius && !lv_area_is_in(&fill, &box, track_radius);
    if (!clipped && !ramp) lv_draw_rect(layer, &paint, &fill);
    else bar_draw_masked(layer, paint, &fill, &box, &inner, hor, track_radius, fill_radius, clipped, ramp);
#endif
}

/* The rounding a fill is drawn with: its radius, as lv_draw_rect() holds it to half the fill's shorter side. */
static int32_t bar_round_of(lv_obj_t *object, const lv_area_t *fill)
{
    return LV_MIN(lv_obj_get_style_radius(object, LV_PART_INDICATOR),
                  LV_MIN(lv_area_get_width(fill), lv_area_get_height(fill)) >> 1);
}

/* `moved`, two fills that keep their rounding, cut to the stretch between the ends that differ, widened by `radius`. */
static void bar_far_ends(lv_area_t *moved, const lv_area_t *before, const lv_area_t *after, bool horizontal, int32_t radius)
{
    int32_t *low = horizontal ? &moved->x1 : &moved->y1, *high = horizontal ? &moved->x2 : &moved->y2;
    int32_t before_low = horizontal ? before->x1 : before->y1, before_high = horizontal ? before->x2 : before->y2;
    int32_t after_low = horizontal ? after->x1 : after->y1, after_high = horizontal ? after->x2 : after->y2;
    *low = (before_low != after_low ? LV_MIN(before_low, after_low) : LV_MIN(before_high, after_high)) - radius;
    *high = (before_low != after_low ? LV_MAX(before_low, after_low) : LV_MAX(before_high, after_high)) + radius;
}

/* What a moved value repaints: the stretch between the fill's two ends, widened by its rounding and what it draws
 * past itself; the whole of both fills where one is too short to keep its rounding, which then changes all along. */
static void bar_repaint(lv_obj_t *object, int32_t was)
{
    lumilang_bar_t *bar = (lumilang_bar_t *) object;
    bool hor;
    lv_area_t before = bar_fill_at(object, was, &hor), after = bar_fill_at(object, bar->value, &hor);
    int32_t long_before = hor ? lv_area_get_width(&before) : lv_area_get_height(&before);
    int32_t long_after = hor ? lv_area_get_width(&after) : lv_area_get_height(&after);
    int32_t radius = bar_round_of(object, &after);
    lv_area_t moved = long_before > 1 ? before : after;
    if (long_before > 1 && long_after > 1) {
        lv_area_join(&moved, &before, &after);
        if (bar_round_of(object, &before) == radius) bar_far_ends(&moved, &before, &after, hor, radius);   /* both keep their rounding: only the far ends moved */
    }
    int32_t edge = lv_obj_calculate_ext_draw_size(object, LV_PART_INDICATOR);
    lv_area_increase(&moved, edge, edge);
    lv_obj_invalidate_area(object, &moved);
}

static void bar_init(const lv_obj_class_t *object_class, lv_obj_t *object)
{
    (void) object_class;
    lumilang_bar_t *bar = (lumilang_bar_t *) object;
    bar->max = 100;
    lv_obj_add_style(object, &s_bar_round, 0);
    lv_obj_add_style(object, &s_bar_round, LV_PART_INDICATOR);
    lv_obj_set_checkable(object, false);
    lv_obj_set_scrollable(object, false);
}

static void bar_event(lv_obj_t *object, lv_event_t *event)
{
    lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_REFR_EXT_DRAW_SIZE) {   /* the fill's own reach, and a track padded outwards */
        int32_t *size = lv_event_get_param(event);
        *size = LV_MAX(*size, lv_obj_calculate_ext_draw_size(object, LV_PART_INDICATOR));
        int32_t pad = LV_MIN4(lv_obj_get_style_pad_left(object, LV_PART_MAIN), lv_obj_get_style_pad_right(object, LV_PART_MAIN),
                              lv_obj_get_style_pad_top(object, LV_PART_MAIN), lv_obj_get_style_pad_bottom(object, LV_PART_MAIN));
        if (pad < 0) *size -= pad;
    } else if (code == LV_EVENT_PRESSED || code == LV_EVENT_RELEASED) {
        lv_obj_invalidate_area(object, &((lumilang_bar_t *) object)->fill);
    }
}

static int32_t bar_value(lv_obj_t *object) { return ((lumilang_bar_t *) object)->value; }

/* As lv_bar_set_value(): kept in the range; the stretch it moved repainted. */
static void bar_value_set(lv_obj_t *object, int32_t value)
{
    lumilang_bar_t *bar = (lumilang_bar_t *) object;
    value = LV_CLAMP(bar->min, value, bar->max);
    if (bar->value == value) return;
    int32_t was = bar->value;
    bar->value = value;
    bar_repaint(object, was);
}

/* As lv_bar_get_min_value() and _max_value(): a range given high to low reads back that way. */
static void bar_bounds(lv_obj_t *object, int32_t *min, int32_t *max)
{
    lumilang_bar_t *bar = (lumilang_bar_t *) object;
    *min = bar->reversed ? bar->max : bar->min;
    *max = bar->reversed ? bar->min : bar->max;
}

/* As lv_bar_set_range(): a range given high to low fills from the other end. */
static void bar_range_set(lv_obj_t *object, bound_range_t range)
{
    lumilang_bar_t *bar = (lumilang_bar_t *) object;
    bar->reversed = range.min > range.max;
    int32_t low = LV_MIN(range.min, range.max), high = LV_MAX(range.min, range.max);
    if (bar->min == low && bar->max == high && bar->shift == range.shift) return;
    bar->min = low;
    bar->max = high;
    bar->shift = range.shift;
    bar->value = LV_CLAMP(low, bar->value, high);
    lv_obj_invalidate(object);
}

static const native_kind_t lumilang_bar_kind = {   /* also the slider's base class (lumilang_slider.inc) */
    .object_class = {
        .base_class = &lv_obj_class,
        .constructor_cb = bar_init,
        .event_cb = native_event,
        .width_def = LV_DPI_DEF * 2,
        .height_def = LV_DPI_DEF / 10,
        .instance_size = sizeof(lumilang_bar_t),
        .name = "bar",
    },
    .draw = bar_draw,
    .event = bar_event,
    .value = bar_value,
    .value_set = bar_value_set,
    .range = bar_bounds,
    .range_set = bar_range_set,
};

/* A bar or a slider, which is one. */
static bool bar_is(const lv_obj_t *object) { return object && lv_obj_has_class(object, &lumilang_bar_kind.object_class); }
static lv_obj_t *bar_create(lv_obj_t *parent) { return native_create(&lumilang_bar_kind, parent); }

