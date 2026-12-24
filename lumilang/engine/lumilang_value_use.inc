#pragma once
/* Where a value (lumilang_value.inc) goes once read in its scope (value_read, lumilang_scope.inc): a number slot, a flag, a
 * label's text, a name (a class, a colour, an icon) and a parameter's typed value. A document's string holding a brace is
 * parsed as `{"expr": "<the string>"}` and compiled once through the scope table (expr_compiled()). Numbers are floats
 * from the state's text to the result, never a double (FMT-30). A part of lumilang.c, after lumilang_scope.inc. @req FMT-29 */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* A parameter's value that is no number, typed: a `$` key's state value, a value string's result (its text kept in the
 * room, as a lookup's text must outlive the read), or a text as written. */
/* @cost O(keys + program) per parameter; as bound and value_read; bounded: a program runs once */
static bool value_parameter(const value_user_t *user, lumiv_t parameter, value_result_t *out, value_lookup_fn lookup, lumis_pm_t *memo)
{
    if (value_is(parameter)) {
        value_context_t x;
        value_result_t r;
        bool reads = true;
        int32_t index = repeat_i_of(user->c), total = repeat_total_of(user->c);
        lumis_counted(user->c->scopes, LUMIS_INDEX(parameter.s), &index, &total);   /* written in a copy: the copy's numbers, in a run too (UI-58) */
        /* a number that read an absent key is absent, as the same expression written out in the body is */
        if (!value_read(user->c, parameter, index, total, &x, &r, &reads, lookup, NULL) || r.absent
            || (!r.is_text && x.missing)) return false;
        if (!r.is_text) return parameter_memo_keep(memo, !reads, r.number), *out = r, true;
        unsigned n = r.length;
        const char *chars = value_room_put(r.chars, &n);
        return *out = (value_result_t) { .chars = chars, .length = (uint16_t) n, .is_text = 1 }, true;
    }
    lumiv_t node = bound(user->c, parameter);
    if (lumiv_is_num(node)) return *out = (value_result_t) { .number = lumiv_number(node) }, true;
    if (!lumiv_is_str(node)) {
        if (lumiv_ok(node)) kind_refused();
        return false;
    }
    unsigned n = 0;
    const char *chars = lumiv_span(node, &n);
    return *out = (value_result_t) { .chars = chars, .length = (uint16_t) n, .is_text = 1 }, true;
}

/* A shapes group's laid-out size while its `binding` (shapes_bindings()) or a shape's `at` (shape_at_box()) is read;
 * -1 otherwise. @req UI-31 */
static int32_t s_group_width = -1, s_group_height = -1;

/* `name` through the scope lookup (params, repeat entries, state): true when it answered a number into `*out`; else
 * `*node` the node it found, its kind not counted here (a text is a value's), and `*parameter` a param's value that is no
 * number, handed back unread with its memo slot `*memo`. */
/* @cost O(1) per lookup; as ctx_lookup_in */
static bool value_lookup_scoped(const value_user_t *user, const char *name, unsigned length, lumiv_t *node, lumiv_t *parameter, lumis_pm_t **memo,
                                value_result_t *out)
{
    lumiv_t *node_was = s_value_node, *parameter_was = s_value_param;
    lumis_pm_t *memo_was = s_value_memo;
    *parameter = lumiv_none();
    s_value_node = node, s_value_param = parameter, s_value_memo = NULL;
    bool found = ctx_lookup_in(user->c, user->s, name, length, &out->number, user->tx);
    *memo = s_value_memo;
    s_value_node = node_was, s_value_param = parameter_was, s_value_memo = memo_was;
    return found;
}

/* `node` as a value's text into `*out`, decoded when kept with its escapes; false, counted, for a flag, a null or an
 * object, which no value reads. */
/* @cost O(bytes) per text */
static bool value_lookup_text(lumiv_t node, value_result_t *out)
{
    if (!lumiv_is_str(node)) {
        if (lumiv_ok(node)) kind_refused();
        return false;
    }
    unsigned n = 0;
    out->chars = lumiv_span(node, &n);
    if (memchr(out->chars, '\\', n)) {
        char *t = lumilang_malloc(n + 1);
        int copied = t ? luminode_str_copy(node.d, node.h, t, n + 1) : -1;
        if (copied >= 0) n = (unsigned) copied, out->chars = value_room_put(t, &n);
        free(t);
    }
    out->length = (uint16_t) n;
    out->is_text = 1;
    return true;
}

/* A key's value, typed: an item field, a number through the scope lookup (params, repeat entries, state), else a state
 * text. */
