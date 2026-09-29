#pragma once
/* Painting a `line`: its layout against the live box, the repaint it marks,
 * the fill and stroke, and its style. A part of lumilang.c. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* Line-local bounds grown by stroke, cap and flow dot, in screen pixels. */
static void line_paint_box(const line_draw_t *ld, const lv_area_t *box, lv_area_t *b)
{
    int32_t m = LV_MAX(LUMILANG_LINE_EXT_DRAW, ld->width / 2 + 2);
    if (ld->flow_active) m = LV_MAX(m, line_flow_dot_r(ld) + 2);
    b->x1 += box->x1 - m;
    b->x2 += box->x1 + m;
    b->y1 += box->y1 - m;
    b->y2 += box->y1 + m;
}

/* This frame's moved lines, as one area: each invalid area is a whole render pass. */
static lv_area_t s_line_dirty;
static bool s_line_dirty_any;

/* At LV_EVENT_REFR_START, before LVGL reads its invalid areas. */
static void line_dirty_flush(void)
{
    if (!s_line_dirty_any) return;
    s_line_dirty_any = false;
    lv_obj_invalidate_area(lv_screen_active(), &s_line_dirty);
}

/* `was`: the points' bounds before the move; the new box alone leaves old pixels. @req UI-49 */
static void line_repaint(line_draw_t *ld, const lv_area_t *was, bool moved_pts, int *moved)
{
    if (!moved_pts) return;
    if (moved) (*moved)++;
    lv_area_t box, a = line_bounds(ld);
    lv_obj_get_coords(ld->self, &box);
    area_join(&a, was);
    line_paint_box(ld, &box, &a);
    if (!lv_obj_area_is_visible(ld->self, &a)) return;
    if (s_line_dirty_any) {
        area_join(&s_line_dirty, &a);
        return;
    }
    lv_obj_invalidate_area(lv_screen_active(), &a);
    s_line_dirty = a;
    s_line_dirty_any = true;
}

/* A turned corner reaches half the diagonal from the centre, past the box. */
static int32_t line_turn_ext(const line_draw_t *ld, int32_t ext)
{
    int32_t w = lv_obj_get_width(ld->self), h = lv_obj_get_height(ld->self);
    int32_t over = (int32_t) (vec_len(w, h) / 2) - box_short_side(w, h) / 2 + LUMILANG_LINE_EXT_DRAW;
    return over > ext ? over : ext;
}

/* Once per frame, before LVGL reads its invalid areas: routes that moved are
 * re-taken, and this frame's moved lines become one invalid area. */
static void line_frame_cb(lv_event_t *e)
{
    (void) e;
    lumilang_route_refresh();
    shapes_flush_pending();
    line_dirty_flush();
}

/* Hooked once per render (render_tree()), on the display, which outlives every
 * screen but not always the hook: removing before adding stays idempotent when a
 * new display lands where the old one was. @req UI-37 */
static void line_frame_hook(void)
{
    lv_display_t *disp = lv_display_get_default();
    if (!disp) return;
    lv_display_remove_event_cb_with_user_data(disp, line_frame_cb, NULL);
    lv_display_add_event_cb(disp, line_frame_cb, LV_EVENT_REFR_START, NULL);
}

static uint32_t s_layouts;

uint32_t lumilang_layout_debug_count(void) { return s_layouts; }

/* pt[] against the box as laid out, into lay_w/lay_h: `points`, `needle`
 * and `ticks` resolve here, never at build, and again only once the box's
 * size has changed - however many passes LVGL took to settle it. @req UI-50 */
static void line_layout(line_draw_t *ld)
{
    int32_t w = lv_obj_get_width(ld->self), h = lv_obj_get_height(ld->self);
    if (w == ld->lay_w && h == ld->lay_h) return;
    ld->lay_w = w;
    ld->lay_h = h;
    s_layouts++;
    if (ld->has_needle)
        line_needle_point(w, h, ld->n_min, ld->n_max, ld->n_from, ld->n_to,
                          ld->n_length, ld->cur_value, &ld->pt[0], &ld->pt[1]);
    else if (ld->projects && ld->pt_expr_resize)
        line_pt_expr_apply(ld, w, h, lv_tick_get(), line_pt_expr_tick_lookup, ld);
    else if (ld->projects)
        line_project(ld, w, h);
    else if (ld->paired && !ld->routed)
        line_ticks_place(ld, w, h);
}

