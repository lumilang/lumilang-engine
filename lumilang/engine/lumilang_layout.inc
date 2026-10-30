#pragma once
/* Lengths and millimetres, grid tracks and cells, and the scroll limit. A part
 * of lumilang.c. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* ------------------------------------------------------------- sizing ----- */

/* See lumilang.h: a shape cannot be derived from a resolution. The word is read
 * once, here; the renderer keeps the answer. */
static bool s_round;

void lumilang_set_shape(const char *shape)
{
    if (shape && (!strcmp(shape, "rect") || !strcmp(shape, "round"))) {
        s_round = shape[1] == 'o';
    }
}

const char *lumilang_shape(void)
{
    return s_round ? "round" : "rect";
}

/* See lumilang.h: a stated default rather than a silent one. */
static int s_dpi = 150;

void lumilang_set_dpi(int dpi)
{
    /* Outside this range is a measurement gone wrong, not an unusual panel;
     * refusing keeps one bad board file from shrinking every target. */
    if (dpi >= 60 && dpi <= 700) {
        s_dpi = dpi;
    }
}

int lumilang_dpi(void)
{
    return s_dpi;
}

/* The schema's `size` maximum, restated: a bound or computed size, a millimetre count, or a document that skipped
 * lumilangcheck may say anything, and LUMILANG_PX's multiply must never overflow. @req SEC-22 */
#define LUMILANG_SIZE_MAX 4096

/* `v` held in [lo, LUMILANG_SIZE_MAX] (NaN is lo), counted and logged when it had to be. */
static double size_in_range(double v, int32_t lo)
{
    if (v >= lo && v <= LUMILANG_SIZE_MAX) return v;
    double held = v > LUMILANG_SIZE_MAX ? LUMILANG_SIZE_MAX : lo;
    s_guard.sizes_clamped++;
    LUMILOG(W, 129, "a size or length of %.0f px is outside %d..%d: %d used", v != v ? 0.0 : v, (int) lo, LUMILANG_SIZE_MAX,
         (int) held);
    return held;
}

/* size_in_range() of a whole number: a double only when it is held. */
static int32_t size_in_range_int(int32_t v, int32_t lo)
{
    return v >= lo && v <= LUMILANG_SIZE_MAX ? v : (int32_t) size_in_range(v, lo);
}

/* Limits on a whole number a document or its state states, past which the arithmetic over it overflows int32: a bound
 * value's end (wrap_into_range() adds two spans of its range), an angle in degrees (a turn adds nothing past it) and a
 * dial radius (50 reaches the edge). @req SEC-22 @req UI-30 */
#define LUMILANG_BOUND_MAX 536870911
#define LUMILANG_ANGLE_MAX 100000
#define LUMILANG_RADIUS_MAX 500

/* `number` held to [low, high], counted in sizes_clamped when it had to be. */
static int32_t held_between(int32_t number, int32_t low, int32_t high)
{
    if (number >= low && number <= high) return number;
    s_guard.sizes_clamped++;
    return number < low ? low : high;
}

/* `value` as a whole number held to +-limit, and held_count() to 0..high. */
static int32_t held_int(lumiv_t value, int32_t fallback, int32_t limit)
{
    return held_between(lumiv_int(value, fallback), -limit, limit);
}

static int32_t held_count(lumiv_t value, int32_t fallback, int32_t high)
{
    return held_between(lumiv_int(value, fallback), 0, high);
}

/* A bound value and its range are whole steps of 2^-shift of the unit, the finest the range allows: under 2^BOUND_STEPS_BITS
 * steps (lv_anim multiplies a step span by 1024 in int32), ends under 2^29, at most Q16. lvmock keeps whole numbers. @req UI-30 @req SEC-22 */
#define BOUND_STEPS_BITS 18
#ifdef LUMILANG_LVGL_MOCK
#define BOUND_SHIFT_MAX 0
#else
#define BOUND_SHIFT_MAX 16
#endif

/* A bound value's range on its grid: `shift`, and the ends in steps. */
typedef struct {
    int32_t min, max;
    uint8_t shift;
} bound_range_t;

