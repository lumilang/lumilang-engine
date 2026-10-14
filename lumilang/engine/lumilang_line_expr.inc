/* A `line`'s point expressions: unit desugar, name classes, lookup, apply. A part of lumilang.c. */
#ifndef LUMILANG_AMALGAMATION
#error "lumilang_line_expr.inc is a part of lumilang.c, not a unit of its own"
#endif

/* The names one line_pt_expr_apply() pass resolved: its points read them through one lookup, so a name is classified
 * and resolved once a line, not once a point. Keyed by lumiexpr_name()'s pointer, one per name id. */
#define PT_NAMES_MEMO 8   /* names a line reads: 1-3 on 1,022 example lines, 8 at most (instrument_ais); past it, per point */
typedef struct {
    const char *nm[PT_NAMES_MEMO];
    double v[PT_NAMES_MEMO];
    int8_t res[PT_NAMES_MEMO];   /* its reserved name (PT_VW..), read per point; -1: resolved, in v[] */
    bool found[PT_NAMES_MEMO];
    uint8_t n;
} pt_names_t;

/* What a resolver sees: this coordinate's box and axis, the tick, and the caller's own lookup. */
typedef struct {
    int32_t box_w, box_h;
    uint8_t axis;              /* 0 = x, 1 = y */
    uint32_t tick, period_ms;  /* `progress` = (tick % period_ms) / period_ms; 0 with no period */
    lumiexpr_lookup_fn inner;
    void *inner_user;
    const lumiexpr_t *tx;         /* the expression being evaluated: a ctx_t lookup memoises its names through it */
    pt_names_t *names;         /* this pass's resolved names, NULL for none */
} pt_expr_lookup_ctx_t;

/* Names an expression resolves itself, checked before any state key. The first four read the
 * box (a resize re-evaluates); `progress` reads the tick (every frame). @req UI-43 @req UI-44 */
enum { PT_VW, PT_VH, PT_MM, PT_PCT, PT_PROGRESS, PT_N_RESERVED };
static const char *const PT_EXPR_RESERVED[PT_N_RESERVED] = { "vw", "vh", "mm", "pct", "progress" };

/* @cost O(1) per call; bounded: the reserved-name table is fixed */
static int pt_expr_reserved(const char *name, unsigned len)
{
    int k = PT_N_RESERVED;
    while (--k >= 0 && (strncmp(PT_EXPR_RESERVED[k], name, len) || PT_EXPR_RESERVED[k][len])) {}
    return k;
}

_Static_assert(PT_VW == 0 && PT_VH == 1, "pt_expr_reserved_value() compares PT_VW/PT_VH with the axis (0 = x, 1 = y)");

static double pt_expr_reserved_value(int k, const pt_expr_lookup_ctx_t *lc)
{
    int32_t own = lc->axis ? lc->box_h : lc->box_w;
    switch (k) {
    case PT_VW:
    case PT_VH:  /* the other axis's size as percent of this one; 1 on its own axis */
        if (k == lc->axis) return 1.0;
        return own > 0 ? (double) (k ? lc->box_h : lc->box_w) / own : 0.0;
    case PT_MM:  return own > 0 ? (double) mm_to_px(1.0, lc->axis ? LENGTH_Y : LENGTH_X) * 100.0 / own : 0.0;
    case PT_PCT: return 1.0;  /* `N%` is N itself, not UI-42's global n/100 */
    default:     return lc->period_ms > 0 ? (double) (lc->tick % lc->period_ms) / (double) lc->period_ms : 0.0;
    }
}

/* The names `e` mentions: bit k for reserved name k, bit PT_N_RESERVED for a state key. */
/* @cost O(xnames) per call; xnames <= 8 */
static unsigned line_pt_expr_names(const lumiexpr_t *e)
{
    unsigned names = 0;
    for (uint8_t k = 0; k < e->n_names; k++) {
        unsigned len = 0;
        const char *name = lumiexpr_name(e, k, &len);
        int r = pt_expr_reserved(name, len);
        names |= 1u << (r < 0 ? PT_N_RESERVED : r);
    }
    return names;
}

/* What re-evaluates a run: a box name is the resize trigger (UI-43 #6); a state key or
 * `progress` is a state patch or a tick, so a run with no literal `tick` is not frozen (UI-44). */
#define PT_NAMES_BOX   ((1u << PT_PROGRESS) - 1u)
#define PT_NAMES_STATE (1u << PT_PROGRESS | 1u << PT_N_RESERVED)

