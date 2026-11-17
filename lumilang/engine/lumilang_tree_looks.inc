/* POC, not for merge. The record path, looks: what a state or a condition changes about a record's paint, and the
 * move between two looks on LumiLang's own clock. A native button's looks are this file's own (LVGL's style transitions,
 * as the theme plays them); a document's looks (`while`, `on` motions) are parsed and timed by lumilang_look.inc, the
 * object path's own code, and only written to the record here. Included twice by lumilang_tree.inc: the types
 * (TREE_LOOKS_TYPES) ahead of the tree's state, the code after paint. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

#ifdef TREE_LOOKS_TYPES
/* ---- looks: what a state or a condition changes about a record's paint, and the move between two looks ---- */

enum { TLP_BG, TLP_TEXT, TLP_DARKEN, TLP_GROW, TLP_BG_OPA, TLP__N };   /* a native look's properties; DARKEN: a recolour over the subtree; GROW: px each side */
static const bool TLOOK_COLOUR[TLP__N] = { true, true, true, false, false };

typedef struct { lv_color_t color; uint8_t num; } tval_t;   /* num: an opacity, or px grown */

/* One property an entry sets. */
typedef struct {
    tval_t to;
    uint8_t lp;
} tlook_set_t;

/* One native look: pressed, disabled or checked. */
typedef struct {
    uint8_t state, first_set, n_sets;
} tlook_entry_t;

/* A kind's native looks, one table for every record of the kind; which of them hold is the record's (tlook_t.holds). */
#define TLOOK_KIND_ENTRIES 3u
#define TLOOK_KIND_SETS 7u
typedef struct {
    tlook_entry_t entry[TLOOK_KIND_ENTRIES];
    tlook_set_t set[TLOOK_KIND_SETS];
    uint8_t n_sets;
} tlook_kind_t;

/* One property the record's native looks name: its own look, what is drawn and where it goes: 16 B. */
typedef struct {
    tval_t base, drawn, to;
    int8_t owner;            /* the entry that has it, -1 the record's own */
    uint8_t lp;
    bool tween, queued;      /* queued: a move to `next` waits out its delay, what is in flight running on until then */
} tlook_track_t;

/* A native property's move in flight; a record has these, one a track, only while a native look of its moves. */
typedef struct {
    tval_t from, next;
    uint32_t t0, t1;         /* the move's start; a queued move's, its delay over */
    uint16_t ms, next_ms;
    uint8_t curve;
} tlook_move_t;

/* A label's picked text fading through to its next. */
typedef struct {
    uint32_t t0;
    char *text;              /* the text to land; NULL once it has */
    const lv_image_dsc_t *pic;   /* values: an image's picture to land in its place; NULL once it has */
    uint16_t rec, ms;
    uint8_t curve;
    lv_opa_t opa;            /* the text's own opacity on the last frame */
    bool on, swapped;
} tswap_t;
#define TREE_LOOK_SWAPS 4u   /* the texts fading through at one time */

/* An image record its looks turn or scale: what the image object keeps of the two (lumilang_image_object.inc's rotation
 * and scale), and whether a look that moves it has freed it of its fit. In the
 * record's block ahead of its document's entries (tree_turn_of()). */
typedef struct {
    int32_t scale;           /* freed: the look's scale it was last placed at; else the picture's own; of LV_SCALE_NONE */
    int16_t rotation;        /* 0.1 degree, 0..3599 */
    bool freed;
} tlook_turn_t;

/* One record's looks: one block holds this, a native block's tlook_nat_t and native tracks, a repeat instance's scope, an
 * image's turn, then its document's tracks, key, entries and sets in lumilang_look.inc's types (tlook_own_tracks() and on);
 * its native entries and sets are its kind's table. */
typedef struct {
    uint16_t rec;
    uint8_t states;          /* the TST bits its document looks last read (tlook_look_states) */
    uint16_t at_own, n_own_sets;   /* where its document's entries begin in the block, and its document's sets */
    uint16_t fs;             /* the scope its document's entries were collected in */
    uint8_t n_tracks;
    uint8_t n_own, n_own_tracks;
    uint8_t opa;             /* the record's stated `opacity`, cover without one */
    uint8_t native : 2;      /* 1 + its kind's table (s_tl_kind); 0: no native looks, and no tlook_nat_t */
    bool moving : 1, fresh : 1;   /* moving: its document looks; fresh: not on the glass yet, so a look that is on snaps */
    bool carried : 1;        /* fresh, but its document looks run on from a rebuild's glass (tlook_restore) */
    bool native_moving : 1;
    bool eases : 1;          /* `transition_property`: the document's transition in place of the release's (tlook_timing) */
    bool turns : 1;          /* an image a look turns or scales: a tlook_turn_t stands ahead of its document's entries */
    bool scoped : 1;         /* built in a repeat instance with a value condition: its repeat_scope_t stands ahead of the turn (tlook_rs()) */
    bool shares : 1;         /* its document entries and sets are one copy's of its component, read by every copy (tlook_share_take()); a copy holds none: n_own_sets 0 */
    bool unlayered : 1;      /* its scale's layer did not fit the pool, so it is drawn untransformed (tlook_layer_guard()) */
} tlook_t;
_Static_assert(sizeof(tlook_t) <= 16, "every look block carries a tlook_t: a field past 16 B costs each one");

/* What only native looks (a button's, a slider's) read, after the tlook_t of a block with `native`. */
typedef struct {
    tlook_move_t *move;      /* its native moves in flight, one a track; NULL at rest */
    uint16_t ease_ms;
    uint8_t holds;           /* the native entries that hold, a bit each */
    uint8_t ease_lp, ease_curve;
    tlook_track_t track[];
} tlook_nat_t;

static tlook_nat_t *tlook_nat(const tlook_t *l) { return (tlook_nat_t *) (l + 1); }

/* What the looks and the layout ask of the refresh and the document parts, which come after them; lumilang.c fills the
 * table. @req CI-31 */
typedef struct {
    void (*relayout)(void);                                   /* tree_relayout() */
    void (*timer_run)(void);                                  /* tree_timer_run() */
    bool (*window)(ctx_t *reading, uint16_t list);            /* tree_virt_window(): a scrolled list's slots bound to its window, read in `reading` (NULL: tree_ctx()) */
    bool (*refr_whole_screen)(const lv_display_t *d);         /* tree_refr_whole_screen() */
    void (*invalidate)(const tree_node_t *record, int32_t grow);   /* tree_invalidate(): a two-way scroller's other axis moved */
} tree_looks_hooks_t;
static const tree_looks_hooks_t s_tree_looks;

#else
/* -------------------------------------------------------------------------------------------------------- looks -- */

static lv_display_t *s_tl_display;   /* the display whose frames sample the looks */
static bool s_tl_native;             /* the animation that samples the native moves runs */

static tval_t tlook_val(lv_color_t color, int32_t num) { return (tval_t) { color, (uint8_t) tree_clamp(0, num, 255) }; }
static bool tlook_same(uint8_t lp, tval_t a, tval_t b)
{
    if (lp == TLP_DARKEN) return lv_color_eq(a.color, b.color) && a.num == b.num;   /* a recolour and its opacity */
    return TLOOK_COLOUR[lp] ? lv_color_eq(a.color, b.color) : a.num == b.num;
}

/* Where between `from` and `to` a native move is at `p` of 255, as LVGL's style transition mixes (trans_anim_cb(): a
 * colour by lv_color_mix, a number by (delta x p) >> 8). */
static tval_t tlook_mix(uint8_t lp, tval_t from, tval_t to, int32_t p)
{
    tval_t v = from;
    if (TLOOK_COLOUR[lp]) v.color = p <= 0 ? from.color : p >= 255 ? to.color : lv_color_mix(to.color, from.color, (lv_opa_t) p);
    if (!TLOOK_COLOUR[lp] || lp == TLP_DARKEN) v.num = (uint8_t) (p == 0 ? from.num : p >= 255 ? to.num : from.num + (((to.num - from.num) * p) >> 8));
    return v;
}

/* How far a native move is `e` ms in, of 255, on its curve as LVGL's style transition runs it. */
static int32_t tlook_at(const tlook_move_t *t, uint32_t e)
{
    if (!t->ms || e >= t->ms) return 255;
    lv_anim_t a;
    lv_anim_init(&a);
    a.start_value = 0;
    a.end_value = 255;
    a.duration = (int32_t) t->ms;
    a.act_time = (int32_t) e;
    return anim_path_of((lumilang_curve_t) t->curve)(&a);
}

/* The native looks: [0] a button's, [1] a native slider's (its knob grown while pressed); filled as a build reads the kind. */
static tlook_kind_t s_tl_kind[2];
_Static_assert(sizeof s_tl_kind / sizeof s_tl_kind[0] < 4, "tlook_t's native holds 1 + a kind's index in two bits");

static const tlook_kind_t *tlook_kind(const tlook_t *l) { return l->native ? &s_tl_kind[l->native - 1] : NULL; }

/* Entry `entry` of a kind opens, for `state`; its sets follow. */
static void tlook_add_entry(tlook_kind_t *kind, uint8_t entry, uint8_t state)
{
    kind->entry[entry] = (tlook_entry_t) { .state = state, .first_set = kind->n_sets };
}

/* One property entry `entry` sets. */
static void tlook_add_set(tlook_kind_t *kind, uint8_t entry, uint8_t lp, tval_t to)
{
    kind->set[kind->n_sets++] = (tlook_set_t) { .to = to, .lp = lp };
    kind->entry[entry].n_sets++;
}

/* A native button's looks (lumilang_button.inc, lumilang_native.inc, apply_kind_part_styles()), a later entry over an
 * earlier one as LVGL ranks the states: checked a covering fill of the secondary colour with white text; pressed the
 * third surface (seen where the button has a fill), darkened by 35 and grown 3 dpx; disabled a grey over half. */
/* @lv-obj-del WG1 button_init: lv_obj_add_style*5 lv_obj_set_scroll_on_focus lv_obj_set_scrollable -> tlook_native */
static void tlook_native(void)
{
    tlook_kind_t *kind = &s_tl_kind[0];
    *kind = (tlook_kind_t) { .n_sets = 0 };
    tlook_add_entry(kind, 0, TST_CHECKED);
    tlook_add_set(kind, 0, TLP_BG, tlook_val(lv_color_make(0xF4, 0x43, 0x36), 0));
    tlook_add_set(kind, 0, TLP_BG_OPA, tlook_val(lv_color_black(), LV_OPA_COVER));
    tlook_add_set(kind, 0, TLP_TEXT, tlook_val(lv_color_make(0xFF, 0xFF, 0xFF), 0));   /* the checked style outranks a class's `color` too: tlook_put() */
    tlook_add_entry(kind, 1, TST_PRESSED);
    tlook_add_set(kind, 1, TLP_BG, tlook_val(token_by_id(LUMIVV_SURFACE_3), 0));
    tlook_add_set(kind, 1, TLP_DARKEN, tlook_val(lv_color_black(), NATIVE_DARKEN));
    tlook_add_set(kind, 1, TLP_GROW, tlook_val(lv_color_black(), LUMILANG_PX(lv_dpx(3))));
    tlook_add_entry(kind, 2, TST_DISABLED);
    tlook_add_set(kind, 2, TLP_DARKEN, tlook_val(lv_color_make(0xE0, 0xE0, 0xE0), LV_OPA_50));
}

/* A native slider's one look: its knob grown 3 dpx while pressed, on the button's
 * pressed move. The knob alone grows; tree_draw_reading() reads the track. */
static void tlook_native_slider(void)
{
    tlook_kind_t *kind = &s_tl_kind[1];
    *kind = (tlook_kind_t) { .n_sets = 0 };
    tlook_add_entry(kind, 0, TST_CHECKED);
    tlook_add_entry(kind, 1, TST_PRESSED);
    tlook_add_set(kind, 1, TLP_GROW, tlook_val(lv_color_black(), LUMILANG_PX(lv_dpx(3))));
    tlook_add_entry(kind, 2, TST_DISABLED);
}

/* How a native property moves when a state turns, as LVGL picks a button's transition (obj_transition_states()): into
 * a state with pressed on, the pressed style's own (which names no text colour); else the document's
 * `transition_property` for its one property, or without one the release's (PRESS_UP) for the fill, its opacity and the text;
 * what is left over, the rest style's delayed way back, which names no text colour either. */
static void tlook_timing(const tlook_t *l, uint8_t lp, bool pressed, uint16_t *ms, uint16_t *delay, uint8_t *curve)
{
    *ms = NATIVE_EASE_MS;
    *delay = 0;
    *curve = LUMILANG_CURVE_LINEAR;
    if (pressed && lp != TLP_TEXT) return;
    if (l->eases && lp == tlook_nat(l)->ease_lp) {
        *ms = tlook_nat(l)->ease_ms;
        *curve = tlook_nat(l)->ease_curve;
    } else if (!l->eases && press_animates() && (lp == TLP_BG || lp == TLP_TEXT || lp == TLP_BG_OPA)) {
        *ms = LUMILANG_ROLE_PRESS_UP_MS;
        *curve = LUMILANG_ROLE_PRESS_UP_CURVE;
    } else if (lp == TLP_TEXT) {
        *ms = 0;
    } else {
        *delay = NATIVE_EASE_BACK_DELAY;
    }
}

