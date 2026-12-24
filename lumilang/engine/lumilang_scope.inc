#pragma once
/* lumilang.c part: component scopes (SPEC 6, Components). A scope per instance
 * and per unrolled copy of a repeat of instances, found in the document as
 * sent; a read site resolves a name through its scope. Index 0 is the
 * document. @req UI-58 @req UI-77 */
#ifndef LUMILANG_AMALGAMATION
#error "lumilang_scope.inc is #included by lumilang.c, not compiled on its own"
#endif

/* A name memo slot's `st` once its param, a value string reading no state and no clock, gave its number: the same every
 * read, so it is kept in the slot (`ep`, which only a state key's memo uses) and a dial's ticks read its joint, length and
 * step once each, not once a tick. The other codes are lumis_expr_param()'s. @req UI-58 */
#define MEMO_NUMBER 4

static void parameter_memo_keep(lumis_pm_t *memo, bool keep, float number)
{
    if (!memo || !keep) return;
    memcpy(&memo->ep, &number, sizeof number);
    memo->st = MEMO_NUMBER;
}

static float parameter_memo_number(const lumis_pm_t *memo)
{
    float number;
    memcpy(&number, &memo->ep, sizeof number);
    return number;
}

/* The name memos gone: what is read again makes its own. UI-84 */
/* @cost O(memos) per call */
static void lumis_memos_drop(lumilang_scopes_t *scopes)
{
    lumis_memos_t *memo = scopes ? scopes->memo : NULL;
    if (!memo) return;
    for (uint16_t entry_index = 0; entry_index < memo->n; entry_index++)
        value_key_drop(memo->chunk[entry_index / LUMIS_MEMO_CHUNK][entry_index % LUMIS_MEMO_CHUNK].id);
    for (uint16_t chunk_index = 0; chunk_index < memo->n_chunk; chunk_index++) free(memo->chunk[chunk_index]);
    free(memo->chunk);
    free(memo->idx);
    free(memo);
    scopes->memo = NULL;
}

/* lumis_member()'s finds and lumis_param_in()'s answers for one table (`t`), one block kept while a build or frames read its
 * params: a repeat's instances read their nodes' params again each, and an animation's frames read them again each.
 * Made on first use (`read`: asked for since the last refresh), dropped at a build's end and at a refresh's end unless
 * an animation runs on and that refresh read it (lumis_frame_refreshed()), so nothing of it stays at rest. */
typedef struct { const lumilang_scopes_t *t; uint16_t frees; bool read; lumis_find_t find[LUMIS_FINDS]; lumis_ref_t ref[LUMIS_REFS]; } lumis_frame_t;
static lumis_frame_t *s_frame;

/* A param was read (a `{"param": ...}` reference, or a name an expression reads that a definition declares) since
 * the records' build last cleared it: what tree_node_t's TREE_READS_PARAM is made from. @req UI-58 */
static bool s_param_read;

static void lumis_frame_drop(void)
{
    free(s_frame);
    s_frame = NULL;
}

/* A refresh's end: the block kept for the next frame while one comes (`more`: an animation runs) and this one read it,
 * else dropped. */
static void lumis_frame_refreshed(bool more)
{
    if (s_frame && more && s_frame->read) s_frame->read = false;
    else lumis_frame_drop();
}

/* The block for table `t`, cleared when it held another table's or a key it may name by pointer went; NULL without
 * memory: the caller reads as if it missed. */
static lumis_frame_t *lumis_frame_of(const lumilang_scopes_t *t)
{
    if (s_frame && s_frame->t == t && s_frame->frees == s_value_key_frees) {
        s_frame->read = true;
        return s_frame;
    }
    if (!s_frame && !(s_frame = lumilang_malloc(sizeof *s_frame))) return NULL;
    memset(s_frame, 0, sizeof *s_frame);   /* another table's entries name its nodes, a freed key's pointer another key */
    s_frame->t = t;
    s_frame->frees = s_value_key_frees;
    s_frame->read = true;
    return s_frame;
}

/* A compile freed: its program is its block's tail (lumis_expr_take()), so only its key references go with the block. */
/* @cost O(keys) per compile; keys <= VALUE_KEYS (8) */
static void lumis_expr_free(lumis_expr_t *entry)
{
    value_keys_drop(&entry->e);
    free(entry);
}

/* @cost O(compiles + memos) per document; compiles = a table's compiled texts (turntable_house 124, 256 in the largest pattern), memos = the name memo's entries; bounded: each compile and memo freed once */
static void lumis_free(lumilang_scopes_t **t)
{
    for (uint16_t at = 0; *t && at < (*t)->n_u; at++) lumis_expr_free((*t)->u[at]);
    if (*t) free((*t)->u);
    lumis_memos_drop(*t);
    free(*t);
    *t = NULL;
    lumis_frame_drop();   /* finds and answers name a table's nodes */
}

/* The text a value's program is compiled from, before any scope: the value itself when it is a value program, else an
 * `{"expr": ...}`'s member. */
static lumiv_t lumis_expr_src(lumiv_t value)
{
    int type = lumiv_type(value);
    if (type == LUMIN_PROGRAM) return value;
    return type == LUMIN_OBJECT ? lumiv_in(value, luminode_get(value.d, value.h, LUMIK_EXPR)) : lumiv_none();
}

/* Whether lumis_expr_src()'s `source` is a text a program compiles from: an `expr` string or a value program. */
static bool lumis_expr_source_is_text(lumiv_t source)
{
    int type = lumiv_type(source);
    return type == LUMIN_STRING || type == LUMIN_PROGRAM;
}

/* Whether `value` has a program text: a value program, or an `expr` string. */
static bool lumis_expr_has(lumiv_t value) { return lumis_expr_source_is_text(lumis_expr_src(value)); }

/* The text of lumis_expr_src(`value`), NOT NUL-terminated for an `expr` string; NULL with `*length` 0 when it has none. */
static const char *lumis_expr_text(lumiv_t value, unsigned *length)
{
    lumiv_t source = lumis_expr_src(value);
    const char *program = lumiv_ok(source) ? luminode_program(source.d, source.h) : NULL;
    if (!program) return lumiv_span(source, length);
    *length = (unsigned) strlen(program);
    return program;
}

#if LUMILANG_TEST_COUNTERS
static uint32_t s_expr_probes;   /* test-only: compiles a lookup compared, lumilang_expr_debug_probes() */
#endif

/* The key a compile of `source` (an `expr` text or a value program, both pooled) is found by: its text's pool offset, as
 * luminode interns equal strings; a kept `expr` and a line's units apart. */
static uint32_t lumis_expr_key(lumiv_t source, bool line)
{
    uint32_t form = (line ? LUMIS_FORM_LINE : 0u) | (lumiv_is_program(source) ? 0u : LUMIS_FORM_BARE);
    return luminode_at(source.d, source.h)->pl | form << 16;
}

static uint32_t lumis_entry_key(const lumis_expr_t *entry) { return entry->text | (uint32_t) entry->form << 16; }

/* Where `key` is, or would go, among the table's compiles. */
/* @cost O(log compiles) per call; compiles = a table's compiled texts; bounded: binary search */
LUMILANG_HOT static uint16_t lumis_expr_at(const lumilang_scopes_t *table, uint32_t key)
{
    uint16_t low = 0, high = table->n_u;
    while (low < high) {
        uint16_t middle = (uint16_t) ((low + high) / 2u);
        LUMILANG_COUNT(s_expr_probes++);
        if (lumis_entry_key(table->u[middle]) < key) low = (uint16_t) (middle + 1u);
        else high = middle;
    }
    return low;
}

/* Room for one more of `size` bytes in `*arr`, which holds `n` rounded up to `step`: no capacity is kept. False when
 * memory is short. */
static bool lumis_grow(void **arr, uint16_t n, size_t size, uint16_t step)
{
    if (n % step) return true;
    if (n > UINT16_MAX - step) return false;
    void *t = lumilang_realloc(*arr, (size_t) (n + step) * size);
    if (!t) return false;
    *arr = t;
    return true;
}

/* The compile of `value`'s `expr` (`line`: with a line's units) the table holds, else NULL; `*at` and `*key` where it
 * goes. */
/* @cost O(log compiles) per call; binary search */
LUMILANG_HOT static lumis_expr_t *lumis_expr_lookup(const lumilang_scopes_t *table, lumiv_t source, bool line, uint16_t *at, uint32_t *key)
{
    *key = lumis_expr_key(source, line);
    *at = lumis_expr_at(table, *key);
    return *at < table->n_u && lumis_entry_key(table->u[*at]) == *key ? table->u[*at] : NULL;
}

/* `value`'s `expr`, compiled once for every node, instance and line point of the document that reads its text (`line`:
 * with a line's units); NULL with no table, no text or no memory. `keep`: read again after the build, so lumis_trim()
 * leaves it. A failed compile is kept as such: its text is not compiled again. @req UI-58 @req UI-44 */
/* @cost O(log compiles + compiles) per call; the memmove of a new compile's slot; bounded: compiles <= UINT16_MAX */
static lumis_expr_t *lumis_expr_take(const lumilang_scopes_t *shared, lumiv_t value, bool line, bool keep)
{
    lumiv_t source = lumis_expr_src(value);
    if (!shared || !lumis_expr_source_is_text(source)) return NULL;
    lumilang_scopes_t *table = (lumilang_scopes_t *) shared;   /* its compiles come and go, its scopes stay */
    uint16_t at;
    uint32_t key;
    lumis_expr_t *entry = lumis_expr_lookup(table, source, line, &at, &key);
    if (!entry) {
        unsigned length = 0;
        const char *text = lumis_expr_text(value, &length);
        if (!lumis_grow((void **) &table->u, table->n_u, sizeof *table->u, 4)
            || !(entry = lumilang_malloc(offsetof(lumis_expr_t, e.program) + VALUE_PROGRAM_MAX + 1u))) return NULL;   /* the program its tail */
        entry->text = (uint16_t) key, entry->form = (uint8_t) (key >> 16), entry->keep = false;
        value_compile_in(text, length, &entry->e, line, entry->form & LUMIS_FORM_BARE);
        lumis_expr_t *own = lumilang_trim(entry, LV_MAX(sizeof *entry, offsetof(lumis_expr_t, e.program) + entry->e.size));   /* cut to the program */
        if (own) entry = own;
        memmove(&table->u[at + 1u], &table->u[at], (size_t) (table->n_u - at) * sizeof *table->u);
        table->u[at] = entry;
        table->n_u++;
    }
    entry->keep |= keep;
    return entry;
}

/* The compiled `expr` of `value` if the table holds one, else NULL. */
/* @cost O(log compiles) per call; binary search */
static const value_code_t *lumis_expr_find(const lumilang_scopes_t *table, lumiv_t value)
{
    lumiv_t source = lumis_expr_src(value);
    uint16_t at;
    uint32_t key;
    const lumis_expr_t *entry = table && lumis_expr_source_is_text(source) ? lumis_expr_lookup(table, source, false, &at, &key) : NULL;
    return entry ? &entry->e : NULL;
}

/* lumis_expr_take() of a compile read after the build: a shapes group's, every update. */
/* @cost O(log compiles + compiles) per call; as lumis_expr_take */
static const value_code_t *lumis_expr_compile(const lumilang_scopes_t *table, lumiv_t value)
{
    const lumis_expr_t *entry = lumis_expr_take(table, value, false, true);
    return entry ? &entry->e : NULL;
}

/* A build's end: the compiles nothing reads again (not kept, lumis_expr_take()) freed, and the build's name memos. */
/* @cost O(compiles + memos) per build; bounded: value_free drops a program's keys, <= VALUE_KEYS (8) */
static void lumis_trim(lumilang_scopes_t *table)
{
    if (!table) return;
    lumis_memos_drop(table);
    lumis_frame_drop();
    uint16_t kept = 0;
    for (uint16_t at = 0; at < table->n_u; at++) {
        lumis_expr_t *entry = table->u[at];
        if (entry->keep) {
            table->u[kept++] = entry;
            continue;
        }
        lumis_expr_free(entry);
    }
    table->n_u = kept;
    void *cut = kept ? lumilang_realloc(table->u, (size_t) ((kept + 3u) / 4u * 4u) * sizeof *table->u) : NULL;
    if (cut || !kept) {
        if (!kept) free(table->u);
        table->u = cut;
    }
}