/* A number written with an exponent on the Q16 grid, through the double that parsed it, held to +-limit. */
static q16_t number_q16_exponent(lumiv_t value, q16_t limit)
{
    int64_t scaled = q16_round_double(lumiv_dbl(value));
    return scaled >= limit ? limit : scaled <= -(int64_t) limit ? -limit : (q16_t) scaled;
}

/* A document number on the Q16 grid, exactly rounded once, held to +-limit (a number written with an exponent reads
 * through the double that parsed it); `fallback` for no number. */
/* @cost O(len) per call; len <= 64, a number's text */
static q16_t number_q16(lumiv_t value, q16_t fallback, q16_t limit)
{
    if (!lumiv_is_num(value)) return fallback;
    if (luminode_type(value.d, value.h) == LUMIN_INT) {
        int64_t whole = luminode_int(value.d, value.h);
        return whole > (limit >> 16) ? limit : whole < -(limit >> 16) ? -limit : (q16_t) (whole * Q16_ONE);
    }
    unsigned length = 0;
    const char *text = luminode_span(value.d, value.h, &length), *end = text + length;
    for (const char *at = text; at < end; at++)
        if (*at == 'e' || *at == 'E') return number_q16_exponent(value, limit);
    bool negative = text < end && *text == '-';
    q16_t magnitude = lumilang_digits_q16(text + (negative || (text < end && *text == '+')), end, limit);
    return negative ? -magnitude : magnitude;
}

/* The grid a range [low, high] (Q16) keeps: see above. */
static uint8_t bound_shift_of(q16_t low, q16_t high)
{
    uint64_t span = (uint64_t) (high > low ? high - low : low - high);
    uint64_t reach = (uint64_t) LV_MAX(low < 0 ? -low : low, high < 0 ? -high : high);
    int drop = LV_MAX(64 - __builtin_clzll(span | 1) - BOUND_STEPS_BITS, 64 - __builtin_clzll(reach | 1) - 29);   /* bits to give up */
    int shift = 16 - LV_MAX(drop, 0);
    return (uint8_t) (shift < 0 ? 0 : shift > BOUND_SHIFT_MAX ? BOUND_SHIFT_MAX : shift);
}

/* A Q16 number in steps of 2^-shift, to the nearest, ties up. */
static int32_t bound_steps(q16_t number, uint8_t shift)
{
    unsigned drop = 16 - shift;
    int64_t steps = drop ? (number + ((int64_t) 1 << (drop - 1))) >> drop : number;
    return (int32_t) (steps < -((int64_t) 1 << 30) ? -((int64_t) 1 << 30) : steps > ((int64_t) 1 << 30) ? ((int64_t) 1 << 30) : steps);
}

/* A range end that is no number (an `expr`, a binding: the schema takes a number only) reads as its default, counted and logged. */
static void bound_end_unread(const char *key, int default_end)
{
    s_guard.sizes_clamped++;
    LUMILOG(W, 175, "a bound value's %s is not a number: %d used", key, default_end);
}

/* A bound value's range, 0..100 where it states none, held to +-LUMILANG_BOUND_MAX (counted when it had to be). Read at a build only:
 * a patch takes the range the widget kept. */
/* @cost O(len) per call; as number_q16 */
static bound_range_t bound_range_of(lumiv_t value)
{
    q16_t low = 0, high = (q16_t) 100 * Q16_ONE;
    if (lumiv_is_obj(value)) {
        const q16_t limit = (q16_t) LUMILANG_BOUND_MAX * Q16_ONE;
        lumiv_t low_end = lumiv_get(value, LUMIK_MIN), high_end = lumiv_get(value, LUMIK_MAX);
        if (lumiv_ok(low_end) && !lumiv_is_num(low_end)) bound_end_unread("min", 0);
        if (lumiv_ok(high_end) && !lumiv_is_num(high_end)) bound_end_unread("max", 100);
        if (lumiv_ok(low_end)) low = number_q16(low_end, 0, limit);
        if (lumiv_ok(high_end)) high = number_q16(high_end, high, limit);
        if (low == limit || low == -limit || high == limit || high == -limit) s_guard.sizes_clamped++;
    }
    uint8_t shift = bound_shift_of(low, high);
    return (bound_range_t) { bound_steps(low, shift), bound_steps(high, shift), shift };
}

