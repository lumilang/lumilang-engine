/* A `line`'s life: layout against the live box, the repaint it marks, settle,
 * trend push and free. A part of lumilang.c. */
#ifndef LUMILANG_AMALGAMATION
#error "lumilang_line_frame.inc is a part of lumilang.c, not a unit of its own"
#endif

#if LUMILANG_RECORDS
/* A line with no object is drawn from a record of the tree (lumilang_tree_shapes.inc), which answers its box. One line
 * code serves both. */
#define LINE_HOSTED(line) (!(line)->self)
/* What a hosted line asks of the tree parts above this one; lumilang.c fills the table. @req CI-31 */
typedef struct {
    void (*box)(const line_draw_t *line, lv_area_t *box);   /* tree_line_box() */
    void (*touch)(const line_draw_t *line);                 /* tree_line_touch() */
} line_hooks_t;
static const line_hooks_t s_line_hooks;

/* lv_obj_get_coords() of the line's object, or the box of the record that hosts it. */
/* @cost O(trees x hosts) per call; as s_line_hooks.box; O(1) with an object */
static void line_box(const line_draw_t *line, lv_area_t *box)
{
#if LUMILANG_RECORDS
    if (LINE_HOSTED(line)) { s_line_hooks.box(line, box); return; }
#endif
    lv_obj_get_coords(line->self, box);
}

/* The line's box as laid out: the object's size (its layout updated first), or its record's. */
/* @cost O(trees x hosts) per call; as line_box; O(1) with an object */
static void line_size(const line_draw_t *line, int32_t *width, int32_t *height)
{
    if (!LINE_HOSTED(line)) {
        *width = lv_obj_get_width(line->self);
        *height = lv_obj_get_height(line->self);
        return;
    }
    lv_area_t box;
    line_box(line, &box);
    *width = lv_area_get_width(&box);
    *height = lv_area_get_height(&box);
}

#endif
/* How far a line paints past its points: stroke, cap and flow dot (a fill's edge alone: its coverage pixel). */
LUMIV_INLINE int32_t line_paint_reach(const line_draw_t *ld, bool fill_edge)
{
    int32_t m = fill_edge ? 2 : LV_MAX(LUMILANG_LINE_EXT_DRAW, ld->width / 2 + 2);
    if (ld->flow_active) m = LV_MAX(m, line_flow_dot_r(ld) + 2);
    return LV_MAX(m, ld->shadow_reach);
}

/* Line-local bounds grown by line_paint_reach(), in screen pixels. */
static void line_paint_box(const line_draw_t *ld, const lv_area_t *box, lv_area_t *b, bool fill_edge)
{
    int32_t m = line_paint_reach(ld, fill_edge);
    b->x1 += box->x1 - m;
    b->x2 += box->x1 + m;
    b->y1 += box->y1 - m;
    b->y2 += box->y1 + m;
}

/* This frame's moved lines, as a few areas: each is a render pass, and one area round lines far apart redraws what lies
 * between them. */
#define LINE_DIRTY 4
static lv_area_t s_line_dirty[LINE_DIRTY];
static uint8_t s_n_line_dirty;

/* The pixels of `area`, a part of the screen (lumim_area_px()). */
static uint32_t line_area_px(const lv_area_t *area)
{
    return lumim_area_px((uint32_t) (area->x2 - area->x1 + 1), (uint32_t) (area->y2 - area->y1 + 1));
}

/* `a`'s part on the screen joined to the area it costs least to grow, where the join draws no more than the two apart;
 * else kept apart while there is room, else joined to the cheapest anyway. A frame's first area is kept whole and the
 * screen read only when a second is weighed against it: a part off the screen is never counted, so every count stays
 * in 32 bits. */
/* @cost O(1) per call; bounded: LINE_DIRTY areas */
static void line_dirty_add(const lv_area_t *a)
{
    if (!s_n_line_dirty) {
        s_line_dirty[s_n_line_dirty++] = *a;
        return;
    }
    lv_area_t seen = *a, screen = { 0, 0, lv_display_get_horizontal_resolution(NULL) - 1, lv_display_get_vertical_resolution(NULL) - 1 };
    if (!line_area_clip(&seen, &screen)) return;
    if (s_n_line_dirty == 1 && !line_area_clip(&s_line_dirty[0], &screen)) {   /* the first, kept whole, was off it */
        s_line_dirty[0] = seen;
        return;
    }
    int best = -1;
    int32_t best_growth = INT32_MAX;
    for (int i = 0; i < s_n_line_dirty; i++) {
        lv_area_t u = s_line_dirty[i];
        area_join(&u, &seen);
        int32_t growth = (int32_t) (line_area_px(&u) - line_area_px(&s_line_dirty[i])) - (int32_t) line_area_px(&seen);   /* u holds both: no wrap */
        if (growth < best_growth) { best_growth = growth; best = i; }
    }
    if (best >= 0 && (best_growth <= 0 || s_n_line_dirty == LINE_DIRTY)) area_join(&s_line_dirty[best], &seen);
    else s_line_dirty[s_n_line_dirty++] = seen;
}

