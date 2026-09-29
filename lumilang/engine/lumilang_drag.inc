#pragma once
/* Local state, the `set` action and the drag gesture: a finger writes a
 * value on the device, bound nodes follow it with no round trip, and the
 * server hears the snapped value on release. A part of lumilang.c, included
 * last: it drives the patch pass the rest of the file defines. @req UI-57
 * @lumilang-cap drag */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

#include "lumilang_drag_math.h"

/* ------------------------------------------------------ local state ------ */

/* Keys the device wrote itself, read before the server's state. A key the
 * finger holds keeps its local value whatever the server sends; released,
 * it keeps it until the server sends a changed value for the key (the
 * server's answer). Held as JSON text and parsed into one small tree, so
 * every reader - a `$`, an expression, a label - reads it as it reads the
 * server's. Static: a drag must not fail for want of heap. */
#define LUMILANG_LOCAL_MAX 8
#define LUMILANG_LOCAL_VAL 24
typedef struct {
    char     key[LUMIEXPR_NAME_LEN];
    char     val[LUMILANG_LOCAL_VAL];   /* a JSON literal */
    uint32_t server;                 /* the server's value when last seen */
    bool     held;
} local_t;
static local_t s_local[LUMILANG_LOCAL_MAX];
static uint8_t s_n_local;
static luminode_doc_t *s_local_doc;

static local_t *local_find(const char *name, unsigned len)
{
    for (local_t *l = s_local; l < s_local + s_n_local; l++)
        if (strlen(l->key) == len && !memcmp(l->key, name, len)) return l;
    return NULL;
}

static lumiv_t local_get(const char *name, unsigned len)
{
    if (!s_local_doc || !local_find(name, len)) return lumiv_none();
    return lumiv_get_name(lumiv_of(s_local_doc, luminode_root(s_local_doc)), name, len);
}

static void local_reparse(void)
{
    char buf[LUMILANG_LOCAL_MAX * (LUMIEXPR_NAME_LEN + LUMILANG_LOCAL_VAL + 4) + 2];
    size_t at = 0;
    buf[at++] = '{';
    for (uint8_t i = 0; i < s_n_local; i++)
        at += (size_t) snprintf(buf + at, sizeof buf - at, "%s\"%s\":%s", i ? "," : "",
                                s_local[i].key, s_local[i].val);
    buf[at++] = '}';
    luminode_free(s_local_doc);
    s_local_doc = s_n_local ? luminode_parse(buf, at, NULL) : NULL;
}

/* A value's identity, to tell a server value that changed from one that did not. */
static uint32_t local_sig(lumiv_t v)
{
    if (!lumiv_ok(v)) return 0;
    if (lumiv_is_num(v)) {
        double d = lumiv_dbl(v);
        uint32_t h = 2166136261u;
        const unsigned char *p = (const unsigned char *) &d;
        for (size_t i = 0; i < sizeof d; i++) h = (h ^ p[i]) * 16777619u;
        return h | 1u;
    }
    unsigned len = 0;
    const char *s = lumiv_is_str(v) ? lumiv_span(v, &len) : NULL;
    uint32_t h = lumiv_is_true(v) ? 3u : 5u;
    for (unsigned i = 0; s && i < len; i++) h = (h ^ (unsigned char) s[i]) * 16777619u;
    return h | 1u;
}

static uint32_t server_sig(const char *key)
{
    if (!s_state_owned) return 0;
    return local_sig(lumiv_get_name(lumiv_of(s_state_owned, luminode_root(s_state_owned)), key, (unsigned) strlen(key)));
}

static char s_drag_anim_var;   /* the release sweep's lv_anim var */

/* False when the key does not fit or every slot is taken: the write is dropped. */
static bool local_put(const char *key, unsigned klen, const char *lit, bool held)
{
    local_t *l = local_find(key, klen);
    if (!l) {
        if (s_n_local >= LUMILANG_LOCAL_MAX || klen >= LUMIEXPR_NAME_LEN) {
            LUMILOG(W, 63, "more than %d locally written keys, or a key over %d bytes: '%.*s' not written",
                 LUMILANG_LOCAL_MAX, LUMIEXPR_NAME_LEN - 1, (int) klen, key);
            return false;
        }
        l = &s_local[s_n_local++];
        memcpy(l->key, key, klen);
        l->key[klen] = '\0';
        l->server = server_sig(l->key);
    }
    snprintf(l->val, sizeof l->val, "%s", lit);
    l->held = held;
    local_reparse();
    return true;
}

static void local_drop(local_t *l)
{
    *l = s_local[--s_n_local];
    local_reparse();
}

static void drag_ease_cb(void *var, int32_t p);

/* A document going: its keys and any release sweep reading them go too. */
static void local_clear(void)
{
    lv_anim_delete(&s_drag_anim_var, drag_ease_cb);
    s_n_local = 0;
    local_reparse();
}

/* A new server state arrives: a held key keeps its local value and notes
 * what the server said; a released one gives way once the server changes it. */
