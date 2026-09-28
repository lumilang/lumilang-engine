#pragma once
/* A node's `animate`, and the fade-through of picked content. A part of lumilang.c. @req UI-66
 * Each frame is computed from the tick a play started, kept across a rebuild of
 * the same document - so one timer over a table, not an lv_anim, which cannot
 * start part-way. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

#define LUMILANG_TRIG_SLOTS 16   /* motion.json animate.slots; lumilang/test_lumilang.py holds them equal */
#define TRIG_SPAN 1024
#define TRIG_ENTRIES 4        /* the schema's animate maxItems */
#define TRIG_PICK TRIG_ENTRIES   /* the entry index a node's picked content takes */
#define TRIG_SWAP_DIP 26      /* an image dips to 90% of its scale at a swap's midpoint, of 256 */
/* motion.json animate.rotations. A turning layer costs a 24 px glyph 5.08% of a
 * 160 MHz core and 8,216 B of pool (benchmarks/icon-spin-rotation.yml); an
 * image turns by its own rotation, no layer, and does not count. */
#define TRIG_ROTATIONS 3

enum { TR_WHILE, TR_TAP, TR_HOLD, TR_CHANGE, TR_SWAP };
enum { RP_ONCE, RP_ONCE_BACK, RP_ALTERNATE, RP_LOOP };
enum { DIR_ANY, DIR_UP, DIR_DOWN };
enum { TM_IDLE, TM_PLAY, TM_BACK, TM_WAIT };   /* WAIT: a turn held by the cap */
enum { MEM_SEEN = 1, MEM_HAS_LAST = 2, MEM_LOGGED = 4 };
enum { TP_MOVING, TP_HELD, TP_DONE };

/* What survives a rebuild, per node instance and entry. */
typedef struct {
    uint32_t key;
    uint32_t t0;          /* PLAY: when it started; BACK: when the ease back started */
    double last;          /* on.change: the value last seen; a pick: the branch it points at */
    int16_t back_p;       /* BACK: where the play was, of TRIG_SPAN, clamped */
    uint8_t phase, flags;
    uint8_t from_branch;  /* a pick's swap: the branch that was on glass when it started */
} trig_mem_t;

/* One built entry, freed with the widgets. */
typedef struct {
    lv_obj_t *obj;
    uint16_t mem;         /* its s_trig_mem entry: stable while slots live (trig_begin compacts) */
    lumiv_t entry;           /* for re-reading the trigger after a patch */
    repeat_scope_t rs;
    uint16_t fs, ms;
    lv_style_prop_t prop;
    /* `base` is the node's own look, read at its first frame: a build batches
     * its styles, and a read inside the batch answers LVGL's default. */
    lv_style_value_t from, to, base, drawn;
    uint8_t trigger, repeat, dir, curve, align;
    bool colour, from_given, have_base, have_drawn, swapped, both;
    bool image_turn;      /* an image turns by lv_image's own rotation: no layer */
    const void *swap_pic; /* a swap lands this built-in, or ... */
    char *swap_text;      /* ... this text, owned: the state it came from is freed on the next patch */
} trig_slot_t;

static trig_slot_t *s_trig;   /* read by index: a slot moves as the table grows */
static uint8_t s_n_trig, s_cap_trig;
static trig_mem_t *s_trig_mem;
static uint16_t s_n_trig_mem, s_cap_trig_mem;
static lv_timer_t *s_trig_timer;
static lv_display_t *s_trig_disp;
static uint64_t s_trig_doc;
static bool s_trig_known;   /* s_trig_doc names the document the memory is for */
static bool s_trig_fresh;   /* the document's first build: nothing changed yet */
static bool s_trig_building;

/* lumilang_image.inc's: the built-in `v` names, not logged; whether `src` is a built-in; a link. */
static const lv_image_dsc_t *image_builtin_find(lumiv_t v);
static bool image_is_builtin(const void *src);
static bool image_is_link(const char *s, unsigned len);
static void trig_tick_cb(lv_timer_t *t);
static void trig_frame_cb(lv_event_t *e);

static uint32_t trig_key(const ctx_t *c, lumiv_t node, unsigned entry)
{
    uint32_t h = 2166136261u;
    uint32_t parts[4] = { node.h, node.s, c->in_repeat ? (uint32_t) c->repeat_i : 0xFFFFu,
                          (uint32_t) c->scope_idx };
    for (int i = 0; i < 4; i++) h = (h ^ parts[i]) * 16777619u;
    return (h & ~7u) | entry;
}

