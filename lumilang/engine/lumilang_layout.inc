#pragma once
/* Lengths and millimetres, grid tracks and cells, and the
 * scroll limit.
 *
 * A PART OF panel/main/lumilang.c, #included by it and never compiled on its own:
 * every symbol here is `static` and stays that way. `#pragma once` and the
 * guard below are what say so - a part reached any other way is a link-time
 * pile of duplicate symbols, and this turns that into one error here. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* ------------------------------------------------------------- sizing ----- */

/* See lumilang.h: a shape cannot be derived from a resolution. */
static char s_shape[8] = "rect";

void lumilang_set_shape(const char *shape)
{
    if (shape && (!strcmp(shape, "rect") || !strcmp(shape, "round"))) {
        snprintf(s_shape, sizeof(s_shape), "%s", shape);
    }
}

const char *lumilang_shape(void)
{
    return s_shape;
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

/* Rounded UP past a slack, so a stated floor is never under it. THE HAZARD IS
 * THE SECOND COPY: uicheck.py's Panel.px rounds the same way, so both can be
 * wrong in the same direction and agree. @req UI-7 */
static int32_t mm_to_px(double mm)
{
    double px = mm * s_dpi / 25.4;
    int32_t down = (int32_t) px;
    return (px - down <= 0.05) ? down : down + 1;
}

/* LUMIVV_MM means the span already matched the schema's regex, so this reads
 * digits, cannot fail, and needs no strtod() on a span with no NUL. */
static double mm_of(lumiv_t v)
{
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
static int32_t size_of(lumiv_t v, int32_t dflt)
{
    if (lumiv_type(v) == LUMIN_INT) return luminode_int(v.d, v.h);   /* px */
    if (lumiv_is_str(v)) {
        switch (lumiv_vocab(v)) {
        case LUMIVV_FILL: return lv_pct(100);
        case LUMIVV_HUG:  return LV_SIZE_CONTENT;
        case LUMIVV_PCT: {
            unsigned len = 0;
            const char *p = lumiv_span(v, &len);
            int n = 0;
            for (unsigned i = 0; i < len && p[i] >= '0' && p[i] <= '9'; i++)
                n = n * 10 + (p[i] - '0');
            return lv_pct(n);
        }
        case LUMIVV_MM:   return mm_to_px(mm_of(v));
        default: break;
        }
    }
    return dflt;
}

/* A LENGTH: pixels or millimetres. Every caller whose destination is a raw
 * int32_t takes this one, never size_of(). @req UI-7 */
static int32_t length_of(ctx_t *c, lumiv_t v, int key, const char *what,
                         int32_t dflt)
{
    if (lumiv_type(v) == LUMIN_INT) return luminode_int(v.d, v.h);   /* px */
    if (lumiv_is_str(v)) {
        if (lumiv_vocab(v) == LUMIVV_MM) return mm_to_px(mm_of(v));
        unsigned len = 0;
        const char *p = lumiv_span(v, &len);
        /* Named, because the alternative is issue #65's silent inset. */
        ESP_LOGW(TAG, "'%s' on a %s is a length - device pixels or \"Nmm\" - "
                      "and '%.*s' is neither; %d used instead",
                 lumilang_key_name(key) ? lumilang_key_name(key) : "?",
                 what, (int) len, p, (int) dflt);
        if (c && c->rep) c->rep->ignored_props++;
        return dflt;
    }
    if (lumiv_ok(v)) {
        ESP_LOGW(TAG, "'%s' on a %s is not a length; %d used instead",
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
    case LUMIVV_BETWEEN: return LV_FLEX_ALIGN_SPACE_BETWEEN;
    default:          return LV_FLEX_ALIGN_START;
    }
}

/* FLOW_CENTER is an arc's: its children are centred ON it rather than
 * flowed, which is what makes three concentric rings one dial. @req UI-26 */
typedef enum { FLOW_NONE, FLOW_ROW, FLOW_COL, FLOW_GRID,
               FLOW_CENTER } flow_t;

/* Up here because grid_row_count() has to count the cells an `each` will fill
 * exactly as build_children() will fill them. */
#define LUMILANG_EACH_DEFAULT_MAX 16

/* ----------------------------------------------------------------- grid --- */

/* `cols`: the document states the column count, instead of it being whatever
 * `usable width / child width` comes to on this panel. @req UI-16
 *
 * LVGL'S GRID TAKES ITS TRACK DESCRIPTORS BY POINTER and does not copy them -
 * lv_grid.c dereferences them on every layout pass for as long as the object
 * lives, so a stack descriptor is a use-after-free surfacing as layout
 * corruption somewhere unrelated. Every track array handed out here is a slice
 * of a `static const` table below; entry n starts at (n-1)(n+2)/2. */

/* The widest and deepest grid that can still hold a touch target on any panel
 * (TOUCH.md rule 1, section 13). lumilangcheck.js carries the same two numbers.
 * @req UI-1 @req UI-7 */
#define LUMILANG_GRID_MAX_COLS 12
#define LUMILANG_GRID_MAX_ROWS 16

#define GT1  LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST
#define GT2  LV_GRID_FR(1), GT1
#define GT3  LV_GRID_FR(1), GT2
#define GT4  LV_GRID_FR(1), GT3
#define GT5  LV_GRID_FR(1), GT4
#define GT6  LV_GRID_FR(1), GT5
#define GT7  LV_GRID_FR(1), GT6
#define GT8  LV_GRID_FR(1), GT7
#define GT9  LV_GRID_FR(1), GT8
#define GT10 LV_GRID_FR(1), GT9
#define GT11 LV_GRID_FR(1), GT10
#define GT12 LV_GRID_FR(1), GT11
#define GT13 LV_GRID_FR(1), GT12
#define GT14 LV_GRID_FR(1), GT13
#define GT15 LV_GRID_FR(1), GT14
#define GT16 LV_GRID_FR(1), GT15

#define GC1  LV_GRID_CONTENT, LV_GRID_TEMPLATE_LAST
#define GC2  LV_GRID_CONTENT, GC1
#define GC3  LV_GRID_CONTENT, GC2
#define GC4  LV_GRID_CONTENT, GC3
#define GC5  LV_GRID_CONTENT, GC4
#define GC6  LV_GRID_CONTENT, GC5
#define GC7  LV_GRID_CONTENT, GC6
#define GC8  LV_GRID_CONTENT, GC7
#define GC9  LV_GRID_CONTENT, GC8
#define GC10 LV_GRID_CONTENT, GC9
#define GC11 LV_GRID_CONTENT, GC10
#define GC12 LV_GRID_CONTENT, GC11
#define GC13 LV_GRID_CONTENT, GC12
#define GC14 LV_GRID_CONTENT, GC13
#define GC15 LV_GRID_CONTENT, GC14
#define GC16 LV_GRID_CONTENT, GC15

static const int32_t GRID_FR[] = {
    GT1, GT2, GT3, GT4, GT5, GT6, GT7, GT8,
    GT9, GT10, GT11, GT12, GT13, GT14, GT15, GT16,
};
static const int32_t GRID_CONTENT_TRACKS[] = {
    GC1, GC2, GC3, GC4, GC5, GC6, GC7, GC8,
    GC9, GC10, GC11, GC12, GC13, GC14, GC15, GC16,
};
#define GRID_TRACK(tbl, n) (&(tbl)[((n) - 1) * ((n) + 2) / 2])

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

/* Counted the same way build() will place them - hidden children take no cell,
 * an `each` counts once per item - or the last row lands in a track that is
 * not there. */
static int grid_row_count(ctx_t *c, lumiv_t node, int cols)
{
    lumiv_t kids = lumiv_get(node, LUMIK_CHILDREN);
    lumiv_t each = lumiv_get(node, LUMIK_EACH);
    int row = 0, col = 0, ar, ac;

    if (lumiv_is_obj(each)) {
        lumiv_t tmpl = lumiv_is_arr(kids) ? lumiv_at(kids, 0) : lumiv_none();
        if (!lumiv_ok(tmpl)) return 1;
        lumiv_t arr = bound(c, each);
        lumiv_t mx = lumiv_get(each, LUMIK_MAX);
        int max = lumiv_is_num(mx) ? lumiv_int(mx, LUMILANG_EACH_DEFAULT_MAX)
                                : LUMILANG_EACH_DEFAULT_MAX;
        int n = lumiv_is_arr(arr) ? (int) lumiv_len(arr) : 0;
        if (n > max) n = max;
        int span = grid_span_of(c, tmpl, cols);
        for (int i = 0; i < n; i++) grid_place(&row, &col, span, cols, &ar, &ac);
    } else {
        LUMIV_FOREACH(k, kids) {
            lumiv_t hid = P(c, k, LUMIK_HIDDEN);
            if (lumiv_ok(hid) && (lumiv_is_true(hid) || truthy(c, hid))) continue;
            grid_place(&row, &col, grid_span_of(c, k, cols), cols, &ar, &ac);
        }
    }
    int rows = col ? row + 1 : row;
    return rows < 1 ? 1 : rows;
}

/* Decided by `h`. A SCROLLING grid takes content rows whatever `h` says: its
 * height is its VIEWPORT, so equal rows would fit exactly and leave nothing to
 * scroll to. A grid never grows a row to rescue content too tall for it. */
static const int32_t *grid_rows_dsc(ctx_t *c, lumiv_t node, flow_t pflow, int rows)
{
    lumiv_t sc = P(c, node, LUMIK_SCROLL);
    if (lumiv_is_str(sc) && lumiv_vocab(sc) != LUMIVV_NONE)
        return GRID_TRACK(GRID_CONTENT_TRACKS, rows);

    lumiv_t h = P(c, node, LUMIK_H);
    bool hug;
    if (lumiv_is_num(h)) hug = false;
    else if (lumiv_is_str(h)) hug = lumiv_vocab(h) == LUMIVV_HUG;
    else hug = !(pflow == FLOW_ROW || pflow == FLOW_GRID);
    return GRID_TRACK(hug ? GRID_CONTENT_TRACKS : GRID_FR, rows);
}

/* `between` has nothing left to distribute in a grid - the columns are already
 * even - so it is reported rather than quietly read as something else. */
static lv_grid_align_t grid_align_of(ctx_t *c, lumiv_t v)
{
    switch (lumiv_is_str(v) ? lumiv_vocab(v) : (int) LUMIVV_FREE) {
    case LUMIVV_START: return LV_GRID_ALIGN_START;
    case LUMIVV_END:   return LV_GRID_ALIGN_END;
    case LUMIVV_BETWEEN:
        ESP_LOGW(TAG, "'between' on a grid: its columns are already even");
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
    int32_t px = mm_to_px(SCROLL_LIMIT_MM);
    if (px < 1)   px = 1;
    if (px > 255) px = 255;                 /* LVGL keeps it in a uint8_t */
    lv_indev_t *indev = NULL;
    while ((indev = lv_indev_get_next(indev)) != NULL) {
        if (lv_indev_get_type(indev) == LV_INDEV_TYPE_POINTER) {
            lv_indev_set_scroll_limit(indev, (uint8_t) px);
        }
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
    case LUMIVV_XY: dir = LV_DIR_HOR | LV_DIR_VER; break;
    default: break;
    }
    if (!dir) return;                       /* "none", and anything unknown */

    lv_obj_add_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(o, dir);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLL_MOMENTUM |
                          LV_OBJ_FLAG_SCROLL_ELASTIC |
                          LV_OBJ_FLAG_SCROLL_CHAIN);

    int32_t bar = mm_to_px(1.5), clear = mm_to_px(1.0);
    lv_obj_set_scrollbar_mode(o, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_style_bg_color(o, lumilang_token("muted"), LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(o, LV_OPA_70, LV_PART_SCROLLBAR);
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
    lumiv_t snap = P(c, node, LUMIK_SNAP);
    if (lumiv_is_str(snap) && lumiv_vocab(snap) == LUMIVV_CHILD) {
        if (dir & LV_DIR_VER) lv_obj_set_scroll_snap_y(o, LV_SCROLL_SNAP_START);
        if (dir & LV_DIR_HOR) lv_obj_set_scroll_snap_x(o, LV_SCROLL_SNAP_START);
        lv_obj_add_flag(o, LV_OBJ_FLAG_SCROLL_ONE);
    }

    apply_scroll_threshold();
}

static int32_t size_of(lumiv_t v, int32_t dflt);

