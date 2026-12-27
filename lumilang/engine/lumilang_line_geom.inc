#pragma once
/* A `line` node's state and geometry: its points, their expressions, and the
 * box they are laid out in. A part of lumilang.c. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* A `line` is one plain lv_obj whose draw callback strokes every segment. The ceiling on its points; pt[] is
 * sized per node by line_draw_init(), so writers clamp to n_alloc. @req UI-29 @req UI-32 */
#define LUMILANG_LINE_MAX_POINTS 32

/* `points`' expanded-point cap (UI-43): literal entries plus every `repeat.count`. A line's points live in its own block,
 * sized to its count (line_draw_alloc()), so the cap costs a short line nothing. lumilangcheck.js, the schema, SPEC.md and
 * components.py restate it; test_line.py's test_point_cap holds them to this one. */
#define LUMILANG_POINTS_MAX_EXPANDED 256
_Static_assert(LUMILANG_POINTS_MAX_EXPANDED <= UINT16_MAX && LUMILANG_LINE_MAX_POINTS <= LUMILANG_POINTS_MAX_EXPANDED,
               "a line's point counts and indices are uint16_t");

/* One dynamic (`{"expr":...}`) run of point coordinates a line carries -
 * `count` 1 for a plain literal point's own `{"expr":...}`, a `repeat`
 * block's own `count` otherwise: ONE compiled expression, `pt[pt_idx ..
 * pt_idx+count)` all written from it via `line_pt_expr_apply()`, `i`/
 * `total` bound per point at EVAL time rather than compiled once per
 * point - up to 2xN byte-identical compiles become at most 2
 * (requirements/UI-43.md's own RAM point), and across the document one
 * compile per source text, its table's (UI-44). */
typedef struct {
    uint16_t pt_idx;   /* first ld->pt[] entry this run writes */   // namecheck: ok names as before; the line only widens a point count past 255
    uint8_t count;     /* how many consecutive entries from pt_idx: 1 for a plain point-expr, else a repeat block's own count */
    uint8_t coord : 1;   /* 0 = x, 1 = y */
    uint8_t eased : 1;   /* names an eased entry: the only run an eased frame can move */
    lumis_expr_t *compile;   /* its document's compile (lumilang_scope.inc), kept for the table's life: never freed here. @req UI-44 */
    /* Milliseconds, this run's `repeat.period` (0: unset or no `repeat` block), shared by the block's x and y runs:
     * eval-time context, not part of the compile, so two blocks of one formula and different periods share it. @req UI-44 */
    uint32_t period_ms;
} line_pt_expr_t;
_Static_assert(LUMILANG_REPEAT_MAX_COUNT <= UINT8_MAX, "a run's count is a repeat block's, in uint8_t");

typedef struct line_ext_s {
    /* build_line_shape() builds one of route and trend, so their state shares storage. */
    union {
        struct {   /* `route` (UI-37): the two ends as spans into the document's own text, their ports, the shape, and the elements once found. */
            int8_t r_slot;
            uint8_t r_shape, r_port[2], r_len[2];
            const char *r_id[2];
            uint16_t r_anchor[2];         /* 1 + each end's record in the line's tree once found (route_anchor()); 0 not yet */
            int32_t r_gap;
            struct line_draw_s *r_next;   /* the screen's routed lines, by id */
            const char *r_own;            /* the line's own id, as the names arena keeps it */
        };
        struct {   /* `trend` */
            uint8_t trend_count, trend_shift;   /* trend_min and trend_max in steps of 2^-trend_shift: the range is the trend node's, not the binding's */
            int32_t trend_min, trend_max;
        };
    };
    /* `motion: {kind: flow}` @req UI-36 - one infinite lv_anim drives
     * flow_phase_ms around flow_loop_ms; the paint callback places the
     * dots from it, reading the box live. */
    uint8_t flow_count;
    /* The bound value's own position in its range, 0..1000, kept because the
     * paint reads it: the particle count follows the magnitude, and 0 is a
     * resting track with nothing on it. Sits in this struct's existing
     * padding - no RAM. */
    uint16_t flow_mag;
    int32_t flow_min, flow_max;
    uint32_t flow_loop_ms, flow_phase_ms;
    /* The phase the last paint ACTUALLY used, written by line_flow_draw()
     * and read by the animation callback to erase from where the dots are
     * rather than from where they were predicted to be. A dirty-rect scheme
     * that derives the old rect from the previous exec_cb value instead
     * leaves a trail on any frame LVGL did not paint - the one class of
     * defect that only shows on a real panel. @req UI-36 */
    uint32_t flow_painted_ms;
    struct flow_kept *flow_kept;   /* the line as last measured (lumilang_flow.inc); NULL for none */
} line_ext_t;