/* @req UI-43 - the tick-referencing trigger. One infinite lv_anim, the
 * exact pattern line_flow_run()/line_flow_anim_exec_cb() above already use:
 * `v` carries no meaning, every entry (tick-, binding- or geometry-
 * referencing) is simply recomputed together each frame, so a line with
 * any tick point never also gets an LUMIP_VALUE_LINE_POINTS patch entry
 * (lumilang_build.inc). */
static void line_pt_expr_anim_exec_cb(void *var, int32_t v)
{
    (void) v;
    line_draw_t *ld = (line_draw_t *) var;
    line_layout(ld);
    lv_area_t was = line_bounds(ld);
    line_repaint(ld, &was, line_pt_expr_apply(ld, ld->lay_w, ld->lay_h, lv_tick_get(),
                                              line_pt_expr_tick_lookup, ld), NULL);
}

/* One infinite anim calling `cb(var)` every frame; `v` carries nothing. */
static void anim_every_frame(void *var, lv_anim_exec_xcb_t cb)
{
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, var);
    lv_anim_set_exec_cb(&a, cb);
    lv_anim_set_values(&a, 0, 1000);
    lv_anim_set_duration(&a, 1000);
    lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
    /* Started mid-build, before the box is laid out. @req UI-43 */
    lv_anim_set_early_apply(&a, false);
    lv_anim_start(&a);
}

static void line_pt_expr_run(line_draw_t *ld)
{
    ld->pt_expr_tick = true;
    anim_every_frame(ld, line_pt_expr_anim_exec_cb);
}

/* pt[] as the box stands now: laid out, and a trend's samples placed on it. */
static void line_settle(line_draw_t *ld)
{
    line_layout(ld);
    if (ld->trend_val && ld->trend_count >= 2) line_trend_points(ld, ld->lay_w, ld->lay_h);
}

/* One reading arrives: the oldest leaves. A repeated value is a real sample -
 * a flat trace means nothing changed, which is information. Never animated;
 * SPEC 9's `history` role is a step. @req UI-38 */
static void line_trend_push(line_draw_t *ld, int32_t v)
{
    if (!ld->trend_val || ld->trend_count < 2) return;
    for (uint8_t i = 1; i < ld->trend_count; i++) ld->trend_val[i - 1] = ld->trend_val[i];
    ld->trend_val[ld->trend_count - 1] = v;
    /* Recomputed against the box as it is NOW rather than left for the paint:
     * a reader that asks where the trace runs between a patch and the next
     * frame must not be told where it ran before the sample arrived. */
    lv_area_t a;
    lv_obj_get_coords(ld->self, &a);
    line_trend_points(ld, a.x2 - a.x1, a.y2 - a.y1);
    lv_obj_invalidate(ld->self);
}

static void line_draw_free(line_draw_t *ld);

static void free_line_draw(lv_event_t *e)
{
    line_draw_free(lv_event_get_user_data(e));
}

static void line_draw_free(line_draw_t *ld)
{
    if (!ld) return;
    if (ld->routed) route_unregister(ld);
    /* Both animations target `ld`, not the object LVGL's delete stops them on. @req UI-36 @req UI-43 */
    if (ld->flow_active) lv_anim_delete(ld, line_flow_anim_exec_cb);
    if (ld->pt_expr_tick) lv_anim_delete(ld, line_pt_expr_anim_exec_cb);
    free(ld->trend_val);
    /* References into the shared pool, freed when the last holder lets go. @req UI-44 */
    for (uint8_t k = 0; k < ld->n_pt_expr; k++) expr_pool_release(ld->pt_expr[k].pool);
    free(ld->pt_expr);
    free(ld);
}

/* A box's own `clip` (@req UI-48), built once per line redraw
 * (line_fill_clip_build()) and threaded through every fill/stroke call
 * that redraw issues: the box's own absolute rect and CLAMPED radius
 * (never past half the shorter side, LVGL's own lv_draw_sw_fill() clamp),
 * one already-`_init()`-ed lv_draw_sw_mask_radius_param_t (real LVGL builds
 * one exactly like this, once per rect - not per row or per call), and a
 * row-width `lv_opa_t` scratch buffer reused by every row every call draws,
 * freed once via line_fill_clip_free(). NULL: no clip, the unmasked path. */
