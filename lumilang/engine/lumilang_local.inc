#pragma once
/* Keys the device wrote itself, read before the server's state: a heap table grown as a document writes them, a drag's keys
 * reserved at its press so its moves grow nothing, a script's up to LUMILANG_LOCAL_SCRIPT_KEYS. A part of lumilang.c. @req UI-57 */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* A held key keeps its value whatever the server sends. A released one is pending: it gives way when
 * the server's value equals it, or - once the server's value has moved since the write - when
 * LUMILANG_SETTLE_MS have passed since the last local write (C2). Held as JSON text in one small tree,
 * so every reader reads it as the server's. */
#define LUMILANG_LOCAL_FIRST 8     /* the table's first size, doubled as keys arrive */
#define LUMILANG_LOCAL_SCRIPT_KEYS 64   /* keys a document's script may add; past them lumilang.set raises MemoryError */
#define LUMILANG_DRAG_KEYS 4       /* a drag's two parts, its `pressed` and its `past`: reserved at its press */
#define LUMILANG_SET_KEYS 16       /* a tap's `set` writes this many keys at most: audio_mixer's 14 controls */
#define LUMILANG_LOCAL_SHORT 24    /* a document set's value, a drag's saved one, as JSON text with its NUL */
#define LUMILANG_LOCAL_LITERAL 1024u /* a written value's JSON text at most, its NUL apart @req PLG-120 */
#define LUMILANG_LOCAL_TEXT (LUMINODE_MAX_POOL / 3u * 2u) /* every key's text together: a 4 KB block of the parser's pool holds three of the longest */
#define LUMILANG_SETTLE_MS 3000u   /* a cover's or a transition's answers on the way, then the server's value shows */
#define LUMILANG_SETTLE_POLL 100u  /* how often a due key is looked for: the server's value shows this late at most */
_Static_assert(LUMILANG_LOCAL_LITERAL <= 1024u, "LUMILANG_LOCAL_TEXT: a longer value wastes more of a pool block");
typedef struct {
    char     key[LUMILANG_LOCAL_KEY];
    char    *literal;                /* a JSON literal, LUMILANG_MEM_DOCUMENT; NULL before the first write */
    uint16_t room;                   /* bytes `literal` holds */
    uint32_t server;                 /* the server's value when last seen */
    uint32_t wrote;                  /* lv_tick_get() at the last local write */
    bool     held;
    bool     moved;                  /* the server's value changed since the last local write */
    bool     scripted;               /* a script wrote it first: counted against LUMILANG_LOCAL_SCRIPT_KEYS */
} local_t;
static local_t *s_local;          /* LUMILANG_MEM_DOCUMENT; slots past s_local_count keep their `literal` for the next key */
static unsigned s_local_count, s_local_room, s_local_scripted;
static char *s_local_text;        /* the keys' JSON text local_reparse() parses; the document's, freed with it */
static size_t s_local_text_room;
static bool s_local_no_memory;   /* the last refused local_put() was for want of memory or past the script's keys */
static bool s_local_batched, s_local_stale;   /* a script's writes parse once, at its redraw */
#if LUMILANG_TEST_COUNTERS
static unsigned s_local_allocations;   /* the store's own allocations since boot */
unsigned lumilang_local_debug_allocations(void) { return s_local_allocations; }
unsigned lumilang_local_debug_slots(void) { return s_local_room; }
#define LOCAL_ALLOCATED() s_local_allocations++
#else
#define LOCAL_ALLOCATED() ((void) 0)
#endif
static lv_timer_t *s_settle_timer;

/* @cost O(keys) per call; keys = the keys the document wrote */
LUMILANG_HOT static local_t *local_find(const char *name, unsigned len)
{
    for (unsigned index = 0; index < s_local_count; index++)
        if (strlen(s_local[index].key) == len && !memcmp(s_local[index].key, name, len)) return &s_local[index];
    return NULL;
}

/* @cost O(keys + names) per read; keys as local_find, names = the local tree's members as lumiv_get_name */
LUMILANG_HOT static lumiv_t local_get(const char *name, unsigned len)
{
    if (!s_local_doc || !local_find(name, len)) return lumiv_none();
    return lumiv_get_name(lumiv_of(s_local_doc, luminode_root(s_local_doc)), name, len);
}

/* The JSON text of the first `slots` slots at most: their names and each value's whole room. */
/* @cost O(slots) per call; slots = the table's slots, as local_slots */
static size_t local_bytes(unsigned slots)
{
    size_t bytes = 3;
    for (unsigned index = 0; index < slots; index++) bytes += strlen(s_local[index].key) + s_local[index].room + 3;
    return bytes;
}

