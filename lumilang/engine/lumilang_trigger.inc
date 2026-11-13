#pragma once
/* The fade-through of an image's bound source and a label's picked text, the clock every look runs on, and the build hooks of lumilang_look.inc: one timer over a table, each frame from the tick a play started, so a rebuild neither restarts nor jumps it. A part of lumilang.c. @req UI-66 */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

#define TRIG_SPAN 1024
#define TRIG_PICK 7           /* the memory slot an image's swapped source takes */
#define TRIG_SWAP_DIP 26      /* an image dips to 90% of its scale at a swap's midpoint, of 256 */

enum { DIR_ANY, DIR_UP, DIR_DOWN };
enum { TM_IDLE, TM_PLAY };
enum { MEM_SEEN = 1 };
enum { TP_MOVING, TP_DONE };

/* What survives a rebuild, per swapped source. */
typedef struct {
    uint32_t key;
    lv_obj_t *obj;        /* the object the last build made for it: a patch finds it by that */
    uint32_t t0;          /* when the swap started */
    uint8_t phase, flags;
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
    char *swap_text;      /* ... this text, owned */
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

/* A swap's static icon or text lands on its one object. */
static void trig_land(trig_slot_t *s)
{
    if (s->swapped) return;
    s->swapped = true;
    if (s->swap_pic) picture_set_source(s->obj, s->swap_pic);
    else if (s->swap_text) text_set(s->obj, s->swap_text);
}

/* A swap of `ms`, `elapsed` ms in: its content's opacity of TRIG_SPAN, out by the midpoint where it lands, back in by the end. */
static int swap_fade_at(uint32_t ms, uint8_t curve, uint32_t elapsed, int32_t *share)
{
    uint32_t half = ms / 2;
    if (elapsed >= ms) return TP_DONE;
    *share = elapsed < half ? TRIG_SPAN - trig_curve(curve, elapsed, half) : trig_curve(curve, elapsed - half, half);
    return TP_MOVING;
}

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

/* A swap's frame on its object: swap_fade_at()'s, the content landed and an image dipped. */
/* @cost O(looks + slots) per frame; as trig_dip, which only an image's swap calls */
static int trig_swap_frame(trig_slot_t *s, uint32_t e, lv_style_value_t *v)
{
    bool image = s->swap_pic != NULL;
    int32_t share;
    if (swap_fade_at(s->ms, s->curve, e, &share) == TP_DONE) {
        trig_land(s);
        if (image) trig_dip(s, LV_SCALE_NONE);
        return TP_DONE;
    }
    if (e >= s->ms / 2u) trig_land(s);
    v->num = s->base.num * share / TRIG_SPAN;
    if (image) trig_dip(s, LV_SCALE_NONE - TRIG_SWAP_DIP + TRIG_SWAP_DIP * share / TRIG_SPAN);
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

/* A slot for this object and memory entry; the table grows by doubling, so a page with one swap holds two. */
static trig_slot_t *trig_slot(lv_obj_t *o, trig_mem_t *m)
{
    if (!m || !trig_grow((void **) &s_trig, &s_cap_trig, s_n_trig, sizeof *s_trig, 2)) return NULL;
    trig_slot_t *s = &s_trig[s_n_trig++];
    *s = (trig_slot_t) { .obj = o, .mem = (uint16_t) (m - s_trig_mem) };
    return s;
}

/* A swap on image `o`; the caller sets the icon it lands. */
static trig_slot_t *trig_swap_slot(lv_obj_t *o, trig_mem_t *m)
{
    lumilang_motion_t fm = trig_state_motion();
    trig_slot_t *s = trig_slot(o, m);
    if (!s) return NULL;
    s->ms = (uint16_t) fm.ms;
    s->curve = (uint8_t) fm.curve;
    s->prop = LV_STYLE_IMAGE_OPA;
    return s;
}

/* `o` is going: its swaps go, and its memory lets go of it as trig_begin() does, keeping its phase. */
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

/* A swap already on `o`, or NULL. */
/* @cost O(slots) per call; slots = s_n_trig */
static trig_slot_t *trig_swap_of(lv_obj_t *o)
{
    for (uint16_t i = 0; i < s_n_trig; i++)
        if (s_trig[i].obj == o) return &s_trig[i];
    return NULL;
}

/* A label's picked text on a patch: faded through to `text`, retargeted by a later patch; false: the caller sets it. @req UI-66 */
/* @cost O(slots + memories + len) per patch; as trig_swap_of and trig_mem */
static bool trig_swap_text(lv_obj_t *o, const char *text)
{
    trig_slot_t *s = trig_swap_of(o);
    trig_mem_t *m = s ? slot_mem(s) : NULL;
    size_t n = strlen(text) + 1;
    char *own = !s_local_pass && trig_state_motion().ms > 1 ? lumilang_malloc(n) : NULL;
    if (!own) {
        if (m && m->phase == TM_PLAY) trig_settle(s, m);
        return false;
    }
    memcpy(own, text, n);
    if (!s && (!(m = trig_mem((uint32_t) (uintptr_t) o * 2654435761u | TRIG_PICK, true)) || !(s = trig_swap_slot(o, m)))) {
        free(own);
        return false;
    }
    s->prop = LV_STYLE_TEXT_OPA;
    free(s->swap_text);
    s->swap_text = own;
    if (m->phase == TM_PLAY) {   /* retargeted: past the midpoint it shows at once */
        if (s->swapped) text_set(o, own);
        return true;
    }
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
/* @cost O(slots) per screen build; each slot's text freed once */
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