static unsigned lumis_memo_hash(uint16_t s, uint16_t id) { return ((uint32_t) s << 16 | id) * 2654435761u >> 16; }

/* Room for one more entry in the index, grown (and rebuilt) past three quarters full; false when memory is short. */
/* @cost O(memos) per grow; memos <= 32768 (the cap); bounded: rehash, amortised O(1) per add */
static bool lumis_memo_room(lumis_memos_t *m)
{
    if ((unsigned) (m->n + 1) * 4u <= (unsigned) m->cap * 3u) return true;
    unsigned cap = m->cap ? m->cap * 2u : 8u;
    if (cap > 32768u) return false;
    uint16_t *idx = lumilang_calloc(cap, sizeof *idx);
    if (!idx) return false;
    for (uint16_t i = 0; i < m->n; i++) {
        const lumis_memo_t *e = &m->chunk[i / LUMIS_MEMO_CHUNK][i % LUMIS_MEMO_CHUNK];
        unsigned h = lumis_memo_hash(e->s, e->id) & (cap - 1u);
        while (idx[h]) h = (h + 1u) & (cap - 1u);
        idx[h] = (uint16_t) (i + 1u);
    }
    free(m->idx);
    m->idx = idx;
    m->cap = (uint16_t) cap;
    return true;
}

/* Entry `m->n`, its chunk made when it starts one; NULL when memory is short. */
static lumis_memo_t *lumis_memo_new(lumis_memos_t *m)
{
    if (m->n % LUMIS_MEMO_CHUNK == 0) {
        lumis_memo_t **ch = lumilang_realloc(m->chunk, (m->n_chunk + 1u) * sizeof *ch);
        if (!ch) return NULL;
        m->chunk = ch;
        if (!(ch[m->n_chunk] = lumilang_malloc(LUMIS_MEMO_CHUNK * sizeof **ch))) return NULL;
        m->n_chunk++;
    }
    return &m->chunk[m->n / LUMIS_MEMO_CHUNK][m->n % LUMIS_MEMO_CHUNK];
}

/* A new entry for (`s`, `id`), indexed; NULL when memory is short. */
/* @cost O(1) per add; bounded: lumis_memo_room amortised and one probe run */
static lumis_pm_t *lumis_memo_add(lumis_memos_t *m, uint16_t s, uint16_t id)
{
    lumis_memo_t *e = m->n < UINT16_MAX - 1u && lumis_memo_room(m) ? lumis_memo_new(m) : NULL;
    if (!e || !value_key_hold(id)) return NULL;   /* a pool expression's key: its id stays this key's while the memo is */
    *e = (lumis_memo_t) { .s = s, .id = id };
    unsigned h = lumis_memo_hash(s, id) & (m->cap - 1u);
    while (m->idx[h]) h = (h + 1u) & (m->cap - 1u);
    m->idx[h] = (uint16_t) (++m->n);
    return &e->pm;
}

/* The memo slot of name `name` of table expression `x` read in scope `s`, or NULL when `name` is not one of its
 * names or memory is short. @req UI-84 */
/* @cost O(1) per lookup; bounded: xnames <= 8 and one open-addressed probe run */
static lumis_pm_t *lumis_pm_slot(const lumilang_scopes_t *ct, const value_code_t *x, uint16_t s, const char *name)
{
    unsigned k = 0;
    while (k < value_code_names(x) && value_key(x, k, NULL) != name) k++;   /* the key table's pointer, as the lookup got it */
    if (!ct || k == value_code_names(x)) return NULL;
    uint16_t id = value_key_id(x, k);
    lumilang_scopes_t *t = (lumilang_scopes_t *) ct;   /* the memo is the table's one mutable part, with `x` */
    lumis_memos_t *m = t->memo;
    if (!m && !(m = t->memo = lumilang_calloc(1, sizeof *m))) return NULL;
    for (unsigned h = m->cap ? lumis_memo_hash(s, id) & (m->cap - 1u) : 0; m->cap && m->idx[h]; h = (h + 1u) & (m->cap - 1u)) {
        lumis_memo_t *e = &m->chunk[(m->idx[h] - 1u) / LUMIS_MEMO_CHUNK][(m->idx[h] - 1u) % LUMIS_MEMO_CHUNK];
        if (e->s == s && e->id == id) return &e->pm;
    }
    return lumis_memo_add(m, s, id);
}

/* The instance scope a copy was unrolled in, where its params are read; copies never nest. */
static uint16_t lumis_owner(const lumilang_scope_t *s, uint16_t at)
{
    return at && s[at].copy ? s[at].caller : at;
}

/* The key id a member named `name` carries: the format's word spelled exactly, else LUMIK_UNKNOWN (a name the document
 * gives, held as text). */
static int lumis_word_key(const char *name, unsigned length)
{
    int id = lumilang_key_id(name, length);
    const char *word = id > LUMIK_UNKNOWN ? lumilang_key_name(id) : NULL;
    return word && strlen(word) == length && !memcmp(word, name, length) ? id : LUMIK_UNKNOWN;
}

/* Param `name` of the instance owning scope `at`, and the scope it is read in:
 * the instance's own value in the instance's caller, else the definition's
 * default in `at`, where it reads the instance's other params (never `*bare`). `*declared`: the definition declares it. */
/* @cost O(params) per call; params <= 33 (a dial) */
static lumiv_t lumis_member_scan(const luminode_doc_t *doc, const lumilang_scope_t *scopes, uint16_t at,
                           const char *name, unsigned length, uint16_t *in, bool *bare, bool *declared)
{
    uint16_t owner = lumis_owner(scopes, at);
    int id = lumis_word_key(name, length);
    uint16_t own = owner ? luminode_get_named(doc, scopes[owner].node, id, name, length) : 0u;
    uint16_t given = luminode_get_named(doc, scopes[owner].params, id, name, length);
    *declared = given != 0u;
    if (own) { *in = scopes[owner].caller; *bare = scopes[owner].bare; return lumiv_of(doc, own); }
    *in = at;
    *bare = false;   /* a default reads the instance's other params: its readers bound a chain that names itself */
    return lumiv_of(doc, given);   /* a null default reads as the null the written-out copy holds */
}

/* Whether find `find` is name `name` (`length` bytes, by its pointer) of instance `owner`, or with `def` of the
 * definition whose `params` node `owner` is. */
static bool lumis_find_is(const lumis_find_t *find, const char *name, unsigned length, uint16_t owner, bool def)
{
    return find->name == name && find->len == length && find->owner == owner && find->def == def;
}

/* The place of find (`owner`, `name`, `def`), `*hit` when it is there, else the place it takes: one of two picked by the
 * name's length and end letters, so probes follow the document and not the heap; the empty one, else the one asked less
 * lately (`used`). */
LUMIV_INLINE lumis_find_t *lumis_find_place(lumis_frame_t *frame, uint16_t owner, const char *name, unsigned length, bool def,
                                   bool *hit)
{
    uint32_t text = length ? (uint32_t) (uint8_t) name[0] << 8 | (uint8_t) name[length - 1] : 0u;
    uint32_t key = ((uint32_t) owner << 20 ^ length << 16 ^ text ^ (uint32_t) def << 31) * 2654435761u;   /* #1710 */
    unsigned first = key >> (32 - LUMIS_FINDS_BITS), second = key >> (32 - 2 * LUMIS_FINDS_BITS) & (LUMIS_FINDS - 1u);
    lumis_find_t *slot = &frame->find[first], *other = &frame->find[second != first ? second : first ^ 1u], *swap;
    if (!lumis_find_is(slot, name, length, owner, def)) swap = slot, slot = other, other = swap;
    *hit = lumis_find_is(slot, name, length, owner, def);
    if (!*hit && (!other->name || (slot->name && !other->used))) swap = slot, slot = other, other = swap;
    slot->used = 1;
    other->used = 0;
    return slot;
}

/* A missed find filled: with `def` the default the definition declares (0: none), else the instance's own value,
 * looked for by the default's key (a word's id, else LUMIK_UNKNOWN), and the default (`given`) where it gives none. */
/* @cost O(params) per call; params <= 33 (a dial) */
static void lumis_find_fill(lumis_find_t *find, const luminode_doc_t *doc, const lumilang_scope_t *scope, uint16_t owner,
                         const char *name, unsigned length, bool def, uint16_t given)
{
    int key = given ? luminode_key(doc, given) : lumis_word_key(name, length);
    uint16_t h = luminode_get_named(doc, def ? scope->params : scope->node, key, name, length);
    *find = (lumis_find_t) { .name = name, .owner = def ? scope->params : owner, .h = h ? h : given,
                          .len = (uint16_t) length, .own = !def && h, .def = def, .used = 1 };
}

/* lumis_member_scan() through the finds, kept while a build or frames read: whether the definition declares `name` and its
 * default, once per definition and name (by its pointer: a pooled text or a program's key); the instance's own value
 * once per instance, and not looked for when the caller asks only for a declared name (`undeclared` false: a state
 * key an expression reads). @req UI-58 */
/* @cost O(params) per miss, once per definition or instance and name; params <= 33 (a dial); a hit O(1); bounded: two passes, the definition's find then the instance's */
static lumiv_t lumis_member(const luminode_doc_t *doc, const lumilang_scopes_t *table, uint16_t at, const char *name,
                      unsigned length, uint16_t *in, bool *bare, bool *declared, bool undeclared)
{
    lumis_frame_t *frame = lumis_frame_of(table);
    if (!frame) return lumis_member_scan(doc, table->s, at, name, length, in, bare, declared);
    uint16_t owner = lumis_owner(table->s, at), given = 0;
    const lumilang_scope_t *scope = &table->s[owner];
    lumis_find_t *find;
    for (bool def = true;; def = false) {   /* the definition's find, then the instance's */
        bool hit;
        find = lumis_find_place(frame, def ? scope->params : owner, name, length, def, &hit);
        if (!hit) lumis_find_fill(find, doc, scope, owner, name, length, def, given);
        if (!def) break;
        given = find->h;
        if (!given && !undeclared) break;
    }
    bool own = find->own;   /* the own value is read in the caller, never in `at` */
    *declared = given != 0u;
    *in = own ? scope->caller : at;
    *bare = own && scope->bare;
    return lumiv_of(doc, find->h);
}

/* Style `ref` names in scope `s`: its component's own first, then the document's `styles`. @req UI-69 */
/* A `classes` object's names hashed by their bytes, so a lookup costs the same wherever the class stands (#1647), for a
 * name written out and one a value computes alike. A few objects are kept, each for the parse it was built from; one of
 * under 32 classes is walked. @req UI-8 */
#define CLS_IX_N   4
#define CLS_IX_MIN 32
typedef struct { uint32_t serial; uint16_t obj, mask; uint16_t *slot; } cls_ix_t;   /* slot: 1 + the name's unknown[] entry */
static cls_ix_t s_cls_ix[CLS_IX_N];
static uint8_t s_cls_ix_next;

/* A name's bytes (FNV-1a), not an address: the probe count follows the document, not where the heap put it (#1710). */
/* @cost O(len) per call; len = a class name's, under 48 B */
static uint32_t name_hash(const char *name, unsigned length)
{
    uint32_t hash = 2166136261u;
    for (unsigned at = 0; at < length; at++) hash = (hash ^ (uint8_t) name[at]) * 16777619u;
    return hash;
}

/* The first member of the indexed object named `name`, as lumiv_get_name() walks to it: 0 when none. A slot names the
 * member's unknown[] entry, which holds its name's span and its node. */
/* @cost O(len) per call; bounded: one probe run, the index is at most half full */
static uint16_t class_index_find(const cls_ix_t *index, const luminode_doc_t *document, const char *name, unsigned length)
{
    for (uint32_t slot = name_hash(name, length) >> 16 & index->mask; index->slot[slot]; slot = (slot + 1u) & index->mask) {
        LUMILANG_COUNT(s_name_probes++);
        const luminode_unknown_t *entry = &document->unknown[index->slot[slot] - 1u];
        if (entry->len == length && !memcmp(luminode_pool_at(document, entry->off), name, length)) return entry->node;
    }
    return 0;
}

/* The unknown[] entry of member `node` or the first after it (the table is sorted by node). */
/* @cost O(log unknowns) per call; bounded: a binary search, the range halves each pass */
static const luminode_unknown_t *cls_unknown_from(const luminode_doc_t *d, uint16_t node)
{
    unsigned low = 0, high = d->n_unknown;
    while (low < high) {
        unsigned middle = (low + high) / 2u;
        if (d->unknown[middle].node < node) low = middle + 1u;
        else high = middle;
    }
    return d->unknown + low;
}

