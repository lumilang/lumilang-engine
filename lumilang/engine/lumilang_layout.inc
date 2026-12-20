#pragma once
/* Lengths, bound ranges, grid tracks and cells, and the scroll limit. A part
 * of lumilang.c. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* The limit on a whole number a document or its state states as a bound value's end, past which the arithmetic over it
 * overflows int32 (wrap_into_range() adds two spans of its range). @req SEC-22 @req UI-30 */
#define LUMILANG_BOUND_MAX 536870911

/* `number` held to [low, high], counted in sizes_clamped when it had to be. */
static int32_t held_between(int32_t number, int32_t low, int32_t high)
{
    if (number >= low && number <= high) return number;
    s_guard.sizes_clamped++;
    return number < low ? low : high;
}

/* `value` as a whole number held to 0..high. */
static int32_t held_count(lumiv_t value, int32_t fallback, int32_t high)
{
    return held_between(lumiv_int(value, fallback), 0, high);
}

/* A bound value and its range are whole steps of 2^-shift of the unit, the finest under 2^BOUND_STEPS_BITS steps for the span
 * (lv_anim multiplies a step span by 1024 in int32) and under 2^29 for an end, at most Q16. @req UI-30 @req SEC-22 */
#define BOUND_STEPS_BITS 18
#define BOUND_END_STEPS ((1 << 29) - 1)   /* an end in steps, under which wrap_into_range() adds two spans in int32 */
#define BOUND_SHIFT_MAX 16

/* A bound value's range on its grid: `shift`, and the ends in steps. */
typedef struct {
    int32_t min, max;
    uint8_t shift;
} bound_range_t;

/* `steps` held to [low, high], counted when it had to be. */
static inline __attribute__((always_inline)) int32_t bound_hold(int32_t steps, int32_t low, int32_t high)   /* hazard: out of line it costs each patch a call */
{
    if (steps >= low && steps <= high) return steps;
    s_guard.sizes_clamped++;
    return steps < low ? low : high;
}

/* The bits in the whole part of |x|, read off its exponent: a reach under 2^b units is under 2^(b + s) steps at shift s. */
static unsigned bound_bits(double x)
{
    uint64_t bits;
    memcpy(&bits, &x, sizeof bits);
    int exponent = (int) (bits >> 52 & 0x7FFu) - 1023;
    return exponent < 0 ? 0 : (unsigned) (exponent > 61 ? 61 : exponent) + 1;
}

/* The range between two ends of a document (a number each; one that is none reads as its default, counted), held to
 * +-BOUND_END_STEPS (counted when it had to be). */
/* @cost O(len) per call; len <= 64, a number's text */
static bound_range_t bound_range_between(lumiv_t low_end, lumiv_t high_end)
{
    double ends[2] = { 0, 100 };
    for (int side = 0; side < 2; side++) {
        lumiv_t given = side ? high_end : low_end;
        if (!lumiv_ok(given)) continue;
        if (lumiv_is_num(given)) ends[side] = lumiv_dbl(given);
        else {
            unsigned counted = ++s_guard.sizes_clamped;
            if (!(counted & (counted - 1))) LUMILOG(W, 175, "a bound value's %s is not a number: %d used", side ? "max" : "min", side ? 100 : 0);   /* logged at the 1st, 2nd, 4th */
        }
    }
    double span = ends[1] - ends[0];
    int shift = LV_MIN((int) BOUND_STEPS_BITS - (int) bound_bits(span), 29 - (int) LV_MAX(bound_bits(ends[0]), bound_bits(ends[1])));
    shift = shift < 0 ? 0 : shift > BOUND_SHIFT_MAX ? BOUND_SHIFT_MAX : shift;
    return (bound_range_t) { bound_hold(double_steps(ends[0], shift), -BOUND_END_STEPS, BOUND_END_STEPS),
                             bound_hold(double_steps(ends[1], shift), -BOUND_END_STEPS, BOUND_END_STEPS), (uint8_t) shift };
}

/* A bound value's range, 0..100 where it states none. Read at a build and at each patch. */
/* @cost O(len) per call; as bound_range_between */
static bound_range_t bound_range_of(lumiv_t value)
{
    bool object = lumiv_is_obj(value);
    return bound_range_between(object ? lumiv_get(value, LUMIK_MIN) : lumiv_none(), object ? lumiv_get(value, LUMIK_MAX) : lumiv_none());
}