static trig_mem_t *trig_mem(uint32_t key, bool make)
{
    for (uint16_t i = 0; i < s_n_trig_mem; i++)
        if (s_trig_mem[i].key == key) return &s_trig_mem[i];
    if (!make) return NULL;
    if (s_n_trig_mem == s_cap_trig_mem) {
        uint16_t cap = s_cap_trig_mem ? (uint16_t) (s_cap_trig_mem * 2u) : 8u;
        trig_mem_t *grown = realloc(s_trig_mem, cap * sizeof *s_trig_mem);
        if (!grown) return NULL;
        s_trig_mem = grown;
        s_cap_trig_mem = cap;
    }
    s_trig_mem[s_n_trig_mem] = (trig_mem_t) { .key = key };
    return &s_trig_mem[s_n_trig_mem++];
}

static trig_mem_t *slot_mem(const trig_slot_t *s) { return &s_trig_mem[s->mem]; }

/* Where along from -> to a curve is `t` ms into a pass of `ms`, through LVGL's own paths. */
static int32_t trig_curve(uint8_t curve, uint32_t t, uint32_t ms)
{
    if (!ms || t >= ms) return TRIG_SPAN;
    lv_anim_t a;
    lv_anim_init(&a);
    a.start_value = 0;
    a.end_value = TRIG_SPAN;
    a.duration = (int32_t) ms;
    a.act_time = (int32_t) t;
    return anim_path_of((lumilang_curve_t) curve)(&a);
}

/* Where a play is `e` ms in, and whether it still moves, holds or is over.
 * An overshoot carries it past either end. */
static int32_t trig_play_p(const trig_slot_t *s, uint32_t e, int *how)
{
    uint32_t ms = s->ms;
    bool once = s->repeat == RP_ONCE, back = s->repeat == RP_ONCE_BACK;
    *how = TP_MOVING;
    if ((once || back) && e >= (back ? 2 * ms : ms)) {
        *how = s->trigger == TR_WHILE ? TP_HELD : TP_DONE;
        return back ? 0 : TRIG_SPAN;
    }
    uint32_t k = e / ms, r = e % ms;
    int32_t p = trig_curve(s->curve, r, ms);
    return (s->repeat == RP_LOOP || !(k & 1)) ? p : TRIG_SPAN - p;
}

static bool trig_is_opa(lv_style_prop_t p)
{
    return p == LV_STYLE_BG_OPA || p == LV_STYLE_OPA || p == LV_STYLE_TEXT_OPA || p == LV_STYLE_IMAGE_OPA;
}

static lv_style_value_t trig_mix(const trig_slot_t *s, lv_style_value_t a, lv_style_value_t b, int32_t p)
{
    lv_style_value_t v;
    if (s->colour) {
        int32_t m = p * 255 / TRIG_SPAN;
        v.color = lv_color_mix(b.color, a.color, (uint8_t) (m < 0 ? 0 : m > 255 ? 255 : m));
        return v;
    }
    v.num = a.num + (int32_t) (((int64_t) b.num - a.num) * p / TRIG_SPAN);
    if (trig_is_opa(s->prop)) v.num = v.num < 0 ? 0 : v.num > 255 ? 255 : v.num;
    else if (s->prop != LV_STYLE_TRANSFORM_ROTATION && v.num < 0) v.num = 0;
    return v;
}

/* The state role: a `while` eases back over it, and a swap takes it. */
static lumilang_motion_t trig_state_motion(void)
{
    return lumilang_motion_for(LUMILANG_MOTION_STATE, lumilang_theme_cfg()->display, 0);
}

static bool trig_same(const trig_slot_t *s, lv_style_value_t a, lv_style_value_t b)
{
    return s->colour ? lv_color_eq(a.color, b.color) : a.num == b.num;
}

static void trig_set(trig_slot_t *s, lv_style_value_t v)
{
    if (s->image_turn) {
        lv_image_set_rotation(s->obj, v.num);
        return;
    }
    lv_obj_set_local_style_prop(s->obj, s->prop, v, LV_PART_MAIN);
    if (s->both) lv_obj_set_local_style_prop(s->obj, LV_STYLE_TRANSFORM_SCALE_Y, v, LV_PART_MAIN);
}

/* A swap's content lands on its one object: owned text, or a built-in picture. */
static void trig_land(trig_slot_t *s)
{
    if (s->swapped) return;
    s->swapped = true;
    if (s->swap_pic) lv_image_set_src(s->obj, s->swap_pic);
    else if (s->swap_text) lv_label_set_text(s->obj, s->swap_text);
}