static void local_on_server(const luminode_doc_t *st)
{
    lumiv_t root = st ? lumiv_of(st, luminode_root(st)) : lumiv_none();
    for (uint8_t i = s_n_local; i-- > 0;) {
        local_t *l = &s_local[i];
        uint32_t sig = local_sig(lumiv_get_name(root, l->key, (unsigned) strlen(l->key)));
        if (!l->held && sig != l->server) local_drop(l);
        else l->server = sig;
    }
}

/* Redraw what local state moved: the patch pass, or - when the screen cannot
 * be patched and no finger is down - a rebuild, deferred out of the event.
 * A finger's value snaps (an eased value restarting its sweep on every move
 * trails the finger); a tap's `set` lands past any role but keeps its `ease`. */
static void local_repaint(bool live, bool finger)
{
    if (!s_doc_owned || !s_tracked_scr || s_tracked_scr != lv_screen_active()) return;
    int moved = 0;
    s_local_pass = true;
    s_local_drag = finger;
    bool patched = s_lumip_describes_screen && fast_patch(s_state_owned, &moved);
    s_local_pass = s_local_drag = false;
    if (patched) {
        if (moved) lv_obj_update_layout(s_tracked_scr);
        trig_restate(screen_ctx(0));
        return;
    }
    if (!live) lv_async_call(local_rebuild, NULL);
}

static void local_put_num(const char *key, double v, bool held)
{
    char lit[LUMILANG_LOCAL_VAL];
    snprintf(lit, sizeof lit, "%.6g", v);
    local_put(key, (unsigned) strlen(key), lit, held);
}

/* ---------------------------------------------------------- `set` ------ */

/* One literal as JSON text; false for anything else. */
static bool literal_text(lumiv_t v, char *out, size_t cap)
{
    if (lumiv_is_num(v)) { snprintf(out, cap, "%.6g", lumiv_dbl(v)); return true; }
    if (lumiv_type(v) == LUMIN_TRUE || lumiv_type(v) == LUMIN_FALSE) {
        snprintf(out, cap, "%s", lumiv_is_true(v) ? "true" : "false");
        return true;
    }
    unsigned len = 0;
    const char *s = lumiv_is_str(v) ? lumiv_span(v, &len) : NULL;
    if (!s || len + 3 > cap || memchr(s, '"', len) || memchr(s, '\\', len)) return false;
    snprintf(out, cap, "\"%.*s\"", (int) len, s);
    return true;
}

/* The screen document read against its state, local keys first. */
static ctx_t screen_ctx(uint16_t fs)
{
    return (ctx_t) { .doc = s_doc_owned, .scopes = s_scopes_owned, .fs = fs, .names = s_names_owned,
                     .state = s_state_owned ? lumiv_of(s_state_owned, luminode_root(s_state_owned)) : lumiv_none() };
}

/* A `set` key of scope `fs` as the written-out document spells it, into `out`; false when it does not fit. @req UI-58 */
static bool set_key(uint16_t fs, const char *k, unsigned klen, char *out, size_t cap)
{
    return lumis_compose(s_scopes_owned, LUMIS_INDEX(fs), LUMIS_KEY, k, klen, out, cap) >= 0;
}

/* One `set` value as JSON text: a literal, or an `expr` read now, after the
 * keys before it in this `set` were written. False when it is neither. */
static bool set_text(lumiv_t v, uint16_t fs, char *out, size_t cap)
{
    if (!lumiv_is_expr_binding(v)) return literal_text(v, out, cap);
    ctx_t c = screen_ctx(fs);
    double d = 0.0;
    if (!expr_binding_eval(&c, v, 0, 0, &d, NULL) || !isfinite(d)) return false;
    snprintf(out, cap, "%.6g", d);
    return true;
}

/* The `set` a tap just wrote, for the `emit` beside it to report (on_tap()
 * runs after on_set(), both on the same event). */
static struct { lv_obj_t *obj; uint16_t set, fs; lv_event_code_t code; } s_set_done;

/* A tap's `set`: each key written locally, the screen redrawn. The object's
 * handle rides in the user_data; it is the screen document's. @req UI-57 */
static void on_set(lv_event_t *e)
{
    if (!s_doc_owned || drag_claimed_tap()) return;
    uintptr_t ud = (uintptr_t) lv_event_get_user_data(e);   /* the `set`, and its scope above it */
    uint16_t fs = (uint16_t) (ud >> 16);
    lumiv_t set = lumiv_at_scope(s_doc_owned, (uint16_t) ud, fs);
    char lit[LUMILANG_LOCAL_VAL], key[LUMIEXPR_NAME_LEN];
    LUMIV_FOREACH(v, set) {
        unsigned klen = 0;
        const char *k = luminode_key_span(v.d, v.h, &klen);
        if (k && set_key(fs, k, klen, key, sizeof key) && set_text(v, fs, lit, sizeof lit))
            local_put(key, (unsigned) strlen(key), lit, false);
        else LUMILOG(W, 64, "set: '%.*s' is not a number, a boolean, a short plain string or an expression that resolves",
                  (int) klen, k ? k : "");
    }
    s_set_done.obj = lv_event_get_target_obj(e);
    s_set_done.set = set.h;
    s_set_done.fs = fs;
    s_set_done.code = lv_event_get_code(e);
    local_repaint(false, false);
}

