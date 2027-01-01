#pragma once
/* The drag gesture: bound nodes follow the finger with no round trip and the server hears the snapped value on release;
 * `start: press` tracks it from touch-down, `pressed` flags the touch, `release` keeps or puts back. A part of lumilang.c. @req UI-57 @req UI-91
 * @lumilang-cap drag */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

#include "lumilang_drag_math.h"
#include "lumilang_tree_input_seam.inc"

/* One drag at a time: there is one pointer. */
typedef struct {
    const void *owner;   /* the tree the drag's record is on */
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
    uint8_t     release;    /* DRAG_KEEP .. DRAG_FLING */
    uint8_t     parts;      /* DRAG_PART of each part's kind: what a pointer read must give */
    bool        spring_back, flinging;   /* a sweep in flight: puts the press's values back / reports where it lands */
    bool        has_rest[2], crossed;
    int8_t      thr_part, thr_side;   /* the part with a threshold, else -1; the side the press began on */
    uint8_t     hist_n;
    uint8_t     first;      /* the first part's place in PARTS */
    bool        past_on;
    double      rest[2], threshold;   /* as the document states them */
    float       cur[2];   /* where a release sweep stands */
    uint32_t    hist_ms[4];   /* the last moves, for a fling's speed */
    float       hist[4][2];
    drag_axis_t axis[2];
    const char *key[2];
    char        keys[2][LUMILANG_LOCAL_KEY];   /* `key`, composed in `fs` when it has a prefix @req UI-58 */
    float       v[2], v0[2], from_press[2];   /* single precision, as the drag's arithmetic gives them */
    double      to[2];   /* the release sweep runs v0 to `to`, a `rest` as the document states it */
    float       run[2];   /* v unclamped: a finger past an end comes back across what it overran */
    char        before[2][LUMILANG_LOCAL_SHORT];   /* a local value the press replaced, "" none */
    char        flag[LUMILANG_LOCAL_KEY], flag_before[LUMILANG_LOCAL_SHORT];   /* `pressed`, composed, "" none; and what it replaced */
    char        past[LUMILANG_LOCAL_KEY], past_before[LUMILANG_LOCAL_SHORT];   /* `past`, the same */
    float       previous[4];         /* the last sample's coordinates in the node's box as it now stands, by DRAG_X..DRAG_RADIUS */
    int32_t     px0, py0;   /* px: where the press began */
    uint32_t    emitted_ms;
    float       emitted[2];
} drag_live_t;
static drag_live_t s_drag;
/* `key` back to `before`, the local value the press replaced; "" drops it, so the server's or the default shows. */
/* @cost O(locals) per key; locals = the keys the document wrote, local_find then local_put's reparse */
static void drag_put_back(const char *key, const char *before)
{
    unsigned len = (unsigned) strlen(key);
    local_t *l = local_find(key, len);
    if (before[0]) local_put(key, len, before, false);
    else if (l) local_drop(l);
}
enum { DRAG_KEEP, DRAG_RESTORE, DRAG_CLEAR, DRAG_SPRING, DRAG_FLING };
#define DRAG_SWEEPS (LUMILANG_DRAG_EASE || LUMILANG_DRAG_SPRING || LUMILANG_DRAG_FLING)   /* a release that moves on after the lift */

static const void *drag_owner(void) { return s_drag.owner; }
static char s_drag_anim_var;   /* the release sweep's lv_anim var */

/* The press landed on a tap inside or over the drag, not on the drag itself; only a record's drag has one. */
static bool drag_on_tap(void) { return s_drag_hooks.hosts(s_drag.owner) && s_drag_hooks.on_tap(); }

static lumilang_drag_probe_t s_drag_probe;   /* @req UI-90 */

void lumilang_set_drag_probe(lumilang_drag_probe_t probe)
{
    s_drag_probe = probe;
}

/* The `dragging` interaction state (#887): on the drag record and every record in it while the finger moves it, so a
 * thumb's own `states.dragging` body styles it; `pressed` stays the record's own (UI-54). @req UI-57 */
/* @lv-obj-del FK1 drag_state_tree: lv_obj_set_state lv_obj_get_child_count lv_obj_get_child -> s_drag_hooks.state */
/* @cost O(nodes) per press or lift; bounded: s_drag_hooks.state, the records' walk and their looks */
static void drag_state(bool on)
{
    if (s_drag_hooks.hosts(s_drag.owner)) s_drag_hooks.state(on);
}

/* Whether the finger is in a polar drag's centre dead zone. */
static bool drag_in_centre(float r)
{
    return LUMILANG_DRAG_POLAR && s_drag.n && s_drag.axis[0].kind >= DRAG_ANGLE && r < s_drag.axis[0].min_radius;
}

static double num_or(lumiv_t v, double d)
{
    return lumiv_is_num(v) ? lumiv_dbl(v) : d;
}