/* A swap `e` ms in: out to nothing by the midpoint, the content lands, back in by the end. */
static int trig_swap_frame(trig_slot_t *s, uint32_t e, lv_style_value_t *v)
{
    uint32_t half = s->ms / 2;
    bool image = s->swap_pic != NULL;
    if (e >= s->ms) {
        trig_land(s);
        if (image) lv_image_set_scale(s->obj, LV_SCALE_NONE);
        return TP_DONE;
    }
    int32_t p = e < half ? TRIG_SPAN - trig_curve(s->curve, e, half) : trig_curve(s->curve, e - half, half);
    if (e >= half) trig_land(s);
    v->num = s->base.num * p / TRIG_SPAN;
    if (image) lv_image_set_scale(s->obj, (uint32_t) (LV_SCALE_NONE - TRIG_SWAP_DIP + TRIG_SWAP_DIP * p / TRIG_SPAN));
    return TP_MOVING;
}

/* The node's own look, at its first frame; a transform turns about its centre. */
static void trig_base(trig_slot_t *s)
{
    s->base = lv_obj_get_style_prop(s->obj, LV_PART_MAIN, s->prop);
    if (s->image_turn) {
        /* LVGL rotates no fitted image: a turning one draws at its own size, centred, until it stops. */
        s->align = (uint8_t) lv_image_get_inner_align(s->obj);
        lv_image_set_inner_align(s->obj, LV_IMAGE_ALIGN_CENTER);
        s->base.num = lv_image_get_rotation(s->obj);
    }
    if (!s->from_given) s->from = s->base;
    if (!s->image_turn && (s->prop == LV_STYLE_TRANSFORM_ROTATION || s->prop == LV_STYLE_TRANSFORM_SCALE_X)) {
        lv_obj_set_style_transform_pivot_x(s->obj, lv_pct(50), LV_PART_MAIN);
        lv_obj_set_style_transform_pivot_y(s->obj, lv_pct(50), LV_PART_MAIN);
    }
    s->have_base = true;
}

/* Settled: the node's own look back, and an image its fit. */
static void trig_settle(trig_slot_t *s, trig_mem_t *m)
{
    m->phase = TM_IDLE;
    /* Put back, not removed: a class's paint is itself a local style. */
    if (s->have_drawn) trig_set(s, s->base);
    s->have_drawn = false;
    if (s->swap_pic) lv_image_set_scale(s->obj, LV_SCALE_NONE);
    if (s->image_turn && s->have_base) {
        lv_image_set_inner_align(s->obj, (lv_image_align_t) s->align);
        s->have_base = false;
    }
}

/* The entry's frame at `now`, set only when it differs from the last one set:
 * a set invalidates, and an invalidated screen is redrawn. */
static int trig_apply(trig_slot_t *s, trig_mem_t *m, uint32_t now)
{
    if (!s->have_base) trig_base(s);
    int how = TP_DONE;
    lv_style_value_t v = s->base;
    if (m->phase == TM_PLAY && s->trigger == TR_SWAP) {
        how = trig_swap_frame(s, now - m->t0, &v);
    } else if (m->phase == TM_PLAY) {
        v = trig_mix(s, s->from, s->to, trig_play_p(s, now - m->t0, &how));
    } else if (m->phase == TM_BACK) {
        lumilang_motion_t bm = trig_state_motion();
        uint32_t e = now - m->t0;
        how = e >= bm.ms ? TP_DONE : TP_MOVING;
        v = trig_mix(s, trig_mix(s, s->from, s->to, m->back_p), s->base,
                     trig_curve((uint8_t) bm.curve, e, bm.ms));
    }
    if (how == TP_DONE) {
        trig_settle(s, m);
        return TP_DONE;
    }
    if (!s->have_drawn || !trig_same(s, v, s->drawn)) {
        trig_set(s, v);
        s->drawn = v;
        s->have_drawn = true;
    }
    return how;
}

static bool trig_turns_layer(const trig_slot_t *s)
{
    return s->prop == LV_STYLE_TRANSFORM_ROTATION && !s->image_turn;
}

/* Turning layers in flight other than `s`'s. */
static int trig_turning(const trig_slot_t *s)
{
    int n = 0;
    for (uint8_t i = 0; i < s_n_trig; i++) {
        uint8_t ph = slot_mem(&s_trig[i])->phase;
        n += s_trig + i != s && trig_turns_layer(&s_trig[i]) && (ph == TM_PLAY || ph == TM_BACK);
    }
    return n;
}

