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

/* A report waiting for the host, a copy of all it names. */
typedef struct report {
    struct report *next;
    lumilang_event_t event;   /* its verb, from and text point into `strings` */
    bool script;           /* its verb goes to a script's on() as well */
    char strings[];
} report_t;
#define REPORTS_WAITING_MAX 64   /* one input raises one report a key its `set` writes, LUMILANG_SET_KEYS at most; a script's loop of emits ends here */
static report_t *s_reports;      /* oldest first */
static uint8_t s_reports_held;   /* the entry points running that deliver as they return */

/* The host's callback and a script's handler may load, patch or close anything, so they run only where engine code
 * holds no pointer into a screen: as an input call returns, else from lv_async_call(). @req SEC-28 */
/* @cost O(waiting x len) per call; waiting <= REPORTS_WAITING_MAX */
static void reports_deliver(void *unused)
{
    (void) unused;
    while (s_reports && !s_reports_held) {
        report_t *report = s_reports;
        s_reports = report->next;   /* off the list first: the callback's own input delivers from here on */
        if (s_event_cb) s_event_cb(&report->event);
#if PANEL_PYTHON
        if (report->script && s_python_hook) s_python_hook(PYTHON_VERB, report->event.verb);   /* its writes redraw at once, as a tap's `set` does */
#endif
        for (volatile char *byte = report->event.secret ? (volatile char *) report->event.text : NULL; byte && *byte; byte++) *byte = 0;
        free(report);
    }
}

static void reports_hold(void) { s_reports_held++; }

/* @cost O(waiting x len) per call; as reports_deliver */
static void reports_release(void)
{
    if (!--s_reports_held) reports_deliver(NULL);
}

_Static_assert(offsetof(lumilang_event_t, from) == offsetof(lumilang_event_t, verb) + sizeof(char *) && offsetof(lumilang_event_t, text) == offsetof(lumilang_event_t, verb) + 2 * sizeof(char *),
               "report_add() reads verb, from and text as an array");

/* `event` for the host's callback and, with `script`, its verb for a script's: copied, delivered later. @req SEC-28 */
/* @cost O(len + waiting) per report; waiting <= REPORTS_WAITING_MAX */
static void report_add(const lumilang_event_t *event, bool script)
{
    if (!s_event_cb && !script) return;
    report_t **end = &s_reports;
    unsigned waiting = 0;
    for (; *end; end = &(*end)->next) waiting++;
    const char *const *source = &event->verb;
    size_t bytes = 0;
    for (unsigned field = 0; field < 3; field++) bytes += source[field] ? strlen(source[field]) + 1 : 0;
    report_t *added = waiting < REPORTS_WAITING_MAX ? malloc(sizeof *added + bytes) : NULL;   /* not lumilang_malloc(): the document's reserve drops no tap */
    if (!added) {
        LUMILOG(W, 233, "'%s' is not reported: %u reports wait, or no memory for one more", event->verb, waiting);
        return;
    }
    memcpy(&added->event, event, sizeof *event);
    added->script = script;
    added->next = NULL;
    const char **copy = &added->event.verb;
    char *into = added->strings;
    for (unsigned field = 0; field < 3; field++) {
        if (!copy[field]) continue;
        size_t length = strlen(copy[field]) + 1;
        copy[field] = memcpy(into, copy[field], length);
        into += length;
    }
    *end = added;
    if (!s_reports_held) lv_async_call(reports_deliver, NULL);   /* raised by a clock of LumiLang's own: no input to return from */
}

/* Whether document `doc` (NULL or the screen's: the screen's) shipped with the host (lumilang_load_local()); a layer's
 * says its own sheet slot's. Every event says so; what a verb may
 * do is the host's. @req SEC-20 */
/* @lv-obj-del FC1 built_locally.arm: lv_obj_get_parent -> built_locally */
/* @cost O(sheets) per emit; sheets = LUMILANG_LAYERS */
static bool built_locally(const luminode_doc_t *doc)
{
    const struct sheet_slot *sheet = sheet_of(doc);
    return sheet ? sheet->p.local : s_doc_local;
}

/* A verb's event, to lumilang_on_event()'s listener. */
/* @cost O(sheets + len + waiting) per emit; as built_locally and report_add */
static void verb_report(const luminode_doc_t *doc, const char *verb, const char *from)
{
    report_add(&(lumilang_event_t) { .kind = LUMILANG_EVENT_VERB, .verb = verb, .from = from, .local = built_locally(doc) }, false);
}

/* One gesture, one callback: a valued report never also calls the verb one,
 * or a plugin publishes the gesture twice. @req PLG-92 */
/* @cost O(sheets + len + waiting) per emit; as built_locally and report_add */
static void lumiev_report(const luminode_doc_t *doc, const char *verb, const char *from, const double *value)
{
    char val[32] = "";
    if (value) snprintf(val, sizeof val, ",\"value\":%.6g", *value);
    printf("@@FEV {\"verb\":\"%s\",\"from\":\"%s\"%s}\n", verb, from, val);
    fflush(stdout);
    bool script = false, local = built_locally(doc);
#if PANEL_PYTHON
    script = s_python_hook && !s_python_emitting && verb[0];
    if (s_python_emitting) local = false;   /* a script never speaks for the host @req SEC-32 */
#endif
    report_add(&(lumilang_event_t) { .kind = value ? LUMILANG_EVENT_VALUE : LUMILANG_EVENT_VERB, .verb = verb, .from = from,
                                  .value = value ? *value : 0.0, .local = local }, script);
}