/* At LV_EVENT_REFR_START, before LVGL reads its invalid areas. */
/* @cost O(areas) per frame; areas <= 4 (LINE_DIRTY) */
static void line_dirty_flush(void)
{
    s_inval_owned = true;   /* each line was told to a backdrop with its own area */
    for (uint8_t i = 0; i < s_n_line_dirty; i++) lv_obj_invalidate_area(lv_screen_active(), &s_line_dirty[i]);
    s_inval_owned = false;
    s_n_line_dirty = 0;
}

/* A line's points before a move: its bounds, and the points themselves while they fit. */
typedef struct {
    lv_area_t bounds;
    uint8_t n;   /* 0: too many to keep, the bounds alone say where it was */
    lv_point_precise_t pt[LUMILANG_LINE_MAX_POINTS];
} line_was_t;

/* @cost O(pts) per call; pts <= 32 */
static void line_was_take(const line_draw_t *ld, line_was_t *w)
{
    w->bounds = line_bounds(ld);
    w->n = ld->n <= LUMILANG_LINE_MAX_POINTS ? ld->n : 0;
    memcpy(w->pt, ld->pt, (size_t) w->n * sizeof w->pt[0]);
}

static void line_box_add(lv_area_t *a, bool *any, lv_point_precise_t p)
{
    lv_area_t q = { (int32_t) p.x, (int32_t) p.y, (int32_t) p.x, (int32_t) p.y };
    if (*any) area_join(a, &q);
    else *a = q;
    *any = true;
}

/* Whether q lies on the line through a and b. */
static bool line_on(lv_point_precise_t a, lv_point_precise_t b, lv_point_precise_t q)
{
    return (double) (b.x - a.x) * (double) (q.y - a.y) == (double) (b.y - a.y) * (double) (q.x - a.x);
}

/* Whether edge i-j moved; for a fill, along its own line sweeps nothing. */
static bool line_edge_moved(const line_draw_t *ld, const line_was_t *w, uint8_t i, uint8_t j, bool fill)
{
    if (!memcmp(&w->pt[i], &ld->pt[i], sizeof ld->pt[i]) && !memcmp(&w->pt[j], &ld->pt[j], sizeof ld->pt[j])) return false;
    return !fill || !line_on(w->pt[i], w->pt[j], ld->pt[i]) || !line_on(w->pt[i], w->pt[j], ld->pt[j]);
}

/* The edges whose ends moved, old and new. A fill's winding changes only inside the quads an edge sweeps (old edge,
 * new edge), and a quad on one line sweeps nothing; a stroke's segment changes inside its old and new box. */
/* @cost O(pts) per call; pts <= 32 */
static bool line_moved_box(const line_draw_t *ld, const line_was_t *w, lv_area_t *a)
{
    if (w->n != ld->n || ld->n < 2 || ld->flow_active || ld->shadow_reach) return false;   /* a shadow moves with every edge */
    uint8_t points = ld->n, edges = ld->closed ? points : points - 1;
    bool any = false, fill = ld->closed && !ld->stroke;
    for (uint8_t e = 0; e < edges; e++) {
        uint8_t from = e, to = (e + 1) % points;
        if (!line_edge_moved(ld, w, from, to, fill)) continue;
        line_box_add(a, &any, w->pt[from]);
        line_box_add(a, &any, w->pt[to]);
        line_box_add(a, &any, ld->pt[from]);
        line_box_add(a, &any, ld->pt[to]);
    }
    return any || fill;   /* a fill whose every quad is flat: nothing of it moved */
}