static void trig_run(void)
{
    lv_display_t *d = lv_display_get_default();
    if (d && d != s_trig_disp) {
        lv_display_add_event_cb(d, trig_frame_cb, LV_EVENT_REFR_START, NULL);
        s_trig_disp = d;
    }
    if (!s_trig_timer) s_trig_timer = lv_timer_create(trig_tick_cb, LV_DEF_REFR_PERIOD, NULL);
    else lv_timer_resume(s_trig_timer);
}

/* A play starting now. Outside a build it is drawn now, so a finger sees its
 * first frame; inside one the first frame draws it, once the styles are on.
 * Past TRIG_ROTATIONS turning layers a turn waits, and starts when one stops. */
static void trig_start(trig_slot_t *s, trig_mem_t *m, uint32_t now)
{
    if (trig_turns_layer(s) && trig_turning(s) >= TRIG_ROTATIONS) {
        if (!(m->flags & MEM_LOGGED))
            LUMILOG(W, 99, "more than %d turning at once: this one waits, drawn still", TRIG_ROTATIONS);
        m->flags |= MEM_LOGGED;
        m->phase = TM_WAIT;
        return;
    }
    m->flags &= (uint8_t) ~MEM_LOGGED;
    m->phase = TM_PLAY;
    m->t0 = now;
    if (!s_trig_building) trig_apply(s, m, now);
    trig_run();
}

/* Every entry at `now`; whether any still moves. A turn that stops lets a waiting one start. */
static bool trig_draw(uint32_t now)
{
    bool moving = false, freed = false;
    for (uint8_t i = 0; i < s_n_trig; i++) {
        trig_mem_t *m = slot_mem(&s_trig[i]);
        if (m->phase != TM_PLAY && m->phase != TM_BACK) continue;
        int how = trig_apply(&s_trig[i], m, now);
        moving |= how == TP_MOVING;
        freed |= how == TP_DONE && trig_turns_layer(&s_trig[i]);
    }
    for (uint8_t i = 0; freed && i < s_n_trig; i++) {
        trig_mem_t *m = slot_mem(&s_trig[i]);
        if (m->phase == TM_WAIT) trig_start(&s_trig[i], m, now);
        moving |= m->phase == TM_PLAY;
    }
    return moving;
}

/* The heartbeat: LVGL stops refreshing a screen nothing invalidated. */
static void trig_tick_cb(lv_timer_t *t)
{
    if (!trig_draw(lv_tick_get())) lv_timer_pause(t);
}

/* And every frame drawn is the frame at the tick it is drawn at. */
static void trig_frame_cb(lv_event_t *e)
{
    (void) e;
    if (s_n_trig && !s_trig_building) trig_draw(lv_tick_get());
}

static void on_trig_press(lv_event_t *e)
{
    uintptr_t i = (uintptr_t) lv_event_get_user_data(e);
    if (i >= s_n_trig) return;
    trig_slot_t *s = &s_trig[i];
    trig_mem_t *m = slot_mem(s);
    /* A trigger during playback does not restart it: no jump back to `from`. */
    if (m->phase != TM_PLAY) trig_start(s, m, lv_tick_get());
}

/* The value an on.change binds, as a number: a string by a hash, so `any` sees it change. */
static bool trig_read(const ctx_t *c, lumiv_t binding, double *out)
{
    unsigned len = 0;
    lumiv_t v = bound(c, binding);
    if (lumiv_is_num(v)) *out = lumiv_dbl(v);
    else if (lumiv_is_str(v)) *out = (double) fingerprint(lumiv_span(v, &len), len);
    else return false;
    return true;
}

/* A `while` read against `c`: a play starts, eases back from where it is, or stays. */
static void trig_eval_while(trig_slot_t *s, trig_mem_t *m, const ctx_t *c, uint32_t now)
{
    lumiv_t w = lumiv_get(s->entry, LUMIK_WHILE);
    bool on = lumiv_is_true(w) || truthy(c, w);
    if (on && m->phase != TM_PLAY) {
        trig_start(s, m, now);
    } else if (!on && m->phase == TM_WAIT) {
        m->phase = TM_IDLE;
    } else if (!on && m->phase == TM_PLAY) {
        int how;
        int32_t p = trig_play_p(s, now - m->t0, &how);
        m->back_p = (int16_t) (p < -TRIG_SPAN ? -TRIG_SPAN : p > 2 * TRIG_SPAN ? 2 * TRIG_SPAN : p);
        m->phase = TM_BACK;
        m->t0 = now;
        if (!s_trig_building) trig_apply(s, m, now);
        trig_run();
    }
}

