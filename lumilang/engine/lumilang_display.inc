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

/* The schema's `size` maximum, restated: a bound or computed size, a millimetre count, or a document that skipped
 * lumilangcheck may say anything, and LUMILANG_PX's multiply must never overflow. @req SEC-22 */
#define LUMILANG_SIZE_MAX 4096

/* `v` held in [lo, LUMILANG_SIZE_MAX] (NaN is lo), counted and logged when it had to be. */
static double size_in_range(double v, int32_t lo)
{
    if (v >= lo && v <= LUMILANG_SIZE_MAX) return v;
    double held = v > LUMILANG_SIZE_MAX ? LUMILANG_SIZE_MAX : lo;
    s_guard.sizes_clamped++;
    LUMILOG(W, 129, "a size or length of %.0f px is outside %d..%d: %d used", v != v ? 0.0 : v, (int) lo, LUMILANG_SIZE_MAX,
         (int) held);
    return held;
}

/* size_in_range() of a whole number: a double only when it is held. */
static int32_t size_in_range_int(int32_t v, int32_t lo)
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
