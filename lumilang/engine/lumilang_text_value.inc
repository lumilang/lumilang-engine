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

/* A number node's text at `decimals` (-1: up to four, trailing zeros dropped), as a value string shows it. */
/* @cost O(digits x limbs) per call; digits <= 46, limbs <= 20 */
static void number_node_text(lumiv_t value, int decimals, char *out, size_t capacity)
{
    char digits[72];
    unsigned length = value_number_text(lumiv_number(value), decimals, 0, digits);
    snprintf(out, capacity, "%.*s", (int) length, digits);
}

/* A number at its binding's `step`; a dragged value reads snapped while the finger is down. @req UI-57 */
/* @cost O(digits x limbs) per call; digits <= 46, limbs <= 20 */
static const char *number_text_of(const ctx_t *context, lumiv_t value, lumiv_t binding, char *number, size_t capacity)
{
    int decimals = step_decimals(binding);
    if (!drag_readout(context, binding, value, number, capacity)) {
        number_node_text(value, decimals, number, capacity);
    } else if (decimals >= 0) {
        char digits[72];
        unsigned length = value_number_text(number_of_text(number, (unsigned) strlen(number)), decimals, 0, digits);
        snprintf(number, capacity, "%.*s", (int) length, digits);
    }
    return number;
}

/* A label's bound text: a string as it is, a number at its binding's `step` -
 * a dragged value reads snapped while the finger is down. @req UI-7 @req UI-57 */
/* @cost O(1) per node; bounded: a node's keys */
static const char *label_text(const ctx_t *context, lumiv_t value, lumiv_t binding, char *line, size_t capacity, bool *reads)
{
    if (value_is(binding)) {   /* @req FMT-29 */
        lumiv_t key = s_drag.obj ? bound(context, binding) : lumiv_none();   /* a lone key reads its snapped drag */
        if (lumiv_is_num(key) && drag_readout(context, binding, key, line, capacity)) return line;
        return value_text(context, binding, line, capacity, reads);
    }
    if (lumiv_is_str(value)) return lumiv_text(value, line, capacity);
    return lumiv_is_num(value) ? number_text_of(context, value, binding, line, capacity) : NULL;
}