static const line_ext_t line_ext_none;

typedef struct line_draw_s {
    uint16_t n;   // namecheck: ok names as before; the line only widens a point count past 255
    /* The real capacity of `pt[]` below, in elements - set once by
     * line_draw_init() and never changed, so every writer has one place to
     * clamp against regardless of which kind (`points`/`route`/`trend`) this node turned out to be. @req UI-32 */
    uint16_t n_alloc;   // namecheck: ok names as before; the line only widens a point count past 255
    lv_color_t color;
    /* A polygon closes pt[n-1] to pt[0] and fills. @req UI-50 */
    bool closed;
    int32_t width;
    lv_color_t fill_color;
    /* Strokes: always a line, a polygon once a class states an outline; and
     * line_src() exists: the shape has `points`. @req UI-50 */
    bool stroke, projects;
    /* `route` (UI-37): which of its two ends have been found. `routed` and `trend_val` below say which union arm is live. */
    bool routed;
    /* `motion: {kind: flow}` @req UI-36: running, its state in `x` */
    bool flow_active;
    /* `rotate` stated, and whether some point is {radius, angle}: line_point_polar() says which. @req UI-50 */
    bool turns, polar;
    uint8_t tree;      /* the number of the tree whose record hosts it (tree_numbered()); 0: none, a scene's flow line */
    uint16_t record;   /* the record that hosts it, in `tree`; both in padding */
    /* `trend` (UI-38): RAW READINGS, never pixels, oldest first. The ring
     * is allocated only for a line that has one. */
    int32_t *trend_val;
    /* route, trend and flow state: `x` is the zero block shared by every line that has none (reads
     * see zeros, as a calloc'd line's did), else a tail of this block. A write to the shared one faults. */
    struct line_ext_s *x;
    /* `points` with an `{"expr":...}` coordinate (POC, UI-43). Allocated
     * only for the dynamic (tick- or named-binding-referencing) coordinates
     * a line has - the same "allocated only for a line that has one" rule
     * `trend_val` above follows. Freed by line_draw_free() - no other
     * owner, no other lifetime (#739/#742). */
    line_pt_expr_t *pt_expr;
    uint16_t n_pt_expr;   // namecheck: ok names as before; the line only widens a point count past 255
    uint8_t shadow_reach;   /* px a shadow reaches past its points and stroke: 0 none (shadow_line_reach()) */
    uint8_t reads;   /* a shapes group's line: READ_* of its points and turn (shape_load()) */
    /* The `repeat` instance this line was built in (lumiv_none() outside one):
     * a later tick, resize or patch reads its binding names in that
     * instance's slot. @req UI-51 */
    union {
        lumiv_t repeat_binding;
        lumiv_t packed_pts;   /* `packed`: the literal pairs are read from this document node, which outlives the line (widgets
                            * go before the tree, adopt_screen()); such a line has no expressions, so no repeat_binding */
        struct { const luminode_doc_t *none; const uint16_t *pairs; } kept;   /* `packed` with no document: pairs a
                                                                             * shapes group keeps (shape_load()), or
                                                                             * with LINE_KEPT_FLOATS its floats */
    };
    bool packed;
    uint8_t repeat_i;
    /* true: at least one pt_expr entry references `tick`, so line_pt_expr_run()
     * runs the whole line off one per-frame anim rather than a patch entry -
     * see LUMIP_VALUE_LINE_POINTS's own comment (lumilang_prop.inc) for why a
     * tick-having line never also gets one of those. */
    bool pt_expr_tick;
    /* true: some pt_expr entry names a reserved geometry identifier
     * (`vw`/`vh`/`mm`/`pct`), so line_settle() re-reads the runs, not only
     * re-projects them. @req UI-43 */
    bool pt_expr_resize;
    /* The box pt[] was last laid out against; -1 until the first. @req UI-50 */
    int32_t lay_w, lay_h;
    int16_t applied_w, applied_h;   /* the box the runs were last evaluated in */
    /* `rotate` in degrees, and a look's turn added to it; line_project() turns pt[] by both. @req UI-50 @req UI-66 */
    float rot, spin;
    /* THE FLEXIBLE ARRAY MEMBER - must stay the struct's last field (C99
     * 6.7.2.1p18). line_draw_init() (lumilang_build.inc) calloc's ONE block
     * sized `sizeof(line_draw_t) + n_alloc * sizeof(pt[0])`; line_draw_free()
     * below still frees it with the one `free(ld)` it always has - same
     * single allocation, same single owner, no lifetime this struct did not
     * already have. @req UI-32 */
    lv_point_precise_t pt[];
} line_draw_t;
_Static_assert(offsetof(line_draw_t, tree) == offsetof(line_draw_t, polar) + 1 && offsetof(line_draw_t, trend_val) == offsetof(line_draw_t, record) + 2,
               "a line's tree number and record fill the room before trend_val");

