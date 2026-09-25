#pragma once
/* What a style class paints onto a widget, and the
 * style-refresh batching a build runs inside.
 *
 * A PART OF panel/main/lumilang.c, #included by it and never compiled on its own:
 * every symbol here is `static` and stays that way. `#pragma once` and the
 * guard below are what say so - a part reached any other way is a link-time
 * pile of duplicate symbols, and this turns that into one error here. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* --------------------------------------------------------------- styles --- */

/* Depth is a tint, and a panel with no `surface2` has none. The substitute is a
 * hairline, put on HERE because a document that had to know its panel would not
 * be a LumiLang document. Skipped if the document set a border. @req UI-11 */
static void hairline_if_no_ladder(const ctx_t *c, lv_obj_t *o, lumiv_t st,
                                  lumiv_t when, int bg_vocab)
{
    if (lumilang_theme_has_ladder()) return;
    if (bg_vocab == LUMIVV_FREE || bg_vocab == LUMIVV_HEX) return;
    if (bg_vocab == LUMIVV_BG) return;                  /* the page is not a card */
    /* A button with `text` gets its style applied twice, to the button and to
     * the label build() makes for it - so without this every digit gets a
     * frame. */
    if (lv_obj_check_type(o, &lv_label_class)) return;
    if (lumiv_ok(st) && lumiv_ok(patched_in(c, st, when, LUMIK_BORDER_W))) return;
    lv_obj_set_style_border_width(o, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(o, lumilang_token("outline"), LV_PART_MAIN);
    lv_obj_set_style_border_opa(o, LV_OPA_COVER, LV_PART_MAIN);
}

/* One list, so the writer below and count_ignored_styles() cannot disagree
 * about what a class may say. lumilang/test_lumilang.py holds them equal. @req UI-19
 */
static const unsigned char STYLE_PAINT_ID[] = {
    LUMIK_BG, LUMIK_BG_TO, LUMIK_BG_AXIS, LUMIK_COLOR, LUMIK_BORDER, LUMIK_BORDER_W, LUMIK_RADIUS,
    LUMIK_PAD, LUMIK_OPA, LUMIK_FONT,
    LUMIK_ARC_COLOR, LUMIK_ARC_BG, LUMIK_ARC_W, LUMIK_ARC_FROM, LUMIK_ARC_TO, LUMIK_ARC_KNOB,
    LUMIK_ARC_MODE,
    LUMIK_SCALE_COLOR, LUMIK_SCALE_W, LUMIK_SCALE_TICK_LEN,
    LUMIK_LINE_COLOR, LUMIK_LINE_W, LUMIK_FILL_COLOR,
};
#define N_STYLE_PAINT (sizeof(STYLE_PAINT_ID) / sizeof(STYLE_PAINT_ID[0]))

/* A class key that is neither paint nor layout: read into the build context
 * and inherited by the subtree, costing no lv_style_t property at all - which
 * is why it is not in STYLE_PAINT_ID, whose length IS lumilangcheck's pool
 * arithmetic. @req UI-37 */
static const unsigned char STYLE_CTX_ID[] = {
    LUMIK_ROUTE_GAP, LUMIK_CLIP,
};
#define N_STYLE_CTX (sizeof(STYLE_CTX_ID) / sizeof(STYLE_CTX_ID[0]))

static bool is_style_paint_key(int key)
{
    for (unsigned i = 0; i < N_STYLE_PAINT; i++)
        if (STYLE_PAINT_ID[i] == key) return true;
    for (unsigned i = 0; i < N_STYLE_CTX; i++)
        if (STYLE_CTX_ID[i] == key) return true;
    return false;
}

/* ONE SWEEP, not two independent ends, and `from` == `to` is the whole
 * circle. LVGL cannot say that as a pair of background angles - it reads an
 * equal pair as a zero-length arc and draws nothing - so the full ring, the
 * shape v1 could not express at all, is spelled here as a 0..360 sweep
 * rotated to where the document said it starts. Reading the other end back
 * off the widget is what lets one class state `arc_from` and a later one
 * `arc_to`. @req UI-26 */
static void apply_arc_sweep(ctx_t *c, lv_obj_t *o, lumiv_t st, lumiv_t when)
{
    lumiv_t from = patched_in(c, st, when, LUMIK_ARC_FROM);
    lumiv_t to   = patched_in(c, st, when, LUMIK_ARC_TO);
    if (!lumiv_ok(from) && !lumiv_ok(to)) return;
    int a = lumiv_is_num(from) ? lumiv_int(from, 0)
                            : (int) lv_arc_get_bg_angle_start(o);
    int b = lumiv_is_num(to)   ? lumiv_int(to, 0)
                            : (int) lv_arc_get_bg_angle_end(o);
    if (a == b) {
        lv_arc_set_bg_angles(o, 0, 360);
        lv_arc_set_rotation(o, a);
    } else {
        lv_arc_set_bg_angles(o, a, b);
    }
}

/* An arc's stroke is not its background: LVGL paints the track into
 * LV_PART_MAIN and the swept part into LV_PART_INDICATOR, and
 * lv_theme_default reaches both directly - which is why build() has to seed
 * them and why a class could not reach them at all until now.
 *
 * GUARDED ON THE CLASS, not skipped when absent: apply_styles() runs the SAME
 * class over the label build() centres inside an `arc` carrying `text`, and
 * an arc property written onto that label would paint nothing and still cost
 * the pool a style property. @req UI-26 */
static void apply_arc_style(ctx_t *c, lv_obj_t *o, lumiv_t st, lumiv_t when)
{
    if (!lv_obj_check_type(o, &lv_arc_class)) return;
    lumiv_t v;
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_ARC_COLOR)))
        lv_obj_set_style_arc_color(o, token_of(v), LV_PART_INDICATOR);
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_ARC_BG)))
        lv_obj_set_style_arc_color(o, token_of(v), LV_PART_MAIN);
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_ARC_W))) {
        int32_t aw = length_of(c, v, LUMIK_ARC_W, "style", 0);
        lv_obj_set_style_arc_width(o, aw, LV_PART_MAIN);
        lv_obj_set_style_arc_width(o, aw, LV_PART_INDICATOR);
    }
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_ARC_KNOB)) && !lumiv_is_true(v))
        lv_obj_set_style_bg_opa(o, LV_OPA_TRANSP, LV_PART_KNOB);

    apply_arc_sweep(c, o, st, when);

    /* After the angles: lv_arc_set_mode() recomputes the indicator off the
     * background sweep it finds, so a mode set first would be set against the
     * old one. */
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_ARC_MODE))) {
        int m = lumiv_vocab(v);
        lv_arc_set_mode(o, m == LUMIVV_REVERSE     ? LV_ARC_MODE_REVERSE
                         : m == LUMIVV_SYMMETRICAL ? LV_ARC_MODE_SYMMETRICAL
                                                : LV_ARC_MODE_NORMAL);
    }
}

/* A scale has no lit/unlit split the way an arc does - it draws ticks, not a
 * swept fill - so one colour and one weight cover the ring and every tick.
 * LV_PART_MAIN reads `line_color`/`line_width` in a linear mode and
 * `arc_color`/`arc_width` in a round one (lv_scale.c's own draw code, read
 * at the vendored commit); both are set so the property means the same
 * thing whichever `scale_mode` the node picked. @req UI-31 */
static void apply_scale_style(ctx_t *c, lv_obj_t *o, lumiv_t st, lumiv_t when)
{
    if (!lv_obj_check_type(o, &lv_scale_class)) return;
    lumiv_t v;
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_SCALE_COLOR))) {
        lv_color_t col = token_of(v);
        lv_obj_set_style_line_color(o, col, LV_PART_MAIN);
        lv_obj_set_style_arc_color(o, col, LV_PART_MAIN);
        lv_obj_set_style_line_color(o, col, LV_PART_INDICATOR);
        lv_obj_set_style_line_color(o, col, LV_PART_ITEMS);
    }
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_SCALE_W))) {
        int32_t w = length_of(c, v, LUMIK_SCALE_W, "style", 0);
        lv_obj_set_style_arc_width(o, w, LV_PART_MAIN);
        lv_obj_set_style_line_width(o, w, LV_PART_MAIN);
        lv_obj_set_style_line_width(o, w, LV_PART_INDICATOR);
        lv_obj_set_style_line_width(o, w, LV_PART_ITEMS);
    }
    /* Minor ticks at three fifths of the major length - a fixed ratio, not a
     * second document property, so the parameter set the budget prices stays
     * closed (SPEC.md's scale section). */
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_SCALE_TICK_LEN))) {
        int32_t len = length_of(c, v, LUMIK_SCALE_TICK_LEN, "style", 0);
        lv_obj_set_style_length(o, len, LV_PART_INDICATOR);
        lv_obj_set_style_length(o, len * 3 / 5, LV_PART_ITEMS);
    }
}

/* A `line` node's segments and stroke, read fresh on every LV_EVENT_DRAW_MAIN
 * rather than baked into an LVGL style: a plain lv_obj (lumilang_build.inc's
 * LUMIVV_LINE case) carries no line-drawing PART for a style to reach, so this
 * file draws it directly - the same primitive LVGL's own lv_scale.c uses for
 * its tick ring, and lv_example_bar_6.c documents on a bare lv_obj with no
 * custom lv_obj_class_t: one lv_draw_line() per segment inside
 * LV_EVENT_DRAW_MAIN. @req UI-29
 *
 * ONE OBJECT REGARDLESS OF SEGMENT COUNT - the pool cost this buys, the same
 * shape check_arc()'s own "an arc's sweep angle costs nothing extra" is: the
 * widget is what the pool pays for, not what it draws. A 60-segment tick ring
 * (the classical-clock composite, UI-30) costs one lv_obj, not sixty.
 *
 * 32, not 8: UI-32's `ticks` needs 2 points per segment, so a 12-tick
 * classical dial (24 points) fits with headroom for a 16-tick ring (the
 * schema's own cap). Still the hard ceiling `ticks`/`trend` validate
 * against, but no longer what every line node pays for: `pt[]` is a C99
 * flexible array member now (must stay the LAST field), one allocation
 * sized by `line_draw_init()` (lumilang_build.inc) to this node's own kind -
 * `n_alloc` is the real count, and every writer clamps against it, not
 * this macro. @req UI-32 */
#define LUMILANG_LINE_MAX_POINTS 32

/* `points`' own expanded-point cap (UI-43) - literal entries plus every
 * `each.count`, once expanded. Up from UI-43's flat 8 so an authored
 * anchor point and a generated run can share one budget (the worked
 * example in requirements/UI-43.md is 2 anchors + an 8-point `each`).
 * Matches `ticks`' own 16-mark cap, well inside LUMILANG_LINE_MAX_POINTS
 * (32). `lumilang/lumilangcheck.py` restates this number, because that file
 * cannot read this one. */
#define LUMILANG_POINTS_MAX_EXPANDED 16

/* --- lumiexpr interning pool (UI-44 part 2) ------------------------------
 * One compiled lumiexpr_t per distinct authored source string, refcounted,
 * freed at zero. Key is a COPY (a screen swap can build the replacement
 * document before the outgoing one's text is freed, so an entry may
 * outlive the text it matched). `s_route_head`'s own static-list shape,
 * but NO RESET: a sheet's render_tree() runs while the screen under it,
 * and its pool entries, are still live - only `expr_pool_release()`
 * (from `free_line_draw()`) may free one. Reasoning: UI-44.md. */
typedef struct expr_pool_entry_s {
    char       *src;      /* owned copy of the authored key, NUL-terminated */
    unsigned    src_len;
    lumiexpr_t     expr;      /* the one right-sized compile this entry owns */
    uint16_t    refcount;
    struct expr_pool_entry_s *next;
} expr_pool_entry_t;

static expr_pool_entry_t *s_expr_pool;

