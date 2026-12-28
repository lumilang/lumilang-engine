#pragma once
/* What the build reads off a document node for its record. A part of lumilang.c. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* ----------------------------------------------------------------- build -- */

/* Whether an `each` is virtualised: only a row or col that scrolls along the axis its items line up on, the
 * one virt_measure() lays out; any other list builds in place. @req UI-15 */
static bool each_scrolls_along(ctx_t *context, lumiv_t node, flow_t flow, bool wrap)
{
    lumiv_t scroll = P(context, node, LUMIK_SCROLL);
    int axis = lumiv_is_str(scroll) ? lumiv_vocab(scroll) : LUMIVV_NONE;
    bool vertical = axis == LUMIVV_Y || axis == LUMIVV_BOTH;
    if ((flow != FLOW_ROW && flow != FLOW_COL) || (!vertical && axis != LUMIVV_X)) return false;
    return vertical == ((flow == FLOW_COL) != wrap);
}

/* The most items an `each` built in place holds: its window, or the whole limit for a wrapping list.
 * @req UI-15 @req CAP-1 */
static int each_room(lumiv_t each, bool wrap)
{
    bool paged;
    int margin, max = each_params(each, &paged, &margin), window = virt_window(margin);
    return wrap || max < window ? max : window;
}

/* The items past each_room() counted and named: a list that cannot scroll shows no more. */
static int each_in_place_count(ctx_t *context, lumiv_t node, int listed, int room)
{
    if (listed <= room) return listed;
    unsigned id_length = 0;
    const char *id = lumiv_span(P(context, node, LUMIK_ID), &id_length);
    context->rep->truncated += listed - room;
    LUMILOG(W, 163, "each '%.*s': %d of %d items built; a list that does not scroll along its items builds at most %d",
         (int) id_length, id ? id : "", room, listed, room);
    return room;
}

/* @cost O(1) per call; bounded: at most 10 digits */
static unsigned decimal_digits(int32_t v)
{
    unsigned d = 1;
    for (; v >= 10; v /= 10) d++;
    return d;
}

/* Nested repeats multiply past 2^32 widgets: a count of numbered ids is held here, never wrapped. @req CAP-1 */
#define LUMILANG_COUNT_HELD (1 << 22)   /* 2^23 times a 255 repeat's 257 overflows int32 */
_Static_assert(LUMILANG_COUNT_HELD <= INT32_MAX / (LUMILANG_REPEAT_MAX_COUNT + 2), "a count plus a held count times a repeat's must fit int32");
_Static_assert(LUMILANG_INSTANCE_IDS <= LUMILANG_REPEAT_MAX_COUNT, "a held count times an each's names must fit int32");

/* repeat_count() of a repeat in the document, counted in sizes_clamped and logged when its written count is past the
 * schema's cap and so held there: numbered_walk() meets each repeat once per load. @req CAP-1 @req SEC-22 */
static int32_t repeat_count_reported(lumiv_t node)
{
    int32_t written = lumiv_int(lumiv_get(node, LUMIK_COUNT), 0);
    if (written > LUMILANG_REPEAT_MAX_COUNT) {
        s_guard.sizes_clamped++;
        LUMILOG(W, 171, "a repeat count of %d is past %d: %d copies are built, the rest dropped", (int) written,
             LUMILANG_REPEAT_MAX_COUNT, LUMILANG_REPEAT_MAX_COUNT);
    }
    return repeat_count(node);
}

/* The arena room instance_id_of() can take under `node`: inside `mult`
 * instances (0 outside any), every `id` numbered 0..mult-1, `*left` ids at most. */
/* @cost O(subtree + ids) per call; ids <= LUMILANG_INSTANCE_IDS, counted down in *left */
static size_t numbered_walk(lumiv_t node, int32_t mult, int *left)
{
    size_t n = 0;
    unsigned len = 0;
    lumiv_span(lumiv_get(node, LUMIK_ID), &len);
    /* Every number at the widest one's digits: a scrolled list numbers any 64. */
    size_t one = (len > 19 ? 19u : len) + 2 + decimal_digits(mult - 1);
    for (int32_t i = 0; len && i < mult && *left > 0; i++, (*left)--)
        n += one < LUMILANG_INSTANCE_ID_LEN ? one : LUMILANG_INSTANCE_ID_LEN;
    int32_t below = mult ? mult : 1, own = 0;
    lumiv_t each = lumiv_get(node, LUMIK_EACH);
    if (lumiv_is_obj(each)) {
        bool paged;
        int margin;
        own = each_params(each, &paged, &margin);
    } else if (lumiv_vocab(lumiv_get(node, LUMIK_TYPE)) == LUMIVV_REPEAT) {
        own = repeat_count_reported(node);
    }
    below = own ? below * LV_MIN(own, LUMILANG_INSTANCE_IDS) : mult;   /* the arena keeps no more names than that */
    if (below > LUMILANG_COUNT_HELD) below = LUMILANG_COUNT_HELD;
    LUMIV_FOREACH(k, lumiv_get(node, LUMIK_CHILDREN)) n += numbered_walk(k, below, left);
    return n;
}

/* Room for every numbered id a render of `doc` can make, however it scrolls;
 * each instance numbers its definition's own. */
/* @cost O(scopes x definition) per build; scopes <= 2047, each walking its definition once */
static size_t numbered_needed(lumiv_t doc, const lumilang_scopes_t *t)
{
    int left = LUMILANG_INSTANCE_IDS;
    size_t n = numbered_walk(lumiv_get(doc, LUMIK_ROOT), 0, &left);
    if (LUMILANG_DOC_LAYERS) LUMIV_FOREACH(l, lumiv_get(doc, LUMIK_LAYERS)) n += numbered_walk(lumiv_get(l, LUMIK_ROOT), 0, &left);
    for (uint16_t s = 1; s < t->n; s++)
        if (!t->s[s].copy) n += numbered_walk(lumiv_of(doc.d, t->s[s].def), 0, &left);
    return n;
}

/* A repeat's walk: what `c` held before it, and its children; its instance is `c`'s own repeat_i. */
typedef struct { repeat_scope_t rs; lumiv_t kids; uint32_t seed, outer; } repeat_walk_t;

/* The child after `k` to build, instance by instance; none once `c` holds what it held before. */
/* @cost O(count) per call; count <= 255 (LUMILANG_REPEAT_MAX_COUNT), the instances with no children it steps over */
static __attribute__((noinline)) lumiv_t repeat_next(ctx_t *c, repeat_walk_t *w, lumiv_t k)
{
    for (k = lumiv_next(k); !lumiv_ok(k); k = lumiv_first(w->kids)) {
        if (++c->repeat_i >= c->repeat_total) {
            c->repeat_path = w->outer;
            repeat_scope_swap(c, &w->rs);
            return lumiv_none();
        }
        c->repeat_path = lumim_fnv_word(w->seed, (uint32_t) c->repeat_i);
    }
    return k;
}

/* Repeat `node`'s walk begun, its first instance swapped into `c`; its first child to build. */
/* @cost O(count) per repeat; count <= 255, as repeat_next */
static __attribute__((noinline)) lumiv_t repeat_first(ctx_t *c, lumiv_t node, repeat_walk_t *w)
{
    w->rs = (repeat_scope_t) { true, -1, repeat_count(node), lumiv_get(node, LUMIK_BINDING) };
    w->rs.binding.s = c->fs;
    repeat_scope_swap(c, &w->rs);
    w->kids = lumiv_get(node, LUMIK_CHILDREN);
    w->outer = c->repeat_path;
    w->seed = lumim_fnv_word(w->outer, node.h);
    return repeat_next(c, w, lumiv_none());
}

/* The children of repeat `rep`'s copy number `index` (lumis_copy()), read in that copy's scope; none past the last copy,
 * and for a repeat that is not one of instances. */
/* @cost O(scopes) per call; scopes <= 2047 (lumis_copy searches linearly) */
static lumiv_t repeat_copy_children(const ctx_t *c, lumiv_t rep, int32_t index)
{
    uint16_t copy = lumis_copy(c->scopes, rep.h, LUMIS_INDEX(rep.s), index);
    if (!copy) return lumiv_none();
    lumiv_t kids = lumiv_get_out(rep, LUMIK_CHILDREN);
    kids.s = (uint16_t) (copy | (rep.s & LUMIS_BARE));
    return kids;
}

typedef struct { const char *key; unsigned len; long n; } page_t;   /* a page's KEY and N: page_of() */

/* @req UI-35 - a transition's timing is the state role's on this glass; a
 * document's `transition-duration` only shortens it. */
/* The look rows `transition-property` may name -
 * lumilang-tools/packages/lumilangcheck/motion.json's transition_props, the ones LVGL repaints without a layout pass: a row of
 * lumilang_look.inc, TRANSITION_STROKE for the two stroke names, which are accepted and ignored, TRANSITION_NONE else. */