typedef struct {
    lv_area_t rect;
    /* Same clamped value `mp` was `_init()`-ed with (line_fill_polygon()
     * sets both from one local `rout`, together) - kept as its own field
     * rather than read back off `mp` so line_fill_scanline()'s in-band test
     * never has to know `mp`'s real (LVGL-private) layout. */
    int32_t rout;
    lv_draw_sw_mask_radius_param_t mp;
    void *masks[2];
    lv_opa_t *buf;
} line_fill_clip_t;

/* [x0,x1) at row `y`, opaque - the one primitive both the masked and the
 * unmasked span-fill paths below draw a row through. */
static inline void fill_span(lv_layer_t *layer, const lv_draw_rect_dsc_t *rdsc,
                             int32_t x0, int32_t x1, int32_t y)
{
    lv_area_t r = { x0, y, x1 - 1, y };
    lv_draw_rect(layer, rdsc, &r);
}

/* Same, at a given opacity - `d` is the caller's own mutable copy of the
 * fill's descriptor, so an unmasked row (line_fill_scanline's `rdsc`, shared
 * and read-only) never takes this arm. */
static inline void fill_span_opa(lv_layer_t *layer, lv_draw_rect_dsc_t *d,
                                 int32_t x0, int32_t x1, int32_t y, lv_opa_t opa)
{
    d->bg_opa = opa;
    fill_span(layer, d, x0, x1, y);
}

/* One span inside the clip's corner band. `lv_draw_sw_mask_apply()` is
 * LVGL's own per-scanline antialiasing (verified against real LVGL 9.4.0
 * source); this draws its result back out through the ordinary public
 * `lv_draw_rect()` this file already uses elsewhere - one call per
 * contiguous opaque run, one 1px call per partially-covered edge pixel,
 * none for a transparent one. No hand-rolled antialiasing here, only
 * LVGL's own. @req UI-48 */
static void line_fill_span_clipped(lv_layer_t *layer, const lv_draw_rect_dsc_t *rdsc,
                                   line_fill_clip_t *clip, int32_t x0, int32_t x1,
                                   int32_t y)
{
    /* `clip->buf` is malloc'd to the clip rect's own width (line_fill_polygon
     * below); [x0,x1) is the FILL polygon's own scanline span, never
     * required to sit inside that rect - clamp before it ever becomes a
     * buffer length, or a wave whose points reach outside its own box
     * overruns the mask row. */
    if (x0 < clip->rect.x1) x0 = clip->rect.x1;
    if (x1 > clip->rect.x2 + 1) x1 = clip->rect.x2 + 1;
    if (x1 <= x0) return;
    int32_t len = x1 - x0;
    /* lv_draw_sw_mask_apply()'s own contract (lv_draw_sw_mask.h): the buffer
     * it fills is composited INTO whatever is already there, not started
     * fresh - "should be initialized with 0xFF" - the same LV_OPA_COVER seed
     * real LVGL's own lv_draw_sw_fill() writes before every such call. */
    memset(clip->buf, LV_OPA_COVER, (size_t) len);
    lv_draw_sw_mask_res_t res = lv_draw_sw_mask_apply(clip->masks, clip->buf, x0, y, len);
    if (res == LV_DRAW_SW_MASK_RES_TRANSP) return;
    if (res != LV_DRAW_SW_MASK_RES_CHANGED) {
        fill_span(layer, rdsc, x0, x1, y);
        return;
    }
    lv_draw_rect_dsc_t d = *rdsc;
    int32_t run_start = -1;
    for (int32_t i = 0; i <= len; i++) {
        lv_opa_t o = i < len ? clip->buf[i] : 0;
        if (o >= LV_OPA_COVER) {
            if (run_start < 0) run_start = i;
            continue;
        }
        if (run_start >= 0) {
            fill_span_opa(layer, &d, x0 + run_start, x0 + i, y, LV_OPA_COVER);
            run_start = -1;
        }
        if (o > 0) fill_span_opa(layer, &d, x0 + i, x0 + i + 1, y, o);
    }
}

