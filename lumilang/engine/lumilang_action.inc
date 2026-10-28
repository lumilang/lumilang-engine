#pragma once
/* The LVGL callbacks a document's verbs become, and the arena the ids, notes
 * and verbs a widget keeps are copied into. A part of lumilang.c. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* --------------------------------------------------------------- actions -- */

/* NULL in lumilang-render/, where the harness reads @@FEV off the console. */
static lumilang_event_cb_t s_event_cb;

void lumilang_on_event(lumilang_event_cb_t cb)
{
    s_event_cb = cb;
}

/* Whether the document `object` was built from (NULL: the screen's) shipped with the host (lumilang_load_local());
 * a sheet is the nearest container that holds one. Every event says so; what a verb may do is the host's. @req SEC-20 */
/* @cost O(depth x sheets) per emit; depth <= LUMILANG_MAX_DEPTH, sheets = LUMILANG_SHEETS */
static bool built_locally(const lv_obj_t *object)
{
    for (const lv_obj_t *at = object; at; at = lv_obj_get_parent(at))
        for (int slot = 0; slot < LUMILANG_SHEETS; slot++)
            if (s_sheets[slot].at == at) return s_sheets[slot].p.local;
    return s_doc_local;
}

/* A verb's event, to lumilang_on_event()'s listener. */
/* @cost O(depth x sheets) per emit; as built_locally */
static void verb_report(const lv_obj_t *object, const char *verb, const char *from)
{
    if (s_event_cb)
        s_event_cb(&(lumilang_event_t) { .kind = LUMILANG_EVENT_VERB, .verb = verb, .from = from, .local = built_locally(object) });
}

/* One gesture, one callback: a valued report never also calls the verb one,
 * or a plugin publishes the gesture twice. @req PLG-92 */
/* @cost O(depth x sheets) per emit; as built_locally */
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

static const char *node_id(lv_obj_t *obj)
{
    const char *id = lv_obj_get_user_data(obj);
    return id ? id : "";
}

/* A node with `checked` reports the value it asks for, !checked, and
 * leaves the flip to the server's next state. @req UI-56 */
/* @cost O(keys x depth x sheets) per tap; as set_report, keys <= LUMILANG_LOCAL_MAX written; a plain tap is as lumiev_report */
static void on_tap(lv_event_t *e)
{
    bool clicked = lv_event_get_code(e) == LV_EVENT_CLICKED;
    if (!press_answer(e)) return;
    const char *emit = lv_event_get_user_data(e);
    lv_obj_t *obj = lv_event_get_target_obj(e);
    if (set_report(obj, lv_event_get_code(e), emit)) return;
    bool asks = clicked && lv_obj_has_flag(obj, LV_OBJ_FLAG_USER_4);
    double want = !lv_obj_has_state(obj, LV_STATE_CHECKED);
    lumiev_report(obj, emit ? emit : "", node_id(obj), asks ? &want : NULL);
}


/* @req PLG-92 - the value of a native kind that holds one. */
bool lumilang_node_value(lv_obj_t *o, int32_t *out)
{
    if (!native_holds_value(o)) return false;
    *out = native_value(o);
    return true;
}

/* @cost O(keys x depth x sheets) per change; as on_tap */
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
    lumiev_report(obj, emit ? emit : "", node_id(obj), &value);
}

/* One registration, because a document cannot say how often it wants to be
 * told. panel/test/test_lumilang_action.c is where that is held. */
/* @cost O(keys x depth x sheets) per hold; as on_tap */
static void on_hold(lv_event_t *e)
{
    on_tap(e);
}

/* A held node's run (`on.repeat`, UI-108): LVGL's repeat let through every LUMILANG_REPEAT_MS, three times that on
 * e-paper, at most LUMILANG_REPEAT_MAX steps a hold (the cap that bites is logged once); a release after a run is no
 * tap. Registered before the node's tap and repeat listeners, so a stop here stops them. */
#define LUMILANG_REPEAT_MS  200u
#define LUMILANG_REPEAT_MAX 50u
static struct {
    uint32_t at;
    uint8_t steps;
} s_repeat;

