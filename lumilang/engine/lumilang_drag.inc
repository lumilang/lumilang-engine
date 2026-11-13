#pragma once
/* The drag gesture: bound nodes follow the finger with no round trip and the server hears the snapped value on release;
 * `start: press` tracks it from touch-down, `pressed` flags the touch, `release` keeps or puts back. A part of lumilang.c. @req UI-57 @req UI-91
 * @lumilang-cap drag */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

#include "lumilang_drag_math.h"
#if LUMILANG_RECORDS
#include "lumilang_tree_input_seam.inc"
#endif

/* One drag at a time: there is one pointer. */
typedef struct {
    lv_obj_t   *obj;
    uint16_t    node, fs;   /* the drag node and the component scope it was built in */
    int32_t     fling_ms;   /* the fling's length */
    int32_t     slop;       /* px the finger travels before the press is the drag's */
    uint8_t     n;
    int8_t      lock;       /* the one linear axis a 1-D drag reads, else -1 */
    bool        relative, claimed, live, dead;   /* dead: the last sample gave no anchor: pressed, or in the centre */
    bool        centred;    /* the unclaimed finger was in the dead zone: the claim re-anchors, the press no longer counts */
    bool        early;      /* `start: press`: the parts write from touch-down; the slop decides only the scroll hand-off */
    bool        wrote;      /* the press drew something: putting it back needs a repaint */
    bool        yielded;    /* moved across its axis: the press is the scroll's or nobody's, and still no tap's */
    uint8_t     chain[2];   /* while claimed: the scroll-chain flags taken off the node and off a tap over it */
    uint8_t     release;    /* DRAG_KEEP .. DRAG_FLING */
    uint8_t     parts;      /* DRAG_PART of each part's kind: what a pointer read must give */
    bool        spring_back, flinging;   /* a sweep in flight: puts the press's values back / reports where it lands */
    bool        has_rest[2], crossed;
    int8_t      thr_part, thr_side;   /* the part with a threshold, else -1; the side the press began on */
    uint8_t     hist_n;
    bool        past_on;
    double      rest[2], threshold, cur[2];   /* cur: where a release sweep stands */
    uint32_t    hist_ms[4];   /* the last moves, for a fling's speed */
    float       hist[4][2];
    drag_axis_t axis[2];
    const char *key[2];
    char        keys[2][LUMILANG_LOCAL_KEY];   /* `key`, composed in `fs` when it has a prefix @req UI-58 */
    double      v[2], v0[2], to[2], from_press[2];   /* the release sweep runs v0 to `to` */
    double      run[2];   /* v unclamped: a finger past an end comes back across what it overran */
    char        before[2][LUMILANG_LOCAL_VAL];   /* a local value the press replaced, "" none */
    char        flag[LUMILANG_LOCAL_KEY], flag_before[LUMILANG_LOCAL_VAL];   /* `pressed`, composed, "" none; and what it replaced */
    char        past[LUMILANG_LOCAL_KEY], past_before[LUMILANG_LOCAL_VAL];   /* `past`, the same */
    float       prev[4];             /* the last sample's coordinates, by DRAG_X..DRAG_RADIUS */
    int32_t     px0, py0, py_prev;   /* px: where the press began; the finger's last height */
    uint32_t    emitted_ms;
    double      emitted[2];
} drag_live_t;
static drag_live_t s_drag;
/* `key` back to `before`, the local value the press replaced; "" drops it, so the server's or the default shows. */
/* @cost O(locals) per key; locals <= LUMILANG_LOCAL_MAX, local_find then local_put's reparse */
static void drag_put_back(const char *key, const char *before)
{
    unsigned len = (unsigned) strlen(key);
    local_t *l = local_find(key, len);
    if (before[0]) local_put(key, len, before, false);
    else if (l) local_drop(l);
}
enum { DRAG_KEEP, DRAG_RESTORE, DRAG_CLEAR, DRAG_SPRING, DRAG_FLING };

static lv_obj_t *drag_obj(void) { return s_drag.obj; }
static char s_drag_anim_var;   /* the release sweep's lv_anim var */

/* The press landed on a tap inside or over the drag, not on the drag itself. */
static bool drag_on_tap(void)
{
#if LUMILANG_RECORDS
    if (s_drag_hooks.hosts(s_drag.obj)) return s_drag_hooks.on_tap();
#endif
    lv_obj_t *a = lv_indev_get_active_obj();
    return a && a != s_drag.obj && press_answers(a);
}

static uint8_t chain_take(lv_obj_t *o)
{
    uint8_t had = (uint8_t) (lv_obj_has_flag(o, LV_OBJ_FLAG_SCROLL_CHAIN_HOR) | lv_obj_has_flag(o, LV_OBJ_FLAG_SCROLL_CHAIN_VER) << 1);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLL_CHAIN);
    return had;
}

static void chain_give(lv_obj_t *o, uint8_t had)
{
    if (had & 1) lv_obj_add_flag(o, LV_OBJ_FLAG_SCROLL_CHAIN_HOR);
    if (had & 2) lv_obj_add_flag(o, LV_OBJ_FLAG_SCROLL_CHAIN_VER);
}

/* A claimed drag holds the stroke to the lift: LVGL looks for a scroll on every move, from the summed travel, so a
 * finger drifting across the axis later would hand it over. The walk starts at the pressed node: the drag, its child
 * (which reaches the drag) or a tap over it. `pressed` alone claims nothing. @req UI-57 */
static void drag_pin(bool on)
{
    lv_obj_t *tap = s_drag.obj == s_handover.target ? s_handover.tap : NULL;
    if (on && s_drag.n) {
        s_drag.chain[0] = (uint8_t) (chain_take(s_drag.obj) | 4);
        s_drag.chain[1] = tap ? chain_take(tap) : 0;
    } else if (!on && s_drag.chain[0]) {
        chain_give(s_drag.obj, s_drag.chain[0]);
        if (tap) chain_give(tap, s_drag.chain[1]);
        s_drag.chain[0] = 0;
    }
}
static lumilang_drag_probe_t s_drag_probe;   /* @req UI-90 */

void lumilang_set_drag_probe(lumilang_drag_probe_t probe)
{
    s_drag_probe = probe;
}

/* The `dragging` interaction state (#887), LVGL's first user state: on the
 * drag node and everything in it while the finger moves it, so a thumb's own
 * `states.dragging` body styles it. Only this state reaches the children;
 * `pressed` stays the node's own (UI-54). @req UI-57 */
/* @cost O(nodes) per press or lift; nodes = the widgets under the drag node, each set once */
static void drag_state_tree(lv_obj_t *o, bool on)
{
    lv_obj_set_state(o, LUMILANG_STATE_DRAGGING, on);
    for (uint32_t k = 0; k < lv_obj_get_child_count(o); k++)
        drag_state_tree(lv_obj_get_child(o, (int32_t) k), on);
}