/* `ix`'s slots filled from `obj`'s members named outside the format, the first of each name. */
/* @cost O(classes) per index; bounded: unknown[] is walked once beside the members, a probe ends in a table at most half full */
static void cls_ix_fill(cls_ix_t *ix, lumiv_t obj)
{
    const luminode_unknown_t *u = cls_unknown_from(obj.d, obj.h), *end = obj.d->unknown + obj.d->n_unknown;   /* walked along */
    for (uint16_t k = luminode_first(obj.d, obj.h); k; k = luminode_next(obj.d, k)) {
        while (u < end && u->node < k) u++;
        if (u == end || u->node != k || luminode_key(obj.d, k) != LUMIK_UNKNOWN) continue;
        const char *name = luminode_pool_at(obj.d, u->off);
        if (class_index_find(ix, obj.d, name, u->len)) continue;   /* a later duplicate: the walk stops at the first */
        uint32_t slot = name_hash(name, u->len) >> 16 & ix->mask;
        while (ix->slot[slot]) slot = (slot + 1u) & ix->mask;
        ix->slot[slot] = (uint16_t) (u - obj.d->unknown + 1);
    }
}

/* `obj`'s index, built on its first lookup; one with no `slot` says the object is small enough to walk. */
/* @cost O(classes) per document; classes = the classes table (voxel 130); bounded: built once, then a 4-slot cache */
static const cls_ix_t *cls_ix_of(lumiv_t obj)
{
    for (int i = 0; i < CLS_IX_N; i++)
        if (s_cls_ix[i].serial == obj.d->serial && s_cls_ix[i].obj == obj.h) return &s_cls_ix[i];
    unsigned n = luminode_type(obj.d, obj.h) == LUMIN_OBJECT ? luminode_len(obj.d, obj.h) : 0, cap = 16;
    while (cap < 2u * n) cap <<= 1;
    cls_ix_t ix = { obj.d->serial, obj.h, (uint16_t) (cap - 1u), NULL };
    if (n >= CLS_IX_MIN && n <= 0x7FFFu && (ix.slot = lumilang_calloc(cap, sizeof(uint16_t)))) cls_ix_fill(&ix, obj);
    cls_ix_t *slot = &s_cls_ix[s_cls_ix_next];
    s_cls_ix_next = (uint8_t) ((s_cls_ix_next + 1u) % CLS_IX_N);
    free(slot->slot);
    *slot = ix;
    return slot;
}

/* `table`'s index; most lookups are into the table the one before used. */
/* @cost O(1) per call; bounded: cls_ix_of builds an index once a document, then finds it in a 4-slot cache */
static const cls_ix_t *class_index_last(lumiv_t table)
{
    static const cls_ix_t *last;
    return last && last->obj == table.h && last->serial == table.d->serial ? last : (last = cls_ix_of(table));
}

/* lumiv_get_name() for a `classes` object, through its index, for a name written out or one a value computed: the index
 * holds every member not named like a format key, so only such a name is walked for when it misses. */
/* @cost O(len) per lookup; bounded: indexed (#1682), a miss walks a small table (< CLS_IX_MIN) or for a format key's name */
static lumiv_t class_get_text(lumiv_t table, const char *name, unsigned length)
{
    if (!lumiv_ok(table) || luminode_type(table.d, table.h) != LUMIN_OBJECT) return lumiv_none();
    const cls_ix_t *index = class_index_last(table);
    uint16_t member = index->slot ? class_index_find(index, table.d, name, length) : 0;
    if (member) return lumiv_in(table, member);
    if (index->slot) {
        if (lumilang_key_id(name, length) == LUMIK_UNKNOWN) return lumiv_none();
        LUMILANG_COUNT(s_name_probes += lumiv_len(table));   /* counted only here: lumiv_len walks the table a second time */
    }
    return lumiv_get_name(table, name, length);
}

/* lumiv_get_ref() for a `classes` object: a vocabulary word (its payload is its id) and an escaped string (its span is its
 * raw text) are walked for as lumiv_get_ref() does, and so is any name in a small table, where that walk is cheaper. */
/* @cost O(len) per lookup; as class_get_text */
static lumiv_t class_get(lumiv_t table, lumiv_t name)
{
    unsigned length = 0;
    const char *text = lumiv_span(name, &length);
    bool plain = lumiv_ok(table) && name.d == table.d && text && (luminode_mt(luminode_at(name.d, name.h)) & LUMINODE_TYPE_MASK) != LUMINODE_STRING_WORD
                 && !(luminode_flags(name.d, name.h) & LUMINODE_F_ESCAPED);
    return plain && class_index_last(table)->slot ? class_get_text(table, text, length) : lumiv_get_ref(table, name);
}

/* The class `ref` names: its component's own first, whose values read in the instance that names it, else the document's. */
/* @cost O(1) per lookup; bounded: class_get is indexed */
static lumiv_t lumis_style_at(const lumilang_scopes_t *t, uint16_t s, lumiv_t styles, lumiv_t ref)
{
    uint16_t owner = s < t->n ? lumis_owner(t->s, s) : 0;
    if (owner && t->s[owner].classes) {
        lumiv_t own = class_get(lumiv_of(ref.d, t->s[owner].classes), ref);
        if (lumiv_ok(own)) return own.s = s, own;
    }
    return class_get(styles, ref);
}

/* The prefix names in scope `s` take, `ch1.eq.`; "" at the document. */
LUMILANG_HOT static const char *lumis_prefix(const lumilang_scopes_t *t, uint16_t s, unsigned *len)
{
    *len = s < t->n ? t->s[s].plen : 0u;
    return *len ? (const char *) t + t->text + t->s[s].pre : "";
}

/* The scope instance node `node` has, built in scope `caller`; 0 when it has none. */
/* @cost O(scopes) per call; scopes = component instances in a document (<= 2047, LUMIS_MAX) */
static __attribute__((noinline)) uint16_t lumis_find(const lumilang_scopes_t *t, uint16_t node, uint16_t caller)
{
    for (uint16_t i = 1; i < t->n; i++)
        if (t->s[i].node == node && t->s[i].caller == caller && !t->s[i].copy) return i;
    return 0;
}

#if LUMILANG_RECORDS
/* `context` reads in `scope` (a node's or a record's, as lumiv_t.s carries it) from here on. */
static void scope_read_in(ctx_t *context, uint16_t scope) { context->fs = LUMIS_INDEX(scope); }

/* An instance's definition root, read in the instance's scope (build_instance(), a record); lumiv_none() for a node that
 * is no instance. */
/* @cost O(scopes) per node; scopes <= 2047 (lumis_find searches linearly) */
static lumiv_t instance_root_of(const ctx_t *context, lumiv_t node)
{
    if (!LUMILANG_COMPONENTS) return lumiv_none();
    uint16_t scope = lumis_find(context->scopes, node.h, LUMIS_INDEX(node.s));
    return scope ? lumiv_at_scope(context->doc, context->scopes->s[scope].def, scope) : lumiv_none();
}

/* Whether `scope` is an instance's, built from a definition, rather than the document's own. */
static bool scope_has_definition(const ctx_t *context, uint16_t scope) { return context->scopes->s[scope].def != 0; }

/* The `set` of an action under `on.<verb>`: an object's; a string action (an emit) sets nothing. */
static lumiv_t action_set(lumiv_t action) { return lumiv_is_obj(action) ? lumiv_get(action, LUMIK_SET) : lumiv_none(); }

/* A node's `id` as written, read in no instance's scope: a layer's (build_layer()), or a shape's in a log line. */
static lumiv_t written_id(lumiv_t node) { return lumiv_get(node, LUMIK_ID); }

#endif
/* Copy `i` of repeat `rep` unrolled in scope `caller`; 0 when it has none. */
/* @cost O(scopes) per call; scopes <= 2047 */
static __attribute__((noinline)) uint16_t lumis_copy(const lumilang_scopes_t *t, uint16_t rep, uint16_t caller, int32_t i)
{
    for (uint16_t k = 1; k < t->n; k++)
        if (t->s[k].copy && t->s[k].node == rep && t->s[k].caller == caller && t->s[k].sub == i) return k;
    return 0;
}

/* Whether `s` is an unrolled copy, whose `i` and `total` are its own numbers. */
LUMILANG_HOT static bool lumis_counted(const lumilang_scopes_t *t, uint16_t s, int32_t *i, int32_t *total)
{
    if (!s || !t->s[s].copy) return false;
    *i = t->s[s].sub;
    *total = t->s[s].total;
    return true;
}

/* This build's `repeat` instance and count, or the unrolled copy's; 0 and 0 outside both. */
static void repeat_numbers(const ctx_t *c, int32_t *i, int32_t *total)
{
    *i = *total = 0;
    if (c->in_repeat) {
        *i = c->repeat_i;
        *total = c->repeat_total;
    } else {
        lumis_counted(c->scopes, c->fs, i, total);
    }
}

LUMILANG_HOT static int32_t repeat_i_of(const ctx_t *c) { int32_t i, t; repeat_numbers(c, &i, &t); return i; }
LUMILANG_HOT static int32_t repeat_total_of(const ctx_t *c) { int32_t i, t; repeat_numbers(c, &i, &t); return t; }

/* The scope a state key or verb `*p` read in scope `s` takes its prefix from:
 * the document for `/k` (the slash dropped), `.k` (an item's) and a `local`
 * binding name, neither of which a verb is. Without `components`, `s` as written. In line in every
 * reader: a state read takes it each time. */
LUMIV_INLINE uint16_t lumis_name(const lumilang_scopes_t *t, uint16_t s, const char **p, unsigned *n, bool verb, bool local)
{
    if (!t->rewrites) return 0;
    if (*n && **p == '/') { (*p)++; (*n)--; return 0; }
    return !verb && (local || (*n && **p == '.')) ? 0 : s;
}

/* How a string names something in its scope. */
typedef enum { LUMIS_ID, LUMIS_VERB, LUMIS_REF, LUMIS_KEY } lumis_kind_t;

/* `sp` (`n` bytes) as the document written out would spell it in scope `s`: an id
 * takes the prefix and, in an unrolled copy, `_<i>`; a verb the prefix unless
 * `/verb`; a route end the prefix; a `set` key as lumis_name() reads a state key.
 * Into `out`; its length, or -1 when it does not fit `cap`. @req UI-58 */
static int lumis_compose(const lumilang_scopes_t *t, uint16_t s, lumis_kind_t kind, const char *sp, unsigned n,
                      char *out, size_t cap)
{
    if (kind == LUMIS_VERB || kind == LUMIS_KEY) s = lumis_name(t, s, &sp, &n, kind == LUMIS_VERB, false);
    unsigned plen;
    const char *pre = lumis_prefix(t, s, &plen);
    int w = snprintf(out, cap, "%.*s%.*s", (int) plen, pre, (int) n, sp);
    if (kind == LUMIS_ID && s && t->s[s].copy && w >= 0 && (size_t) w < cap)
        w += snprintf(out + w, cap - (size_t) w, "_%d", t->s[s].sub);
    return w >= 0 && (size_t) w < cap ? w : -1;
}

/* A member of object `obj` named prefix `pre` then `name`: two compares, no copy. */
/* @cost O(plen + len) per call at a root past LUMINODE_NAMES_MIN nodes (luminode_find_name()), else O(members); members < LUMINODE_NAMES_MIN, or an instance's params <= 11 */
static lumiv_t lumiv_get_name2(lumiv_t obj, const char *pre, unsigned plen, const char *name, unsigned len)
{
    if (!lumiv_ok(obj) || !name) return lumiv_none();
    if (obj.h == luminode_root(obj.d) && obj.d->n > LUMINODE_NAMES_MIN) {   /* a root that can be big enough to index */
        uint16_t k = luminode_find_name(obj.d, obj.h, pre, plen, name, len);
        return k ? lumiv_of(obj.d, k) : lumiv_none();
    }
    if (luminode_type(obj.d, obj.h) != LUMIN_OBJECT) return lumiv_none();
    for (uint16_t k = luminode_first(obj.d, obj.h); k; k = luminode_next(obj.d, k)) {
        unsigned klen = 0;
        const char *ks = luminode_key_span(obj.d, k, &klen);
        if (ks && klen == plen + len && !memcmp(ks, pre, plen) && !memcmp(ks + plen, name, len)) return lumiv_of(obj.d, k);
    }
    return lumiv_none();
}