/* Whether an angle part is a knob, moved by the finger's height: a drag's is one unless it circles or a radius is beside it, a control's `bind` (`cfg` none) only when it says so. @req UI-68 */
static bool drag_is_knob(lumiv_t cfg, lumiv_t part)
{
    lumiv_t gesture = lumiv_get(part, LUMIK_GESTURE);
    int how = lumiv_is_str(gesture) ? lumiv_vocab(gesture) : -1;
    return lumiv_ok(cfg) ? how != LUMIVV_CIRCLE && !lumiv_ok(lumiv_get(cfg, LUMIK_RADIUS)) : how == LUMIVV_VERTICAL;
}

/* One part of the drag `cfg`, or a control's `bind` (`cfg` none); `w`, `h` the content box, for a relative part's `travel`.
 * A knob is read as a relative y part growing upwards, 40 mm its whole range, and makes the drag relative. */
/* @cost O(program) per call; a length may be a value string, one program of <= 64 instructions */
static void drag_axis_read(lumiv_t cfg, lumiv_t part, unsigned char kind, int32_t w, int32_t h, drag_axis_t *a)
{
    memset(a, 0, sizeof *a);
    bool knob = LUMILANG_DRAG_POLAR && kind == DRAG_ANGLE && drag_is_knob(cfg, part);
    if (knob) kind = DRAG_Y, s_drag.relative = true;
    a->kind = kind;
    a->min = num_or(lumiv_get(part, LUMIK_MIN), 0.0);
    a->max = num_or(lumiv_get(part, LUMIK_MAX), 100.0);
    a->step = num_or(lumiv_get(part, LUMIK_STEP), 0.0);
    lumiv_t from = lumiv_get(part, LUMIK_MIN_ANGLE), to = lumiv_get(part, LUMIK_MAX_ANGLE);
    a->min_angle = num_or(from, 0.0);
    a->max_angle = num_or(to, a->min_angle);
    if (s_drag.relative && kind == DRAG_ANGLE && !lumiv_ok(from) && !lumiv_ok(to)) a->travel = 270.0;
    lumiv_t travel = s_drag.relative && kind != DRAG_ANGLE ? lumiv_get(part, LUMIK_TRAVEL) : lumiv_none();
    int32_t px = length_of(NULL, travel, LUMIK_TRAVEL, "drag part", 0);
    if (px <= 0 && knob) px = mm_milli_px(40000);
    if (px > 0) a->travel = px * 100.0 / (kind == DRAG_RADIUS ? LV_MIN(w, h) : drag_steps(kind == DRAG_X ? w : h));
    a->wrap = lumiv_is_true(lumiv_get(part, LUMIK_CYCLIC));
    lumiv_t dir = lumiv_get(part, LUMIK_DIRECTION);
    int d = lumiv_is_str(dir) ? lumiv_vocab(dir) : -1;
    a->reverse = knob || d == LUMIVV_TO_LEFT || d == LUMIVV_TO_TOP || d == LUMIVV_COUNTER_CLOCKWISE || d == LUMIVV_INWARD;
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
    s_drag.has_rest[k] = LUMILANG_DRAG_SPRING && lumiv_is_num(rest);
    s_drag.rest[k] = num_or(rest, 0.0);
    if (LUMILANG_DRAG_THRESHOLD && lumiv_is_num(thr) && s_drag.thr_part < 0) {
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
                   : LUMILANG_DRAG_SPRING && r == LUMIVV_SPRING ? DRAG_SPRING : LUMILANG_DRAG_FLING && r == LUMIVV_FLING ? DRAG_FLING : DRAG_KEEP;
    drag_key_of(flag, s_drag.flag, sizeof s_drag.flag);
    if (LUMILANG_DRAG_THRESHOLD) drag_key_of(lumiv_get(cfg, LUMIK_PAST), s_drag.past, sizeof s_drag.past);
}

#define DRAG_PARTS_KEPT (LUMILANG_DRAG_POLAR && LUMILANG_DRAG_FLING && LUMILANG_DRAG_SPRING && LUMILANG_DRAG_THRESHOLD && LUMILANG_DRAG_EASE)
#if LUMILANG_DRAG && !DRAG_PARTS_KEPT
/* The part of a drag this image leaves out that `node`'s drag `cfg` or its `bind` states, read as drag_config() reads them, else NULL. @req UI-208 */
/* @cost O(parts) per drag node; four parts */
static const char *drag_part_left_out(lumiv_t node, lumiv_t cfg)
{
    if (!LUMILANG_DRAG_THRESHOLD && lumiv_ok(lumiv_get(lumiv_get(node, LUMIK_BIND), LUMIK_THRESHOLD))) return "drag-threshold";   /* a bound control's part */
    if (!lumiv_ok(cfg)) return NULL;
    if (!LUMILANG_DRAG_POLAR && (lumiv_ok(lumiv_get(cfg, LUMIK_ANGLE)) || lumiv_ok(lumiv_get(cfg, LUMIK_RADIUS)))) return "drag-polar";
    lumiv_t release = lumiv_get(cfg, LUMIK_RELEASE);
    int how = lumiv_is_str(release) ? lumiv_vocab(release) : -1;
    if (!LUMILANG_DRAG_FLING && how == LUMIVV_FLING) return "drag-fling";
    if (!LUMILANG_DRAG_SPRING && how == LUMIVV_SPRING) return "drag-spring";
    if (!LUMILANG_DRAG_THRESHOLD && (lumiv_ok(lumiv_get(cfg, LUMIK_PAST)) || lumiv_ok(lumiv_get(lumiv_get(node, LUMIK_ON), LUMIK_THRESHOLD)))) return "drag-threshold";
    static const uint16_t AXES[] = { LUMIK_X, LUMIK_Y, LUMIK_ANGLE, LUMIK_RADIUS };
    for (size_t axis = 0; axis < sizeof AXES / sizeof AXES[0]; axis++) {
        lumiv_t part = lumiv_get(cfg, AXES[axis]);
        if (!LUMILANG_DRAG_THRESHOLD && lumiv_ok(lumiv_get(part, LUMIK_THRESHOLD))) return "drag-threshold";
        if (!LUMILANG_DRAG_EASE && lumiv_ok(lumiv_get(part, LUMIK_EASE))) return "drag-ease";
    }
    return NULL;
}
#endif

/* A bound slider's part runs as the slider does, upwards; a ring's over its track. */
/* @lv-obj-del FK1 drag_bind_track.arm: lv_obj_get_style_base_dir -> drag_bind_track */
/* @cost O(trees + hosts + readings) per call; as s_drag_hooks.ring */
static void drag_bind_track(drag_axis_t *axis)
{
    axis->reverse = axis->kind == DRAG_Y;
    if (LUMILANG_DRAG_POLAR && axis->kind == DRAG_ANGLE) s_drag_hooks.ring(axis);
}

enum { DRAG_BIND = DRAG_RADIUS + 1 };   /* the node's `bind`, on the control's own axis */
static const struct { uint16_t key, set; unsigned char kind; } PARTS[] = {
    { LUMIK_X, LUMIK_SET, DRAG_X }, { LUMIK_Y, LUMIK_SET, DRAG_Y }, { LUMIK_ANGLE, LUMIK_SET, DRAG_ANGLE }, { LUMIK_RADIUS, LUMIK_SET, DRAG_RADIUS },
    { LUMIK_BIND, LUMIK__, DRAG_BIND } };

/* Row `row` of PARTS as `node` states it, read into s_drag's next place: its range, and its key composed in its instance; false
 * when it has none that fits. */
static bool drag_part_read(lumiv_t node, size_t row, unsigned char kind, int32_t w, int32_t h)
{
    lumiv_t cfg = PARTS[row].kind == DRAG_BIND ? lumiv_none() : lumiv_get(node, LUMIK_DRAG);
    lumiv_t part = lumiv_get(PARTS[row].kind == DRAG_BIND ? node : cfg, PARTS[row].key), set = lumiv_get(part, PARTS[row].set);
    if (!lumiv_is_str(set)) return false;
    drag_axis_read(cfg, part, kind, w, h, &s_drag.axis[s_drag.n]);
    unsigned len = 0;
    const char *sp = lumiv_span(set, &len);
    if (!set_key(set.s, sp, len, s_drag.keys[s_drag.n], sizeof s_drag.keys[0])) {   /* never the unscoped key: it is every instance's */
        LUMILOG(W, 62, "drag: '%.*s' composed in its instance does not fit %d bytes: part not dragged", (int) len, sp, LUMILANG_LOCAL_KEY - 1);
        return false;
    }
    s_drag.key[s_drag.n] = s_drag.keys[s_drag.n];
    return true;
}

/* The node's drag parts, up to two, in s_drag, their lengths read against the drag record's content box, and how it
 * starts and ends; false when it has no part and no `pressed`. `bind` is the control's one part, on its own axis: its
 * `$` the key, its range in the key's units (s_drag_hooks.bind_kind). @req UI-141 */
/* @cost O(parts + trees) per press; parts <= 2, as s_drag_hooks.bind_kind */
static bool drag_config(lumiv_t node)
{
    lumiv_t cfg = lumiv_get(node, LUMIK_DRAG);
    lumiv_t mode = lumiv_get(cfg, LUMIK_MODE);
    s_drag.relative = lumiv_is_str(mode) && lumiv_vocab(mode) == LUMIVV_RELATIVE;
    /* @lv-obj-del DR1 drag_area_of: lv_obj_get_content_coords lv_obj_get_coords -> s_drag_hooks.area */
    drag_box_t box = s_drag_hooks.area();
    int32_t w = LV_MAX(box.x2 - box.x1 + 1, 1), h = LV_MAX(box.y2 - box.y1 + 1, 1);
    double inner = 0.0, outer = 0.0;
    if (LUMILANG_DRAG_POLAR) drag_ring(cfg, LV_MIN(w, h) / 100.0, &inner, &outer);
    s_drag.n = 0;
    s_drag.parts = 0;
    s_drag.thr_part = -1;
    for (size_t i = 0; i < sizeof PARTS / sizeof PARTS[0] && s_drag.n < 2; i++) {
        bool control = PARTS[i].kind == DRAG_BIND;
        lumiv_t part = lumiv_get(control ? node : cfg, PARTS[i].key);
        if (!lumiv_ok(part)) continue;
        drag_axis_t *a = &s_drag.axis[s_drag.n];
        /* @lv-obj-del FK1 slider_across: lv_obj_get_width lv_obj_get_height -> s_drag_hooks.bind_kind */
        unsigned char kind = control ? s_drag_hooks.bind_kind() : PARTS[i].kind;
        if (!LUMILANG_DRAG_POLAR && kind > DRAG_Y) continue;   /* the part is left out: its document was refused */
        if (!drag_part_read(node, i, kind, w, h)) continue;
        if (control) drag_bind_track(a);
        a->min_radius = inner;
        a->max_radius = outer;
        drag_part_ends(part, s_drag.n);
        if (!s_drag.n) s_drag.first = (uint8_t) i;
        s_drag.parts |= DRAG_PART(a->kind);
        s_drag.n++;
    }
    s_drag.lock = s_drag.n == 1 && s_drag.axis[0].kind <= DRAG_Y ? (int8_t) s_drag.axis[0].kind : -1;
    s_drag.slop = length_of(NULL, lumiv_get(cfg, LUMIK_SLOP), LUMIK_SLOP, "drag", mm_milli_px(2000));
    drag_ends(cfg);
    if (LUMILANG_DRAG_POLAR && s_drag.n && PARTS[s_drag.first].kind == DRAG_ANGLE && s_drag.axis[0].kind == DRAG_Y) {   /* a knob: a press alone, however it starts, moves nothing */
        if (s_drag.slop <= 0) {   /* the first move is the knob's, whichever way it goes */
            s_drag.slop = 1;
            s_drag.lock = -1;
        }
        s_drag.early = false;
    }
    return s_drag.n > 0 || s_drag.flag[0];
}

/* Whether this class draws motion: one that does not tracks nothing live. */
static bool drag_animates(void)
{
    return lumilang_motion_for(LUMILANG_MOTION_VALUE, lumilang_theme_cfg()->display, 0).ms > 0;
}

/* @cost O(trees) per call; as s_drag_hooks.point_at */
static drag_pt_t drag_point(const void *owner)
{
    lv_point_t p = s_pointer.at;
#if LUMILANG_RECORDS
    s_drag_hooks.shift(owner, &p);
#endif
    /* @lv-obj-del DR1 drag_point_at,zone_pad: lv_obj_get_coords lv_obj_get_width lv_obj_get_height -> s_drag_hooks.point_at */
    return s_drag_hooks.point_at(p);
}

/* One part's new value at this point. */
static float drag_value_at(int k, const drag_pt_t *f)
{
    const drag_axis_t *a = &s_drag.axis[k];
    float c = f->c[a->kind], v = s_drag.run[k];
    if (!LUMILANG_DRAG_POLAR || a->kind != DRAG_ANGLE) return s_drag.relative ? drag_relative(a, v, c - s_drag.previous[a->kind]) : drag_absolute(a, c);
    return drag_angle_step(a, s_drag.relative, s_drag.dead, f->c[DRAG_RADIUS], v, c, drag_frac(a, drag_turn(s_drag.previous[DRAG_ANGLE], c)));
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

/* @cost O(parts x locals + fp x names + groups x shapes x ptx x instr) per sample; parts <= 2, locals = the keys the document wrote; the patch term as local_patch */
static void drag_write(bool held)
{
    for (int k = 0; k < s_drag.n; k++) local_put_num(s_drag.key[k], s_drag.v[k], held);
    local_repaint(held, true);
}

/* Where the next sample's travel counts from. */
static void drag_anchor(const drag_pt_t *f)
{
    s_drag.dead = drag_in_centre(f->c[DRAG_RADIUS]);
    memcpy(s_drag.previous, f->c, sizeof s_drag.previous);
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
    for (int k = 0; k < s_drag.n; k++) s_drag.hist[s_drag.hist_n][k] = s_drag.run[k];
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

/* Flag `key` 1 while `on`, what it held kept in `before`; back to that otherwise. True where the 1 was written. */
/* @cost O(locals) per call; as drag_put_back */
static bool drag_hold(const char *key, char before[LUMILANG_LOCAL_SHORT], bool on)
{
    if (!on) {
        drag_put_back(key, before);
        return false;
    }
    unsigned len = (unsigned) strlen(key);
    local_t *l = local_find(key, len);
    snprintf(before, LUMILANG_LOCAL_SHORT, "%s", l && strlen(l->literal) < LUMILANG_LOCAL_SHORT ? l->literal : "");   /* a longer value is not restored */
    return local_put(key, len, "1", true);
}

/* `past`: 1 while the threshold part is past it, back to what it was otherwise. */
/* @cost O(locals) per move; as drag_hold */
static void drag_past(bool on)
{
    if (!LUMILANG_DRAG_THRESHOLD || !s_drag.past[0] || on == s_drag.past_on) return;
    s_drag.past_on = on;
    drag_hold(s_drag.past, s_drag.past_before, on);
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
    if (!LUMILANG_DRAG_THRESHOLD || s_drag.thr_part < 0) return;
    bool past = (s_drag.v[s_drag.thr_part] - s_drag.threshold) * s_drag.thr_side >= 0.0;
    drag_past(past);
    if (!past || s_drag.crossed) return;
    s_drag.crossed = true;
    drag_threshold_fire();
}

/* A move: every part follows the finger; `on.drag` at most every 250 ms. */
/* @cost O(parts x locals + parts x depth x sheets + fp x names + groups x shapes x ptx x instr) per move; parts <= 2, locals = the keys the document wrote; on.drag at most every 250 ms, drag_crossing's set_write once a gesture; the patch term as local_patch */
static void drag_track(void)
{
    drag_pt_t f = drag_point(s_drag.owner);
    bool moved = false;
    for (int k = 0; k < s_drag.n; k++) {
        s_drag.run[k] = drag_value_at(k, &f);
        float v = drag_written(&s_drag.axis[k], s_drag.relative, s_drag.run[k]);
        moved |= v != s_drag.v[k];
        s_drag.v[k] = v;
    }
    drag_anchor(&f);
    if (LUMILANG_DRAG_FLING) drag_history();
    drag_crossing();
    if (!s_drag.live) return;
    if (s_drag_probe) s_drag_probe(false, false);
    drag_write(true);
    if (s_drag_probe) s_drag_probe(true, moved);
    if (s_drag.relative && s_drag.owner) {   /* the write may move the node under the finger, or a gate it flips delete it */
        f = drag_point(s_drag.owner);
        drag_anchor(&f);
    }
    uint32_t now = lv_tick_get();
    if (now - s_drag.emitted_ms < 250) return;
    lumiv_t node = drag_node();
    const char *verb = drag_verb(node, LUMIK_DRAG);
    for (int k = 0; verb && k < s_drag.n; k++) {
        float v = drag_snap(&s_drag.axis[k], s_drag.v[k]);
        if (v == s_drag.emitted[k]) continue;
        drag_report(verb, s_drag.key[k], v);
        s_drag.emitted[k] = v;
        s_drag.emitted_ms = now;
    }
}

/* One part at the press: its value now, held, and what it replaced. */
/* @cost O(locals) per part per press; locals = the keys the document wrote, local_find then local_put's reparse */
static void drag_part_start(int k, const ctx_t *c)
{
    const drag_axis_t *a = &s_drag.axis[k];
    unsigned len = (unsigned) strlen(s_drag.key[k]);
    local_t *l = local_find(s_drag.key[k], len);
    snprintf(s_drag.before[k], sizeof s_drag.before[k], "%s", l && strlen(l->literal) < sizeof s_drag.before[k] ? l->literal : "");   /* a longer value is not restored */
    float number = 0.0f;
    bool found = ctx_lookup_in(c, c->fs, s_drag.key[k], len, &number, NULL);
    s_drag.v[k] = s_drag.v0[k] = s_drag.run[k] = s_drag.emitted[k] = s_drag.from_press[k] = drag_keep(a, found ? number_to_double(number) : a->min);
    local_put_num(s_drag.key[k], s_drag.v[k], true);
}

/* A spring that went back to the press's values puts the local ones back; a fling reports where it rests. @req UI-91 */
/* @cost O(parts x locals + parts x depth x sheets) per sweep end; parts <= 2, locals = the keys the document wrote; a fling reports each part */
static void drag_landed(void)
{
    for (int k = 0; LUMILANG_DRAG_SPRING && k < s_drag.n && s_drag.spring_back; k++)   /* a part with a `rest` keeps it */
        if (!s_drag.has_rest[k]) drag_put_back(s_drag.key[k], s_drag.before[k]);
    if (LUMILANG_DRAG_FLING && s_drag.flinging) {
        const char *verb = drag_verb(drag_node(), LUMIK_DRAG_END);
        for (int k = 0; k < s_drag.n; k++) {
            float v = drag_snap(&s_drag.axis[k], s_drag.cur[k]);
            local_put_num(s_drag.key[k], v, false);
            drag_report(verb, s_drag.key[k], v);
        }
    }
    s_drag.spring_back = s_drag.flinging = false;
}

/* An eased release: the value sweeps from where the finger left it to the
 * step, the short way round a wrapping part. */
/* @cost O(parts x locals + fp x names + groups x shapes x ptx x instr + waiting x len) per frame; parts <= 2, locals = the keys the document wrote; the last frame adds drag_landed; the patch term as local_patch */
static void drag_ease_cb(void *var, int32_t p)
{
    (void) var;
    reports_hold();
    for (int k = 0; k < s_drag.n; k++) {
        const drag_axis_t *a = &s_drag.axis[k];
        double v = s_drag.v0[k] + (s_drag.to[k] - s_drag.v0[k]) * p / 1024.0;
        s_drag.cur[k] = drag_keep(a, v);
        local_put_num(s_drag.key[k], s_drag.cur[k], false);
    }
    if (p >= 1024) drag_landed();
    local_repaint(true, true);
    reports_release();   /* a fling's reports, from the sweep's clock: once its frame is drawn */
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
        s_drag.cur[k] = drag_keep(&s_drag.axis[k], drag_fling_at(s_drag.v0[k], (float) s_drag.to[k], t, s_drag.fling_ms));
        local_put_num(s_drag.key[k], s_drag.cur[k], false);
    }
    local_repaint(true, true);
}

/* Ends a release sweep where it stands. */
static void drag_stop(void)
{
    if (!LUMILANG_DRAG) return;   /* the part is left out */
    if (DRAG_SWEEPS) lv_anim_delete(&s_drag_anim_var, drag_ease_cb);
    if (LUMILANG_DRAG_FLING) lv_anim_delete(&s_drag_anim_var, drag_fling_cb);
}

/* A new press ends a release sweep still running: its targets land first; a fling stops where it stands. */
/* @cost O(parts x locals + parts x depth x sheets + fp x names + groups x shapes x ptx x instr) per press; a sweep still running lands first, as drag_landed; the patch term as local_patch */
static void drag_settle(void)
{
    if (!LUMILANG_DRAG) return;   /* the part is left out */
    if (!(DRAG_SWEEPS && lv_anim_get(&s_drag_anim_var, drag_ease_cb)) && !(LUMILANG_DRAG_FLING && lv_anim_get(&s_drag_anim_var, drag_fling_cb))) return;
    drag_stop();
    for (int k = 0; k < s_drag.n && !s_drag.flinging; k++)
        local_put_num(s_drag.key[k], drag_keep(&s_drag.axis[k], s_drag.to[k]), false);
    drag_landed();
    local_repaint(true, true);
}

/* The gesture is over; the press's claim ends with this release's CLICKED. */
/* @cost O(nodes) per lift; as drag_state */
static void drag_let_go(bool was_dragging)
{
    if (was_dragging) drag_state(false);
    s_drag.owner = NULL;
    s_drag.yielded = false;
    press_unclaim_later();
}

/* The `pressed` flag: 1 from touch-down, back to what it was when the press ends. @req UI-91 */
/* @cost O(locals) per press or lift; as drag_hold */
static void drag_flag(bool down)
{
    if (s_drag.flag[0]) s_drag.wrote |= drag_hold(s_drag.flag, s_drag.flag_before, down);
}

/* The press's writes go back. */
/* @cost O(n * locals) per cancel; n <= 2 parts, locals: the local-state table drag_put_back searches; bounded: the report walks a widget's ancestors and LUMILANG_LAYERS */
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

/* @lv-obj-del FK1 chain_take,chain_give,drag_pin: lv_obj_has_flag*2 lv_obj_remove_flag lv_obj_add_flag*2 -> drag_own_press */
static void drag_own_press(void)
{
    s_drag.claimed = true;
    press_claim(true);
}

/* A 1-D drag moved across its axis gives the press up, to the page scroll or to nothing; it hears the lift, so a
 * tap under it, moved past the slop, stays silent until then. */
/* @cost O(1) per yield; bounded: drag_undo over <= 2 parts and one local_repaint, as a cancel costs */
static void drag_yield(void)
{
    bool redraw = s_drag.claimed || s_drag.wrote;
    drag_undo(false);
    if (s_drag.claimed) drag_state(false);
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
    drag_pt_t f = drag_point(s_drag.owner);
    if (drag_in_centre(f.c[DRAG_RADIUS])) return;
    drag_own_press();
    drag_state(true);
    s_drag.wrote |= s_drag.live;
    if (s_drag.relative) {
        drag_pt_t f0 = s_drag.centred ? f : s_drag_hooks.point_at((lv_point_t) { s_drag.px0, s_drag.py0 });
        drag_anchor(&f0);
    }
    /* @lv-obj-del SG1 drag_claim.arm: lv_obj_remove_state -> drag_track */
    drag_track();
}

/* A configured press starts clean: each part holds its value now, the first sample anchors. */
/* @cost O(parts x locals) per press; parts <= 2, locals = the keys the document wrote; one drag_part_start a part */
static void drag_begin(const void *owner, uint16_t node)
{
    s_drag.owner = owner;
    s_drag.node = node;
    s_drag.claimed = s_drag.yielded = false;
    s_drag.live = drag_animates() && s_screen_described;
    s_drag.emitted_ms = 0;
    ctx_t c = screen_ctx(0);   /* the keys are composed already */
    drag_pt_t point = drag_point(owner);
    s_drag.px0 = point.px;
    s_drag.py0 = point.py;
    s_drag.centred = false;
    for (int k = 0; k < s_drag.n; k++) drag_part_start(k, &c);
    s_drag.crossed = s_drag.past_on = false;
    s_drag.hist_n = 0;
    if (LUMILANG_DRAG_THRESHOLD && s_drag.thr_part >= 0) s_drag.thr_side = s_drag.threshold >= s_drag.v[s_drag.thr_part] ? 1 : -1;
    s_drag.dead = true;   /* the first sample anchors: previous is read only after it */
    s_drag.wrote = false;
}

/* A short value's room for each of the drag's keys, written before or not, reserved before its first write: the drag's
 * values, each from a LUMILANG_LOCAL_SHORT buffer, then grow nothing in the store. */
/* @cost O(parts x locals) per press; parts <= LUMILANG_DRAG_KEYS, each as local_find, then one local_reserve */
static bool drag_reserve(void)
{
    const char *keys[LUMILANG_DRAG_KEYS] = { s_drag.n > 0 ? s_drag.key[0] : "", s_drag.n > 1 ? s_drag.key[1] : "", s_drag.flag, s_drag.past };
    unsigned missing = 0;
    size_t names = 0;
    for (unsigned index = 0; index < LUMILANG_DRAG_KEYS; index++) {
        size_t length = strlen(keys[index]);
        if (!length) continue;
        local_t *local = local_find(keys[index], (unsigned) length);
        if (local) {
            if (!local_short(local)) return false;
            continue;
        }
        missing++;
        names += length;
    }
    return local_reserve(missing, names);
}

/* @cost O(parts x locals + parts x depth x sheets + fp x names + groups x shapes x ptx x instr) per press; drag_settle, one drag_part_start a part, at most one claim; the patch term as local_patch */
static void drag_press(const void *owner, uint16_t node, uint16_t fs)
{
    drag_settle();
    press_claim(false);
    s_drag.fs = fs;
    if (!s_doc_owned || !drag_config(lumiv_at_scope(s_doc_owned, node, fs))) return;
    if (!drag_reserve()) {   /* the drag's writes must not meet a full heap halfway */
        LUMILOG(E, 234, "no memory for a drag's %d keys: the press does not start it", LUMILANG_DRAG_KEYS);
        return;
    }
    drag_begin(owner, node);
    if (drag_on_tap()) {   /* a tap's tremor must not hand it over */
        s_drag.slop = LV_MAX(s_drag.slop, mm_milli_px(2000));
        if (s_drag.n == 1 && s_drag.axis[0].kind == DRAG_Y) s_drag.lock = DRAG_Y;   /* a knob's `slop: 0` had freed it */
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
    drag_pt_t f = drag_point(s_drag.owner);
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
    lumiv_t ease = lumiv_get(lumiv_get(lumiv_get(node, LUMIK_DRAG), PARTS[s_drag.first].key), LUMIK_EASE);
    if (!LUMILANG_DRAG_EASE || !lumiv_is_obj(ease)) return (lumilang_motion_t) { 0, LUMILANG_CURVE_STEP };
    return ease_object_motion(ease);
}

/* A release that sweeps on its own: a spring back to rest, reporting nothing, or a fling on with the finger's
 * speed, reporting where it lands. Without motion the spring lands at once. @req UI-91 */
/* @cost O(parts x moves + parts x locals + parts x depth x sheets + fp x names + groups x shapes x ptx x instr) per lift; parts <= 2, moves <= 4; one frame at once or one animation started; the patch term as local_patch */
static void drag_sweep_off(void)
{
    bool spring = !LUMILANG_DRAG_FLING || (LUMILANG_DRAG_SPRING && s_drag.release == DRAG_SPRING);
    lumiv_t node = drag_node();
    lumilang_motion_t m = drag_release_motion(node);
    if (spring && !m.ms) m = lumilang_motion_eased(lumilang_theme_cfg()->display, LUMILANG_ROLE_VALUE_CURVE, LUMILANG_ROLE_VALUE_MS);
    int32_t ms = 0;
    for (int k = 0; k < s_drag.n; k++) {
        const drag_axis_t *a = &s_drag.axis[k];
        double vel = LUMILANG_DRAG_FLING ? drag_speed(k) : 0.0;
        s_drag.v0[k] = s_drag.cur[k] = s_drag.run[k] = s_drag.v[k];
        s_drag.to[k] = spring ? (s_drag.has_rest[k] ? s_drag.rest[k] : s_drag.from_press[k])
                     : drag_fling_target(a, s_drag.v[k], (float) vel);
        if (!spring) ms = LV_MAX(ms, drag_fling_ms(a, s_drag.v[k], (float) s_drag.to[k]));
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
        else if (LUMILANG_DRAG_FLING) anim_run(&s_drag_anim_var, drag_fling_cb, 0, (int32_t) m.ms, m, 0);
        return;
    }
    drag_ease_cb(&s_drag_anim_var, 1024);
}

/* A release that keeps nothing: every key goes back, nothing is reported. @req UI-91 */
/* @cost O(parts x locals + fp x names + groups x shapes x ptx x instr) per lift; parts <= 2, locals = the keys the document wrote; one local_repaint; the patch term as local_patch */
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
/* @cost O(parts x locals + parts x depth x sheets + fp x names + groups x shapes x ptx x instr) per lift; parts <= 2, locals = the keys the document wrote; the reports, then one local_repaint; the patch term as local_patch */
static void drag_snap_off(void)
{
    lumiv_t node = drag_node();
    const char *verb = drag_verb(node, LUMIK_DRAG_END);
    lumilang_motion_t m = drag_release_motion(node);
    for (int k = 0; k < s_drag.n; k++) {
        const drag_axis_t *a = &s_drag.axis[k];
        float to = drag_snap(a, s_drag.v[k]);
        s_drag.v0[k] = s_drag.v[k];
        s_drag.to[k] = drag_ease_target(a, s_drag.v[k], to);
        s_drag.v[k] = to;
        drag_report(verb, s_drag.key[k], to);
    }
    drag_flag(false);
    drag_stop();
    drag_let_go(true);
    if (LUMILANG_DRAG_EASE && m.ms && s_drag.live) {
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
    if ((LUMILANG_DRAG_SPRING && s_drag.release == DRAG_SPRING) || (LUMILANG_DRAG_FLING && s_drag.release == DRAG_FLING && s_drag.live)) {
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

/* A press event on the drag record (tree_drag_send()), `ud` its node and scope: the configuration is read from the
 * held document at event time. @req UI-57 */
/* @cost O(parts x moves + parts x locals + parts x depth x sheets + fp x names + groups x shapes x ptx x instr) per event; its worst branch is drag_release; the patch term as local_patch */
static void drag_on(const void *owner, lv_event_code_t code, void *ud)
{
    if (code == LV_EVENT_PRESSED) {
        drag_press(owner, (uint16_t) (uintptr_t) ud, (uint16_t) ((uintptr_t) ud >> 16));
        return;
    }
    if (s_drag.owner != owner) return;
    if (s_drag.yielded) {
        drag_yielded_on(code);
        return;
    }
    if (code == LV_EVENT_PRESSING) drag_move();
    else if (code == LV_EVENT_RELEASED) drag_release();
    else if (code == LV_EVENT_PRESS_LOST) drag_cancel(s_drag.claimed, s_drag.claimed || s_drag.wrote);
    else if (code == LV_EVENT_DELETE) drag_cancel(false, false);
}

/* `value` counts steps of 2^-shift of the bound unit; it lands on `bind`'s own step, and a `bind` naming no key writes nothing. */
/* @cost O(keys + names + globals + fp x names + groups x shapes x ptx x instr) per write; as local_put and local_repaint */
static inline __attribute__((always_inline)) void bind_write(lumiv_t bind, int32_t value, int shift)   /* FMT-30: drag_snap() keeps its float; the rest is bits */
{
    char key[LUMILANG_LOCAL_KEY];
    drag_key_of(lumiv_get(bind, LUMIK__), key, sizeof key);
    if (!key[0]) return;
    drag_axis_t axis;
    drag_axis_read(lumiv_none(), bind, DRAG_X, 1, 1, &axis);
    local_put_num(key, number_to_double(drag_snap(&axis, number_of_steps(value, shift))), false);
    local_repaint(false, false);
}

/* `bind` on a node that is no slider or arc, or beside `value`: counted and logged; the caller tests, as most nodes
 * state none. @req UI-141 */
static void bind_refused(ctx_t *context)
{
    LUMILOG(W, 188, "'bind' on a node that is no slider or arc, or beside 'value': not bound");
    context->rep->ignored_props++;
}

/* A number bound to a key the finger drags reads what a release would land on, snapped, while what it moves moves
 * smoothly. @req UI-57 */
/* @cost O(parts x key) per bound number read while a drag is on; parts <= 2, key < LUMILANG_LOCAL_KEY */
static bool drag_readout(lumiv_t binding, float value, float *snapped)
{
    if (!LUMILANG_DRAG) return false;   /* the part is left out */
    if (!s_drag.owner || s_drag.yielded || !s_drag.n || !state_binding(binding)) return false;
    unsigned length = 0;
    char full[LUMILANG_LOCAL_KEY];
    const char *key = binding_key(binding, &length);
    if (!key || !set_key(binding.s, key, length, full, sizeof full)) return false;   /* no drag holds a key that long */
    length = (unsigned) strlen(full);
    for (int part = 0; part < s_drag.n; part++) {
        if (strlen(s_drag.key[part]) != length || memcmp(s_drag.key[part], full, length)) continue;
        *snapped = drag_snap(&s_drag.axis[part], value);
        return true;
    }
    return false;
}

/* No object is a drag: a record's drag is the tree's (tree_drag_press()). */
bool lumilang_node_is_drag(lv_obj_t *obj)
{
    (void) obj;
    return false;
}