/* A while or an on.change, read against `c`. */
static void trig_eval(trig_slot_t *s, const ctx_t *c, uint32_t now)
{
    trig_mem_t *m = slot_mem(s);
    if (s->trigger == TR_WHILE) {
        trig_eval_while(s, m, c, now);
        return;
    }
    if (s->trigger != TR_CHANGE) return;
    double v;
    if (!trig_read(c, lumiv_get(lumiv_get(s->entry, LUMIK_ON), LUMIK_CHANGE), &v)) return;
    bool moved = (m->flags & MEM_HAS_LAST) && v != m->last && !s_trig_fresh;
    bool fits = s->dir == DIR_ANY || (s->dir == DIR_UP ? v > m->last : v < m->last);
    m->last = v;
    m->flags |= MEM_HAS_LAST;
    if (moved && fits && m->phase != TM_PLAY) trig_start(s, m, now);
}

/* The style property an entry moves; `*both` for a scale, which is X and Y at once. */
static lv_style_prop_t trig_prop(lumiv_t p, bool *colour, bool *both)
{
    *colour = *both = false;
    switch (lumiv_is_str(p) ? lumiv_vocab(p) : (int) LUMIVV_FREE) {
    case LUMIVV_BACKGROUND_COLOR:   *colour = true; return LV_STYLE_BG_COLOR;
    case LUMIVV_COLOR:              *colour = true; return LV_STYLE_TEXT_COLOR;
    case LUMIVV_BORDER_COLOR:       *colour = true; return LV_STYLE_BORDER_COLOR;
    case LUMIVV_BACKGROUND_OPACITY: return LV_STYLE_BG_OPA;
    case LUMIVV_OPACITY:            return LV_STYLE_OPA;
    case LUMIVV_BORDER_RADIUS:      return LV_STYLE_RADIUS;
    case LUMIVV_TRANSFORM_SCALE:    *both = true; return LV_STYLE_TRANSFORM_SCALE_X;
    case LUMIVV_TRANSFORM_ROTATION: return LV_STYLE_TRANSFORM_ROTATION;
    default:                     return 0;
    }
}

/* A document's value in LVGL's units: a percentage of 256 for a scale, tenths of a degree for a turn. */
static lv_style_value_t trig_value(ctx_t *c, const trig_slot_t *s, lumiv_t v)
{
    lv_style_value_t out;
    if (s->colour) out.color = token_of(v);
    else if (s->prop == LV_STYLE_RADIUS) out.num = length_of(c, v, LUMIK_BORDER_RADIUS, "animate", 0);
    else if (s->prop == LV_STYLE_TRANSFORM_SCALE_X) out.num = lumiv_int(v, 100) * LV_SCALE_NONE / 100;
    else if (s->prop == LV_STYLE_TRANSFORM_ROTATION) out.num = lumiv_int(v, 0) * 10;
    else out.num = opa_of_percent(lumiv_int(v, 100));
    return out;
}

static uint8_t trig_vocab(lumiv_t v, const int *vocab, int n, uint8_t dflt)
{
    for (int i = 0; lumiv_is_str(v) && i < n; i++)
        if (lumiv_vocab(v) == vocab[i]) return (uint8_t) i;
    return dflt;
}

/* A slot for this object and memory entry, or NULL past LUMILANG_TRIG_SLOTS: that entry is drawn still. */
static trig_slot_t *trig_slot(ctx_t *c, lv_obj_t *o, trig_mem_t *m)
{
    if (!m) return NULL;
    if (s_n_trig >= LUMILANG_TRIG_SLOTS) {
        LUMILOG(W, 98, "more than %d animations on a screen: the rest are drawn still", LUMILANG_TRIG_SLOTS);
        if (c) c->rep->ignored_props++;
        return NULL;
    }
    if (s_n_trig == s_cap_trig) {   /* doubling: a page with one entry holds two, not sixteen */
        uint8_t cap = s_cap_trig ? (uint8_t) (s_cap_trig * 2u) : 2u;
        trig_slot_t *grown = realloc(s_trig, cap * sizeof *s_trig);
        if (!grown) return NULL;
        s_trig = grown;
        s_cap_trig = cap;
    }
    trig_slot_t *s = &s_trig[s_n_trig++];
    *s = (trig_slot_t) { .obj = o, .mem = (uint16_t) (m - s_trig_mem), .entry = lumiv_none() };
    if (c) {
        s->fs = c->fs;
        s->rs = (repeat_scope_t) { c->in_repeat, c->repeat_i, c->repeat_total, c->repeat_binding };
    }
    return s;
}