/* What a line a record hosts asks of the tree parts above this one (lumilang_tree_shapes.inc); lumilang.c fills the
 * table. @req CI-31 */
typedef struct {
    void (*box)(const line_draw_t *line, lv_area_t *box);               /* tree_line_box() */
    void (*repaint)(const line_draw_t *line, const lv_area_t *area);    /* tree_line_repaint(): `area` of the screen; NULL: all the line paints */
} line_hooks_t;
static const line_hooks_t s_line_hooks;

/* A shapes record's `kept.none` when its points are the floats at `kept.pairs`, two each, and not packed: no line_draw_t byte for it. */
static const char line_kept_floats;
#define LINE_KEPT_FLOATS ((const luminode_doc_t *) &line_kept_floats)

/* The points before projection, two floats each (x/y, or radius/angle for a
 * polar point, its radius negated), in the same block after pt[n_alloc]; NULL unless `projects`. */
static inline float *line_src(const line_draw_t *ld)
{
    if (!ld->projects || ld->packed) return NULL;
    return ld->kept.none == LINE_KEPT_FLOATS ? (float *) ld->kept.pairs : (float *) (ld->pt + ld->n_alloc);
}

/* Whether point `index` of src[] is {radius, angle}: its radius is kept negated in its x, -0 for 0, which line_pt_put(),
 * src[]'s one writer, never leaves on a plane x. */
static inline bool line_point_polar(const float *src, unsigned index)
{
    return signbit(src[2u * index]);
}

/* Pair `index` of a packed line, from its document node or, with none, from the pairs its group keeps. */
static inline void line_packed_pair(const line_draw_t *line, unsigned index, uint16_t *across, uint16_t *down)
{
    if (line->kept.none) {
        luminode_packed_pair(line->packed_pts.d, line->packed_pts.h, index, across, down);
        return;
    }
    *across = line->kept.pairs[2u * index];
    *down = line->kept.pairs[2u * index + 1u];
}

/* The shorter side, which a polar point's radius is clamped by. */
static inline int32_t box_short_side(int32_t w, int32_t h) { return w < h ? w : h; }

/* A rounding of a `width` x `height` box as LVGL's corner mask draws it: held to half the shorter side. */
static inline int32_t box_radius_drawn(int32_t radius, int32_t width, int32_t height) { return LV_MIN(radius, box_short_side(width, height) >> 1); }

/* The columns a rounding of `radius` px leaves out of a row at its side, read `up` half pixels above the corner's centre (0 .. 2 x radius) and
 * rounded up: a shadow's knock reads a row's middle (shadow_knock_span()), a cover the edge of its rows nearest the corner (tree_cover_inside()). */
/* @cost O(1) per call; one integer root */
static inline int32_t box_round_inset(int32_t radius, int32_t up) { return radius - (int32_t) (lumim_isqrt((uint32_t) (4 * radius * radius - up * up)) >> 1); }

/* How far past its points a line paints: a round cap reaches half its width past the point it is centred on, and 8 px
 * covers it; a flow's particle is sized from the stroke, so line_ext_draw() answers with whichever is larger. @req UI-29 */
#define LUMILANG_LINE_EXT_DRAW 8

/* 2D vector length - the one place this formula is written, so a future
 * change to it (overflow handling, a fixed-point path) is one edit, not a
 * grep. */
static inline double vec_len(double dx, double dy) { return sqrt(dx * dx + dy * dy); }