/* ---- a document's looks: lumilang_look.inc's entries, sets and tracks, written to a record ---- */

/* The border's colour: a field's accent while the keys type into it, `border-color`, the hairline's `outline`, else what
 * LVGL gives the kind (the card's grey, a field's `outline`, black). */
static lv_color_t tree_border_color(const tree_node_t *r)
{
    const tree_paint_t *paint = tree_paint_of(r);
    if (r->kind == TK_INPUT && (r->state & TST_EDITED)) return token_by_id(LUMIVV_ACCENT);
    if (paint && (paint->flags & TP_BORDER_COLOR)) return paint->border;
    if ((paint && (paint->flags & TP_HAIRLINE)) || r->kind == TK_INPUT) return token_by_id(LUMIVV_OUTLINE);
    return tree_card(r) ? tree_card_look(LV_STYLE_BORDER_COLOR).color : lv_color_black();
}

/* Arc record `record`'s hosted block, which keeps its lit and unlit strokes; NULL for any other record. */
/* @cost O(hosts) per call; as tree_host_of */
static tree_arc_t *arc_block_of(const tree_node_t *record) { return record->kind == TK_ARC ? tree_host_of((uint16_t) (record - s_tree.n)) : NULL; }

/* A property of the record's own paint, as a look's value; a property with no field (opacity, scale) at its identity. */
/* @cost O(hosts) per call; as arc_block_of */
static look_value_t tlook_field(const tree_node_t *r, uint8_t lp)
{
    look_value_t v = { .num = 0 };
    switch (lp) {
    case LP_BG: v.color = record_get_background(r); break;
    case LP_TEXT: case LP_TINT: v.color = record_get_color(r); break;
    case LP_BG_OPA: v.num = record_get_background_opacity(r); break;
    case LP_RADIUS: v.num = record_get_radius(r); break;
    case LP_BORDER: v.color = tree_border_color(r); break;   /* paint */
    case LP_OPA: v.num = LV_OPA_COVER; break;
    case LP_SCALE: v.num = LV_SCALE_NONE; break;
    case LP_ARC: case LP_TRACK: {
        const tree_arc_t *arc = arc_block_of(r);
        if (arc) v.color = lp == LP_ARC ? arc->sweep : arc->track;
        break;
    }
    default: break;
    }
    return v;
}

/* Whether the record keeps `lp` in a field of its own: a text colour on an image is not drawn, strokes only an arc has. */
static bool tlook_fielded(const tree_node_t *r, uint8_t lp)
{
    if (lp == LP_TEXT) return r->kind != TK_IMAGE;
    if (lp == LP_ARC || lp == LP_TRACK) return r->kind == TK_ARC;
    return lp == LP_BG || lp == LP_BG_OPA || lp == LP_RADIUS || lp == LP_TINT || lp == LP_BORDER;
}

/* A text colour down the records that state none of their own and whose object has none (an image keeps its tint); each repainted. */
/* @cost O(nodes x tracks) per call; nodes = the record's subtree, tracks <= TLP__N; bounded: tree_invalidate reads one record's look block */
static void tree_tint_below(const tree_node_t *r, lv_color_t color, bool repaint)
{
    for (uint16_t child = r->first; child != TREE_NONE; child = s_tree.n[child].next) {
        tree_node_t *record = &s_tree.n[child];
        if ((record->state & TST_OWN_COLOR) || record->kind == TK_IMAGE || tree_color_stops(record) || lv_color_eq(record_get_color(record), color)) continue;
        record_set_color(record, color);
        if (repaint && (record->kind == TK_LABEL || tree_captioned(record->kind))) tree_invalidate(record, 0);
        tree_tint_below(record, color, repaint);
    }
}

/* @cost O(nodes x tracks) per call; as tree_tint_below, each text it reaches repainted */
static void tree_tint_children(const tree_node_t *r, lv_color_t color) { tree_tint_below(r, color, true); }

/* The document's tracks in the record's block, after its native tracks; then, in a block with document entries, the
 * node instance's key a rebuild carries its looks by (look_node()'s; 0 none) and its entries and sets, last so that a
 * copy sharing its component's entries and sets (`shares`) ends at its tlook_share_t where they would begin. */
#define TLOOK_KEY_ROOM ((sizeof(uint32_t) + __alignof__(look_entry_t) - 1) / __alignof__(look_entry_t) * __alignof__(look_entry_t))
_Static_assert(__alignof__(look_track_t) <= __alignof__(look_entry_t) && sizeof(look_track_t) % __alignof__(look_entry_t) == 0,
               "a block's entries follow its tracks and key aligned");
static look_track_t *tlook_own_tracks(const tlook_t *l) { return (look_track_t *) ((char *) l + l->at_own); }
static uint32_t *tlook_key(const tlook_t *l) { return (uint32_t *) (tlook_own_tracks(l) + l->n_own_tracks); }
static look_entry_t *tlook_own_entries(const tlook_t *l) { return (look_entry_t *) ((char *) tlook_key(l) + TLOOK_KEY_ROOM); }
static look_set_t *tlook_own_sets(const tlook_t *l) { return (look_set_t *) (tlook_own_entries(l) + l->n_own); }

/* @req UI-74 What a block of shared looks keeps of its own: the definition (the copy whose block holds the entries and sets) the
 * look index of the copy whose state they hold now, a copy its definition's; then that copy's state while another holds
 * them, TLOOK_STATE_BYTES an entry. After a definition's sets; where a copy's entries would be. */
typedef struct {
    uint16_t link;
    uint8_t state[];
} tlook_share_t;
/* An entry's state a copy keeps: the byte of its flags (holds, wants; alternate and split are its component's) and `keys`. */
#define TLOOK_STATE_AT (offsetof(look_entry_t, keys) - 1u)
#define TLOOK_STATE_BYTES 2u
_Static_assert(offsetof(look_entry_t, keys) == offsetof(look_entry_t, n_sets) + 2u, "an entry's flags are the byte before keys");
static tlook_share_t *tlook_share(const tlook_t *l)
{
    return l->n_own_sets ? (tlook_share_t *) (tlook_own_sets(l) + l->n_own_sets) : (tlook_share_t *) tlook_own_entries(l);
}

/* @cost O(tracks) per call; tracks <= LP__N */
static look_track_t *tlook_own_track(const tlook_t *l, uint8_t lp)
{
    look_track_t *track = tlook_own_tracks(l);
    for (uint8_t i = 0; i < l->n_own_tracks; i++)
        if (track[i].lp == lp) return &track[i];
    return NULL;
}

/* looks: a box's scale moving: where its transform layer drew and draws now repaints past its box at the larger of the
 * two scales (tree_scale_invalidate(); the track still holds the last one drawn). */
/* @cost O(tracks + areas x areas) per write; as tlook_own_track and tree_scale_invalidate */
static void tlook_scale_repaint(const tree_node_t *r, int32_t scale)
{
    const look_track_t *t = tlook_own_track(s_tree.look[record_get_look(r) - 1], LP_SCALE);
    int32_t was = t && (t->flags & LT_DRAWN) ? t->drawn.num : LV_SCALE_NONE;
    s_layer_dirty |= (scale == LV_SCALE_NONE) != (was == LV_SCALE_NONE);   /* a layer starts or ends: the guard looks again */
    tree_scale_invalidate(r, LV_MAX(scale, was));
}

/* @cost O(nodes x tracks + areas x areas) per write; as tree_tint_children, on a text colour only, and tlook_scale_repaint */
static void tlook_field_set(tree_node_t *r, uint8_t lp, look_value_t v)
{
    switch (lp) {
    case LP_BG: record_set_background(r, v.color); break;
    case LP_BG_OPA: record_set_background_opacity(r, (lv_opa_t) tree_clamp(0, v.num, 255)); break;
    case LP_TEXT: if (r->kind != TK_IMAGE) { record_set_color(r, v.color); tree_tint_children(r, v.color); } break;
    case LP_TINT: record_set_color(r, v.color); break;
    case LP_RADIUS: record_set_radius(r, (int16_t) v.num); break;
    case LP_BORDER: tree_border_set(r, v.color); break;   /* paint */
    case LP_SCALE: tlook_scale_repaint(r, v.num); break;   /* a box's; a picture's is its turn's (tlook_turn_put()) */
    case LP_ARC: case LP_TRACK: {
        tree_arc_t *arc = arc_block_of(r);
        if (arc) *(lp == LP_ARC ? &arc->sweep : &arc->track) = v.color;
        break;
    }
    default: break;   /* opacity is read off the track at draw, as a box's scale is (tree_draw_layered()) */
    }
}

/* Whether the record's own colour looks hide its native recolour: a colour look
 * written while the node is in a state lays a clear RECOLOR_OPA over that state's and stops its transition. */
/* @cost O(tracks) per call; tracks <= LP__N */
static bool tlook_filtered(const tlook_t *l)
{
    const look_track_t *track = tlook_own_tracks(l);
    for (uint8_t i = 0; l->states && i < l->n_own_tracks; i++)
        if ((track[i].flags & LT_DRAWN) && LOOK_IS_COLOUR(track[i].lp)) return true;
    return false;
}

/* The opacity a record is drawn under, of 255, as LVGL's refresh hands it down a layer (refr_obj()): `top`, the
 * root's parent's, times each descendant's in turn, a record's own its `opacity` look or its stated one. */
/* @cost O(depth x tracks) per call; depth <= LUMILANG_MAX_DEPTH, tracks <= LP__N */
static int32_t tlook_opa_from(const tree_node_t *record, int32_t top)
{
    int32_t all = record->parent == TREE_NONE ? top : tlook_opa_from(&s_tree.n[record->parent], top);
    if (!record_get_look(record)) return all;
    const tlook_t *l = s_tree.look[record_get_look(record) - 1];
    const look_track_t *t = tlook_own_track(l, LP_OPA);
    int32_t own = t && (t->flags & LT_DRAWN) ? t->drawn.num : l->opa;
    return own < LV_OPA_MAX ? LV_OPA_MIX2(all, own) : all;
}

/* @cost O(depth x tracks) per call; as tlook_opa_from */
static int32_t tlook_opa_under(const tree_node_t *record)
{
    return tlook_opa_from(record, LV_OPA_COVER);
}

/* compose: what a draw that reads `layer->opa` itself takes for a record (a shadow, a line's stroke): the layer's,
 * times each record's own from the root down. */
/* @cost O(depth x tracks) per call; as tlook_opa_from; bounded: no walk on a tree where no record states or looks an opacity */
static lv_opa_t tlook_layer_opa(const lv_layer_t *layer, const tree_node_t *record)
{
    return s_tree.fades ? (lv_opa_t) tlook_opa_from(record, layer->opa) : layer->opa;
}

/* `opa` of a record's fill, picture or text under its opacity: no layer, each draw fades on its own, nothing below LV_OPA_MIN. */
/* @cost O(depth x tracks) per call; as tlook_opa_under; bounded: no walk on a tree where no record states or looks an opacity */
static lv_opa_t tlook_fade(const tree_node_t *r, lv_opa_t opa)
{
    if (!s_tree.fades || opa <= LV_OPA_MIN) return opa;
    int32_t all = tlook_opa_under(r);
    if (all <= LV_OPA_MIN) return LV_OPA_TRANSP;
    return all < LV_OPA_MAX ? (lv_opa_t) LV_OPA_MIX2(opa, all) : opa;
}

/* The swap fading the record's text, or NULL. */
static tswap_t *tlook_swap_of(const tree_node_t *r)
{
    for (uint8_t i = 0; s_tree.n_swap && i < TREE_LOOK_SWAPS; i++)
        if (s_tree.swap[i].on && s_tree.swap[i].rec == (uint16_t) (r - s_tree.n)) return &s_tree.swap[i];
    return NULL;
}

/* A text's or a picture's: its own opacity a swap's while one fades it; a button's caption is under the button's stated
 * opacity once more, as the object path's caption takes the node's styles. */
/* @cost O(depth x tracks) per call; as tlook_fade */
static lv_opa_t tlook_fade_text(const tree_node_t *r, lv_opa_t opa)
{
    const tswap_t *swap = tlook_swap_of(r);
    if (swap) opa = swap->opa;
    opa = tlook_fade(r, opa);
    if (!s_tree.fades || r->kind != TK_BUTTON || !record_get_look(r)) return opa;
    lv_opa_t stated = s_tree.look[record_get_look(r) - 1]->opa;
    return stated < LV_OPA_MAX ? (lv_opa_t) LV_OPA_MIX2(opa, stated) : opa;
}

/* The record's stated `opacity`: the last of its classes that states it, its own over them. */
/* @cost O(classes) per call; classes <= 8, as tree_key */
static lv_opa_t tlook_stated_opacity(ctx_t *c, lumiv_t node)
{
    lumiv_t opacity = tree_key(c, node, LUMIK_OPACITY);
    return lumiv_ok(opacity) ? opa_of_percent(lumiv_int(opacity, 100)) : LV_OPA_COVER;
}