/* `tap`/`hold` on this node is the press its control takes: the nearest clickable of it and its ancestors. */
static void trig_listen(trig_slot_t *s, lv_event_code_t code)
{
    lv_obj_t *t = s->obj;
    while (t && lv_obj_get_parent(t) && !lv_obj_has_flag(t, LV_OBJ_FLAG_CLICKABLE)) t = lv_obj_get_parent(t);
    if (!t || !lv_obj_get_parent(t)) {
        t = s->obj;
        lv_obj_add_flag(t, LV_OBJ_FLAG_CLICKABLE);
    }
    lv_obj_add_event_cb(t, on_trig_press, code, (void *) (uintptr_t) (s - s_trig));
}

static uint8_t trig_trigger(lumiv_t en)
{
    lumiv_t on = lumiv_get(en, LUMIK_ON);
    if (lumiv_ok(lumiv_get(en, LUMIK_WHILE))) return TR_WHILE;
    if (lumiv_is_obj(on)) return TR_CHANGE;
    return lumiv_is_str(on) && lumiv_vocab(on) == LUMIVV_HOLD ? TR_HOLD : TR_TAP;
}

/* The entry's repeat, direction and ends, onto its slot. */
static void trig_motion(ctx_t *c, trig_slot_t *s, lumiv_t en)
{
    static const int REPEATS[] = { LUMIVV_ONCE, LUMIVV_ONCE_BACK, LUMIVV_ALTERNATE, LUMIVV_LOOP };
    static const int DIRS[] = { LUMIVV_FREE, LUMIVV_UP, LUMIVV_DOWN };   /* no `direction`: any change */
    bool loops = s->trigger == TR_WHILE;
    s->repeat = trig_vocab(lumiv_get(en, LUMIK_REPEAT), REPEATS, 4, loops ? RP_ALTERNATE : RP_ONCE_BACK);
    if (!loops && s->repeat > RP_ONCE_BACK) s->repeat = RP_ONCE_BACK;
    s->dir = trig_vocab(lumiv_get(lumiv_get(en, LUMIK_ON), LUMIK_DIRECTION), DIRS, 3, DIR_ANY);
    lumiv_t from = lumiv_get(en, LUMIK_FROM);
    s->from_given = lumiv_ok(from);
    if (s->from_given) s->from = trig_value(c, s, from);
    s->to = trig_value(c, s, lumiv_get(en, LUMIK_TO));
}

/* One `animate` entry. A class that does not animate draws none of them: the
 * node keeps its own look, which the still rule makes enough. */
static void trig_entry(ctx_t *c, lv_obj_t *o, lumiv_t node, lumiv_t en, unsigned idx, uint32_t now)
{
    uint8_t trigger = trig_trigger(en);
    bool colour, both;
    lv_style_prop_t prop = trig_prop(lumiv_get(en, LUMIK_PROPERTY), &colour, &both);
    char name[16];
    lumilang_curve_t curve = LUMILANG_ROLE_VALUE_CURVE;
    lumilang_curve_from(lumiv_text(lumiv_get(en, LUMIK_TIMING_FUNCTION), name, sizeof name), &curve);
    lumilang_motion_t m = lumilang_motion_eased(lumilang_theme_cfg()->display, curve,
                                          (uint32_t) lumiv_int(lumiv_get(en, LUMIK_DURATION), LUMILANG_ROLE_VALUE_MS));
    if (!prop) c->rep->ignored_props++;
    if (!prop || !m.ms) return;
    trig_mem_t *mm = trig_mem(trig_key(c, node, idx), true);
    trig_slot_t *s = trig_slot(c, o, mm);
    if (!s) return;
    mm->flags |= MEM_SEEN;
    s->image_turn = prop == LV_STYLE_TRANSFORM_ROTATION && lv_obj_check_type(o, &lv_image_class);
    s->entry = en;
    s->trigger = trigger;
    s->prop = prop;
    s->colour = colour;
    s->both = both;
    s->ms = m.ms;
    s->curve = (uint8_t) m.curve;
    trig_motion(c, s, en);
    if (trigger == TR_TAP || trigger == TR_HOLD) trig_listen(s, trigger == TR_TAP ? LV_EVENT_CLICKED : LV_EVENT_LONG_PRESSED);
    if (trigger == TR_WHILE || trigger == TR_CHANGE) trig_eval(s, c, now);
    if (slot_mem(s)->phase == TM_PLAY || slot_mem(s)->phase == TM_BACK) trig_run();   /* mid-play across a rebuild */
}

