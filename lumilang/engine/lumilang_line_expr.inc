/* A `line`'s point expressions: name classes, lookup, apply; their units are the compiler's. A part of lumilang.c. */
#ifndef LUMILANG_AMALGAMATION
#error "lumilang_line_expr.inc is a part of lumilang.c, not a unit of its own"
#endif

/* Names an expression resolves itself, checked before any state key. All but the last read the
 * box (a resize re-evaluates); `w` and `h` are its size in document px, `Npx` N document px along the axis; `progress` reads the
 * tick (every frame). @req UI-43 @req UI-44 @req UI-31 */
enum { PT_VW, PT_VH, PT_MM, PT_PX, PT_PCT, PT_W, PT_H, PT_PROGRESS, PT_N_RESERVED };
static const char *const PT_EXPR_RESERVED[PT_N_RESERVED] = { "vw", "vh", "mm", "px", "pct", "w", "h", "progress" };
static const uint8_t PT_EXPR_RESERVED_LEN[PT_N_RESERVED] = { 2, 2, 2, 2, 3, 1, 1, 8 };

/* The names one line_pt_expr_apply() pass read, as the numbers the evaluator runs on: a name is classified and read
 * once a line (a box name once an axis), not once a point. Keyed by value_key()'s pointer, one per key id. */
#define POINT_NAMES_MEMO 8   /* names a line reads: 1-3 on 1,022 example lines, 8 at most (instrument_ais); past it, per expression */
#define POINT_ANY_AXIS 2     /* an entry both axes read: a state key or `pct` */
typedef struct {
    const char *nm[POINT_NAMES_MEMO];
    float number[POINT_NAMES_MEMO];   /* a state key absent is 0 */
    uint8_t axis[POINT_NAMES_MEMO];   /* the axis a box name was read for, or POINT_ANY_AXIS */
    uint8_t n;
} pt_names_t;

/* What a resolver sees: this coordinate's box and axis, the tick, and where a state key is read: through `context`,
 * or with none (a line's own tick and resize) the screen's live state in the line's repeat instance. */
typedef struct {
    int32_t box_w, box_h;
    uint8_t axis;                 /* 0 = x, 1 = y */
    uint32_t tick, period_ms;     /* `progress` = (tick % period_ms) / period_ms; 0 with no period */
    const ctx_t *context;
    lumiv_t binding;                 /* with no context: the line's repeat binding and instance */
    int32_t repeat_i;
    const value_code_t *tx;       /* the expression being evaluated: a ctx_t lookup memoises its names through it */
} pt_expr_lookup_ctx_t;

/* The reserved word `name` is, or -1: only a word of its length and first letter is compared, so the cost follows the
 * name and not where its bytes sit. */
/* @cost O(1) per call; bounded: the reserved-name table is fixed, a word at most 8 bytes */
static int pt_expr_reserved(const char *name, unsigned len)
{
    int k = PT_N_RESERVED;
    while (--k >= 0 && (PT_EXPR_RESERVED_LEN[k] != len || PT_EXPR_RESERVED[k][0] != name[0]
                        || memcmp(PT_EXPR_RESERVED[k], name, len))) {}
    return k;
}

_Static_assert(sizeof PT_EXPR_RESERVED_LEN == PT_N_RESERVED, "a length per word");
_Static_assert(PT_VW == 0 && PT_VH == 1, "reserved_name_number() compares PT_VW/PT_VH with the axis (0 = x, 1 = y)");

/* A reserved name's number: its exact quotient rounded once (one float division of two exact integers). */
/* @cost O(1) per call */
static float reserved_name_number(int reserved, const pt_expr_lookup_ctx_t *context)
{
    int32_t numerator, divisor = context->axis ? context->box_h : context->box_w;
    switch (reserved) {
    case PT_VW:
    case PT_VH:  /* the other axis's size as percent of this one; 1 on its own axis */
        if (reserved == context->axis) return 1.0f;
        numerator = reserved ? context->box_h : context->box_w;
        break;
    case PT_MM:  numerator = mm_milli_px(1000) * 100; break;
    case PT_PX:  numerator = 100 * LUMILANG_PX(1); break;   /* a document px: LUMILANG_PX(1) device px at density 2 */
    case PT_W:   return (float) context->box_w / (float) LUMILANG_PX(1);
    case PT_H:   return (float) context->box_h / (float) LUMILANG_PX(1);
    case PT_PCT: return 1.0f;  /* `N%` is N itself, not UI-42's global n/100 */
    default:
        divisor = (int32_t) context->period_ms;
        numerator = divisor ? (int32_t) (context->tick % context->period_ms) : 0;
        break;
    }
    return divisor > 0 && numerator >= 0 ? (float) numerator / (float) divisor : 0.0f;
}