/* After a patch the stated `opacity` is read again: what is drawn where no opacity look is on, and what that look moves from. */
/* @cost O(classes + areas x areas) per patch; as tree_key and tree_invalidate */
static void tlook_opacity(ctx_t *c, tlook_t *l, tree_node_t *r)
{
    lv_opa_t opa = tlook_stated_opacity(c, lumiv_at_scope(c->doc, r->node, r->scope));
    if (opa == l->opa) return;
    l->opa = opa;
    s_tree.fades |= TREE_FADES;
    look_track_t *t = tlook_own_track(l, LP_OPA);
    if (t) t->base.num = opa;
    tree_invalidate(r, 0);
}

/* The scale look an image record shows, of LV_SCALE_NONE: none when it has none. */
/* @cost O(tracks) per call; tracks <= LP__N, as tlook_own_track */
static int32_t tlook_scale_drawn(const tlook_t *l)
{
    const look_track_t *scale = tlook_own_track(l, LP_SCALE);
    return scale && (scale->flags & LT_DRAWN) ? scale->drawn.num : LV_SCALE_NONE;
}

/* The scale a record's layer draws at, of LV_SCALE_NONE: none for a picture, which turns and scales by its own
 * transform, and none while its layer does not fit the pool (tlook_layer_guard()). */
/* @cost O(tracks) per call; as tlook_scale_drawn */
static int32_t tlook_layer_scale(const tlook_t *look)
{
    return look->turns || look->unlayered ? LV_SCALE_NONE : tlook_scale_drawn(look);
}

/* The pool a record's layer takes now; 0 when it draws none. */
/* @cost O(tracks + depth) per call; as tlook_scale_drawn and tree_shown_up */
static uint32_t tlook_layer_need(const tlook_t *look)
{
    const tree_node_t *record = &s_tree.n[look->rec];
    int32_t scale = tlook_layer_scale(look);
    if (scale == LV_SCALE_NONE || scale <= 0 || !tree_shown_up(look->rec)) return 0;
    return look_layer_area(record->w, record->h, 5, scale, false);
}

/* A layer's need with the layers of the records it is drawn inside, which LVGL holds meanwhile; 0 with none of its own. */
/* @cost O(depth x (tracks + depth)) per call; as tlook_layer_need for the record and each record above it */
static uint32_t tlook_layer_chain(const tlook_t *look)
{
    uint32_t sum = tlook_layer_need(look);
    for (uint16_t at = s_tree.n[look->rec].parent; sum && at != TREE_NONE; at = s_tree.n[at].parent)
        if (record_get_look(&s_tree.n[at])) sum += tlook_layer_need(s_tree.look[record_get_look(&s_tree.n[at]) - 1]);
    return sum;
}

/* The peak the layers kept reach, the largest in `largest`: LVGL keeps two layer buffers alive. */
/* @cost O(looks x depth x (tracks + depth)) per call; as tlook_layer_chain for each look */
static uint32_t tlook_layer_peak(uint32_t *largest)
{
    uint32_t first = 0, second = 0;
    for (uint16_t index = 0; index < s_tree.n_look; index++) {
        uint32_t chain = tlook_layer_chain(s_tree.look[index]);
        if (chain > first) {
            second = first;
            first = chain;
        } else if (chain > second) {
            second = chain;
        }
    }
    *largest = first;
    return first + second;
}

/* @cost O(tracks + areas x areas) per call; as tlook_scale_drawn and tree_scale_invalidate */
static void tlook_layer_repaint(const tlook_t *look)
{
    tree_scale_invalidate(&s_tree.n[look->rec], LV_MAX(tlook_scale_drawn(look), LV_SCALE_NONE));
}

/* The look whose layer is the largest kept; NULL with none. */
/* @cost O(looks x (tracks + depth)) per call; as tlook_layer_need for each look */
static tlook_t *tlook_layer_largest(uint32_t *need)
{
    tlook_t *largest = NULL;
    *need = 0;
    for (uint16_t index = 0; index < s_tree.n_look; index++) {
        uint32_t own = tlook_layer_need(s_tree.look[index]);
        if (own > *need) {
            largest = s_tree.look[index];
            *need = own;
        }
    }
    return largest;
}

/* SPEC section 5's guard on records: once a scale left or reached its identity or
 * a scaled record was built, one drawn untransformed takes its layer back with LOOK_LAYER_HYST to spare, then the
 * largest the pool cannot hold beside the others kept is drawn untransformed and logged once; each change repaints. */
/* @cost O(looks x looks x depth x (tracks + depth)) per scale change; one tlook_layer_peak per record taken back or dropped */
static void tlook_layer_guard(void)
{
    if (!s_layer_dirty || !(s_tree.fades & TREE_SCALES)) return;
    s_layer_dirty = false;
    lv_mem_monitor_t pool = { 0 };
    lv_mem_monitor(&pool);
    if (!pool.total_size) return;   /* no LVGL pool to ask: the system heap's own failures are not ours */
    uint32_t largest, peak, need;
    for (uint16_t index = 0; index < s_tree.n_look; index++) {
        tlook_t *look = s_tree.look[index];
        if (!look->unlayered) continue;
        look->unlayered = false;
        peak = tlook_layer_peak(&largest);
        look->unlayered = !look_layer_fits(&pool, largest, peak, LOOK_LAYER_HYST);
        if (!look->unlayered) tlook_layer_repaint(look);
    }
    for (peak = tlook_layer_peak(&largest); !look_layer_fits(&pool, largest, peak, 0); peak = tlook_layer_peak(&largest)) {
        tlook_t *dropped = tlook_layer_largest(&need);
        dropped->unlayered = true;
        look_layer_said(need, pool.free_biggest_size);
        tlook_layer_repaint(dropped);
    }
}

/* lumilang_look.inc's write of a turn or a scale on an image record: a
 * look that moves it frees it of its fit and places it as the fit drew it; one
 * that settles gives the fit back, which draws a fitted picture unturned at its fit (picture_fit()) and leaves one
 * that only lies in its box (`fit: none`) its own turn and scale. What it covered and what it covers now repaint. */
/* @cost O(tracks + areas x areas) per write; as tlook_scale_drawn and tree_invalidate */
static void tlook_turn_put(tlook_t *l, const tree_node_t *r, const look_track_t *t, look_value_t v, bool settled)
{
    tlook_turn_t *turn = (tlook_turn_t *) ((char *) l + l->at_own) - 1;
    bool fitted = picture_align_fits(tree_fit(r));
    tree_invalidate(r, 0);
    if (turn->freed == settled) {
        turn->freed = !settled;
        if (!settled) turn->scale = tlook_scale_drawn(l);
        else if (fitted) *turn = (tlook_turn_t) { .scale = LV_SCALE_NONE };
    }
    if (t->lp == LP_ROTATE) {
        int32_t angle = settled && fitted ? 0 : v.num % 3600;
        turn->rotation = (int16_t) (angle < 0 ? angle + 3600 : angle);
        if (turn->freed) turn->scale = tlook_scale_drawn(l);
    } else if (turn->freed || !fitted) {
        turn->scale = turn->freed || v.num ? v.num : 1;
    }
    tree_invalidate(r, 0);
}

/* lumilang_look.inc's write of a look, on a record: its field, and a repaint; `settled`: the look gone, its own given back. */
/* @cost O(nodes x tracks + areas x areas) per write; as tlook_field_set, tlook_turn_put and tree_invalidate */
static void tlook_own_put(tlook_t *look, look_track_t *t, look_value_t v, bool settled)
{
    tree_node_t *r = &s_tree.n[look->rec];
    if (look->turns && (t->lp == LP_ROTATE || t->lp == LP_SCALE)) {
        tlook_turn_put(look, r, t, v, settled);
        return;
    }
    if (t->lp == LP_ROTATE && TK_SHAPE_KIND(r->kind)) {   /* shapes: the turn added to the shape's own, through its points */
        line_draw_t *shape = tree_line_of(look->rec);
        if (shape) look_turn_shape(shape, v);
        return;
    }
#if LUMILANG_TEST_COUNTERS
    if (getenv("TREE_TRACE")) fprintf(stderr, "@@TLOOK rec %u own lp %u owner %d flags %u num %d\n", look->rec, t->lp, t->owner, (unsigned) (t->flags & ~LT_DIRTY), (int) v.num);
#endif
    tlook_field_set(r, t->lp, v);
    tree_invalidate(r, 0);
}

/* The write look_frame asked of a track marked LT_DIRTY: the record is given the look (or, settled, its own back), then the track says so; one copy, so the flush stays a flag test. */
/* @cost O(nodes x tracks + areas x areas) per write; as tlook_own_put */
static __attribute__((noinline)) void tlook_own_write(tlook_t *look, const look_node_t *node, look_track_t *track)   // namecheck: ok tlook_ is this file's prefix
{
    bool settled = look_settled(track);
    tlook_own_put(look, track, settled ? track->base : node->shown, settled);
    look_written(node, track);
}

/* Track by track, as the frames come: a write reads the tracks the frames before it left, so none waits for the next. */
/* @cost O(nodes x tracks + areas x areas) per write; as tlook_own_write */
static inline void tlook_own_flush(tlook_t *look, const look_node_t *node, look_track_t *track)   // namecheck: ok tlook_ is this file's prefix
{
    if (track->flags & LT_DIRTY) tlook_own_write(look, node, track);
}

/* A scoped block's repeat instance, ahead of its turn. */
static repeat_scope_t *tlook_rs(const tlook_t *l)
{
    return (repeat_scope_t *) ((char *) l + l->at_own - (l->turns ? sizeof(tlook_turn_t) : 0)) - 1;
}

/* The definition whose entries and sets a block of shared looks reads, holding that block's state: the copy that held
 * them keeps its own in its tlook_share_t, and the entries' scopes move to the block's (copies differ by scope alone). */
/* @cost O(entries) per change of copy; entries <= LOOK_NODE_ENTRIES */
static tlook_t *tlook_share_take(tlook_t *l)
{
    uint16_t self = (uint16_t) (record_get_look(&s_tree.n[l->rec]) - 1);
    tlook_t *definition = l->n_own_sets ? l : s_tree.look[tlook_share(l)->link];
    tlook_share_t *head = tlook_share(definition);
    if (head->link == self) return definition;
    const tlook_t *was = s_tree.look[head->link];
    uint8_t *keep = tlook_share(was)->state, *give = tlook_share(l)->state;
    uint16_t moved = (uint16_t) (l->fs - was->fs);
    look_entry_t *entry = tlook_own_entries(definition);
    for (uint8_t entry_index = 0; entry_index < definition->n_own; entry_index++) {
        uint8_t *state = (uint8_t *) &entry[entry_index] + TLOOK_STATE_AT;
        memcpy(keep + entry_index * TLOOK_STATE_BYTES, state, TLOOK_STATE_BYTES);
        memcpy(state, give + entry_index * TLOOK_STATE_BYTES, TLOOK_STATE_BYTES);
        if (entry[entry_index].en.s) entry[entry_index].en.s = (uint16_t) (entry[entry_index].en.s + moved);
    }
    head->link = self;
    return definition;
}

/* The record's document looks as lumilang_look.inc reads a node. */
/* @cost O(entries) per open of a copy another copy opened last; entries <= LOOK_NODE_ENTRIES, as tlook_share_take */
static look_node_t tlook_open(tlook_t *l)
{
    const tlook_t *definition = l->shares ? tlook_share_take(l) : l;
    return (look_node_t) { .entry = tlook_own_entries(definition), .set = tlook_own_sets(definition), .track = tlook_own_tracks(l),
                           .n = l->n_own, .n_tracks = l->n_own_tracks, .image = s_tree.n[l->rec].kind == TK_IMAGE };
}

/* A native look's property over the record's own: under a document look of the same property it becomes that look's base. */
/* @cost O(nodes x tracks) per put; as tlook_field_set */
static void tlook_put(tree_node_t *r, uint8_t lp, tval_t v)
{
    if (lp != TLP_BG && lp != TLP_TEXT && lp != TLP_BG_OPA) return;   /* DARKEN and GROW are read off the track at draw */
    uint8_t own = lp == TLP_BG ? LP_BG : lp == TLP_TEXT ? LP_TEXT : LP_BG_OPA;
    look_value_t value = { .num = v.num };
    if (TLOOK_COLOUR[lp]) value.color = v.color;
    look_track_t *over = record_get_look(r) ? tlook_own_track(s_tree.look[record_get_look(r) - 1], own) : NULL;
    if (over) over->base = value;
    if (over && (over->flags & LT_DRAWN)) return;
    if (lp == TLP_TEXT && (r->state & TST_OWN_COLOR)) tree_tint_children(r, v.color);   /* a button that states a `color`: its caption keeps it, as the object's label does, and what is under it inherits the button's */
    else tlook_field_set(r, own, value);
}

