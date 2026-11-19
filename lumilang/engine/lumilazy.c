/* lumilazy - a split bundle's document built a screen at a time; lumilazy.h says what and why. @req FMT-15 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lumilang_doc.h"
#include "lumilang_port.h"
#include "lumilazy.h"
#include "luminode.h"

#define TAG "lumilazy"
#define LAZY_SCREENS 32   /* lumilangpack's split.MAX_SCREENS */
#define LAZY_USES 16      /* shared components one screen needs */
#define LAZY_ID 24

typedef struct {
    char id[LAZY_ID];
    int piece, own;             /* doc/screen/<id> and doc/screen/<id>.components (-1: none) */
    int uses[LAZY_USES], n_uses;
    uint32_t insert, bytes;     /* where in the head, and the decoded bytes this screen adds */
    uint32_t used;              /* the clock when a build last reached it */
    bool resident, failed, need;
} screen_t;

static struct {
    const lumibundle_t *b;
    lumilazy_config_t config;
    char *head;                 /* the head's text, decoded once */
    uint32_t head_len, components_insert, clock;
    bool components_empty, pending, loading;
    int n;
    screen_t s[LAZY_SCREENS];
    lumilazy_stats_t stats;
} s_lazy;

static int entry_named(const char *name)
{
    return s_lazy.b ? lumibundle_find(s_lazy.b, name, strlen(name)) : -1;
}

/* Entry `i` decoded into fresh memory, NUL-terminated; NULL when it cannot be (counted by the caller). */
static char *decoded(int i, uint32_t *len)
{
    lumibundle_entry_t e;
    if (i < 0 || !lumibundle_entry(s_lazy.b, i, &e)) return NULL;
    char *out = lumilang_port_realloc(NULL, (size_t) e.raw_len + 1, LUMILANG_MEM_DOCUMENT);
    size_t got = 0;
    if (!out || lumibundle_read(s_lazy.b, i, out, e.raw_len, &got) != LUMIBUNDLE_OK) {
        free(out);
        return NULL;
    }
    out[got] = 0;
    *len = (uint32_t) got;
    return out;
}

static uint32_t raw_len(int i)
{
    lumibundle_entry_t e;
    return i >= 0 && lumibundle_entry(s_lazy.b, i, &e) ? e.raw_len : 0;
}

/* doc/index's members by name: none of its keys is the schema's. */
static uint16_t member(const luminode_doc_t *d, uint16_t obj, const char *name)
{
    size_t want = strlen(name);
    for (uint16_t k = obj && luminode_type(d, obj) == LUMIN_OBJECT ? luminode_first(d, obj) : 0; k; k = luminode_next(d, k)) {
        unsigned len = 0;
        const char *key = luminode_key_span(d, k, &len);
        if (key && len == want && !memcmp(key, name, want)) return k;
    }
    return 0;
}

static int32_t int_named(const luminode_doc_t *d, uint16_t obj, const char *name)
{
    uint16_t h = member(d, obj, name);
    return h && luminode_type(d, h) == LUMIN_INT ? luminode_int(d, h) : -1;
}

/* One screen of doc/index: {"screen", "match", "insert", "uses": [names]}. */
static bool index_screen(const luminode_doc_t *d, uint16_t obj, screen_t *s)
{
    unsigned len = 0;
    uint16_t h = member(d, obj, "screen");
    const char *id = h && luminode_type(d, h) == LUMIN_STRING ? luminode_span(d, h, &len) : NULL;
    int32_t insert = int_named(d, obj, "insert");
    if (!id || !len || len >= LAZY_ID || insert < 0 || (uint32_t) insert > s_lazy.head_len) return false;
    memset(s, 0, sizeof *s);
    memcpy(s->id, id, len);
    char name[LAZY_ID + 24];
    snprintf(name, sizeof name, "doc/screen/%s", s->id);
    s->piece = entry_named(name);
    snprintf(name, sizeof name, "doc/screen/%s.components", s->id);
    s->own = entry_named(name);
    s->insert = (uint32_t) insert;
    s->bytes = raw_len(s->piece) + raw_len(s->own) + 1;
    uint16_t uses = member(d, obj, "uses");
    for (uint16_t k = uses ? luminode_first(d, uses) : 0; k; k = luminode_next(d, k)) {
        const char *u = luminode_type(d, k) == LUMIN_STRING ? luminode_span(d, k, &len) : NULL;
        if (!u || s->n_uses == LAZY_USES) return false;
        snprintf(name, sizeof name, "doc/component/%.*s", (int) len, u);
        if ((s->uses[s->n_uses++] = entry_named(name)) < 0) return false;
    }
    return s->piece >= 0;
}