/* ---------------------------------------------------------- drag ------- */

/* One drag at a time: there is one pointer. */
typedef struct {
    lv_obj_t   *obj;
    uint16_t    node, fs;   /* the drag node and the component scope it was built in */
    uint8_t     n;
    int8_t      lock;       /* the one linear axis a 1-D drag reads, else -1 */
    bool        relative, claimed, live, dead;
    int32_t     slop;       /* px the finger travels before the press is the drag's */
    drag_axis_t axis[2];
    const char *key[2];
    char        keys[2][LUMIEXPR_NAME_LEN];   /* `key`, composed in `fs` when it has a prefix @req UI-58 */
    double      v[2], v0[2], theta[2];
    char        before[2][LUMILANG_LOCAL_VAL];   /* a local value the press replaced, "" none */
    double      a_prev, r_prev, x_prev, y_prev;
    int32_t     px0, py0, py_prev;   /* px: where the press began; the finger's last height */
    uint32_t    emitted_ms;
    double      emitted[2];
} drag_live_t;
static drag_live_t s_drag;
static bool s_drag_claimed;   /* this press became a drag: a child's click is not a tap */

/* The `dragging` interaction state (#887), LVGL's first user state: on the
 * drag node and everything in it while the finger moves it, so a thumb's own
 * `states.dragging` body styles it. Only this state reaches the children;
 * `pressed` stays the node's own (UI-54). @req UI-57 */
static void drag_state_tree(lv_obj_t *o, bool on)
{
    lv_obj_set_state(o, LUMILANG_STATE_DRAGGING, on);
    for (uint32_t k = 0; k < lv_obj_get_child_count(o); k++)
        drag_state_tree(lv_obj_get_child(o, (int32_t) k), on);
}

static void drag_state(bool on)
{
    if (s_drag.obj) drag_state_tree(s_drag.obj, on);
}

/* Whether the finger is in a polar drag's centre dead zone. */
static bool drag_in_centre(double r)
{
    return s_drag.axis[0].kind >= DRAG_ANGLE && r < s_drag.axis[0].min_radius;
}

/* Read by on_tap() and on_set(): a tap under a drag that claimed the press
 * is silent. The flag outlives the release by one timer pass, which is when
 * LVGL delivers that release's CLICKED. */
static bool drag_claimed_tap(void)
{
    return s_drag_claimed;
}

static void drag_unclaim(void *unused)
{
    (void) unused;
    s_drag_claimed = false;
}

static double num_or(lumiv_t v, double d)
{
    return lumiv_is_num(v) ? lumiv_dbl(v) : d;
}

/* One part; `w`, `h` the content box, for a relative linear part's `travel`. */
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

/* The ring every part reads, in the box's units (50 reaches the shorter
 * side's edge): `zone.ring` in lengths, else min_/max_radius, else the default.
 * @lumilang-cap drag_zones */
static void drag_ring(lumiv_t cfg, double unit, double *inner, double *outer)
{
    lumiv_t ring = lumiv_get(lumiv_get(cfg, LUMIK_ZONE), LUMIK_RING);
    lumiv_t in = lumiv_get(ring, LUMIK_INNER), out = lumiv_get(ring, LUMIK_OUTER);
    *outer = lumiv_ok(out) ? length_of(NULL, out, LUMIK_OUTER, "ring", 0) / unit : num_or(lumiv_get(cfg, LUMIK_MAX_RADIUS), 50.0);
    *inner = lumiv_ok(in) ? length_of(NULL, in, LUMIK_INNER, "ring", 0) / unit
           : num_or(lumiv_get(cfg, LUMIK_MIN_RADIUS), drag_dead_default(*outer, mm_to_px(3.0) / unit));
}

/* The node's drag parts, up to two, in s_drag, their lengths read against
 * `o`'s content box; false when it has none. */
