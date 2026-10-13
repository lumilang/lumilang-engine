#pragma once
/* `flow`: particles along a line, speed and density from a bound magnitude. A
 * part of lumilang.c. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* A point at `t` (0..1) of the way along the polyline BY LENGTH, so a kinked
 * path spaces its dots by distance and not by vertex. @req UI-36 */
/* @cost O(pts) per call; pts <= 32 (LUMILANG_LINE_MAX_POINTS) */
static void line_flow_point(const line_draw_t *ld, double t, lv_point_precise_t *out)
{
    out->x = 0;
    out->y = 0;
    if (ld->n < 2) return;
    double total = line_path_len(ld);
    *out = ld->pt[0];
    if (total > 0) line_point_at(ld, t * total, out);
}

/* The particle is proportioned to the stroke it rides, never stated in
 * device pixels: one document is drawn at every size and dpi this fleet
 * ships, so a constant here is a constant that is wrong on all but one of
 * them. A diameter of twice the stroke is the proportion Home Assistant's
 * own energy-distribution card draws (r=1 against stroke-width 1); the
 * floor and ceiling only keep it visible on a hairline and off the rails on
 * a very heavy one. @req UI-36 */
#define LUMILANG_FLOW_DOT_MIN 2
#define LUMILANG_FLOW_DOT_MAX 9
/* Particles never crowd closer than this many radii, whatever the count
 * asks for: on a short link a high magnitude would otherwise draw a solid
 * bar. */
#define LUMILANG_FLOW_PITCH 7
/* The trail: one opaque head and two receding, fading discs behind it. Three
 * is what makes the direction legible in a still frame - an evenly spaced
 * row of symmetric dots does not say which way it is going, and a pattern
 * with n-fold symmetry stepping forward is genuinely ambiguous with the same
 * pattern stepping back. */
#define LUMILANG_FLOW_TRAIL 3
/* The track under a flow is a rail, not the subject: the genre draws a faint
 * line and a bright particle on it.
 *
 * Dimmed by mixing towards `background_color`, never by lowering the line's opacity: a
 * polyline below LV_OPA_COVER keeps its round caps and loses its thin
 * segment bodies, so an alpha-dimmed hairline route renders as a dotted
 * line. Rendered both ways - research/reports/flow-quality.md. */
#define LUMILANG_FLOW_TRACK_MIX 150      /* 0..255 of the line's own colour */
static const uint8_t LUMILANG_FLOW_TRAIL_PCT[LUMILANG_FLOW_TRAIL] = {100, 68, 42};
static const uint8_t LUMILANG_FLOW_TRAIL_OPA[LUMILANG_FLOW_TRAIL] = {255, 110, 45};

/* The line's colour as a rail: its own, carried part of the way to the page
 * it is drawn on. @req UI-36 */
static lv_color_t line_track_color(const line_draw_t *ld)
{
    if (!ld->flow_active) return ld->color;
    return lv_color_mix(ld->color, lumilang_token("bg"), LUMILANG_FLOW_TRACK_MIX);
}

static int32_t line_flow_dot_r(const line_draw_t *ld)
{
    int32_t r = ld->width;
    return r < LUMILANG_FLOW_DOT_MIN ? LUMILANG_FLOW_DOT_MIN
         : r > LUMILANG_FLOW_DOT_MAX ? LUMILANG_FLOW_DOT_MAX : r;
}

/* A particle enters and leaves under the element it is bound to instead of
 * appearing at full strength on that element's own edge. */
static uint32_t line_flow_fade(double u)
{
    const double edge = 0.14;
    double k = u < edge ? u / edge : (u > 1.0 - edge ? (1.0 - u) / edge : 1.0);
    return k <= 0 ? 0 : k >= 1 ? 255 : (uint32_t) (k * 255);
}

/* How many particles this magnitude earns: none at rest, one for any real
 * flow, `count` at the top of the bound range - so the amount reads from the
 * density as well as from the speed, and an idle link is a composed still
 * track rather than a slow lie. @req UI-36 */