/* Segment `segment`'s length, with its deltas out by reference. */
static double line_seg_len(const line_draw_t *ld, unsigned segment, double *dx, double *dy)   // namecheck: ok names as before; the line only widens a point count past 255
{
    *dx = ld->pt[segment + 1].x - ld->pt[segment].x;
    *dy = ld->pt[segment + 1].y - ld->pt[segment].y;
    return vec_len(*dx, *dy);
}

/* `a` grown to hold `b`: LVGL's lv_area_join() where code size counts (-Os), inlined into the hot loops where speed does. */
#ifdef __OPTIMIZE_SIZE__
#define area_join(a, b) lv_area_join((a), (a), (b))   /* it reads each field before it writes it: the result may be an operand */
#else
static void area_join(lv_area_t *a, const lv_area_t *b)
{
    a->x1 = LV_MIN(a->x1, b->x1);
    a->y1 = LV_MIN(a->y1, b->y1);
    a->x2 = LV_MAX(a->x2, b->x2);
    a->y2 = LV_MAX(a->y2, b->y2);
}
#endif

/* The pixels of `area`, exact below 2^31: a part of the screen. */
static uint32_t area_px(const lv_area_t *area)
{
    return lumim_area_px((uint32_t) (area->x2 - area->x1 + 1), (uint32_t) (area->y2 - area->y1 + 1));
}

/* How areas_add() places an area. LOOSE (a shape's or a subtree's ink): joined to the first whose union costs at most a
 * quarter more than the two apart. TIGHT (a frame's moved lines): joined to the one it grows least where that union draws
 * no more than the two apart. Else either keeps it apart while there is room, else joins it where it grows least. */
typedef enum { AREAS_LOOSE, AREAS_TIGHT } areas_policy_t;

/* `added` into a list of `capacity` areas by `policy`. Counts are exact below 2^31 px; past it a wrapped count picks another
 * join, which covers both anyway. */
/* @cost O(areas) per call; areas <= capacity, 8 at most (TREE_INK_AREAS) */
LUMILANG_HOT static void areas_add(lv_area_t *areas, int *count, int capacity, const lv_area_t *added, areas_policy_t policy)
{
    int best = 0;
    int32_t best_grow = INT32_MAX;
    for (int area_index = 0; area_index < *count; area_index++) {
        lv_area_t joined = areas[area_index];
        area_join(&joined, added);
        uint32_t two = area_px(&areas[area_index]) + area_px(added);
        int32_t sum = (int32_t) two, grow = (int32_t) (area_px(&joined) - two);
        if (policy == AREAS_LOOSE && grow <= sum >> 2) { areas[area_index] = joined; return; }
        if (grow < best_grow) { best_grow = grow; best = area_index; }
    }
    if (*count < capacity && !(policy == AREAS_TIGHT && best_grow <= 0)) areas[(*count)++] = *added;
    else area_join(&areas[best], added);
}

/* Whether `area` lies in `box` clear of its corners rounded by `radius`; one that holds a corner pixel of a rounded box does
 * not, which lv_area_is_in() finds in. */
static bool area_in_rounded(const lv_area_t *area, const lv_area_t *box, int32_t radius)
{
    bool corner = (area->x1 == box->x1 || area->x2 == box->x2) && (area->y1 == box->y1 || area->y2 == box->y2);
    if (corner && radius > 0 && box->x2 > box->x1 && box->y2 > box->y1) return false;
    return lv_area_is_in(area, box, radius);
}

/* Whether a fill graded along `dir` is the same between `a` and `b`: none, or its axis's two edges where they were. */
static bool grad_holds(uint8_t dir, const lv_area_t *a, const lv_area_t *b)
{
    if (dir == LV_GRAD_DIR_HOR) return a->x1 == b->x1 && a->x2 == b->x2;
    if (dir == LV_GRAD_DIR_VER) return a->y1 == b->y1 && a->y2 == b->y2;
    return dir == LV_GRAD_DIR_NONE;
}

#ifdef LUMILANG_FULL_COLOUR
/* Whether lv_draw_sw_border.c fills a rounded border's top and bottom between the corners (SPLIT_LIMIT) or draws them under its
 * mask, `inset` its corner or its width: through the mask a see-through border comes out one step of opacity lighter. @req UI-219 */
static bool border_split(const lv_area_t *box, int32_t inset) { return lv_area_get_width(box) - 2 * inset >= 50; }
#endif

