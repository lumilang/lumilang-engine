#pragma once
/* POC, not for merge: a document drawn from LumiLang's own node records, with no lv_obj per node; the screen is the one
 * object. Layout, paint, hit test, scroll, taps, holds, a bound slider, looks on LumiLang's own clock and, under
 * LUMILANG_TREE_REFR, the dirty areas, bands and flushes are this file's. Kinds: row, col, box, spacer, label, button,
 * image, slider. A part of lumilang.c. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

#ifndef LUMILANG_TREE
#define LUMILANG_TREE 1
#endif
#ifndef LUMILANG_TREE_REFR
#define LUMILANG_TREE_REFR 1   /* LumiLang owns the refresh of a record screen: its invalid areas, bands and flushes */
#endif

#if LUMILANG_TREE
#include "lumilang_dump.h"   /* the record dump hook */

#define TREE_NONE 0xFFFFu
#define TREE_MAX 256u
#define TREE_INV_MAX 32u            /* LV_INV_BUF_SIZE: the dirty areas kept between two refreshes */
#define TREE_LOOK_ENTRIES 16u       /* a record's `while` entries, the schema's maxItems, plus its native looks */
#define TREE_LOOK_SETS 32u
#define TREE_HOLD_MS 400            /* LV_INDEV_DEF_LONG_PRESS_TIME: a hold fires at this */
enum { TK_BOX, TK_ROW, TK_COL, TK_SPACER, TK_LABEL, TK_BUTTON, TK_IMAGE, TK_SLIDER };
enum { TF_SCROLL_X = 1, TF_SCROLL_Y = 2, TF_TAP = 4, TF_DYN = 8, TF_GROW = 16, TF_WRAP = 32, TF_HIDDEN = 64, TF_HOLD = 128 };
enum { TST_PRESSED = 1, TST_DISABLED = 2, TST_CHECKED = 4, TST_OWN_COLOR = 8 };   /* a record's own states; OWN_COLOR: it states a `color` */
/* A size as stated: px >= 0, else one of these, or TS_PCT - percent */
#define TS_HUG (-1)
#define TS_FILL (-2)
#define TS_PCT (-1000)

/* One drawn node: 76 B on a 32-bit target, text, icon and looks outside it. */
typedef struct {
    uint16_t node, scope;              /* the document node and the scope it is read in */
    uint16_t parent, first, next;      /* record indexes; TREE_NONE: none */
    uint8_t kind, flags, justify, align;
    int16_t w_spec, h_spec;            /* TS_* or px */
    int16_t min_w, min_h, max_w, max_h;   /* a floor and a ceiling on a worked-out size; 0 and INT16_MAX unstated */
    int16_t x, y, w, h;                /* the box on the screen, scroll applied */
    int16_t pad[4], gap;               /* top, right, bottom, left */
    int16_t scroll, extent;            /* a scroller's offset along its axis and its content's length */
    int16_t radius;
    lv_color_t bg, color;
    lv_opa_t bg_opa;
    uint8_t grow;                      /* a flex weight along the parent's flow; 0 none */
    uint8_t state;                     /* TST_* */
    uint16_t font;                     /* a role's vocabulary id; 0: the parent's */
    uint16_t look;                     /* 1 + the record's look block; 0 none */
    int16_t value;                     /* a slider's value in steps from min */
    char *text;                        /* lumilang_malloc'd; a label's or a button's */
    const lv_image_dsc_t *pic;
} tree_node_t;

/* ---- looks: what a state or a condition changes about a record's paint, and the move between two looks ---- */

enum { TLP_BG, TLP_TEXT, TLP_BG_OPA, TLP_RADIUS, TLP_DARKEN, TLP_GROW, TLP__N };   /* DARKEN: a recolour over the subtree; GROW: px each side */
enum { TLC_STATE, TLC_BIND };                        /* an entry's condition: a record state, or a truthy binding */
enum { TLM_LOOK, TLM_NATIVE };                       /* a set's mix: a `while` look's (TRIG_SPAN), or LVGL's style transition's (0..255) */
static const unsigned char TLOOK_KEY[TLP__N] = { LUMIK_BACKGROUND_COLOR, LUMIK_COLOR, LUMIK_BACKGROUND_OPACITY, LUMIK_BORDER_RADIUS, 0, 0 };
static const bool TLOOK_COLOUR[TLP__N] = { true, true, false, false, true, false };

typedef struct { lv_color_t color; int32_t num; } tval_t;

/* One property an entry sets, and the move onto and off it. */
typedef struct {
    tval_t to;
    uint16_t ms_in, ms_out, delay_in, delay_out;   /* the delays: LVGL's transition_delayed on the eased way back to rest */
    uint8_t lp, curve, mix;
} tlook_set_t;

/* One entry: a native look (pressed, disabled, checked), or a `while` entry of a class or the node. */
typedef struct {
    lumiv_t en;                 /* a `while` entry, re-read against the state; none for a native look */
    uint32_t since;          /* when it last came on */
    uint16_t min;            /* the least it stays on once on */
    uint8_t cond, state, first_set, n_sets;
    bool holds, wants;
} tlook_entry_t;

/* One property the record's entries name: its own look, what is drawn, and a move in flight. */
typedef struct {
    tval_t base, drawn, from, to;
    uint32_t t0;
    uint16_t ms, delay;
    int8_t owner;            /* the entry that has it, -1 the record's own */
    uint8_t lp, curve, mix;
    bool tween;
} tlook_track_t;

/* One record's looks: one block holds its entries, sets and tracks. */
typedef struct {
    uint16_t rec;
    uint8_t n_entries, n_sets, n_tracks;
    bool moving;
    tlook_entry_t *entry;
    tlook_set_t *set;
    tlook_track_t *track;
} tlook_t;

typedef struct {
    tree_node_t *n;
    uint16_t count, cap;
    lv_obj_t *root;                    /* the one object: the screen */
    const lv_font_t *font;             /* the root's text font and colour, which every record inherits */
    lv_color_t color;
    int16_t press, scroller;           /* the record pressed and the scroller a drag moves; -1 none */
    lv_point_t down, last;
    uint32_t down_ms;
    int16_t theme_gap;                 /* the gap a container states none of: lv_theme_default's pad_column on an object (toy: probed) */
    bool dragging, held;               /* held: the hold fired on this press */
    tlook_t **look;                    /* the look blocks, by tree_node_t.look - 1 */
    uint16_t n_look, cap_look;
    lv_timer_t *timer;                 /* the looks' heartbeat, and under LUMILANG_TREE_REFR the refresh */
    lv_area_t inv[TREE_INV_MAX];       /* the dirty areas of the next refresh (LUMILANG_TREE_REFR) */
    lv_area_t sync[TREE_INV_MAX];      /* what the last refresh drew, owed to the other buffer of a double-buffered full or direct display */
    uint16_t n_inv, n_sync;
    bool refr_owned;                   /* LVGL's refresh timer is deleted: this file refreshes the display */
    uint32_t refreshes, bands, px;     /* what the owned refresh drew, for a measurement */
} tree_t;

static tree_t s_tree;
static lumilang_icon_t s_tree_icons[8];
static int s_tree_n_icons;

static bool tree_active(void) { return s_tree.n != NULL; }

static int32_t tree_slop(void) { return mm_milli_px(2000); }   /* SCROLL_LIMIT_MILLI: the drag threshold main sets on LVGL's pointer */

/* @cost O(depth) per call; depth <= LUMILANG_MAX_DEPTH, the record's ancestors; bounded: scaled_role_v walks the six roles */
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
    return (int16_t) (px < 0 ? 0 : px > INT16_MAX ? INT16_MAX : px);
}

/* A key the node states, else the last of its classes (its own `style` last) that states it: P() answers only the
 * layout half of a class, the paint half apply_styles() reads off each class as this does. */
/* @cost O(classes) per key; classes <= 8, the node's class names */
static lumiv_t tree_key(ctx_t *c, lumiv_t node, int key)
{
    lumiv_t v = P(c, node, key);
    if (lumiv_ok(v)) return v;
    resolve_node_classes(c, node);
    for (int class_index = c->n_cls - 1; class_index >= 0; class_index--) {
        lumiv_t st = cls_node(c, class_index);
        v = patched_in(c, st, lumiv_get(st, LUMIK_WHEN), key);
        if (lumiv_ok(v)) return v;
    }
    return lumiv_none();
}

/* @cost O(classes) per key; as tree_key */
static int16_t tree_length(ctx_t *c, lumiv_t node, int key)
{
    lumiv_t v = tree_key(c, node, key);
    return lumiv_ok(v) ? (int16_t) length_of(c, v, key, "node", 0) : 0;
}

static uint8_t tree_place(lumiv_t v, uint8_t dflt)
{
    return lumiv_ok(v) ? (uint8_t) flex_align(v, (lv_flex_align_t) dflt) : dflt;
}

static int32_t tree_clamp(int32_t low, int32_t v, int32_t high) { return v < low ? low : v > high ? high : v; }

/* ------------------------------------------------------------------------------------------------- reading a node -- */

/* What a state change may move: a record's text, its paint (a picked class), a slider's value, its states. */
/* @cost O(len) per read; len <= LUMILANG_TEXT_MAX, the text shown */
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

static void tlook_rebase(tree_node_t *r);
static void tree_invalidate(const tree_node_t *r, int32_t grow);

/* A text colour down the records that state none of their own (an image keeps its tint); each repainted. */
/* @cost O(nodes x tracks) per call; nodes = the record's subtree, tracks <= TLP__N; bounded: tree_invalidate reads one record's look block */
static void tree_tint_children(const tree_node_t *r, lv_color_t color)
{
    for (uint16_t k = r->first; k != TREE_NONE; k = s_tree.n[k].next) {
        tree_node_t *q = &s_tree.n[k];
        if ((q->state & TST_OWN_COLOR) || q->kind == TK_IMAGE || lv_color_eq(q->color, color)) continue;
        q->color = color;
        if (q->kind == TK_LABEL || q->kind == TK_BUTTON) tree_invalidate(q, 0);
        tree_tint_children(q, color);
    }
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
    if (lumiv_ok(v = tree_key(c, node, LUMIK_FONT))) r->font = (uint16_t) lumiv_vocab(v);
    r->radius = tree_length(c, node, LUMIK_BORDER_RADIUS);
    lumiv_t ref = patched(c, node, LUMIK_CLASS);
    if (lumiv_ok(ref) && value_is(ref) && value_string_reads(c, ref)) r->flags |= TF_DYN;
    bool moved = !lv_color_eq(bg, r->bg) || !lv_color_eq(color, r->color) || bg_opa != r->bg_opa || font != r->font || radius != r->radius;
    if (!lv_color_eq(color, r->color)) tree_tint_children(r, r->color);
    if (r->look) tlook_rebase(r);   /* the record's own look is the base a look moves from */
    return moved;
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
static bool tree_takes_press(const tree_node_t *r) { return (r->flags & (TF_TAP | TF_HOLD)) || r->kind == TK_SLIDER; }

/* @cost O(len) per node; len <= LUMILANG_TEXT_MAX, the source read (image_src) */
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
        LUMILOG(W, 195, "tree POC: more than %d held icons; '%.*s' not drawn", (int) (sizeof s_tree_icons / sizeof s_tree_icons[0]),
             (int) len, s);
    }
    lumiv_t tint = P(c, node, LUMIK_TINT);
    r->color = lumiv_ok(tint) ? token_of(tint) : token_by_id(LUMIVV_FG);
    if (r->w_spec == TS_HUG) r->w_spec = (int16_t) LUMILANG_PX(r->pic ? PIC_SIDE(r->pic, w) : IMAGE_SIDE);
    if (r->h_spec == TS_HUG) r->h_spec = (int16_t) LUMILANG_PX(r->pic ? PIC_SIDE(r->pic, h) : IMAGE_SIDE);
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

/* Its sizes as stated, else the defaults: a container stretches across its parent's flow, the rest hugs, a spacer
 * fills along it, a slider is 14 px high; `min_*`/`max_*` bound a worked-out size; `grow` is a flex weight, `fill`
 * along the flow is a weight of 1; `wrap` breaks a row or col into tracks. */
