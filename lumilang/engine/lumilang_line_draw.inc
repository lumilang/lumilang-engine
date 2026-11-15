/* A `line`'s pixels: fill and stroke, clipping and its style.
 * A part of lumilang.c. */
#ifndef LUMILANG_AMALGAMATION
#error "lumilang_line_draw.inc is a part of lumilang.c, not a unit of its own"
#endif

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

/* Every segment, through the caller's `clip` when the shape is closed. */
/* @cost O(pts x rows x w) per draw; pts <= 32, rows <= 40, w <= 800; bounded: pts <= 32 per line */
static void line_draw_segments(line_draw_t *ld, lv_layer_t *layer, const lv_area_t *area,
                                lv_color_t track, lv_opa_t opacity, rast_clip_t *clip)
{
    bool clip_strokes = clip && ld->closed;
    int32_t local_w = area->x2 - area->x1, local_h = area->y2 - area->y1;
    uint8_t segs = ld->closed ? ld->n : ld->n - 1;
    for (uint8_t segment = 0; segment < segs; segment++) {
        const lv_point_precise_t *start = &ld->pt[segment], *end = &ld->pt[(segment + 1) % ld->n];
        lv_value_precise_t x1 = start->x + area->x1, y1 = start->y + area->y1;
        lv_value_precise_t x2 = end->x + area->x1, y2 = end->y + area->y1;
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
            bool vertical_edge = start->x == end->x && (start->x == 0 || start->x == local_w);
            bool horizontal_edge = start->y == end->y && (start->y == 0 || start->y == local_h);
            if (!vertical_edge && !horizontal_edge)
                line_seg(layer, (lv_point_precise_t) { x1, y1 }, (lv_point_precise_t) { x2, y2 },
                         track, opacity, ld->width, false, clip);
            continue;
        }
        line_seg(layer, (lv_point_precise_t) { x1, y1 }, (lv_point_precise_t) { x2, y2 },
                 track, opacity, ld->width, true, NULL);
    }
}

/* A closed outline of whole-pixel points, in one pass with soft edges, under its box's `clip` if any. @req UI-48 @req UI-93 */
/* @cost O(rows x (pts + w)) per draw; rows <= 40, w <= 800; bounded: pts <= 32 per polygon */
static void line_fill_abs(lv_layer_t *layer, const lv_point_precise_t *pt, uint8_t n, lv_color_t color, lv_opa_t opa,
                          rast_clip_t *clip, uint32_t snap)
{
    rast_pt_t fx[LUMILANG_LINE_MAX_POINTS];
    for (uint8_t i = 0; i < n; i++) fx[i] = (rast_pt_t) { (int32_t) pt[i].x * RAST_PX, (int32_t) pt[i].y * RAST_PX };
    rast_fill(layer, fx, n, color, opa, snap, clip, 0);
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
/* @cost O(trees x hosts) per call; as line_turn_ext */
static int32_t line_ext_draw(const line_draw_t *line)
{
    const int32_t ext = LV_MAX(LUMILANG_LINE_EXT_DRAW, line->flow_active ? line_flow_dot_r(line) + 2 : 0);
    return line->turns ? line_turn_ext(line, ext) : ext;
}

/* @cost O(pts x rows x w) per draw; as line_draw_segments */
static void line_draw_in(line_draw_t *ld, lv_layer_t *layer, const lv_area_t *area, lv_opa_t opacity, int32_t clip_r,
                         const lv_area_t *clip_rect)
{
    line_settle(ld);
    if (ld->n < 2 || !line_in_pass(ld, layer, area) || opacity <= LV_OPA_MIN) return;
    lv_color_t track = line_track_color(ld);
    /* Shared by the fill AND the stroke below (@req UI-48) - a segment
     * whose own stroke would otherwise run straight to the box's own SHARP
     * corner, past the fill's rounded edge, needs the identical clip. Built
     * ONCE here, not once per fill/stroke-segment call - line_fill_clip_build()
     * itself is a no-op (NULL) unless the parent box has an active `clip`. */
    rast_clip_t clip_storage;
    rast_clip_t *clip = line_fill_clip_build(&clip_storage, clip_r, clip_rect);
    /* Fill first, so the stroke draws on top of it. */
    if (ld->closed) line_fill(ld, layer, area, clip, opacity, 0);
    if (ld->stroke) line_draw_segments(ld, layer, area, track, opacity, clip);
    line_flow_draw(ld, layer, area, opacity);
    line_fill_clip_free(clip);
    rast_release();
}

/* One class's stroke colour and width and a polygon's fill, onto `ld`. @req UI-29 */
/* @cost O(1) per call; bounded: a node's keys */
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

/* Every class of `node` laid over `line` in apply_styles()' order, the classes resolved anew so a picked class reads
 * the state: stroke colour and width, a polygon's fill. */
/* @cost O(classes) per call; classes <= 8 (LUMILANG_NODE_CLASSES), as apply_line_style_ld */
static void line_style_classes(ctx_t *c, line_draw_t *line, lumiv_t node)
{
    c->cls_valid = false;
    resolve_node_classes(c, node);
    for (int class_index = 0; class_index < c->n_cls; class_index++) {
        lumiv_t style = cls_node(c, class_index);
        apply_line_style_ld(c, line, style, lumiv_get(style, LUMIK_WHEN));
    }
}