/* The document's `transition_property`, as apply_transition() reads it: the one property, its time and the state role's curve. */
static void tlook_transition(ctx_t *c, tlook_t *l, lumiv_t node)
{
    lumiv_t prop = P(c, node, LUMIK_TRANSITION_PROPERTY), ms = P(c, node, LUMIK_TRANSITION_DURATION);
    if (!lumiv_ok(prop)) return;
    lv_style_prop_t named;
    int32_t span;
    lumilang_motion_t role = trig_state_motion();
    if (!transition_read(c, prop, ms, role, &named, &span) || role.ms <= 0 || span <= 0) return;
    l->eases = true;
    tlook_nat(l)->ease_ms = (uint16_t) span;
    tlook_nat(l)->ease_curve = (uint8_t) role.curve;
    tlook_nat(l)->ease_lp = named == LV_STYLE_BG_COLOR ? TLP_BG : named == LV_STYLE_TEXT_COLOR ? TLP_TEXT : named == LV_STYLE_BG_OPA ? TLP_BG_OPA : TLP__N;
}

/* The node's native entries into its kind's table and its document's (its classes' `while` entries in class order,
 * its own, and its `on` motions, read by look_collect() as an object's are) into the scratch lists; 1 + the table, 0 none. */
/* @cost O(classes x items x keys + sets) per node; as look_collect; classes <= 8, items <= 16 (the schema's maxItems) */
static uint8_t tlook_scratch(ctx_t *c, tree_node_t *r, lumiv_t node)
{
    if (r->kind == TK_BUTTON && record_get_background_opacity(r) <= LV_OPA_MIN) record_set_background(r, token_by_id(LUMIVV_SURFACE_2));   /* the colour a checked fill fades in from, as the object's */
    if (r->kind == TK_BUTTON) tlook_native();
    if (r->kind == TK_SLIDER) tlook_native_slider();
    resolve_node_classes(c, node);
    bool base_fill = c->base_fill, colored = false;
    c->base_fill = false;   /* as apply_styles() leaves it: whether a class of the node paints its fill */
    for (int class_index = 0; class_index < c->n_cls; class_index++) {
        lumiv_t st = cls_node(c, class_index);
        colored |= lumiv_ok(patched(c, st, LUMIK_BACKGROUND_COLOR));
        c->base_fill |= lumiv_ok(patched(c, st, LUMIK_BACKGROUND_OPACITY)) || colored;
    }
    look_node_t one = { .image = r->kind == TK_IMAGE, .arc = r->kind == TK_ARC };
    s_n_scr_entry = s_n_scr_set = 0;
    look_collect(c, &one, node);
    if (s_n_scr_entry && !colored && tree_card(r)) record_set_background(r, tree_card_look(LV_STYLE_BG_COLOR).color);   /* a card that states no fill colour: its look's, which a look's fill fades in from and out to */
    c->base_fill = base_fill;
    return r->kind == TK_SLIDER ? 2 : r->kind == TK_BUTTON;
}

/* How many native properties a kind's sets name, each marked in `named`. */
/* @cost O(sets) per node; sets <= TLOOK_KIND_SETS */
static uint8_t tlook_names(const tlook_kind_t *kind, bool *named)
{
    uint8_t n_tracks = 0;
    for (uint8_t i = 0; kind && i < kind->n_sets; i++)
        if (!named[kind->set[i].lp]) { named[kind->set[i].lp] = true; n_tracks++; }
    return n_tracks;
}

/* The document properties the scratch sets name into `own_lp`, in order of first appearance as look_block() makes its
 * tracks, and with `opacity` the opacity if none names it (a reveal's, tlook_reveal()); how many. */
/* @cost O(sets) per node; sets = s_n_scr_set, the node's document sets */
static uint8_t tlook_own_names(uint8_t *own_lp, bool opacity)
{
    bool own_named[LP__N] = { false };
    uint8_t n_own_tracks = 0;
    for (uint16_t i = 0; i < s_n_scr_set; i++)
        if (!own_named[s_scr_set[i].lp]) { own_named[s_scr_set[i].lp] = true; own_lp[n_own_tracks++] = s_scr_set[i].lp; }
    if (opacity && !own_named[LP_OPA]) own_lp[n_own_tracks++] = LP_OPA;
    return n_own_tracks;
}

/* Whether `c` reads in a repeat instance, which a record built there keeps in its block (tlook_rs()). */
static bool tlook_scoped(const ctx_t *c)
{
    return c->in_repeat || c->repeat_i || c->repeat_total || c->repeat_binding.d || c->repeat_binding.h || c->repeat_binding.s;
}

/* Whether the scratch entries hold a value condition: only a press's read of one asks for the record's instance (tlook_scope()). */
/* @cost O(entries) per node; entries <= LOOK_NODE_ENTRIES */
static bool tlook_scr_binds(void)
{
    for (uint16_t i = 0; i < s_n_scr_entry; i++)
        if (s_scr_entry[i].cond == LC_BIND) return true;
    return false;
}

/* Where a block's turn, instance and entries may begin: after its tlook_t, and a native block's tlook_nat_t and tracks. */
static size_t tlook_head(uint8_t native, uint8_t n_tracks)
{
    return native ? sizeof(tlook_t) + offsetof(tlook_nat_t, track) + sizeof(tlook_track_t) * n_tracks : sizeof(tlook_t);
}

/* The look index of the definition an earlier copy of `r`'s component node reads, the nearest copy first; -1 none. */
/* @cost O(looks) per record of a component with looks; looks = the blocks built before it */
static int tlook_share_find(const ctx_t *c, const tree_node_t *r)
{
    if (!s_n_scr_entry || !scope_has_definition(c, r->scope)) return -1;
    for (int at = s_tree.n_look; at-- > 0;) {
        const tlook_t *l = s_tree.look[at];
        const tree_node_t *was = &s_tree.n[l->rec];
        if (was->node == r->node && was->scope != r->scope) return l->shares && !l->n_own_sets ? tlook_share(l)->link : at;
    }
    return -1;
}

/* Whether the scratch entries and sets, read in scope `fs`, are byte for byte `definition`'s once a copy's own parts (its
 * state, its scope's place, what moves last left) are taken from the definition, and only a state moves them: each entry
 * a state's or a value's, held, with no `min`. Both are built zeroed (look_entry(), look_set()), so padding compares. */
/* @cost O(sets) per record of a component with looks; sets = s_n_scr_set, the node's document sets */
static bool scratch_sets_same(const look_set_t *set)
{
    for (uint16_t set_index = 0; set_index < s_n_scr_set; set_index++) {
        look_set_t probe = s_scr_set[set_index];
        probe.u0 = set[set_index].u0;
        probe.back_ms = set[set_index].back_ms;
        if (memcmp(&probe, &set[set_index], sizeof probe)) return false;
    }
    return true;
}

/* @cost O(entries + sets) per record of a component with looks; entries <= LOOK_NODE_ENTRIES */
static bool tlook_share_same(const tlook_t *definition, uint16_t fs)
{
    if (definition->n_own != s_n_scr_entry || definition->n_own_sets != s_n_scr_set) return false;
    const look_entry_t *entry = tlook_own_entries(definition);
    uint16_t held = definition->shares ? s_tree.look[tlook_share(definition)->link]->fs : definition->fs;   /* the scope its entries are read in now */
    for (uint16_t entry_index = 0; entry_index < s_n_scr_entry; entry_index++) {
        look_entry_t probe = s_scr_entry[entry_index];
        const look_entry_t *kept = &entry[entry_index];
        if ((probe.cond != LC_STATE && probe.cond != LC_BIND) || probe.repeat || probe.min || !probe.en.s != !kept->en.s
            || probe.alternate != kept->alternate || probe.split != kept->split) return false;
        if (probe.en.s) probe.en.s = (uint16_t) (probe.en.s - fs + held);
        probe.since = kept->since;
        probe.tl = kept->tl;
        memcpy((uint8_t *) &probe + TLOOK_STATE_AT, (const uint8_t *) kept + TLOOK_STATE_AT, TLOOK_STATE_BYTES);
        if (memcmp(&probe, kept, sizeof probe)) return false;
    }
    return scratch_sets_same(tlook_own_sets(definition));
}

/* The definition at look index `at` given room for its tlook_share_t at its first copy; false without memory. */
static bool tlook_share_begin(uint16_t at)
{
    tlook_t *definition = s_tree.look[at];
    if (definition->shares) return true;
    size_t bytes = (size_t) ((char *) tlook_share(definition) - (char *) definition);
    tlook_t *grown = lumilang_realloc(definition, bytes + sizeof(tlook_share_t) + TLOOK_STATE_BYTES * definition->n_own);
    if (!grown) return false;
    grown->shares = true;
    tlook_share(grown)->link = at;
    s_tree.look[at] = grown;
    return true;
}

/* A block's bytes after its tracks: the key, and the scratch entries and sets or, in a copy that shares them, its tlook_share_t. */
static size_t tlook_own_bytes(bool shares)
{
    if (!s_n_scr_entry) return 0;
    return TLOOK_KEY_ROOM + (shares ? sizeof(tlook_share_t) + TLOOK_STATE_BYTES * s_n_scr_entry : sizeof(look_entry_t) * s_n_scr_entry + sizeof(look_set_t) * s_n_scr_set);
}

/* The look index of the definition whose entries and sets the record's block will read, given room to be shared; -1: its own. */
/* @cost O(looks + entries + sets) per record of a component with looks; as tlook_share_find and tlook_share_same */
static int tlook_share_definition(const ctx_t *c, const tree_node_t *r)
{
    int definition = tlook_share_find(c, r);
    return definition >= 0 && tlook_share_same(s_tree.look[definition], c->fs) && tlook_share_begin((uint16_t) definition) ? definition : -1;
}

/* One zeroed block for that many native tracks, an image's turn, its document tracks and the scratch lists copied in, or,
 * for a copy of the definition at look index `definition` (-1 none), its tlook_share_t; NULL, logged and counted, without memory. */
/* @cost O(bytes) per node; bytes = the block's size */
static tlook_t *tlook_block(ctx_t *c, uint8_t native, uint8_t n_tracks, uint8_t n_own_tracks, bool turns, int definition, size_t *size)
{
    bool scoped = tlook_scoped(c) && tlook_scr_binds();
    size_t shared = __alignof__(look_entry_t), turn = (turns ? sizeof(tlook_turn_t) : 0) + (scoped ? sizeof(repeat_scope_t) : 0);
    size_t at_own = (tlook_head(native, n_tracks) + turn + shared - 1) & ~(shared - 1);
    size_t bytes = at_own + sizeof(look_track_t) * n_own_tracks + tlook_own_bytes(definition >= 0);
    if (s_tree.n_look == s_tree.cap_look) {
        uint16_t cap = s_tree.cap_look ? (uint16_t) (s_tree.cap_look * 2u) : 4u;
        tlook_t **more = lumilang_realloc(s_tree.look, sizeof *more * cap);
        if (more) { s_tree.look = more; s_tree.cap_look = cap; }
    }
    tlook_t *l = s_tree.n_look < s_tree.cap_look ? lumilang_malloc(bytes) : NULL;
    if (!l) {
        LUMILOG(W, 199, "tree POC: no memory for a record's looks (%u bytes); it is drawn without them", (unsigned) bytes);
        c->rep->ignored_props++;
        return NULL;
    }
    memset(l, 0, bytes);
    l->at_own = (uint16_t) at_own;
    l->n_own = (uint8_t) s_n_scr_entry;
    l->n_own_tracks = n_own_tracks;
    l->turns = turns;
    l->scoped = scoped;
    l->fs = c->fs;
    if (scoped) *tlook_rs(l) = (repeat_scope_t) { c->in_repeat, c->repeat_i, c->repeat_total, c->repeat_binding };
    if (turns) *((tlook_turn_t *) ((char *) l + at_own) - 1) = (tlook_turn_t) { .scale = LV_SCALE_NONE };
    *size = bytes;
    if (definition >= 0) {
        l->shares = true;
        tlook_share(l)->link = (uint16_t) definition;
        return l;
    }
    l->n_own_sets = (uint16_t) s_n_scr_set;
    if (s_n_scr_entry) memcpy(tlook_own_entries(l), s_scr_entry, sizeof(look_entry_t) * s_n_scr_entry);
    if (s_n_scr_set) memcpy(tlook_own_sets(l), s_scr_set, sizeof(look_set_t) * s_n_scr_set);
    return l;
}

/* A native track for each property in `named`, at the record's own paint. */
/* @cost O(tracks) per node; tracks <= TLP__N */
static void tlook_native_tracks(tlook_t *l, const tree_node_t *r, const bool *named)
{
    for (uint8_t lp = 0; lp < TLP__N; lp++) {
        if (!named[lp]) continue;
        tlook_track_t *t = &tlook_nat(l)->track[l->n_tracks++];
        t->lp = lp;
        t->owner = -1;
        t->base = t->drawn = t->to = lp == TLP_BG ? tlook_val(record_get_background(r), 0) : lp == TLP_TEXT ? tlook_val(record_get_color(r), 0) : tlook_val(lv_color_black(), lp == TLP_BG_OPA ? record_get_background_opacity(r) : 0);
    }
}

