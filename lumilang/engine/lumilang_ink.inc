#pragma once
/* What a subtree paints, so a gate a patch tears down or builds repaints that, not its box: a full-screen `shapes`
 * group or container holding a few faces is a few faces of pixels. A part of lumilang.c. @req UI-92 */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

#ifndef LUMILANG_LVGL_MOCK
/* The gates built this patch and not yet laid out: what they invalidate is dropped, and their ink told once laid out. */
#define FRESH_MAX 16
static lv_obj_t *s_fresh[FRESH_MAX];
static uint8_t s_n_fresh;

/* What a laid-out group's shapes paint inside `in`, on the screen, as up to four areas; false before its first layout. */
/* @cost O(shapes x pts) per call; shapes <= 1024, pts <= 32; bounded: a run's instances count among the 1024 */
/* Out of line: its shape_t and points would otherwise ride every level of subtree_ink()'s recursion. */
static __attribute__((noinline)) bool shapes_ink(const shapes_t *g, const lv_area_t *in, shapes_dirty_t *u)
{
    if (g->lay_w < 0) return false;
    lv_area_t cc;
    lv_obj_get_content_coords(g->obj, &cc);
    for (uint16_t k = 0; k < g->n; k++) {
        const shapes_rep_t *run = g->run_count && !(g->ord[k] & ORD_DYN) ? record_run(g, &g->st[g->ord[k]]) : NULL;
        for (uint32_t instance = 0, count = run ? run_instances(run) : 1u; instance < count; instance++) {   /* a run: each of its instances */
            shape_t one;
            shape_ld_t b;
            shape_t *sh = shape_load(g, k, &one, &b);
            if (run && !run_place(g, run, &g->st[g->ord[k]], sh, instance)) return false;   /* read per frame: not known */
            if (!run && !(g->ord[k] & ORD_DYN)) record_place(g, g->ord[k], sh);
            lv_area_t a;
            if (sh->vis && (a = area_on_screen(&sh->drawn, &cc), line_area_clip(&a, in))) dirty_add(u, &a);
        }
    }
    return true;
}

/* The boxes of a parent's texts inside `in`, as a child's are added. */
/* @cost O(runs) per call; runs <= TEXT_RUNS_MAX; bounded: dirty_add merges into at most four areas */
static void runs_ink(const text_runs_t *runs, const lv_area_t *within, shapes_dirty_t *dirty)
{
    for (int run_index = 0; runs && run_index < runs->count; run_index++) {
        lv_area_t box;
        run_area(runs, &runs->run[run_index], &box);
        if (line_area_clip(&box, within)) dirty_add(dirty, &box);
    }
}

/* Drawn off its box by a transform or a translation: LVGL's transformed area, not what this file can bound. */
static bool ink_transformed(lv_obj_t *o)
{
    return transformed(o) || lv_obj_get_style_translate_x(o, LV_PART_MAIN) || lv_obj_get_style_translate_y(o, LV_PART_MAIN);
}

/* Whether `o` paints anything itself: another class, its style, a draw hook (a group's own is its shapes; its texts'
 * are its runs', subtree_ink() adds them), a scrollbar. */
static bool ink_paints_self(lv_obj_t *o, const shapes_t *g)
{
    lv_area_t hor, ver;
    lv_obj_get_scrollbar_area(o, &hor, &ver);
    return !lv_obj_check_type(o, &lv_obj_class) || style_paints(o) || (!g && draw_hooked_but(o, text_runs_event))
        || lv_area_get_size(&hor) > 0 || lv_area_get_size(&ver) > 0;
}

/* `o`'s pixels inside `clip`, added to `*u`: a node drawing nothing itself (a plain lv_obj, untransformed, no
 * scrollbar) is what its children and shapes paint, anything else its draw area. False: not known, use the box. */
/* @cost O(nodes + shapes x pts) per call; the subtree, depth <= 14 (LUMILANG_MAX_DEPTH) */
static bool subtree_ink(lv_obj_t *o, const lv_area_t *clip, shapes_dirty_t *u)
{
    if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN)) return true;
    lv_area_t box;
    obj_draw_area(o, &box);
    if (!line_area_clip(&box, clip)) return true;
    if (ink_transformed(o)) return false;
    shapes_t *g = shapes_of(o);
    if (ink_paints_self(o, g)) {
        dirty_add(u, &box);
        return true;
    }
    lv_area_t in = *clip;   /* its children are clipped to its box, unless they may overflow it */
    if (!lv_obj_has_flag(o, LV_OBJ_FLAG_OVERFLOW_VISIBLE)) {
        lv_obj_get_coords(o, &in);
        if (!line_area_clip(&in, clip)) return true;
    }
    if (g && !shapes_ink(g, &in, u)) return false;
    for (uint32_t i = 0, n = lv_obj_get_child_count(o); i < n; i++)
        if (!subtree_ink(lv_obj_get_child(o, (int32_t) i), &in, u)) return false;
    runs_ink(text_runs_of(o), &in, u);
    return true;
}

/* `o`'s ink on the screen, up to four areas (none: it paints nothing); false when not known. */
/* @cost O(nodes + shapes x pts) per call; as subtree_ink */
static bool node_ink(lv_obj_t *o, shapes_dirty_t *u)
{
    lv_display_t *d = lv_obj_get_display(o);
    lv_area_t scr = { 0, 0, lv_display_get_horizontal_resolution(d) - 1, lv_display_get_vertical_resolution(d) - 1 };
    u->n = 0;
    return subtree_ink(o, &scr, u);
}