/* @cost O(nodes) per press or lift; as drag_state_tree; bounded: s_drag_hooks.state, the records' walk and their looks, is compiled in the records-only build alone */
static void drag_state(bool on)
{
#if LUMILANG_RECORDS
    if (s_drag_hooks.hosts(s_drag.obj)) return s_drag_hooks.state(on);
#endif
    if (s_drag.obj) drag_state_tree(s_drag.obj, on);
}

/* Whether the finger is in a polar drag's centre dead zone. */
static bool drag_in_centre(float r)
{
    return s_drag.n && s_drag.axis[0].kind >= DRAG_ANGLE && r < s_drag.axis[0].min_radius;
}

static double num_or(lumiv_t v, double d)
{
    return lumiv_is_num(v) ? lumiv_dbl(v) : d;
}

/* One part; `w`, `h` the content box, for a relative linear part's `travel`. */
/* @cost O(program) per call; a length may be a value string, one program of <= 64 instructions */
static void drag_axis_read(lumiv_t part, unsigned char kind, double w, double h, drag_axis_t *a)
{
    memset(a, 0, sizeof *a);
    a->kind = kind;
    a->min = num_or(lumiv_get(part, LUMIK_MIN), 0.0);
    a->max = num_or(lumiv_get(part, LUMIK_MAX), 100.0);
    a->step = num_or(lumiv_get(part, LUMIK_STEP), 0.0);
    lumiv_t from = lumiv_get(part, LUMIK_MIN_ANGLE), to = lumiv_get(part, LUMIK_MAX_ANGLE);
    a->min_angle = num_or(from, 0.0);
    a->max_angle = num_or(to, a->min_angle);
    if (s_drag.relative && kind == DRAG_ANGLE && !lumiv_ok(from) && !lumiv_ok(to)) a->travel = 270.0;
    lumiv_t travel = s_drag.relative && kind <= DRAG_Y ? lumiv_get(part, LUMIK_TRAVEL) : lumiv_none();
    int32_t px = length_of(NULL, travel, LUMIK_TRAVEL, "drag part", 0);
    if (px > 0) a->travel = px * 100.0 / (kind == DRAG_X ? w : h);
    a->wrap = lumiv_is_true(lumiv_get(part, LUMIK_CYCLIC));
    lumiv_t dir = lumiv_get(part, LUMIK_DIRECTION);
    int d = lumiv_is_str(dir) ? lumiv_vocab(dir) : -1;
    a->reverse = d == LUMIVV_TO_LEFT || d == LUMIVV_TO_TOP || d == LUMIVV_COUNTER_CLOCKWISE || d == LUMIVV_INWARD;
}

/* One edge of the ring in the box's units: `ring`'s length at `key`, else the number at `num` on the drag, else `dflt`. */
/* @cost O(program) per call; a length may be a value string, one program of <= 64 instructions */
static double drag_edge(lumiv_t cfg, lumiv_t ring, int key, int num, double unit, double dflt)
{
    lumiv_t len = lumiv_get(ring, key);
    return lumiv_ok(len) ? length_of(NULL, len, key, "ring", 0) / unit : num_or(lumiv_get(cfg, num), dflt);
}

/* The ring every part reads, in the box's units (50 reaches the shorter
 * side's edge): `zone.ring` in lengths, else min_/max_radius, else the default.
 * @lumilang-cap drag_zones */
/* @cost O(lengths) per drag start; three lengths, each a number, millimetres or a value string's program (<= 64 instructions) */
static void drag_ring(lumiv_t cfg, double unit, double *inner, double *outer)
{
    lumiv_t ring = lumiv_get(lumiv_get(cfg, LUMIK_ZONE), LUMIK_RING);
    *outer = drag_edge(cfg, ring, LUMIK_OUTER, LUMIK_MAX_RADIUS, unit, 50.0);
    *inner = drag_edge(cfg, ring, LUMIK_INNER, LUMIK_MIN_RADIUS, unit, drag_dead_default(*outer, mm_milli_px(3000) / unit));
}

/* What `o`'s drag maps over: its content box, the whole box on an axis padding empties. */
/* @cost O(trees) per call; as s_drag_hooks.area for a record screen, O(1) for an object */
static drag_box_t drag_area_of(lv_obj_t *o)
{
#if LUMILANG_RECORDS
    if (s_drag_hooks.hosts(o)) return s_drag_hooks.area();
#endif
    lv_area_t c, b;
    lv_obj_get_content_coords(o, &c);
    lv_obj_get_coords(o, &b);
    return drag_area((drag_box_t) { c.x1, c.y1, c.x2, c.y2 }, (drag_box_t) { b.x1, b.y1, b.x2, b.y2 });
}

/* A flag key composed in its scope into `out`, "" when absent or too long. */
static void drag_key_of(lumiv_t v, char *out, size_t cap)
{
    unsigned len = 0;
    const char *p = lumiv_is_str(v) ? lumiv_span(v, &len) : NULL;
    if (!p || !set_key(v.s, p, len, out, cap)) out[0] = '\0';
}

/* A part's `rest` and `threshold` (UI-91), part `k`. */
static void drag_part_ends(lumiv_t part, int k)
{
    lumiv_t rest = lumiv_get(part, LUMIK_REST), thr = lumiv_get(part, LUMIK_THRESHOLD);
    s_drag.has_rest[k] = lumiv_is_num(rest);
    s_drag.rest[k] = num_or(rest, 0.0);
    if (lumiv_is_num(thr) && s_drag.thr_part < 0) {
        s_drag.thr_part = (int8_t) k;
        s_drag.threshold = lumiv_dbl(thr);
    }
}

/* How a press starts and ends: `start`, `release` and the `pressed` key, composed in its scope. @req UI-91 */
static void drag_ends(lumiv_t cfg)
{
    lumiv_t start = lumiv_get(cfg, LUMIK_START), release = lumiv_get(cfg, LUMIK_RELEASE), flag = lumiv_get(cfg, LUMIK_PRESSED);
    s_drag.early = lumiv_is_str(start) && lumiv_vocab(start) == LUMIVV_PRESS;
    int r = lumiv_is_str(release) ? lumiv_vocab(release) : -1;
    s_drag.release = r == LUMIVV_RESTORE ? DRAG_RESTORE : r == LUMIVV_CLEAR ? DRAG_CLEAR
                   : r == LUMIVV_SPRING ? DRAG_SPRING : r == LUMIVV_FLING ? DRAG_FLING : DRAG_KEEP;
    drag_key_of(flag, s_drag.flag, sizeof s_drag.flag);
    drag_key_of(lumiv_get(cfg, LUMIK_PAST), s_drag.past, sizeof s_drag.past);
}

/* `bind` is the control's one part, on its own axis: its `$` the key, its range in the key's units. @req UI-141 */
/* @cost O(trees) per call; as s_drag_hooks.bind_kind, which only the records-only build asks; O(1) with an object */
static unsigned char drag_bind_kind(lv_obj_t *object)
{
#if LUMILANG_RECORDS
    if (s_drag_hooks.hosts(object)) return s_drag_hooks.bind_kind();
#endif
    return arc_is(object) ? DRAG_ANGLE : slider_across(object) ? DRAG_X : DRAG_Y;
}