/* A reading `n` on `range`'s grid: a number held to a span past either end of the range (so no sweep between two readings
 * is longer than lv_anim's int32 path allows), else `fallback` steps. */
/* @cost O(len) per call; as number_q16 */
static int32_t bound_reading(lumiv_t number, bound_range_t range, int32_t fallback)
{
    if (!lumiv_is_num(number)) return fallback;
    const q16_t limit = (q16_t) LUMILANG_BOUND_MAX * Q16_ONE;
    int64_t span = (int64_t) range.max - range.min, steps = bound_steps(number_q16(number, 0, limit), range.shift);
    span = span < 0 ? -span : span;
    int64_t low = LV_MIN(range.min, range.max) - span, high = LV_MAX(range.min, range.max) + span;
    low = low < -((int64_t) 1 << 29) ? -((int64_t) 1 << 29) : low;   /* wrap_into_range() and shortest_target() subtract two readings in int32 */
    high = high > ((int64_t) 1 << 29) ? ((int64_t) 1 << 29) : high;
    if (steps < low || steps > high) s_guard.sizes_clamped++;
    return (int32_t) (steps < low ? low : steps > high ? high : steps);
}

/* A range of whole numbers at least two wide (its ends stand on whole units): what a finger or a key leaves is a whole one
 * too, as lv_slider and lv_arc keep it; on any other range, a unit wide included, any step of the grid. */
static bool bound_is_whole(bound_range_t range)
{
    int32_t unit = 1 << range.shift;
    return !((range.min | range.max) & (unit - 1)) && (range.max > range.min ? range.max - range.min : range.min - range.max) >= 2 * unit;
}

/* A key's step on a range of whole numbers lands on a whole one, the step before it rounded to a unit (ties up). */
static int32_t bound_snap(int32_t steps, bound_range_t range)
{
    return bound_is_whole(range) ? (int32_t) ((((int64_t) steps + ((int64_t) 1 << range.shift >> 1)) >> range.shift) << range.shift) : steps;
}

/* A toggle is on for any number but 0, as a flag always was; a value that is no number is off. */
/* @cost O(len) per call; len <= 64, a number's text */
static int32_t bound_toggle(lumiv_t number)
{
    if (!lumiv_is_num(number)) return 0;
    if (luminode_type(number.d, number.h) == LUMIN_INT) return luminode_int(number.d, number.h) != 0;
    unsigned length = 0;
    const char *at = luminode_span(number.d, number.h, &length), *end = at + length;
    for (; at < end && *at != 'e' && *at != 'E'; at++) if (*at >= '1' && *at <= '9') return 1;
    return 0;
}

/* A reading in the document's unit, as a number a report carries; and rounded to a whole unit. */
static double bound_number(int32_t steps, uint8_t shift) { return q16_to_double((int64_t) steps * (Q16_ONE >> shift)); }
static int32_t bound_whole(int32_t steps, uint8_t shift)
{
    return (int32_t) (((int64_t) steps + (((int64_t) 1 << shift) >> 1)) >> shift);
}

/* `value` held to +-limit by its whole part, doubled and rounded: a dial states its radii in units where 50 reaches the
 * edge, and LVGL's scale takes percent. */
static int32_t held_doubled(lumiv_t value, int32_t limit)
{
    int32_t whole = lumiv_int(value, 0), held = held_between(whole, -limit, limit);
    return held == whole ? (int32_t) lround(lumiv_dbl(value) * 2) : 2 * held;
}

/* Rounded UP past a slack, so a stated floor is never under it. THE HAZARD IS
 * THE SECOND COPY: uicheck.py's Panel.px rounds the same way, exactly as
 * mm_milli_px() does, so both can be wrong in the same direction and agree.
 * In double for an evaluated `mm` and a span the node could not hold; it errs
 * only where a length lands exactly on the slack. @req UI-7 */
static int32_t mm_to_px(double mm)
{
    double px = size_in_range(mm * s_dpi / 25.4, 0);
    int32_t down = (int32_t) px;
    return LUMILANG_PX((px - down <= 0.05) ? down : down + 1);   /* d x the rounded, so d=2 is exactly 2x */
}