/* What `node_ink()` found, invalidated through `parent`. */
/* @cost O(areas) per call; areas <= 4 (LUMILANG_SHAPES_DIRTY) */
static void ink_tell(lv_obj_t *parent, const shapes_dirty_t *u)
{
    for (int k = 0; k < u->n; k++) lv_obj_invalidate_area(parent, &u->a[k]);
}

/* @cost O(fresh x depth) per invalidation while a gate built this patch awaits its layout; fresh <= 16 */
static bool in_fresh(const lv_obj_t *o)
{
    for (; o; o = lv_obj_get_parent(o))
        for (uint8_t i = 0; i < s_n_fresh; i++)
            if (s_fresh[i] == o) return true;
    return false;
}

/* patches/lvgl/0003's hook: what a cache hears, and an invalidation inside a fresh gate dropped. */
/* @cost O(depth x surfs + fresh x depth) per invalidation; as cache_inval and in_fresh */
static bool inval_hook(const lv_obj_t *o)
{
    if (s_cache_heard) cache_inval(o);
    return !s_n_fresh || !in_fresh(o);
}

static void inval_hook_set(void)
{
    lv_obj_invalidate_hook = s_cache_heard || s_n_fresh ? inval_hook : NULL;
}

static void fresh_gone_cb(lv_event_t *e);

/* Entry `i` forgotten; `told`: its object is being deleted, and LVGL drops its callbacks itself. */
static void fresh_drop(uint8_t i, bool told)
{
    if (!told) lv_obj_remove_event_cb_with_user_data(s_fresh[i], fresh_gone_cb, &s_fresh[0]);
    s_fresh[i] = s_fresh[--s_n_fresh];
    inval_hook_set();
}

/* A fresh gate deleted before its layout: forgotten, it never drew. */
/* @cost O(fresh) per delete; fresh <= 16 */
static void fresh_gone_cb(lv_event_t *e)
{
    lv_obj_t *o = lv_event_get_target(e);
    for (uint8_t i = 0; i < s_n_fresh; i++)
        if (s_fresh[i] == o) { fresh_drop(i, true); return; }
}

/* A gate just built: told by its ink once laid out (fresh_flush()); past FRESH_MAX, by its box now. */
static void fresh_add(lv_obj_t *o)
{
    if (s_n_fresh == FRESH_MAX || !lv_obj_add_event_cb(o, fresh_gone_cb, LV_EVENT_DELETE, &s_fresh[0])) {
        lv_obj_invalidate(o);
        return;
    }
    s_fresh[s_n_fresh++] = o;
    inval_hook_set();
    lv_display_t *d = lv_obj_get_display(o);
    if (d) lv_display_send_event(d, LV_EVENT_REFR_REQUEST, NULL);   /* nothing else may wake the paused refresh timer */
}

/* The fresh gates laid out and invalidated by what they paint. After a patch's layout, and at LV_EVENT_REFR_START. */
/* @cost O(fresh x (nodes + shapes x pts)) per call; fresh <= 16 */
static void fresh_flush(void)
{
    while (s_n_fresh) {
        lv_obj_t *o = s_fresh[s_n_fresh - 1];
        lv_obj_update_layout(o);   /* its screen's, a no-op once laid out */
        fresh_drop((uint8_t) (s_n_fresh - 1), false);
        shapes_dirty_t u;
        if (!node_ink(o, &u)) lv_obj_invalidate(o);
        else ink_tell(lv_obj_get_parent(o), &u);
    }
}

/* `o` deleted, its parent told what it painted rather than its box. */
/* @cost O(nodes + shapes x pts) per delete; as node_ink */
static void ink_delete(lv_obj_t *o)
{
    shapes_dirty_t u;
    lv_obj_t *parent = lv_obj_get_parent(o);
    if (!parent || !node_ink(o, &u)) {
        lv_obj_delete(o);
        return;
    }
    lv_display_t *d = lv_obj_get_display(o);
    bool was = lv_display_is_invalidation_enabled(d);
    lv_display_enable_invalidation(d, false);
    lv_obj_delete(o);
    lv_display_enable_invalidation(d, was);
    ink_tell(parent, &u);
    lv_obj_scrollbar_invalidate(parent);
}
/* `o` hidden or shown with LVGL's invalidation of its box off: hidden, its ink is told now; shown, once laid out. */
/* @cost O(nodes + shapes x pts) per hide; as node_ink */
static void ink_set_hidden(lv_obj_t *o, bool hidden)
{
    shapes_dirty_t u;
    lv_obj_t *parent = lv_obj_get_parent(o);
    bool told = parent && (!hidden || node_ink(o, &u));
    lv_display_t *d = lv_obj_get_display(o);
    bool was = lv_display_is_invalidation_enabled(d);
    if (told) lv_display_enable_invalidation(d, false);
    if (hidden) lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_remove_flag(o, LV_OBJ_FLAG_HIDDEN);
    if (!told) return;
    lv_display_enable_invalidation(d, was);
    if (hidden) ink_tell(parent, &u);
    else fresh_add(o);
}
#else
static void ink_set_hidden(lv_obj_t *o, bool hidden)
{
    if (hidden) lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_remove_flag(o, LV_OBJ_FLAG_HIDDEN);
}
static void fresh_add(lv_obj_t *o) { lv_obj_invalidate(o); }
static void fresh_flush(void) {}
static void ink_delete(lv_obj_t *o) { lv_obj_delete(o); }
#endif