/* Desugar's unit suffixes and what each becomes; `%` is the only one that is not its own name. @req UI-43 */
static const struct { const char *suf; unsigned suf_len; const char *ident; } PXD_SUFFIXES[] = {
    { "mm", 2, "mm" }, { "vw", 2, "vw" }, { "vh", 2, "vh" }, { "%", 1, "pct" },
};
#define PXD_N_SUFFIXES (sizeof(PXD_SUFFIXES) / sizeof(PXD_SUFFIXES[0]))

/* `src[i]`'s adjacent unit suffix, if any (no whitespace - lumiexpr_parse_number()'s
 * own adjacency rule) - the matched entry's `ident`, or NULL, with `i`
 * advanced past what matched. @req UI-43 */
static const char *points_expr_match_suffix(const char *src, unsigned len, unsigned *i_io)
{
    unsigned i = *i_io;
    const char *ident = NULL;
    for (unsigned k = 0; !ident && k < PXD_N_SUFFIXES; k++) {
        unsigned sl = PXD_SUFFIXES[k].suf_len;
        if (i + sl <= len && !memcmp(&src[i], PXD_SUFFIXES[k].suf, sl)) {
            *i_io = i + sl;
            ident = PXD_SUFFIXES[k].ident;
        }
    }
    return ident;
}

/* The desugar's output buffer; `ok` drops when it is too small for what was written and the NUL. */
typedef struct { char *p; unsigned n, cap; bool ok; } pxd_out_t;

static void pxd_write(pxd_out_t *o, const char *s, unsigned n)
{
    if (o->n + n >= o->cap) {
        o->ok = false;
        return;
    }
    memcpy(&o->p[o->n], s, n);
    o->n += n;
}

/* The index after the digits of `p` that start at `i`, stopping at `end`. */
/* @cost O(len) per call; len <= 200 (an expression's source) */
static unsigned pxd_skip_digits(const char *p, unsigned end, unsigned i)
{
    while (i < end && lumiexpr_is_digit(p[i])) i++;
    return i;
}

/* One numeral at `text[*pos]`, plus an adjacent unit suffix - emits
 * `(N*ident)` when one matched, else the numeral unchanged. @req UI-43 */
/* @cost O(len) per call; len <= 200 */
static void points_expr_desugar_number(pxd_out_t *out, const char *text, unsigned tlen, unsigned *pos)
{
    unsigned i = *pos, nstart = i;
    i = pxd_skip_digits(text, tlen, i);
    if (i < tlen && text[i] == '.') i = pxd_skip_digits(text, tlen, i + 1);
    unsigned nend = i;
    const char *ident = points_expr_match_suffix(text, tlen, &i);
    if (ident) pxd_write(out, "(", 1);
    pxd_write(out, &text[nstart], nend - nstart);
    if (ident) {
        pxd_write(out, "*", 1);
        pxd_write(out, ident, (unsigned) strlen(ident));
        pxd_write(out, ")", 1);
    }
    *pos = i;
}

/* `N%`/`Nmm`/`Nvw`/`Nvh` to `(N*pct)` etc. before lumiexpr sees the source; identifiers are copied
 * untouched, an unknown suffix is lumiexpr's to refuse; false when `out_cap` is too small. @req UI-43 */
/* @cost O(len) per build; len <= 200; bounded: the inner scan advances the same cursor */
static bool points_expr_desugar(const char *src, unsigned len, char *out, unsigned out_cap)
{
    pxd_out_t o = { out, 0, out_cap, out_cap > 0 };
    unsigned i = 0;
    while (i < len) {
        unsigned start = i;
        if (lumiexpr_is_alpha(src[i])) {
            while (i < len && lumiexpr_is_alnum(src[i])) i++;
            pxd_write(&o, &src[start], i - start);
        } else if (lumiexpr_is_digit(src[i])) {
            points_expr_desugar_number(&o, src, len, &i);
        } else {
            pxd_write(&o, &src[i++], 1);
        }
    }
    if (o.ok) out[o.n] = '\0';
    return o.ok;
}

static uint32_t s_point_evals;   /* test-only: lumilang_eval_debug_counts() */

/* `name` through the caller's own lookup, the reserved names aside. */
/* @cost O(1) per lookup; bounded: as ctx_lookup_in */
static double pt_expr_inner(const pt_expr_lookup_ctx_t *lc, const char *name, unsigned len, bool *found)
{
    if (lc->inner == ctx_expr_lookup) {   /* @req UI-84: the name memo, as a table expression's */
        const ctx_t *c = (const ctx_t *) lc->inner_user;
        return ctx_lookup_in(c, c->fs, name, len, found, lc->tx);
    }
    if (lc->inner) return lc->inner(lc->inner_user, name, len, found);
    *found = false;
    return 0.0;
}