static uint8_t line_flow_shown(const line_draw_t *ld, double len, int32_t r)
{
    if (ld->x->flow_mag == 0 || ld->x->flow_count == 0) return 0;
    int32_t n = 1 + ((int32_t) ld->x->flow_mag * (ld->x->flow_count - 1) + 500) / 1000;
    int32_t cap = (int32_t) (len / (double) (LUMILANG_FLOW_PITCH * r));
    if (cap < 1) cap = 1;
    return (uint8_t) (n > cap ? cap : n);
}

/* A polyline's length and each segment's, measured once for every disc a paint or a frame places: line_point_at()
 * measures each segment again per disc, a square root apiece (soft double on an esp32s3). */
typedef struct {
    double length, seg[LUMILANG_LINE_MAX_POINTS - 1];
    bool kept;   /* seg[] holds every segment */
} flow_path_t;

/* @cost O(pts) per call; pts <= 32 */
static void flow_path_measure(const line_draw_t *line, flow_path_t *path)
{
    path->kept = line->n <= LUMILANG_LINE_MAX_POINTS;
    if (!path->kept) {
        path->length = line_path_len(line);
        return;
    }
    double total = 0, across, down;
    for (uint8_t segment = 0; segment + 1 < line->n; segment++)
        total += path->seg[segment] = line_seg_len(line, segment, &across, &down);
    path->length = total;
}

/* line_point_at() over the measured segments: the same arithmetic in the same order. */
/* @cost O(pts) per call; pts <= 32 */
static void flow_path_point(const line_draw_t *line, const flow_path_t *path, double target, lv_point_precise_t *out)
{
    if (!path->kept) {
        line_point_at(line, target, out);
        return;
    }
    *out = line->pt[0];
    double walked = 0;
    for (uint8_t segment = 0; segment + 1 < line->n; segment++) {
        double length = path->seg[segment];
        if (length <= 0) continue;
        if (walked + length >= target || segment + 2 >= line->n) {
            const lv_point_precise_t *from = &line->pt[segment], *to = &line->pt[segment + 1];
            double across = to->x - from->x, down = to->y - from->y;
            double fraction = (target - walked) / length;
            fraction = fraction < 0 ? 0 : fraction > 1 ? 1 : fraction;
            out->x = (lv_value_precise_t) (from->x + across * fraction);
            out->y = (lv_value_precise_t) (from->y + down * fraction);
            return;
        }
        walked += length;
    }
}

/* What a flow paints this frame, or false for a flow that paints nothing -
 * the shared preamble of the paint and of the animation's own invalidation,
 * so the two read the same geometry rather than two copies of it. */
/* @cost O(pts) per frame; pts <= 32 */
static bool line_flow_geom(const line_draw_t *line, flow_path_t *path, int32_t *radius, uint8_t *count)
{
    if (!line->flow_active || line->paired || line->x->flow_loop_ms == 0 || line->n < 2) return false;
    flow_path_measure(line, path);
    if (path->length <= 0) return false;
    *radius = line_flow_dot_r(line);
    *count = line_flow_shown(line, path->length, *radius);
    return *count != 0;
}

/* Particle `i` of `n` at `phase_ms`, as a fraction of the path. */
static double line_flow_at(const line_draw_t *ld, uint32_t phase_ms, uint8_t i, uint8_t n)
{
    double t = (double) phase_ms / (double) ld->x->flow_loop_ms + (double) i / n;
    return t - (long) t;
}

/* Disc `j` of the trail behind a particle at `t`: where it lands and how
 * strongly, or false for a disc that is not on the path yet. THE ONE PLACE A
 * DISC IS PLACED - the paint fills what this returns and the animation marks
 * it, so the rectangle and the pixels cannot drift apart. @req UI-39 */