/* A document track for each property in `own_lp`, at the record's own paint; one a record cannot draw is logged and counted. */
/* @cost O(tracks) per node; tracks <= LP__N; bounded: tlook_field() looks up an arc's block only, one search of the hosts */
static void tlook_own_tracks_make(ctx_t *c, tlook_t *l, tree_node_t *r, const uint8_t *own_lp, uint8_t n_own_tracks)
{
    look_track_t *track = tlook_own_tracks(l);
    for (uint8_t i = 0; i < n_own_tracks; i++) {
        track[i] = (look_track_t) { .owner = -1, .lp = own_lp[i], .base = tlook_field(r, own_lp[i]) };
        if (own_lp[i] == LP_OPA) {
            track[i].base.num = l->opa;
            s_tree.fades |= TREE_FADES;
        }
        if (own_lp[i] < LP_ROTATE || l->turns || (own_lp[i] == LP_ROTATE && TK_SHAPE_KIND(r->kind))) continue;   /* an image turns and scales by its own transform (tlook_turn_put), a shape turns through its points */
        if (own_lp[i] == LP_SCALE) {
            s_tree.fades |= TREE_FADES | TREE_SCALES;   /* another record's scale draws through a layer (tree_draw_layered()) */
            s_layer_dirty = true;   /* a rebuild's carried scale moves no track: the guard reads the new records */
            continue;
        }
        LUMILOG(W, 198, "tree POC: a look's %s is not drawn from records", "rotate");
        c->rep->ignored_props++;
    }
}

/* The record a press on `r` goes to: itself or its nearest ancestor that takes one; NULL none. */
/* @cost O(depth) per call; depth <= LUMILANG_MAX_DEPTH */
static tree_node_t *tlook_control(tree_node_t *r)
{
    for (; r; r = r->parent == TREE_NONE ? NULL : &s_tree.n[r->parent])
        if (tree_answers(r)) return r;
    return NULL;
}

/* The states a record's looks read: its own and those of the record its press goes to, and `pressed` while that record holds the press. */
#define TREE_LOOK_STATES (TST_DISABLED | TST_CHECKED | TST_FOCUSED | TST_EDITED | TST_DRAGGING)
/* @cost O(depth) per call; depth <= LUMILANG_MAX_DEPTH, as tlook_control */
/* @lv-obj-del PI2 look_state_on: lv_obj_has_state*2 -> tlook_look_states */
static uint8_t tlook_look_states(tree_node_t *record)   // namecheck: ok tlook_ is this file's prefix
{
    const tree_node_t *control = tlook_control(record);
    uint8_t own = (uint8_t) (record->state | (control ? control->state : 0));
    return (uint8_t) ((own & TREE_LOOK_STATES) | (control && (int) (control - s_tree.n) == s_tree.press ? TST_PRESSED : 0));
}

/* A `while` entry's value string, read where its record's entries were collected (its scope and repeat instance): a press has no pass's ctx_t. */
/* @cost O(program) per read; as look_holds */
static bool tlook_state_holds(const tlook_t *look, const look_node_t *node, const look_entry_t *entry)   // namecheck: ok tlook_ is this file's prefix
{
    ctx_t at = doc_ctx(entry->en.d, look->fs);
    repeat_scope_t instance = look->scoped ? *tlook_rs(look) : (repeat_scope_t) { 0 };
    repeat_scope_swap(&at, &instance);
    return look_holds(node, &at, entry);
}

/* A tap or a hold one-shot of the scratch entries is heard where the record's press goes, as look_listen() hears an
 * object's on its control; with no such record it takes the press itself. */
/* @cost O(entries + depth) per node; entries <= LOOK_NODE_ENTRIES, as tlook_control */
static void tlook_listen(tree_node_t *r)
{
    uint8_t takes = 0;
    for (uint16_t entry_index = 0; entry_index < s_n_scr_entry; entry_index++)
        takes |= s_scr_entry[entry_index].cond == LC_TAP ? TF_TAP : s_scr_entry[entry_index].cond == LC_HOLD ? TF_HOLD : 0;
    tree_node_t *control = tlook_control(r);
    if (takes) (control ? control : r)->flags |= takes;
}

/* The swap's text is the record's now; a label whose size moved lays the tree out again. */
/* @cost O(nodes x areas x areas + bytes) per landing; as tree_relayout and tree_text_size */
static void tlook_swap_land(tswap_t *swap)
{
    tree_node_t *r = &s_tree.n[swap->rec];
    if (swap->pic) {   /* values: a picture lands in the box its first one fixed */
        tree_caption_free(r);   /* a placeholder that came during the fade */
        record_set_picture(r, swap->pic);
        swap->pic = NULL;
        tree_invalidate(r, 0);
    }
    if (!swap->text) return;
    lv_point_t was = tree_text_size(r);
    free(record_get_text(r));
    record_set_text(r, swap->text);
    swap->text = NULL;
    lv_point_t size = tree_text_size(r);
    if (was.x != size.x || was.y != size.y) s_tree_looks.relayout();
    tree_invalidate(&s_tree.n[swap->rec], 0);
}

static void tlook_swap_end(tswap_t *swap)
{
    free(swap->text);
    *swap = (tswap_t) { 0 };
    s_tree.n_swap--;
}

/* A swap's frame at `now` by swap_fade_at(), the object path's: out to nothing by the midpoint, the text lands, back in; whether it still fades. */
/* @cost O(nodes x areas x areas + bytes) per frame; as tlook_swap_land */
static bool tlook_swap_frame(tswap_t *swap, uint32_t now)
{
    int32_t share = TRIG_SPAN;
    uint32_t elapsed = now - swap->t0;
    bool done = swap_fade_at(swap->ms, swap->curve, elapsed, &share) == TP_DONE, landed = done || elapsed >= swap->ms / 2u;
    if (landed && !swap->swapped) tlook_swap_land(swap);
    swap->swapped |= landed;
    lv_opa_t opa = done ? LV_OPA_COVER : (lv_opa_t) (LV_OPA_COVER * share / TRIG_SPAN);
    if (opa != swap->opa) {
        swap->opa = opa;
        tree_invalidate(&s_tree.n[swap->rec], 0);
    }
    if (done) tlook_swap_end(swap);
    return !done;
}

/* The move of track `t`; only a track that moves or waits has one. */
static tlook_move_t *tlook_move_of(const tlook_t *l, const tlook_track_t *t) { return &tlook_nat(l)->move[t - tlook_nat(l)->track]; }

/* What `t` shows at `now`: its move, or its drawn look. */
static tval_t tlook_shows(const tlook_t *l, const tlook_track_t *t, uint32_t now)
{
    if (!t->tween || !tlook_nat(l)->move) return t->to;
    const tlook_move_t *move = tlook_move_of(l, t);
    return tlook_mix(t->lp, move->from, t->to, tlook_at(move, now - move->t0));
}

/* A native property's frame at `now`: written and the record repainted only when the glass would show it differently; whether it still moves. */
/* @cost O(nodes x tracks + areas x areas) per property per frame; as tlook_put and tree_invalidate; bounded: the subtree walk runs on a text colour that moved */
static bool tlook_frame(tlook_t *l, tlook_track_t *t, uint32_t now)
{
    tree_node_t *r = &s_tree.n[l->rec];
    tlook_move_t *move = tlook_nat(l)->move ? tlook_move_of(l, t) : NULL;
    if (!move) t->tween = t->queued = false;
    if (t->queued && (int32_t) (now - move->t1) >= 0) {   /* its delay over, a queued move starts from what the last frame drew */
        move->from = t->drawn;
        t->to = move->next;
        move->t0 = move->t1;
        move->ms = move->next_ms;
        move->curve = LUMILANG_CURVE_LINEAR;   /* a delayed move is the rest style's */
        t->queued = false;
        t->tween = true;
    }
    tval_t shows = tlook_shows(l, t, now);
    bool moving = t->tween && now - move->t0 < move->ms;
    if (!moving && t->tween) { t->tween = false; shows = t->to; }
    if (!tlook_same(t->lp, shows, t->drawn)) {
#if LUMILANG_TEST_COUNTERS
        if (getenv("TREE_TRACE")) fprintf(stderr, "@@TLOOK rec %u lp %u owner %d tween %d queued %d num %d->%d now %d\n", l->rec, t->lp, t->owner, t->tween,
                                          t->queued, (int) t->drawn.num, (int) t->to.num, (int) shows.num);
#endif
        int32_t shrank = t->lp == TLP_GROW && t->drawn.num > shows.num ? t->drawn.num - shows.num : 0;   /* where it was drawn grown */
        t->drawn = shows;
        tlook_put(r, t->lp, shows);
        tree_invalidate(r, shrank);
    }
    return moving || t->queued;
}

/* @cost O(tracks x (nodes x tracks + areas x areas)) per block per pass; tracks <= TLP__N, as tlook_frame */
static bool tlook_native_frames(tlook_t *l, uint32_t now)
{
    bool moving = false;
    for (uint8_t t = 0; t < l->n_tracks; t++) moving |= tlook_frame(l, &tlook_nat(l)->track[t], now);
    l->native_moving = moving;
    if (!moving) {   /* at rest again: the moves' room goes back */
        free(tlook_nat(l)->move);
        tlook_nat(l)->move = NULL;
    }
    return moving;
}

/* The heartbeat's looks, and a frame's: every moving block's document looks - its
 * timelines, an entry kept on through `min` let go, each property's frame. */
/* @cost O(looks x entries x tracks x node_sets + looks x looks x depth x (tracks + depth)) per frame; as look_tick, look_release, look_track_settle, look_frame, tlook_own_write and tlook_layer_guard; bounded: entries <= LOOK_NODE_ENTRIES */
/* @lv-obj-del PI1 look_any,look_away,look_changed,look_draw,look_eval_keyed: lv_obj_add_event_cb lv_obj_calculate_style_text_align -> tlook_tick */
/* @lv-obj-del PI1 look_filter,look_first_frame,look_first_frames,look_identity: lv_obj_get_child_count lv_obj_get_content_coords -> tlook_tick */
/* @lv-obj-del PI1 look_image_fit,look_image_free,look_image_place: lv_obj_get_display lv_obj_get_ext_draw_size lv_obj_get_height*2 -> tlook_tick */
/* @lv-obj-del PI1 look_image_resized,look_image_scale,look_layer_bytes: lv_obj_get_local_style_prop lv_obj_get_parent*2 lv_obj_get_screen -> tlook_tick */
/* @lv-obj-del PI1 look_layer_chain,look_layer_drop,look_layer_guard,look_layer_live: lv_obj_get_state lv_obj_get_style_bg_image_src -> tlook_tick */
/* @lv-obj-del PI1 look_layer_lp,look_layer_peak,look_layer_reput,look_layer_size: lv_obj_get_style_prop*4 lv_obj_get_style_text_font -> tlook_tick */
/* @lv-obj-del PI1 look_layer_value,look_local,look_move,look_node_of,look_own_paint: lv_obj_get_style_text_outline_stroke_width -> tlook_tick */
/* @lv-obj-del PI1 look_paints,look_pivot_centre,look_prop,look_put_object: lv_obj_get_width*2 lv_obj_invalidate_area lv_obj_is_visible -> tlook_tick */
/* @lv-obj-del PI1 look_read_base,look_rest_prop,look_restate,look_rewrite: lv_obj_refresh_ext_draw_size lv_obj_remove_local_style_prop*3 -> tlook_tick */
/* @lv-obj-del PI1 look_scale_of,look_settle_object,look_style,look_text_area: lv_obj_set_local_style_prop*3 lv_obj_set_style_transform_pivot_x -> tlook_tick */
/* @lv-obj-del PI1 look_text_only,look_unstyle,look_waits: lv_obj_set_style_transform_pivot_y lv_obj_update_layout -> tlook_tick */
/* @lv-obj-del PI1 slot_mem,trig_apply,trig_dip,trig_dip_of,trig_disp_gone_cb: lv_obj_get_style_prop lv_obj_set_local_style_prop*2 -> tlook_tick */
static bool tlook_tick(uint32_t now)
{
    bool running = false, native = false;
#if LUMILANG_TEST_COUNTERS
    uint32_t visits_before = s_look_visits;
#endif
    for (uint16_t i = 0; i < s_tree.n_look; i++) {
        tlook_t *l = s_tree.look[i];
        if (l->native_moving && !s_tl_native) {
            native |= tlook_native_frames(l, now);
            LUMILANG_COUNT(s_look_visits += !l->moving);   /* a look that moves counts once, below */
        }
        if (!l->moving) continue;
        LUMILANG_COUNT(s_look_visits++);
        bool moving = false, ended = false;
        look_node_t n = tlook_open(l);
        for (uint8_t k = 0; k < n.n; k++) ended |= look_tick(&n, &n.entry[k], now) | look_release(&n, &n.entry[k], now, &moving);
        for (uint8_t t = 0; t < n.n_tracks; t++) {
            moving |= ended ? look_track_settle(&n, &n.track[t], false, now) : look_frame(&n, &n.track[t], now);
            tlook_own_flush(l, &n, &n.track[t]);
        }
        l->moving = moving;
        running |= moving;
    }
    for (uint8_t i = 0; s_tree.n_swap && i < TREE_LOOK_SWAPS; i++)
        if (s_tree.swap[i].on) running |= tlook_swap_frame(&s_tree.swap[i], now);
    s_tree.tl_running = running;
#if LUMILANG_TEST_COUNTERS
    s_look_frames += s_look_visits != visits_before;   /* a frame that ran a look, as look_draw() counts one */
#endif
    tlook_layer_guard();   /* after the frame's looks are written, before a band allocates their layers */
    return running || native;
}