/* A bound slider's part runs as the slider does, upwards or right to left; a ring's over its track. */
/* @cost O(trees + hosts + readings) per call; as s_drag_hooks.ring, which only the records-only build asks; O(1) with an object */
static void drag_bind_track(lv_obj_t *object, drag_axis_t *axis)
{
    axis->reverse = axis->kind == DRAG_Y || (axis->kind == DRAG_X && lv_obj_get_style_base_dir(object, LV_PART_MAIN) == LV_BASE_DIR_RTL);
#if LUMILANG_RECORDS
    if (axis->kind == DRAG_ANGLE && s_drag_hooks.hosts(object)) {
        s_drag_hooks.ring(axis);
        return;
    }
#endif
    if (axis->kind == DRAG_ANGLE) arc_track((const lumilang_arc_t *) object, axis);
}

/* The node's drag parts, up to two, in s_drag, their lengths read against
 * `o`'s content box, and how it starts and ends; false when it has no part and no `pressed`. */
/* @cost O(parts) per press; parts <= 2 */
static bool drag_config(lumiv_t node, lv_obj_t *o)
{
    enum { DRAG_BIND = DRAG_RADIUS + 1 };   /* the node's `bind`, on the control's own axis */
    static const struct { uint16_t key, set; unsigned char kind; } PARTS[] = {
        { LUMIK_X, LUMIK_SET, DRAG_X }, { LUMIK_Y, LUMIK_SET, DRAG_Y }, { LUMIK_ANGLE, LUMIK_SET, DRAG_ANGLE }, { LUMIK_RADIUS, LUMIK_SET, DRAG_RADIUS },
        { LUMIK_BIND, LUMIK__, DRAG_BIND } };
    lumiv_t cfg = lumiv_get(node, LUMIK_DRAG);
    lumiv_t mode = lumiv_get(cfg, LUMIK_MODE);
    s_drag.relative = lumiv_is_str(mode) && lumiv_vocab(mode) == LUMIVV_RELATIVE;
    drag_box_t box = drag_area_of(o);
    double w = LV_MAX(box.x2 - box.x1 + 1, 1), h = LV_MAX(box.y2 - box.y1 + 1, 1);
    double inner, outer;
    drag_ring(cfg, LV_MIN(w, h) / 100.0, &inner, &outer);
    s_drag.n = 0;
    s_drag.parts = 0;
    s_drag.thr_part = -1;
    for (size_t i = 0; i < sizeof PARTS / sizeof PARTS[0] && s_drag.n < 2; i++) {
        bool control = PARTS[i].kind == DRAG_BIND;
        lumiv_t part = lumiv_get(control ? node : cfg, PARTS[i].key);
        lumiv_t set = lumiv_get(part, PARTS[i].set);
        if (!lumiv_is_str(set)) continue;
        drag_axis_t *a = &s_drag.axis[s_drag.n];
        drag_axis_read(part, control ? drag_bind_kind(o) : PARTS[i].kind, w, h, a);
        if (control) drag_bind_track(o, a);
        a->min_radius = inner;
        a->max_radius = outer;
        unsigned len = 0;
        const char *sp = lumiv_span(set, &len);
        if (!set_key(set.s, sp, len, s_drag.keys[s_drag.n], sizeof s_drag.keys[0])) {   /* never the unscoped key: it is every instance's */
            LUMILOG(W, 62, "drag: '%.*s' composed in its instance does not fit %d bytes: part not dragged", (int) len, sp, LUMILANG_LOCAL_KEY - 1);
            continue;
        }
        s_drag.key[s_drag.n] = s_drag.keys[s_drag.n];
        drag_part_ends(part, s_drag.n);
        s_drag.parts |= DRAG_PART(a->kind);
        s_drag.n++;
    }
    s_drag.lock = s_drag.n == 1 && s_drag.axis[0].kind <= DRAG_Y ? (int8_t) s_drag.axis[0].kind : -1;
    s_drag.slop = length_of(NULL, lumiv_get(cfg, LUMIK_SLOP), LUMIK_SLOP, "drag", mm_milli_px(2000));
    drag_ends(cfg);
    return s_drag.n > 0 || s_drag.flag[0];
}

/* Whether this class draws motion: one that does not tracks nothing live. */
static bool drag_animates(void)
{
    return lumilang_motion_for(LUMILANG_MOTION_VALUE, lumilang_theme_cfg()->display, 0).ms > 0;
}

/* @cost O(trees) per call; as s_drag_hooks.point_at for a record screen, O(1) for an object */
static drag_pt_t drag_point_at(lv_obj_t *o, lv_point_t p)
{
#if LUMILANG_RECORDS
    if (s_drag_hooks.hosts(o)) return s_drag_hooks.point_at(p);
#endif
    lv_area_t box;
    lv_obj_get_coords(o, &box);
    int32_t side = LV_MAX(LV_MIN(lv_area_get_width(&box), lv_area_get_height(&box)), 1);
    return drag_coordinates(drag_area_of(o), p.x, p.y, s_drag.parts, side, s_drag.parts & DRAG_PART(DRAG_ANGLE) ? zone_pad(o) : 0);
}

/* @cost O(trees) per call; as drag_point_at */
static drag_pt_t drag_point(lv_obj_t *o)
{
    lv_point_t p = { 0, 0 };
    lv_indev_t *in = lv_indev_active();
    if (in) lv_indev_get_point(in, &p);
#if LUMILANG_RECORDS
    s_drag_hooks.shift(o, &p);
#endif
    return drag_point_at(o, p);
}

/* One part's new value at this point. */
static double drag_value_at(int k, const drag_pt_t *f)
{
    const drag_axis_t *a = &s_drag.axis[k];
    float c = f->c[a->kind], v = (float) s_drag.run[k];
    if (a->kind != DRAG_ANGLE) return s_drag.relative ? drag_relative(a, v, c - s_drag.prev[a->kind]) : drag_absolute(a, c);
    float turn = drag_turn(s_drag.prev[DRAG_ANGLE], c);
    return drag_angle_step(a, s_drag.relative, s_drag.dead, f->c[DRAG_RADIUS], v, c,
                           drag_blend(a, f->rho, turn, s_drag.py_prev - f->py, f->diam, f->cy,
                                      lv_display_get_vertical_resolution(NULL)));
}

/* The dragged node in the held document. */
static lumiv_t drag_node(void)
{
    return lumiv_at_scope(s_doc_owned, s_drag.node, s_drag.fs);
}

