#pragma once
/* A document's top-level `script`, run by the python capability: started once its document is up,
 * stopped when another replaces it; its writes are a tap's `set`, its verbs a tap's emits. Experimental.
 * A part of lumilang.c. @req PLG-102 @lumilang-cap python if PANEL_PYTHON */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

static lv_timer_t *s_python_timer;

/* A top-level key as the script reads it: the device's own value first, then the server's. */
/* @cost O(keys) per lookup; keys = the keys the document wrote and the state's top-level names */
static lumiv_t python_value(const char *key)
{
    unsigned key_length = (unsigned) strlen(key);
    lumiv_t value = local_get(key, key_length);
    if (!lumiv_ok(value))
        value = lumiv_get_name(s_state_owned ? lumiv_of(s_state_owned, luminode_root(s_state_owned)) : lumiv_none(), key, key_length);
    return value;
}

/* @cost O(keys) per get, as python_value */
static bool python_get(const char *key, cap_python_value_t *out)
{
    lumiv_t value = python_value(key);
    memset(out, 0, sizeof *out);
    if (lumiv_is_num(value)) {
        out->kind = CAP_PYTHON_NUMBER;
        out->number = lumiv_dbl(value);
    } else if (lumiv_is_bool(value)) {
        out->kind = CAP_PYTHON_TRUTH;
        out->truth = lumiv_is_true(value);
    } else if (lumiv_is_str(value) && luminode_str_copy(value.d, value.h, out->text, sizeof out->text) >= 0) {
        out->kind = CAP_PYTHON_TEXT;
    } else if (lumiv_ok(value)) {
        out->kind = CAP_PYTHON_UNREADABLE;
    }
    return out->kind != CAP_PYTHON_NONE;
}

/* A string's text past the 23 bytes python_get lends: its length, or with no buffer the raw bytes that bound it. */
/* @cost O(keys + len) per get; as python_value, len = the string's bytes */
static size_t python_get_text(const char *key, char *out, size_t room)
{
    lumiv_t value = python_value(key);
    unsigned raw = 0;
    if (!lumiv_is_str(value) || !lumiv_span(value, &raw)) return (size_t) -1;
    if (!out) return raw;
    int length = luminode_str_copy(value.d, value.h, out, room);
    return length < 0 ? (size_t) -1 : (size_t) length;
}

/* A script writes nothing while the screen up is the host's own. @req SEC-32 */
/* @cost O(local) per write; local = the keys the document wrote, plus local_put's reparse */
static bool python_set(const char *key, const char *literal)
{
    if (!s_doc_owned || s_doc_local) return false;
    unsigned length = (unsigned) strlen(key);
    bool fresh = !local_find(key, length);
    if (fresh && s_local_scripted >= LUMILANG_LOCAL_SCRIPT_KEYS) {
        LUMILOG(E, 238, "a script writes %d keys at most: one more is not written", LUMILANG_LOCAL_SCRIPT_KEYS);   /* no key named, UI-57 */
        cap_python_no_memory(key);
        return false;
    }
    s_local_batched = true;
    bool stored = local_put(key, length, literal, false);
    s_local_batched = false;
    if (stored && fresh) {
        local_find(key, length)->scripted = true;
        s_local_scripted++;
    }
    if (!stored && s_local_no_memory) cap_python_no_memory(key);
    return stored;
}

/* @cost O(fp x names + groups x shapes x ptx x instr) per handler; as local_patch */
static void python_redraw(void)
{
    if (s_local_stale) local_reparse();
    local_repaint(false, false);
}

/* Upstream as a tap's emit, from "script"; never back into the script. */
/* @cost O(depth x sheets) per emit; as lumiev_report */
static void python_emit(const char *verb, const double *value)
{
    s_python_emitting = true;
    lumiev_report(NULL, verb, "script", value);
    s_python_emitting = false;
}

static uint32_t python_now(void)
{
    return lv_tick_get();
}

_Static_assert(CAP_PYTHON_WRITES_MAX <= LUMILANG_LOCAL_SCRIPT_KEYS, "a handler never queues keys the renderer would refuse");
static const cap_python_host_t PYTHON_HOST = { python_get, python_set, python_redraw, python_emit, python_now, python_get_text };

/* The script's timer set to sleep until the earliest every() is due, and a new on_frame() given a frame. @req PLG-182 */
static void python_aim(void)
{
    uint32_t now = lv_tick_get(), wait = 0;
    bool frame = false;
    if (!cap_python_due(now, &wait, &frame)) {
        lv_timer_pause(s_python_timer);
    } else {
        lv_timer_set_period(s_python_timer, wait);
        lv_timer_reset(s_python_timer);
        lv_timer_resume(s_python_timer);
    }
    if (frame) surface_frame_request();
}

static void python_tick(lv_timer_t *timer)
{
    (void) timer;
    cap_python_tick(lv_tick_get());
    python_aim();
}

/* After every call into the script. */
static void python_arm(void)
{
    if (!s_python_timer) s_python_timer = lv_timer_create(python_tick, 0, NULL);
    python_aim();
}

static void python_stop(void)
{
    cap_python_stop();
    if (s_python_timer) lv_timer_pause(s_python_timer);
}