#if LUMILANG_TEST_COUNTERS
/* Test-only: a block's bytes, as tlook_block() and tlook_share_take() size it. */
static size_t tlook_bytes(const tlook_t *l)
{
    const char *end = l->shares ? (const char *) tlook_share(l)->state + TLOOK_STATE_BYTES * l->n_own
                    : l->n_own ? (const char *) (tlook_own_sets(l) + l->n_own_sets) : (const char *) tlook_key(l);
    return (size_t) (end - (const char *) l);
}

/* Test-only: one live tree's look blocks into the counts; their bytes with native moves in flight. */
/* @cost O(looks) per call; test-only */
static size_t tlook_tree_debug(tree_t *tree, int *nodes, int *moving)
{
    size_t bytes = 0;
    tree_t *was = tree_enter(tree);
    for (uint16_t look_index = 0; look_index < s_tree.n_look; look_index++) {
        const tlook_t *look = s_tree.look[look_index];
        *moving += look->moving || look->native_moving;
        bytes += tlook_bytes(look);
        if (look->native && tlook_nat(look)->move) bytes += sizeof(tlook_move_t) * look->n_tracks;
    }
    *nodes += s_tree.n_look;
    tree_leave(was);
    return bytes;
}

/* Test-only (lumilang_looks_debug): every live tree's look blocks, those moving, and their bytes. */
/* @cost O(trees x looks) per call; test-only, as tlook_tree_debug */
static size_t tlook_debug(int *nodes, int *moving)
{
    size_t bytes = 0;
    *nodes = *moving = 0;
    for (tree_t *tree = s_tree_list, *next; tree; tree = next) {
        next = tree->next;   /* tree_leave() may free the tree */
        if (tree_live(tree)) bytes += tlook_tree_debug(tree, nodes, moving);
    }
    return bytes;
}
#endif

/* One tree's frame: its looks sampled; what they repaint is on the glass's list already. */
/* @cost O(looks x entries x tracks x node_sets + areas x areas) per frame LVGL draws; as tlook_tick */
static void tlook_frame_one(lv_display_t *display)
{
    if (s_tree.refr_owned && s_tree_looks.refr_whole_screen(display)) return;   /* the owned refresh samples them at its own start */
    tlook_tick(lv_tick_get());
}

/* @cost O(trees x (looks x entries x tracks x node_sets + areas x areas)) per frame LVGL draws; as tlook_frame_one for each tree */
static void tlook_frame_cb(lv_event_t *e)
{
    lv_display_t *display = lv_event_get_target(e);
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_DELETE) { s_tl_display = NULL; return; }
    for (tree_t *tree = s_tree_list, *next; tree; tree = next) {   /* every tree's looks, each entered */
        next = tree->next;
        if (!tree_live(tree)) continue;
        tree_t *was = tree_enter(tree);
        tlook_frame_one(display);
        tree_leave(was);
    }
}

/* The frames of the display the looks are on call tlook_frame_cb(), from the first look that moves. */
static void tlook_frames(void)
{
    lv_display_t *display = surface_display();
    if (!display || display == s_tl_display) return;
    lv_display_add_event_cb(display, tlook_frame_cb, LV_EVENT_REFR_START, NULL);
    lv_display_add_event_cb(display, tlook_frame_cb, LV_EVENT_DELETE, NULL);
    s_tl_display = display;
}

/* Whether a look turns or scales the image record `r`: one of its document tracks is a turn or a scale. */
/* @cost O(tracks) per node; tracks <= LP__N */
static bool tlook_turns(const tree_node_t *r, const uint8_t *own_lp, uint8_t n_own_tracks)
{
    bool turns = false;
    for (uint8_t i = 0; r->kind == TK_IMAGE && i < n_own_tracks; i++) turns |= own_lp[i] == LP_ROTATE || own_lp[i] == LP_SCALE;
    return turns;
}

/* A block's document looks as lumilang_look.inc's carry keeps a node: entries, sets, tracks, key and signature. */
/* @cost O(node_sets + entries) per call; as look_sig and tlook_share_take */
static look_node_t tlook_carried(tlook_t *l)
{
    const tlook_t *definition = l->shares ? tlook_share_take(l) : l;
    look_node_t n = { .entry = tlook_own_entries(definition), .set = tlook_own_sets(definition), .track = tlook_own_tracks(l), .n = l->n_own,
                      .n_tracks = l->n_own_tracks, .key = *tlook_key(l) };
    n.sig = look_sig(&n);
    return n;
}

/* `tree`'s document looks kept by key for the build that replaces it to take back (tlook_restore); a records build's
 * end drops what it left. */
/* @cost O(looks x (node_sets + tracks)) per call; as tlook_carried and look_carry_add */
static void tlook_carry_tree(tree_t *tree)
{
    tree_t *was = tree_enter(tree);
    for (uint16_t i = 0; i < s_tree.n_look; i++) {
        if (!s_tree.look[i]->n_own || !*tlook_key(s_tree.look[i])) continue;
        look_node_t n = tlook_carried(s_tree.look[i]);
        look_carry_add(&n);
    }
    tree_leave(was);
}

/* Before a build of the document the glass shows: every live tree's looks kept, as look_begin() keeps an object screen's. */
/* @cost O(trees x looks x (node_sets + tracks)) per build; as tlook_carry_tree */
static void tlook_carry_take(void)
{
    for (tree_t *tree = s_tree_list; tree; tree = tree->next)
        if (!tree->dead) tlook_carry_tree(tree);
}

/* `tree`'s root deleted, as a rebuild's swap does before the build: its looks kept, as look_delete_cb() keeps a widget's,
 * unless its screen went with no build after it or a tree built in its place is up already. */
/* @cost O(trees + looks x (node_sets + tracks)) per call; as tlook_carry_tree */
static void tlook_carry_going(tree_t *tree)
{
    if (s_look_gone || tree->dead) return;
    for (const tree_t *other = s_tree_list; other; other = other->next)
        if (other != tree && !other->dead && !tree_contained(other)) return;
    tlook_carry_tree(tree);
}

/* A block's document looks as the glass showed them before a rebuild, carried by the node instance's key
 * (look_restore(), keyed as look_node() keys a widget), the bases this build read kept: they move on, not snapped. */
/* @cost O(carry + node_sets + tracks) per node; as look_restore and tlook_carried */
static void tlook_restore(tlook_t *l, const ctx_t *c, lumiv_t node)
{
    if (!l->n_own) return;
    uint32_t key = c->record || c->keyed ? node_key(c, node, 0) | 1u : 0;
    *tlook_key(l) = key;
    if (!s_n_carry || !key) return;
    look_node_t n = tlook_carried(l);
    look_value_t base[LP__N];
    for (uint8_t i = 0; i < n.n_tracks; i++) base[i] = n.track[i].base;
    if (!look_restore(&n)) return;
    l->carried = true;
    for (uint8_t i = 0; i < n.n_tracks; i++) n.track[i].base = base[i];
}

/* The reveal record `node` asks for (UI-35): its `motion`'s, timed for the class (no time where it does not animate);
 * none in a document whose walk marked no reveal (TREE_REVEALS). */
/* @cost O(len) per node; as motion_reveals, on a document with a reveal only */
static lumilang_motion_t tlook_reveal_of(lumiv_t node)
{
    if (!(s_tree.marks & TREE_REVEALS) || !motion_reveals(lumiv_get(node, LUMIK_MOTION))) return (lumilang_motion_t) { 0 };
    return lumilang_motion_for(LUMILANG_MOTION_REVEAL, lumilang_theme_cfg()->display, 0);
}

/* Whether a record needs no look block: no native looks, no document ones, its stated opacity whole and no reveal. */
static bool tlook_unneeded(uint8_t native, lv_opa_t opa, lumilang_motion_t reveal)
{
    return !native && !s_n_scr_entry && opa >= LV_OPA_MAX && !reveal.ms;
}

/* The heartbeat samples from now on. */
/* @cost O(looks) per call; as tree_timer_run */
static void tlook_run(void)
{
    tlook_frames();
    s_tree_looks.timer_run();
    if (!s_tree.tl_running && s_tree.timer) lv_timer_ready(s_tree.timer);   /* from rest a move's first pass is the next timer round, as the object path's paused timer resumes */
    s_tree.tl_running = true;
}

/* @cost O(looks) per move; as tree_timer_run */
static void tlook_move(tlook_t *l)
{
    l->moving = true;
    tlook_run();
}

/* @req UI-35 `reveal`: the record's first appearance, its opacity track moving in from nothing to its own opacity, the
 * i-th of its parent's children (those linked before it) starting the theme's stagger later; snapped where the class
 * does not animate (no block). */
/* @cost O(siblings) per revealed record; as tlook_move */
static void tlook_reveal(tlook_t *l, const tree_node_t *r, lumilang_motion_t m)
{
    uint32_t index = 0;
    if (r->parent != TREE_NONE)
        for (uint16_t at = s_tree.n[r->parent].first; at != TREE_NONE; at = s_tree.n[at].next) index++;
    look_track_t *t = tlook_own_track(l, LP_OPA);
    t->tw_from.num = LV_OPA_TRANSP;
    t->drawn = t->tw_from;   /* nothing drawn before its first frame */
    t->tw_t0 = lv_tick_get() + lumilang_motion_reveal_delay_ms(lumilang_theme_cfg()->display, index);
    t->tw_ms = m.ms;
    t->tw_curve = (uint8_t) m.curve;
    t->flags |= LT_TWEEN | LT_DRAWN;
    tlook_move(l);
}

/* The record's native looks, then its document's, into one block; a record that states an `opacity` or reveals gets one too. */
/* @cost O(classes x items x keys + sets + carry) per node; as tlook_scratch, tlook_turns and tlook_restore */
static void tlook_collect(ctx_t *c, tree_node_t *r, lumiv_t node)
{
    lv_opa_t opa = tlook_stated_opacity(c, node);
    uint8_t native = tlook_scratch(c, r, node);
    lumilang_motion_t reveal = tlook_reveal_of(node);
    if (tlook_unneeded(native, opa, reveal)) return;
    bool named[TLP__N] = { false };
    uint8_t own_lp[LP__N], n_tracks = tlook_names(native ? &s_tl_kind[native - 1] : NULL, named), n_own_tracks = tlook_own_names(own_lp, reveal.ms != 0);
    size_t bytes = 0;
    tlook_t *l = tlook_block(c, native, n_tracks, n_own_tracks, tlook_turns(r, own_lp, n_own_tracks), tlook_share_definition(c, r), &bytes);
    if (!l) return;
    l->rec = (uint16_t) (r - s_tree.n);
    s_tree.look[s_tree.n_look++] = l;   /* ahead of tlook_restore(): a copy's tlook_share_take() finds itself by r->look */
    if (!s_tree_showing) s_tree.page = 0;   /* as tree_block_add */
    record_set_look(r, s_tree.n_look);
    l->native = native;
    l->fresh = true;
    l->opa = opa;
    s_tree.fades |= opa < LV_OPA_MAX;
    tlook_native_tracks(l, r, named);
    tlook_own_tracks_make(c, l, r, own_lp, n_own_tracks);
    tlook_restore(l, c, node);
    tlook_listen(r);
    if (l->n_tracks) tlook_transition(c, l, node);
    if (reveal.ms) tlook_reveal(l, r, reveal);
    tlook_frames();   /* a snap owed to a forced frame is handed to it too */
    for (uint16_t entry_index = 0; entry_index < s_n_scr_entry; entry_index++)
        if (s_scr_entry[entry_index].cond == LC_BIND || s_scr_entry[entry_index].cond == LC_CHANGE) r->flags |= TF_DYN;
#if LUMILANG_TEST_COUNTERS
    if (getenv("TREE_TRACE")) fprintf(stderr, "@@TLOOKBYTES rec %u kind %u bytes %u native %u/%u/%u own %u/%u/%u moving +%u\n", l->rec, r->kind, (unsigned) bytes,
                                      native ? TLOOK_KIND_ENTRIES : 0, native ? s_tl_kind[native - 1].n_sets : 0, l->n_tracks, l->n_own, (unsigned) s_n_scr_set,
                                      l->n_own_tracks, (unsigned) (sizeof(tlook_move_t) * l->n_tracks));
#endif
}

/* The record whose `pressed` a native look reads: itself when it takes a press, else its nearest ancestor that does. */
/* @cost O(depth) per call; depth <= LUMILANG_MAX_DEPTH */
static bool tlook_pressed(const tree_node_t *r)
{
    for (; r; r = r->parent == TREE_NONE ? NULL : &s_tree.n[r->parent])
        if (tree_answers(r) || (r->kind == TK_BUTTON && record_scrolls(r))) return (int) (r - s_tree.n) == s_tree.press;
    return false;
}