#define TRANSITION_STROKE 0xFEu
#define TRANSITION_NONE 0xFFu
static uint8_t transition_prop(lumiv_t property)   // namecheck: ok transition-property's own word
{
    switch (lumiv_is_str(property) ? lumiv_vocab(property) : (int) LUMIVV_FREE) {
    case LUMIVV_BACKGROUND_COLOR: return LP_BG;
    case LUMIVV_BACKGROUND_OPACITY: return LP_BG_OPA;
    case LUMIVV_COLOR:            return LP_TEXT;
    case LUMIVV_OPACITY:          return LP_OPA;
    case LUMIVV_BORDER_COLOR:     return LP_BORDER;
    case LUMIVV_BORDER_RADIUS:    return LP_RADIUS;
    case LUMIVV_STROKE_COLOR: case LUMIVV_STROKE_WIDTH: return TRANSITION_STROKE;
    default:                   return TRANSITION_NONE;
    }
}

/* False, logged and counted, when the pair is not a transition; the span is held to the motion cap. */
/* @cost O(1) per node; bounded: a node's keys */
static bool transition_read(ctx_t *context, lumiv_t property_name, lumiv_t duration, lumilang_motion_t role, uint8_t *row, int32_t *span_ms)
{
    *row = transition_prop(property_name);
    *span_ms = lumiv_is_num(duration) ? lumiv_int(duration, 0) : (int32_t) role.ms;
    if (*span_ms > (int32_t) lumilang_motion_cap_ms()) *span_ms = (int32_t) lumilang_motion_cap_ms();
    if (*row != TRANSITION_NONE && !(lumiv_ok(duration) && !lumiv_is_num(duration))) return true;
    unsigned plen = 0;
    const char *name_text = lumiv_span(property_name, &plen);
    LUMILOG(W, 20, "transition-property '%.*s' / transition-duration: not a transition here",
             (int) plen, name_text ? name_text : "");
    context->rep->ignored_props++;
    return false;
}

/* @req UI-36 - `flow` on a `line`: `count` particles, the loop period from
 * the bound `value` through the model. Declared is counted; drawn only where
 * the class draws it. A stated `value` that will not read as a number falls
 * to `min`, which bound_value() (lumilang.c) already does for every other bound
 * magnitude and which now means rest; it used to fall to `max`. */
/* @cost O(names) per node; names = state names */
static void apply_flow(ctx_t *c, line_draw_t *ld, lumiv_t mo, lumilang_display_t disp)
{
    if (!LUMILANG_FLOWS) return (void) (s_part_left_out = "flows");   /* the part is left out @req UI-208 */
    int32_t cnt = lumiv_int(lumiv_get(mo, LUMIK_COUNT), 3);
    cnt = clampi(cnt, 1, LUMILANG_FLOW_COUNT_MAX);
    lumiv_t val = lumiv_get(mo, LUMIK_VALUE);
    bound_range_t range = bound_range_of(val);
    int32_t reading = lumiv_ok(val) ? bound_value_reading(c, val, range, range.min) : range.max;
    c->rep->motion_declared++;
    if (!lumilang_motion_draws(disp, "flow")) return;
    line_flow_init(ld, (uint8_t) cnt, range, reading);
}

/* An ambient kind nothing draws here, named and counted (the records' walk names it too, tree_walk_key()). */
static inline __attribute__((always_inline)) void motion_declared(ctx_t *c, const char *ks, unsigned klen, lumilang_display_t disp)
{
    char kb[24];
    snprintf(kb, sizeof kb, "%.*s", ks ? (int) klen : 1, ks ? ks : "?");
    LUMILOG(W, 22, "motion '%s' declared; %s", kb,
             lumilang_motion_draws(disp, kb) ? "no such kind is rendered yet"
                                          : "this display draws no ambient kind");
    c->rep->motion_declared++;
}

/* `[x, y]`, `{x, y}` or `{radius, angle}` - one point, not a `repeat`. @req UI-50 */
static bool line_pt_is_position(lumiv_t item)
{
    return lumiv_is_arr(item) || lumiv_ok(lumiv_get(item, LUMIK_X)) || lumiv_ok(lumiv_get(item, LUMIK_RADIUS));
}

/* How many expanded points a single `points`-array ITEM contributes: 1 for
 * a position, a `repeat` block's own `count` (1..LUMILANG_REPEAT_MAX_COUNT, as
 * lumilangcheck reads it). @req UI-43 */
static unsigned line_pt_item_count(lumiv_t item)
{
    if (line_pt_is_position(item)) return 1;
    lumiv_t rep = lumiv_get(item, LUMIK_REPEAT);
    if (!lumiv_is_obj(rep)) return 0;
    int32_t count = clampi(lumiv_int(lumiv_get(rep, LUMIK_COUNT), 0), 1, LUMILANG_REPEAT_MAX_COUNT);
    return (unsigned) count;
}

/* `line_pt_item_count()`, clamped against however much of the
 * LUMILANG_POINTS_MAX_EXPANDED budget `seen` points have already used - the
 * ONE place that clamp is computed, called identically by both
 * line_pt_expand_count() and the classify/seed passes below, so all three
 * walks of the same array agree on exactly where every item's points
 * start. @req UI-43 */
static unsigned line_pt_item_count_clamped(lumiv_t item, unsigned seen, unsigned n_expanded)
{
    if (seen >= n_expanded) return 0;
    unsigned n = line_pt_item_count(item);
    return (seen + n > n_expanded) ? n_expanded - seen : n;
}

/* The point count `points` is written with, uncapped: a packed array's pairs, or every literal entry and `repeat.count`
 * in full, as lumilangcheck.js counts them. Past LUMILANG_POINTS_MAX_EXPANDED the shape is refused, never cut. @req UI-43 */
/* @cost O(items) per line; items = one `points` array's entries */
static unsigned line_pt_expand_count(lumiv_t pts)
{
    unsigned written = lumiv_packed_len(pts);
    if (!written && lumiv_is_arr(pts)) LUMIV_FOREACH(item, pts) written += line_pt_item_count(item);
    return written;
}

/* How many lv_point_precise_t slots this node's own kind needs, in
 * build_line_shape()'s own precedence (points, route, trend). Called before line_draw_init() creates the struct; `route`'s
 * real count is only known later, repeatedly, by route_take()
 * (lumilang_route.inc), so it gets the router's own hard ceiling
 * (LUMILANG_ROUTE_CURVE_SEGMENTS + 1) instead of a guess. An ESTIMATE only:
 * every writer (build_line_points/trend, route_take) clamps against
 * ld->n_alloc, the real allocated count, so a mismatch here truncates a
 * render rather than overflowing the allocation. @req UI-32 */
/* @cost O(items) per line; as line_pt_expand_count */
static unsigned line_points_needed(ctx_t *c, lumiv_t node, bool closed, lumiv_t pts)
{
    if (lumiv_ok(pts) || closed) {
        unsigned written = line_pt_expand_count(pts);
        return written > LUMILANG_POINTS_MAX_EXPANDED ? 0 : written;   /* refused in build_line_points() */
    }
    if (lumiv_ok(P(c, node, LUMIK_ROUTE))) return LUMILANG_ROUTE_CURVE_SEGMENTS + 1;
    lumiv_t trend = P(c, node, LUMIK_POC_TREND);
    if (!lumiv_ok(trend)) return 0;
    int32_t count = lumiv_is_obj(trend) ? lumiv_int(lumiv_get(trend, LUMIK_COUNT), 16) : 16;
    return (unsigned) clampi(count, 2, LUMILANG_LINE_MAX_POINTS);
}

/* What line_draw_new() makes a node's line from: read from its node once, the same for every instance of a repeat. */
typedef struct { lumiv_t points; uint32_t bytes, tail; uint16_t count; bool projects, packed, extension; } line_form_t;

/* `pt[]` (lumilang_line_geom.inc) is sized here, once, to line_points_needed()'s estimate; `ld` never moves after (no
 * realloc), so a route/flow sibling's own reference to it stays valid. @req UI-29 @req UI-32 */
/* @cost O(items) per line; as line_points_needed */
static void line_form_read(ctx_t *c, lumiv_t node, bool closed, line_form_t *form)
{
    bool path = LUMILANG_PATHS && closed && lumiv_vocab(lumiv_get(node, LUMIK_TYPE)) == LUMIVV_PATH;
    lumiv_t points = path ? lumiv_none() : P(c, node, LUMIK_POINTS);   /* path_corners() writes a path's own, whatever `points` it states */
    unsigned count = path ? PATH_CORNERS : line_points_needed(c, node, closed, points);
    bool projects = closed || lumiv_ok(points), packed = lumiv_packed_len(points) > 0;
    size_t per_point = sizeof(lv_point_precise_t) + (projects && !packed ? 2 * sizeof(float) : 0);
    bool extension = !projects || lumiv_ok(P(c, node, LUMIK_MOTION));   /* route, trend, or a flow */
    size_t tail = (sizeof(line_draw_t) + count * per_point + 7u) & ~(size_t) 7u;
    *form = (line_form_t) { .points = points, .bytes = (uint32_t) (tail + (extension ? sizeof(line_ext_t) : 0)), .tail = (uint32_t) tail,
                            .count = (uint16_t) count, .projects = projects, .packed = packed, .extension = extension };
}