/* mm_to_px() of `milli` thousandths of a millimetre, exactly and in no double. @req UI-7 */
static int32_t mm_milli_px(uint32_t milli)
{
    uint32_t dpi = (uint32_t) s_dpi;
    if (milli > LUMILANG_SIZE_MAX * 25400u / dpi) return mm_to_px(milli / 1000.0);   /* held, as it says */
    return LUMILANG_PX((int32_t) lumim_millimetres_px(milli, dpi));
}

#if LUMILANG_DENSITY
int lumilang_density_d = 1;

void lumilang_set_density(int d)
{
    if (d == 1 || d == 2) lumilang_density_d = d;
}

int lumilang_density(void)
{
    return lumilang_density_d;
}
#else
int lumilang_density(void)
{
    return 1;
}
#endif

/* An LUMIVV_MM length in px. Held in the node it is thousandths, read exactly; a span the node could not hold (more
 * than three decimals, or past 4294967 mm) already matched the schema's regex, so it reads digits, cannot fail, and
 * needs no strtod() on a span with no NUL. */
static int32_t mm_length_px(lumiv_t v)
{
    if (luminode_is_value(v.d, v.h)) return mm_milli_px((uint32_t) luminode_int(v.d, v.h));
    unsigned length = 0;
    const char *text = lumiv_span(v, &length);
    lumilang_decimal_t number;
    if (!text) return 0;
    return mm_to_px(lumilang_decimal_parse(text, text + length, &number) ? lumilang_decimal_double(number)
                                                                      : lumilang_digits_double(text, text + length));
}

/* An LVGL *coordinate*, not a pixel count: LVGL decodes those bits for w/h,
 * x/y, translate, min/max and pivot AND NOWHERE ELSE, so every other caller
 * takes length_of(). Issue #65. @req UI-7 */
static int32_t size_of(lumiv_t v, int32_t dflt)
{
    if (lumiv_type(v) == LUMIN_INT) return LUMILANG_PX(size_in_range_int(luminode_int(v.d, v.h), 0));   /* px */
    if (lumiv_is_str(v)) {
        switch (lumiv_vocab(v)) {
        case LUMIVV_FILL: return lv_pct(100);
        case LUMIVV_HUG:  return LV_SIZE_CONTENT;
        case LUMIVV_PCT:  return lv_pct(luminode_int(v.d, v.h));
        case LUMIVV_MM:   return mm_length_px(v);
        default: break;
        }
    }
    return dflt;
}

static void size_default(lumiv_t wv, lumiv_t hv, int32_t dw, int32_t dh,
                         int32_t *w, int32_t *h)
{
    if (!lumiv_ok(wv)) *w = dw;
    if (!lumiv_ok(hv)) *h = dh;
}

/* A LENGTH: pixels or millimetres. Every caller whose destination is a raw
 * int32_t takes this one, never size_of(). @req UI-7 */
static int32_t length_of(ctx_t *c, lumiv_t v, int key, const char *what,
                         int32_t dflt)
{
    if (lumiv_type(v) == LUMIN_INT) return LUMILANG_PX(size_in_range_int(luminode_int(v.d, v.h), -LUMILANG_SIZE_MAX));   /* px */
    if (lumiv_is_str(v)) {
        if (lumiv_vocab(v) == LUMIVV_MM) return mm_length_px(v);
        unsigned len = 0;
        const char *p = lumiv_span(v, &len);
        /* Named, because the alternative is issue #65's silent inset. */
        LUMILOG(W, 44, "'%s' on a %s is a length - device pixels or \"Nmm\" - "
                      "and '%.*s' is neither; %d used instead",
                 lumilang_key_name(key) ? lumilang_key_name(key) : "?",
                 what, (int) len, p, (int) dflt);
        if (c && c->rep) c->rep->ignored_props++;
        return dflt;
    }
    if (lumiv_ok(v)) {
        LUMILOG(W, 45, "'%s' on a %s is not a length; %d used instead",
                 lumilang_key_name(key) ? lumilang_key_name(key) : "?", what,
                 (int) dflt);
        if (c && c->rep) c->rep->ignored_props++;
    }
    return dflt;
}

