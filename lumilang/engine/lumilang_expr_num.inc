/* The evaluator's arithmetic in one number type, FXN, #included by lumilang_expr.inc once per type: float (narrow)
 * and double (wide). Every name it defines is FXN_(name); FXM(f) is libm's f for FXN. @req UI-42 */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif
#ifndef FXN
#error "lumilang_expr_num.inc is #included by lumilang_expr.inc with FXN, FXN_ and FXM defined"
#endif

static FXN FXN_(lumiexpr_lit_value)(uint8_t op, float num)
{
    switch (op) {
    case LUMIEXPR_OP_LIT_MM:  return (FXN) LUMILANG_UNPX(mm_to_px((double) num));   /* its destination scales */
    case LUMIEXPR_OP_LIT_PCT: return (FXN) num / (FXN) 100 * (FXN) s_lumiexpr_pct_full;
    default:               return (FXN) num;   /* LUMIEXPR_OP_LIT_PX */
    }
}

static FXN FXN_(lumiexpr_var_value)(uint8_t op, int32_t i, int32_t total, uint32_t tick)
{
    switch (op) {
    case LUMIEXPR_OP_VAR_TOTAL: return (FXN) total;
    case LUMIEXPR_OP_VAR_TICK:  return (FXN) tick;   /* exact in double, the only width that reads it (lumiexpr_t.wide) */
    default:                 return (FXN) i;      /* LUMIEXPR_OP_VAR_I */
    }
}

static FXN FXN_(lumiexpr_binop_cmp)(uint8_t op, FXN a, FXN b)
{
    switch (op) {
    case LUMIEXPR_OP_EQ: return a == b;
    case LUMIEXPR_OP_NE: return a != b;
    case LUMIEXPR_OP_LT: return a <  b;
    case LUMIEXPR_OP_GT: return a >  b;
    case LUMIEXPR_OP_LE: return a <= b;
    default:          return a >= b;   /* LUMIEXPR_OP_GE */
    }
}

/* `x` mod `n` in [0, n); 0 for `n <= 0`, as `%` by zero is. */
static FXN FXN_(lumiexpr_wrap)(FXN x, FXN n)
{
    if (!(n > 0)) return 0;
    FXN r = FXM(fmod)(x, n);
    if (r < 0) r += n;
    return r < n ? r : 0;   /* a tiny negative `r` plus `n` can round up to `n` */
}

/* NaN or an infinity as 0: no non-finite number leaves pow() or the evaluator (UI-42). */
static FXN FXN_(lumiexpr_finite)(FXN v) { return isfinite(v) ? v : 0; }

static FXN FXN_(lumiexpr_binop_fn)(uint8_t op, FXN a, FXN b)
{
    switch (op) {
    case LUMIEXPR_OP_MIN:   return (a < b) ? a : b;
    case LUMIEXPR_OP_MAX:   return (a > b) ? a : b;
    case LUMIEXPR_OP_POW:   return FXN_(lumiexpr_finite)(FXM(pow)(a, b));   /* pow(-8, 1/3), pow(0, -1), an overflow: 0 */
    case LUMIEXPR_OP_ATAN2: return FXN_(fx_atan2)(a, b);
    case LUMIEXPR_OP_HYPOT: return FXN_(fx_hypot)(a, b);
    default:             return FXN_(lumiexpr_wrap)(a, b);   /* LUMIEXPR_OP_WRAP */
    }
}

static FXN FXN_(lumiexpr_binop)(uint8_t op, FXN a, FXN b)
{
    if (op >= LUMIEXPR_OP_MIN) return FXN_(lumiexpr_binop_fn)(op, a, b);
    switch (op) {
    case LUMIEXPR_OP_ADD: return a + b;
    case LUMIEXPR_OP_SUB: return a - b;
    case LUMIEXPR_OP_MUL: return a * b;
    case LUMIEXPR_OP_DIV: return (b != 0) ? a / b : 0;
    case LUMIEXPR_OP_OR: case LUMIEXPR_OP_AND: return (op == LUMIEXPR_OP_OR) == (a != 0) ? a : b;   /* both sides ran: pure */
    case LUMIEXPR_OP_MOD: return (b != 0) ? FXM(fmod)(a, b) : 0;
    default:           return FXN_(lumiexpr_binop_cmp)(op, a, b);   /* EQ..GE */
    }
}

static FXN FXN_(lumiexpr_trig)(uint8_t op, FXN a)
{
    switch (op) {
    case LUMIEXPR_OP_COS:   return FXN_(fx_sin)(a + 90);
    case LUMIEXPR_OP_SIN:   return FXN_(fx_sin)(a);
    case LUMIEXPR_OP_TAN:   return FXN_(fx_tan)(a);
    case LUMIEXPR_OP_ASIN:  return FXN_(fx_asin)(a);
    default:             return FXN_(fx_acos)(a);   /* LUMIEXPR_OP_ACOS */
    }
}

/* Recent trig results by function and operand bits; the key is the whole input, so never stale. @req UI-42 */
typedef struct { FXN a, v; uint8_t op; } FXN_(fx_memo_t);
static FXN_(fx_memo_t) FXN_(s_fx_memo)[1u << FX_MEMO_BITS];