/* The node's `on.<which>` as a verb, or NULL: an emit, literal or short. */
/* @cost O(strings) per verb; strings = the names arena's kept strings, which names_keep scans */
static const char *drag_verb(lumiv_t node, int which)
{
    lumiv_t act = lumiv_get(lumiv_get(node, LUMIK_ON), which);
    if (lumiv_is_obj(act)) act = lumiv_get(act, LUMIK_EMIT);
    ctx_t c = screen_ctx(s_drag.fs);
    return lumiv_is_str(act) ? scoped_name(&c, act, LUMIS_VERB) : NULL;
}

/* One value report per part, `from` its key. @req UI-57 @req PLG-92 */
/* @cost O(depth x sheets) per report; as lumiev_report */
static void drag_report(const char *verb, const char *key, double v)
{
    if (verb) lumiev_report(NULL, verb, key, &v);
}

/* @cost O(parts x locals + fp x names + groups x shapes x ptx x instr) per sample; parts <= 2, locals <= LUMILANG_LOCAL_MAX; the patch term as local_patch */
static void drag_write(bool held)
{
    for (int k = 0; k < s_drag.n; k++) local_put_num(s_drag.key[k], s_drag.v[k], held);
    local_repaint(held, true);
}

/* Where the next sample's travel counts from. */
static void drag_anchor(const drag_pt_t *f)
{
    s_drag.dead = drag_in_centre(f->c[DRAG_RADIUS]);
    memcpy(s_drag.prev, f->c, sizeof s_drag.prev);
    s_drag.py_prev = f->py;
}

/* A move's values and time, the last four kept for a fling's speed. */
/* @cost O(parts) per move; parts <= 2 */
static void drag_history(void)
{
    if (s_drag.hist_n == 4) {
        memmove(s_drag.hist_ms, s_drag.hist_ms + 1, 3 * sizeof s_drag.hist_ms[0]);
        memmove(s_drag.hist, s_drag.hist + 1, 3 * sizeof s_drag.hist[0]);
        s_drag.hist_n = 3;
    }
    s_drag.hist_ms[s_drag.hist_n] = lv_tick_get();
    for (int k = 0; k < s_drag.n; k++) s_drag.hist[s_drag.hist_n][k] = (float) s_drag.run[k];
    s_drag.hist_n++;
}

/* Part `k`'s speed over the moves of the last 100 ms, value units a millisecond; 0 for a finger that stopped. */
/* @cost O(moves) per part per lift; moves <= 4, the history ring */
static double drag_speed(int k)
{
    if (s_drag.hist_n < 2) return 0.0;
    uint8_t last = s_drag.hist_n - 1, i = 0;
    while (i < last && s_drag.hist_ms[last] - s_drag.hist_ms[i] > 100) i++;
    uint32_t dt = s_drag.hist_ms[last] - s_drag.hist_ms[i];
    return dt ? (s_drag.hist[last][k] - s_drag.hist[i][k]) / dt : 0.0;
}

/* `past`: 1 while the threshold part is past it, back to what it was otherwise. */
/* @cost O(locals) per move; as drag_put_back */
static void drag_past(bool on)
{
    if (!s_drag.past[0] || on == s_drag.past_on) return;
    s_drag.past_on = on;
    unsigned len = (unsigned) strlen(s_drag.past);
    if (!on) {
        drag_put_back(s_drag.past, s_drag.past_before);
        return;
    }
    local_t *l = local_find(s_drag.past, len);
    snprintf(s_drag.past_before, sizeof s_drag.past_before, "%s", l ? l->val : "");
    local_put(s_drag.past, len, "1", true);
}

/* `on.threshold`, once a gesture: a `set` written, and an `emit` reporting it, or the verb alone `from` the part's key. */
/* @cost O(keys + fp x names + groups x shapes x ptx x instr + depth x sheets) per gesture; as set_write and one report, fired once on the crossing */
static void drag_threshold_fire(void)
{
    lumiv_t node = drag_node();
    lumiv_t act = lumiv_get(lumiv_get(node, LUMIK_ON), LUMIK_THRESHOLD);
    lumiv_t set = lumiv_is_obj(act) ? lumiv_get(act, LUMIK_SET) : lumiv_none();
    if (lumiv_is_obj(set)) set_write(set.h, s_drag.fs);
    const char *verb = drag_verb(node, LUMIK_THRESHOLD);
    if (verb && !(lumiv_is_obj(set) && set_reported(set.h, s_drag.fs, verb))) lumiev_report(NULL, verb, s_drag.key[s_drag.thr_part], NULL);
}

/* The threshold part passing its threshold from the press's side fires once; `past` follows it both ways. @req UI-91 */
/* @cost O(locals + fp x names + groups x shapes x ptx x instr) per move; drag_past each move, drag_threshold_fire once a gesture */
static void drag_crossing(void)
{
    if (s_drag.thr_part < 0) return;
    bool past = (s_drag.v[s_drag.thr_part] - s_drag.threshold) * s_drag.thr_side >= 0.0;
    drag_past(past);
    if (!past || s_drag.crossed) return;
    s_drag.crossed = true;
    drag_threshold_fire();
}

/* A move: every part follows the finger; `on.drag` at most every 250 ms. */
/* @cost O(parts x locals + parts x depth x sheets + fp x names + groups x shapes x ptx x instr) per move; parts <= 2, locals <= LUMILANG_LOCAL_MAX; on.drag at most every 250 ms, drag_crossing's set_write once a gesture; the patch term as local_patch */
static void drag_track(void)
{
    drag_pt_t f = drag_point(s_drag.obj);
    bool moved = false;
    for (int k = 0; k < s_drag.n; k++) {
        s_drag.run[k] = drag_value_at(k, &f);
        double v = drag_written(&s_drag.axis[k], s_drag.relative, (float) s_drag.run[k]);
        moved |= v != s_drag.v[k];
        s_drag.v[k] = v;
    }
    drag_anchor(&f);
    drag_history();
    drag_crossing();
    if (!s_drag.live) return;
    if (s_drag_probe) s_drag_probe(false, false);
    drag_write(true);
    if (s_drag_probe) s_drag_probe(true, moved);
    uint32_t now = lv_tick_get();
    if (now - s_drag.emitted_ms < 250) return;
    lumiv_t node = drag_node();
    const char *verb = drag_verb(node, LUMIK_DRAG);
    for (int k = 0; verb && k < s_drag.n; k++) {
        double v = drag_snap(&s_drag.axis[k], s_drag.v[k]);
        if (v == s_drag.emitted[k]) continue;
        drag_report(verb, s_drag.key[k], v);
        s_drag.emitted[k] = v;
        s_drag.emitted_ms = now;
    }
}

/* One part at the press: its value now, held, and what it replaced. */
/* @cost O(locals) per part per press; locals <= LUMILANG_LOCAL_MAX, local_find then local_put's reparse */
static void drag_part_start(int k, const ctx_t *c)
{
    const drag_axis_t *a = &s_drag.axis[k];
    unsigned len = (unsigned) strlen(s_drag.key[k]);
    local_t *l = local_find(s_drag.key[k], len);
    snprintf(s_drag.before[k], sizeof s_drag.before[k], "%s", l ? l->val : "");
    float number = 0.0f;
    bool found = ctx_lookup_in(c, c->fs, s_drag.key[k], len, &number, NULL);
    s_drag.v[k] = s_drag.v0[k] = s_drag.run[k] = s_drag.emitted[k] = s_drag.from_press[k] = drag_keep(a, found ? number_to_double(number) : a->min);
    local_put_num(s_drag.key[k], s_drag.v[k], true);
}