/* doc/index's own members; its `screens` array, or 0 when one is missing or out of the head. */
static uint16_t index_root(const luminode_doc_t *d)
{
    uint16_t root = luminode_root(d);
    int32_t at = int_named(d, root, "components_insert");
    uint16_t empty = member(d, root, "components_empty");
    if (at < 0 || (uint32_t) at > s_lazy.head_len || !empty) return 0;
    s_lazy.components_insert = (uint32_t) at;
    s_lazy.components_empty = luminode_type(d, empty) == LUMIN_TRUE;
    return member(d, root, "screens");
}

static bool read_index(void)
{
    uint32_t len = 0;
    char *text = decoded(entry_named("doc/index"), &len);
    luminode_err_t err;
    luminode_doc_t *d = text ? luminode_parse(text, len, &err) : NULL;
    free(text);
    uint16_t screens = d ? index_root(d) : 0;
    bool ok = screens != 0;
    s_lazy.n = 0;
    for (uint16_t k = ok ? luminode_first(d, screens) : 0; k && ok; k = luminode_next(d, k)) {
        screen_t *s = &s_lazy.s[s_lazy.n];
        ok = s_lazy.n < LAZY_SCREENS && index_screen(d, k, s) && (!s_lazy.n || s->insert > s[-1].insert);   /* head order */
        s_lazy.n++;
    }
    luminode_free(d);
    return ok && s_lazy.n > 0;
}

/* Decoded entry `i` written at `*at`; false (and the screen it belongs to counted) when it cannot be. */
static bool put(char *buf, size_t cap, size_t *at, int i)
{
    size_t got = 0;
    if (i < 0 || lumibundle_read(s_lazy.b, i, buf + *at, cap - *at, &got) != LUMIBUNDLE_OK) return false;
    *at += got;
    return true;
}

static void fail(screen_t *s, const char *why)
{
    s->failed = true;
    s->resident = s->need = false;
    s_lazy.stats.failed++;
    LUMILANG_LOG(W, TAG, "screen '%s' left out: %s; it shows its node with no children", s->id, why);
}

static size_t join_cap(void)
{
    size_t cap = s_lazy.head_len + 2;   /* a NUL, and a comma before the first component */
    for (int k = 0; k < s_lazy.n; k++) {
        if (!s_lazy.s[k].resident) continue;
        cap += s_lazy.s[k].bytes;
        for (int u = 0; u < s_lazy.s[k].n_uses; u++) cap += raw_len(s_lazy.s[k].uses[u]) + 1;
    }
    return cap;
}

/* One `"name":{...}` member or a run of them, a comma first unless it is the object's first. */
static bool put_member(char *buf, size_t cap, size_t *at, int i, bool *first)
{
    if (!*first) buf[(*at)++] = ',';
    *first = false;
    return put(buf, cap, at, i);
}

/* The components block: each resident screen's own, and every shared one they use, once. */
static bool put_components(char *buf, size_t cap, size_t *at)
{
    bool seen[LUMIBUNDLE_MAX_ENTRIES] = { 0 };
    bool first = s_lazy.components_empty;
    for (int k = 0; k < s_lazy.n; k++) {
        const screen_t *s = &s_lazy.s[k];
        if (!s->resident) continue;
        if (s->own >= 0 && !put_member(buf, cap, at, s->own, &first)) return false;
        for (int u = 0; u < s->n_uses; u++) {
            if (seen[s->uses[u]]) continue;
            seen[s->uses[u]] = true;
            if (!put_member(buf, cap, at, s->uses[u], &first)) return false;
        }
    }
    return true;
}

static void put_head(char *buf, size_t *at, uint32_t *from, uint32_t to)
{
    memcpy(buf + *at, s_lazy.head + *from, to - *from);
    *at += to - *from;
    *from = to;
}