/* The document's `globals` (UI-89). */
static lumiv_t lumis_globals(const lumilang_scopes_t *t) { return t ? t->globals : lumiv_none(); }

/* THE reader of a state key: `name` read in scope `s` (a `/k`, `.k` or `local` name
 * takes the document's), as the written-out key: the device's own value, then the server's.
 * A declared global is neither, and never scoped: the host's (lumilang_global.inc). */
#if LUMILANG_TEST_COUNTERS
static uint32_t s_state_reads;   /* test-only: lumilang_eval_debug_counts() */
#endif
static uint8_t s_rd_last = KEY_NO_BUCKET;   /* the bucket lumis_state() last read, for the memo slot it fills */

/* A read key falls in bucket 0 when the device wrote it itself (`v` came from the local document, a finger's among them),
 * and otherwise in a hash of the written-out key `pre` then `name`, so a finger's step reads again only what reads a device
 * key. A key becoming or ceasing to be a device key counts as a write of every bucket (local_put, local_drop). A global
 * notes its slot's bucket instead (global_of). */
/* @cost O(prefix_length + length) per read; a written-out key */
static inline uint8_t key_hash_bucket(const char *prefix, unsigned prefix_length, const char *name, unsigned length)
{
    return (uint8_t) (1 + lumim_fnv(lumim_fnv(LUMIM_FNV0, prefix, prefix_length), name, length) % (KEY_BUCKETS - 1));
}

/* @cost O(plen + len) per read; as key_hash_bucket */
static uint8_t key_bucket(lumiv_t state, lumiv_t v, const char *pre, unsigned plen, const char *name, unsigned len)
{
    return v.d && v.d != state.d ? 0 : key_hash_bucket(pre, plen, name, len);
}

/* The key `pre` then `name` as this evaluation already read it, into `*v`; false when it has not. */
/* @cost O(keys x key) per read; keys <= 8 (LUMIS_XR_KEYS), a written-out key */
static bool lumis_xr_get(const char *pre, unsigned plen, const char *name, unsigned len, lumiv_t *v)
{
    for (uint8_t i = 0; i < s_xr->n; i++) {
        const char *k = s_xr->buf + s_xr->off[i];
        if (s_xr->len[i] == plen + len && !memcmp(k, pre, plen) && !memcmp(k + plen, name, len)) {
            *v = s_xr->v[i];
            return true;
        }
    }
    return false;
}

/* `v`, kept as what this evaluation read for the key. */
/* @cost O(key) per read; a written-out key */
static lumiv_t lumis_xr_put(const char *pre, unsigned plen, const char *name, unsigned len, lumiv_t v)
{
    if (s_xr->n >= LUMIS_XR_KEYS || plen + len > (unsigned) LUMIS_XR_BYTES - s_xr->used) return v;
    char *k = s_xr->buf + s_xr->used;
    memcpy(k, pre, plen);
    memcpy(k + plen, name, len);
    s_xr->off[s_xr->n] = s_xr->used;
    s_xr->len[s_xr->n] = (uint8_t) (plen + len);
    s_xr->v[s_xr->n++] = v;
    s_xr->used = (uint8_t) (s_xr->used + plen + len);
    return v;
}

/* @cost O(names) per call; names = a document's state names (turntable 22) */
LUMILANG_HOT static lumiv_t lumis_state(lumiv_t state, const lumilang_scopes_t *t, uint16_t s, const char *name, unsigned len, bool local)
{
    lumiv_t g;
    LUMILANG_COUNT(s_state_reads++);
    s_rd_last = KEY_NO_BUCKET;
    if (s_tr_g) s_trace_key_read(s, name, len, local);
    unsigned global = global_of(lumis_globals(t), name, len, &g);
    if (global) {
        if (keys_noting()) rd_bucket((uint8_t) (global - 1));   /* a host's feed moves it (lumilang_values_apply) */
        return g;
    }
    s = lumis_name(t, LUMIS_INDEX(s), &name, &len, false, local);
    unsigned plen;
    const char *pre = lumis_prefix(t, s, &plen);
    LUMILANG_TRACE_READ(pre, plen, name, len);
    lumiv_t v = lumiv_none();
    bool device_keys = screen_table(t);   /* a layer never reads a key the device wrote @req SEC-32 */
    if (device_keys && !plen) {
        v = local_get(name, len);
    } else if (device_keys && plen + len < LUMILANG_LOCAL_KEY) {   /* a local key is short: composed only when it could be one */
        char k[LUMILANG_LOCAL_KEY];
        memcpy(k, pre, plen);
        memcpy(k + plen, name, len);
        v = local_get(k, plen + len);
    }
    if (!lumiv_ok(v)) v = lumiv_get_name2(state, pre, plen, name, len);
    if (keys_noting()) rd_bucket(s_rd_last = key_bucket(state, v, pre, plen, name, len));
    return v;
}

/* A state key read for an expression: inside an evaluation reading its names, a key it already read answers from
 * s_xr, unread and untraced. Out of line, so a build level does not carry it (DEV-21). */
/* @cost O(names) per call; as lumis_state; bounded: keys read <= 8 (LUMIS_XR_KEYS) */
static __attribute__((noinline)) lumiv_t lumis_state_kept(lumiv_t state, const lumilang_scopes_t *t, uint16_t s, const char *name,
                                                    unsigned len, bool local)
{
    lumiv_t v;
    unsigned plen = 0, nlen = len;
    const char *nm = name, *pre = NULL;
    if (s_xr && !global_is(lumis_globals(t), name, len)) {
        pre = lumis_prefix(t, lumis_name(t, LUMIS_INDEX(s), &nm, &nlen, false, local), &plen);
        if (lumis_xr_get(pre, plen, nm, nlen, &v)) {
            if (s_tr_g) s_trace_key_read(s, name, len, local);
            s_rd_last = keys_noting() ? key_bucket(state, v, pre, plen, nm, nlen) : KEY_NO_BUCKET;
            if (keys_noting()) rd_bucket(s_rd_last);
            return v;
        }
    }
    v = lumis_state(state, t, s, name, len, local);
    return pre ? lumis_xr_put(pre, plen, nm, nlen, v) : v;
}

/* The bucket of a memo slot kept while nothing noted (a layout's, a cover's), which would note every bucket: its key
 * hashed once, at the slot's first noting hit, as lumis_state notes it. Out of line: a hit stays short. @req UI-57 */
/* @cost O(plen + len) once per slot; as key_hash_bucket */
static __attribute__((noinline)) unsigned lumis_memo_bucket(lumis_pm_t *memo, const lumilang_scopes_t *t, uint16_t s, const char *name,
                                                         unsigned len, bool local)
{
    unsigned plen;
    const char *pre = lumis_prefix(t, lumis_name(t, LUMIS_INDEX(s), &name, &len, false, local), &plen);
    return memo->bk = memo->inl ? 0 : key_hash_bucket(pre, plen, name, len);
}

/* A memo hit while keys_noting() notes its slot's bucket, learnt here when the slot has none. @req UI-57 */
/* @cost O(plen + len) once per slot, O(1) per later hit; as lumis_memo_bucket */
LUMIV_INLINE void lumis_memo_note(lumis_pm_t *memo, const lumilang_scopes_t *t, uint16_t s, const char *name, unsigned len, bool local)
{
    s_rd_keys |= 1u << (memo->bk != KEY_NO_BUCKET ? memo->bk : lumis_memo_bucket(memo, t, s, name, len, local));
}

#ifndef LUMILANG_READ_TRACE
/* The memo slot keeps `node`, read at `epoch`, and the bucket the last state read noted for it. */
LUMIV_INLINE void lumis_memo_keep(lumis_pm_t *memo, lumiv_t state, lumiv_t node, uint32_t epoch, bool local)
{
    memo->ep = epoch;
    memo->loc = local;
    memo->bk = s_rd_last;
    memo->inl = lumiv_ok(node) && node.d != state.d;
    memo->sh = lumiv_ok(node) ? node.h : 0;
}
#endif

static lumiv_t *s_value_node;   /* a value's typed read (lumilang_value_use.inc): the node found, a non-number not counted */
static lumiv_t *s_value_param;  /* ... and a parameter's value that is no number, handed back unread */
static lumis_pm_t *s_value_memo;   /* ... and that value's memo slot, where the number it gives is kept (parameter_memo_keep()) */

/* The state key read as a number for a value: `*v` is 0 and false when it is not one. Through the
 * memo slot `pm` (NULL: none), the key's node is kept until another state or device-key parse is read; not
 * for a global, nor in a host test tracing reads. @req UI-84 */
/* @cost O(names) per call; names = a document's state names (turntable 22) */
LUMILANG_HOT static bool lumis_state_num(lumiv_t state, const lumilang_scopes_t *t, uint16_t s, const char *name, unsigned len, bool local,
                         lumis_pm_t *pm, float *v)
{
    lumiv_t n = lumiv_none();
#ifndef LUMILANG_READ_TRACE
    bool memo = pm && lumiv_ok(state) && !global_is(lumis_globals(t), name, len);   /* the memo holds a state or device-key node */
    const luminode_doc_t *ld = local_doc();
    uint32_t ep = memo ? lumis_read_epoch(state.d, ld) : 0u;
    if (memo && pm->ep == ep && pm->loc == local) {
        if (s_tr_g) s_trace_key_read(s, name, len, local);   /* a memo hit reads no key */
        if (keys_noting()) lumis_memo_note(pm, t, s, name, len, local);
        n = lumis_memo_node(pm, state, ld);
    } else
#endif
    {
        n = lumis_state_kept(state, t, s, name, len, local);
#ifndef LUMILANG_READ_TRACE
        if (memo) lumis_memo_keep(pm, state, n, ep, local);
#else
        (void) pm;
#endif
    }
    if (s_value_node) *s_value_node = n;
    bool number = s_value_node ? lumiv_is_num(n) : read_as_number(n);
    *v = number ? lumiv_number(n) : 0.0f;
    return number;
}

/* --------------------------------------------------- what an instance is -- */

/* A string's span; NULL for anything else and for a length held in the node. */
static const char *lumis_text(lumiv_t v, unsigned *len)
{
    *len = 0;
    return lumiv_is_str(v) && !luminode_is_value(v.d, v.h) ? lumiv_span(v, len) : NULL;
}

/* The definition in `comps` node `v` names; none for a core node. */
/* @cost O(comps) per call; comps = a document's component definitions */
static __attribute__((noinline)) lumiv_t lumis_def_of(lumiv_t comps, lumiv_t v)
{
    unsigned n;
    lumiv_t t = lumiv_get(v, LUMIK_TYPE);
    const char *s = lumiv_is_obj(v) && lumiv_vocab(t) == LUMIVV_FREE ? lumis_text(t, &n) : NULL;
    return s ? lumiv_get_name(comps, s, n) : lumiv_none();
}

/* @cost O(comps) per call; comps = a document's component definitions */
static bool lumis_holds(lumiv_t comps, lumiv_t v)
{
    if (lumiv_ok(lumis_def_of(comps, v))) return true;
    LUMIV_FOREACH(k, v) if (lumis_holds(comps, k)) return true;
    return false;
}

/* Whether `v` is `{"param": name}`: an object whose one member, the node after it (luminode.h's preorder), is `param`.
 * Read off the two nodes in place, as every value a scope reads asks it. */
static bool lumis_is_param_ref(lumiv_t v)
{
    if (!lumiv_ok(v)) return false;
    const luminode_t *node = luminode_at(v.d, v.h);
    if ((luminode_mt(node) & (LUMINODE_TYPE_MASK | LUMINODE_F_PACKED)) != LUMIN_OBJECT || node->pl <= 1u) return false;
    const luminode_t *member = luminode_at(v.d, (uint16_t) (v.h + 1u));
    return luminode_ky(member) == LUMIK_PARAM && (luminode_mt(member) & LUMINODE_F_LAST);
}

/* lumis_is_param_ref() for a level's frame (LEVEL_PART). */
static __attribute__((noinline)) bool lumis_is_param_ref_out(lumiv_t v) { return lumis_is_param_ref(v); }

/* --------------------------------------------------- params, resolved -- */

