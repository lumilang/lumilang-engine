#pragma once
/* The text a bound value shows: a string, a number at its binding's step, a text list joined; not the label or text object (lumilang_text.inc). A part of lumilang.c. @req UI-7 @req UI-57 @req UI-132 */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* The decimals a binding's `step` shows (0.5 -> 1, 5 -> 0, 0.250 -> 2), at most six, or -1 with none: read from its
 * written digits, no float. @req UI-7 */
/* @cost O(digits) per call; digits <= 10 (an int32 step) */
static int step_decimals(lumiv_t binding)
{
    lumiv_t written = lumiv_get(binding, LUMIK_STEP);
    unsigned length = 0;
    lumilang_decimal_t step;
    bool negative;
    if (lumiv_type(written) == LUMIN_INT) return luminode_int(written.d, written.h) > 0 ? 0 : -1;
    const char *text = lumiv_type(written) == LUMIN_NUMBER ? luminode_span(written.d, written.h, &length) : NULL;
    if (!text) return -1;
    if (!lumilang_decimal_span(text, length, &step, &negative)) return *text != '-' && memchr(text, '.', length) ? 6 : -1;
    int decimals = step.scale;
    for (uint32_t digits = (uint32_t) step.unscaled; decimals && digits % 10 == 0; digits /= 10) decimals--;
    return negative || !step.unscaled ? -1 : decimals > 6 ? 6 : decimals;
}

/* A number's text at `decimals` (-1: up to four, trailing zeros dropped), as a value string shows it. */
/* @cost O(digits x limbs) per call; digits <= 46, limbs <= 20 */
static void number_text_at(float number, int decimals, char *out, size_t capacity)
{
    char digits[72];
    unsigned length = value_number_text(number, decimals, 0, digits);
    snprintf(out, capacity, "%.*s", (int) length, digits);
}

/* A label's bound text: a value string's result, a string as it is, a number at its binding's `step`; a number the
 * finger drags reads snapped, as a release lands it. @req UI-7 @req UI-57 @req FMT-29 */
/* @cost O(1) per node; bounded: a node's keys, and drag_readout's two parts */
static const char *label_text(const ctx_t *context, lumiv_t value, lumiv_t binding, char *line, size_t capacity, bool *reads)
{
    float number = lumiv_is_num(value) ? lumiv_number(value) : 0.0f;
    bool dragged = lumiv_is_num(value) && drag_readout(context, binding, number, &number);
    if (value_is(binding) && !dragged) return value_text(context, binding, line, capacity, reads);
    if (lumiv_is_str(value)) return lumiv_text(value, line, capacity);
    if (!lumiv_is_num(value)) return NULL;
    number_text_at(number, step_decimals(binding), line, capacity);
    return line;
}
