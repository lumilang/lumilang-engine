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

/* See lumilang.h: a stated default rather than a silent one. Two, because a
 * pixel need not be square. @req HW-95 */
static double s_dpi_x = 150, s_dpi_y = 150, s_dpi_mean = 150;
static float s_pixel_aspect = 1.0f;   /* a pixel's height over its width, 1.0f exactly when square */

/* The axis a length measures; one with none (a stroke, a radius) takes the mean. @req HW-95 */
typedef enum { LENGTH_X, LENGTH_Y, LENGTH_MEAN } length_axis_t;

void lumilang_set_dpi_axes(double dpi_x, double dpi_y)
{
    /* Outside this range is a measurement gone wrong, not an unusual panel;
     * refusing keeps one bad board file from shrinking every target. */
    if (dpi_x >= 60 && dpi_x <= 700 && dpi_y >= 60 && dpi_y <= 700) {
        s_dpi_x = dpi_x;
        s_dpi_y = dpi_y;
        s_dpi_mean = (dpi_x + dpi_y) / 2;
        s_pixel_aspect = (float) (dpi_x / dpi_y);
    }
}

void lumilang_set_dpi(int dpi)
{
    lumilang_set_dpi_axes(dpi, dpi);
}

int lumilang_dpi(void)
{
    return (int) lround(s_dpi_y);
}

double lumilang_dpi_x(void)
{
    return s_dpi_x;
}

