/* The eases and press look every control record shares, and the value map arcs use. A part of lumilang.c. @req UI-124 */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* The eases and the press look the kinds share, as lv_theme_default gave them; LumiLang's own numbers now. */
enum {
    NATIVE_EASE_MS = 80,          /* transition_normal: into a state */
    NATIVE_EASE_BACK_DELAY = 70,  /* transition_delayed: back out of it, after this */
    NATIVE_DARKEN = 35,           /* pressed: black over the object and its children */
};

/* lv_map(), exact in 32 bits for ends within +-2^30 (bound ranges hold them to +-BOUND_END_STEPS). @req SEC-22 @req FMT-30 */
static int32_t native_value_map(int32_t value, int32_t in_min, int32_t in_max, int32_t out_min, int32_t out_max)
{
    int32_t range = in_max - in_min, offset = value - in_min;
    if (!range) return out_min;
    if (range < 0) range = -range, offset = -offset;   /* a falling range: both negated, the same truncated quotient */
    if (offset >= range) return out_max;
    if (offset <= 0) return out_min;
    bool rising = out_max >= out_min;   /* trunc(span x offset / range) is the span's sign times the share of its size */
    uint32_t share = lumim_share_of(rising ? (uint32_t) out_max - (uint32_t) out_min : (uint32_t) out_min - (uint32_t) out_max, (uint32_t) offset, (uint32_t) range);
    return (int32_t) (rising ? (uint32_t) out_min + share : (uint32_t) out_min - share);
}
