#pragma once
/* Keys the host registers and feeds, read where a document declares them in `globals`; read-only to it. A part of lumilang.c. @req UI-89 */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

#if LUMILANG_GLOBALS

/* Static: a host feeds these from a timer and must not fail for want of heap. A value is held raw
 * and written out as JSON only when the values tree is parsed again, so a set nothing reads formats
 * nothing; an unchanged number is one compare. A slot keeps the setter's key, not a copy (lumilang.h). */
#ifndef LUMILANG_GLOBAL_MAX   /* a host that feeds more raises it in its own build (android/mkapk.py) */
#define LUMILANG_GLOBAL_MAX 19   /* the panel's 8 clock, 5 battery and 6 system keys; 24 B of DRAM a slot. @req UI-125 @req UI-164 */
#endif
#define LUMILANG_GLOBAL_STR 16   /* a schema string default's 15 bytes and its NUL */
enum { G_UNSET, G_NUM, G_STR };
typedef struct {
    const char *key;
    uint8_t kind;
    uint8_t node;   /* the value's node in s_global_document as global_refresh() wrote it; 0: not in it */
    uint8_t length;
    union { double num; char str[LUMILANG_GLOBAL_STR]; } v;
} global_t;
static global_t s_global[LUMILANG_GLOBAL_MAX];
static uint8_t  s_n_global;
static uint32_t s_global_want;    /* bit i: the screen's document declares s_global[i] */
static uint32_t s_global_moved;   /* the key buckets of the wanted values moved since the last apply (global_store) */
static bool     s_global_stale;   /* the values tree is behind */
static luminode_doc_t *s_global_document;
static void   (*s_global_want_callback)(void);
static uint64_t s_global_noted;            /* the document whose missing keys were last logged */
static int      s_global_patches;          /* lumilang_values_debug() */

_Static_assert(LUMILANG_GLOBAL_MAX < KEY_BUCKETS, "s_global_want is a bit a slot, and a slot's key bucket 1 + its index");

/* @cost O(slots) per call; slots <= LUMILANG_GLOBAL_MAX */
static global_t *global_slot(const char *key, unsigned len)
{
    for (global_t *g = s_global; g < s_global + s_n_global; g++)
        if (g->length == len && !memcmp(g->key, key, len)) return g;
    return NULL;
}

/* The member of a document's `globals` (`decl`) naming `name`: a declared global, read from the host. */
/* @cost O(keys) per call; bounded: the keys of a `globals` object */
static lumiv_t global_decl(lumiv_t decl, const char *name, unsigned len)
{
    return lumiv_ok(decl) ? lumiv_get_name(decl, name, len) : lumiv_none();
}

/* @cost O(slots x keys) per screen build; slots <= LUMILANG_GLOBAL_MAX, keys as global_decl */
static uint32_t global_want_of(lumiv_t globals)
{
    uint32_t mask = 0;
    for (uint8_t slot = 0; slot < s_n_global; slot++)
        if (lumiv_ok(global_decl(globals, s_global[slot].key, s_global[slot].length))) mask |= 1u << slot;
    return mask;
}

/* `g` as a member of the values tree, at `out`; a whole number under 1e9 as %.9g spells it, past the soft-double
 * formatter (the clock's, each second). */
/* @cost O(len) per member; len <= LUMILANG_GLOBAL_STR */
static int global_member(char *out, size_t cap, const global_t *g, bool first)
{
    const char *sep = first ? "" : ",";
    if (g->kind == G_STR) {
        char esc[2 * LUMILANG_GLOBAL_STR];
        lumilang_json_escape(esc, sizeof esc, g->v.str);
        return snprintf(out, cap, "%s\"%s\":\"%s\"", sep, g->key, esc);
    }
    double num = g->v.num;
    if (num > -1e9 && num < 1e9 && num == (double) (long) num && !(num == 0 && signbit(num)))
        return snprintf(out, cap, "%s\"%s\":%ld", sep, g->key, (long) num);
    return snprintf(out, cap, "%s\"%s\":%.9g", sep, g->key, num);
}