#if LUMILANG_RECORDS
/* A record's line has no object: the copies its record lies in hear of it, nothing hides it and no backdrop lies under it. */
/* @cost O(depth x surfs + trees x hosts) per repaint; as cache_touch, a record's as s_line_hooks.touch */
static void line_touched(const line_draw_t *ld) { if (ld->self) cache_touch(ld->self); else s_line_hooks.touch(ld); }
static bool line_seen(const line_draw_t *ld, lv_area_t *area) { return !ld->self || lv_obj_area_is_visible(ld->self, area); }
/* @cost O(backdrops x (depth + siblings)) per repaint; as bd_touch */
static void line_backdrop_touched(const line_draw_t *ld, const lv_area_t *area) { if (ld->self) bd_touch(ld->self, area); }
#endif

/* `was`: the points before the move; the new box alone leaves old pixels. @req UI-49 @req UI-92 */
/* @cost O(pts + depth x surfs) per frame; pts <= 32, depth and surfs as cache_touch */
static void line_repaint(line_draw_t *ld, const line_was_t *was, bool moved_pts, int *moved)
{
    if (!moved_pts) return;
    if (moved) (*moved)++;
#if LUMILANG_RECORDS
    line_touched(ld);
#else
    cache_touch(ld->self);   /* invalidated on the screen below, so a surface holding it hears it here */
#endif
    lv_area_t box, a = { 0, 0, -1, -1 };
    bool narrow = line_moved_box(ld, was, &a);
    if (narrow && a.x2 < a.x1) return;
    if (!narrow) {
        a = line_bounds(ld);
        area_join(&a, &was->bounds);
    }
#if LUMILANG_RECORDS
    line_box(ld, &box);
    line_paint_box(ld, &box, &a, narrow && ld->closed && !ld->stroke);
    if (!line_seen(ld, &a)) return;
    line_backdrop_touched(ld, &a);
#else
    lv_obj_get_coords(ld->self, &box);
    line_paint_box(ld, &box, &a, narrow && ld->closed && !ld->stroke);
    if (!lv_obj_area_is_visible(ld->self, &a)) return;
    bd_touch(ld->self, &a);
#endif
    /* Marked now as well, so a patch's own refresh draws it before the frame hook flushes the list. */
    s_inval_owned = true;
    if (!s_n_line_dirty) lv_obj_invalidate_area(lv_screen_active(), &a);
    s_inval_owned = false;
    line_dirty_add(&a);
}

#if LUMILANG_TEST_COUNTERS
static uint32_t s_layouts;   /* test-only: lumilang_layout_debug_count() */
#endif

/* pt[] against the box as laid out, into lay_w/lay_h: `points` resolve here, never at build, and again only once the box's
 * size has changed - however many passes LVGL took to settle it. @req UI-50 */
/* @cost O(ptx x instr) per patch; as line_pt_expr_apply */
static void line_layout(line_draw_t *ld)
{
#if LUMILANG_RECORDS
    int32_t w, h;
    line_size(ld, &w, &h);
#else
    int32_t w = lv_obj_get_width(ld->self), h = lv_obj_get_height(ld->self);
#endif
    if (w == ld->lay_w && h == ld->lay_h) return;
    ld->lay_w = w;
    ld->lay_h = h;
    LUMILANG_COUNT(s_layouts++);
    if (ld->projects && ld->pt_expr_resize)
        line_pt_expr_apply(ld, w, h, lv_tick_get(), NULL);
    else if (ld->projects)
        line_project(ld, w, h);
}

/* A turned corner reaches half the diagonal from the centre, past the box. */
/* @cost O(trees x hosts) per call; as line_size; O(1) with an object */
static int32_t line_turn_ext(const line_draw_t *ld, int32_t ext)
{
#if LUMILANG_RECORDS
    int32_t w, h;
    line_size(ld, &w, &h);
#else
    int32_t w = lv_obj_get_width(ld->self), h = lv_obj_get_height(ld->self);
#endif
    int32_t over = (int32_t) (vec_len(w, h) / 2) - box_short_side(w, h) / 2 + LUMILANG_LINE_EXT_DRAW;
    return LV_MAX(over, ext);
}

/* @req UI-43 - the tick-referencing trigger. One infinite lv_anim, the
 * exact pattern line_flow_run()/line_flow_anim_exec_cb() above already use:
 * `v` carries no meaning, every entry (tick-, binding- or geometry-
 * referencing) is simply recomputed together each frame, so a line with
 * any tick point never also gets an LUMIP_VALUE_LINE_POINTS patch entry
 * (lumilang_build.inc). */
/* @cost O(ptx x instr) per frame; as line_pt_expr_apply */
static void line_pt_expr_anim_exec_cb(void *var, int32_t v)
{
    (void) v;
    line_draw_t *ld = (line_draw_t *) var;
    line_layout(ld);
    line_was_t was;
    line_was_take(ld, &was);
    line_repaint(ld, &was, line_pt_expr_apply(ld, ld->lay_w, ld->lay_h, lv_tick_get(), NULL), NULL);
}