/* The names `e` mentions: bit k for reserved name k, bit PT_N_RESERVED for a state key. */
/* @cost O(xnames) per call; xnames <= 8 */
static unsigned line_pt_expr_names(const value_code_t *e)
{
    unsigned names = 0;
    for (uint8_t k = 0; k < value_code_names(e); k++) {
        unsigned len = 0;
        const char *name = value_key(e, k, &len);
        int r = pt_expr_reserved(name, len);
        names |= 1u << (r < 0 ? PT_N_RESERVED : r);
    }
    return names;
}

/* What re-evaluates a run: a box name is the resize trigger (UI-43 #6); a state key or
 * `progress` is a state patch or a tick, so a run with no literal `tick` is not frozen (UI-44). */
#define PT_NAMES_BOX   ((1u << PT_PROGRESS) - 1u)
#define PT_NAMES_STATE (1u << PT_PROGRESS | 1u << PT_N_RESERVED)

#if LUMILANG_TEST_COUNTERS
static uint32_t s_point_evals;   /* test-only: lumilang_eval_debug_counts() */
#endif

/* A shapes group is building before its first layout (shapes_make()): a point reading its box is not evaluated, since
 * the layout evaluates every such run at the group's size and nothing draws before it. @req UI-59 */
static bool s_points_unsized;

/* A state key a point names: through the context's lookup (its params, repeat slots, group names and state), else the
 * screen's live state in the line's instance; false when it is no number. */
/* @cost O(1) per lookup; bounded: as ctx_lookup_in */
static bool point_key_number(const pt_expr_lookup_ctx_t *lc, const char *name, unsigned len, float *out)
{
    if (lc->context) return ctx_lookup_in(lc->context, lc->context->fs, name, len, out, lc->tx);   /* @req UI-84: the name memo */
    return lumilang_live_state_lookup(lc->binding, lc->repeat_i, name, len, out);
}

/* Key `name_index` of `expression` as the evaluator reads it: a reserved name from the box or the tick, else a state key,
 * absent as 0; kept in `memo` but for `progress`, whose period is its own. */
/* @cost O(1) per call; bounded: POINT_NAMES_MEMO and the reserved-name table are fixed */
static float point_name_number(const value_code_t *expression, uint8_t name_index, const pt_expr_lookup_ctx_t *context,
                               pt_names_t *memo)
{
    unsigned length = 0;
    const char *name = value_key(expression, name_index, &length);
    for (uint8_t at = 0; at < memo->n; at++)
        if (memo->nm[at] == name && (memo->axis[at] == POINT_ANY_AXIS || memo->axis[at] == context->axis))
            return memo->number[at];
    int reserved = pt_expr_reserved(name, length);
    float number = 0.0f;
    if (reserved >= 0) number = reserved_name_number(reserved, context);
    else if (!point_key_number(context, name, length, &number)) number = 0.0f;
    if (reserved != PT_PROGRESS && memo->n < POINT_NAMES_MEMO) {
        memo->nm[memo->n] = name;
        memo->number[memo->n] = number;
        memo->axis[memo->n++] = reserved >= 0 && reserved < PT_PCT ? context->axis : POINT_ANY_AXIS;
    }
    return number;
}

/* `expression`'s names into `named`. */
/* @cost O(xnames) per expression; xnames <= 8 (VALUE_KEYS) */
static void point_names_read(const value_code_t *expression, const pt_expr_lookup_ctx_t *context, pt_names_t *memo,
                             float *named)
{
    for (uint8_t name_index = 0; name_index < value_code_names(expression); name_index++)
        named[name_index] = point_name_number(expression, name_index, context, memo);
}

/* The outermost read, as value_keys_read_outermost(): it holds the state keys read, so each is read once. Out of
 * line, so line_pt_expr_apply()'s frame does not carry them. @req UI-58 */
/* @cost O(xnames) per expression; xnames <= 8 (VALUE_KEYS) */
static __attribute__((noinline)) void point_names_read_outermost(const value_code_t *expression,
                                                                 const pt_expr_lookup_ctx_t *context, pt_names_t *memo,
                                                                 float *named)
{
    lumis_xr_t keys_read;
    keys_read.n = keys_read.used = 0;
    s_xr = &keys_read;
    point_names_read(expression, context, memo, named);
    s_xr = NULL;
}

enum { POINT_BOX_NOT = 0, POINT_BOX_READ = 1, POINT_BOX_FIND = 2 };   /* whether a point reads its box: known either way, or found by line_point_evaluate() */
/* One coordinate of point `index` of `total` at a build: `expression` over its names, read now. `boxed` (POINT_BOX_*): it
 * reads its box (line_pt_expr_names() & PT_NAMES_BOX), so a build before the first layout leaves it at 0. */
