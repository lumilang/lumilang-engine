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

/* lv_map() with its difference and product in 64 bits: its (value - in_min) * (out_max - out_min) wraps int32 past a few million. @req SEC-22 */
static int32_t native_value_map(int32_t value, int32_t in_min, int32_t in_max, int32_t out_min, int32_t out_max)
{
    if (in_max == in_min) return out_min;
    bool rising = in_max > in_min;
    if (rising ? value >= in_max : value <= in_max) return out_max;
    if (rising ? value <= in_min : value >= in_min) return out_min;
    return (int32_t) (((int64_t) value - in_min) * ((int64_t) out_max - out_min) / ((int64_t) in_max - in_min) + out_min);
}
