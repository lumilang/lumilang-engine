/* POC, not for merge. The record path, building: a node's picture, bounds, sizes and spacing read into one record,
 * and a subtree's records added to the entered tree, which grows as they come; a build a limit turns back is counted
 * by name (lumilang_tree_island_cover.inc). Included by lumilang_tree.inc. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* ----------------------------------------------------------------------------------------------------- building -- */

static bool tree_container(const tree_node_t *r) { return r->kind <= TK_SPACER || r->kind == TK_BUTTON || r->kind == TK_ARC; }   /* shapes: an arc centres its children */
static bool tree_takes_press(const tree_node_t *r) { return (r->flags & (TF_TAP | TF_HOLD)) || r->kind == TK_SLIDER; }

/* An icon held by the entered tree until the tree goes, the list doubled as it fills. False: no memory for one more. */
static bool tree_icon_hold(lumilang_icon_t held)
{
    if (s_tree.n_icons == s_tree.cap_icons) {
        uint16_t room = s_tree.cap_icons ? (uint16_t) (s_tree.cap_icons * 2u) : 4;
        lumilang_icon_t *more = lumilang_realloc(s_tree.icons, sizeof(lumilang_icon_t) * room);
        if (!more) return false;
        s_tree.icons = more;
        s_tree.cap_icons = room;
    }
    s_tree.icons[s_tree.n_icons++] = held;
    return true;
}

/* A node's picture, its icon held by the entered tree until the tree goes. False: the build is refused, counted by
 * name: the cover table chose records and the icon store has no such picture (the objects draw its `alt`), or there is
 * no memory to hold one more. */
/* @cost O(len + reasons x len) per node; len <= LUMILANG_TEXT_MAX, the source read (image_src); a refusal counted as tree_refused */
static bool tree_image(ctx_t *c, tree_node_t *r, lumiv_t node)
{
    char line[LUMILANG_TEXT_MAX];
    const char *s;
    unsigned len;
    lumiv_t v = image_src(c, P(c, node, LUMIK_SRC), line, sizeof line, &s, &len);
    (void) v;
    lumilang_icon_t held = 0;
    r->pic = s ? image_icon(s, len, &held) : NULL;
    if (held && !tree_icon_hold(held)) {   /* no room to hold it: never drawn from a released icon */
        icon_release(held);
        r->pic = NULL;
        LUMILOG(W, 195, "tree POC: more than %d held icons; '%.*s' not drawn", (int) s_tree.cap_icons, (int) len, s);
        tree_refused("memory");
        return false;
    }
    if (!r->pic && s_tree_strict) {
        tree_reason_once("value", "src=no-icon");
        return false;
    }
    lumiv_t tint = P(c, node, LUMIK_TINT);
    r->color = lumiv_ok(tint) ? token_of(tint) : token_by_id(LUMIVV_FG);
    if (r->w_spec == TS_HUG) r->w_spec = (int16_t) LUMILANG_PX(r->pic ? PIC_SIDE(r->pic, w) : IMAGE_SIDE);
    if (r->h_spec == TS_HUG) r->h_spec = (int16_t) LUMILANG_PX(r->pic ? PIC_SIDE(r->pic, h) : IMAGE_SIDE);
    return true;
}

/* A stated bound on a size, else `dflt`, held to int16. */
static int16_t tree_bound(lumiv_t v, int32_t dflt)
{
    int32_t px = lumiv_ok(v) ? size_of(v, dflt) : dflt;
    return (int16_t) tree_clamp(0, px, INT16_MAX);
}

/* `min_*` and `max_*`: a floor and a ceiling on a worked-out size. */
static void tree_bounds(ctx_t *c, tree_node_t *r, lumiv_t node)
{
    r->min_w = tree_bound(P(c, node, LUMIK_MIN_WIDTH), 0);
    r->min_h = tree_bound(P(c, node, LUMIK_MIN_HEIGHT), 0);
    r->max_w = tree_bound(P(c, node, LUMIK_MAX_WIDTH), INT16_MAX);
    r->max_h = tree_bound(P(c, node, LUMIK_MAX_HEIGHT), INT16_MAX);
}

