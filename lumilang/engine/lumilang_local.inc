#pragma once
/* Keys the device wrote itself, read before the server's state; static, a drag must not fail for want of heap. A part of lumilang.c. @req UI-57 */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* A held key keeps its value whatever the server sends. A released one is pending: it gives way when
 * the server's value equals it, or - once the server's value has moved since the write - when
 * LUMILANG_SETTLE_MS have passed since the last local write (C2). Held as JSON text in one small tree,
 * so every reader reads it as the server's. */
#define LUMILANG_LOCAL_MAX 16      /* audio_mixer's 14 controls */
#define LUMILANG_LOCAL_VAL 24
#define LUMILANG_SETTLE_MS 3000u   /* a cover's or a transition's answers on the way, then the server's value shows */
#define LUMILANG_SETTLE_POLL 100u  /* how often a due key is looked for: the server's value shows this late at most */
typedef struct {
    char     key[LUMILANG_LOCAL_KEY];
    char     val[LUMILANG_LOCAL_VAL];   /* a JSON literal */
    uint32_t server;                 /* the server's value when last seen */
    uint32_t wrote;                  /* lv_tick_get() at the last local write */
    bool     held;
    bool     moved;                  /* the server's value changed since the last local write */
} local_t;
static local_t s_local[LUMILANG_LOCAL_MAX];
static uint8_t s_n_local;
static bool s_local_evicted;   /* the store gave a key way since boot: said once */
static luminode_doc_t *s_local_doc;
static lv_timer_t *s_settle_timer;

/* @cost O(keys) per call; keys <= LUMILANG_LOCAL_MAX (16) */
LUMILANG_HOT static local_t *local_find(const char *name, unsigned len)
{
    for (local_t *l = s_local; l < s_local + s_n_local; l++)
        if (strlen(l->key) == len && !memcmp(l->key, name, len)) return l;
    return NULL;
}

#ifndef LUMILANG_READ_TRACE
static const luminode_doc_t *local_doc(void) { return s_local_doc; }
#endif

/* @cost O(keys + names) per read; keys <= LUMILANG_LOCAL_MAX (16) as local_find, names = the local tree's members (<= 16) as lumiv_get_name */
LUMILANG_HOT static lumiv_t local_get(const char *name, unsigned len)
{
    if (!s_local_doc || !local_find(name, len)) return lumiv_none();
    return lumiv_get_name(lumiv_of(s_local_doc, luminode_root(s_local_doc)), name, len);
}

/* @cost O(keys) per write; keys <= LUMILANG_LOCAL_MAX (16), then one luminode_parse of their text */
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
        return lumim_fnv(LUMIM_FNV0, &d, sizeof d) | 1u;
    }
    unsigned len = 0;
    const char *s = lumiv_is_str(v) ? lumiv_span(v, &len) : NULL;
    return lumim_fnv(lumiv_is_true(v) ? 3u : 5u, s, s ? len : 0) | 1u;
}

/* @cost O(names) per call; names = the server state's members, as lumiv_get_name */
static uint32_t server_sig(const char *key)
{
    if (!s_state_owned) return 0;
    return local_sig(lumiv_get_name(lumiv_of(s_state_owned, luminode_root(s_state_owned)), key, (unsigned) strlen(key)));
}

/* A slot for a new key: a free one, else the oldest released key's, else NULL (every slot is a finger's). */
/* @cost O(keys) per call; keys <= LUMILANG_LOCAL_MAX (16) */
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
/* @cost O(keys + names + globals) per write; keys <= LUMILANG_LOCAL_MAX (16) as local_find, local_room and local_reparse, names as server_sig, globals as global_is */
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
        l->val[0] = '\0';   /* a reused slot still holds a dropped key's value: an equal write would mark nothing moved */
        l->server = server_sig(l->key);
        s_local_keys = LUMIP_KEYS_ALL;
    }
    bool same = !strcmp(l->val, lit);
    if (!same) s_local_keys |= 1;
    snprintf(l->val, sizeof l->val, "%s", lit);
    l->held = held;
    l->moved = false;
    l->wrote = lv_tick_get();
    if (!same) local_reparse();   /* the same value again: the parsed state already says it */
    return true;
}

/* @cost O(keys) per drop; keys <= LUMILANG_LOCAL_MAX (16), as local_reparse */
static void local_drop(local_t *l)
{
    s_local_keys = LUMIP_KEYS_ALL;
    *l = s_local[--s_n_local];
    local_reparse();
}

/* A document going: its keys go; the caller has stopped any sweep still writing them (drag_stop()). */
/* @cost O(keys) per document; as local_drop */
static void local_clear(void)
{
    s_n_local = 0;
    local_reparse();
}

/* The server reached a local value: numbers alike to the 6 digits a local number is written
 * with (a cover's 80 is a drag's 80.0), strings byte for byte, booleans by truth; kinds never cross. */
static bool local_equal(lumiv_t server, lumiv_t mine)
{
    if (lumiv_is_num(server) && lumiv_is_num(mine)) {
        char a[LUMILANG_LOCAL_VAL], b[LUMILANG_LOCAL_VAL];
        snprintf(a, sizeof a, "%.6g", lumiv_dbl(server));
        snprintf(b, sizeof b, "%.6g", lumiv_dbl(mine));
        return !strcmp(a, b);
    }
    if (lumiv_is_str(server) && lumiv_is_str(mine)) {
        unsigned n = 0, m = 0;
        const char *s = lumiv_span(server, &n), *t = lumiv_span(mine, &m);
        return n == m && !memcmp(s, t, n);
    }
    return lumiv_is_bool(server) && lumiv_type(server) == lumiv_type(mine);
}