/* @cost O(pts) per disc; pts <= 32 */
static bool line_flow_disc(const line_draw_t *ld, double t, uint8_t j, const flow_path_t *path,
                           int32_t r, lv_area_t *out, uint32_t *opa)
{
    double len = path->length, d = t * len - (double) (j * r);
    int32_t rj = (r * LUMILANG_FLOW_TRAIL_PCT[j] + 50) / 100;
    if (d < 0 || rj < 1) return false;
    lv_point_precise_t p;
    flow_path_point(ld, path, d, &p);
    *opa = (uint32_t) LUMILANG_FLOW_TRAIL_OPA[j] * line_flow_fade(d / len) / 255u;
    out->x1 = (int32_t) p.x - rj;
    out->y1 = (int32_t) p.y - rj;
    out->x2 = (int32_t) p.x + rj;
    out->y2 = (int32_t) p.y + rj;
    return true;
}

/* The rectangle particle `i` and its trail occupy at `phase_ms`, in the
 * line's own coordinates. A superset of what the paint fills - a disc the
 * paint drops for being fully faded is still inside it - which is the side to
 * be wrong on. */
/* @cost O(pts) per dot; pts <= 32; bounded: trail <= LUMILANG_FLOW_TRAIL discs */
static bool line_flow_dot_rect(const line_draw_t *ld, uint32_t phase_ms, uint8_t i,
                               uint8_t n, const flow_path_t *path, int32_t r, lv_area_t *out)
{
    double t = line_flow_at(ld, phase_ms, i, n);
    bool any = false;
    for (uint8_t j = 0; j < LUMILANG_FLOW_TRAIL; j++) {
        lv_area_t a;
        uint32_t opa;
        if (!line_flow_disc(ld, t, j, path, r, &a, &opa)) continue;
        if (!any) { *out = a; any = true; continue; }
        area_join(out, &a);
    }
    return any;
}

/* @cost O(dots x pts) per draw; dots <= 9 (LUMILANG_FLOW_DOT_MAX), pts <= 32; bounded: the trail loop is fixed */
static void line_flow_draw(line_draw_t *ld, lv_layer_t *layer, const lv_area_t *area)
{
    flow_path_t path;
    int32_t r;
    uint8_t n;
    if (!line_flow_geom(ld, &path, &r, &n)) return;
    lv_draw_rect_dsc_t rdsc;
    lv_draw_rect_dsc_init(&rdsc);
    rdsc.bg_color = ld->color;
    rdsc.radius = LV_RADIUS_CIRCLE;
    for (uint8_t i = 0; i < n; i++) {
        double t = line_flow_at(ld, ld->x->flow_phase_ms, i, n);
        for (uint8_t j = 0; j < LUMILANG_FLOW_TRAIL; j++) {
            lv_area_t a;
            uint32_t opa;
            if (!line_flow_disc(ld, t, j, &path, r, &a, &opa) || opa == 0) continue;
            rdsc.bg_opa = (lv_opa_t) opa;
            a.x1 += area->x1; a.x2 += area->x1;
            a.y1 += area->y1; a.y2 += area->y1;
            lv_draw_rect(layer, &rdsc, &a);
        }
    }
    ld->x->flow_painted_ms = ld->x->flow_phase_ms;
}

/* What keeps a copy of what lies under a line whose dots move (lumilang_cache.inc sets it); NULL keeps none. */
static void (*s_flow_moving)(lv_obj_t *line);

/* The rail does not move; the dots do. Invalidating the line's own box -
 * which a routed connector fills - repainted most of the screen for the
 * fraction of a percent that changed, so each dot marks only where it was
 * painted and where it is going. A line with no drawable flow keeps the
 * full invalidate. @req UI-36 @req UI-39 */