/* The topmost native entry at or below `below` that holds and names `lp`; -1 the record's own. */
/* @cost O(entries x sets) per call; entries <= TLOOK_KIND_ENTRIES, sets <= TLOOK_KIND_SETS */
static int tlook_owner(const tlook_t *l, uint8_t lp, int below, const tlook_set_t **set)
{
    const tlook_kind_t *kind = tlook_kind(l);
    for (int i = below - 1; kind && i >= 0; i--) {
        const tlook_entry_t *en = &kind->entry[i];
        if (!(tlook_nat(l)->holds & (1u << i))) continue;
        for (uint8_t k = 0; k < en->n_sets; k++)
            if (kind->set[en->first_set + k].lp == lp) { *set = &kind->set[en->first_set + k]; return i; }
    }
    *set = NULL;
    return -1;
}

/* Room for the record's native moves, kept until the last of them ends; false, logged, without memory: the look snaps. */
static bool tlook_move_room(tlook_t *l)
{
    tlook_nat_t *nat = tlook_nat(l);
    if (nat->move) return true;
    size_t bytes = sizeof(tlook_move_t) * l->n_tracks;
    nat->move = lumilang_malloc(bytes);
    if (!nat->move) {
        LUMILOG(W, 201, "tree POC: no memory for a native look's move (%u bytes); it is shown at once", (unsigned) bytes);
        return false;
    }
    memset(nat->move, 0, bytes);
    return true;
}

/* Whether a native entry for `state` holds. */
/* @cost O(entries) per call; entries <= TLOOK_KIND_ENTRIES */
static bool tlook_holds(const tlook_t *l, uint8_t state)
{
    const tlook_kind_t *kind = tlook_kind(l);
    for (uint8_t k = 0; kind && k < TLOOK_KIND_ENTRIES; k++)
        if (kind->entry[k].state == state && (tlook_nat(l)->holds & (1u << k))) return true;
    return false;
}

/* A pass of LVGL's animation timer, the clock a style transition is sampled on (and lumilang_refresh_now()'s, ahead of a
 * forced frame): every native move's frame; with the last of them over, the animation ends on this pass. */
/* @cost O(trees x looks x tracks x (nodes x tracks + areas x areas)) per pass; looks = records with a look block, as tlook_native_frames over the trees alive */
static void tlook_native_pass(lv_anim_t *a, int32_t value)
{
    (void) value;
    bool any = false;
    uint32_t now = lv_tick_get();
    for (tree_t *tree = s_tree_list, *next; tree; tree = next) {   /* every tree's, each entered */
        next = tree->next;
        if (!tree_live(tree)) continue;
        tree_t *was = tree_enter(tree);
        for (uint16_t i = 0; i < s_tree.n_look; i++)
            if (s_tree.look[i]->native_moving) any |= tlook_native_frames(s_tree.look[i], now);
        tree_leave(was);
    }
    if (any) return;
    a->repeat_cnt = 1;
    a->act_time = a->duration;
}

static void tlook_native_done(lv_anim_t *a)
{
    (void) a;
    s_tl_native = false;
}

/* A native move starts: sampled by one animation of LVGL's while any runs; with no memory for it, by the heartbeat. */
/* @cost O(looks) per call; as tree_timer_run */
static void tlook_native_move(tlook_t *l)
{
    l->native_moving = true;
    tlook_frames();
    if (s_tl_native) return;
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, &s_tl_native);
    lv_anim_set_custom_exec_cb(&a, tlook_native_pass);
    lv_anim_set_deleted_cb(&a, tlook_native_done);
    lv_anim_set_values(&a, 0, 1000);   /* a value new on every pass, so each one is run */
    lv_anim_set_duration(&a, 1000);
    lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
    lv_anim_set_early_apply(&a, false);
    s_tl_native = lv_anim_start(&a) != NULL;
    if (!s_tl_native) s_tree_looks.timer_run();
}

/* Entry `owner` has `t` now, as LVGL makes a style transition: none where the two looks are equal, a snap where the
 * property has no transition or the block is not on the glass yet; a move from what the last frame drew, at once or -
 * what is in flight running on meanwhile - once its delay is over. */
/* @cost O(entries x sets) per owner change; as tlook_owner */
static void tlook_retime(tlook_t *l, tlook_track_t *t, int owner, uint32_t now)
{
    const tlook_set_t *s = NULL;
    tval_t to = t->base;
    if (owner >= 0 && tlook_owner(l, t->lp, owner + 1, &s) == owner) to = s->to;
    uint16_t ms, delay;
    uint8_t curve;
    tlook_timing(l, t->lp, tlook_holds(l, TST_PRESSED), &ms, &delay, &curve);
    t->owner = (int8_t) owner;
    if (!l->fresh && tlook_same(t->lp, t->queued ? tlook_move_of(l, t)->next : t->to, to)) return;
    if (l->fresh || !ms || trig_state_motion().ms == 0 || !tlook_move_room(l)) {
        t->tween = t->queued = false;   /* a snap: the next frame puts `to` */
        t->to = to;
        return;
    }
    tlook_move_t *move = tlook_move_of(l, t);
    if (delay) {
        move->next = to;
        move->t1 = now + delay;
        move->next_ms = ms;
        t->queued = true;
        tlook_native_move(l);
        return;
    }
    move->from = t->drawn;
    t->to = to;
    move->t0 = now;
    move->ms = ms;
    move->curve = curve;
    t->tween = true;
    t->queued = false;
    tlook_native_move(l);
}

/* After any native entry turned: each property's owner again, a move where it changed. */
/* @cost O(tracks x entries x sets) per condition change; as tlook_owner and tlook_frame */
static void tlook_resolve(tlook_t *l, uint32_t now)
{
    for (uint8_t i = 0; i < l->n_tracks; i++) {
        tlook_track_t *t = &tlook_nat(l)->track[i];
        const tlook_set_t *s;
        int owner = tlook_owner(l, t->lp, TLOOK_KIND_ENTRIES, &s);
        if (owner != t->owner) tlook_retime(l, t, owner, now);
        if (!t->tween && !t->queued) tlook_frame(l, t, now);   /* a snap is put now; a move's first frame is the next pass */
    }
}

/* The native track of the property a document look names, or NULL. */
/* @cost O(tracks) per call; tracks <= TLP__N */
static tlook_track_t *tlook_under(tlook_t *l, uint8_t lp)
{
    uint8_t native = lp == LP_BG ? TLP_BG : lp == LP_TEXT ? TLP_TEXT : lp == LP_BG_OPA ? TLP_BG_OPA : TLP__N;
    if (lp == LP_TEXT && (s_tree.n[l->rec].state & TST_OWN_COLOR)) return NULL;   /* its native text colour is what it hands down (tlook_put), not its own field */
    for (uint8_t i = 0; i < l->n_tracks; i++)
        if (tlook_nat(l)->track[i].lp == native) return &tlook_nat(l)->track[i];
    return NULL;
}

/* Whether a native look shows on the track: an entry has it, or a move runs or waits. */
static bool tlook_native_on(const tlook_track_t *under) { return under && (under->owner >= 0 || under->tween || under->queued); }

/* A patch always writes these fields: a radius, a text colour that is not an image's tint, and a fill with its opacity
 * where the record's classes state a `background-color` (`filled`), as patch_repaint() hands each to look_patched(). */
static bool tlook_patch_writes(const tree_node_t *r, uint8_t lp, bool filled)
{
    return lp == LP_RADIUS || (lp == LP_TEXT && r->kind != TK_IMAGE) || (filled && (lp == LP_BG || lp == LP_BG_OPA));
}

/* The record's new own under a native track: its base, and where no look shows or a move runs back to the record's own, that too. */
static void tlook_native_rebase(const tlook_t *l, tlook_track_t *under, bool under_on, uint8_t lp, look_value_t field)
{
    under->base = lp == LP_BG_OPA ? tlook_val(lv_color_black(), field.num) : tlook_val(field.color, 0);
    if (!under_on) under->drawn = under->to = under->base;
    else if (under->owner < 0) *(under->queued ? &tlook_move_of(l, under)->next : &under->to) = under->base;   /* a move back to the record's own: its new own */
}

/* What a native track drew, as the document property's style value. */
static look_value_t tlook_native_shows(const tlook_track_t *under, uint8_t lp)
{
    look_value_t native = { .num = 0 };
    if (lp == LP_BG_OPA) native.num = under->drawn.num;
    else native.color = under->drawn.color;
    return native;
}

/* One field after a patch; see tlook_rebase(). */
/* @cost O(tracks + nodes x tracks) per field; as tlook_own_track, tlook_under and tlook_field_set */
static void tlook_rebase_field(tree_node_t *r, tlook_t *l, uint8_t lp, bool filled)
{
    look_track_t *over = tlook_own_track(l, lp);
    tlook_track_t *under = tlook_under(l, lp);
    if (!over && !under) return;
    bool over_on = over && (over->flags & LT_DRAWN), under_on = tlook_native_on(under), looked = over_on || under_on;
    look_value_t field = tlook_field(r, lp), native = under_on ? tlook_native_shows(under, lp) : (look_value_t) { .num = 0 };
    look_value_t shows = over_on ? over->drawn : native;
    if (looked && !tlook_patch_writes(r, lp, filled) && look_same(lp, field, shows)) return;
    if (under) tlook_native_rebase(l, under, under_on, lp, field);
    if (over) over->base = under_on ? native : field;
    if (looked) tlook_field_set(r, lp, shows);   /* the look over the patch, as look_patched() keeps it */
}

/* The record's own paint read again (a patch may have written it): where a field no longer shows the look over it, it
 * is the record's new own, the base of the lowest look on that property, and the looks go back over it. A background
 * the classes do not state (`filled` false) is left showing its look; one they state is the new own even where it is
 * the very colour a look shows, so a look on its way out lands on it. */
/* @cost O(tracks x tracks + nodes x tracks) per call; tracks <= LP__N, as tlook_rebase_field; bounded: the subtree walk runs on a text colour under a look */
static void tlook_rebase(tree_node_t *r, bool filled)
{
    tlook_t *l = s_tree.look[record_get_look(r) - 1];
    static const uint8_t FIELD[] = { LP_BG, LP_BG_OPA, LP_TEXT, LP_TINT, LP_RADIUS, LP_BORDER, LP_ARC, LP_TRACK };
    for (uint8_t f = 0; f < sizeof FIELD; f++)
        if (tlook_fielded(r, FIELD[f])) tlook_rebase_field(r, l, FIELD[f], filled);
}

/* An arc record's looks take its strokes as their base once they exist and after a class pick restyled them (not `held`). */
/* @cost O(tracks x tracks + nodes x tracks) per arc build or class pick; as tlook_rebase */
static void arc_look_rebase(tree_node_t *record, bool held)
{
    if (record->kind == TK_ARC && !held && record_get_look(record)) tlook_rebase(record, false);
}

/* A native state turned at `now`. */
/* @cost O(tracks x entries x sets) per turn; as tlook_resolve */
static void tlook_want(tlook_t *l, uint8_t entry, bool on, uint32_t now)
{
    uint8_t bit = (uint8_t) (1u << entry);
    if (on == ((tlook_nat(l)->holds & bit) != 0)) return;
    tlook_nat(l)->holds ^= bit;
    tlook_resolve(l, now);
}

/* After a record's document entries were read at `now`: a block new to the glass shows each property's owner at once;
 * else, where an entry turned, lumilang_look.inc finds the owners and the moves; the heartbeat runs what moves or waits out a `min`. */
/* @cost O(tracks x node_sets + entries) per call; as look_track_settle and tlook_own_write; bounded: tlook_own_put's shape and image terms reach the rotate and scale tracks only */
static void tlook_own_resolve(tlook_t *l, look_node_t *n, bool turned, uint32_t now)
{
    bool moving = false;
    for (uint8_t i = 0; (l->fresh || turned) && i < n->n_tracks; i++) {
        moving |= look_track_settle(n, &n->track[i], l->fresh && !l->carried, now);   /* snapped, as a node new to the glass; a carried one moves on */
        tlook_own_flush(l, n, &n->track[i]);
    }
    for (uint8_t entry_index = 0; entry_index < n->n; entry_index++) {   /* look_release()'s test inline */
        const look_entry_t *entry = &n->entry[entry_index];
        moving |= entry->holds && !entry->wants && !look_oneshot(entry);
    }
    if (moving) tlook_move(l);
}

/* As a state turns on a record whose colour looks hide its native recolour (tlook_filtered): the transition LVGL makes
 * starts from the filter's clear value, so the track stands there. */
/* @cost O(tracks) per call; tracks <= TLP__N + LP__N, as tlook_filtered */
static void tlook_darken_clear(tlook_t *l)
{
    bool hidden = l->native && tlook_filtered(l);
    for (uint8_t i = 0; hidden && i < l->n_tracks; i++) {
        tlook_track_t *t = &tlook_nat(l)->track[i];
        if (t->lp != TLP_DARKEN) continue;
        t->to.num = 0;
        t->tween = t->queued = false;
        t->drawn = t->to;
    }
}

/* The record's native tracks once its document's looks are written for the states it is in now. A local write stops
 * the property's transition on the object (lv_obj_set_local_style_prop()): a native property a document look shows
 * stands at its owner's look, unmoving, and so does the recolour a colour look hides. */
