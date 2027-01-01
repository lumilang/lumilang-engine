#pragma once
/* What a load must find free before it starts, and the limits a build holds itself to. A part of lumilang.c. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* ----------------------------------------------------------------- room --- */

static bool is_word(char ch) { return is_digit(ch) || ch == '_' || ch == '.' || ((ch | 32) >= 'a' && (ch | 32) <= 'z'); }

/* @cost O(len) per call; len <= 200 (a `hidden` expression's text) */
static const char *spaces(const char *s, const char *end)
{
    while (s < end && *s == ' ') s++;
    return s;
}

/* `[-]digits` to the end, at most six digits. */
/* @cost O(len) per call; at most six digits, then spaces() over the rest, len <= 200 */
static bool page_n(const char *s, const char *end, long *out)
{
    bool neg = s < end && *s == '-';
    unsigned digits = 0;
    long n = 0;
    for (s += neg; s < end && is_digit(*s) && digits < 6; s++, digits++) n = n * 10 + (*s - '0');
    *out = neg ? -n : n;
    return digits && spaces(s, end) == end;
}

/* The `hidden` value of a node that may be a page: no `when`, not a repeat. */
static lumiv_t page_hidden(lumiv_t node)
{
    if (!lumiv_is_obj(node) || lumiv_ok(lumiv_get(node, LUMIK_WHEN))) return lumiv_none();
    lumiv_t t = lumiv_get(node, LUMIK_TYPE);
    if (lumiv_is_str(t) && lumiv_vocab(t) == LUMIVV_REPEAT) return lumiv_none();
    return lumiv_get(node, LUMIK_HIDDEN);
}

/* A page: `hidden: {"expr": "KEY != N"}` and no `when`, shown only while KEY is N, so siblings on one
 * KEY with a different N each show one at a time (page_t: lumilang_build.inc). lumilangcheck's pageOf()
 * reads the same. @req CAP-1 */
/* @cost O(len) per call; len <= 200 (a `hidden` expression's text) */
static bool page_of(lumiv_t node, page_t *pg)
{
    lumiv_t hidden = page_hidden(node);
    unsigned len = 0;
    const char *s = lumiv_is_bound(hidden) ? lumis_expr_text(hidden, &len) : NULL;
    if (!s) return false;
    const char *end = s + len;
    if (len > 1 && *s == '{' && end[-1] == '}') s++, end--;   /* a value string: its one expression @req FMT-29 */
    pg->key = s = spaces(s, end);
    while (s < end && is_word(*s)) s++;
    pg->len = (unsigned) (s - pg->key);
    s = spaces(s, end);
    if (!pg->len || is_digit(*pg->key) || end - s < 2 || s[0] != '!' || s[1] != '=') return false;
    return page_n(spaces(s + 2, end), end, &pg->n);
}

static int s_max_nodes;

void lumilang_set_max_nodes(int n)
{
    s_max_nodes = clampi(n, 0, LUMILANG_RECORDS_MAX_NODES);
}

int lumilang_max_nodes(void)
{
    /* The most records one tree indexes, lowered by a test: a format limit the build holds (tree_record_add()), never
     * a memory figure. @req CAP-1 @req UI-157 */
    return s_max_nodes > 0 ? s_max_nodes : LUMILANG_RECORDS_MAX_NODES;
}

/* The pool a screen's own blocks take, the same for every document: the corpus' largest hold plus 1/8 (812 B wasm32,
 * 1,336 B host). @req CAP-1 @req UI-157 */
#define LUMILANG_RECORDS_POOL_BYTES LUMILANG_BYTES(928, 1504)
/* An `ease` keeps one LVGL animation in the pool while it sweeps: lv_anim_start()'s list node, lv_anim_t (136 B on the
 * 64-bit host, 96 B on esp32c3 and esp32s3), two links and the pool's block header. @req CAP-1 @req UI-49 */
#define LUMILANG_EASE_POOL_BYTES LUMILANG_BYTES(108, 160)
/* The pool any screen may come to hold: its own blocks and every ease slot sweeping at once, whatever the document. */
#define LUMILANG_SCREEN_POOL_BYTES (LUMILANG_RECORDS_POOL_BYTES + LUMILANG_EASE_SLOTS * LUMILANG_EASE_POOL_BYTES)
/* What a load must find free in the pool: that, and the headroom the frame draws in. */
#define LUMILANG_LOAD_POOL_BYTES (LUMILANG_SCREEN_POOL_BYTES + LUMILANG_POOL_RESERVE)

bool lv_draw_sw_mask_reclaim(void);   /* patch 0007 */

/* The pool's free bytes; with `want` short, after the corner circles no draw holds went, and the icon store gave back what it keeps there (UI-71). */
/* @cost O(blocks) per call; blocks = the pool's, walked by lv_mem_monitor() */
static size_t pool_free(size_t want)
{
    lv_mem_monitor_t memory;
    lv_mem_monitor(&memory);
    while (want > memory.free_size && lv_draw_sw_mask_reclaim()) lv_mem_monitor(&memory);
    if (want > memory.free_size && icons_reclaim(want - memory.free_size)) lv_mem_monitor(&memory);
    return memory.free_size;
}

/* @cost O(blocks) per call; as pool_free */
int lumilang_fit_nodes(void)
{
    return pool_free(LUMILANG_LOAD_POOL_BYTES) >= LUMILANG_LOAD_POOL_BYTES ? lumilang_max_nodes() : 0;
}

/* The document pool_room() last refused: the same one is not built again until the pool has the room, so a state
 * that moves every second does not rebuild and refuse it every second. @req CAP-1 */
static uint64_t s_refused_fingerprint;
/* @cost O(blocks) per load of the document last refused; as pool_free */
static bool refused_again(uint64_t fingerprint)
{
    return fingerprint && fingerprint == s_refused_fingerprint && pool_free(LUMILANG_LOAD_POOL_BYTES) < LUMILANG_LOAD_POOL_BYTES;
}

/* The screen that was up is being built again after its replacement was refused (restore_screen()). */
static bool s_restoring;

/* A screen put back is not asked: it takes the blocks it held until this load began, so a refusal never costs the screen. @req CAP-1 */
/* @cost O(blocks) per load; as pool_free */
static lumilang_err_t pool_room(const parsed_t *parsed)
{
    if (s_restoring) return LUMILANG_OK;
    size_t free_now = pool_free(LUMILANG_LOAD_POOL_BYTES);
    if (free_now < LUMILANG_LOAD_POOL_BYTES) {
        LUMILOG(E, 241, "refusing the document: a load needs %u B of pool, %u B free (%u B of it reserved). "
                     "The screen stays.",
             (unsigned) LUMILANG_LOAD_POOL_BYTES, (unsigned) free_now, (unsigned) LUMILANG_POOL_RESERVE);
        s_refused_fingerprint = parsed->doc_fingerprint;
        return LUMILANG_ERR_NO_MEM;
    }
    if (parsed->doc_fingerprint == s_refused_fingerprint) s_refused_fingerprint = 0;   /* not the screen restored after it */
    return LUMILANG_OK;
}