/* `form`'s line in a block of its own, set as built, NULL with no memory: pixels come once the box is laid out, line_settle(). */
/* @cost O(bytes) per line; bytes as line_form_read() sizes them */
static line_draw_t *line_draw_new(ctx_t *c, const line_form_t *form, bool closed)
{
    line_draw_t *line = lumilang_calloc(1, form->bytes);
    if (!line) return NULL;
    line->x = form->extension ? (line_ext_t *) ((char *) line + form->tail) : (line_ext_t *) &line_ext_none;
    line->projects = form->projects;
    line->color = token_by_id(LUMIVV_OUTLINE);
    line->fill_color = line->color;
    line->closed = closed;
    line->stroke = !closed;
    line->width = LUMILANG_PX(2);
    line->n_alloc = form->count;
    line->repeat_binding = c->in_repeat ? c->repeat_binding : lumiv_none();
    line->repeat_binding.s = c->fs;   /* the scope a tick reads in, set even outside a repeat */
    line->repeat_i = (uint8_t) repeat_i_of(c);
    if (form->packed) {
        line->packed = true;
        line->packed_pts = form->points;
    }
    line->lay_w = line->lay_h = -1;
    return line;
}

/* @cost O(items) per line; as line_form_read */
static line_draw_t *line_draw_alloc(ctx_t *c, lumiv_t node, bool closed)
{
    line_form_t form;
    line_form_read(c, node, closed, &form);
    return line_draw_new(c, &form, closed);
}

/* A `points` coordinate, or a `repeat` block's own `x`/`y`, written as `{"expr": "..."}` (UI-43): its document's one
 * compile of the text with a line's units (lumis_expr_take()); NULL for a plain literal, a malformed object or a failed
 * compile, reported unless `report` is false (build_line_points() looks each up twice; only the second pass's failure
 * counts). @req UI-43 @req UI-44 */
/* @cost O(log compiles + len) per coordinate; len <= 200, compiled once a document */
static lumis_expr_t *line_pt_coord_expr(ctx_t *c, lumiv_t coord, bool report)
{
    const lumilang_scopes_t *table = lumiv_is_bound(coord) ? lumis_table_of(coord.d) : NULL;   /* none: not a document's point */
    if (!table || !lumis_expr_has(coord)) return NULL;
    lumis_expr_t *entry = lumis_expr_take(table, coord, true, false);
    if (entry && entry->e.size) return entry;
    if (report) {
        LUMILOG(W, 23, "line point expression: %s", entry ? "it does not compile" : "no memory for its compile");
        c->rep->ignored_props++;
    }
    return NULL;
}

/* True: `e` needs its own re-evaluation trigger (`tick` or any name, a state key or a box
 * identifier), not a one-off value baked into `ld->pt[]` at build. @req UI-43 */
static bool line_pt_coord_dynamic(const value_code_t *e)
{
    return value_code_ticks(e) || value_code_names(e) > 0;
}

/* `e` is dynamic (line_pt_coord_dynamic()): counts one more dynamic run and folds its tick use into `any_tick`. */
/* @cost O(xnames) per point; xnames <= 8 */
static uint16_t line_pt_note_dynamic(const value_code_t *e, bool *any_tick, uint16_t runs)   // namecheck: ok names as before; the line only widens a point count past 255
{
    /* `progress` needs the tick path a literal `tick` does, though value_code_ticks() never saw it; else it freezes. @req UI-44 */
    *any_tick |= value_code_ticks(e) || (line_pt_expr_names(e) >> PT_PROGRESS & 1u);
    return (uint16_t) (runs + 1);
}

/* A coordinate's compile counted: one more dynamic run when it is dynamic. */
/* @cost O(log compiles + len) per point; as line_pt_coord_expr */
static uint16_t line_pt_classify_coord(ctx_t *c, lumiv_t coord, bool *any_tick, uint16_t n_dyn)   // namecheck: ok names as before; the line only widens a point count past 255
{
    const lumis_expr_t *entry = line_pt_coord_expr(c, coord, false);
    return entry && line_pt_coord_dynamic(&entry->e) ? line_pt_note_dynamic(&entry->e, any_tick, n_dyn) : n_dyn;
}

/* Pass 1 of build_line_points(): how many dynamic runs the expanded points need (one per
 * dynamic axis; a `repeat` block's x or y counts 1 whatever its `count`, UI-43.md) and whether
 * any references `tick`, so the caller knows which trigger to wire. @req UI-43 */
/* @cost O(items x len) per line; items = the points array's entries, the walk stopping at the expanded count, len <= 200 (a coordinate's text, interned once) */
static uint16_t line_pt_classify(ctx_t *c, lumiv_t pts, unsigned n_expanded, bool *any_tick)   // namecheck: ok names as before; the line only widens a point count past 255
{
    uint16_t dynamic_runs = 0;
    *any_tick = false;
    unsigned seen = 0;
    LUMIV_FOREACH(item, pts) {
        if (seen >= n_expanded) break;
        unsigned count = line_pt_item_count_clamped(item, seen, n_expanded);
        if (line_pt_is_position(item)) {
            lumiv_t comp[2];
            line_pt_comps(item, comp);
            for (unsigned axis = 0; axis < 2; axis++) dynamic_runs = line_pt_classify_coord(c, comp[axis], any_tick, dynamic_runs);
            seen += count;
            continue;
        }
        lumiv_t rep = lumiv_get(item, LUMIK_REPEAT);
        if (!lumiv_is_obj(rep) || count == 0) continue;
        dynamic_runs = line_pt_classify_coord(c, lumiv_get(rep, LUMIK_X), any_tick, dynamic_runs);
        dynamic_runs = line_pt_classify_coord(c, lumiv_get(rep, LUMIK_Y), any_tick, dynamic_runs);
        seen += count;
    }
    return dynamic_runs;
}

/* @cost O(xnames x names) per point expression; xnames <= 8, names = state names */
static bool line_pt_run_eased(const value_code_t *e, lumiv_t binding)
{
    if (value_code_ticks(e)) return true;
    for (uint8_t k = 0; k < value_code_names(e); k++) {
        unsigned len = 0;
        const char *nm = value_key(e, k, &len);
        if (lumiv_eased(lumiv_get_name(binding, nm, len))) return true;
    }
    return false;
}

/* Stores one dynamic run into `ld->pt_expr[next_dyn]` when it needs one: a static one-off was seeded and needs nothing
 * more. `keep`: the line reads it after the build (a shapes group decides that in shape_points_fix()). `period_ms` is
 * this run's share of its `repeat` block's `period` (0 for a plain point), eval-time context like `pt_idx`. @req UI-43
 * @req UI-44 */
/* @cost O(xnames x names) per point expression; as line_pt_run_eased */
static uint16_t line_pt_expr_store(line_draw_t *ld, unsigned pt_idx, unsigned count, uint8_t coord, lumis_expr_t *entry,   // namecheck: ok names as before; the line only widens a point count past 255
                                   uint32_t period_ms, bool keep, uint16_t n_dyn, uint16_t next_dyn)   // namecheck: ok names as before; the line only widens a point count past 255
{
    if (!entry || !line_pt_coord_dynamic(&entry->e) || !ld->pt_expr || next_dyn >= n_dyn) return next_dyn;
    entry->keep |= keep;
    ld->pt_expr[next_dyn] = (line_pt_expr_t) { .pt_idx = (uint16_t) pt_idx, .count = (uint8_t) count, .coord = coord & 1u,
                                               .compile = entry, .period_ms = period_ms,
                                               .eased = line_pt_run_eased(&entry->e, ld->repeat_binding) };
    return (uint16_t) (next_dyn + 1u);
}

/* One literal `[x, y]` item's own two coordinates, into `ld->pt[seen]` and,
 * for any dynamic one, `ld->pt_expr[]`. Returns the updated `next_dyn`.
 * @req UI-43 */
