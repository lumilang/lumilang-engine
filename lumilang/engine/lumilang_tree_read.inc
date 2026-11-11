/* POC, not for merge. The record path, reading a node: what a state change may move on a record, its text, paint,
 * bound slider value, states and hidden flag. Included by lumilang_tree.inc. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* ------------------------------------------------------------------------------------------------- reading a node -- */

static bool tlook_swap_text(ctx_t *c, tree_node_t *r, lumiv_t txt, const char *shown);

/* What a state change may move: a record's text, its paint (a picked class), a slider's value, its states. */
/* @cost O(program + len + nodes x areas x areas) per read; len <= LUMILANG_TEXT_MAX, as tlook_swap_text */
static bool tree_text(ctx_t *c, tree_node_t *r, lumiv_t node)
{
    lumiv_t txt = P(c, node, LUMIK_TEXT);
    if (!lumiv_ok(txt)) return false;
    lumiv_t sv = lumiv_is_obj(txt) ? bound(c, txt) : txt;
    bool reads = false;
    char tb[LUMILANG_TEXT_MAX];
    const char *shown = node_text(c, r->kind == TK_LABEL ? LUMIVV_LABEL : LUMIVV_BUTTON, sv, txt, tb, sizeof tb, &reads);
    if (reads || state_binding(txt)) r->flags |= TF_DYN;
    if (!shown) shown = "";
    if (tlook_swap_text(c, r, txt, shown)) return false;   /* looks: a picked text fades through to it */
    if (r->text && !strcmp(r->text, shown)) return false;
    size_t len = strlen(shown);
    char *now = lumilang_malloc(len + 1);
    if (!now) return false;
    memcpy(now, shown, len + 1);
    free(r->text);
    r->text = now;
    return true;
}

static void tlook_rebase(tree_node_t *r);
static void tree_invalidate(const tree_node_t *r, int32_t grow);

/* A text colour down the records that state none of their own (an image keeps its tint); each repainted. */
/* @cost O(nodes x tracks) per call; nodes = the record's subtree, tracks <= TLP__N; bounded: tree_invalidate reads one record's look block */
static void tree_tint_below(const tree_node_t *r, lv_color_t color, bool repaint)
{
    for (uint16_t child = r->first; child != TREE_NONE; child = s_tree.n[child].next) {
        tree_node_t *record = &s_tree.n[child];
        if ((record->state & TST_OWN_COLOR) || record->kind == TK_IMAGE || lv_color_eq(record->color, color)) continue;
        record->color = color;
        if (repaint && (record->kind == TK_LABEL || record->kind == TK_BUTTON)) tree_invalidate(record, 0);
        tree_tint_below(record, color, repaint);
    }
}

/* @cost O(nodes x tracks) per call; as tree_tint_below, each text it reaches repainted */
static void tree_tint_children(const tree_node_t *r, lv_color_t color) { tree_tint_below(r, color, true); }
/* refresh: a record's paint against what it showed; a held look laid back over a patched base shows what it showed. */
static bool tree_paint_differs(const tree_node_t *r, lv_color_t bg, lv_color_t color, lv_opa_t bg_opa, uint16_t font, int16_t radius)
{
    return !lv_color_eq(bg, r->bg) || !lv_color_eq(color, r->color) || bg_opa != r->bg_opa || font != r->font || radius != r->radius;
}

/* A record's `font` where a class or the node states one: all a trial reads of a node's paint, for the width a label reserves. */
/* @cost O(classes) per read; as tree_key */
static void tree_font_read(ctx_t *c, tree_node_t *r, lumiv_t node)
{
    lumiv_t stated = tree_key(c, node, LUMIK_FONT);
    if (lumiv_ok(stated)) r->font = (uint16_t) lumiv_vocab(stated);
}