/* @cost O(tracks x (entries x sets + nodes x tracks)) per call; tracks <= TLP__N, as tlook_owner and tlook_put; bounded: tlook_own_track reads at most LP__N tracks, and the subtree walk runs on a text colour that moved */
static void tlook_native_land(tlook_t *l, tree_node_t *r)
{
    bool filtered = tlook_filtered(l);
    for (uint8_t i = 0; l->n_own && i < l->n_tracks; i++) {
        tlook_track_t *t = &tlook_nat(l)->track[i];
        uint8_t own = t->lp == TLP_BG ? LP_BG : t->lp == TLP_TEXT ? LP_TEXT : t->lp == TLP_BG_OPA ? LP_BG_OPA : LP__N;
        const look_track_t *over = own < LP__N ? tlook_own_track(l, own) : NULL;
        const tlook_set_t *set = NULL;
        if (!(t->lp == TLP_DARKEN ? filtered : over && (over->flags & LT_DRAWN))) continue;
        t->owner = (int8_t) tlook_owner(l, t->lp, TLOOK_KIND_ENTRIES, &set);
        t->to = set ? set->to : t->base;
        t->tween = t->queued = false;
        t->drawn = t->to;
        tlook_put(r, t->lp, t->drawn);   /* the document look's base */
    }
}

/* Every record's state entries against its states now (a press, a patch of disabled or checked, tree_state_set()). */
/* @cost O(looks x entries x tracks x node_sets) per call; looks = records with a look block, as tlook_want and look_track_settle; bounded: entries <= LOOK_NODE_ENTRIES, a record's document entries read only when its states moved */
static void tlook_states(uint32_t now)
{
    for (uint16_t i = 0; i < s_tree.n_look; i++) {
        tlook_t *l = s_tree.look[i];
        tree_node_t *r = &s_tree.n[l->rec];
        uint8_t state = (uint8_t) (r->state | (tlook_pressed(r) ? TST_PRESSED : 0));
        const tlook_kind_t *kind = tlook_kind(l);
        tlook_darken_clear(l);
        for (uint8_t k = 0; kind && k < TLOOK_KIND_ENTRIES; k++) tlook_want(l, k, (state & kind->entry[k].state) != 0, now);
        uint8_t states = tlook_look_states(r);
        if (l->n_own && (l->fresh || states != l->states)) {
            look_node_t n = tlook_open(l);
            n.states = states;
            bool any = false;
            for (uint8_t k = 0; k < n.n && !l->fresh; k++) {   /* as look_state_moved() reads them; a fresh block's stood in tlook_binds() */
                look_entry_t *en = &n.entry[k];
                if (en->cond == LC_STATE) any |= look_want(&n, en, (states & en->state) != 0, now);
                else if (en->cond == LC_BIND) any |= look_want(&n, en, tlook_state_holds(l, &n, en), now);
            }
            tlook_own_resolve(l, &n, any, now);
        }
        l->states = states;
        l->fresh = l->carried = false;
        tlook_native_land(l, &s_tree.n[l->rec]);
    }
}

/* A tap or a hold (LC_TAP, LC_HOLD) on `pressed`: the one-shots of that trigger play through on every record whose
 * press goes to it, as look_on_event() plays an object's. */
/* @cost O(looks x (depth + entries x tracks x node_sets)) per trigger; as tlook_control, look_play and look_track_settle; bounded: entries <= LOOK_NODE_ENTRIES */
static void tlook_trigger(const tree_node_t *pressed, uint8_t cond)
{
    uint32_t now = lv_tick_get();
    for (uint16_t i = 0; i < s_tree.n_look; i++) {
        tlook_t *l = s_tree.look[i];
        if (!l->n_own || tlook_control(&s_tree.n[l->rec]) != pressed) continue;
        look_node_t n = tlook_open(l);
        bool played = false;
        for (uint8_t k = 0; k < n.n; k++) {
            if (n.entry[k].cond != cond) continue;
            look_play(&n.entry[k], now);
            played = true;
        }
        if (played) tlook_own_resolve(l, &n, true, now);
    }
}

/* A record shown again where it was hidden: what its own looks moved to as it showed stands there at once, as on a node
 * new to the glass and in a fresh build at this state; nothing of it was on the glass to move from (SPEC section 9). */
/* @cost O(tracks x node_sets) per show; as look_frame for each own track; bounded: tracks <= LP__N */
static void tlook_reshown(tlook_t *l, uint32_t now)
{
    if (!l->n_own) return;
    look_node_t n = tlook_open(l);
    for (uint8_t i = 0; i < n.n_tracks; i++) {
        n.track[i].flags &= (uint8_t) ~(LT_TWEEN | LT_HELD);
        n.track[i].tw_fin = 0;
        look_frame(&n, &n.track[i], now);
        tlook_own_flush(l, &n, &n.track[i]);
    }
}

/* A record's document entries read against the state: where each stands at a build, its data conditions and watched
 * changes after a patch. */
/* @cost O(entries x tracks x node_sets + texts + instr) per record; as look_stand, look_eval and look_track_settle; bounded: entries <= LOOK_NODE_ENTRIES */
static void tlook_binds(ctx_t *c, tree_node_t *r, uint32_t now)
{
    tlook_t *l = s_tree.look[record_get_look(r) - 1];
    s_param_read = false;
    if (!l->fresh) tlook_opacity(c, l, r);
    if (l->n_own) {
        look_node_t n = tlook_open(l);
        bool any = false;
        for (uint8_t k = 0; k < n.n; k++) {
            look_entry_t *en = &n.entry[k];
            if (en->cond == LC_BIND || (l->fresh && en->cond == LC_STATE)) n.states = tlook_look_states(r);   /* live: this pass may have moved the record's state before tlook_states() */
            if (l->fresh) look_stand(c, &n, en, now);
            else if (en->cond == LC_BIND || en->cond == LC_CHANGE) any |= look_eval(&n, en, c, now);
        }
        if (!l->fresh) tlook_own_resolve(l, &n, any, now);   /* a fresh block is shown by the tlook_states() that ends the build */
    }
    if (s_param_read) r->bound |= TREE_READS_PARAM;
}
/* ---- a picked text fading through: lumilang_trigger.inc's swap, on a record ---- */

/* Every swap on a record from `from` on ends where it is, its text not landed: those records are going. */
/* @cost O(swaps) per call; bounded: swaps <= TREE_LOOK_SWAPS */
static void tlook_swaps_cut(uint16_t from)
{
    for (uint8_t i = 0; s_tree.swap && i < TREE_LOOK_SWAPS; i++)
        if (s_tree.swap[i].on && s_tree.swap[i].rec >= from) tlook_swap_end(&s_tree.swap[i]);
}

/* The text a swap will land, copied; NULL where none is due (a local write shows at once, a theme without motion) or without memory. */
static char *tlook_swap_copy(const char *shown)
{
    size_t bytes = strlen(shown) + 1;
    char *own = !s_local_pass && trig_state_motion().ms > 1 ? lumilang_malloc(bytes) : NULL;
    if (own) memcpy(own, shown, bytes);
    return own;
}

/* A free swap, started on the record now; NULL: every one fades a text. The tree's slots come with its first fade and
 * stay until it goes; with no memory for them (counted by the allocator) there is no free one. */
static tswap_t *tlook_swap_start(const tree_node_t *r)
{
    lumilang_motion_t role = trig_state_motion();
    if (!s_tree.swap) s_tree.swap = lumilang_calloc(TREE_LOOK_SWAPS, sizeof *s_tree.swap);
    for (uint8_t i = 0; s_tree.swap && i < TREE_LOOK_SWAPS; i++) {
        if (s_tree.swap[i].on) continue;
        s_tree.swap[i] = (tswap_t) { .t0 = lv_tick_get(), .rec = (uint16_t) (r - s_tree.n), .ms = (uint16_t) role.ms, .curve = (uint8_t) role.curve, .opa = LV_OPA_COVER, .on = true };
        s_tree.n_swap++;
        return &s_tree.swap[i];
    }
    return NULL;
}

/* A label's text after a patch, as trig_swap_text() takes an object's: a value that picks between written texts fades
 * through to `shown`, a swap in flight is retargeted (past its midpoint the text shows at once); false: the caller sets it. */
/* @cost O(program + len + nodes x areas x areas) per patch; as value_fades and tlook_swap_land */
static bool tlook_swap_text(ctx_t *c, tree_node_t *r, lumiv_t txt, const char *shown)
{
    tswap_t *swap = tlook_swap_of(r);
    if (!record_get_text(r) || r->kind != TK_LABEL || (!swap && !strcmp(record_get_text(r), shown)) || !value_fades(c, txt)) return false;
    char *own = tlook_swap_copy(shown);
    if (own && !swap && !(swap = tlook_swap_start(r))) {
        LUMILOG(W, 200, "tree POC: more than %u texts fading at once; this one is set without its fade", TREE_LOOK_SWAPS);
        c->rep->ignored_props++;
    }
    if (!own || !swap) {
        free(own);
        if (swap) tlook_swap_end(swap);
        return false;
    }
    free(swap->text);
    swap->text = own;
    if (swap->swapped) tlook_swap_land(swap);
    tlook_run();
    return true;
}

/* The record a press holds, and what that moves. */
/* @cost O(looks x entries x tracks x node_sets) per press change; as tlook_states; bounded: entries <= LOOK_NODE_ENTRIES */
static void tree_pressed(int16_t rec)
{
    if (rec >= 0 && (s_tree.n[rec].state & TST_DISABLED)) rec = -1;   /* LVGL sends a disabled object no press: it never takes the state */
    if (s_tree.press == rec) return;
    s_tree.press = rec;
    tlook_states(lv_tick_get());
}

/* looks: a record's focused, dragging or edited state (TST_FOCUSED, TST_DRAGGING, TST_EDITED) set or cleared, and its looks moved. */
/* @cost O(looks x entries x tracks x node_sets) per change; as tlook_states */
static void tree_state_set(uint16_t rec, uint8_t state, bool on)
{
    if (rec >= s_tree.count) return;
    uint8_t now = (uint8_t) (on ? s_tree.n[rec].state | state : s_tree.n[rec].state & ~state);
    if (now == s_tree.n[rec].state) return;
    s_tree.n[rec].state = now;
    tlook_states(lv_tick_get());
}

#if LUMILANG_TEST_COUNTERS
/* ---- the host's test hook: TREE_STATES="X:Y:focused:1@100,X:Y:dragging:0@400", in time order ---- */

static const char *s_tl_test;   /* the entries not yet due */

/* The topmost shown record under a point; -1 none. */
/* @cost O(nodes) per call; nodes <= TREE_MAX, the host's test hook; bounded: tree_after climbs from a last child only, each record once in all */
static int tlook_test_record(int x, int y)
{
    int rec = -1;
    for (uint16_t i = 0; tree_active() && i != TREE_NONE; i = tree_after(i)) {   /* as drawn: the last is the topmost */
        const tree_node_t *r = &s_tree.n[i];
        if (tree_shown(r) && x >= r->x && x < r->x + r->w && y >= r->y && y < r->y + r->h) rec = i;
    }
    return rec;
}

/* Each entry that is due: its state set (1) or cleared (0) on the record under its point through tree_state_set(). */
/* @cost O(entries x (nodes + looks x entries x tracks x node_sets)) per timer; as tlook_test_record and tree_state_set, the host's test hook */
static void tlook_test_due(lv_timer_t *timer)
{
    static const struct { const char *name; uint8_t state; } STATES[] = { { "focused", TST_FOCUSED }, { "dragging", TST_DRAGGING }, { "edited", TST_EDITED } };
    while (s_tl_test) {
        int x, y, on;
        unsigned ms;
        char name[16];
        if (sscanf(s_tl_test, "%d:%d:%15[a-z]:%d@%u", &x, &y, name, &on, &ms) != 5) break;
        if (lv_tick_get() < ms) return;
        int rec = tlook_test_record(x, y);
        for (unsigned k = 0; rec >= 0 && k < 3; k++)
            if (!strcmp(name, STATES[k].name)) tree_state_set((uint16_t) rec, STATES[k].state, on != 0);
        s_tl_test = strchr(s_tl_test, ',');
        if (s_tl_test) s_tl_test++;
    }
    s_tl_test = NULL;
    lv_timer_delete(timer);
}

/* A timer runs outside every tree: the newest whole tree the held document reads is entered for the entries. */
/* @cost O(trees + entries x (nodes + looks x entries x tracks x node_sets)) per timer; as tlook_test_due, the host's test hook */
static void tlook_test_states(lv_timer_t *timer)
{
    tree_t *tree = s_tree_list;
    while (tree && !tree_live(tree)) tree = tree->next;
    if (!tree) return;
    tree_t *was = tree_enter(tree);
    tlook_test_due(timer);
    tree_leave(was);
}

static void tlook_test_arm(void)
{
    static bool armed;
    if (armed) return;
    armed = true;
    s_tl_test = getenv("TREE_STATES");
    if (s_tl_test) lv_timer_create(tlook_test_states, 1, NULL);
}
#else
static void tlook_test_arm(void) {}
#endif
#endif
