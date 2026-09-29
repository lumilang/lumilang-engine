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
    expr_pool_entry_t *pool;  /* a reference into the pool above - not an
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
     * document. cur_value is this line's lv_arc_get_value() equivalent:
     * nothing in LVGL can read a custom draw's own state back, so this is
     * where the sweep's current position actually lives. @req UI-30 */
    bool has_needle;
    /* `ticks` keeps its from/to in n_from/n_to and inner/outer in n_min/n_max. */
    int32_t n_min, n_max, n_length, n_from, n_to;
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
    /* The `repeat` instance this line was built in (lumiv_none() outside one):
     * a later tick, resize or patch reads its binding names in that
     * instance's slot. @req UI-51 */
    lumiv_t repeat_binding;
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

/* "Half the box's own shorter side" - the same bound `line_polar_point()`'s
 * own `radius_pct` and `clip`'s own mask radius (line_fill_polygon() below)
 * both clamp against, one shared place for the idiom rather than two. */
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

/* `a` grown to hold `b` (lv_area_join() is LVGL-private). */
static void area_join(lv_area_t *a, const lv_area_t *b)
{
    a->x1 = LV_MIN(a->x1, b->x1);
    a->y1 = LV_MIN(a->y1, b->y1);
    a->x2 = LV_MAX(a->x2, b->x2);
    a->y2 = LV_MAX(a->y2, b->y2);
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
 * `lumilangcheck.js` refuses the authoring mistake that leads here. Split out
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

/* One entry per reserved identifier, its own resolver - the same
 * table-driven shape `PXD_SUFFIXES` (above) already uses for desugaring,
 * applied here to keep `pt_expr_lookup()` itself a single scan rather
 * than a five-way if-chain (complexcheck). @req UI-43 @req UI-44 */
static const struct { const char *name; unsigned len;
                      double (*value)(const pt_expr_lookup_ctx_t *); } PT_EXPR_RESERVED[] = {
    { "vw", 2, pt_expr_vw_value }, { "vh", 2, pt_expr_vh_value },
    { "mm", 2, pt_expr_mm_value }, { "pct", 3, pt_expr_pct_value },
    { "progress", 8, pt_expr_progress_value_ctx },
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

/* One coordinate of point `idx` into src[]. @req UI-50 */
static void line_pt_put(line_draw_t *ld, uint8_t idx, uint8_t coord, double v)
{
    line_src(ld)[2 * idx + coord] = (float) line_pt_clamp(ld->polar >> idx & 1u, coord, v);
}

/* pt[] from src[]: a polar point measured from the box centre, then every
 * point turned by `rot` about it, in pixels so a turn is rigid in any box.
 * True if a pixel moved. @req UI-50 */
static bool line_project(line_draw_t *ld, int32_t w, int32_t h)
{
    const double rad = LUMIEXPR_PI / 180.0;
    double turn = (double) ld->rot + ld->spin;
    double cr = cos(turn * rad), sr = sin(turn * rad), cx = w / 2.0, cy = h / 2.0;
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

/* The points' bounding box, inclusive of the last point. */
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

/* Recompute every dynamic point run this line has, into `ld->pt[]` - the
 * same array line_draw_cb() strokes/fills. `count == 1`: `i`/`total` are
 * the point's own absolute index/`ld->n` (UI-41's window-blinds
 * precedent); a `repeat` block's own run: `[0, count)`/`count`. Returns
 * true if any point moved - anim_apply()'s 4.2x arc guard
 * (lumilang_motion.inc) for the same reason: most frames round to pixels already on
 * screen, and invalidating is the expensive part. @req UI-43 */
static bool line_pt_expr_apply(line_draw_t *ld, int32_t w, int32_t h,
                               uint32_t tick, lumiexpr_lookup_fn lookup, void *user)
{
    bool eased_only = s_ease_mode == EASE_FRAME && w == ld->applied_w && h == ld->applied_h;
    ld->applied_w = w;
    ld->applied_h = h;
    for (uint8_t k = 0; k < ld->n_pt_expr; k++) {
        line_pt_expr_t *pe = &ld->pt_expr[k];
        if (eased_only && !pe->eased) continue;
        pt_expr_lookup_ctx_t lc = { .box_w = w, .box_h = h, .axis = pe->coord,
                                    .tick = tick, .period_ms = pe->period_ms,
                                    .inner = lookup, .inner_user = user };
        uint8_t n = pe->count ? pe->count : 1;
        for (uint8_t j = 0; j < n; j++) {
            int32_t i = (n == 1) ? pe->pt_idx : j;
            int32_t total = (n == 1) ? ld->n : n;
            double v = lumiexpr_eval(&pe->pool->expr, i, total, tick, pt_expr_lookup, &lc);
            line_pt_put(ld, (uint8_t) (pe->pt_idx + j), pe->coord, v);
        }
    }
    /* Every point, as the box stands now - not only the ones whose source moved. */
    return line_project(ld, w, h);
}

/* line_pt_expr_apply()'s lookup for the tick and resize triggers below:
 * `ld`'s own build-time repeat identity stands in for the ctx_t neither
 * has (lumilang_live_state_lookup(), lumilang_internal.h). @req UI-51 */
static double line_pt_expr_tick_lookup(void *user, const char *name, unsigned len, bool *found)
{
    const line_draw_t *ld = (const line_draw_t *) user;
    return lumilang_live_state_lookup(ld->repeat_binding, ld->repeat_i, name, len, found);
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