/* A spring that went back to the press's values puts the local ones back; a fling reports where it rests. @req UI-91 */
/* @cost O(parts x locals + parts x depth x sheets) per sweep end; parts <= 2, locals <= LUMILANG_LOCAL_MAX; a fling reports each part */
static void drag_landed(void)
{
    for (int k = 0; k < s_drag.n && s_drag.spring_back; k++)   /* a part with a `rest` keeps it */
        if (!s_drag.has_rest[k]) drag_put_back(s_drag.key[k], s_drag.before[k]);
    if (s_drag.flinging) {
        const char *verb = drag_verb(drag_node(), LUMIK_DRAG_END);
        for (int k = 0; k < s_drag.n; k++) {
            double v = drag_snap(&s_drag.axis[k], s_drag.cur[k]);
            local_put_num(s_drag.key[k], v, false);
            drag_report(verb, s_drag.key[k], v);
        }
    }
    s_drag.spring_back = s_drag.flinging = false;
}

/* An eased release: the value sweeps from where the finger left it to the
 * step, the short way round a wrapping part. */
/* @cost O(parts x locals + fp x names + groups x shapes x ptx x instr) per frame; parts <= 2, locals <= LUMILANG_LOCAL_MAX; the last frame adds drag_landed; the patch term as local_patch */
static void drag_ease_cb(void *var, int32_t p)
{
    (void) var;
    for (int k = 0; k < s_drag.n; k++) {
        const drag_axis_t *a = &s_drag.axis[k];
        double v = s_drag.v0[k] + (s_drag.to[k] - s_drag.v0[k]) * p / 1024.0;
        s_drag.cur[k] = drag_keep(a, v);
        local_put_num(s_drag.key[k], s_drag.cur[k], false);
    }
    if (p >= 1024) drag_landed();
    local_repaint(true, true);
}

/* A fling `t` ms after the lift, on its friction decay; the last frame lands on the step. @req UI-91 */
/* @cost O(parts x locals + fp x names + groups x shapes x ptx x instr) per frame; as drag_ease_cb */
static void drag_fling_cb(void *var, int32_t t)
{
    if (t >= s_drag.fling_ms) {
        drag_ease_cb(var, 1024);
        return;
    }
    for (int k = 0; k < s_drag.n; k++) {
        s_drag.cur[k] = drag_keep(&s_drag.axis[k], drag_fling_at((float) s_drag.v0[k], (float) s_drag.to[k], t, s_drag.fling_ms));
        local_put_num(s_drag.key[k], s_drag.cur[k], false);
    }
    local_repaint(true, true);
}

/* Ends a release sweep where it stands. */
static void drag_stop(void)
{
    lv_anim_delete(&s_drag_anim_var, drag_ease_cb);
    lv_anim_delete(&s_drag_anim_var, drag_fling_cb);
}

/* A new press ends a release sweep still running: its targets land first; a fling stops where it stands. */
/* @cost O(parts x locals + parts x depth x sheets + fp x names + groups x shapes x ptx x instr) per press; a sweep still running lands first, as drag_landed; the patch term as local_patch */
static void drag_settle(void)
{
    if (!lv_anim_get(&s_drag_anim_var, drag_ease_cb) && !lv_anim_get(&s_drag_anim_var, drag_fling_cb)) return;
    drag_stop();
    for (int k = 0; k < s_drag.n && !s_drag.flinging; k++)
        local_put_num(s_drag.key[k], drag_keep(&s_drag.axis[k], s_drag.to[k]), false);
    drag_landed();
    local_repaint(true, true);
}

/* The gesture is over; the press's claim ends with this release's CLICKED. */
/* @cost O(nodes) per lift; as drag_state_tree */
static void drag_let_go(bool was_dragging)
{
    if (was_dragging) drag_state(false);
    drag_pin(false);
    s_drag.obj = NULL;
    s_drag.yielded = false;
    press_unclaim_later();
}

/* The `pressed` flag: 1 from touch-down, back to what it was when the press ends. @req UI-91 */
/* @cost O(locals) per press or lift; as drag_put_back */
static void drag_flag(bool down)
{
    if (!s_drag.flag[0]) return;
    if (!down) {
        drag_put_back(s_drag.flag, s_drag.flag_before);
        return;
    }
    local_t *l = local_find(s_drag.flag, (unsigned) strlen(s_drag.flag));
    snprintf(s_drag.flag_before, sizeof s_drag.flag_before, "%s", l ? l->val : "");
    s_drag.wrote |= local_put(s_drag.flag, (unsigned) strlen(s_drag.flag), "1", true);
}

/* The press's writes go back. */
/* @cost O(n * locals) per cancel; n <= 2 parts, locals: the local-state table drag_put_back searches; bounded: the report walks a widget's ancestors and LUMILANG_SHEETS */
static void drag_undo(bool report)
{
    lumiv_t node = drag_node();
    const char *verb = report ? drag_verb(node, LUMIK_DRAG_CANCEL) : NULL;
    for (int k = 0; k < s_drag.n; k++) {
        drag_put_back(s_drag.key[k], s_drag.before[k]);
        drag_report(verb, s_drag.key[k], s_drag.v0[k]);
    }
    drag_flag(false);
    drag_past(false);
}

/* Taken away - a scroll, a system gesture, a rebuild: the value goes back, redrawn unless the node is going.
 * Unreported: a deletion, or a press that never became a drag. */
/* @cost O(parts x locals + parts x depth x sheets + fp x names + groups x shapes x ptx x instr) per cancel; as drag_undo and one local_repaint; the patch term as local_patch */
static void drag_cancel(bool report, bool redraw)
{
    drag_undo(report);
    drag_let_go(redraw);
    if (redraw) local_repaint(false, true);
}

static void drag_own_press(void)
{
    s_drag.claimed = true;
    press_claim(true);
    if (!s_drag.chain[0]) drag_pin(true);
}

/* A 1-D drag moved across its axis gives the press up, to the page scroll or to nothing; it hears the lift, so a
 * tap under it, moved past the slop, stays silent until then. */
/* @cost O(1) per yield; bounded: drag_undo over <= 2 parts and one local_repaint, as a cancel costs */
static void drag_yield(void)
{
    bool redraw = s_drag.claimed || s_drag.wrote;
    drag_undo(false);
    if (s_drag.claimed) drag_state(false);
    drag_pin(false);
    s_drag.yielded = s_drag.claimed = true;
    press_claim(true);
    if (redraw) local_repaint(false, true);
}