/* @cost O(keys) per key; keys = a state object's names, as lumis_state */
static bool value_lookup(void *user, const char *name, unsigned len, value_result_t *out)
{
    const value_user_t *u = user;
    if (s_group_width >= 0 && len == 1 && (*name == 'w' || *name == 'h')) {   /* the group's size in document px, as a size reads them */
        out->is_text = 0;
        return out->number = (float) (*name == 'w' ? s_group_width : s_group_height) / (float) LUMILANG_PX(1), true;
    }
    lumiv_t node = lumiv_none(), entry = lumiv_none();
    out->is_text = 0;
    if (name[0] == '.') {
        s_key_by |= KEY_BY_INSTANCE;
        node = lumiv_ok(u->c->scope) ? lumiv_get_name(u->c->scope, name + 1, len - 1) : lumiv_none();
    } else if (node = ctx_binding_el(u->c, name, len, &entry), !lumiv_ok(entry)) {   /* a binding's slot, any kind */
        lumiv_t parameter;
        lumis_pm_t *memo;
        if (value_lookup_scoped(u, name, len, &node, &parameter, &memo, out)) return true;
        if (lumiv_ok(parameter)) return s_key_by |= KEY_BY_INSTANCE, value_parameter(u, parameter, out, value_lookup, memo);
    }
    if (lumiv_ok(entry)) s_key_by |= KEY_BY_INSTANCE;
    if (lumiv_ok(entry) && lumiv_is_num(node))   /* a slot, eased or not, in its instance @req UI-49 */
        return out->number = binding_number(entry, u->c->repeat_binding, u->c->repeat_i, node), true;
    if (lumiv_is_num(node)) return out->number = lumiv_number(node), true;
    return value_lookup_text(node, out);
}

/* A number slot, a value string or an `expr`: a number as it is; a text takes the slot's default, counted (UI-142); an
 * absent key reads 0 and the slot's default (false). `*reads` as value_read(). @req UI-41 */
/* @cost O(program + keys) per read; as value_read; bounded: a program runs once */
static bool value_number(const ctx_t *c, lumiv_t v, int32_t i, int32_t total, float *out, bool *reads)
{
    value_context_t x;
    value_result_t r;
    if (!value_read(c, v, i, total, &x, &r, reads, value_lookup, NULL)) return false;
    if (r.is_text) kind_refused();
    *out = r.number;
    return !r.is_text && !x.missing;
}

/* A flag: a number not 0; a text takes the default, false, counted (UI-142); an absent key reads 0. */
/* @cost O(program + keys) per read; as value_read; bounded: a program runs once */
static bool value_flag(const ctx_t *c, lumiv_t v)
{
    float n = 0.0f;
    value_number(c, v, repeat_i_of(c), repeat_total_of(c), &n, NULL);
    return number_nonzero(n);
}

/* A label's text in `line`: a number formatted; nothing for an absent key; the string as written when it does not
 * compile. */
/* @cost O(program + keys) per read; as value_read; bounded: a program runs once */
static const char *value_text(const ctx_t *c, lumiv_t v, char *line, size_t capacity, bool *reads)
{
    value_context_t x;
    value_result_t r;
    if (!value_read(c, v, repeat_i_of(c), repeat_total_of(c), &x, &r, reads, value_lookup, NULL)) {   /* shown as written */
        snprintf(line, capacity, "%.*s", (int) r.length, r.chars);
        return line;
    }
    if (r.absent) return NULL;
    value_as_text(&x, &r);
    size_t n = utf8_cut_length(r.chars, r.length, capacity - 1);   /* a whole character */
    if (x.cut || n < r.length) {   /* past the template's line or the caller's: said at the 1st, 2nd, 4th, ... */
        static unsigned s_cut;
        unsigned cuts = ++s_cut;
        if (!(cuts & (cuts - 1))) LUMILOG(W, 166, "a value's text is cut on a whole character at %d bytes of %d", (int) n, (int) capacity);
    }
    memcpy(line, r.chars, n);
    line[n] = '\0';
    return line;
}

/* A name a value gives (a class, a colour, an icon) in `line`, or NULL: '' and an absent key name none. */
/* @cost O(program + keys) per read; as value_read; bounded: a program runs once */
static const char *value_name(const ctx_t *c, lumiv_t v, char *line, size_t capacity)
{
    const char *t = value_text(c, v, line, capacity, NULL);
    return t && *t ? t : NULL;
}

/* A class a `class` entry names, onto the node's: said when the document lacks it or the node names its most already. */
/* @cost O(1) per call */
static __attribute__((noinline)) void class_put(ctx_t *c, lumiv_t st, const char *nm, unsigned len)
{
    if (!lumiv_ok(st)) LUMILOG(W, 49, "style '%.*s' is not in the document", (int) len, nm);
    else if (c->n_cls >= LUMILANG_NODE_CLASSES) LUMILOG(W, 50, "'%.*s' is past the %d classes one node may name; it is not applied", (int) len, nm, LUMILANG_NODE_CLASSES);
    else c->cls[c->n_cls++] = (class_ref_t) { st.h, st.s };
}

/* The classes class_picks() found, 0 for none, in class_walk()'s order: the resolution that follows takes them in turn
 * and reads what is past the room itself. Empty between a shape's picks; one engine thread, as the trace's s_tr_g. */
static struct { class_ref_t picked[LUMILANG_NODE_CLASSES]; uint8_t count, next; } s_class_picked;

/* A class value: its text names the class, in the scope it was written in; onto the node's of `into` when it is given.
 * @req UI-59 */