/* The new document's script, read out of its tree and decoded; nothing when it has none. */
/* @cost O(len + members) per document; len = the script's bytes (<= CAP_PYTHON_SOURCE_MAX), members = the root's */
static void python_start_pending(void)
{
    if (!s_python_pending) return;
    s_python_pending = false;
    lumiv_t script = lumiv_get_name(lumiv_of(s_doc_owned, luminode_root(s_doc_owned)), "script", 6);
    if (!lumiv_ok(script)) return;
    unsigned raw = 0;
    if (!lumiv_is_str(script) || !lumiv_span(script, &raw)) {
        LUMILOG(W, 121, "script: not a string, not run");
        return;
    }
    if (!cap_python_ready()) {
        LUMILOG(W, 122, "script: no python heap on this panel, not run");
        return;
    }
    char *source = luminode_mem(NULL, (size_t) raw + 1, true);
    int length = source ? luminode_str_copy(script.d, script.h, source, (size_t) raw + 1) : -1;
    if (length < 0) LUMILOG(W, 123, "script: %u bytes found no memory to decode into, not run", raw);
    else if (cap_python_start(source, (size_t) length)) python_arm();
    free(source);
}

static void python_verb(const char *verb)
{
    if (cap_python_verb(verb)) python_arm();
}

/* @cost O(len + members) per document, as python_start_pending */
static void python_event(python_event_t event, const char *verb)
{
    if (event == PYTHON_STOP) python_stop();
    else if (event == PYTHON_START) python_start_pending();
    else if (event == PYTHON_FRAME) {
        if (cap_python_frame(lv_tick_get())) python_arm();
    } else python_verb(verb);
}

#if PANEL_DEV_PYTHON || PANEL_PYTHON_SESSION
/* ------------------------------- a session's lumilang.render() and lumilang.document(), an installed app's too -- @req DEV-49 @req APP-21 */
#include "cap_python_dev.h"

typedef struct { char *out; size_t used, room; } python_doc_sink_t;

static bool python_doc_piece(void *context, const char *piece, size_t length)
{
    python_doc_sink_t *sink = context;
    if (sink->used + length + 1 > sink->room) return false;
    memcpy(sink->out + sink->used, piece, length);
    sink->used += length;
    sink->out[sink->used] = '\0';
    return true;
}

/* `tree` as compact JSON in a buffer of luminode_mem's (PSRAM where there is some); NULL for none or no room. */
static char *python_doc_text(const luminode_doc_t *tree, size_t room)
{
    char *text = tree ? luminode_mem(NULL, room, true) : NULL;
    python_doc_sink_t sink = { text, 0, room };
    if (text && !luminode_write(tree, python_doc_piece, &sink)) {
        free(text);
        text = NULL;
    }
    return text;
}

/* lumilang_load(), as a pushed document takes, held stricter than a push: a node type or a property the renderer does not
 * know refuses the document too (the panel carries no lumilangcheck; this is the part of it the renderer can tell), and
 * the screen before it is put back. A document that does not parse is refused before the glass is touched (DEV-9). */
/* @cost O(trees x nodes x (classes + len + entries x tracks x entries x sets) + len + nodes x (cls x keys + pts x count x instr)) per lumilang.render(); as lumilang_load, twice when the screen before is put back*/
static bool python_dev_load(const char *document, const char *state, char *why, size_t room)
{
    char *before = lumilang_doc_id() ? python_doc_text(s_doc_owned, CAP_PYTHON_DEV_DOC_MAX) : NULL;
    char *before_state = before ? python_doc_text(s_state_owned, CAP_PYTHON_DEV_STATE_MAX) : NULL;
    lumilang_report_t report;
    memset(&report, 0, sizeof report);
    uint64_t fingerprint_up = s_doc_fingerprint;
    s_doc_fingerprint = 0;   /* built anew, never patched: a patch keeps what lumilang.set() and taps wrote */
    lumilang_err_t loaded = lumilang_load(document, state, &report);
    if (loaded != LUMILANG_OK) s_doc_fingerprint = fingerprint_up;
    bool strict = loaded == LUMILANG_OK && !report.unknown_types && !report.ignored_props;
    if (loaded != LUMILANG_OK && report.err_line)
        snprintf(why, room, "lumilang_load refused it (%s) at line %d, column %d", lumilang_err_name(loaded), report.err_line, report.err_col);
    else if (loaded != LUMILANG_OK)
        snprintf(why, room, "lumilang_load refused it (%s); the panel log names the rule", lumilang_err_name(loaded));
    else if (!strict)
        snprintf(why, room, "%d unknown node type(s) and %d unknown propert(ies), named in the panel log; %s",
                 report.unknown_types, report.ignored_props,
                 before ? "the previous screen is back" : "no document was up before it, so it stays");
    if (loaded == LUMILANG_OK && !strict && before) {
        lumilang_report_t again;
        lumilang_load(before, before_state, &again);
    }
    free(before);
    free(before_state);
#if PANEL_PYTHON_SESSION
    python_arm();   /* the load stopped the timer an app runs on */
#endif
    return strict;
}

/* The retained tree of the document up, as compact JSON. */
static long python_dev_document(char *out, size_t room)
{
    if (!s_doc_owned || !lumilang_doc_id()) return 0;
    python_doc_sink_t sink = { out, 0, room };
    return luminode_write(s_doc_owned, python_doc_piece, &sink) ? (long) sink.used : -1;
}

static const cap_python_dev_renderer_t PYTHON_DEV_RENDERER = { python_dev_load, python_dev_document };

#endif
/* Before the first announce; false leaves `python` out of it. */
bool lumilang_python_up(void)
{
    s_python_hook = python_event;
#if PANEL_DEV_PYTHON || PANEL_PYTHON_SESSION
    cap_python_dev_renderer(&PYTHON_DEV_RENDERER);
#endif
    return cap_python_up(&PYTHON_HOST);
}
