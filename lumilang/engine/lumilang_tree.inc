#pragma once
/* POC, not for merge: a document drawn from LumiLang's own node records, with no lv_obj per node. The screen object is the
 * one lv_obj: LVGL's refresh hands its draw event a layer, its press events the pointer; layout, paint, hit test,
 * scroll, a tap's `set`, a bound slider and the repaint of what a state change moved are this file's. Kinds: row, col,
 * box, spacer, label, button (its `text`), image (an icon by name), slider (`bind`). A part of lumilang.c. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

#ifndef LUMILANG_TREE
#define LUMILANG_TREE 1
#endif

#if LUMILANG_TREE

#define TREE_NONE 0xFFFFu
#define TREE_MAX 256u
enum { TK_BOX, TK_ROW, TK_COL, TK_SPACER, TK_LABEL, TK_BUTTON, TK_IMAGE, TK_SLIDER };
enum { TF_SCROLL_X = 1, TF_SCROLL_Y = 2, TF_TAP = 4, TF_DYN = 8, TF_GROW = 16 };
/* A size as stated: px >= 0, else one of these, or TS_PCT - percent */
#define TS_HUG (-1)
#define TS_FILL (-2)
#define TS_PCT (-1000)

/* One drawn node: 60 B on a 32-bit target, text and icon outside it. */
typedef struct {
    uint16_t node, scope;              /* the document node and the scope it is read in */
    uint16_t parent, first, next;      /* record indexes; TREE_NONE: none */
    uint8_t kind, flags, justify, align;
    int16_t w_spec, h_spec;            /* TS_* or px */
    int16_t x, y, w, h;                /* the box on the screen, scroll applied */
    int16_t pad[4], gap;               /* top, right, bottom, left */
    int16_t scroll, extent;            /* a scroller's offset along its axis and its content's length */
    int16_t radius;
    lv_color_t bg, color;
    lv_opa_t bg_opa;
    uint16_t font;                     /* a role's vocabulary id; 0: the parent's */
    int16_t value;                     /* a slider's value in steps from min */
    char *text;                        /* lumilang_malloc'd; a label's or a button's */
    const lv_image_dsc_t *pic;
} tree_node_t;

typedef struct {
    tree_node_t *n;
    uint16_t count, cap;
    lv_obj_t *root;                    /* the one object: the screen */
    const lv_font_t *font;             /* the root's text font and colour, which every record inherits */
    lv_color_t color;
    int16_t press, scroller;           /* the record pressed and the scroller a drag moves; -1 none */
    lv_point_t down, last;
    bool dragging;
} tree_t;

static tree_t s_tree;
static lumilang_icon_t s_tree_icons[8];
static int s_tree_n_icons;

static bool tree_active(void) { return s_tree.n != NULL; }

static int32_t tree_slop(void) { return mm_milli_px(2000); }

static const lv_font_t *tree_font(const tree_node_t *r)
{
    for (; r; r = r->parent == TREE_NONE ? NULL : &s_tree.n[r->parent])
        if (r->font) return font_role_v(scaled_role_v(r->font));
    return s_tree.font;
}

static int16_t tree_size_spec(lumiv_t v, int16_t dflt)
{
    if (!lumiv_ok(v)) return dflt;
    if (lumiv_is_str(v) && lumiv_vocab(v) == LUMIVV_FILL) return TS_FILL;
    if (lumiv_is_str(v) && lumiv_vocab(v) == LUMIVV_HUG) return TS_HUG;
    if (lumiv_is_str(v) && lumiv_vocab(v) == LUMIVV_PCT) return (int16_t) (TS_PCT - luminode_int(v.d, v.h) / 100);
    int32_t px = size_of(v, 0);
    return (int16_t) LV_CLAMP(0, px, INT16_MAX);
}

/* A key the node states, else the last of its classes (its own `style` last) that states it: P() answers only the
 * layout half of a class, the paint half apply_styles() reads off each class as this does. */
static lumiv_t tree_key(ctx_t *c, lumiv_t node, int key)
{
    lumiv_t v = P(c, node, key);
    if (lumiv_ok(v)) return v;
    resolve_node_classes(c, node);
    for (int i = c->n_cls - 1; i >= 0; i--) {
        lumiv_t st = cls_node(c, i);
        v = patched_in(c, st, lumiv_get(st, LUMIK_WHEN), key);
        if (lumiv_ok(v)) return v;
    }
    return lumiv_none();
}

static int16_t tree_length(ctx_t *c, lumiv_t node, int key)
{
    lumiv_t v = tree_key(c, node, key);
    return lumiv_ok(v) ? (int16_t) length_of(c, v, key, "node", 0) : 0;
}

static uint8_t tree_place(lumiv_t v, uint8_t dflt)
{
    return lumiv_ok(v) ? (uint8_t) flex_align(v, (lv_flex_align_t) dflt) : dflt;
}

/* ------------------------------------------------------------------------------------------------- reading a node -- */

/* What a state change may move: a record's text, its paint (a picked class) and a slider's value. */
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
    if (r->text && !strcmp(r->text, shown)) return false;
    size_t len = strlen(shown);
    char *now = lumilang_malloc(len + 1);
    if (!now) return false;
    memcpy(now, shown, len + 1);
    free(r->text);
    r->text = now;
    return true;
}