/* Whether `node` is the definition root instance scope `s` builds: it takes the instance's id. */
static bool lumis_is_root(const lumilang_scopes_t *t, uint16_t s, uint16_t node)
{
    return s && !t->s[s].copy && t->s[s].def == node;
}

/* An instance's keys that place its root rather than name a param. */
LUMIV_INLINE bool lumis_placement(int k)
{
    return k == LUMIK_WIDTH || k == LUMIK_HEIGHT || k == LUMIK_MIN_WIDTH || k == LUMIK_MIN_HEIGHT
        || k == LUMIK_MAX_WIDTH || k == LUMIK_MAX_HEIGHT || k == LUMIK_GROW || k == LUMIK_SPAN
        || k == LUMIK_AT || k == LUMIK_HIDDEN || k == LUMIK_WHEN;
}

/* lumis_param_in()'s walk through the instances' params from `v`, a param reference read in a scope (not bare); `*kept`
 * false when it stopped on a scope the table lacks. */
/* @cost O(1) per call; bounded: hops <= 8 (XP_DEPTH) over an instance's <= 11 params */
static lumiv_t lumis_param_walk(const lumilang_scopes_t *t, lumiv_t v, bool *kept)
{
    for (int hop = 0; hop < XP_DEPTH; hop++) {
        if (hop && ((v.s & LUMIS_BARE) || !lumis_is_param_ref(v))) break;
        uint16_t at = LUMIS_INDEX(v.s), in;
        bool bare;
        unsigned n;
        const char *p = at < t->n && lumis_owner(t->s, at) ? lumis_text(lumiv_first(v), &n) : NULL;
        if (!p) { *kept = false; break; }
        bool declared;
        lumiv_t member = lumis_member(v.d, t, at, p, n, &in, &bare, &declared, true);
        if (!lumiv_ok(member) || (lumis_text(member, &n) && !n)) return lumiv_none();   /* "": the key it fills stays unstated */
        v = lumiv_at_scope(member.d, member.h, (uint16_t) (in | (bare ? LUMIS_BARE : 0u)));
    }
    return v;
}

/* The slot of lumis_param_in()'s answers `v` would sit in; NULL without a block. */
static lumis_ref_t *lumis_ref_slot(const lumilang_scopes_t *t, lumiv_t v)
{
    lumis_frame_t *frame = lumis_frame_of(t);
    _Static_assert(LUMIS_REFS == 32, "the probe keeps a hash's top 5 bits");
    return frame ? &frame->ref[((uint32_t) (v.h ^ (uint32_t) v.s << 16) * 2654435761u) >> 27] : NULL;
}

/* The value `v` names when it is `{"param": name}` read in an instance: the instance's own, read in its caller, else
 * the default; none when that is "", so a param can leave a key unstated (a colour a class gives otherwise). A param
 * reference is kept by node and scope in the answers while a build or frames read: a repeat's instances read their
 * nodes' params again each; any other value is itself, asked of no block. @req UI-58 */
/* @cost O(1) per call; bounded: a probe, or lumis_param_walk()'s hops */
static lumiv_t lumis_param_in(const lumilang_scopes_t *t, lumiv_t v)
{
    if (!LUMILANG_COMPONENTS) return v;   /* @req UI-208 */
    if (!t || (v.s & LUMIS_BARE) || !lumis_is_param_ref(v)) return v;
    s_param_read = true;
    lumis_ref_t *slot = lumis_ref_slot(t, v);
    if (slot && slot->h == v.h && slot->s == v.s) return slot->rh ? lumiv_at_scope(v.d, slot->rh, slot->rs) : lumiv_none();
    bool kept = true;
    lumiv_t r = lumis_param_walk(t, v, &kept);
    if (slot && kept && (lumiv_ok(r) ? r.d == v.d : !r.d)) *slot = (lumis_ref_t) { v.h, v.s, lumiv_ok(r) ? r.h : 0u, r.s };
    return r;
}

/* lumis_param_in() the table of `v`'s document: the screen's or a sheet's. */
/* @cost O(1) per call; bounded: as lumis_param_in */
static lumiv_t lumis_param(lumiv_t v)
{
    return lumis_param_in(lumis_table_of(v.d), v);
}

/* Placement key `key` of `node` when it is an instance's definition root: the
 * instance's own, read in its caller; none otherwise. @req UI-58 */
static lumiv_t lumis_placed(lumiv_t node, int key)
{
    if (!LUMILANG_COMPONENTS) return lumiv_none();
    const lumilang_scopes_t *t = lumis_table_of(node.d);
    uint16_t s = LUMIS_INDEX(node.s);
    if (!lumis_is_root(t, s, node.h) || !lumis_placement(key)) return lumiv_none();
    const lumilang_scope_t *sc = &t->s[s];
    return lumiv_get(lumiv_at_scope(node.d, sc->node, (uint16_t) (sc->caller | (sc->bare ? LUMIS_BARE : 0u))), key);
}

/* Param `name` of the instance owning scope `s`, when its definition declares
 * it, into `*out` read in its own scope. */
/* @cost O(1) per call; bounded: an instance's params */
LUMILANG_HOT static bool lumis_expr_param_at(const lumilang_scopes_t *t, const luminode_doc_t *d, uint16_t s, const char *name,
                             unsigned len, lumiv_t *out)
{
    if (!LUMILANG_COMPONENTS) return false;
    uint16_t at = LUMIS_INDEX(s), in;
    bool bare, declared;
    if ((s & LUMIS_BARE) || at >= t->n || !lumis_owner(t->s, at)) return false;
    lumiv_t member = lumis_member(d, t, at, name, len, &in, &bare, &declared, false);
    if (!declared) return false;
    s_param_read = true;
    *out = lumiv_ok(member) ? lumiv_val(lumiv_at_scope(d, member.h, (uint16_t) (in | (bare ? LUMIS_BARE : 0u)))) : lumiv_none();
    return true;
}

/* lumis_expr_param_at() through the memo slot `pm` (NULL: unmemoised). */
/* @cost O(1) per call; bounded: scope hops <= 8 over an instance's params */
static bool lumis_expr_param(const lumilang_scopes_t *t, const luminode_doc_t *d, uint16_t s, const char *name,
                          unsigned len, lumiv_t *out, lumis_pm_t *pm)
{
    if (pm && pm->st) {
        if (pm->st == 2) return false;
        s_param_read = true;
        *out = pm->h ? lumiv_at_scope(d, pm->h, pm->s) : lumiv_none();
        return true;
    }
    bool is = lumis_expr_param_at(t, d, s, name, len, out);
    if (pm) { pm->st = !is ? 2 : out->h && luminode_type(d, out->h) == LUMIN_INT ? 3 : 1; pm->h = out->h; pm->s = out->s; }
    return is;
}

/* The state key a `$` binding names, or the one a value string is and nothing more ("{level}", how a component passes
 * a binding on), read as that `$` as lumilangexpand lowers it; else NULL with `*len` 0. @req FMT-29 */
/* @cost O(len + params) per call; len <= 255, params <= 11 */
static const char *binding_key(lumiv_t v, unsigned *len)
{
    lumiv_t key = lumiv_get(v, LUMIK__);
    *len = 0;
    if (lumiv_is_str(key)) return lumiv_span(key, len);
    if (!lumiv_is_program(v)) return NULL;
    unsigned n = 0;
    const char *k = lumis_expr_text(v, &n);
    const lumilang_scopes_t *t;
    if (n < 3 || *k++ != '{' || k[n -= 2] != '}' || !is_letter(*k) || value_name_end(k, k + n) != k + n
        || word_index("i total g.uptime has ", k, n) >= 0 || ((t = lumis_table_of(v.d)) && lumis_expr_param_at(t, v.d, v.s, k, n, &key)))
        return NULL;   /* the compile's own words and a param read no state key */
    return *len = n, k;
}

/* A repeat's `binding` entry named `name`, and its `$` array's element at
 * `i`, of any type; `*entry` is lumiv_none() when no entry has that name. @req UI-51 */
/* @cost O(1) per call; bounded: a repeat entry's members, small and per node */
static lumiv_t repeat_binding_el(lumiv_t binding, const char *name, unsigned len,
                              lumiv_t state, const struct lumilang_scopes_s *t, int32_t i, lumiv_t *entry)
{
    *entry = lumiv_get_name(binding, name, len);
    if (!lumiv_ok(*entry)) return lumiv_none();
    unsigned klen;
    const char *k = binding_key(*entry, &klen);
    return lumiv_at(k ? lumis_state(state, t, binding.s, k, klen, false) : lumiv_none(), (unsigned) i);
}

/* repeat_binding_el() in this build's instance; no entry outside a repeat. @req UI-51 */
/* @cost O(1) per call; bounded: a repeat entry's members */
static lumiv_t ctx_binding_el(const ctx_t *c, const char *name, unsigned len, lumiv_t *entry)
{
    *entry = lumiv_none();
    if (!c->in_repeat || !lumiv_ok(c->repeat_binding)) return lumiv_none();
    return repeat_binding_el(c->repeat_binding, name, len, c->state, c->scopes, c->repeat_i, entry);
}

/* Param value `member`, no number itself, as a number: a state key's, a value string's (kept in `memo` when it reads no state
 * or clock: an index is no param, so it reads as state), else 0, counted. */
/* @cost O(texts + program) per call; as value_number */
static void parameter_value_number(const ctx_t *context, lumiv_t member, float *number, bool *found, lumis_pm_t *memo)
{
    unsigned key_length;
    const char *key = binding_key(member, &key_length);
    if (key) {
        *found = lumis_state_num(context->state, context->scopes, member.s, key, key_length, false, memo, number);
    } else if (lumiv_is_expr_binding(member)) {
        int32_t index = repeat_i_of(context), total = repeat_total_of(context);
        lumis_counted(context->scopes, LUMIS_INDEX(member.s), &index, &total);
        bool reads = true;
        *found = value_number(context, member, index, total, number, &reads);
        parameter_memo_keep(memo, *found && !reads, *number);
    } else if (lumiv_ok(member)) {
        kind_refused();   /* a string, flag, list or plain object is no number */
    }
}

/* A param a value names in scope `s`: a number, a state key or a value, else 0 (counted); false if undeclared. The
 * typed read a value makes keeps a value string's number through `s_value_memo` (value_parameter()). @req UI-58 @req UI-142 */
/* @cost O(texts + program) per call; texts as expr_compiled, program <= VALUE_PROGRAM_MAX */
static bool expr_param(const ctx_t *c, uint16_t s, const char *name, unsigned len, float *v, bool *found,
                       lumis_pm_t *pm)
{
    lumiv_t pv;
    if (pm && (pm->st == 3 || pm->st == MEMO_NUMBER)) {   /* a whole number or one read before: no key, no nested read */
        s_param_read = true;
        *v = pm->st == 3 ? number_of_int(luminode_int(c->doc, pm->h)) : parameter_memo_number(pm);
        *found = true;
        return true;
    }
    if (!lumis_expr_param(c->scopes, c->doc, s, name, len, &pv, pm)) return false;
    *v = 0.0f;
    *found = true;
    if (s_value_param && !lumiv_is_num(pv)) {   /* a value reads it typed */
        s_value_memo = lumiv_is_expr_binding(pv) ? pm : NULL;
        return *s_value_param = pv, *found = false, true;
    }
    if (lumiv_is_num(pv)) return *v = lumiv_number(pv), true;
    parameter_value_number(c, pv, v, found, pm);
    return true;
}

/* A param may name another, or itself, and one value may name eight: what one outermost value reads through params is
 * held to LUMIS_EXPR_DEPTH nested reads and LUMIS_PARAMETER_READS in all, the rest reading as absent. @req SEC-27 */
#define LUMIS_PARAMETER_READS 512
static uint8_t s_value_depth;     /* value_read() calls open: every read of a param's text goes through one */
static uint16_t s_parameter_reads;    /* param texts the open value, or its analysis, may still read */

/* One of the open value's param reads taken; false when it has none left. */
static bool parameter_read_take(void)
{
    if (!s_parameter_reads) return false;
    s_parameter_reads--;
    return true;
}

/* A value's program: the scope table's one compile of its text, kept past the build where it is read again (a group every
 * frame, a patch, an ease or a drag step, and its keys' memo with it), else freed at the build's end (lumis_trim()); into
 * `scratch`, which the caller frees, only with no table or memory; NULL on a compile error. @req UI-59 */