/* A `then`/`else` pick, as a `tint` or a label's `text` takes one. */
static bool lumiv_is_pick(lumiv_t v)
{
    return lumiv_is_obj(v) && (lumiv_ok(lumiv_get(v, LUMIK_THEN)) || lumiv_ok(lumiv_get(v, LUMIK_ELSE)));
}

/* Whether a pick fades between its branches on `o`: two strings, and on an
 * image two built-ins. A link, inline data, a placeholder or a binding cuts. */
static bool trig_pick_fades(lv_obj_t *o, lumiv_t pick)
{
    lumiv_t b[2] = { lumiv_get(pick, LUMIK_THEN), lumiv_get(pick, LUMIK_ELSE) };
    bool image = lv_obj_check_type(o, &lv_image_class);
    for (int i = 0; i < 2; i++)
        if (!lumiv_is_str(b[i]) || (image && !image_builtin_find(b[i]))) return false;
    return image || lv_obj_check_type(o, &lv_label_class);
}

/* A swap's slot on `o`: it lands `to` - owned, so no state it came from is read again. */
static trig_slot_t *trig_swap_slot(ctx_t *c, lv_obj_t *o, trig_mem_t *m, lumiv_t to)
{
    lumilang_motion_t fm = trig_state_motion();
    trig_slot_t *s = trig_slot(c, o, m);
    if (!s) return NULL;
    s->trigger = TR_SWAP;
    s->ms = fm.ms;
    s->curve = (uint8_t) fm.curve;
    if (lv_obj_check_type(o, &lv_image_class)) {
        s->prop = LV_STYLE_IMAGE_OPA;
        s->swap_pic = image_builtin_find(to);
    } else {
        char tb[LUMILANG_TEXT_MAX];
        s->prop = LV_STYLE_TEXT_OPA;
        s->swap_text = strdup(lumiv_text(to, tb, sizeof tb));
    }
    return s;
}

/* The branch of `pick` to build now. A flip rebuilds (LUMIP_COND). A new swap
 * starts from the branch on glass; inside its first half the build draws that
 * branch and a slot fades it out and lands `now`'s. With no slot, or where it
 * cuts, `now`'s branch is drawn at once. @req UI-66 */
/* The pick turned to `now`: a swap from the branch on glass, or none where that is `now` or it cuts. */
static void trig_pick_turn(trig_mem_t *m, lv_obj_t *o, lumiv_t pick, bool now, uint32_t t)
{
    lumilang_motion_t fm = trig_state_motion();
    uint32_t e = t - m->t0;
    bool playing = m->phase == TM_PLAY && e < fm.ms;
    bool glass = playing && e < fm.ms / 2 ? m->from_branch : m->last != 0;
    bool fades = glass != now && fm.ms > 1 && trig_pick_fades(o, pick);
    m->phase = fades ? TM_PLAY : TM_IDLE;
    m->t0 = t;
    m->from_branch = glass;
}

/* A pick's memory, where its swaps are drawn: the screen's own label or image. */
static trig_mem_t *trig_pick_mem(const ctx_t *c, lumiv_t node, bool swaps)
{
    return swaps && c->record && !c->template_mode ? trig_mem(trig_key(c, node, TRIG_PICK), true) : NULL;
}

static lumiv_t trig_pick(ctx_t *c, lv_obj_t *o, lumiv_t node, lumiv_t pick, bool swaps)
{
    bool now = truthy(c, pick);
    lumiv_t want = lumiv_get(pick, now ? LUMIK_THEN : LUMIK_ELSE);
    if (state_binding(pick) || expr_reads(c, pick)) lumip_add(c, o, pick, LUMIP_COND, now);
    trig_mem_t *m = trig_pick_mem(c, node, swaps);
    if (!m) return want;
    lumilang_motion_t fm = trig_state_motion();
    uint32_t t = lv_tick_get();
    if ((m->flags & MEM_HAS_LAST) && !s_trig_fresh && now != (m->last != 0)) trig_pick_turn(m, o, pick, now, t);
    m->flags |= MEM_HAS_LAST | MEM_SEEN;
    m->last = now;
    uint32_t e = t - m->t0;
    trig_slot_t *s = m->phase == TM_PLAY && e < fm.ms ? trig_swap_slot(c, o, m, want) : NULL;
    if (!s) {
        m->phase = TM_IDLE;
        return want;
    }
    s->swapped = e >= fm.ms / 2;
    trig_run();
    return s->swapped ? want : lumiv_get(pick, m->from_branch ? LUMIK_THEN : LUMIK_ELSE);
}

/* An image's bound `src` on a patch: a fade-through from the built-in on glass
 * to another, retargeted by every later patch - to a new built-in it lands
 * instead, to anything else it stops and the caller cuts. False: cut. */