/* The values tree, parsed again when a value moved; never mid-read: only here and before a build. */
/* @cost O(slots x len) per refresh; slots <= LUMILANG_GLOBAL_MAX, len <= LUMILANG_GLOBAL_STR; as global_member */
static void global_refresh(void)
{
    if (!s_global_stale) return;
    char text[LUMILANG_GLOBAL_MAX * (LUMILANG_NAME_LENGTH + 2 * LUMILANG_GLOBAL_STR + 8) + 2];
    size_t at = 0;
    text[at++] = '{';
    for (const global_t *slot = s_global; slot < s_global + s_n_global; slot++)
        if (slot->kind != G_UNSET) at += (size_t) global_member(text + at, sizeof text - at, slot, at == 1);
    text[at++] = '}';
    luminode_free(s_global_document);
    s_global_document = at > 2 ? luminode_parse(text, at, NULL) : NULL;
    uint16_t node = s_global_document ? luminode_first(s_global_document, luminode_root(s_global_document)) : 0;
    for (global_t *slot = s_global; slot < s_global + s_n_global; slot++) {   /* the members, in slot order */
        slot->node = slot->kind != G_UNSET ? (uint8_t) node : 0;
        if (slot->node) node = luminode_next(s_global_document, node);
    }
    s_global_stale = false;
}

/* A name a document declares in `globals`: the host's value, else the declared default. 0: not declared; else 1 + the
 * key bucket the read notes (1 + the slot for a fed value, 0 for a default, which the key's first or last set moves). */
/* @cost O(keys + slots) per call; as global_decl, global_slot */
static unsigned global_of(lumiv_t globals, const char *name, unsigned length, lumiv_t *out)
{
    lumiv_t declared = global_decl(globals, name, length);
    if (!lumiv_ok(declared)) return 0;
    const global_t *slot = s_global_document ? global_slot(name, length) : NULL;
    bool fed = slot && slot->node;
    *out = fed ? lumiv_of(s_global_document, slot->node) : declared;
    return fed ? 2u + (unsigned) (slot - s_global) : 1u;
}

/* @cost O(keys) per call; as global_decl */
static bool global_is(lumiv_t decl, const char *name, unsigned len)
{
    return lumiv_ok(global_decl(decl, name, len));
}

/* Before a screen build reads anything: the host hears what the document wants first, so the
 * build reads values fed for it rather than a second pass patching them in. */
/* @cost O(slots x keys + members x slots) per screen build; members = a document's `globals`; as global_want_of, global_slot */
static void global_before_build(lumiv_t decl, uint64_t fp, bool screen)
{
    global_refresh();
    if (!screen) return;   /* a sheet reads what is there; the screen's document says what is fed */
    uint32_t want = global_want_of(decl);
    if (want != s_global_want) {
        s_global_want = want;
        if (s_global_want_callback) s_global_want_callback();
    }
    s_global_moved = 0;
    global_refresh();   /* what the host fed on hearing it */
    if (fp == s_global_noted || !lumiv_is_obj(decl)) return;
    s_global_noted = fp;
    LUMIV_FOREACH(m, decl) {
        unsigned len = 0;
        const char *k = luminode_key_span(m.d, m.h, &len);
        if (k && !global_slot(k, len))
            LUMILOG(W, 104, "global '%.*s' is declared and this panel does not provide it: the document's default shows",
                 (int) len, k);
    }
}

/* The key's slot, made on first use, keeping `key` itself unless `copy` (a key that does not outlive the call);
 * NULL (logged) when it does not fit. */
/* @cost O(slots + keys) per call; as global_slot, global_decl */
static global_t *global_take(const char *key, bool copy)
{
    size_t len = key ? strlen(key) : 0;
    global_t *g = len ? global_slot(key, (unsigned) len) : NULL;
    if (g) return g;
    const char *kept = key;
    if (!len || len >= LUMILANG_NAME_LENGTH || strpbrk(key, "\"\\") || s_n_global >= LUMILANG_GLOBAL_MAX   /* a quote would break the values tree */
        || (copy && !(kept = strdup(key)))) {
        LUMILOG(W, 105, "global '%s' refused: more than %d keys, a key over %d bytes or with a quote",
             key ? key : "", LUMILANG_GLOBAL_MAX, LUMILANG_NAME_LENGTH - 1);
        return NULL;
    }
    g = &s_global[s_n_global];
    g->key = kept;
    g->kind = G_UNSET;
    g->node = 0;
    g->length = (uint8_t) len;
    if (global_is(owned_globals(), key, (unsigned) len)) s_global_want |= 1u << s_n_global;
    s_n_global++;
    return g;
}