/* @cost O(log compiles + compiles) per call; as lumis_expr_take: the slot's memmove on a text's first read */
static const value_code_t *expr_compiled(const ctx_t *c, lumiv_t v, value_code_t **scratch)
{
    const lumis_expr_t *hit = lumis_expr_take(c->scopes, v, false, c->shapes || !s_building || c->doc != s_doc_building);
#if LUMILANG_MATH
    if (hit) return hit->e.size ? &hit->e : NULL;
#else
    if (hit && hit->e.size) return &hit->e;   /* a kept failure compiles again: the rebuild a patch turns back meets part:math */
#endif
    unsigned len = 0;
    const char *src = lumis_expr_text(v, &len);
    value_status_t status;
    return *scratch = value_compile(src, len, false, &status);
}

/* READ_STATE | READ_TICK for `x` read in scope `s`, as its written-out text reads; READ_STATE past LUMIS_PARAMETER_READS. */
/* @cost O(texts) per call; texts as expr_compiled; bounded: recursion <= 8 deep (LUMIS_EXPR_DEPTH), params <= LUMIS_PARAMETER_READS */
static unsigned expr_reads_in(const ctx_t *c, const value_code_t *x, uint16_t s, int depth)
{
    if (!depth && !s_value_depth) s_parameter_reads = LUMIS_PARAMETER_READS;
    unsigned r = value_code_ticks(x) ? READ_TICK : 0u;
    for (uint8_t k = 0; k < value_code_names(x) && depth < LUMIS_EXPR_DEPTH; k++) {
        lumiv_t pv;
        unsigned len = 0;
        const char *nm = value_key(x, k, &len);
        if (!lumis_expr_param(c->scopes, c->doc, s, nm, len, &pv, NULL)) {
            r |= READ_STATE;
        } else if (lumiv_is_obj(pv) && lumiv_ok(lumiv_get(pv, LUMIK__))) {
            r |= READ_STATE;
        } else if (lumiv_is_expr_binding(pv)) {
            if (!parameter_read_take()) return r | READ_STATE;   /* unread: patched as if it read the state */
            value_code_t *e = NULL;
            const value_code_t *nx = expr_compiled(c, pv, &e);
            if (nx) r |= expr_reads_in(c, nx, pv.s, depth + 1);
            value_free(e);
        }
    }
    return r;
}

/* ------------------------------------------------------ the table, built -- */

/* What a definition's (or a repeat's) names take in a scope: `n` strings, each also taking that
 * scope's prefix and a `_<i>`, and `bytes` in all; inferred once per handle `h`, read by every scope. */
typedef struct { uint16_t h; uint16_t n; uint32_t bytes; } lumis_room_t;

typedef struct {
    const luminode_doc_t *d;
    lumiv_t comps;
    lumilang_scope_t *s;
    char *pre;
    lumis_room_t *room_of;
    size_t names;
    unsigned n, cap, used, room, n_room, cap_room;
    unsigned level, deepest;   /* JSON levels open in the written-out document, the document's own 1 @req DEV-21 */
    uint32_t written;          /* values met, held to LUMIS_WRITTEN_MAX @req SEC-27 */
    char seg[XP_PREFIX];       /* lumis_instance()'s scope segment, dead before it recurses: off the walk's stack */
    int err;
} lumis_builder_t;

/* Where the walk reads: scope `s`; `bare` inside a param's default. */
typedef struct { uint16_t s; bool bare; } lumis_at_t;

static void lumis_value(lumis_builder_t *b, lumis_at_t at, lumiv_t v, int key, int pk);

/* THE rule of which strings are names: an id, an `emit`, an `on` verb but not a `nav`, a route end. */
static bool lumis_spelled(int key, int pk)
{
    return key == LUMIK_ID || key == LUMIK_EMIT || (pk == LUMIK_ON && key != LUMIK_NAV)
        || (pk == LUMIK_ROUTE && (key == LUMIK_FROM || key == LUMIK_TO));
}

/* One string member counted as a name, with the `nav.` it may gain. */
static void lumis_count_one(const luminode_doc_t *document, uint16_t member, int key, int parent_key, bool params, lumis_room_t *room)
{
    unsigned len = 0;
    if (luminode_type(document, member) != LUMIN_STRING || !(params || lumis_spelled(key, parent_key)) || !luminode_span(document, member, &len)) return;
    room->n++;
    room->bytes += len + (params ? sizeof "nav." : 0);
}

/* The names under `h` (a string member of a param object counts as one, a `nav.` verb at most). A loop with
 * its own stack: the parser held the document to LUMINODE_MAX_DEPTH levels, and this runs at the bottom of
 * lumis_value()'s (DEV-21). */
/* @cost O(nodes) per call; nodes = the subtree under h; bounded: the inner loop advances the one cursor k, a stack of LUMINODE_MAX_DEPTH levels */
static void lumis_count_names(const luminode_doc_t *d, uint16_t h, int pk, bool params, lumis_room_t *r)
{
    struct { uint16_t k; int16_t pk; } up[LUMINODE_MAX_DEPTH];
    unsigned sp = 0;
    uint16_t k = h ? luminode_first(d, h) : 0;
    for (;;) {
        for (; k; k = luminode_next(d, k)) {
            int key = luminode_key(d, k);
            lumis_count_one(d, k, key, pk, params, r);
            uint16_t in = params ? 0 : luminode_first(d, k);
            if (in && sp < LUMINODE_MAX_DEPTH) {
                up[sp].k = luminode_next(d, k);
                up[sp++].pk = (int16_t) pk;
                pk = key;
                k = in;
                break;
            }
        }
        if (k) continue;
        if (!sp) return;
        k = up[--sp].k;
        pk = up[sp].pk;
    }
}

/* The scope just appended adds the names it composes to the arena's need. */
/* @cost O(defs + nodes) per scope; defs = the heads searched (<= LUMIS_MAX, 2047), nodes = one head's subtree, counted once per head by lumis_count_names */
static void lumis_room(lumis_builder_t *builder, const lumilang_scope_t *scope)
{
    uint16_t head = scope->copy ? scope->node : scope->def;
    lumis_room_t *room = NULL;
    for (unsigned index = 0; index < builder->n_room && !room; index++)
        if (builder->room_of[index].h == head) room = &builder->room_of[index];
    if (!room) {
        if (builder->n_room == builder->cap_room) {
            lumis_room_t *grown = lumilang_realloc(builder->room_of, (builder->cap_room + 8) * sizeof *grown);
            if (!grown) { builder->err = LUMINODE_E_NOMEM; return; }
            builder->room_of = grown;
            builder->cap_room += 8;
        }
        lumis_room_t one = { head, 0, 0 };
        lumis_count_names(builder->d, head, LUMIK_NONE, false, &one);
        lumis_count_names(builder->d, scope->params, LUMIK_NONE, true, &one);
        room = &builder->room_of[builder->n_room++];
        *room = one;
    }
    lumis_room_t own = { 0, 0, 0 };
    if (!scope->copy) lumis_count_names(builder->d, scope->node, LUMIK_NONE, true, &own);   /* a string param can name a verb, an id or a `nav` target wherever it lands */
    builder->names += scope->plen + 1u + (size_t) (room->n + own.n) * (scope->plen + 6u) + room->bytes + own.bytes;
}

/* A scope appended, `seg` (`id` or `id_2`, or none for a copy) and a dot after its caller's prefix. */
/* @cost O(defs + nodes) per scope; as lumis_room */
static uint16_t lumis_push(lumis_builder_t *b, lumilang_scope_t sc, const char *seg, unsigned sn)
{
    unsigned cpre = b->s[sc.caller].pre, cplen = b->s[sc.caller].plen;
    unsigned plen = seg ? cplen + sn + 1u : cplen;
    if (b->n >= LUMIS_MAX || b->used + plen > UINT16_MAX) { b->err = LUMINODE_E_TOO_BIG; return 0; }
    if (b->n == b->cap) {
        unsigned cap = b->cap ? b->cap * 2 : 16;
        lumilang_scope_t *s = lumilang_realloc(b->s, cap * sizeof *s);
        if (!s) { b->err = LUMINODE_E_NOMEM; return 0; }
        b->s = s;
        b->cap = cap;
    }
    if (seg && b->used + plen > b->room) {
        unsigned room = (b->used + plen) * 2;
        char *pre = lumilang_realloc(b->pre, room);
        if (!pre) { b->err = LUMINODE_E_NOMEM; return 0; }
        b->pre = pre;
        b->room = room;
    }
    sc.plen = (uint8_t) plen;
    sc.pre = (uint16_t) cpre;
    if (seg) {
        sc.pre = (uint16_t) b->used;
        memcpy(b->pre + b->used, b->pre + cpre, cplen);
        memcpy(b->pre + b->used + cplen, seg, sn);
        b->pre[b->used + plen - 1] = '.';
        b->used += plen;
    }
    b->s[b->n] = sc;
    lumis_room(b, &sc);
    return (uint16_t) b->n++;
}

/* Member `m` of an object under `pk`; a `set` action's keys are names, its values values. */
/* @cost O(members) per object; members = a `set` action's keys, each value read once by lumis_value() */
static __attribute__((noinline)) void lumis_visit(lumis_builder_t *b, lumis_at_t at, lumiv_t m, int pk)
{
    if (lumiv_key(m) == LUMIK_SET && lumiv_is_obj(m) && !lumis_is_param_ref_out(m)) {
        if (b->level + 1 > LUMINODE_MAX_DEPTH) { b->err = LUMINODE_E_TOO_DEEP; return; }   /* the `set` object's own level */
        if (b->level + 1 > b->deepest) b->deepest = b->level + 1;
        b->level++;
        LEVEL_FOREACH(e, m) lumis_value(b, at, e, LUMIK_NONE, LUMIK_SET);
        b->level--;
    } else {
        lumis_value(b, at, m, lumiv_key(m), pk);
    }
}

/* Instance `v`'s scope pushed, `*root` its definition's root walked in `*in`; false when it has none and is
 * drawn as the unknown type it is. */
/* @cost O(defs x nodes) per instance; lumis_push(): defs = the definitions lumis_room() searches, nodes = one's, counted once */
static __attribute__((noinline)) bool lumis_instance_scope(lumis_builder_t *b, lumis_at_t at, lumiv_t v, lumiv_t def,
                                                        lumiv_t *root, lumis_at_t *in)
{
    unsigned idn;
    lumiv_t id = lumiv_get(v, LUMIK_ID);
    const char *ids = lumis_text(id, &idn);
    const lumilang_scope_t up = b->s[at.s];
    *root = lumiv_get(def, LUMIK_ROOT);
    if (!lumiv_is_obj(*root) || !ids || up.depth >= XP_DEPTH) return false;
    if (up.plen + idn + 5u >= XP_PREFIX) { b->err = LUMINODE_E_TOO_BIG; return true; }
    char *seg = b->seg;
    int sn = snprintf(seg, sizeof b->seg, "%.*s", (int) idn, ids);
    if (up.copy) sn += snprintf(seg + sn, sizeof b->seg - (size_t) sn, "_%d", up.sub);
    lumilang_scope_t sc = { .node = v.h, .def = root->h, .params = lumiv_get(def, LUMIK_PARAMS).h,
                         .classes = lumiv_get(def, LUMIK_CLASSES).h, .caller = at.s,
                         .depth = (uint8_t) (up.depth + 1), .bare = at.bare };
    *in = (lumis_at_t) { lumis_push(b, sc, seg, (unsigned) sn), false };
    return true;
}

/* Whether the definition root's member `m` is walked: not its `id`, nor a placement instance `v` sets itself. */
static __attribute__((noinline)) bool lumis_root_member(lumiv_t v, lumiv_t m)
{
    int k = lumiv_key(m);
    return k != LUMIK_ID && !(lumis_placement(k) && lumiv_ok(lumiv_get(v, k)));
}

/* An instance: its definition's root walked in a scope of its own, its placement in the caller's. */
/* @cost O(members + defs x nodes) per instance; members = the instance's and its definition root's, each read once, defs x nodes as lumis_instance_scope */
static __attribute__((noinline)) void lumis_instance(lumis_builder_t *b, lumis_at_t at, lumiv_t v, lumiv_t def)
{
    lumiv_t root;
    lumis_at_t in;
    if (!lumis_instance_scope(b, at, v, def, &root, &in)) {
        LEVEL_FOREACH(m, v) lumis_visit(b, at, m, LUMIK_NONE);
        return;
    }
    if (b->err) return;
    LEVEL_FOREACH(m, root) if (lumis_root_member(v, m)) lumis_visit(b, in, m, LUMIK_ROOT);
    LEVEL_FOREACH(m, v) if (lumis_placement(lumiv_key(m))) lumis_value(b, at, m, lumiv_key(m), LUMIK_NONE);
}