/* What `value` names or works out, on `range`'s grid, held to +-BOUND_END_STEPS (counted), else `fallback` steps. @req FMT-29 */
/* @cost O(names + program + len) per read; as bound, value_number and bound_range_between */
static int32_t bound_value_reading(const ctx_t *context, lumiv_t value, bound_range_t range, int32_t fallback)
{
    lumiv_t node = bound(context, value);
    double number;
    if (node.d == value.d && lumiv_is_expr_binding(node)) {   /* a state's node is never read as a program */
        float worked = 0.0f;
        if (!value_number(context, node, repeat_i_of(context), repeat_total_of(context), &worked, NULL)) return fallback;
        number = number_to_double(worked);
    } else {
        if (!read_as_number(node)) return fallback;
        number = lumiv_dbl(node);
    }
    return bound_hold(double_steps(number, range.shift), -BOUND_END_STEPS, BOUND_END_STEPS);
}

/* A range of whole numbers at least two wide (its ends stand on whole units): over any other range an arc or slider reports whole numbers, which is counted and logged. */
static bool bound_is_whole(bound_range_t range)
{
    int32_t unit = 1 << range.shift;
    return !((range.min | range.max) & (unit - 1)) && (range.max > range.min ? range.max - range.min : range.min - range.max) >= 2 * unit;
}

/* A reading rounded to a whole unit, as a report carries it. */
static int32_t bound_whole(int32_t steps, uint8_t shift) { return (steps + ((1 << shift) >> 1)) >> shift; }

/* An LUMIVV_MM length in px: the parse holds every one in the node, in thousandths (luminode.c millimetre_thousandths()). */
static int32_t mm_length_px(lumiv_t v)
{
    return luminode_is_value(v.d, v.h) ? mm_milli_px((uint32_t) luminode_int(v.d, v.h)) : 0;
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
        case LUMIVV_PCT:  return lv_pct(luminode_int(v.d, v.h) / 100);   /* hundredths; only a whole one comes here (resolve_size()) */
        case LUMIVV_MM:   return mm_length_px(v);
        default: break;
        }
    }
    return dflt;
}

/* A LENGTH: pixels or millimetres. Every caller whose destination is a raw
 * int32_t takes this one, never size_of(). @req UI-7 */
/* @cost O(program) per call; a length may be a value string, one program of <= 64 instructions */
static int32_t length_of(ctx_t *c, lumiv_t v, int key, const char *what,
                         int32_t dflt)
{
    if (lumiv_type(v) == LUMIN_INT) return LUMILANG_PX(size_in_range_int(luminode_int(v.d, v.h), -LUMILANG_SIZE_MAX));   /* px */
    float number = 0.0f;
    bool reads = false;   /* no patch reads a length again: a value string that reads the state or the clock is named below */
    if (c && lumiv_is_expr_binding(v) && value_number(c, v, 0, 0, &number, &reads) && !reads)   /* px, an mm read as px */
        return LUMILANG_PX(size_in_range_int(number_scaled(number, 1, 0), -LUMILANG_SIZE_MAX));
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

/* Where a child sits along or across its track, or in its grid cell: a record's justify and align. */
typedef enum { ALIGN_START, ALIGN_END, ALIGN_CENTER, ALIGN_STRETCH, ALIGN_SPACE_BETWEEN } align_t;

static align_t flex_align(lumiv_t value, align_t fallback)
{
    if (!lumiv_is_str(value)) return fallback;
    switch (lumiv_vocab(value)) {
    case LUMIVV_CENTER:  return ALIGN_CENTER;
    case LUMIVV_END:     return ALIGN_END;
    case LUMIVV_SPACE_BETWEEN: return ALIGN_SPACE_BETWEEN;
    default:          return ALIGN_START;
    }
}

/* FLOW_CENTER is an arc's: its children are centred ON it rather than
 * flowed, which is what makes three concentric rings one dial. @req UI-26 */
typedef enum { FLOW_NONE, FLOW_ROW, FLOW_COL, FLOW_GRID,
               FLOW_CENTER, FLOW_SHAPES } flow_t;

/* ----------------------------------------------------------------- grid --- */

/* `columns`: the document states the column count, instead of it being whatever
 * `usable width / child width` comes to on this panel. @req UI-16 */

/* The widest and deepest grid that can still hold a touch target on any panel
 * (TOUCH.md rule 1, section 13). lumilangcheck.js carries the same two numbers.
 * @req UI-1 @req UI-7 */
#define LUMILANG_GRID_MAX_COLS 12
#define LUMILANG_GRID_MAX_ROWS 16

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

/* In build_line_shape()'s precedence: points win over `route`. @req UI-37 */
static bool line_is_route(ctx_t *c, lumiv_t node)
{
    if (!LUMILANG_ROUTES) return false;   /* the part is left out: build_line_route() refuses the line */
    return lumiv_ok(P(c, node, LUMIK_ROUTE)) && lumiv_vocab(P(c, node, LUMIK_TYPE)) == LUMIVV_LINE
        && !lumiv_ok(P(c, node, LUMIK_POINTS));
}

/* Each instance's children take cells, as build_repeat() places them. */
/* @cost O(count x kids) per repeat; count <= 255, kids = the repeat's children */
static void grid_place_repeat(ctx_t *context, lumiv_t repeat, int columns, int *row, int *column)
{
    int placed_row, placed_col;
    for (int instance = repeat_count(repeat); instance > 0; instance--)
        LUMIV_FOREACH(part, lumiv_get(repeat, LUMIK_CHILDREN)) grid_place(row, column, grid_span_of(context, part, columns), columns, &placed_row, &placed_col);
}

/* Counted the same way build() will place them - hidden children and a route
 * take no cell, an `each` counts once per item, at most `each_room` - or the last row lands in a
 * track that is not there. @req UI-16 */
/* @cost O(children x (texts + instr)) per grid; children = the node's, or its `each` items <= each_room; truthy() of each child's `hidden`, as truthy; bounded: a repeat places count x its children, count <= 255 */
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
            if (lumiv_vocab(lumiv_get(k, LUMIK_TYPE)) == LUMIVV_REPEAT) {
                grid_place_repeat(context, k, columns, &row, &col);
                continue;
            }
            lumiv_t hid = P(context, k, LUMIK_HIDDEN);
            if ((lumiv_ok(hid) && (lumiv_is_true(hid) || truthy(context, hid))) || line_is_route(context, k)) continue;
            grid_place(&row, &col, grid_span_of(context, k, columns), columns, &ar, &ac);
        }
    }
    int rows = col ? row + 1 : row;
    return rows < 1 ? 1 : rows;
}