/* @cost O(xnames x names) per point; as line_pt_expr_store */
static uint16_t line_pt_seed_literal(ctx_t *c, line_draw_t *ld, lumiv_t item, unsigned seen,   // namecheck: ok names as before; the line only widens a point count past 255
                                     unsigned n_expanded, uint16_t n_dyn, uint16_t next_dyn, pt_names_t *memo)   // namecheck: ok names as before; the line only widens a point count past 255
{
    lumiv_t comp[2];
    if (line_pt_comps(item, comp)) {
        ld->polar = true;
        line_point_set(ld, 2u * seen, -0.0f);   /* polar from here on: line_pt_put() keeps the sign */
    }
    for (uint8_t coord = 0; coord < 2; coord++) {
        lumiv_t raw = comp[coord];
        if (lumiv_is_num(raw)) {
            line_pt_put(ld, seen, coord, lumiv_number(raw));
            continue;
        }
        lumis_expr_t *entry = line_pt_coord_expr(c, raw, true);
        if (!entry) {
            line_pt_put(ld, seen, coord, 0);
            continue;
        }
        /* A plain point's own `{"expr":...}` is never part of a `repeat`
         * block, so it has no `period` to read - `period_ms` stays 0
         * (`progress` resolves to 0.0 here; lumilangcheck.js refuses a
         * `progress` reference with no `period` sibling in scope at
         * author time, same as a `repeat`'s own missing `period`).
         * @req UI-44 */
        pt_expr_lookup_ctx_t lookup = { .axis = coord, .tick = lv_tick_get(), .context = c, .tx = &entry->e };
        line_pt_put(ld, seen, coord, line_point_evaluate(&entry->e, (int32_t) seen, (int32_t) n_expanded, &lookup, POINT_BOX_FIND, memo));
        next_dyn = line_pt_expr_store(ld, seen, 1, coord, entry, 0, !c->shapes, n_dyn, next_dyn);
    }
    return next_dyn;
}

/* One `repeat` block's own `count` points, from its ONE compiled x/y
 * expression each, into src[seen .. seen+count) and, for either axis
 * that turned out dynamic, `ld->pt_expr[]`. One lookup context, its own
 * `axis` flipped between the x and y evaluation, rather than two
 * near-identical ones. Returns the updated `next_dyn`. @req UI-43 */
/* @cost O(count x instr) per point; count <= LUMILANG_REPEAT_MAX_COUNT points, instr <= 64 */
static uint16_t line_pt_seed_repeat(ctx_t *c, line_draw_t *ld, lumiv_t rep, unsigned seen,   // namecheck: ok names as before; the line only widens a point count past 255
                                    unsigned count, uint16_t n_dyn, uint16_t next_dyn, pt_names_t *memo)   // namecheck: ok names as before; the line only widens a point count past 255
{
    lumis_expr_t *ex = line_pt_coord_expr(c, lumiv_get(rep, LUMIK_X), true);
    lumis_expr_t *ey = line_pt_coord_expr(c, lumiv_get(rep, LUMIK_Y), true);
    /* ONE period for the whole block, shared by its x- and y-run alike
     * (UI-44's own `need`: "one period per repeat block, not per-axis") -
     * read once here, not duplicated per axis. 0: no `period` stated (a
     * document with no `progress` reference has no reason to). */
    uint32_t period_ms = (uint32_t) lumiv_int(lumiv_get(rep, LUMIK_PERIOD), 0);
    pt_expr_lookup_ctx_t lookup = { .tick = lv_tick_get(), .period_ms = period_ms, .context = c };
    for (unsigned k = 0; k < count; k++) {
        unsigned point = seen + k;
        lookup.axis = 0;
        lookup.tx = ex ? &ex->e : NULL;
        line_pt_put(ld, point, 0, ex ? line_point_evaluate(&ex->e, (int32_t) k, (int32_t) count, &lookup, POINT_BOX_FIND, memo) : 0.0f);
        lookup.axis = 1;
        lookup.tx = ey ? &ey->e : NULL;
        line_pt_put(ld, point, 1, ey ? line_point_evaluate(&ey->e, (int32_t) k, (int32_t) count, &lookup, POINT_BOX_FIND, memo) : 0.0f);
    }
    next_dyn = line_pt_expr_store(ld, seen, count, 0, ex, period_ms, !c->shapes, n_dyn, next_dyn);
    next_dyn = line_pt_expr_store(ld, seen, count, 1, ey, period_ms, !c->shapes, n_dyn, next_dyn);
    return next_dyn;
}

/* Pass 2: every point of the expanded array into src[], and every
 * dynamic RUN also into `ld->pt_expr[]` (sized to `n_dyn` by the caller) -
 * `line_pt_seed_literal()`/`_repeat()` do the two item shapes. Returns how
 * many runs it actually stored - matches `n_dyn` unless `ld->pt_expr` is
 * NULL (the allocation failed). @req UI-43 */
/* @cost O(points x instr + items x xnames x names) per line; as its two seeds, the items' counts summing to points <= LUMILANG_POINTS_MAX_EXPANDED */
static uint16_t line_pt_seed(ctx_t *c, line_draw_t *ld, lumiv_t pts, unsigned n_expanded,   // namecheck: ok names as before; the line only widens a point count past 255
                             uint16_t n_dyn)   // namecheck: ok names as before; the line only widens a point count past 255
{
    uint16_t next_run = 0;
    unsigned seen = 0;
    pt_names_t memo;   /* one line's names, read once for all its points (as line_pt_expr_apply()) */
    memo.n = 0;
    LUMIV_FOREACH(item, pts) {
        if (seen >= n_expanded) break;
        unsigned count = line_pt_item_count_clamped(item, seen, n_expanded);
        if (line_pt_is_position(item)) {
            if (count == 0) break;
            next_run = line_pt_seed_literal(c, ld, item, seen, n_expanded, n_dyn, next_run, &memo);
            seen += count;
            continue;
        }
        lumiv_t rep = lumiv_get(item, LUMIK_REPEAT);
        if (!lumiv_is_obj(rep) || count == 0) continue;
        next_run = line_pt_seed_repeat(c, ld, rep, seen, count, n_dyn, next_run, &memo);
        seen += count;
    }
    return next_run;
}

/* `rotate`'s degrees now: a number, a `$` binding or an `expr`, through its own
 * `ease`. `*reads` (may be NULL): it reads state, so a patch must re-read it. @req UI-50 */
/* @cost O(texts + program) per node; as value_number */
static double rotate_value(const ctx_t *c, lumiv_t v, int32_t i, int32_t total, bool *reads)
{
    if (reads) *reads = state_binding(v);
    if (lumiv_is_num(v)) return lumiv_dbl(v);
    double raw = 0.0;
    if (lumiv_is_expr_binding(v)) {
        float number = 0.0f;
        raw = value_number(c, v, i, total, &number, reads) ? number_to_double(number) : 0.0;
    } else {
        lumiv_t n = bound(c, v);
        raw = read_as_number(n) ? lumiv_dbl(n) : 0.0;
    }
    bound_group(c, v, &raw);
    return lumiv_eased(v) ? ease_live(v.h, ease_of(v, i), raw) : raw;
}

/* Sets `ld->rot`; one that reads state is recorded in its repeat instance's
 * scope, as resolve_size() records `height`. @req UI-50 */
/* @cost O(texts + instr) per node; as rotate_value */
static void build_line_rotate(ctx_t *c, lumiv_t node, line_draw_t *ld)
{
    lumiv_t rv = P(c, node, LUMIK_ROTATE);
    if (!lumiv_ok(rv)) return;
    bool reads = false;
    ld->turns = true;
    ld->rot = (float) rotate_value(c, rv, repeat_i_of(c), repeat_total_of(c), &reads);
    if (reads && c->shapes) shapes_track(c, rv, ld->rot);
}

/* A shape's vertices, kept as the document states them (src[]) until
 * line_settle() (lumilang_line_frame.inc) turns them into pixels of the laid-out box.
 * A coordinate may also be `{"expr":...}` (UI-43), read on the same 0-100
 * scale - see line_pt_coord_expr()/line_pt_coord_dynamic() above for the
 * classification this function seeds ld->pt_expr[] from. @req UI-29 @req UI-50 */