static void tree_sizes(ctx_t *c, tree_node_t *r, lumiv_t node, int pkind, bool root)
{
    bool box = r->kind <= TK_COL;
    int16_t cross = box ? TS_FILL : TS_HUG, other = root ? TS_FILL : TS_HUG;
    r->w_spec = tree_size_spec(P(c, node, LUMIK_WIDTH), pkind == TK_COL ? cross : other);
    r->h_spec = tree_size_spec(P(c, node, LUMIK_HEIGHT), pkind == TK_ROW ? cross : other);
    if (r->kind == TK_SPACER) {   /* spacer_defaults(): 1 px where no size is stated, growing along the flow */
        if (!lumiv_ok(P(c, node, LUMIK_WIDTH))) r->w_spec = pkind == TK_ROW ? TS_FILL : (int16_t) LUMILANG_PX(1);
        if (!lumiv_ok(P(c, node, LUMIK_HEIGHT))) r->h_spec = pkind == TK_COL ? TS_FILL : (int16_t) LUMILANG_PX(1);
    }
    if (r->kind == TK_SLIDER && r->h_spec == TS_HUG) r->h_spec = (int16_t) LUMILANG_PX(14);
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

/* What a kind reads beyond its box: a text, an icon, a bound value, a tap's or a hold's `set`, its states, its looks. */
/* @cost O(classes x items x keys) per node; as tlook_collect */
static void tree_kind_read(ctx_t *c, tree_node_t *r, lumiv_t node)
{
    if (r->kind == TK_LABEL || r->kind == TK_BUTTON) tree_text(c, r, node);
    if (r->kind == TK_IMAGE) tree_image(c, r, node);
    if (r->kind == TK_SLIDER) tree_value(c, r, node);
    lumiv_t on = P(c, node, LUMIK_ON);
    if (lumiv_ok(lumiv_get(lumiv_get(on, LUMIK_TAP), LUMIK_SET))) r->flags |= TF_TAP;
    if (lumiv_ok(lumiv_get(lumiv_get(on, LUMIK_HOLD), LUMIK_SET))) r->flags |= TF_HOLD;
    tree_states(c, r, node);
    tree_hidden(c, r, node);
    tlook_collect(c, r, node);
}

/* One record and, depth first, its children's. -1: the document has what this POC does not draw. */
/* @cost O(nodes x classes x items x keys) per build; nodes <= TREE_MAX, as tree_kind_read */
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
        int added = tree_add(c, child, at, kind);
        if (added < 0) return -1;
        r = &s_tree.n[at];
        if (last == TREE_NONE) r->first = (uint16_t) added;
        else s_tree.n[last].next = (uint16_t) added;
        last = (uint16_t) added;
    }
    return at;
}

/* ------------------------------------------------------------------------------------------------------- layout -- */

/* @cost O(bytes + depth) per call; bytes = the text measured, depth as tree_font */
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

/* @cost O(bytes + depth) per call; as tree_text_size */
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
static bool tree_shown(const tree_node_t *r) { return !(r->flags & TF_HIDDEN); }

/* A worked-out size held between the record's min and max (lv_obj_refr_size's clamp). */
static int32_t tree_bounded(const tree_node_t *r, bool horizontal, int32_t size)
{
    return horizontal ? tree_clamp(r->min_w, size, r->max_w) : tree_clamp(r->min_h, size, r->max_h);
}

static int32_t tree_measure(uint16_t at, bool horizontal, int32_t room);

/* A child's extent on one axis as a wrap measure counts it: a grow child its minimum along the flow, a flexible
 * size nothing, else its measure. */
/* @cost O(nodes) per call; as tree_measure */
static int32_t tree_child_extent(uint16_t k, bool horizontal, bool along)
{
    const tree_node_t *q = &s_tree.n[k];
    if (along && q->grow) return horizontal ? q->min_w : q->min_h;
    return tree_flexible(horizontal ? q->w_spec : q->h_spec) ? 0 : tree_measure(k, horizontal, 0);
}

/* A wrapping container's extent across its flow: its children broken into tracks over its length along the flow (a
 * stated length, else the one its parent measured first), each track as tall as its tallest child, the gap between
 * them (lv_flex's wrap, then lv_obj_refr_size over the laid-out children); -1 when the length is not known yet. */
/* @cost O(nodes) per measure; each child measured once on each axis */
static int32_t tree_measure_tracks(uint16_t at, bool horizontal)
{
    const tree_node_t *r = &s_tree.n[at];
    bool row = r->kind == TK_ROW;
    int16_t spec = row ? r->w_spec : r->h_spec;
    int32_t along = spec >= 0 ? spec : row ? r->w : r->h;
    if (along <= 0) return -1;
    along -= tree_pad_sum(r, row);
    int32_t used = 0, track = 0, total = 0, count = 0, tracks = 0;
    for (uint16_t k = r->first; k != TREE_NONE; k = s_tree.n[k].next) {
        if (!tree_shown(&s_tree.n[k])) continue;
        int32_t main = tree_child_extent(k, row, true), cross = tree_child_extent(k, horizontal, false);
        int32_t need = main + (count ? r->gap : 0);
        if (count && used + need > along) {
            total += track + (tracks ? r->gap : 0);
            tracks++;
            used = main;
            track = cross;
            count = 1;
            continue;
        }
        used += need;
        track = LV_MAX(track, cross);
        count++;
    }
    if (count) { total += track + (tracks ? r->gap : 0); }
    return total;
}

/* A record's size on one axis in `room`: stated, a share of it, all of it (fill), or, where it hugs, its text, else its
 * children with the gap and padding (recursing, so one function and no forward declaration); then its bounds. A
 * wrapping container hugging across its flow is measured as one track (lv_flex's calc_min_size cannot wrap). */
/* @cost O(nodes) per measure; nodes = the record's subtree, each once */
static int32_t tree_measure(uint16_t at, bool horizontal, int32_t room)
{
    tree_node_t *r = &s_tree.n[at];
    int16_t spec = horizontal ? r->w_spec : r->h_spec;
    int32_t px = tree_spec_px(spec, room);
    if (px >= 0) return tree_bounded(r, horizontal, px);
    if (spec == TS_FILL) return tree_bounded(r, horizontal, room);
    if (r->kind == TK_LABEL) return tree_bounded(r, horizontal, tree_text_extent(r, horizontal));
    if ((r->flags & TF_WRAP) && !tree_flows_along(r, horizontal)) {
        int32_t tracks = tree_measure_tracks(at, horizontal);
        if (tracks >= 0) return tree_bounded(r, horizontal, tracks + tree_pad_sum(r, horizontal));
    }
    int32_t along = 0, across = tree_text_extent(r, horizontal), count = 0;
    for (uint16_t k = r->first; k != TREE_NONE; k = s_tree.n[k].next) {
        if (!tree_shown(&s_tree.n[k])) continue;
        int32_t size = tree_flexible(horizontal ? s_tree.n[k].w_spec : s_tree.n[k].h_spec) ? 0 : tree_measure(k, horizontal, 0);
        along += size;
        across = LV_MAX(across, size);
        count++;
    }
    if (count > 1) along += (count - 1) * r->gap;
    return tree_bounded(r, horizontal, (tree_flows_along(r, horizontal) ? along : across) + tree_pad_sum(r, horizontal));
}

/* A container's content box, measured once per layout. */
typedef struct {
    int32_t cx, cy, cw, ch;   /* content box */
    bool row;
} tree_flow_t;

/* One track of a flow: its first and last child (exclusive), what the fixed children take along it, the grow weights,
 * its size across. */
typedef struct {
    uint16_t first, end;
    int32_t fixed, cross, n;
    uint32_t grow;
} tree_track_t;

/* Every shown child sized in the content box. */
/* @cost O(nodes) per layout; nodes = the record's subtree, each child's subtree measured once per axis; bounded: tree_measure's walk is the subtree's */
static tree_flow_t tree_measure_kids(tree_node_t *r)
{
    tree_flow_t f = { .cx = r->x + r->pad[3], .cy = r->y + r->pad[0], .cw = r->w - r->pad[1] - r->pad[3],
                      .ch = r->h - r->pad[0] - r->pad[2] };
    f.row = r->kind == TK_ROW;
    bool flow = tree_flows_along(r, f.row);
    for (uint16_t k = r->first; k != TREE_NONE; k = s_tree.n[k].next) {
        tree_node_t *q = &s_tree.n[k];
        if (!tree_shown(q)) continue;
        q->w = (int16_t) tree_measure(k, true, f.cw);
        q->h = (int16_t) tree_measure(k, false, f.ch);
        q->flags = (uint8_t) (q->flags & ~TF_GROW);
        if (flow && q->grow) q->flags |= TF_GROW;
    }
    return f;
}

/* A box's children at its content's start, a button's centred. */
/* @cost O(children) per layout */
static void tree_place_box(const tree_node_t *r, const tree_flow_t *f)
{
    bool centre = r->kind == TK_BUTTON;
    for (uint16_t k = r->first; k != TREE_NONE; k = s_tree.n[k].next) {
        tree_node_t *q = &s_tree.n[k];
        if (!tree_shown(q)) continue;
        q->x = (int16_t) (f->cx + (centre ? (f->cw - q->w) / 2 : 0));
        q->y = (int16_t) (f->cy + (centre ? (f->ch - q->h) / 2 : 0));
    }
}

/* The next shown child after `k`, or TREE_NONE. */
/* @cost O(children) per call; bounded: skips hidden children only */
static uint16_t tree_next_shown(uint16_t k)
{
    for (k = k == TREE_NONE ? TREE_NONE : s_tree.n[k].next; k != TREE_NONE && !tree_shown(&s_tree.n[k]); k = s_tree.n[k].next) {}
    return k;
}

/* The track starting at `first` (lv_flex's find_track_end): children taken until one would not fit a wrapping flow,
 * a grow child counting its minimum; at least one child a track. */
/* @cost O(children) per track; each child read once over all the tracks of a layout; bounded: tree_next_shown skips hidden children only */
static tree_track_t tree_track(const tree_node_t *r, const tree_flow_t *f, uint16_t first, int32_t room)
{
    tree_track_t t = { .first = first, .end = TREE_NONE };
    bool wrap = r->flags & TF_WRAP;
    for (uint16_t k = first; k != TREE_NONE; k = tree_next_shown(k)) {
        const tree_node_t *q = &s_tree.n[k];
        int32_t min = f->row ? q->min_w : q->min_h, size = (q->flags & TF_GROW) ? min : f->row ? q->w : q->h;
        int32_t need = size + (t.n ? r->gap : 0);
        if (wrap && t.n && t.fixed + need > room) { t.end = k; break; }
        t.fixed += need;
        if (q->flags & TF_GROW) t.grow += q->grow;
        t.cross = LV_MAX(t.cross, f->row ? q->h : q->w);
        t.n++;
    }
    return t;
}

/* `fill` children share what is left of the track in whole pixels, the last taking what rounding left (patch 0010);
 * the track's length along the flow. */
/* @cost O(children) per track; bounded: tree_next_shown skips hidden children only */
static int32_t tree_grow_shares(const tree_node_t *r, const tree_flow_t *f, const tree_track_t *t, int32_t room)
{
    int32_t fixed = t->fixed;
    if (!t->grow) return fixed;
    for (uint16_t k = t->first; k != t->end; k = tree_next_shown(k))
        if (s_tree.n[k].flags & TF_GROW) fixed -= f->row ? s_tree.n[k].min_w : s_tree.n[k].min_h;   /* the minimum counted in fixed */
    int32_t left = LV_MAX(room - fixed, 0), share = left / (int32_t) t->grow, seen = 0;
    for (uint16_t k = t->first; k != t->end; k = tree_next_shown(k)) {
        tree_node_t *q = &s_tree.n[k];
        if (!(q->flags & TF_GROW)) continue;
        seen += q->grow;
        int32_t size = (uint32_t) seen == t->grow ? left : share * q->grow;
        left -= size;
        size = tree_bounded(q, f->row, size);
        if (f->row) q->w = (int16_t) size; else q->h = (int16_t) size;
    }
    (void) r;
    return room;
}

