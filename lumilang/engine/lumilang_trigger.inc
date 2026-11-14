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
static uint64_t s_trig_doc;
static bool s_trig_known;   /* s_trig_doc names the document the memory is for */
static bool s_trig_fresh;   /* the document's first build: nothing changed yet */
static bool s_trig_building;

/* lumilang_look.inc's, on the same clock. */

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

/* A swap of `ms`, `elapsed` ms in: its content's opacity of TRIG_SPAN, out by the midpoint where it lands, back in by the end. */
static int swap_fade_at(uint32_t ms, uint8_t curve, uint32_t elapsed, int32_t *share)
{
    uint32_t half = ms / 2;
    if (elapsed >= ms) return TP_DONE;
    *share = elapsed < half ? TRIG_SPAN - trig_curve(curve, elapsed, half) : trig_curve(curve, elapsed - half, half);
    return TP_MOVING;
}


/* The looks, lumilang_look.inc, after this part's clock. */
static void look_stop(void);
static void look_begin(bool fresh);
static void look_forget(void);

/* After a patch: the same reads a build makes, in each entry's own scope and instance. */
static void trig_restate(void)
{
    s_trig_fresh = false;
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