static expr_pool_entry_t *expr_pool_find(const char *src, unsigned len)
{
    for (expr_pool_entry_t *e = s_expr_pool; e; e = e->next)
        if (e->src_len == len && !memcmp(e->src, src, len)) return e;
    return NULL;
}

/* Intern `key`/`key_len` (the authored, pre-desugar source - the dedup
 * key) - `desugared`/`desugared_len` is compiled only on a miss. Returns
 * NULL on an allocation failure or a compile error (`*err_out` says
 * which, same enum `lumiexpr_compile()` already uses - LUMIEXPR_E_NOMEM covers
 * this entry's own allocation too, not just lumiexpr_compile()'s). A hit
 * bumps refcount and compiles nothing; a miss compiles once, inserts at
 * refcount 1. Every successful call - hit or miss - hands the caller
 * exactly one reference, released by `expr_pool_release()`. */
static expr_pool_entry_t *expr_pool_intern(const char *key, unsigned key_len,
                                           const char *desugared, unsigned desugared_len,
                                           lumiexpr_err_t *err_out)
{
    expr_pool_entry_t *e = expr_pool_find(key, key_len);
    if (e) {
        e->refcount++;
        if (err_out) *err_out = LUMIEXPR_OK;
        return e;
    }
    e = calloc(1, sizeof *e);
    if (!e) {
        if (err_out) *err_out = LUMIEXPR_E_NOMEM;
        return NULL;
    }
    e->src = malloc(key_len + 1u);
    if (!e->src) {
        free(e);
        if (err_out) *err_out = LUMIEXPR_E_NOMEM;
        return NULL;
    }
    memcpy(e->src, key, key_len);
    e->src[key_len] = '\0';
    e->src_len = key_len;
    lumiexpr_err_t err = lumiexpr_compile(desugared, desugared_len, &e->expr);
    if (err_out) *err_out = err;
    if (err != LUMIEXPR_OK) {
        free(e->src);
        free(e);
        return NULL;
    }
    e->refcount = 1;
    e->next = s_expr_pool;
    s_expr_pool = e;
    return e;
}

/* Drops one reference; frees the entry (unlinking it first) at zero. A
 * NULL entry is a no-op, matching lumiexpr_free()'s own "safe on nothing"
 * contract. */
static void expr_pool_release(expr_pool_entry_t *e)
{
    if (!e) return;
    if (--e->refcount > 0) return;
    for (expr_pool_entry_t **at = &s_expr_pool; *at; at = &(*at)->next) {
        if (*at != e) continue;
        *at = e->next;
        break;
    }
    lumiexpr_free(&e->expr);
    free(e->src);
    free(e);
}

/* Test-only introspection (UI-44 part 2) - see lumilang.h's own comment. */
int lumilang_expr_pool_debug_count(void)
{
    int n = 0;
    for (expr_pool_entry_t *e = s_expr_pool; e; e = e->next) n++;
    return n;
}

uint16_t lumilang_expr_pool_debug_refcount(const char *src, unsigned len)
{
    expr_pool_entry_t *e = expr_pool_find(src, len);
    return e ? e->refcount : 0;
}

/* One dynamic (`{"expr":...}`) run of point coordinates a line carries -
 * `count` 1 for a plain literal point's own `{"expr":...}`, an `each`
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
                       * a plain point-expr, an each block's own count */
    uint8_t coord;    /* 0 = x, 1 = y */
    expr_pool_entry_t *pool;  /* a reference into the pool above - not an
                               * owned compile; released, not freed, by
                               * whatever tears this run down. @req UI-44 */
    /* Milliseconds, from this run's own `each.period` (0: unset, or this
     * run isn't part of an `each` block at all - a plain point's own
     * `{"expr":...}` has no `period` sibling in the schema). Shared by
     * both the x- and y-run one `each` block produces; NOT part of the
     * pool key (`progress`'s value is caller-supplied context at eval
     * time, like box width/height already is - the compiled bytecode
     * itself is identical regardless of period, so two `each` blocks with
     * the same formula but different `period` still share one pool
     * entry). @req UI-44 */
    uint32_t period_ms;
} line_pt_expr_t;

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
    /* This struct's own lv_obj_t back-pointer, set once by line_draw_init().
     * A needle's per-frame animation exec_cb runs at LVGL's own animation
     * refresh rate for the life of every sweep; passing `ld` itself as the
     * lv_anim_t's `var` (line_needle_animate_to(), lumilang.c) turns what used
     * to be a line_draw_of() scan (walking every registered event
     * descriptor to find the one whose callback pointer matches, once per
     * frame) into a direct field load, and this is the lv_obj_t*
     * lv_obj_invalidate() still needs once ld itself is the var. @req UI-32 */
    lv_obj_t *self;
    /* Segments are pt[i]->pt[i+1] for every i (a connected polyline, `points`'
     * own documented shape) UNLESS paired, in which case they are the
     * disjoint pairs pt[0]->pt[1], pt[2]->pt[3], ... - `ticks`' own shape,
     * where consecutive marks must NOT be joined into a zigzag. Only
     * build_line_ticks() (lumilang_build.inc) sets this true. @req UI-32 */
    bool paired;
    /* Strokes: always a line, a polygon once a class states an outline; and
     * line_src() exists, a point being polar or the shape turning. @req UI-50 */
    bool stroke, projects;
    /* A `needle` line's own closed parameter set, kept so
     * line_needle_anim_exec_cb() (lumilang.c) can recompute pt[1] from a new
     * value on every frame without the document - the box (needed for the
     * pivot and for `length`'s percentage) is read back once here rather
     * than via lv_obj_get_width/height() on every frame, since a needle's
     * own size never changes after build(). cur_value is this line's
     * lv_arc_get_value() equivalent: nothing in LVGL can read a custom
     * draw's own state back, so this is where the sweep's current position
     * actually lives. @req UI-30 */
    bool has_needle;
    int32_t n_min, n_max, n_length, n_from, n_to;
    int32_t n_w, n_h;
    int32_t cur_value;
    /* `motion: {kind: flow}` @req UI-36 - one infinite lv_anim drives
     * flow_phase_ms around flow_loop_ms; the paint callback places the
     * dots from it, reading the box live. */
    bool flow_active;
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
    /* `route` (UI-37): the two ends as spans into the document's own text,
     * their ports, the shape, and the elements once found. */
    bool routed;
    int8_t r_slot;
    uint8_t r_shape, r_port[2], r_len[2];
    const char *r_id[2];
    lv_obj_t *r_obj[2];
    int32_t r_gap;
    struct line_draw_s *r_next;   /* the screen's routed lines, by id */
    /* `trend` (UI-38): RAW READINGS, never pixels, oldest first. The ring
     * is allocated only for a line that has one - a dial's twelve ticks
     * are `line`s too, and none of them should carry a history buffer. */
    int32_t *trend_val;
    uint8_t trend_count;
    /* `rotate` stated, and which points are {radius, angle}. @req UI-50 */
    bool turns;
    uint16_t polar;
    int32_t trend_min, trend_max;
    /* `points` with an `{"expr":...}` coordinate (POC, UI-43). Allocated
     * only for the dynamic (tick- or named-binding-referencing) coordinates
     * a line has - the same "allocated only for a line that has one" rule
     * `trend_val` above follows. Freed by free_line_draw() - no other
     * owner, no other lifetime (#739/#742). */
    line_pt_expr_t *pt_expr;
    uint8_t n_pt_expr;
    /* POC only (UI-47 exploration): this line's own `repeat` instance
     * identity, captured once at build (line_draw_init(), lumilang_build.inc)
     * so `poc_ri`/`poc_rtotal` (lumilang_internal.h's PT_EXPR_RESERVED) stay
     * correct across every LATER re-evaluation too - line_pt_expr_apply()
     * below reads it, not just the build-time lc that already had it.
     * Without this, a tick-driven line referencing poc_ri would divide by
     * a stale poc_rtotal=0 on its very first animated frame - found while
     * building the pulse-ring's own tick animation. */
    bool poc_in_repeat;
    int32_t poc_repeat_i, poc_repeat_total;
    /* POC only (UI-47): this instance's own `repeat.binding` dict, captured
     * alongside poc_repeat_i/poc_repeat_total above for the identical
     * reason - patch_line_points_expr() (lumilang.c) restores all four onto
     * its own shared ctx_t before calling ctx_expr_lookup() through it, so
     * a `value`/`offset` name resolves against THIS instance's array slot
     * on every later patch, not just the initial build. lumiv_none() outside
     * a repeat, or a repeat with no `binding`. */
    lumiv_t poc_repeat_binding;
    /* true: at least one pt_expr entry references `tick`, so line_pt_expr_run()
     * runs the whole line off one per-frame anim rather than a patch entry -
     * see LUMIP_VALUE_LINE_POINTS's own comment (lumilang_prop.inc) for why a
     * tick-having line never also gets one of those. */
    bool pt_expr_tick;
    /* true: some pt_expr entry names a reserved geometry identifier
     * (`vw`/`vh`/`mm`/`pct`), so it also needs the box-resize trigger
     * (UI-43 #6), on top of any patch trigger the same entry needs. Never
     * consulted when `pt_expr_tick` is set - continuous re-evaluation
     * already covers a resize too. @req UI-43 */
    bool pt_expr_resize;
    /* The box line_pt_expr_resize_cb() last saw, or -1/-1: not yet
     * observed. See that function's own comment for why a sentinel, not
     * `w`/`h` themselves. @req UI-43 */
    int32_t pt_expr_seed_w, pt_expr_seed_h;
    /* `rotate` in degrees; line_project() turns pt[] by it. @req UI-50 */
    float rot;
    /* THE FLEXIBLE ARRAY MEMBER - must stay the struct's last field (C99
     * 6.7.2.1p18). line_draw_init() (lumilang_build.inc) calloc's ONE block
     * sized `sizeof(line_draw_t) + n_alloc * sizeof(pt[0])`; free_line_draw()
     * below still frees it with the one `free(ld)` it always has - same
     * single allocation, same single owner, no lifetime this struct did not
     * already have. @req UI-32 */
    lv_point_precise_t pt[];
} line_draw_t;

/* The points before projection, two floats each (x/y, or radius/angle for a
 * `polar` bit), in the same block after pt[n_alloc]; NULL unless `projects`. */
static inline float *line_src(const line_draw_t *ld)
{
    return ld->projects ? (float *) (ld->pt + ld->n_alloc) : NULL;
}

static void route_unregister(line_draw_t *ld);
static void line_flow_anim_exec_cb(void *var, int32_t v);
static void line_pt_expr_anim_exec_cb(void *var, int32_t v);
static void line_pt_expr_resize_cb(lv_event_t *e);

static void free_line_draw(lv_event_t *e)
{
    line_draw_t *ld = lv_event_get_user_data(e);
    if (ld && ld->routed) route_unregister(ld);
    /* `line_flow_run()`'s animation targets `ld` itself, not `self` - the
     * `lv_obj_t` LVGL's own delete path already stops animations against.
     * A flow left running past this free reads and writes this block after
     * it is somebody else's. @req UI-36 */
    if (ld && ld->flow_active) lv_anim_delete(ld, line_flow_anim_exec_cb);
    /* @req UI-43 - same rule, same reason: line_pt_expr_run()'s animation
     * targets `ld` itself and must be stopped before `ld` is freed. */
    if (ld && ld->pt_expr_tick) lv_anim_delete(ld, line_pt_expr_anim_exec_cb);
    if (ld) free(ld->trend_val);
    /* Each entry now holds a REFERENCE into the pool, not an owned compile
     * (UI-44 part 2) - released here, individually, before the array
     * itself; the pool entry itself is freed only when the last widget
     * referencing it releases, which may be a different line entirely. */
    if (ld) for (uint8_t k = 0; k < ld->n_pt_expr; k++) expr_pool_release(ld->pt_expr[k].pool);
    if (ld) free(ld->pt_expr);
    free(ld);
}

