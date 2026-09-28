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
static lumilang_value_cb_t s_value_cb;

/* One gesture, one callback: a valued report never also calls the verb one,
 * or a plugin publishes the gesture twice. @req PLG-92 */
static void lumiev_report(const char *verb, const char *from, const double *value)
{
    char val[32] = "";
    if (value) snprintf(val, sizeof val, ",\"value\":%.6g", *value);
    printf("@@FEV {\"verb\":\"%s\",\"from\":\"%s\"%s}\n", verb, from, val);
    fflush(stdout);
    if (value && s_value_cb) s_value_cb(verb, from, *value);
    else if (s_emit_cb) s_emit_cb(verb, from);
}

static const char *node_id(lv_obj_t *obj)
{
    const char *id = lv_obj_get_user_data(obj);
    return id ? id : "";
}

/* A node with `checked` reports the value it asks for, !checked, and
 * leaves the flip to the server's next state. @req UI-56 */
static void on_tap(lv_event_t *e)
{
    if (lv_event_get_code(e) == LV_EVENT_CLICKED && drag_claimed_tap()) return;
    const char *emit = lv_event_get_user_data(e);
    lv_obj_t *obj = lv_event_get_target_obj(e);
    if (set_report(obj, lv_event_get_code(e), emit)) return;
    bool asks = lv_event_get_code(e) == LV_EVENT_CLICKED && lv_obj_has_flag(obj, LV_OBJ_FLAG_USER_4);
    double want = !lv_obj_has_state(obj, LV_STATE_CHECKED);
    lumiev_report(emit ? emit : "", node_id(obj), asks ? &want : NULL);
}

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
    int32_t v;
    lv_obj_t *obj = lv_event_get_target_obj(e);
    if (!lumilang_node_value(obj, &v)) {
        on_tap(e);
        return;
    }
    const char *emit = lv_event_get_user_data(e);
    double value = v;
    lumiev_report(emit ? emit : "", node_id(obj), &value);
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

/* The strings a widget keeps OUTLIVE THE BUILD - an `id`, a `note`, an `emit`,
 * a `nav.` verb, a numbered instance id, a layer's scrim and sheet ids. A
 * plain document string is already one NUL-terminated copy in the document's
 * pool and is kept by pointer; only what the document does not spell - an
 * escaped string, decoded, and the formatted names - goes in this per-document
 * arena. @req CAP-5 */
typedef struct names_s { char *buf; size_t cap, at; unsigned numbered; } names_t;

/* At most this many numbered ids (instance_id_of()) per document, each at most
 * LUMILANG_INSTANCE_ID_LEN bytes; numbered_needed() sizes them. @req UI-8 */
#define LUMILANG_INSTANCE_IDS 64
#define LUMILANG_INSTANCE_ID_LEN 24

/* A layer's id, as its scrim and sheet ids carry it. */
#define LUMILANG_LAYER_ID_KEEP 25

static size_t names_needed(const luminode_doc_t *d)
{
    size_t n = 0;
    for (uint16_t h = 1; h < d->n; h++) {
        int key = luminode_key(d, h);
        if (luminode_type(d, h) != LUMIN_STRING) continue;
        unsigned len = 0;
        (void) luminode_span(d, h, &len);
        /* The trigger keys: `"on": {"tap": "verb"}` is an emit. */
        if (key == LUMIK_ID || key == LUMIK_NOTE || key == LUMIK_EMIT || key == LUMIK_TAP
            || key == LUMIK_HOLD || key == LUMIK_CHANGE || key == LUMIK_DISMISS) {
            if (luminode_flags(d, h) & LUMINODE_F_ESCAPED) n += (size_t) len + 1;
        } else if (key == LUMIK_NAV) n += (size_t) len + sizeof "nav.";
    }
    LUMIV_FOREACH(l, lumiv_get(lumiv_of(d, luminode_root(d)), LUMIK_LAYERS)) {
        unsigned len = 0;
        (void) lumiv_span(lumiv_get(l, LUMIK_ID), &len);
        n += 2 * ((len < LUMILANG_LAYER_ID_KEEP ? len : LUMILANG_LAYER_ID_KEEP) + sizeof ".scrim");
    }
    return n;
}

/* Bytes the ids, verbs and route ends under `h` take with `extra` more each. */
static size_t scoped_strings(const luminode_doc_t *d, uint16_t h, int pk, unsigned extra)
{
    size_t n = 0;
    for (uint16_t k = luminode_first(d, h); k; k = luminode_next(d, k)) {
        int key = luminode_key(d, k);
        unsigned len = 0;
        if (luminode_type(d, k) == LUMIN_STRING && (key == LUMIK_ID || key == LUMIK_EMIT || (pk == LUMIK_ON && key != LUMIK_NAV)
                                             || (pk == LUMIK_ROUTE && (key == LUMIK_FROM || key == LUMIK_TO)))) {
            (void) luminode_span(d, k, &len);
            n += len + extra;
        }
        n += scoped_strings(d, k, key, extra);
    }
    return n;
}

