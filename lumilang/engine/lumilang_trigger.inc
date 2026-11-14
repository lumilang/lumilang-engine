#pragma once
/* The curves every look and swap runs on, a node instance's key, and the build hooks of lumilang_look.inc: a rebuild of the same document keeps what its looks reached. A part of lumilang.c. @req UI-66 */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

#define TRIG_SPAN 1024

enum { DIR_ANY, DIR_UP, DIR_DOWN };
enum { TP_MOVING, TP_DONE };

static uint64_t s_trig_doc;
static bool s_trig_known;   /* s_trig_doc names the document the memory is for */
static bool s_trig_fresh;   /* the document's first build: nothing changed yet */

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

/* Before a screen build: a new document starts fresh; the same one keeps what the last build reached. */
/* @cost O(looks + carry) per screen build; as look_stop and look_begin */
static void trig_begin(uint64_t doc)
{
    look_stop();
    s_trig_fresh = !s_trig_known || doc != s_trig_doc;
    look_begin(s_trig_fresh);
    s_trig_doc = doc;
    s_trig_known = true;
}

static void trig_end(void)
{
    s_trig_fresh = false;
}

/* @cost O(carry) per document; as look_forget */
static void trig_forget(void)
{
    look_forget();
    s_trig_known = false;
}