/* One row of an even-odd fill of `poly`, closing its last point to its first. @req UI-43 @req UI-48 */
static void line_fill_scanline(lv_layer_t *layer, const lv_draw_rect_dsc_t *rdsc,
                               const lv_point_precise_t *poly, uint8_t np, int32_t y,
                               line_fill_clip_t *clip, const lv_area_t *win)
{
    int32_t xs[LUMILANG_LINE_MAX_POINTS];
    uint8_t nx = 0;
    for (uint8_t i = 0; i < np; i++) {
        const lv_point_precise_t *a = &poly[i], *b = &poly[(i + 1) % np];
        if ((a->y <= y && b->y > y) || (b->y <= y && a->y > y))
            xs[nx++] = (int32_t) lround(a->x + (double) (y - a->y)
                                        / (b->y - a->y) * (b->x - a->x));
    }
    for (uint8_t i = 1; i < nx; i++) {
        int32_t v = xs[i]; uint8_t j = i;
        while (j > 0 && xs[j - 1] > v) { xs[j] = xs[j - 1]; j--; }
        xs[j] = v;
    }
    bool in_band = clip && (y < clip->rect.y1 + clip->rout || y > clip->rect.y2 - clip->rout);
    for (uint8_t i = 0; i + 1 < nx; i += 2) {
        int32_t x0 = LV_MAX(xs[i], win->x1), x1 = LV_MIN(xs[i + 1], win->x2 + 1);
        if (x1 <= x0) continue;
        if (!in_band) {
            fill_span(layer, rdsc, x0, x1, y);
            continue;
        }
        line_fill_span_clipped(layer, rdsc, clip, x0, x1, y);
    }
}

/* Builds a line_fill_clip_t once from a box's own `clip` radius/area
 * (line_draw_cb below), into caller-owned `storage` - NULL if `clip_r`<=0,
 * `clip_rect` is NULL, or the scratch row buffer can't be had (degrades to
 * unclipped, the same report-and-degrade shape build_line_points() uses).
 * One clipped line's own redraw issues several fill/stroke calls sharing
 * the identical `clip_r`/`clip_rect` - built ONCE here, not per call, the
 * same "once per rect" real LVGL itself pays. Free via
 * line_fill_clip_free() once the caller's whole draw is done. @req UI-48 */
static line_fill_clip_t *line_fill_clip_build(line_fill_clip_t *storage, int32_t clip_r,
                                              const lv_area_t *clip_rect)
{
    if (clip_r <= 0 || !clip_rect) return NULL;
    int32_t cw = clip_rect->x2 - clip_rect->x1 + 1;
    int32_t ch = clip_rect->y2 - clip_rect->y1 + 1;
    int32_t short_side = box_short_side(cw, ch);
    int32_t rout = clip_r > short_side / 2 ? short_side / 2 : clip_r;
    if (rout <= 0 || cw <= 0) return NULL;
    storage->buf = lv_malloc((size_t) cw);
    if (!storage->buf) return NULL;
    storage->rect = *clip_rect;
    storage->rout = rout;
    lv_draw_sw_mask_radius_init(&storage->mp, clip_rect, rout, false);
    storage->masks[0] = &storage->mp;
    storage->masks[1] = NULL;
    return storage;
}

static void line_fill_clip_free(line_fill_clip_t *clip)
{
    if (!clip) return;
    lv_draw_sw_mask_free_param(&clip->mp);
    lv_free(clip->buf);
}

/* `clip` is the caller's, built once per draw and never freed here; NULL is unclipped. @req UI-48 */
static void line_fill_polygon(lv_layer_t *layer, const lv_point_precise_t *pt,
                              uint8_t n, lv_color_t color, line_fill_clip_t *clip)
{
    if (n < 3) return;    /* nothing closes into an area below a line/point */
    lv_area_t win;
    line_pts_bounds(pt, n, &win);
    if (win.y2 <= win.y1) return;
    /* Spans are [x0,x1) over rows [y1,y2): the last column and row are exclusive. */
    win.x2--;
    win.y2--;
    /* `_clip_area` is lv_layer_t's field, not API: an LVGL bump may rename it. */
    if (!line_area_clip(&win, &layer->_clip_area)) return;

    lv_draw_rect_dsc_t rdsc;
    lv_draw_rect_dsc_init(&rdsc);
    rdsc.bg_color = color;
    rdsc.bg_opa = LV_OPA_COVER;

    for (int32_t y = win.y1; y <= win.y2; y++)
        line_fill_scanline(layer, &rdsc, pt, n, y, clip, &win);
}

/* One stroke segment, clipped like the fill (@req UI-48): `lv_draw_line()`
 * has no mask hook, so a clipped segment draws as its own thin rectangle
 * through line_fill_polygon()'s existing clip, not a second masking
 * mechanism. Fixes a real render defect: tank's wave stroke ran straight
 * to the box's own sharp corner regardless of `clip`, poking past the
 * fill's rounded edge at the tangent point. Square-capped (round caps
 * lost) - invisible for a closed polyline, whose segments already overlap
 * at shared points. `lv_draw_line()` is unchanged when `clip` is NULL. */