/* "Half the box's own shorter side" - the same bound `line_polar_point()`'s
 * own `radius_pct` and `clip`'s own mask radius (line_fill_polygon() below)
 * both clamp against, one shared place for the idiom rather than two. */
static inline int32_t box_short_side(int32_t w, int32_t h) { return w < h ? w : h; }

/* THE SHARED PRIMITIVE both a needle's tip and a tick's own two ends are
 * placed by, at build time and on every animation frame alike - "a line
 * node's segment endpoint" the brief for UI-32 named directly. `theta_deg`
 * is degrees clockwise from three o'clock (arc's own convention, unmodded -
 * a caller past 360 or below 0 gets the same point cos/sin would give it
 * anyway); `radius_pct` is a percentage of half the box's own shorter side,
 * `length`'s and `inner`'s and `outer`'s shared convention. Center-relative
 * by construction, so this IS the box's own centre when radius_pct is 0 -
 * a needle's pivot needs no separate case. @req UI-32 */
static void line_polar_point(int32_t w, int32_t h, int32_t theta_deg,
                             int32_t radius_pct, lv_point_precise_t *out)
{
    /* Not M_PI: it is a glibc/POSIX extension, not strict C99, and this
     * file builds under ESP-IDF's newlib too - a local constant is one
     * fewer feature-test-macro question. */
    double theta = theta_deg * (3.14159265358979323846 / 180.0);
    int32_t r_px = (box_short_side(w, h) / 2) * radius_pct / 100;
    out->x = (lv_value_precise_t) (w / 2 + (int32_t) (r_px * cos(theta)));
    out->y = (lv_value_precise_t) (h / 2 + (int32_t) (r_px * sin(theta)));
}

/* `from`/`to` wrap the same way arc's own `arc_from`/`arc_to` do (SPEC.md):
 * a 12-o'clock hand states `from`==`to`==270, not a value past 360, the
 * identical case `apply_arc_sweep()` already special-cases for arc. One
 * mod-360 expression covers both a zero-difference full circle and an
 * ordinary wrap (315 to 45 is 90 degrees across the top) at once. Returns
 * the raw, unmodded degree - line_polar_point() takes cos/sin of it either
 * way. @req UI-30 */
static int32_t line_sweep_angle(int32_t min, int32_t max, int32_t from,
                                int32_t to, int32_t v)
{
    int32_t range = max - min;
    int32_t diff = ((to - from) % 360 + 360) % 360;
    int32_t angle_range = diff == 0 ? 360 : diff;
    int32_t angle = 0;
    if (range != 0) {
        angle = angle_range * (v - min) / range;
        if (angle < 0) angle = 0;
        if (angle > angle_range) angle = angle_range;
    }
    return from + angle;
}

/* The exact shape LVGL's own lv_scale_set_line_needle_value() computes
 * (vendored lv_scale.c): pivot is the box centre, the value normalizes
 * against `min`..`max` onto `from`..`to` degrees (arc's own "0 at three
 * o'clock, clockwise" convention, not lv_scale's rotation+angle_range pair,
 * so a document author reaches for one convention across the whole format),
 * and the tip is pivot plus `length` (percent of the box's own shorter
 * side, halved - lv_scale's actual_needle_length is relative to
 * scale_width/2) at that angle. Standard libm cos/sin, not LVGL's
 * fixed-point lv_trigo_cos/sin table: this runs once per animation frame,
 * not in a hot per-pixel loop, and a plain lv_obj has no dependency on
 * LVGL's own trig internals the way a widget class method might. @req UI-30
 */
static void line_needle_point(int32_t w, int32_t h, int32_t min, int32_t max,
                              int32_t from, int32_t to, int32_t length_pct,
                              int32_t v, lv_point_precise_t *pivot,
                              lv_point_precise_t *tip)
{
    line_polar_point(w, h, 0, 0, pivot);
    line_polar_point(w, h, line_sweep_angle(min, max, from, to, v),
                     length_pct, tip);
}

/* Evenly spaces `count` ticks across `from`..`to`, the same wraparound
 * convention line_sweep_angle() reads: a zero difference (from == to) is
 * the full circle, spaced with no seam (step = range/count, no endpoint
 * shared between the last tick and the first); any other span includes
 * both endpoints (step = range/(count-1), a speedometer dial's first and
 * last marks sit exactly at `from` and `to`). Called once at build time,
 * placing every tick. @req UI-32 */
static int32_t line_tick_angle(int32_t from, int32_t to, int32_t count,
                               int32_t i)
{
    int32_t diff = ((to - from) % 360 + 360) % 360;
    int32_t range = diff == 0 ? 360 : diff;
    int32_t step = (diff == 0) ? range / count
                               : (count > 1 ? range / (count - 1) : 0);
    return from + step * i;
}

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
static double line_path_len(const line_draw_t *ld)
{
    double total = 0, dx, dy;
    for (uint8_t i = 0; i + 1 < ld->n; i++) {
        total += line_seg_len(ld, i, &dx, &dy);
    }
    return total;
}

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

/* A point at `t` (0..1) of the way along the polyline BY LENGTH, so a kinked
 * path spaces its dots by distance and not by vertex. @req UI-36 */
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
 * Dimmed by mixing towards `bg`, never by lowering the line's opacity: a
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
    if (ld->flow_mag == 0 || ld->flow_count == 0) return 0;
    int32_t n = 1 + ((int32_t) ld->flow_mag * (ld->flow_count - 1) + 500) / 1000;
    int32_t cap = (int32_t) (len / (double) (LUMILANG_FLOW_PITCH * r));
    if (cap < 1) cap = 1;
    return (uint8_t) (n > cap ? cap : n);
}

/* What a flow paints this frame, or false for a flow that paints nothing -
 * the shared preamble of the paint and of the animation's own invalidation,
 * so the two read the same geometry rather than two copies of it. */
static bool line_flow_geom(const line_draw_t *ld, double *len, int32_t *r, uint8_t *n)
{
    if (!ld->flow_active || ld->paired || ld->flow_loop_ms == 0 || ld->n < 2) return false;
    *len = line_path_len(ld);
    if (*len <= 0) return false;
    *r = line_flow_dot_r(ld);
    *n = line_flow_shown(ld, *len, *r);
    return *n != 0;
}

/* Particle `i` of `n` at `phase_ms`, as a fraction of the path. */
static double line_flow_at(const line_draw_t *ld, uint32_t phase_ms, uint8_t i, uint8_t n)
{
    double t = (double) phase_ms / (double) ld->flow_loop_ms + (double) i / n;
    return t - (long) t;
}

/* Disc `j` of the trail behind a particle at `t`: where it lands and how
 * strongly, or false for a disc that is not on the path yet. THE ONE PLACE A
 * DISC IS PLACED - the paint fills what this returns and the animation marks
 * it, so the rectangle and the pixels cannot drift apart. @req UI-39 */
static bool line_flow_disc(const line_draw_t *ld, double t, uint8_t j, double len,
                           int32_t r, lv_area_t *out, uint32_t *opa)
{
    double d = t * len - (double) (j * r);
    int32_t rj = (r * LUMILANG_FLOW_TRAIL_PCT[j] + 50) / 100;
    if (d < 0 || rj < 1) return false;
    lv_point_precise_t p;
    line_point_at(ld, d, &p);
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
static bool line_flow_dot_rect(const line_draw_t *ld, uint32_t phase_ms, uint8_t i,
                               uint8_t n, double len, int32_t r, lv_area_t *out)
{
    double t = line_flow_at(ld, phase_ms, i, n);
    bool any = false;
    for (uint8_t j = 0; j < LUMILANG_FLOW_TRAIL; j++) {
        lv_area_t a;
        uint32_t opa;
        if (!line_flow_disc(ld, t, j, len, r, &a, &opa)) continue;
        if (!any) { *out = a; any = true; continue; }
        if (a.x1 < out->x1) out->x1 = a.x1;
        if (a.y1 < out->y1) out->y1 = a.y1;
        if (a.x2 > out->x2) out->x2 = a.x2;
        if (a.y2 > out->y2) out->y2 = a.y2;
    }
    return any;
}

static void line_flow_draw(line_draw_t *ld, lv_layer_t *layer, const lv_area_t *area)
{
    double len;
    int32_t r;
    uint8_t n;
    if (!line_flow_geom(ld, &len, &r, &n)) return;
    lv_draw_rect_dsc_t rdsc;
    lv_draw_rect_dsc_init(&rdsc);
    rdsc.bg_color = ld->color;
    rdsc.radius = LV_RADIUS_CIRCLE;
    for (uint8_t i = 0; i < n; i++) {
        double t = line_flow_at(ld, ld->flow_phase_ms, i, n);
        for (uint8_t j = 0; j < LUMILANG_FLOW_TRAIL; j++) {
            lv_area_t a;
            uint32_t opa;
            if (!line_flow_disc(ld, t, j, len, r, &a, &opa) || opa == 0) continue;
            rdsc.bg_opa = (lv_opa_t) opa;
            a.x1 += area->x1; a.x2 += area->x1;
            a.y1 += area->y1; a.y2 += area->y1;
            lv_draw_rect(layer, &rdsc, &a);
        }
    }
    ld->flow_painted_ms = ld->flow_phase_ms;
}

/* The rail does not move; the dots do. Invalidating the line's own box -
 * which a routed connector fills - repainted most of the screen for the
 * fraction of a percent that changed, so each dot marks only where it was
 * painted and where it is going. A line with no drawable flow keeps the
 * full invalidate. @req UI-36 @req UI-39 */
static void line_flow_anim_exec_cb(void *var, int32_t v)
{
    line_draw_t *ld = (line_draw_t *) var;
    uint32_t painted = ld->flow_painted_ms;
    ld->flow_phase_ms = (uint32_t) v;
    double len;
    int32_t r;
    uint8_t n;
    if (!line_flow_geom(ld, &len, &r, &n)) { lv_obj_invalidate(ld->self); return; }
    lv_area_t box;
    lv_obj_get_coords(ld->self, &box);
    for (uint8_t i = 0; i < n; i++) {
        lv_area_t was, now;
        bool a = line_flow_dot_rect(ld, painted, i, n, len, r, &was);
        bool b = line_flow_dot_rect(ld, ld->flow_phase_ms, i, n, len, r, &now);
        if (!a && !b) continue;
        if (!a) {
            was = now;
        } else if (b) {
            /* One mark per particle, not two: every extra invalid area costs
             * a whole extra render pass, and this callback repaints the rail
             * inside each of them. Joined here rather than through
             * lv_area_join(), which LVGL keeps in misc/lv_area_private.h. */
            if (now.x1 < was.x1) was.x1 = now.x1;
            if (now.y1 < was.y1) was.y1 = now.y1;
            if (now.x2 > was.x2) was.x2 = now.x2;
            if (now.y2 > was.y2) was.y2 = now.y2;
        }
        was.x1 += box.x1; was.x2 += box.x1;
        was.y1 += box.y1; was.y2 += box.y1;
        lv_obj_invalidate_area(ld->self, &was);
    }
}

/* One loop of `loop_ms`, forever - SPEC 9's ambient class never settles.
 * The phase carries over as a fraction of the loop, rounded to the
 * nearest new tick rather than floor()'d - flooring only ever loses time,
 * and a live bound value (WEB-10) retunes often enough for that to
 * compound (~300ms/200 retunes, test_flow_continuity.js). @req UI-36
 *
 * Also skip the teardown below when the magnitude didn't actually move
 * the loop - a no-op retune, not a speed change. */
static void line_flow_run(line_draw_t *ld, uint32_t loop_ms)
{
    if (loop_ms == ld->flow_loop_ms) return;
    uint32_t phase = ld->flow_loop_ms
        ? (uint32_t) (((uint64_t) ld->flow_phase_ms * loop_ms + ld->flow_loop_ms / 2)
                       / ld->flow_loop_ms)
        : 0;
    ld->flow_loop_ms = loop_ms;
    ld->flow_phase_ms = loop_ms ? phase % loop_ms : 0;
    lv_anim_delete(ld, line_flow_anim_exec_cb);
    /* Retuning changes the scale flow_painted_ms is expressed in, so the
     * next frame's erase rectangle would be read off a stale phase. One
     * full invalidate settles it - a retune is a state patch, not a frame. */
    lv_obj_invalidate(ld->self);
    ld->flow_painted_ms = ld->flow_phase_ms;
    if (!loop_ms) return;
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, ld);
    lv_anim_set_exec_cb(&a, line_flow_anim_exec_cb);
    lv_anim_set_values(&a, (int32_t) ld->flow_phase_ms, (int32_t) (ld->flow_phase_ms + loop_ms));
    lv_anim_set_duration(&a, loop_ms);
    lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
    lv_anim_start(&a);
}

