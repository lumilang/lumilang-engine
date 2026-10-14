/* A `line`'s pixels: fill and stroke, clipping, the draw callback and its style.
 * A part of lumilang.c. */
#ifndef LUMILANG_AMALGAMATION
#error "lumilang_line_draw.inc is a part of lumilang.c, not a unit of its own"
#endif

/* A box's `clip` for one draw of its line, into `storage`; NULL when it has none or no row buffer (drawn unclipped). @req UI-48 */
static rast_clip_t *line_fill_clip_build(rast_clip_t *storage, int32_t clip_r, const lv_area_t *clip_rect)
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

static void line_fill_clip_free(rast_clip_t *clip)
{
    if (!clip) return;
    lv_draw_sw_mask_free_param(&clip->mp);
    lv_free(clip->buf);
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

/* lvmock has no layer buffer: it records a stroke as the line LVGL would draw. */
/* @cost O(rows x w) per segment; rows <= 40 per band, w <= 800 px */
static void line_seg(lv_layer_t *layer, lv_point_precise_t a, lv_point_precise_t b,
                     lv_color_t color, lv_opa_t opa, int32_t width, bool round, rast_clip_t *clip)
{
#ifdef LUMILANG_LVGL_MOCK
    (void) clip;
    lv_draw_line_dsc_t dsc;
    lv_draw_line_dsc_init(&dsc);
    dsc.p1 = a;
    dsc.p2 = b;
    dsc.color = color;
    dsc.opa = opa;
    dsc.width = width;
    dsc.round_start = round;
    dsc.round_end = round;
    lv_draw_line(layer, &dsc);
#else
    rast_stroke(layer, a, b, width, color, opa, round, clip);
#endif
}

/* One segment per `step`, through the caller's `clip` when the shape is closed. */
/* @cost O(pts x rows x w) per draw; pts <= 32, rows <= 40, w <= 800; bounded: pts <= 32 per line */
static void line_draw_segments(line_draw_t *ld, lv_layer_t *layer, const lv_area_t *area,
                                lv_color_t track, lv_opa_t opa, uint8_t step, rast_clip_t *clip)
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
            if (!on_left_or_right && !on_top_or_bottom)
                line_seg(layer, (lv_point_precise_t) { x1, y1 }, (lv_point_precise_t) { x2, y2 },
                         track, opa, ld->width, false, clip);
            continue;
        }
        line_seg(layer, (lv_point_precise_t) { x1, y1 }, (lv_point_precise_t) { x2, y2 },
                 track, opa, ld->width, true, NULL);
    }
}

/* A closed outline of whole-pixel points, in one pass with soft edges, under its box's `clip` if any. @req UI-48 @req UI-93 */
/* @cost O(rows x (pts + w)) per draw; rows <= 40, w <= 800; bounded: pts <= 32 per polygon */
static void line_fill_abs(lv_layer_t *layer, const lv_point_precise_t *pt, uint8_t n, lv_color_t color, lv_opa_t opa,
                          rast_clip_t *clip, uint32_t snap)
{
    rast_pt_t fx[LUMILANG_LINE_MAX_POINTS];
    for (uint8_t i = 0; i < n; i++) fx[i] = (rast_pt_t) { (int32_t) pt[i].x * RAST_PX, (int32_t) pt[i].y * RAST_PX };
    rast_fill(layer, fx, n, color, opa, snap, clip);
}

/* @cost O(rows x (pts + w)) per draw; as line_fill_abs */
static void line_fill(const line_draw_t *ld, lv_layer_t *layer, const lv_area_t *area, rast_clip_t *clip,
                      lv_opa_t opa, uint32_t snap)
{
    lv_point_precise_t abs_pt[LUMILANG_LINE_MAX_POINTS];
    for (uint8_t i = 0; i < ld->n; i++) {
        abs_pt[i].x = ld->pt[i].x + area->x1;
        abs_pt[i].y = ld->pt[i].y + area->y1;
    }
    line_fill_abs(layer, abs_pt, ld->n, ld->fill_color, opa, clip, snap);
}

/* Does anything this line paints reach the pass's clip? A band that misses
 * the points' box, grown by the stroke, cap and flow dot, draws nothing. */
/* @cost O(pts) per call; pts <= 32 */
static bool line_in_pass(const line_draw_t *ld, const lv_layer_t *layer, const lv_area_t *box)
{
    lv_area_t b = line_bounds(ld);
    line_paint_box(ld, box, &b, false);
    return line_area_clip(&b, &layer->_clip_area);
}

/* How far past its box a line paints: the stroke, a flow dot, a turn's reach. */
static int32_t line_ext_draw(const line_draw_t *line)
{
    const int32_t ext = LV_MAX(LUMILANG_LINE_EXT_DRAW, line->flow_active ? line_flow_dot_r(line) + 2 : 0);
    return line->turns ? line_turn_ext(line, ext) : ext;
}

/* @cost O(pts x rows x w) per draw; as line_draw_segments */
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
    rast_clip_t clip_storage;
    rast_clip_t *clip = line_fill_clip_build(&clip_storage, clip_r, clip_rect);
    /* Fill first, so the stroke draws on top of it. */
    if (ld->closed) line_fill(ld, layer, &area, clip, LV_OPA_COVER, 0);
    if (ld->stroke) line_draw_segments(ld, layer, &area, track, LV_OPA_COVER, step, clip);
    line_flow_draw(ld, layer, &area);
    line_fill_clip_free(clip);
    rast_release();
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
/* @cost O(1) per call; bounded: a node's keys */
static void apply_line_style_ld(ctx_t *c, line_draw_t *ld, lumiv_t st, lumiv_t when)
{
    lumiv_t v;
    lumiv_t w = patched_in(c, st, when, LUMIK_STROKE_WIDTH);
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_STROKE_COLOR))) ld->color = token_of(v);
    if (lumiv_ok(w)) ld->width = length_of(c, w, LUMIK_STROKE_WIDTH, "style", 0, LENGTH_MEAN);
    ld->stroke |= lumiv_ok(v) || lumiv_ok(w);
    /* A line never fills; a polygon always does. @req UI-50 */
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_FILL_COLOR)))
        ld->fill_color = token_of(v);
}

/* @cost O(1) per call; bounded: a node's keys */
static void apply_line_style(ctx_t *c, lv_obj_t *o, lumiv_t st, lumiv_t when)
{
    line_draw_t *ld = line_draw_of(o);
    if (ld) apply_line_style_ld(c, ld, st, when);
}