static void line_stroke_clipped(lv_layer_t *layer, lv_value_precise_t x1, lv_value_precise_t y1,
                                lv_value_precise_t x2, lv_value_precise_t y2,
                                int32_t width, lv_color_t color, line_fill_clip_t *clip)
{
    double dx = (double) (x2 - x1), dy = (double) (y2 - y1);
    double len = vec_len(dx, dy);
    if (len < 0.5) return;   /* a degenerate/zero-length segment draws nothing */
    double hw = width / 2.0;
    double ox = -dy / len * hw, oy = dx / len * hw;
    lv_point_precise_t quad[4] = {
        { (lv_value_precise_t) lround(x1 + ox), (lv_value_precise_t) lround(y1 + oy) },
        { (lv_value_precise_t) lround(x2 + ox), (lv_value_precise_t) lround(y2 + oy) },
        { (lv_value_precise_t) lround(x2 - ox), (lv_value_precise_t) lround(y2 - oy) },
        { (lv_value_precise_t) lround(x1 - ox), (lv_value_precise_t) lround(y1 - oy) },
    };
    line_fill_polygon(layer, quad, 4, color, clip);
}

/* `clip` lives on the PARENT box (LV_OBJ_FLAG_USER_3, set_clip_flag()) -
 * read here, the one place a fill is drawn, not relayed as ambient state.
 * `*rect_ptr`/`*out_area`: the PARENT's own absolute area, not assumed
 * equal to this line's box. Split out of line_draw_cb() (CCN gate). @req
 * UI-48 */
static int32_t line_fill_clip_of(lv_obj_t *line_obj, lv_area_t *out_area,
                                 const lv_area_t **rect_ptr)
{
    *rect_ptr = NULL;
    lv_obj_t *parent = lv_obj_get_parent(line_obj);
    if (!parent || !lv_obj_has_flag(parent, LV_OBJ_FLAG_USER_3)) return 0;
    int32_t r = lv_obj_get_style_radius(parent, LV_PART_MAIN);
    if (r > 0) {
        lv_obj_get_coords(parent, out_area);
        *rect_ptr = out_area;
    }
    return r;
}

static void line_seg(lv_layer_t *layer, lv_point_precise_t a, lv_point_precise_t b,
                     lv_color_t color, int32_t width, bool round)
{
    lv_draw_line_dsc_t dsc;
    lv_draw_line_dsc_init(&dsc);
    dsc.p1 = a;
    dsc.p2 = b;
    dsc.color = color;
    dsc.width = width;
    dsc.round_start = round;
    dsc.round_end = round;
    lv_draw_line(layer, &dsc);
}

/* One segment per `step`, through the caller's `clip` when the shape is closed. */
static void line_draw_segments(line_draw_t *ld, lv_layer_t *layer, const lv_area_t *area,
                                lv_color_t track, uint8_t step, line_fill_clip_t *clip)
{
    bool clip_strokes = clip && ld->closed;
    int32_t local_w = area->x2 - area->x1, local_h = area->y2 - area->y1;
    uint8_t segs = ld->closed ? ld->n : ld->n - 1;
    for (uint8_t i = 0; i < segs; i += step) {
        const lv_point_precise_t *p = &ld->pt[i], *q = &ld->pt[(i + 1) % ld->n];
        lv_value_precise_t x1 = p->x + area->x1, y1 = p->y + area->y1;
        lv_value_precise_t x2 = q->x + area->x1, y2 = q->y + area->y1;
        if (clip_strokes) {
            /* A segment whose endpoints share an x of 0/box-width or a y of
             * 0/box-height (the line's own local coords) runs exactly along
             * the box's own edge - already painted by the fill polygon's
             * boundary there, by construction, not by list position.
             * Stroking it too double-composites the same clip-masked pixel,
             * oversaturating past the box's own (single-pass) border
             * antialiasing at the corner tip. Geometric so any segment that
             * hugs the edge is caught, and a genuinely angled one still
             * gets its stroke. research/ui48-corner-apex-defect.md has the
             * traced numbers. @req UI-48 */
            bool on_left_or_right = p->x == q->x && (p->x == 0 || p->x == local_w);
            bool on_top_or_bottom = p->y == q->y && (p->y == 0 || p->y == local_h);
            if (!on_left_or_right && !on_top_or_bottom) {
                line_stroke_clipped(layer, x1, y1, x2, y2, ld->width, track, clip);
            }
            continue;
        }
        line_seg(layer, (lv_point_precise_t) { x1, y1 }, (lv_point_precise_t) { x2, y2 },
                 track, ld->width, true);
    }
}