/* `key` holds `kind` (`num` or `str`) from now: the tree is behind, and a wanted one is due a patch. */
/* @cost O(slots) per call; as global_take */
static bool global_store(const char *key, bool copy, uint8_t kind, double number, const char *text)
{
    global_t *entry = global_take(key, copy);
    if (!entry) return false;
    if (kind == G_STR && strlen(text) >= LUMILANG_GLOBAL_STR) {
        LUMILOG(W, 106, "global '%s' refused a string over %d bytes", key, LUMILANG_GLOBAL_STR - 1);
        return false;
    }
    if (entry->kind == kind && (kind == G_UNSET || (kind == G_NUM ? entry->v.num == number : !strcmp(entry->v.str, text))))
        return true;
    bool was_fed = entry->kind != G_UNSET;
    entry->kind = kind;
    if (kind == G_NUM) entry->v.num = number;
    if (kind == G_STR) strcpy(entry->v.str, text);
    s_global_stale = true;
    unsigned slot = (unsigned) (entry - s_global);
    if (s_global_want & (1u << slot))   /* the buckets global_of notes */
        s_global_moved |= 1u << (1 + slot) | (was_fed != (kind != G_UNSET));
    return true;
}

/* @cost O(slots) per call; as global_store */
bool lumilang_value_set_number(const char *key, double value) { return global_store(key, false, G_NUM, value, NULL); }
/* @cost O(slots) per call; as global_store */
bool lumilang_value_set_string(const char *key, const char *text) { return text ? global_store(key, false, G_STR, 0, text) : false; }
/* @cost O(slots) per call; as global_store */
bool lumilang_value_clear(const char *key) { return global_store(key, false, G_UNSET, 0, NULL); }

/* @cost O(slots) per call; as global_slot */
bool lumilang_value_wanted(const char *key)
{
    global_t *g = key ? global_slot(key, (unsigned) strlen(key)) : NULL;
    return g && (s_global_want & (1u << (g - s_global)));
}

void lumilang_values_on_want(void (*callback)(void)) { s_global_want_callback = callback; }

#if LUMILANG_TEST_COUNTERS   /* the host harness and the fuzzer set values from JSON; a board image links no caller */
/* @cost O(members x slots + len) per call; members = the object's keys, slots <= LUMILANG_GLOBAL_MAX, len = the JSON's bytes */
int lumilang_values_set_json(const char *json)
{
    luminode_doc_t *d = json ? luminode_parse(json, strlen(json), NULL) : NULL;
    lumiv_t root = d ? lumiv_of(d, luminode_root(d)) : lumiv_none();
    if (!lumiv_is_obj(root)) {
        luminode_free(d);
        return -1;
    }
    int n = 0;
    LUMIV_FOREACH(m, root) {
        unsigned kl = 0, sl = 0;
        const char *k = luminode_key_span(m.d, m.h, &kl), *sp = lumiv_is_str(m) ? lumiv_span(m, &sl) : NULL;
        char key[2 * LUMILANG_NAME_LENGTH], str[2 * LUMILANG_GLOBAL_STR];   /* room to be refused by name */
        snprintf(key, sizeof key, "%.*s", (int) kl, k ? k : "");
        snprintf(str, sizeof str, "%.*s", (int) sl, sp ? sp : "");
        n += lumiv_is_num(m) ? global_store(key, true, G_NUM, lumiv_dbl(m), NULL)
           : lumiv_is_bool(m) ? global_store(key, true, G_NUM, lumiv_is_true(m), NULL)
           : sp ? global_store(key, true, G_STR, 0, str) : global_store(key, true, G_UNSET, 0, NULL);
    }
    luminode_free(d);
    return n;
}
#endif

int lumilang_values_debug(int *n_keys)
{
    *n_keys = s_n_global;
    return s_global_patches;
}

#else   /* the part is left out: no host value is held, and tree_whole() refuses a document stating `globals` @req UI-208 */
static uint32_t s_global_moved;   /* never set: lumilang_values_apply() patches nothing */
static int      s_global_patches;
static void global_refresh(void) {}
static unsigned global_of(lumiv_t globals, const char *name, unsigned length, lumiv_t *out) { return 0; }
static bool global_is(lumiv_t decl, const char *name, unsigned len) { return false; }
static void global_before_build(lumiv_t decl, uint64_t fp, bool screen) {}
bool lumilang_value_set_number(const char *key, double value) { return false; }
bool lumilang_value_set_string(const char *key, const char *text) { return false; }
bool lumilang_value_clear(const char *key) { return false; }
bool lumilang_value_wanted(const char *key) { return false; }
void lumilang_values_on_want(void (*callback)(void)) {}
#if LUMILANG_TEST_COUNTERS
int lumilang_values_set_json(const char *json) { return -1; }
#endif
int lumilang_values_debug(int *n_keys)
{
    *n_keys = 0;
    return s_global_patches;
}
#endif