/* The press becomes the drag's, unless the finger is in a polar drag's dead
 * zone: relative, the travel counts from the press, the slop's too; absolute,
 * the value goes to the finger. Handed over, the tap node stops looking
 * pressed, as under an LVGL scroll. */
/* @cost O(parts x locals + parts x depth x sheets + fp x names + groups x shapes x ptx x instr) per claim; one drag_track; the patch term as local_patch */
static void drag_claim(void)
{
    drag_pt_t f = drag_point(s_drag.obj);
    if (drag_in_centre(f.c[DRAG_RADIUS])) return;
    drag_own_press();
    drag_state(true);
    s_drag.wrote |= s_drag.live;
    if (s_drag.relative) {
        drag_pt_t f0 = s_drag.centred ? f : drag_point_at(s_drag.obj, (lv_point_t) { s_drag.px0, s_drag.py0 });
        drag_anchor(&f0);
    }
    drag_track();
    if (drag_on_tap()) lv_obj_remove_state(lv_indev_get_active_obj(), LV_STATE_PRESSED);
}

/* A configured press starts clean: each part holds its value now, the first sample anchors. */
/* @cost O(parts x locals) per press; parts <= 2, locals <= LUMILANG_LOCAL_MAX; one drag_part_start a part */
static void drag_begin(lv_obj_t *object, uint16_t node)
{
    s_drag.obj = object;
    s_drag.node = node;
    s_drag.claimed = s_drag.yielded = false;
    s_drag.chain[0] = 0;
    s_drag.live = drag_animates() && s_lumip_describes_screen;
    s_drag.emitted_ms = 0;
    ctx_t c = screen_ctx(0);   /* the keys are composed already */
    drag_pt_t point = drag_point(object);
    s_drag.px0 = point.px;
    s_drag.py0 = point.py;
    s_drag.centred = false;
    for (int k = 0; k < s_drag.n; k++) drag_part_start(k, &c);
    s_drag.crossed = s_drag.past_on = false;
    s_drag.hist_n = 0;
    if (s_drag.thr_part >= 0) s_drag.thr_side = s_drag.threshold >= s_drag.v[s_drag.thr_part] ? 1 : -1;
    s_drag.dead = true;   /* the first sample anchors: prev is read only after it */
    s_drag.wrote = false;
}

/* @cost O(parts x locals + parts x depth x sheets + fp x names + groups x shapes x ptx x instr) per press; drag_settle, one drag_part_start a part, at most one claim; the patch term as local_patch */
static void drag_press(lv_obj_t *o, uint16_t node, uint16_t fs)
{
    drag_settle();
    press_claim(false);
    s_drag.fs = fs;
    if (!s_doc_owned || !drag_config(lumiv_at_scope(s_doc_owned, node, fs), o)) return;
    drag_begin(o, node);
    if (drag_on_tap()) {   /* a tap's tremor must not hand it over */
        s_drag.slop = LV_MAX(s_drag.slop, mm_milli_px(2000));
        s_drag.early = false;
    }
    drag_flag(true);
    if (s_drag.slop <= 0 || s_drag.early) drag_claim();
    if (s_drag.early && s_drag.claimed && !s_drag.live) {   /* no motion: the touch-down value once, where it patches in place */
        s_drag.wrote = true;
        drag_write(true);
    } else if (s_drag.wrote && !s_drag.claimed) local_repaint(true, true);   /* the flag alone */
}

/* Below the slop the press is a tap and moves nothing; past it the press is
 * the drag's, or - a 1-D slider moved across its axis - the scroll's. */
/* @cost O(parts x locals + parts x depth x sheets + fp x names + groups x shapes x ptx x instr) per move; as drag_track, a claim or a yield once; the patch term as local_patch */
static void drag_move(void)
{
    if (s_drag.claimed && !s_drag.early) {
        drag_track();
        return;
    }
    drag_pt_t f = drag_point(s_drag.obj);
    int verdict = drag_slop(f.px - s_drag.px0, f.py - s_drag.py0, s_drag.slop, s_drag.lock);
    if (s_drag.claimed) {   /* tracked from touch-down: the scroll still takes a cross start; past the slop it is any drag's */
        if (verdict == DRAG_YIELD) {
            drag_yield();
            return;
        }
        s_drag.early = verdict == DRAG_WAIT;
        drag_track();
        return;
    }
    s_drag.centred |= drag_in_centre(f.c[DRAG_RADIUS]);
    if (verdict == DRAG_YIELD) drag_yield();
    else if (verdict == DRAG_TAKE) drag_claim();
}

/* The release snap's motion: the first part's `ease`, else none. */
static lumilang_motion_t drag_release_motion(lumiv_t node)
{
    lumiv_t part0 = lumiv_get(lumiv_get(node, LUMIK_DRAG), s_drag.axis[0].kind == DRAG_X ? LUMIK_X
                  : s_drag.axis[0].kind == DRAG_Y ? LUMIK_Y : s_drag.axis[0].kind == DRAG_ANGLE ? LUMIK_ANGLE : LUMIK_RADIUS);
    lumiv_t ease = lumiv_get(part0, LUMIK_EASE);
    if (!lumiv_is_obj(ease)) return (lumilang_motion_t) { 0, LUMILANG_CURVE_STEP };
    char name[16];
    lumilang_curve_t curve = LUMILANG_ROLE_VALUE_CURVE;
    lumilang_curve_from(lumiv_text(lumiv_get(ease, LUMIK_TIMING_FUNCTION), name, sizeof name), &curve);
    int32_t ms = lumiv_int(lumiv_get(ease, LUMIK_DURATION), LUMILANG_ROLE_VALUE_MS);
    return lumilang_motion_eased(lumilang_theme_cfg()->display, curve, ms > 0 ? (uint32_t) ms : 0);
}

/* A release that sweeps on its own: a spring back to rest, reporting nothing, or a fling on with the finger's
 * speed, reporting where it lands. Without motion the spring lands at once. @req UI-91 */
/* @cost O(parts x moves + parts x locals + parts x depth x sheets + fp x names + groups x shapes x ptx x instr) per lift; parts <= 2, moves <= 4; one frame at once or one animation started; the patch term as local_patch */
static void drag_sweep_off(void)
{
    bool spring = s_drag.release == DRAG_SPRING;
    lumiv_t node = drag_node();
    lumilang_motion_t m = drag_release_motion(node);
    if (spring && !m.ms) m = lumilang_motion_eased(lumilang_theme_cfg()->display, LUMILANG_ROLE_VALUE_CURVE, LUMILANG_ROLE_VALUE_MS);
    int32_t ms = 0;
    for (int k = 0; k < s_drag.n; k++) {
        const drag_axis_t *a = &s_drag.axis[k];
        double vel = drag_speed(k);
        s_drag.v0[k] = s_drag.cur[k] = s_drag.run[k] = s_drag.v[k];
        s_drag.to[k] = spring ? (s_drag.has_rest[k] ? s_drag.rest[k] : s_drag.from_press[k])
                     : drag_fling_target(a, (float) s_drag.v[k], (float) vel);
        if (!spring) ms = LV_MAX(ms, drag_fling_ms(a, (float) s_drag.v[k], (float) s_drag.to[k]));
    }
    if (!spring) m = (lumilang_motion_t) { (uint32_t) ms, LUMILANG_CURVE_LINEAR };   /* time: drag_fling_cb shapes it */
    s_drag.spring_back = spring;
    s_drag.flinging = !spring;
    drag_flag(false);
    drag_stop();
    drag_let_go(true);
    if (m.ms && s_drag.live) {
        s_drag.fling_ms = (int32_t) m.ms;
        if (spring) anim_run(&s_drag_anim_var, drag_ease_cb, 0, 1024, m, 0);
        else anim_run(&s_drag_anim_var, drag_fling_cb, 0, (int32_t) m.ms, m, 0);
        return;
    }
    drag_ease_cb(&s_drag_anim_var, 1024);
}

