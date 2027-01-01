/* POC, not for merge. The record path, looks: what a state or a condition changes about a record's paint, and the
 * move between two looks on LumiLang's own clock. A built-in button's and slider's looks are rows of lumilang_look.inc's
 * LOOK_KIND, entries of the same engine as a document's looks (`while`, `on` motions), which lumilang_look.inc parses and
 * times and this file writes to the record. Included twice by lumilang_tree.inc: the types
 * (TREE_LOOKS_TYPES) ahead of the tree's state, the code after paint. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

#ifdef TREE_LOOKS_TYPES
/* ---- looks: what a state or a condition changes about a record's paint, and the move between two looks ---- */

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

/* One record's looks: one block holds this, a repeat instance's scope, an image's turn, then its tracks, key, entries and
 * sets in lumilang_look.inc's types (tlook_own_tracks() and on); its built-in kind's entries stand first, and their sets are
 * the tree's (s_tree.kind_set). */
typedef struct {
    uint16_t rec;
    uint16_t at_own, n_own_sets;   /* where its tracks begin in the block, and its document's sets */
    uint16_t fs;             /* the scope its document's entries were collected in */
    uint16_t ease_ms;        /* `transition-property`: the time its property takes to a patched value; 0 none */
    uint8_t states;          /* the TST bits its document looks last read (tlook_look_states) */
    uint8_t n_own, n_own_tracks;   /* entries, the built-in's among them; tracks */
    uint8_t opa;             /* the record's stated `opacity`, cover without one */
    uint16_t kind_count : 2;     /* its built-in kind's entries: the first kind_count of n_own */
    uint16_t ease_row : 4, ease_curve : 3;   /* the transitioned property's row and the curve of its move */
    uint16_t moving : 1, fresh : 1;   /* moving: its looks; fresh: not on the glass yet, so a look that is on snaps */
    uint16_t carried : 1;    /* fresh, but its document looks run on from a rebuild's glass (tlook_restore) */
    uint16_t turns : 1;      /* an image a look turns or scales: a tlook_turn_t stands ahead of its tracks */
    uint16_t scoped : 1;     /* built in a repeat instance with a value condition: its repeat_scope_t stands ahead of the turn (tlook_rs()) */
    uint16_t shares : 1;     /* its document entries and sets are one copy's of its component, read by every copy (tlook_share_take()); a copy holds none: n_own_sets 0 */
    uint16_t unlayered : 1;  /* its scale's layer did not fit the pool, so it is drawn untransformed (tlook_layer_guard()) */
} tlook_t;
_Static_assert(sizeof(tlook_t) <= 16, "every look block carries a tlook_t: a field past 16 B costs each one");
_Static_assert(LP__N <= 16 && LOOK_KIND_ENTRY_MAX < 4, "tlook_t's ease_row holds a row in four bits and kind_count a count in two");

/* @cost O(1) per call */
static look_track_t *tlook_own_tracks(const tlook_t *l) { return (look_track_t *) ((char *) l + l->at_own); }

/* What a look drew for row `row`: the track's drawn value while the look holds it, else `rest` (a toggle's state's own). */
/* @cost O(tracks) per call; tracks <= LP__N */
static look_value_t tlook_drawn_or(const tlook_t *look, uint8_t row, look_value_t rest)   // namecheck: ok tlook_ is this file's prefix
{
    const look_track_t *track = tlook_own_tracks(look);
    for (uint8_t at = 0; at < look->n_own_tracks; at++)
        if (track[at].lp == row) return (track[at].flags & LT_DRAWN) ? track[at].drawn : rest;
    return rest;
}

/* What a look drew for a property the record keeps no field of (a recolour's colour and share, the px grown): its
 * identity, 0, while no look has it. */
/* @cost O(tracks) per call; as tlook_drawn_or */
static inline look_value_t tlook_drawn(const tlook_t *look, uint8_t row) { return tlook_drawn_or(look, row, (look_value_t) { .num = 0 }); }   // namecheck: ok tlook_ is this file's prefix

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

/* The built-in sets: LOOK_KIND_SETS resolved for the theme (tokens, the state roles' times and curves, dpx), a kind's once a build at
 * its first control, read only after, every built-in entry of every tree reading the same ones. A block freed at rest leaves its slot to this. */
static look_set_t s_kind_set[sizeof LOOK_KIND_SETS / sizeof *LOOK_KIND_SETS];
static uint8_t s_kind_done;   /* a bit per LOOK_KINDS row resolved since the build started: the theme may have moved */
static tlook_t s_freed_look;       /* in the slot of a block freed at rest: no entries, no tracks, never moving */

