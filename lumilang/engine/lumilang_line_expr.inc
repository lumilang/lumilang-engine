/* A `line`'s point expressions: unit desugar, name classes, lookup, apply. A part of lumilang.c. */
#ifndef LUMILANG_AMALGAMATION
#error "lumilang_line_expr.inc is a part of lumilang.c, not a unit of its own"
#endif

/* Names an expression resolves itself, checked before any state key. The first four read the
 * box (a resize re-evaluates); `progress` reads the tick (every frame). @req UI-43 @req UI-44 */
enum { PT_VW, PT_VH, PT_MM, PT_PCT, PT_PROGRESS, PT_N_RESERVED };
static const char *const PT_EXPR_RESERVED[PT_N_RESERVED] = { "vw", "vh", "mm", "pct", "progress" };

/* The names one line_pt_expr_apply() pass read, as the Q16 numbers the evaluator runs on: a name is classified and read
 * once a line (a box name once an axis), not once a point. Keyed by lumiexpr_name()'s pointer, one per name id. */
#define POINT_NAMES_MEMO 8   /* names a line reads: 1-3 on 1,022 example lines, 8 at most (instrument_ais); past it, per expression */
#define POINT_ANY_AXIS 2     /* an entry both axes read: a state key or `pct` */
typedef struct {
    const char *nm[POINT_NAMES_MEMO];
    q16_t raw[POINT_NAMES_MEMO];      /* a state key absent is 0 */
    uint8_t axis[POINT_NAMES_MEMO];   /* the axis a box name was read for, or POINT_ANY_AXIS */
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
} pt_expr_lookup_ctx_t;

/* @cost O(1) per call; bounded: the reserved-name table is fixed */
static int pt_expr_reserved(const char *name, unsigned len)
{
    int k = PT_N_RESERVED;
    while (--k >= 0 && (strncmp(PT_EXPR_RESERVED[k], name, len) || PT_EXPR_RESERVED[k][len])) {}
    return k;
}

_Static_assert(PT_VW == 0 && PT_VH == 1, "reserved_name_number() compares PT_VW/PT_VH with the axis (0 = x, 1 = y)");

/* A reserved name's number in Q16: its exact quotient rounded once by the evaluator's own `/`, to nearest and ties to
 * even, as q16_of_double() rounded the double the name was before. */