/* @cost O(classes + nodes x tracks) per read; as tree_key and tree_tint_children; bounded: the subtree walk runs only when the colour moved */
static bool tree_paint(ctx_t *c, tree_node_t *r, lumiv_t node)
{
    lv_color_t bg = r->bg, color = r->color;
    lv_opa_t bg_opa = r->bg_opa;
    uint16_t font = r->font;
    int16_t radius = r->radius;
    c->cls_valid = false;   /* a picked class reads the state */
    lumiv_t v;
    if (lumiv_ok(v = tree_key(c, node, LUMIK_BACKGROUND_COLOR))) { r->bg = token_of(v); r->bg_opa = LV_OPA_COVER; }
    if (lumiv_ok(v = tree_key(c, node, LUMIK_COLOR))) { r->color = token_of(v); r->state |= TST_OWN_COLOR; }
    else if (r->kind != TK_IMAGE && r->parent != TREE_NONE) r->color = s_tree.n[r->parent].color;   /* inherited, as LVGL's text colour is */
    tree_font_read(c, r, node);
    r->radius = tree_length(c, node, LUMIK_BORDER_RADIUS);
    r->radius = tree_image_corner(c, r, node);   /* compose: an image's `radius`, as image_fit() sets it */
    bool keys_moved = tree_paint_keys(c, r, node);   /* paint: a border, a ramp, a fill, `background-opacity` */
    lumiv_t ref = patched(c, node, LUMIK_CLASS);
    if (lumiv_ok(ref) && value_is(ref) && value_string_reads(c, ref)) r->flags |= TF_DYN;
    bool moved = !lv_color_eq(bg, r->bg) || !lv_color_eq(color, r->color) || bg_opa != r->bg_opa || font != r->font || radius != r->radius;
    if (!lv_color_eq(color, r->color)) tree_tint_children(r, r->color);
    if (r->look) tlook_rebase(r);   /* the record's own look is the base a look moves from */
    moved &= tree_paint_differs(r, bg, color, bg_opa, font, radius);   /* refresh: asked again once the look lies over its base */
    return moved | keys_moved;   /* paint: both bools, no branch */
}

/* A bound slider's range, whole numbers only in this POC: min, max and step as integers (a fraction reads as 1). */
static lumiv_t tree_bind(ctx_t *c, lumiv_t node, int32_t *min, int32_t *max, int32_t *step)
{
    lumiv_t bind = P(c, node, LUMIK_BIND);
    lumiv_t lo = lumiv_get(bind, LUMIK_MIN), hi = lumiv_get(bind, LUMIK_MAX), st = lumiv_get(bind, LUMIK_STEP);
    *min = lumiv_ok(lo) ? lumiv_int(lo, 0) : 0;
    *max = lumiv_ok(hi) ? lumiv_int(hi, 100) : 100;
    *step = lumiv_ok(st) && lumiv_int(st, 1) > 0 ? lumiv_int(st, 1) : 1;
    return bind;
}

/* @cost O(len) per read; as bound_reading */
static bool tree_value(ctx_t *c, tree_node_t *r, lumiv_t node)
{
    int32_t min, max, step;
    lumiv_t bind = tree_bind(c, node, &min, &max, &step);
    if (!lumiv_ok(bind)) return false;
    r->flags |= TF_DYN;
    bound_range_t range = { 0, 0, 0 };   /* whole units: shift 0 */
    int32_t now = bound_reading(bound(c, bind), range, min);
    now = tree_clamp(min, now, max);
    int16_t steps = (int16_t) ((now - min + step / 2) / step);
    if (steps == r->value) return false;
    r->value = steps;
    return true;
}

/* `disabled` and `checked`, as truthy; whether either moved. */
/* @cost O(texts + instr) per read; as truthy */
static bool tree_states(ctx_t *c, tree_node_t *r, lumiv_t node)
{
    uint8_t was = r->state;
    lumiv_t dis = P(c, node, LUMIK_DISABLED), chk = P(c, node, LUMIK_CHECKED);
    r->state &= (uint8_t) ~(TST_DISABLED | TST_CHECKED);
    if (lumiv_ok(dis) && (lumiv_is_true(dis) || truthy(c, dis))) r->state |= TST_DISABLED;
    if (lumiv_ok(chk) && (lumiv_is_true(chk) || truthy(c, chk))) r->state |= TST_CHECKED;
    if (state_binding(dis) || expr_reads(c, dis) || state_binding(chk) || expr_reads(c, chk)) r->flags |= TF_DYN;
    return was != r->state;
}

/* `hidden`, as truthy; whether it moved. */
/* @cost O(texts + instr) per read; as truthy */
static bool tree_hidden(ctx_t *c, tree_node_t *r, lumiv_t node)
{
    lumiv_t hv = P(c, node, LUMIK_HIDDEN);
    bool was = r->flags & TF_HIDDEN, hidden = lumiv_ok(hv) && (lumiv_is_true(hv) || truthy(c, hv));
    if (state_binding(hv) || expr_reads(c, hv)) r->flags |= TF_DYN;
    r->flags = (uint8_t) (hidden ? r->flags | TF_HIDDEN : r->flags & ~TF_HIDDEN);
    return was != hidden;
}
