#pragma once
/* The LVGL callbacks a document's verbs become, and the arena the ids, notes
 * and verbs a widget keeps are copied into. A part of lumilang.c. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* --------------------------------------------------------------- actions -- */

/* NULL in lumilang-render/, where the harness reads @@FEV off the console. */
static lumilang_emit_cb_t s_emit_cb;

void lumilang_set_emit_cb(lumilang_emit_cb_t cb)
{
    s_emit_cb = cb;
}

/* The callback pointer is the tag (event_user_data(), lumilang_internal.h). */
static void on_tap(lv_event_t *e)
{
    const char *emit = lv_event_get_user_data(e);
    lv_obj_t *obj = lv_event_get_target_obj(e);
    const char *id = (const char *) lv_obj_get_user_data(obj);
    printf("@@FEV {\"verb\":\"%s\",\"from\":\"%s\"}\n", emit ? emit : "?", id ? id : "");
    fflush(stdout);
    if (s_emit_cb) {
        s_emit_cb(emit ? emit : "", id ? id : "");
    }
}

static lumilang_value_cb_t s_value_cb;

void lumilang_set_value_cb(lumilang_value_cb_t cb)
{
    s_value_cb = cb;
}

/* @req PLG-92 - one accessor per kind; LVGL has no common one. */
bool lumilang_node_value(lv_obj_t *o, int32_t *out)
{
    if (!o) return false;
    if (lv_obj_check_type(o, &lv_slider_class)) { *out = lv_slider_get_value(o); return true; }
    if (lv_obj_check_type(o, &lv_arc_class))    { *out = lv_arc_get_value(o);    return true; }
    if (lv_obj_check_type(o, &lv_bar_class))    { *out = lv_bar_get_value(o);    return true; }
    return false;
}

static void on_change(lv_event_t *e)
{
    on_tap(e);
    int32_t v;
    lv_obj_t *obj = lv_event_get_target_obj(e);
    if (s_value_cb && lumilang_node_value(obj, &v)) {
        const char *emit = lv_event_get_user_data(e);
        const char *id = (const char *) lv_obj_get_user_data(obj);
        s_value_cb(emit ? emit : "", id ? id : "", v);
    }
}

/* One registration, because a document cannot say how often it wants to be
 * told. panel/test/test_lumilang_action.c is where that is held. */
static void on_hold(lv_event_t *e)
{
    on_tap(e);
}

const char *lumilang_node_hold_verb(lv_obj_t *obj)
{
    return event_user_data(obj, on_hold);
}

/* Empty body, present only to be a distinct pointer (see on_tap). DELETE is the
 * filter: every object gets it once and no document can ask for it. */
static void note_carrier(lv_event_t *e)
{
    (void) e;
}

const char *lumilang_node_note(lv_obj_t *obj)
{
    return event_user_data(obj, note_carrier);
}

void lumilang_node_verbs(lv_obj_t *obj, const char **tap, const char **change)
{
    if (tap) *tap = event_user_data(obj, on_tap);
    if (change) *change = event_user_data(obj, on_change);
}

/* ------------------------------------------------------- names that stay -- */

/* A node's `id`, a `note` and an `emit` verb OUTLIVE THE BUILD, and an luminode
 * string is a span with no NUL, so these three and only these are copied out.
 * Not by punching a NUL over the closing quote, which would corrupt another
 * span; not into `.bss`, which is scarce here. */
typedef struct names_s { char *buf; size_t cap, at; } names_t;

static size_t names_needed(const luminode_doc_t *d)
{
    size_t n = 0;
    for (uint16_t h = 1; h < d->n; h++) {
        if (luminode_type(d, h) != LUMIN_STRING) continue;
        int key = luminode_key(d, h);
        if (key == LUMIK_ID || key == LUMIK_NOTE || key == LUMIK_EMIT) {
            unsigned len = 0;
            (void) luminode_span(d, h, &len);
            n += (size_t) len + 1;
        }
    }
    return n;
}

static void names_free(names_t **n)
{
    if (!*n) return;
    free((*n)->buf);
    free(*n);
    *n = NULL;
}

/* THE ARENA IS ITS OWN HEAP BLOCK and not a member of parsed_t, which is
 * correctness: lumilang_virt_state_t holds a pointer for the container's life, and
 * parsed_t is a STACK LOCAL of lumilang_render() - a pointer into that dangles on
 * return, and the first scroll writes a name through a garbage `buf`. */
static names_t *names_new(size_t cap)
{
    names_t *n;
    if (cap == 0) return NULL;
    n = calloc(1, sizeof *n);
    if (!n) return NULL;
    n->buf = malloc(cap);
    if (!n->buf) { free(n); return NULL; }
    n->cap = cap;
    return n;
}

/* A NAME ALREADY IN THE ARENA IS RETURNED, NOT COPIED AGAIN, which is what
 * makes the sizing correct: the arena is sized by ONE walk, but
 * virt_build_item() re-enters build() over the same template on every window
 * move. THE LOOKUP IS BEFORE THE COPY, because a trial copy into the remaining
 * room is what exhausts the arena. */