/* @cost O(program + keys) per read; as value_read; bounded: a program runs once */
static lumiv_t value_class(const ctx_t *c, lumiv_t v, ctx_t *into)
{
    char line[48];
    const char *nm = value_name(c, v, line, sizeof line);
    if (!nm) return lumiv_none();
    lumiv_t own = class_by_name(c, v, nm, (unsigned) strlen(nm));
    if (!lumiv_ok(own)) s_class_picked.next = LUMILANG_NODE_CLASSES;   /* none is taken: the resolution says it is missing */
    if (into) class_put(into, own, nm, (unsigned) strlen(nm));
    return own;
}

/* Each class name a picking class value can give ('' for none) into `each`; false when it can give another, a key's. */
/* @cost O(program) per call; program <= VALUE_PROGRAM_MAX (255) */
static bool value_names_each(const ctx_t *c, lumiv_t v, bool (*each)(void *user, const char *s, unsigned len), void *user)
{
    value_code_t *scratch = NULL;
    const value_code_t *code = expr_compiled(c, v, &scratch);
    bool all = code && value_picks_texts(code) && value_each_text(code, each, user);
    value_free(scratch);
    return all;
}

/* Whether value `v` picks between texts written out: a label fades between them. @req UI-66 */
/* @cost O(program) per call; program <= VALUE_PROGRAM_MAX (255) */
static bool value_fades(const ctx_t *c, lumiv_t v)
{
    value_code_t *scratch = NULL;
    const value_code_t *code = value_is(v) ? expr_compiled(c, v, &scratch) : NULL;
    bool fades = code && value_picks_texts(code);
    value_free(scratch);
    return fades;
}

/* Whether a value reads the state or the clock, so a patch must read it again. */
/* @cost O(program) per call; program <= VALUE_PROGRAM_MAX (255) */
static bool value_string_reads(const ctx_t *c, lumiv_t v)
{
    value_code_t *scratch = NULL;
    const value_code_t *code = expr_compiled(c, v, &scratch);
    bool reads = code && (value_code_ticks(code) || expr_reads_in(c, code, v.s, 0) != 0);   /* its keys, not a second read */
    value_free(scratch);
    return reads;
}

/* ------------------------------------------------------------------ host tests and the fuzzer (lumilang_debug.h) */

static lumilang_value_debug_key_fn s_value_debug_key;

static bool value_debug_lookup(void *user, const char *name, unsigned len, value_result_t *out)
{
    const char *t = NULL;
    unsigned n = 0;
    float number = 0.0f;
    (void) user;
    if (!s_value_debug_key(name, len, &number, &t, &n)) return false;
    *out = (value_result_t) { .number = number, .chars = t, .length = (uint16_t) n, .is_text = t != NULL };
    return true;
}

/* `src` compiled and, when it compiles, run: what a label shows, the number and what the program holds. */
/* @cost O(program) per call; program <= VALUE_PROGRAM_MAX (255); bounded: a program runs once */
int lumilang_value_debug_eval(const char *src, size_t len, const lumilang_value_debug_in_t *in, lumilang_value_debug_t *out)
{
    value_status_t status;
    memset(out, 0, sizeof *out);
    value_code_t *code = value_compile(src, len, false, &status);
    if (!code) return out->status = (int) status;
    s_value_debug_key = in->key;
    value_context_t x = { .index = in->index, .total = in->total, .uptime = in->uptime,
                          .lookup = in->key ? value_debug_lookup : NULL, .named = in->named };
    value_result_t r;
    out->keys = value_code_names(code), out->size = code->size, out->ticks = value_code_ticks(code), out->constant = value_is_constant(code);
    out->index_class = value_index_class(code, in->index_keys, in->total_keys);
    out->percent = value_holds(code, OP_PERCENT, OP_PERCENT), out->picks = value_picks_texts(code);
    for (unsigned k = 0; k < value_code_names(code) && k < 8; k++) out->key[k] = value_key(code, k, NULL);
    value_evaluate(code, &x, &r);
    out->number = r.number, out->text = r.is_text, out->absent = r.absent, out->missing = x.missing;
    if (!r.absent) value_as_text(&x, &r);
    snprintf(out->line, sizeof out->line, "%.*s", r.absent ? 0 : (int) r.length, r.absent ? "" : r.chars);
    value_free(code);
    return 0;
}

/* `src`'s keys as its program reads them, each OP_KEY's name a line in `out`; 0, or why the compile refused it: 1
 * empty, 2 refused, 3 no memory. */
/* @cost O(program) per call; program <= VALUE_PROGRAM_MAX (255) */
int lumilang_value_debug_keys(const char *src, char *out, size_t cap)
{
    value_status_t status;
    size_t at = 0;
    *out = '\0';
    value_code_t *code = value_compile(src, strlen(src), false, &status);
    if (!code) return (int) status;
    for (unsigned pc = 1, end = value_code_end(code); pc < end; pc = value_next(code->program, pc)) {
        if (code->program[pc] != OP_KEY) continue;
        unsigned length;
        const char *name = value_key(code, code->program[pc + 1], &length);
        at += (size_t) snprintf(out + at, at < cap ? cap - at : 0, "%.*s\n", (int) length, name);
    }
    value_free(code);
    return 0;
}