static bool drag_config(lumiv_t node, lv_obj_t *o)
{
    static const struct { int key; unsigned char kind; } PARTS[] = {
        { LUMIK_X, DRAG_X }, { LUMIK_Y, DRAG_Y }, { LUMIK_ANGLE, DRAG_ANGLE }, { LUMIK_RADIUS, DRAG_RADIUS } };
    lumiv_t cfg = lumiv_get(node, LUMIK_DRAG);
    lumiv_t mode = lumiv_get(cfg, LUMIK_MODE);
    s_drag.relative = lumiv_is_str(mode) && lumiv_vocab(mode) == LUMIVV_RELATIVE;
    lv_area_t box;
    lv_obj_get_content_coords(o, &box);
    double w = LV_MAX(lv_area_get_width(&box), 1), h = LV_MAX(lv_area_get_height(&box), 1);
    double inner, outer;
    drag_ring(cfg, LV_MIN(w, h) / 100.0, &inner, &outer);
    s_drag.n = 0;
    for (size_t i = 0; i < sizeof PARTS / sizeof PARTS[0] && s_drag.n < 2; i++) {
        lumiv_t part = lumiv_get(cfg, PARTS[i].key);
        lumiv_t set = lumiv_get(part, LUMIK_SET);
        if (!lumiv_is_str(set)) continue;
        drag_axis_t *a = &s_drag.axis[s_drag.n];
        drag_axis_read(part, PARTS[i].kind, w, h, a);
        a->min_radius = inner;
        a->max_radius = outer;
        unsigned len = 0;
        const char *sp = lumiv_span(set, &len);
        s_drag.key[s_drag.n] = s_scopes_owned && set_key(set.s, sp, len, s_drag.keys[s_drag.n], sizeof s_drag.keys[0])
                             ? s_drag.keys[s_drag.n] : sp;
        s_drag.n++;
    }
    s_drag.lock = s_drag.n == 1 && s_drag.axis[0].kind <= DRAG_Y ? (int8_t) s_drag.axis[0].kind : -1;
    s_drag.slop = length_of(NULL, lumiv_get(cfg, LUMIK_SLOP), LUMIK_SLOP, "drag", mm_to_px(2.0));
    return s_drag.n > 0;
}

/* Whether this class draws motion: one that does not tracks nothing live. */
static bool drag_animates(void)
{
    return lumilang_motion_for(LUMILANG_MOTION_VALUE, lumilang_theme_cfg()->display, 0).ms > 0;
}

/* The pointer: in the node's content box, 0-100 each axis, and polar; in px; and the box's shorter side, centre height and `rho` from its centre. */
typedef struct { double x, y, r, ang, rho, diam, cy; int32_t px, py; } drag_pt_t;

static drag_pt_t drag_point(lv_obj_t *o)
{
    lv_point_t p = { 0, 0 };
    lv_indev_t *in = lv_indev_active();
    if (in) lv_indev_get_point(in, &p);
    lv_area_t a;
    lv_obj_get_content_coords(o, &a);
    int32_t w = lv_area_get_width(&a), h = lv_area_get_height(&a);
    drag_pt_t f = { .px = p.x, .py = p.y };
    f.x = w > 0 ? (double) (p.x - a.x1) * 100.0 / w : 50.0;
    f.y = h > 0 ? (double) (p.y - a.y1) * 100.0 / h : 50.0;
    drag_polar(f.x, f.y, &f.r, &f.ang);
    f.diam = LV_MIN(w, h);
    f.cy = a.y1 + h / 2.0;
    f.rho = drag_rho(p.x - (a.x1 + w / 2.0), p.y - f.cy, f.diam);
    return f;
}

/* One part's new value at this point. */
static double drag_value_at(int k, const drag_pt_t *f)
{
    const drag_axis_t *a = &s_drag.axis[k];
    double v = s_drag.v[k];
    switch (a->kind) {
    case DRAG_X:
        return s_drag.relative ? drag_relative(a, v, f->x - s_drag.x_prev) : drag_linear_value(a, f->x);
    case DRAG_Y:
        return s_drag.relative ? drag_relative(a, v, f->y - s_drag.y_prev) : drag_linear_value(a, f->y);
    case DRAG_RADIUS:
        return s_drag.relative ? drag_relative(a, v, f->r - s_drag.r_prev) : drag_radius_value(a, f->r);
    default:
        return drag_angle_step(a, s_drag.relative, s_drag.dead, f->r, v, &s_drag.theta[k], f->ang,
                               drag_blend(a, f->rho, drag_turn(s_drag.a_prev, f->ang), s_drag.py_prev - f->py, f->diam, f->cy,
                                          lv_display_get_vertical_resolution(NULL)));
    }
}

/* The node's `on.<which>` as a verb, or NULL: an emit, literal or short. */
static const char *drag_verb(lumiv_t node, int which)
{
    lumiv_t act = lumiv_get(lumiv_get(node, LUMIK_ON), which);
    if (lumiv_is_obj(act)) act = lumiv_get(act, LUMIK_EMIT);
    ctx_t c = screen_ctx(s_drag.fs);
    return lumiv_is_str(act) ? scoped_name(&c, act, LUMIS_VERB) : NULL;
}

/* One value report per part, `from` its key. @req UI-57 @req PLG-92 */
static void drag_report(const char *verb, const char *key, double v)
{
    if (verb) lumiev_report(verb, key, &v);
}

/* An `emit` beside a `set` reports each number it wrote, `from` its key, as
 * `on.drag_end` does; false when this event wrote none. @req UI-57 */