/* The loop for a magnitude `v` inside the bound value's own range, and the
 * magnitude itself kept for the paint. Zero is a state, not a slow speed:
 * nothing is transferred, so nothing moves and no animation timer runs.
 * @req UI-36 */
static uint32_t line_flow_loop_for(line_draw_t *ld, int32_t v)
{
    int32_t span = ld->flow_max - ld->flow_min;
    int32_t m = span > 0 ? (int32_t) (((int64_t) (v - ld->flow_min) * 1000) / span) : 1000;
    ld->flow_mag = (uint16_t) (m < 0 ? 0 : m > 1000 ? 1000 : m);
    return ld->flow_mag == 0 ? 0
         : lumilang_motion_flow_loop_ms(lumilang_theme_cfg()->display, ld->flow_mag);
}

static void line_flow_init(line_draw_t *ld, uint8_t count, int32_t min, int32_t max, int32_t v)
{
    ld->flow_active = true;
    ld->flow_count = count;
    ld->flow_min = min;
    ld->flow_max = max;
    line_flow_run(ld, line_flow_loop_for(ld, v));
}

/* Points-expr's own reserved geometry identifiers: `vw`/`vh`/`mm`/`pct`,
 * what `points_expr_desugar()` below rewrites a unit suffix to. Checked by
 * name, not by a dedicated lumiexpr opcode - UI-43's own architecture keeps
 * lumilang_expr.inc a pure arithmetic-plus-name-resolution engine with no
 * notion of a box or an axis; only this call site does. @req UI-43 */
static bool pt_expr_name_reserved(const char *name, unsigned len)
{
    if (len == 2) return !memcmp(name, "vw", 2) || !memcmp(name, "vh", 2)
                        || !memcmp(name, "mm", 2);
    return len == 3 && !memcmp(name, "pct", 3);
}

/* `progress` is reserved too, resolved the same way as `vw`/`vh`/`mm`/
 * `pct` (`pt_expr_lookup()`) - but TICK-equivalent, not geometry: its
 * value comes from `tick` every frame, so a run naming it needs the same
 * continuous re-eval trigger a literal `tick` token gets
 * (`line_pt_note_dynamic()`, lumilang_build.inc). Kept apart from
 * `pt_expr_name_reserved()`, which drives a different (resize-only)
 * trigger. @req UI-44 */
static bool pt_expr_name_is_progress(const char *name, unsigned len)
{
    return len == 8 && !memcmp(name, "progress", 8);
}

/* True: `e` references `progress` anywhere in its name table - what
 * `line_pt_note_dynamic()` (lumilang_build.inc) folds into `any_tick`
 * alongside `e->uses_tick`, so a `progress`-only run (no literal `tick`
 * token) is not silently evaluated once and frozen. @req UI-44 */
static bool line_pt_expr_uses_progress(const lumiexpr_t *e)
{
    for (uint8_t k = 0; k < e->n_names; k++)
        if (pt_expr_name_is_progress(e->names[k], (unsigned) strlen(e->names[k])))
            return true;
    return false;
}

/* Sets `*has_state` on a real state key (the LUMIP_VALUE_LINE_POINTS
 * trigger), `*has_geometry` on a reserved identifier (the
 * LV_EVENT_SIZE_CHANGED resize trigger, UI-43 #6) - one pass over
 * `e->n_names` decides both, since an expression may be both
 * (`"vh - level"`), wiring both triggers. Never clears a flag - the
 * caller folds several expressions together with `|=`. */
static void line_pt_expr_classify_names(const lumiexpr_t *e, bool *has_state, bool *has_geometry)
{
    for (uint8_t k = 0; k < e->n_names; k++) {
        if (pt_expr_name_reserved(e->names[k], (unsigned) strlen(e->names[k])))
            *has_geometry = true;
        else
            *has_state = true;
    }
}

/* Rewrites every `N%`/`Nmm`/`Nvw`/`Nvh` unit literal in a points-expr
 * source string into an explicit `(N*pct)`/`(N*mm)`/`(N*vw)`/`(N*vh)`
 * multiplication, before lumilang_expr.inc ever tokenizes it - desugars to a
 * named-identifier lookup, not a new evaluator opcode (requirements/
 * UI-43.md's own `need`). Adjacency, like lumiexpr_parse_number()'s own
 * suffix rule ("50 % 3" untouched, "50%" becomes "(50*pct)"); an
 * identifier run is copied byte-for-byte, never suffix-checked, so a key
 * merely containing "mm" is untouched; an unrecognised suffix reaches
 * lumiexpr_compile()'s own "unknown suffix" refusal unchanged. `out` is
 * NUL-terminated on success; false means `out_cap` was too small. @req UI-43 */
/* The unit suffixes a points-expr numeral may carry, table-driven the same
 * way LUMIEXPR_FUNCS (lumilang_expr.inc) is - one match loop instead of an
 * unrolled if/else-if chain. `suf` is the literal text to match at
 * `src[i]`; `ident` is what it desugars to (identical for `mm`/`vw`/`vh`,
 * "pct" for `%`). @req UI-43 */
static const struct { const char *suf; unsigned suf_len; const char *ident; } PXD_SUFFIXES[] = {
    { "mm", 2, "mm" }, { "vw", 2, "vw" }, { "vh", 2, "vh" }, { "%", 1, "pct" },
};
#define PXD_N_SUFFIXES (sizeof(PXD_SUFFIXES) / sizeof(PXD_SUFFIXES[0]))

/* `src[i]`'s adjacent unit suffix, if any (no whitespace - lumiexpr_parse_number()'s
 * own adjacency rule) - the matched entry's `ident`, or NULL, with `i`
 * advanced past what matched. @req UI-43 */
static const char *points_expr_match_suffix(const char *src, unsigned len, unsigned *i_io)
{
    unsigned i = *i_io;
    for (unsigned k = 0; k < PXD_N_SUFFIXES; k++) {
        unsigned sl = PXD_SUFFIXES[k].suf_len;
        if (i + sl <= len && !memcmp(&src[i], PXD_SUFFIXES[k].suf, sl)) {
            *i_io = i + sl;
            return PXD_SUFFIXES[k].ident;
        }
    }
    return NULL;
}

/* One numeral at `src[*i_io]`, plus an adjacent unit suffix - emits
 * `(N*ident)` when one matched, else the numeral unchanged. Advances
 * `*i_io`/`*oi_io` past what it consumed/wrote; false only means
 * `out_cap` was too small. @req UI-43 */
static bool points_expr_desugar_number(const char *src, unsigned len, unsigned *i_io,
                                       char *out, unsigned *oi_io, unsigned out_cap)
{
    unsigned i = *i_io, oi = *oi_io;
#define PXD_PUT(ch) do { if (oi + 1 >= out_cap) return false; out[oi++] = (ch); } while (0)
    unsigned nstart = i;
    while (i < len && lumiexpr_is_digit(src[i])) i++;
    if (i < len && src[i] == '.') {
        i++;
        while (i < len && lumiexpr_is_digit(src[i])) i++;
    }
    unsigned nend = i;
    const char *ident = points_expr_match_suffix(src, len, &i);
    if (ident) PXD_PUT('(');
    for (unsigned k = nstart; k < nend; k++) PXD_PUT(src[k]);
    if (ident) {
        PXD_PUT('*');
        for (const char *p = ident; *p; p++) PXD_PUT(*p);
        PXD_PUT(')');
    }
    *i_io = i;
    *oi_io = oi;
    return true;
#undef PXD_PUT
}

static bool points_expr_desugar(const char *src, unsigned len, char *out, unsigned out_cap)
{
    unsigned oi = 0, i = 0;
#define PXD_PUT(ch) do { if (oi + 1 >= out_cap) return false; out[oi++] = (ch); } while (0)
    while (i < len) {
        char c = src[i];
        if (lumiexpr_is_alpha(c)) {
            while (i < len && lumiexpr_is_alnum(src[i])) PXD_PUT(src[i++]);
        } else if (lumiexpr_is_digit(c)) {
            if (!points_expr_desugar_number(src, len, &i, out, &oi, out_cap)) return false;
        } else {
            PXD_PUT(src[i++]);
        }
    }
    if (oi >= out_cap) return false;
    out[oi] = '\0';
    return true;
#undef PXD_PUT
}

/* Wraps the caller's real lookup with the four reserved geometry
 * identifiers, resolved against THIS coordinate's box/axis and checked
 * FIRST (always wins a same-named state key). `vw`/`vh` cross-axis
 * re-express one axis's percentage against the other; `mm` resolves
 * through the existing single-DPI `mm_to_px()` (issue #780) as percent of
 * THIS axis; `pct` is always 1.0 - "N%" is N directly, not UI-42's global
 * `n/100`. @req UI-43 */
typedef struct {
    int32_t box_w, box_h;
    uint8_t axis;              /* 0 = x, 1 = y */
    /* `progress`'s own inputs (UI-44) - `tick` is `lv_tick_get()` at this
     * evaluation, `period_ms` this run's own `line_pt_expr_t.period_ms`
     * (0 at build time for a plain point's own `{"expr":...}`, which has
     * no `period` to read). */
    uint32_t tick;
    uint32_t period_ms;
    lumiexpr_lookup_fn inner;
    void *inner_user;
    /* POC only (UI-47 exploration, lumilang/examples/sunburst/NOTES.md): the
     * enclosing `repeat` instance's own i/total, for `poc_ri`/`poc_rtotal`
     * below. Zero-valued by every OTHER caller's compound literal (no
     * `.in_repeat` field given) - harmless, since only a repeat instance's
     * own subtree ever references these reserved names. Set from `ld`'s
     * own build-time capture on every call, tick-driven or patch-driven
     * (line_pt_expr_apply() below), so it stays correct across later
     * re-evaluation too, not just the initial build. */
    bool in_repeat;
    int32_t repeat_i, repeat_total;
} pt_expr_lookup_ctx_t;

/* The other axis's absolute size, as percent of this one - `vw` used on
 * the y axis, `vh` used on the x axis. */
static double pt_expr_cross_axis(int32_t own, int32_t other)
{
    return own > 0 ? (double) other / own : 0.0;
}

/* `progress`'s own value: `(tick % period) / period`, computed here
 * rather than left for an author to write `(tick%N)/N` by hand -
 * `period_ms == 0` (unset, or no `period` in scope) is the same "never
 * crashes" 0.0 contract `lumiexpr_eval()` already has for division by zero;
 * `lumilangcheck.py` refuses the authoring mistake that leads here. Split out
 * of `pt_expr_lookup()` below to keep its own branch count readable
 * (complexcheck). @req UI-44 */
static double pt_expr_progress_value(uint32_t tick, uint32_t period_ms)
{
    return period_ms > 0 ? (double) (tick % period_ms) / (double) period_ms : 0.0;
}

static double pt_expr_vw_value(const pt_expr_lookup_ctx_t *lc)
{
    return lc->axis ? pt_expr_cross_axis(lc->box_h, lc->box_w) : 1.0;
}

