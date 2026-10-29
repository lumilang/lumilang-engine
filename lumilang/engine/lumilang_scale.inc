#pragma once
/* A `scale` written as a `shapes` group on its own object: a dial's ticks are repeats of one polygon turned about the
 * ring's centre, a bar's repeats of one stepped along its line, its numbers a repeat of one label; the group is written
 * from the scale's parameters and its parts' look whenever its box or look moves, and its ring or line is drawn over
 * it. Nothing is kept per tick. A part of lumilang.c. @req UI-31 @req UI-124 */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

#define SCALE_LABEL_GAP 15   /* lv_scale's LV_SCALE_DEFAULT_LABEL_GAP: a dial's number this far past its major tick */
#define SCALE_TEXT_MAX 24    /* "-536870911.9999" and its NUL */
#define SCALE_DECIMALS_MAX 4
static const int64_t SCALE_TENS[] = { 1, 10, 100, 1000, 10000 };

/* The fewest decimals (up to SCALE_DECIMALS_MAX) that write every major number exactly, else two figures to the step between: lv_scale printed whole numbers
 * and cut the rest, which is right only where every number is whole. Number `index` is min + index x span / (ticks - 1). */
/* @cost O(ticks x decimals) per scale; ticks <= LUMILANG_SCALE_MAX_TICKS, decimals <= SCALE_DECIMALS_MAX */
static uint8_t scale_decimals(const scale_params_t *params)
{
    int64_t last = params->ticks - 1, span = (int64_t) params->bounds.max - params->bounds.min, whole = (int64_t) last << params->bounds.shift;
    for (uint8_t decimals = 0; decimals <= SCALE_DECIMALS_MAX; decimals++) {
        bool exact = true;
        for (int64_t index = 0; exact && index <= last; index += params->major_every)
            exact = ((params->bounds.min * last + index * span) * SCALE_TENS[decimals]) % whole == 0;
        if (exact) return decimals;
    }
    for (uint8_t decimals = 1; decimals < SCALE_DECIMALS_MAX; decimals++)   /* two figures to a step between numbers */
        if ((span < 0 ? -span : span) * params->major_every * SCALE_TENS[decimals] >= 10 * whole) return decimals;
    return SCALE_DECIMALS_MAX;
}

/* A scale's `mode`: the dial's ticks inside its ring unless it names another. */
static uint8_t scale_mode_of(lumiv_t mode)
{
    if (!lumiv_is_str(mode)) return SCALE_ROUND_INNER;
    switch (lumiv_vocab(mode)) {
    case LUMIVV_ROUND_OUTER:       return SCALE_ROUND_OUTER;
    case LUMIVV_HORIZONTAL_TOP:    return SCALE_HORIZONTAL_TOP;
    case LUMIVV_HORIZONTAL_BOTTOM: return SCALE_HORIZONTAL_BOTTOM;
    case LUMIVV_VERTICAL_LEFT:     return SCALE_VERTICAL_LEFT;
    case LUMIVV_VERTICAL_RIGHT:    return SCALE_VERTICAL_RIGHT;
    default:                    return SCALE_ROUND_INNER;
    }
}

/* What the document says of a scale, read once at build: its look stays on its parts, where a class patches it. */
/* @cost O(ticks x decimals) per scale; as scale_decimals */
static scale_params_t scale_params(ctx_t *context, lumiv_t node)
{
    scale_params_t params = { .rotation = 0, .range = 360, .major_every = 1, .mode = scale_mode_of(P(context, node, LUMIK_SCALE_MODE)), .labels = true };
    lumiv_t labels = P(context, node, LUMIK_SCALE_LABELS);   /* lv_scale's default is true: a linear gauge usually leaves it */
    if (lumiv_ok(labels)) params.labels = lumiv_is_true(labels);
    const q16_t limit = (q16_t) LUMILANG_BOUND_MAX * Q16_ONE;
    q16_t low = number_q16(P(context, node, LUMIK_MIN), 0, limit), high = number_q16(P(context, node, LUMIK_MAX), (q16_t) 100 * Q16_ONE, limit);
    uint8_t shift = bound_shift_of(low, high);
    params.bounds = (bound_range_t) { bound_steps(low, shift), bound_steps(high, shift), shift };
    int32_t ticks = lumiv_int(P(context, node, LUMIK_SCALE_TICKS), 6);
    params.ticks = (uint8_t) (ticks < 2 ? 2 : ticks > LUMILANG_SCALE_MAX_TICKS ? LUMILANG_SCALE_MAX_TICKS : ticks);
    int32_t every = lumiv_int(P(context, node, LUMIK_SCALE_MAJOR_EVERY), 1);
    params.major_every = (uint8_t) (every < 1 ? 1 : every > UINT8_MAX ? UINT8_MAX : every);
    if (scale_round(params.mode)) {   /* `to` equal to `from` (its default) is the full circle, as on an arc */
        int32_t from = held_int(P(context, node, LUMIK_FROM), 270, LUMILANG_ANGLE_MAX);
        int32_t span = ((held_int(P(context, node, LUMIK_TO), from, LUMILANG_ANGLE_MAX) - from) % 360 + 360) % 360;
        params.range = (uint16_t) (span ? span : 360);
        params.rotation = (int16_t) ((from % 360 + 360) % 360);
    }
    params.decimals = scale_decimals(&params);
    return params;
}

#ifndef LUMILANG_LVGL_MOCK

/* Tick `index`'s number written at the decimals the scale's numbers need, rounded half away from zero; no sign on a zero. */
static void scale_number_text(const scale_params_t *params, uint32_t index, char *text)
{
    int64_t last = params->ticks - 1, denominator = last << params->bounds.shift;
    int64_t numerator = (int64_t) params->bounds.min * last + (int64_t) index * ((int64_t) params->bounds.max - params->bounds.min);
    int64_t scaled = ((numerator < 0 ? -numerator : numerator) * SCALE_TENS[params->decimals] + denominator / 2) / denominator;
    int64_t whole = scaled / SCALE_TENS[params->decimals], fraction = scaled % SCALE_TENS[params->decimals];
    const char *sign = numerator < 0 && scaled ? "-" : "";
    if (params->decimals) lv_snprintf(text, SCALE_TEXT_MAX, "%s%" LV_PRId32 ".%0*" LV_PRId32, sign, (int32_t) whole, params->decimals, (int32_t) fraction);
    else lv_snprintf(text, SCALE_TEXT_MAX, "%s%" LV_PRId32, sign, (int32_t) whole);
}