static FXN FXN_(lumiexpr_trig_memo)(uint8_t op, FXN a)
{
    uint32_t w[sizeof(FXN) / sizeof(uint32_t)], h = op;
    memcpy(w, &a, sizeof w);
    for (unsigned k = 0; k < sizeof w / sizeof w[0]; k++) h ^= w[k];
    FXN_(fx_memo_t) *m = &FXN_(s_fx_memo)[(h * 2654435761u) >> (32 - FX_MEMO_BITS)];
    if (m->op == op && !memcmp(&m->a, &a, sizeof a)) return m->v;   /* op 0 is no function: an empty entry */
    s_fx_trig_runs++;
    *m = (FXN_(fx_memo_t)) { a, FXN_(lumiexpr_trig)(op, a), op };
    return m->v;
}

/* `memo`: the UI task's own evaluation, which may use the trig memo. */
static FXN FXN_(lumiexpr_unop)(uint8_t op, FXN a, bool memo)
{
    if (op >= LUMIEXPR_OP_COS && op <= LUMIEXPR_OP_ACOS) return memo ? FXN_(lumiexpr_trig_memo)(op, a) : FXN_(lumiexpr_trig)(op, a);
    switch (op) {
    case LUMIEXPR_OP_NEG:   return -a;
    case LUMIEXPR_OP_FLOOR: return FXM(floor)(a);
    case LUMIEXPR_OP_CEIL:  return FXM(ceil)(a);
    case LUMIEXPR_OP_ROUND: return FXM(floor)(a + (FXN) 0.5);
    case LUMIEXPR_OP_ABS:   return FXM(fabs)(a);
    /* Out of the domain a stated 0, never NaN or -inf (UI-42). */
    case LUMIEXPR_OP_SQRT:  return FXN_(fx_sqrt)(a);
    case LUMIEXPR_OP_SIGN:  return (a > 0) - (a < 0);
    case LUMIEXPR_OP_LOG10: return a > 0 ? FXM(log10)(a) : 0;
    default:             return (FXN) lumiexpr_rand01((double) a);   /* LUMIEXPR_OP_RAND: the seed's integer bits whatever FXN is */
    }
}

/* `x` clamped to `[lo, hi]`; `lo > hi` lands on `hi`, a stated, tested behaviour. */
static FXN FXN_(lumiexpr_clamp)(FXN x, FXN lo, FXN hi)
{
    if (x < lo) x = lo;
    if (x > hi) x = hi;
    return x;
}

/* `e`'s instructions over its names' values `named` (lumiexpr_eval() read each once). */
/* @cost O(instr) per eval; instr <= 64 (LUMIEXPR_MAX_INSTR) */
static FXN FXN_(lumiexpr_run)(const lumiexpr_t *e, int32_t i, int32_t total, uint32_t tick, const FXN *named, bool memo)
{
    const float *lit = e->lit;
    FXN stack[LUMIEXPR_MAX_INSTR];
    int sp = 0;
    for (uint8_t k = 0; k < e->n_instr; k++) {
        const lumiexpr_instr_t *ins = &e->instr[k];
        uint8_t op = ins->op;
        switch (lumiexpr_op_kind(op)) {
        case LUMIEXPR_KIND_LIT:
            stack[sp++] = FXN_(lumiexpr_lit_value)(op, lit[ins->arg]);
            break;
        case LUMIEXPR_KIND_VAR:
            stack[sp++] = FXN_(lumiexpr_var_value)(op, i, total, tick);
            break;
        case LUMIEXPR_KIND_NAMED:
            stack[sp++] = named[ins->arg];
            break;
        case LUMIEXPR_KIND_BINOP: {
            FXN b = stack[--sp], a = stack[--sp];
            stack[sp++] = FXN_(lumiexpr_binop)(op, a, b);
            break;
        }
        case LUMIEXPR_KIND_UNOP: {
            FXN a = stack[--sp];
            stack[sp++] = FXN_(lumiexpr_unop)(op, a, memo);
            break;
        }
        case LUMIEXPR_KIND_TERNARY: {
            FXN f = stack[--sp], t = stack[--sp], c = stack[--sp];
            stack[sp++] = (c != 0) ? t : f;
            break;
        }
        case LUMIEXPR_KIND_CLAMP: {
            FXN hi = stack[--sp], lo = stack[--sp], x = stack[--sp];
            stack[sp++] = FXN_(lumiexpr_clamp)(x, lo, hi);
            break;
        }
        case LUMIEXPR_KIND_MAP: {   /* c + (x-a)*(d-c)/(b-a), unclamped; `/` by zero is 0, so a == b gives c */
            sp -= 5;
            const FXN *v = &stack[sp];
            stack[sp++] = v[1] == v[2] ? v[3] : v[3] + (v[0] - v[1]) * (v[4] - v[3]) / (v[2] - v[1]);
            break;
        }
        }
    }
    return sp > 0 ? FXN_(lumiexpr_finite)(stack[sp - 1]) : 0;   /* an overflow of + - * on huge state values */
}