static trig_slot_t *trig_swap_of(lv_obj_t *o)
{
    for (uint8_t i = 0; i < s_n_trig; i++)
        if (s_trig[i].obj == o && s_trig[i].trigger == TR_SWAP) return &s_trig[i];
    return NULL;
}

/* The built-in a patch's `src` names, where a swap may land it: NULL cuts. */
static const lv_image_dsc_t *trig_swap_pic(lumiv_t src)
{
    unsigned len = 0;
    const char *str = lumiv_is_str(src) ? lumiv_span(src, &len) : NULL;
    bool fades = str && !image_is_link(str, len) && !s_local_pass && trig_state_motion().ms > 1;
    return fades ? image_builtin_find(src) : NULL;
}

static bool trig_swap_image(lv_obj_t *o, lumiv_t src)
{
    trig_slot_t *s = trig_swap_of(o);
    trig_mem_t *m = s ? slot_mem(s) : NULL;
    bool running = m && m->phase == TM_PLAY;
    const lv_image_dsc_t *pic = trig_swap_pic(src);
    if (!pic) {
        if (running) trig_settle(s, m);
        return false;
    }
    if (running) {
        s->swap_pic = pic;
        if (s->swapped) lv_image_set_src(o, pic);
        return true;
    }
    const void *shown = lv_image_get_src(o);
    if (!image_is_builtin(shown) || shown == pic) return false;
    if (!s) {
        m = trig_mem((uint32_t) (uintptr_t) o * 2654435761u | TRIG_PICK, true);
        s = trig_swap_slot(NULL, o, m, src);
        if (!s) return false;
    }
    s->swap_pic = pic;
    s->swapped = false;
    m->flags |= MEM_SEEN;
    trig_start(s, m, lv_tick_get());
    return true;
}

/* Every build of a recorded node, once its styles and actions are on. */
static void trig_node(ctx_t *c, lv_obj_t *o, lumiv_t node)
{
    if (!c->record || c->template_mode) return;
    lumiv_t animate = P(c, node, LUMIK_ANIMATE);
    if (!lumiv_ok(animate)) return;
    uint32_t now = lv_tick_get();
    unsigned idx = 0;
    LUMIV_FOREACH(en, animate) {
        if (idx >= TRIG_ENTRIES) break;
        if (lumiv_is_obj(en)) trig_entry(c, o, node, en, idx, now);
        idx++;
    }
}

/* After a patch: the same reads a build makes, in each entry's own scope and instance. */
static void trig_restate(ctx_t base)
{
    uint32_t now = lv_tick_get();
    s_trig_fresh = false;
    for (uint8_t i = 0; i < s_n_trig; i++) {
        trig_slot_t *s = &s_trig[i];
        if (s->trigger != TR_WHILE && s->trigger != TR_CHANGE) continue;
        ctx_t c = base;
        c.fs = s->fs;
        repeat_scope_t rs = s->rs;
        repeat_scope_swap(&c, &rs);
        trig_eval(s, &c, now);
    }
}

/* The widgets go: their slots with them. The memory stays for the next build. */
static void trig_stop(void)
{
    for (uint8_t i = 0; i < s_n_trig; i++) free(s_trig[i].swap_text);
    free(s_trig);
    s_trig = NULL;
    s_n_trig = s_cap_trig = 0;
    if (s_trig_timer) lv_timer_pause(s_trig_timer);
}

/* Before a screen build, with no slot alive: a new document starts fresh; the
 * same one keeps what the last build reached. */
static void trig_begin(uint64_t doc)
{
    trig_stop();
    s_trig_building = true;
    s_trig_fresh = !s_trig_known || doc != s_trig_doc;
    uint16_t n = 0;
    for (uint16_t i = 0; !s_trig_fresh && i < s_n_trig_mem; i++)
        if (s_trig_mem[i].flags & MEM_SEEN) s_trig_mem[n++] = s_trig_mem[i];
    s_n_trig_mem = n;
    for (uint16_t i = 0; i < s_n_trig_mem; i++) s_trig_mem[i].flags &= (uint8_t) ~MEM_SEEN;
    s_trig_doc = doc;
    s_trig_known = true;
}

static void trig_end(void)
{
    s_trig_fresh = false;
    s_trig_building = false;
}

static void trig_forget(void)
{
    trig_stop();
    free(s_trig_mem);
    s_trig_mem = NULL;
    s_n_trig_mem = s_cap_trig_mem = 0;
    s_trig_known = false;
}