static bool tree_paint(ctx_t *c, tree_node_t *r, lumiv_t node)
{
    lv_color_t bg = r->bg, color = r->color;
    lv_opa_t bg_opa = r->bg_opa;
    uint16_t font = r->font;
    c->cls_valid = false;   /* a picked class reads the state */
    lumiv_t v;
    if (lumiv_ok(v = tree_key(c, node, LUMIK_BACKGROUND_COLOR))) { r->bg = token_of(v); r->bg_opa = LV_OPA_COVER; }
    if (lumiv_ok(v = tree_key(c, node, LUMIK_COLOR))) r->color = token_of(v);
    if (lumiv_ok(v = tree_key(c, node, LUMIK_FONT))) r->font = (uint16_t) lumiv_vocab(v);
    r->radius = tree_length(c, node, LUMIK_BORDER_RADIUS);
    lumiv_t ref = patched(c, node, LUMIK_CLASS);
    if (lumiv_ok(ref) && value_is(ref) && value_string_reads(c, ref)) r->flags |= TF_DYN;
    return !lv_color_eq(bg, r->bg) || !lv_color_eq(color, r->color) || bg_opa != r->bg_opa || font != r->font;
}

static lumiv_t tree_bind(ctx_t *c, lumiv_t node, double *min, double *max, double *step)
{
    lumiv_t bind = P(c, node, LUMIK_BIND);
    lumiv_t lo = lumiv_get(bind, LUMIK_MIN), hi = lumiv_get(bind, LUMIK_MAX), st = lumiv_get(bind, LUMIK_STEP);
    *min = lumiv_ok(lo) ? lumiv_dbl(lo) : 0;
    *max = lumiv_ok(hi) ? lumiv_dbl(hi) : 100;
    *step = lumiv_ok(st) && lumiv_dbl(st) > 0 ? lumiv_dbl(st) : 1;
    return bind;
}

static bool tree_value(ctx_t *c, tree_node_t *r, lumiv_t node)
{
    double min, max, step;
    lumiv_t bind = tree_bind(c, node, &min, &max, &step);
    if (!lumiv_ok(bind)) return false;
    r->flags |= TF_DYN;
    lumiv_t now = bound(c, bind);
    double v = read_as_number(now) ? lumiv_dbl(now) : min;
    v = LV_CLAMP(min, v, max);
    int16_t steps = (int16_t) lround((v - min) / step);
    if (steps == r->value) return false;
    r->value = steps;
    return true;
}

/* ----------------------------------------------------------------------------------------------------- building -- */

static int tree_kind(int t)
{
    switch (t) {
    case LUMIVV_ROW: return TK_ROW;
    case LUMIVV_COL: return TK_COL;
    case LUMIVV_BOX: return TK_BOX;
    case LUMIVV_SPACER: return TK_SPACER;
    case LUMIVV_LABEL: return TK_LABEL;
    case LUMIVV_BUTTON: return TK_BUTTON;
    case LUMIVV_IMAGE: return TK_IMAGE;
    case LUMIVV_SLIDER: return TK_SLIDER;
    default: return -1;
    }
}

static bool tree_container(const tree_node_t *r) { return r->kind <= TK_SPACER || r->kind == TK_BUTTON; }

static void tree_image(ctx_t *c, tree_node_t *r, lumiv_t node)
{
    char line[LUMILANG_TEXT_MAX];
    const char *s;
    unsigned len;
    lumiv_t v = image_src(c, P(c, node, LUMIK_SRC), line, sizeof line, &s, &len);
    (void) v;
    lumilang_icon_t held = 0;
    r->pic = s ? image_icon(s, len, &held) : NULL;
    if (held && s_tree_n_icons < (int) (sizeof s_tree_icons / sizeof s_tree_icons[0])) s_tree_icons[s_tree_n_icons++] = held;
    else if (held) {   /* no room to hold it: drawn as nothing rather than from a released icon */
        icon_release(held);
        r->pic = NULL;
        LUMILOG(W, 193, "tree POC: more than %d held icons; '%.*s' not drawn", (int) (sizeof s_tree_icons / sizeof s_tree_icons[0]),
             (int) len, s);
    }
    lumiv_t tint = P(c, node, LUMIK_TINT);
    r->color = lumiv_ok(tint) ? token_of(tint) : token_by_id(LUMIVV_FG);
    if (r->w_spec == TS_HUG) r->w_spec = (int16_t) LUMILANG_PX(r->pic ? PIC_SIDE(r->pic, w) : IMAGE_SIDE);
    if (r->h_spec == TS_HUG) r->h_spec = (int16_t) LUMILANG_PX(r->pic ? PIC_SIDE(r->pic, h) : IMAGE_SIDE);
}

/* Its sizes as stated, else the defaults: a container stretches across its parent's flow, the rest hugs, a spacer
 * fills along it, a slider is 14 px high. */
