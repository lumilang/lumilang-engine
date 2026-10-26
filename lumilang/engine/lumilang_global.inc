#pragma once
/* Keys the host registers and feeds, read where a document declares them in `globals`; read-only to it. A part of lumilang.c. @req UI-89 */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* Static: a host feeds these from a timer and must not fail for want of heap. A value is held raw
 * and written out as JSON only when the values tree is parsed again, so a set nothing reads formats
 * nothing; an unchanged number is one compare. */
#define LUMILANG_GLOBAL_MAX 16   /* 40 B of DRAM a slot; 16 is s_g_want's ceiling. @req UI-125 */
#define LUMILANG_GLOBAL_STR 16   /* a schema string default's 15 bytes and its NUL */
enum { G_UNSET, G_NUM, G_STR };
typedef struct {
    char    key[LUMIEXPR_NAME_LEN];
    union { double num; char str[LUMILANG_GLOBAL_STR]; } v;
    uint8_t kind;
} global_t;
static global_t s_global[LUMILANG_GLOBAL_MAX];
static uint8_t  s_n_global;
static uint16_t s_g_want;            /* bit i: the screen's document declares s_global[i] */
static bool     s_g_stale, s_g_moved; /* the values tree is behind; a wanted value moved since the last apply */
static luminode_doc_t *s_g_doc;
static void   (*s_g_want_cb)(void);
static uint64_t s_g_noted;            /* the document whose missing keys were last logged */
static int      s_g_patches;          /* lumilang_values_debug() */

_Static_assert(LUMILANG_GLOBAL_MAX <= 16, "s_g_want is one bit per slot");

/* @cost O(slots) per call; slots <= LUMILANG_GLOBAL_MAX */
static global_t *global_slot(const char *key, unsigned len)
{
    for (global_t *g = s_global; g < s_global + s_n_global; g++)
        if (!strncmp(g->key, key, len) && !g->key[len]) return g;
    return NULL;
}

/* The member of a document's `globals` (`decl`) naming `name`: a declared global, read from the host. */
/* @cost O(keys) per call; bounded: the keys of a `globals` object */
static lumiv_t global_decl(lumiv_t decl, const char *name, unsigned len)
{
    return lumiv_ok(decl) ? lumiv_get_name(decl, name, len) : lumiv_none();
}

/* @cost O(slots x keys) per screen build; slots <= LUMILANG_GLOBAL_MAX, keys as global_decl */
static uint16_t global_want_of(lumiv_t decl)
{
    uint16_t m = 0;
    for (uint8_t i = 0; i < s_n_global; i++)
        if (lumiv_ok(global_decl(decl, s_global[i].key, (unsigned) strlen(s_global[i].key)))) m |= (uint16_t) (1u << i);
    return m;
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
    if (!s_g_stale) return;
    char buf[LUMILANG_GLOBAL_MAX * (LUMIEXPR_NAME_LEN + 2 * LUMILANG_GLOBAL_STR + 8) + 2];
    size_t at = 0;
    buf[at++] = '{';
    for (uint8_t i = 0; i < s_n_global; i++) {
        const global_t *g = &s_global[i];
        if (g->kind == G_UNSET) continue;
        at += (size_t) global_member(buf + at, sizeof buf - at, g, at == 1);
    }
    buf[at++] = '}';
    luminode_free(s_g_doc);
    s_g_doc = at > 2 ? luminode_parse(buf, at, NULL) : NULL;
    s_g_stale = false;
}

/* A name a document declares in `globals`: the host's value, else the declared default. */
/* @cost O(keys) per call; as global_decl */
static bool global_of(lumiv_t decl, const char *name, unsigned len, lumiv_t *out)
{
    lumiv_t d = global_decl(decl, name, len);
    if (!lumiv_ok(d)) return false;
    lumiv_t v = s_g_doc ? lumiv_get_name(lumiv_of(s_g_doc, luminode_root(s_g_doc)), name, len) : lumiv_none();
    *out = lumiv_ok(v) ? v : d;
    return true;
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
    uint16_t want = global_want_of(decl);
    if (want != s_g_want) {
        s_g_want = want;
        if (s_g_want_cb) s_g_want_cb();
    }
    s_g_moved = false;
    global_refresh();   /* what the host fed on hearing it */
    if (fp == s_g_noted || !lumiv_is_obj(decl)) return;
    s_g_noted = fp;
    LUMIV_FOREACH(m, decl) {
        unsigned len = 0;
        const char *k = luminode_key_span(m.d, m.h, &len);
        if (k && !global_slot(k, len))
            LUMILOG(W, 104, "global '%.*s' is declared and this panel does not provide it: the document's default shows",
                 (int) len, k);
    }
}

