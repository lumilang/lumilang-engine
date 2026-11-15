#pragma once
/* The display's shape, dpi and density, a millimetre in pixels, the range a size is held to, and the counters of what
 * was held. A part of lumilang.c. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* See lumilang.h: a shape cannot be derived from a resolution. The word is read
 * once, here; the renderer keeps the answer. */
static bool s_round;

void lumilang_set_shape(const char *shape)
{
    if (shape && (!strcmp(shape, "rect") || !strcmp(shape, "round"))) {
        s_round = shape[1] == 'o';
    }
}

const char *lumilang_shape(void)
{
    return s_round ? "round" : "rect";
}

/* See lumilang.h: a stated default rather than a silent one. */
static int s_dpi = 150;

void lumilang_set_dpi(int dpi)
{
    /* Outside this range is a measurement gone wrong, not an unusual panel;
     * refusing keeps one bad board file from shrinking every target. */
    if (dpi >= 60 && dpi <= 700) {
        s_dpi = dpi;
    }
}

int lumilang_dpi(void)
{
    return s_dpi;
}

/* What the renderer refused or held of a document since boot (lumilang_guard()). */
static lumilang_guard_t s_guard;

/* A state value of another kind than its place reads (a string for a number): the place reads its default; counted, logged at the 1st, 2nd, 4th... @req UI-142 */
static void kind_refused(void)
{
    unsigned counted = ++s_guard.kinds_refused;
    if (!(counted & (counted - 1))) LUMILOG(W, 187, "a state value is not the kind its place reads: it reads the default (%u so far)", counted);
}

/* Whether `value` is a number, for a read that wants one: a node that is there and is none is counted, an absent one is not (state arrives in pieces). */
static inline bool read_as_number(lumiv_t value)
{
    if (lumiv_is_num(value)) return true;
    if (lumiv_ok(value)) kind_refused();
    return false;
}

/* The schema's `size` maximum, restated: a bound or computed size, a millimetre count, or a document that skipped
 * lumilangcheck may say anything, and LUMILANG_PX's multiply must never overflow. @req SEC-22 */
#define LUMILANG_SIZE_MAX 4096

/* `v` held in [lo, LUMILANG_SIZE_MAX] (NaN is lo), counted and logged when it had to be. */
__attribute__((noinline)) static double size_in_range(double v, int32_t lo)   /* FMT-30: its double stays here */
{
    if (v >= lo && v <= LUMILANG_SIZE_MAX) return v;
    double held = v > LUMILANG_SIZE_MAX ? LUMILANG_SIZE_MAX : lo;
    s_guard.sizes_clamped++;
    LUMILOG(W, 129, "a size or length of %.0f px is outside %d..%d: %d used", v != v ? 0.0 : v, (int) lo, LUMILANG_SIZE_MAX,
         (int) held);
    return held;
}

/* size_in_range() of a whole number: a double only when it is held, and never in a caller (FMT-30). */
__attribute__((noinline)) static int32_t size_in_range_int(int32_t v, int32_t lo)
{
    return v >= lo && v <= LUMILANG_SIZE_MAX ? v : (int32_t) size_in_range(v, lo);
}

/* Rounded UP past a slack, so a stated floor is never under it. THE HAZARD IS
 * THE SECOND COPY: uicheck.py's Panel.px rounds the same way, exactly as
 * mm_milli_px() does, so both can be wrong in the same direction and agree.
 * In double for an evaluated `mm` and a span the node could not hold; it errs
 * only where a length lands exactly on the slack. @req UI-7 */
static int32_t mm_to_px(double mm)
{
    double px = size_in_range(mm * s_dpi / 25.4, 0);
    int32_t down = (int32_t) px;
    return LUMILANG_PX((px - down <= 0.05) ? down : down + 1);   /* d x the rounded, so d=2 is exactly 2x */
}

/* `px` against `tenths` tenths of a millimetre at this panel's dpi, exactly: the sign of px x 254 - tenths x dpi (|px| < 2^23). */
static int32_t px_versus_tenth_millimetres(int32_t px, int32_t tenths)
{
    int32_t length = px * 254, reach = tenths * s_dpi;
    return (length > reach) - (length < reach);
}

/* mm_to_px() of `milli` thousandths of a millimetre, exactly and in no double. @req UI-7 */
static int32_t mm_milli_px(uint32_t milli)
{
    uint32_t dpi = (uint32_t) s_dpi;
    if (milli > LUMILANG_SIZE_MAX * 25400u / dpi) return mm_to_px(milli / 1000.0);   /* held, as it says */
    return LUMILANG_PX((int32_t) lumim_millimetres_px(milli, dpi));
}

#if LUMILANG_DENSITY
int lumilang_density_d = 1;

void lumilang_set_density(int d)
{
    if (d == 1 || d == 2) lumilang_density_d = d;
}

int lumilang_density(void)
{
    return lumilang_density_d;
}
#else
int lumilang_density(void)
{
    return 1;
}
#endif

/* The glass LumiLang draws on: LVGL's default display and active screen until LumiLang's surface replaces them. */
#define SURFACE_INLINE static inline __attribute__((always_inline))   /* each one call into LVGL, as before the seam */
SURFACE_INLINE lv_display_t *surface_display(void) { return lv_display_get_default(); }
SURFACE_INLINE int32_t surface_width(void) { return lv_display_get_horizontal_resolution(NULL); }
SURFACE_INLINE int32_t surface_height(void) { return lv_display_get_vertical_resolution(NULL); }
SURFACE_INLINE lv_area_t surface_area(void) { return (lv_area_t) { 0, 0, surface_width() - 1, surface_height() - 1 }; }
SURFACE_INLINE void surface_dirty(const lv_area_t *area) { lv_inv_area(NULL, area); }
SURFACE_INLINE lv_obj_t *surface_screen(void) { return lv_screen_active(); }
SURFACE_INLINE lv_obj_t *surface_top(void) { return lv_layer_top(); }
SURFACE_INLINE bool surface_shows(const lv_obj_t *screen) { return screen && screen == lv_screen_active(); }
/* A sheet's container, LVGL's until step9's containers: laid out now, and its content box. */
/* @lv-obj-del UL1 surface_layout: lv_obj_update_layout -> surface_room */
SURFACE_INLINE void surface_room(const lv_obj_t *container, lv_area_t *room) { lv_obj_get_content_coords(container, room); }
/* @lv-obj-del FJ1 tree_root_hook.arm: lv_obj_remove_flag -> surface_hook */
/* A tree's object hears every event through `on`; LVGL neither scrolls nor presses it (presses are lumilang_input's). */
SURFACE_INLINE void surface_hook(lv_obj_t *object, lv_event_cb_t on, void *tree)
{
    lv_obj_remove_flag(object, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(object, on, LV_EVENT_ALL, tree);
}
SURFACE_INLINE void surface_unhook(lv_obj_t *object, void *tree) { lv_obj_remove_event_cb_with_user_data(object, NULL, tree); }

/* A frame is owed: the display's refresh timer sleeps while nothing is. */
SURFACE_INLINE void surface_frame_request(void)
{
    lv_display_t *display = surface_display();
    if (display) lv_display_send_event(display, LV_EVENT_REFR_REQUEST, NULL);
}
/* The display's frames held back (e-paper: a burst of keys draws once) or let go. */
SURFACE_INLINE void surface_hold(bool held)
{
    lv_display_t *display = surface_display();
    lv_timer_t *refresh = display ? lv_display_get_refr_timer(display) : NULL;
    if (refresh && held) lv_timer_pause(refresh);
    else if (refresh) lv_timer_resume(refresh);
}