/* `grow` as a flex weight along the parent's flow; `fill` along it is a weight of 1, as is a spacer's. */
static void tree_grow(ctx_t *c, tree_node_t *r, lumiv_t node, int pkind)
{
    lumiv_t grow = P(c, node, LUMIK_GROW);
    bool fills = (pkind == TK_ROW ? r->w_spec : r->h_spec) == TS_FILL;
    int32_t weight = lumiv_ok(grow) ? lumiv_int(grow, 0) : fills;
    r->grow = (uint8_t) tree_clamp(0, weight, 255);
    if (r->kind == TK_SPACER && fills) r->grow = 1;
}

static void tree_kind_sizes(ctx_t *c, tree_node_t *r, lumiv_t node, int pkind);

/* Its sizes as stated, else the defaults: a container stretches across its parent's flow, the rest hugs, a spacer
 * fills along it, a slider is 14 px high; `min_*`/`max_*` bound a worked-out size; `grow` is a flex weight, `fill`
 * along the flow is a weight of 1; `wrap` breaks a row or col into tracks. */
static void tree_sizes(ctx_t *c, tree_node_t *r, lumiv_t node, int pkind, bool root)
{
    bool box = r->kind <= TK_COL || r->kind == TK_BUTTON;   /* a container stretches across the flow (apply_size()'s cross_default), a button too */
    int16_t cross = box ? TS_FILL : TS_HUG;
    (void) root;   /* a root hugs as any node outside a flow does (apply_size(): LV_SIZE_CONTENT where none is stated) */
    r->w_spec = tree_size_spec(P(c, node, LUMIK_WIDTH), pkind == TK_COL ? cross : TS_HUG);
    r->h_spec = tree_size_spec(P(c, node, LUMIK_HEIGHT), pkind == TK_ROW ? cross : TS_HUG);
    if (r->kind == TK_SPACER) {   /* spacer_defaults(): 1 px where no size is stated, growing along the flow */
        if (!lumiv_ok(P(c, node, LUMIK_WIDTH))) r->w_spec = pkind == TK_ROW ? TS_FILL : (int16_t) LUMILANG_PX(1);
        if (!lumiv_ok(P(c, node, LUMIK_HEIGHT))) r->h_spec = pkind == TK_COL ? TS_FILL : (int16_t) LUMILANG_PX(1);
    }
    if (r->kind == TK_SLIDER && r->h_spec == TS_HUG) r->h_spec = (int16_t) LUMILANG_PX(14);
    tree_kind_sizes(c, r, node, pkind);   /* kinds: a group's and a bar's default sizes */
    tree_bounds(c, r, node);
    tree_grow(c, r, node, pkind);
    if (r->kind <= TK_COL && r->kind != TK_BOX && lumiv_is_true(P(c, node, LUMIK_WRAP))) r->flags |= TF_WRAP;
}

/* Padding, gap, placement, and a scroller's 2.5 mm scrollbar lane added to its padding (apply_scroll()). */
/* @cost O(classes) per node; as tree_length */
static void tree_spacing(ctx_t *c, tree_node_t *r, lumiv_t node)
{
    int16_t pad = tree_length(c, node, LUMIK_PADDING);
    for (int side = 0; side < 4; side++) r->pad[side] = pad;
    r->gap = lumiv_ok(tree_key(c, node, LUMIK_GAP)) ? tree_length(c, node, LUMIK_GAP) : s_tree.theme_gap;
    r->justify = tree_place(P(c, node, LUMIK_JUSTIFY), LV_FLEX_ALIGN_START);
    r->align = tree_place(P(c, node, LUMIK_ALIGN), 0xFF);   /* 0xFF: unstated, items centre in a track at the start */
    lumiv_t scroll = P(c, node, LUMIK_SCROLL);
    if (!lumiv_is_str(scroll) || r->kind > TK_COL) return;
    int voc = lumiv_vocab(scroll);
    int16_t lane = (int16_t) (mm_milli_px(1500) + mm_milli_px(1000));
    if (voc == LUMIVV_X || voc == LUMIVV_BOTH) { r->flags |= TF_SCROLL_X; r->pad[2] += lane; }
    if (voc == LUMIVV_Y || voc == LUMIVV_BOTH) { r->flags |= TF_SCROLL_Y; r->pad[1] += lane; }
}