/* One antialiased draw task where the scanline fill issues a row each. @req UI-50 */
static void line_fill_triangle(lv_layer_t *layer, const lv_point_precise_t *pt, lv_color_t color)
{
    /* Zero area still paints an antialiased hairline; the scanline fill paints nothing. */
    if ((int64_t) (pt[1].x - pt[0].x) * (pt[2].y - pt[0].y)
        == (int64_t) (pt[1].y - pt[0].y) * (pt[2].x - pt[0].x)) return;
    lv_draw_triangle_dsc_t d;
    lv_draw_triangle_dsc_init(&d);
    memcpy(d.p, pt, sizeof d.p);
    d.color = color;
    d.opa = LV_OPA_COVER;
    lv_draw_triangle(layer, &d);
}

/* Stopgap for the scanline fill's stair-steps; the fix is per-row coverage in a custom draw task, #859. @req UI-50 */
static void line_fill_edges(lv_layer_t *layer, const lv_point_precise_t *pt, uint8_t n, lv_color_t color)
{
    lv_area_t keep = layer->_clip_area;
    for (uint8_t i = 0; i < n; i++) {
        lv_point_precise_t a = pt[i], b = pt[(i + 1) % n];
        lv_area_t seg = { (int32_t) LV_MIN(a.x, b.x), (int32_t) LV_MIN(a.y, b.y),
                          (int32_t) LV_MAX(a.x, b.x), (int32_t) LV_MAX(a.y, b.y) };
        if (!line_area_clip(&seg, &keep)) continue;
        /* LVGL 9.6 culls a 1 px line on this box but paints past it, so unclipped a band seam differs from a full redraw. */
        layer->_clip_area = seg;
        line_seg(layer, a, b, color, 1, false);
    }
    layer->_clip_area = keep;
}

/* A clipped triangle stays on the scanline fill, the only path that honours `clip`. @req UI-43 @req UI-50 */
static void line_fill(const line_draw_t *ld, lv_layer_t *layer, const lv_area_t *area, line_fill_clip_t *clip)
{
    lv_point_precise_t abs_pt[LUMILANG_LINE_MAX_POINTS];
    for (uint8_t i = 0; i < ld->n; i++) {
        abs_pt[i].x = ld->pt[i].x + area->x1;
        abs_pt[i].y = ld->pt[i].y + area->y1;
    }
    bool smooth = !clip && ld->n == 3;
    if (smooth) line_fill_triangle(layer, abs_pt, ld->fill_color);
    else line_fill_polygon(layer, abs_pt, ld->n, ld->fill_color, clip);
    if (!smooth && !clip && !ld->stroke) line_fill_edges(layer, abs_pt, ld->n, ld->fill_color);
}

/* Does anything this line paints reach the pass's clip? A band that misses
 * the points' box, grown by the stroke, cap and flow dot, draws nothing. */
static bool line_in_pass(const line_draw_t *ld, const lv_layer_t *layer, const lv_area_t *box)
{
    lv_area_t b = line_bounds(ld);
    line_paint_box(ld, box, &b);
    return line_area_clip(&b, &layer->_clip_area);
}

/* How far past its box a line paints: the stroke, a flow dot, a turn's reach. */
static int32_t line_ext_draw(const line_draw_t *line)
{
    const int32_t ext = LV_MAX(LUMILANG_LINE_EXT_DRAW, line->flow_active ? line_flow_dot_r(line) + 2 : 0);
    return line->turns ? line_turn_ext(line, ext) : ext;
}