/* @cost O(dots x pts) per frame; dots <= 9, pts <= 32 */
static void line_flow_anim_exec_cb(void *var, int32_t v)
{
    line_draw_t *ld = (line_draw_t *) var;
    uint32_t painted = ld->x->flow_painted_ms;
    ld->x->flow_phase_ms = (uint32_t) v;
    flow_path_t path;
    int32_t r;
    uint8_t n;
    if (!line_flow_geom(ld, &path, &r, &n)) { lv_obj_invalidate(ld->self); return; }
    if (s_flow_moving) s_flow_moving(ld->self);   /* a dot's area blits what lies under the line */
    lv_area_t box;
    lv_obj_get_coords(ld->self, &box);
    for (uint8_t i = 0; i < n; i++) {
        lv_area_t was, now;
        bool a = line_flow_dot_rect(ld, painted, i, n, &path, r, &was);
        bool b = line_flow_dot_rect(ld, ld->x->flow_phase_ms, i, n, &path, r, &now);
        if (!a && !b) continue;
        if (!a) {
            was = now;
        } else if (b) {
            /* One mark per particle, not two: every extra invalid area costs
             * a whole extra render pass, and this callback repaints the rail
             * inside each of them. */
            area_join(&was, &now);
        }
        was.x1 += box.x1; was.x2 += box.x1;
        was.y1 += box.y1; was.y2 += box.y1;
        lv_obj_invalidate_area(ld->self, &was);
    }
}

/* One loop of `loop_ms`, forever (SPEC 9's ambient class never settles); an unchanged loop is no retune. The phase
 * carries over as a fraction of the loop, rounded, not floored: a live value retunes often enough for flooring to lose
 * ~300 ms in 200 retunes (test_flow_continuity.js). `whole` false: the caller repaints the line's own box. @req UI-36 */
static void line_flow_retime(line_draw_t *ld, uint32_t loop_ms, bool whole)
{
    if (loop_ms == ld->x->flow_loop_ms) return;
    uint32_t phase = ld->x->flow_loop_ms
        ? (uint32_t) (((uint64_t) ld->x->flow_phase_ms * loop_ms + ld->x->flow_loop_ms / 2)
                       / ld->x->flow_loop_ms)
        : 0;
    ld->x->flow_loop_ms = loop_ms;
    ld->x->flow_phase_ms = loop_ms ? phase % loop_ms : 0;
    lv_anim_delete(ld, line_flow_anim_exec_cb);
    /* Retuning changes the scale flow_painted_ms is expressed in, so the
     * next frame's erase rectangle would be read off a stale phase. One
     * full invalidate settles it - a retune is a state patch, not a frame. */
    if (whole) lv_obj_invalidate(ld->self);
    ld->x->flow_painted_ms = ld->x->flow_phase_ms;
    if (!loop_ms) return;
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, ld);
    lv_anim_set_exec_cb(&a, line_flow_anim_exec_cb);
    lv_anim_set_values(&a, (int32_t) ld->x->flow_phase_ms, (int32_t) (ld->x->flow_phase_ms + loop_ms));
    lv_anim_set_duration(&a, loop_ms);
    lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
    lv_anim_start(&a);
}

static void line_flow_run(line_draw_t *ld, uint32_t loop_ms) { line_flow_retime(ld, loop_ms, true); }

/* The loop for a magnitude `v` inside the bound value's own range, and the
 * magnitude itself kept for the paint. Zero is a state, not a slow speed:
 * nothing is transferred, so nothing moves and no animation timer runs.
 * @req UI-36 */
static uint32_t line_flow_loop_for(line_draw_t *ld, int32_t v)
{
    int32_t span = ld->x->flow_max - ld->x->flow_min;
    int32_t m = span > 0 ? (int32_t) (((int64_t) (v - ld->x->flow_min) * 1000) / span) : 1000;
    ld->x->flow_mag = (uint16_t) (m < 0 ? 0 : m > 1000 ? 1000 : m);
    return ld->x->flow_mag == 0 ? 0
         : lumilang_motion_flow_loop_ms(lumilang_theme_cfg()->display, ld->x->flow_mag);
}

static void line_flow_init(line_draw_t *ld, uint8_t count, int32_t min, int32_t max, int32_t v)
{
    ld->flow_active = true;
    ld->x->flow_count = count;
    ld->x->flow_min = min;
    ld->x->flow_max = max;
    line_flow_run(ld, line_flow_loop_for(ld, v));
}