static lv_flex_align_t flex_align(lumiv_t v, lv_flex_align_t dflt)
{
    if (!lumiv_is_str(v)) return dflt;
    switch (lumiv_vocab(v)) {
    case LUMIVV_CENTER:  return LV_FLEX_ALIGN_CENTER;
    case LUMIVV_END:     return LV_FLEX_ALIGN_END;
    case LUMIVV_SPACE_BETWEEN: return LV_FLEX_ALIGN_SPACE_BETWEEN;
    default:          return LV_FLEX_ALIGN_START;
    }
}

/* FLOW_CENTER is an arc's: its children are centred ON it rather than
 * flowed, which is what makes three concentric rings one dial. @req UI-26 */
typedef enum { FLOW_NONE, FLOW_ROW, FLOW_COL, FLOW_GRID,
               FLOW_CENTER, FLOW_SHAPES } flow_t;

/* ----------------------------------------------------------------- grid --- */

/* `columns`: the document states the column count, instead of it being whatever
 * `usable width / child width` comes to on this panel. @req UI-16
 *
 * LVGL'S GRID TAKES ITS TRACK DESCRIPTORS BY POINTER and does not copy them -
 * lv_grid.c dereferences them on every layout pass for as long as the object
 * lives, so a stack descriptor is a use-after-free surfacing as layout
 * corruption somewhere unrelated. Every track array handed out here is the
 * last n + 1 entries of a `static const` table below. */

/* The widest and deepest grid that can still hold a touch target on any panel
 * (TOUCH.md rule 1, section 13). lumilangcheck.js carries the same two numbers.
 * @req UI-1 @req UI-7 */
#define LUMILANG_GRID_MAX_COLS 12
#define LUMILANG_GRID_MAX_ROWS 16

#define GRID_X4(t)  t, t, t, t
#define GRID_X16(t) GRID_X4(t), GRID_X4(t), GRID_X4(t), GRID_X4(t)
_Static_assert(LUMILANG_GRID_MAX_ROWS == 16, "GRID_X16 must fill every track but the terminator");
static const int32_t GRID_FR[LUMILANG_GRID_MAX_ROWS + 1] = {
    GRID_X16(LV_GRID_FR(1)), LV_GRID_TEMPLATE_LAST,
};
static const int32_t GRID_CONTENT_TRACKS[LUMILANG_GRID_MAX_ROWS + 1] = {
    GRID_X16(LV_GRID_CONTENT), LV_GRID_TEMPLATE_LAST,
};
#define GRID_TRACK(tbl, n) (&(tbl)[LUMILANG_GRID_MAX_ROWS - (n)])

/* Columns only: a row span would let a child occupy cells later children have
 * to walk around, which turns placement into a cursor with backtracking. */
static int grid_span_of(ctx_t *c, lumiv_t node, int cols)
{
    lumiv_t sv = P(c, node, LUMIK_SPAN);
    if (!lumiv_is_num(sv)) return 1;
    int v = lumiv_int(sv, 1);
    if (v < 1) v = 1;
    if (v > cols) v = cols;
    return v;
}

/* A child whose span does not fit starts the next line and leaves the tail
 * empty. lumilangcheck.js warns: it is nearly always a span nobody meant. */
static void grid_place(int *row, int *col, int span, int cols,
                       int *at_row, int *at_col)
{
    if (*col + span > cols) { (*row)++; *col = 0; }
    *at_row = *row;
    *at_col = *col;
    *col += span;
    if (*col >= cols) { *col = 0; (*row)++; }
}

/* In build_line_shape()'s precedence: points, needle and ticks win over `route`. @req UI-37 */
static bool line_is_route(ctx_t *c, lumiv_t node)
{
    return lumiv_ok(P(c, node, LUMIK_ROUTE)) && lumiv_vocab(P(c, node, LUMIK_TYPE)) == LUMIVV_LINE
        && !lumiv_ok(P(c, node, LUMIK_POINTS)) && !lumiv_ok(P(c, node, LUMIK_NEEDLE)) && !lumiv_ok(P(c, node, LUMIK_TICKS));
}

/* Counted the same way build() will place them - hidden children and a route
 * take no cell, an `each` counts once per item, at most `each_room` - or the last row lands in a
 * track that is not there. @req UI-16 */