static double pt_expr_vh_value(const pt_expr_lookup_ctx_t *lc)
{
    return lc->axis ? 1.0 : pt_expr_cross_axis(lc->box_w, lc->box_h);
}

static double pt_expr_mm_value(const pt_expr_lookup_ctx_t *lc)
{
    int32_t own = lc->axis ? lc->box_h : lc->box_w;
    return own > 0 ? (double) mm_to_px(1.0) * 100.0 / own : 0.0;
}

static double pt_expr_pct_value(const pt_expr_lookup_ctx_t *lc)
{
    (void) lc;
    return 1.0;
}

static double pt_expr_progress_value_ctx(const pt_expr_lookup_ctx_t *lc)
{
    return pt_expr_progress_value(lc->tick, lc->period_ms);
}

/* POC only - not a decided capability (lumilang/CLAUDE.md's POC discipline,
 * lumilang/examples/sunburst/NOTES.md). Answers the round's own question:
 * does an enclosing `repeat`'s `i`/`total` reach a `line.points` each-block
 * expression? Confirmed by source reading that it did not (resolve_h()
 * reads c->repeat_i/repeat_total; the each-block lumiexpr_eval() call sites
 * never did) and by a real render (three repeat instances drew identical
 * geometry). These two resolvers are the fix: the same reserved-identifier
 * extension point `vw`/`vh`/`mm`/`pct` already use, not a new mechanism. */
static double pt_expr_poc_ri_value(const pt_expr_lookup_ctx_t *lc)
{
    return lc->in_repeat ? (double) lc->repeat_i : 0.0;
}

static double pt_expr_poc_rtotal_value(const pt_expr_lookup_ctx_t *lc)
{
    return lc->in_repeat ? (double) lc->repeat_total : 0.0;
}

/* One entry per reserved identifier, its own resolver - the same
 * table-driven shape `PXD_SUFFIXES` (above) already uses for desugaring,
 * applied here to keep `pt_expr_lookup()` itself a single scan rather
 * than a five-way if-chain (complexcheck). @req UI-43 @req UI-44 */
static const struct { const char *name; unsigned len;
                      double (*value)(const pt_expr_lookup_ctx_t *); } PT_EXPR_RESERVED[] = {
    { "vw", 2, pt_expr_vw_value }, { "vh", 2, pt_expr_vh_value },
    { "mm", 2, pt_expr_mm_value }, { "pct", 3, pt_expr_pct_value },
    { "progress", 8, pt_expr_progress_value_ctx },
    { "poc_ri", 6, pt_expr_poc_ri_value }, { "poc_rtotal", 10, pt_expr_poc_rtotal_value },
};
#define PT_EXPR_N_RESERVED (sizeof(PT_EXPR_RESERVED) / sizeof(PT_EXPR_RESERVED[0]))

static double pt_expr_lookup(void *user, const char *name, unsigned len, bool *found)
{
    const pt_expr_lookup_ctx_t *lc = user;
    for (unsigned k = 0; k < PT_EXPR_N_RESERVED; k++) {
        if (len != PT_EXPR_RESERVED[k].len || memcmp(name, PT_EXPR_RESERVED[k].name, len))
            continue;
        *found = true;
        return PT_EXPR_RESERVED[k].value(lc);
    }
    if (lc->inner) return lc->inner(lc->inner_user, name, len, found);
    *found = false;
    return 0.0;
}

/* Clamped into its coordinate's range: 0-100, a polar radius 0-50, an angle only finite. */
static double line_pt_clamp(bool polar, uint8_t coord, double v)
{
    if (polar && coord) return isfinite(v) ? v : 0.0;
    v = line_pt_clamp_pct(v);
    return polar && v > 50.0 ? 50.0 : v;
}

/* One coordinate of point `idx`: into src[] when the shape projects, else
 * straight to pixels. True if it changed. @req UI-50 */
static bool line_pt_put(line_draw_t *ld, uint8_t idx, uint8_t coord, double v,
                        int32_t w, int32_t h)
{
    v = line_pt_clamp(ld->polar >> idx & 1u, coord, v);
    if (ld->projects) {
        float *d = &line_src(ld)[2 * idx + coord];
        if (*d == (float) v) return false;
        *d = (float) v;
        return true;
    }
    lv_value_precise_t px = (lv_value_precise_t) lround(v * (coord ? h : w) / 100.0);
    lv_value_precise_t *dst = coord ? &ld->pt[idx].y : &ld->pt[idx].x;
    if (*dst == px) return false;
    *dst = px;
    return true;
}

/* pt[] from src[]: a polar point measured from the box centre, then every
 * point turned by `rot` about it, in pixels so a turn is rigid in any box.
 * True if a pixel moved. @req UI-50 */
static bool line_project(line_draw_t *ld, int32_t w, int32_t h)
{
    const double rad = LUMIEXPR_PI / 180.0;
    double cr = cos(ld->rot * rad), sr = sin(ld->rot * rad), cx = w / 2.0, cy = h / 2.0;
    const float *src = line_src(ld);
    bool moved = false;
    for (uint8_t k = 0; k < ld->n; k++) {
        double a = src[2 * k], b = src[2 * k + 1], x, y;
        if (ld->polar >> k & 1u) {
            x = (50.0 + a * cos(b * rad)) * w / 100.0;
            y = (50.0 + a * sin(b * rad)) * h / 100.0;
        } else {
            x = a * w / 100.0;
            y = b * h / 100.0;
        }
        lv_point_precise_t p = {
            (lv_value_precise_t) lround(cx + (x - cx) * cr - (y - cy) * sr),
            (lv_value_precise_t) lround(cy + (x - cx) * sr + (y - cy) * cr) };
        if (p.x != ld->pt[k].x || p.y != ld->pt[k].y) moved = true;
        ld->pt[k] = p;
    }
    return moved;
}

/* The box as the patch and animation paths have always measured it (x2 - x1). */
static void line_box(const line_draw_t *ld, int32_t *w, int32_t *h)
{
    lv_area_t b;
    lv_obj_get_coords(ld->self, &b);
    *w = b.x2 - b.x1;
    *h = b.y2 - b.y1;
}

/* Invalidates a line whose pixels moved, and counts it. */
static void line_repaint(line_draw_t *ld, bool moved_pts, int *moved)
{
    if (!moved_pts) return;
    lv_obj_invalidate(ld->self);
    if (moved) (*moved)++;
}

/* A turned corner reaches half the diagonal from the centre, past the box. */
static int32_t line_turn_ext(const line_draw_t *ld, int32_t ext)
{
    int32_t w, h;
    line_box(ld, &w, &h);
    int32_t over = (int32_t) (vec_len(w, h) / 2) - box_short_side(w, h) / 2 + LUMILANG_LINE_EXT_DRAW;
    return over > ext ? over : ext;
}

/* Recompute every dynamic point run this line has, into `ld->pt[]` - the
 * same array line_draw_cb() strokes/fills. `count == 1`: `i`/`total` are
 * the point's own absolute index/`ld->n` (UI-41's window-blinds
 * precedent); an `each` block's own run: `[0, count)`/`count`. Returns
 * true if any point moved - arc_animate_to()'s own 4.2x guard
 * (lumilang.c) for the same reason: most frames round to pixels already on
 * screen, and invalidating is the expensive part. @req UI-43 */
static bool line_pt_expr_apply(line_draw_t *ld, int32_t w, int32_t h,
                               uint32_t tick, lumiexpr_lookup_fn lookup, void *user)
{
    bool moved = false;
    for (uint8_t k = 0; k < ld->n_pt_expr; k++) {
        line_pt_expr_t *pe = &ld->pt_expr[k];
        pt_expr_lookup_ctx_t lc = { .box_w = w, .box_h = h, .axis = pe->coord,
                                    .tick = tick, .period_ms = pe->period_ms,
                                    .inner = lookup, .inner_user = user,
                                    .in_repeat = ld->poc_in_repeat, .repeat_i = ld->poc_repeat_i,
                                    .repeat_total = ld->poc_repeat_total };
        uint8_t n = pe->count ? pe->count : 1;
        for (uint8_t j = 0; j < n; j++) {
            int32_t i = (n == 1) ? pe->pt_idx : j;
            int32_t total = (n == 1) ? ld->n : n;
            double v = lumiexpr_eval(&pe->pool->expr, i, total, tick, pt_expr_lookup, &lc);
            moved |= line_pt_put(ld, (uint8_t) (pe->pt_idx + j), pe->coord, v, w, h);
        }
    }
    /* Every point, as the box stands now - not only the ones whose source moved. */
    if (ld->projects) moved = line_project(ld, w, h);
    return moved;
}

/* line_pt_expr_apply()'s lookup for the tick and resize triggers below:
 * `ld`'s own build-time repeat identity stands in for the ctx_t neither
 * has (lumilang_live_state_lookup(), lumilang_internal.h). @req UI-47 */
static double line_pt_expr_tick_lookup(void *user, const char *name, unsigned len, bool *found)
{
    const line_draw_t *ld = (const line_draw_t *) user;
    return lumilang_live_state_lookup(ld->poc_in_repeat ? ld->poc_repeat_binding : lumiv_none(),
                                   ld->poc_repeat_i, name, len, found);
}

/* The tick and resize triggers' shared step: every run re-read, repainted if it moved. */
static void line_pt_expr_live(line_draw_t *ld, int32_t w, int32_t h)
{
    line_repaint(ld, line_pt_expr_apply(ld, w, h, lv_tick_get(), line_pt_expr_tick_lookup, ld),
                 NULL);
}

/* @req UI-43 - the tick-referencing trigger. One infinite lv_anim, the
 * exact pattern line_flow_run()/line_flow_anim_exec_cb() above already use:
 * `v` carries no meaning, every entry (tick-, binding- or geometry-
 * referencing) is simply recomputed together each frame, so a line with
 * any tick point never also gets an LUMIP_VALUE_LINE_POINTS patch entry
 * (lumilang_build.inc) or the LV_EVENT_SIZE_CHANGED resize trigger below -
 * continuous re-evaluation already covers a resize too. */
static void line_pt_expr_anim_exec_cb(void *var, int32_t v)
{
    (void) v;
    line_draw_t *ld = (line_draw_t *) var;
    int32_t w, h;
    line_box(ld, &w, &h);
    line_pt_expr_live(ld, w, h);
}

static void line_pt_expr_run(line_draw_t *ld)
{
    ld->pt_expr_tick = true;
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, ld);
    lv_anim_set_exec_cb(&a, line_pt_expr_anim_exec_cb);
    lv_anim_set_values(&a, 0, 1000);
    lv_anim_set_duration(&a, 1000);
    lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
    /* Started mid-build, before layout runs: early_apply's default
     * synchronous exec_cb call would read a placeholder box via
     * lv_obj_get_coords() and clobber the correct seed build_line_points()
     * just computed. Off: the seed stands until the first real frame.
     * @req UI-43 */
    lv_anim_set_early_apply(&a, false);
    lv_anim_start(&a);
}

/* The box-resize trigger (UI-43 #6): a points-expr naming only `vw`/`vh`/
 * `mm` has no other way to learn its line was resized later (a `grow`
 * sibling, a `when` breakpoint) - LV_EVENT_SIZE_CHANGED is the existing
 * LVGL event this codebase already relies on elsewhere (`ui_settings.c`)
 * for exactly this signal; no other resize notification exists in this
 * render path today (investigated, see `need`, requirements/UI-43.md).
 * Always registered, a no-op unless `pt_expr_resize` is set. @req UI-43 */
