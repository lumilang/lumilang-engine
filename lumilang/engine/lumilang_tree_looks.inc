/* POC, not for merge. The record path, looks: what a state or a condition changes about a record's paint, and the
 * move between two looks on LumiLang's own clock. Included twice by lumilang_tree.inc: the types (TREE_LOOKS_TYPES) ahead of
 * the tree's state, the code after paint. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

#ifdef TREE_LOOKS_TYPES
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
#else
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

/* @cost O(looks) per move; as tree_timer_run */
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
#endif