/* A child's place across its track: lv_flex.c centres on an even track. */
static int32_t tree_cross_offset(lv_flex_align_t cross, int32_t track, int32_t size)
{
    if (cross == LV_FLEX_ALIGN_CENTER) return (((track + 1) & ~1) - size) / 2;
    return cross == LV_FLEX_ALIGN_END ? track - size : 0;
}

/* One track placed: justify along the flow from `start`, each child across its track by `cross` at `track_at`. */
/* @cost O(children) per track; bounded: tree_next_shown skips hidden children only */
static void tree_place_track(const tree_node_t *r, const tree_flow_t *f, const tree_track_t *t, int32_t extent, int32_t start,
                             int32_t track_at, lv_flex_align_t cross)
{
    int32_t gap = 0;
    runs_place((lv_flex_align_t) r->justify, f->row ? f->cw : f->ch, extent, t->n, &start, &gap);
    gap += r->gap;
    for (uint16_t k = t->first; k != t->end; k = tree_next_shown(k)) {
        tree_node_t *q = &s_tree.n[k];
        int32_t place = track_at + tree_cross_offset(cross, t->cross, f->row ? q->h : q->w);
        q->x = (int16_t) (f->row ? start : place);
        q->y = (int16_t) (f->row ? place : start);
        start += (f->row ? q->w : q->h) + gap;
    }
}

/* The tracks' extent across the flow with the gaps between them, and how many there are. */
/* @cost O(children) per layout; as tree_track over the tracks; bounded: tree_track reads each child once over all tracks */
static int32_t tree_tracks_total(const tree_node_t *r, const tree_flow_t *f, uint16_t first, int32_t room, int32_t *count)
{
    int32_t total = 0;
    for (uint16_t head = first; head != TREE_NONE;) {
        tree_track_t t = tree_track(r, f, head, room);
        total += t.cross + (*count ? r->gap : 0);
        (*count)++;
        head = t.end;
    }
    return total;
}

/* Every track placed in turn from `track_at`, the gap between them; the longest track's extent along the flow. */
/* @cost O(children) per layout; as tree_track, tree_grow_shares and tree_place_track over the tracks; bounded: each child is in one track */
static int32_t tree_place_tracks(const tree_node_t *r, const tree_flow_t *f, uint16_t first, int32_t room, int32_t start, int32_t track_at,
                                 int32_t track_gap, lv_flex_align_t cross)
{
    int32_t extent_max = 0;
    for (uint16_t head = first; head != TREE_NONE;) {
        tree_track_t t = tree_track(r, f, head, room);
        int32_t extent = t.grow ? tree_grow_shares(r, f, &t, room) : t.fixed;
        extent_max = LV_MAX(extent_max, extent);
        tree_place_track(r, f, &t, extent, start, track_at, cross);
        track_at += t.cross + track_gap;
        head = t.end;
    }
    return extent_max;
}

/* lv_flex's placement: the children broken into tracks (one unless `wrap`), the tracks placed across by `align`
 * (start when unstated, and start on a container hugging across its flow) with the gap between them, each child in its
 * track by `align` (centred when unstated, on lv_flex.c's even track), `justify` along the flow; a scroller's offset
 * applied. */
/* @cost O(children) per layout; the children walked twice, once per pass over the tracks; bounded: tree_track reads each child once a pass */
static void tree_place_flow(tree_node_t *r, const tree_flow_t *f)
{
    int32_t room = f->row ? f->cw : f->ch, cross_room = f->row ? f->ch : f->cw;
    bool unstated = r->align == 0xFF;
    lv_flex_align_t cross = unstated ? LV_FLEX_ALIGN_CENTER : (lv_flex_align_t) r->align;
    lv_flex_align_t tracks_place = unstated || (f->row ? r->h_spec : r->w_spec) == TS_HUG ? LV_FLEX_ALIGN_START : cross;
    int32_t count = 0;
    uint16_t first = r->first != TREE_NONE && tree_shown(&s_tree.n[r->first]) ? r->first : tree_next_shown(r->first);
    int32_t total = tree_tracks_total(r, f, first, room, &count);
    int32_t track_at = f->row ? f->cy : f->cx, track_gap = 0;
    runs_place(tracks_place, cross_room, total, count, &track_at, &track_gap);
    track_gap += r->gap;
    bool scrolls = r->flags & (f->row ? TF_SCROLL_X : TF_SCROLL_Y);
    int32_t start0 = (f->row ? f->cx : f->cy) - (scrolls ? r->scroll : 0);
    int32_t extent_max = tree_place_tracks(r, f, first, room, start0, track_at, track_gap, cross);
    if (scrolls) r->extent = (int16_t) extent_max;
}

/* @cost O(nodes) per layout; nodes = the record's subtree */
static void tree_layout(uint16_t at)
{
    tree_node_t *r = &s_tree.n[at];
    if (r->first == TREE_NONE) return;
    tree_flow_t f = tree_measure_kids(r);
    if (tree_flows_along(r, f.row)) tree_place_flow(r, &f);
    else tree_place_box(r, &f);
    for (uint16_t k = r->first; k != TREE_NONE; k = s_tree.n[k].next)
        if (tree_shown(&s_tree.n[k])) tree_layout(k);
}

/* @cost O(nodes) per layout; as tree_layout */
static void tree_layout_all(void)
{
    tree_node_t *root = &s_tree.n[0];
    int32_t screen_w = lv_display_get_horizontal_resolution(NULL), screen_h = lv_display_get_vertical_resolution(NULL) - s_bar_inset;
    root->x = 0;
    root->y = 0;
    root->w = (int16_t) tree_measure(0, true, screen_w);    /* the root's own size against the screen; `fill` is the screen */
    root->h = (int16_t) tree_measure(0, false, screen_h);
    tree_layout(0);
}

static void tree_area(const tree_node_t *r, lv_area_t *a)
{
    lv_area_set(a, r->x, r->y, r->x + r->w - 1, r->y + r->h - 1);
}

/* ------------------------------------------------------------------------------------------ invalid areas (refr) -- */

/* lv_inv_area() with the policy of patches 0012 and 0014: an area inside a kept one is dropped; with every slot
 * taken, first the kept areas another holds go (the same pixels in fewer areas), then, still full, every kept area and
 * the new one join into the box that holds them all, never the whole screen for a change inside one card. */
/* @cost O(areas x areas) per invalidation; areas <= TREE_INV_MAX */
static void tree_inv_add(const lv_area_t *area)
{
    lv_area_t screen = { 0, 0, lv_display_get_horizontal_resolution(NULL) - 1, lv_display_get_vertical_resolution(NULL) - 1 }, a;
    if (!lv_area_intersect(&a, area, &screen)) return;
    for (uint16_t kept = 0; kept < s_tree.n_inv; kept++)
        if (lv_area_is_in(&a, &s_tree.inv[kept], 0)) return;
    if (s_tree.n_inv >= TREE_INV_MAX) {
        uint16_t count = 0;
        for (uint16_t i = 0; i < s_tree.n_inv; i++) {
            bool held = lv_area_is_in(&s_tree.inv[i], &a, 0);
            for (uint16_t j = 0; !held && j < s_tree.n_inv; j++)
                held = j != i && lv_area_is_in(&s_tree.inv[i], &s_tree.inv[j], 0) &&
                       (!lv_area_is_in(&s_tree.inv[j], &s_tree.inv[i], 0) || j < i);
            if (!held) s_tree.inv[count++] = s_tree.inv[i];
        }
        s_tree.n_inv = count;
    }
    if (s_tree.n_inv >= TREE_INV_MAX) {
        for (uint16_t i = 0; i < s_tree.n_inv; i++) lv_area_join(&a, &a, &s_tree.inv[i]);
        s_tree.n_inv = 0;
    }
    s_tree.inv[s_tree.n_inv++] = a;
}

/* The bands LVGL renders `area` in: one per draw buffer of the area's width in partial mode, else one (patch 0019). */
static int32_t tree_bands(const lv_display_t *d, const lv_area_t *area)
{
    if (d->render_mode != LV_DISPLAY_RENDER_MODE_PARTIAL || !d->buf_1) return 1;
    uint32_t stride = lv_draw_buf_width_to_stride(lv_area_get_width(area), d->color_format);
    int32_t rows = stride ? (int32_t) (d->buf_1->data_size / stride) : 0;
    return rows < 1 ? 1 : (lv_area_get_height(area) + rows - 1) / rows;
}

/* Whether `from` joins into `into`: their union is smaller than both, or, with a slack, the pixels it adds cost less
 * than the bands it saves; joined, `into` is the union and its bands are counted again. */
static bool tree_inv_pair(const lv_display_t *d, int64_t slack, int32_t bands[TREE_INV_MAX], uint16_t into, uint16_t from)
{
    if (slack == 0 && !lv_area_is_on(&s_tree.inv[into], &s_tree.inv[from])) return false;
    lv_area_t u;
    lv_area_join(&u, &s_tree.inv[into], &s_tree.inv[from]);
    int64_t extra = (int64_t) lv_area_get_size(&u) - (int64_t) lv_area_get_size(&s_tree.inv[into]) - (int64_t) lv_area_get_size(&s_tree.inv[from]);
    bool join = extra < 0;
    int32_t joined_bands = 0;
    if (!join && slack && extra < slack * LV_MIN(bands[into], bands[from])) {
        joined_bands = tree_bands(d, &u);
        join = extra < slack * (bands[into] + bands[from] - joined_bands);
    }
    if (!join) return false;
    s_tree.inv[into] = u;
    if (slack) bands[into] = joined_bands ? joined_bands : tree_bands(d, &u);
    return true;
}

/* lv_refr_join_area() with patch 0019's slack: two areas join when their union is smaller than both, or when the
 * pixels it adds cost less than the bands it saves (the port's slack, lv_refr_join_slack_px, a band's cost in px).
 * Joined areas are marked, not removed, as LVGL keeps them. */
/* @cost O(areas x areas) per refresh; areas <= TREE_INV_MAX */
static void tree_inv_join(const lv_display_t *d, bool joined[TREE_INV_MAX])
{
    extern uint32_t lv_refr_join_slack_px;
    const int64_t slack = lv_refr_join_slack_px;
    int32_t bands[TREE_INV_MAX];
    if (slack)
        for (uint16_t i = 0; i < s_tree.n_inv; i++) bands[i] = tree_bands(d, &s_tree.inv[i]);
    for (uint16_t into = 0; into < s_tree.n_inv; into++) {
        if (joined[into]) continue;
        for (uint16_t from = 0; from < s_tree.n_inv; from++)
            if (!joined[from] && from != into && tree_inv_pair(d, slack, bands, into, from)) joined[from] = true;
    }
}

/* What a record's repaint marks: the display's list, or this file's under an owned refresh. */
/* @cost O(areas x areas) per call; as tree_inv_add */
static void tree_inv(const lv_area_t *a)
{
    if (s_tree.refr_owned) tree_inv_add(a);
    else lv_inv_area(NULL, a);
}

static int32_t tlook_grow_of(const tree_node_t *r);

/* A record's box grown by what its press look may add, and by `grow`. */
/* @cost O(tracks + areas x areas) per call; as tlook_grow_of and tree_inv */
static void tree_invalidate(const tree_node_t *r, int32_t grow)
{
    lv_area_t a;
    tree_area(r, &a);
    grow += tlook_grow_of(r);
    lv_area_increase(&a, grow, grow);
    tree_inv(&a);
}

/* -------------------------------------------------------------------------------------------------------- paint -- */

/* A recolour over a subtree, as a layer's recolor is: nothing at alpha 0. */
typedef struct { lv_color_t color; lv_opa_t opa; } tree_recolor_t;

