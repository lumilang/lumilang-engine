#pragma once
/* A `line` node's state and geometry: its points, their expressions, and the
 * box they are laid out in. A part of lumilang.c. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* A `line` is one plain lv_obj whose draw callback strokes every segment, so a
 * 60-mark ring costs one widget. The ceiling on its points (16 ticks x 2); pt[] is
 * sized per node by line_draw_init(), so writers clamp to n_alloc. @req UI-29 @req UI-32 */
#define LUMILANG_LINE_MAX_POINTS 32

/* `points`' own expanded-point cap (UI-43) - literal entries plus every
 * `repeat.count`, once expanded. Up from UI-43's flat 8 so an authored anchor
 * point and a generated run can share one budget (the worked example in
 * requirements/UI-43.md is 2 anchors + an 8-point `repeat`). Matches `ticks`'
 * own 16-mark cap, well inside LUMILANG_LINE_MAX_POINTS (32).
 * `lumilang-tools/packages/lumilangcheck/lumilangcheck.js` restates this number,
 * because that file cannot read this one. */
#define LUMILANG_POINTS_MAX_EXPANDED 16

/* One dynamic (`{"expr":...}`) run of point coordinates a line carries -
 * `count` 1 for a plain literal point's own `{"expr":...}`, a `repeat`
 * block's own `count` otherwise: ONE compiled expression, `pt[pt_idx ..
 * pt_idx+count)` all written from it via `line_pt_expr_apply()`, `i`/
 * `total` bound per point at EVAL time rather than compiled once per
 * point - up to 2xN byte-identical `lumiexpr_t` becomes at most 2
 * (requirements/UI-43.md's own RAM point), and now, across widgets
 * sharing one identical source string, at most ONE COMPILE TOTAL, shared
 * by every run that names it (UI-44 part 2). */
typedef struct {
    uint8_t pt_idx;   /* first ld->pt[] entry this run writes */
    uint8_t count;    /* how many consecutive entries, from pt_idx - 1 for
                       * a plain point-expr, a repeat block's own count */
    uint8_t coord;    /* 0 = x, 1 = y */
    bool eased;       /* names an eased entry: the only run an eased frame can move */
    expr_pool_entry_t *pool;  /* a reference into lumilang_expr_pool.inc's pool - not an
                               * owned compile; released, not freed, by
                               * whatever tears this run down. @req UI-44 */
    /* Milliseconds, from this run's own `repeat.period` (0: unset, or this
     * run isn't part of a `repeat` block at all - a plain point's own
     * `{"expr":...}` has no `period` sibling in the schema). Shared by
     * both the x- and y-run one `repeat` block produces; NOT part of the
     * pool key (`progress`'s value is caller-supplied context at eval
     * time, like box width/height already is - the compiled bytecode
     * itself is identical regardless of period, so two `repeat` blocks with
     * the same formula but different `period` still share one pool
     * entry). @req UI-44 */
    uint32_t period_ms;
} line_pt_expr_t;

