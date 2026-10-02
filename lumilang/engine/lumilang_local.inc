#pragma once
/* Keys the device wrote itself, read before the server's state; static, a drag must not fail for want of heap. A part of lumilang.c. @req UI-57 */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* A held key keeps its value whatever the server sends; a released one until the server sends a
 * changed value. Held as JSON text in one small tree, so every reader reads it as the server's. */
#define LUMILANG_LOCAL_MAX 16   /* audio_mixer's 14 controls */
#define LUMILANG_LOCAL_VAL 24
typedef struct {
    char     key[LUMILANG_LOCAL_KEY];
    char     val[LUMILANG_LOCAL_VAL];   /* a JSON literal */
    uint32_t server;                 /* the server's value when last seen */
    bool     held;
} local_t;
static local_t s_local[LUMILANG_LOCAL_MAX];
static uint8_t s_n_local;
static bool s_local_evicted;   /* the store gave a key way since boot: said once */
static luminode_doc_t *s_local_doc;

static local_t *local_find(const char *name, unsigned len)
{
    for (local_t *l = s_local; l < s_local + s_n_local; l++)
        if (strlen(l->key) == len && !memcmp(l->key, name, len)) return l;
    return NULL;
}

#ifndef LUMILANG_READ_TRACE
static bool local_active(void) { return s_local_doc != NULL; }
#endif

static lumiv_t local_get(const char *name, unsigned len)
{
    if (!s_local_doc || !local_find(name, len)) return lumiv_none();
    return lumiv_get_name(lumiv_of(s_local_doc, luminode_root(s_local_doc)), name, len);
}

static void local_reparse(void)
{
    char buf[LUMILANG_LOCAL_MAX * (LUMILANG_LOCAL_KEY + LUMILANG_LOCAL_VAL + 4) + 2];
    size_t at = 0;
    buf[at++] = '{';
    for (uint8_t i = 0; i < s_n_local; i++)
        at += (size_t) snprintf(buf + at, sizeof buf - at, "%s\"%s\":%s", i ? "," : "",
                                s_local[i].key, s_local[i].val);
    buf[at++] = '}';
    luminode_free(s_local_doc);
    s_local_doc = s_n_local ? luminode_parse(buf, at, NULL) : NULL;
}

/* A value's identity, to tell a server value that changed from one that did not. */
static uint32_t local_sig(lumiv_t v)
{
    if (!lumiv_ok(v)) return 0;
    if (lumiv_is_num(v)) {
        double d = lumiv_dbl(v);
        uint32_t h = 2166136261u;
        const unsigned char *p = (const unsigned char *) &d;
        for (size_t i = 0; i < sizeof d; i++) h = (h ^ p[i]) * 16777619u;
        return h | 1u;
    }
    unsigned len = 0;
    const char *s = lumiv_is_str(v) ? lumiv_span(v, &len) : NULL;
    uint32_t h = lumiv_is_true(v) ? 3u : 5u;
    for (unsigned i = 0; s && i < len; i++) h = (h ^ (unsigned char) s[i]) * 16777619u;
    return h | 1u;
}

static uint32_t server_sig(const char *key)
{
    if (!s_state_owned) return 0;
    return local_sig(lumiv_get_name(lumiv_of(s_state_owned, luminode_root(s_state_owned)), key, (unsigned) strlen(key)));
}

/* A slot for a new key: a free one, else the oldest released key's, else NULL (every slot is a finger's). */
static local_t *local_room(void)
{
    if (s_n_local < LUMILANG_LOCAL_MAX) return &s_local[s_n_local++];
    local_t *old = s_local;
    while (old < s_local + s_n_local && old->held) old++;
    if (old == s_local + s_n_local) return NULL;
    if (!s_local_evicted) LUMILOG(W, 68, "more than %d locally written keys: '%s' gives way", LUMILANG_LOCAL_MAX, old->key);
    s_local_evicted = true;
    *old = s_local[s_n_local - 1];
    return &s_local[s_n_local - 1];
}

/* False when the key is too long, every slot is a finger's or it names a global: the write is dropped. */
static bool local_put(const char *key, unsigned klen, const char *lit, bool held)
{
    if (global_is(owned_globals(), key, klen)) {
        LUMILOG(W, 107, "'%.*s' is a global: the host writes it, a document only reads it", (int) klen, key);
        return false;
    }
    local_t *l = local_find(key, klen);
    if (!l) {
        l = klen < LUMILANG_LOCAL_KEY ? local_room() : NULL;
        if (!l) {
            LUMILOG(W, 63, "a locally written key over %d bytes, or every slot held by a finger: '%.*s' not written",
                 LUMILANG_LOCAL_KEY - 1, (int) klen, key);
            return false;
        }
        memcpy(l->key, key, klen);
        l->key[klen] = '\0';
        l->server = server_sig(l->key);
    }
    snprintf(l->val, sizeof l->val, "%s", lit);
    l->held = held;
    local_reparse();
    return true;
}

static void local_drop(local_t *l)
{
    *l = s_local[--s_n_local];
    local_reparse();
}

/* A document going: its keys go; the caller has stopped any sweep still writing them (drag_stop()). */
static void local_clear(void)
{
    s_n_local = 0;
    local_reparse();
}

/* A new server state arrives: a held key keeps its local value and notes
 * what the server said; a released one gives way once the server changes it. */
static void local_on_server(const luminode_doc_t *st)
{
    lumiv_t root = st ? lumiv_of(st, luminode_root(st)) : lumiv_none();
    for (uint8_t i = s_n_local; i-- > 0;) {
        local_t *l = &s_local[i];
        uint32_t sig = local_sig(lumiv_get_name(root, l->key, (unsigned) strlen(l->key)));
        if (!l->held && sig != l->server) local_drop(l);
        else l->server = sig;
    }
}

/* Redraw what local state moved: the patch pass, or - when the screen cannot
 * be patched and no finger is down - a rebuild, deferred out of the event.
 * A finger's value snaps (an eased value restarting its sweep on every move
 * trails the finger); a tap's `set` lands past any role but keeps its `ease`. */
static void local_repaint(bool live, bool finger)
{
    if (!s_doc_owned || !s_tracked_scr || s_tracked_scr != lv_screen_active()) return;
    int moved = 0;
    s_local_pass = true;
    s_local_finger = finger;
    bool patched = s_lumip_describes_screen && fast_patch(s_state_owned, &moved);
    s_local_pass = s_local_finger = false;
    if (patched) {
        if (moved) lv_obj_update_layout(s_tracked_scr);
        trig_restate(screen_ctx(0));
        return;
    }
    if (!live) lv_async_call(local_rebuild, NULL);
}

static void local_put_num(const char *key, double v, bool held)
{
    char lit[LUMILANG_LOCAL_VAL];
    snprintf(lit, sizeof lit, "%.6g", v);
    local_put(key, (unsigned) strlen(key), lit, held);
}