static lv_color_t tree_recolored(lv_color_t c, tree_recolor_t rc)
{
    return rc.opa ? lv_color_mix(rc.color, c, rc.opa) : c;   /* normal_apply_layer_recolor() */
}

/* The darken a record's looks put over it and its children (a native button's press and disabled looks). */
/* @cost O(tracks) per call; tracks <= TLP__N */
static tree_recolor_t tlook_darken_of(const tree_node_t *r)
{
    tree_recolor_t rc = { lv_color_black(), 0 };
    if (!r->look) return rc;
    const tlook_t *l = s_tree.look[r->look - 1];
    for (uint8_t i = 0; i < l->n_tracks; i++)
        if (l->track[i].lp == TLP_DARKEN) { rc.color = l->track[i].drawn.color; rc.opa = (lv_opa_t) tree_clamp(0, l->track[i].drawn.num, 255); }
    return rc;
}

/* @cost O(tracks) per call; tracks <= TLP__N */
static int32_t tlook_grow_of(const tree_node_t *r)
{
    if (!r->look) return 0;
    const tlook_t *l = s_tree.look[r->look - 1];
    for (uint8_t i = 0; i < l->n_tracks; i++)
        if (l->track[i].lp == TLP_GROW) return l->track[i].drawn.num;
    return 0;
}

/* A child's recolour under its parent's: LVGL stacks a child layer's recolor over the parent's (lv_color_over32). */
static tree_recolor_t tree_recolor_under(tree_recolor_t parent, tree_recolor_t own)
{
    if (!own.opa) return parent;
    if (!parent.opa) return own;
    lv_color32_t over = lv_color_over32(lv_color_to_32(parent.color, parent.opa), lv_color_to_32(own.color, own.opa));
    return (tree_recolor_t) { lv_color_make(over.red, over.green, over.blue), over.alpha };
}