typedef struct line_ext_s {
    /* build_line_shape() builds one of needle, ticks, route and trend, so their state shares storage: -64 B a line. */
    union {
        struct {   /* `ticks` keeps its from/to in n_from/n_to and inner/outer in n_min/n_max. */
            int32_t n_min, n_max, n_length, n_from, n_to;
            int32_t cur_value;
            uint8_t needle_shift;   /* n_min, n_max and cur_value in steps of 2^-needle_shift (lumilang_layout.inc) */
        };
        struct {   /* `route` (UI-37): the two ends as spans into the document's own text, their ports, the shape, and the elements once found. */
            int8_t r_slot;
            uint8_t r_shape, r_port[2], r_len[2];
            const char *r_id[2];
            lv_obj_t *r_obj[2];
            int32_t r_gap;
            struct line_draw_s *r_next;   /* the screen's routed lines, by id */
        };
        struct {   /* `trend` */
            uint8_t trend_count, trend_shift;
            int32_t trend_min, trend_max;
        };
    };
    /* `motion: {kind: flow}` @req UI-36 - one infinite lv_anim drives
     * flow_phase_ms around flow_loop_ms; the paint callback places the
     * dots from it, reading the box live. */
    uint8_t flow_count, flow_shift;   /* flow_min and flow_max in steps of 2^-flow_shift */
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
    uint8_t n;
    /* The real capacity of `pt[]` below, in elements - set once by
     * line_draw_init() and never changed, so every writer has one place to
     * clamp against regardless of which kind (`points`/`needle`/`ticks`/
     * `route`/`trend`) this node turned out to be. @req UI-32 */
    uint8_t n_alloc;
    lv_color_t color;
    int32_t width;
    /* A polygon closes pt[n-1] to pt[0] and fills. @req UI-50 */
    bool closed;
    lv_color_t fill_color;
    /* The object, set once by line_draw_init(), for the paths that hold only
     * `ld`: the flow and tick animations, the router, the repaint. @req UI-32 */
    lv_obj_t *self;
    /* Segments are pt[i]->pt[i+1] for every i (a connected polyline, `points`'
     * own documented shape) UNLESS paired, in which case they are the
     * disjoint pairs pt[0]->pt[1], pt[2]->pt[3], ... - `ticks`' own shape,
     * where consecutive marks must NOT be joined into a zigzag. Only
     * build_line_ticks() (lumilang_build.inc) sets this true. @req UI-32 */
    bool paired;
    /* Strokes: always a line, a polygon once a class states an outline; and
     * line_src() exists: the shape has `points`. @req UI-50 */
    bool stroke, projects;
    /* A `needle` line's own closed parameter set, kept so line_layout() and
     * anim_apply() (lumilang_motion.inc) can recompute pt[1] without the
     * document. cur_value is this line's arc_value() equivalent:
     * nothing in LVGL can read a custom draw's own state back, so this is
     * where the sweep's current position actually lives. @req UI-30 */
    bool has_needle;
    /* `route` (UI-37): which of its two ends have been found. `routed` and `trend_val` below say which union arm is live. */
    bool routed;
    /* `trend` (UI-38): RAW READINGS, never pixels, oldest first. The ring
     * is allocated only for a line that has one - a dial's twelve ticks
     * are `line`s too, and none of them should carry a history buffer. */
    int32_t *trend_val;
    /* needle, ticks, route, trend and flow state: `x` is the zero block shared by every line that has none (reads
     * see zeros, as a calloc'd line's did), else a tail of this block. A write to the shared one faults. */
    struct line_ext_s *x;
    /* `motion: {kind: flow}` @req UI-36: running, its state in `x` */
    bool flow_active;
    /* `rotate` stated, and which points are {radius, angle}. @req UI-50 */
    bool turns;
    uint16_t polar;
    /* `points` with an `{"expr":...}` coordinate (POC, UI-43). Allocated
     * only for the dynamic (tick- or named-binding-referencing) coordinates
     * a line has - the same "allocated only for a line that has one" rule
     * `trend_val` above follows. Freed by line_draw_free() - no other
     * owner, no other lifetime (#739/#742). */
    line_pt_expr_t *pt_expr;
    uint8_t n_pt_expr;
    uint8_t shadow_reach;   /* px a shadow reaches past its points and stroke: 0 none (shadow_settle()) */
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
     * (`vw`/`vh`/`mm`/`pct`), so line_layout() re-reads the runs, not only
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

/* A shapes record's `kept.none` when its points are the floats at `kept.pairs`, two each, and not packed: no line_draw_t byte for it. */
static const char line_kept_floats;
#define LINE_KEPT_FLOATS ((const luminode_doc_t *) &line_kept_floats)

/* The points before projection, two floats each (x/y, or radius/angle for a
 * `polar` bit), in the same block after pt[n_alloc]; NULL unless `projects`. */
static inline float *line_src(const line_draw_t *ld)
{
    if (!ld->projects || ld->packed) return NULL;
    return ld->kept.none == LINE_KEPT_FLOATS ? (float *) ld->kept.pairs : (float *) (ld->pt + ld->n_alloc);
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

/* The shorter side, which a polar point's radius and a clip's corner (line_fill_clip_build()) are clamped by. */
static inline int32_t box_short_side(int32_t w, int32_t h) { return w < h ? w : h; }

/* A plain lv_obj clips a custom draw to its own declared box unless told
 * otherwise, and a rounded stroke cap paints up to half its width outside
 * the point it is centred on - why lv_scale.c's own tick ring answers
 * LV_EVENT_REFR_EXT_DRAW_SIZE at all (100px there, for its tick labels).
 * Registered on the SAME callback as the draw itself, the way lv_scale's
 * handler dispatches on lv_event_get_code(). 8 covers the round caps; a
 * flow's particle is sized from the stroke, so line_draw_cb() answers with
 * whichever is larger. @req UI-29 */
#define LUMILANG_LINE_EXT_DRAW 8

/* 2D vector length - the one place this formula is written, so a future
 * change to it (overflow handling, a fixed-point path) is one edit, not a
 * grep. */
static inline double vec_len(double dx, double dy) { return sqrt(dx * dx + dy * dy); }

/* Segment `i`'s length, with its deltas out by reference. */
static double line_seg_len(const line_draw_t *ld, uint8_t i, double *dx, double *dy)
{
    *dx = ld->pt[i + 1].x - ld->pt[i].x;
    *dy = ld->pt[i + 1].y - ld->pt[i].y;
    return vec_len(*dx, *dy);
}

/* The polyline's own length, and the point a given distance along it - the
 * two halves of "by length, not by vertex", split so one paint can measure
 * once and place many particles against that one measurement. @req UI-36 */
/* @cost O(pts) per call; pts <= 32 */
static double line_path_len(const line_draw_t *ld)
{
    double total = 0, dx, dy;
    for (uint8_t i = 0; i + 1 < ld->n; i++) {
        total += line_seg_len(ld, i, &dx, &dy);
    }
    return total;
}

/* @cost O(pts) per call; pts <= 32 */
static void line_point_at(const line_draw_t *ld, double target, lv_point_precise_t *out)
{
    *out = ld->pt[0];
    double walked = 0, dx, dy;
    for (uint8_t i = 0; i + 1 < ld->n; i++) {
        double seg = line_seg_len(ld, i, &dx, &dy);
        if (seg <= 0) continue;
        if (walked + seg >= target || i + 2 >= ld->n) {
            double f = (target - walked) / seg;
            f = f < 0 ? 0 : f > 1 ? 1 : f;
            out->x = (lv_value_precise_t) (ld->pt[i].x + dx * f);
            out->y = (lv_value_precise_t) (ld->pt[i].y + dy * f);
            return;
        }
        walked += seg;
    }
}

/* `a` grown to hold `b` (lv_area_join() is LVGL-private). */
static void area_join(lv_area_t *a, const lv_area_t *b)
{
    a->x1 = LV_MIN(a->x1, b->x1);
    a->y1 = LV_MIN(a->y1, b->y1);
    a->x2 = LV_MAX(a->x2, b->x2);
    a->y2 = LV_MAX(a->y2, b->y2);
}

/* Whether a fill graded along `dir` is the same between `a` and `b`: none, or its axis's two edges where they were. */
static bool grad_holds(uint8_t dir, const lv_area_t *a, const lv_area_t *b)
{
    if (dir == LV_GRAD_DIR_HOR) return a->x1 == b->x1 && a->x2 == b->x2;
    if (dir == LV_GRAD_DIR_VER) return a->y1 == b->y1 && a->y2 == b->y2;
    return dir == LV_GRAD_DIR_NONE;
}

/* A box from `from` to `to` whose fill holds (grad_holds()): its pixels differ only from each edge that moved to where it went, `reach` (its
 * corner and border) in from it and `out` (an outline) beyond; the edges that did not move change nothing. Returns how
 * many of `e` it filled. @req UI-92 */
/* `r` as LVGL draws a box's corners, clamped to half its shorter side; -1 when `a` and `b` clamp it differently, which
 * reshapes the corners of an edge that held too. */
static int32_t held_radius(int32_t r, const lv_area_t *a, const lv_area_t *b)
{
    int32_t ra = LV_MIN(r, LV_MIN(lv_area_get_width(a), lv_area_get_height(a)) / 2);
    int32_t rb = LV_MIN(r, LV_MIN(lv_area_get_width(b), lv_area_get_height(b)) / 2);
    return ra == rb ? ra : -1;
}

static int edge_strips(const lv_area_t *from, const lv_area_t *to, int32_t reach, int32_t out, lv_area_t e[4])
{
    lv_area_t u = *from;
    area_join(&u, to);
    u.x1 -= out; u.y1 -= out; u.x2 += out; u.y2 += out;
    int n = 0;
    if (from->x1 != to->x1) { e[n] = u; e[n++].x2 = LV_MAX(from->x1, to->x1) + reach; }
    if (from->x2 != to->x2) { e[n] = u; e[n++].x1 = LV_MIN(from->x2, to->x2) - reach; }
    if (from->y1 != to->y1) { e[n] = u; e[n++].y2 = LV_MAX(from->y1, to->y1) + reach; }
    if (from->y2 != to->y2) { e[n] = u; e[n++].y1 = LV_MIN(from->y2, to->y2) - reach; }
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

#ifndef LUMILANG_LINE_Q16
#define LUMILANG_LINE_Q16 LUMILANG_SOFT_FLOAT   /* integer points where float is soft (esp32c3); an FPU keeps float */
#endif

/* Turned, polar and expression points in integers, no soft float (#3409): pixels in Q16, a percent in Q24, a turn's
 * cos and sin in Q27 from lumilang_math.h's table at its 1/4096 degree step. Within 2^-16 px of the float path but
 * for its own rounding, so a point at a rounding tie may land 1 px over. line_project() takes them where
 * LUMILANG_LINE_Q16 is set, line_project_fine() on every chip. @req UI-50 */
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

/* sin of `steps` 1/4096 degrees, any `steps`, in Q27: lumilang_math.h's interpolation, the evaluator's own. */
static int32_t line_sin_q27(int32_t steps)
{
    steps %= FX_TURN;
    return fixed_sine_q27(steps < 0 ? steps + FX_TURN : steps);
}

/* cos and sin of `degrees` in Q27, at the step fx_sin_d() takes for it; 0 for both past 1e15, as there. */
/* @cost O(shift) per call; shift <= 38: past 1e15 (2^50 degrees, mantissa x 2^38 steps) it returns first */
static void line_cos_sin(float degrees, int32_t *cos_q27, int32_t *sin_q27)
{
    uint32_t raw;
    memcpy(&raw, &degrees, sizeof raw);
    *cos_q27 = *sin_q27 = 0;
    if ((raw & 0x7FFFFFFFu) > 0x58635FA9u) return;   /* past 1e15f, the infinities, NaN */
    int shift = (int) (raw >> 23 & 0xFFu) - 150 + 12;
    int32_t steps;
    if (shift <= 7) {
        steps = line_fixed(degrees, 12) % FX_TURN;
    } else {   /* past 2^18 degrees a float is whole steps, its mantissa x 2^shift: reduced as fmod() reduces it */
        uint32_t rest = ((raw & 0x7FFFFFu) | 0x800000u) % FX_TURN;
        while (shift-- > 0) rest = rest * 2u % FX_TURN;
        steps = raw >> 31 ? -(int32_t) rest : (int32_t) rest;
    }
    *sin_q27 = line_sin_q27(steps);
    *cos_q27 = line_sin_q27(steps + 90 * FX_STEPS);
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
static int64_t line_q16(int32_t percent, int bits, int32_t scale)
{
    return ((int64_t) percent * scale + (1ll << (bits + 7))) >> (bits + 8);
}

/* Q16 px of `hundredths` of a percent of `length` px <= LINE_PX_EXACT: x 65536 / 10000, the multiplier in Q32. */
static int64_t line_packed_q16(uint16_t hundredths, int32_t length)
{
    uint64_t product = (uint64_t) ((uint32_t) hundredths * (uint32_t) length);
    return (int64_t) ((product * 28147497671ull + (1ull << 31)) >> 32);
}

/* Point `index`'s own x/y in Q16, before rotation: packed non-integer, polar, or cartesian source. */
/* @cost O(1) per point; bounded: line_cos_sin()'s reduction is at most 38 doublings */
static void line_point_q16(const line_draw_t *ld, int32_t w, int32_t h, int index,   // namecheck: ok ld, w, h: line_project's own parameter names
                            const float *src, bool exact, int32_t scale_x, int32_t scale_y, int64_t *x, int64_t *y)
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
    } else if (ld->polar >> index & 1u) {
        int32_t radius = line_fixed(src[2 * index], 24), cos_at, sin_at;   /* 0..50 (line_pt_put()) */
        line_cos_sin(src[2 * index + 1], &cos_at, &sin_at);
        int32_t half = 50 << 24;
        *x = line_q16(half + (int32_t) (((int64_t) radius * cos_at + (1 << 26)) >> 27), 24, scale_x);
        *y = line_q16(half + (int32_t) (((int64_t) radius * sin_at + (1 << 26)) >> 27), 24, scale_y);
    } else {
        *x = line_q16(line_fixed(src[2 * index], 24), 24, scale_x);   /* 0..100 (line_pt_put()) */
        *y = line_q16(line_fixed(src[2 * index + 1], 24), 24, scale_y);
    }
}

/* `rot` and a look's turn added as cos and sin in Q27; true unless they turn nothing. */
/* @cost O(1) per call; bounded: line_cos_sin()'s reduction is at most 38 doublings */
static bool line_turn_q27(const line_draw_t *draw, int32_t *cos_q27, int32_t *sin_q27)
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
    int32_t width, height, cos_q27, sin_q27, scale_x, scale_y;
    int64_t centre_x, centre_y;
    const float *src;
    bool turned, exact;
} line_frame_q16_t;

/* @cost O(1) per call; bounded: as line_turn_q27 */
static line_frame_q16_t line_frame_q16(const line_draw_t *draw, int32_t width, int32_t height)
{
    line_frame_q16_t frame = { .width = width, .height = height, .scale_x = line_scale(width), .scale_y = line_scale(height),
                               .centre_x = (int64_t) width << 15, .centre_y = (int64_t) height << 15, .src = line_src(draw),
                               .exact = width >= 0 && height >= 0 && width <= LINE_PX_EXACT && height <= LINE_PX_EXACT };
    frame.turned = line_turn_q27(draw, &frame.cos_q27, &frame.sin_q27);
    return frame;
}

/* Point `index` in Q16 pixels, turned about the box centre. */
static void line_place_q16(const line_draw_t *draw, const line_frame_q16_t *frame, int index, int64_t *x, int64_t *y)
{
    line_point_q16(draw, frame->width, frame->height, index, frame->src, frame->exact, frame->scale_x, frame->scale_y, x, y);
    if (!frame->turned) return;
    int64_t dx = *x - frame->centre_x, dy = *y - frame->centre_y;
    *x = frame->centre_x + ((dx * frame->cos_q27 - dy * frame->sin_q27 + (1 << 26)) >> 27);
    *y = frame->centre_y + ((dx * frame->sin_q27 + dy * frame->cos_q27 + (1 << 26)) >> 27);
}

/* A Q16 value in 1/256 px, halves away from zero. */
static int32_t line_fine_q16(int64_t value)
{
    return (int32_t) (value >= 0 ? (value + 128) >> 8 : -((-value + 128) >> 8));
}

/* pt[]'s points as line_project() places them before it rounds them to pixels, in 1/256 px (x, y pairs into `fine`): a
 * turned outline filled where its turn puts it (shape_fine()). @req UI-50 @req UI-31 */
/* @cost O(pts) per call; pts <= 32; bounded: as line_project */
static void line_project_fine(const line_draw_t *draw, int32_t width, int32_t height, int32_t *fine)
{
    line_frame_q16_t frame = line_frame_q16(draw, width, height);
    for (int index = 0; index < draw->n; index++) {
        int64_t x, y;
        line_place_q16(draw, &frame, index, &x, &y);
        fine[2 * index] = line_fine_q16(x);
        fine[2 * index + 1] = line_fine_q16(y);
    }
}

#if LUMILANG_LINE_Q16
/* lroundf() of a Q16 value: halves away from zero. */
static int32_t line_round_q16(int64_t value)
{
    return (int32_t) (value >= 0 ? (value + 32768) >> 16 : -((-value + 32768) >> 16));
}

/* pt[] from src[]: a polar point measured from the box centre, then every point turned by `rot` about it, in pixels
 * so a turn is rigid in any box. True if a pixel moved. @req UI-50 */
/* @cost O(pts) per patch; pts <= 32; bounded: line_cos_sin()'s reduction is at most 38 doublings */
static bool line_project(line_draw_t *ld, int32_t w, int32_t h)
{
    line_frame_q16_t frame = line_frame_q16(ld, w, h);
    bool ints = line_ints(ld, !frame.turned, w, h), moved = false;
    for (int index = 0; index < ld->n; index++) {
        if (ld->packed && ints) {
            uint16_t u = 0, v = 0;
            line_packed_pair(ld, (unsigned) index, &u, &v);
            lv_point_precise_t point = line_px_point(u, v, w, h);
            moved |= point.x != ld->pt[index].x || point.y != ld->pt[index].y;
            ld->pt[index] = point;
            continue;
        }
        int64_t x, y;
        line_place_q16(ld, &frame, index, &x, &y);
        lv_point_precise_t point = { line_round_q16(x), line_round_q16(y) };
        moved |= point.x != ld->pt[index].x || point.y != ld->pt[index].y;
        ld->pt[index] = point;
    }
    return moved;
}
#else
/* cos and sin of a turn in degrees from the table; most shapes turn by 0 or by the last shape's angle, kept. */
static void line_turn(float turn, float *cr, float *sr)
{
    static float s_turn, s_cos = 1.0f, s_sin;
    if (turn == 0.0f) {
        *cr = 1.0f, *sr = 0.0f;
        return;
    }
    if (turn != s_turn) {
        s_turn = turn;
        s_cos = fx_sin_f(turn + 90.0f);
        s_sin = fx_sin_f(turn);
        s_fx_trig_runs += 2;
    }
    *cr = s_cos;
    *sr = s_sin;
}

/* pt[] from src[]: a polar point measured from the box centre, then every
 * point turned by `rot` about it, in pixels so a turn is rigid in any box.
 * Single precision with the expressions' own trig (UI-42), as the points are. True if a pixel moved. @req UI-50 */
/* @cost O(pts) per patch; pts <= 32 */
static bool line_project(line_draw_t *ld, int32_t w, int32_t h)
{
    float turn = ld->rot + ld->spin, cr, sr, cx = (float) w / 2.0f, cy = (float) h / 2.0f;
    line_turn(turn, &cr, &sr);
    bool turned = cr != 1.0f || sr != 0.0f;
    const float *src = line_src(ld);
    bool moved = false;
    bool ints = line_ints(ld, turn == 0.0f, w, h);
    for (int k = 0; k < ld->n; k++) {
        float a, b, x, y;
        uint16_t u = 0, v = 0;
        if (ld->packed) {
            line_packed_pair(ld, (unsigned) k, &u, &v);
            if (ints) {
                lv_point_precise_t point = line_px_point(u, v, w, h);
                moved |= point.x != ld->pt[k].x || point.y != ld->pt[k].y;
                ld->pt[k] = point;
                continue;
            }
            a = (float) u / 100.0f;
            b = (float) v / 100.0f;
        } else {
            a = src[2 * k];
            b = src[2 * k + 1];
        }
        if (ld->polar >> k & 1u) {
            x = (50.0f + a * fx_sin_f(b + 90.0f)) * (float) w / 100.0f;
            y = (50.0f + a * fx_sin_f(b)) * (float) h / 100.0f;
        } else if (ld->packed) {   /* hundredths of a percent: an exact product, one rounding */
            x = (float) ((int64_t) u * w) / 10000.0f;   /* 64-bit: a box past 214748 px must not overflow */
            y = (float) ((int64_t) v * h) / 10000.0f;
        } else {
            x = a * (float) w / 100.0f;
            y = b * (float) h / 100.0f;
        }
        if (turned) {
            float dx = x - cx, dy = y - cy;
            x = cx + dx * cr - dy * sr;
            y = cy + dx * sr + dy * cr;
        }
        lv_point_precise_t point = { (lv_value_precise_t) lumilang_round_float(x), (lv_value_precise_t) lumilang_round_float(y) };
        if (point.x != ld->pt[k].x || point.y != ld->pt[k].y) moved = true;
        ld->pt[k] = point;
    }
    return moved;
}
#endif

/* The points' bounding box, inclusive of the last point. */
/* @cost O(pts) per call; pts <= 32 */
static void line_pts_bounds(const lv_point_precise_t *pt, uint8_t n, lv_area_t *b)
{
    b->x1 = b->x2 = pt[0].x;
    b->y1 = b->y2 = pt[0].y;
    for (uint8_t i = 1; i < n; i++) {
        b->x1 = LV_MIN(b->x1, pt[i].x);
        b->x2 = LV_MAX(b->x2, pt[i].x);
        b->y1 = LV_MIN(b->y1, pt[i].y);
        b->y2 = LV_MAX(b->y2, pt[i].y);
    }
}

/* @cost O(pts) per call; pts <= 32 */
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

/* `trend`'s pt[] is not written at build (unlike points/needle/ticks): a
 * `grow` line's box is not known then. Recomputed here from the readings and
 * the live box - oldest at x=0, newest at the right edge, `min`..`max` onto
 * the full height (screen y grows downward). @req UI-38 */
/* @cost O(trend) per call; trend <= 32 */
static void line_trend_points(line_draw_t *ld, int32_t w, int32_t h)
{
    int64_t range = (int64_t) ld->x->trend_max - ld->x->trend_min;   /* 2^30 wide, times a height of thousands: 64 bits */
    if (range == 0) range = 1;
    for (uint8_t i = 0; i < ld->x->trend_count; i++) {
        int32_t v = ld->trend_val[i];
        if (v < ld->x->trend_min) v = ld->x->trend_min;
        if (v > ld->x->trend_max) v = ld->x->trend_max;
        ld->pt[i].x = (lv_value_precise_t) (i * w / (ld->x->trend_count - 1));
        ld->pt[i].y = (lv_value_precise_t) (h - (int32_t) ((int64_t) (v - ld->x->trend_min) * h / range));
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