static void line_pt_expr_resize_cb(lv_event_t *e)
{
    line_draw_t *ld = lv_event_get_user_data(e);
    if (!ld || !ld->pt_expr_resize || ld->pt_expr_tick) return;
    int32_t w, h;
    line_box(ld, &w, &h);
    /* The object's own FIRST layout pass fires this inside build_screen(),
     * before adopt_screen() commits the new state - verified on a real
     * render: LVGL's real w/h can differ from lumilang_build.inc's estimate
     * by a pixel, so the sentinel (-1: not yet observed) swallows exactly
     * that firing, the same "seed stands until first real moment" shape
     * early_apply(false) is for the tick trigger. @req UI-43 */
    if (ld->pt_expr_seed_w < 0 || ld->pt_expr_seed_h < 0) {
        ld->pt_expr_seed_w = w;
        ld->pt_expr_seed_h = h;
        return;
    }
    if (w == ld->pt_expr_seed_w && h == ld->pt_expr_seed_h) return;
    ld->pt_expr_seed_w = w;
    ld->pt_expr_seed_h = h;
    line_pt_expr_live(ld, w, h);
}

static line_draw_t *line_draw_of(lv_obj_t *o);

/* Both flow accessors below start here: a line node or NULL for anything
 * else, so neither has to repeat the ternary. */
static const line_draw_t *flow_line_of(lv_obj_t *line)
{
    return line ? line_draw_of(line) : NULL;
}

bool lumilang_line_flow_point(lv_obj_t *line, int permille, int32_t *x, int32_t *y)
{
    const line_draw_t *ld = flow_line_of(line);
    if (!ld) return false;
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
    const line_draw_t *ld = flow_line_of(line);
    if (!ld || !ld->flow_active) return false;
    *phase_ms = ld->flow_phase_ms;
    *loop_ms = ld->flow_loop_ms;
    return true;
}

/* ---- route: a line whose points come from the layout (UI-37) ------------
 * theme/lumilang_route.c is the router (a pure function, twinned with
 * lumilang/route.py); this is its glue. The routed lines are a table of
 * pointers, their anchors are read live before every refresh, and the router
 * runs only when the fingerprint of those rectangles changed. Ids point into
 * the document's retained string pool and the elements are found lazily - a
 * connector is listed before its targets exist. */
/* The router's input, gathered from the registered lines: one anchor per
 * distinct element, one route each, and the widest `route_gap` any carries. */
typedef struct {
    lv_obj_t *objs[LUMILANG_ROUTE_MAX_ANCHORS];
    lumilang_rect_t boxes[LUMILANG_ROUTE_MAX_ROUTES];
    lumilang_route_in_t in[LUMILANG_ROUTE_MAX_ROUTES];
    int n_anchors, n;
    int32_t gap;
} route_input_t;

/* Input and output together, on the heap, allocated by the first route on a
 * screen and freed with it: a document without connectors pays nothing but
 * this pointer, and nothing here nests on the LVGL task's stack. @req CAP-1 */
typedef struct {
    lumilang_route_result_t out;
    route_input_t g;
    uint32_t fp;        /* the anchor rects this answer was routed from */
    uint8_t n;          /* how many lines are in the list */
} route_state_t;

static line_draw_t *s_route_head;   /* ascending id; each line holds r_next */
static route_state_t *s_rt;

static void route_hook(void);

static void route_registry_reset(void)
{
    s_route_head = NULL;
    free(s_rt);
    s_rt = NULL;
    /* Once per render, not once per routed line: the hook depends on the
     * display, which is already current by the time this runs (the harness
     * opens a new one, if any, before lumilang_render() is called), and not on
     * which or how many lines this document routes. */
    route_hook();
}

static void route_unregister(line_draw_t *ld)
{
    for (line_draw_t **at = &s_route_head; *at; at = &(*at)->r_next) {
        if (*at != ld) continue;
        *at = ld->r_next;
        ld->r_next = NULL;
        ld->routed = false;
        s_rt->n--;
        s_rt->fp = 0;
        return;
    }
}

static const char *route_id(const line_draw_t *ld)
{
    const char *id = lv_obj_get_user_data(ld->self);
    return id ? id : "";
}

static void route_refr_cb(lv_event_t *e)
{
    (void) e;
    lumilang_route_refresh();
}

/* The hook belongs to the display rather than to the screen, so it outlives
 * every screen a document replaces. The display itself does not always
 * outlive the hook: a second `--size` in one process, or a host rendering
 * many frames from one, deletes it and takes the hook with it. Removing
 * before adding is idempotent for the screen that follows; a remembered
 * "already hooked" pointer or flag is not, because a new display can be
 * allocated where the old one was. @req UI-37 */
static void route_hook(void)
{
    lv_display_t *disp = lv_display_get_default();
    if (!disp) return;
    lv_display_remove_event_cb_with_user_data(disp, route_refr_cb, NULL);
    lv_display_add_event_cb(disp, route_refr_cb, LV_EVENT_REFR_START, NULL);
}

/* Insertion by id keeps the table in the order the router wants its input
 * (ascending id, ties by arrival), so its answer is a pure function of the
 * document and the layout. */
static bool route_register(line_draw_t *ld)
{
    if (!s_rt && !(s_rt = calloc(1, sizeof *s_rt))) return false;
    if (s_rt->n >= LUMILANG_ROUTE_MAX_ROUTES) return false;
    line_draw_t **at = &s_route_head;
    while (*at && strcmp(route_id(*at), route_id(ld)) <= 0) at = &(*at)->r_next;
    ld->r_next = *at;
    *at = ld;
    s_rt->n++;
    s_rt->fp = 0;
    return true;
}

static lv_obj_t *find_by_id(lv_obj_t *o, const char *id, unsigned len)
{
    const char *mine = lv_obj_get_user_data(o);
    if (mine && strlen(mine) == len && !memcmp(mine, id, len)) return o;
    uint32_t n = lv_obj_get_child_count(o);
    for (uint32_t i = 0; i < n; i++) {
        lv_obj_t *hit = find_by_id(lv_obj_get_child(o, i), id, len);
        if (hit) return hit;
    }
    return NULL;
}

/* An end that names nothing drops the whole route, once and loudly - the
 * checker refuses the document before it is sent, so this is the device's
 * own last word. */
static lv_obj_t *route_anchor(line_draw_t *ld, int k)
{
    if (!ld->r_obj[k]) {
        ld->r_obj[k] = find_by_id(lv_obj_get_screen(ld->self), ld->r_id[k], ld->r_len[k]);
        if (!ld->r_obj[k]) {
            ESP_LOGW(TAG, "route '%s': no element with id '%.*s'; not drawn",
                     route_id(ld), (int) ld->r_len[k], ld->r_id[k]);
            ld->n = 0;
            route_unregister(ld);
        }
    }
    return ld->r_obj[k];
}

static lumilang_rect_t rect_of(lv_obj_t *o)
{
    lv_area_t a;
    lv_obj_get_coords(o, &a);
    return (lumilang_rect_t) { a.x1, a.y1, a.x2 - a.x1 + 1, a.y2 - a.y1 + 1 };
}

/* The widest thing painted along the line: its stroke, or a flow's dots. */
static int32_t route_thickness(const line_draw_t *ld)
{
    int32_t t = ld->width;
    if (ld->flow_active && 2 * line_flow_dot_r(ld) > t) t = 2 * line_flow_dot_r(ld);
    return t;
}

/* One anchor per distinct element, so a node three routes meet at is one
 * rectangle with three ports spread along its side. */
static int anchor_index(lv_obj_t **objs, int *n, lv_obj_t *o)
{
    for (int i = 0; i < *n; i++)
        if (objs[i] == o) return i;
    if (*n >= LUMILANG_ROUTE_MAX_ANCHORS) return -1;
    objs[*n] = o;
    return (*n)++;
}

/* LUMILANG_ROUTE_SIMPLIFY_PCT is theme/lumilang_route.h's - shared with
 * lumilang_route.c's adaptive flattening, one definition. */

/* THINS ld->pt[] AND ld->n TOGETHER, never one without the other:
 * line_flow_point() walks this array by arc length, so a rewritten prefix
 * under a stale count draws a plausible picture of a path nothing else
 * agrees with - the defect this hit first, and what
 * a_route_is_simplified_to_its_own_stroke() watches for. Douglas-Peucker,
 * once per route refresh rather than per frame; the ranges left to split
 * live in an explicit stack because recursion's worst case is
 * LUMILANG_LINE_MAX_POINTS frames on the drawing task. @req UI-37 */
static void route_simplify(line_draw_t *ld)
{
    const uint8_t n = ld->n;
    if (n < 3) return;
    const int32_t eps16 = ld->width * 16 * LUMILANG_ROUTE_SIMPLIFY_PCT / 100;
    const int64_t eps_sq = (int64_t) eps16 * eps16;
    bool keep[LUMILANG_LINE_MAX_POINTS] = { false };
    uint8_t lo_s[LUMILANG_LINE_MAX_POINTS], hi_s[LUMILANG_LINE_MAX_POINTS], top = 0;
    keep[0] = keep[n - 1] = true;
    lo_s[top] = 0;
    hi_s[top++] = (uint8_t) (n - 1);
    while (top) {
        const uint8_t lo = lo_s[--top], hi = hi_s[top];
        if (hi <= lo + 1) continue;
        const int64_t dx = (int64_t) (ld->pt[hi].x - ld->pt[lo].x);
        const int64_t dy = (int64_t) (ld->pt[hi].y - ld->pt[lo].y);
        const int64_t len_sq = dx * dx + dy * dy;
        int64_t worst = -1;
        uint8_t at = lo;
        for (uint8_t i = (uint8_t) (lo + 1); i < hi; i++) {
            const int64_t ex = (int64_t) (ld->pt[i].x - ld->pt[lo].x);
            const int64_t ey = (int64_t) (ld->pt[i].y - ld->pt[lo].y);
            const int64_t cross = dx * ey - dy * ex;
            /* The offset from the chord, times 16, squared - or from the
             * point itself where the chord has no length. */
            const int64_t d_sq = len_sq ? (cross * cross * 256) / len_sq
                                        : (ex * ex + ey * ey) * 256;
            if (d_sq > worst) { worst = d_sq; at = i; }
        }
        if (worst <= eps_sq) continue;
        keep[at] = true;
        lo_s[top] = lo;
        hi_s[top++] = at;
        lo_s[top] = at;
        hi_s[top++] = hi;
    }
    uint8_t w = 0;
    for (uint8_t i = 0; i < n; i++)
        if (keep[i]) ld->pt[w++] = ld->pt[i];
    ld->n = w;
}

static void route_take(line_draw_t *ld)
{
    if (ld->r_slot < 0) { ld->n = 0; return; }
    const lumilang_route_out_t *r = &s_rt->out.route[ld->r_slot];
    lv_area_t a;
    lv_obj_get_coords(ld->self, &a);
    /* Against ld->n_alloc, the real capacity line_draw_init() gave this
     * node - not LUMILANG_LINE_MAX_POINTS, which `pt[]` no longer carries in
     * full for a route line. @req UI-32 */
    uint8_t n = r->n > ld->n_alloc ? ld->n_alloc : r->n;
    for (uint8_t k = 0; k < n; k++) {
        ld->pt[k].x = (lv_value_precise_t) (r->pt[k].x - a.x1);
        ld->pt[k].y = (lv_value_precise_t) (r->pt[k].y - a.y1);
    }
    ld->n = n;
    route_simplify(ld);
    lv_obj_invalidate(ld->self);
}

/* A line whose end names nothing drops out here: route_anchor() unregisters
 * it, so the table shifts down under the cursor and `i` does not advance. */
