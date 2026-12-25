#pragma once
/* The `set` action: a tap writes local keys, and an `emit` beside it reports them. A part of lumilang.c. @req UI-57 */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* One literal as JSON text; false for anything else. */
static bool literal_text(lumiv_t v, char *out, size_t cap)
{
    if (lumiv_is_num(v)) { snprintf(out, cap, "%.6g", lumiv_dbl(v)); return true; }
    if (lumiv_type(v) == LUMIN_TRUE || lumiv_type(v) == LUMIN_FALSE) {
        snprintf(out, cap, "%s", lumiv_is_true(v) ? "true" : "false");
        return true;
    }
    unsigned len = 0;
    const char *s = lumiv_is_str(v) ? lumiv_span(v, &len) : NULL;
    if (!s || len + 3 > cap || memchr(s, '"', len) || memchr(s, '\\', len)) return false;
    snprintf(out, cap, "\"%.*s\"", (int) len, s);
    return true;
}

/* A `set` key of scope `fs` as the written-out document spells it, into `out`; false when it does not fit. @req UI-58 */
static bool set_key(uint16_t fs, const char *k, unsigned klen, char *out, size_t cap)
{
    return lumis_compose(s_scopes_owned, LUMIS_INDEX(fs), LUMIS_KEY, k, klen, out, cap) >= 0;
}

/* One `set` expression read against the state as it is now; false when it does not resolve to a finite number. */
/* @cost O(program) per expression; as value_number */
static bool set_value(const ctx_t *context, lumiv_t value, double *number)
{
    float read = 0.0f;
    /* a tapped repeat instance's `i` and `total` (UI-51); a direct repeat_numbers() call un-inlines it from every build read */
    bool known = value_number(context, value, repeat_i_of(context), repeat_total_of(context), &read, NULL);
    *number = number_to_double(read);
    if (known && *number > -1e9 && *number < 1e9)   /* to 4 decimals: the Q16 step 299.4 - 300 lands on prints as -0.6 */
        *number = (*number < 0 ? -floor(-*number * 10000.0 + 0.5) : floor(*number * 10000.0 + 0.5)) / 10000.0;   /* llround() without its libm member */
    return known && isfinite(*number);
}

/* Every expression of one action, read before any of its keys is written, one per key the store holds; a set never
 * runs inside another, so one copy serves. @req FMT-16 */
static struct { double number[LUMILANG_SET_KEYS]; uint16_t known; } s_set_before;
_Static_assert(LUMILANG_SET_KEYS <= 16, "s_set_before.known has a bit per key");

#if LUMILANG_TEST_COUNTERS
static uint32_t s_set_writes;
uint32_t lumilang_set_debug_writes(void) { return s_set_writes; }
#endif

/* Each expression of `set` read into s_set_before, all against the state before the action. */
/* @cost O(keys x instr) per action; keys <= LUMILANG_SET_KEYS, instr <= 64 (set_value() evaluates each) */
static void set_read_before(const ctx_t *context, lumiv_t set)
{
    s_set_before.known = 0;
    int index = 0;
    LUMIV_FOREACH(value, set) {
        if (index == LUMILANG_SET_KEYS) break;
        if (lumiv_is_expr_binding(value) && set_value(context, value, &s_set_before.number[index]))
            s_set_before.known |= (uint16_t) (1u << index);
        index++;
    }
}

/* Value `index` of the action as JSON text: its expression as read before the action, or its literal. */
static bool set_text(lumiv_t value, int index, char *out, size_t cap)
{
    if (!lumiv_is_expr_binding(value)) return literal_text(value, out, cap);
    if (!(s_set_before.known >> index & 1u)) return false;
    snprintf(out, cap, "%.6g", s_set_before.number[index]);
    return true;
}

/* Each key of `set`, composed in `context`'s scopes, with its value as read before the action: written to the screen's
 * local keys, or appended to `json` as `,"key":value` when one is given. The length appended. @req FMT-16 */