static bool set_report(lv_obj_t *obj, lv_event_code_t code, const char *verb)
{
    if (!s_doc_owned || s_set_done.obj != obj || s_set_done.code != code) return false;
    s_set_done.obj = NULL;
    bool any = false;
    LUMIV_FOREACH(v, lumiv_at_scope(s_doc_owned, s_set_done.set, s_set_done.fs)) {
        unsigned klen = 0;
        const char *k = luminode_key_span(v.d, v.h, &klen);
        char key[LUMIEXPR_NAME_LEN];
        lumiv_t now = k && set_key(s_set_done.fs, k, klen, key, sizeof key) ? local_get(key, (unsigned) strlen(key)) : lumiv_none();
        if (!lumiv_is_num(now)) continue;
        drag_report(verb, key, lumiv_dbl(now));
        any = true;
    }
    return any;
}

static void drag_write(bool held)
{
    for (int k = 0; k < s_drag.n; k++) local_put_num(s_drag.key[k], s_drag.v[k], held);
    local_repaint(held, true);
}

/* Where the next sample's travel counts from; the angle only outside the dead zone. */
static void drag_anchor(const drag_pt_t *f)
{
    s_drag.dead = drag_in_centre(f->r);
    if (!s_drag.dead) s_drag.a_prev = f->ang;
    s_drag.x_prev = f->x;
    s_drag.y_prev = f->y;
    s_drag.py_prev = f->py;
    s_drag.r_prev = f->r;
}