/* How far in from an edge that moved, `a` to `b`, a box's pixels follow it: its corner radius `r` as LVGL draws it,
 * clamped to half its shorter side, or its `border` where wider, and a pixel; 0 when `a` and `b` clamp `r` differently,
 * which reshapes the corners of an edge that held too, or where its border is drawn another way. */
static int32_t edge_reach(int32_t r, int32_t border, const lv_area_t *a, const lv_area_t *b)
{
    int32_t side_a = LV_MIN(a->x2 - a->x1, a->y2 - a->y1) + 1, side_b = LV_MIN(b->x2 - b->x1, b->y2 - b->y1) + 1;
    int32_t ra = LV_MIN(r, side_a / 2), rb = LV_MIN(r, side_b / 2);
#ifdef LUMILANG_FULL_COLOUR   /* a level the panel's 16 bits round away */
    if (border && ra > 0 && border_split(a, LV_MAX(ra, border)) != border_split(b, LV_MAX(rb, border))) return 0;
#endif
    return ra == rb ? LV_MAX(ra, border) + 1 : 0;
}

/* A box from `from` to `to` whose fill holds (grad_holds()): its pixels differ only from each edge that moved to where it went, `reach` (its
 * corner and border, edge_reach()) in from it; the edges that did not move change nothing. Returns how many of `e` it filled, in the
 * order x1, x2, y1, y2. @req UI-92 */
static int edge_strips(const lv_area_t *from, const lv_area_t *to, int32_t reach, lv_area_t e[4])
{
    _Static_assert(offsetof(lv_area_t, y2) == 3 * sizeof(int32_t), "edge_strips() reads an area's sides by index");
    lv_area_t u = *from;
    area_join(&u, to);
    const int32_t *was = &from->x1, *now = &to->x1;
    int n = 0;
    for (int strip = 0; strip < 4; strip++) {
        int side = (strip >> 1) | (strip & 1) << 1;   /* x1, x2, y1, y2: index 0, 2, 1, 3 */
        if (was[side] == now[side]) continue;
        e[n] = u;
        (&e[n++].x1)[side ^ 2] = side < 2 ? LV_MAX(was[side], now[side]) + reach : LV_MIN(was[side], now[side]) - reach;
    }
    return n;
}

#define LINE_PX_EXACT FIXED_PERCENT_LENGTH_MAX

/* Whether fixed_percent_pixels() places the points: integers are exact and cheaper than an esp32c3's soft float, every band. */
static bool line_ints(const line_draw_t *line, bool unturned, int32_t width, int32_t height)
{
    return line->packed && unturned && !line->polar && width >= 0 && height >= 0 && width <= LINE_PX_EXACT
        && height <= LINE_PX_EXACT;
}

/* A packed point's pair (`across`, `down` hundredths of a percent) placed by fixed_percent_pixels(). */
static lv_point_precise_t line_px_point(uint16_t across, uint16_t down, int32_t width, int32_t height)
{
    return (lv_point_precise_t) { fixed_percent_pixels(across, width), fixed_percent_pixels(down, height) };
}

/* Turned, polar and expression points in integers on every chip, no float (#3409): pixels in Q16, a percent in Q24, a
 * turn's cos and sin in Q27 from lumilang_math.h's table at its 1/4096 degree step; line_project() rounds them to pixels.
 * @req UI-50 */
#define LINE_Q27 (1 << 27)
#define LINE_BOX_MAX 12800   /* a side past it projects as this: |w| * 2^24 / 100 stays in 32 bits */

/* round(number x 2^bits), halves away from zero, from its bits; NaN reads 0 and a result past 2^31 holds there. */
static int32_t line_fixed(float number, int bits)
{
    uint32_t raw;
    memcpy(&raw, &number, sizeof raw);
    uint32_t exponent = raw >> 23 & 0xFFu, mantissa = (raw & 0x7FFFFFu) | 0x800000u;
    if (exponent == 0xFFu && (raw & 0x7FFFFFu)) return 0;
    int shift = (int) exponent - 150 + bits;   /* |number| x 2^bits = mantissa x 2^shift */
    uint32_t magnitude = shift > 7 ? 0x7FFFFFFFu
                       : shift >= 0 ? mantissa << shift
                       : shift < -24 || !exponent ? 0 : (mantissa + (1u << (-shift - 1))) >> -shift;
    return raw >> 31 ? -(int32_t) magnitude : (int32_t) magnitude;
}