/* A release that keeps nothing: every key goes back, nothing is reported. @req UI-91 */
/* @cost O(parts x locals + fp x names + groups x shapes x ptx x instr) per lift; parts <= 2, locals <= LUMILANG_LOCAL_MAX; one local_repaint; the patch term as local_patch */
static void drag_put_all_back(void)
{
    for (int k = 0; k < s_drag.n; k++)
        drag_put_back(s_drag.key[k], s_drag.release == DRAG_RESTORE ? s_drag.before[k] : "");
    drag_flag(false);
    drag_past(false);
    drag_let_go(true);
    local_repaint(false, true);
}

/* A lift of a press no move claimed: a tap on a slider takes it, so the value goes there; false when it moves nothing. */
/* @cost O(parts x locals + parts x depth x sheets + fp x names + groups x shapes x ptx x instr) per lift; a refused tap is one drag_cancel; the patch term as local_patch */
static bool drag_lift_claims(void)
{
    if (s_drag.claimed) return true;
    if (!s_drag.n || s_drag.relative || s_drag.axis[0].kind > DRAG_Y || drag_on_tap()) {   /* a tap on a knob, or on a tap in or over the drag, moves nothing */
        drag_cancel(false, s_drag.wrote);
        return false;
    }
    drag_own_press();
    return true;
}

/* A release that keeps the value: snapped to its step, reported once and eased there. */
/* @cost O(parts x locals + parts x depth x sheets + fp x names + groups x shapes x ptx x instr) per lift; parts <= 2, locals <= LUMILANG_LOCAL_MAX; the reports, then one local_repaint; the patch term as local_patch */
static void drag_snap_off(void)
{
    lumiv_t node = drag_node();
    const char *verb = drag_verb(node, LUMIK_DRAG_END);
    lumilang_motion_t m = drag_release_motion(node);
    for (int k = 0; k < s_drag.n; k++) {
        const drag_axis_t *a = &s_drag.axis[k];
        double to = drag_snap(a, s_drag.v[k]);
        s_drag.v0[k] = s_drag.v[k];
        s_drag.to[k] = drag_ease_target(a, s_drag.v[k], to);
        s_drag.v[k] = to;
        drag_report(verb, s_drag.key[k], to);
    }
    drag_flag(false);
    drag_stop();
    drag_let_go(true);
    if (m.ms && s_drag.live) {
        anim_run(&s_drag_anim_var, drag_ease_cb, 0, 1024, m, 0);
        return;
    }
    drag_write(false);
}

/* @cost O(parts x moves + parts x locals + parts x depth x sheets + fp x names + groups x shapes x ptx x instr) per lift; one drag_track, then a sweep or the snap's reports and one write; the patch term as local_patch */
static void drag_release(void)
{
    if (!drag_lift_claims()) return;
    if (s_drag.release == DRAG_RESTORE || s_drag.release == DRAG_CLEAR || !s_drag.n) {
        drag_put_all_back();
        return;
    }
    s_drag.emitted_ms = lv_tick_get();   /* the release sample is reported once, by on.drag-end */
    drag_track();   /* read where the finger left: a flick's last move may be in this sample alone */
    drag_past(false);
    if (s_drag.release == DRAG_SPRING || (s_drag.release == DRAG_FLING && s_drag.live)) {
        drag_sweep_off();
        return;
    }
    drag_snap_off();
}

/* A yielded press ends with the lift, whoever took it. */
/* @cost O(1) per event; bounded: drag_let_go, as a cancel's */
static void drag_yielded_on(lv_event_code_t code)
{
    if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST || code == LV_EVENT_DELETE) drag_let_go(false);
}

/* A scroll took the stroke: LVGL goes on sending PRESSING, not PRESS_LOST. */
static lv_event_code_t drag_scroll_lost(lv_event_code_t code)
{
    lv_indev_t *indev = lv_indev_active();
    bool scrolled = indev && lv_indev_get_scroll_obj(indev);
    return scrolled && (code == LV_EVENT_PRESSING || code == LV_EVENT_RELEASED) ? LV_EVENT_PRESS_LOST : code;
}

/* One callback per drag node, its document handle the user_data: the
 * configuration is read from the held document at event time. A child's
 * press bubbles here (apply_drag() marks the subtree). @req UI-57 */
/* @cost O(parts x moves + parts x locals + parts x depth x sheets + fp x names + groups x shapes x ptx x instr) per event; its worst branch is drag_release; the patch term as local_patch */
static void drag_on(lv_obj_t *o, lv_event_code_t code, void *ud)
{
    if (code == LV_EVENT_DELETE && o == s_handover.target) s_handover.target = NULL;
    if (code == LV_EVENT_PRESSED) {
        drag_press(o, (uint16_t) (uintptr_t) ud, (uint16_t) ((uintptr_t) ud >> 16));
        return;
    }
    if (s_drag.obj != o) return;
    if (s_drag.yielded) {
        drag_yielded_on(code);
        return;
    }
    code = drag_scroll_lost(code);
    if (code == LV_EVENT_PRESSING) drag_move();
    else if (code == LV_EVENT_RELEASED) drag_release();
    else if (code == LV_EVENT_PRESS_LOST) drag_cancel(s_drag.claimed, s_drag.claimed || s_drag.wrote);
    else if (code == LV_EVENT_DELETE) drag_cancel(false, false);
}

/* @cost O(parts x moves + parts x locals + parts x depth x sheets + fp x names + groups x shapes x ptx x instr) per event; as drag_on */
static void drag_cb(lv_event_t *e)
{
    drag_on(lv_event_get_current_target_obj(e), lv_event_get_code(e), lv_event_get_user_data(e));
}