static void route_gather(route_input_t *g)
{
    line_draw_t *next = NULL;
    for (line_draw_t *ld = s_route_head; ld; ld = next) {
        next = ld->r_next;
        lv_obj_t *a = route_anchor(ld, 0), *b = a ? route_anchor(ld, 1) : NULL;
        if (!a || !b) continue;              /* route_anchor() unlinked it */
        int ia = anchor_index(g->objs, &g->n_anchors, a);
        int ib = anchor_index(g->objs, &g->n_anchors, b);
        ld->r_slot = (int8_t) ((ia < 0 || ib < 0) ? -1 : g->n);
        if (ld->r_slot < 0) continue;
        g->in[g->n] = (lumilang_route_in_t) {
            .id = route_id(ld), .from = (uint8_t) ia, .to = (uint8_t) ib,
            .from_port = ld->r_port[0], .to_port = ld->r_port[1],
            .shape = ld->r_shape, .thickness = route_thickness(ld) };
        g->boxes[g->n++] = rect_of(ld->self);
        if (ld->r_gap > g->gap) g->gap = ld->r_gap;
    }
}

/* Every side the router found too short, named for the log and for
 * lumilang_route_short() - the element's own id, which the result carries only
 * as an index into the anchors this run gathered. */
static const char *route_short_id(int i)
{
    const char *id = lv_obj_get_user_data(s_rt->g.objs[s_rt->out.finding[i].anchor]);
    return id ? id : "?";
}

static void route_report(void)
{
    for (int i = 0; i < s_rt->out.n_findings; i++) {
        const lumilang_route_finding_t *f = &s_rt->out.finding[i];
        ESP_LOGW(TAG, "route: side %s of '%s' is %d px short for its %d connectors; "
                      "spread evenly, touching", lumilang_side_name(f->side),
                 route_short_id(i), (int) f->shortfall, (int) f->routes);
    }
}

int lumilang_route_refresh(void)
{
    if (!s_route_head || !s_rt) return 0;
    route_input_t *g = &s_rt->g;
    memset(g, 0, sizeof *g);
    lv_obj_update_layout(lv_obj_get_screen(s_route_head->self));
    route_gather(g);
    if (!s_route_head) return 0;
    lumilang_rect_t anchors[LUMILANG_ROUTE_MAX_ANCHORS];
    for (int i = 0; i < g->n_anchors; i++) anchors[i] = rect_of(g->objs[i]);
    lumilang_rect_t bounds = rect_of(lv_obj_get_screen(s_route_head->self));
    if (bounds.w < 2 || bounds.h < 2)            /* a screen nothing sized: clamp to nothing */
        bounds = (lumilang_rect_t) { -(1 << 20), -(1 << 20), 1 << 21, 1 << 21 };
    /* The connectors' own boxes are part of the fingerprint: a polyline is
     * stored in its line's coordinates, so a line that moved under still
     * anchors needs re-taking too. */
    uint32_t fp = lumilang_route_fingerprint(anchors, g->n_anchors, bounds, g->gap)
                ^ (lumilang_route_fingerprint(g->boxes, g->n, bounds, g->gap) * 16777619u);
    if (fp == s_rt->fp) return s_rt->n;
    s_rt->fp = fp;
    lumilang_route(anchors, g->n_anchors, g->in, g->n, g->gap, bounds, &s_rt->out);
    route_report();
    for (line_draw_t *ld = s_route_head; ld; ld = ld->r_next) route_take(ld);
    return s_rt->n;
}

int lumilang_route_short(lumilang_route_short_t *out, int cap)
{
    if (!s_rt) return 0;
    int n = s_rt->out.n_findings;
    for (int i = 0; i < n && i < cap; i++) {
        const lumilang_route_finding_t *f = &s_rt->out.finding[i];
        out[i] = (lumilang_route_short_t) { .id = route_short_id(i), .side = lumilang_side_name(f->side),
                                         .routes = f->routes, .shortfall_px = f->shortfall };
    }
    return n;
}

/* `trend`'s pt[] is not written at build (unlike points/needle/ticks): a
 * `grow` line's box is not known then. Recomputed here from the readings and
 * the live box - oldest at x=0, newest at the right edge, `min`..`max` onto
 * the full height (screen y grows downward). @req UI-38 */
static void line_trend_points(line_draw_t *ld, int32_t w, int32_t h)
{
    int32_t range = ld->trend_max - ld->trend_min;
    if (range == 0) range = 1;
    for (uint8_t i = 0; i < ld->trend_count; i++) {
        int32_t v = ld->trend_val[i];
        if (v < ld->trend_min) v = ld->trend_min;
        if (v > ld->trend_max) v = ld->trend_max;
        ld->pt[i].x = (lv_value_precise_t) (i * w / (ld->trend_count - 1));
        ld->pt[i].y = (lv_value_precise_t) (h - (v - ld->trend_min) * h / range);
    }
    ld->n = ld->trend_count;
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

/* @req UI-43 - a general, always-correct closed-polygon fill: `pt` are `n`
 * absolute points, in document order, closing the LAST back to the FIRST -
 * whatever shape results, no assumed box corners. The old rect-fast-path
 * (flat-bottom-wavy-top specific) is deliberately not carried forward.
 * One scanline row at a time, even-odd across every edge - the same
 * `line_fill_scanline()` UI-43 already had, already generic, just no
 * longer given a synthetic two-corner box to close with. `clip`: NULL for
 * an unclipped fill - line_fill_polygon()'s own comment. @req UI-48 */
static void line_fill_scanline(lv_layer_t *layer, const lv_draw_rect_dsc_t *rdsc,
                               const lv_point_precise_t *poly, uint8_t np, int32_t y,
                               line_fill_clip_t *clip)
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
        if (xs[i + 1] <= xs[i]) continue;
        if (!in_band) {
            fill_span(layer, rdsc, xs[i], xs[i + 1], y);
            continue;
        }
        line_fill_span_clipped(layer, rdsc, clip, xs[i], xs[i + 1], y);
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

/* `clip`: an already-built line_fill_clip_t (line_fill_clip_build() above),
 * or NULL for the plain unclipped fast path this function has always had -
 * never built or freed here, so a caller issuing several fills/strokes
 * against the same box's `clip` (line_draw_cb below) pays the mask's own
 * setup/teardown once, not once per call. @req UI-48 */
static void line_fill_polygon(lv_layer_t *layer, const lv_point_precise_t *pt,
                              uint8_t n, lv_color_t color, line_fill_clip_t *clip)
{
    if (n < 3) return;    /* nothing closes into an area below a line/point */
    int32_t min_y = pt[0].y, max_y = pt[0].y;
    for (uint8_t i = 1; i < n; i++) {
        if (pt[i].y < min_y) min_y = pt[i].y;
        if (pt[i].y > max_y) max_y = pt[i].y;
    }
    if (max_y <= min_y) return;

    lv_draw_rect_dsc_t rdsc;
    lv_draw_rect_dsc_init(&rdsc);
    rdsc.bg_color = color;
    rdsc.bg_opa = LV_OPA_COVER;

    for (int32_t y = min_y; y < max_y; y++)
        line_fill_scanline(layer, &rdsc, pt, n, y, clip);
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

/* Extracted out of line_draw_cb() to keep its own CCN under the gate - one
 * segment, clipped-stroke or plain lv_draw_line(), per `step`. `clip`:
 * already built once by the caller (line_draw_cb below), shared across
 * every segment this call draws - never rebuilt per segment. */
static void line_draw_segments(line_draw_t *ld, lv_layer_t *layer, const lv_area_t *area,
                                lv_color_t track, uint8_t step, line_fill_clip_t *clip)
{
    /* Loop-invariant - the same decision on every segment this call draws,
     * hoisted rather than re-derived `ld->n / step` times. */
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
        lv_draw_line_dsc_t dsc;
        lv_draw_line_dsc_init(&dsc);
        dsc.p1.x = x1;
        dsc.p1.y = y1;
        dsc.p2.x = x2;
        dsc.p2.y = y2;
        dsc.color = track;
        dsc.width = ld->width;
        dsc.round_start = 1;
        dsc.round_end = 1;
        lv_draw_line(layer, &dsc);
    }
}

static void line_draw_cb(lv_event_t *e)
{
    line_draw_t *ld = lv_event_get_user_data(e);
    if (!ld) return;
    if (lv_event_get_code(e) == LV_EVENT_REFR_EXT_DRAW_SIZE) {
        int32_t ext = LUMILANG_LINE_EXT_DRAW;
        if (ld->flow_active && line_flow_dot_r(ld) + 2 > ext) ext = line_flow_dot_r(ld) + 2;
        if (ld->turns) ext = line_turn_ext(ld, ext);
        lv_event_set_ext_draw_size(e, ext);
        return;
    }
    if (ld->n < 2) return;
    lv_layer_t *layer = lv_event_get_layer(e);
    /* lv_draw_line() draws in the LAYER's own coordinates, not the object's
     * local ones - ld->pt[] is stored local (percentages of the box, the
     * document's own coordinate system, SPEC.md's "device owns layout"), so
     * the object's own absolute position is added here, at paint time, the
     * same fact lv_example_bar_6.c's lv_obj_get_coords() call is for. */
    lv_area_t area;
    lv_obj_get_coords(lv_event_get_target_obj(e), &area);
    if (ld->trend_val && ld->trend_count >= 2)
        line_trend_points(ld, area.x2 - area.x1, area.y2 - area.y1);
    /* `points` (and `needle`, always exactly 2) is a connected polyline -
     * i to i+1, every i. `ticks` (ld->paired) is n/2 disjoint segments -
     * 0-1, 2-3, ... - so consecutive marks are never joined into a zigzag.
     * @req UI-32 */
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
    /* Fill first, so the stroke draws on top of it. @req UI-43 @req UI-50 */
    if (ld->closed) {
        lv_point_precise_t abs_pt[LUMILANG_LINE_MAX_POINTS];
        for (uint8_t i = 0; i < ld->n; i++) {
            abs_pt[i].x = ld->pt[i].x + area.x1;
            abs_pt[i].y = ld->pt[i].y + area.y1;
        }
        line_fill_polygon(layer, abs_pt, ld->n, ld->fill_color, clip);
    }
    if (ld->stroke) line_draw_segments(ld, layer, &area, track, step, clip);
    line_flow_draw(ld, layer, &area);
    line_fill_clip_free(clip);
}

/* THE CALLBACK POINTER IS THE TAG, the same fact lumilang_action.inc's verb
 * readers are built on: a line's draw state is this event registration's own
 * user_data, not lv_obj_set_user_data() - that slot already holds the node's
 * `id` (build()), and a line can carry one like any other node. */
static line_draw_t *line_draw_of(lv_obj_t *o)
{
    uint32_t n = lv_obj_get_event_count(o);
    for (uint32_t i = 0; i < n; i++) {
        lv_event_dsc_t *d = lv_obj_get_event_dsc(o, i);
        if (d && lv_event_dsc_get_cb(d) == line_draw_cb)
            return (line_draw_t *) lv_event_dsc_get_user_data(d);
    }
    return NULL;
}

/* Not guarded by lv_obj_check_type(): a bare lv_obj is indistinguishable by
 * class from a box/row/spacer now, so "is this a line" is "did build() ever
 * register line_draw_cb on it", exactly what line_draw_of() answers - the
 * label build() centres inside a `button` or `arc` carrying `text` runs
 * through this same apply_style_obj() call and finds none. @req UI-29 */
static void apply_line_style(ctx_t *c, lv_obj_t *o, lumiv_t st, lumiv_t when)
{
    line_draw_t *ld = line_draw_of(o);
    if (!ld) return;
    lumiv_t v;
    lumiv_t w = patched_in(c, st, when, LUMIK_LINE_W);
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_LINE_COLOR))) ld->color = token_of(v);
    if (lumiv_ok(w)) ld->width = length_of(c, w, LUMIK_LINE_W, "style", 0);
    ld->stroke |= lumiv_ok(v) || lumiv_ok(w);
    /* A line never fills; a polygon always does. @req UI-50 */
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_FILL_COLOR)))
        ld->fill_color = token_of(v);
}