/* A released key past its settle time, the server having answered something else: the server's value shows.
 * A key the server never moves (no server key, a sheet's closed default) stays, as before C2. */
static bool local_due(const local_t *l, uint32_t now)
{
    return !l->held && l->moved && now - l->wrote >= LUMILANG_SETTLE_MS;
}

/* The patch pass over what local state moved; a gate built in place only with `flips`. */
/* @cost O(fp x names + groups x shapes x ptx x instr + fresh x (nodes + shapes x pts) + looks x node_sets x node_sets) per local write; as fast_patch, fresh_flush and trig_restate */
static bool local_patch(bool finger, bool flips)
{
    int moved = 0;
    if (finger && !s_local_keys) return true;   /* a finger's write that moved no key: nothing to read again */
    s_local_pass = true;
    s_local_finger = finger;
    s_wr_on = finger;   /* Only the keys a finger moved need reading in its pass. */
    s_wr_mask = s_local_keys;
    bool patched = s_lumip_describes_screen && fast_patch(s_state_owned, &moved, flips);
    s_local_pass = s_local_finger = false;
    if (patched) {
        if (moved) lv_obj_update_layout(s_tracked_scr);
        fresh_flush();
        trig_restate(screen_ctx(0));
        s_local_keys = 0;
    }
    s_wr_on = false;
    return patched;
}

/* Out of the event that wrote it: the gates the write flipped built in place, else the screen. */
/* @cost O(nodes x (cls x keys + pts x count x instr) + fp x names + groups x shapes x ptx x instr + fresh x (nodes + shapes x pts) + looks x node_sets x node_sets) per local write; as local_rebuild after local_patch */
static void local_flip(void *unused)
{
    (void) unused;
    if (s_doc_owned && s_tracked_scr && s_tracked_scr == lv_screen_active() && !local_patch(false, true))
        local_rebuild(NULL);
}

/* Redraw what local state moved: the patch pass, a held finger's gates built
 * in place, or the rest deferred out of the event. A finger's value snaps (an
 * eased value restarting its sweep on every move trails the finger); a tap's
 * `set` lands past any role but keeps its `ease`. @req UI-15 */
/* @cost O(fp x names + groups x shapes x ptx x instr + fresh x (nodes + shapes x pts) + looks x node_sets x node_sets) per local write; as local_patch */
static void local_repaint(bool live, bool finger)
{
    if (!s_doc_owned || !s_tracked_scr || s_tracked_scr != lv_screen_active()) return;
    if (!local_patch(finger, live) && !live) lv_async_call(local_flip, NULL);
}

/* A released key waits on a server that has moved: the settle timer has work. */
/* @cost O(keys) per call; keys <= LUMILANG_LOCAL_MAX (16) */
static bool local_waiting(void)
{
    const local_t *l = s_local, *end = s_local + s_n_local;
    while (l < end && (l->held || !l->moved)) l++;
    return l < end;
}

/* With no new server message: a due key gives way and the server's value is drawn. UI task. */
/* @cost O(keys x keys + fp x names + groups x shapes x ptx x instr + fresh x (nodes + shapes x pts) + looks x node_sets x node_sets) per settle tick; keys <= LUMILANG_LOCAL_MAX (16), each drop as local_drop, then one local_repaint */
static void local_settle_cb(lv_timer_t *t)
{
    uint8_t had = s_n_local;
    for (uint8_t i = had; i-- > 0;)
        if (local_due(&s_local[i], lv_tick_get())) local_drop(&s_local[i]);
    if (s_n_local < had) local_repaint(false, false);
    if (local_waiting()) return;
    lv_timer_pause(t);
}

/* The settle timer runs while a released key waits; it pauses itself after. */
/* @cost O(keys) per call; keys <= LUMILANG_LOCAL_MAX (16), as local_waiting */
static void local_settle_arm(void)
{
    if (!local_waiting()) return;
    if (!s_settle_timer) s_settle_timer = lv_timer_create(local_settle_cb, LUMILANG_SETTLE_POLL, NULL);
    else lv_timer_resume(s_settle_timer);
}

/* A new server state arrives: a held key keeps its local value and notes what the server said;
 * a released one gives way once the server reaches it, or when it is due; a shared one once a newer
 * stamp is admitted. @req UI-57 @req PRO-7 */
/* @cost O(keys x (names + keys)) per state; keys <= LUMILANG_LOCAL_MAX (16), names = the state's members (turntable 22), as lumiv_get_name, local_get and local_drop */
static void local_on_server(const luminode_doc_t *st)
{
    lumiv_t root = st ? lumiv_of(st, luminode_root(st)) : lumiv_none();
    uint32_t adopted = shared_adopted();
    for (uint8_t i = s_n_local; i-- > 0;) {
        local_t *l = &s_local[i];
        unsigned len = (unsigned) strlen(l->key);
        lumiv_t v = lumiv_get_name(root, l->key, len);
        uint32_t sig = local_sig(v);
        int sh = shared_index(l->key, len);
        if (sh >= 0) {   /* never settles: a late value must not win over the panel's newer stamp */
            l->server = sig;
            if (!l->held && (adopted >> sh) & 1u) local_drop(l);
            continue;
        }
        if (!l->held && sig != l->server) l->moved = true;
        l->server = sig;
        bool gives = local_equal(v, local_get(l->key, len)) || local_due(l, lv_tick_get());
        if (!l->held && gives) local_drop(l);
    }
    local_settle_arm();
}

/* @cost O(keys + names + globals) per write; as local_put */
static void local_put_num(const char *key, double v, bool held)
{
    char lit[LUMILANG_LOCAL_VAL];
    snprintf(lit, sizeof lit, "%.6g", v);
    local_put(key, (unsigned) strlen(key), lit, held);
}