/* `value` counts steps of 2^-shift of the bound unit; it lands on `bind`'s own step, and a `bind` naming no key writes nothing. */
/* @cost O(keys + names + globals + fp x names + groups x shapes x ptx x instr) per write; as local_put and local_repaint */
static inline __attribute__((always_inline)) void bind_write(lumiv_t bind, int32_t value, int shift)   /* FMT-30: drag_snap() keeps its float; the rest is bits */
{
    char key[LUMILANG_LOCAL_KEY];
    drag_key_of(lumiv_get(bind, LUMIK__), key, sizeof key);
    if (!key[0]) return;
    drag_axis_t axis;
    drag_axis_read(bind, DRAG_X, 1.0, 1.0, &axis);
    local_put_num(key, number_to_double(drag_snap(&axis, number_of_steps(value, shift))), false);
    local_repaint(false, false);
}

/* A key's edit reached the control: its bound key follows, on its step. The finger never comes here. @req UI-57 */
/* @cost O(keys + names + globals + fp x names + groups x shapes x ptx x instr) per commit; as bind_write */
static void bind_changed(lv_event_t *event)
{
    if (!s_doc_owned) return;
    uintptr_t handles = (uintptr_t) lv_event_get_user_data(event);
    lumiv_t bind = lumiv_get(lumiv_at_scope(s_doc_owned, (uint16_t) handles, (uint16_t) (handles >> 16)), LUMIK_BIND);
    lv_obj_t *object = lv_event_get_target_obj(event);
    bind_write(bind, native_value(object), native_shift(object));
}

/* `bind` on a node that is no slider or arc, or beside `value`: counted and logged. @req UI-141 */
static bool bind_refused(ctx_t *context, lumiv_t bind, int bound_type)
{
    if (!lumiv_ok(bind) || bound_type) return false;
    LUMILOG(W, 188, "'bind' on a node that is no slider or arc, or beside 'value': not bound");
    context->rep->ignored_props++;
    return true;
}

/* A bound control hears its key commits; true for an arc, whose ring is polar. */
static bool bind_hook(lv_obj_t *object, int bound_type, void *handles)
{
    if (bound_type) lv_obj_add_event_cb(object, bind_changed, LV_EVENT_VALUE_CHANGED, handles);
    return bound_type == LUMIVV_ARC;
}

/* `drag` on a box, row or col: the node takes the finger, keeps it when the
 * finger leaves (PRESS_LOCK), claims the side and bottom gesture strips over
 * its rectangle and stops a parent scrolling along its axes. Refused where
 * the patch pass cannot follow it or the handle is another document's: an
 * `each` item, a layer, a sheet. Returns the enclosing drag flag for the
 * caller to restore after the children. @req UI-57 */
/* @cost O(1) per call; bounded: one drag_config(), at most 2 parts and the lengths each reads */
static bool apply_drag(ctx_t *c, lv_obj_t *o, lumiv_t node, int bound_type)   // namecheck: ok the apply_* parts' own ctx and object
{
    bool outer = c->in_drag;
    if (outer) lv_obj_add_flag(o, LV_OBJ_FLAG_EVENT_BUBBLE | LV_OBJ_FLAG_PRESS_LOCK);
    lumiv_t config = P(c, node, LUMIK_DRAG), bind = lumiv_get(node, LUMIK_BIND);
    if (!lumiv_ok(config) && !lumiv_ok(bind)) return outer;   /* `bind`: a one-part drag with no `drag` object */
    if (!c->record || lumiv_ok(c->scope) || c->template_mode || outer) {
        LUMILOG(W, 65, "'drag' in a list item, a layer, a sheet or another drag: not a drag");
        c->rep->ignored_props++;
        return outer;
    }
    if (bind_refused(c, bind, bound_type)) return outer;
    lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_PRESS_LOCK | LV_OBJ_FLAG_USER_1);
    apply_zone(c, o, lumiv_get(config, LUMIK_ZONE));
    bool has_x = lumiv_ok(lumiv_get(config, LUMIK_X)), has_y = lumiv_ok(lumiv_get(config, LUMIK_Y));
    void *handles = (void *) (uintptr_t) (node.h | (uint32_t) node.s << 16);
    bool polar = lumiv_ok(lumiv_get(config, LUMIK_ANGLE)) || lumiv_ok(lumiv_get(config, LUMIK_RADIUS)) || bind_hook(o, bound_type, handles);   /* `pressed` alone: the page still scrolls under it */
    if (has_x || polar) lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLL_CHAIN_HOR);
    if (has_y || polar) lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLL_CHAIN_VER);
    press_add_drag(o, handles, drag_cb, drag_on);
    ++c->rep->excluded;
    c->in_drag = true;
    return outer;
}

bool lumilang_node_is_drag(lv_obj_t *obj)
{
    return event_dsc_of(obj, drag_cb) != NULL;
}

/* Test-only (test_lumilang_templates): the keys a press on drag node `o` writes
 * and its `drag-end` verb, "key key verb"; -1 when `o` is no drag. */
/* @cost O(1) per call; bounded: one drag_config(), as apply_drag */
int lumilang_drag_debug(lv_obj_t *o, char *out, size_t cap)
{
#if LUMILANG_RECORDS
    (void) o; (void) out; (void) cap;
    return -1;   /* no object carries a drag callback here */
#else
    lv_event_dsc_t *d = event_dsc_of(o, drag_cb);
    if (!d || !s_doc_owned) return -1;
    uintptr_t ud = (uintptr_t) lv_event_dsc_get_user_data(d);
    s_drag.fs = (uint16_t) (ud >> 16);
    lumiv_t node = lumiv_at_scope(s_doc_owned, (uint16_t) ud, s_drag.fs);
    if (!drag_config(node, o)) return -1;
    const char *verb = drag_verb(node, LUMIK_DRAG_END);
    return snprintf(out, cap, "%s %s %s", s_drag.n ? s_drag.key[0] : "-", s_drag.n > 1 ? s_drag.key[1] : "-", verb ? verb : "-");
#endif
}

/* A label bound to a key the finger is dragging reads the value a release
 * would report, snapped, while the positions bound to it move smoothly. @req UI-57 */
/* @cost O(parts x key) per bound label read; parts <= 2, key < LUMILANG_LOCAL_KEY */
__attribute__((noinline)) static bool drag_readout(const ctx_t *c, lumiv_t binding, lumiv_t value, char *buf, size_t cap)   /* FMT-30: its double stays here */
{
    unsigned len = 0;
    char full[LUMILANG_LOCAL_KEY];
    const char *k = state_binding(binding) ? binding_key(binding, &len) : NULL;
    if (k && lumis_compose(c->scopes, lumiv_scope(binding), LUMIS_KEY, k, len, full, sizeof full) < 0) return false;   /* no drag holds a key that long */
    if (k) {
        k = full;
        len = (unsigned) strlen(full);
    }
    for (int i = 0; k && s_drag.obj && !s_drag.yielded && i < s_drag.n; i++) {
        const drag_axis_t *a = &s_drag.axis[i];
        if (!(a->step > 0.0) || strlen(s_drag.key[i]) != len || memcmp(s_drag.key[i], k, len)) continue;
        snprintf(buf, cap, "%.6g", drag_snap(a, lumiv_dbl(value)));
        return true;
    }
    return false;
}
