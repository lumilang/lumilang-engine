#pragma once
/* `flow`: particles along a line, speed and density from a bound magnitude. A
 * part of lumilang.c. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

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
/* The most particles a line draws: `motion.count` is clamped to it, and the anim callback's arrays are sized by it. */
#define LUMILANG_FLOW_COUNT_MAX 8
/* The track under a flow is a rail, not the subject: the genre draws a faint
 * line and a bright particle on it.
 *
 * Dimmed by mixing towards `background-color`, never by lowering the line's opacity: a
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
    return lv_color_mix(ld->color, token_by_id(LUMIVV_BG), LUMILANG_FLOW_TRACK_MIX);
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
    if (n > LUMILANG_FLOW_COUNT_MAX) n = LUMILANG_FLOW_COUNT_MAX;
    return (uint8_t) (n > cap ? cap : n);
}

/* A segment as measured: its delta (the cache key), length and running end, summed in line_point_at()'s order. */
typedef struct {
    lv_point_precise_t delta;
    double length, end;
} flow_segment_t;

/* A disc as line_flow_disc() placed it; `on` false for one not on the path yet. */
typedef struct {
    int32_t x, y;
    uint8_t opacity;
    bool on;
} flow_disc_t;

/* A flow line's measurement and the discs of the last phase placed on it, kept across frames: re-measuring was a
 * double sqrt per segment per band and per tick (#3304). segment[n_alloc - 1] is followed by flow_count trails. */
typedef struct flow_kept {
    uint8_t points;   /* measured; 0: not yet */
    uint8_t placed;   /* particles in the discs; 0: none, and flow_path_measure() zeroes it when the shape moves */
    lv_point_precise_t origin;
    int32_t at_radius;
    uint32_t at_ms, at_loop;
    flow_segment_t segment[];
} flow_kept_t;

/* At flow setup. Counted as any document memory: a refusal refuses the build (CAP-6), and a line without one draws
 * no particles. */
static void line_flow_keep(line_draw_t *line)
{
    size_t segments = line->n_alloc - 1u, discs = (size_t) line->x->flow_count * LUMILANG_FLOW_TRAIL;
    free(line->x->flow_kept);
    line->x->flow_kept = line->n_alloc < 2 ? NULL
        : lumilang_calloc(1, sizeof(flow_kept_t) + segments * sizeof(flow_segment_t) + discs * sizeof(flow_disc_t));
}

static lv_point_precise_t flow_segment_delta(const line_draw_t *line, uint8_t index)
{
    const lv_point_precise_t *from = &line->pt[index], *to = &line->pt[index + 1];
    return (lv_point_precise_t) { to->x - from->x, to->y - from->y };
}

/* `line` measured as its points are now; the square roots only when a delta moved. */
/* @cost O(pts) per call; pts <= n_alloc */
static const flow_kept_t *flow_path_measure(const line_draw_t *line)
{
    flow_kept_t *kept = line->x->flow_kept;
    bool same = kept->points == line->n;
    for (uint8_t index = 0; same && index + 1 < line->n; index++) {
        lv_point_precise_t delta = flow_segment_delta(line, index);
        same = kept->segment[index].delta.x == delta.x && kept->segment[index].delta.y == delta.y;
    }
    if (same) return kept;
    double walked = 0, across, down;
    for (uint8_t index = 0; index + 1 < line->n; index++) {
        flow_segment_t *segment = &kept->segment[index];
        segment->length = line_seg_len(line, index, &across, &down);
        segment->delta = flow_segment_delta(line, index);
        segment->end = walked += segment->length;
    }
    kept->points = line->n;
    kept->placed = 0;
    return kept;
}

static double flow_path_length(const flow_kept_t *path)
{
    return path->segment[path->points - 2].end;
}

/* line_point_at() over the kept segments: the segment its walk stops on, by bisecting the ends, and its arithmetic. */
/* @cost O(pts) per call; pts <= n_alloc; log pts but past a run of segments of no length */
static void flow_path_point(const line_draw_t *line, const flow_kept_t *path, double target, lv_point_precise_t *out)
{
    *out = line->pt[0];
    uint8_t low = 0, high = (uint8_t) (line->n - 2);   /* the first segment ending at or past target, else the last */
    while (low < high) {
        uint8_t middle = (uint8_t) ((low + high) / 2);
        if (path->segment[middle].end >= target) high = middle;
        else low = (uint8_t) (middle + 1);
    }
    for (uint8_t index = low; index + 1 < line->n; index++) {   /* as the walk, past a segment of no length */
        const flow_segment_t *segment = &path->segment[index];
        if (segment->length <= 0) continue;
        double fraction = (target - (index ? path->segment[index - 1].end : 0)) / segment->length;
        fraction = fraction < 0 ? 0 : fraction > 1 ? 1 : fraction;
        out->x = (lv_value_precise_t) (line->pt[index].x + (double) segment->delta.x * fraction);
        out->y = (lv_value_precise_t) (line->pt[index].y + (double) segment->delta.y * fraction);
        return;
    }
}