/* Copy `i` of repeat `rep` pushed into `*at`, its children returned; false past its count or on a refusal. */
/* @cost O(defs x nodes) per copy; as lumis_instance_scope */
static __attribute__((noinline)) bool lumis_copy_scope(lumis_builder_t *b, lumis_at_t *at, lumiv_t rep, int32_t i, lumiv_t *kids)
{
    int32_t total = repeat_count(rep);
    if (i >= total || b->err) return false;
    lumilang_scope_t scope = { .node = rep.h, .caller = at->s, .sub = (uint8_t) i, .total = (uint8_t) total, .copy = true,
                            .depth = b->s[at->s].depth };
    *at = (lumis_at_t) { lumis_push(b, scope, NULL, 0), at->bare };
    *kids = b->err ? lumiv_none() : lumiv_get(rep, LUMIK_CHILDREN);
    return true;
}

/* A repeat of instances: a copy scope per `i`, its instances' ids ending `_<i>`. */
/* @cost O(count x (kids + defs x nodes)) per repeat; count <= 255 (LUMILANG_REPEAT_MAX_COUNT), kids = the repeat's children, each walked by lumis_value, defs x nodes as lumis_copy_scope */
static __attribute__((noinline)) void lumis_unroll(lumis_builder_t *b, lumis_at_t at, lumiv_t rep)
{
    lumiv_t kids;
    for (int32_t i = 0;; i++) {
        lumis_at_t copy = at;
        if (!lumis_copy_scope(b, &copy, rep, i, &kids)) return;
        LEVEL_FOREACH(k, kids) lumis_value(b, copy, k, LUMIK_NONE, LUMIK_CHILDREN);
    }
}

/* Whether element `e` of children read in `at` is a repeat of instances, which unrolls. */
/* @cost O(nodes) per repeat; nodes = the repeat's subtree, which lumis_holds() searches for an instance */
static __attribute__((noinline)) bool lumis_unrolls(const lumis_builder_t *b, lumis_at_t at, lumiv_t e)
{
    return !b->s[at.s].copy && lumiv_vocab(lumiv_get(e, LUMIK_TYPE)) == LUMIVV_REPEAT && lumis_holds(b->comps, lumiv_get(e, LUMIK_CHILDREN));
}

/* An array under `key`: a repeat of instances among children unrolls, outside a copy only. */
/* @cost O(elements x nodes) per array; nodes = a repeat's subtree, which lumis_unrolls() searches once per element; the unroll itself is lumis_unroll's */
LEVEL_PART void lumis_array(lumis_builder_t *b, lumis_at_t at, lumiv_t v, int key, int pk)
{
    LEVEL_FOREACH(e, v) {
        if (key == LUMIK_CHILDREN && lumis_unrolls(b, at, e)) lumis_unroll(b, at, e);
        else lumis_value(b, at, e, LUMIK_NONE, key == LUMIK_NONE ? pk : key);
    }
}

/* The value param reference `v` reads, and the scope it is read in, `*in`; none when it reads nothing.
 * Out of line: its log call's frame stays off lumis_value()'s, which the walk repeats once a JSON level. */
/* @cost O(params) per reference; params <= 33 (a dial); as lumis_member_scan */
static __attribute__((noinline)) lumiv_t lumis_param_value(lumis_builder_t *b, lumis_at_t *in, lumiv_t v)
{
    unsigned n;
    bool declared;
    const char *p = lumis_text(lumiv_first(v), &n);
    lumiv_t member = p ? lumis_member_scan(b->d, b->s, in->s, p, n, &in->s, &in->bare, &declared) : lumiv_none();
    if (p && !lumiv_ok(member)) LUMILOG(W, 67, "param '%.*s' is neither set nor given a default: it reads as nothing", (int) n, p);
    return lumiv_ok(member) && lumiv_type(member) != LUMIN_NULL ? member : lumiv_none();
}

/* `v` under member `key` of an object under `pk`. */
/* @cost O(written) per document; written = the nodes of the document written out, a definition's once per instance (as lumis_build), <= LUMIS_WRITTEN_MAX; bounded: a param chain is <= XP_DEPTH (8) links, as lumis_param_walk follows */
static void lumis_value(lumis_builder_t *b, lumis_at_t at, lumiv_t v, int key, int pk)
{
    lumiv_t def;
    if (b->err) return;
    if (++b->written > LUMIS_WRITTEN_MAX) { b->err = LUMINODE_E_TOO_BIG; return; }
    /* `v` sits one level inside what is open: the written-out document's JSON depth, lumilangcheck's
     * jsonDepth(), refused past the parser's own bound before the walk goes deeper. @req DEV-21 */
    if (b->level + 1 > LUMINODE_MAX_DEPTH) { b->err = LUMINODE_E_TOO_DEEP; return; }
    if (b->level + 1 > b->deepest) b->deepest = b->level + 1;
    /* A param reads as its value, at the same level: a loop, so a chain of them costs no frames; one naming itself is refused. */
    for (unsigned link = 0; !at.bare && lumis_owner(b->s, at.s) && lumis_is_param_ref_out(v); link++) {
        if (link == XP_DEPTH) { b->err = LUMINODE_E_TOO_DEEP; return; }
        if (!lumiv_ok(v = lumis_param_value(b, &at, v))) return;
    }
    if ((pk == LUMIK_CHILDREN || key == LUMIK_ROOT) && lumiv_ok(def = lumis_def_of(b->comps, v))) {
        b->level++;
        lumis_instance(b, at, v, def);
        b->level--;
    } else if (lumiv_is_obj(v)) {
        b->level++;
        LEVEL_FOREACH(m, v) lumis_visit(b, at, m, key);
        b->level--;
    } else if (lumiv_is_arr(v)) {
        b->level++;
        lumis_array(b, at, v, key, pk);
        b->level--;
    }
}

/* The scopes of `d` into `*t`, one block: the document's, then an instance's
 * and a copy's; a document with no `components` has the first alone, its names
 * read as written. LUMINODE_OK, or the refusal: too deep, too long a prefix, no memory. */
/* @cost O(nodes + instances x defs x nodes) per document; nodes = the document's, each visited once by lumis_visit(), instances <= 2047 (LUMIS_MAX), the rest as lumis_instance_scope */
static int lumis_build(const luminode_doc_t *d, lumilang_scopes_t **t, unsigned *deepest)
{
    *t = NULL;
    lumiv_t doc = lumiv_of(d, luminode_root(d));
    lumis_builder_t b = { .d = d, .comps = lumiv_is_obj(doc) ? lumiv_get(doc, LUMIK_COMPONENTS) : lumiv_none(), .level = 1, .deepest = 1 };
    if (!LUMILANG_COMPONENTS) b.comps = lumiv_none();   /* no instance to build: tree_whole() refuses the document @req UI-208 */
    b.s = lumilang_malloc(16 * sizeof *b.s);
    if (!b.s) return LUMINODE_E_NOMEM;
    b.cap = 16;
    b.s[b.n++] = (lumilang_scope_t) { 0 };
    if (LUMILANG_COMPONENTS && lumiv_ok(b.comps)) LUMIV_FOREACH(m, doc) if (lumiv_key(m) != LUMIK_COMPONENTS) lumis_visit(&b, (lumis_at_t) { 0, false }, m, LUMIK_NONE);
    size_t text = sizeof(lumilang_scopes_t) + b.n * sizeof *b.s;
    lumilang_scopes_t *blk = b.err ? NULL : lumilang_malloc(text + b.used);
    if (blk) {
        *blk = (lumilang_scopes_t) { .n = (uint16_t) b.n, .text = (uint16_t) text, .rewrites = lumiv_ok(b.comps),
                                  .names = (uint32_t) b.names,
                                  .globals = lumiv_is_obj(doc) ? lumiv_get(doc, LUMIK_GLOBALS) : lumiv_none() };
        memcpy(blk->s, b.s, b.n * sizeof *b.s);
        if (b.used) memcpy((char *) blk + text, b.pre, b.used);
        *t = blk;
    } else if (!b.err) {
        b.err = LUMINODE_E_NOMEM;
    }
    if (deepest) *deepest = b.deepest;
    free(b.s);
    free(b.pre);
    free(b.room_of);
    return b.err;
}

/* Test-only (test_lumilang_scope): the JSON depth of `d` written out, as lumis_build() walks it, or minus its
 * refusal; 1 when `d` has no components, which lumis_build() does not walk. No production caller. @req DEV-21 */
/* @cost O(nodes + instances x defs x nodes) per call; as lumis_build; test-only */
int lumilang_scope_depth(const luminode_doc_t *d)
{
    lumilang_scopes_t *t;
    unsigned deepest;
    int err = lumis_build(d, &t, &deepest);
    if (err) return -err;
    lumis_free(&t);
    return (int) deepest;
}

/* Test-only (test_lumilang_scope): `d`'s scopes, one line each after the first,
 * "<I|C> <caller> <sub> <total> <depth> <prefix>"; with `name`, only the value
 * `name` reads in scope `at` (lumis_name, then lumis_state). Returns the bytes written,
 * or minus lumis_build()'s refusal. No production caller. */
/* @cost O(nodes + instances x defs x nodes + scopes) per call; as lumis_build, then a line per scope (<= 2047); test-only */
int lumilang_scope_debug(const luminode_doc_t *d, const luminode_doc_t *state, unsigned at,
                      const char *name, char *out, size_t cap)
{
    lumilang_scopes_t *t;
    int err = lumis_build(d, &t, NULL), w = 0;
    if (err) return -err;
    if (name) {
        unsigned n = (unsigned) strlen(name);
        lumiv_t v = lumis_state(lumiv_of(state, state ? luminode_root(state) : 0), t, (uint16_t) at, name, n, false);
        w = lumiv_is_num(v) ? snprintf(out, cap, "%g", lumiv_dbl(v)) : snprintf(out, cap, "-");
    }
    for (unsigned i = 1; !name && i < t->n && (size_t) w < cap; i++) {
        unsigned plen;
        const char *pre = lumis_prefix(t, (uint16_t) i, &plen);
        const lumilang_scope_t *s = &t->s[i];
        w += snprintf(out + w, cap - (size_t) w, "%c %u %d %d %u %.*s\n", s->copy ? 'C' : 'I',
                      s->caller, s->sub, s->total, (unsigned) s->depth, (int) plen, pre);
    }
    lumis_free(&t);
    return (size_t) w < cap ? w : (int) cap - 1;   /* snprintf counts what a full buffer cut */
}

/* A node's own `id` when it is in document scope, where an id is the document's (lumilazy.h's screens); NULL in a
 * component's scope, whose ids are the instance's. @req FMT-15 */
static const char *lumis_document_id(lumiv_t node, unsigned *len)
{
    return LUMIS_INDEX(node.s) ? NULL : lumiv_span(lumiv_get(node, LUMIK_ID), len);
}

/* ------------------------------------------------------------------ a value read in its scope; what it feeds is lumilang_value_use.inc's */

/* A repeat entry's number in instance `repeat_i`: its sweep when it eases. @req UI-49 @req UI-51 */
/* @cost O(eases) per eased entry; as ease_name */
static float binding_number(lumiv_t entry, lumiv_t binding, int32_t repeat_i, lumiv_t el)
{
    return lumiv_eased(entry) ? s_patch_hooks.ease_name(entry.h, ease_key(binding.s, repeat_i), el) : lumiv_number(el);
}

/* repeat_binding_el() as a number: fields, not a ctx_t, so a line's own frame reads it too. @req UI-51 */
/* @cost O(1) per call; bounded: a repeat entry's members */
static bool repeat_binding_number(lumiv_t binding, int32_t repeat_i, lumiv_t state, const lumilang_scopes_t *t, const char *name,
                                  unsigned len, float *out)
{
    lumiv_t entry, el = repeat_binding_el(binding, name, len, state, t, repeat_i, &entry);
    if (!lumiv_is_num(el)) return false;
    *out = binding_number(entry, binding, repeat_i, el);
    return true;
}