/* @cost O(1) per lookup; bounded: the reserved-name table and PT_NAMES_MEMO are fixed */
static double pt_expr_lookup(void *user, const char *name, unsigned len, bool *found)
{
    const pt_expr_lookup_ctx_t *lc = user;
    pt_names_t *m = lc->names;
    uint8_t k = 0;
    while (m && k < m->n && m->nm[k] != name) k++;
    bool hit = m && k < m->n;
    int r = hit ? m->res[k] : pt_expr_reserved(name, len);
    if (hit && r < 0) {
        *found = m->found[k];
        return m->v[k];
    }
    double v;
    if (r >= 0) {
        *found = true;
        v = pt_expr_reserved_value(r, lc);
    } else {
        v = pt_expr_inner(lc, name, len, found);
    }
    if (m && !hit && k < PT_NAMES_MEMO) {
        m->nm[k] = name;
        m->res[k] = (int8_t) r;
        m->v[k] = v;
        m->found[k] = *found;
        m->n++;
    }
    return v;
}

/* Clamped into its coordinate's range: 0-100, a polar radius 0-50, an angle only finite. */
static double line_pt_clamp(bool polar, uint8_t coord, double v)
{
    if (polar && coord) return isfinite(v) ? v : 0.0;
    v = line_pt_clamp_pct(v);
    return polar && v > 50.0 ? 50.0 : v;
}

/* One coordinate of point `idx` into src[], clamped as line_pt_clamp() does (src[] is float, so clamping it is the
 * same). @req UI-50 */
static void line_pt_put(line_draw_t *ld, uint8_t idx, uint8_t coord, lumiexpr_num_t v)
{
    bool polar = ld->polar >> idx & 1u;
    if (!(polar && coord)) {
        v = !(v >= 0) ? 0 : !(v <= 100) ? 100 : v;
        if (polar && v > 50) v = 50;
    }
    line_src(ld)[2 * idx + coord] = isfinite(v) ? (float) v : 0.0f;
}

/* line_pt_expr_apply()'s lookup for the tick and resize triggers: `ld`'s repeat identity stands in for the ctx_t. */
/* @cost O(1) per lookup; bounded: per-node members */
static double line_pt_expr_tick_lookup(void *user, const char *name, unsigned len, bool *found)
{
    const line_draw_t *ld = (const line_draw_t *) user;
    return lumilang_live_state_lookup(ld->repeat_binding, ld->repeat_i, name, len, found);
}

/* Recompute every dynamic point run this line has, into `ld->pt[]` - the
 * same array line_draw_cb() strokes/fills. `count == 1`: `i`/`total` are
 * the point's own absolute index/`ld->n` (UI-41's window-blinds
 * precedent); a `repeat` block's own run: `[0, count)`/`count`. Returns
 * true if any point moved - anim_apply()'s 4.2x arc guard
 * (lumilang_motion.inc) for the same reason: most frames round to pixels already on
 * screen, and invalidating is the expensive part. @req UI-43 */
/* @cost O(ptx x instr + names) per patch; ptx = a line's point expressions (<= 2 x 32), instr <= 64, names <= 8 looked up once a line; bounded: a pass evaluates each point expression once */
static bool line_pt_expr_apply(line_draw_t *ld, int32_t w, int32_t h,
                               uint32_t tick, lumiexpr_lookup_fn lookup, void *user)
{
    bool eased_only = s_ease_mode == EASE_FRAME && w == ld->applied_w && h == ld->applied_h;
    ld->applied_w = w;
    ld->applied_h = h;
    pt_names_t names;
    names.n = 0;
    for (uint8_t k = 0; k < ld->n_pt_expr; k++) {
        line_pt_expr_t *pe = &ld->pt_expr[k];
        if (eased_only && !pe->eased) continue;
        pt_expr_lookup_ctx_t lc = { .box_w = w, .box_h = h, .axis = pe->coord,
                                    .tick = tick, .period_ms = pe->period_ms, .inner = lookup,
                                    .inner_user = user, .tx = &pe->pool->expr, .names = &names };
        uint8_t n = pe->count ? pe->count : 1;
        for (uint8_t j = 0; j < n; j++) {
            int32_t i = (n == 1) ? pe->pt_idx : j;
            int32_t total = (n == 1) ? ld->n : n;
            lumiexpr_num_t v = lumiexpr_eval_num(&pe->pool->expr, i, total, tick, pt_expr_lookup, &lc);
            s_point_evals++;
            line_pt_put(ld, (uint8_t) (pe->pt_idx + j), pe->coord, v);
        }
    }
    /* Every point, as the box stands now - not only the ones whose source moved. */
    return line_project(ld, w, h, s_pixel_aspect);
}