/* @cost O(children x (texts + instr)) per grid; children = the node's, or its `each` items <= each_room; truthy() of each child's `hidden`, as truthy */
static int grid_row_count(ctx_t *context, lumiv_t node, int columns, int each_room)
{
    lumiv_t kids = lumiv_get(node, LUMIK_CHILDREN);
    lumiv_t each = lumiv_get(node, LUMIK_EACH);
    int row = 0, col = 0, ar, ac;

    if (lumiv_is_obj(each)) {
        lumiv_t tmpl = lumiv_is_arr(kids) ? lumiv_at(kids, 0) : lumiv_none();
        if (!lumiv_ok(tmpl)) return 1;
        lumiv_t items = bound(context, each);
        int count = lumiv_is_arr(items) ? (int) lumiv_len(items) : 0;
        if (count > each_room) count = each_room;
        int span = grid_span_of(context, tmpl, columns);
        for (int _ = 0; _ < count; _++) grid_place(&row, &col, span, columns, &ar, &ac);
    } else {
        LUMIV_FOREACH(k, kids) {
            lumiv_t hid = P(context, k, LUMIK_HIDDEN);
            if ((lumiv_ok(hid) && (lumiv_is_true(hid) || truthy(context, hid))) || line_is_route(context, k)) continue;
            grid_place(&row, &col, grid_span_of(context, k, columns), columns, &ar, &ac);
        }
    }
    int rows = col ? row + 1 : row;
    return rows < 1 ? 1 : rows;
}

/* Decided by `height`. A SCROLLING grid takes content rows whatever `height` says: its
 * height is its VIEWPORT, so equal rows would fit exactly and leave nothing to
 * scroll to. A grid never grows a row to rescue content too tall for it. */
static const int32_t *grid_rows_dsc(ctx_t *c, lumiv_t node, flow_t pflow, int rows)
{
    lumiv_t sc = P(c, node, LUMIK_SCROLL);
    if (lumiv_is_str(sc) && lumiv_vocab(sc) != LUMIVV_NONE)
        return GRID_TRACK(GRID_CONTENT_TRACKS, rows);

    lumiv_t h = P(c, node, LUMIK_HEIGHT);
    bool hug;
    if (lumiv_is_num(h)) hug = false;
    else if (lumiv_is_str(h)) hug = lumiv_vocab(h) == LUMIVV_HUG;
    else hug = !(pflow == FLOW_ROW || pflow == FLOW_GRID);
    return GRID_TRACK(hug ? GRID_CONTENT_TRACKS : GRID_FR, rows);
}

/* `space_between` has nothing left to distribute in a grid - the columns are already
 * even - so it is reported rather than quietly read as something else. */
static lv_grid_align_t grid_align_of(ctx_t *c, lumiv_t v)
{
    switch (lumiv_is_str(v) ? lumiv_vocab(v) : (int) LUMIVV_FREE) {
    case LUMIVV_START: return LV_GRID_ALIGN_START;
    case LUMIVV_END:   return LV_GRID_ALIGN_END;
    case LUMIVV_SPACE_BETWEEN:
        LUMILOG(W, 46, "'space_between' on a grid: its columns are already even");
        c->rep->ignored_props++;
        break;
    default: break;
    }
    return LV_GRID_ALIGN_CENTER;
}

/* LV_GRID_ALIGN_STRETCH overwrites the item's width outright (lv_grid.c,
 * item_repos), so stretching only when no size was stated is the only way a
 * stated size survives. */
static lv_grid_align_t grid_cell_align(lumiv_t size, lv_grid_align_t stated)
{
    if (!lumiv_ok(size)) return LV_GRID_ALIGN_STRETCH;
    if (lumiv_is_str(size) && lumiv_vocab(size) == LUMIVV_FILL) return LV_GRID_ALIGN_STRETCH;
    return stated;
}

/* ---------------------------------------------------------- scrolling ----- */

/* LVGL decides a drag at a fixed count of DEVICE PIXELS, under a still
 * finger's tremor on the densest panel - so a wobble becomes a scroll, the
 * click is suppressed and the button reads as dead. IT DOES NOT ALSO CLEAR THE
 * EDGE GESTURE and cannot, being well under GEST_CLAIM_MM: the strip belongs to
 * ONE recogniser, gest_scroll_allowed(). @req UI-5 */