/* The key's slot, made on first use; NULL (logged) when it does not fit. */
/* @cost O(slots + keys) per call; as global_slot, global_decl */
static global_t *global_take(const char *key)
{
    size_t len = key ? strlen(key) : 0;
    global_t *g = len ? global_slot(key, (unsigned) len) : NULL;
    if (g) return g;
    if (!len || len >= LUMIEXPR_NAME_LEN || strpbrk(key, "\"\\") || s_n_global >= LUMILANG_GLOBAL_MAX) {   /* a quote would break the values tree */
        LUMILOG(W, 105, "global '%s' refused: more than %d keys, a key over %d bytes or with a quote",
             key ? key : "", LUMILANG_GLOBAL_MAX, LUMIEXPR_NAME_LEN - 1);
        return NULL;
    }
    g = &s_global[s_n_global];
    memcpy(g->key, key, len + 1);
    g->kind = G_UNSET;
    if (global_is(owned_globals(), key, (unsigned) len)) s_g_want |= (uint16_t) (1u << s_n_global);
    s_n_global++;
    return g;
}

/* `key` holds `kind` (`num` or `str`) from now: the tree is behind, and a wanted one is due a patch. */
/* @cost O(slots) per call; as global_take */
static bool global_store(const char *key, uint8_t kind, double num, const char *str)
{
    global_t *g = global_take(key);
    if (!g) return false;
    if (kind == G_STR && strlen(str) >= LUMILANG_GLOBAL_STR) {
        LUMILOG(W, 106, "global '%s' refused a string over %d bytes", key, LUMILANG_GLOBAL_STR - 1);
        return false;
    }
    if (g->kind == kind && (kind == G_UNSET || (kind == G_NUM ? g->v.num == num : !strcmp(g->v.str, str))))
        return true;
    g->kind = kind;
    if (kind == G_NUM) g->v.num = num;
    if (kind == G_STR) strcpy(g->v.str, str);
    s_g_stale = true;
    if (s_g_want & (1u << (g - s_global))) s_g_moved = true;
    return true;
}

/* @cost O(slots) per call; as global_store */
bool lumilang_value_set_number(const char *key, double v) { return global_store(key, G_NUM, v, NULL); }
/* @cost O(slots) per call; as global_store */
bool lumilang_value_set_string(const char *key, const char *s) { return s ? global_store(key, G_STR, 0, s) : false; }
/* @cost O(slots) per call; as global_store */
bool lumilang_value_clear(const char *key) { return global_store(key, G_UNSET, 0, NULL); }

/* @cost O(LUMILANG_GLOBAL_MAX) per call; bounded: 16 slots */
bool lumilang_value_get(const char *key, double *number, const char **text)
{
    const global_t *g = key ? global_slot(key, (unsigned) strlen(key)) : NULL;
    if (!g || g->kind == G_UNSET) return false;
    if (number) *number = g->kind == G_NUM ? g->v.num : 0;
    if (text) *text = g->kind == G_STR ? g->v.str : NULL;
    return true;
}

/* @cost O(slots) per call; as global_slot */
bool lumilang_value_wanted(const char *key)
{
    global_t *g = key ? global_slot(key, (unsigned) strlen(key)) : NULL;
    return g && (s_g_want & (1u << (g - s_global)));
}

void lumilang_values_on_want(void (*cb)(void)) { s_g_want_cb = cb; }

/* @cost O(fp x names + groups x shapes x ptx x instr) per host feed; as fast_patch */
int lumilang_values_apply(void)
{
    if (!s_g_moved) return 0;
    s_g_moved = false;
    global_refresh();
    if (!s_doc_owned || !s_tracked_scr || s_tracked_scr != lv_screen_active()) return 0;
    int moved = 0;
    if (s_lumip_describes_screen && fast_patch(s_state_owned, &moved, true)) {
        s_g_patches++;
        if (moved) lv_obj_update_layout(s_tracked_scr);
        fresh_flush();
        trig_restate(screen_ctx(0));
        return 1;
    }
    lv_async_call(local_rebuild, NULL);   /* the retained document built again, not under the host's timer */
    return 2;
}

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
        char key[2 * LUMIEXPR_NAME_LEN], str[2 * LUMILANG_GLOBAL_STR];   /* room to be refused by name */
        snprintf(key, sizeof key, "%.*s", (int) kl, k ? k : "");
        snprintf(str, sizeof str, "%.*s", (int) sl, sp ? sp : "");
        n += lumiv_is_num(m) ? lumilang_value_set_number(key, lumiv_dbl(m))
           : lumiv_is_bool(m) ? lumilang_value_set_number(key, lumiv_is_true(m))
           : sp ? lumilang_value_set_string(key, str) : lumilang_value_clear(key);
    }
    luminode_free(d);
    return n;
}

int lumilang_values_debug(int *n_keys)
{
    *n_keys = s_n_global;
    return s_g_patches;
}
