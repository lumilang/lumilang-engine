#pragma once
/* The LVGL callbacks a document's verbs become, and the
 * arena the ids, notes and verbs a widget keeps are copied into.
 *
 * A PART OF panel/main/lumilang.c, #included by it and never compiled on its own:
 * every symbol here is `static` and stays that way. `#pragma once` and the
 * guard below are what say so - a part reached any other way is a link-time
 * pile of duplicate symbols, and this turns that into one error here. */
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

/* THE CALLBACK POINTER IS THE TAG: LVGL publishes no getter for an event
 * descriptor's filter, so which FUNCTION is registered is the only way another
 * file can read back a verb, a `note` or an item index. */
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
    if (!obj) return NULL;
    uint32_t n = lv_obj_get_event_count(obj);
    for (uint32_t i = 0; i < n; i++) {
        lv_event_dsc_t *d = lv_obj_get_event_dsc(obj, i);
        if (d && lv_event_dsc_get_cb(d) == on_hold) {
            return (const char *) lv_event_dsc_get_user_data(d);
        }
    }
    return NULL;
}

/* Empty body, present only to be a distinct pointer (see on_tap). DELETE is the
 * filter: every object gets it once and no document can ask for it. */
static void note_carrier(lv_event_t *e)
{
    (void) e;
}

const char *lumilang_node_note(lv_obj_t *obj)
{
    if (!obj) return NULL;
    uint32_t n = lv_obj_get_event_count(obj);
    for (uint32_t i = 0; i < n; i++) {
        lv_event_dsc_t *d = lv_obj_get_event_dsc(obj, i);
        if (d && lv_event_dsc_get_cb(d) == note_carrier) {
            return (const char *) lv_event_dsc_get_user_data(d);
        }
    }
    return NULL;
}

void lumilang_node_verbs(lv_obj_t *obj, const char **tap, const char **change)
{
    if (tap) *tap = NULL;
    if (change) *change = NULL;
    if (!obj) return;
    uint32_t n = lv_obj_get_event_count(obj);
    for (uint32_t i = 0; i < n; i++) {
        lv_event_dsc_t *d = lv_obj_get_event_dsc(obj, i);
        if (!d) continue;
        lv_event_cb_t cb = lv_event_dsc_get_cb(d);
        const char *verb = (const char *) lv_event_dsc_get_user_data(d);
        if (cb == on_tap && tap) *tap = verb;
        else if (cb == on_change && change) *change = verb;
    }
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

/* Which node kinds read a property. `wrap` sat in the schema for months with
 * no renderer reading it and nothing in the report, which is what this table
 * exists to stop. lumilang/test_lumilang.py holds it against the schema, and
 * panel/test/test_lumilang_action.c against the report. @req FMT-1 */
enum { K_BOX = 1, K_SPACER = 2, K_LABEL = 4, K_BUTTON = 8, K_ARC = 16,
       K_BAR = 32, K_SLIDER = 64, K_TOGGLE = 128, K_SCALE = 256,
       K_LINE = 512,
       K_ANY = 0xFFFF };
#define K_VALUE (K_ARC | K_BAR | K_SLIDER | K_TOGGLE)

/* uint16_t, not unsigned char: eight kinds fill one byte today, but
 * K_ANY has to stay a mask covering every bit a future kind could land on,
 * not just the eight defined so far - a K_ANY scope is `(KNOWN_KINDS[key] &
 * kind) != 0`, so a ninth kind on bit 8 would silently fail every K_ANY
 * check if this table (or K_ANY itself) stayed 8 bits wide. Sixteen bits
 * hold up to sixteen single-bit kinds; the widget-expansion plan needs at
 * most fourteen, so there is still room to spare, at a cost of 82 bytes of
 * flash (.rodata) - see research/lumilang-widget-expansion-design.md §0. No new
 * node kind landed with the widening itself; `K_SCALE` (@req UI-31) is the
 * first to actually spend the headroom it bought.
 *
 * `cols` and `span` are deliberately absent: build() names them itself,
 * better - and still reports them, which test_lumilang_action.c checks, because
 * an omission nobody can tell from a hole is a hole. */
static const uint16_t KNOWN_KINDS[LUMIK__COUNT] = {
    [LUMIK_T] = K_ANY, [LUMIK_ID] = K_ANY, [LUMIK_S] = K_ANY,
    [LUMIK_W] = K_ANY, [LUMIK_H] = K_ANY,
    [LUMIK_MIN_W] = K_ANY, [LUMIK_MIN_H] = K_ANY,
    [LUMIK_MAX_W] = K_ANY, [LUMIK_MAX_H] = K_ANY,
    [LUMIK_GROW] = K_ANY, [LUMIK_HIDDEN] = K_ANY, [LUMIK_DISABLED] = K_ANY,
    [LUMIK_ON] = K_ANY, [LUMIK_WHEN] = K_ANY, [LUMIK_NOTE] = K_ANY,
    [LUMIK_GESTURE] = K_ANY, [LUMIK_REPEAT] = K_ANY,
    [LUMIK_GAP] = K_BOX | K_BUTTON, [LUMIK_PAD] = K_BOX | K_BUTTON,
    [LUMIK_ALIGN] = K_BOX, [LUMIK_JUSTIFY] = K_BOX, [LUMIK_WRAP] = K_BOX,
    [LUMIK_COLS] = K_BOX, [LUMIK_SPAN] = K_ANY,
    [LUMIK_SCROLL] = K_BOX | K_BUTTON, [LUMIK_SNAP] = K_BOX | K_BUTTON,
    [LUMIK_CHILDREN] = K_BOX | K_BUTTON | K_ARC, [LUMIK_EACH] = K_BOX | K_BUTTON,
    [LUMIK_TEXT] = K_LABEL | K_BUTTON | K_ARC,
    [LUMIK_OVERFLOW] = K_LABEL, [LUMIK_LINES] = K_LABEL, [LUMIK_TEXT_ALIGN] = K_LABEL,
    [LUMIK_VALUE] = K_VALUE,
    [LUMIK_POINTS] = K_LINE, [LUMIK_NEEDLE] = K_LINE, [LUMIK_TICKS] = K_LINE,
    [LUMIK_ROUTE] = K_LINE, [LUMIK_TREND] = K_LINE,
    [LUMIK_TRANSITION] = K_ANY, [LUMIK_MOTION] = K_ANY,
    [LUMIK_SCALE_MODE] = K_SCALE, [LUMIK_SCALE_MIN] = K_SCALE,
    [LUMIK_SCALE_MAX] = K_SCALE, [LUMIK_SCALE_TICKS] = K_SCALE,
    [LUMIK_SCALE_MAJOR_EVERY] = K_SCALE, [LUMIK_SCALE_ANGLE] = K_SCALE,
    [LUMIK_SCALE_ROTATION] = K_SCALE, [LUMIK_SCALE_LABELS] = K_SCALE,
};

static unsigned kind_of(int voc)
{
    switch (voc) {
    case LUMIVV_ROW: case LUMIVV_COL: case LUMIVV_BOX: return K_BOX;
    case LUMIVV_SPACER: return K_SPACER;
    case LUMIVV_LABEL:  return K_LABEL;
    case LUMIVV_BUTTON: return K_BUTTON;
    case LUMIVV_ARC:    return K_ARC;
    case LUMIVV_BAR:    return K_BAR;
    case LUMIVV_SLIDER: return K_SLIDER;
    case LUMIVV_TOGGLE: return K_TOGGLE;
    case LUMIVV_SCALE:  return K_SCALE;
    case LUMIVV_LINE:   return K_LINE;
    default: return 0;
    }
}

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