/* @cost O(1) per call */
static q16_t reserved_name_number(int reserved, const pt_expr_lookup_ctx_t *context)
{
    int64_t numerator, divisor = context->axis ? context->box_h : context->box_w;
    switch (reserved) {
    case PT_VW:
    case PT_VH:  /* the other axis's size as percent of this one; 1 on its own axis */
        if (reserved == context->axis) return Q16_ONE;
        numerator = reserved ? context->box_h : context->box_w;
        break;
    case PT_MM:  numerator = (int64_t) mm_milli_px(1000) * 100; break;
    case PT_PCT: return Q16_ONE;  /* `N%` is N itself, not UI-42's global n/100 */
    default:
        divisor = context->period_ms;
        numerator = divisor ? context->tick % context->period_ms : 0;
        break;
    }
    /* q16_divide() written out: a third caller of it makes -Os outline it from lumiexpr_run() */
    uint64_t top = q16_magnitude(numerator) << 16;
    return divisor > 0 ? q16_divide_wide(top >> 48, top << 16, (uint64_t) divisor << 16, numerator < 0) : 0;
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

/* A point expression's name at a build: a reserved name's Q16 number, else the caller's own lookup. */
/* @cost O(1) per lookup; bounded: the reserved-name table is fixed */
static double pt_expr_lookup(void *user, const char *name, unsigned len, bool *found)
{
    const pt_expr_lookup_ctx_t *lc = user;
    int reserved = pt_expr_reserved(name, len);
    if (reserved < 0) return pt_expr_inner(lc, name, len, found);
    *found = true;
    return q16_to_double(reserved_name_number(reserved, lc));
}

/* Name `name_index` of `expression` as the evaluator reads it, in Q16: a reserved name from the box or the tick, else a
 * state key through the caller's lookup, absent as 0; kept in `memo` but for `progress`, whose period is its own. */
/* @cost O(1) per call; bounded: POINT_NAMES_MEMO and the reserved-name table are fixed */
static q16_t point_name_number(const lumiexpr_t *expression, uint8_t name_index, const pt_expr_lookup_ctx_t *context,
                               pt_names_t *memo)
{
    unsigned length = 0;
    const char *name = lumiexpr_name(expression, name_index, &length);
    for (uint8_t at = 0; at < memo->n; at++)
        if (memo->nm[at] == name && (memo->axis[at] == POINT_ANY_AXIS || memo->axis[at] == context->axis))
            return memo->raw[at];
    int reserved = pt_expr_reserved(name, length);
    bool found = reserved >= 0;
    q16_t raw = found ? reserved_name_number(reserved, context) : q16_of_double(pt_expr_inner(context, name, length, &found));
    if (!found) raw = 0;
    if (reserved != PT_PROGRESS && memo->n < POINT_NAMES_MEMO) {
        memo->nm[memo->n] = name;
        memo->raw[memo->n] = raw;
        memo->axis[memo->n++] = reserved >= 0 && reserved < PT_PCT ? context->axis : POINT_ANY_AXIS;
    }
    return raw;
}

/* `expression`'s names into `named`. */
/* @cost O(xnames) per expression; xnames <= 8 (LUMIEXPR_MAX_NAMES) */
static void point_names_read(const lumiexpr_t *expression, const pt_expr_lookup_ctx_t *context, pt_names_t *memo,
                             q16_t *named)
{
    for (uint8_t name_index = 0; name_index < expression->n_names; name_index++)
        named[name_index] = point_name_number(expression, name_index, context, memo);
}

/* The outermost read, as lumiexpr_read_names_outer(): it holds the state keys read, so each is read once. Out of line,
 * so line_pt_expr_apply()'s frame does not carry them. @req UI-58 */
/* @cost O(xnames) per expression; xnames <= 8 (LUMIEXPR_MAX_NAMES) */
static __attribute__((noinline)) void point_names_read_outermost(const lumiexpr_t *expression,
                                                                 const pt_expr_lookup_ctx_t *context, pt_names_t *memo,
                                                                 q16_t *named)
{
    lumis_xr_t keys_read;
    keys_read.n = keys_read.used = 0;
    s_xr = &keys_read;
    point_names_read(expression, context, memo, named);
    s_xr = NULL;
}

/* Clamped into its coordinate's range: 0-100, a polar radius 0-50, an angle only finite. */
static double line_pt_clamp(bool polar, uint8_t coord, double v)
{
    if (polar && coord) return isfinite(v) ? v : 0.0;
    v = line_pt_clamp_pct(v);
    return polar && v > 50.0 ? 50.0 : v;
}

/* Coordinate `at` of src[], already clamped. Out of line: a third caller of line_src() made -Os outline it from
 * line_project(), every line's projection. */
static __attribute__((noinline)) void line_point_set(line_draw_t *line, unsigned at, float value)
{
    line_src(line)[at] = value;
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
    line_point_set(ld, 2u * idx + coord, isfinite(v) ? (float) v : 0.0f);
}

/* line_pt_put() of an evaluation's Q16 number: the clamp is made on the integer (0-100 and 50 are exact in float), then one
 * conversion. */
static void line_point_put_q16(line_draw_t *line, uint8_t point, uint8_t coordinate, q16_t raw)
{
    bool polar = line->polar >> point & 1u;
    if (!(polar && coordinate)) {
        raw = raw < 0 ? 0 : raw > 100 * Q16_ONE ? 100 * Q16_ONE : raw;
        if (polar && raw > 50 * Q16_ONE) raw = 50 * Q16_ONE;
    }
    line_point_set(line, 2u * point + coordinate, lumiexpr_number_of_raw(raw));
}

/* line_pt_expr_apply()'s lookup for the tick and resize triggers: `ld`'s repeat identity stands in for the ctx_t. */
/* @cost O(1) per lookup; bounded: per-node members */
static double line_pt_expr_tick_lookup(void *user, const char *name, unsigned len, bool *found)
{
    const line_draw_t *ld = (const line_draw_t *) user;
    return lumilang_live_state_lookup(ld->repeat_binding, ld->repeat_i, name, len, found);
}

/* One point expression's points, each as the expression stands over the names already read. */
/* @cost O(count x instr) per expression; count <= 255, instr <= 64 */
static void line_expression_points(line_draw_t *line, const line_pt_expr_t *entry, uint32_t tick, const q16_t *named)
{
    const lumiexpr_t *expression = &entry->pool->expr;
    uint8_t count = entry->count ? entry->count : 1;
    for (uint8_t point = 0; point < count; point++) {
        int32_t index = (count == 1) ? entry->pt_idx : point;
        int32_t total = (count == 1) ? line->n : count;
        s_point_evals++;
        q16_t raw = expression->valid ? lumiexpr_run(expression, index, total, tick, named) : 0;
        line_point_put_q16(line, (uint8_t) (entry->pt_idx + point), entry->coord, raw);
    }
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
                                    .inner_user = user, .tx = &pe->pool->expr };
        const lumiexpr_t *expression = &pe->pool->expr;
        q16_t named[LUMIEXPR_MAX_NAMES];
        if (expression->valid && expression->n_names) {
            if (s_xr) point_names_read(expression, &lc, &names, named);
            else point_names_read_outermost(expression, &lc, &names, named);
        }
        line_expression_points(ld, pe, tick, named);
    }
    /* Every point, as the box stands now - not only the ones whose source moved. */
    return line_project(ld, w, h);
}
