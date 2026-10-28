#pragma once
/* Shared state keys (PRO-7): a change carries an origin and a counter, the newest wins per key, a late or repeated message is dropped whole, and applying one sends nothing. A part of lumilang.c. @req PRO-7 @lumilang-cap state_stamp */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif
#include <stdatomic.h>

/* A key is held by the FNV-1a of its name; the document's `shared` array is the list. The record is
 * read on the network task (admit) and written on both, so it is one atomic word per key. */
#define LUMILANG_SHARED_MAX 4
#define STAMP_HAS   (1u << 24)   /* a stamp is held */
#define STAMP_ADOPT (1u << 25)   /* an admitted remote change: the local value gives way to it, once */
typedef struct { uint32_t h; _Atomic uint32_t rec; } shared_t;   /* rec: counter | origin << 16 | flags */
static shared_t s_shared[LUMILANG_SHARED_MAX];
static _Atomic uint8_t s_n_shared;
static _Atomic uint32_t s_clock;   /* a Lamport counter, uint16 in the low bits */

typedef struct { bool ok; char o; uint16_t n; } stamp_t;

/* a is later than b on the wrapping counter */
static bool stamp_after(uint16_t a, uint16_t b)
{
    uint16_t d = (uint16_t) (a - b);
    return d && d < 0x8000u;
}

/* a gesture before an automation: the last tie-break, the same order in Home Assistant */
static int stamp_rank(char o) { return o == 'e' ? 3 : o == 'p' ? 2 : o == 'm' ? 1 : 0; }

static bool stamp_beats(stamp_t s, uint32_t rec)
{
    if (!(rec & STAMP_HAS)) return true;
    if (s.n != (uint16_t) rec) return stamp_after(s.n, (uint16_t) rec);
    char ro = (char) ((rec >> 16) & 0xffu);
    return s.o != ro && stamp_rank(s.o) > stamp_rank(ro);
}

static bool stamp_same(stamp_t s, uint32_t rec)
{
    return (rec & STAMP_HAS) && s.n == (uint16_t) rec && s.o == (char) ((rec >> 16) & 0xffu);
}

/* @cost O(1) per call; bounded: a failed compare-and-swap retries once per racing writer */
static void clock_see(uint16_t n)
{
    uint32_t c = atomic_load(&s_clock);
    for (;;) {
        uint16_t base = stamp_after(n, (uint16_t) c) ? n : (uint16_t) c;
        if (atomic_compare_exchange_weak(&s_clock, &c, (uint16_t) (base + 1u))) return;
    }
}

static uint16_t clock_tick(void)
{
    uint16_t n = (uint16_t) (atomic_fetch_add(&s_clock, 1u) + 1u);
    return n ? n : (uint16_t) (atomic_fetch_add(&s_clock, 1u) + 1u);   /* 0 means "no stamp" on the wire */
}

/* @cost O(keys) per call; keys <= LUMILANG_SHARED_MAX */
static int shared_index(const char *name, unsigned len)
{
    uint32_t h = lumim_fnv(LUMIM_FNV0, name, len);
    unsigned cnt = atomic_load(&s_n_shared);
    for (unsigned i = 0; i < cnt; i++)
        if (s_shared[i].h == h) return (int) i;
    return -1;
}

/* A new document: its `shared` array is the list, and every record starts empty. */
/* @cost O(entries^2) per document; entries <= 4 (schema maxItems), lumiv_at walks i siblings */
static void shared_set(lumiv_t arr)
{
    atomic_store(&s_n_shared, 0);
    uint8_t n = 0;
    for (unsigned i = 0; lumiv_is_arr(arr) && i < lumiv_len(arr) && n < LUMILANG_SHARED_MAX; i++) {
        unsigned len = 0;
        lumiv_t e = lumiv_at(arr, i);
        const char *s = lumiv_is_str(e) ? lumiv_span(e, &len) : NULL;
        if (!s || !len || len >= LUMILANG_LOCAL_KEY) continue;
        s_shared[n].h = lumim_fnv(LUMIM_FNV0, s, len);
        atomic_store(&s_shared[n].rec, 0);
        n++;
    }
    atomic_store(&s_n_shared, n);
}

/* "p41": an origin and a counter, as a state names each shared key's own stamp. */
/* @cost O(1) per call; bounded: len <= 6 */
static stamp_t stamp_of_text(lumiv_t v)
{
    unsigned len = 0;
    const char *s = lumiv_is_str(v) ? lumiv_span(v, &len) : NULL;
    if (!s || len < 2 || len > 6) return (stamp_t) { 0 };
    unsigned n = 0;
    for (unsigned i = 1; i < len; i++) {
        if (s[i] < '0' || s[i] > '9') return (stamp_t) { 0 };
        n = n * 10u + (unsigned) (s[i] - '0');
    }
    return (stamp_t) { true, s[0], (uint16_t) n };
}