/* A move: every part follows the finger; `on.drag` at most every 250 ms. */
static void drag_track(void)
{
    drag_pt_t f = drag_point(s_drag.obj);
    for (int k = 0; k < s_drag.n; k++) s_drag.v[k] = drag_value_at(k, &f);
    drag_anchor(&f);
    if (!s_drag.live) return;
    drag_write(true);
    uint32_t now = lv_tick_get();
    if (now - s_drag.emitted_ms < 250) return;
    lumiv_t node = lumiv_at_scope(s_doc_owned, s_drag.node, s_drag.fs);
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
static void drag_part_start(int k, const ctx_t *c, double r, double ang)
{
    const drag_axis_t *a = &s_drag.axis[k];
    unsigned len = (unsigned) strlen(s_drag.key[k]);
    local_t *l = local_find(s_drag.key[k], len);
    snprintf(s_drag.before[k], sizeof s_drag.before[k], "%s", l ? l->val : "");
    bool found = false;
    double v = ctx_or_binding_lookup(c, s_drag.key[k], len, &found);
    s_drag.v[k] = s_drag.v0[k] = s_drag.emitted[k] = drag_keep(a, found ? v : a->min);
    s_drag.theta[k] = s_drag.relative ? 0.0 : drag_theta_at(a, ang);
    if (a->kind == DRAG_ANGLE && r < a->min_radius)   /* the dead zone: start from the value */
        s_drag.theta[k] = drag_to_frac(a, s_drag.v[k]) * drag_sweep(a);
    local_put_num(s_drag.key[k], s_drag.v[k], true);
}

/* A new press ends a release sweep still running: its targets land first. */
static void drag_settle(void)
{
    if (!lv_anim_get(&s_drag_anim_var, drag_ease_cb)) return;
    lv_anim_delete(&s_drag_anim_var, drag_ease_cb);
    for (int k = 0; k < s_drag.n; k++)
        local_put_num(s_drag.key[k], drag_keep(&s_drag.axis[k], s_drag.theta[k]), false);
}

/* Taken away - a scroll, a system gesture, a rebuild: the value goes back.
 * Unreported: a deletion, or a press that never became a drag. */
static void drag_cancel(bool report)
{
    lumiv_t node = lumiv_at_scope(s_doc_owned, s_drag.node, s_drag.fs);
    const char *verb = report ? drag_verb(node, LUMIK_DRAG_CANCEL) : NULL;
    for (int k = 0; k < s_drag.n; k++) {
        unsigned len = (unsigned) strlen(s_drag.key[k]);
        local_t *l = local_find(s_drag.key[k], len);
        if (s_drag.before[k][0]) local_put(s_drag.key[k], len, s_drag.before[k], false);
        else if (l) local_drop(l);
        drag_report(verb, s_drag.key[k], s_drag.v0[k]);
    }
    if (report) drag_state(false);
    s_drag.obj = NULL;
    lv_async_call(drag_unclaim, NULL);
    if (report) local_repaint(false, true);
}

/* The press becomes the drag's, unless the finger is in a polar drag's dead
 * zone: relative, travel counts from here; absolute, the value goes to the finger. */
static void drag_claim(void)
{
    drag_pt_t f = drag_point(s_drag.obj);
    if (drag_in_centre(f.r)) return;
    s_drag.claimed = s_drag_claimed = true;
    drag_state(true);
    if (s_drag.relative) drag_anchor(&f);
    else drag_track();
}

static void drag_press(lv_obj_t *o, uint16_t node, uint16_t fs)
{
    drag_settle();
    s_drag_claimed = false;
    s_drag.fs = fs;
    if (!s_doc_owned || !drag_config(lumiv_at_scope(s_doc_owned, node, fs), o)) return;
    s_drag.obj = o;
    s_drag.node = node;
    s_drag.claimed = false;
    s_drag.live = drag_animates() && s_lumip_describes_screen;
    s_drag.emitted_ms = 0;
    ctx_t c = screen_ctx(0);   /* the keys are composed already */
    drag_pt_t f = drag_point(o);
    s_drag.px0 = f.px;
    s_drag.py0 = f.py;
    for (int k = 0; k < s_drag.n; k++) drag_part_start(k, &c, f.r, f.ang);
    drag_anchor(&f);
    if (s_drag.slop <= 0) drag_claim();
}

/* Below the slop the press is a tap and moves nothing; past it the press is
 * the drag's, or - a 1-D slider moved across its axis - the scroll's. */
static void drag_move(void)
{
    if (s_drag.claimed) {
        drag_track();
        return;
    }
    drag_pt_t f = drag_point(s_drag.obj);
    int verdict = drag_slop(f.px - s_drag.px0, f.py - s_drag.py0, s_drag.slop, s_drag.lock);
    if (verdict == DRAG_YIELD) drag_cancel(false);
    else if (verdict == DRAG_TAKE) drag_claim();
}

/* An eased release: the value sweeps from where the finger left it to the
 * step, the short way round a wrapping part. */
static void drag_ease_cb(void *var, int32_t p)
{
    (void) var;
    for (int k = 0; k < s_drag.n; k++) {
        const drag_axis_t *a = &s_drag.axis[k];
        double v = s_drag.v0[k] + (s_drag.theta[k] - s_drag.v0[k]) * p / 1024.0;
        local_put_num(s_drag.key[k], drag_keep(a, v), false);
    }
    local_repaint(true, true);
}

static void drag_release(void)
{
    if (!s_drag.claimed) {
        if (s_drag.relative || s_drag.axis[0].kind > DRAG_Y) {   /* a tap on a knob moves nothing */
            drag_cancel(false);
            return;
        }
        s_drag.claimed = s_drag_claimed = true;   /* a tap on a slider: the value goes there */
        s_drag.emitted_ms = lv_tick_get();        /* reported once, by on.drag_end */
        drag_track();
    }
    lumiv_t node = lumiv_at_scope(s_doc_owned, s_drag.node, s_drag.fs);
    const char *verb = drag_verb(node, LUMIK_DRAG_END);
    lumilang_motion_t m = { 0, LUMILANG_CURVE_STEP };
    lumiv_t part0 = lumiv_get(lumiv_get(node, LUMIK_DRAG), s_drag.axis[0].kind == DRAG_X ? LUMIK_X
                  : s_drag.axis[0].kind == DRAG_Y ? LUMIK_Y : s_drag.axis[0].kind == DRAG_ANGLE ? LUMIK_ANGLE : LUMIK_RADIUS);
    lumiv_t ease = lumiv_get(part0, LUMIK_EASE);
    if (lumiv_is_obj(ease)) {
        char name[16];
        lumilang_curve_t curve = LUMILANG_ROLE_VALUE_CURVE;
        lumilang_curve_from(lumiv_text(lumiv_get(ease, LUMIK_TIMING_FUNCTION), name, sizeof name), &curve);
        int32_t ms = lumiv_int(lumiv_get(ease, LUMIK_DURATION), LUMILANG_ROLE_VALUE_MS);
        m = lumilang_motion_eased(lumilang_theme_cfg()->display, curve, ms > 0 ? (uint32_t) ms : 0);
    }
    for (int k = 0; k < s_drag.n; k++) {
        const drag_axis_t *a = &s_drag.axis[k];
        double to = drag_snap(a, s_drag.v[k]);
        /* The sweep's ends ride in v0 (from) and theta (to): the press is over. */
        s_drag.v0[k] = s_drag.v[k];
        s_drag.theta[k] = drag_ease_target(a, s_drag.v[k], to);
        s_drag.v[k] = to;
        drag_report(verb, s_drag.key[k], to);
    }
    drag_state(false);
    s_drag.obj = NULL;
    lv_anim_delete(&s_drag_anim_var, drag_ease_cb);
    lv_async_call(drag_unclaim, NULL);
    if (m.ms && s_drag.live) {
        anim_run(&s_drag_anim_var, drag_ease_cb, 0, 1024, m, 0);
        return;
    }
    drag_write(false);
}

/* ------------------------------------------------------- grab areas ---- */

/* Never called: its user_data carries a stated `zone.pad` + 1, px. */
static void zone_pad_mark(lv_event_t *e)
{
    (void) e;
}

/* A tap or drag node's stated grab area; the default costs nothing until a
 * press asks zone_pad(). @req UI-64 */
static void apply_zone(ctx_t *c, lv_obj_t *o, lumiv_t zone)
{
    lumiv_t grow = lumiv_get(zone, LUMIK_PAD);
    if (!lumiv_ok(grow)) return;
    intptr_t px = length_of(c, grow, LUMIK_PAD, "zone", 0);
    lv_obj_add_event_cb(o, zone_pad_mark, LV_EVENT_DELETE, (void *) (px + 1));
}

/* One callback per drag node, its document handle the user_data: the
 * configuration is read from the held document at event time. A child's
 * press bubbles here (apply_drag() marks the subtree). @req UI-57 */
static void drag_cb(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    lv_obj_t *o = lv_event_get_current_target_obj(e);
    if (code == LV_EVENT_PRESSED) {
        drag_press(o, (uint16_t) (uintptr_t) lv_event_get_user_data(e), (uint16_t) ((uintptr_t) lv_event_get_user_data(e) >> 16));
        return;
    }
    if (s_drag.obj != o) return;
    /* A scroll took the stroke: LVGL goes on sending PRESSING, not PRESS_LOST. */
    bool scrolled = lv_indev_active() && lv_indev_get_scroll_obj(lv_indev_active());
    if (scrolled && (code == LV_EVENT_PRESSING || code == LV_EVENT_RELEASED)) code = LV_EVENT_PRESS_LOST;
    if (code == LV_EVENT_PRESSING) drag_move();
    else if (code == LV_EVENT_RELEASED) drag_release();
    else if (code == LV_EVENT_PRESS_LOST) drag_cancel(s_drag.claimed);
    else if (code == LV_EVENT_DELETE) drag_cancel(false);
}

/* `drag` on a box, row or col: the node takes the finger, keeps it when the
 * finger leaves (PRESS_LOCK), claims the side and bottom gesture strips over
 * its rectangle and stops a parent scrolling along its axes. Refused where
 * the patch pass cannot follow it or the handle is another document's: an
 * `each` item, a layer, a sheet. Returns the enclosing drag flag for the
 * caller to restore after the children. @req UI-57 */
static bool apply_drag(ctx_t *c, lv_obj_t *o, lumiv_t node)
{
    bool outer = c->in_drag;
    if (outer) lv_obj_add_flag(o, LV_OBJ_FLAG_EVENT_BUBBLE | LV_OBJ_FLAG_PRESS_LOCK);
    lumiv_t cfg = P(c, node, LUMIK_DRAG);
    if (!lumiv_ok(cfg)) return outer;
    if (!c->record || lumiv_ok(c->scope) || c->template_mode || outer) {
        LUMILOG(W, 65, "'drag' in a list item, a layer, a sheet or another drag: not a drag");
        c->rep->ignored_props++;
        return outer;
    }
    lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_PRESS_LOCK | LV_OBJ_FLAG_USER_1);
    apply_zone(c, o, lumiv_get(cfg, LUMIK_ZONE));
    bool xs = lumiv_ok(lumiv_get(cfg, LUMIK_X)), ys = lumiv_ok(lumiv_get(cfg, LUMIK_Y));
    bool polar = !xs && !ys;
    if (xs || polar) lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLL_CHAIN_HOR);
    if (ys || polar) lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLL_CHAIN_VER);
    lv_obj_add_event_cb(o, drag_cb, LV_EVENT_ALL, (void *) (uintptr_t) (node.h | (uint32_t) node.s << 16));
    c->rep->excluded++;
    c->in_drag = true;
    return outer;
}