/* cos and sin of `degrees` in Q27, at the step fx_sin_d() takes for it (fixed_turn_steps_double()); 0 for both past 1e15,
 * the infinities and NaN, as there, and not cos 1 as a step of 0 would give. */
/* @cost O(shift / 11) per call; as fixed_turn_steps_double */
static void line_cos_sin(float degrees, int32_t *cos_q27, int32_t *sin_q27)
{
    uint32_t raw;
    memcpy(&raw, &degrees, sizeof raw);
    *cos_q27 = *sin_q27 = 0;
    if ((raw & 0x7FFFFFFFu) > 0x58635FA9u) return;   /* past 1e15f, the infinities, NaN */
    uint32_t exponent = raw >> 23 & 0xFFu;   /* the float's bits widened to a double's words; a subnormal is under a step */
    int32_t steps = exponent ? fixed_turn_steps_words((raw & 0x80000000u) | (exponent + 1023u - 127u) << 20 | (raw & 0x7FFFFFu) >> 3, raw << 29) : 0;
    *sin_q27 = fixed_sine_q27(steps);
    *cos_q27 = fixed_sine_q27(steps + 90 * FX_STEPS);
}

/* A side's px per percent, Q24: round(|length| x 2^24 / 100) with length's sign. */
static int32_t line_scale(int32_t length)
{
    uint32_t side = (uint32_t) (length < 0 ? -length : length);
    if (side > LINE_BOX_MAX) side = LINE_BOX_MAX;
    int32_t scale = (int32_t) (side * 167772u + (side * 16u + 50u) / 100u);   /* 2^24 / 100 = 167772.16 */
    return length < 0 ? -scale : scale;
}

/* Q16 px of a percent with `bits` fraction bits along a side scaled by line_scale(). */
static int32_t line_q16(int32_t percent, int bits, int32_t scale)
{
    return fixed_multiply_round(percent, scale, (unsigned) bits + 8);
}

/* Q16 px of `hundredths` of a percent of `length` px <= LINE_PX_EXACT: x 65536 / 10000, the multiplier
 * 28147497671 in Q32 taken as 6 x 2^32 + 2377693895. */
static int32_t line_packed_q16(uint16_t hundredths, int32_t length)
{
    uint32_t product = (uint32_t) hundredths * (uint32_t) length, high, low;
    fixed_multiply_wide(product, 2377693895u, &high, &low);
    return (int32_t) (product * 6u + high + (low >> 31));
}

/* Point `index`'s own x/y in Q16, before rotation: packed non-integer, polar, or cartesian source. */
/* @cost O(1) per point; bounded: line_cos_sin()'s reduction is at most 38 doublings */
static void line_point_q16(const line_draw_t *ld, int32_t w, int32_t h, int index,   // namecheck: ok ld, w, h: line_project's own parameter names
                            const float *src, bool exact, int32_t scale_x, int32_t scale_y, int32_t *x, int32_t *y)
{
    if (ld->packed) {
        uint16_t u = 0, v = 0;   // namecheck: ok u, v: line_project's own packed-coordinate names
        line_packed_pair(ld, (unsigned) index, &u, &v);
        if (exact) {
            *x = line_packed_q16(u, w);
            *y = line_packed_q16(v, h);
        } else {   /* a side past LINE_PX_EXACT: hundredths of a percent as a Q16 percent, u x 2^16 / 100 */
            *x = line_q16((int32_t) (((uint32_t) u * 16384u + 12u) / 25u), 16, scale_x);
            *y = line_q16((int32_t) (((uint32_t) v * 16384u + 12u) / 25u), 16, scale_y);
        }
    } else if (line_point_polar(src, (unsigned) index)) {
        int32_t radius = -line_fixed(src[2 * index], 24), cos_at, sin_at;   /* 0..50, kept negated (line_pt_put()) */
        line_cos_sin(src[2 * index + 1], &cos_at, &sin_at);
        int32_t half = 50 << 24;
        *x = line_q16(half + fixed_multiply_round(radius, cos_at, 27), 24, scale_x);
        *y = line_q16(half + fixed_multiply_round(radius, sin_at, 27), 24, scale_y);
    } else {
        *x = line_q16(line_fixed(src[2 * index], 24), 24, scale_x);   /* 0..100 (line_pt_put()) */
        *y = line_q16(line_fixed(src[2 * index + 1], 24), 24, scale_y);
    }
}