/* A state key's memoised number, read in line (the hit of lumis_state_num), or false when the memo cannot say. @req UI-84 */
/* @cost O(len) per call; len <= 40, a decimal's digits (lumiv_number) */
static inline bool ctx_memo_num(const ctx_t *c, const lumis_pm_t *pm, bool local, bool *found, float *v)
{
#ifdef LUMILANG_READ_TRACE
    (void) c; (void) pm; (void) local; (void) found; (void) v;
    return false;
#else
    const luminode_doc_t *ld = local_doc();
    if (!pm || !lumiv_ok(c->state) || pm->ep != lumis_read_epoch(c->state.d, ld) || pm->loc != local) return false;
    lumiv_t node = lumis_memo_node(pm, c->state, ld);
    if (s_value_node) *s_value_node = node;
    *found = lumiv_is_num(node);
    *v = *found ? lumiv_number(node) : 0.0f;
    return true;
#endif
}

/* What a key's answer hangs on beside the state: the outer repeat's index, or this instance (a slot, a param). A lookup
 * ORs it in, so a repeat's instances share the keys that hang on neither. */
enum { KEY_BY_OUTER = 1, KEY_BY_INSTANCE = 2, KEY_UNTRACED = 4 };   /* KEY_UNTRACED: a held read made while no trace ran, so what it read is not known */
static uint8_t s_key_by;

/* The lookup a build's or a patch's own `ctx_t` resolves a value's key against, read in scope `s`: a shapes group's
 * outer repeat index, a param, this instance's repeat.binding slot, a shapes binding, then the state (lumis_state). A
 * binding name is local only where it is declared. `tx`: the kept program `name` is a key of, whose params memoise per
 * scope; else NULL. False when the key is no number. @req UI-43 @req UI-51 @req UI-58 @req UI-59 */
/* @cost O(1) per lookup; bounded: per-node members and one memo probe run */
static bool ctx_lookup_in(const ctx_t *c, uint16_t s, const char *name, unsigned len, float *out, const value_code_t *tx)
{
    bool total, found = false;
    double group;
    if (outer_name(c->doc, c->outer_as, name, len, &total))   /* hides any other name */
        return s_key_by |= KEY_BY_OUTER, *out = number_of_int(total ? c->outer_total : c->outer_i), true;
    lumis_pm_t *pm = tx ? lumis_pm_slot(c->scopes, tx, s, name) : NULL;
    if ((!pm || pm->st != 2) && expr_param(c, s, name, len, out, &found, pm)) return s_key_by |= KEY_BY_INSTANCE, found;   /* st 2: known not a param */
    bool local = false;
    if (c->in_repeat && lumiv_ok(c->repeat_binding)) {
        if (repeat_binding_number(c->repeat_binding, c->repeat_i, c->state, c->scopes, name, len, out)) return s_key_by |= KEY_BY_INSTANCE, true;
        local = lumiv_ok(lumiv_get_name(c->repeat_binding, name, len));
        if (local) s_key_by |= KEY_BY_INSTANCE;
    }
    if (ctx_group_local(c, s) && group_bind_lookup(c, name, len, &group)) return *out = number_of_double(group), true;
    if (ctx_memo_num(c, pm, local, &found, out)) {
        if (s_tr_g) s_trace_key_read(s, name, len, local);   /* answered without a key read */
        if (keys_noting()) lumis_memo_note(pm, c->scopes, s, name, len, local);
        return found;
    }
    return lumis_state_num(c->state, c->scopes, s, name, len, local, pm, out);
}

typedef struct { const ctx_t *c; uint16_t s; const value_code_t *tx; } value_user_t;

/* Texts a read must outlive while its evaluation runs, an escaped state text decoded or a parameter's value: taken from
 * the start again by each outermost evaluation, a text past the room cut on a whole character. */
static char s_value_room[256];
static uint16_t s_value_used;

/* @cost O(n) per text; n <= 256 (the room) */
static const char *value_room_put(const char *s, unsigned *n)
{
    unsigned k = (unsigned) utf8_cut_length(s, *n, sizeof s_value_room - s_value_used);
    char *t = s_value_room + s_value_used;
    memcpy(t, s, k);
    s_value_used = (uint16_t) (s_value_used + k);
    *n = k;
    return t;
}

/* A repeat's loop reads one value per instance: what does not move between them, the compile and the keys' numbers, is
 * read by the first and held for the rest of the group's pass, in which neither the state nor the clock moves. */
#define VALUE_HOISTS 16u   /* a power of two: a value's node handle picks its place */
#define VALUE_HOIST_KEYS 4u
typedef struct {
    uint16_t node, scope;      /* the value's; node 0: free */
    uint8_t outer, names;      /* the outer index its keys read, if `by` says so; the `binding` names they read */
    uint8_t by;                /* KEY_BY_* and KEY_UNTRACED; KEY_BY_INSTANCE: its keys are read each time */
    const value_code_t *code;
    uint32_t traced;           /* s_tr_bits of its keys */
    uint32_t key[VALUE_HOIST_KEYS];
} value_hoisted_t;
/* A shape's sides as found in its node or classes, unless a condition may swap in a class that states one (`by_instance`). */
#define SIZE_HOISTS 8u
typedef struct { uint16_t node, side[2], scope[2]; bool by_instance; } size_hoisted_t;
typedef struct value_hoist { value_hoisted_t value[VALUE_HOISTS]; size_hoisted_t size[SIZE_HOISTS]; } value_hoist_t;
_Static_assert((VALUE_HOISTS & (VALUE_HOISTS - 1u)) == 0 && (SIZE_HOISTS & (SIZE_HOISTS - 1u)) == 0, "a handle's low bits pick the place");

/* `code`'s keys for an evaluation of `v` in `x`: the ones held for the repeat, else read into `own`, and held if every
 * instance reads the same. What they read is noted for the group's trace either way. */
/* @cost O(keys) per read; keys <= VALUE_KEYS (8) */
static const uint32_t *value_hoist_keys(const ctx_t *c, value_hoisted_t *held, const value_code_t *code, value_context_t *x, uint32_t *own)
{
    if (held->by & KEY_BY_INSTANCE) return value_keys_take(code, x, own), own;
    uint32_t *keys = value_code_names(code) <= VALUE_HOIST_KEYS ? held->key : own;
    if (!held->code || ((held->by & KEY_BY_OUTER) && held->outer != c->outer_i) || ((held->by & KEY_UNTRACED) && s_tr_g)) {
        uint32_t traced = s_tr_bits;
        uint8_t names = s_names_read;
        s_tr_bits = s_names_read = s_key_by = 0;
        value_keys_take(code, x, keys);
        held->code = code, held->outer = c->outer_i, held->traced = s_tr_bits, held->names = s_names_read;
        held->by = keys == own || x->texts ? KEY_BY_INSTANCE : s_tr_g ? s_key_by : s_key_by | KEY_UNTRACED;   /* a text is held by this evaluation alone */
        s_tr_bits |= traced, s_names_read |= names;
        return keys;
    }
    s_tr_bits |= held->traced, s_names_read |= held->names;
    return keys;
}

/* `v`'s place in the group's pass, its own or taken over; NULL where nothing is held: no repeat, or a value inside another's. */
static value_hoisted_t *value_hoist_place(const ctx_t *c, lumiv_t v)
{
#ifdef LUMILANG_READ_TRACE
    return NULL;   /* the trace lists every read */
#endif
    if (!LUMILANG_SHAPES || !c->hoist || !c->in_repeat || s_value_depth) return NULL;
    value_hoisted_t *held = &c->hoist->value[v.h & (VALUE_HOISTS - 1u)];
    if (held->node != v.h || held->scope != v.s) *held = (value_hoisted_t) { .node = v.h, .scope = v.s };
    return held;
}

/* `v`'s value read with `x`'s line, its keys through `lookup` reading `user` (`v`'s context and scope when NULL); false when it does not compile, logged at the 1st, 2nd, 4th, ..., `*out` the text as written, or when it is a param's
 * text past the bounds above, `*out` absent. `*reads`: it reads the state or the clock, so a patch reads it again. */
/* @cost O(program) per read; program <= VALUE_PROGRAM_MAX bytes, keys <= VALUE_KEYS; the compile is kept (expr_compiled); bounded: a program runs once */
static bool value_read(const ctx_t *c, lumiv_t v, int32_t i, int32_t total, value_context_t *x, value_result_t *out, bool *reads,
                       value_lookup_fn lookup, void *user)
{
    static unsigned s_refused, s_unread;
    if (!c->in_repeat) lumis_counted(c->scopes, lumiv_scope(v), &i, &total);   /* read in a copy: its own numbers, UI-58 */
    if (!s_value_depth) s_parameter_reads = LUMIS_PARAMETER_READS;
    else if (s_value_depth > LUMIS_EXPR_DEPTH || !parameter_read_take()) {
        s_unread++;
        if (!(s_unread & (s_unread - 1))) LUMILOG(W, 230, "a param past %d nested or %d reads in one value reads as absent", LUMIS_EXPR_DEPTH, LUMIS_PARAMETER_READS);
        *out = (value_result_t) { .chars = "", .is_text = 1, .absent = 1 };
        return false;
    }
    value_code_t *scratch = NULL;
    value_hoisted_t *held = value_hoist_place(c, v);
    const value_code_t *code = held && held->code ? held->code : expr_compiled(c, v, &scratch);
    if (!code) {
        unsigned len = 0;
        const char *src = lumis_expr_text(v, &len);
        s_refused++;
        if (!(s_refused & (s_refused - 1))) LUMILOG(W, 190, "a value that does not compile shows as written: %.*s", (int) len, src);
        *out = (value_result_t) { .chars = src, .length = (uint16_t) len, .is_text = 1 };
        return false;
    }
    value_user_t own = { c, v.s, code == scratch ? NULL : code };   /* a kept compile memoises its keys */
    x->index = i, x->total = total, x->uptime = c->tick, x->named = NULL;
    x->lookup = lookup, x->user = user ? user : &own;
    if (!s_value_depth++) s_value_used = 0;   /* the outermost read takes the room from its start */
    s_value_transient += code == scratch;
    uint32_t own_keys[VALUE_KEYS];
    const uint32_t *keys = own_keys;
    value_open(x);
    if (held && !scratch) keys = value_hoist_keys(c, held, code, x, own_keys);
    else value_keys_take(code, x, own_keys);
    value_result_of(code, x, keys, out);
    s_value_depth--;
    if (reads) *reads = value_code_ticks(code) || expr_reads_in(c, code, v.s, 0) != 0;
    s_value_transient -= code == scratch;
    value_free(scratch);
    return true;
}

/* The class `nm` names where value `v` was written: its component's own, else the document's. */
/* @cost O(keys) per name; keys = a styles object's names */
static lumiv_t class_by_name(const ctx_t *c, lumiv_t v, const char *nm, unsigned len)
{
    const lumilang_scopes_t *t = c->scopes;
    uint16_t s = v.s < t->n ? lumis_owner(t->s, v.s) : 0;
    lumiv_t own = s && t->s[s].classes ? class_get_text(lumiv_of(v.d, t->s[s].classes), nm, len) : lumiv_none();
    return lumiv_ok(own) ? own.s = v.s, own : class_get_text(c->styles, nm, len);
}

/* A literal, or a {"$": key} binding or a value string of one key (binding_key()); a "." key reads the `each` item, and
 * outside a template resolves to nothing, logged as a document error; a key
 * naming an entry of the enclosing repeat's `binding` reads its array at `i`.
 * WHERE THE TWO DOCUMENTS MEET: every lookup returns a node of the STATE.
 * @req DEV-3 @req UI-51 */
/* @cost O(keys) per call; keys = a state object's names (turntable 22) */
static lumiv_t bound(const ctx_t *c, lumiv_t v)
{
    unsigned len;
    const char *k = binding_key(v, &len);
    if (!k) return v;
    if (len && k[0] == '.') {
        if (!lumiv_ok(c->scope)) {
            LUMILOG(W, 51, "binding '%.*s' outside an each: nothing to read",
                     (int) len, k);
            return lumiv_none();
        }
        return lumiv_get_name(c->scope, k + 1, len - 1);
    }
    lumiv_t entry, el = ctx_binding_el(c, k, len, &entry);
    double bound_value;
    if (lumiv_ok(entry)) return el;   /* absent -> caller keeps its default */
    return lumis_state(c->state, c->scopes, v.s, k, len, ctx_group_local(c, v.s) && group_bind_lookup(c, k, len, &bound_value));
}
