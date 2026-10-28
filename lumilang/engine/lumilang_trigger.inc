#pragma once
/* The fade-through of picked content, the clock every look runs on, and the build hooks of lumilang_look.inc: one timer over a table, each frame from the tick a play started, so a rebuild neither restarts nor jumps it. A part of lumilang.c. @req UI-66 */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

#define TRIG_SPAN 1024
#define TRIG_PICK 7           /* the memory slot a node's picked content takes */
#define TRIG_SWAP_DIP 26      /* an image dips to 90% of its scale at a swap's midpoint, of 256 */

enum { DIR_ANY, DIR_UP, DIR_DOWN };
enum { TM_IDLE, TM_PLAY };
enum { MEM_SEEN = 1, MEM_HAS_LAST = 2 };
enum { TP_MOVING, TP_DONE };

/* What survives a rebuild, per picked content. */
typedef struct {
    uint32_t key;
    lv_obj_t *obj;        /* the object the last build made for it: a patch finds it by that */
    uint32_t t0;          /* when the swap started */
    double last;          /* the branch it points at */
    uint8_t phase, flags;
    uint8_t from_branch;  /* the branch that was on glass when the swap started */
} trig_mem_t;

/* One swap in flight on its one object, freed with the widgets. */
typedef struct {
    lv_obj_t *obj;
    uint16_t mem, ms;
    lv_style_prop_t prop;         /* text or image opacity: the object's own, no layer */
    lv_style_value_t base, drawn;
    int32_t dip;                  /* an image's scale in the fade, of LV_SCALE_NONE: a `scale` look is drawn times it */
    uint8_t curve;
    bool have_base, have_drawn, swapped;
    const void *swap_pic; /* a swap lands this static icon, or ... */
    char *swap_text;      /* ... this text, owned: the state it came from is freed on the next patch */
} trig_slot_t;

static trig_slot_t *s_trig;   /* read by index: a slot moves as the table grows */
static uint16_t s_n_trig, s_cap_trig;
static trig_mem_t *s_trig_mem;
static uint16_t s_n_trig_mem, s_cap_trig_mem;
static lv_timer_t *s_trig_timer;
static lv_display_t *s_trig_disp;
static uint64_t s_trig_doc;
static bool s_trig_known;   /* s_trig_doc names the document the memory is for */
static bool s_trig_fresh;   /* the document's first build: nothing changed yet */
static bool s_trig_building;

/* lumilang_image.inc's: whether `o` shows a static icon (image_icon_static(), lumilang_icons.inc). */
static bool image_shows_static(lv_obj_t *o);
static void trig_tick_cb(lv_timer_t *t);
static void trig_frame_cb(lv_event_t *e);
/* lumilang_look.inc's, on the same clock. */
static bool look_draw(uint32_t now);
static bool look_any(void);
static void look_layer_guard(void);

/* A node instance's key, the same across a rebuild: its node, scope, item and every enclosing repeat instance. */
static uint32_t node_key(const ctx_t *c, lumiv_t node, unsigned slot)
{
    uint32_t h = LUMIM_FNV0, parts[5] = { node.h, node.s, c->repeat_path, (uint32_t) c->scope_idx, slot };
    for (int i = 0; i < 5; i++) h = lumim_fnv_word(h, parts[i]);
    return h;
}

/* Room for one more of `n` in `*arr`: doubled from `first` when full; false when the heap is out. */
static bool trig_grow(void **arr, uint16_t *cap, uint16_t n, size_t each, uint16_t first)
{
    if (n < *cap) return true;
    uint16_t c = *cap ? (uint16_t) (*cap * 2u) : first;
    void *g = lumilang_realloc(*arr, c * each);
    if (!g) return false;
    *arr = g;
    *cap = c;
    return true;
}