/* @cost O(bytes + depth) per draw; as tree_text_size */
static void tree_draw_text(lv_layer_t *layer, const tree_node_t *r, const lv_area_t *box, bool centre, tree_recolor_t rc)
{
    if (!r->text || !r->text[0]) return;
    lv_draw_label_dsc_t label;
    lv_draw_label_dsc_init(&label);
    label.base.layer = layer;
    label.font = tree_font(r);
    label.color = tree_recolored(r->color, rc);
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

static void tree_draw_slider(lv_layer_t *layer, const tree_node_t *r, ctx_t *c, const lv_area_t *box, tree_recolor_t rc)
{
    int32_t min, max, step;
    tree_bind(c, lumiv_at_scope(c->doc, r->node, r->scope), &min, &max, &step);
    int32_t total = (max - min) / step;
    lv_draw_rect_dsc_t paint;
    lv_draw_rect_dsc_init(&paint);
    paint.bg_color = tree_recolored(token_by_id(LUMIVV_SURFACE_3), rc);
    paint.radius = LV_RADIUS_CIRCLE;
    lv_draw_rect(layer, &paint, box);
    lv_area_t fill = *box;
    fill.x2 = box->x1 + (int32_t) ((int64_t) lv_area_get_width(box) * LV_MAX(r->value, 0) / LV_MAX(total, 1)) - 1;
    paint.bg_color = tree_recolored(token_by_id(LUMIVV_ACCENT), rc);
    if (fill.x2 >= fill.x1) lv_draw_rect(layer, &paint, &fill);
    int32_t size = lv_area_get_height(box), pad = LUMILANG_PX(lv_dpx(6));
    lv_area_t knob = { fill.x2 - (size >> 1), box->y1, fill.x2 - (size >> 1) + size - 1, box->y2 };
    lv_area_increase(&knob, pad, pad);
    paint.bg_color = tree_recolored(token_by_id(LUMIVV_FG), rc);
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

/* A record and its subtree into `layer`, clipped: its fill (grown by its press look), its text, icon or slider, its
 * children, its scrollbar; a darken over all of it as LVGL's recolor layers it. */
/* @cost O(nodes x tracks) per draw; nodes = the records whose box meets the clip, as tlook_darken_of */
static void tree_draw(lv_layer_t *layer, ctx_t *c, uint16_t at, const lv_area_t *clip, tree_recolor_t rc)
{
    const tree_node_t *r = &s_tree.n[at];
    if (!tree_shown(r)) return;
    lv_area_t box, here;
    tree_area(r, &box);
    rc = tree_recolor_under(rc, tlook_darken_of(r));
    int32_t grow = tlook_grow_of(r);
    lv_area_t reach = box;
    lv_area_increase(&reach, grow, grow);
    if (r->kind == TK_SLIDER) lv_area_increase(&reach, LUMILANG_PX(lv_dpx(6)) + r->h / 2, LUMILANG_PX(lv_dpx(6)));
    if (!lv_area_intersect(&here, &reach, clip)) return;
    const lv_area_t clip_was = layer->_clip_area;
    layer->_clip_area = here;
    if (r->bg_opa > LV_OPA_MIN && r->kind != TK_LABEL) {
        lv_draw_rect_dsc_t paint;
        lv_draw_rect_dsc_init(&paint);
        paint.bg_color = tree_recolored(r->bg, rc);
        paint.bg_opa = r->bg_opa;
        paint.radius = r->radius;
        lv_area_t grown = box;
        lv_area_increase(&grown, grow, grow);   /* transform_width/height: the fill grows, the children stay */
        lv_draw_rect(layer, &paint, &grown);
    }
    if (r->kind == TK_LABEL) tree_draw_text(layer, r, &box, false, rc);
    else if (r->kind == TK_BUTTON) tree_draw_text(layer, r, &box, true, rc);
    else if (r->kind == TK_SLIDER) tree_draw_slider(layer, r, c, &box, rc);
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
        image.recolor = tree_recolored(r->color, rc);
        image.antialias = PICTURE_ANTIALIAS;
        lv_area_set(&image.image_area, r->x + (r->w - iw) / 2, r->y + (r->h - ih) / 2, r->x + (r->w - iw) / 2 + iw - 1,
                    r->y + (r->h - ih) / 2 + ih - 1);   /* centred, scaled about its centre */
        lv_draw_image(layer, &image, &image.image_area);
    }
    if (tree_container(r)) {
        lv_area_t kids;
        if (lv_area_intersect(&kids, &box, clip))
            for (uint16_t k = r->first; k != TREE_NONE; k = s_tree.n[k].next) tree_draw(layer, c, k, &kids, rc);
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

/* The screen's DRAW_MAIN: LVGL's refresh walking the one object, when this file does not own the refresh. */
/* @cost O(nodes x tracks) per draw event; as tree_draw */
static void tree_draw_cb(lv_event_t *e)
{
    if (!tree_active() || !s_doc_owned) return;
    lv_layer_t *layer = lv_event_get_layer(e);
    ctx_t c = tree_ctx();
    tree_draw(layer, &c, 0, &layer->_clip_area, (tree_recolor_t) { lv_color_black(), 0 });
}

/* -------------------------------------------------------------------------------------------------------- looks -- */

static tval_t tlook_val(lv_color_t color, int32_t num) { return (tval_t) { color, num }; }
static bool tlook_same(uint8_t lp, tval_t a, tval_t b)
{
    if (lp == TLP_DARKEN) return lv_color_eq(a.color, b.color) && a.num == b.num;   /* a recolour and its opacity */
    return TLOOK_COLOUR[lp] ? lv_color_eq(a.color, b.color) : a.num == b.num;
}

/* Where between `from` and `to` a move is at `p` of TRIG_SPAN: a `while` look's mix (look_mix()), or LVGL's style
 * transition's (trans_anim_cb(): a colour by lv_color_mix at p of 255, a number by (delta x p) >> 8). */
static tval_t tlook_mix(uint8_t lp, uint8_t mix, tval_t from, tval_t to, int32_t p)
{
    tval_t v = from;
    if (mix == TLM_NATIVE) {
        int32_t v255 = p * 255 / TRIG_SPAN;
        if (TLOOK_COLOUR[lp]) v.color = v255 <= 0 ? from.color : v255 >= 255 ? to.color : lv_color_mix(to.color, from.color, (lv_opa_t) v255);
        if (!TLOOK_COLOUR[lp] || lp == TLP_DARKEN) v.num = v255 == 0 ? from.num : v255 >= 255 ? to.num : from.num + (((to.num - from.num) * v255) >> 8);
        return v;
    }
    if (TLOOK_COLOUR[lp]) {
        int32_t m = tree_clamp(0, p * 255 / TRIG_SPAN, 255);
        v.color = lv_color_mix(to.color, from.color, (lv_opa_t) m);
        return v;
    }
    v.num = from.num + (int32_t) (((int64_t) to.num - from.num) * p / TRIG_SPAN);
    if (lp == TLP_BG_OPA) v.num = tree_clamp(0, v.num, 255);
    else if (v.num < 0) v.num = 0;
    return v;
}

/* The native button's transitions, as LVGL plays them: 0..255 on a linear path over `ms` (lv_anim_path_linear). */
static int32_t tlook_curve(uint8_t curve, uint8_t mix, uint32_t t, uint32_t ms)
{
    if (!ms || t >= ms) return TRIG_SPAN;
    if (mix == TLM_LOOK) return trig_curve(curve, t, ms);
    lv_anim_t a;
    lv_anim_init(&a);
    a.start_value = 0;
    a.end_value = 255;
    a.duration = (int32_t) ms;
    a.act_time = (int32_t) t;
    return lv_anim_path_linear(&a) * TRIG_SPAN / 255;
}

/* The looks the record is being read with: collected into these, then one block. */
static tlook_entry_t s_tl_entry[TREE_LOOK_ENTRIES];
static tlook_set_t s_tl_set[TREE_LOOK_SETS];
static uint8_t s_tl_n_entries, s_tl_n_sets;

/* One property an entry sets. */
static void tlook_add_set(tlook_entry_t *en, uint8_t lp, tval_t to, uint16_t in, uint16_t out, uint16_t delay_in, uint16_t delay_out,
                          uint8_t curve, uint8_t mix)
{
    if (s_tl_n_sets >= TREE_LOOK_SETS) return;
    s_tl_set[s_tl_n_sets++] = (tlook_set_t) { .to = to, .ms_in = in, .ms_out = out, .delay_in = delay_in, .delay_out = delay_out,
                                              .lp = lp, .curve = curve, .mix = mix };
    en->n_sets++;
}

static tlook_entry_t *tlook_add_entry(uint8_t cond, uint8_t state, lumiv_t en)
{
    if (s_tl_n_entries >= TREE_LOOK_ENTRIES) return NULL;
    tlook_entry_t *entry = &s_tl_entry[s_tl_n_entries++];
    *entry = (tlook_entry_t) { .en = en, .cond = cond, .state = state, .first_set = s_tl_n_sets };
    return entry;
}

/* A native button's looks (lumilang_button.inc, lumilang_native.inc): pressed darkens by 35 and grows 3 dpx, in over 80 ms
 * and out over 80 ms after 70 (NATIVE_EASE, NATIVE_EASE_BACK); disabled a grey over half; checked the secondary
 * colour with white text; disabled and checked move both ways on the eased way back (s_native_back). */
static void tlook_native(bool own_color)
{
    int32_t grow = LUMILANG_PX(lv_dpx(3));
    const uint16_t ms = NATIVE_EASE_MS, back = NATIVE_EASE_BACK_DELAY;
    tlook_entry_t *press = tlook_add_entry(TLC_STATE, TST_PRESSED, lumiv_none());
    if (press) {   /* in on the pressed style's own transition (no delay), out on the rest style's delayed one */
        tlook_add_set(press, TLP_DARKEN, tlook_val(lv_color_black(), NATIVE_DARKEN), ms, ms, 0, back, 0, TLM_NATIVE);
        tlook_add_set(press, TLP_GROW, tlook_val(lv_color_black(), grow), ms, ms, 0, back, 0, TLM_NATIVE);
    }
    tlook_entry_t *disabled = tlook_add_entry(TLC_STATE, TST_DISABLED, lumiv_none());
    if (disabled)   /* both ways on the rest style's delayed transition: the disabled style carries none of its own */
        tlook_add_set(disabled, TLP_DARKEN, tlook_val(lv_color_make(0xE0, 0xE0, 0xE0), LV_OPA_50), ms, ms, back, back, 0, TLM_NATIVE);
    tlook_entry_t *checked = tlook_add_entry(TLC_STATE, TST_CHECKED, lumiv_none());
    if (checked) {
        tlook_add_set(checked, TLP_BG, tlook_val(lv_color_make(0xF4, 0x43, 0x36), 0), ms, ms, back, back, 0, TLM_NATIVE);
        if (!own_color)   /* a class's `color` is a local style on the button and outranks the added checked style */
            tlook_add_set(checked, TLP_TEXT, tlook_val(lv_color_make(0xFF, 0xFF, 0xFF), 0), ms, ms, back, back, 0, TLM_NATIVE);
    }
}

/* A `while` entry's `to` for `lp`: a colour token, a radius length, an opacity percent. */
static tval_t tlook_value(ctx_t *c, uint8_t lp, lumiv_t v)
{
    if (TLOOK_COLOUR[lp]) return tlook_val(token_of(v), 0);
    if (lp == TLP_RADIUS) return tlook_val(lv_color_black(), length_of(c, v, LUMIK_BORDER_RADIUS, "while", 0));
    return tlook_val(lv_color_black(), opa_of_percent(lumiv_int(v, 100)));
}

static uint16_t tlook_ms(lumiv_t v, uint16_t dflt)
{
    int32_t ms = lumiv_is_num(v) ? lumiv_int(v, dflt) : dflt;
    return (uint16_t) tree_clamp(0, ms, (int32_t) lumilang_motion_ease_cap_ms());
}

/* An entry's timing: its own `duration` (one time, or [in, out]) and `timing_function` over the state role's, a
 * pressed look over press_down and press_up. */
/* @cost O(1) per entry; bounded: lumiv_at reads index 0 and 1 of a two-element array */
static void tlook_timing(lumiv_t obj, bool press, uint16_t *in, uint16_t *out, uint8_t *curve)
{
    lumilang_display_t disp = lumilang_theme_cfg()->display;
    lumilang_motion_t role = lumilang_motion_for(LUMILANG_MOTION_STATE, disp, 0);
    *in = press ? (uint16_t) lumilang_motion_for(LUMILANG_MOTION_PRESS_DOWN, disp, 0).ms : (uint16_t) role.ms;
    *out = press ? (uint16_t) lumilang_motion_for(LUMILANG_MOTION_PRESS_UP, disp, 0).ms : (uint16_t) role.ms;
    lumiv_t d = lumiv_get(obj, LUMIK_DURATION);
    if (lumiv_is_arr(d) && lumiv_len(d) == 2) { *in = tlook_ms(lumiv_at(d, 0), *in); *out = tlook_ms(lumiv_at(d, 1), *out); }
    else if (lumiv_ok(d)) *in = *out = tlook_ms(d, *in);
    char name[16];
    lumilang_curve_t c = press ? LUMILANG_ROLE_PRESS_UP_CURVE : role.curve;
    lumiv_t tf = lumiv_get(obj, LUMIK_TIMING_FUNCTION);
    if (lumiv_is_str(tf)) lumilang_curve_from(lumiv_text(tf, name, sizeof name), &c);
    *curve = (uint8_t) c;
}

/* The looks an entry names, as its sets; a fill with no opacity named paints opaque (look_fill_opaque). */
/* @cost O(props) per entry; props = TLP__N looks tried */
static void tlook_sets(ctx_t *c, tlook_entry_t *en, lumiv_t obj, uint16_t in, uint16_t out, uint8_t curve)
{
    bool fill = false, opacity = false;
    for (uint8_t lp = 0; lp < TLP__N; lp++) {
        lumiv_t v = TLOOK_KEY[lp] ? lumiv_get(obj, TLOOK_KEY[lp]) : lumiv_none();
        if (!lumiv_ok(v)) continue;
        if (lumiv_is_obj(v)) v = lumiv_get(v, LUMIK_TO);   /* a property's own timing is not read: its `to` is */
        tlook_add_set(en, lp, tlook_value(c, lp, v), in, out, 0, 0, curve, TLM_LOOK);
        fill |= lp == TLP_BG;
        opacity |= lp == TLP_BG_OPA;
    }
    if (fill && !opacity) tlook_add_set(en, TLP_BG_OPA, tlook_val(lv_color_black(), LV_OPA_COVER), in, out, 0, 0, curve, TLM_LOOK);
}

/* One `while` entry of a class or the node: `state` (pressed, disabled, checked) or a truthy binding; `duration` (one
 * time, or [in, out]) and `timing_function` over the state role's, a `pressed` entry over press_down/press_up; `min`.
 * Not read here (toy): repeat, alternate, from, a property's own timing, opacity, tint, arc looks, `on` motions. */
/* @cost O(props) per entry; props = TLP__N looks tried */
static void tlook_entry(ctx_t *c, lumiv_t obj)
{
    if (!lumiv_is_obj(obj)) return;
    lumiv_t st = lumiv_get(obj, LUMIK_STATE);   /* a state word, or a value string read as truthy */
    if (!lumiv_ok(st)) return;
    int voc = lumiv_is_str(st) && !value_is(st) ? lumiv_vocab(st) : -1;
    uint8_t state = voc == LUMIVV_PRESSED ? TST_PRESSED : voc == LUMIVV_DISABLED ? TST_DISABLED : voc == LUMIVV_CHECKED ? TST_CHECKED : 0;
    uint8_t cond = state ? TLC_STATE : TLC_BIND;
    if (cond == TLC_BIND && voc >= 0) return;   /* focused, dragging, edited: not a record state in this POC */
    uint16_t in, out;
    uint8_t curve;
    tlook_timing(obj, state == TST_PRESSED, &in, &out, &curve);
    tlook_entry_t *en = tlook_add_entry(cond, state, st);
    if (!en) return;
    en->min = tlook_ms(lumiv_get(obj, LUMIK_MIN), 0);
    tlook_sets(c, en, obj, in, out, curve);
    if (!en->n_sets) s_tl_n_entries--;
}

static tval_t tlook_base_of(const tree_node_t *r, uint8_t lp)
{
    switch (lp) {
    case TLP_BG: return tlook_val(r->bg, 0);
    case TLP_TEXT: return tlook_val(r->color, 0);
    case TLP_BG_OPA: return tlook_val(lv_color_black(), r->bg_opa);
    case TLP_RADIUS: return tlook_val(lv_color_black(), r->radius);
    default: return tlook_val(lv_color_black(), 0);   /* DARKEN and GROW: nothing at rest */
    }
}

/* @cost O(nodes x tracks) per put; as tree_tint_children, on a text colour only */
static void tlook_put(tree_node_t *r, uint8_t lp, tval_t v)
{
    switch (lp) {
    case TLP_BG: r->bg = v.color; break;
    case TLP_TEXT: r->color = v.color; tree_tint_children(r, v.color); break;
    case TLP_BG_OPA: r->bg_opa = (lv_opa_t) tree_clamp(0, v.num, 255); break;
    case TLP_RADIUS: r->radius = (int16_t) v.num; break;
    default: break;   /* DARKEN and GROW are read off the track at draw */
    }
}

/* The record's native looks, its classes' `while` entries in class order, then its own, into one block. */
/* @cost O(classes x items x props) per node; classes <= 8, items <= 16 (the schema's maxItems), as tlook_entry */
static void tlook_collect(ctx_t *c, tree_node_t *r, lumiv_t node)
{
    s_tl_n_entries = s_tl_n_sets = 0;
    if (r->kind == TK_BUTTON) tlook_native((r->state & TST_OWN_COLOR) != 0);
    resolve_node_classes(c, node);
    for (int class_index = 0; class_index < c->n_cls; class_index++)
        LUMIV_FOREACH(en, lumiv_get(cls_node(c, class_index), LUMIK_WHILE)) tlook_entry(c, en);
    LUMIV_FOREACH(en, P(c, node, LUMIK_WHILE)) tlook_entry(c, en);
    if (!s_tl_n_entries) return;
    bool named[TLP__N] = { false };
    uint8_t n_tracks = 0;
    for (uint8_t i = 0; i < s_tl_n_sets; i++)
        if (!named[s_tl_set[i].lp]) { named[s_tl_set[i].lp] = true; n_tracks++; }
    if (s_tree.n_look == s_tree.cap_look) {
        uint16_t cap = s_tree.cap_look ? (uint16_t) (s_tree.cap_look * 2u) : 4u;
        tlook_t **more = lumilang_realloc(s_tree.look, sizeof *more * cap);
        if (!more) return;
        s_tree.look = more;
        s_tree.cap_look = cap;
    }
    size_t bytes = sizeof(tlook_t) + sizeof(tlook_entry_t) * s_tl_n_entries + sizeof(tlook_set_t) * s_tl_n_sets + sizeof(tlook_track_t) * n_tracks;
    tlook_t *l = lumilang_malloc(bytes);
    if (!l) return;
    memset(l, 0, bytes);
    l->rec = (uint16_t) (r - s_tree.n);
    l->entry = (tlook_entry_t *) (l + 1);
    l->set = (tlook_set_t *) (l->entry + s_tl_n_entries);
    l->track = (tlook_track_t *) (l->set + s_tl_n_sets);
    memcpy(l->entry, s_tl_entry, sizeof(tlook_entry_t) * s_tl_n_entries);
    memcpy(l->set, s_tl_set, sizeof(tlook_set_t) * s_tl_n_sets);
    l->n_entries = s_tl_n_entries;
    l->n_sets = s_tl_n_sets;
    for (uint8_t lp = 0; lp < TLP__N; lp++) {
        if (!named[lp]) continue;
        tlook_track_t *t = &l->track[l->n_tracks++];
        t->lp = lp;
        t->owner = -1;
        t->base = t->drawn = t->to = tlook_base_of(r, lp);
    }
    s_tree.look[s_tree.n_look++] = l;
    r->look = s_tree.n_look;
    for (uint8_t i = 0; i < l->n_entries; i++) if (l->entry[i].cond == TLC_BIND) r->flags |= TF_DYN;
}

/* The record whose `pressed` a look reads: itself when it takes a press, else its nearest ancestor that does. */
/* @cost O(depth) per call; depth <= LUMILANG_MAX_DEPTH */
static bool tlook_pressed(const tree_node_t *r)
{
    for (; r; r = r->parent == TREE_NONE ? NULL : &s_tree.n[r->parent])
        if (tree_takes_press(r)) return (int) (r - s_tree.n) == s_tree.press;
    return false;
}

/* The topmost entry at or below `below` that holds and names `lp`; -1 the record's own. */
/* @cost O(entries x sets) per call; entries <= TREE_LOOK_ENTRIES, sets <= TREE_LOOK_SETS */
static int tlook_owner(const tlook_t *l, uint8_t lp, int below, const tlook_set_t **set)
{
    for (int i = below - 1; i >= 0; i--) {
        const tlook_entry_t *en = &l->entry[i];
        if (!en->holds) continue;
        for (uint8_t k = 0; k < en->n_sets; k++)
            if (l->set[en->first_set + k].lp == lp) { *set = &l->set[en->first_set + k]; return i; }
    }
    *set = NULL;
    return -1;
}

/* What `t` shows at `now`: its move, or its drawn look. */
static tval_t tlook_shows(const tlook_track_t *t, uint32_t now)
{
    if (!t->tween) return t->to;
    uint32_t e = now - t->t0;
    if (e < t->delay) return t->from;
    return tlook_mix(t->lp, t->mix, t->from, t->to, tlook_curve(t->curve, t->mix, e - t->delay, t->ms));
}

static void tlook_move(tlook_t *l);

/* Entry `owner` has `t` now in place of `was`: a move from where it is, timed by the entry arriving (its way in) or
 * the one leaving (its way out, after its delay); nothing when the looks are equal or the class does not animate. */
/* @cost O(entries x sets) per owner change; as tlook_owner */
static void tlook_retime(tlook_t *l, tlook_track_t *t, int was, int owner, uint32_t now)
{
    tval_t from = tlook_shows(t, now);
    const tlook_set_t *s = NULL;
    tval_t to = t->base;
    if (owner >= 0 && tlook_owner(l, t->lp, owner + 1, &s) == owner) to = s->to;
    const tlook_set_t *by = s;
    uint16_t ms = s ? s->ms_in : 0, delay = s ? s->delay_in : 0;
    if (owner < was) {   /* leaving: the old owner's way out (it no longer holds, so its set is read off it directly) */
        const tlook_set_t *old = NULL;
        for (uint8_t k = 0; k < l->entry[was].n_sets; k++)
            if (l->set[l->entry[was].first_set + k].lp == t->lp) old = &l->set[l->entry[was].first_set + k];
        by = old;
        ms = old ? old->ms_out : 0;
        delay = old ? old->delay_out : 0;
    }
    t->owner = (int8_t) owner;
    t->drawn = from;
    t->to = to;
    bool animates = trig_state_motion().ms != 0;
    if (!by || !ms || !animates || tlook_same(t->lp, from, to)) {
        t->tween = false;   /* a snap: the next frame puts `to` */
        tlook_move(l);
        return;
    }
    t->from = from;
    t->to = to;
    t->t0 = now;
    t->ms = ms;
    t->delay = delay;
    t->curve = by->curve;
    t->mix = by->mix;
    t->tween = true;
    tlook_move(l);
}

/* A property's frame at `now`: written and the record repainted only when the glass would show it differently; whether it still moves. */
/* @cost O(nodes x tracks + areas x areas) per property per frame; as tlook_put and tree_invalidate; bounded: the subtree walk runs on a text colour that moved */
static bool tlook_frame(tlook_t *l, tlook_track_t *t, uint32_t now)
{
    tree_node_t *r = &s_tree.n[l->rec];
    tval_t shows = tlook_shows(t, now);
    bool moving = t->tween && now - t->t0 < (uint32_t) t->delay + t->ms;
    if (!moving && t->tween) { t->tween = false; shows = t->to; }
    if (!tlook_same(t->lp, shows, t->drawn)) {
#ifndef ESP_PLATFORM
        if (getenv("TREE_TRACE")) fprintf(stderr, "@@TLOOK rec %u lp %u owner %d tween %d t %u/%u+%u num %d->%d now %d\n", l->rec, t->lp, t->owner, t->tween,
                                          (unsigned) (now - t->t0), t->delay, t->ms, (int) t->drawn.num, (int) t->to.num, (int) shows.num);
#endif
        int32_t shrank = t->lp == TLP_GROW && t->drawn.num > shows.num ? t->drawn.num - shows.num : 0;   /* where it was drawn grown */
        t->drawn = shows;
        tlook_put(r, t->lp, shows);
        tree_invalidate(r, shrank);
    }
    return moving;
}

/* After any entry turned: each property's owner again, a move where it changed. */
/* @cost O(tracks x entries x sets) per condition change; as tlook_owner and tlook_frame */
static void tlook_resolve(tlook_t *l, uint32_t now)
{
    for (uint8_t i = 0; i < l->n_tracks; i++) {
        tlook_track_t *t = &l->track[i];
        const tlook_set_t *s;
        int owner = tlook_owner(l, t->lp, l->n_entries, &s);
        if (owner != t->owner) tlook_retime(l, t, t->owner, owner, now);
        tlook_frame(l, t, now);
    }
}

/* The record's own look read again (a patch wrote it): the base of every track; a track the record owns shows it. */
/* @cost O(tracks x nodes) per call; tracks <= TLP__N, as tlook_put; bounded: the subtree walk runs on a text colour under a look */
static void tlook_rebase(tree_node_t *r)
{
    tlook_t *l = s_tree.look[r->look - 1];
    for (uint8_t i = 0; i < l->n_tracks; i++) {
        tlook_track_t *t = &l->track[i];
        t->base = tlook_base_of(r, t->lp);
        if (t->owner < 0 && !t->tween) t->drawn = t->to = t->base;
        else {
            if (t->owner < 0) t->to = t->base;   /* a move back to the record's own: its new own */
            tlook_put(r, t->lp, t->drawn);   /* the look over the patch, as look_patched() keeps it */
        }
    }
}

/* A condition turned at `now`: on at once; off once `min` has run (else kept, let go by the heartbeat). */
/* @cost O(tracks x entries x sets) per turn; as tlook_resolve */
static void tlook_want(tlook_t *l, tlook_entry_t *en, bool on, uint32_t now)
{
    en->wants = on;
    if (on == en->holds) return;
    if (on) en->since = now;
    else if (now - en->since < en->min) { tlook_move(l); return; }
    en->holds = on;
    tlook_resolve(l, now);
}

/* Every record's state entries against its states now (a press, a patch of disabled or checked). */
/* @cost O(looks x entries x tracks x entries x sets) per call; looks = records with a look block, as tlook_want; bounded: entries <= TREE_LOOK_ENTRIES, sets <= TREE_LOOK_SETS */
static void tlook_states(uint32_t now)
{
    for (uint16_t i = 0; i < s_tree.n_look; i++) {
        tlook_t *l = s_tree.look[i];
        const tree_node_t *r = &s_tree.n[l->rec];
        uint8_t state = (uint8_t) (r->state | (tlook_pressed(r) ? TST_PRESSED : 0));
        for (uint8_t k = 0; k < l->n_entries; k++)
            if (l->entry[k].cond == TLC_STATE) tlook_want(l, &l->entry[k], (state & l->entry[k].state) != 0, now);
    }
}

/* A record's binding entries read against the state (a build, a patch). */
/* @cost O(entries x tracks x entries x sets + texts + instr) per record; as tlook_want and truthy; bounded: entries <= TREE_LOOK_ENTRIES, sets <= TREE_LOOK_SETS */
static void tlook_binds(ctx_t *c, tree_node_t *r, uint32_t now)
{
    tlook_t *l = s_tree.look[r->look - 1];
    for (uint8_t k = 0; k < l->n_entries; k++)
        if (l->entry[k].cond == TLC_BIND) tlook_want(l, &l->entry[k], truthy(c, l->entry[k].en), now);
}

static void tree_timer_run(void);

static void tlook_move(tlook_t *l)
{
    l->moving = true;
    tree_timer_run();
}

/* The heartbeat's looks: every moving block's tracks, and an entry kept on through `min` let go. */
/* @cost O(looks x entries x tracks x entries x sets) per frame; as tlook_resolve for each entry let go; bounded: entries <= TREE_LOOK_ENTRIES, sets <= TREE_LOOK_SETS */
static bool tlook_tick(uint32_t now)
{
    bool any = false;
    for (uint16_t i = 0; i < s_tree.n_look; i++) {
        tlook_t *l = s_tree.look[i];
        if (!l->moving) continue;
        bool moving = false;
        for (uint8_t k = 0; k < l->n_entries; k++) {
            tlook_entry_t *en = &l->entry[k];
            if (en->holds && !en->wants) {
                if (now - en->since < en->min) moving = true;
                else { en->holds = false; tlook_resolve(l, now); }
            }
        }
        for (uint8_t t = 0; t < l->n_tracks; t++) moving |= tlook_frame(l, &l->track[t], now);
        l->moving = moving;
        any |= moving;
    }
    return any;
}

/* The record a press holds, and what that moves. */
/* @cost O(looks x entries x tracks x entries x sets) per press change; as tlook_states; bounded: entries <= TREE_LOOK_ENTRIES, sets <= TREE_LOOK_SETS */
static void tree_pressed(int16_t rec)
{
    if (s_tree.press == rec) return;
    s_tree.press = rec;
    tlook_states(lv_tick_get());
}

/* -------------------------------------------------------------------------------------------------- refresh loop -- */

#if LUMILANG_TREE_REFR
/* One band of an area drawn into the display's buffer and flushed: refr_area(), draw_buf_flush() and call_flush_cb()
 * of lv_refr.c for a screen of records: the screen's own ground, then the records. */
/* @cost O(nodes x tracks) per band; as tree_draw */
static void tree_refr_band(lv_display_t *d, ctx_t *c, const lv_area_t *band, int32_t y_off, bool last)
{
    lv_layer_t *layer = d->layer_head;
    layer->draw_buf = d->buf_act;
    layer->_clip_area = *band;
    layer->phy_clip_area = *band;
    layer->partial_y_offset = y_off;
    layer->all_tasks_added = false;
    if (d->render_mode == LV_DISPLAY_RENDER_MODE_PARTIAL) {
        layer->buf_area = *band;
        lv_draw_buf_reshape(layer->draw_buf, layer->color_format, lv_area_get_width(band), lv_area_get_height(band), LV_STRIDE_AUTO);
    } else {
        lv_area_set(&layer->buf_area, 0, 0, lv_display_get_horizontal_resolution(d) - 1, lv_display_get_vertical_resolution(d) - 1);
        lv_draw_buf_reshape(layer->draw_buf, layer->color_format, lv_area_get_width(&layer->buf_area), lv_area_get_height(&layer->buf_area),
                            d->stride_is_auto ? LV_STRIDE_AUTO : layer->draw_buf->header.stride);
    }
    lv_layer_reset(layer);
    lv_draw_rect_dsc_t ground;
    lv_draw_rect_dsc_init(&ground);
    ground.bg_color = lv_obj_get_style_bg_color(s_tree.root, LV_PART_MAIN);
    ground.bg_opa = lv_obj_get_style_bg_opa(s_tree.root, LV_PART_MAIN);
    lv_area_t screen;
    lv_obj_get_coords(s_tree.root, &screen);
    if (ground.bg_opa > LV_OPA_MIN) lv_draw_rect(layer, &ground, &screen);
    tree_draw(layer, c, 0, band, (tree_recolor_t) { lv_color_black(), 0 });
    layer->all_tasks_added = true;
    while (layer->draw_task_head) {
        lv_draw_dispatch_wait_for_request();
        lv_draw_dispatch();
    }
    d->refreshed_area = *band;
    if (lv_display_is_double_buffered(d)) {
        while (d->flushing) {}
    }
    d->flushing = 1;
    d->flushing_last = last;
    lv_area_t offset = { band->x1 + d->offset_x, band->y1 + d->offset_y, band->x2 + d->offset_x, band->y2 + d->offset_y };
    lv_display_send_event(d, LV_EVENT_FLUSH_START, &offset);
    if (d->flush_cb) d->flush_cb(d, &offset, layer->draw_buf->data);
    lv_display_send_event(d, LV_EVENT_FLUSH_FINISH, &offset);
    if (lv_display_is_double_buffered(d) && (d->render_mode != LV_DISPLAY_RENDER_MODE_DIRECT || last))
        d->buf_act = d->buf_act == d->buf_1 ? d->buf_2 : d->buf_1;
    s_tree.bands++;
    s_tree.px += (uint32_t) lv_area_get_size(band);
}

/* The rows one draw buffer holds of an area this wide (get_max_row()). */
static int32_t tree_max_rows(const lv_display_t *d, const lv_area_t *area)
{
    uint32_t stride = lv_draw_buf_width_to_stride(lv_area_get_width(area), d->color_format);
    int32_t rows = stride ? (int32_t) (d->buf_act->data_size / stride) : 1;
    return rows < 1 ? 1 : LV_MIN(rows, lv_area_get_height(area));
}

/* A double-buffered full or direct display: what the last refresh drew copied into the buffer about to be drawn
 * (refr_sync_areas()), and this refresh's areas kept for the next. */
/* @cost O(areas) per refresh; areas <= TREE_INV_MAX */
static void tree_refr_sync(lv_display_t *d, const bool joined[TREE_INV_MAX])
{
    while (d->flushing) {}
    lv_draw_buf_t *other = d->buf_act == d->buf_1 ? d->buf_2 : d->buf_1;
    for (uint16_t i = 0; i < s_tree.n_sync; i++) lv_draw_buf_copy(d->buf_act, &s_tree.sync[i], other, &s_tree.sync[i]);
    s_tree.n_sync = 0;
    for (uint16_t i = 0; i < s_tree.n_inv; i++) if (!joined[i]) s_tree.sync[s_tree.n_sync++] = s_tree.inv[i];
}

/* One invalid area: in partial mode band by band, as many rows as the draw buffer holds; else at once. */
/* @cost O(bands x nodes x tracks) per area; as tree_refr_band */
static void tree_refr_area(lv_display_t *d, ctx_t *c, const lv_area_t *area, bool last)
{
    if (d->render_mode != LV_DISPLAY_RENDER_MODE_PARTIAL) { tree_refr_band(d, c, area, 0, last); return; }
    int32_t rows = tree_max_rows(d, area), y_off = 0;
    for (int32_t y = area->y1; y <= area->y2; y += rows) {
        lv_area_t band = { area->x1, y, area->x2, LV_MIN(y + rows - 1, area->y2) };
        tree_refr_band(d, c, &band, y_off, last && band.y2 == area->y2);
        y_off += lv_area_get_height(&band);
    }
}

/* The areas of this refresh: what the one object asked LVGL for and this file's, joined; the last one to draw, -1
 * when there is nothing or no buffer. */
/* @cost O(areas x areas) per refresh; as tree_inv_add for each area LVGL kept and tree_inv_join; bounded: both lists hold at most TREE_INV_MAX areas */
static int tree_refr_collect(lv_display_t *d, bool joined[TREE_INV_MAX])
{
    for (uint32_t i = 0; i < d->inv_p; i++) tree_inv_add(&d->inv_areas[i]);
    d->inv_p = 0;
    if (!s_tree.n_inv || !d->buf_act || !d->buf_act->data) return -1;
    lv_display_send_event(d, LV_EVENT_REFR_START, NULL);
    tree_inv_join(d, joined);
    int last = -1;
    for (uint16_t i = 0; i < s_tree.n_inv; i++) if (!joined[i]) last = i;
    return last;
}

/* One refresh of the record screen (lv_display_refr_timer()): the areas LVGL's own invalidations left and this file's,
 * joined, each drawn band by band and flushed. */
/* @cost O(areas x areas + areas x bands x nodes x tracks) per refresh; areas <= TREE_INV_MAX, as tree_inv_join and tree_refr_band */
static void tree_refresh(lv_display_t *d)
{
    if (!d || !tree_active() || !s_doc_owned || !s_tree.root) return;   /* between a document going and the next built */
    bool joined[TREE_INV_MAX] = { false };
    int last = tree_refr_collect(d, joined);
    if (last < 0) return;
    ctx_t c = tree_ctx();
    if (lv_display_is_double_buffered(d) && d->render_mode != LV_DISPLAY_RENDER_MODE_PARTIAL) tree_refr_sync(d, joined);
    d->rendering_in_progress = true;
    lv_refr_set_disp_refreshing(d);   /* lv_draw_dispatch() walks the refreshing display's layers */
    lv_display_send_event(d, LV_EVENT_RENDER_START, NULL);
    for (uint16_t i = 0; i < s_tree.n_inv; i++)
        if (!joined[i]) tree_refr_area(d, &c, &s_tree.inv[i], i == last);
    lv_display_send_event(d, LV_EVENT_RENDER_READY, NULL);
    lv_refr_set_disp_refreshing(NULL);
    d->rendering_in_progress = false;
    s_tree.n_inv = 0;
    s_tree.refreshes++;
#if LV_DRAW_SW_COMPLEX == 1
    lv_draw_sw_mask_cleanup();
#endif
    lv_display_send_event(d, LV_EVENT_REFR_READY, NULL);
}

/* LVGL's refresh timer stood down while a record screen is shown: paused with a period it never reaches (an
 * invalidation resumes it, so a deletion is not enough); lv_refr_now() still runs LVGL's walk of the one object, so a
 * tool that forces a frame gets one. Put back when the screen goes. */
/* @cost O(areas) per call; areas <= TREE_INV_MAX, handed back to LVGL */
static void tree_refr_own(bool own)
{
    lv_display_t *d = lv_display_get_default();
    if (!d || !d->refr_timer) return;
    if (own && !s_tree.refr_owned) {
        lv_timer_set_period(d->refr_timer, INT32_MAX);
        lv_timer_pause(d->refr_timer);
        s_tree.refr_owned = true;
    } else if (!own && s_tree.refr_owned) {
        lv_timer_set_period(d->refr_timer, LV_DEF_REFR_PERIOD);
        lv_timer_resume(d->refr_timer);
        s_tree.refr_owned = false;
        for (uint16_t i = 0; i < s_tree.n_inv; i++) lv_inv_area(d, &s_tree.inv[i]);   /* what was owed is LVGL's again */
        s_tree.n_inv = 0;
    }
}
#else
static void tree_refresh(lv_display_t *d) { (void) d; }
static void tree_refr_own(bool own) { (void) own; }
#endif

/* The heartbeat: the looks' frame, then (owning the refresh) the display's. Paused when nothing moves; owning the
 * refresh it runs on, as LVGL's own refresh timer does, so an invalidation from the one object is seen (toy: an idle
 * pass a frame, measured as the idle figure). */
/* @cost O(looks x entries x tracks x entries x sets + areas x areas + areas x bands x nodes x tracks) per frame; as tlook_tick and tree_refresh; bounded: entries <= TREE_LOOK_ENTRIES, sets <= TREE_LOOK_SETS */
static void tree_timer_cb(lv_timer_t *t)
{
    if (!tree_active() || !s_doc_owned) { lv_timer_pause(t); return; }
    bool moving = tlook_tick(lv_tick_get());
    if (s_tree.refr_owned) tree_refresh(lv_display_get_default());
    if (!moving && !s_tree.refr_owned) lv_timer_pause(t);
}

static void tree_timer_run(void)
{
    if (!s_tree.timer) s_tree.timer = lv_timer_create(tree_timer_cb, LV_DEF_REFR_PERIOD, NULL);
    else lv_timer_resume(s_tree.timer);
}

/* -------------------------------------------------------------------------------------------------------- input -- */

/* A record's box as drawn: cut by every ancestor's box, as lv_obj_area_is_visible() cuts it. */
/* @cost O(depth) per call; depth <= LUMILANG_MAX_DEPTH */
static bool tree_visible_box(const tree_node_t *r, lv_area_t *box)
{
    tree_area(r, box);
    for (const tree_node_t *a = r->parent == TREE_NONE ? NULL : &s_tree.n[r->parent]; a; a = a->parent == TREE_NONE ? NULL : &s_tree.n[a->parent]) {
        lv_area_t cut;
        tree_area(a, &cut);
        if (!lv_area_intersect(box, box, &cut)) return false;
    }
    return true;
}

/* The record a press at `p` goes to (lumilang_zone.inc's arbitration for a flat screen): a record whose drawn box holds
 * the point, the topmost; else, among the records whose box grown by its pad holds it, the one whose centre is
 * nearest; -1 none. The pad grows a target's shorter side to 7 mm (zone_pad_auto()); a slider's knob reach is its
 * drawn box. */
/* @cost O(nodes x depth) per press; as tree_visible_box over every record */
static int tree_hit(lv_point_t p)
{
    int exact = -1, padded = -1;
    int64_t best = 0;
    int32_t floor = mm_milli_px(7000);
    for (uint16_t i = 0; i < s_tree.count; i++) {
        const tree_node_t *r = &s_tree.n[i];
        if (!tree_takes_press(r) || !tree_shown(r)) continue;
        lv_area_t box;
        if (!tree_visible_box(r, &box)) continue;
        if (r->kind == TK_SLIDER) lv_area_increase(&box, 0, LUMILANG_PX(lv_dpx(6)));
        zone_box_t zb = { box.x1, box.y1, box.x2, box.y2 };
        if (lv_area_is_point_on(&box, &p, 0)) { exact = i; continue; }   /* a later record draws over an earlier one */
        int32_t pad = zone_pad_auto(r->w, r->h + (r->kind == TK_SLIDER ? 2 * LUMILANG_PX(lv_dpx(6)) : 0), floor);   /* its own size, not the cut box (zone_pad_of) */
        if (!pad || !zone_holds(zb, pad, p.x, p.y)) continue;
        int64_t d2 = zone_d2(zb, p.x, p.y);
        if (padded < 0 || d2 < best) { padded = i; best = d2; }
    }
    return exact >= 0 ? exact : padded;
}

/* The topmost scroller whose box holds `p`; -1 none. */
/* @cost O(nodes x depth) per press; as tree_visible_box */
static int tree_scroller_at(lv_point_t p)
{
    int found = -1;
    for (uint16_t i = 0; i < s_tree.count; i++) {
        const tree_node_t *r = &s_tree.n[i];
        lv_area_t box;
        if (!(r->flags & (TF_SCROLL_X | TF_SCROLL_Y)) || !tree_shown(r) || !tree_visible_box(r, &box)) continue;
        if (lv_area_is_point_on(&box, &p, 0)) found = i;
    }
    return found;
}

/* A number on a whole grid written to the local store: min + steps x step, as text. */
/* @cost O(locals) per write; as local_put */
static void tree_put_steps(const char *name, int32_t value, bool held)
{
    char text[16];
    snprintf(text, sizeof text, "%d", (int) value);
    local_put(name, (unsigned) strlen(name), text, held);
}

/* @cost O(locals + fp x names + groups x shapes x ptx x instr) per move; as local_put and local_repaint's patch */
static void tree_slide(ctx_t *c, tree_node_t *r, int32_t x, bool held)
{
    int32_t min, max, step;
    lumiv_t bind = tree_bind(c, lumiv_at_scope(s_doc_owned, r->node, r->scope), &min, &max, &step);
    unsigned len = 0;
    const char *key = binding_key(bind, &len);
    if (!key || len >= LUMILANG_LOCAL_KEY) return;
    char name[LUMILANG_LOCAL_KEY];
    memcpy(name, key, len);
    name[len] = '\0';
    int32_t total = (max - min) / step;
    int32_t steps = (int32_t) (((int64_t) (x - r->x) * total + r->w / 2) / LV_MAX(r->w, 1));
    steps = tree_clamp(0, steps, total);
    tree_put_steps(name, min + steps * step, held);
    local_repaint(true, true);
}

/* @cost O(nodes + areas x areas) per move; as tree_layout of the scroller and tree_invalidate */
static void tree_scroll_by(tree_node_t *r, int32_t delta)
{
    int32_t view = r->w - r->pad[1] - r->pad[3];
    int32_t to = tree_clamp(0, r->scroll - delta, LV_MAX(r->extent - view, 0));   /* no momentum, no elastic end */
    if (to == r->scroll) return;
    r->scroll = (int16_t) to;
    tree_layout((uint16_t) (r - s_tree.n));
    tree_invalidate(r, 0);
}

/* A `set` under `on.<verb>` of the record, written. */
/* @cost O(keys + locals + fp x names + groups x shapes x ptx x instr) per call; as set_write and the patch it runs */
static void tree_fire(ctx_t *c, const tree_node_t *r, int verb)
{
    lumiv_t set = lumiv_get(lumiv_get(P(c, lumiv_at_scope(s_doc_owned, r->node, r->scope), LUMIK_ON), verb), LUMIK_SET);
    if (lumiv_ok(set)) set_write(set.h, set.s);
}

/* @cost O(nodes x depth + looks x entries x tracks x entries x sets) per press; as tree_hit and tree_pressed; bounded: entries <= TREE_LOOK_ENTRIES, sets <= TREE_LOOK_SETS */
static void tree_on_press(ctx_t *c, lv_point_t p)
{
    int hit = tree_hit(p);
    s_tree.scroller = (int16_t) tree_scroller_at(p);
    s_tree.down = s_tree.last = p;
    s_tree.down_ms = lv_tick_get();
    s_tree.dragging = s_tree.held = false;
    tree_pressed((int16_t) hit);
    if (hit >= 0 && s_tree.n[hit].kind == TK_SLIDER) tree_slide(c, &s_tree.n[hit], p.x, true);
}

/* A slider follows the finger; past the 2 mm slop a scroller does, and the press is no longer the target's; a hold
 * fires once at TREE_HOLD_MS. */
/* @cost O(nodes + locals + fp x names + groups x shapes x ptx x instr + looks x entries x tracks x entries x sets) per move; as tree_scroll_by, tree_slide and tree_pressed; bounded: entries <= TREE_LOOK_ENTRIES, sets <= TREE_LOOK_SETS */
static void tree_on_move(ctx_t *c, tree_node_t *pressed, lv_point_t p)
{
    if (pressed && pressed->kind == TK_SLIDER) {
        if (p.x != s_tree.last.x) tree_slide(c, pressed, p.x, true);
    } else if (s_tree.scroller >= 0) {
        if (!s_tree.dragging && LV_ABS(p.x - s_tree.down.x) >= tree_slop()) {
            s_tree.dragging = true;
            s_tree.last = s_tree.down;
            tree_pressed(-1);   /* LVGL takes the pressed state off a target once the scroll has the finger */
        }
        if (s_tree.dragging) tree_scroll_by(&s_tree.n[s_tree.scroller], p.x - s_tree.last.x);
    }
    if (pressed && (pressed->flags & TF_HOLD) && !s_tree.held && !s_tree.dragging && lv_tick_get() - s_tree.down_ms >= TREE_HOLD_MS) {
        s_tree.held = true;
        tree_fire(c, pressed, LUMIK_HOLD);
    }
    s_tree.last = p;
}

/* A lift that was no drag: a slider lands on its step, a tap target fires its `set` (LVGL's CLICKED: anywhere the
 * press began on it, as the indev keeps its target). */
/* @cost O(keys + locals + fp x names + groups x shapes x ptx x instr) per lift; as tree_fire and tree_slide */
static void tree_on_release(ctx_t *c, tree_node_t *pressed, lv_point_t p)
{
    if (pressed->kind == TK_SLIDER) {
        tree_slide(c, pressed, p.x, false);
        return;
    }
    if ((pressed->flags & TF_TAP) && !(pressed->state & TST_DISABLED) && !s_tree.held) tree_fire(c, pressed, LUMIK_TAP);
}

/* @cost O(nodes x depth + looks x entries x tracks x entries x sets + locals + fp x names + groups x shapes x ptx x instr) per event; as tree_on_press, tree_on_move and tree_on_release; bounded: entries <= TREE_LOOK_ENTRIES, sets <= TREE_LOOK_SETS */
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
    if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        tree_pressed(-1);
        s_tree.scroller = -1;
    }
}

/* --------------------------------------------------------------------------------------------------------- dump -- */

static const char *TREE_KIND_NAME[] = { "box", "row", "col", "spacer", "label", "button", "image", "slider" };

/* Every record as one node of --dump's flat array, after the screen's own row (lumilang_dump.c's dump_node_json()): the
 * fields a layout or hit comparison reads; the rest of a widget's row is not kept by a record. */
/* @cost O(nodes x len) per dump; nodes <= TREE_MAX, len <= LUMILANG_TEXT_MAX, a record's text escaped */
static void tree_dump_json(FILE *out, int screen, int *count)
{
    if (!tree_active()) return;
    ctx_t c = tree_ctx();
    int base = *count;
    for (uint16_t i = 0; i < s_tree.count; i++) {
        const tree_node_t *r = &s_tree.n[i];
        lumiv_t node = lumiv_at_scope(s_doc_owned, r->node, r->scope);
        char name[64] = "", text[LUMILANG_TEXT_MAX] = "";
        lumiv_t id = P(&c, node, LUMIK_ID);
        if (lumiv_is_str(id)) lumilang_json_escape(name, sizeof name, lumiv_text(id, text, sizeof text));
        lumilang_json_escape(text, sizeof text, r->text ? r->text : "");
        int parent = r->parent == TREE_NONE ? screen : base + r->parent;
        fprintf(out, ",{\"parent\":%d,\"name\":\"%s\",\"type\":\"%s\",\"x\":%d,\"y\":%d,\"w\":%d,\"h\":%d,\"cx\":%d,\"cy\":%d,"
                     "\"text\":\"%s\",\"hidden\":%s,\"clickable\":%s,\"enabled\":%s,\"scroll\":\"%s\",\"record\":true}",
                parent, name, TREE_KIND_NAME[r->kind], r->x, r->y, r->w, r->h, r->x + (r->w - 1) / 2, r->y + (r->h - 1) / 2, text,
                tree_shown(r) ? "false" : "true", tree_takes_press(r) ? "true" : "false", (r->state & TST_DISABLED) ? "false" : "true",
                (r->flags & TF_SCROLL_X) ? "x" : (r->flags & TF_SCROLL_Y) ? "y" : "");
        (*count)++;
    }
}

/* ------------------------------------------------------------------------------------------- build, patch, free -- */

/* @cost O(nodes + looks) per free; nodes <= TREE_MAX */
static void tree_free(void)
{
    tree_refr_own(false);
    for (uint16_t i = 0; s_tree.n && i < s_tree.count; i++) free(s_tree.n[i].text);
    free(s_tree.n);
    for (uint16_t i = 0; i < s_tree.n_look; i++) free(s_tree.look[i]);
    free(s_tree.look);
    for (int i = 0; i < s_tree_n_icons; i++) icon_release(s_tree_icons[i]);
    s_tree_n_icons = 0;
    if (s_tree.timer) lv_timer_pause(s_tree.timer);
    s_tree = (tree_t) { .press = -1, .scroller = -1, .timer = s_tree.timer, .refreshes = s_tree.refreshes, .bands = s_tree.bands, .px = s_tree.px };
    lumilang_dump_records_fn = NULL;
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
/* @cost O(nodes x classes x items x keys + looks x entries x tracks x entries x sets) per build; as tree_add, tree_layout_all, tlook_binds and tlook_states; bounded: entries <= TREE_LOOK_ENTRIES, sets <= TREE_LOOK_SETS */
static lv_obj_t *tree_build(ctx_t *c, lv_obj_t *parent, lumiv_t root)
{
    tree_free();
    s_tree.cap = 8;
    s_tree.n = lumilang_malloc(sizeof(tree_node_t) * s_tree.cap);
    if (!s_tree.n) return NULL;
    s_tree.font = lv_obj_get_style_text_font(parent, LV_PART_MAIN);
    s_tree.color = lv_obj_get_style_text_color(parent, LV_PART_MAIN);
    lv_obj_t *probe = lv_obj_create(parent);   /* toy: main's containers keep the theme's gap; a record path owns its default */
    s_tree.theme_gap = (int16_t) lv_obj_get_style_pad_column(probe, LV_PART_MAIN);
    lv_obj_delete(probe);
    if (tree_add(c, root, TREE_NONE, -1) < 0) {
        LUMILOG(W, 194, "tree POC: a kind it does not draw, or more than %u nodes", TREE_MAX);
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
    uint32_t now = lv_tick_get();
    for (uint16_t i = 0; i < s_tree.count; i++)
        if (s_tree.n[i].look) tlook_binds(c, &s_tree.n[i], now);
    tlook_states(now);
    for (uint16_t i = 0; i < s_tree.n_look; i++)   /* a look on at the build snaps: nothing was on the glass before */
        for (uint8_t t = 0; t < s_tree.look[i]->n_tracks; t++) {
            tlook_track_t *track = &s_tree.look[i]->track[t];
            track->tween = false;
            track->drawn = track->to;
            tlook_put(&s_tree.n[s_tree.look[i]->rec], track->lp, track->to);
        }
    lv_obj_remove_flag(parent, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(parent, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(parent, tree_draw_cb, LV_EVENT_DRAW_MAIN, NULL);
    lv_obj_add_event_cb(parent, tree_press_cb, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(parent, tree_press_cb, LV_EVENT_PRESSING, NULL);
    lv_obj_add_event_cb(parent, tree_press_cb, LV_EVENT_RELEASED, NULL);
    lv_obj_add_event_cb(parent, tree_press_cb, LV_EVENT_PRESS_LOST, NULL);
    s_tree.root = parent;
    s_tree.press = s_tree.scroller = -1;
    lumilang_dump_records_fn = tree_dump_json;
#if LUMILANG_TREE_REFR
    tree_refr_own(true);
    tree_timer_run();
#endif
    return parent;
}

/* The tree laid out again; what moved repaints where it was and where it is. */
/* @cost O(nodes x areas x areas) per relayout; as tree_layout_all, then every record once through tree_inv; areas <= TREE_INV_MAX */
static void tree_relayout(void)
{
    lv_area_t *was = lumilang_malloc(sizeof(lv_area_t) * s_tree.count);
    for (uint16_t i = 0; was && i < s_tree.count; i++) tree_area(&s_tree.n[i], &was[i]);
    tree_layout_all();
    for (uint16_t i = 0; i < s_tree.count; i++) {
        lv_area_t now;
        tree_area(&s_tree.n[i], &now);
        if (was && !memcmp(&was[i], &now, sizeof now)) continue;
        if (was) tree_inv(&was[i]);
        tree_inv(&now);
        if (!was) break;   /* no room to compare: the root's box, the whole screen */
    }
    free(was);
}

/* render_tree()'s choice: the records for a screen document that asks for them, else NULL and the objects. */
/* @cost O(nodes x classes x items x keys + looks x entries x tracks x entries x sets) per build; as tree_build; bounded: entries <= TREE_LOOK_ENTRIES, sets <= TREE_LOOK_SETS */
static lv_obj_t *tree_or_objects(ctx_t *c, lv_obj_t *parent, lumiv_t doc, lumiv_t root, bool record)
{
    return lumiv_ok(root) && record && tree_wanted(doc) ? tree_build(c, parent, root) : NULL;
}

/* A label's or a button's text read again; a label whose size moved lays the tree out again. */
/* @cost O(len + bytes + depth) per record; as tree_text and tree_text_size */
static bool tree_patch_text(ctx_t *c, tree_node_t *r, lumiv_t node, bool *relayout)
{
    lv_point_t was = r->kind == TK_LABEL ? tree_text_size(r) : (lv_point_t) { 0, 0 };
    if (!tree_text(c, r, node)) return false;
    if (r->kind == TK_LABEL) {
        lv_point_t size = tree_text_size(r);
        *relayout |= was.x != size.x || was.y != size.y;
    }
    return true;
}

/* Every record that reads the state, read again; what moved repaints, a size or a hidden that moved lays the tree out again. */
/* @cost O(nodes x (classes + len + entries x tracks x entries x sets)) per patch; nodes <= TREE_MAX, as tree_paint, tree_text, tlook_binds and tlook_states; bounded: entries <= TREE_LOOK_ENTRIES, sets <= TREE_LOOK_SETS */
static void tree_patch(lumiv_t state)
{
    if (!tree_active()) return;
    ctx_t context = tree_ctx(), *c = &context;
    context.state = state;
    bool relayout = false;
    uint32_t now = lv_tick_get();
    for (uint16_t i = 0; i < s_tree.count; i++) {
        tree_node_t *r = &s_tree.n[i];
        if (!(r->flags & TF_DYN)) continue;
        lumiv_t node = lumiv_at_scope(c->doc, r->node, r->scope);
        c->fs = LUMIS_INDEX(r->scope);
        bool moved = tree_paint(c, r, node);
        if (r->kind == TK_LABEL || r->kind == TK_BUTTON) moved |= tree_patch_text(c, r, node, &relayout);
        if (r->kind == TK_SLIDER && tree_value(c, r, node))
            tree_invalidate(r, LUMILANG_PX(lv_dpx(6)) + r->h);
        if (tree_states(c, r, node)) moved = true;
        if (tree_hidden(c, r, node)) relayout = true;
        if (r->look) tlook_binds(c, r, now);
        if (moved) tree_invalidate(r, 0);
    }
    tlook_states(now);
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