/* `rot` and a look's turn added as cos and sin in Q27; true unless they turn nothing. */
/* @cost O(1) per call; bounded: line_cos_sin()'s reduction is at most 38 doublings */
static __attribute__((noinline)) bool line_turn_q27(const line_draw_t *draw, int32_t *cos_q27, int32_t *sin_q27)
{
    float turn = draw->rot;
    uint32_t spin;
    memcpy(&spin, &draw->spin, sizeof spin);
    if (spin & 0x7FFFFFFFu) turn += draw->spin;   /* a look's turn: one float add, as the float path's */
    *cos_q27 = LINE_Q27;
    *sin_q27 = 0;
    uint32_t bits;
    memcpy(&bits, &turn, sizeof bits);
    if (bits & 0x7FFFFFFFu) line_cos_sin(turn, cos_q27, sin_q27);
    return *cos_q27 != LINE_Q27 || *sin_q27 != 0;
}

/* What placing pt[] in a `w` x `h` box reads once for every point: its turn, the box's scale and its centre in Q16. */
typedef struct {
    int32_t width, height, cos_q27, sin_q27, scale_x, scale_y, centre_x, centre_y;
    const float *src;
    bool turned, exact;
} line_frame_q16_t;

/* `frame`'s box once its turn (turned, cos_q27, sin_q27) is read, so the turn is read once. */
/* @cost O(1) per call */
static void line_frame_box(line_frame_q16_t *frame, const line_draw_t *draw, int32_t width, int32_t height)
{
    frame->width = width;
    frame->height = height;
    frame->scale_x = line_scale(width);
    frame->scale_y = line_scale(height);
    frame->centre_x = LV_CLAMP(-LINE_BOX_MAX, width, LINE_BOX_MAX) * 32768;   /* hazard: a side past LINE_BOX_MAX turns about its clamp, as line_scale() places it */
    frame->centre_y = LV_CLAMP(-LINE_BOX_MAX, height, LINE_BOX_MAX) * 32768;
    frame->src = line_src(draw);
    frame->exact = width >= 0 && height >= 0 && width <= LINE_PX_EXACT && height <= LINE_PX_EXACT;
}

/* (*x, *y) turned clockwise by cos and sin in Q27 about (centre_x, centre_y), in the units it is given: a polygon's point
 * and a path's (lumilang_path.inc) turn by this one rounding. */
static void turn_about(int32_t cos_q27, int32_t sin_q27, int32_t centre_x, int32_t centre_y, int32_t *x, int32_t *y)
{
    int32_t dx = *x - centre_x, dy = *y - centre_y;
    uint32_t high, low;
    fixed_cross_wide(dx, cos_q27, dy, sin_q27, &high, &low);
    *x = centre_x + fixed_wide_round(high, low, 27);
    fixed_cross_wide(dx, sin_q27, -dy, cos_q27, &high, &low);
    *y = centre_y + fixed_wide_round(high, low, 27);
}

/* Point `index` in Q16 pixels, turned about the box centre. */
static void line_place_q16(const line_draw_t *draw, const line_frame_q16_t *frame, int index, int32_t *x, int32_t *y)
{
    line_point_q16(draw, frame->width, frame->height, index, frame->src, frame->exact, frame->scale_x, frame->scale_y, x, y);
    if (frame->turned) turn_about(frame->cos_q27, frame->sin_q27, frame->centre_x, frame->centre_y, x, y);
}

/* lroundf() of a Q16 value: halves away from zero. */
static int32_t line_round_q16(int32_t value)
{
    return (int32_t) (value >= 0 ? (value + 32768) >> 16 : -((-value + 32768) >> 16));
}

/* pt[] from src[]: a polar point measured from the box centre, then every point turned by `rot` about it, in pixels
 * so a turn is rigid in any box. True if a pixel moved. @req UI-50 */