/* Whether a grid's rows are as high as their content, else equal shares of its height; decided by `height`. A SCROLLING
 * grid takes content rows whatever `height` says: its height is its VIEWPORT, so equal rows would fit exactly and leave
 * nothing to scroll to. A grid never grows a row to rescue content too tall for it. */
static bool grid_rows_content(ctx_t *context, lumiv_t node, flow_t parent_flow)
{
    lumiv_t scroll = P(context, node, LUMIK_SCROLL);
    if (lumiv_is_str(scroll) && lumiv_vocab(scroll) != LUMIVV_NONE) return true;
    lumiv_t height = P(context, node, LUMIK_HEIGHT);
    if (lumiv_is_num(height)) return false;
    if (lumiv_is_str(height)) return lumiv_vocab(height) == LUMIVV_HUG;
    return !(parent_flow == FLOW_ROW || parent_flow == FLOW_GRID);
}

/* `space-between` has nothing left to distribute in a grid - the columns are already
 * even - so it is reported rather than quietly read as something else. */
static align_t grid_align_of(ctx_t *context, lumiv_t value)
{
    switch (lumiv_is_str(value) ? lumiv_vocab(value) : (int) LUMIVV_FREE) {
    case LUMIVV_START: return ALIGN_START;
    case LUMIVV_END:   return ALIGN_END;
    case LUMIVV_SPACE_BETWEEN:
        LUMILOG(W, 46, "'space-between' on a grid: its columns are already even");
        context->rep->ignored_props++;
        break;
    default: break;
    }
    return ALIGN_CENTER;
}

/* A stretch takes the cell's size whatever the item states, so only an item that states no size, or `fill`, stretches. */
static align_t grid_cell_align(lumiv_t size, align_t stated)
{
    if (!lumiv_ok(size) || (lumiv_is_str(size) && lumiv_vocab(size) == LUMIVV_FILL)) return ALIGN_STRETCH;
    return stated;
}

/* ---------------------------------------------------------- scrolling ----- */

/* LVGL decides a drag at a fixed count of DEVICE PIXELS, under a still
 * finger's tremor on the densest panel - so a wobble becomes a scroll, the
 * click is suppressed and the button reads as dead. IT DOES NOT ALSO CLEAR THE
 * EDGE GESTURE and cannot, being well under GEST_CLAIM_MM: the strip belongs to
 * ONE recogniser, gest_scroll_allowed(). @req UI-5 */
#define SCROLL_LIMIT_MILLI 2000   /* thousandths of a millimetre */