/* The head with every resident screen's piece put back and the components they use, in head order. */
static char *join(uint32_t *out_len)
{
    size_t cap = join_cap(), at = 0;
    char *buf = lumilang_port_realloc(NULL, cap, LUMILANG_MEM_DOCUMENT);
    uint32_t from = 0;
    bool comps = false, ok = buf != NULL;
    for (int k = 0; k <= s_lazy.n && ok; k++) {
        uint32_t next = k < s_lazy.n ? s_lazy.s[k].insert : s_lazy.head_len;
        if (!comps && s_lazy.components_insert <= next) {   /* the components block, where it falls */
            put_head(buf, &at, &from, s_lazy.components_insert);
            ok = put_components(buf, cap, &at);
            comps = true;
        }
        put_head(buf, &at, &from, next);
        if (ok && k < s_lazy.n && s_lazy.s[k].resident) ok = put(buf, cap, &at, s_lazy.s[k].piece);
    }
    if (!ok) {
        free(buf);
        return NULL;
    }
    buf[at] = 0;
    *out_len = (uint32_t) at;
    return buf;
}

/* Screens over the budget dropped, the least recently reached first; the ones a build needs are never dropped. */
static void evict(void)
{
    if (!s_lazy.config.budget) return;
    for (;;) {
        uint32_t held = 0;
        screen_t *old = NULL;
        for (int k = 0; k < s_lazy.n; k++) {
            screen_t *s = &s_lazy.s[k];
            if (!s->resident) continue;
            held += s->bytes;
            if (!s->need && (!old || s->used < old->used)) old = s;
        }
        if (held <= s_lazy.config.budget || !old) return;
        old->resident = false;
        s_lazy.stats.evicted++;
    }
}

/* The first screen joined since the last adopt, which is the one to blame for a join that breaks. */
static screen_t *added(void)
{
    for (int k = 0; k < s_lazy.n; k++)
        if (s_lazy.s[k].need && s_lazy.s[k].resident) return &s_lazy.s[k];
    return NULL;
}

/* The resident screens joined and parsed; a screen whose piece breaks the join is left out and the join tried again. */
static luminode_doc_t *parsed_join(uint32_t *len, lumilang_err_t *why)
{
    for (;;) {
        char *text = join(len);
        luminode_err_t err = LUMINODE_E_NOMEM;
        bool joined = text != NULL;
        luminode_doc_t *d = joined ? luminode_parse_document_at(text, *len, &err, NULL) : NULL;   /* @req FMT-29 */
        free(text);
        screen_t *blame = d ? NULL : added();
        if (d || !blame) {
            *why = d ? LUMILANG_OK : err == LUMINODE_E_NOMEM ? LUMILANG_ERR_NO_MEM : LUMILANG_ERR_INVALID_ARG;
            return d;
        }
        fail(blame, joined ? luminode_strerror(err) : "a piece could not be read");
    }
}

/* `d` in place of the document up: its server state given back as a copy, the adopted one being freed. */
static lumilang_err_t adopt_grown(luminode_doc_t *d, uint32_t len, lumilang_report_t *report)
{
    const luminode_doc_t *up = lumilang_state_up();
    luminode_err_t err;
    luminode_doc_t *st = up ? luminode_merge(up, NULL, true, &err) : NULL;
    if (up && !st) {
        luminode_free(d);
        return LUMILANG_ERR_NO_MEM;
    }
    lumilang_state_give(st);
    return lumilang_load_grown(d, len, st ? lumilang_state_tree : NULL, report);
}

/* The document joined from what is resident, adopted: the first time as a load, after that grown in place. */
static lumilang_err_t adopt(const char *state_json, bool first, lumilang_report_t *report)
{
    uint32_t len = 0;
    lumilang_err_t why;
    luminode_doc_t *d = parsed_join(&len, &why);
    if (!d) return why;
    s_lazy.stats.text_bytes = len;
    s_lazy.stats.joins++;
    s_lazy.stats.resident = 0;
    for (int k = 0; k < s_lazy.n; k++) s_lazy.stats.resident += s_lazy.s[k].resident;
    uint64_t fp;
    memcpy(&fp, lumibundle_digest(s_lazy.b), sizeof fp);   /* one identity for every join of this bundle */
    return first ? lumilang_load_parsed(d, fp, len, state_json, report) : adopt_grown(d, len, report);
}

