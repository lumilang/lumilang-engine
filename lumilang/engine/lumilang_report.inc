#pragma once
/* An event reported to the host: its listener, whether its document shipped with the host, and the report every verb and value goes through. A part of lumilang.c. @req PLG-92 @req SEC-20 */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* NULL in lumilang-render/, where the harness reads @@FEV off the console. */
static lumilang_event_cb_t s_event_cb;

void lumilang_on_event(lumilang_event_cb_t cb)
{
    s_event_cb = cb;
}

/* Whether the document whose tree `root` is (NULL or the screen: the screen's) shipped with the host
 * (lumilang_load_local()); a sheet's tree is rooted on the container its slot holds. Every event says so; what a verb may
 * do is the host's. @req SEC-20 */
/* @lv-obj-del FC1 built_locally.arm: lv_obj_get_parent -> built_locally */
/* @cost O(sheets) per emit; sheets = LUMILANG_LAYERS */
static bool built_locally(const lv_obj_t *root)
{
    for (int slot = 0; root && slot < LUMILANG_LAYERS; slot++)
        if (s_sheets[slot].at == root) return s_sheets[slot].p.local;
    return s_doc_local;
}

/* A verb's event, to lumilang_on_event()'s listener. */
/* @cost O(sheets) per emit; as built_locally */
static void verb_report(const lv_obj_t *object, const char *verb, const char *from)
{
    if (s_event_cb)
        s_event_cb(&(lumilang_event_t) { .kind = LUMILANG_EVENT_VERB, .verb = verb, .from = from, .local = built_locally(object) });
}

/* One gesture, one callback: a valued report never also calls the verb one,
 * or a plugin publishes the gesture twice. @req PLG-92 */
/* @cost O(sheets) per emit; as built_locally */
static void lumiev_report(const lv_obj_t *object, const char *verb, const char *from, const double *value)
{
    char val[32] = "";
    if (value) snprintf(val, sizeof val, ",\"value\":%.6g", *value);
    printf("@@FEV {\"verb\":\"%s\",\"from\":\"%s\"%s}\n", verb, from, val);
    fflush(stdout);
    if (s_event_cb) {
        lumilang_event_t event = { .kind = value ? LUMILANG_EVENT_VALUE : LUMILANG_EVENT_VERB, .verb = verb, .from = from,
                                .value = value ? *value : 0.0, .local = built_locally(object) };
        s_event_cb(&event);
    }
#if PANEL_PYTHON
    if (s_python_hook && !s_python_emitting && verb[0]) s_python_hook(PYTHON_VERB, verb);   /* its writes redraw inside this event, as a tap's `set` does */
#endif
}
