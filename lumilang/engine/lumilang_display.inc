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

/* The glass LumiLang draws on: LVGL's default display; what it shows is the screen tree's (surface_tree()) or the ground. */
#define SURFACE_INLINE static inline __attribute__((always_inline))   /* each one call into LVGL, as before the seam */
SURFACE_INLINE lv_display_t *surface_display(void) { return lv_display_get_default(); }
SURFACE_INLINE int32_t surface_width(void) { return lv_display_get_horizontal_resolution(NULL); }
SURFACE_INLINE int32_t surface_height(void) { return lv_display_get_vertical_resolution(NULL); }
/* @lv-obj-del UL1 surface_layout: lv_obj_update_layout -> surface_area */
/* @lv-obj-del SF1 surface_room: lv_obj_get_content_coords -> surface_area */
SURFACE_INLINE lv_area_t surface_area(void) { return (lv_area_t) { 0, 0, surface_width() - 1, surface_height() - 1 }; }   /* every layer's room too */

#if LUMILANG_TEST_HOOKS
static unsigned s_frames_asked;   /* test-only: lumilang_frames_asked_debug() */
#endif

/* A frame is owed: the display's refresh timer, which sleeps while nothing is, woken as LVGL's answer to
 * LV_EVENT_REFR_REQUEST wakes it, with no event walked through the display's listeners. */
SURFACE_INLINE void surface_frame_request(void)
{
    lv_display_t *display = surface_display();
    lv_timer_t *refresh = display ? lv_display_get_refr_timer(display) : NULL;
#if LUMILANG_TEST_HOOKS
    s_frames_asked += refresh != NULL;
#endif
    if (refresh) lv_timer_resume(refresh);
}

/* The glass's one dirty-area list is the display's own (inv_areas, inv_p), kept by surface_keep()'s rule. `from`: the
 * deepest record of the shown tree holding the record of every area kept (tree_hider() starts there), none for an area
 * no record made; `joined`: this screen's full list was joined into one box, logged the first time. */
#define SURFACE_NO_RECORD 0xFFFFu
static struct { uint16_t from; bool joined; } s_dirty = { SURFACE_NO_RECORD, false };

/* The kept areas joined with `*area` into the box that holds them all, the list emptied for it. */
/* @cost O(areas) per call; areas <= LV_INV_BUF_SIZE */
static void surface_dirty_as_one(lv_display_t *d, lv_area_t *area)
{
    for (uint16_t kept = 0; kept < d->inv_p; kept++) lv_area_join(area, area, &d->inv_areas[kept]);
    d->inv_p = 0;
}

/* An area inside a kept one is dropped; with every slot taken, first the kept areas another holds go (the same pixels
 * in fewer areas), then, still full, every kept area and the new one join into the box that holds them all, never the
 * whole glass for a change inside one card. Whether the area was kept, `from` then the list's. @req UI-92 */
/* @cost O(areas x areas) per call; areas <= LV_INV_BUF_SIZE */
static bool surface_keep(lv_display_t *d, const lv_area_t *area, uint16_t from)
{
    lv_area_t a = *area;
    for (uint16_t kept = 0; kept < d->inv_p; kept++)
        if (lv_area_is_in(&a, &d->inv_areas[kept], 0)) return false;
    if (d->inv_p >= LV_INV_BUF_SIZE) {
        uint16_t count = 0;
        for (uint16_t one = 0; one < d->inv_p; one++) {
            bool held = lv_area_is_in(&d->inv_areas[one], &a, 0);
            for (uint16_t other = 0; !held && other < d->inv_p; other++)
                held = other != one && lv_area_is_in(&d->inv_areas[one], &d->inv_areas[other], 0) &&
                       (!lv_area_is_in(&d->inv_areas[other], &d->inv_areas[one], 0) || other < one);
            if (!held) d->inv_areas[count++] = d->inv_areas[one];
        }
        d->inv_p = count;
    }
    if (d->inv_p >= LV_INV_BUF_SIZE) {
        surface_dirty_as_one(d, &a);
        if (!s_dirty.joined) LUMILOG(W, 204, "tree POC: more than %u invalid areas at once, joined into one box", (unsigned) LV_INV_BUF_SIZE);
        s_dirty.joined = true;
    }
    s_dirty.from = from;
    d->inv_areas[d->inv_p++] = a;
    return true;
}

/* `area` as lv_inv_area() takes an object's: cut to the glass, on whole bytes across on a 1-bit display, the whole glass
 * on a display that draws full frames (an e-paper), shown to the port, which may round it (LV_EVENT_INVALIDATE_AREA: a
 * DMA chunk, an even window, a strip under rotation), kept with `from` (surface_keep()), and a frame asked for. */
/* @cost O(areas x areas) per call; as surface_keep */
static void surface_mark(const lv_area_t *area, uint16_t from)
{
    lv_display_t *d = surface_display();
    if (!d || !lv_display_is_invalidation_enabled(d)) return;
    lv_area_t glass = surface_area(), a;
    if (!lv_area_intersect(&a, area, &glass)) return;
    if (d->color_format == LV_COLOR_FORMAT_I1) {
        a.x1 &= ~0x7;
        a.x2 |= 0x7;
    }
    if (d->render_mode == LV_DISPLAY_RENDER_MODE_FULL) {
        d->inv_areas[0] = glass;
        d->inv_p = 1;
        s_dirty.from = SURFACE_NO_RECORD;
    } else if (lv_display_send_event(d, LV_EVENT_INVALIDATE_AREA, &a) != LV_RESULT_OK || !surface_keep(d, &a, from)) return;
    surface_frame_request();
}

SURFACE_INLINE void surface_dirty(const lv_area_t *area) { surface_mark(area, SURFACE_NO_RECORD); }
SURFACE_INLINE void surface_dirty_glass(void) { lv_area_t glass = surface_area(); surface_dirty(&glass); }
/* The display's frames held back (e-paper: a burst of keys draws once) or let go. */
SURFACE_INLINE void surface_hold(bool held)
{
    lv_display_t *display = surface_display();
    lv_timer_t *refresh = display ? lv_display_get_refr_timer(display) : NULL;
    if (refresh && held) lv_timer_pause(refresh);
    else if (refresh) lv_timer_resume(refresh);
}