/* Every screen a build reached and the document lacks, read and joined; the rest of the budget kept warm. LUMILANG_OK
 * too when nothing was needed. */
static lumilang_err_t grow_into(lumilang_report_t *report)
{
    s_lazy.pending = false;
    if (!s_lazy.b) return LUMILANG_ERR_INVALID_STATE;
    uint64_t fp;
    memcpy(&fp, lumibundle_digest(s_lazy.b), sizeof fp);
    if (lumilang_doc_id() != fp) {   /* another document is up: this bundle's is gone */
        lumilazy_close();
        return LUMILANG_ERR_INVALID_STATE;
    }
    bool added[LAZY_SCREENS] = { false }, any = false;
    for (int k = 0; k < s_lazy.n; k++) {
        screen_t *s = &s_lazy.s[k];
        if (s->need && !s->resident && !s->failed) {
            s->resident = added[k] = any = true;
            s_lazy.stats.pieces++;
        }
    }
    lumilang_err_t err = LUMILANG_OK;
    if (any) {
        evict();
        err = adopt(NULL, false, report);
    }
    for (int k = 0; k < s_lazy.n; k++) {
        if (err != LUMILANG_OK && added[k] && s_lazy.s[k].resident) fail(&s_lazy.s[k], "the grown document was refused");
        s_lazy.s[k].need = false;
    }
    return err;
}

static void grow(void)
{
    lumilang_report_t report;
    (void) grow_into(&report);
}

/* A build reached screen `id`: true when its piece is wanted after the build (lumilazy_load() joins the first ones itself). */
static bool reached(const char *id, unsigned len)
{
    for (int k = 0; k < s_lazy.n; k++) {
        screen_t *s = &s_lazy.s[k];
        if (strlen(s->id) != len || memcmp(s->id, id, len)) continue;
        s->used = ++s_lazy.clock;
        s->need = true;
        if (s->resident || s->failed) return false;
        s_lazy.pending = true;
        return !s_lazy.loading;
    }
    return false;
}

lumilang_err_t lumilazy_load(const lumibundle_t *b, const char *state_json, const lumilazy_config_t *config,
                       lumilang_report_t *report)
{
    lumilazy_close();
    if (!b || !report) return LUMILANG_ERR_INVALID_ARG;
#if defined(LUMILANG_LAZY) && !LUMILANG_LAZY
    if (config && config->lazy) {   /* no reach hook in this build: a screen would never be joined, and draw empty */
        LUMILANG_LOG(E, TAG, "lazy loading needs LUMILANG_LAZY=1; this build compiled the reach hook out");
        return LUMILANG_ERR_NOT_SUPPORTED;
    }
#endif
    s_lazy.b = b;
    s_lazy.config = config ? *config : (lumilazy_config_t) { 0 };
    if (!(s_lazy.head = decoded(entry_named("doc/head"), &s_lazy.head_len)) || !read_index()) {
        LUMILANG_LOG(E, TAG, "not a split document: no readable doc/head and doc/index");
        lumilazy_close();
        return LUMILANG_ERR_NOT_SUPPORTED;
    }
    for (int k = 0; k < s_lazy.n; k++) s_lazy.s[k].resident = !s_lazy.config.lazy;
    s_lazy.stats.pieces = s_lazy.config.lazy ? 0 : (uint32_t) s_lazy.n;
    lumilang_reach_hook(reached, grow);
    s_lazy.loading = true;   /* the first build's screens are joined here, before anything is drawn */
    lumilang_err_t err = adopt(state_json, true, report);
    s_lazy.loading = false;
    if (err == LUMILANG_OK && s_lazy.pending) {
        s_lazy.pending = false;
        err = grow_into(report);
    }
    return err;
}

void lumilazy_stats(lumilazy_stats_t *out)
{
    *out = s_lazy.b ? s_lazy.stats : (lumilazy_stats_t) { 0 };
}

void lumilazy_close(void)
{
    lumilang_reach_hook(NULL, NULL);
    free(s_lazy.head);
    memset(&s_lazy, 0, sizeof s_lazy);
}