#define SCROLL_LIMIT_MILLI 2000   /* thousandths of a millimetre */

/* @cost O(devices) per scroll node; devices: LVGL's input devices, a handful */
static void apply_scroll_threshold(void)
{
    int32_t px = mm_milli_px(SCROLL_LIMIT_MILLI);
    if (px < 1)   px = 1;
    if (px > 255) px = 255;                 /* LVGL keeps it in a uint8_t */
    lv_indev_t *indev = NULL;
    while ((indev = lv_indev_get_next(indev)) != NULL) {
        if (lv_indev_get_type(indev) == LV_INDEV_TYPE_POINTER) {
            lv_indev_set_scroll_limit(indev, (uint8_t) px);
        }
    }
}

/* One pointer drags one scroller at a time, so one record serves every carousel. */
static struct { bool armed; lv_point_t start; } s_snap_drag;

/* The scroll offset at which `child` is a START snap's rest position; false if it is no page. */
static bool page_offset(lv_obj_t *scroller, lv_obj_t *child, bool horizontal, int32_t *offset)
{
    if (lv_obj_has_flag(child, LV_OBJ_FLAG_HIDDEN) || lv_obj_has_flag(child, LV_OBJ_FLAG_FLOATING) ||
        !lv_obj_has_flag(child, LV_OBJ_FLAG_SNAPPABLE)) return false;
    lv_area_t box, at;
    lv_obj_get_coords(scroller, &box);
    lv_obj_get_coords(child, &at);
    *offset = horizontal
        ? lv_obj_get_scroll_x(scroller) + at.x1 - box.x1 - lv_obj_get_style_pad_left(scroller, LV_PART_MAIN)
        : lv_obj_get_scroll_y(scroller) + at.y1 - box.y1 - lv_obj_get_style_pad_top(scroller, LV_PART_MAIN);
    return true;
}

/* `target`, held to the page nearest `start` and its two neighbours.
 * @cost O(children) per swipe; children are the pages */
static int32_t snap_one_page(lv_obj_t *scroller, bool horizontal, int32_t start, int32_t target)
{
    uint32_t count = lv_obj_get_child_count(scroller);
    int32_t page = start, nearest = INT32_MAX, below = INT32_MIN, above = INT32_MAX, offset;
    for (uint32_t index = 0; index < count; index++) {
        if (page_offset(scroller, lv_obj_get_child(scroller, (int32_t) index), horizontal, &offset) &&
            LV_ABS(offset - start) < nearest) {
            nearest = LV_ABS(offset - start);
            page = offset;
        }
    }
    for (uint32_t index = 0; index < count; index++) {
        if (!page_offset(scroller, lv_obj_get_child(scroller, (int32_t) index), horizontal, &offset)) continue;
        if (offset < page && offset > below) below = offset;
        if (offset > page && offset < above) above = offset;
    }
    if (target < below) return below;
    if (target > above) return above;
    return target;
}

/* LVGL snaps where the release speed predicts and SCROLL_ONE leaves x unbounded (#1460). @req UI-5
 * @cost O(children) per swipe end, in snap_one_page */
static void snap_drag_event(lv_event_t *event)
{
    lv_obj_t *scroller = lv_event_get_current_target_obj(event);
    lv_indev_t *indev = lv_indev_active();
    bool dragging = indev && lv_indev_get_scroll_obj(indev) == scroller;
    if (lv_event_get_code(event) == LV_EVENT_SCROLL_BEGIN) {
        /* A rebuild mid-drag restores the position and begins again: the press's first begin wins. */
        if (dragging && !lv_event_get_param(event) && !s_snap_drag.armed) {
            s_snap_drag.armed = true;
            lv_obj_get_scroll_end(scroller, &s_snap_drag.start);
        }
        return;
    }
    /* Only the throw handler's SCROLL_END carries the indev; an animation's carries NULL. */
    if (!s_snap_drag.armed) return;
    if (!lv_event_get_param(event)) {
        if (!dragging) s_snap_drag.armed = false;   /* a drag LVGL reset never reaches its throw */
        return;
    }
    s_snap_drag.armed = false;
    lv_point_t end;
    lv_obj_get_scroll_end(scroller, &end);
    if (lv_obj_get_scroll_dir(scroller) & LV_DIR_HOR) {   /* apply_scroll() snaps every axis it scrolls */
        int32_t x = snap_one_page(scroller, true, s_snap_drag.start.x, end.x);
        if (x != end.x) lv_obj_scroll_to_x(scroller, x, LV_ANIM_ON);
    }
    if (lv_obj_get_scroll_dir(scroller) & LV_DIR_VER) {
        int32_t y = snap_one_page(scroller, false, s_snap_drag.start.y, end.y);
        if (y != end.y) lv_obj_scroll_to_y(scroller, y, LV_ANIM_ON);
    }
}