/* A two-stop fill gradient, written as `bg_grad_color`/`bg_grad_dir` - style
 * values - rather than the `bg_grad` descriptor LVGL would have to own, which
 * is what holds the cost to two properties on the object. On a `bar` or
 * `slider` it paints the INDICATOR, the fill whose extent is the value; `bg`
 * goes on painting the box behind it (SPEC.md section 5). @req UI-40 */
static void apply_grad_style(ctx_t *c, lv_obj_t *o, lumiv_t st, lumiv_t when)
{
    lumiv_t v = patched_in(c, st, when, LUMIK_BG_TO);
    if (!lumiv_ok(v)) return;

    /* A 1-bit panel has no value between its inks, so the ramp is a flat fill
     * there and SPEC.md section 10 requires that be named, not taken quietly.
     * `grey` and `palette` keep it - they have levels to spend. @req UI-40 */
    if (lumilang_theme_cfg()->display == LUMILANG_DISPLAY_MONO) {
        ESP_LOGW(TAG, "bg_to: a mono panel has no ramp to draw; "
                      "the fill is flat");
        c->rep->ignored_props++;
        return;
    }

    lv_style_selector_t part = (lv_obj_check_type(o, &lv_bar_class) ||
                                lv_obj_check_type(o, &lv_slider_class))
                               ? LV_PART_INDICATOR : LV_PART_MAIN;
    lumiv_t ax = patched_in(c, st, when, LUMIK_BG_AXIS);
    lv_obj_set_style_bg_grad_color(o, token_of(v), part);
    lv_obj_set_style_bg_grad_dir(o, lumiv_ok(ax) && lumiv_vocab(ax) == LUMIVV_V
                                    ? LV_GRAD_DIR_VER : LV_GRAD_DIR_HOR, part);
}

/* Every read goes through patched(), so a class carries its own breakpoints as
 * a node does. The LAYOUT half of a class reaches the object through P()
 * instead. @req UI-19 */
static void apply_style_obj(ctx_t *c, lv_obj_t *o, lumiv_t st)
{
    lumiv_t when = lumiv_get(st, LUMIK_WHEN);
    lumiv_t v;
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_BG))) {
        lv_obj_set_style_bg_color(o, token_of(v), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(o, LV_OPA_COVER, LV_PART_MAIN);
        hairline_if_no_ladder(c, o, st, when, lumiv_vocab(v));
    }
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_COLOR)))
        lv_obj_set_style_text_color(o, token_of(v), LV_PART_MAIN);
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_BORDER)))
        lv_obj_set_style_border_color(o, token_of(v), LV_PART_MAIN);
    /* length_of(): device pixels or millimetres, never a percentage. #65. */
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_BORDER_W)))
        lv_obj_set_style_border_width(o, length_of(c, v, LUMIK_BORDER_W, "style", 0),
                                      LV_PART_MAIN);
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_RADIUS)))
        lv_obj_set_style_radius(o, length_of(c, v, LUMIK_RADIUS, "style", 0),
                                LV_PART_MAIN);
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_PAD)))
        lv_obj_set_style_pad_all(o, length_of(c, v, LUMIK_PAD, "style", 0),
                                 LV_PART_MAIN);
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_OPA)))
        lv_obj_set_style_opa(o, (lv_opa_t) lumiv_int(v, 0), LV_PART_MAIN);
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_FONT))) {
        const lv_font_t *f = font_role_v(scaled_role_v(lumiv_vocab(v)));
        if (f) lv_obj_set_style_text_font(o, f, LV_PART_MAIN);
    }

    apply_grad_style(c, o, st, when);
    apply_arc_style(c, o, st, when);
    apply_scale_style(c, o, st, when);
    apply_line_style(c, o, st, when);
}

/* Structural, not a value: swapping `lit` for `dim` in place would mean
 * unsetting what the outgoing branch set, and a style does not record that.
 * ONCE PER BUILT OBJECT, not inside flatten_ref(), which runs under a memo a
 * build evicts and refills. @req UI-8 @req DEV-3 */
static void record_cond_refs(ctx_t *c, lv_obj_t *o, lumiv_t ref, int depth)
{
    if (!lumiv_ok(ref) || depth > LUMILANG_NODE_CLASSES) return;
    if (lumiv_is_arr(ref)) {
        LUMIV_FOREACH(r, ref) record_cond_refs(c, o, r, depth + 1);
    } else if (lumiv_is_obj(ref) && lumiv_ok(lumiv_get(ref, LUMIK__))) {
        bool on = truthy(c, ref);
        if (state_binding(ref)) lumip_add(c, o, ref, LUMIP_COND, on);
        record_cond_refs(c, o, lumiv_get(ref, on ? LUMIK_THEN : LUMIK_ELSE), depth + 1);
    }
}

/* Application order here so the last class named wins the paint, and in reverse
 * in P() so the same class wins a property. @req UI-8 @req UI-19 */
/* STYLE_CTX_ID's half of a class: not written to the object at all, but into
 * the build context, where the subtree inherits it (build() restores it on the
 * way out). Deliberately not on apply_style_obj()'s (c, o, st, when) chain -
 * that chain is the paint path lumilang/test_lumilang.py holds lumilangcheck's LVGL
 * pool model to. @req UI-37 */
static void apply_style_ctx(ctx_t *c, lumiv_t st)
{
    lumiv_t when = lumiv_get(st, LUMIK_WHEN), v;
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_ROUTE_GAP)))
        c->route_gap = length_of(c, v, LUMIK_ROUTE_GAP, "style", c->route_gap);
    /* `clip_want` alone - no lv_style_t property, no `o` needed here; build()
     * reads it back once every class in this node's own `s` list has
     * applied, and turns it into a flag on `o` (set_clip_flag()). @req
     * UI-48 */
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_CLIP)))
        c->clip_want = lumiv_is_true(v);
}

static void apply_styles(ctx_t *c, lv_obj_t *o, lumiv_t node)
{
    /* Fresh per node, THIS node's own classes only - apply_style_obj() (via
     * LUMIK_CLIP above) may set it true again below; build() reads it back
     * once this whole call returns. @req UI-48 */
    c->clip_want = false;
    if (!lumiv_ok(c->styles)) return;
    resolve_node_classes(c, node);
    record_cond_refs(c, o, doc_node(c, c->cls_ref), 0);
    for (int i = 0; i < c->n_cls; i++) {
        apply_style_obj(c, o, doc_node(c, c->cls[i]));
        apply_style_ctx(c, doc_node(c, c->cls[i]));
    }
}

/* A class is where an unread key is least visible: nothing in the schema stands
 * between a typo and a screen that ignores it. @req FMT-1 @req UI-19 */
static void count_ignored_style_body(ctx_t *c, lumiv_t body, const char *name,
                                     int namelen, bool in_when, bool active,
                                     uint32_t *mask)
{
    LUMIV_FOREACH(v, body) {
        int key = lumiv_key(v);
        if (key == LUMIK_NONE) continue;
        if (key == LUMIK_WHEN) {
            /* Naming it beats reporting its contents as eighteen unknown keys.
             */
            if (in_when) {
                c->rep->ignored_props++;
                ESP_LOGW(TAG, "style '%.*s': a `when` inside a `when` is not read here",
                         namelen, name);
                continue;
            }
            LUMIV_FOREACH(patch, v) {
                if (!lumiv_is_obj(patch)) continue;
                /* Which size class a patch is for decides only whether its keys
                 * enter the mask, not whether they are READ at all. */
                int pk = lumiv_key(patch);
                bool on = false;
                if (pk >= LUMIK_CLASS_FIRST && pk < LUMIK_CLASS_FIRST + N_CLASSES)
                    on = c->active[pk - LUMIK_CLASS_FIRST];
                count_ignored_style_body(c, patch, name, namelen, true, on, mask);
            }
            continue;
        }
        int idx = class_key_index(key);
        bool known = idx >= 0;
        if (known) {
            /* A key inside an INACTIVE `when` counts as read - this panel is
             * simply not in that class - but must not enter the mask, which
             * describes what P()'s walk would find. */
            if (mask && !(in_when && !active)) *mask |= 1u << idx;
        } else {
            known = is_style_paint_key(key);
        }
        if (!known) {
            unsigned klen = 0;
            const char *ks = luminode_key_span(v.d, v.h, &klen);
            c->rep->ignored_props++;
            ESP_LOGW(TAG, "'%.*s' in style '%.*s' is not read here",
                     (int) klen, ks ? ks : "", namelen, name);
        }
    }
}

/* Both questions ask the same thing of the same key, so they are asked together
 * and the mask is kept for the render. @req UI-19 @req CAP-3 */
static void count_ignored_styles(ctx_t *c, lumiv_t styles)
{
    LUMIV_FOREACH(st, styles) {
        if (!lumiv_is_obj(st)) continue;
        uint32_t m = 0;
        unsigned nlen = 0;
        const char *nm = luminode_key_span(st.d, st.h, &nlen);
        count_ignored_style_body(c, st, nm ? nm : "?", nm ? (int) nlen : 1,
                                 false, true, &m);
        if (c->n_masks < LUMILANG_STYLE_MASKS) {
            c->masks[c->n_masks].of = st.h;
            c->masks[c->n_masks].keys = m;
            c->n_masks++;
        }
    }
}

/* ------------------------------------------------- one refresh per object --
 *
 * `lv_obj_set_style_*()` is a setter that is also a NOTIFICATION, and a build
 * throws every one away with the next - so refreshing is suppressed and done
 * once per object. ~/research/lumilang-style-batch.md.
 *
 * THREE FACTS ABOUT LVGL 9.4, read out of the pinned source:
 *
 * 1. `lv_obj_enable_style_refresh()` writes ONE GLOBAL BOOL (`style_refr`,
 *    lv_obj_style.c:22) with no getter, so s_batch_depth is this file's own.
 * 2. LVGL RE-ENABLES IT UNCONDITIONALLY at the end of
 *    `lv_obj_class_init_obj()` and `lv_obj_destructor()` - the complete list -
 *    so a batch is re-armed after every create and delete.
 * 3. `refresh_children_style()` only INVALIDATES a descendant; it does not call
 *    `lv_obj_refresh_ext_draw_size()` or `lv_obj_update_layer_type()` there.
 *
 * NOTHING IN THIS TREE CAN SEE A MISSED REFRESH - an arm with batch_finish()
 * stubbed out draws every framebuffer identically - so anything that writes a
 * transform, `opa_layered` or a `blend_mode` must bring its own pixel test.
 *
 * THE RULE THE REST OF THE FILE KEEPS: a batch is a span of style WRITES with
 * no geometry READ inside it. */

static int s_batch_depth;

/* A no-op outside a batch, where LVGL's own state must win. */
static inline lv_obj_t *batch_rearm(lv_obj_t *o)
{
    if (s_batch_depth) lv_obj_enable_style_refresh(false);
    return o;
}

static void batch_begin(void)
{
    s_batch_depth++;
    lv_obj_enable_style_refresh(false);
}

/* THE INVARIANT: a node's style writes all happen BEFORE its children are
 * built - `lv_obj_refresh_style()` walks the whole subtree, so from an ancestor
 * of a finished tree it runs once per level. */
static void batch_finish(lv_obj_t *o)
{
    if (!o) return;
    lv_obj_enable_style_refresh(true);
    lv_obj_refresh_style(o, LV_PART_ANY, LV_STYLE_PROP_ANY);
    batch_rearm(NULL);
}

/* NO SWEEP OF THE BUILT TREE: the only sweep the public API offers does not
 * call lv_obj_refresh_ext_draw_size() or lv_obj_update_layer_type() on a
 * descendant, which are exactly the two that go wrong when a batch_finish() is
 * missed. The depth counter stops an inner batch un-suppressing an outer one.
 */
static void batch_end(void)
{
    if (s_batch_depth > 0) s_batch_depth--;
    lv_obj_enable_style_refresh(true);
    batch_rearm(NULL);
}

static lv_obj_t *build(ctx_t *c, lv_obj_t *parent, lumiv_t node, flow_t pflow);