static void tlook_collect(ctx_t *c, tree_node_t *r, lumiv_t node);
static bool tree_kind_build(ctx_t *c, uint16_t at, lumiv_t node);
static bool tree_add_child(ctx_t *c, lumiv_t child, uint16_t at, int kind, uint16_t *last);
static void tree_input_read(ctx_t *c, tree_node_t *r, lumiv_t node);

/* What a kind reads beyond its box: a text, an icon, a bound value, a tap's or a hold's `set`, its states, its looks.
 * False: its picture refused the build. */
/* @cost O(classes x items x keys) per node; as tlook_collect */
static bool tree_kind_read(ctx_t *c, tree_node_t *r, lumiv_t node)
{
    if (r->kind == TK_LABEL || r->kind == TK_BUTTON) tree_text(c, r, node);
    if (r->kind == TK_IMAGE && !tree_image(c, r, node)) return false;
    if (r->kind == TK_SLIDER) tree_value(c, r, node);
    lumiv_t on = P(c, node, LUMIK_ON);
    if (tree_action_fires(lumiv_get(on, LUMIK_TAP))) r->flags |= TF_TAP;     /* values: a `set` to write or a verb to report */
    if (tree_action_fires(lumiv_get(on, LUMIK_HOLD))) r->flags |= TF_HOLD;
    tree_input_read(c, r, node);
    tree_states(c, r, node);
    tree_hidden(c, r, node);
    tlook_collect(c, r, node);
    return true;
}

/* One record and, depth first, its children's. -1: the document has what this POC does not draw, or a limit turned
 * the build back: more than TREE_MAX records in one tree, no memory for the next, a picture it cannot hold. */
/* @cost O(nodes x classes x items x keys) per build; nodes <= TREE_MAX, as tree_kind_read */
static int tree_add(ctx_t *c, lumiv_t node, uint16_t parent, int pkind)
{
    node = tree_instance(c, node);   /* kinds: an instance is its definition's root, in its scope */
    lumiv_t tv = P(c, node, LUMIK_TYPE);
    int kind = lumiv_is_str(tv) ? tree_kind(lumiv_vocab(tv)) : -1;
    if (kind < 0) return -1;
    if (s_tree.count >= TREE_MAX) {
        tree_refused("records");
        return -1;
    }
    if (s_tree.count == s_tree.cap) {   /* doubled as it fills, so a build holds at most twice its records */
        uint32_t room = LV_MIN(s_tree.cap * 2u, TREE_MAX);
        tree_node_t *more = lumilang_realloc(s_tree.n, sizeof(tree_node_t) * room);
        if (!more) {
            tree_refused("memory");
            return -1;
        }
        s_tree.n = more;
        s_tree.cap = (uint16_t) room;
    }
    uint16_t at = s_tree.count++;
    tree_node_t *r = &s_tree.n[at];
    memset(r, 0, sizeof *r);
    r->node = node.h;
    r->scope = node.s;
    r->parent = parent;
    r->first = r->next = TREE_NONE;
    r->kind = (uint8_t) kind;
    r->value = -1;
    scope_read_in(c, node.s);
    c->cls_valid = false;
    r->color = parent == TREE_NONE ? s_tree.color : s_tree.n[parent].color;
    tree_sizes(c, r, node, pkind, parent == TREE_NONE);
    tree_spacing(c, r, node);
    tree_paint(c, r, node);
    if (!tree_kind_read(c, r, node)) return -1;
    if (!tree_kind_build(c, at, node)) return -1;   /* kinds: a group hosted, a bar's or a slider's value and range */
    if (!tree_layout_read(c, r, node, pkind)) return -1;
    if (!tree_container(r) || kind == TK_SPACER) return at;
    uint16_t last = TREE_NONE;
    LUMIV_FOREACH(child, P(c, node, LUMIK_CHILDREN))
        if (!tree_add_child(c, child, at, kind, &last)) return -1;   /* shapes: linked after the last; a repeat's children once per instance */
    return at;
}