/* @cost O(pts) per patch; pts <= LUMILANG_POINTS_MAX_EXPANDED; bounded: line_cos_sin()'s reduction is at most 38 doublings */
static bool line_project(line_draw_t *ld, int32_t w, int32_t h)
{
    line_frame_q16_t frame;
    frame.turned = line_turn_q27(ld, &frame.cos_q27, &frame.sin_q27);
    bool ints = line_ints(ld, !frame.turned, w, h), moved = false;
    if (!ints) line_frame_box(&frame, ld, w, h);   /* packed and unturned points need none */
    lv_point_precise_t *at = ld->pt;
    for (unsigned index = 0, count = ld->n; index < count; index++, at++) {   /* `count` held: the stores below may alias ld->n */
        lv_point_precise_t point;
        if (ints) {
            uint16_t u = 0, v = 0;
            line_packed_pair(ld, index, &u, &v);
            point = line_px_point(u, v, w, h);
        } else {
            int32_t x, y;
            line_place_q16(ld, &frame, (int) index, &x, &y);
            point = (lv_point_precise_t) { line_round_q16(x), line_round_q16(y) };
        }
        moved |= point.x != at->x || point.y != at->y;
        *at = point;
    }
    return moved;
}

/* The points' bounding box, inclusive of the last point. */
/* @cost O(pts) per call; pts <= LUMILANG_POINTS_MAX_EXPANDED */
static void line_pts_bounds(const lv_point_precise_t *pt, unsigned n, lv_area_t *b)   // namecheck: ok names as before; the line only widens a point count past 255
{
    if (!n) {   /* a line with no points has no pt[0] to read */
        *b = (lv_area_t) { 0, 0, -1, -1 };
        return;
    }
    b->x1 = b->x2 = pt[0].x;
    b->y1 = b->y2 = pt[0].y;
    for (unsigned point = 1; point < n; point++) {
        b->x1 = LV_MIN(b->x1, pt[point].x);
        b->x2 = LV_MAX(b->x2, pt[point].x);
        b->y1 = LV_MIN(b->y1, pt[point].y);
        b->y2 = LV_MAX(b->y2, pt[point].y);
    }
}

/* @cost O(pts) per call; as line_pts_bounds */
static lv_area_t line_bounds(const line_draw_t *ld)
{
    lv_area_t b;
    line_pts_bounds(ld->pt, ld->n, &b);
    return b;
}

/* `a` narrowed to `b`; false when nothing is left (lv_area_intersect() is LVGL-private). */
static bool line_area_clip(lv_area_t *a, const lv_area_t *b)
{
    a->x1 = LV_MAX(a->x1, b->x1);
    a->y1 = LV_MAX(a->y1, b->y1);
    a->x2 = LV_MIN(a->x2, b->x2);
    a->y2 = LV_MIN(a->y2, b->y2);
    return a->x1 <= a->x2 && a->y1 <= a->y2;
}

/* `trend`'s pt[] is not written at build (unlike points): a
 * `grow` line's box is not known then. Recomputed here from the readings and
 * the live box - oldest at x=0, newest at the right edge, `min`..`max` onto
 * the full height (screen y grows downward). @req UI-38 */
/* @cost O(trend) per call; trend <= 32 */
static void line_trend_points(line_draw_t *ld, int32_t w, int32_t h)
{
    int32_t range = ld->x->trend_max - ld->x->trend_min, sign = range < 0 ? -1 : 1;   /* ends under 2^29 (BOUND_END_STEPS): within 2^30 */
    for (uint8_t i = 0; i < ld->x->trend_count; i++) {
        int32_t v = ld->trend_val[i];
        if (v < ld->x->trend_min) v = ld->x->trend_min;
        if (v > ld->x->trend_max) v = ld->x->trend_max;
        ld->pt[i].x = (lv_value_precise_t) (i * w / (ld->x->trend_count - 1));
        ld->pt[i].y = (lv_value_precise_t) (h - lumim_scale_truncated(h, sign * (v - ld->x->trend_min), LV_MAX(sign * range, 1)));
    }
    ld->n = ld->x->trend_count;
}

/* A position item's two coordinates: x/y, or radius/angle (returns true). @req UI-50 */
/* @cost O(1) per point; bounded: lumiv_at over a 2-element pair */
static bool line_pt_comps(lumiv_t item, lumiv_t comp[2])
{
    if (lumiv_is_arr(item)) {
        comp[0] = lumiv_at(item, 0);
        comp[1] = lumiv_at(item, 1);
        return false;
    }
    lumiv_t r = lumiv_get(item, LUMIK_RADIUS);
    bool polar = lumiv_ok(r);
    comp[0] = polar ? r : lumiv_get(item, LUMIK_X);
    comp[1] = lumiv_get(item, polar ? LUMIK_ANGLE : LUMIK_Y);
    return polar;
}