/* @cost O(xnames + program) per point; as point_names_read and value_run_named */
static __attribute__((noinline)) float line_point_evaluate(const value_code_t *expression, int32_t index, int32_t total, const pt_expr_lookup_ctx_t *context,
                                 unsigned boxed, pt_names_t *memo)
{
    float named[VALUE_KEYS];
    if (!expression->size) return 0.0f;
    if (s_points_unsized && (boxed == POINT_BOX_FIND ? line_pt_expr_names(expression) & PT_NAMES_BOX : boxed)) return 0.0f;
    if (s_xr) point_names_read(expression, context, memo, named);
    else point_names_read_outermost(expression, context, memo, named);
    return value_run_named(expression, index, total, context->tick, named);
}

/* Coordinate `at` of src[], already clamped. Out of line: a third caller of line_src() made -Os outline it from
 * line_project(), every line's projection. */
static __attribute__((noinline)) void line_point_set(line_draw_t *line, unsigned at, float value)
{
    line_src(line)[at] = value;
}

/* One coordinate of point `index` into src[], clamped into its range: 0-100, a polar radius 0-50 kept negated
 * (line_point_polar()), an angle only finite. Out of line, src[] found once: a polar point's test reads it too. @req UI-50 */
static __attribute__((noinline)) void line_pt_put(line_draw_t *ld, unsigned index, uint8_t coord, float v)   // namecheck: ok names as before; the line only widens a point count past 255
{
    float *src = line_src(ld);
    bool polar = line_point_polar(src, index);
    if (!(polar && coord)) {
        v = !(v > 0) ? 0.0f : !(v <= 100) ? 100 : v;   /* +0 for -0 and NaN: a plane x's sign stays clear */
        if (polar && v > 50) v = 50;
        if (polar) v = -v;
    }
    src[2u * index + coord] = isfinite(v) ? v : 0.0f;
}

/* One point expression's points, each as the expression stands over the names already read. */
/* @cost O(count x program) per expression; count <= 255, program <= VALUE_PROGRAM_MAX (255) bytes; bounded: a program runs once a point */
static void line_expression_points(line_draw_t *line, const line_pt_expr_t *entry, uint32_t tick, const float *named)
{
    const value_code_t *expression = &entry->compile->e;
    unsigned count = entry->count ? entry->count : 1;
    for (unsigned point = 0; point < count; point++) {
        int32_t index = (count == 1) ? entry->pt_idx : (int32_t) point;   /* one point: its own index of the line's */
        int32_t total = (count == 1) ? line->n : (int32_t) count;
        LUMILANG_COUNT(s_point_evals++);
        line_pt_put(line, entry->pt_idx + point, entry->coord, value_run_named(expression, index, total, tick, named));
    }
}

/* Every dynamic point run into `ld->pt[]`, then projected; true when a point moved on screen, as most frames round to
 * the pixels already there. @req UI-43 */
/* @cost O(ptx x instr + names) per patch; ptx = a line's point expressions (<= 2 x LUMILANG_POINTS_MAX_EXPANDED), instr <= 64, names <= 8 looked up once a line; bounded: a pass evaluates each point expression once */
static bool line_pt_expr_apply(line_draw_t *ld, int32_t w, int32_t h, uint32_t tick, const ctx_t *context)
{
    bool eased_only = s_ease_mode == EASE_FRAME && w == ld->applied_w && h == ld->applied_h;
    ld->applied_w = w;
    ld->applied_h = h;
    pt_names_t names;
    names.n = 0;
    for (unsigned run = 0; run < ld->n_pt_expr; run++) {
        line_pt_expr_t *entry = &ld->pt_expr[run];
        if (eased_only && !entry->eased) continue;
        pt_expr_lookup_ctx_t lookup = { .box_w = w, .box_h = h, .axis = entry->coord, .tick = tick, .period_ms = entry->period_ms,
                                    .context = context, .binding = ld->repeat_binding, .repeat_i = ld->repeat_i,
                                    .tx = &entry->compile->e };
        const value_code_t *expression = &entry->compile->e;
        float named[VALUE_KEYS];
        if (expression->size && value_code_names(expression)) {
            if (s_xr) point_names_read(expression, &lookup, &names, named);
            else point_names_read_outermost(expression, &lookup, &names, named);
        }
        line_expression_points(ld, entry, tick, named);
    }
    /* Every point, as the box stands now - not only the ones whose source moved. */
    return line_project(ld, w, h);
}
