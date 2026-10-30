#pragma once
/* The text a bound value shows: a string, a number at its binding's step, a text list joined; not the label or text object (lumilang_text.inc). A part of lumilang.c. @req UI-7 @req UI-57 @req UI-132 */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* The decimals a binding's `step` shows (0.5 -> 1, 5 -> 0), or -1 with none: the first of up to six that leaves it
 * whole within 1e-9. @req UI-7 */
static int step_decimals(lumiv_t binding)
{
    lumiv_t written = lumiv_get(binding, LUMIK_STEP);
    double step = lumiv_is_num(written) ? lumiv_dbl(written) : 0.0;
    if (!(step > 0.0) || !isfinite(step)) return -1;
    int decimals = 0;
    for (; decimals < 6; decimals++, step *= 10.0) {
        double nearest = step;   /* round(step): step is whole from 2^52 on */
        if (step < 4503599627370496.0) {
            nearest = (double) (int64_t) step;
            if (step - nearest >= 0.5) nearest += 1.0;
        }
        if (fabs(step - nearest) <= 1e-9 * (step > 1.0 ? step : 1.0)) break;
    }
    return decimals;
}

/* A number at `decimals` decimals, or its shortest decimal when `decimals` < 0. */
static void number_at_decimals(double value, int decimals, char *text, size_t capacity)
{
    if (decimals < 0) { snprintf(text, capacity, "%.6g", value); return; }
    if (lumilang_decimal_text(value, decimals, text, capacity)) return;
    snprintf(text, capacity, "%.*f", decimals, value);
    if (text[0] == '-' && !text[1 + strspn(text + 1, "0.")]) memmove(text, text + 1, strlen(text));
}

/* A text list's longest line and part count: past either, the rest is dropped and logged, never silent. @req UI-132 */
#define TEXT_LIST_MAX   128
#define TEXT_LIST_PARTS 8
#define TEXT_LIST_NUMBER_MAX 24   /* one formatted number's scratch, below */
/* joined_text() refuses a buffer under this, since a number copies in past TEXT_LIST_MAX bytes; callers pass LUMILANG_TEXT_MAX. */
_Static_assert(LUMILANG_TEXT_MAX >= TEXT_LIST_MAX + TEXT_LIST_NUMBER_MAX,
               "LUMILANG_TEXT_MAX is under the room joined_text() needs, so every text list would read empty");

/* A number at its binding's `step`; a dragged value reads snapped while the finger is down. @req UI-57 */
/* @cost O(1) per call; bounded: the drag's axes */
static const char *number_text(const ctx_t *context, double value, lumiv_t binding, char *number, size_t capacity)
{
    int decimals = step_decimals(binding);
    if (drag_readout(context, binding, value, number, capacity)) {
        if (decimals < 0) return number;
        value = text_number(number, (unsigned) strlen(number));
    }
    number_at_decimals(value, decimals, number, capacity);
    return number;
}

/* `digits` zero-fills the whole-number part of the number in `number` to that many. */
static void list_digits(char *number, size_t capacity, int digits)
{
    char *whole = number + (number[0] == '-');
    size_t run = strspn(whole, "0123456789"), length = strlen(number);
    if (digits <= (int) run || length + (size_t) digits - run >= capacity) return;
    memmove(whole + digits - (int) run, whole, length - (size_t) (whole - number) + 1);
    memset(whole, '0', (size_t) digits - run);
}

/* A part's number as text in `number`, or NULL; a state string is left where it is, in `*string`. */
/* @cost O(texts + instr) per part; as expr_binding_eval */
static const char *list_part_number(const ctx_t *context, lumiv_t part, char *number, size_t capacity, bool *reads, lumiv_t *string)
{
    double value = 0;
    bool known = false;
    if (lumiv_is_expr_binding(part)) {
        bool computed = false;
        known = expr_binding_eval(context, part, repeat_i_of(context), repeat_total_of(context), &value, &computed);
        *reads |= computed;
    } else {
        *reads |= state_binding(part);
        known = bound_group(context, part, &value);
        lumiv_t read = known ? lumiv_none() : bound(context, part);
        if (lumiv_is_str(read)) *string = read;
        if (lumiv_is_num(read)) return number_text(context, lumiv_dbl(read), part, number, capacity);
    }
    if (!known || !isfinite(value)) return NULL;
    number_at_decimals(value, step_decimals(part), number, capacity);
    return number;
}

/* A text list joined: its strings, and its keys and expressions as a bound number or string reads, in at most
 * TEXT_LIST_MAX bytes; `reads` is set when a part reads state. A value is cut on a whole character, one that does not
 * decode into the caller's spare room is left out, and either is logged. @req UI-132 */
/* @cost O(parts x (texts + instr)) per call; parts <= TEXT_LIST_PARTS, bytes <= TEXT_LIST_MAX */
static const char *joined_text(const ctx_t *context, lumiv_t list, char *line, size_t capacity, bool *reads)
{
    bool ignored = false, cut = false;
    size_t used = 0;
    int parts = 0;
    bool kept = s_keep_compile;
    if (!reads) reads = &ignored;
    if (capacity < TEXT_LIST_MAX + TEXT_LIST_NUMBER_MAX) return "";
    line[0] = '\0';
    s_keep_compile = true;
    LUMIV_FOREACH(part, list) {
        char number[TEXT_LIST_NUMBER_MAX];
        lumiv_t string = lumiv_is_str(part) ? part : lumiv_none();
        const char *shown = NULL;
        int length = 0;
        if (++parts > TEXT_LIST_PARTS) { cut = true; break; }
        if (lumiv_is_obj(part)) {
            shown = list_part_number(context, part, number, sizeof number, reads, &string);
            if (shown) list_digits(number, sizeof number, clampi(lumiv_int(lumiv_get(part, LUMIK_DIGITS), 0), 0, 10));
        }
        if (lumiv_is_str(string)) {
            length = luminode_str_copy(string.d, string.h, line + used, capacity - used);
        } else if (shown) {
            length = (int) strlen(shown);
            memcpy(line + used, shown, (size_t) length + 1);
        }
        if (length < 0) {
            length = 0;
            cut = true;
        } else if (used + (size_t) length > TEXT_LIST_MAX) {
            length = (int) (TEXT_LIST_MAX - used);
            while (length && ((unsigned char) line[used + (size_t) length] & 0xC0) == 0x80) length--;
            cut = true;
        }
        used += (size_t) length;
        line[used] = '\0';
    }
    s_keep_compile = kept;
    if (cut) LUMILOG(W, 166, "a text list holds at most %d parts and %d bytes: the rest is dropped", TEXT_LIST_PARTS, TEXT_LIST_MAX);
    return line;
}

/* A label's bound text: a string as it is, a number at its binding's `step` -
 * a dragged value reads snapped while the finger is down. @req UI-7 @req UI-57 */
/* @cost O(1) per node; bounded: a node's keys */
static const char *label_text(const ctx_t *context, lumiv_t value, lumiv_t binding, char *line, size_t capacity, bool *reads)
{
    if (lumiv_is_str(value)) return lumiv_text(value, line, capacity);
    if (lumiv_is_arr(value)) return joined_text(context, value, line, capacity, reads);
    return lumiv_is_num(value) ? number_text(context, lumiv_dbl(value), binding, line, capacity) : NULL;
}
