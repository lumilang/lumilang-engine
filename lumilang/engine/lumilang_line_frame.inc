/* A `line`'s life: layout against the live box, the repaint it marks, the frame
 * hook, settle, trend push and free. A part of lumilang.c. */
#ifndef LUMILANG_AMALGAMATION
#error "lumilang_line_frame.inc is a part of lumilang.c, not a unit of its own"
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
/* @cost O(pts) per frame; pts <= 32 */
static void line_repaint(line_draw_t *ld, const lv_area_t *was, bool moved_pts, int *moved)
{
    if (!moved_pts) return;
    if (moved) (*moved)++;
    cache_touch(ld->self);   /* invalidated on the screen below, so a surface holding it hears it here */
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

/* Once per frame, before LVGL reads its invalid areas: routes that moved are
 * re-taken, and this frame's moved lines become one invalid area. */
/* @cost O(routes x pts^2 + groups x shapes x ptx x instr) per frame; routes = connector lines, groups pended this frame */
static void line_frame_cb(lv_event_t *e)
{
    (void) e;
    shapes_snap_release();   /* masks a draw outside a refresh left */
    cache_refresh_start();
    lumilang_route_refresh();
    shapes_flush_pending();
    line_dirty_flush();
}

static void line_frame_ready_cb(lv_event_t *e)
{
    (void) e;
    shapes_snap_release();
}

/* Hooked once per render (render_tree()), on the display, which outlives every
 * screen but not always the hook: removing before adding stays idempotent when a
 * new display lands where the old one was. @req UI-37 */
static void line_frame_hook(void)
{
    lv_display_t *disp = lv_display_get_default();
    if (!disp) return;
    lv_display_remove_event_cb_with_user_data(disp, line_frame_cb, NULL);
    lv_display_remove_event_cb_with_user_data(disp, line_frame_ready_cb, NULL);
    lv_display_add_event_cb(disp, line_frame_cb, LV_EVENT_REFR_START, NULL);
    lv_display_add_event_cb(disp, line_frame_ready_cb, LV_EVENT_REFR_READY, NULL);
}

static uint32_t s_layouts;

/* pt[] against the box as laid out, into lay_w/lay_h: `points`, `needle`
 * and `ticks` resolve here, never at build, and again only once the box's
 * size has changed - however many passes LVGL took to settle it. @req UI-50 */
/* @cost O(ptx x instr) per patch; as line_pt_expr_apply */
static void line_layout(line_draw_t *ld)
{
    int32_t w = lv_obj_get_width(ld->self), h = lv_obj_get_height(ld->self);
    if (w == ld->lay_w && h == ld->lay_h) return;
    ld->lay_w = w;
    ld->lay_h = h;
    s_layouts++;
    if (ld->has_needle)
        line_needle_point(w, h, ld->x->n_min, ld->x->n_max, ld->x->n_from, ld->x->n_to,
                          ld->x->n_length, ld->x->cur_value, &ld->pt[0], &ld->pt[1]);
    else if (ld->projects && ld->pt_expr_resize)
        line_pt_expr_apply(ld, w, h, lv_tick_get(), line_pt_expr_tick_lookup, ld);
    else if (ld->projects)
        line_project(ld, w, h);
    else if (ld->paired && !ld->routed)
        line_ticks_place(ld, ld->lay_w, h);
}

/* A turned corner reaches half the diagonal from the centre, past the box. */
static int32_t line_turn_ext(const line_draw_t *ld, int32_t ext)
{
    int32_t w = lv_obj_get_width(ld->self), h = lv_obj_get_height(ld->self);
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
/* @cost O(ptx x instr) per patch; as line_pt_expr_apply */
static void line_settle(line_draw_t *ld)
{
    line_layout(ld);
    if (ld->trend_val && ld->x->trend_count >= 2) line_trend_points(ld, ld->lay_w, ld->lay_h);
}

/* One reading arrives: the oldest leaves. A repeated value is a real sample -
 * a flat trace means nothing changed, which is information. Never animated;
 * SPEC 9's `history` role is a step. @req UI-38 */
/* @cost O(trend) per push; trend = a line's trend points <= 32 */
static void line_trend_push(line_draw_t *ld, int32_t v)
{
    if (!ld->trend_val || ld->x->trend_count < 2) return;
    for (uint8_t i = 1; i < ld->x->trend_count; i++) ld->trend_val[i - 1] = ld->trend_val[i];
    ld->trend_val[ld->x->trend_count - 1] = v;
    /* Recomputed against the box as it is NOW rather than left for the paint:
     * a reader that asks where the trace runs between a patch and the next
     * frame must not be told where it ran before the sample arrived. */
    lv_area_t a;
    lv_obj_get_coords(ld->self, &a);
    line_trend_points(ld, a.x2 - a.x1, a.y2 - a.y1);
    lv_obj_invalidate(ld->self);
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
    /* References into the shared pool, freed when the last holder lets go. @req UI-44 */
    for (uint8_t k = 0; k < ld->n_pt_expr; k++) expr_pool_release(ld->pt_expr[k].pool);
    free(ld->pt_expr);
    free(ld);
}

/* @cost O(ptx) per delete; ptx <= 64 */
static void line_draw_delete_cb(lv_event_t *e)
{
    line_draw_free(lv_event_get_user_data(e));
}