static void line_draw_cb(lv_event_t *e)
{
    line_draw_t *ld = lv_event_get_user_data(e);
    if (!ld) return;
    if (lv_event_get_code(e) == LV_EVENT_REFR_EXT_DRAW_SIZE) {
        lv_event_set_ext_draw_size(e, line_ext_draw(ld));
        return;
    }
    /* Not on SIZE_CHANGED, which LVGL may send more than once while a layout settles. */
    line_settle(ld);
    if (ld->n < 2) return;
    lv_layer_t *layer = lv_event_get_layer(e);
    /* lv_draw_line() draws in the LAYER's own coordinates, not the object's
     * local ones - ld->pt[] is stored local (percentages of the box, the
     * document's own coordinate system, SPEC.md's "device owns layout"), so
     * the object's own absolute position is added here, at paint time, the
     * same fact lv_example_bar_6.c's lv_obj_get_coords() call is for. */
    lv_area_t area;
    lv_obj_get_coords(lv_event_get_target_obj(e), &area);
    /* `points` (and `needle`, always exactly 2) is a connected polyline -
     * i to i+1, every i. `ticks` (ld->paired) is n/2 disjoint segments -
     * 0-1, 2-3, ... - so consecutive marks are never joined into a zigzag.
     * @req UI-32 */
    if (!line_in_pass(ld, layer, &area)) return;
    uint8_t step = ld->paired ? 2 : 1;
    lv_color_t track = line_track_color(ld);
    /* Shared by the fill AND the stroke below (@req UI-48) - a segment
     * whose own stroke would otherwise run straight to the box's own SHARP
     * corner, past the fill's rounded edge, needs the identical clip. Built
     * ONCE here, not once per fill/stroke-segment call - line_fill_clip_build()
     * itself is a no-op (NULL) unless the parent box has an active `clip`. */
    lv_area_t clip_area;
    const lv_area_t *clip_rect;
    int32_t clip_r = line_fill_clip_of(lv_event_get_target_obj(e), &clip_area, &clip_rect);
    line_fill_clip_t clip_storage;
    line_fill_clip_t *clip = line_fill_clip_build(&clip_storage, clip_r, clip_rect);
    /* Fill first, so the stroke draws on top of it. */
    if (ld->closed) line_fill(ld, layer, &area, clip);
    if (ld->stroke) line_draw_segments(ld, layer, &area, track, step, clip);
    line_flow_draw(ld, layer, &area);
    line_fill_clip_free(clip);
}

/* A line's draw state is its draw callback's user_data: the object's own user
 * data already holds the node's `id`. */
static line_draw_t *line_draw_of(lv_obj_t *o)
{
    return event_user_data(o, line_draw_cb);
}

/* Not guarded by lv_obj_check_type(): a bare lv_obj is indistinguishable by
 * class from a box/row/spacer now, so "is this a line" is "did build() ever
 * register line_draw_cb on it", exactly what line_draw_of() answers - the
 * label build() centres inside a `button` or `arc` carrying `text` runs
 * through this same apply_style_obj() call and finds none. @req UI-29 */
static void apply_line_style_ld(ctx_t *c, line_draw_t *ld, lumiv_t st, lumiv_t when)
{
    lumiv_t v;
    lumiv_t w = patched_in(c, st, when, LUMIK_STROKE_WIDTH);
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_STROKE_COLOR))) ld->color = token_of(v);
    if (lumiv_ok(w)) ld->width = length_of(c, w, LUMIK_STROKE_WIDTH, "style", 0);
    ld->stroke |= lumiv_ok(v) || lumiv_ok(w);
    /* A line never fills; a polygon always does. @req UI-50 */
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_FILL_COLOR)))
        ld->fill_color = token_of(v);
}

static void apply_line_style(ctx_t *c, lv_obj_t *o, lumiv_t st, lumiv_t when)
{
    line_draw_t *ld = line_draw_of(o);
    if (ld) apply_line_style_ld(c, ld, st, when);
}

bool lumilang_line_flow_point(lv_obj_t *line, int permille, int32_t *x, int32_t *y)
{
    line_draw_t *ld = line_draw_of(line);
    if (!ld) return false;
    line_settle(ld);
    lv_point_precise_t p;
    line_flow_point(ld, permille / 1000.0, &p);
    *x = (int32_t) p.x;
    *y = (int32_t) p.y;
    return true;
}

/* line_flow_run()'s own phase_ms/loop_ms, for a caller checking that a
 * resumed session keeps a flow continuous rather than inferring it from
 * pixels (test_flow_continuity.js). False with no active flow. @req UI-36 */
bool lumilang_line_flow_state(lv_obj_t *line, uint32_t *phase_ms, uint32_t *loop_ms)
{
    const line_draw_t *ld = line_draw_of(line);
    if (!ld || !ld->flow_active) return false;
    *phase_ms = ld->flow_phase_ms;
    *loop_ms = ld->flow_loop_ms;
    return true;
}