static void tree_sizes(ctx_t *c, tree_node_t *r, lumiv_t node, int pkind, bool root)
{
    bool box = r->kind <= TK_COL;
    int16_t cross = box ? TS_FILL : TS_HUG, other = root ? TS_FILL : TS_HUG;
    r->w_spec = tree_size_spec(P(c, node, LUMIK_WIDTH), pkind == TK_COL ? cross : other);
    r->h_spec = tree_size_spec(P(c, node, LUMIK_HEIGHT), pkind == TK_ROW ? cross : other);
    if (r->kind == TK_SPACER && pkind == TK_ROW) r->w_spec = TS_FILL;
    if (r->kind == TK_SPACER && pkind == TK_COL) r->h_spec = TS_FILL;
    if (r->kind == TK_SLIDER && r->h_spec == TS_HUG) r->h_spec = (int16_t) LUMILANG_PX(14);
}

/* Padding, gap, placement, and a scroller's 2.5 mm scrollbar lane added to its padding (apply_scroll()). */
static void tree_spacing(ctx_t *c, tree_node_t *r, lumiv_t node)
{
    int16_t pad = tree_length(c, node, LUMIK_PADDING);
    for (int side = 0; side < 4; side++) r->pad[side] = pad;
    r->gap = tree_length(c, node, LUMIK_GAP);
    r->justify = tree_place(P(c, node, LUMIK_JUSTIFY), LV_FLEX_ALIGN_START);
    r->align = tree_place(P(c, node, LUMIK_ALIGN), 0xFF);   /* 0xFF: unstated, items centre in a track at the start */
    lumiv_t scroll = P(c, node, LUMIK_SCROLL);
    if (!lumiv_is_str(scroll) || r->kind > TK_COL) return;
    int voc = lumiv_vocab(scroll);
    int16_t lane = (int16_t) (mm_milli_px(1500) + mm_milli_px(1000));
    if (voc == LUMIVV_X || voc == LUMIVV_BOTH) { r->flags |= TF_SCROLL_X; r->pad[2] += lane; }
    if (voc == LUMIVV_Y || voc == LUMIVV_BOTH) { r->flags |= TF_SCROLL_Y; r->pad[1] += lane; }
}

/* What a kind reads beyond its box: a text, an icon, a bound value, a tap's `set`. */
static void tree_kind_read(ctx_t *c, tree_node_t *r, lumiv_t node)
{
    if (r->kind == TK_LABEL || r->kind == TK_BUTTON) tree_text(c, r, node);
    if (r->kind == TK_IMAGE) tree_image(c, r, node);
    if (r->kind == TK_SLIDER) tree_value(c, r, node);
    if (r->kind == TK_BUTTON && lumiv_ok(lumiv_get(lumiv_get(P(c, node, LUMIK_ON), LUMIK_TAP), LUMIK_SET))) r->flags |= TF_TAP;
}