#if !LUMILANG_RECORDS   /* no line_flow_point without an object build */
/* A point at `t` (0..1) of the way along the polyline BY LENGTH, so a kinked
 * path spaces its dots by distance and not by vertex: on a flow line, the walk
 * its discs are placed by. @req UI-36 */
/* @cost O(pts) per call; pts <= n_alloc */
static void line_flow_point(const line_draw_t *ld, double t, lv_point_precise_t *out)
{
    out->x = 0;
    out->y = 0;
    if (ld->n < 2) return;
    *out = ld->pt[0];
    if (ld->x->flow_kept) {
        const flow_kept_t *path = flow_path_measure(ld);
        double total = flow_path_length(path);
        if (total > 0) flow_path_point(ld, path, t * total, out);
        return;
    }
    double total = line_path_len(ld);
    if (total > 0) line_point_at(ld, t * total, out);
}
#endif

/* What a flow paints this frame, or false for a flow that paints nothing -
 * the shared preamble of the paint and of the animation's own invalidation,
 * so the two read the same geometry rather than two copies of it. */
/* @cost O(pts) per frame; pts <= n_alloc */
static bool line_flow_geometry(const line_draw_t *line, const flow_kept_t **path, int32_t *radius, uint8_t *count)
{
    if (!line->flow_active || line->x->flow_loop_ms == 0 || line->n < 2 || !line->x->flow_kept)
        return false;
    *path = flow_path_measure(line);
    double length = flow_path_length(*path);
    if (length <= 0) return false;
    *radius = line_flow_dot_r(line);
    *count = line_flow_shown(line, length, *radius);
    return *count != 0;
}

/* Particle `particle` of `count`, `loops` (phase / loop) into the animation, as a fraction of the path. */
static double line_flow_at(double loops, uint8_t particle, uint8_t count)
{
    double along = loops + (double) particle / count;
    return along - (long) along;
}

static int32_t line_flow_disc_radius(int32_t radius, uint8_t which)
{
    return (LUMILANG_FLOW_TRAIL_PCT[which] * radius + 50) / 100;
}

/* Disc `which` of the trail behind a particle `along` the path: where it lands
 * and how strongly. THE ONE PLACE A DISC IS PLACED - the paint fills what this
 * returns and the animation marks it, so the rectangle and the pixels cannot
 * drift apart. @req UI-39 */
/* @cost O(pts) per disc; pts <= n_alloc */
static void line_flow_disc(const line_draw_t *line, double along, uint8_t which, const flow_kept_t *path,
                           int32_t radius, flow_disc_t *out)
{
    double length = flow_path_length(path), distance = along * length - (double) (which * radius);
    out->on = distance >= 0 && line_flow_disc_radius(radius, which) >= 1;
    if (!out->on) return;
    lv_point_precise_t point;
    flow_path_point(line, path, distance, &point);
    out->opacity = (uint8_t) ((uint32_t) LUMILANG_FLOW_TRAIL_OPA[which] * line_flow_fade(distance / length) / 255u);
    out->x = (int32_t) point.x;
    out->y = (int32_t) point.y;
}

static void line_flow_disc_area(const flow_disc_t *disc, uint8_t which, int32_t radius, lv_area_t *out)
{
    int32_t reach = line_flow_disc_radius(radius, which);
    *out = (lv_area_t) { disc->x - reach, disc->y - reach, disc->x + reach, disc->y + reach };
}

/* Every particle's trail at `phase_ms`, LUMILANG_FLOW_TRAIL discs each: the kept discs when they are of this phase on
 * the line as it is now, else placed again over them. */
/* @cost O(dots x pts) per call; dots <= LUMILANG_FLOW_COUNT_MAX x LUMILANG_FLOW_TRAIL, pts <= n_alloc */
static const flow_disc_t *line_flow_discs(const line_draw_t *line, const flow_kept_t *path, int32_t radius,
                                          uint8_t count, uint32_t phase_ms)
{
    flow_kept_t *kept = line->x->flow_kept;
    flow_disc_t *disc = (flow_disc_t *) (kept->segment + line->n_alloc - 1);
    lv_point_precise_t origin = line->pt[0];
    if (kept->placed == count && kept->at_ms == phase_ms && kept->at_radius == radius
        && kept->at_loop == line->x->flow_loop_ms && kept->origin.x == origin.x && kept->origin.y == origin.y)
        return disc;
    double loops = (double) phase_ms / (double) line->x->flow_loop_ms;
    for (uint8_t particle = 0; particle < count; particle++) {
        double along = line_flow_at(loops, particle, count);
        for (uint8_t which = 0; which < LUMILANG_FLOW_TRAIL; which++)
            line_flow_disc(line, along, which, path, radius, &disc[particle * LUMILANG_FLOW_TRAIL + which]);
    }
    kept->placed = count;
    kept->origin = origin;
    kept->at_radius = radius;
    kept->at_ms = phase_ms;
    kept->at_loop = line->x->flow_loop_ms;
    return disc;
}