bool lumilang_node_is_drag(lv_obj_t *obj)
{
    return event_dsc_of(obj, drag_cb) != NULL;
}

/* Test-only (test_lumilang_templates): the keys a press on drag node `o` writes
 * and its `drag_end` verb, "key key verb"; -1 when `o` is no drag. */
int lumilang_drag_debug(lv_obj_t *o, char *out, size_t cap)
{
    lv_event_dsc_t *d = event_dsc_of(o, drag_cb);
    if (!d || !s_doc_owned) return -1;
    uintptr_t ud = (uintptr_t) lv_event_dsc_get_user_data(d);
    s_drag.fs = (uint16_t) (ud >> 16);
    lumiv_t node = lumiv_at_scope(s_doc_owned, (uint16_t) ud, s_drag.fs);
    if (!drag_config(node, o)) return -1;
    const char *verb = drag_verb(node, LUMIK_DRAG_END);
    return snprintf(out, cap, "%s %s %s", s_drag.key[0], s_drag.n > 1 ? s_drag.key[1] : "-", verb ? verb : "-");
}

/* A label bound to a key the finger is dragging reads the value a release
 * would report, snapped, while the positions bound to it move smoothly. @req UI-57 */
static bool drag_readout(const ctx_t *c, lumiv_t binding, double v, char *buf, size_t cap)
{
    unsigned len = 0;
    char full[LUMIEXPR_NAME_LEN];
    const char *k = state_binding(binding) ? lumiv_span(lumiv_get(binding, LUMIK__), &len) : NULL;
    if (k && c->scopes && lumis_compose(c->scopes, lumiv_scope(binding), LUMIS_KEY, k, len, full, sizeof full) >= 0) {
        k = full;
        len = (unsigned) strlen(full);
    }
    for (int i = 0; k && s_drag.obj && i < s_drag.n; i++) {
        const drag_axis_t *a = &s_drag.axis[i];
        if (!(a->step > 0.0) || strlen(s_drag.key[i]) != len || memcmp(s_drag.key[i], k, len)) continue;
        snprintf(buf, cap, "%.6g", drag_snap(a, v));
        return true;
    }
    return false;
}