/* One record and, depth first, its children's. -1: the document has what this POC does not draw. */
static int tree_add(ctx_t *c, lumiv_t node, uint16_t parent, int pkind)
{
    lumiv_t tv = P(c, node, LUMIK_TYPE);
    int kind = lumiv_is_str(tv) ? tree_kind(lumiv_vocab(tv)) : -1;
    if (kind < 0 || s_tree.count >= TREE_MAX) return -1;
    if (s_tree.count == s_tree.cap) {   /* doubled as it fills, so a build holds at most twice its records */
        tree_node_t *more = lumilang_realloc(s_tree.n, sizeof(tree_node_t) * s_tree.cap * 2u);
        if (!more) return -1;
        s_tree.n = more;
        s_tree.cap = (uint16_t) (s_tree.cap * 2u);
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
    c->fs = LUMIS_INDEX(node.s);
    c->cls_valid = false;
    r->color = parent == TREE_NONE ? s_tree.color : s_tree.n[parent].color;
    tree_sizes(c, r, node, pkind, parent == TREE_NONE);
    tree_spacing(c, r, node);
    tree_paint(c, r, node);
    tree_kind_read(c, r, node);
    if (!tree_container(r) || kind == TK_SPACER) return at;
    uint16_t last = TREE_NONE;
    LUMIV_FOREACH(child, P(c, node, LUMIK_CHILDREN)) {
        int k = tree_add(c, child, at, kind);
        if (k < 0) return -1;
        r = &s_tree.n[at];
        if (last == TREE_NONE) r->first = (uint16_t) k;
        else s_tree.n[last].next = (uint16_t) k;
        last = (uint16_t) k;
    }
    return at;
}

/* ------------------------------------------------------------------------------------------------------- layout -- */

static lv_point_t tree_text_size(const tree_node_t *r)
{
    lv_text_attributes_t attributes = { 0 };
    attributes.max_width = LV_COORD_MAX;
    attributes.text_flags = LV_TEXT_FLAG_FIT;
    lv_point_t size;
    lv_text_get_size_attributes(&size, r->text ? r->text : "", tree_font(r), &attributes);
    return size;
}

static int32_t tree_spec_px(int16_t spec, int32_t room)
{
    if (spec >= 0) return spec;
    if (spec <= TS_PCT) return room * (TS_PCT - spec) / 100;
    return -1;
}

static int32_t tree_text_extent(const tree_node_t *r, bool horizontal)
{
    if (!r->text || (r->kind != TK_LABEL && r->kind != TK_BUTTON)) return 0;
    lv_point_t size = tree_text_size(r);
    return horizontal ? size.x : size.y;
}

/* Whether `r` lays its children out along this axis, and its padding across it. */
static bool tree_flows_along(const tree_node_t *r, bool horizontal) { return (r->kind == TK_ROW) == horizontal && (r->kind == TK_ROW || r->kind == TK_COL); }
static int32_t tree_pad_sum(const tree_node_t *r, bool horizontal) { return horizontal ? r->pad[1] + r->pad[3] : r->pad[0] + r->pad[2]; }
static bool tree_flexible(int16_t spec) { return spec == TS_FILL || spec <= TS_PCT; }

/* A record's size on one axis in `room`: stated, a share of it, all of it (fill), or, where it hugs, its text, else its
 * children with the gap and padding (recursing, so one function and no forward declaration). */
static int32_t tree_measure(uint16_t at, bool horizontal, int32_t room)
{
    tree_node_t *r = &s_tree.n[at];
    int16_t spec = horizontal ? r->w_spec : r->h_spec;
    int32_t px = tree_spec_px(spec, room);
    if (px >= 0) return px;
    if (spec == TS_FILL) return room;
    if (r->kind == TK_LABEL) return tree_text_extent(r, horizontal);
    int32_t along = 0, across = tree_text_extent(r, horizontal), n = 0;
    for (uint16_t k = r->first; k != TREE_NONE; k = s_tree.n[k].next, n++) {
        int32_t size = tree_flexible(horizontal ? s_tree.n[k].w_spec : s_tree.n[k].h_spec) ? 0 : tree_measure(k, horizontal, 0);
        along += size;
        across = LV_MAX(across, size);
    }
    if (n > 1) along += (n - 1) * r->gap;
    return (tree_flows_along(r, horizontal) ? along : across) + tree_pad_sum(r, horizontal);
}

/* lv_flex.c's place_content(), as runs_place() ports it. */
/* A container's content box and its children's track, measured once per layout. */
typedef struct {
    int32_t cx, cy, cw, ch;   /* content box */
    int32_t fixed, n, grow, track;
    bool row;
} tree_flow_t;

/* Every child sized in the content box; what the fixed ones take along the flow and the widest across it. */
static tree_flow_t tree_measure_kids(tree_node_t *r)
{
    tree_flow_t f = { .cx = r->x + r->pad[3], .cy = r->y + r->pad[0], .cw = r->w - r->pad[1] - r->pad[3],
                      .ch = r->h - r->pad[0] - r->pad[2] };
    f.row = r->kind == TK_ROW;
    bool flow = tree_flows_along(r, f.row);
    for (uint16_t k = r->first; k != TREE_NONE; k = s_tree.n[k].next, f.n++) {
        tree_node_t *q = &s_tree.n[k];
        q->w = (int16_t) tree_measure(k, true, f.cw);
        q->h = (int16_t) tree_measure(k, false, f.ch);
        q->flags = (uint8_t) (q->flags & ~TF_GROW);
        if (flow && (f.row ? q->w_spec : q->h_spec) == TS_FILL) { f.grow++; q->flags |= TF_GROW; }
        else f.fixed += f.row ? q->w : q->h;
        f.track = LV_MAX(f.track, f.row ? q->h : q->w);
    }
    return f;
}

/* A box's children at its content's start, a button's centred. */
static void tree_place_box(const tree_node_t *r, const tree_flow_t *f)
{
    bool centre = r->kind == TK_BUTTON;
    for (uint16_t k = r->first; k != TREE_NONE; k = s_tree.n[k].next) {
        tree_node_t *q = &s_tree.n[k];
        q->x = (int16_t) (f->cx + (centre ? (f->cw - q->w) / 2 : 0));
        q->y = (int16_t) (f->cy + (centre ? (f->ch - q->h) / 2 : 0));
    }
}

/* `fill` children share what is left in whole pixels, the last taking what rounding left (patch 0010); the track's
 * length along the flow. */
static int32_t tree_grow_shares(const tree_node_t *r, const tree_flow_t *f)
{
    int32_t gaps = (f->n - 1) * r->gap, left = LV_MAX((f->row ? f->cw : f->ch) - f->fixed - gaps, 0);
    if (!f->grow) return f->fixed + gaps;
    int32_t share = left / f->grow, seen = 0, extent = f->fixed + gaps + left;
    for (uint16_t k = r->first; k != TREE_NONE; k = s_tree.n[k].next) {
        tree_node_t *q = &s_tree.n[k];
        if (!(q->flags & TF_GROW)) continue;
        int32_t size = ++seen == f->grow ? left : share;
        left -= size;
        if (f->row) q->w = (int16_t) size; else q->h = (int16_t) size;
    }
    return extent;
}

/* A child's place across its track: lv_flex.c centres on an even track. */
static int32_t tree_cross_offset(lv_flex_align_t cross, int32_t track, int32_t size)
{
    if (cross == LV_FLEX_ALIGN_CENTER) return (((track + 1) & ~1) - size) / 2;
    return cross == LV_FLEX_ALIGN_END ? track - size : 0;
}

/* lv_flex's placement: justify along the flow, the track placed by `align` (start when unstated) and each child in it
 * by `align` (centred when unstated, on lv_flex.c's even track); a scroller's offset applied. */
static void tree_place_flow(tree_node_t *r, const tree_flow_t *f, int32_t extent)
{
    int32_t start = f->row ? f->cx : f->cy, gap = 0;
    runs_place((lv_flex_align_t) r->justify, f->row ? f->cw : f->ch, extent, f->n, &start, &gap);
    gap += r->gap;
    bool unstated = r->align == 0xFF;
    lv_flex_align_t cross = unstated ? LV_FLEX_ALIGN_CENTER : (lv_flex_align_t) r->align;
    int32_t track_at = f->row ? f->cy : f->cx, unused = 0;
    runs_place(unstated ? LV_FLEX_ALIGN_START : cross, f->row ? f->ch : f->cw, f->track, 1, &track_at, &unused);
    if (r->flags & (f->row ? TF_SCROLL_X : TF_SCROLL_Y)) {
        r->extent = (int16_t) extent;
        start -= r->scroll;
    }
    for (uint16_t k = r->first; k != TREE_NONE; k = s_tree.n[k].next) {
        tree_node_t *q = &s_tree.n[k];
        int32_t place = track_at + tree_cross_offset(cross, f->track, f->row ? q->h : q->w);
        q->x = (int16_t) (f->row ? start : place);
        q->y = (int16_t) (f->row ? place : start);
        start += (f->row ? q->w : q->h) + gap;
    }
}

static void tree_layout(uint16_t at)
{
    tree_node_t *r = &s_tree.n[at];
    if (r->first == TREE_NONE) return;
    tree_flow_t f = tree_measure_kids(r);
    if (tree_flows_along(r, f.row)) tree_place_flow(r, &f, tree_grow_shares(r, &f));
    else tree_place_box(r, &f);
    for (uint16_t k = r->first; k != TREE_NONE; k = s_tree.n[k].next) tree_layout(k);
}

static void tree_layout_all(void)
{
    tree_node_t *root = &s_tree.n[0];
    root->x = 0;
    root->y = 0;
    root->w = (int16_t) lv_display_get_horizontal_resolution(NULL);
    root->h = (int16_t) (lv_display_get_vertical_resolution(NULL) - s_bar_inset);
    tree_layout(0);
}

static void tree_area(const tree_node_t *r, lv_area_t *a)
{
    lv_area_set(a, r->x, r->y, r->x + r->w - 1, r->y + r->h - 1);
}

static void tree_invalidate(const tree_node_t *r, int32_t grow)
{
    lv_area_t a;
    tree_area(r, &a);
    lv_area_increase(&a, grow, grow);
    lv_inv_area(NULL, &a);
}

/* -------------------------------------------------------------------------------------------------------- paint -- */

static void tree_draw_text(lv_layer_t *layer, const tree_node_t *r, const lv_area_t *box, bool centre)
{
    if (!r->text || !r->text[0]) return;
    lv_draw_label_dsc_t label;
    lv_draw_label_dsc_init(&label);
    label.base.layer = layer;
    label.font = tree_font(r);
    label.color = r->color;
    label.text = r->text;
    label.text_static = 1;
    label.flag = LV_TEXT_FLAG_FIT;
    lv_area_t at = *box;
    if (centre) {
        lv_point_t size = tree_text_size(r);
        at.x1 = box->x1 + lv_area_get_width(box) / 2 - size.x / 2;   /* lv_obj_center()'s halves, each truncated */
        at.y1 = box->y1 + lv_area_get_height(box) / 2 - size.y / 2;
        at.x2 = at.x1 + size.x - 1;
        at.y2 = at.y1 + size.y - 1;
    }
    lv_draw_label(layer, &label, &at);
}

static void tree_draw_slider(lv_layer_t *layer, const tree_node_t *r, ctx_t *c, const lv_area_t *box)
{
    double min, max, step;
    tree_bind(c, lumiv_at_scope(s_doc_owned, r->node, r->scope), &min, &max, &step);
    int32_t total = (int32_t) lround((max - min) / step);
    lv_draw_rect_dsc_t paint;
    lv_draw_rect_dsc_init(&paint);
    paint.bg_color = token_by_id(LUMIVV_SURFACE_3);
    paint.radius = LV_RADIUS_CIRCLE;
    lv_draw_rect(layer, &paint, box);
    lv_area_t fill = *box;
    fill.x2 = box->x1 + (int32_t) ((int64_t) lv_area_get_width(box) * LV_MAX(r->value, 0) / LV_MAX(total, 1)) - 1;
    paint.bg_color = token_by_id(LUMIVV_ACCENT);
    if (fill.x2 >= fill.x1) lv_draw_rect(layer, &paint, &fill);
    int32_t size = lv_area_get_height(box), pad = LUMILANG_PX(lv_dpx(6));
    lv_area_t knob = { fill.x2 - (size >> 1), box->y1, fill.x2 - (size >> 1) + size - 1, box->y2 };
    lv_area_increase(&knob, pad, pad);
    paint.bg_color = token_by_id(LUMIVV_FG);
    lv_draw_rect(layer, &paint, &knob);
}

static void tree_draw_scrollbar(lv_layer_t *layer, const tree_node_t *r)
{
    /* lv_obj_get_scrollbar_area() with the default theme's scrollbar (its pad 7 and width 5 at LV_DPI_DEF) */
    int32_t content = r->extent + r->pad[1] + r->pad[3];
    if (!(r->flags & TF_SCROLL_X) || content <= r->w) return;
    int32_t space = LV_DPX_CALC(LV_DPI_DEF, 7), thick = LV_DPX_CALC(LV_DPI_DEF, 5);
    int32_t len = LV_MIN(LV_MAX((int32_t) ((int64_t) (r->w - 2 * space) * r->w / content), LV_DPX(10)), r->w);
    int32_t rem = r->w - 2 * space - len, right = content - r->w - r->scroll;
    int32_t x = r->x + space + rem - (int32_t) ((int64_t) rem * right / (content - r->w));
    lv_area_t a = { x, r->y + r->h - space - thick, x + len - 1, r->y + r->h - 1 - space };
    lv_draw_rect_dsc_t paint;
    lv_draw_rect_dsc_init(&paint);
    paint.bg_color = token_by_id(LUMIVV_MUTED);
    paint.bg_opa = lumilang_theme_inks_only() ? LV_OPA_COVER : LV_OPA_70;
    paint.radius = LV_RADIUS_CIRCLE;
    lv_draw_rect(layer, &paint, &a);
}

static void tree_draw(lv_layer_t *layer, ctx_t *c, uint16_t at, const lv_area_t *clip)
{
    const tree_node_t *r = &s_tree.n[at];
    lv_area_t box, here;
    tree_area(r, &box);
    lv_area_t reach = box;
    if (r->kind == TK_SLIDER) lv_area_increase(&reach, LUMILANG_PX(lv_dpx(6)) + r->h / 2, LUMILANG_PX(lv_dpx(6)));
    if (!lv_area_intersect(&here, &reach, clip)) return;
    const lv_area_t clip_was = layer->_clip_area;
    layer->_clip_area = here;
    if (r->bg_opa > LV_OPA_MIN && r->kind != TK_LABEL) {
        lv_draw_rect_dsc_t paint;
        lv_draw_rect_dsc_init(&paint);
        paint.bg_color = r->bg;
        paint.bg_opa = r->bg_opa;
        paint.radius = r->radius;
        lv_draw_rect(layer, &paint, &box);
    }
    if (r->kind == TK_LABEL) tree_draw_text(layer, r, &box, false);
    else if (r->kind == TK_BUTTON) tree_draw_text(layer, r, &box, true);
    else if (r->kind == TK_SLIDER) tree_draw_slider(layer, r, c, &box);
    else if (r->kind == TK_IMAGE && r->pic) {
        lv_draw_image_dsc_t image;
        lv_draw_image_dsc_init(&image);
        image.base.layer = layer;
        image.src = r->pic;
        int32_t iw = r->pic->header.w, ih = r->pic->header.h;
        int32_t scale = LV_MIN(r->w * LV_SCALE_NONE / LV_MAX(iw, 1), r->h * LV_SCALE_NONE / LV_MAX(ih, 1));
        image.scale_x = image.scale_y = scale;
        image.pivot.x = iw / 2;
        image.pivot.y = ih / 2;
        image.recolor = r->color;
        image.antialias = PICTURE_ANTIALIAS;
        lv_area_set(&image.image_area, r->x + (r->w - iw) / 2, r->y + (r->h - ih) / 2, r->x + (r->w - iw) / 2 + iw - 1,
                    r->y + (r->h - ih) / 2 + ih - 1);   /* centred, scaled about its centre */
        lv_draw_image(layer, &image, &image.image_area);
    }
    if (tree_container(r)) {
        lv_area_t kids;
        if (lv_area_intersect(&kids, &box, clip))
            for (uint16_t k = r->first; k != TREE_NONE; k = s_tree.n[k].next) tree_draw(layer, c, k, &kids);
        layer->_clip_area = here;
        tree_draw_scrollbar(layer, r);
    }
    layer->_clip_area = clip_was;
}

static lumilang_report_t s_tree_rep;

static ctx_t tree_ctx(void)
{
    return (ctx_t) { .doc = s_doc_owned, .scopes = s_scopes_owned, .styles = lumiv_get(lumiv_of(s_doc_owned, luminode_root(s_doc_owned)), LUMIK_CLASSES),
                     .state = s_state_owned ? lumiv_of(s_state_owned, luminode_root(s_state_owned)) : lumiv_none(), .rep = &s_tree_rep };
}

static void tree_draw_cb(lv_event_t *e)
{
    if (!tree_active() || !s_doc_owned) return;
    lv_layer_t *layer = lv_event_get_layer(e);
    ctx_t c = tree_ctx();
    tree_draw(layer, &c, 0, &layer->_clip_area);
}

/* -------------------------------------------------------------------------------------------------------- input -- */

/* The topmost record under `p` that takes a press (a tap, a slider) or scrolls; -1 none. */
static int tree_hit(uint16_t at, lv_point_t p, bool scrolls)
{
    const tree_node_t *r = &s_tree.n[at];
    lv_area_t box;
    tree_area(r, &box);
    if (r->kind == TK_SLIDER) lv_area_increase(&box, 0, LUMILANG_PX(lv_dpx(6)));
    if (!lv_area_is_point_on(&box, &p, 0)) return -1;
    int found = -1;
    if (tree_container(r))
        for (uint16_t k = r->first; k != TREE_NONE; k = s_tree.n[k].next) {
            int h = tree_hit(k, p, scrolls);
            if (h >= 0) found = h;   /* a later sibling draws over an earlier one */
        }
    if (found >= 0) return found;
    bool takes = scrolls ? (r->flags & (TF_SCROLL_X | TF_SCROLL_Y)) : (r->flags & TF_TAP) || r->kind == TK_SLIDER;
    return takes ? at : -1;
}

static void tree_slide(ctx_t *c, tree_node_t *r, int32_t x, bool held)
{
    double min, max, step;
    lumiv_t bind = tree_bind(c, lumiv_at_scope(s_doc_owned, r->node, r->scope), &min, &max, &step);
    unsigned len = 0;
    const char *key = binding_key(bind, &len);
    if (!key || len >= LUMILANG_LOCAL_KEY) return;
    char name[LUMILANG_LOCAL_KEY];
    memcpy(name, key, len);
    name[len] = '\0';
    int32_t total = (int32_t) lround((max - min) / step);
    int32_t steps = (int32_t) (((int64_t) (x - r->x) * total + r->w / 2) / LV_MAX(r->w, 1));
    steps = LV_CLAMP(0, steps, total);
    local_put_num(name, min + steps * step, held);
    local_repaint(true, true);
}

static void tree_scroll_by(tree_node_t *r, int32_t delta)
{
    int32_t view = r->w - r->pad[1] - r->pad[3];
    int32_t to = LV_CLAMP(0, r->scroll - delta, LV_MAX(r->extent - view, 0));   /* no momentum, no elastic end */
    if (to == r->scroll) return;
    r->scroll = (int16_t) to;
    tree_layout((uint16_t) (r - s_tree.n));
    tree_invalidate(r, 0);
}

static void tree_on_press(ctx_t *c, lv_point_t p)
{
    s_tree.press = (int16_t) tree_hit(0, p, false);
    s_tree.scroller = (int16_t) tree_hit(0, p, true);
    s_tree.down = s_tree.last = p;
    s_tree.dragging = false;
    if (s_tree.press >= 0 && s_tree.n[s_tree.press].kind == TK_SLIDER) tree_slide(c, &s_tree.n[s_tree.press], p.x, true);
}

/* A slider follows the finger; past the 2 mm slop a scroller does. */
static void tree_on_move(ctx_t *c, tree_node_t *pressed, lv_point_t p)
{
    if (pressed && pressed->kind == TK_SLIDER) {
        if (p.x != s_tree.last.x) tree_slide(c, pressed, p.x, true);
    } else if (s_tree.scroller >= 0) {
        if (!s_tree.dragging && LV_ABS(p.x - s_tree.down.x) >= tree_slop()) {
            s_tree.dragging = true;
            s_tree.last = s_tree.down;
        }
        if (s_tree.dragging) tree_scroll_by(&s_tree.n[s_tree.scroller], p.x - s_tree.last.x);
    }
    s_tree.last = p;
}

/* A lift that was no drag: a slider lands on its step, a button inside its box fires its `set`. */
static void tree_on_release(ctx_t *c, tree_node_t *pressed, lv_point_t p)
{
    if (pressed->kind == TK_SLIDER) {
        tree_slide(c, pressed, p.x, false);
        return;
    }
    lv_area_t box;
    tree_area(pressed, &box);
    if (!(pressed->flags & TF_TAP) || !lv_area_is_point_on(&box, &p, 0)) return;
    lumiv_t set = lumiv_get(lumiv_get(P(c, lumiv_at_scope(s_doc_owned, pressed->node, pressed->scope), LUMIK_ON), LUMIK_TAP), LUMIK_SET);
    if (lumiv_ok(set)) set_write(set.h, set.s);
}

static void tree_press_cb(lv_event_t *e)
{
    if (!tree_active() || !s_doc_owned) return;
    lv_event_code_t code = lv_event_get_code(e);
    lv_point_t p;
    lv_indev_get_point(lv_indev_active(), &p);
    ctx_t c = tree_ctx();
    tree_node_t *pressed = s_tree.press >= 0 ? &s_tree.n[s_tree.press] : NULL;
    if (code == LV_EVENT_PRESSED) tree_on_press(&c, p);
    else if (code == LV_EVENT_PRESSING) tree_on_move(&c, pressed, p);
    else if (code == LV_EVENT_RELEASED && pressed && !s_tree.dragging) tree_on_release(&c, pressed, p);
    if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) s_tree.press = s_tree.scroller = -1;
}