#if LUMILANG_RECORDS
/* The `repeat` instance the line was built in put into `c` (none outside one); what repeat_scope_swap() takes to
 * leave it. A later patch reads the line's binding names in that instance. @req UI-51 */
static repeat_scope_t line_scope_enter(const line_draw_t *ld, ctx_t *c)
{
    repeat_scope_t scope = { lumiv_ok(ld->repeat_binding), ld->repeat_i, 0, ld->repeat_binding };
    repeat_scope_swap(c, &scope);
    return scope;
}

/* A line's `{"expr":...}` points bound to a name but never `tick`, recomputed on a state patch in the line's
 * instance; what moved repaints. Never for a line that also references `tick`: line_pt_expr_run() covers it. @req UI-43 */
/* @cost O(ptx x instr) per patch; as line_pt_expr_apply */
static void line_points_patch(line_draw_t *ld, ctx_t *c, int *moved)
{
    line_layout(ld);
    repeat_scope_t scope = line_scope_enter(ld, c);
    line_was_t was;
    line_was_take(ld, &was);
    bool moved_pts = line_pt_expr_apply(ld, ld->lay_w, ld->lay_h, lv_tick_get(), c);
    repeat_scope_swap(c, &scope);
    line_repaint(ld, &was, moved_pts, moved);
}

/* `rotate` at `degrees`: the points turned again, what moved repainted. @req UI-50 */
/* @cost O(pts + trees x hosts) per patch; as line_project and line_layout */
static void line_rotate_set(line_draw_t *ld, float degrees, int *moved)
{
    if (!ld->projects || degrees == ld->rot) return;
    ld->rot = degrees;
    line_layout(ld);
    line_was_t was;
    line_was_take(ld, &was);
    line_repaint(ld, &was, line_project(ld, ld->lay_w, ld->lay_h), moved);
}

#endif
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
/* @cost O(ptx x instr) per patch; as line_pt_expr_apply */
static void line_settle(line_draw_t *ld)
{
    line_layout(ld);
    if (ld->trend_val && ld->x->trend_count >= 2) line_trend_points(ld, ld->lay_w, ld->lay_h);
}

/* One reading arrives: the oldest leaves. A repeated value is a real sample -
 * a flat trace means nothing changed, which is information. Never animated;
 * SPEC 9's `history` role is a step. @req UI-38 */
/* @cost O(trend + depth x surfs) per push; trend = a line's trend points <= 32, as line_repaint */
static void line_trend_push(line_draw_t *ld, int32_t v)
{
    if (!ld->trend_val || ld->x->trend_count < 2) return;
    for (uint8_t i = 1; i < ld->x->trend_count; i++) ld->trend_val[i - 1] = ld->trend_val[i];
    ld->trend_val[ld->x->trend_count - 1] = v;
    line_was_t was;
    line_was_take(ld, &was);
    /* Recomputed against the box as it is NOW rather than left for the paint:
     * a reader that asks where the trace runs between a patch and the next
     * frame must not be told where it ran before the sample arrived. */
#if LUMILANG_RECORDS
    int32_t w, h;
    line_size(ld, &w, &h);
    line_trend_points(ld, w, h);   /* as line_settle() places them; a record's line has no object */
#else
    line_trend_points(ld, lv_obj_get_width(ld->self), lv_obj_get_height(ld->self));   /* as line_settle() places them */
#endif
    /* Only where the trace ran and runs now: a box's empty rows above and below it paint nothing new. */
    line_repaint(ld, &was, was.n != ld->n || memcmp(was.pt, ld->pt, (size_t) ld->n * sizeof ld->pt[0]), NULL);
}

/* @cost O(ptx) per free; ptx <= 64 */
static void line_draw_free(line_draw_t *ld)
{
    if (!ld) return;
    if (ld->routed) route_unregister(ld);
    /* Both animations target `ld`, not the object LVGL's delete stops them on. @req UI-36 @req UI-43 */
    if (ld->flow_active) lv_anim_delete(ld, line_flow_anim_exec_cb);
    if (ld->pt_expr_tick) lv_anim_delete(ld, line_pt_expr_anim_exec_cb);
    free(ld->trend_val);
    free(ld->x->flow_kept);
    free(ld->pt_expr);
    free(ld);
}