/* @cost O(entries x sets) per kind per build; entries = the kind's rows, sets = one entry's n_sets */
static void tlook_kind_resolve(uint8_t kind, uint16_t first_set)   // namecheck: ok tlook_ is this file's prefix
{
    if (s_kind_done & 1u << kind) return;
    s_kind_done |= (uint8_t) (1u << kind);
    look_set_t *set = s_kind_set + first_set;
    for (unsigned entry = LOOK_KINDS[kind].first; entry < (unsigned) (LOOK_KINDS[kind].first + LOOK_KINDS[kind].n); entry++) {
        uint16_t in, out;
        uint8_t curve;
        look_role(LOOK_KIND_ENTRIES[entry].state, &in, &out, &curve);
        for (uint8_t at = 0; at < LOOK_KIND_ENTRIES[entry].n_sets; at++, set++) {
            const look_kind_set_t *data = &LOOK_KIND_SETS[set - s_kind_set];
            *set = (look_set_t) { .lp = data->row, .ms_in = in, .ms_out = out, .curve = curve };
            if (data->source == LK_COLOUR) set->to.color = lv_color_hex(data->value);
            else if (data->source == LK_TOKEN) set->to.color = token_by_id((int) data->value);
            else set->to.num = data->source == LK_DPX ? LUMILANG_PX(lv_dpx((int32_t) data->value)) : (int32_t) data->value;
        }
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
    return tree_card(r) ? TREE_CARD_EDGE : lv_color_black();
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
    case LP_SHADE:
        if (r->kind == TK_TOGGLE) v.color = token_by_id(LUMIVV_SURFACE_3);   /* a toggle's track, clear over the third surface */
        break;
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
/* @cost O(nodes x tracks) per call; nodes = the record's subtree, tracks <= LP__N; bounded: tree_invalidate reads one record's look block */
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

/* The tracks in the record's block; then, in a block with entries, the node instance's key a rebuild carries its looks by
 * (look_node()'s; 0 none) and its entries, a built-in's first, and their sets, last so that a copy sharing its component's
 * entries and sets (`shares`) ends at its tlook_share_t where they would begin. */
#define TLOOK_KEY_ROOM ((sizeof(uint32_t) + __alignof__(look_entry_t) - 1) / __alignof__(look_entry_t) * __alignof__(look_entry_t))
_Static_assert(__alignof__(look_track_t) <= __alignof__(look_entry_t) && sizeof(look_track_t) % __alignof__(look_entry_t) == 0,
               "a block's entries follow its tracks and key aligned");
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
    if (!LUMILANG_LOOK_SCALE) return;   /* the part is left out */
    const look_track_t *t = tlook_own_track(s_tree.look[record_get_look(r) - 1], LP_SCALE);
    int32_t was = t && (t->flags & LT_DRAWN) ? t->drawn.num : LV_SCALE_NONE;
    s_layer_dirty |= (scale == LV_SCALE_NONE) != (was == LV_SCALE_NONE);   /* a layer starts or ends: the guard looks again */
    tree_scale_invalidate(r, LV_MAX(scale, was));
}

/* Whether a text colour written to the track only reaches the record's children: a built-in's look on a record that states
 * a `color` of its own, which its caption keeps. */
static bool tlook_tints_only(const tree_node_t *record, const look_track_t *track)   // namecheck: ok tlook_ is this file's prefix
{
    return track->lp == LP_TEXT && (track->flags & (LT_KIND | LT_SHARED)) == LT_KIND && (record->state & TST_OWN_COLOR);
}

/* @cost O(nodes x tracks + areas x areas) per write; as tree_tint_children, on a text colour only, and tlook_scale_repaint */
static void tlook_field_set(tree_node_t *r, const look_track_t *t, look_value_t v)   // namecheck: ok tlook_ is this file's prefix; the parameters are the file's long-standing names
{
    switch (t->lp) {
    case LP_BG: record_set_background(r, v.color); break;
    case LP_BG_OPA: record_set_background_opacity(r, (lv_opa_t) tree_clamp(0, v.num, 255)); break;
    case LP_TEXT:
        if (r->kind == TK_IMAGE) break;
        if (!tlook_tints_only(r, t)) record_set_color(r, v.color);
        tree_tint_children(r, v.color);
        break;
    case LP_TINT: record_set_color(r, v.color); break;
    case LP_RADIUS: record_set_radius(r, (int16_t) v.num); break;
    case LP_BORDER: tree_border_set(r, v.color); break;   /* paint */
    case LP_SCALE: tlook_scale_repaint(r, v.num); break;   /* a box's; a picture's is its turn's (tlook_turn_put()) */
    case LP_ARC: case LP_TRACK: {
        tree_arc_t *arc = arc_block_of(r);
        if (arc) *(t->lp == LP_ARC ? &arc->sweep : &arc->track) = v.color;
        break;
    }
    case LP_GROW: tree_invalidate(r, LV_MAX(v.num - tlook_drawn(s_tree.look[record_get_look(r) - 1], LP_GROW).num, 0)); break;   /* where it grows to, past where it was drawn */
    default: break;   /* opacity and a recolour are read off the track at draw, as a box's scale is (tree_draw_layered()) */
    }
}

/* Whether a document's colour looks hide a built-in's recolour: a colour look written while the node is in a state lays a
 * clear RECOLOR_OPA over that state's and stops its transition. A property a built-in names too counts while a document's
 * entry has it, so the built-in's own fill, text and recolour never hide themselves. */
/* @cost O(tracks) per call; tracks <= LP__N */
static bool tlook_filtered(const tlook_t *l)
{
    const look_track_t *track = tlook_own_tracks(l);
    for (uint8_t at = 0; l->states && at < l->n_own_tracks; at++) {
        bool document = !(track[at].flags & LT_KIND) || ((track[at].flags & LT_SHARED) && track[at].owner >= (int) l->kind_count);
        if ((track[at].flags & LT_DRAWN) && track[at].lp < LP__DOC && LOOK_IS_COLOUR(track[at].lp) && document) return true;
    }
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
    return lumiv_ok(opacity) ? lumim_percent_opa(lumiv_int(opacity, 100)) : LV_OPA_COVER;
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
    return !LUMILANG_LOOK_SCALE || look->turns || look->unlayered ? LV_SCALE_NONE : tlook_scale_drawn(look);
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
    if (!LUMILANG_LOOK_SCALE || !s_layer_dirty || !(s_tree.fades & TREE_SCALES)) return;
    s_layer_dirty = false;
    lv_mem_monitor_t pool = { 0 };
    while (lv_draw_sw_mask_reclaim()) { }   /* the layers may have the idle corner circles' room */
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

/* The rectangles a fill is drawn in, at most, and repainted in (areas of the display's list); the smallest area worth the cover walk; the strips of rows
 * a drawn fill follows a cover's rounding in (a repaint takes one), each at least so many rows; the columns of the clip a cut must hide: a row it
 * splits is drawn as two parts (about 100 Ir a part on the host), which a narrower cut does not save. */
enum { TREE_SEEN_MAX = 8, TREE_SEEN_AREAS = 4, TREE_SEEN_MIN_PX = 8192, TREE_SEEN_STRIPS = 3, TREE_SEEN_STRIP_MIN = 8, TREE_SEEN_MIN_WIDE = 32 };
_Static_assert(TREE_SEEN_AREAS <= TREE_SEEN_MAX, "tree_seen_less() makes its rectangles in room for TREE_SEEN_MAX");

/* Whether a record's box paints: a fill key, a colour over LV_OPA_MIN or a border; its looks only fade them. */
static bool tree_box_paints(const tree_node_t *record)
{
#if FILL_KEYS_READ
    if (record_get_paint(record) && tree_paint_of(record)->fill) return true;
#endif
    return record_get_background_opacity(record) > LV_OPA_MIN || tree_border_width(record);
}

/* `list` (`count` rectangles) less `cut`: each rectangle `cut` meets becomes up to four bands. With more than `limit` (TREE_SEEN_MAX at most) left
 * the list is left whole, which only draws more than it needs. */
/* @cost O(count) per call; count <= TREE_SEEN_MAX */
static int tree_seen_less(lv_area_t *list, int count, const lv_area_t *cut, int limit)
{
    lv_area_t out[TREE_SEEN_MAX + 4];   /* a rectangle becomes four at most, and the count is read before each */
    int made = 0;
    for (int one = 0; one < count; one++) {
        if (made > limit) return count;
        const lv_area_t v = list[one];
        if (v.x2 < cut->x1 || v.x1 > cut->x2 || v.y2 < cut->y1 || v.y1 > cut->y2) { out[made++] = v; continue; }
        if (v.y1 < cut->y1) out[made++] = (lv_area_t) { v.x1, v.y1, v.x2, cut->y1 - 1 };
        if (v.y2 > cut->y2) out[made++] = (lv_area_t) { v.x1, cut->y2 + 1, v.x2, v.y2 };
        const int32_t top = v.y1 > cut->y1 ? v.y1 : cut->y1, bottom = v.y2 < cut->y2 ? v.y2 : cut->y2;
        if (v.x1 < cut->x1) out[made++] = (lv_area_t) { v.x1, top, cut->x1 - 1, bottom };
        if (v.x2 > cut->x2) out[made++] = (lv_area_t) { cut->x2 + 1, top, v.x2, bottom };
    }
    if (made > limit) return count;
    for (int one = 0; one < made; one++) list[one] = out[one];
    return made;
}

/* The next record in draw order after `at`, its subtree skipped when `skip`. */
/* @cost O(depth) per call */
static uint16_t tree_next_drawn(uint16_t at, bool skip)
{
    const tree_node_t *r = &s_tree.n[at];
    if (!skip && r->first != TREE_NONE) return r->first;
    while (r->next == TREE_NONE) {
        if (r->parent == TREE_NONE) return TREE_NONE;
        r = &s_tree.n[r->parent];
    }
    return r->next;
}

/* Whether `area` meets fewer than TREE_SEEN_MIN_WIDE columns of `here`: a cut there splits rows for too little to pay. */
static inline bool tree_seen_narrow(const lv_area_t *area, const lv_area_t *here)
{
    return LV_MIN(area->x2, here->x2) - LV_MAX(area->x1, here->x1) < TREE_SEEN_MIN_WIDE - 1;
}

/* The larger of two rectangles inside a rounding of `radius` on the rows `top` .. `bottom` of `box`: those rows whole, as wide as the
 * rounding leaves the one nearest an edge, or the box inset on all sides by 3/10 of the radius; a pixel more than LVGL's mask may feather. */
/* @cost O(1) per call; as box_round_inset */
static void tree_cover_inside(const lv_area_t *box, int32_t radius, int32_t top, int32_t bottom, lv_area_t *cut)
{
    const int32_t near = LV_MIN(top - box->y1, box->y2 - bottom), square = radius * 3 / 10 + 1;
    const int32_t rows = near < radius ? box_round_inset(radius, 2 * (radius - near)) + 1 : 0;
    const int32_t square_top = LV_MAX(top, box->y1 + square), square_bottom = LV_MIN(bottom, box->y2 - square);
    const int32_t rows_size = LV_MAX(box->x2 - box->x1 + 1 - 2 * rows, 0) * (bottom - top + 1);
    const int32_t square_size = LV_MAX(box->x2 - box->x1 + 1 - 2 * square, 0) * LV_MAX(square_bottom - square_top + 1, 0);
    if (rows_size >= square_size) *cut = (lv_area_t) { box->x1 + rows, top, box->x2 - rows, bottom };
    else *cut = (lv_area_t) { box->x1 + square, square_top, box->x2 - square, square_bottom };
}

#ifdef LUMILANG_PAINT_CHECK   /* the host renders set it: every corpus render checks it */
#include <assert.h>   /* an image without fills (LUMILANG_FILL 0) has not included it */
/* That LVGL's own corner mask of `box` under `radius` (the one its fill is drawn under) leaves every pixel of `cut` whole. */
/* @cost O(w x h) per call; w <= 800, h <= 480; bounded: one mask sweep of the rectangle's rows */
static void tree_cover_check(const lv_area_t *box, int32_t radius, const lv_area_t *cut)
{
    lv_draw_sw_mask_radius_param_t corner;
    lv_draw_sw_mask_radius_init(&corner, box, radius, false);
    void *masks[2] = { &corner, NULL };
    for (int32_t y = cut->y1; y <= cut->y2; y++) {
        for (int32_t x = cut->x1; x <= cut->x2; x += 64) {
            lv_opa_t row[64];
            const int32_t count = LV_MIN(64, cut->x2 - x + 1);
            memset(row, LV_OPA_COVER, (size_t) count);
            lv_draw_sw_mask_apply(masks, row, x, y, count);
            for (int32_t at = 0; at < count; at++) assert(row[at] >= LV_OPA_MAX);   /* LVGL's blend writes such a pixel whole */
        }
    }
    lv_draw_sw_mask_free_param(&corner);
}
#endif

/* Whether a later record `cover` (its box `box`) hides what lies under it: it holds an opaque, unfaded box fill and is shown through every
 * ancestor; `shown` is its box inside every ancestor's, `*radius` its rounding as it is drawn (held to half its shorter side, as LVGL and a
 * shadow hold it). */
/* @cost O(depth x tracks) per call; as tlook_fade and tree_cut_up */
static bool tree_cover_of(const tree_node_t *cover, const lv_area_t *box, lv_area_t *shown, int32_t *radius)
{
    if (!tree_box_paints(cover) || !tree_fill_opaque(cover) || (s_tree.fades && tlook_fade(cover, LV_OPA_COVER) != LV_OPA_COVER)) return false;
    _Static_assert(sizeof(cover->w) == sizeof(int16_t), "box_round_inset() squares twice a drawn radius: half a 16-bit side at most");
    *radius = box_radius_drawn(record_get_radius(cover), cover->w, cover->h);
    *shown = *box;
    return tree_cut_up(cover, shown);
}

/* `list` less what a cover's rounding hides on the rows of `here` (tree_cover_inside()): the straight rows between the corners as one strip, the
 * others in TREE_SEEN_STRIPS for a list of TREE_SEEN_MAX, else whole; a strip's rectangle under TREE_SEEN_MIN_WIDE columns of `here` is left. */
/* @cost O(strips x count) per call; strips <= TREE_SEEN_STRIPS + 1, count <= TREE_SEEN_MAX; bounded: every strip is TREE_SEEN_STRIP_MIN rows or a share of the rows, so the walk ends within them */
static int tree_seen_round(lv_area_t *list, int count, const lv_area_t *here, const lv_area_t *box, const lv_area_t *shown, int32_t radius, int limit)
{
    const int32_t top = LV_MAX(shown->y1, here->y1), bottom = LV_MIN(shown->y2, here->y2);
    const int32_t strips = limit == TREE_SEEN_MAX ? TREE_SEEN_STRIPS : 1, strip = LV_MAX(TREE_SEEN_STRIP_MIN, (bottom - top + strips) / strips);
    for (int32_t from = top, to; from <= bottom && count; from = to + 1) {
        const bool straight = from >= box->y1 + radius && from <= box->y2 - radius;
        to = LV_MIN(bottom, straight ? box->y2 - radius : from + strip - 1);
        lv_area_t cut;
        tree_cover_inside(box, radius, from, to, &cut);
        if (cut.y2 < cut.y1 || !lv_area_intersect(&cut, &cut, shown) || tree_seen_narrow(&cut, here)) continue;
#ifdef LUMILANG_PAINT_CHECK
        tree_cover_check(box, radius, &cut);
#endif
        count = tree_seen_less(list, count, &cut, limit);
    }
    return count;
}

/* `list` (`count` rectangles of `here`, `limit` at most) less what a cover hides (tree_cover_of(): `box`, `shown`, `radius`): its shown box, or
 * under a rounding tree_seen_round()'s rectangles; a cover under TREE_SEEN_MIN_WIDE columns of `here` is left, one that holds the one rectangle
 * left hides it all with no list made. */
/* @cost O(strips x count) per call; as tree_seen_round */
static inline __attribute__((always_inline)) int tree_seen_under(lv_area_t *list, int count, const lv_area_t *here, const lv_area_t *box, const lv_area_t *shown,
                                                                 int32_t radius, int limit)
{
    if (tree_seen_narrow(shown, here)) return count;
    if (radius > 0) return tree_seen_round(list, count, here, box, shown, radius, limit);
    const bool all = count == 1 && shown->x1 <= list->x1 && shown->y1 <= list->y1 && shown->x2 >= list->x2 && shown->y2 >= list->y2;
    return all ? 0 : tree_seen_less(list, count, shown, limit);
}

/* Whether `at` or an ancestor is a repeat, whose instances are drawn by index. */
/* @cost O(depth) per call */
static bool tree_in_repeat(uint16_t at)
{
    for (; at != TREE_NONE; at = s_tree.n[at].parent)
        if (s_tree.n[at].kind == TK_REPEAT) return true;
    return false;
}

#ifdef LUMILANG_PAINT_CHECK
/* That no record under `at`, whose box misses `here` or is narrow on it, holds a cover that meets `here` wide enough to cut: what lets tree_seen() pass its children. */
/* @cost O(nodes x depth) per call; bounded: the records under `at`, each cover reads its ancestors, depth <= LUMILANG_MAX_DEPTH */
static void tree_seen_skip_check(uint16_t at, const lv_area_t *here)
{
    const uint16_t end = tree_next_drawn(at, true);
    for (uint16_t under = tree_next_drawn(at, false); under != end && under != TREE_NONE; under = tree_next_drawn(under, false)) {
        const tree_node_t *record = &s_tree.n[under];
        const lv_area_t box = { record->x, record->y, record->x + record->w - 1, record->y + record->h - 1 };
        lv_area_t shown;
        int32_t radius;
        assert(!tree_shown(record) || !tree_cover_of(record, &box, &shown, &radius) || shown.y1 > here->y2 || shown.y2 < here->y1 || tree_seen_narrow(&shown, here));
    }
}
#endif

/* What of `list[0]` (the clip `here` of record `at`) no record drawn later hides: the later records that tree_cover_of() says cover it.
 * A scaled look, a copy and a repeat leave it whole; a record under an opacity hides nothing. `limit`: the rectangles the list holds, TREE_SEEN_MAX for a
 * draw, TREE_SEEN_AREAS for a repaint. */
/* @cost O(nodes x depth) per call; one pass over the records after `at`; bounded: a record's cover reads its ancestors and their looks, depth <= LUMILANG_MAX_DEPTH */
static TREE_LEAF int tree_seen(uint16_t at, lv_area_t *list, int limit)
{
    int count = 1;
    const lv_area_t here = list[0];
    if ((s_tree.fades & TREE_SCALES) || s_tree.copy_count || tree_in_repeat(at)) return count;
    for (uint16_t later = tree_next_drawn(at, false); later != TREE_NONE && count;) {
        const tree_node_t *record = &s_tree.n[later];
        const lv_area_t box = { record->x, record->y, record->x + record->w - 1, record->y + record->h - 1 };
        /* a record off `here`, or on too few of its columns, cuts nothing of it, nor do its children: tree_cut_up() holds their cuts to its box */
        const bool off = box.y1 > here.y2 || box.y2 < here.y1 || tree_seen_narrow(&box, &here), whole = !tree_shown(record) || record->kind == TK_REPEAT || off;
#ifdef LUMILANG_PAINT_CHECK
        if (off) tree_seen_skip_check(later, &here);
#endif
        lv_area_t shown;
        int32_t radius;
        if (!whole && tree_cover_of(record, &box, &shown, &radius)) count = tree_seen_under(list, count, &here, &box, &shown, radius, limit);
        later = tree_next_drawn(later, whole);
    }
    return count;
}

/* A record's own fill colour moved: its paint area repainted less what a later opaque record hides (tree_seen(): at most TREE_SEEN_AREAS
 * rectangles, none when all of it is hidden), as the draw of the fill leaves the same pixels out. Only a pure change of the fill's colour is
 * told this way; a record moved, resized, hidden or faded repaints all it can show (tree_invalidate()). */
/* @cost O(nodes x depth + areas x areas) per call; as tree_seen and tree_invalidate; bounded: at most TREE_SEEN_AREAS rectangles, each joined once by tree_inv */
static void tree_invalidate_fill(const tree_node_t *record, int32_t grow)
{
    lv_area_t seen[TREE_SEEN_AREAS];
    const lv_display_t *d = surface_display();
    tree_paint_area(record, grow, &seen[0]);
    if (lv_area_get_size(&seen[0]) < TREE_SEEN_MIN_PX || s_tree.copy_count || (d && d->inv_p + TREE_SEEN_AREAS > TREE_INV_MAX / 2)) {   /* a crowded list is joined into one box: the whole area */
        tree_invalidate(record, grow);
        return;
    }
    s_tree_inv_at = (uint16_t) (record - s_tree.n);
    const int count = tree_seen((uint16_t) (record - s_tree.n), seen, TREE_SEEN_AREAS);
    for (int one = 0; one < count; one++) tree_inv(&seen[one]);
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
    if (getenv("TREE_TRACE")) {   /* the owner counted among the document's entries, -3 a built-in's or a row only it names, so a document's lines read as before built-ins were entries */
        int owner = (t->flags & (LT_KIND | LT_SHARED)) == LT_KIND || (t->owner >= 0 && t->owner < look->kind_count) ? -3 : t->owner < 0 ? -1 : t->owner - look->kind_count;
        fprintf(stderr, "@@TLOOK rec %u own lp %u owner %d flags %u num %d\n", look->rec, t->lp, owner, (unsigned) (t->flags & ~(LT_DIRTY | LT_KIND | LT_SHARED)), (int) v.num);
    }
#endif
    tlook_field_set(r, t, v);
    if (t->lp == LP_BG) tree_invalidate_fill(r, 0);   /* a fill colour moves: what an opaque record above hides stays */
    else tree_invalidate(r, 0);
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
    return (look_node_t) { .entry = tlook_own_entries(definition), .set = tlook_own_sets(definition), .kind_set = s_kind_set,
                           .track = tlook_own_tracks(l), .n = l->n_own, .n_tracks = l->n_own_tracks, .kind_count = (uint8_t) l->kind_count,
                           .image = s_tree.n[l->rec].kind == TK_IMAGE };
}

/* The node's `transition-property`, as transition_read() reads it: the row it names, which a patch moves over the time and
 * curve in `*ms` and `*curve` (the `transition-duration`, else the state role's, on its curve); LP__N for none a look moves. */
/* @cost O(1) per node; as transition_read */
static uint8_t tlook_transition(ctx_t *context, lumiv_t node, uint16_t *ms, uint8_t *curve)   // namecheck: ok tlook_ is this file's prefix
{
    if (!(s_tree.marks & TREE_TRANSITIONS)) return LP__N;   /* no node or class of the document states one */
    lumiv_t property = P(context, node, LUMIK_TRANSITION_PROPERTY);
    if (!lumiv_ok(property)) return LP__N;
    uint8_t row;
    int32_t span;
    lumilang_motion_t role = trig_state_motion();
    if (!transition_read(context, property, P(context, node, LUMIK_TRANSITION_DURATION), role, &row, &span) || role.ms <= 0 || span <= 0 || row >= LP__N) return LP__N;
    *ms = (uint16_t) span;
    *curve = (uint8_t) role.curve;
    return row;
}

/* The built-in kind's state entries first into the scratch list, held, their sets the tree's; how many. */
/* @cost O(entries x sets) per button, slider or toggle; entries <= LOOK_KIND_ENTRY_MAX; as tlook_kind_resolve */
static uint8_t tlook_kind_entries(const tree_node_t *record)   // namecheck: ok tlook_ is this file's prefix
{
    uint8_t kind = record->kind == TK_SLIDER ? 1 : record->kind == TK_TOGGLE ? 2 : 0;   /* the row of LOOK_KINDS */
    uint8_t count = LOOK_KINDS[kind].n;
    if ((!kind && record->kind != TK_BUTTON) || !trig_grow((void **) &s_scr_entry, &s_cap_scr_entry, (uint16_t) (s_n_scr_entry + count - 1u), sizeof *s_scr_entry, 4)) return 0;
    memmove(s_scr_entry + count, s_scr_entry, s_n_scr_entry * sizeof *s_scr_entry);   /* ahead of the document's */
    s_n_scr_entry = (uint16_t) (s_n_scr_entry + count);
    uint16_t first_set = 0;
    for (uint8_t entry = 0; entry < LOOK_KINDS[kind].first; entry++) first_set = (uint16_t) (first_set + LOOK_KIND_ENTRIES[entry].n_sets);
    tlook_kind_resolve(kind, first_set);
    for (uint8_t entry = 0; entry < count; entry++) {
        const uint8_t row = (uint8_t) (LOOK_KINDS[kind].first + entry);
        s_scr_entry[entry] = (look_entry_t) { .cond = LC_STATE, .state = LOOK_KIND_ENTRIES[row].state, .first_set = first_set,
                                              .n_sets = LOOK_KIND_ENTRIES[row].n_sets, .kind = true };
        first_set = (uint16_t) (first_set + LOOK_KIND_ENTRIES[row].n_sets);
    }
    return count;
}

/* The node's entries into the scratch lists: its classes' `while` entries in class order, its
 * own, and its `on` motions, read by look_collect() as an object's are. */
/* @cost O(classes x items x keys + sets) per node; as look_collect; classes <= 8, items <= 16 (the schema's maxItems) */
static void tlook_scratch(ctx_t *c, tree_node_t *r, lumiv_t node)
{
    if (r->kind == TK_BUTTON && record_get_background_opacity(r) <= LV_OPA_MIN) record_set_background(r, token_by_id(LUMIVV_SURFACE_2));   /* the colour a checked fill fades in from, as the object's */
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
    if (s_n_scr_entry && !colored && tree_card(r)) record_set_background(r, TREE_CARD_FILL);   /* a card that states no fill colour: its look's, which a look's fill fades in from and out to */
    c->base_fill = base_fill;
}

/* The rows the scratch entries' sets name into `own_rows`, a document's first in order of first appearance as look_block()
 * makes its tracks, and with `opacity` the opacity if none names it (a reveal's, tlook_reveal()) and `ease_row` the transitioned row, then the rows only a
 * built-in names; how many. `*kind` and `*document` have the rows each names, as bits. */
/* @cost O(entries x sets) per node; sets = the node's sets, the document's and the built-in's; bounded: only a built-in's entries loop their sets, at most LOOK_KIND_ENTRY_MAX of them */
static uint8_t tlook_own_names(uint8_t *own_rows, bool opacity, uint8_t ease_row, uint16_t *kind, uint16_t *document)   // namecheck: ok tlook_ is this file's prefix; the parameters are the file's long-standing names
{
    uint16_t named = 0;
    uint8_t n_own_tracks = 0;
    *kind = 0;
    for (uint16_t i = 0; i < s_n_scr_set; i++)
        if (!(named >> s_scr_set[i].lp & 1u)) { named |= (uint16_t) (1u << s_scr_set[i].lp); own_rows[n_own_tracks++] = s_scr_set[i].lp; }
    if (opacity && !(named >> LP_OPA & 1u)) { named |= 1u << LP_OPA; own_rows[n_own_tracks++] = LP_OPA; }
    if (ease_row < LP__N && !(named >> ease_row & 1u)) { named |= (uint16_t) (1u << ease_row); own_rows[n_own_tracks++] = ease_row; }
    *document = named;
    for (uint16_t entry_index = 0; entry_index < s_n_scr_entry; entry_index++) {
        const look_entry_t *entry = &s_scr_entry[entry_index];
        for (uint8_t at = 0; entry->kind && at < entry->n_sets; at++) {
            uint8_t row = LOOK_KIND_SETS[entry->first_set + at].row;
            *kind |= (uint16_t) (1u << row);
            if (!(named >> row & 1u)) { named |= (uint16_t) (1u << row); own_rows[n_own_tracks++] = row; }
        }
    }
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

/* The look index of the definition an earlier copy of `r`'s component node reads, the nearest copy first; -1 none. */
/* @cost O(looks) per record of a component with looks; looks = the blocks built before it */
static int tlook_share_find(const ctx_t *c, const tree_node_t *r)
{
    if (!s_n_scr_set || !scope_has_definition(c, r->scope)) return -1;   /* a definition holds a set: a block with none is a copy (tlook_share()) */
    for (int at = s_tree.n_look; at-- > 0;) {
        const tlook_t *l = s_tree.look[at];
        const tree_node_t *was = &s_tree.n[l->rec];
        if (was->node == r->node && was->scope != r->scope) return l->shares && !l->n_own_sets ? tlook_share(l)->link : at;
    }
    return -1;
}

/* Whether the scratch entries and sets, read in scope `fs`, are byte for byte `definition`'s once a copy's own parts (its
 * state, its scope's place, what moves last left) are taken from the definition, and only a state moves them: each entry
 * a state's or a value's, held, with no `min`. Neither holds padding on a 32-bit target; on a 64-bit host lumiv_t's tail
 * padding can only miss a share, never draw a wrong one. */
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

/* The slot of a block freed at rest, for the next block to take; -1 none, and always while a page's mark stands: the
 * page record's own block is told by a slot past the mark (tree_unbuild). */
/* @cost O(looks) per block built; looks = the slots */
static int tlook_hole(void)   // namecheck: ok tlook_ is this file's prefix
{
    for (int at = 0; !s_tree.page && at < s_tree.n_look; at++)
        if (s_tree.look[at] == &s_freed_look) return at;
    return -1;
}

/* Room in the slot list for one more block: a hole's, else the list grown; false without memory. */
/* @cost O(1) per block built; as lumilang_realloc */
static bool tlook_room(int hole)   // namecheck: ok tlook_ is this file's prefix
{
    if (s_tree.n_look == s_tree.cap_look && hole < 0) {
        uint16_t cap = s_tree.cap_look ? (uint16_t) (s_tree.cap_look * 2u) : 4u;
        tlook_t **more = lumilang_realloc(s_tree.look, sizeof *more * cap);
        if (more) { s_tree.look = more; s_tree.cap_look = cap; }
    }
    return s_tree.n_look < s_tree.cap_look || hole >= 0;
}

/* Block `l` takes a slot, a freed block's or the next, and its record points at it. */
/* @cost O(looks) per block built; as tlook_hole */
static void tlook_slot(tlook_t *block)   // namecheck: ok tlook_ is this file's prefix
{
    int hole = tlook_hole();
    uint16_t slot = hole >= 0 ? (uint16_t) hole : s_tree.n_look++;
    s_tree.look[slot] = block;
    record_set_look(&s_tree.n[block->rec], (uint16_t) (slot + 1));
}

/* Whether a built-in's block holds nothing a pure function of its kind's rows and its record's states would not: it moves
 * nothing, every entry is off and every track stands at its base. */
/* @cost O(tracks + entries) per call; tracks <= LP__N, entries <= LOOK_KIND_ENTRY_MAX */
static bool tlook_idle(const tlook_t *l)   // namecheck: ok tlook_ is this file's prefix
{
    if (!l->kind_count || l->n_own != l->kind_count || l->moving || l->fresh || l->opa < LV_OPA_MAX || l->ease_ms || l->turns || l->shares) return false;
    if (s_tree.n[l->rec].kind == TK_TOGGLE) return true;   /* settled, its track and knob are what its state says: nothing to keep */
    const look_track_t *track = tlook_own_tracks(l);
    for (uint8_t at = 0; at < l->n_own_tracks; at++)
        if ((track[at].flags & (LT_KIND | LT_SHARED | LT_DRAWN | LT_TWEEN | LT_HELD)) != LT_KIND) return false;
    const look_entry_t *entry = tlook_own_entries(l);
    for (uint8_t at = 0; at < l->kind_count; at++)
        if (entry[at].holds) return false;
    return true;
}

/* The slots past the last block that holds one left. */
/* @cost O(looks) per call; bounded: the trim stops at the first slot that holds a block */
static void tlook_trim(void)   // namecheck: ok tlook_ is this file's prefix
{
    while (s_tree.n_look && s_tree.look[s_tree.n_look - 1] == &s_freed_look) s_tree.n_look--;
}

/* Block `index` freed: its record keeps no look until a state moves it again (tlook_wake()); trailing slots left. */
/* @cost O(looks) per block freed; bounded: the trim stops at the first slot that holds a block */
static void tlook_free(uint16_t index)   // namecheck: ok tlook_ is this file's prefix
{
    tlook_t *block = s_tree.look[index];
    record_set_look(&s_tree.n[block->rec], 0);
    free(block);
    s_tree.look[index] = &s_freed_look;
    tlook_trim();
}

/* One zeroed block for an image's turn, its tracks and the scratch lists copied in, or, for a copy of the definition at look
 * index `definition` (-1 none), its tlook_share_t; NULL, logged and counted, without memory. */
/* @cost O(bytes) per node; bytes = the block's size */
static tlook_t *tlook_block(ctx_t *c, uint8_t n_own_tracks, bool turns, int definition, size_t *size)   // namecheck: ok tlook_ is this file's prefix; the parameters are the file's long-standing names
{
    bool scoped = tlook_scoped(c) && tlook_scr_binds();
    size_t shared = __alignof__(look_entry_t), turn = (turns ? sizeof(tlook_turn_t) : 0) + (scoped ? sizeof(repeat_scope_t) : 0);
    size_t at_own = (sizeof(tlook_t) + turn + shared - 1) & ~(shared - 1);
    size_t bytes = at_own + sizeof(look_track_t) * n_own_tracks + tlook_own_bytes(definition >= 0);
    int hole = tlook_hole();
    tlook_t *l = tlook_room(hole) ? lumilang_malloc(bytes) : NULL;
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

/* A track for each property in `own_rows`, at the record's own paint; one a record cannot draw is logged and counted. */
/* @cost O(tracks) per node; tracks <= LP__N; bounded: tlook_field() looks up an arc's block only, one search of the hosts */
static void tlook_own_tracks_make(ctx_t *c, tlook_t *l, tree_node_t *r, const uint8_t *own_rows, uint8_t n_own_tracks, uint16_t kind, uint16_t document)   // namecheck: ok tlook_ is this file's prefix; the parameters are the file's long-standing names
{
    look_track_t *track = tlook_own_tracks(l);
    for (uint8_t i = 0; i < n_own_tracks; i++) {
        uint16_t bit = (uint16_t) (1u << own_rows[i]);
        track[i] = (look_track_t) { .owner = -1, .lp = own_rows[i], .base = tlook_field(r, own_rows[i]),
                                    .flags = (uint8_t) ((kind & bit ? LT_KIND : 0) | (kind & document & bit ? LT_SHARED : 0)) };
        if (own_rows[i] == LP_OPA) {
            track[i].base.num = l->opa;
            s_tree.fades |= TREE_FADES;
        }
        if (own_rows[i] < LP_ROTATE || own_rows[i] >= LP__DOC || l->turns || (own_rows[i] == LP_ROTATE && TK_SHAPE_KIND(r->kind))) continue;   /* an image turns and scales by its own transform (tlook_turn_put), a shape turns through its points */
        if (own_rows[i] == LP_SCALE && LUMILANG_LOOK_SCALE) {
            s_tree.fades |= TREE_FADES | TREE_SCALES;   /* another record's scale draws through a layer (tree_draw_layered()) */
            s_layer_dirty = true;   /* a rebuild's carried scale moves no track: the guard reads the new records */
            continue;
        }
        LUMILOG(W, 198, "tree POC: a look's %s is not drawn from records", !LUMILANG_LOOK_SCALE && own_rows[i] == LP_SCALE ? "scale" : "rotate");   /* scale: the part is left out, drawn unscaled @req UI-208 */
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
    bool running = false;
#if LUMILANG_TEST_COUNTERS
    uint32_t visits_before = s_look_visits;
#endif
    for (uint16_t i = 0; i < s_tree.n_look; i++) {
        tlook_t *l = s_tree.look[i];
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
        if (!moving && tlook_idle(l)) tlook_free(i);
    }
    for (uint8_t i = 0; LUMILANG_TIMED && s_tree.n_swap && i < TREE_LOOK_SWAPS; i++)
        if (s_tree.swap[i].on) running |= tlook_swap_frame(&s_tree.swap[i], now);
    s_tree.tl_running = running;
#if LUMILANG_TEST_COUNTERS
    s_look_frames += s_look_visits != visits_before;   /* a frame that ran a look, as look_draw() counts one */
#endif
    tlook_layer_guard();   /* after the frame's looks are written, before a band allocates their layers */
    return running;
}

#if LUMILANG_TEST_COUNTERS
/* Test-only: a block's bytes, as tlook_block() and tlook_share_take() size it. */
static size_t tlook_bytes(const tlook_t *l)
{
    const char *end = l->shares ? (const char *) tlook_share(l)->state + TLOOK_STATE_BYTES * l->n_own
                    : l->n_own ? (const char *) (tlook_own_sets(l) + l->n_own_sets) : (const char *) tlook_key(l);
    return (size_t) (end - (const char *) l);
}

/* Test-only: one live tree's look blocks into the counts, and their bytes. */
/* @cost O(looks) per call; test-only */
static size_t tlook_tree_debug(tree_t *tree, int *nodes, int *moving)
{
    size_t bytes = 0;
    tree_t *was = tree_enter(tree);
    for (uint16_t look_index = 0; look_index < s_tree.n_look; look_index++) {
        const tlook_t *look = s_tree.look[look_index];
        *moving += look->moving;
        bytes += tlook_bytes(look);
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
static bool tlook_turns(const tree_node_t *r, const uint8_t *own_rows, uint8_t n_own_tracks)   // namecheck: ok tlook_ is this file's prefix; the parameters are the file's long-standing names
{
    bool turns = false;
    for (uint8_t i = 0; r->kind == TK_IMAGE && i < n_own_tracks; i++) turns |= own_rows[i] == LP_ROTATE || own_rows[i] == LP_SCALE;
    if (!LUMILANG_IMAGE_TRANSFORM && turns) s_part_left_out = "image-transform";   /* the part is left out: the build is refused @req UI-208 */
    return turns && LUMILANG_IMAGE_TRANSFORM;
}

/* A block's document looks as lumilang_look.inc's carry keeps a node: entries, sets, tracks, key and signature. A built-in's
 * entries and the rows only it names are not carried: a rebuild starts them at the state the new records are in. */
/* @cost O(node_sets + entries + tracks) per call; as look_sig and tlook_share_take */
static look_node_t tlook_carried(tlook_t *l)
{
    const tlook_t *definition = l->shares ? tlook_share_take(l) : l;
    look_node_t n = { .entry = tlook_own_entries(definition) + l->kind_count, .set = tlook_own_sets(definition), .track = tlook_own_tracks(l),
                      .n = (uint8_t) (l->n_own - l->kind_count), .key = *tlook_key(l) };
    while (n.n_tracks < l->n_own_tracks && (n.track[n.n_tracks].flags & (LT_KIND | LT_SHARED)) != LT_KIND) n.n_tracks++;
    n.sig = look_sig(&n);
    return n;
}

/* `tree`'s document looks kept by key for the build that replaces it to take back (tlook_restore); a records build's
 * end drops what it left. */
/* @cost O(looks x (node_sets + tracks)) per call; as tlook_carried and look_carry_add */
static void tlook_carry_tree(tree_t *tree)
{
    if (!LUMILANG_TIMED) return;
    tree_t *was = tree_enter(tree);
    for (uint16_t i = 0; i < s_tree.n_look; i++) {
        if (s_tree.look[i]->n_own == s_tree.look[i]->kind_count || !*tlook_key(s_tree.look[i])) continue;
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
    if (l->n_own == l->kind_count) return;
    uint32_t key = c->record || c->keyed ? node_key(c, node, 0) | 1u : 0;
    *tlook_key(l) = key;
    if (!LUMILANG_TIMED || !s_n_carry || !key) return;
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
    if (!LUMILANG_TIMED || !(s_tree.marks & TREE_REVEALS) || !motion_reveals(lumiv_get(node, LUMIK_MOTION))) return (lumilang_motion_t) { 0 };
    return lumilang_motion_for(LUMILANG_MOTION_REVEAL, lumilang_theme_cfg()->display, 0);
}

/* Whether a record needs no look block: no document looks, its stated opacity whole, no reveal and no transition, and a built-in kind's looks off. */
static bool tlook_unneeded(const tree_node_t *record, lv_opa_t opa, lumilang_motion_t reveal, uint8_t ease_row)   // namecheck: ok tlook_ is this file's prefix; the parameters are the file's long-standing names
{
    /* a built-in at rest in its plain state is a pure function of its kind's rows and its state: nothing is kept until a state moves it (tlook_wake()) */
    bool control = record->kind == TK_BUTTON || record->kind == TK_SLIDER;
    return !s_n_scr_entry && opa >= LV_OPA_MAX && !reveal.ms && ease_row >= LP__N && !(control && (record->state & (TST_CHECKED | TST_DISABLED)));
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

/* The transitioned property's track moves on to a patched value: from what is drawn to the track's new base over the
 * transition's time, from where it stands. */
/* @cost O(looks) per patched value; as tlook_move */
static void tlook_ease(tlook_t *look, look_track_t *track, look_value_t shown)   // namecheck: ok tlook_ is this file's prefix
{
    track->tw_from = track->drawn = shown;
    track->tw_t0 = lv_tick_get();
    track->tw_ms = look->ease_ms;
    track->tw_curve = (uint8_t) look->ease_curve;
    track->tw_fin = 0;
    track->flags |= LT_TWEEN | LT_DRAWN;
    tlook_move(look);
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
    if (t && l->ease_ms && l->ease_row == LP_OPA && !(t->flags & LT_DRAWN)) tlook_ease(l, t, t->base);
    if (t) t->base.num = opa;
    tree_invalidate(r, 0);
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

/* The record's built-in looks, then its document's, into one block; a record that states an `opacity` or reveals gets one too. */
/* @cost O(classes x items x keys + sets + carry) per node; as tlook_scratch, tlook_turns and tlook_restore */
static void tlook_collect(ctx_t *c, tree_node_t *r, lumiv_t node)
{
    lv_opa_t opa = tlook_stated_opacity(c, node);
    tlook_scratch(c, r, node);
    lumilang_motion_t reveal = tlook_reveal_of(node);
    uint16_t ease_ms = 0;
    uint8_t ease_curve = 0, ease_row = tlook_transition(c, node, &ease_ms, &ease_curve);
    if (tlook_unneeded(r, opa, reveal, ease_row)) return;
    uint8_t kind_count = tlook_kind_entries(r);
    uint8_t own_rows[LP__N], n_own_tracks;
    uint16_t kind, document;
    n_own_tracks = tlook_own_names(own_rows, reveal.ms != 0, ease_row, &kind, &document);
    size_t bytes = 0;
    tlook_t *l = tlook_block(c, n_own_tracks, tlook_turns(r, own_rows, n_own_tracks), tlook_share_definition(c, r), &bytes);
    if (!l) return;
    l->rec = (uint16_t) (r - s_tree.n);
    tlook_slot(l);   /* ahead of tlook_restore(): a copy's tlook_share_take() finds itself by r->look */
    if (!s_tree_showing) s_tree.page = 0;   /* as tree_block_add */
    l->kind_count = kind_count;
    l->ease_ms = ease_ms;
    l->ease_row = ease_row & 15u;
    l->ease_curve = ease_curve & 7u;
    l->fresh = true;
    l->opa = opa;
    s_tree.fades |= opa < LV_OPA_MAX;
    tlook_own_tracks_make(c, l, r, own_rows, n_own_tracks, kind, document);
    tlook_restore(l, c, node);
    tlook_listen(r);
    if (reveal.ms) tlook_reveal(l, r, reveal);
    tlook_frames();   /* a snap owed to a forced frame is handed to it too */
    for (uint16_t entry_index = 0; entry_index < s_n_scr_entry; entry_index++)
        if (s_scr_entry[entry_index].cond == LC_BIND || s_scr_entry[entry_index].cond == LC_CHANGE) r->flags |= TF_DYN;
#if LUMILANG_TEST_COUNTERS
    if (getenv("TREE_TRACE")) fprintf(stderr, "@@TLOOKBYTES rec %u kind %u bytes %u entries %u/%u sets %u tracks %u\n", l->rec, r->kind, (unsigned) bytes,
                                      (unsigned) l->kind_count, l->n_own, (unsigned) s_n_scr_set, l->n_own_tracks);
#endif
}

/* The states a built-in's looks read: its own checked and disabled, and `pressed` while the press is on the record it goes
 * to: itself when it takes one (or is a scrolling button), else its nearest ancestor that does. The document's looks read
 * the record's control's states instead (tlook_look_states): a button in a card answers for the card. */
/* @cost O(depth) per call; depth <= LUMILANG_MAX_DEPTH */
static uint8_t tlook_kind_states(const tree_node_t *record)   // namecheck: ok tlook_ is this file's prefix
{
    uint8_t states = record->state & (TST_CHECKED | TST_DISABLED);
    if (s_tree.press < 0) return states;   /* no press, nothing pressed: no walk */
    for (const tree_node_t *at = record; at; at = at->parent == TREE_NONE ? NULL : &s_tree.n[at->parent])
        if (tree_answers(at) || (at->kind == TK_BUTTON && record_scrolls(at))) return (int) (at - s_tree.n) == s_tree.press ? states | TST_PRESSED : states;
    return states;
}

/* A patch always writes these fields: a radius, a text colour that is not an image's tint, and a fill with its opacity
 * where the record's classes state a `background-color` (`filled`), as patch_repaint() hands each to look_patched(). */
static bool tlook_patch_writes(const tree_node_t *r, uint8_t lp, bool filled)
{
    return lp == LP_RADIUS || (lp == LP_TEXT && r->kind != TK_IMAGE) || (filled && (lp == LP_BG || lp == LP_BG_OPA));
}

/* One field after a patch; see tlook_rebase(). */
/* @cost O(tracks + nodes x tracks) per field; as tlook_own_track and tlook_field_set */
static void tlook_rebase_field(tree_node_t *r, tlook_t *l, uint8_t lp, bool filled)
{
    look_track_t *over = tlook_own_track(l, lp);
    if (!over) return;
    bool looked = over->flags & LT_DRAWN;
    look_value_t field = tlook_field(r, lp), shows = looked ? over->drawn : field;
    if (looked && !tlook_patch_writes(r, lp, filled) && look_same(lp, field, shows)) return;
    look_value_t was = over->base;
    over->base = field;
    if (looked) tlook_field_set(r, over, shows);   /* the look over the patch, as look_patched() keeps it */
    else if (l->ease_ms && l->ease_row == lp && !l->fresh && !look_same(lp, was, field)) {
        tlook_field_set(r, over, was);   /* the glass still shows the old, which moves to the new */
        tlook_ease(l, over, was);
    }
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

/* After a record's document entries were read at `now`: a block new to the glass shows each property's owner at once;
 * else, where an entry turned, lumilang_look.inc finds the owners and the moves; the heartbeat runs what moves or waits out a `min`. */
/* @cost O(tracks x node_sets + entries) per call; as look_track_settle and tlook_own_write; bounded: tlook_own_put's shape and image terms reach the rotate and scale tracks only */
static void tlook_own_resolve(tlook_t *l, look_node_t *n, bool turned, uint32_t now)
{
    bool moving = false;
    for (uint8_t i = 0; (l->fresh || turned) && i < n->n_tracks; i++) {
        moving |= look_track_settle(n, &n->track[i], l->fresh && (!l->carried || (n->track[i].flags & (LT_KIND | LT_SHARED)) == LT_KIND), now);   /* snapped, as a node new to the glass; a carried one's document looks move on, a built-in's own rows start at their state */
        tlook_own_flush(l, n, &n->track[i]);
    }
    for (uint8_t entry_index = 0; entry_index < n->n; entry_index++) {   /* look_release()'s test inline */
        const look_entry_t *entry = &n->entry[entry_index];
        moving |= entry->holds && !entry->wants && !look_oneshot(entry);
    }
    if (moving) tlook_move(l);
}

/* A block's built-in rows stand at their owner's look at once, no move played: it is new to the glass. */
/* @cost O(tracks x node_sets + nodes x tracks) per call; as look_track_settle and tlook_own_write; bounded: the subtree walk runs on a text colour that moved */
static void tlook_snap(tlook_t *look)   // namecheck: ok tlook_ is this file's prefix
{
    if (!look->kind_count) return;
    look_node_t node = tlook_open(look);
    uint32_t now = lv_tick_get();
    for (uint8_t at = 0; at < node.n_tracks; at++) {
        if (!(node.track[at].flags & LT_KIND)) continue;
        look_track_settle(&node, &node.track[at], true, now);
        tlook_own_flush(look, &node, &node.track[at]);
    }
}

/* A built-in control that has no block, its states moved (a press on it, a patch of `checked` or `disabled`): the block its
 * looks move in, standing at the plain state it was drawn in. Heap lives only while a look is away from rest. */
/* @cost O(classes x items x keys + areas x areas) per wake; as tlook_block */
static void tlook_make(tree_node_t *record, bool fresh)   // namecheck: ok tlook_ is this file's prefix
{
    if (record_get_look(record)) return;
    ctx_t context = doc_ctx(s_tree.doc ? s_tree.doc : s_doc_owned, 0);   /* plain: a built-in kind reads no class */
    context.rep = &s_report_sink;
    s_n_scr_entry = s_n_scr_set = 0;
    uint8_t kind_count = tlook_kind_entries(record);
    uint8_t own_rows[LP__N];
    uint16_t kind, document;
    uint8_t n_own_tracks = tlook_own_names(own_rows, false, LP__N, &kind, &document);
    size_t bytes = 0;
    tlook_t *l = tlook_block(&context, n_own_tracks, false, -1, &bytes);
    if (l) {
        l->rec = (uint16_t) (record - s_tree.n);
        tlook_slot(l);
        l->kind_count = kind_count;
        l->opa = LV_OPA_COVER;
        l->fresh = fresh;   /* a toggle's: its next tlook_states() snaps it to the state it has now, the one it turns from */
        tlook_own_tracks_make(&context, l, record, own_rows, n_own_tracks, kind, document);
        tlook_frames();
    }
    look_stop();   /* the scratch the entries were made in */
}

/* A built-in's state moved: its block, if it has none. */
/* @cost O(classes x items x keys + areas x areas) per wake; as tlook_make */
static void tlook_wake(tree_node_t *record)   // namecheck: ok tlook_ is this file's prefix
{
    if (record->kind == TK_BUTTON || record->kind == TK_SLIDER) tlook_make(record, false);
}

/* The controls at or under `top` whose press now goes to `top`, woken (a block-less one takes the press look from the block). */
/* @cost O(subtree x (classes x items x keys + areas x areas)) per press change; as tlook_wake; bounded: only a control with no block wakes, once */
static void tlook_wake_under(uint16_t top)   // namecheck: ok tlook_ is this file's prefix
{
    for (uint16_t at = top;;) {
        tree_node_t *record = &s_tree.n[at];
        if (!record_get_look(record) && (record->kind == TK_BUTTON || record->kind == TK_SLIDER) && (tlook_kind_states(record) & TST_PRESSED)) tlook_wake(record);
        if (record->first != TREE_NONE) { at = record->first; continue; }
        while (at != top && s_tree.n[at].next == TREE_NONE) at = s_tree.n[at].parent;
        if (at == top) return;
        at = s_tree.n[at].next;
    }
}

/* Whether a block's built-in entries already hold what `kind_states` asks: nothing to move. A copy that shares entries is read through tlook_open(). */
/* @cost O(entries) per call; entries <= LOOK_KIND_ENTRY_MAX */
static bool tlook_kind_same(const tlook_t *block, uint8_t kind_states)   // namecheck: ok tlook_ is this file's prefix
{
    if (block->shares) return false;
    const look_entry_t *entry = tlook_own_entries(block);
    for (uint8_t at = 0; at < block->kind_count; at++)
        if (entry[at].holds != ((kind_states & entry[at].state) != 0)) return false;
    return true;
}

/* One block's entries against the states it is in: a built-in's own, a document's only when its states `moved`; a fresh block's
 * built-in entries stand there, its document entries stood in tlook_binds(). */
/* @cost O(entries x tracks x node_sets) per block; as look_want and look_track_settle; bounded: entries <= LOOK_NODE_ENTRIES */
static void tlook_block_states(tlook_t *l, uint8_t states, bool moved, uint32_t now)   // namecheck: ok tlook_ is this file's prefix; the parameters are the file's long-standing names
{
    look_node_t n = tlook_open(l);
    n.states = states;
    uint8_t kind_states = l->kind_count ? tlook_kind_states(&s_tree.n[l->rec]) : 0;
    bool any = false;
    for (uint8_t k = 0; k < n.n; k++) {   /* as look_state_moved() reads them */
        look_entry_t *en = &n.entry[k];
        if (en->kind && l->fresh) en->holds = en->wants = (kind_states & en->state) != 0;
        else if (en->kind) any |= look_want(&n, en, (kind_states & en->state) != 0, now);
        else if (l->fresh || !moved) continue;
        else if (en->cond == LC_STATE) any |= look_want(&n, en, (states & en->state) != 0, now);
        else if (en->cond == LC_BIND) any |= look_want(&n, en, tlook_state_holds(l, &n, en), now);
    }
    if (l->fresh || moved || any) tlook_own_resolve(l, &n, any, now);
}

/* Every record's state entries against its states now (a press, a patch of disabled or checked, tree_state_set()). */
/* @cost O(looks x entries x tracks x node_sets) per call; looks = records with a look block, as tlook_block_states */
static void tlook_states(uint32_t now)
{
    for (uint16_t i = 0; i < s_tree.n_look; i++) {
        tlook_t *l = s_tree.look[i];
        uint8_t states = l->n_own > l->kind_count ? tlook_look_states(&s_tree.n[l->rec]) : 0;   /* only a document's entries read them */
        bool moved = states != l->states;
        if (l->n_own && (l->fresh || moved || (l->kind_count && !tlook_kind_same(l, tlook_kind_states(&s_tree.n[l->rec]))))) tlook_block_states(l, states, moved, now);
        l->states = states;
        l->fresh = l->carried = false;
        if (tlook_idle(l)) tlook_free(i);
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
        if (l->n_own == l->kind_count || tlook_control(&s_tree.n[l->rec]) != pressed) continue;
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
            if (en->kind) continue;   /* a built-in's stand in tlook_states() */
            if ((en->cond == LC_BIND && en->names_state) || (l->fresh && en->cond == LC_STATE)) n.states = tlook_look_states(r);   /* live: this pass may have moved the record's state before tlook_states() */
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

/* Whether block `at` goes with a cut of the records from `from` on: its record does, or no longer points at it. */
static bool tlook_goes(uint16_t at, uint16_t from)   // namecheck: ok tlook_ is this file's prefix
{
    const tlook_t *look = s_tree.look[at];
    return look != &s_freed_look && (look->rec >= from || record_get_look(&s_tree.n[look->rec]) != at + 1);
}

/* The looks of the records from `from` on freed, wherever their slots lie (tlook_make() adds one at rest, to any
 * record); first, a definition that stays takes back its state from a copy that goes. @req SEC-28 */
/* @cost O(looks x entries) per cut; as tlook_share_take */
static void tlook_cut(uint16_t from)   // namecheck: ok tlook_ is this file's prefix
{
    for (uint16_t at = 0; at < s_tree.n_look; at++) {
        tlook_t *look = s_tree.look[at];
        if (look->shares && look->n_own_sets && !tlook_goes(at, from) && tlook_goes(tlook_share(look)->link, from)) tlook_share_take(look);
    }
    for (uint16_t at = 0; at < s_tree.n_look; at++) {
        if (!tlook_goes(at, from)) continue;
        free(s_tree.look[at]);
        s_tree.look[at] = &s_freed_look;
    }
    tlook_trim();
}

/* The text a swap will land, copied; NULL where none is due (a local write shows at once, a theme without motion) or without memory. */
static char *tlook_swap_copy(const char *shown)
{
    size_t bytes = strlen(shown) + 1;
    char *own = LUMILANG_TIMED && !s_local_pass && trig_state_motion().ms > 1 ? lumilang_malloc(bytes) : NULL;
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
    if (rec >= 0) tlook_wake_under((uint16_t) rec);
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