static void repeat_gate(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    uint32_t now = lv_tick_get();
    if (code == LV_EVENT_PRESSED) {
        s_repeat.at = now;
        s_repeat.steps = 0;
        return;
    }
    if (code == LV_EVENT_CLICKED) {
        if (s_repeat.steps) lv_event_stop_processing(e);   /* the run stepped already */
        return;
    }
    lumilang_display_t display = lumilang_theme_cfg()->display;
    uint32_t period = display == LUMILANG_DISPLAY_MONO || display == LUMILANG_DISPLAY_GREY ? 3 * LUMILANG_REPEAT_MS : LUMILANG_REPEAT_MS;
    if (now - s_repeat.at >= period && s_repeat.steps < LUMILANG_REPEAT_MAX) {
        s_repeat.at = now;
        s_repeat.steps++;
        return;
    }
    if (s_repeat.steps == LUMILANG_REPEAT_MAX) {
        LUMILOG(W, 157, "repeat: a hold stopped after %u steps", (unsigned) LUMILANG_REPEAT_MAX);
        s_repeat.steps++;
    }
    lv_event_stop_processing(e);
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

/* At most this many numbered ids (instance_id_of()) per document, each at most
 * LUMILANG_INSTANCE_ID_LEN bytes; numbered_needed() sizes them. @req UI-8 */
#define LUMILANG_INSTANCE_IDS 64
#define LUMILANG_INSTANCE_ID_LEN 24

/* A layer's id, as its scrim and sheet ids carry it. */
#define LUMILANG_LAYER_ID_KEEP 25

/* @cost O(nodes) per document; nodes = the document's, walked once */
static size_t names_needed(const luminode_doc_t *d)
{
    size_t n = 0;
    for (uint16_t h = 1; h < d->n; h = luminode_step(d, h)) {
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

static void names_free(names_t **n)
{
    if (!*n) return;
    free((*n)->buf);
    free(*n);
    *n = NULL;
}

/* THE ARENA IS ITS OWN HEAP BLOCK and not a member of parsed_t, which is
 * correctness: lumilang_virt_state_t holds a pointer for the container's life, and
 * parsed_t is a STACK LOCAL of lumilang_load() - a pointer into that dangles on
 * return, and the first scroll writes a name through a garbage `buf`. */
static names_t *names_new(size_t cap)
{
    names_t *n;
    if (cap == 0) return NULL;
    n = lumilang_calloc(1, sizeof *n);
    if (!n) return NULL;
    n->buf = lumilang_malloc(cap);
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
/* @cost O(bytes) per call; bytes = the arena's, <= names_needed() */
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
/* @cost O(bytes) per call; as names_find */
static const char *names_keep(names_t *n, const char *s)
{
    const char *same = n && n->buf ? names_find(n, s) : NULL;
    return same ? same : names_append(n, s);
}

/* A formatted string into the arena, or NULL when it does not fit. */
/* @cost O(bytes) per call; as names_keep */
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
/* @cost O(bytes) per call; as names_keep */
static const char *name_of(ctx_t *c, lumiv_t v)
{
    if (!lumiv_is_str(v)) return NULL;
    const char *sp = lumiv_span(v, NULL);
    if (!sp || !(luminode_flags(v.d, v.h) & LUMINODE_F_ESCAPED)) return sp;
    char s[LUMILANG_TEXT_MAX];
    return luminode_str_copy(v.d, v.h, s, sizeof s) < 0 ? NULL : names_keep(c->names, s);
}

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
    return !c->scopes->rewrites || (!s && !slash);
}

/* name_of() for a string read in the scope `c` builds: composed into the
 * arena where the written-out document would spell it otherwise. @req UI-58 */
/* @cost O(bytes) per call; as name_of */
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

/* The verb an `emit` names: a document literal as its scoped name, a bound one copied and hung on `object`. */
/* @cost O(keys + bytes) per node; as bound, scoped_name */
static const char *emit_verb(ctx_t *context, lv_obj_t *object, lumiv_t emit)
{
    lumiv_t named = bound(context, emit);
    unsigned len = 0;
    const char *text = lumiv_is_str(named) ? lumiv_span(named, &len) : NULL;
    if (text && len) {
        if (named.d == context->doc) return scoped_name(context, named, LUMIS_VERB);   /* a document literal */
        char *own = lumilang_malloc((size_t) len + 1);      /* the state, or an item */
        if (!own) return NULL;
        memcpy(own, text, len);
        own[len] = '\0';
        if (object) lv_obj_add_event_cb(object, free_verb, LV_EVENT_DELETE, own);
        /* The callback keeps this copy: a state that moves the verb rebuilds. */
        if (context->record && state_binding(emit) && (!object || !lumip_add(context, object, emit, LUMIP_VERB, false))) lumip_stop_recording();
        return own;
    }
    LUMILOG(W, 9, "emit resolves to no verb");
    context->rep->ignored_props++;
    return NULL;
}

/* @cost O(keys + bytes) per node; as emit_verb, names_printf */
static const char *object_verb(ctx_t *c, lv_obj_t *o, lumiv_t act)
{
    if (!lumiv_is_obj(act)) return NULL;
    lumiv_t emit = lumiv_get(act, LUMIK_EMIT);
    if (lumiv_ok(emit)) return emit_verb(c, o, emit);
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
/* @cost O(keys + bytes) per node; as object_verb, scoped_name */
static const char *action_verb(ctx_t *c, lv_obj_t *o, lumiv_t act)
{
    unsigned len = 0;
    if (!lumiv_is_str(act)) return object_verb(c, o, act);
    return lumiv_span(act, &len) && len ? scoped_name(c, act, LUMIS_VERB) : NULL;
}

/* The screen document's `on.swipe` per direction: its verb, in its name
 * arena, and its `set` handle (0: none). Set by adopt_screen(), cleared by
 * forget_document(), so never dangling. @req UI-53 */
static struct { const char *verb; uintptr_t set; } s_swipe[3];
static const char *const SWIPE_FROM[3] = { "swipe.left", "swipe.right", "swipe.up" };

/* The direction `dir` names, or -1. */
static int swipe_at(const char *dir)
{
    for (int i = 0; dir && i < 3; i++)
        if (!strcmp(dir, SWIPE_FROM[i] + sizeof "swipe")) return i;
    return -1;
}

const char *lumilang_swipe_verb(const char *dir)
{
    int i = swipe_at(dir);
    if (i < 0 || (!s_swipe[i].verb && !s_swipe[i].set)) return NULL;
    return s_swipe[i].verb ? s_swipe[i].verb : "";
}

/* main.c's callback says a bare emit as @@VERB, so no @@FEV of its own. */
/* @cost O(depth x sheets + fp x names + groups x shapes x ptx x instr) per swipe; as verb_report, and set_write() for a swipe that sets */
bool lumilang_swipe(const char *travel)
{
    if (!lumilang_swipe_verb(travel)) return false;
    int i = swipe_at(travel);
    bool reported = s_swipe[i].set && swipe_set(s_swipe[i].set, s_swipe[i].verb);
    if (!reported && s_swipe[i].verb) verb_report(NULL, s_swipe[i].verb, SWIPE_FROM[i]);
    return true;
}

/* @cost O(bytes) per document; three directions, as scoped_name */
static void swipes_adopt(lumiv_t doc, names_t *names, const lumilang_scopes_t *scopes)
{
    static const int DIRS[3] = { LUMIK_LEFT, LUMIK_RIGHT, LUMIK_UP };
    ctx_t c = { .names = names, .scopes = scopes };
    lumiv_t sw = lumiv_get(lumiv_get(doc, LUMIK_ON), LUMIK_SWIPE);
    for (int i = 0; i < 3; i++) {
        lumiv_t act = lumiv_get(sw, DIRS[i]), set = lumiv_get(act, LUMIK_SET);
        s_swipe[i].verb = scoped_name(&c, lumiv_get(act, LUMIK_EMIT), LUMIS_VERB);
        s_swipe[i].set = lumiv_is_obj(set) ? (uintptr_t) (set.h | (uint32_t) set.s << 16) : 0;
    }
}

/* KNOWN_KINDS and kind_of() (generated/lumilang_tables.h) say which node kinds
 * read a key: `wrap` once sat in the schema with no renderer reading it. @req FMT-1 */
/* @cost O(keys) per object; keys <= 48 (schema $defs/style) */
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