/* @cost O(pts x (count x instr + xnames x names)) per line; pts <= LUMILANG_POINTS_MAX_EXPANDED */
static void build_line_points(ctx_t *c, lumiv_t node, line_draw_t *ld)
{
    lumiv_t pts = P(c, node, LUMIK_POINTS);
    unsigned point_count = lumiv_packed_len(pts) || lumiv_is_arr(pts) ? ld->n_alloc : 0;   /* line_points_needed()'s count, 0 past the cap */
    if (!point_count && (point_count = line_pt_expand_count(pts)) > LUMILANG_POINTS_MAX_EXPANDED) {   /* lumilangcheck refuses it too; cut, it would close on the wrong point */
        unsigned id_length = 0;
        const char *id = lumiv_span(P(c, node, LUMIK_ID), &id_length);
        LUMILOG(W, 239, "shape '%.*s': %u points, past %d: not drawn", (int) id_length, id ? id : "", point_count, LUMILANG_POINTS_MAX_EXPANDED);
        c->rep->ignored_props++;
        return;
    }
    if (point_count > ld->n_alloc) point_count = ld->n_alloc;   /* a second clamp, so a mismatch truncates a render, never overflows @req UI-32 */
    if (point_count < 2) {
        LUMILOG(W, 24, "line has fewer than 2 points; nothing to draw");
        c->rep->ignored_props++;
        return;
    }

    build_line_rotate(c, node, ld);
    if (ld->packed) {   /* literal pairs: read in place, nothing to classify or seed */
        ld->n = (uint16_t) point_count;
        return;
    }
    bool any_tick;
    uint16_t dynamic_count = line_pt_classify(c, pts, point_count, &any_tick);
    if (dynamic_count > 0) {
        ld->pt_expr = lumilang_calloc(dynamic_count, sizeof(*ld->pt_expr));
        if (!ld->pt_expr) {
            LUMILOG(W, 25, "line: no memory for %u dynamic point run(s); frozen", dynamic_count);
            c->rep->ignored_props++;
            dynamic_count = 0;
        }
    }
    ld->n = (uint16_t) point_count;
    ld->n_pt_expr = line_pt_seed(c, ld, pts, point_count, dynamic_count);
    /* Trigger wiring (UI-43 #6): `tick` beats everything, continuous
     * re-evaluation already covers a state patch or a resize. Otherwise a
     * real state name is read again by a patch
     * and/or a reserved geometry name (`vw`/`vh`/`mm`/`pct`) is re-read by
     * line_settle() - independent, and a single dynamic run may need both
     * (`"vh - level"` with no `tick`). */
    unsigned names = 0;
    for (unsigned run = 0; run < ld->n_pt_expr; run++) names |= line_pt_expr_names(&ld->pt_expr[run].compile->e);
    ld->pt_expr_resize = (names & PT_NAMES_BOX) != 0;
    if (c->shapes) ld->pt_expr_tick = any_tick;
    else if (any_tick) line_pt_expr_run(ld);
}

/* `trend`: its points are recomputed from the live box every paint. This
 * seeds the ring with the reading the document arrived with (so the first
 * frame is a flat line at the current value, not a spike from zero) and
 * registers the one scalar binding that feeds it. @req UI-38 */
/* @cost O(trend) per node; trend <= 32 */
static void build_line_trend(ctx_t *c, lumiv_t node, line_draw_t *ld)
{
    lumiv_t trend = P(c, node, LUMIK_POC_TREND);
    if (!lumiv_is_obj(trend)) return;
    int32_t count = lumiv_int(lumiv_get(trend, LUMIK_COUNT), 16);
    /* Against ld->n_alloc, not LUMILANG_LINE_MAX_POINTS: line_points_needed() sized it. @req UI-32 */
    if (count < 2 || count > ld->n_alloc) {
        LUMILOG(W, 27, "line: 'poc-trend.count' %d is outside 2..%d; not drawn",
                 (int) count, ld->n_alloc);
        c->rep->ignored_props++;
        return;
    }
    if (!(ld->trend_val = lumilang_calloc((size_t) count, sizeof *ld->trend_val))) {
        LUMILOG(W, 28, "line: no room for %d trend samples; not drawn", (int) count);
        c->rep->ignored_props++;
        return;
    }
    bound_range_t range = bound_range_of(trend);
    ld->x->trend_min = range.min;
    ld->x->trend_max = range.max;
    ld->x->trend_shift = range.shift;
    lumiv_t val = lumiv_get(trend, LUMIK_VALUE);
    int32_t first_reading = bound_value_reading(c, val, range, (range.min + range.max) / 2);
    ld->x->trend_count = (uint8_t) count;
    for (int32_t index = 0; index < count; index++) ld->trend_val[index] = first_reading;
    ld->n = (uint8_t) count;
}

/* The side a route end names; `*length` drops the port only when it is one: `house.x` stays an id. */
static lumilang_side_t route_end_side(const char *name, unsigned *length)
{
    lumilang_side_t side = LUMILANG_SIDE_ANY;
    if (*length > 2 && name[*length - 2] == '.') {
        char port[2] = { name[*length - 1], 0 };
        if (lumilang_side_from(port, &side)) *length -= 2;
    }
    return side;
}

/* `house.n` -> the id span and a port; `house` alone -> the id and ANY; in a
 * component scope the ref takes its prefix, composed into the arena. @req UI-58 */
/* @cost O(1) per end; bounded: a scoped name */
static bool route_end(ctx_t *c, lumiv_t v, const char **id, uint8_t *len, uint8_t *port)
{
    unsigned n = 0;
    const char *s = lumiv_is_str(v) ? lumiv_span(v, &n) : NULL;
    if (s && lumiv_scope(v)) {
        s = scoped_name(c, v, LUMIS_REF);
        n = s ? (unsigned) strlen(s) : 0;
    }
    if (!s || n == 0 || n > 255) return false;
    lumilang_side_t side = route_end_side(s, &n);
    *id = s;
    *len = (uint8_t) n;
    *port = (uint8_t) side;
    return true;
}

/* `route`: the points come from the layout, not the document. The two ends
 * are ids, found once the whole tree exists (a connector is listed before
 * its targets), and the line fills its parent outside the flex flow so it
 * never takes a cell. SPEC 5. @req UI-37 */
/* @cost O(routes) per node; routes = connector lines, a sorted linked-list insert */
static void build_line_route(ctx_t *c, lumiv_t node, line_draw_t *ld)
{
    if (!LUMILANG_ROUTES) return (void) (s_part_left_out = "routes");   /* the part is left out @req UI-208 */
    lumiv_t r = P(c, node, LUMIK_ROUTE);
    /* @lv-obj-del BL2 build_line_route.arm: lv_obj_add_flag lv_obj_set_pos lv_obj_set_size -> none */
    if (!route_end(c, lumiv_get(r, LUMIK_FROM), &ld->x->r_id[0], &ld->x->r_len[0], &ld->x->r_port[0])
            || !route_end(c, lumiv_get(r, LUMIK_TO), &ld->x->r_id[1], &ld->x->r_len[1], &ld->x->r_port[1])) {
        LUMILOG(W, 29, "line: 'route' needs 'from' and 'to' ids; not drawn");
        c->rep->ignored_props++;
        return;
    }
    lumiv_t sh = lumiv_get(r, LUMIK_SHAPE);
    int v = lumiv_is_str(sh) ? lumiv_vocab(sh) : LUMIVV_CURVE;
    ld->x->r_shape = v == LUMIVV_ORTHOGONAL ? LUMILANG_ROUTE_ORTHO
                : v == LUMIVV_STRAIGHT ? LUMILANG_ROUTE_STRAIGHT : LUMILANG_ROUTE_CURVE;
    ld->x->r_gap = c->route_gap > 0 ? c->route_gap : mm_milli_px(LUMILANG_ROUTE_GAP_MM_X100 * 10);
    ld->x->r_slot = -1;
    if (!route_register(ld)) {
        LUMILOG(W, 30, "line: more than %d routes on one screen; not drawn",
                 LUMILANG_ROUTE_MAX_ROUTES);
        c->rep->ignored_props++;
        return;
    }
    ld->routed = true;
}

/* The shape read into `ld`: `points` (a polygon's always), else a needle, ticks, a route or a trend. `o` is NULL for
 * a record's line (lumilang_tree_shapes.inc), which records no patch entry (lumip_add()) and hosts no trend. */
/* @cost O(pts x (count x instr + xnames x names)) per line; as build_line_points */
static void build_line_shape_in(ctx_t *c, lumiv_t node, bool closed, line_draw_t *ld)
{
    if (closed || lumiv_ok(P(c, node, LUMIK_POINTS))) {
        build_line_points(c, node, ld);
        return;
    }
    if (lumiv_ok(P(c, node, LUMIK_ROTATE))) {
        LUMILOG(W, 32, "line: 'rotate' turns 'points' only; not read here");
        c->rep->ignored_props++;
    }
    if (lumiv_ok(P(c, node, LUMIK_ROUTE))) build_line_route(c, node, ld);
    else if (lumiv_ok(P(c, node, LUMIK_POC_TREND))) build_line_trend(c, node, ld);
}

/* The schema's `max-lines` maximum, restated: more lines times a line height overflowed int32 (fuzz #2078). @req SEC-22 */
#define LABEL_LINES_MAX 16

/* `max-lines` as a count, 0 when unset; past LABEL_LINES_MAX held there, counted and logged. */
static int label_lines_of(lumiv_t written)
{
    int lines = lumiv_is_num(written) && lumiv_int(written, 0) >= 1 ? lumiv_int(written, 0) : 0;
    if (lines <= LABEL_LINES_MAX) return lines;
    s_guard.sizes_clamped++;
    LUMILOG(W, 133, "max-lines %d is outside 1..%d: %d used", lines, LABEL_LINES_MAX, LABEL_LINES_MAX);
    return LABEL_LINES_MAX;
}