/* @cost O(memories) per call; memories = s_n_trig_mem, one per picked content of the document */
static trig_mem_t *trig_mem(uint32_t key, bool make)
{
    for (uint16_t i = 0; i < s_n_trig_mem; i++)
        if (s_trig_mem[i].key == key) return &s_trig_mem[i];
    if (!make || !trig_grow((void **) &s_trig_mem, &s_cap_trig_mem, s_n_trig_mem, sizeof *s_trig_mem, 8)) return NULL;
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

/* The state role: a look's default timing, and a swap's. */
static lumilang_motion_t trig_state_motion(void)
{
    return lumilang_motion_for(LUMILANG_MOTION_STATE, lumilang_theme_cfg()->display, 0);
}

/* A swap's content lands on its one object: owned text, or a static icon. */
static void trig_land(trig_slot_t *s)
{
    if (s->swapped) return;
    s->swapped = true;
    if (s->swap_pic) picture_set_source(s->obj, s->swap_pic);
    else if (s->swap_text) text_set(s->obj, s->swap_text);
}

/* A swap `e` ms in: out to nothing by the midpoint, the content lands, back in by the end. */
static int32_t look_scale_of(lv_obj_t *o);
static void look_image_scale(lv_obj_t *o, int32_t scale);

/* An image's scale in a fade: the dip times the node's own `scale` look, never one written over the other. */
/* @cost O(looks + slots) per call; as look_image_scale */
static void trig_dip(trig_slot_t *s, int32_t dip)
{
    s->dip = dip;
    look_image_scale(s->obj, look_scale_of(s->obj));
}

/* The fade's dip on `o`, of LV_SCALE_NONE: none when no fade runs on it. */
/* @cost O(slots) per call; slots = s_n_trig, a slot per running swap or pick */
static int32_t trig_dip_of(lv_obj_t *o)
{
    for (uint16_t i = 0; i < s_n_trig; i++)
        if (s_trig[i].obj == o && s_trig[i].swap_pic && s_trig[i].dip) return s_trig[i].dip;
    return LV_SCALE_NONE;
}

/* @cost O(looks + slots) per frame; as trig_dip, which only an image's swap calls */
static int trig_swap_frame(trig_slot_t *s, uint32_t e, lv_style_value_t *v)
{
    uint32_t half = s->ms / 2;
    bool image = s->swap_pic != NULL;
    if (e >= s->ms) {
        trig_land(s);
        if (image) trig_dip(s, LV_SCALE_NONE);
        return TP_DONE;
    }
    int32_t p = e < half ? TRIG_SPAN - trig_curve(s->curve, e, half) : trig_curve(s->curve, e - half, half);
    if (e >= half) trig_land(s);
    v->num = s->base.num * p / TRIG_SPAN;
    if (image) trig_dip(s, LV_SCALE_NONE - TRIG_SWAP_DIP + TRIG_SWAP_DIP * p / TRIG_SPAN);
    return TP_MOVING;
}

/* Settled: the object's own opacity back, and an image its own scale. */
/* @cost O(looks + slots) per call; as trig_dip */
static void trig_settle(trig_slot_t *s, trig_mem_t *m)
{
    m->phase = TM_IDLE;
    if (s->have_drawn) lv_obj_set_local_style_prop(s->obj, s->prop, s->base, LV_PART_MAIN);
    s->have_drawn = false;
    if (s->swap_pic) trig_dip(s, LV_SCALE_NONE);
}

/* The swap's frame at `now`, set only when it differs from the last one set: a set invalidates, and an invalidated screen is redrawn. */
/* @cost O(looks + slots) per frame; as trig_swap_frame */
static int trig_apply(trig_slot_t *s, trig_mem_t *m, uint32_t now)
{
    if (!s->have_base) {
        /* Read at its first frame: a build batches its styles, and a read inside the batch answers LVGL's default. */
        s->base = lv_obj_get_style_prop(s->obj, LV_PART_MAIN, s->prop);
        s->have_base = true;
    }
    lv_style_value_t v = s->base;
    int how = m->phase == TM_PLAY ? trig_swap_frame(s, now - m->t0, &v) : TP_DONE;
    if (how == TP_DONE) {
        trig_settle(s, m);
        return TP_DONE;
    }
    if (!s->have_drawn || v.num != s->drawn.num) {
        lv_obj_set_local_style_prop(s->obj, s->prop, v, LV_PART_MAIN);
        s->drawn = v;
        s->have_drawn = true;
    }
    return how;
}

/* A display created where a deleted one was would otherwise pass as already hooked. @req WEB-10 */
static void trig_disp_gone_cb(lv_event_t *e)
{
    s_trig_disp = lv_event_get_target(e) == s_trig_disp ? NULL : s_trig_disp;
}

static void trig_run(void)
{
    lv_display_t *d = lv_display_get_default();
    if (d && d != s_trig_disp) {
        lv_display_add_event_cb(d, trig_frame_cb, LV_EVENT_REFR_START, NULL);
        lv_display_add_event_cb(d, trig_disp_gone_cb, LV_EVENT_DELETE, NULL);
        s_trig_disp = d;
    }
    if (!s_trig_timer) s_trig_timer = lv_timer_create(trig_tick_cb, LV_DEF_REFR_PERIOD, NULL);
    else lv_timer_resume(s_trig_timer);
}

/* A swap starting now. Outside a build it is drawn now, so a finger sees its first frame; inside one the first frame draws it, once the styles are on. */
/* @cost O(looks + slots) per swap start; as trig_apply */
static void trig_start(trig_slot_t *s, trig_mem_t *m, uint32_t now)
{
    m->phase = TM_PLAY;
    m->t0 = now;
    if (!s_trig_building) trig_apply(s, m, now);
    trig_run();
}

/* Every swap and every look at `now`; whether any still moves. */
/* @cost O(slots x looks + slots x slots + moving x entries x tracks x node_sets) per frame; slots = s_n_trig, a slot per running swap, the last term as look_draw */
static bool trig_draw(uint32_t now)
{
    bool moving = false;
    for (uint16_t i = 0; i < s_n_trig; i++) {
        trig_mem_t *m = slot_mem(&s_trig[i]);
        if (m->phase == TM_PLAY) moving |= trig_apply(&s_trig[i], m, now) == TP_MOVING;
    }
    return look_draw(now) || moving;
}

/* The heartbeat: LVGL stops refreshing a screen nothing invalidated. */
/* @cost O(slots x looks + slots x slots + moving x entries x tracks x node_sets) per frame; as trig_draw */
static void trig_tick_cb(lv_timer_t *t)
{
    if (!trig_draw(lv_tick_get())) lv_timer_pause(t);
}

/* And every frame drawn is the frame at the tick it is drawn at. */
/* @cost O(slots x looks + slots x slots + moving x entries x tracks x node_sets + looks x looks x looks x depth) per frame; as trig_draw and look_layer_guard */
static void trig_frame_cb(lv_event_t *e)
{
    (void) e;
    if ((s_n_trig || look_any()) && !s_trig_building) trig_draw(lv_tick_get());
    if (!s_trig_building) look_layer_guard();   /* after the frame's looks are written, before LVGL allocates their layers */
}

/* A slot for this object and memory entry; the table grows by doubling, so a page with one swap holds two. */
static trig_slot_t *trig_slot(lv_obj_t *o, trig_mem_t *m)
{
    if (!m || !trig_grow((void **) &s_trig, &s_cap_trig, s_n_trig, sizeof *s_trig, 2)) return NULL;
    trig_slot_t *s = &s_trig[s_n_trig++];
    *s = (trig_slot_t) { .obj = o, .mem = (uint16_t) (m - s_trig_mem) };
    return s;
}

/* A `then`/`else` pick, as a `tint` or a label's `text` takes one. */
static bool lumiv_is_pick(lumiv_t v)
{
    return lumiv_is_obj(v) && (lumiv_ok(lumiv_get(v, LUMIK_THEN)) || lumiv_ok(lumiv_get(v, LUMIK_ELSE)));
}

/* Whether a pick fades between its branches on `o`: two strings, and on an image two static icons. A link, inline data, a placeholder or a binding cuts. */
static bool trig_pick_fades(lv_obj_t *o, lumiv_t pick)
{
    lumiv_t b[2] = { lumiv_get(pick, LUMIK_THEN), lumiv_get(pick, LUMIK_ELSE) };
    bool image = picture_is(o);
    for (int i = 0; i < 2; i++)
        if (!lumiv_is_str(b[i]) || (image && !image_icon_static(b[i]))) return false;
    return image || text_is(o);
}

/* What a swap on `o` lands: `to`, owned, so no state it came from is read again. */
static void trig_swap_to(trig_slot_t *s, lv_obj_t *o, lumiv_t to)
{
    free(s->swap_text);
    s->swap_text = NULL;
    s->swap_pic = NULL;
    if (picture_is(o)) {
        s->prop = LV_STYLE_IMAGE_OPA;
        s->swap_pic = image_icon_static(to);
    } else {
        char tb[LUMILANG_TEXT_MAX];
        s->prop = LV_STYLE_TEXT_OPA;
        const char *text = lumiv_text(to, tb, sizeof tb);
        size_t n = strlen(text) + 1;
        if ((s->swap_text = lumilang_malloc(n))) memcpy(s->swap_text, text, n);
    }
}

static trig_slot_t *trig_swap_slot(lv_obj_t *o, trig_mem_t *m, lumiv_t to)
{
    lumilang_motion_t fm = trig_state_motion();
    trig_slot_t *s = trig_slot(o, m);
    if (!s) return NULL;
    s->ms = (uint16_t) fm.ms;
    s->curve = (uint8_t) fm.curve;
    trig_swap_to(s, o, to);
    return s;
}

/* The pick turned to `now`: a swap from the branch on glass, or none where that is `now` or it cuts. */
static void trig_pick_turn(trig_mem_t *m, lv_obj_t *o, lumiv_t pick, bool now, uint32_t t)
{
    lumilang_motion_t fm = trig_state_motion();
    uint32_t e = t - m->t0;
    bool playing = m->phase == TM_PLAY && e < fm.ms;
    bool glass = playing && e < fm.ms / 2 ? m->from_branch : m->last != 0;
    bool fades = glass != now && fm.ms > 1 && !s_local_finger && trig_pick_fades(o, pick);   /* a finger's write lands now */
    m->phase = fades ? TM_PLAY : TM_IDLE;
    m->t0 = t;
    m->from_branch = glass;
}

/* `o` is going: its swaps go, and a pick's memory lets go of it as trig_begin() does, keeping its phase. */
/* @cost O(slots + memories) per widget deleted; slots = s_n_trig, memories = s_n_trig_mem */
static void trig_let_go(const lv_obj_t *o)
{
    for (uint16_t i = s_n_trig; i-- > 0;) {
        if (s_trig[i].obj != o) continue;
        free(s_trig[i].swap_text);
        s_trig[i] = s_trig[--s_n_trig];
    }
    for (uint16_t i = 0; i < s_n_trig_mem; i++) if (s_trig_mem[i].obj == o) s_trig_mem[i].obj = NULL;
}

/* A pick's memory, where its swaps are drawn: the screen's own label or image. */
/* @cost O(memories) per node; as trig_mem */
static trig_mem_t *trig_pick_mem(const ctx_t *c, lumiv_t node, bool swaps)
{
    return swaps && c->record && !c->template_mode ? trig_mem(node_key(c, node, TRIG_PICK), true) : NULL;
}

/* A build inside a swap still running: its slot, drawing the branch that is on glass until the midpoint. */
static lumiv_t trig_pick_resume(trig_mem_t *m, lv_obj_t *o, lumiv_t pick, lumiv_t want)
{
    lumilang_motion_t fm = trig_state_motion();
    uint32_t e = lv_tick_get() - m->t0;
    trig_slot_t *s = m->phase == TM_PLAY && e < fm.ms ? trig_swap_slot(o, m, want) : NULL;
    if (!s) {
        m->phase = TM_IDLE;
        return want;
    }
    s->swapped = e >= fm.ms / 2;
    trig_run();
    return s->swapped ? want : lumiv_get(pick, m->from_branch ? LUMIK_THEN : LUMIK_ELSE);
}

/* @cost O(texts + instr + memories) per node; truthy() as expr_compiled, trig_pick_mem() as trig_mem */
static lumiv_t trig_pick(ctx_t *c, lv_obj_t *o, lumiv_t node, lumiv_t pick, bool swaps)
{
    bool now = truthy(c, pick);
    lumiv_t want = lumiv_get(pick, now ? LUMIK_THEN : LUMIK_ELSE);
    trig_mem_t *m = trig_pick_mem(c, node, swaps);
    /* Patched in place where it fades; a cut to a link, a placeholder or a bound branch builds again. */
    bool fades = swaps && m && trig_pick_fades(o, pick);
    if (state_binding(pick) || expr_reads(c, pick)) lumip_add(c, o, pick, fades ? LUMIP_PICK : LUMIP_COND, now);
    if (!m) return want;
    m->obj = o;
    if ((m->flags & MEM_HAS_LAST) && !s_trig_fresh && now != (m->last != 0)) trig_pick_turn(m, o, pick, now, lv_tick_get());
    m->flags |= MEM_HAS_LAST | MEM_SEEN;
    m->last = now;
    return trig_pick_resume(m, o, pick, want);
}

/* A swap already on `o`, or NULL. */
/* @cost O(slots) per call; slots = s_n_trig */
static trig_slot_t *trig_swap_of(lv_obj_t *o)
{
    for (uint16_t i = 0; i < s_n_trig; i++)
        if (s_trig[i].obj == o) return &s_trig[i];
    return NULL;
}

/* A pick that flipped on a patch, on the object built for it: `want`, the branch now, fades in where both branches fade, retargeting a swap in flight. 1: a swap runs; 0: nothing moved; -1: it cuts, and the caller sets `want`. */
/* @cost O(memories + slots) per patch; memories = s_n_trig_mem, then trig_swap_of() once */
static int trig_pick_patch(lv_obj_t *o, lumiv_t pick, bool now, lumiv_t want)
{
    trig_mem_t *m = NULL;
    for (uint16_t i = 0; !m && i < s_n_trig_mem; i++)
        if (s_trig_mem[i].obj == o) m = &s_trig_mem[i];
    if (!m) return -1;
    if ((m->last != 0) == now) return 0;
    uint32_t t = lv_tick_get();
    trig_pick_turn(m, o, pick, now, t);
    m->last = now;
    trig_slot_t *s = trig_swap_of(o);
    if (m->phase != TM_PLAY) {
        if (s) trig_settle(s, slot_mem(s));
        return -1;
    }
    if (s) trig_swap_to(s, o, want);
    else s = trig_swap_slot(o, m, want);
    if (!s) return -1;
    s->swapped = false;
    trig_start(s, m, t);
    return 1;
}

/* The static icon a patch's `src` names, where a swap may land it: NULL cuts. */
static const lv_image_dsc_t *trig_swap_pic(lumiv_t src)
{
    unsigned len = 0;
    const char *str = lumiv_is_str(src) ? lumiv_span(src, &len) : NULL;
    bool fades = str && !image_is_link(str, len) && !s_local_pass && trig_state_motion().ms > 1;
    return fades ? image_icon_static(src) : NULL;
}

/* An image's bound `src` on a patch: a fade-through from the static icon on glass to another, retargeted by every later patch - to a new one it lands instead, to anything else it stops and the caller cuts. False: cut. */
/* @cost O(slots + memories) per patch; as trig_swap_of and trig_mem */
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
        if (s->swapped) picture_set_source(o, pic);
        return true;
    }
    if (!image_shows_static(o) || picture_source(o) == pic) return false;
    if (!s) {
        m = trig_mem((uint32_t) (uintptr_t) o * 2654435761u | TRIG_PICK, true);
        s = trig_swap_slot(o, m, src);
        if (!s) return false;
    }
    s->swap_pic = pic;
    s->swapped = false;
    m->flags |= MEM_SEEN;
    trig_start(s, m, lv_tick_get());
    return true;
}