static const char *name_of(ctx_t *c, lumiv_t v)
{
    if (!lumiv_is_str(v) || !c->names || !c->names->buf) return NULL;
    names_t *n = c->names;
    unsigned len = 0;
    const char *sp = lumiv_span(v, &len);
    if (!sp) return NULL;

    if (!(luminode_flags(v.d, v.h) & LUMINODE_F_ESCAPED)) {
        for (size_t at = 0; at < n->at; at += strlen(n->buf + at) + 1) {
            size_t have = strlen(n->buf + at);
            if (have == len && !memcmp(n->buf + at, sp, len)) return n->buf + at;
        }
    }

    int w = luminode_str_copy(v.d, v.h, n->buf + n->at, n->cap - n->at);
    if (w < 0) return NULL;
    for (size_t at = 0; at < n->at; at += strlen(n->buf + at) + 1) {
        if (!strcmp(n->buf + at, n->buf + n->at)) return n->buf + at;
    }
    const char *out = n->buf + n->at;
    n->at += (size_t) w + 1;
    return out;
}

/* THREE LIFETIMES, which is why the object is a parameter: a literal `emit` is
 * a document string the arena is sized for, a `nav` goes in the per-render
 * pool below, and a BOUND `emit` is copied and hung on the widget - which is
 * what makes it survive a virtualised list. @req UI-15 */
#define LUMILANG_NAV_VERBS 16
static char s_navs[LUMILANG_NAV_VERBS][40];
static int  s_n_navs;

static void free_verb(lv_event_t *e)
{
    free(lv_event_get_user_data(e));
}

static const char *action_verb(ctx_t *c, lv_obj_t *o, lumiv_t act)
{
    if (!lumiv_is_obj(act)) return NULL;
    lumiv_t emit = lumiv_get(act, LUMIK_EMIT);
    if (lumiv_ok(emit)) {
        /* Nothing here can re-point the callback when the state it read is
         * freed, so a document binding a verb keeps the full rebuild. */
        if (c->record && state_binding(emit)) lumip_stop_recording();
        lumiv_t v = bound(c, emit);
        unsigned len = 0;
        const char *sp = lumiv_is_str(v) ? lumiv_span(v, &len) : NULL;
        if (sp && len) {
            if (v.d == c->doc) return name_of(c, v);   /* a document literal */
            char *own = malloc((size_t) len + 1);      /* the state, or an item */
            if (!own) return NULL;
            memcpy(own, sp, len);
            own[len] = '\0';
            if (o) lv_obj_add_event_cb(o, free_verb, LV_EVENT_DELETE, own);
            return own;
        }
        ESP_LOGW(TAG, "emit resolves to no verb");
        c->rep->ignored_props++;
        return NULL;
    }
    lumiv_t nav = lumiv_get(act, LUMIK_NAV);
    if (lumiv_is_str(nav)) {
        unsigned len = 0;
        const char *sp = lumiv_span(nav, &len);
        /* The verb has to outlive the build: a fixed pool per render. The
         * `nav.` prefix is there because the navigation stack is per app. */
        if (s_n_navs >= LUMILANG_NAV_VERBS) {
            ESP_LOGW(TAG, "nav: no room for '%.*s'; %d is the bound",
                     (int) len, sp, LUMILANG_NAV_VERBS);
            c->rep->ignored_props++;
            return NULL;
        }
        char *slot = s_navs[s_n_navs++];
        snprintf(slot, sizeof(s_navs[0]), "nav.%.*s", (int) len, sp);
        return slot;
    }
    if (lumiv_ok(lumiv_get(act, LUMIK_SET))) {
        ESP_LOGW(TAG, "set: a document does not write its own state; ignored");
        c->rep->ignored_props++;
    }
    return NULL;
}

/* KNOWN_KINDS and kind_of() (generated/lumilang_tables.h) say which node kinds
 * read a key: `wrap` once sat in the schema with no renderer reading it. @req FMT-1 */
static void count_ignored(ctx_t *c, lumiv_t obj, unsigned kind, const char *t)
{
    LUMIV_FOREACH(v, obj) {
        int key = lumiv_key(v);
        if (key == LUMIK_NONE) continue;
        bool read = key > LUMIK_UNKNOWN && key < LUMIK__COUNT
                 && (KNOWN_KINDS[key] & kind) != 0;
        if (!read) {
            unsigned klen = 0;
            const char *ks = luminode_key_span(v.d, v.h, &klen);
            c->rep->ignored_props++;
            ESP_LOGW(TAG, "'%.*s' on a %s is not read here",
                     (int) klen, ks ? ks : "", t);
        }
    }
}

/* The array is STATE and the template DOCUMENT; `max` is the document's,
 * because a budget must be checkable before anything is rendered. Instance ids
 * come from a fixed pool, because an id outlives the state. @req UI-8 */
#define LUMILANG_INSTANCE_IDS 64
static char s_inst_ids[LUMILANG_INSTANCE_IDS][24];
static int  s_n_inst_ids;