/* The text buffer holds local_bytes(), `more` bytes besides, so a value that stays within its room never grows it.
 * 0, or the bytes it could not get. */
/* @cost O(slots) per call; as local_bytes */
static size_t local_text(unsigned slots, size_t more)
{
    size_t need = local_bytes(slots) + more;
    if (need <= s_local_text_room) return 0;
    char *grown = lumilang_port_realloc(s_local_text, need, LUMILANG_MEM_DOCUMENT);
    LOCAL_ALLOCATED();
    if (!grown) return need;
    s_local_text = grown;
    s_local_text_room = need;
    return 0;
}

/* @cost O(keys) per write; keys = the keys the document wrote, then one luminode_parse of their text */
static void local_reparse(void)
{
    s_local_stale = false;
    luminode_free(s_local_doc);
    s_local_doc = NULL;
    if (!s_local_count) return;
    size_t lacking = local_text(s_local_count, 0);
    if (lacking) {
        LUMILOG(W, 237, "no memory for %u bytes of locally written keys: they read as the server's", (unsigned) lacking);
        return;
    }
    size_t at = 0;
    s_local_text[at++] = '{';
    for (unsigned index = 0; index < s_local_count; index++)
        at += (size_t) snprintf(s_local_text + at, s_local_text_room - at, "%s\"%s\":%s", index ? "," : "", s_local[index].key,
                                s_local[index].literal);
    s_local_text[at++] = '}';
    s_local_doc = luminode_parse(s_local_text, at, NULL);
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

/* The state a build reads while it writes keys (a scene's sides), not yet the screen's: what the server said of them. */
static lumiv_t s_local_built;

/* @cost O(names) per call; names = the server state's members, as lumiv_get_name */
static uint32_t server_sig(const char *key)
{
    lumiv_t root = lumiv_ok(s_local_built) ? s_local_built : s_state_owned ? lumiv_of(s_state_owned, luminode_root(s_state_owned)) : lumiv_none();
    return lumiv_ok(root) ? local_sig(lumiv_get_name(root, key, (unsigned) strlen(key))) : 0;
}

/* The table at `slots` at least; false with no memory for it. A grow moves every slot. */
/* @cost O(keys) per call; keys = the table's slots */
static bool local_slots(unsigned slots)
{
    if (slots <= s_local_room) return true;
    local_t *grown = lumilang_port_realloc(s_local, slots * sizeof *grown, LUMILANG_MEM_DOCUMENT);
    LOCAL_ALLOCATED();
    if (!grown) return false;
    memset(grown + s_local_room, 0, (slots - s_local_room) * sizeof *grown);
    s_local = grown;
    s_local_room = slots;
    return true;
}

/* A slot for a new key, the table doubled when full; NULL with no memory for it. */
/* @cost O(keys) per grow, O(1) otherwise; keys = the keys the document wrote */
static local_t *local_room(void)
{
    if (s_local_count == s_local_room && !local_slots(s_local_room ? s_local_room * 2u : LUMILANG_LOCAL_FIRST)) return NULL;
    return &s_local[s_local_count++];
}

/* @cost O(keys) per drop; as local_reparse */
static void local_drop(local_t *local)
{
    s_rest_newer = true;
    s_local_keys = LUMIP_KEYS_ALL;
    s_local_scripted -= local->scripted;
    local_t gone = *local;
    *local = s_local[--s_local_count];
    s_local[s_local_count] = (local_t) { .literal = gone.literal, .room = gone.room };   /* kept for the next key */
    local_reparse();
}

/* @cost O(1) per call */
static bool local_grow(local_t *local, size_t room)
{
    char *grown = lumilang_port_realloc(local->literal, room, LUMILANG_MEM_DOCUMENT);
    LOCAL_ALLOCATED();
    if (!grown) return false;
    if (!local->literal) grown[0] = '\0';
    local->literal = grown;
    local->room = (uint16_t) room;
    return true;
}

/* Room in `local` for any short value. */
static bool local_short(local_t *local)
{
    return local->room >= LUMILANG_LOCAL_SHORT || local_grow(local, LUMILANG_LOCAL_SHORT);
}

/* Short slots for `keys` more keys, and the text for every slot and their names, `names` bytes: what a drag's press
 * reserves. False with no memory: the drag does not start. */
/* @cost O(keys) per call; keys = the table's slots, as local_slots */
static bool local_reserve(unsigned keys, size_t names)
{
    unsigned slots = s_local_count + keys;
    if (!local_slots(slots)) return false;
    for (unsigned index = s_local_count; index < slots; index++)
        if (!local_short(&s_local[index])) return false;
    return !local_text(slots, names);
}

/* Whether `local` has room for `size` bytes, grown to them if need be. One parse reads every key: past its pool they
 * would all read as absent, so a new key or a longer value stops at LUMILANG_LOCAL_TEXT. @req UI-57 */
/* @cost O(slots) per call; as local_bytes */
static bool local_fits(local_t *local, size_t size, bool fresh)
{
    size_t more = size > local->room ? size - local->room : 0;
    if ((fresh || more) && local_bytes(s_local_count) + more > LUMILANG_LOCAL_TEXT) return false;
    return !more || local_grow(local, size);
}

/* False when the key or the value is too long, memory is out (s_local_no_memory) or it names a global: the write is dropped. */
/* @cost O(keys + names + globals) per write; keys as local_find, local_room, local_bytes and local_reparse, names as server_sig, globals as global_is */
static bool local_put(const char *key, unsigned klen, const char *lit, bool held)
{
    s_local_no_memory = false;
    if (global_is(owned_globals(), key, klen)) {
        LUMILOG(W, 107, "'%.*s' is a global: the host writes it, a document only reads it", (int) klen, key);
        return false;
    }
    local_t *local = local_find(key, klen);
    bool fresh = !local;
    if (!local) {
        /* No refusal below names the key: a script may have made it from what it read. @req UI-57 */
        if (klen >= LUMILANG_LOCAL_KEY) {
            LUMILOG(W, 63, "a locally written key over %d bytes: not written", LUMILANG_LOCAL_KEY - 1);
            return false;
        }
        local = local_room();
        if (!local) {
            LUMILOG(E, 68, "no memory for a table of %u locally written keys: one is not written", s_local_room ? s_local_room * 2u : LUMILANG_LOCAL_FIRST);
            s_local_no_memory = true;
            return false;
        }
        memcpy(local->key, key, klen);
        local->key[klen] = '\0';
        if (local->literal) local->literal[0] = '\0';   /* a reused slot still holds a dropped key's value: an equal write would mark nothing moved */
        local->server = server_sig(local->key);
        s_local_keys = LUMIP_KEYS_ALL;
    }
    size_t length = strlen(lit);
    if (length > LUMILANG_LOCAL_LITERAL || !local_fits(local, length + 1, fresh)) {
        s_local_no_memory = length <= LUMILANG_LOCAL_LITERAL;
        LUMILOG(W, 236, "a locally written %u-byte value is not written (over %u bytes, or no memory)", (unsigned) length,
             LUMILANG_LOCAL_LITERAL);
        if (fresh) local_drop(local);   /* never left counted without a value */
        return false;
    }
    bool same = !strcmp(local->literal, lit);
    if (!same) s_local_keys |= 1;
    memcpy(local->literal, lit, length + 1);
    local->held = held;
    local->moved = false;
    local->wrote = lv_tick_get();
    if (same) return true;   /* the same value again: the parsed state already says it */
    if (s_local_batched) s_local_stale = true;
    else local_reparse();
    return true;
}

/* A document going: its keys go; the caller has stopped any sweep still writing them (drag_stop()). */
/* @cost O(keys) per document; as local_drop */
static void local_clear(void)
{
    s_rest_newer = true;
    for (unsigned index = 0; index < s_local_room; index++) free(s_local[index].literal);
    free(s_local);
    free(s_local_text);
    s_local = NULL;
    s_local_text = NULL;
    s_local_count = s_local_room = s_local_scripted = 0;
    s_local_text_room = 0;
    local_reparse();
}

/* The server reached a local value: numbers alike to the 6 digits a local number is written
 * with (a cover's 80 is a drag's 80.0), strings byte for byte, booleans by truth; kinds never cross. */
static bool local_equal(lumiv_t server, lumiv_t mine)
{
    if (lumiv_is_num(server) && lumiv_is_num(mine)) {
        char theirs[LUMILANG_LOCAL_SHORT], ours[LUMILANG_LOCAL_SHORT];
        snprintf(theirs, sizeof theirs, "%.6g", lumiv_dbl(server));
        snprintf(ours, sizeof ours, "%.6g", lumiv_dbl(mine));
        return !strcmp(theirs, ours);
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
static bool local_due(const local_t *local, uint32_t now)
{
    return !local->held && local->moved && now - local->wrote >= LUMILANG_SETTLE_MS;
}

/* The patch pass over what local state moved (patch_local() in lumilang.c). */
/* @cost O(fp x names + groups x shapes x ptx x instr + fresh x (nodes + shapes x pts) + looks x node_sets x node_sets) per local write; as patch_local */
static bool local_patch(bool finger) { return s_patch_hooks.local_patch(finger); }

/* Out of the event that wrote it: the screen built again, or the sheet whose slot it is given (patch_flip() in lumilang.c). */
/* @cost O(nodes x (cls x keys + pts x count x instr) + fp x names + groups x shapes x ptx x instr + fresh x (nodes + shapes x pts) + looks x node_sets x node_sets) per local write; as patch_flip */
static void local_flip(void *sheet) { s_patch_hooks.local_flip(sheet); }

/* Redraw what local state moved: the patch pass, a held finger's gates built
 * in place, or the rest deferred out of the event. A finger's value snaps (an
 * eased value restarting its sweep on every move trails the finger); a tap's
 * `set` lands past any role but keeps its `ease`. @req UI-15 */
/* @cost O(fp x names + groups x shapes x ptx x instr + fresh x (nodes + shapes x pts) + looks x node_sets x node_sets) per local write; as local_patch */
static void local_repaint(bool live, bool finger)
{
    if (!retained_up()) return;
    if (!local_patch(finger) && !live) lv_async_call(local_flip, NULL);
}

/* A released key waits on a server that has moved: the settle timer has work. */
/* @cost O(keys) per call; keys = the keys the document wrote */
static bool local_waiting(void)
{
    for (unsigned index = 0; index < s_local_count; index++)
        if (!s_local[index].held && s_local[index].moved) return true;
    return false;
}

/* With no new server message: a due key gives way and the server's value is drawn. UI task. */
/* @cost O(keys x keys + fp x names + groups x shapes x ptx x instr + fresh x (nodes + shapes x pts) + looks x node_sets x node_sets) per settle tick; keys = the keys the document wrote, each drop as local_drop, then one local_repaint */
static void local_settle_cb(lv_timer_t *t)
{
    unsigned had = s_local_count;
    for (unsigned index = had; index-- > 0;)
        if (local_due(&s_local[index], lv_tick_get())) local_drop(&s_local[index]);
    if (s_local_count < had) local_repaint(false, false);
    if (local_waiting()) return;
    lv_timer_pause(t);
}

/* The settle timer runs while a released key waits; it pauses itself after. */
/* @cost O(keys) per call; as local_waiting */
static void local_settle_arm(void)
{
    if (!local_waiting()) return;
    if (!s_settle_timer) s_settle_timer = lv_timer_create(local_settle_cb, LUMILANG_SETTLE_POLL, NULL);
    else lv_timer_resume(s_settle_timer);
}

/* A new server state arrives: a held key keeps its local value and notes what the server said;
 * a released one gives way once the server reaches it, or when it is due; a shared one once a newer
 * stamp is admitted. @req UI-57 @req PRO-7 */
/* @cost O(keys x (names + keys)) per state; keys = the keys the document wrote, names = the state's members (turntable 22), as lumiv_get_name, local_get and local_drop */
static void local_on_server(const luminode_doc_t *state)
{
    lumiv_t root = state ? lumiv_of(state, luminode_root(state)) : lumiv_none();
    uint32_t adopted = shared_adopted();
    for (unsigned index = s_local_count; index-- > 0;) {
        local_t *local = &s_local[index];
        unsigned length = (unsigned) strlen(local->key);
        lumiv_t value = lumiv_get_name(root, local->key, length);
        uint32_t signature = local_sig(value);
        int shared = shared_index(local->key, length);
        if (shared >= 0) {   /* never settles: a late value must not win over the panel's newer stamp */
            local->server = signature;
            if (!local->held && (adopted >> shared) & 1u) local_drop(local);
            continue;
        }
        if (!local->held && signature != local->server) local->moved = true;
        local->server = signature;
        bool gives = local_equal(value, local_get(local->key, length)) || local_due(local, lv_tick_get());
        if (!local->held && gives) local_drop(local);
    }
    local_settle_arm();
}

/* @cost O(keys + names + globals) per write; as local_put */
static void local_put_num(const char *key, double v, bool held)
{
    char lit[LUMILANG_LOCAL_SHORT];
    snprintf(lit, sizeof lit, "%.6g", v);
    local_put(key, (unsigned) strlen(key), lit, held);
}

/* A whole number, with no double on the way: for a key written every second (FMT-30). */
/* @cost O(keys + names + globals) per write; as local_put */
static void local_put_int(const char *key, int32_t v, bool held)
{
    char lit[LUMILANG_LOCAL_SHORT];
    snprintf(lit, sizeof lit, "%d", (int) v);
    local_put(key, (unsigned) strlen(key), lit, held);
}