/* The looks, lumilang_look.inc, after this part's clock. */
static void look_restate(ctx_t base);
static void look_stop(void);
static void look_begin(bool fresh);
static void look_forget(void);

/* After a patch: the same reads a build makes, in each entry's own scope and instance. */
/* @cost O(looks x node_sets x node_sets) per patch; as look_restate */
static void trig_restate(ctx_t base)
{
    s_trig_fresh = false;
    look_restate(base);
    luminode_names_release();   /* the state's name index, kept by fast_patch() for the looks */
}

/* The widgets go: their slots with them. The memory stays for the next build. */
/* @cost O(slots) per screen build; each slot's swap text freed once */
static void trig_stop(void)
{
    for (uint16_t i = 0; i < s_n_trig; i++) free(s_trig[i].swap_text);
    free(s_trig);
    s_trig = NULL;
    s_n_trig = s_cap_trig = 0;
    look_stop();
    if (s_trig_timer) lv_timer_pause(s_trig_timer);
}

/* Before a screen build, with no slot alive: a new document starts fresh; the same one keeps what the last build reached. */
/* @cost O(slots + memories + looks + carry) per screen build; as trig_stop and look_begin */
static void trig_begin(uint64_t doc)
{
    trig_stop();
    s_trig_building = true;
    s_trig_fresh = !s_trig_known || doc != s_trig_doc;
    uint16_t n = 0;
    for (uint16_t i = 0; !s_trig_fresh && i < s_n_trig_mem; i++)
        if (s_trig_mem[i].flags & MEM_SEEN) s_trig_mem[n++] = s_trig_mem[i];
    s_n_trig_mem = n;
    for (uint16_t i = 0; i < s_n_trig_mem; i++) {
        s_trig_mem[i].flags &= (uint8_t) ~MEM_SEEN;
        s_trig_mem[i].obj = NULL;   /* the widgets it named are going */
    }
    look_begin(s_trig_fresh);
    s_trig_doc = doc;
    s_trig_known = true;
}

static void trig_end(void)
{
    s_trig_fresh = false;
    s_trig_building = false;
}

/* @cost O(slots + carry) per document; as trig_stop and look_forget */
static void trig_forget(void)
{
    trig_stop();
    free(s_trig_mem);
    s_trig_mem = NULL;
    s_n_trig_mem = s_cap_trig_mem = 0;
    look_forget();
    s_trig_known = false;
}