/* A node that answers a press: a tap, a hold, a `set` or a drag. */
static bool zone_target(lv_obj_t *o)
{
    return event_dsc_of(o, on_tap) || event_dsc_of(o, on_hold) || event_dsc_of(o, on_set) || event_dsc_of(o, drag_cb);
}

static zone_box_t zone_box(const lv_area_t *a)
{
    return (zone_box_t) { a->x1, a->y1, a->x2, a->y2 };
}

/* A target's pad in px: the stated one, else enough to grow its shorter side to 7 mm. */
static int32_t zone_pad(lv_obj_t *o)
{
    lv_event_dsc_t *mark = event_dsc_of(o, zone_pad_mark);
    if (mark) return (int32_t) ((intptr_t) lv_event_dsc_get_user_data(mark) - 1);
    return (int32_t) drag_pad_auto(lv_obj_get_width(o), lv_obj_get_height(o), mm_to_px(7.0));
}

/* The pad zone_walk() grows a press target by; not zone.ring, which reshapes a drag's value. @req UI-65 */
bool lumilang_node_grab_area(lv_obj_t *obj, int32_t *pad)
{
    if (!zone_target(obj)) return false;
    *pad = zone_pad(obj);
    return true;
}

/* The visible target under `o` whose grab area holds p, nearest centre first. */
static void zone_walk(lv_obj_t *o, lv_point_t p, lv_obj_t **best, int64_t *d2)
{
    if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN)) return;
    lv_area_t a;
    lv_obj_get_coords(o, &a);
    if (zone_target(o) && zone_holds(zone_box(&a), zone_pad(o), p.x, p.y) && lv_obj_is_visible(o)) {
        int64_t d = zone_d2(zone_box(&a), p.x, p.y);
        if (d < *d2) {
            *d2 = d;
            *best = o;
        }
    }
    for (uint32_t k = 0; k < lv_obj_get_child_count(o); k++) zone_walk(lv_obj_get_child(o, (int32_t) k), p, best, d2);
}

/* The move that puts a press on the target it meant: none for a press on a
 * target's drawn box; else into the nearest-centre target whose grab area holds
 * it, searched in the top-level node LVGL found (a sheet keeps its own), or the screen. */
static lv_point_t zone_shift(lv_point_t p)
{
    lv_obj_t *found = lv_indev_search_obj(lv_layer_top(), &p);
    if (!found) found = lv_indev_search_obj(lv_screen_active(), &p);
    lv_point_t none = { 0, 0 };
    lv_area_t a;
    if (found) lv_obj_get_coords(found, &a);
    if (found && zone_target(found) && zone_holds(zone_box(&a), 0, p.x, p.y)) return none;
    lv_obj_t *root = found ? found : lv_screen_active();
    while (root && lv_obj_get_parent(root) && lv_obj_get_parent(lv_obj_get_parent(root))) root = lv_obj_get_parent(root);
    lv_obj_t *best = NULL;
    int64_t d2 = INT64_MAX;
    if (root) zone_walk(root, p, &best, &d2);
    if (!best) return none;
    lv_point_t q = p;
    lv_obj_get_coords(best, &a);
    zone_clamp(zone_box(&a), &q.x, &q.y);
    return (lv_point_t) { q.x - p.x, q.y - p.y };
}

/* The port's own read, then this press's shift, held from press to release
 * so the finger's travel is untouched. @req UI-64 */
static lv_indev_read_cb_t s_zone_inner;
static lv_point_t s_zone_move;
static bool s_zone_down;

static void zone_read(lv_indev_t *in, lv_indev_data_t *d)
{
    s_zone_inner(in, d);
    bool down = d->state == LV_INDEV_STATE_PRESSED;
    if (down && !s_zone_down) s_zone_move = zone_shift(d->point);
    if (down || s_zone_down) {
        d->point.x += s_zone_move.x;
        d->point.y += s_zone_move.y;
    }
    s_zone_down = down;
}

/* Wraps the first pointer's read once, outermost of whatever wrapped it before. */
static void zone_install(void)
{
    lv_indev_t *in = NULL;
    while ((in = lv_indev_get_next(in)) && lv_indev_get_type(in) != LV_INDEV_TYPE_POINTER) {}
    if (!in || s_zone_inner || !lv_indev_get_read_cb(in)) return;
    s_zone_inner = lv_indev_get_read_cb(in);
    lv_indev_set_read_cb(in, zone_read);
}