static uint32_t scale_majors(const scale_params_t *params) { return (params->ticks - 1u) / params->major_every + 1u; }

static lv_point_t scale_text_size(lv_obj_t *object, const char *text)
{
    lv_point_t size;
    lv_text_get_size(&size, text, lv_obj_get_style_text_font(object, LV_PART_MAIN),
                     lv_obj_get_style_text_letter_space(object, LV_PART_MAIN),
                     lv_obj_get_style_text_line_space(object, LV_PART_MAIN), LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    return size;
}

/* label_w and label_h: its widest and tallest number in the group's font. */
/* @cost O(majors x bytes) per call; majors <= 121, bytes <= 11 */
static void scale_measure(lumilang_scale_t *scale)
{
    int32_t width = 0, height = 0;
    char text[SCALE_TEXT_MAX];
    for (uint32_t index = 0; scale->params.labels && index < scale->params.ticks; index += scale->params.major_every) {
        scale_number_text(&scale->params, index, text);
        lv_point_t size = scale_text_size(&scale->base, text);
        width = LV_MAX(width, size.x);
        height = LV_MAX(height, size.y);
    }
    scale->label_width = (int16_t) LV_MIN(width, INT16_MAX);
    scale->label_height = (int16_t) LV_MIN(height, INT16_MAX);
}

/* One part's line, as lv_scale read it: width, length, colour and opacity. */
typedef struct {
    int32_t width, length;
    lv_color_t color;
    lv_opa_t opacity;
} scale_line_t;

static scale_line_t scale_line(lv_obj_t *object, lv_part_t part)
{
    return (scale_line_t) { lv_obj_get_style_line_width(object, part), lv_obj_get_style_length(object, part),
                            lv_obj_get_style_line_color(object, part), lv_obj_get_style_line_opa(object, part) };
}

/* A bar's ticks in content-box pixels (lv_scale's scale_get_tick_points()): their line `across`, tick 0 `along` it, the
 * last tick at `last`, `span` between the first and the last. */
typedef struct {
    int32_t across, along, last, span;
    bool vertical;
} scale_bar_t;

static scale_bar_t scale_bar(lv_obj_t *object, uint8_t mode)
{
    int32_t border = lv_obj_get_style_border_width(object, LV_PART_MAIN);
    int32_t half = lv_obj_get_style_line_width(object, LV_PART_MAIN) / 2;
    int32_t width = lv_obj_get_width(object), height = lv_obj_get_height(object);
    int32_t top = lv_obj_get_style_pad_top(object, LV_PART_MAIN) + border;
    int32_t bottom = lv_obj_get_style_pad_bottom(object, LV_PART_MAIN) + border;
    int32_t left = lv_obj_get_style_pad_left(object, LV_PART_MAIN) + border;
    int32_t right = lv_obj_get_style_pad_right(object, LV_PART_MAIN) + border;
    int32_t tick_top = lv_obj_get_style_pad_top(object, LV_PART_ITEMS), tick_bottom = lv_obj_get_style_pad_bottom(object, LV_PART_ITEMS);
    int32_t tick_left = lv_obj_get_style_pad_left(object, LV_PART_ITEMS), tick_right = lv_obj_get_style_pad_right(object, LV_PART_ITEMS);
    scale_bar_t bar = { .vertical = mode == SCALE_VERTICAL_LEFT || mode == SCALE_VERTICAL_RIGHT };
    switch (mode) {   /* in the object's own box, then moved to its content box below */
    case SCALE_VERTICAL_LEFT:
    case SCALE_VERTICAL_RIGHT:   /* tick 0 at the bottom; lv_scale's x_ofs less its pixel out of the box */
        bar.across = (mode == SCALE_VERTICAL_LEFT ? width - 1 + half - right : half + left) - 1;
        bar.along = height - 1 - (bottom + tick_bottom);
        bar.last = top + tick_top;
        bar.span = height - (top + bottom + tick_top + tick_bottom);
        break;
    case SCALE_HORIZONTAL_BOTTOM:   /* lv_scale's pads, its left and right crossed as there */
        bar.across = half + top;
        bar.along = right + tick_right;
        bar.last = width - 1 - (left + tick_left);
        bar.span = width - (right + left + tick_right + tick_left);
        break;
    default:
        bar.across = height - 1 + half - bottom;
        bar.along = left + tick_left;
        bar.last = width - 1 - (left + tick_left);
        bar.span = width - (right + left + tick_right + tick_left);
        break;
    }
    bar.span = LV_MAX(0, bar.span);
    if (bar.vertical) {
        bar.across -= left;
        bar.along -= top;
        bar.last -= top;
    } else {
        bar.across -= top;
        bar.along -= left;
        bar.last -= left;
    }
    return bar;
}

/* How far past its box the scale paints, less the 2 px a soft edge takes: a dial's ring, ticks and numbers within the
 * circle they reach, a bar's ticks, line and numbers within its box grown by its longest tick, its widest number and a
 * line's width. A dial's group is laid out in that circle's square (shapes_box()). */
static int32_t scale_past(lumilang_scale_t *scale)
{
    lv_obj_t *object = &scale->base;
    scale_line_t major = scale_line(object, LV_PART_INDICATOR), minor = scale_line(object, LV_PART_ITEMS);
    int32_t width = LV_MAX(major.width, minor.width), length = LV_MAX(LV_ABS(major.length), LV_ABS(minor.length));
    int32_t number = scale->params.labels ? LV_MAX(scale->label_width, scale->label_height) : 0;
    int32_t past;
    if (scale_round(scale->params.mode)) {
        int32_t content_width = lv_obj_get_content_width(object), content_height = lv_obj_get_content_height(object), radius = LV_MIN(content_width, content_height) / 2;
        int32_t text = SCALE_LABEL_GAP + lv_obj_get_style_text_letter_space(object, LV_PART_INDICATOR) + major.length;
        int32_t around = LV_MAX(radius, scale->params.mode == SCALE_ROUND_OUTER ? radius + length + width + 1 : 0);
        if (scale->params.labels) around = LV_MAX(around, LV_ABS(scale->params.mode == SCALE_ROUND_OUTER ? radius + text : radius - text) + number / 2 + 1);
        past = around - radius;   /* the content box holds the circle's square at its top left */
    } else {
        past = length + number + width + lv_obj_get_style_line_width(object, LV_PART_MAIN) + 1;
    }
    return clampi(past, 0, INT16_MAX - 2);
}

/* --------------------------------------------------------------------------------------------- the writing --- */

/* The group's document as it is written: grown as it goes, `full` once memory ran out; `more` once a child is in the
 * group's list. Numbers are written from integers: no float formatting and no libm in the image. */
typedef struct {
    char *at;
    size_t used, cap;
    bool full, more;
} scale_doc_t;

static __attribute__((format(printf, 2, 3))) void scale_doc_print(scale_doc_t *doc, const char *format, ...)
{
    for (int round = 0; round < 2 && !doc->full; round++) {
        va_list args;
        va_start(args, format);
        int length = vsnprintf(doc->at ? doc->at + doc->used : NULL, doc->at ? doc->cap - doc->used : 0, format, args);
        va_end(args);
        if (length < 0) {
            doc->full = true;
            return;
        }
        if (doc->at && doc->used + (size_t) length < doc->cap) {
            doc->used += (size_t) length;
            return;
        }
        size_t cap = LV_MAX(doc->cap * 2u, doc->used + (size_t) length + 512u);
        char *grown = lumilang_mem(doc->at, cap);
        if (!grown) {
            doc->full = true;
            return;
        }
        doc->at = grown;
        doc->cap = cap;
    }
}

/* The separator before the group's next child. */
static void scale_doc_child(scale_doc_t *doc)
{
    if (doc->more) scale_doc_print(doc, ",");
    doc->more = true;
}

/* A repeat of `count` copies, its one child to follow. */
static void scale_doc_repeat(scale_doc_t *doc, uint32_t count)
{
    scale_doc_print(doc, "{\"type\":\"repeat\",\"count\":%u,\"children\":[", (unsigned) count);
}

/* a / b rounded, halves away from zero; b > 0. */
static int64_t scale_quotient_rounded(int64_t dividend, int64_t divisor)
{
    return dividend >= 0 ? (dividend + divisor / 2) / divisor : -((-dividend + divisor / 2) / divisor);
}

/* `value` with `places` decimals: 1234 at 2 is 12.34; at 6 without its trailing zeros, 33750000 is 33.75. */
/* @cost O(1) per call; bounded: at most 6 trailing zeros trimmed */
static void scale_doc_fixed(scale_doc_t *doc, int64_t value, int places)
{
    int64_t unit = places == 2 ? 100 : 1000000, magnitude = value < 0 ? -value : value;
    int64_t whole = magnitude / unit, fraction = magnitude % unit;
    int digits = places;
    while (places == 6 && digits && fraction % 10 == 0) {
        fraction /= 10;
        digits--;
    }
    const char *sign = value < 0 ? "-" : "";
    if (digits) scale_doc_print(doc, "%s%lld.%0*lld", sign, (long long) whole, digits, (long long) fraction);
    else scale_doc_print(doc, "%s%lld", sign, (long long) whole);
}

/* " + x" or " - x", x in millionths: a term of an expression. */
static void scale_doc_term(scale_doc_t *doc, int64_t millionths)
{
    scale_doc_print(doc, " %c ", millionths < 0 ? '-' : '+');
    scale_doc_fixed(doc, millionths < 0 ? -millionths : millionths, 6);
}

/* `q8` (1/256 px) in hundredths of a percent of `side` px, as a point or a size is written. */
static void scale_doc_percent(scale_doc_t *doc, int64_t subpixels, int32_t side)
{
    scale_doc_fixed(doc, scale_quotient_rounded(subpixels * 10000, (int64_t) 256 * (side > 0 ? side : 1)), 2);
}

static void scale_doc_point(scale_doc_t *doc, int64_t x, int32_t width, int64_t y, int32_t height)
{
    scale_doc_print(doc, "[");
    scale_doc_percent(doc, x, width);
    scale_doc_print(doc, ",");
    scale_doc_percent(doc, y, height);
    scale_doc_print(doc, "]");
}

static void scale_doc_color(scale_doc_t *doc, const char *name, const char *key, lv_color_t color, lv_opa_t opacity)
{
    scale_doc_print(doc, "\"%s\":{\"%s\":\"#%02x%02x%02x\"", name, key, color.red, color.green, color.blue);
    if (opacity < LV_OPA_COVER) scale_doc_print(doc, ",\"opacity\":%d", (opacity * 100 + 127) / 255);
    scale_doc_print(doc, "}");
}

/* The degrees tick `index` lies at, in millionths, less `less` degrees: tick 0 at `rotation`, the last `range` on. */
static int64_t scale_angle(const scale_params_t *params, uint32_t index, int32_t less)
{
    int64_t ticks = params->ticks - 1;
    return scale_quotient_rounded(((int64_t) (params->rotation - less) * ticks + (int64_t) index * params->range) * 1000000, ticks);
}

/* The dial's geometry the writing shares, in pixels: the group's square box about the ring's centre (shapes_box()). */
typedef struct {
    int32_t box, radius, ring;     /* the box's side, the ring's outer radius and width */
    scale_line_t major, minor;
} scale_dial_t;

/* A dial's tick in its square box `side` px wide: from `joint` (1/256 px) out from the ring's centre to its free end at
 * `tip`, `width` px wide, round at the free end as rast_stroke() rounds a cap, its axis at twelve o'clock. */
/* @cost O(steps) per tick shape; steps <= 7 */
static void scale_doc_tick_points(scale_doc_t *doc, int32_t side, int64_t joint, int64_t tip, int32_t width, int direction)
{
    int64_t half = (int64_t) width * 128, centre = (int64_t) side * 128, cap = tip - direction * half;
    if ((cap - joint) * direction < 0) cap = joint;   /* shorter than its cap: half a disc out of the ring */
    int steps = width < 2 ? 1 : width < 4 ? 2 : width < 8 ? 3 : width < 16 ? 5 : 7;
    int64_t along[4 + 7], across[4 + 7];
    int point_count = 0;
    along[point_count] = joint, across[point_count++] = half;
    along[point_count] = joint, across[point_count++] = -half;
    along[point_count] = cap, across[point_count++] = -half;
    for (int step = 1; step <= steps; step++) {   /* from one side round to the other in steps of 180/(steps+1) degrees */
        int32_t turn = step * (180 * FX_STEPS / (steps + 1));
        along[point_count] = cap + direction * ((half * fixed_sine_q27(turn) + (1 << 26)) >> 27);
        across[point_count++] = -((half * fixed_sine_q27(turn + 90 * FX_STEPS) + (1 << 26)) >> 27);
    }
    along[point_count] = cap, across[point_count++] = half;
    scale_doc_print(doc, "\"points\":[");
    for (int point = 0; point < point_count; point++) {
        if (point) scale_doc_print(doc, ",");
        scale_doc_point(doc, centre + across[point], side, centre - along[point], side);
    }
    scale_doc_print(doc, "]");
}

/* A dial's tick polygon: tick `first` and every `every` after it, `count` of them, `into` (1/256 px) into the ring;
 * `hide_majors`: a minor run, which hides the ticks the major run draws. */
/* @cost O(steps) per run written; steps <= 7, as scale_doc_tick_points */
static void scale_doc_dial_run(scale_doc_t *doc, const scale_dial_t *dial, const scale_params_t *params, const char *class_name,
                        const scale_line_t *line, uint32_t first, uint32_t every, uint32_t count, int64_t into, bool hide_majors)
{
    if (!count || line->width <= 0 || line->opacity <= LV_OPA_MIN) return;
    int direction = params->mode == SCALE_ROUND_INNER ? -1 : 1;
    int64_t inner = (int64_t) (dial->radius - dial->ring) * 256, edge = direction < 0 ? inner : (int64_t) dial->radius * 256;
    int64_t tip = inner + direction * (int64_t) line->length * 256;
    if ((tip - edge) * direction <= 0) return;   /* not out of the ring */
    bool run = count > 1;
    scale_doc_child(doc);
    if (run) scale_doc_repeat(doc, count);
    scale_doc_print(doc, "{\"type\":\"polygon\",\"class\":\"%s\",", class_name);
    scale_doc_tick_points(doc, dial->box, edge - direction * into, tip, line->width, direction);
    scale_doc_print(doc, ",\"rotate\":");   /* the shape's axis is at twelve o'clock, 270 degrees */
    if (run) {
        scale_doc_print(doc, "{\"expr\":\"i * ");
        scale_doc_fixed(doc, scale_angle(params, every, params->rotation), 6);
        scale_doc_term(doc, scale_angle(params, first, 270));
        scale_doc_print(doc, "\"}");
    } else {
        scale_doc_fixed(doc, scale_angle(params, first, 270), 6);
    }
    if (run && hide_majors) scale_doc_print(doc, ",\"hidden\":{\"expr\":\"(i + %u) %% %u == 0\"}", (unsigned) first, (unsigned) params->major_every);
    scale_doc_print(doc, "}");
    if (run) scale_doc_print(doc, "]}");
}

/* The text of label `i`, tick `every` x i: a whole number where every number is whole, else min + i x step at the decimals needed. */
static void scale_doc_label_text(scale_doc_t *doc, const scale_params_t *params, uint32_t every)
{
    int64_t unit = (int64_t) 1 << params->bounds.shift, ticks = params->ticks - 1;
    if (params->decimals) {   /* min + i x (every x span / ticks), in millionths, and `step` the decimals written */
        int64_t span = (int64_t) params->bounds.max - params->bounds.min;
        scale_doc_print(doc, "\"text\":[{\"expr\":\"");
        scale_doc_fixed(doc, scale_quotient_rounded((int64_t) params->bounds.min * 1000000, unit), 6);
        scale_doc_term(doc, scale_quotient_rounded(span * every * 1000000, ticks * unit));
        scale_doc_print(doc, " * i\",\"step\":0.%0*d}]", params->decimals, 1);
        return;
    }
    int64_t min = params->bounds.min / unit, span = ((int64_t) params->bounds.max - params->bounds.min) / unit;
    int64_t per = ((int64_t) params->bounds.max - params->bounds.min) * every;   /* in steps: whole numbers all, so it divides */
    scale_doc_print(doc, "\"text\":[{\"expr\":\"");
    if (per % (ticks * unit) == 0) {
        if (min) scale_doc_print(doc, "%ld + ", (long) min);
        scale_doc_print(doc, "i * %lld", (long long) (per / (ticks * unit)));
    } else {   /* one number only (the division is exact otherwise): floor((a + 0.5) / b) is a / b's whole quotient however it rounds */
        scale_doc_print(doc, "%ld %c floor((i * %lld + 0.5) / %lld)", (long) min, span < 0 ? '-' : '+', (long long) (span < 0 ? -span : span) * every,
           (long long) ticks);
    }
    scale_doc_print(doc, "\",\"step\":1}]");
}

/* A dial's numbers: one label a major tick, on the circle the gap past the major ticks, centred on it as lv_scale's. */
static void scale_doc_dial_labels(scale_doc_t *doc, const scale_dial_t *dial, const scale_params_t *params, lv_obj_t *object)
{
    int32_t gap = SCALE_LABEL_GAP + lv_obj_get_style_text_letter_space(object, LV_PART_INDICATOR);
    int64_t radius = params->mode == SCALE_ROUND_INNER ? dial->radius - dial->major.length - gap : dial->radius + dial->major.length + gap;
    scale_doc_child(doc);   /* polar, from the box's centre: a radius in percent of its side, an angle the index moves */
    scale_doc_repeat(doc, scale_majors(params));
    scale_doc_print(doc, "{\"type\":\"label\",\"class\":\"t\",\"at\":{\"radius\":");
    scale_doc_fixed(doc, scale_quotient_rounded((radius < 0 ? -radius : radius) * 100000000, dial->box), 6);
    scale_doc_print(doc, ",\"angle\":{\"expr\":\"i * ");
    scale_doc_fixed(doc, scale_angle(params, params->major_every, params->rotation), 6);
    scale_doc_print(doc, " + %d\"}},", params->rotation + (radius < 0 ? 180 : 0));   /* inside the centre: across it */
    scale_doc_label_text(doc, params, params->major_every);
    scale_doc_print(doc, "}]}");
}

/* A dial: its minor ticks, its majors, the two at a partial ring's ends on their own (the ring stops at their middle,
 * so they stop at its edge), then its numbers. */
/* @cost O(steps) per write; steps <= 7, as scale_doc_dial_run */
static void scale_doc_dial(scale_doc_t *doc, lumilang_scale_t *scale, int32_t width, int32_t height)
{
    lv_obj_t *object = &scale->base;
    const scale_params_t *params = &scale->params;
    scale_dial_t dial = { .radius = LV_MIN(width, height) / 2, .ring = lv_obj_get_style_arc_width(object, LV_PART_MAIN),
                          .major = scale_line(object, LV_PART_INDICATOR), .minor = scale_line(object, LV_PART_ITEMS) };
    dial.box = 2 * (dial.radius + scale_past(scale));
    int64_t into = (int64_t) LV_MIN(dial.ring, 2) * 128;   /* half the ring's width, at most 1 px: no background between */
    uint32_t every = params->major_every, last = params->ticks - 1u;
    bool whole = params->range >= 360, last_major = last % every == 0;
    /* the runs' ticks, both ends included: a whole circle's last lies on its first, drawn once */
    uint32_t from = whole ? 0u : 1u, to = last - 1u;
    if (every > 1 && to >= from) scale_doc_dial_run(doc, &dial, params, "n", &dial.minor, from, 1, to - from + 1u, into, true);
    uint32_t major_from = (from + every - 1u) / every * every;
    if (major_from <= to && to >= from)
        scale_doc_dial_run(doc, &dial, params, "m", &dial.major, major_from, every, (to - major_from) / every + 1u, into, false);
    if (!whole) {
        scale_doc_dial_run(doc, &dial, params, "m", &dial.major, 0, 1, 1, 0, false);
        scale_doc_dial_run(doc, &dial, params, last_major ? "m" : "n", last_major ? &dial.major : &dial.minor, last, 1, 1, 0, false);
    }
    if (params->labels) scale_doc_dial_labels(doc, &dial, params, object);
}

/* A bar tick's place along its line, tick `every` x i, as an `at` expression in percent of `side`: the place itself, or
 * with `middle` its offset from that place, as the centre of a box the group's size; lv_scale's own: tick 0 at `along`,
 * the last at `last`, each between them its whole share of the span. */
static void scale_doc_bar_at(scale_doc_t *doc, const scale_bar_t *bar, const scale_params_t *params, uint32_t every, uint32_t count,
                      const int32_t *middle, int32_t side)
{
    int32_t span_ticks = params->ticks - 1, sign = bar->vertical ? -1 : 1;
    scale_doc_print(doc, "{\"expr\":\"%s(%ld %c floor((i * %ld + 0.5) / %ld)", middle ? "50 + " : "", (long) (bar->along - (middle ? *middle : 0)),
       sign < 0 ? '-' : '+', (long) every * bar->span, (long) span_ticks);
    uint32_t at_last = (uint32_t) span_ticks / every;
    int32_t past = bar->last - (bar->along + sign * bar->span);   /* the last tick sits at `last`, not at its share */
    if (past && at_last * every == (uint32_t) span_ticks && at_last < count)
        scale_doc_print(doc, " + (i == %u) * %ld", (unsigned) at_last, (long) past);
    scale_doc_print(doc, ") * 100 / %ld\"}", (long) side);
}

/* A bar tick's rectangle, `near` to `far` across its line and `low` to `high` along it: low-near, high-near, high-far,
 * low-far. */
static void scale_doc_bar_points(scale_doc_t *doc, bool vertical, int32_t near, int32_t far, int32_t low, int32_t high, int32_t width,
                          int32_t height)
{
    for (int corner = 0; corner < 4; corner++) {
        int64_t depth = (int64_t) (corner >= 2 ? far : near) * 256, place = (int64_t) (corner == 1 || corner == 2 ? high : low) * 256;
        if (corner) scale_doc_print(doc, ",");
        if (vertical) scale_doc_point(doc, depth, width, place, height);
        else scale_doc_point(doc, place, width, depth, height);
    }
}

/* A bar's ticks 0, `every`, ...: lv_draw_line()'s rectangle for a level or upright line with flat ends, its length
 * from the line, as one polygon of fixed points about the bar's middle, each tick's moved to its place by its `at`: a
 * run of records, not a shape an instance. */
static void scale_doc_bar_run(scale_doc_t *doc, const scale_bar_t *bar, const scale_params_t *params, const char *class_name,
                       const scale_line_t *line, uint32_t every, uint32_t count, bool hide_majors, int32_t width, int32_t height)
{
    if (!count || line->width <= 0 || line->opacity <= LV_OPA_MIN || !line->length) return;
    int32_t length = params->mode == SCALE_HORIZONTAL_TOP || params->mode == SCALE_VERTICAL_RIGHT ? -line->length : line->length;
    int32_t thin = line->width - 1, low = thin >> 1, high = low + (thin & 1);
    int32_t end = bar->vertical ? bar->across - length : bar->across + length;
    int32_t near = LV_MIN(bar->across, end), far = LV_MAX(bar->across, end);
    int32_t middle = (bar->along + bar->last) / 2;   /* every tick within half the side of it: an `at` of 0 to 100 */
    scale_doc_child(doc);
    scale_doc_repeat(doc, count);
    scale_doc_print(doc, "{\"type\":\"polygon\",\"class\":\"%s\",\"points\":[", class_name);
    scale_doc_bar_points(doc, bar->vertical, near, far, middle - high, middle + low + 1, width, height);
    scale_doc_print(doc, "],\"at\":{\"%s\":", bar->vertical ? "y" : "x");
    scale_doc_bar_at(doc, bar, params, every, count, &middle, bar->vertical ? height : width);
    scale_doc_print(doc, ",\"%s\":50}", bar->vertical ? "x" : "y");
    if (hide_majors) scale_doc_print(doc, ",\"hidden\":{\"expr\":\"i %% %u == 0\"}", (unsigned) params->major_every);
    scale_doc_print(doc, "}]}");
}

/* Tick `index`'s place along a bar, as scale_doc_bar_at() writes it. */
static int32_t scale_bar_place(const scale_bar_t *bar, const scale_params_t *params, uint32_t index)
{
    uint32_t span_ticks = params->ticks - 1u;
    if (index == span_ticks) return bar->last;
    int32_t share = (int32_t) ((int64_t) index * bar->span / (int32_t) span_ticks);
    return bar->vertical ? bar->along - share : bar->along + share;
}

/* A bar's numbers: a level bar's one label a major tick centred under or over its tick, an upright bar's one each,
 * right or left of its tick, as lv_scale's scale_get_label_coords() put them. */
/* @cost O(majors x bytes) per write; majors <= 121, bytes <= 11 */
static void scale_doc_bar_labels(scale_doc_t *doc, const scale_bar_t *bar, const scale_params_t *params, lv_obj_t *object, int32_t width, int32_t height)
{
    int32_t major = lv_obj_get_style_length(object, LV_PART_INDICATOR);
    if (params->mode == SCALE_HORIZONTAL_TOP || params->mode == SCALE_VERTICAL_RIGHT) major = -major;
    int32_t tall = lv_font_get_line_height(lv_obj_get_style_text_font(object, LV_PART_MAIN));
    if (!bar->vertical) {
        int32_t end = bar->across + major, y;   /* the far end of a major tick */
        if (params->mode == SCALE_HORIZONTAL_BOTTOM) y = end + lv_obj_get_style_pad_bottom(object, LV_PART_INDICATOR) + tall / 2;
        else y = end - lv_obj_get_style_pad_top(object, LV_PART_INDICATOR) - tall + tall / 2;
        scale_doc_child(doc);
        scale_doc_repeat(doc, scale_majors(params));
        scale_doc_print(doc, "{\"type\":\"label\",\"class\":\"t\",\"at\":{\"x\":");
        scale_doc_bar_at(doc, bar, params, params->major_every, scale_majors(params), NULL, width);
        scale_doc_print(doc, ",\"y\":");
        scale_doc_percent(doc, (int64_t) y * 256, height);
        scale_doc_print(doc, "},");
        scale_doc_label_text(doc, params, params->major_every);
        scale_doc_print(doc, "}]}");
        return;
    }
    int32_t end = bar->across - major;
    char text[SCALE_TEXT_MAX];
    for (uint32_t index = 0; index < params->ticks; index += params->major_every) {
        scale_number_text(params, index, text);
        lv_point_t size = scale_text_size(object, text);
        int32_t left = params->mode == SCALE_VERTICAL_LEFT ? end - lv_obj_get_style_pad_left(object, LV_PART_INDICATOR) - size.x
                                                       : end + lv_obj_get_style_pad_right(object, LV_PART_INDICATOR);
        scale_doc_child(doc);
        scale_doc_print(doc, "{\"type\":\"label\",\"class\":\"t\",\"at\":");
        scale_doc_point(doc, (int64_t) (left + size.x / 2) * 256, width, (int64_t) scale_bar_place(bar, params, index) * 256, height);
        scale_doc_print(doc, ",\"text\":\"%s\"}", text);
    }
}

/* @cost O(majors x bytes) per write; as scale_doc_bar_labels */
static void scale_doc_bar(scale_doc_t *doc, lumilang_scale_t *scale, int32_t width, int32_t height)
{
    lv_obj_t *object = &scale->base;
    const scale_params_t *params = &scale->params;
    scale_bar_t bar = scale_bar(object, params->mode);
    scale_line_t major = scale_line(object, LV_PART_INDICATOR), minor = scale_line(object, LV_PART_ITEMS);
    if (params->major_every > 1) scale_doc_bar_run(doc, &bar, params, "n", &minor, 1, params->ticks, true, width, height);
    scale_doc_bar_run(doc, &bar, params, "m", &major, params->major_every, scale_majors(params), false, width, height);
    if (params->labels) scale_doc_bar_labels(doc, &bar, params, object, width, height);
}

/* The group a scale's ticks and numbers are, for a content box `w` x `h`: classes from its parts' look, then a dial's
 * or a bar's children. */
/* @cost O(majors x bytes) per write; as scale_doc_bar */
static void scale_doc_group(scale_doc_t *doc, lumilang_scale_t *scale, int32_t width, int32_t height)
{
    lv_obj_t *object = &scale->base;
    scale_line_t major = scale_line(object, LV_PART_INDICATOR), minor = scale_line(object, LV_PART_ITEMS);
    scale_doc_print(doc, "{\"classes\":{");
    scale_doc_color(doc, "m", "fill_color", major.color, major.opacity);
    scale_doc_print(doc, ",");
    scale_doc_color(doc, "n", "fill_color", minor.color, minor.opacity);
    scale_doc_print(doc, ",");
    scale_doc_color(doc, "t", "color", lv_obj_get_style_text_color(object, LV_PART_INDICATOR),
             lv_obj_get_style_text_opa(object, LV_PART_INDICATOR));
    scale_doc_print(doc, "},\"root\":{\"type\":\"shapes\",\"children\":[");
    if (scale_round(scale->params.mode)) scale_doc_dial(doc, scale, width, height);
    else scale_doc_bar(doc, scale, width, height);
    scale_doc_print(doc, "]}}");
}

/* ------------------------------------------------------------------------------------------- the group --- */

/* What the group is written from: each part's look, the numbers' type and the pads a bar is placed by. */
/* @cost O(1) per call; bounded: 30 style reads */
static uint32_t scale_look_key(lv_obj_t *object)
{
    static const lv_part_t PARTS[] = { LV_PART_MAIN, LV_PART_INDICATOR, LV_PART_ITEMS };
    uint32_t key = 2166136261u;
#define SCALE_KEY(value) (key = (key ^ (uint32_t) (value)) * 16777619u)
    for (unsigned part = 0; part < 3; part++) {
        scale_line_t line = scale_line(object, PARTS[part]);
        SCALE_KEY(line.width);
        SCALE_KEY(line.length);
        SCALE_KEY(lv_color_to_u32(line.color));
        SCALE_KEY(line.opacity);
        SCALE_KEY(lv_obj_get_style_pad_left(object, PARTS[part]) | lv_obj_get_style_pad_right(object, PARTS[part]) << 16);
        SCALE_KEY(lv_obj_get_style_pad_top(object, PARTS[part]) | lv_obj_get_style_pad_bottom(object, PARTS[part]) << 16);
    }
    SCALE_KEY(lv_obj_get_style_arc_width(object, LV_PART_MAIN));
    SCALE_KEY(lv_obj_get_style_border_width(object, LV_PART_MAIN));
    SCALE_KEY(lv_color_to_u32(lv_obj_get_style_text_color(object, LV_PART_INDICATOR)));
    SCALE_KEY(lv_obj_get_style_text_opa(object, LV_PART_INDICATOR));
    SCALE_KEY(lv_obj_get_style_text_letter_space(object, LV_PART_MAIN));
    SCALE_KEY((uintptr_t) lv_obj_get_style_text_font(object, LV_PART_MAIN));
#undef SCALE_KEY
    return key;
}

/* The group and the document it reads, gone: the scale draws only its ring or line until written again. */
/* @cost O(dyn x ptx + fragments) per drop; as shapes_free and fragment_drop */
static void scale_drop(lumilang_scale_t *scale)
{
    lv_event_dsc_t *event_descriptor = event_dsc_of(&scale->base, shapes_cb);
    if (event_descriptor) event_descriptor->user_data = NULL;
    shapes_free(scale->group);
    scale->group = NULL;
    if (scale->fragment) fragment_drop(scale->fragment);
    scale->fragment = NULL;
}

/* The group written for the scale's content box and its look, and built, as a document's group is, over its own
 * document; never while a refresh draws. */
/* @cost O(ticks x pts + majors x bytes) per write; bounded: shapes_make over at most four runs and a label run, ticks <= 121 */
static void scale_write(lumilang_scale_t *scale)
{
    lv_obj_t *object = &scale->base;
    int32_t width = lv_obj_get_content_width(object), height = lv_obj_get_content_height(object);
    scale_drop(scale);
    scale->look = scale_look_key(object);
    if (width <= 0 || height <= 0) return;
    scale_doc_t text = { 0 };
    scale_doc_group(&text, scale, width, height);
    luminode_err_t error = LUMINODE_E_NOMEM;
    lumilang_fragment_t *fragment = text.full ? NULL : fragment_make(text.at, text.used, fingerprint(text.at, text.used), &error);   /* a scale like another: one document */
    free(text.at);
    if (!fragment) {
        LUMILOG(W, 172, "a scale of %u ticks drew none: its group was not written (%s)", (unsigned) scale->params.ticks, luminode_strerror(error));
        return;
    }
    scale->fragment = fragment;
    ctx_t context;
    lumiv_t top = fragment_context(fragment, &context);
    context.rep = &s_shapes_scratch;
    bool reads = false;
    scale->group = shapes_make(&context, object, lumiv_get(top, LUMIK_ROOT), &reads);
    lv_obj_invalidate(object);
    if (!scale->group) return;   /* shapes_new() said why */
    if (scale_round(scale->params.mode)) scale->group->ring = (uint16_t) (scale_past(scale) + 1);   /* before its first layout */
    lv_event_dsc_t *event_descriptor = event_dsc_of(object, shapes_cb);
    if (event_descriptor) event_descriptor->user_data = scale->group;
    else lv_obj_add_event_cb(object, shapes_cb, LV_EVENT_DRAW_MAIN, scale->group);
}

/* Scales whose look moved since their group was written: written again at the next refresh's start. */
static lumilang_scale_t *s_scales_pending;

static void scale_mark_pending(lumilang_scale_t *scale)
{
    if (scale->pending) return;
    scale->pending = true;
    scale->next = s_scales_pending;
    s_scales_pending = scale;
}

/* @cost O(pending) per call; pending = scales whose look moved this frame, a linked list */
static void scale_unmark_pending(lumilang_scale_t *scale)
{
    for (lumilang_scale_t **at = &s_scales_pending; scale->pending && *at; at = &(*at)->next) {
        if (*at != scale) continue;
        *at = scale->next;
        scale->pending = false;
        return;
    }
}

/* At LV_EVENT_REFR_START (line_frame_cb()), before LVGL reads its invalid areas. */
/* @cost O(pending x (ticks x pts + majors x bytes)) per frame; as scale_write */
static void scale_flush_pending(void)
{
    while (s_scales_pending) {
        lumilang_scale_t *scale = s_scales_pending;
        s_scales_pending = scale->next;
        scale->pending = false;
        scale_measure(scale);
        lv_obj_refresh_ext_draw_size(&scale->base);
        if (!scale_round(scale->params.mode)) lv_obj_refresh_self_size(&scale->base);
        scale_write(scale);
    }
}

/* The ring of a dial over its ticks (lv_draw_arc() over the sweep), or the line of a bar, past its first and last
 * ticks as lv_scale's. */
static void scale_main_draw(lumilang_scale_t *scale, lv_layer_t *layer)
{
    lv_obj_t *object = &scale->base;
    const scale_params_t *params = &scale->params;
    lv_area_t content;
    lv_obj_get_content_coords(object, &content);
    if (scale_round(params->mode)) {
        lv_draw_arc_dsc_t arc;
        lv_draw_arc_dsc_init(&arc);
        arc.base.layer = layer;
        lv_obj_init_draw_arc_dsc(object, LV_PART_MAIN, &arc);
        int32_t radius = LV_MIN(lv_area_get_width(&content), lv_area_get_height(&content)) / 2;
        if (radius <= 0) return;
        arc.center = (lv_point_t) { content.x1 + radius, content.y1 + radius };
        arc.radius = (uint16_t) radius;
        arc.start_angle = params->rotation;
        arc.end_angle = params->rotation + params->range;
        lv_draw_arc(layer, &arc);
        return;
    }
    /* lv_scale's main line: its pads without the ticks', and tick 0's half width past tick 0. */
    lv_draw_line_dsc_t line;
    lv_draw_line_dsc_init(&line);
    lv_obj_init_draw_line_dsc(object, LV_PART_MAIN, &line);
    if (line.width <= 0 || line.opa <= LV_OPA_MIN) return;
    scale_bar_t bar = scale_bar(object, params->mode);
    int32_t first = lv_obj_get_style_line_width(object, LV_PART_INDICATOR) / 2;
    int32_t border = lv_obj_get_style_border_width(object, LV_PART_MAIN);
    int32_t left = lv_obj_get_style_pad_left(object, LV_PART_MAIN) + border, top = lv_obj_get_style_pad_top(object, LV_PART_MAIN) + border;
    const lv_area_t *box = &object->coords;
    lv_point_t from_point, to_point;
    if (bar.vertical) {
        int32_t x = content.x1 + bar.across;
        from_point = (lv_point_t) { x, box->y1 + top };
        to_point = (lv_point_t) { x, box->y2 - (lv_obj_get_style_pad_bottom(object, LV_PART_MAIN) + border) + first };
    } else {
        int32_t y = content.y1 + bar.across;
        int32_t start = params->mode == SCALE_HORIZONTAL_BOTTOM ? box->x1 + lv_obj_get_style_pad_right(object, LV_PART_MAIN) + border : box->x1 + left;
        from_point = (lv_point_t) { start - first, y };
        to_point = (lv_point_t) { box->x2 - left, y };
    }
    int32_t thin = line.width - 1, low = thin >> 1, high = low + (thin & 1);   /* lv_draw_sw_line.c's draw_line_hor/ver */
    lv_area_t fill = from_point.y == to_point.y ? (lv_area_t) { LV_MIN(from_point.x, to_point.x), from_point.y - high, LV_MAX(from_point.x, to_point.x) - 1, from_point.y + low }
                                : (lv_area_t) { from_point.x - high, LV_MIN(from_point.y, to_point.y), from_point.x + low, LV_MAX(from_point.y, to_point.y) - 1 };
    lv_draw_fill_dsc_t fill_descriptor;
    lv_draw_fill_dsc_init(&fill_descriptor);
    fill_descriptor.base = line.base;
    fill_descriptor.color = line.color;
    fill_descriptor.opa = line.opa;
    lv_draw_fill(layer, &fill_descriptor, &fill);
}

/* A bar's own size along its ticks' depth, as lv_scale's GET_SELF_SIZE: line, longest tick, gap and widest number. */
static void scale_self_size(lumilang_scale_t *scale, lv_point_t *size)
{
    lv_obj_t *object = &scale->base;
    if (scale_round(scale->params.mode)) return;
    int32_t depth = lv_obj_get_style_line_width(object, LV_PART_MAIN)
                  + LV_MAX(LV_ABS(lv_obj_get_style_length(object, LV_PART_INDICATOR)), LV_ABS(lv_obj_get_style_length(object, LV_PART_ITEMS)));
    bool level = scale->params.mode == SCALE_HORIZONTAL_BOTTOM || scale->params.mode == SCALE_HORIZONTAL_TOP;
    if (level && scale->params.labels && scale->label_height > 0)
        depth += (scale->params.mode == SCALE_HORIZONTAL_BOTTOM ? lv_obj_get_style_pad_bottom(object, LV_PART_INDICATOR)
                                                           : lv_obj_get_style_pad_top(object, LV_PART_INDICATOR)) + scale->label_height;
    else if (!level && scale->params.labels && scale->label_width > 0)
        depth += (scale->params.mode == SCALE_VERTICAL_LEFT ? lv_obj_get_style_pad_left(object, LV_PART_INDICATOR)
                                                       : lv_obj_get_style_pad_right(object, LV_PART_INDICATOR)) + scale->label_width;
    if (level) size->y = LV_MAX(size->y, depth);
    else size->x = LV_MAX(size->x, depth);
}

/* Written again when its box moves, and when its look moved at the next refresh; its ring or line over the group. */
/* @cost O(ticks x pts + majors x bytes) per event that writes the group, else O(1); as scale_write */
static void scale_on_event(lv_event_t *event)
{
    lumilang_scale_t *scale = (lumilang_scale_t *) lv_event_get_current_target(event);
    lv_obj_t *object = &scale->base;
    switch (lv_event_get_code(event)) {
    case LV_EVENT_SIZE_CHANGED:
        scale_write(scale);
        lv_obj_refresh_ext_draw_size(object);
        break;
    case LV_EVENT_STYLE_CHANGED:   /* a class's look, a font: written again once, at the next refresh's start */
        if (scale_look_key(object) != scale->look) scale_mark_pending(scale);
        break;
    case LV_EVENT_DRAW_MAIN_END:
        scale_main_draw(scale, lv_event_get_layer(event));
        break;
    case LV_EVENT_REFR_EXT_DRAW_SIZE:
        lv_event_set_ext_draw_size(event, scale_past(scale) + 2);
        break;
    case LV_EVENT_GET_SELF_SIZE:
        scale_self_size(scale, lv_event_get_param(event));
        break;
    case LV_EVENT_DELETE:
        scale_unmark_pending(scale);
        scale_drop(scale);
        break;
    default:
        break;
    }
}

#endif

/* A `scale` node: its parameters kept on its object, its group written once it is laid out. @req UI-31 */
/* @cost O(majors x bytes) per build; as scale_measure */
static void scale_build(ctx_t *context, lv_obj_t *object, lumiv_t node)
{
    scale_params_t params = scale_params(context, node);
#ifndef LUMILANG_LVGL_MOCK
    if (!scale_is(object)) return;
    lumilang_scale_t *scale = (lumilang_scale_t *) object;
    scale->params = params;
    scale->look = scale_look_key(object);
    scale_measure(scale);
    lv_obj_add_event_cb(object, scale_on_event, LV_EVENT_ALL, NULL);
    lv_obj_refresh_ext_draw_size(object);
    if (!scale_round(params.mode)) lv_obj_refresh_self_size(object);
#else
    (void) object, (void) params;
#endif
}

#ifdef LUMILANG_LVGL_MOCK
static void scale_flush_pending(void) {}
#endif

/* Test-only (render_harness --scale-text): the number a scale writes at tick `index`; false for any other object or past its last tick. */
bool lumilang_scale_text_debug(lv_obj_t *object, uint32_t index, char *text, size_t capacity)
{
#ifndef LUMILANG_LVGL_MOCK
    if (!scale_is(object)) return false;
    const scale_params_t *params = &((lumilang_scale_t *) object)->params;
    char shown[SCALE_TEXT_MAX];
    if (index >= params->ticks || !params->labels) return false;
    scale_number_text(params, index, shown);
    snprintf(text, capacity, "%s", shown);
    return true;
#else
    (void) object, (void) index, (void) text, (void) capacity;
    return false;
#endif
}