/* What a node's text shows: a label's whole bound text, a button's or an arc's only a string or a value string. */
/* @cost O(keys) per node; as bound and label_text */
static const char *node_text(const ctx_t *context, int type, lumiv_t binding, char *line, size_t capacity, bool *reads)
{
    lumiv_t value = lumiv_is_bound(binding) ? bound(context, binding) : binding;   /* a value program of one key too, which a drag snaps */
    bool shows = type == LUMIVV_LABEL || lumiv_is_str(value) || value_is(binding);   /* a value string on any text @req FMT-29 */
    return shows ? label_text(context, value, binding, line, capacity, reads) : NULL;
}

/* The width a text keeps at every value: `reserve`, else the wider end of a
 * number bound with `min` and `max`; -1 for neither. `buf` is scratch. @req UI-7 */
/* @cost O(1) per node; bounded: at most two ends */
static int32_t reserve_width(ctx_t *c, lumiv_t node, lumiv_t text, const lv_font_t *font, int32_t letter_space, char *scratch, size_t capacity)   // namecheck: ok lumilang/test_lumilang.py reads P(c, node, ...) in this shape
{
    lumiv_t reserve = P(c, node, LUMIK_RESERVE), low = lumiv_get(text, LUMIK_MIN), high = lumiv_get(text, LUMIK_MAX);
    bool ends = !lumiv_is_str(reserve) && lumiv_is_num(low) && lumiv_is_num(high);
    if (!lumiv_is_str(reserve) && !ends) return -1;
    int32_t width = 0;
    for (int end_index = 0; end_index < (ends ? 2 : 1); end_index++) {
        if (ends) number_text_at(lumiv_number(end_index ? high : low), step_decimals(text), scratch, capacity);
        else lumiv_text(reserve, scratch, capacity);
        lv_point_t size;
        lv_text_get_size(&size, scratch, font, letter_space, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
        if (size.x > width) width = size.x;
    }
    return width;
}

/* A label's overflow: as written, else a wrap for more than one line and an ellipsis for one. */
static int label_mode_of(lumiv_t overflow, int lines)
{
    int mode = lumiv_is_str(overflow) ? lumiv_vocab(overflow) : (lines > 1 ? (int) LUMIVV_WRAP : (int) LUMIVV_ELLIPSIS);
    return mode == LUMIVV_CLIP || mode == LUMIVV_WRAP ? mode : LUMIVV_ELLIPSIS;
}

/* ------------------------------ what a box re-places when it resizes -- */

/* `at`'s x and y, each in 1/AT_UNIT of a percent. @req UI-51 */
#define AT_UNIT 640

/* A packed `at` as its offset from the centre of a `w` x `h` content box, rounded half away from zero exactly. */
/* Out of line: inlined into a shape's paths it costs more than its call. */
static __attribute__((noinline)) void at_offset(uintptr_t pos, int32_t w, int32_t h, int32_t *dx, int32_t *dy)
{
    int32_t x = (int32_t) (pos >> 16) - 50 * AT_UNIT, y = (int32_t) (pos & 0xFFFFu) - 50 * AT_UNIT;
    *dx = lumim_scale_rounded(x, w, 100 * AT_UNIT);
    *dy = lumim_scale_rounded(y, h, 100 * AT_UNIT);
}

/* A bound size: pixels, plus hundredths of a percent of the parent's content
 * box when its expression names `%`. @req UI-41 @req UI-55 */
typedef struct { int32_t px, pct100; bool pct; } size_val_t;

static int16_t to_i16(int32_t v)
{
    return (int16_t) (v < INT16_MIN ? INT16_MIN : v > INT16_MAX ? INT16_MAX : v);
}

/* A bound size in px against a content side `base`. */
/* Out of line: inlined into a shape's side it costs more than its call. */
static __attribute__((noinline)) int32_t size_px(size_val_t s, int32_t base)
{
    return s.pct ? LV_MAX(0, s.px + lumim_scale_rounded(s.pct100, base, 10000)) : s.px;
}

/* 100% and nothing beside it: `100% - 8` is not whole. */
static bool size_whole(size_val_t size) { return size.pct && size.px == 0 && size.pct100 == 10000; }

/* A `%` that asks its box for a part of itself: 100% does only along a flow's main axis (`main`) - across it, it is
 * floor_axis()'s stretch, and LVGL leaves a box with no flow out of its own measure (B-F03c: a line 100% wide in a
 * hugging row) - and across a box that `lags` (lagging_place()). */
static bool share_asks(bool whole, bool main, bool lags) { return !whole || main || lags; }

/* A size in whole pixels from a float: half away from zero, held far past LUMILANG_SIZE_MAX for size_in_range_int(). */
static int32_t size_round(float px)
{
    return lumilang_round_float(px > 65536.0f ? 65536.0f : px < -65536.0f ? -65536.0f : px);
}

/* A size a value gives as text: px, %, mm or fill, as a written size reads. @req FMT-29 */
/* @cost O(len) per size text; len <= 255 */
static bool value_size_text(const char *p, unsigned n, size_val_t *out)
{
    unsigned k = 0;
    if (n == 4 && !memcmp(p, "fill", 4)) return *out = (size_val_t) { 0, 10000, true }, true;
    while (k < n && (is_digit(p[k]) || p[k] == '.')) k++;
    if (!k) return false;
    float v = number_of_text(p, k);
    p += k, n -= k;
    if (n == 1 && *p == '%') return *out = (size_val_t) { 0, size_round(v * 100.0f), true }, true;
    if (n == 2 && !memcmp(p, "mm", 2)) return out->px = size_round(number_of_mm(v)), true;
    if (n && (n != 2 || memcmp(p, "px", 2))) return false;
    out->px = size_round(v);
    return true;
}

/* A size slot's value, a value string or an `expr`: a number in px with its % part apart, read twice (100% as 0 px,
 * then as 10000) so a `%` enters as its own part; a text through value_size_text(). False on a compile error or an
 * absent key. @req UI-55 @req FMT-29 */
/* @cost O(program) per size; program <= VALUE_PROGRAM_MAX; bounded: a program runs once, twice for a % part */
static bool value_size(const ctx_t *c, lumiv_t v, int32_t i, int32_t total, size_val_t *out)
{
    value_context_t x;
    value_result_t r, full;
    s_percent_full = 0.0f;
    s_units_read = 0;
    bool ok = value_read(c, v, i, total, &x, &r, NULL, value_lookup, NULL);
    s_percent_full = 10000.0f;
    full = r;
    if (ok && !r.is_text && (s_units_read & UNIT_PERCENT)) value_read(c, v, i, total, &x, &full, NULL, value_lookup, NULL);
    s_percent_full = 1.0f;
    if (!ok) return false;
    if (r.is_text) {
        if (value_size_text(r.chars, r.length, out)) return true;
        kind_refused();
        return false;
    }
    float percent = full.number - r.number;
    out->pct = number_nonzero(percent);
    out->px = size_round(r.number);
    out->pct100 = size_round(percent > INT16_MAX ? INT16_MAX : percent < -INT16_MAX ? -INT16_MAX : percent);
    return !x.missing;
}

/* A bound `width`/`height`, either arm, falling back to its `min` on an
 * absent value or an unresolved name. `ease` sweeps the part that moves: the
 * percent when there is one. Build and patch both read it here. @req UI-41 */
/* @cost O(texts + program) per size; as value_size */
static size_val_t size_value(const ctx_t *c, lumiv_t v, int32_t i, int32_t total)
{
    lumiv_t a = lumiv_get(v, LUMIK_MIN);
    int32_t min = lumiv_ok(a) ? lumiv_int(a, 0) : 0;
    size_val_t s = { min, 0, false };
    if (lumiv_is_expr_binding(v)) {
        if (!value_size(c, v, i, total, &s)) s = (size_val_t) { min, 0, false };
    } else {
        lumiv_t n = bound(c, v);
        s.px = read_as_number(n) ? lumiv_int(n, min) : min;
    }
    s.px = LUMILANG_PX(size_in_range_int(s.px, s.pct ? -LUMILANG_SIZE_MAX : 0));
    if (!lumiv_eased(v)) return s;
    int32_t *moving = s.pct ? &s.pct100 : &s.px;
    *moving = ease_whole(v.h, ease_of(v, i), *moving);
    return s;
}

/* The id a number is added to: an instance root's, else `idv` in its scope (UI-58), into `full` when composed. */
static const char *id_text(const ctx_t *c, lumiv_t idv, const char *root, char *full, size_t cap, unsigned *len)
{
    if (root) {
        *len = (unsigned) strlen(root);
        return root;
    }
    const char *sp = lumiv_span(idv, len);
    int w = lumiv_scope(idv) ? lumis_compose(c->scopes, lumiv_scope(idv), LUMIS_ID, sp, *len, full, cap) : -1;
    if (w < 0) return sp;
    *len = (unsigned) w;
    return full;
}

/* `idv`'s own name, numbered `<id>_<n>` when this build is one instance of many: an `each` item or a `repeat` instance. @req UI-51 */
/* @cost O(1) per instance; bounded: a scoped name */
static const char *instance_id_of(ctx_t *c, lumiv_t idv, const char *root, char *spare)
{
    if (!((c->scope.d || c->in_repeat) && !c->template_mode))
        return root ? root : scoped_name(c, idv, LUMIS_ID);
    /* Numbered in the document's arena; one that runs out leaves the
     * template's own id, which uicheck's check_ids sees as a duplicate. */
    unsigned ilen = 0;
    char full[XP_PREFIX + LUMILANG_INSTANCE_ID_LEN];
    const char *isp = id_text(c, idv, root, full, sizeof full, &ilen);
    int n = c->scope.d ? c->scope_idx : (int) c->repeat_i;
    char id[LUMILANG_INSTANCE_ID_LEN];
    int keep = LV_MIN(19, LUMILANG_INSTANCE_ID_LEN - 2 - (int) decimal_digits(n));   /* a row's number is never cut */
    snprintf(id, sizeof id, "%.*s_%d", LV_MIN((int) ilen, keep), isp, n);
    /* A rebuild from the retained tree (a local write, DEV-9's restore) finds
     * the ids the first build numbered rather than running out. */
    names_t *names = c->names;
    const char *out = names ? names_find(names, id) : NULL;
    if (out) return out;
    out = names && names->numbered < LUMILANG_INSTANCE_IDS ? names_append(names, id) : NULL;
    if (!out && spare) {   /* past the names kept: in the caller's own buffer, so a row of any number is named */
        strlcpy(spare, id, sizeof id);
        return spare;
    }
    if (!out) {
        LUMILOG(W, 33, "each: no room to number '%.*s'; %d is the bound",
                 (int) ilen, isp, LUMILANG_INSTANCE_IDS);
        return root ? root : scoped_name(c, idv, LUMIS_ID);
    }
    names->numbered++;
    return out;
}

/* @cost O(children x (texts + instr)) per node; as grid_row_count, which counts the node's children (or its `each` items) before rows <= 16 (LUMILANG_GRID_MAX_ROWS) is judged */
static void apply_cols(ctx_t *c, lumiv_t node, const char *tname, unsigned tlen,
                        flow_t *flow, int *grid_cols, int *grid_rows)
{
    /* A row's and nowhere else: on a `col` it would mean a second fill
     * order, and a language with two of those is one where a reader has to
     * work out which this node is in. lumilangcheck.js refuses it earlier. */
    lumiv_t cv = P(c, node, LUMIK_COLUMNS);
    if (lumiv_ok(cv) && *flow != FLOW_ROW) {
        LUMILOG(W, 34, "'columns' on a %.*s is not read here; it is a row's",
                 (int) tlen, tname);
        c->rep->ignored_props++;
    } else if (lumiv_ok(cv)) {
        int n = lumiv_int(cv, 0);
        if (n < 1 || n > LUMILANG_GRID_MAX_COLS) {
            LUMILOG(W, 35, "columns %d is outside 1..%d; laid out as a row",
                     n, LUMILANG_GRID_MAX_COLS);
            c->rep->ignored_props++;
        } else if ((*grid_rows = grid_row_count(c, node, n, each_room(lumiv_get(node, LUMIK_EACH), false))) > LUMILANG_GRID_MAX_ROWS) {
            /* Refused, not clamped: clamping would stack every child past
             * the last row on top of the ones in it, which reads as a fault
             * somewhere else. The dump reports cols 0. */
            LUMILOG(W, 36, "columns %d needs %d rows and %d is the bound; "
                     "laid out as a row", n, *grid_rows, LUMILANG_GRID_MAX_ROWS);
            c->rep->ignored_props++;
            *grid_rows = 0;
        } else {
            *grid_cols = n;
            *flow = FLOW_GRID;
        }
    }
}

/* LumiLang's card, which every row, col, box and spacer starts from: the gap between its children, and the radius, border,
 * padding and scrollbar a placeholder keeps; theme_text is a line's dump colour. The lengths follow the screen's longer
 * side in document px. @req CAP-1 @req UI-163 */
static struct { lv_color_t theme_text, card_bar; int16_t gap, card_radius; uint8_t card_border, card_pad, card_bar_opa; } s_box = {
    .theme_text = LV_COLOR_MAKE(0x21, 0x21, 0x21), .card_bar = LV_COLOR_MAKE(0x9E, 0x9E, 0x9E), .card_bar_opa = LV_OPA_40,
};

/* @lv-obj-del CV1 box_look_made: lv_obj_create lv_obj_delete lv_obj_report_style_change lv_obj_get_style_text_color -> card_values_set */
/* @lv-obj-del CV1 box_look_made: lv_obj_get_style_radius lv_obj_get_style_border_width lv_obj_get_style_pad_top -> card_values_set */
/* @lv-obj-del CV1 box_look_made: lv_obj_get_style_bg_color lv_obj_get_style_bg_opa -> card_values_set */
/* The class counts document px: the glass is twice that at density 2 and would pick a larger class. @req WEB-20 */
static void card_values_set(void)
{
    static const uint8_t RADIUS[3] = { 7, 7, 10 }, PAD[3] = { 13, 16, 20 }, GAP[3] = { 8, 10, 11 };
    int32_t longer = LUMILANG_UNPX(LV_MAX(surface_width(), surface_height()));
    int size = longer <= 320 ? 0 : longer < 720 ? 1 : 2;
    s_box.card_radius = (int16_t) LUMILANG_PX(RADIUS[size]);
    s_box.card_border = (uint8_t) LUMILANG_PX(2);
    s_box.card_pad = (uint8_t) LUMILANG_PX(PAD[size]);
    s_box.gap = (int16_t) LUMILANG_PX(GAP[size]);
}

/* The node types the build makes a record of; a shape draws itself into its parent's layer. @req UI-29 */
static const uint8_t NODE_KINDS[] = {
    LUMIVV_ROW, LUMIVV_COL, LUMIVV_BOX, LUMIVV_LABEL, LUMIVV_BUTTON, LUMIVV_ARC, LUMIVV_BAR, LUMIVV_SLIDER, LUMIVV_TOGGLE, LUMIVV_LINE, LUMIVV_POLYGON, LUMIVV_IMAGE, LUMIVV_SHAPES, LUMIVV_INPUT,
};

/* Whether type `t` is one of NODE_KINDS; any other `type` gets a placeholder's record. */
/* @cost O(rows) per node; bounded: NODE_KINDS is fixed; rows <= 16 */
static bool node_kind_known(int t)
{
    for (size_t i = 0; i < sizeof NODE_KINDS / sizeof NODE_KINDS[0]; i++)
        if (NODE_KINDS[i] == (t == LUMIVV_SPACER ? LUMIVV_BOX : t)) return true;
    return false;
}

/* A bound `value` moved in steps reports the nearest whole number: a fractional range is counted and logged. */
static void whole_reports(bound_range_t range)
{
    if (bound_is_whole(range)) return;
    unsigned counted = ++s_guard.sizes_clamped;
    if (!(counted & (counted - 1))) LUMILOG(W, 176, "an arc or slider over a range of fractions or one unit reports whole numbers");
}

/* The type of a slider or arc with no `value`, which shows its `bind` instead; else 0. @req UI-141 */
static int control_bound(lumiv_t value, int type)
{
    return !lumiv_ok(value) && (type == LUMIVV_ARC || type == LUMIVV_SLIDER) ? type : 0;
}

/* A `%` or `mm` read in an `at` coordinate: `at` is percent of the box as a bare number, so the coordinate reads 0 and is
 * counted, logged at the 1st, 2nd, 4th... @req UI-139 */
static void at_unit_refused(void)
{
    unsigned counted = ++s_guard.units_refused;
    if (!(counted & (counted - 1))) LUMILOG(W, 186, "an at coordinate names a unit (percent sign or mm), which it takes none of: it reads 0 (%u so far)", counted);
}

/* One coordinate of `at`: a number, a `$` or an `expr`, through its own
 * `ease`; `*reads` (NULL: not asked) is set when a state change must place it again. @req UI-55 */
/* @cost O(texts + program) per coordinate; as value_number */
static double at_coord(const ctx_t *c, lumiv_t comp, int32_t i, int32_t total, bool *reads)
{
    double v = 0.0;
    if (lumiv_is_num(comp)) return lumiv_dbl(comp);
    if (lumiv_is_expr_binding(comp)) {
        bool r = false;
        float number = 0.0f;
        s_units_read = 0;
        value_number(c, comp, i, total, &number, reads ? &r : NULL);   /* what it reads is a walk of its names: asked once, at build */
        v = number_to_double(number);
        if (s_units_read && !(s_group_width >= 0 && s_units_read == UNIT_MM)) {   /* a shape's at: a length in mm reads px, as w and h */
            v = 0.0;
            at_unit_refused();
        }
        if (reads) *reads = *reads || r;
    } else if (lumiv_is_obj(comp)) {
        lumiv_t n = bound(c, comp);
        v = read_as_number(n) ? lumiv_dbl(n) : 0.0;
        if (reads) *reads = true;
    }
    bound_group(c, comp, &v);
    return lumiv_eased(comp) ? ease_live(comp.h, ease_of(comp, i), v) : v;
}

/* A written `at` coordinate in 1/AT_UNIT of a percent: a whole number held to 0-100, or a decimal of up to two places
 * (as lumilangcheck allows) in it, whose 6.4 units a hundredth is never half a unit away from the nearest, so this is
 * also the double's answer. False for anything else, read in double instead. @req UI-51 */
static bool at_written_units(lumiv_t comp, int32_t *units)
{
    unsigned length = 0;
    const char *text = lumiv_type(comp) == LUMIN_NUMBER ? luminode_span(comp.d, comp.h, &length) : NULL;
    int32_t hundredths = lumiv_type(comp) == LUMIN_INT ? clampi(luminode_int(comp.d, comp.h), 0, 100) * 100
                         : text ? luminode_decimal_hundredths(text, length) : -1;
    *units = (hundredths * (AT_UNIT / 20) + 2) / 5;   /* x 640 / 100, to the nearest */
    return hundredths >= 0;
}

/* Clamped into its coordinate's range: 0-100, a polar radius 0-50, an angle only finite. */
static double line_pt_clamp(bool polar, uint8_t coord, double v)
{
    if (polar && coord) return isfinite(v) ? v : 0.0;
    v = line_pt_clamp_pct(v);
    return polar && v > 50.0 ? 50.0 : v;
}

/* `at` as the packed position at_place() reads. @req UI-51 @req UI-55 */
/* @cost O(texts + instr) per node; bounded: two coordinates */
static uintptr_t at_pos(const ctx_t *c, lumiv_t at, int32_t i, int32_t total, bool *reads)
{
    lumiv_t comp[2];
    bool polar = line_pt_comps(at, comp);
    double v[2];
    int32_t units[2];
    for (int k = 0; k < 2; k++) {
        if (!polar && at_written_units(comp[k], &units[k])) continue;
        v[k] = at_coord(c, comp[k], i, total, reads);
        if (lumiv_eased(comp[k]) && s_ease_mode == EASE_TRACK) ease_track(comp[k].h, ease_of(comp[k], i), v[k], false);
        v[k] = line_pt_clamp(polar, (uint8_t) k, v[k]);
        if (!polar) units[k] = (int32_t) lround(v[k] * AT_UNIT);
    }
    if (polar) {
        units[0] = (int32_t) lround(line_pt_clamp_pct(50.0 + v[0] * fx_sin_d(v[1] + 90.0)) * AT_UNIT);
        units[1] = (int32_t) lround(line_pt_clamp_pct(50.0 + v[0] * fx_sin_d(v[1])) * AT_UNIT);
    }
    return (uintptr_t) units[0] << 16 | (uintptr_t) units[1];
}

/* `at` under a row, a col or a grid: logged, counted and not placed. */
static void at_refused(ctx_t *c)
{
    LUMILOG(W, 37, "'at' places a widget in a box, not a row, col or grid; not placed");
    c->rep->ignored_props++;
}

/* The keypad's focus lives in lumilang_focus.inc, which comes after the sheets it reads. */

#if LUMILANG_LAZY
static void (*s_reach_after)(void);
static bool s_reach_pending;

static void reach_after(void *unused)
{
    (void) unused;
    s_reach_pending = false;
    if (s_reach_after) s_reach_after();
}

/* After the build that reached it, before the next frame: lv_async_call() runs ahead of the refresh timer. A call
 * left over from a hook since cleared finds `after` gone, or runs the new one, which has nothing to join. */
static void reach_due(void)
{
    if (s_reach_pending || !s_reach_after) return;
    s_reach_pending = true;
    lv_async_call(reach_after, NULL);
}

/* A document-scope node with an id, built: a split document's screen reached (lumilazy.h). @req FMT-15 */
static void reach(lumiv_t node)
{
    unsigned len = 0;
    const char *id = lumis_document_id(node, &len);
    if (id && len && s_reach_hook(id, len)) reach_due();
}
#endif

/* What a `type` the schema does not know leaves beside its placeholder: the warning that names it and the report's
 * count. tree_placeholder_read() files it here. */
static void placeholder_filed(ctx_t *c, const char *tname, unsigned tlen)
{
    LUMILOG(W, 38, "unknown node type '%.*s' — placeholder", (int) tlen, tname);
    c->rep->unknown_types++;
}

/* A node's id as the names arena keeps it; past the numbered ids it keeps, in `spare` (LUMILANG_INSTANCE_ID_LEN)
 * where the caller gives one; NULL with none. */
/* @cost O(1) per node; bounded: a scoped name */
static const char *node_id_of(ctx_t *context, lumiv_t node, char *spare)
{
    lumiv_t id_value = P(context, node, LUMIK_ID);
    const char *root = NULL;
    if (lumis_is_root(context->scopes, LUMIS_INDEX(node.s), node.h)) {   /* an instance's root: the instance's id, its prefix @req UI-58 */
        unsigned prefix_length;
        const char *prefix = lumis_prefix(context->scopes, context->fs, &prefix_length);
        root = names_printf(context->names, "%.*s", (int) prefix_length - 1, prefix);
        if (!root) return NULL;
    } else if (!lumiv_is_str(id_value)) {
        return NULL;
    }
    return instance_id_of(context, id_value, root, spare);
}

/* `wrap` on a grid: logged and counted. */
static void grid_wrap_refused(ctx_t *c, lumiv_t node)
{
    if (!lumiv_ok(P(c, node, LUMIK_WRAP))) return;
    LUMILOG(W, 39, "wrap beside columns: the column count is the wrap point");
    c->rep->ignored_props++;
}

/* Only of a parent that hugs the axis; a stated minimum is the floor instead. */
static bool floor_stretches(bool whole, bool min_stated) { return whole && !min_stated; }

/* `margin` and its sides: room outside the box that a row, col or grid keeps beside its `gap`; a press lands on the box
 * alone, and a side of 0 keeps no room. LVGL's flex gives a growing child its share before its main-axis margin, which
 * would push the line past its end: that margin is refused (lumilangcheck's rule `margin`). @req UI-7
 * Each side's length, its own key beating `margin`; whether any is not 0. */
/* @cost O(1) per node; bounded: five keys */
static bool margin_sides(ctx_t *context, lumiv_t node, const char *type_name, int32_t side[4])
{
    lumiv_t every = P(context, node, LUMIK_MARGIN);
    lumiv_t own[4] = { P(context, node, LUMIK_MARGIN_TOP), P(context, node, LUMIK_MARGIN_RIGHT), P(context, node, LUMIK_MARGIN_BOTTOM), P(context, node, LUMIK_MARGIN_LEFT) };
    bool any = false;
    for (int side_index = 0; side_index < 4; side_index++) {
        lumiv_t stated = lumiv_ok(own[side_index]) ? own[side_index] : every;
        side[side_index] = lumiv_ok(stated) ? length_of(context, stated, LUMIK_MARGIN, type_name, 0) : 0;
        any |= side[side_index] != 0;
    }
    return any;
}

/* `margin` as a layout keeps it: the four sides, none outside a row, col or grid,
 * and none along the main axis of a child that grows there. False: nothing to keep. */
/* @cost O(1) per node; bounded: five keys */
static bool margin_kept(ctx_t *context, lumiv_t node, const char *type_name, flow_t parent_flow, bool grows, int32_t side[4])
{
    if (!margin_sides(context, node, type_name, side)) return false;
    if (parent_flow != FLOW_ROW && parent_flow != FLOW_COL && parent_flow != FLOW_GRID) {
        LUMILOG(W, 184, "'margin' on a %s outside a row, col or grid: nothing keeps room for it", type_name);
        context->rep->ignored_props++;
        return false;
    }
    int start = parent_flow == FLOW_ROW ? 3 : 0, end = parent_flow == FLOW_ROW ? 1 : 2;
    if (parent_flow != FLOW_GRID && grows && (side[start] || side[end])) {
        LUMILOG(W, 185, "'margin' along a growing %s's main axis: its share leaves no room for it", type_name);
        context->rep->ignored_props++;
        side[start] = side[end] = 0;
    }
    return true;
}

/* `span` on a child of anything but a grid: reported, not ignored; it gets a plain row. */
static void span_refused(ctx_t *c, flow_t pflow)
{
    LUMILOG(W, 40, "'span' on a child of a %s: only a grid has cells",
             pflow == FLOW_ROW ? "row" : pflow == FLOW_COL ? "col" : "non-container");
    c->rep->ignored_props++;
}