double lumilang_dpi_y(void)
{
    return s_dpi_y;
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

/* Rounded UP past a slack, so a stated floor is never under it. THE HAZARD IS
 * THE SECOND COPY: uicheck.py's Panel.px rounds the same way, so both can be
 * wrong in the same direction and agree. @req UI-7 */
static int32_t mm_to_px(double mm, length_axis_t axis)
{
    double dpi = axis == LENGTH_X ? s_dpi_x : axis == LENGTH_Y ? s_dpi_y : s_dpi_mean;
    double px = size_in_range(mm * dpi / 25.4, 0);
    int32_t down = (int32_t) px;
    return LUMILANG_PX((px - down <= 0.05) ? down : down + 1);   /* d x the rounded, so d=2 is exactly 2x */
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

/* LUMIVV_MM means the span already matched the schema's regex, so this reads
 * digits, cannot fail, and needs no strtod() on a span with no NUL. Held in
 * the node it is thousandths; whole + frac / 1000.0 is the same double the
 * digit walk gives, since both round the one exact quotient. */
static double mm_of(lumiv_t v)
{
    if (luminode_is_value(v.d, v.h)) {
        uint32_t m = (uint32_t) luminode_int(v.d, v.h);
        return (double) (m / 1000u) + (double) (m % 1000u) / 1000.0;
    }
    unsigned len = 0, i = 0;
    const char *p = lumiv_span(v, &len);
    double whole = 0, frac = 0, scale = 1;
    if (!p) return 0;
    for (; i < len && p[i] >= '0' && p[i] <= '9'; i++)
        whole = whole * 10 + (p[i] - '0');
    if (i < len && p[i] == '.') {
        for (i++; i < len && p[i] >= '0' && p[i] <= '9'; i++) {
            frac = frac * 10 + (p[i] - '0');
            scale *= 10;
        }
    }
    return whole + frac / scale;
}

/* An LVGL *coordinate*, not a pixel count: LVGL decodes those bits for w/h,
 * x/y, translate, min/max and pivot AND NOWHERE ELSE, so every other caller
 * takes length_of(). Issue #65. @req UI-7 */
static int32_t size_of(lumiv_t v, int32_t fallback, length_axis_t axis)
{
    if (lumiv_type(v) == LUMIN_INT) return LUMILANG_PX((int32_t) size_in_range(luminode_int(v.d, v.h), 0));   /* px */
    if (lumiv_is_str(v)) {
        switch (lumiv_vocab(v)) {
        case LUMIVV_FILL: return lv_pct(100);
        case LUMIVV_HUG:  return LV_SIZE_CONTENT;
        case LUMIVV_PCT:  return lv_pct(luminode_int(v.d, v.h));
        case LUMIVV_MM:   return mm_to_px(mm_of(v), axis);
        default: break;
        }
    }
    return fallback;
}

/* A LENGTH: pixels or millimetres. Every caller whose destination is a raw
 * int32_t takes this one, never size_of(). @req UI-7 */
static int32_t length_of(ctx_t *c, lumiv_t v, int key, const char *what,
                         int32_t fallback, length_axis_t axis)
{
    if (lumiv_type(v) == LUMIN_INT) return LUMILANG_PX((int32_t) size_in_range(luminode_int(v.d, v.h), -LUMILANG_SIZE_MAX));   /* px */
    if (lumiv_is_str(v)) {
        if (lumiv_vocab(v) == LUMIVV_MM) return mm_to_px(mm_of(v), axis);
        unsigned len = 0;
        const char *p = lumiv_span(v, &len);
        /* Named, because the alternative is issue #65's silent inset. */
        LUMILOG(W, 44, "'%s' on a %s is a length - device pixels or \"Nmm\" - "
                      "and '%.*s' is neither; %d used instead",
                 lumilang_key_name(key) ? lumilang_key_name(key) : "?",
                 what, (int) len, p, (int) fallback);
        if (c && c->rep) c->rep->ignored_props++;
        return fallback;
    }
    if (lumiv_ok(v)) {
        LUMILOG(W, 45, "'%s' on a %s is not a length; %d used instead",
                 lumilang_key_name(key) ? lumilang_key_name(key) : "?", what,
                 (int) fallback);
        if (c && c->rep) c->rep->ignored_props++;
    }
    return fallback;
}

/* A length on both axes, `fallback_millimetres` where it is absent or bad, a bad one reported once. @req HW-95 */
/* @cost O(1) per call; bounded: one length_of() and two mm_to_px() */
static void length_axes(ctx_t *c, lumiv_t v, int key, const char *what, double fallback_millimetres, int32_t *x, int32_t *y)
{
    *x = length_of(c, v, key, what, mm_to_px(fallback_millimetres, LENGTH_X), LENGTH_X);
    *y = lumiv_is_str(v) && lumiv_vocab(v) == LUMIVV_MM ? mm_to_px(mm_of(v), LENGTH_Y)
       : lumiv_type(v) == LUMIN_INT ? *x : mm_to_px(fallback_millimetres, LENGTH_Y);
}

static void pad_axes(lv_obj_t *widget, int32_t x, int32_t y)
{
    lv_obj_set_style_pad_hor(widget, x, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(widget, y, LV_PART_MAIN);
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

/* Up here because grid_row_count() has to count the cells an `each` will fill
 * exactly as build_children() will fill them. */
#define LUMILANG_EACH_DEFAULT_MAX 16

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
 * take no cell, an `each` counts once per item - or the last row lands in a
 * track that is not there. @req UI-16 */
static int grid_row_count(ctx_t *c, lumiv_t node, int cols)
{
    lumiv_t kids = lumiv_get(node, LUMIK_CHILDREN);
    lumiv_t each = lumiv_get(node, LUMIK_EACH);
    int row = 0, col = 0, ar, ac;

    if (lumiv_is_obj(each)) {
        lumiv_t tmpl = lumiv_is_arr(kids) ? lumiv_at(kids, 0) : lumiv_none();
        if (!lumiv_ok(tmpl)) return 1;
        lumiv_t arr = bound(c, each);
        lumiv_t mx = lumiv_get(each, LUMIK_LIMIT);
        int max = lumiv_is_num(mx) ? lumiv_int(mx, LUMILANG_EACH_DEFAULT_MAX)
                                : LUMILANG_EACH_DEFAULT_MAX;
        int n = lumiv_is_arr(arr) ? (int) lumiv_len(arr) : 0;
        if (n > max) n = max;
        int span = grid_span_of(c, tmpl, cols);
        for (int i = 0; i < n; i++) grid_place(&row, &col, span, cols, &ar, &ac);
    } else {
        LUMIV_FOREACH(k, kids) {
            lumiv_t hid = P(c, k, LUMIK_HIDDEN);
            if ((lumiv_ok(hid) && (lumiv_is_true(hid) || truthy(c, hid))) || line_is_route(c, k)) continue;
            grid_place(&row, &col, grid_span_of(c, k, cols), cols, &ar, &ac);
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
#define SCROLL_LIMIT_MM 2.0

static void apply_scroll_threshold(void)
{
    int32_t px = mm_to_px(SCROLL_LIMIT_MM, LENGTH_MEAN);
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

    lv_obj_set_scrollbar_mode(o, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_style_bg_color(o, lumilang_token("muted"), LV_PART_SCROLLBAR);
    /* @req UI-96. A 1-bit panel has no 70 %: there the bar is solid. */
    lv_obj_set_style_bg_opa(o, lumilang_theme_inks_only() ? LV_OPA_COVER : LV_OPA_70,
                            LV_PART_SCROLLBAR);
    lv_obj_set_style_radius(o, LV_RADIUS_CIRCLE, LV_PART_SCROLLBAR);
    if (dir & LV_DIR_VER) {
        int32_t bar = mm_to_px(1.5, LENGTH_X);
        lv_obj_set_style_width(o, bar, LV_PART_SCROLLBAR);
        lv_obj_set_style_pad_right(o,
            lv_obj_get_style_pad_right(o, LV_PART_MAIN) + bar + mm_to_px(1.0, LENGTH_X),
            LV_PART_MAIN);
    }
    if (dir & LV_DIR_HOR) {
        int32_t bar = mm_to_px(1.5, LENGTH_Y);
        lv_obj_set_style_height(o, bar, LV_PART_SCROLLBAR);
        lv_obj_set_style_pad_bottom(o,
            lv_obj_get_style_pad_bottom(o, LV_PART_MAIN) + bar + mm_to_px(1.0, LENGTH_Y),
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