/* The rectangle one particle's trail occupies, in the line's own coordinates: a superset of what the paint fills (a
 * fully faded disc is inside it), the side to be wrong on. */
/* @cost O(1) per call; bounded: trail <= LUMILANG_FLOW_TRAIL discs */
static bool line_flow_trail_area(const flow_disc_t *trail, int32_t radius, lv_area_t *out)
{
    bool any = false;
    for (uint8_t which = 0; which < LUMILANG_FLOW_TRAIL; which++) {
        if (!trail[which].on) continue;
        lv_area_t area;
        line_flow_disc_area(&trail[which], which, radius, &area);
        if (!any) { *out = area; any = true; continue; }
        area_join(out, &area);
    }
    return any;
}

/* @cost O(dots x pts) per draw; dots <= LUMILANG_FLOW_COUNT_MAX x LUMILANG_FLOW_TRAIL, pts <= n_alloc */
static void line_flow_draw(line_draw_t *line, lv_layer_t *layer, const lv_area_t *area, lv_opa_t opacity)
{
    const flow_kept_t *path;
    int32_t r;
    uint8_t n;
    if (!line_flow_geometry(line, &path, &r, &n)) return;
    const flow_disc_t *disc = line_flow_discs(line, path, r, n, line->x->flow_phase_ms);
    lv_draw_rect_dsc_t rdsc;
    lv_draw_rect_dsc_init(&rdsc);
    rdsc.bg_color = line->color;
    rdsc.radius = LV_RADIUS_CIRCLE;
    for (uint8_t index = 0; index < n * LUMILANG_FLOW_TRAIL; index++) {
        /* Mixed only below cover: LV_OPA_MIX2(a, 255) is a - 1. */
        const lv_opa_t disc_opacity = opacity < LV_OPA_MAX ? LV_OPA_MIX2(disc[index].opacity, opacity) : disc[index].opacity;
        if (!disc[index].on || disc_opacity == 0) continue;
        lv_area_t place;
        line_flow_disc_area(&disc[index], index % LUMILANG_FLOW_TRAIL, r, &place);
        rdsc.bg_opa = disc_opacity;
        place.x1 += area->x1; place.x2 += area->x1;
        place.y1 += area->y1; place.y2 += area->y1;
        lv_draw_rect(layer, &rdsc, &place);
    }
    line->x->flow_painted_ms = line->x->flow_phase_ms;
}

/* What keeps a copy of what lies under a line whose dots move (lumilang_cache.inc sets it); NULL keeps none. */
static void (*s_flow_moving)(lv_obj_t *line);

#if LUMILANG_RECORDS
/* What a flow on a line with no object (a record's, lumilang_tree_shapes.inc) asks of the tree parts above this one;
 * lumilang.c fills the table. @req CI-31 */
typedef struct {
    void (*box)(const line_draw_t *line, lv_area_t *box);               /* tree_line_box() */
    void (*repaint)(const line_draw_t *line, const lv_area_t *area);    /* tree_line_repaint(): `area` of the screen; NULL: all the line paints */
} flow_hooks_t;
static const flow_hooks_t s_flow_hooks;

/* lv_obj_invalidate_area() of the line's object, lv_obj_invalidate() for NULL; or its record's repaint. */
/* @cost O(1) per call; bounded: a record's repaint (s_flow_hooks.repaint) finds its tree among the few alive and marks one area */
static void flow_repaint(const line_draw_t *ld, const lv_area_t *area)
{
    if (!ld->self) s_flow_hooks.repaint(ld, area);
    else if (area) lv_obj_invalidate_area(ld->self, area);
    else lv_obj_invalidate(ld->self);
}
#endif

/* The rail does not move; the dots do. Invalidating the line's own box -
 * which a routed connector fills - repainted most of the screen for the
 * fraction of a percent that changed, so each dot marks only where it was
 * painted and where it is going. A line with no drawable flow keeps the
 * full invalidate. @req UI-36 @req UI-39 */