/* @cost O(keys x instr + keys x locals) per action; keys <= LUMILANG_SET_KEYS, past them dropped; as set_read_before and local_put */
static size_t set_keys(const ctx_t *context, lumiv_t set, char *json, size_t cap)
{
    set_read_before(context, set);
    char text[LUMILANG_LOCAL_SHORT], key[LUMILANG_LOCAL_KEY];
    size_t length = 0;
    int index = 0;
    LUMIV_FOREACH(value, set) {
        unsigned key_length = 0;
        const char *name = luminode_key_span(value.d, value.h, &key_length);
        if (index == LUMILANG_SET_KEYS) {
            LUMILOG(W, 164, "set: '%.*s' is past the %d keys one action writes; dropped", (int) key_length, name ? name : "",
                 LUMILANG_SET_KEYS);
            continue;
        }
        if (!name || lumis_compose(context->scopes, LUMIS_INDEX(set.s), LUMIS_KEY, name, key_length, key, sizeof key) < 0
            || !set_text(value, index, text, sizeof text))
            LUMILOG(W, 64, "set: '%.*s' is not a number, a boolean, a short plain string or an expression that resolves",
                 (int) key_length, name ? name : "");
        else if (json) length += (size_t) snprintf(json + length, cap - length, ",\"%s\":%s", key, text);
        else if (local_put(key, (unsigned) strlen(key), text, false)) LUMILANG_COUNT(s_set_writes++);
        index++;
    }
    return length;
}

/* Each key of the screen document's `set`, its expressions read in `context` (a tapped repeat instance's `i`, `total`
 * and `binding` names with them), written locally, the screen redrawn. @req FMT-16 @req UI-51 */
/* @cost O(keys x instr + keys x locals + fp x names + groups x shapes x ptx x instr) per action; as set_keys, then local_repaint()'s patch, as local_patch */
static void set_write_in(const ctx_t *context, lumiv_t set)
{
    set_keys(context, set, NULL, 0);
    local_repaint(false, false);
}

/* Each key of the screen document's `set` at `h`, scope `fs`, read against the state alone (a swipe, a drag's threshold). */
/* @cost O(keys x instr + keys x locals + fp x names + groups x shapes x ptx x instr) per action; as set_write_in */
static void set_write(uint16_t h, uint16_t fs)
{
    ctx_t context = screen_ctx(fs);
    set_write_in(&context, lumiv_at_scope(s_doc_owned, h, fs));
}

/* An `emit` beside a `set` reports each number it wrote, `from` its key, as `on.drag-end` does, once every key is
 * written; false when it wrote none. @req UI-57 @req FMT-16 */
/* @cost O(keys x depth x sheets) per tap; keys <= 48 an object's, as lumiev_report */
static bool set_reported(uint16_t h, uint16_t fs, const char *verb)
{
    bool any = false;
    LUMIV_FOREACH(v, lumiv_at_scope(s_doc_owned, h, fs)) {
        unsigned klen = 0;
        const char *k = luminode_key_span(v.d, v.h, &klen);
        char key[LUMILANG_NAME_LENGTH];
        lumiv_t now = k && set_key(fs, k, klen, key, sizeof key) ? local_get(key, (unsigned) strlen(key)) : lumiv_none();
        if (!lumiv_is_num(now)) continue;
        double num = lumiv_dbl(now);
        if (verb) lumiev_report(NULL, verb, key, &num);
        any = true;
    }
    return any;
}

/* A claimed swipe's `set` (the set's handle, its scope in the high 16 bits), written as a
 * tap's, once per committed stroke and never queued; true when `verb`
 * reported what it wrote. @req UI-53 @lumilang-cap swipe_set */
/* @cost O(keys + fp x names + groups x shapes x ptx x instr) per stroke; as set_write, set_reported */
static bool swipe_set(uintptr_t ud, const char *verb)
{
    uint16_t fs = (uint16_t) (ud >> 16);
    if (s_doc_owned) set_write((uint16_t) ud, fs);
    return s_doc_owned && verb && set_reported((uint16_t) ud, fs, verb);
}