/* ------------------------------------------------------------------------------------------- build, patch, free -- */

static void tree_free(void)
{
    for (uint16_t i = 0; s_tree.n && i < s_tree.count; i++) free(s_tree.n[i].text);
    free(s_tree.n);
    for (int i = 0; i < s_tree_n_icons; i++) icon_release(s_tree_icons[i]);
    s_tree_n_icons = 0;
    s_tree = (tree_t) { .press = -1, .scroller = -1 };
}

/* A document whose `id` begins "tree" is drawn from records (the POC's switch, so one image runs both paths). */
static bool tree_wanted(lumiv_t doc)
{
    unsigned len = 0;
    lumiv_t id = lumiv_get(doc, LUMIK_ID);
    const char *s = lumiv_is_str(id) ? lumiv_span(id, &len) : NULL;
    return s && len >= 4 && !memcmp(s, "tree", 4);
}

/* The screen object is `parent`, the only lv_obj: NULL when the document holds a kind the POC does not draw. */
static lv_obj_t *tree_build(ctx_t *c, lv_obj_t *parent, lumiv_t root)
{
    tree_free();
    s_tree.cap = 8;
    s_tree.n = lumilang_malloc(sizeof(tree_node_t) * s_tree.cap);
    if (!s_tree.n) return NULL;
    s_tree.font = lv_obj_get_style_text_font(parent, LV_PART_MAIN);
    s_tree.color = lv_obj_get_style_text_color(parent, LV_PART_MAIN);
    if (tree_add(c, root, TREE_NONE, -1) < 0) {
        LUMILOG(W, 192, "tree POC: a kind it does not draw, or more than %u nodes", TREE_MAX);
        tree_free();
        return NULL;
    }
    tree_node_t *fitted = lumilang_trim(s_tree.n, sizeof(tree_node_t) * s_tree.count);   /* the records, no room past them */
    if (fitted) {
        s_tree.n = fitted;
        s_tree.cap = s_tree.count;
    }
    c->rep->nodes += s_tree.count;
    tree_layout_all();
    lv_obj_remove_flag(parent, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(parent, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(parent, tree_draw_cb, LV_EVENT_DRAW_MAIN, NULL);
    lv_obj_add_event_cb(parent, tree_press_cb, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(parent, tree_press_cb, LV_EVENT_PRESSING, NULL);
    lv_obj_add_event_cb(parent, tree_press_cb, LV_EVENT_RELEASED, NULL);
    lv_obj_add_event_cb(parent, tree_press_cb, LV_EVENT_PRESS_LOST, NULL);
    s_tree.root = parent;
    s_tree.press = s_tree.scroller = -1;
    return parent;
}

/* The tree laid out again; what moved repaints where it was and where it is. */
static void tree_relayout(void)
{
    lv_area_t *was = lumilang_malloc(sizeof(lv_area_t) * s_tree.count);
    for (uint16_t i = 0; was && i < s_tree.count; i++) tree_area(&s_tree.n[i], &was[i]);
    tree_layout_all();
    for (uint16_t i = 0; i < s_tree.count; i++) {
        lv_area_t now;
        tree_area(&s_tree.n[i], &now);
        if (was && !memcmp(&was[i], &now, sizeof now)) continue;
        if (was) lv_inv_area(NULL, &was[i]);
        lv_inv_area(NULL, &now);
        if (!was) break;   /* no room to compare: the root's box, the whole screen */
    }
    free(was);
}

/* render_tree()'s choice: the records for a screen document that asks for them, else NULL and the objects. */
static lv_obj_t *tree_or_objects(ctx_t *c, lv_obj_t *parent, lumiv_t doc, lumiv_t root, bool record)
{
    return lumiv_ok(root) && record && tree_wanted(doc) ? tree_build(c, parent, root) : NULL;
}

/* Every record that reads the state, read again; what moved repaints, a size that moved lays the tree out again. */
static void tree_patch(lumiv_t state)
{
    if (!tree_active()) return;
    ctx_t context = tree_ctx(), *c = &context;
    context.state = state;
    bool relayout = false;
    for (uint16_t i = 0; i < s_tree.count; i++) {
        tree_node_t *r = &s_tree.n[i];
        if (!(r->flags & TF_DYN)) continue;
        lumiv_t node = lumiv_at_scope(c->doc, r->node, r->scope);
        c->fs = LUMIS_INDEX(r->scope);
        bool moved = tree_paint(c, r, node);
        if (r->kind == TK_LABEL || r->kind == TK_BUTTON) {
            lv_point_t was = r->kind == TK_LABEL ? tree_text_size(r) : (lv_point_t) { 0, 0 };
            if (tree_text(c, r, node)) {
                moved = true;
                if (r->kind == TK_LABEL) {
                    lv_point_t now = tree_text_size(r);
                    relayout |= was.x != now.x || was.y != now.y;
                }
            }
        }
        if (r->kind == TK_SLIDER && tree_value(c, r, node))
            tree_invalidate(r, LUMILANG_PX(lv_dpx(6)) + r->h);
        if (moved) tree_invalidate(r, 0);
    }
    if (relayout) tree_relayout();
}

#else
static bool tree_active(void) { return false; }
static lv_obj_t *tree_or_objects(ctx_t *c, lv_obj_t *parent, lumiv_t doc, lumiv_t root, bool record)
{
    (void) c; (void) parent; (void) doc; (void) root; (void) record;
    return NULL;
}
static void tree_patch(lumiv_t state) { (void) state; }
static void tree_free(void) {}
#endif