/* @cost O(dots x pts) per frame; dots <= LUMILANG_FLOW_COUNT_MAX x LUMILANG_FLOW_TRAIL, pts <= n_alloc */
static void line_flow_anim_exec_cb(void *var, int32_t v)
{
    line_draw_t *ld = (line_draw_t *) var;
    uint32_t painted = ld->x->flow_painted_ms;
    ld->x->flow_phase_ms = (uint32_t) v;
    const flow_kept_t *path;
    int32_t r;
    uint8_t n;
#if LUMILANG_RECORDS
    if (!line_flow_geometry(ld, &path, &r, &n)) { flow_repaint(ld, NULL); return; }
    if (s_flow_moving && ld->self) s_flow_moving(ld->self);   /* a dot's area blits what lies under the line */
    lv_area_t box, was[LUMILANG_FLOW_COUNT_MAX];
    if (ld->self) lv_obj_get_coords(ld->self, &box);
    else s_flow_hooks.box(ld, &box);
#else
    if (!line_flow_geometry(ld, &path, &r, &n)) { lv_obj_invalidate(ld->self); return; }
    if (s_flow_moving) s_flow_moving(ld->self);   /* a dot's area blits what lies under the line */
    lv_area_t box, was[LUMILANG_FLOW_COUNT_MAX];
    lv_obj_get_coords(ld->self, &box);
#endif
    /* All of the painted phase first: placing the new one overwrites the kept discs. */
    const flow_disc_t *disc = line_flow_discs(ld, path, r, n, painted);
    bool had[LUMILANG_FLOW_COUNT_MAX];
    for (uint8_t particle = 0; particle < n; particle++)
        had[particle] = line_flow_trail_area(&disc[particle * LUMILANG_FLOW_TRAIL], r, &was[particle]);
    disc = line_flow_discs(ld, path, r, n, ld->x->flow_phase_ms);
    for (uint8_t particle = 0; particle < n; particle++) {
        lv_area_t now, *mark = &was[particle];
        bool going = line_flow_trail_area(&disc[particle * LUMILANG_FLOW_TRAIL], r, &now);
        if (!had[particle] && !going) continue;
        if (!had[particle]) {
            *mark = now;
        } else if (going) {
            /* One mark per particle, not two: every extra invalid area costs
             * a whole extra render pass, and this callback repaints the rail
             * inside each of them. */
            area_join(mark, &now);
        }
        mark->x1 += box.x1; mark->x2 += box.x1;
        mark->y1 += box.y1; mark->y2 += box.y1;
#if LUMILANG_RECORDS
        flow_repaint(ld, mark);
#else
        lv_obj_invalidate_area(ld->self, mark);
#endif
    }
}

/* One loop of `loop_ms`, forever (SPEC 9's ambient class never settles); an unchanged loop is no retune. The phase
 * carries over as a fraction of the loop, rounded, not floored: a live value retunes often enough for flooring to lose
 * ~300 ms in 200 retunes (test_flow_continuity.js). `whole` false: the caller repaints the line's own box. @req UI-36 */
static void line_flow_retime(line_draw_t *ld, uint32_t loop_ms, bool whole)
{
    if (loop_ms == ld->x->flow_loop_ms) return;
    _Static_assert(LUMILANG_FLOW_LOOP_MS_MIN <= 46340 && LUMILANG_FLOW_LOOP_MS_MAX <= 46340, "a phase under two loops times a loop must fit uint32");
    uint32_t phase = ld->x->flow_loop_ms ? (ld->x->flow_phase_ms * loop_ms + ld->x->flow_loop_ms / 2) / ld->x->flow_loop_ms : 0;
    ld->x->flow_loop_ms = loop_ms;
    ld->x->flow_phase_ms = loop_ms ? phase % loop_ms : 0;
    lv_anim_delete(ld, line_flow_anim_exec_cb);
    /* Retuning changes the scale flow_painted_ms is expressed in, so the
     * next frame's erase rectangle would be read off a stale phase. One
     * full invalidate settles it - a retune is a state patch, not a frame. */
#if LUMILANG_RECORDS
    if (whole) flow_repaint(ld, NULL);
#else
    if (whole) lv_obj_invalidate(ld->self);
#endif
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
    int32_t m = span <= 0 || v >= ld->x->flow_max ? 1000 : v <= ld->x->flow_min ? 0 : lumim_scale_truncated(1000, v - ld->x->flow_min, span);
    ld->x->flow_mag = (uint16_t) m;
    return ld->x->flow_mag == 0 ? 0
         : lumilang_motion_flow_loop_ms(lumilang_theme_cfg()->display, ld->x->flow_mag);
}

static void line_flow_init(line_draw_t *line, uint8_t count, bound_range_t range, int32_t reading)
{
    line->flow_active = true;
    line->x->flow_count = count;
    line->x->flow_min = range.min;
    line->x->flow_max = range.max;
    line_flow_keep(line);
    line_flow_run(line, line_flow_loop_for(line, reading));
}