/* `~o` and `~n`: the message's own stamp. */
/* @cost O(members) per message; members = the message's, lumiv_get_name walks them */
static stamp_t stamp_of_message(lumiv_t root)
{
    lumiv_t o = lumiv_get_name(root, "~o", 2), n = lumiv_get_name(root, "~n", 2);
    unsigned len = 0;
    const char *s = lumiv_is_str(o) ? lumiv_span(o, &len) : NULL;
    if (!s || len != 1 || !lumiv_is_num(n)) return (stamp_t) { 0 };
    return (stamp_t) { true, s[0], (uint16_t) (long) lumiv_dbl(n) };
}

typedef struct { int index; stamp_t stamp; } stamp_hit_t;

/* The stamp a shared key's change carries: its own under `~s`, else the message's, else the clock's, as of now. */
/* @cost O(members) per key; members = the `~s` object's, as lumiv_get_name */
static stamp_t stamp_carried(lumiv_t per, stamp_t message, const char *key, unsigned length)
{
    stamp_t stamp = stamp_of_text(lumiv_get_name(per, key, length));
    if (!stamp.ok) stamp = message;
    return stamp.ok ? stamp : (stamp_t) { true, 'h', clock_tick() };
}

/* The admitted changes' stamps recorded, each key's record taking the origin and counter and the one-shot adopt flag. */
/* @cost O(keys) per message; keys <= LUMILANG_SHARED_MAX */
static void stamp_record(const stamp_hit_t *hit, unsigned count)
{
    for (unsigned at = 0; at < count; at++)
        atomic_store(&s_shared[hit[at].index].rec,
                     STAMP_HAS | STAMP_ADOPT | ((uint32_t) (unsigned char) hit[at].stamp.o << 16) | hit[at].stamp.n);
}

/* Whether to apply a dn/ state or patch, on the network task, before it is folded into the one the UI takes.
 * A message naming a shared key older than the record is dropped whole (patches hold shared keys only;
 * a state's other keys come again with the next message). An unstamped one is first, as of now. */
/* @cost O(members x keys) per message; members = the message's, keys <= LUMILANG_SHARED_MAX */
bool lumilang_stamp_admit(const luminode_doc_t *d)
{
    if (!d) return true;
    lumiv_t root = lumiv_of(d, luminode_root(d));
    if (!lumiv_is_obj(root)) return true;
    stamp_t msg = stamp_of_message(root);
    if (msg.ok) clock_see(msg.n);
    if (!atomic_load(&s_n_shared)) return true;
    lumiv_t per = lumiv_get_name(root, "~s", 2);
    stamp_hit_t hit[LUMILANG_SHARED_MAX];
    unsigned nh = 0;
    for (lumiv_t m = lumiv_first(root); lumiv_ok(m) && nh < LUMILANG_SHARED_MAX; m = lumiv_next(m)) {
        unsigned len = 0;
        const char *k = luminode_key_span(m.d, m.h, &len);
        int i = k && k[0] != '~' ? shared_index(k, len) : -1;
        if (i < 0) continue;
        stamp_t carried = stamp_carried(per, msg, k, len);
        uint32_t rec = atomic_load(&s_shared[i].rec);
        if (stamp_same(carried, rec)) continue;   /* the value this panel already holds */
        if (!stamp_beats(carried, rec)) return false;
        hit[nh].index = i;
        hit[nh++].stamp = carried;
    }
    stamp_record(hit, nh);
    return true;
}

/* A gesture wrote `from`: the counter for the emit that reports it, or 0 when `from` is no shared key. */
/* @cost O(keys) per emit; as shared_index */
unsigned lumilang_stamp_emit(const char *from, char *origin)
{
    int i = from ? shared_index(from, (unsigned) strlen(from)) : -1;
    if (i < 0) return 0;
    uint16_t n = clock_tick();
    atomic_store(&s_shared[i].rec, STAMP_HAS | ((uint32_t) 'p' << 16) | n);
    *origin = 'p';
    return n;
}

/* An admitted remote change is waiting for the next state: an identical one is not a skip then. */
/* @cost O(keys) per call; keys <= LUMILANG_SHARED_MAX */
static bool shared_pending(void)
{
    unsigned cnt = atomic_load(&s_n_shared);
    for (unsigned i = 0; i < cnt; i++)
        if (atomic_load(&s_shared[i].rec) & STAMP_ADOPT) return true;
    return false;
}

/* The admitted remote changes since the last state: bit i for shared key i, and cleared. */
/* @cost O(keys) per call; keys <= LUMILANG_SHARED_MAX */
static uint32_t shared_adopted(void)
{
    uint32_t bits = 0;
    unsigned cnt = atomic_load(&s_n_shared);
    for (unsigned i = 0; i < cnt; i++)
        if (atomic_fetch_and(&s_shared[i].rec, ~STAMP_ADOPT) & STAMP_ADOPT) bits |= 1u << i;
    return bits;
}
