/* POC, not for merge. The record path, what layout reads off a node beyond its sizes: `at`, a written percent's
 * hundredths, a border's inset, a label's alignment and reserved width, kept in a block beside the records that state one. Included by lumilang_tree.inc ahead of the build. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* ------------------------------------------------------------------------------------------- what layout reads -- */

enum { TL_AT = 1, TL_AT_READS = 2 };

/* What only some records state: one block each, by tree_node_t.lay - 1. */
typedef struct tree_lay {
    uint32_t at;          /* at_pos()'s packed position, as the objects hold it (HOLD_AT) */
    int16_t pct100[2];    /* width, height: a written percent in hundredths where it is not a whole one; 0: none */
    uint8_t flags;        /* TL_* */
    uint8_t border;       /* `border-width`: what LVGL takes off a box's content on every side beside its padding */
    uint8_t text_align;   /* a label's `text-align` as LVGL's alignment; 0 (auto) unstated */
} tree_lay_t;

static const tree_lay_t *tree_lay(const tree_node_t *r) { return r->lay ? &s_tree.lay[r->lay - 1] : NULL; }

/* Whether `at` takes the record out of its box's flow and measure (the objects' LV_OBJ_FLAG_FLOATING). */
static bool tree_floats(const tree_node_t *r) { return r->lay && (s_tree.lay[r->lay - 1].flags & TL_AT); }

/* The record's block, made at its first use; NULL with no room for one, and the document is built as objects. */
static tree_lay_t *tree_lay_make(tree_node_t *r)
{
    if (r->lay) return &s_tree.lay[r->lay - 1];
    if (s_tree.n_lay == s_tree.cap_lay) {   /* doubled as it fills, as the records are */
        uint16_t cap = (uint16_t) (s_tree.cap_lay ? s_tree.cap_lay * 2u : 8u);
        tree_lay_t *more = lumilang_realloc(s_tree.lay, sizeof(tree_lay_t) * cap);
        if (!more) return NULL;
        s_tree.lay = more;
        s_tree.cap_lay = cap;
    }
    tree_lay_t *lay = &s_tree.lay[s_tree.n_lay++];
    memset(lay, 0, sizeof *lay);
    r->lay = s_tree.n_lay;
    return lay;
}

/* `at` on a record: the position apply_at() holds, read by the same at_pos(), and refused under a row, a col or a
 * grid as there. One that reads state is read again at a patch. False: no room for its block. */
/* @cost O(texts + instr) per node; as at_pos */
static bool tree_at_read(ctx_t *c, tree_node_t *r, lumiv_t node, int pkind)
{
    lumiv_t at = P(c, node, LUMIK_AT);
    if (!lumiv_ok(at)) return true;
    if (pkind == TK_ROW || pkind == TK_COL) {
        at_refused(c);
        return true;
    }
    bool reads = false;
    uintptr_t pos = at_pos(c, at, repeat_i_of(c), repeat_total_of(c), &reads);
    tree_lay_t *lay = tree_lay_make(r);
    if (!lay) return false;
    lay->at = (uint32_t) pos;
    lay->flags |= TL_AT;
    if (reads) {
        lay->flags |= TL_AT_READS;
        r->flags |= TF_DYN;
    }
    return true;
}

/* A written percent that is not a whole one keeps its hundredths, resolve_size()'s split: a whole percent is LVGL's,
 * which truncates, a fraction is LumiLang's, which rounds (size_px()). False: no room for its block. */
static bool tree_percent_read(ctx_t *c, tree_node_t *r, lumiv_t node)
{
    for (int axis = 0; axis < 2; axis++) {
        lumiv_t v = P(c, node, axis ? LUMIK_HEIGHT : LUMIK_WIDTH);
        int32_t pct100 = lumiv_is_str(v) && lumiv_vocab(v) == LUMIVV_PCT ? (int32_t) luminode_int(v.d, v.h) : 0;
        if (pct100 % 100 == 0) continue;
        tree_lay_t *lay = tree_lay_make(r);
        if (!lay) return false;
        lay->pct100[axis] = to_i16(pct100);
    }
    return true;
}

/* `border-width` on a container, which insets its content, and `text-align` on a label, which places its text in a
 * box wider than it. False: no room for its block. */
/* @cost O(classes) per node; as tree_length */
static bool tree_box_read(ctx_t *c, tree_node_t *r, lumiv_t node)
{
    int32_t border = r->kind == TK_LABEL ? 0 : tree_length(c, node, LUMIK_BORDER_WIDTH);
    lumiv_t align = r->kind == TK_LABEL ? P(c, node, LUMIK_TEXT_ALIGN) : lumiv_none();
    if (border <= 0 && !lumiv_is_str(align)) return true;
    tree_lay_t *lay = tree_lay_make(r);
    if (!lay) return false;
    lay->border = (uint8_t) tree_clamp(0, border, UINT8_MAX);
    if (lumiv_is_str(align)) lay->text_align = (uint8_t) text_align_of(align);
    return true;
}

static lv_text_align_t tree_text_align(const tree_node_t *r) { return r->lay ? (lv_text_align_t) s_tree.lay[r->lay - 1].text_align : LV_TEXT_ALIGN_AUTO; }

/* A label's `reserve`, else the wider end of a number bound with `min` and `max`: the width it keeps at every value,
 * its minimum as label_reserve() sets it, measured by the same reserve_width(). */
/* @cost O(depth) per node; as reserve_width and tree_font */
static void tree_reserve_read(ctx_t *c, tree_node_t *r, lumiv_t node)
{
    if (r->kind != TK_LABEL) return;
    char scratch[LUMILANG_TEXT_MAX];
    int32_t width = reserve_width(c, node, P(c, node, LUMIK_TEXT), tree_font(r), 0, scratch, sizeof scratch);
    if (width >= 0) r->min_w = (int16_t) tree_clamp(0, width, INT16_MAX);
}

/* What layout reads off `node` into `r`'s block, after its sizes. False: no room, and the objects draw the document. */
/* @cost O(texts + instr) per node; as tree_at_read */
static bool tree_layout_read(ctx_t *c, tree_node_t *r, lumiv_t node, int pkind)
{
    tree_reserve_read(c, r, node);
    return tree_at_read(c, r, node, pkind) && tree_percent_read(c, r, node) && tree_box_read(c, r, node);
}

/* A state change on a record whose layout reads state: an `at` read again. True when it moved, and the tree is laid
 * out again (patch_at() moves the one object; here every box is worked out again). */
/* @cost O(texts + instr) per record; as at_pos */
static bool tree_layout_patch(ctx_t *c, tree_node_t *r, lumiv_t node)
{
    if (!r->lay || !(s_tree.lay[r->lay - 1].flags & TL_AT_READS)) return false;
    tree_lay_t *lay = &s_tree.lay[r->lay - 1];
    uint32_t pos = (uint32_t) at_pos(c, P(c, node, LUMIK_AT), repeat_i_of(c), repeat_total_of(c), NULL);
    if (pos == lay->at) return false;
    lay->at = pos;
    return true;
}