/* The arena room composed names take (UI-58): each instance's root id, and
 * every id, verb and route end a scope spells with its prefix and a copy's
 * `_<i>`. An overestimate: a nested definition's strings count in its own. */
/* Bytes the string members of object `h` take as names, each as a `nav.` verb with `extra` more. */
static size_t param_strings(const luminode_doc_t *d, uint16_t h, unsigned extra)
{
    size_t n = 0;
    for (uint16_t k = h ? luminode_first(d, h) : 0; k; k = luminode_next(d, k)) {
        unsigned len = 0;
        if (luminode_type(d, k) == LUMIN_STRING && luminode_span(d, k, &len)) n += len + sizeof "nav." + extra;
    }
    return n;
}

static size_t scoped_names_needed(const lumilang_scopes_t *t, const luminode_doc_t *d)
{
    size_t n = 0;
    for (uint16_t s = 1; t && s < t->n; s++) {
        unsigned plen;
        lumis_prefix(t, s, &plen);
        n += plen + 1 + scoped_strings(d, t->s[s].sub < 0 ? t->s[s].def : t->s[s].node, LUMIK_NONE, plen + 6);
        if (t->s[s].sub < 0)   /* a string param can name a verb, an id or a `nav` target wherever it lands */
            n += param_strings(d, t->s[s].node, plen + 6) + param_strings(d, t->s[s].params, plen + 6);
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

/* The `w`-byte string just written at the arena's end, kept. */
static const char *names_take(names_t *n, size_t w)
{
    const char *out = n->buf + n->at;
    n->at += w + 1;
    return out;
}

/* An equal string already in the arena, or NULL. */
static const char *names_find(const names_t *n, const char *s)
{
    for (size_t at = 0; n->buf && at < n->at; at += strlen(n->buf + at) + 1)
        if (!strcmp(n->buf + at, s)) return n->buf + at;
    return NULL;
}

/* `s` appended with no search for an equal one, or NULL when it does not fit. */
static const char *names_append(names_t *n, const char *s)
{
    size_t w = strlen(s);
    if (!n || !n->buf || w >= n->cap - n->at) return NULL;
    memcpy(n->buf + n->at, s, w + 1);
    return names_take(n, w);
}

/* An equal string already in the arena, else `s` appended; found before any
 * room is asked for, so a rebuild into a full arena finds what the first build kept. */
static const char *names_keep(names_t *n, const char *s)
{
    const char *same = n && n->buf ? names_find(n, s) : NULL;
    return same ? same : names_append(n, s);
}

/* A formatted string into the arena, or NULL when it does not fit. */
static const char *names_printf(names_t *n, const char *fmt, ...)
{
    char s[LUMILANG_TEXT_MAX];
    va_list ap;
    va_start(ap, fmt);
    int w = vsnprintf(s, sizeof s, fmt, ap);
    va_end(ap);
    return w < 0 || (size_t) w >= sizeof s ? NULL : names_keep(n, s);
}

/* A plain string is the pool's own copy. An escaped one is decoded at the
 * arena's end and kept only when no equal one is there, which keeps the
 * one-walk sizing right: virt_build_item() re-enters build() over the same
 * template on every window move. */
static const char *name_of(ctx_t *c, lumiv_t v)
{
    if (!lumiv_is_str(v)) return NULL;
    const char *sp = lumiv_span(v, NULL);
    if (!sp || !(luminode_flags(v.d, v.h) & LUMINODE_F_ESCAPED)) return sp;
    char s[LUMILANG_TEXT_MAX];
    return luminode_str_copy(v.d, v.h, s, sizeof s) < 0 ? NULL : names_keep(c->names, s);
}

/* name_of() for a string read in the scope `c` builds: composed into the
 * arena where the written-out document would spell it otherwise. @req UI-58 */
/* `v`'s text, decoded into `buf` when escaped as the written-out copy is; NULL when it does not fit. */
static const char *plain_text(lumiv_t v, char *buf, size_t cap, unsigned *n)
{
    const char *sp = lumiv_span(v, n);
    if (!(luminode_flags(v.d, v.h) & LUMINODE_F_ESCAPED)) return sp;
    int w = luminode_str_copy(v.d, v.h, buf, cap);
    *n = w < 0 ? 0u : (unsigned) w;
    return w < 0 ? NULL : buf;
}

/* Whether the written-out document spells `sp` as the pool does: no prefix, no slash dropped. */
static bool as_written(const ctx_t *c, uint16_t s, const char *sp, unsigned n, lumis_kind_t kind)
{
    bool slash = n && sp[0] == '/' && (kind == LUMIS_VERB || kind == LUMIS_KEY);
    return !c->scopes || (!s && !slash);
}

static const char *scoped_name(ctx_t *c, lumiv_t v, lumis_kind_t kind)
{
    unsigned n = 0;
    const char *sp = lumiv_is_str(v) ? lumiv_span(v, &n) : NULL;
    uint16_t s = lumiv_scope(v);   /* a param's string reads in its caller */
    if (!sp || as_written(c, s, sp, n, kind)) return name_of(c, v);
    char plain[LUMILANG_TEXT_MAX];
    if (!s && !(luminode_flags(v.d, v.h) & LUMINODE_F_ESCAPED)) return sp + 1;   /* `/verb` at the document: past its slash */
    sp = plain_text(v, plain, sizeof plain, &n);
    char full[XP_PREFIX + LUMILANG_TEXT_MAX];
    return sp && lumis_compose(c->scopes, s, kind, sp, n, full, sizeof full) >= 0 ? names_keep(c->names, full) : NULL;
}

/* TWO LIFETIMES, which is why the object is a parameter: a literal `emit` or a
 * `nav` is the document's and goes in its arena, a BOUND `emit` is copied and
 * hung on the widget - which is what makes it survive a virtualised list.
 * @req UI-15 */
static void free_verb(lv_event_t *e)
{
    free(lv_event_get_user_data(e));
}

static const char *object_verb(ctx_t *c, lv_obj_t *o, lumiv_t act)
{
    if (!lumiv_is_obj(act)) return NULL;
    lumiv_t emit = lumiv_get(act, LUMIK_EMIT);
    if (lumiv_ok(emit)) {
        lumiv_t v = bound(c, emit);
        unsigned len = 0;
        const char *sp = lumiv_is_str(v) ? lumiv_span(v, &len) : NULL;
        if (sp && len) {
            if (v.d == c->doc) return scoped_name(c, v, LUMIS_VERB);   /* a document literal */
            char *own = malloc((size_t) len + 1);      /* the state, or an item */
            if (!own) return NULL;
            memcpy(own, sp, len);
            own[len] = '\0';
            if (o) lv_obj_add_event_cb(o, free_verb, LV_EVENT_DELETE, own);
            /* The callback keeps this copy: a state that moves the verb rebuilds. */
            if (c->record && state_binding(emit) && (!o || !lumip_add(c, o, emit, LUMIP_VERB, false))) lumip_stop_recording();
            return own;
        }
        LUMILOG(W, 9, "emit resolves to no verb");
        c->rep->ignored_props++;
        return NULL;
    }
    lumiv_t nav = lumiv_get(act, LUMIK_NAV);
    if (lumiv_is_str(nav)) {
        unsigned len = 0;
        const char *sp = lumiv_span(nav, &len);
        /* The `nav.` prefix is there because the navigation stack is per app. */
        const char *verb = names_printf(c->names, "nav.%.*s", (int) len, sp);
        if (!verb) {
            LUMILOG(W, 10, "nav: no room for '%.*s'", (int) len, sp);
            c->rep->ignored_props++;
        }
        return verb;
    }
    return NULL;   /* `set`: apply_set() */
}

/* A string in place of the action object is `{"emit": string}`. */
static const char *action_verb(ctx_t *c, lv_obj_t *o, lumiv_t act)
{
    unsigned len = 0;
    if (!lumiv_is_str(act)) return object_verb(c, o, act);
    return lumiv_span(act, &len) && len ? scoped_name(c, act, LUMIS_VERB) : NULL;
}

/* The screen document's `on.swipe` verbs, in its name arena: set by
 * adopt_screen(), cleared by forget_document(), so never dangling. @req UI-53 */
static const char *s_swipe[3];
static const char *const SWIPE_FROM[3] = { "swipe.left", "swipe.right", "swipe.up" };

/* The slot `dir` names, or NULL. */
static const char **swipe_slot(const char *dir)
{
    const char *const *from = SWIPE_FROM, *const *end = SWIPE_FROM + 3;
    while (dir && from < end && strcmp(dir, *from + sizeof "swipe")) from++;
    return dir && from < end ? &s_swipe[from - SWIPE_FROM] : NULL;
}

const char *lumilang_swipe_verb(const char *dir)
{
    return swipe_slot(dir) ? *swipe_slot(dir) : NULL;
}

/* main.c's callback says it as @@VERB, so no @@FEV of its own. */
bool lumilang_swipe(const char *travel)
{
    const char **slot = swipe_slot(travel);
    if (slot && *slot && s_emit_cb) s_emit_cb(*slot, SWIPE_FROM[slot - s_swipe]);
    return slot && *slot;
}

static void swipes_adopt(lumiv_t doc, names_t *names, const lumilang_scopes_t *scopes)
{
    ctx_t c = { .names = names, .scopes = scopes };
    lumiv_t sw = lumiv_get(lumiv_get(doc, LUMIK_ON), LUMIK_SWIPE);
    s_swipe[0] = scoped_name(&c, lumiv_get(lumiv_get(sw, LUMIK_LEFT), LUMIK_EMIT), LUMIS_VERB);
    s_swipe[1] = scoped_name(&c, lumiv_get(lumiv_get(sw, LUMIK_RIGHT), LUMIK_EMIT), LUMIS_VERB);
    s_swipe[2] = scoped_name(&c, lumiv_get(lumiv_get(sw, LUMIK_UP), LUMIK_EMIT), LUMIS_VERB);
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
            LUMILOG(W, 12, "'%.*s' on a %s is not read here",
                     (int) klen, ks ? ks : "", t);
        }
    }
}