/* Opt-in per node, and what a node gets is fixed; UI-5's `need` is why. The
 * scrollbar's lane is RESERVED out of the padding, and momentum, elastic and
 * chaining go together - without that there is no settled state to screenshot.
 * @req UI-5 @req UI-9 */
/* @cost O(devices) per scroll node; as apply_scroll_threshold */
static void apply_scroll(ctx_t *c, lv_obj_t *o, lumiv_t node)
{
    lumiv_t v = P(c, node, LUMIK_SCROLL);
    if (!lumiv_is_str(v)) return;
    lv_dir_t dir = 0;
    switch (lumiv_vocab(v)) {
    case LUMIVV_X:  dir = LV_DIR_HOR; break;
    case LUMIVV_Y:  dir = LV_DIR_VER; break;
    case LUMIVV_BOTH: dir = LV_DIR_HOR | LV_DIR_VER; break;
    default: break;
    }
    if (!dir) return;                       /* "none", and anything unknown */

    /* CLICKABLE: LVGL scrolls only a pressed object's ancestors, so a press on plain content scrolled nothing. */
    lv_obj_add_flag(o, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_scroll_dir(o, dir);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLL_MOMENTUM |
                          LV_OBJ_FLAG_SCROLL_ELASTIC |
                          LV_OBJ_FLAG_SCROLL_CHAIN);

    int32_t bar = mm_milli_px(1500), clear = mm_milli_px(1000);
    lv_obj_set_scrollbar_mode(o, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_style_bg_color(o, lumilang_token("muted"), LV_PART_SCROLLBAR);
    /* @req UI-96. A 1-bit panel has no 70 %: there the bar is solid. */
    lv_obj_set_style_bg_opa(o, lumilang_theme_inks_only() ? LV_OPA_COVER : LV_OPA_70,
                            LV_PART_SCROLLBAR);
    lv_obj_set_style_radius(o, LV_RADIUS_CIRCLE, LV_PART_SCROLLBAR);
    if (dir & LV_DIR_VER) {
        lv_obj_set_style_width(o, bar, LV_PART_SCROLLBAR);
        lv_obj_set_style_pad_right(o,
            lv_obj_get_style_pad_right(o, LV_PART_MAIN) + bar + clear,
            LV_PART_MAIN);
    }
    if (dir & LV_DIR_HOR) {
        lv_obj_set_style_height(o, bar, LV_PART_SCROLLBAR);
        lv_obj_set_style_pad_bottom(o,
            lv_obj_get_style_pad_bottom(o, LV_PART_MAIN) + bar + clear,
            LV_PART_MAIN);
    }

    /* The set of rest positions becomes the set of children: finite, stated,
     * screenshot-able. START not CENTER, because a page starts at the top. */
    lumiv_t snap = P(c, node, LUMIK_SCROLL_SNAP);
    if (lumiv_is_str(snap) && lumiv_vocab(snap) == LUMIVV_CHILD) {
        if (dir & LV_DIR_VER) lv_obj_set_scroll_snap_y(o, LV_SCROLL_SNAP_START);
        if (dir & LV_DIR_HOR) lv_obj_set_scroll_snap_x(o, LV_SCROLL_SNAP_START);
        lv_obj_add_flag(o, LV_OBJ_FLAG_SCROLL_ONE);
        lv_obj_add_event_cb(o, snap_drag_event, LV_EVENT_SCROLL_BEGIN, NULL);
        lv_obj_add_event_cb(o, snap_drag_event, LV_EVENT_SCROLL_END, NULL);
    }

    apply_scroll_threshold();
}


