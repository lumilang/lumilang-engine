#pragma once
/* A node's `while` looks, layered in list order, and its `on` motions (SPEC.md section 9). A part of lumilang.c. @req UI-66 @lumilang-cap while */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

#define LOOK_NODE_ENTRIES 32      /* a node's classes' entries and its own; the schema's while maxItems is 16 */

enum { LP_BG, LP_BG_OPA, LP_TEXT, LP_TINT, LP_BORDER, LP_RADIUS, LP_OPA, LP_ARC, LP_TRACK, LP_ROTATE, LP_SCALE, LP__N };
enum { LC_STATE, LC_BIND, LC_TAP, LC_HOLD, LC_CHANGE };   /* what an entry's condition is */
enum { LE_IDLE, LE_ON, LE_DONE };                         /* a timeline: off, running, a count played out and held */

static const struct { unsigned char key; lv_style_prop_t prop; lv_part_t part; bool colour; } LOOK_OF[LP__N] = {
    [LP_BG]     = { LUMIK_BACKGROUND_COLOR,   LV_STYLE_BG_COLOR,           LV_PART_MAIN,      true },
    [LP_BG_OPA] = { LUMIK_BACKGROUND_OPACITY, LV_STYLE_BG_OPA,             LV_PART_MAIN,      false },
    [LP_TEXT]   = { LUMIK_COLOR,              LV_STYLE_TEXT_COLOR,         LV_PART_MAIN,      true },
    [LP_TINT]   = { LUMIK_TINT,               LV_STYLE_IMAGE_RECOLOR,      LV_PART_MAIN,      true },
    [LP_BORDER] = { LUMIK_BORDER_COLOR,       LV_STYLE_BORDER_COLOR,       LV_PART_MAIN,      true },
    [LP_RADIUS] = { LUMIK_BORDER_RADIUS,      LV_STYLE_RADIUS,             LV_PART_MAIN,      false },
    [LP_OPA]    = { LUMIK_OPACITY,            LV_STYLE_OPA,                LV_PART_MAIN,      false },
    [LP_ARC]    = { LUMIK_ARC_COLOR,          LV_STYLE_ARC_COLOR,          LV_PART_INDICATOR, true },
    [LP_TRACK]  = { LUMIK_TRACK_COLOR,        LV_STYLE_ARC_COLOR,          LV_PART_MAIN,      true },
    [LP_ROTATE] = { LUMIK_ROTATE,             LV_STYLE_TRANSFORM_ROTATION, LV_PART_MAIN,      false },
    [LP_SCALE]  = { LUMIK_SCALE,              LV_STYLE_TRANSFORM_SCALE_X,  LV_PART_MAIN,      false },
};

/* One property an entry sets: its look, and the pass or the move that takes it there. */
typedef struct {
    lv_style_value_t to, from;
    uint32_t u0;                  /* a loop's phase in this property's own cycle, as its entry last stood */
    uint16_t ms_in, ms_out, ms_pass;  /* entering on top, leaving, one pass: 0 snaps and holds `to` */
    uint16_t back_ms;             /* how long its move back takes, set when its entry drops */
    uint8_t lp, curve;
    bool from_given, split;       /* split: `duration` [in, out] times its move back too */
} look_set_t;

/* A repeating entry's passes: a count `u` ms into them, counted from `t0`; kept across a rebuild. */
typedef struct {
    uint32_t t0, u0;
    uint8_t phase;
} look_time_t;

/* One entry of a node; its scope and instance are its node's (look_scope()). */
typedef struct {
    lumiv_t en;                      /* re-read after a patch, in its node's scope */
    uint16_t ms, min;             /* the entry's own pass; the least it stays once on (`min`) */
    uint16_t first_set;
    int16_t repeat;               /* 0: held; N passes; -1 until it drops */
    union {
        struct {
            lv_state_t state;     /* LC_STATE */
            uint32_t since;       /* LC_STATE, LC_BIND: when it last came on */
        };
        uint32_t last[2];         /* LC_CHANGE: the value last seen, a double's bits copied in and out: no 8-byte alignment */
    };
    uint8_t cond, dir, n_sets;
    bool alternate : 1, holds : 1, has_last : 1, wants : 1, split : 1;   /* wants: the condition itself; holds: the entry, kept on through `min` */
    uint8_t keys;                 /* what its last restate read, as lumip_entry_t's (UI-57) */
    look_time_t tl;
} look_entry_t;

/* The scope and instance a node's entries are read in: one for all of them, as look_collect() reads one ctx. */
typedef struct {
    uint16_t fs;
    repeat_scope_t rs;
} look_scope_t;

/* One property a node's looks name: its own look, what is drawn, and a move in flight. */
typedef struct {
    lv_style_value_t base, drawn, tw_from;
#if !LUMILANG_RECORDS
    lv_style_value_t paint;       /* LT_OWN: the node's own local paint at rest, which a look's write covers; a records build builds no object */
#endif
    uint32_t tw_t0;
    uint16_t tw_ms;
    int8_t owner;                 /* the entry that has it, -1 none */
    uint8_t lp, tw_curve, flags;
    uint8_t tw_fin;               /* 1 + the entry whose pass this move finishes, 0 none: it ends on that pass's end (UI-67) */
} look_track_t;

enum { LT_DRAWN = 1, LT_TWEEN = 2, LT_HELD = 4, LT_EXACT = 8, LT_OWN = 16, LT_AWAY = 32 };   /* LT_HELD: `drawn` is what the glass showed before a rebuild; LT_OWN: `paint` holds the node's own; LT_AWAY: a transform off its identity */

/* One node with looks, freed with its widget: one block holds its entries, sets and tracks. */
typedef struct look_node_s {
    struct look_node_s *next, *next_moving, *next_pending, *next_ctl;   /* next_ctl: the next node reading the same control */
    lv_obj_t *obj, *control;      /* the control: the nearest tappable, itself or an ancestor */
    line_draw_t *shape;           /* a polygon or line turns through its points */
    look_entry_t *entry;
    look_set_t *set;
    look_track_t *track;
    uint32_t key;                 /* 0: not carried across a rebuild */
    uint32_t sig;                 /* its looks: each entry's node, condition and properties - a carry matches it too */
    lv_state_t exact;             /* the state the looks are also written under, to beat its selectors */
    uint8_t n, n_tracks;
    bool image, arc, pivoted, image_fit_saved, image_sized, moving, pending, snap, own_state, in_ctl;   /* own_state: an item's or a sheet's, read when it is built */
    bool layered, unlayered, unlayered_was;   /* a look can draw it through a transform layer; that layer did not fit, so it is drawn as it is */
    uint8_t image_align;
    uint32_t layer_need;          /* the layer's pool bytes at the last check */
#if !LUMILANG_RECORDS
    look_scope_t scope;           /* a record's is its block's (lumilang_tree_looks.inc tlook_scope()) */
#endif
} look_node_t;

static look_node_t *s_looks, *s_moving, *s_pending;
#if LUMILANG_RECORDS
static void (*s_look_record_put)(look_track_t *track, lv_style_value_t value, bool settled);   /* set while a record's looks run: a look is written to the record, `settled` its own look given back (lumilang_tree_looks.inc) */
static bool (*s_look_record_state)(lv_state_t state);                             /* and its states are the record's */
static look_scope_t (*s_look_record_scope)(void);                                /* and its entries' scope; set with its first block */
#endif
static bool s_layer_said, s_layer_dirty;
static size_t s_look_bytes;                   /* every node's block: the looks' heap */
#if LUMILANG_TEST_COUNTERS
static uint32_t s_look_frames, s_look_visits;   /* test-only: frames drawn, and the nodes they visited */
#endif
/* The recorded screen's nodes as they stood before a rebuild, by key, until its first frames. */
static look_node_t **s_carry;
static uint16_t s_n_carry;
static bool s_look_gone;   /* the tracked screen went with no build after it: its widgets carry nothing */

static bool look_animates(void)
{
    return trig_state_motion().ms != 0;
}

static bool look_oneshot(const look_entry_t *en)
{
    return en->cond == LC_TAP || en->cond == LC_HOLD || en->cond == LC_CHANGE;
}

/* An entry kept on through `min`, its condition gone: the heartbeat lets it go (look_release()). */
static bool look_waits(const look_entry_t *entry)
{
    return entry->holds && !entry->wants && !look_oneshot(entry);
}

/* ----------------------------------------------------------- timeline --- */

/* One pass of a property, and how long its passes run in all: -1 until the condition drops. */
static uint32_t look_pass(const look_entry_t *en, const look_set_t *s)
{
    return (uint32_t) (s->ms_pass ? s->ms_pass : 1u) * (en->alternate ? 2u : 1u);
}

static uint32_t look_span(const look_entry_t *en, const look_set_t *s)
{
    if (!s->ms_pass) return 0;   /* it snaps: no passes of its own */
    return en->repeat < 0 ? UINT32_MAX : look_pass(en, s) * (uint32_t) en->repeat;
}

/* One cycle of a property's own passes: a pass, or there and back. */
static uint32_t look_cycle(const look_entry_t *en, const look_set_t *s)
{
    return (uint32_t) s->ms_pass * (en->alternate ? 2u : 1u);
}

/* The longest of an entry's properties' spans: when the whole entry has played out. */
/* @cost O(sets) per call; sets <= LP__N, the properties an entry names */
static uint32_t look_entry_span(const look_node_t *n, const look_entry_t *en)
{
    uint32_t hi = 0;
    for (uint8_t i = 0; i < en->n_sets; i++) {
        uint32_t s = look_span(en, &n->set[en->first_set + i]);
        if (s > hi) hi = s;
    }
    return hi;
}

/* A timeline's position at `now`: a loop by its phase in one cycle, so time never wraps it. */
/* @cost O(sets) per call; as look_entry_span */
static uint32_t look_u(const look_node_t *n, const look_entry_t *en, uint32_t now)
{
    const look_time_t *t = &en->tl;
    if (t->phase == LE_DONE) return look_entry_span(n, en);
    if (t->phase != LE_ON) return t->u0;
    uint32_t e = now - t->t0, hi = look_entry_span(n, en);
    return en->repeat < 0 ? t->u0 + e : (hi - t->u0 <= e ? hi : t->u0 + e);
}

/* Where property `s` is in its passes at `now`: a loop by its own phase in its own cycle, a count by its entry's time. */
/* @cost O(sets) per call; as look_u */
static uint32_t look_su(const look_node_t *n, const look_entry_t *en, const look_set_t *s, uint32_t now)
{
    uint32_t cyc = look_cycle(en, s);
    if (en->repeat >= 0 || !cyc) return look_u(n, en, now);
    return en->tl.phase == LE_ON ? (s->u0 + (now - en->tl.t0) % cyc) % cyc : s->u0;
}

/* Where along from -> to one property is, `u` ms in; an overshoot passes either end. */
static int32_t look_frac(const look_entry_t *en, const look_set_t *s, uint32_t u)
{
    uint32_t ms = s->ms_pass ? s->ms_pass : 1u, hi = look_span(en, s), k, r;
    if (en->repeat > 0 && u >= hi) {
        k = hi / ms - 1;
        r = ms;
    } else {
        uint32_t cycle = ms * 2u;
        u %= en->alternate ? cycle : ms;
        k = u / ms;
        r = u % ms;
    }
    int32_t p = trig_curve(s->curve, r, ms);
    return (!en->alternate || !(k & 1)) ? p : TRIG_SPAN - p;
}

static lv_style_value_t look_mix(uint8_t lp, lv_style_value_t a, lv_style_value_t b, int32_t p)
{
    lv_style_value_t v;
    if (LOOK_OF[lp].colour) {
        int32_t m = p * 255 / TRIG_SPAN;
        v.color = lv_color_mix(b.color, a.color, (uint8_t) (m < 0 ? 0 : m > 255 ? 255 : m));
        return v;
    }
    int32_t gap = b.num - a.num;   /* hazard: exact while b - a fits int32 (look_value()'s clamps) and |p| < 2^21 (a curve's) */
    v.num = (int32_t) ((uint32_t) a.num + (uint32_t) (gap / TRIG_SPAN) * (uint32_t) p + (uint32_t) (gap % TRIG_SPAN * p / TRIG_SPAN));
    if (LOOK_OF[lp].prop == LV_STYLE_BG_OPA || LOOK_OF[lp].prop == LV_STYLE_OPA) v.num = v.num < 0 ? 0 : v.num > 255 ? 255 : v.num;
    else if (lp != LP_ROTATE && v.num < 0) v.num = 0;
    return v;
}

static bool look_same(uint8_t lp, lv_style_value_t a, lv_style_value_t b)
{
    return LOOK_OF[lp].colour ? lv_color_eq(a.color, b.color) : a.num == b.num;
}

/* ------------------------------------------------------------ resolve --- */

/* @cost O(sets) per call; sets <= LP__N */
static const look_set_t *look_set_of(const look_node_t *n, const look_entry_t *en, uint8_t lp)
{
    for (uint8_t i = 0; i < en->n_sets; i++)
        if (n->set[en->first_set + i].lp == lp) return &n->set[en->first_set + i];
    return NULL;
}

/* An entry takes part while its condition holds, and a one-shot while it plays. */
static bool look_active(const look_entry_t *en)
{
    return look_oneshot(en) ? en->tl.phase == LE_ON : en->holds;
}

/* The topmost active entry of `n` below `below` that names `lp`, or -1. */
/* @cost O(node_sets) per call; node_sets = a node's sets over all its entries (<= LOOK_NODE_ENTRIES x LP__N); bounded: look_set_of runs only on active entries, whose sets sum to at most node_sets */
static int look_owner_below(const look_node_t *n, uint8_t lp, int below)
{
    for (int i = below - 1; i >= 0; i--)
        if (look_active(&n->entry[i]) && look_set_of(n, &n->entry[i], lp)) return i;
    return -1;
}

/* @cost O(tracks) per call; tracks <= LP__N, the properties a node names */
static look_track_t *look_track(look_node_t *n, uint8_t lp)
{
    for (uint8_t i = 0; i < n->n_tracks; i++)
        if (n->track[i].lp == lp) return &n->track[i];
    return NULL;
}

/* The look `lp` settles to under entry `i` and down, at `now`: its `to`, a pass, or the node's own. */
/* @cost O(node_sets + tracks) per call; each recursion level starts below the owner look_owner_below found, so the walk scans every entry once */
static lv_style_value_t look_target(look_node_t *n, uint8_t lp, int i, uint32_t now)
{
    if (i < 0) return look_track(n, lp)->base;
    const look_entry_t *en = &n->entry[i];
    const look_set_t *s = look_set_of(n, en, lp);
    if (!en->repeat || !s->ms_pass) return s->to;   /* held, or a duration of 0: it snaps and holds `to` */
    lv_style_value_t from = s->from_given ? s->from : look_target(n, lp, look_owner_below(n, lp, i), now);
    /* A class that does not animate: a count shows its end; a loop is not drawn. */
    if (!look_animates()) return en->repeat > 0 ? look_mix(lp, from, s->to, look_frac(en, s, look_span(en, s))) : from;
    return look_mix(lp, from, s->to, look_frac(en, s, look_su(n, en, s, now)));
}

/* ------------------------------------------------------------- glass --- */

/* The states a touch passes through; checked and disabled are the node's own, and stay. */
#ifdef LUMILANG_LVGL_MOCK
#define LOOK_TRANSIENT (LV_STATE_PRESSED | LV_STATE_FOCUSED)
#else
#define LOOK_TRANSIENT (LV_STATE_PRESSED | LV_STATE_FOCUSED | LV_STATE_FOCUS_KEY | LV_STATE_HOVERED | LV_STATE_EDITED | LV_STATE_SCROLLED)
#endif

/* A style as it resolves at rest in the widget's own state: never a pressed surface, but a checked or disabled one. */
static lv_style_value_t look_rest_prop(lv_obj_t *o, lv_part_t part, lv_style_prop_t prop)
{
#ifdef LUMILANG_LVGL_MOCK
    return lv_obj_get_style_prop(o, part, prop);
#else
    lv_state_t was = o->state;
    o->state = (lv_state_t) (was & ~LOOK_TRANSIENT);
    lv_style_value_t v = lv_obj_get_style_prop(o, part, prop);
    o->state = was;
    return v;
#endif
}

/* A track's own local paint (LT_OWN): a records build builds no object, so its tracks keep none. */
static lv_style_value_t look_own_paint(const look_track_t *t)
{
#if LUMILANG_RECORDS
    return t->base;
#else
    return t->paint;
#endif
}

/* The node's own look for `lp` as the glass shows it at rest in its own state - a checked paint when checked - and,
   in `t`, its local paint at rest, which a look's write at rest covers. Read before any look is written. */
static void look_read_base(look_node_t *n, look_track_t *t)
{
    lv_style_value_t v = { 0 };
    t->flags &= (uint8_t) ~LT_OWN;
    if (t->lp == LP_ROTATE && n->shape) {                 /* the turn added to the shape's own */
        t->base = v;
        return;
    }
    if (n->image && (t->lp == LP_ROTATE || t->lp == LP_SCALE)) {
        t->base.num = t->lp == LP_ROTATE ? picture_rotation(n->obj) : LV_SCALE_NONE;   /* a scale is of its fitted size */
        return;
    }
#if !LUMILANG_RECORDS
    if (lv_obj_get_local_style_prop(n->obj, LOOK_OF[t->lp].prop, &t->paint, LOOK_OF[t->lp].part) == LV_STYLE_RES_FOUND)
        t->flags |= LT_OWN;
#endif
    t->base = look_rest_prop(n->obj, LOOK_OF[t->lp].part, LOOK_OF[t->lp].prop);
}

/* A freed image's fit, of LV_SCALE_NONE on each axis: what its `fit` drew it at in its box. */
static void look_image_fit(const look_node_t *n, int32_t w, int32_t h, int32_t iw, int32_t ih, int32_t *fx, int32_t *fy)
{
    int32_t sx = w * LV_SCALE_NONE / iw, sy = h * LV_SCALE_NONE / ih;
    switch (n->image_align) {
    case LV_IMAGE_ALIGN_STRETCH: *fx = sx; *fy = sy; break;
    case LV_IMAGE_ALIGN_COVER: *fx = *fy = LV_MAX(sx, sy); break;
    case LV_IMAGE_ALIGN_CONTAIN: *fx = *fy = LV_MIN(sx, sy); break;
    default: *fx = *fy = LV_SCALE_NONE; break;
    }
}

/* A freed image drawn as its fit drew it, times `scale` (of LV_SCALE_NONE) and a fade's dip, turned as it is, its
 * source's centre on its box's centre. LVGL's pivot is a whole source pixel, so the offset carries the half pixel
 * it misses, turned and scaled - on a small icon fitted large that half pixel is several on the glass. */
/* @cost O(slots) per call; slots as trig_dip_of */
static void look_image_place(look_node_t *n, int32_t scale)
{
    lv_obj_t *object = n->obj;
    int32_t width = lv_obj_get_width(object), height = lv_obj_get_height(object);
    int32_t source_width = picture_source_width(object), source_height = picture_source_height(object);
    if (width <= 0 || height <= 0 || source_width <= 0 || source_height <= 0) return;   /* placed once it is laid out (look_image_resized) */
    int32_t fit_x, fit_y;
    look_image_fit(n, width, height, source_width, source_height, &fit_x, &fit_y);
    /* where the fit drew the source's centre: LVGL's own offset, then the centre pixel scaled from the corner */
    double centre_x = (width - source_width * fit_x / LV_SCALE_NONE) / 2 + (source_width - 1) / 2.0 * fit_x / LV_SCALE_NONE;
    double centre_y = (height - source_height * fit_y / LV_SCALE_NONE) / 2 + (source_height - 1) / 2.0 * fit_y / LV_SCALE_NONE;
    int64_t dipped = (int64_t) scale * trig_dip_of(object) / LV_SCALE_NONE;   // namecheck: ok trig_ is lumilang_trigger.inc's prefix, renamed with that file
    fit_x = (int32_t) (dipped * fit_x / LV_SCALE_NONE);
    fit_y = (int32_t) (dipped * fit_y / LV_SCALE_NONE);
    int32_t pivot_x = (source_width - 1) / 2, pivot_y = (source_height - 1) / 2;
    double missed_x = ((source_width - 1) / 2.0 - pivot_x) * fit_x / LV_SCALE_NONE;
    double missed_y = ((source_height - 1) / 2.0 - pivot_y) * fit_y / LV_SCALE_NONE;
    double angle = picture_rotation(object) / 10.0, cosine = fx_sin_d(angle + 90.0), sine = fx_sin_d(angle);
    picture_set_pivot(object, pivot_x, pivot_y);
    picture_set_scale_x(object, fit_x);
    picture_set_scale_y(object, fit_y);
    picture_set_offset_x(object, (int32_t) lround(centre_x - pivot_x - (missed_x * cosine - missed_y * sine)));
    picture_set_offset_y(object, (int32_t) lround(centre_y - pivot_y - (missed_x * sine + missed_y * cosine)));
}

/* @cost O(looks) per call; looks = nodes with a look, the s_looks list */
static look_node_t *look_node_of(lv_obj_t *o)
{
    for (look_node_t *n = s_looks; n; n = n->next)
        if (n->obj == o) return n;
    return NULL;
}

/* A freed image's box changed size: its fit and centre did too. */
/* @cost O(looks + tracks + slots) per size change; as look_scale_of and look_image_place */
static void look_image_resized(lv_event_t *e)
{
    look_node_t *n = look_node_of(lv_event_get_target_obj(e));
    if (n && n->image_fit_saved) look_image_place(n, look_scale_of(n->obj));
}

/* LVGL rotates or scales no fitted image: one that moves is freed of its fit and placed as it drew, until it settles. */
/* @cost O(looks + tracks + slots) per call; as look_scale_of and look_image_place */
static void look_image_free(look_node_t *n, bool free_it)
{
    if (!n->image || free_it == n->image_fit_saved) return;
    if (free_it) n->image_align = (uint8_t) picture_align(n->obj);
    picture_set_align(n->obj, free_it ? LV_IMAGE_ALIGN_TOP_LEFT : (lv_image_align_t) n->image_align);
    n->image_fit_saved = free_it;
    if (!free_it) {
        picture_set_offset_x(n->obj, 0);
        picture_set_offset_y(n->obj, 0);
        return;
    }
    if (!n->image_sized) lv_obj_add_event_cb(n->obj, look_image_resized, LV_EVENT_SIZE_CHANGED, NULL);
    n->image_sized = true;
    look_image_place(n, look_scale_of(n->obj));   /* a turn alone keeps the fitted size */
}

/* An image's scale: a freed one placed, one at rest scaled as LVGL takes it (a fitted one not at all). */
/* @cost O(looks + slots) per call; as look_node_of and look_image_place */
static void look_image_scale(lv_obj_t *o, int32_t scale)
{
    look_node_t *n = look_node_of(o);
    if (n && n->image_fit_saved) look_image_place(n, scale);
    else picture_set_scale(o, scale * trig_dip_of(o) / LV_SCALE_NONE);   // namecheck: ok trig_ is lumilang_trigger.inc's prefix, renamed with that file
}

static bool look_paints(lv_obj_t *o, lv_style_prop_t width, lv_style_prop_t opa)
{
    return (!width || lv_obj_get_style_prop(o, LV_PART_MAIN, width).num) && lv_obj_get_style_prop(o, LV_PART_MAIN, opa).num;
}

/* A label that paints nothing but its text, in a mode that neither moves nor shortens it. */
/* @cost O(bytes) per look check; as text_settle */
static bool look_text_only(lv_obj_t *o)
{
    if (!text_is(o) || lv_obj_get_child_count(o)) return false;
    int32_t width;
    return text_still(o, &width) && !look_paints(o, 0, LV_STYLE_BG_OPA) && !lv_obj_get_style_bg_image_src(o, LV_PART_MAIN)
           && !look_paints(o, LV_STYLE_BORDER_WIDTH, LV_STYLE_BORDER_OPA) && !look_paints(o, LV_STYLE_OUTLINE_WIDTH, LV_STYLE_OUTLINE_OPA)
           && !look_paints(o, LV_STYLE_SHADOW_WIDTH, LV_STYLE_SHADOW_OPA);
}

/* Where such a label draws its text: the longest line where its align puts it, widened as LVGL's ext draw size widens a
 * glyph, over its height. */
/* @cost O(bytes) per look area; as text_settle */
static void look_text_area(lv_obj_t *o, lv_area_t *a)
{
    int32_t text_width = text_settle(o).x;
    lv_obj_get_content_coords(o, a);
    int32_t width = lv_area_get_width(a);
    if (text_width < width) {
        lv_text_align_t align = lv_obj_calculate_style_text_align(o, LV_PART_MAIN, text_get(o));
        if (align == LV_TEXT_ALIGN_CENTER) a->x1 += (width - text_width) / 2;
        else if (align == LV_TEXT_ALIGN_RIGHT) a->x1 = a->x2 - text_width + 1;
        a->x2 = a->x1 + text_width - 1;
    }
    int32_t ext = lv_obj_get_ext_draw_size(o);
    int32_t m = lv_font_get_line_height(lv_obj_get_style_text_font(o, LV_PART_MAIN)) / 4 + 1
                + lv_obj_get_style_text_outline_stroke_width(o, LV_PART_MAIN);
    a->x1 = LV_MAX(a->x1 - m, o->coords.x1 - ext);
    a->x2 = LV_MIN(a->x2 + m, o->coords.x2 + ext);
    a->y1 = o->coords.y1 - ext;
    a->y2 = o->coords.y2 + ext;
}

static void look_local(lv_obj_t *o, uint8_t lp, const lv_style_value_t *v, lv_state_t st)
{
    if (v) lv_obj_set_local_style_prop(o, LOOK_OF[lp].prop, *v, LOOK_OF[lp].part | st);
    else lv_obj_remove_local_style_prop(o, LOOK_OF[lp].prop, LOOK_OF[lp].part | st);
}

/* LVGL repaints a widget's whole box for any style; a label's opacity or text colour repaints only its text. @req UI-92 */
/* @cost O(bytes) per look property set on a text; as look_text_area */
static void look_prop(lv_obj_t *o, uint8_t lp, const lv_style_value_t *v, lv_state_t st)
{
    lv_display_t *d = lv_obj_get_display(o);
    if ((lp == LP_OPA || lp == LP_TEXT) && d && lv_display_is_invalidation_enabled(d) && look_text_only(o)) {
        lv_area_t a;
        look_text_area(o, &a);
        lv_display_enable_invalidation(d, false);
        look_local(o, lp, v, st);
        lv_display_enable_invalidation(d, true);
        lv_obj_invalidate_area(o, &a);
        return;
    }
    look_local(o, lp, v, st);
}

/* @cost O(bytes) per call on a text; as look_prop */
static void look_style(lv_obj_t *o, uint8_t lp, lv_style_value_t v, lv_state_t st)
{
    look_prop(o, lp, &v, st);
    if (lp == LP_SCALE) lv_obj_set_local_style_prop(o, LV_STYLE_TRANSFORM_SCALE_Y, v, LOOK_OF[lp].part | st);
}

/* @cost O(bytes) per call on a text; as look_prop */
static void look_unstyle(lv_obj_t *o, uint8_t lp, lv_state_t st)
{
    look_prop(o, lp, NULL, st);
    if (lp == LP_SCALE) lv_obj_remove_local_style_prop(o, LV_STYLE_TRANSFORM_SCALE_Y, LOOK_OF[lp].part | st);
}

/* A colour look under a state: no state's recolour (the theme darkens a pressed button) over it while one is on. */
/* @cost O(tracks) per call; tracks <= LP__N */
static void look_filter(look_node_t *n)
{
    bool colour = false;
    for (uint8_t i = 0; i < n->n_tracks; i++) colour |= (n->track[i].flags & LT_EXACT) && LOOK_OF[n->track[i].lp].colour;
    if (colour) lv_obj_set_local_style_prop(n->obj, LV_STYLE_RECOLOR_OPA, (lv_style_value_t) { .num = LV_OPA_TRANSP },
                                            LV_PART_MAIN | n->exact);
    else if (n->exact != LV_STATE_DEFAULT) lv_obj_remove_local_style_prop(n->obj, LV_STYLE_RECOLOR_OPA, LV_PART_MAIN | n->exact);
}

/* A turn or a scale a shape or an image draws itself: through its points, or its own transform; false for a style. */
/* @cost O(ptx x instr + depth x surfs + looks + slots) per write; a shape as line_layout and line_repaint, an image as look_image_free */
static bool look_put_own(look_node_t *n, uint8_t lp, lv_style_value_t v, bool settled)
{
    if (lp == LP_ROTATE && n->shape) {
        int moved = 0;
        n->shape->spin = (float) v.num / 10.0f;
        line_layout(n->shape);
        line_was_t was;
        line_was_take(n->shape, &was);
        line_repaint(n->shape, &was, line_project(n->shape, n->shape->lay_w, n->shape->lay_h), &moved);
        return true;
    }
    if (!n->image || (lp != LP_ROTATE && lp != LP_SCALE)) return false;
    look_image_free(n, !settled);
    if (lp == LP_ROTATE) {
        picture_set_rotation(n->obj, v.num);
        if (n->image_fit_saved) look_image_place(n, look_scale_of(n->obj));
    } else {
        look_image_scale(n->obj, v.num);   /* a pick's fade dips it */
    }
    return true;
}

/* An image's `scale` look as drawn, of LV_SCALE_NONE: none when it has none. */
/* @cost O(looks + tracks) per call; bounded: look_track runs only on the one node whose widget is `o` */
static int32_t look_scale_of(lv_obj_t *o)
{
    for (look_node_t *n = s_looks; n; n = n->next) {
        look_track_t *t = n->obj == o ? look_track(n, LP_SCALE) : NULL;
        if (t && (t->flags & LT_DRAWN)) return t->drawn.num;
    }
    return LV_SCALE_NONE;
}

/* Whether `lp` draws `n` through a transform layer: a turn or a scale on neither an image nor a shape's points. */
static bool look_layer_lp(const look_node_t *n, uint8_t lp)
{
    if (lp == LP_SCALE) return !n->image;
    return lp == LP_ROTATE && !n->image && !n->shape;
}

static lv_style_value_t look_identity(uint8_t lp)
{
    return (lv_style_value_t) { .num = lp == LP_SCALE ? LV_SCALE_NONE : 0 };
}

/* A transform track's value to write: noted when it leaves or reaches its identity; its base while the node is unlayered. */
static lv_style_value_t look_layer_value(look_node_t *n, look_track_t *t, lv_style_value_t v)
{
    if (!look_layer_lp(n, t->lp)) return v;
    if ((v.num != look_identity(t->lp).num) != !!(t->flags & LT_AWAY)) {
        t->flags ^= LT_AWAY;
        s_layer_dirty = true;
    }
    return n->unlayered ? t->base : v;
}

/* A rotate or scale turns about the node's middle, set once. */
static void look_pivot_centre(look_node_t *node, uint8_t property)
{
    if ((property != LP_ROTATE && property != LP_SCALE) || node->pivoted) return;
    lv_obj_set_style_transform_pivot_x(node->obj, lv_pct(50), LV_PART_MAIN);
    lv_obj_set_style_transform_pivot_y(node->obj, lv_pct(50), LV_PART_MAIN);
    node->pivoted = true;
}

/* A look on the glass: at rest, and under the node's current state too, so no state selector (a native button's pressed surface) hides it. */
/* @cost O(ptx x instr + depth x surfs + looks + slots + bytes + tracks) per write; as look_put_own, look_style and look_filter */
static void look_put_object(look_node_t *node, look_track_t *track, lv_style_value_t value, bool settled)
{
    uint8_t property = track->lp;
    value = look_layer_value(node, track, value);
    if (look_put_own(node, property, value, settled)) return;
    look_pivot_centre(node, property);
    look_style(node->obj, property, value, LV_STATE_DEFAULT);
    if ((track->flags & LT_EXACT) && (settled || node->exact == LV_STATE_DEFAULT)) look_unstyle(node->obj, property, node->exact);
    if (!settled && node->exact != LV_STATE_DEFAULT) look_style(node->obj, property, value, node->exact);
    uint8_t was = track->flags;
    track->flags = (uint8_t) (settled || node->exact == LV_STATE_DEFAULT ? track->flags & ~LT_EXACT : track->flags | LT_EXACT);
    if (LOOK_OF[property].colour && (was ^ track->flags) & LT_EXACT) look_filter(node);
}

/* A look gone: the node as it was - its own local paint back, else the look's writes off it; an image's or shape's own turn and scale back. */
/* @cost O(ptx x instr + depth x surfs + looks + slots + bytes) per call; as look_put_object */
static void look_settle_object(look_node_t *node, look_track_t *track)
{
    bool own_draw = (node->image && (track->lp == LP_ROTATE || track->lp == LP_SCALE)) || (node->shape && track->lp == LP_ROTATE);
    if (own_draw || (track->flags & LT_OWN)) {
        look_put_object(node, track, own_draw ? track->base : look_own_paint(track), true);
        return;
    }
    look_unstyle(node->obj, track->lp, LV_STATE_DEFAULT);
    if (track->flags & LT_EXACT) look_unstyle(node->obj, track->lp, node->exact);
    track->flags &= (uint8_t) ~LT_EXACT;
    if (LOOK_OF[track->lp].colour) look_filter(node);
}

/* A look's frame written: to the record whose looks run, else to the node's object. */
/* @cost O(ptx x instr + depth x surfs + looks + slots + bytes + tracks) per write; as look_put_object */
static void look_put(look_node_t *node, look_track_t *track, lv_style_value_t value, bool settled)
{
#if LUMILANG_RECORDS
    if (s_look_record_put) { s_look_record_put(track, value, settled); return; }
#endif
    look_put_object(node, track, value, settled);
}

/* @cost O(ptx x instr + depth x surfs + looks + slots + bytes) per call; as look_settle_object */
static void look_settle(look_node_t *node, look_track_t *track)
{
#if LUMILANG_RECORDS
    if (s_look_record_put) { s_look_record_put(track, track->base, true); return; }
#endif
    look_settle_object(node, track);
}

/* What `t` shows at `now` under its owner, a move included; `*moving` whether it will move again. */
/* @cost O(node_sets) per call; as look_target */
static lv_style_value_t look_shows(look_node_t *n, const look_track_t *t, uint32_t now, bool *moving)
{
    lv_style_value_t v = look_target(n, t->lp, t->owner, now);
    *moving = false;
    if (t->owner >= 0 && look_animates()) {
        const look_entry_t *en = &n->entry[t->owner];
        *moving = en->repeat && en->tl.phase == LE_ON && look_set_of(n, en, t->lp)->ms_pass;
    }
    if ((t->flags & LT_TWEEN) && now - t->tw_t0 < t->tw_ms) {
        if (t->tw_fin && t->tw_fin <= n->n) v = look_set_of(n, &n->entry[t->tw_fin - 1], t->lp)->to;
        v = look_mix(t->lp, t->tw_from, v, trig_curve(t->tw_curve, now - t->tw_t0, t->tw_ms));
        *moving = true;
    }
    return v;
}

/* Whether `v` of `lp` draws nothing on `n`: an opacity LVGL skips (LV_OPA_MIN and under) on a widget LVGL draws. */
static bool look_unseen(const look_node_t *n, uint8_t lp, lv_style_value_t v)
{
#ifdef LUMILANG_LVGL_MOCK
    (void) n;
    (void) lp;
    (void) v;
    return false;
#else
    return (lp == LP_BG_OPA || lp == LP_OPA) && v.num <= LV_OPA_MIN && !n->shape && !draw_hooked(n->obj);
#endif
}

/* Whether the glass shows `a` and `b` of `lp` alike on `n`. */
static bool look_shown_same(const look_node_t *n, uint8_t lp, lv_style_value_t a, lv_style_value_t b)
{
    return look_same(lp, a, b) || (look_unseen(n, lp, a) && look_unseen(n, lp, b));
}

/* Whether `t`'s move, at `v` now, draws nothing more: on a curve that does not overshoot, to a look that holds still
 * and draws nothing either. */
/* @cost O(node_sets + tracks) per call; as look_target */
static bool look_move_unseen(look_node_t *n, const look_track_t *t, lv_style_value_t v, uint32_t now)
{
    return (t->flags & LT_TWEEN) && !t->tw_fin && t->tw_curve < LUMILANG_CURVE_OVERSHOOT && look_unseen(n, t->lp, v)
           && (t->owner < 0 || !n->entry[t->owner].repeat) && look_unseen(n, t->lp, look_target(n, t->lp, t->owner, now));
}

/* A property's frame at `now`; whether it still moves. Set only when the glass would show it differently from the last
 * one set; a move ends where it stops showing. */
/* @cost O(node_sets + ptx x instr + depth x surfs + looks + slots + bytes) per property per frame; as look_shows and look_put */
static bool look_frame(look_node_t *n, look_track_t *t, uint32_t now)
{
    bool moving;
    lv_style_value_t v = look_shows(n, t, now, &moving);
    if ((t->flags & LT_TWEEN) && now - t->tw_t0 >= t->tw_ms) {
        t->flags &= (uint8_t) ~LT_TWEEN;
        if (t->tw_fin && t->tw_fin <= n->n) ((look_set_t *) look_set_of(n, &n->entry[t->tw_fin - 1], t->lp))->u0 = 0;   /* its pass is done: on again starts a new one */
        t->tw_fin = 0;
    }
    if (look_move_unseen(n, t, v, now)) {
        t->flags &= (uint8_t) ~LT_TWEEN;
        v = look_shows(n, t, now, &moving);
    }
    if (t->owner < 0 && !(t->flags & LT_TWEEN)) {
        if (t->flags & LT_DRAWN) look_settle(n, t);
        t->flags &= (uint8_t) ~(LT_DRAWN | LT_HELD);
        return false;
    }
    if (!(t->flags & LT_DRAWN) || (t->flags & LT_HELD) || !look_shown_same(n, t->lp, v, t->drawn)) {   /* held: `drawn` is where the move began, not what the glass shows */
        look_put(n, t, v, false);
        t->drawn = v;
        t->flags = (uint8_t) ((t->flags | LT_DRAWN) & ~LT_HELD);
    }
    return moving;
}

/* Where a property is at `now`: what the glass shows, or showed before a rebuild made the widget again. */
/* @cost O(node_sets) per call; as look_shows */
static lv_style_value_t look_now(look_node_t *n, const look_track_t *t, uint32_t now)
{
    bool moving;
    return (t->flags & LT_HELD) ? t->drawn : look_shows(n, t, now, &moving);
}

/* How long a move to a new owner takes, and the set that times it: the entry arriving on top, else the one leaving; a move turning back takes the time it had run, so in and out stay symmetric. */
/* @cost O(sets) per call; as look_set_of */
static uint16_t look_move_ms(look_node_t *n, const look_track_t *t, int was, int now_owner, lv_style_value_t to, uint32_t now,
                             const look_set_t **by_set)
{
    const look_entry_t *by = now_owner > was ? &n->entry[now_owner] : was >= 0 ? &n->entry[was] : NULL;
    const look_set_t *s = by ? look_set_of(n, by, t->lp) : NULL;
    uint32_t ms = !s ? 0 : now_owner > was ? s->ms_in : by->repeat ? s->back_ms : s->ms_out;
    bool back = (t->flags & LT_TWEEN) && now - t->tw_t0 < t->tw_ms && look_same(t->lp, t->tw_from, to);
    if (back && now - t->tw_t0 < ms) ms = now - t->tw_t0;
    *by_set = s;
    return (uint16_t) ms;
}

static uint32_t look_pass_left(const look_set_t *s)
{
    uint32_t done = s->u0 % s->ms_pass;
    return s->ms_pass - done;
}

/* A one-way loop that drops has no way back: its move runs on to the end of its pass, over the time that had left (0: not one). @req UI-67 */
static uint16_t look_finish_ms(const look_node_t *n, int was, const look_set_t *s)
{
    const look_entry_t *en = &n->entry[was];
    return en->repeat >= 0 || en->alternate || !s->ms_pass ? 0 : (uint16_t) look_pass_left(s);
}

/* Entry `now_owner` has `t` now in place of `was`: a move from where it is. */
/* @cost O(node_sets) per owner change; as look_target */
static void look_retime(look_node_t *n, look_track_t *t, int was, int now_owner, uint32_t now)
{
    t->owner = (int8_t) was;
    lv_style_value_t from = look_now(n, t, now);
    t->owner = (int8_t) now_owner;
    lv_style_value_t to = look_target(n, t->lp, now_owner, now);
    const look_set_t *s;
    uint16_t ms = look_move_ms(n, t, was, now_owner, to, now, &s);
    uint16_t fin_ms = s && now_owner < was ? look_finish_ms(n, was, s) : 0;
    bool finish = fin_ms != 0;
    if (finish) ms = fin_ms;
    if (!ms || !s || !look_animates() || look_same(t->lp, from, finish ? s->to : to)) {
        t->flags &= (uint8_t) ~LT_TWEEN;
        t->tw_fin = 0;
        return;
    }
    t->tw_from = from;
    t->tw_t0 = now;
    t->tw_ms = ms;
    t->tw_curve = finish ? LUMILANG_CURVE_EASE_OUT : s->curve;
    t->tw_fin = finish ? (uint8_t) (was + 1) : 0;
    t->flags |= LT_TWEEN;
}

/* ----------------------------------------------------------- heartbeat --- */

/* @cost O(backdrops) per call; as bd_want */
static void look_move(look_node_t *n)
{
    if (n->moving) return;
    n->moving = true;
    n->next_moving = s_moving;
    s_moving = n;
    bd_want(n->obj);
    trig_run();
}

/* One track's owner found again and its frame at `now`: `snap` takes a new owner at once and drops a move in flight, else the change is retimed as a move; whether it still moves. */
/* @cost O(node_sets) per track; the write terms as look_frame; bounded: look_put's shape and image terms reach the rotate and scale tracks only */
static bool look_track_settle(look_node_t *node, look_track_t *track, bool snap, uint32_t now)
{
    int owner = look_owner_below(node, track->lp, node->n);
    if (owner != track->owner && snap) {
        track->owner = (int8_t) owner;
        track->flags &= (uint8_t) ~(LT_TWEEN | LT_HELD);
    } else if (owner != track->owner) {
        look_retime(node, track, track->owner, owner, now);
    }
    return look_frame(node, track, now);
}

/* After any entry's condition changed: each property's owner again, and a move where it changed; whether it moves. */
/* @cost O(tracks x node_sets) per condition change; the write terms as look_frame; bounded: look_put's shape and image terms reach the rotate and scale tracks only */
static bool look_resolve(look_node_t *n, uint32_t now)
{
    bool moving = false;
    for (uint8_t track_index = 0; track_index < n->n_tracks; track_index++) moving |= look_track_settle(n, &n->track[track_index], false, now);
    return moving;
}

/* How far apart two values are: a number's difference, a colour's largest channel difference. */
static int32_t look_gap(uint8_t lp, lv_style_value_t a, lv_style_value_t b)
{
    if (!LOOK_OF[lp].colour) return a.num > b.num ? a.num - b.num : b.num - a.num;
    uint32_t x = lv_color_to_u32(a.color), y = lv_color_to_u32(b.color);
    int32_t m = 0;
    for (int sh = 0; sh < 24; sh += 8) {
        int32_t d = (int32_t) ((x >> sh) & 0xFF) - (int32_t) ((y >> sh) & 0xFF);
        m = LV_MAX(m, d < 0 ? -d : d);
    }
    return m;
}

/* How long property `s` of entry `i` takes back to the look beneath once the entry drops: its pass's time for the distance it stands from that look, which an explicit `from` can make a whole pass at a pass's end. */
/* @cost O(node_sets) per call; as look_target */
static uint16_t look_back_ms(look_node_t *n, int i, const look_set_t *s, uint32_t now)
{
    if (!s->ms_pass) return s->ms_out;
    lv_style_value_t shows = look_target(n, s->lp, i, now), under = look_target(n, s->lp, look_owner_below(n, s->lp, i), now);
    lv_style_value_t from = s->from_given ? s->from : under;
    int32_t away = look_gap(s->lp, shows, under), span = LV_MAX(look_gap(s->lp, s->to, under), look_gap(s->lp, from, under));
    if (!away || !span) return 0;
    uint32_t ms = (uint32_t) (s->split ? s->ms_out : s->ms_pass) * (uint32_t) LV_MIN(away, span) / (uint32_t) span;
    return (uint16_t) LV_MAX(ms, 1u);
}

/* A repeating entry stops: each property's phase kept, its move back timed from where it stands. */
/* @cost O(sets x node_sets) per entry that drops; look_back_ms for each of its properties */
static void look_drop(look_node_t *n, look_entry_t *en, uint32_t now)
{
    int i = (int) (en - n->entry);
    for (uint8_t k = 0; k < en->n_sets; k++) {
        look_set_t *s = &n->set[en->first_set + k];
        s->back_ms = look_back_ms(n, i, s, now);
        if (en->repeat < 0) s->u0 = look_su(n, en, s, now);
    }
    en->tl = (look_time_t) { .t0 = now, .u0 = look_u(n, en, now), .phase = LE_IDLE };
}

/* A loop that comes on while its finish still runs takes up at the phase that finish has reached, so it goes on forward. @req UI-67 */
/* @cost O(tracks x sets) per entry that comes on; tracks and sets <= LP__N */
static void look_resume(look_node_t *n, look_entry_t *en, uint32_t now)
{
    look_track_t *end = n->track + n->n_tracks;
    for (look_track_t *t = n->track; t < end; t++) {
        if (t->tw_fin != (uint8_t) (en - n->entry) + 1 || !(t->flags & LT_TWEEN) || now - t->tw_t0 >= t->tw_ms) continue;
        look_set_t *s = (look_set_t *) look_set_of(n, en, t->lp);
        int32_t left = (int32_t) look_pass_left(s), along = trig_curve(t->tw_curve, now - t->tw_t0, t->tw_ms);
        s->u0 += (uint32_t) left * (uint32_t) (along / TRIG_SPAN) + (uint32_t) (left * (along % TRIG_SPAN) / TRIG_SPAN);
    }
}

#if LUMILANG_RECORDS
/* Records: an entry that comes on again with neither a finish of its own (look_resume()'s test) nor its way back
 * running starts its passes over, its phase counted from the tick its condition turned true, as a fresh build at that
 * state starts it (DEC-264); one back on mid-way goes on forward, its count kept (SPEC section 9, UI-67). */
/* @cost O(tracks + sets) per entry that comes on; tracks and sets <= LP__N */
static bool look_restarts(look_node_t *node, look_entry_t *entry, uint32_t now)
{
    for (const look_track_t *track = node->track; track < node->track + node->n_tracks; track++)
        if (track->tw_fin == (uint8_t) (entry - node->entry) + 1 && (track->flags & LT_TWEEN) && now - track->tw_t0 < track->tw_ms) return false;
    look_set_t *set = node->set + entry->first_set, *end = set + entry->n_sets;
    for (const look_set_t *pass = set; pass < end; pass++)
        if (now - entry->tl.t0 < pass->back_ms) return false;   /* look_drop() timed the way back from the entry's tl.t0 */
    for (; set < end; set++) set->u0 = 0;
    return true;
}
#endif

/* An entry's condition turned. On, its passes run from where they stopped; off, they stop and its properties move back from where they are. */
/* @cost O(sets x node_sets) per condition change; as look_drop */
static void look_turn(look_node_t *n, look_entry_t *en, bool on, uint32_t now)
{
    if (!en->repeat) {
        en->holds = on;
        return;
    }
    look_time_t *t = &en->tl;
    if (on && t->phase == LE_IDLE) {
        if (en->repeat < 0) look_resume(n, en, now);
        uint32_t hi = look_entry_span(n, en), u = t->u0;
#if LUMILANG_RECORDS
        if (look_restarts(n, en, now)) u = 0;
#endif
        *t = (look_time_t) { .t0 = now, .u0 = en->repeat > 0 && u >= hi ? hi : u, .phase = LE_ON };
        if (!look_animates() && en->repeat > 0) t->phase = LE_DONE;
    } else if (!on && t->phase != LE_IDLE) {
        look_drop(n, en, now);   /* read while the entry still holds: what it shows is what the move leaves from */
    }
    en->holds = on;
}

/* How long an entry stays on once it came on, however soon its condition drops: `min`, or its move in if longer. */
/* @cost O(sets) per call; sets <= LP__N */
static uint32_t look_min_ms(const look_node_t *n, const look_entry_t *en)
{
    uint32_t w = en->min;
    for (uint8_t k = 0; w && k < en->n_sets; k++) w = LV_MAX(w, n->set[en->first_set + k].ms_in);
    return look_animates() ? w : 0;
}

/* A `state` or data condition turned: the entry comes on at once, and goes once `min` has run (look_waits() till then); true when it turned now. */
/* @cost O(sets x node_sets) per condition read; as look_turn */
static bool look_want(look_node_t *n, look_entry_t *en, bool on, uint32_t now)
{
    en->wants = on;
    if (on == en->holds) return false;   /* back on inside `min`: it stays */
    if (on) en->since = now;
    else if (now - en->since < look_min_ms(n, en)) return false;
    look_turn(n, en, on, now);
    return true;
}

/* An entry kept on through `min`, its condition gone: true once it lets go at `now`; `*waits` while it has not. */
/* @cost O(sets x node_sets) per entry per frame; as look_turn */
static bool look_release(look_node_t *n, look_entry_t *en, uint32_t now, bool *waits)
{
    if (!en->holds || en->wants || look_oneshot(en)) return false;   /* not look_waits(): -Os calls that out of line, once per entry per frame */
    if (now - en->since < look_min_ms(n, en)) return *waits = true, false;
    look_turn(n, en, false, now);
    return true;
}

/* A running timeline at `now`: a count that played out is held; true where a one-shot ended. */
/* @cost O(tracks x node_sets + sets x sets) per entry per frame; a one-shot that ended walks look_target once per track, a loop calls look_su once per set */
static bool look_tick(look_node_t *n, look_entry_t *en, uint32_t now)
{
    look_time_t *t = &en->tl;
    if (!en->repeat || t->phase != LE_ON) return false;
    if (en->repeat < 0) {   /* a loop keeps each property's phase in its own cycle: time never wraps it */
        for (uint8_t k = 0; k < en->n_sets; k++) {
            look_set_t *s = &n->set[en->first_set + k];
            s->u0 = look_su(n, en, s, now);
        }
        t->t0 = now;
        return false;
    }
    if (look_u(n, en, now) < look_entry_span(n, en)) return false;
    if (!look_oneshot(en)) {
        t->phase = LE_DONE;
        return false;
    }
    for (uint8_t i = 0; i < n->n_tracks; i++) {   /* a one-shot played out: what it covered comes back from where it ended */
        look_track_t *tr = &n->track[i];
        if (tr->owner != (int8_t) (en - n->entry)) continue;
        tr->drawn = look_target(n, tr->lp, tr->owner, now);
        tr->flags |= LT_HELD;
    }
    t->phase = LE_IDLE;
    en->holds = false;
    return true;
}

/* A node's first frame, its styles on: its own look read, and each property's owner found - snapped for a new document, else moving from what the glass showed before the rebuild. */
/* @cost O(tracks x node_sets + backdrops) per node; the write terms as look_frame; bounded: look_put's shape and image terms reach the rotate and scale tracks only */
static void look_first_frame(look_node_t *n, uint32_t now)
{
    n->pending = false;
    if (n->shape && look_track(n, LP_ROTATE)) lv_obj_refresh_ext_draw_size(n->obj);   /* laid out now: a turn's draw area */
    n->exact = lv_obj_get_state(n->obj);
    bool moving = false;
    for (uint8_t i = 0; i < n->n_tracks; i++) {
        look_track_t *t = &n->track[i];
        look_read_base(n, t);
        moving |= look_track_settle(n, t, n->snap, now);
    }
    if (moving) look_move(n);
}

static void look_carry_drop(void);
static void look_carry_add(const look_node_t *p);

/* Every node built since the last: its first frame. */
/* @cost O(pending x tracks x node_sets) per frame; pending = nodes built since the last frame, as look_first_frame */
static void look_first_frames(uint32_t now)
{
    while (s_pending) {
        look_node_t *n = s_pending;
        s_pending = n->next_pending;
        if (n->pending) look_first_frame(n, now);
    }
}

/* Whether a frame has anything of the looks' to draw. */
static bool look_any(void)
{
    return s_moving || s_pending;
}

/* Only the nodes that move are visited on a frame. */
/* @cost O(moving x entries x tracks x node_sets + moving x entries x sets x node_sets + moving x backdrops) per frame; moving = the nodes in motion; as look_tick and look_release, the write terms as look_frame */
static bool look_draw(uint32_t now)
{
    if (s_pending) look_first_frames(now);
    if (s_n_carry) look_carry_drop();   /* the build and its lists' first items are done: the carry is spent */
    bool any = false;
    LUMILANG_COUNT(s_look_frames++);
    for (look_node_t **p = &s_moving; *p;) {
        look_node_t *n = *p;
        LUMILANG_COUNT(s_look_visits++);
        bool ended = false, moving = false;
        for (uint8_t k = 0; k < n->n; k++) ended |= look_tick(n, &n->entry[k], now) | look_release(n, &n->entry[k], now, &moving);
        if (ended) moving |= look_resolve(n, now);
        else for (uint8_t i = 0; i < n->n_tracks; i++) moving |= look_frame(n, &n->track[i], now);
        if (!moving) {
            n->moving = false;
            bd_end(n->obj, false);
            *p = n->next_moving;
            continue;
        }
        any = true;
        p = &n->next_moving;
    }
    return any;
}

/* -------------------------------------------------------------- layers --- */

#define LOOK_LAYER_RESERVE (8u * 1024u)   /* hazard: a transform's scratch rows and masks come from the same pool */
#define LOOK_LAYER_HYST (4u * 1024u)      /* a node drawn untransformed takes its layer back only with this to spare */

/* @cost O(tracks) per call; tracks <= LP__N */
static bool look_away(const look_node_t *n)
{
    for (const look_track_t *t = n->track; t < n->track + n->n_tracks; t++)
        if (t->flags & LT_AWAY) return true;
    return false;
}

/* Whether `n` holds a transform layer now: a transform off its identity, on a node drawn this refresh. */
/* @cost O(tracks) per call; as look_away */
static bool look_layer_live(const look_node_t *n)
{
    if (!look_away(n) || !lv_obj_is_visible(n->obj)) return false;
    lv_obj_t *scr = lv_obj_get_screen(n->obj);
    return scr == lv_screen_active() || scr == lv_layer_top() || scr == lv_layer_sys();
}

/* One transform layer's pool for a `width` x `height` node: its area + `pad` a side at 4 B, cut to the display and,
 * unless it turns, to a band's rows back through `scale`. A record's layer is counted here too (tlook_layer_need()). */
static uint32_t look_layer_area(int32_t width, int32_t height, int32_t pad, int32_t scale, bool turns)
{
    lv_display_t *display = lv_display_get_default();
    width = LV_MIN(width, lv_display_get_horizontal_resolution(display)) + 2 * pad;
    height = LV_MIN(height, lv_display_get_vertical_resolution(display)) + 2 * pad;
    const lv_draw_buf_t *band = lv_display_get_buf_active(display);
    if (band && !turns) height = LV_MIN(height, (int32_t) band->header.h * LV_SCALE_NONE / scale + 2 * pad);
    return (uint32_t) width * (uint32_t) height * 4u;
}

/* One transform layer's pool: draw area + 5 px a side at 4 B, cut to the display and to a band's rows back through the scale. */
/* @cost O(tracks) per call; tracks <= LP__N; bounded: line_ext_draw's tree walk runs only for a record's line, which carries no look layer */
static uint32_t look_layer_bytes(const look_node_t *n)
{
    /* lv_refr.c layer_get_area: 5 px plus the ext draw area, private in 9.6 - only a line's is nonzero here */
    int32_t pad = 5 + (n->shape ? line_ext_draw(n->shape) : 0), scale = LV_SCALE_NONE;
    bool turns = false;
    for (const look_track_t *t = n->track; t < n->track + n->n_tracks; t++) {
        if (!(t->flags & LT_AWAY)) continue;
        if (t->lp == LP_SCALE && t->drawn.num > 0 && t->drawn.num < scale) scale = t->drawn.num;
        turns |= t->lp == LP_ROTATE;
    }
    return look_layer_area(lv_obj_get_width(n->obj), lv_obj_get_height(n->obj), pad, scale, turns);
}

/* Whether the kept layers fit what `pool` has free with `spare` over: the largest beside its scratch, and the two LVGL keeps alive. */
static bool look_layer_fits(const lv_mem_monitor_t *pool, uint32_t largest, uint32_t peak, uint32_t spare)
{
    return !peak || (largest + LOOK_LAYER_RESERVE + spare <= pool->free_biggest_size && peak + LOOK_LAYER_RESERVE + spare <= pool->free_size);
}

/* The guard's one line a document (SPEC section 5): a layer of `need` that did not fit the pool's largest free block. */
static void look_layer_said(uint32_t need, uint32_t free_biggest)
{
    if (s_layer_said) return;
    LUMILOG(W, 99, "a look's layer of %u KB does not fit the LVGL pool's %u KB free: drawn untransformed",
         (unsigned) (need / 1024u), (unsigned) (free_biggest / 1024u));
    s_layer_said = true;
}

/* Write each transform track again: its look, or its base while the node is drawn untransformed. */
/* @cost O(tracks) per call; bounded: look_layer_lp admits only transforms look_put_own leaves to a style, which look_put_object writes in O(1) */
static void look_layer_reput(look_node_t *n)
{
    for (look_track_t *t = n->track; t < n->track + n->n_tracks; t++)
        if ((t->flags & LT_DRAWN) && look_layer_lp(n, t->lp)) look_put_object(n, t, t->drawn, !(t->flags & LT_EXACT));
}

/* A layer's need with the layered nodes it is drawn inside: LVGL holds a parent's layer while a child's is drawn. */
/* @cost O(looks x depth) per node; depth = the widget's ancestors */
static uint32_t look_layer_chain(const look_node_t *n)
{
    uint32_t sum = n->layer_need;
    for (const look_node_t *a = s_looks; a; a = a->next) {
        if (a == n || !a->layer_need || a->unlayered) continue;
        for (lv_obj_t *p = lv_obj_get_parent(n->obj); p; p = lv_obj_get_parent(p))
            if (p == a->obj) sum += a->layer_need;
    }
    return sum;
}

/* The peak the kept layers can reach: LVGL 9.6 keeps two layer buffers alive, the last one's until the next pass. */
/* @cost O(looks x looks x depth) per call; as look_layer_chain for each layered node */
static uint32_t look_layer_peak(uint32_t *largest)
{
    uint32_t a = 0, b = 0;
    for (const look_node_t *n = s_looks; n; n = n->next) {
        if (!n->layer_need || n->unlayered) continue;
        uint32_t c = look_layer_chain(n);
        if (c > a) {
            b = a;
            a = c;
        } else if (c > b) {
            b = c;
        }
    }
    *largest = a;
    return a + b;
}

/* Each node holding a transform, laid out and sized; one no longer drawn takes its look back. */
/* @cost O(looks x tracks) per guard; as look_layer_live, look_layer_bytes and look_layer_reput */
static void look_layer_size(void)
{
    for (look_node_t *n = s_looks; n; n = n->next) {
        n->layer_need = 0;
        if (!n->layered || (!look_away(n) && !n->unlayered)) continue;
        LUMILANG_COUNT(s_look_visits++);
        lv_obj_update_layout(n->obj);
        bool live = look_layer_live(n);
        n->layer_need = live ? look_layer_bytes(n) + (n->unlayered ? LOOK_LAYER_HYST : 0) : 0;
        if (!live && n->unlayered) {
            n->unlayered = false;
            look_layer_reput(n);
        }
    }
}

/* From every live layer kept, the largest dropped until the two LVGL keeps alive fit what `m` has free. */
/* @cost O(looks x looks x looks x depth) per guard; one pass per layered node dropped, each a look_layer_peak */
static void look_layer_drop(const lv_mem_monitor_t *m)
{
    for (look_node_t *n = s_looks; n; n = n->next) {
        n->unlayered_was = n->unlayered;
        if (n->layer_need) n->unlayered = false;
    }
    uint32_t largest, peak = look_layer_peak(&largest);
    while (!look_layer_fits(m, largest, peak, 0)) {
        look_node_t *big = NULL;
        for (look_node_t *n = s_looks; n; n = n->next)
            if (n->layer_need && !n->unlayered && (!big || n->layer_need > big->layer_need)) big = n;
        big->unlayered = true;
        look_layer_said(big->layer_need, m->free_biggest_size);
        peak = look_layer_peak(&largest);
    }
}

/* When a transform or a layered node changed: drop layers the pool can't hold, largest first, before LVGL allocates them. */
/* @cost O(looks x looks x looks x depth) per transform change; as look_layer_drop */
static void look_layer_guard(void)
{
    if (!s_layer_dirty) return;
    s_layer_dirty = false;
    look_layer_size();
    lv_mem_monitor_t m = { 0 };
    lv_mem_monitor(&m);
    if (!m.total_size) return;   /* no LVGL pool to ask: the system heap's own failures are not ours */
    look_layer_drop(&m);
    for (look_node_t *n = s_looks; n; n = n->next)
        if (n->unlayered != n->unlayered_was) look_layer_reput(n);
}

/* ------------------------------------------------------------ triggers --- */

static bool look_state_on(const look_node_t *n, lv_state_t st)
{
#if LUMILANG_RECORDS
    if (s_look_record_state) return s_look_record_state(st);
#endif
    return lv_obj_has_state(n->obj, st) || (n->control && lv_obj_has_state(n->control, st));
}

static const lv_state_t STATE_LV[] = { LV_STATE_PRESSED, LV_STATE_CHECKED, LV_STATE_DISABLED, LV_STATE_FOCUSED,
                                       LUMILANG_STATE_DRAGGING, LV_STATE_EDITED };
typedef struct { value_user_t u; const look_node_t *n; } look_user_t;
static const char LOOK_NAMES[] = "pressed checked disabled focused dragging edited ";

/* An interaction state as a read-only name (STATE_LV's order), else the context's key; none without a context. */
/* @cost O(1) per lookup; bounded: six names, then as value_lookup */
static bool look_lookup(void *user, const char *name, unsigned len, value_result_t *out)
{
    const look_user_t *lu = user;
    const char *f = LOOK_NAMES;
    unsigned k = 0;
    for (const char *sp; (sp = strchr(f, ' ')); f = sp + 1, k++) {
        if ((unsigned) (sp - f) != len || memcmp(f, name, len)) continue;
        *out = (value_result_t) { .number = look_state_on(lu->n, STATE_LV[k]) ? 1.0f : 0.0f };
        return true;
    }
    return value_lookup((void *) &lu->u, name, len, out);
}

/* The scope and instance a node's entries were collected in. */
static look_scope_t look_scope(const look_node_t *n)
{
#if LUMILANG_RECORDS
    (void) n;
    return s_look_record_scope();   /* a records build builds no object */
#else
    return n->scope;
#endif
}

/* A `while` entry's condition, the value string in its `state`, read now; `c` NULL on an interaction event, where a
 * key of the state reads as absent. @req FMT-29 */
/* @cost O(program) per read; program <= VALUE_PROGRAM_MAX bytes */
static bool look_holds(const ctx_t *c, const look_node_t *n, const look_entry_t *en)
{
    ctx_t at;
    if (!c) {   /* a press: the state as the screen holds it, in the entry's scope and instance */
        look_scope_t scope = look_scope(n);
        at = screen_ctx(scope.fs);
        repeat_scope_swap(&at, &scope.rs);
        c = &at;
    }
    lumiv_t st = lumiv_get(en->en, LUMIK_STATE);
    value_context_t x;
    value_result_t r;
    look_user_t lu = { { c, st.s, NULL }, n };
    return value_read(c, st, repeat_i_of(c), repeat_total_of(c), &x, &r, NULL, look_lookup, &lu) && (r.is_text ? r.length != 0 : number_nonzero(r.number));
}

/* @cost O(tracks x node_sets + backdrops) per call; as look_resolve and look_move */
static void look_changed(look_node_t *n, uint32_t now)
{
    if (!n->pending && look_resolve(n, now)) look_move(n);
}

/* A checked or disabled node's paint is its base: read again when that state moves, with the node's own paint back under the look while it is read. */
/* @cost O(tracks + bytes) per base change; bounded: image and shape turns are skipped, so look_put_object reaches only its text term */
static void look_rebase(look_node_t *n)
{
    for (uint8_t i = 0; i < n->n_tracks; i++) {
        look_track_t *t = &n->track[i];
        if ((n->image && (t->lp == LP_ROTATE || t->lp == LP_SCALE)) || (n->shape && t->lp == LP_ROTATE)) continue;
        if ((t->flags & LT_DRAWN) && (t->flags & LT_OWN)) look_style(n->obj, t->lp, look_own_paint(t), LV_STATE_DEFAULT);
        else if (t->flags & LT_DRAWN) look_unstyle(n->obj, t->lp, LV_STATE_DEFAULT);
        t->base = look_rest_prop(n->obj, LOOK_OF[t->lp].part, LOOK_OF[t->lp].prop);
        if (t->flags & LT_DRAWN) look_put_object(n, t, t->drawn, false);
    }
}

/* LVGL's own state moved on the node or its control: its `state` entries again, and the state its looks are written under. */
/* @cost O(node_sets x node_sets) per state change; the entries that turn, each a look_want; the write terms as look_put_object; bounded: an entry's sets x node_sets summed over a node's entries is node_sets x node_sets */
static void look_state_moved(look_node_t *n)
{
    uint32_t now = lv_tick_get();
    lv_state_t exact = lv_obj_get_state(n->obj);
    bool rebase = (exact ^ n->exact) & ~LOOK_TRANSIENT;
    if (exact != n->exact && !n->pending) {
        for (uint8_t i = 0; i < n->n_tracks; i++) {
            if (n->track[i].flags & LT_EXACT) look_unstyle(n->obj, n->track[i].lp, n->exact);
            n->track[i].flags &= (uint8_t) ~LT_EXACT;
        }
        look_filter(n);
        n->exact = exact;
        if (rebase) look_rebase(n);
        for (uint8_t i = 0; i < n->n_tracks; i++)
            if (n->track[i].flags & LT_DRAWN) look_put_object(n, &n->track[i], n->track[i].drawn, false);
    }
    bool any = rebase && !n->pending, waits = false;   /* a new base: a property at it moves there */
    for (uint8_t k = 0; k < n->n; k++) {
        look_entry_t *en = &n->entry[k];
        if (en->cond == LC_STATE) any |= look_want(n, en, look_state_on(n, en->state), now);
        else if (en->cond == LC_BIND) any |= look_want(n, en, look_holds(NULL, n, en), now);
        waits |= look_waits(en);
    }
    if (waits) look_move(n);
    if (any) look_changed(n, now);
}

/* @cost O(node_sets x node_sets) per state change; as look_state_moved */
static void look_on_state(lv_event_t *e)
{
    look_state_moved(lv_event_get_user_data(e));
}

/* A control's state moved: every node that reads it, the chain its one handler heads. */
/* @cost O(chain x node_sets x node_sets) per state change; chain = nodes reading one control, each a look_state_moved */
static void look_on_control(lv_event_t *e)
{
    for (look_node_t *n = lv_event_get_user_data(e); n; n = n->next_ctl) look_state_moved(n);
}

/* A one-shot's trigger: it plays through, and a trigger mid-play does not restart it; true when it starts now. */
static bool look_play(look_entry_t *entry, uint32_t now)
{
    if (!entry->repeat || entry->tl.phase == LE_ON || !look_animates()) return false;   /* a duration of 0, or a still class: nothing to see */
    entry->tl = (look_time_t) { .t0 = now, .phase = LE_ON };
    entry->holds = true;
    return true;
}

/* @cost O(entries x (tracks x node_sets + backdrops)) per trigger; as look_changed for each entry that plays */
static void look_on_event(lv_event_t *e)
{
    look_node_t *n = lv_event_get_user_data(e);
    lv_event_code_t code = lv_event_get_code(e);
    uint8_t cond = code == LV_EVENT_CLICKED ? LC_TAP : code == LV_EVENT_LONG_PRESSED ? LC_HOLD : LC_CHANGE;
    uint8_t count = press_answer(e) ? n->n : 0;   /* a one-shot plays beside its action, or not at all */
    for (uint8_t entry_index = 0; entry_index < count; entry_index++) {
        look_entry_t *entry = &n->entry[entry_index];
        if (entry->cond != cond || (cond == LC_CHANGE && is_cond_ref(entry->en))) continue;
        uint32_t now = lv_tick_get();
        if (look_play(entry, now)) look_changed(n, now);
    }
}

/* The value an on.change watches, as a number: a string by a hash, so any change of it is seen. */
/* @cost O(keys + len) per call; len = a watched string's bytes, hashed by fingerprint; keys as bound */
static bool look_read_value(const ctx_t *c, lumiv_t binding, double *out)
{
    unsigned len = 0;
    lumiv_t v = bound(c, binding);
    if (lumiv_is_num(v)) *out = lumiv_dbl(v);
    else if (lumiv_is_str(v)) *out = (double) fingerprint(lumiv_span(v, &len), len);
    else return false;
    return true;
}

/* Whether a watched value moved the way its entry watches: up, down or either; never on a document's first read. */
static bool look_watch_moved(const look_entry_t *entry, double value)
{
    double last;
    memcpy(&last, entry->last, sizeof last);
    return entry->has_last && value != last && !s_trig_fresh &&
           (entry->dir == DIR_ANY || (entry->dir == DIR_UP ? value > last : value < last));
}

/* A data condition, or a watched change, read against `c`; true when it turned. */
/* @cost O(sets x node_sets + texts + instr + keys + len) per condition read; as look_want, truthy and bound */
static bool look_eval(look_node_t *n, look_entry_t *en, const ctx_t *c, uint32_t now)
{
    if (en->cond == LC_BIND) {
        return look_want(n, en, look_holds(c, n, en), now);
    }
    if (en->cond != LC_CHANGE || !en->repeat || !is_cond_ref(en->en)) return false;
    double v;
    if (!look_read_value(c, en->en, &v)) return false;
    bool turned = look_watch_moved(en, v);
    memcpy(en->last, &v, sizeof v);
    en->has_last = true;
    return turned && look_play(en, now);
}

/* An image's tint, or another look property, patched in place: the node's own look is now `v`. */
/* @cost O(looks + node_sets + backdrops) per look patch; the write terms as look_frame; bounded: look_frame and look_put_object run on the one node whose widget is `o` */
static void look_patched(lv_obj_t *o, uint8_t lp, lv_style_value_t v)
{
    if (s_trig_building) return;   /* a build's first frame reads every base */
    for (look_node_t *n = s_looks; n; n = n->next) {
        look_track_t *t = n->obj == o ? look_track(n, lp) : NULL;
        if (!t) continue;
        t->base = v;   /* the patch writes the node's own local paint */
#if !LUMILANG_RECORDS
        t->paint = v;
#endif
        t->flags |= LT_OWN;
        if ((t->flags & LT_DRAWN) && look_frame(n, t, lv_tick_get())) look_move(n);
        else if (t->flags & LT_DRAWN) look_put_object(n, t, t->drawn, false);   /* the patch wrote over the look */
    }
}

/* -------------------------------------------------------------- build --- */

#define LOOK_ROTATE_MAX 100000   /* degrees; hazard: look_back_ms multiplies a gap by a pass of up to LUMILANG_EASE_CAP_MS in 32 bits */
#define LOOK_SCALE_MAX 400000    /* percent; the same gap bound in 256ths, and 256 x it fits int32 */

/* A document's value in LVGL's units: tenths of a degree for a turn, a share of 256 for a scale. */
/* @cost O(program) per call; a length may be a value string, one program of <= 64 instructions */
static lv_style_value_t look_value(ctx_t *c, uint8_t lp, lumiv_t v)
{
    lv_style_value_t out = { 0 };
    if (LOOK_OF[lp].colour) out.color = token_of(v);
    else if (lp == LP_RADIUS) out.num = length_of(c, v, LUMIK_BORDER_RADIUS, "while", 0);
    else if (lp == LP_SCALE) out.num = clampi(lumiv_int(v, 100), -LOOK_SCALE_MAX, LOOK_SCALE_MAX) * LV_SCALE_NONE / 100;
    else if (lp == LP_ROTATE) out.num = clampi(lumiv_int(v, 0), -LOOK_ROTATE_MAX, LOOK_ROTATE_MAX) * 10;
    else out.num = opa_of_percent(lumiv_int(v, 100));
    return out;
}

/* Counts one held look value; true at the 1st, 2nd, 4th, 8th. */
static bool look_counted(void)
{
    uint32_t count = ++s_guard.sizes_clamped;
    return (count & (count - 1)) == 0;
}

/* A look's ms held to [0, cap], a non-number read as its default; each is counted in sizes_clamped, logged at the 1st, 2nd, 4th. @req SEC-22 */
static uint16_t look_ms(lumiv_t value, uint16_t fallback, uint32_t cap, const char *key)
{
    if (!lumiv_ok(value)) return fallback;
    if (!lumiv_is_num(value)) {
        if (look_counted())
            LUMILOG(W, 173, "a look's %s is not a whole number of ms: %u ms used", key, (unsigned) fallback);
        return fallback;
    }
    int32_t ms = lumiv_int(value, fallback);
    if (ms >= 0 && (uint32_t) ms <= cap) return (uint16_t) ms;
    if (look_counted())
        LUMILOG(W, 174, "a look's %s of %d ms is outside 0..%u: %u ms used", key, (int) ms, (unsigned) cap, ms < 0 ? 0u : (unsigned) cap);
    return (uint16_t) (ms < 0 ? 0 : cap);
}

/* look_back_ms() multiplies a pass by the gap between two looks (each end up to the LOOK_*_MAX, so twice it) in uint32. */
_Static_assert((uint64_t) LUMILANG_EASE_CAP_MS * 2 * (LOOK_SCALE_MAX * 256 / 100) <= UINT32_MAX, "a look's pass times its gap must fit uint32");
_Static_assert((uint64_t) LUMILANG_EASE_CAP_MS * 2 * (LOOK_ROTATE_MAX * 10) <= UINT32_MAX, "a look's pass times its turn must fit uint32");

/* A `duration`: one time for both ways, or [in, out]; true for the pair. */
/* @cost O(1) per call; bounded: lumiv_at reads index 0 and 1 of a two-element array */
static bool look_ms_pair(lumiv_t v, uint16_t dflt, uint16_t *in, uint16_t *out)
{
    bool pair = lumiv_is_arr(v) && lumiv_len(v) == 2;
    uint32_t cap = lumilang_motion_ease_cap_ms();
    *in = look_ms(pair ? lumiv_at(v, 0) : v, dflt, cap, "duration");
    *out = pair ? look_ms(lumiv_at(v, 1), dflt, cap, "duration") : *in;
    return pair;
}

static uint8_t look_curve(lumiv_t v, uint8_t dflt)
{
    char name[16];
    lumilang_curve_t curve = (lumilang_curve_t) dflt;
    if (lumiv_is_str(v)) lumilang_curve_from(lumiv_text(v, name, sizeof name), &curve);
    return (uint8_t) curve;
}

/* The node being collected, before it has a block of its own: grown, reused, freed with the screen. */
static look_entry_t *s_scr_entry;
static look_set_t *s_scr_set;
static uint16_t s_n_scr_entry, s_cap_scr_entry, s_n_scr_set, s_cap_scr_set;

/* One property an entry names, its value and its own timing over the entry's; NULL with none added when the heap is out. */
/* @cost O(1) per property; as look_ms_pair; bounded: a length's value string is one program of <= 64 instructions */
static look_set_t *look_set(ctx_t *c, look_entry_t *en, uint8_t lp, lumiv_t v, uint16_t in, uint16_t out, uint8_t curve)
{
    if (!trig_grow((void **) &s_scr_set, &s_cap_scr_set, s_n_scr_set, sizeof *s_scr_set, 4)) return NULL;
    look_set_t *s = &s_scr_set[s_n_scr_set++];
    en->n_sets++;
    *s = (look_set_t) { .lp = lp, .ms_in = in, .ms_out = out, .ms_pass = en->ms, .curve = curve, .split = en->split };
    lumiv_t to = v;
    if (lumiv_is_bound(v)) {
        to = lumiv_get(v, LUMIK_TO);
        lumiv_t from = lumiv_get(v, LUMIK_FROM), d = lumiv_get(v, LUMIK_DURATION);
        if (lumiv_ok(from)) {
            s->from = look_value(c, lp, from);
            s->from_given = true;
        }
        if (lumiv_ok(d)) {
            s->split = look_ms_pair(d, in, &s->ms_in, &s->ms_out);
            s->ms_pass = s->ms_in;
        }
        s->curve = look_curve(lumiv_get(v, LUMIK_TIMING_FUNCTION), curve);
    }
    s->to = look_value(c, lp, to);
    return s;
}

/* An entry's `repeat`: a count or -1. Anything else is named and read as none. */
static int16_t look_repeat(ctx_t *c, lumiv_t v, bool once_only)
{
    if (!lumiv_ok(v)) return once_only ? 1 : 0;
    int32_t r = lumiv_is_num(v) ? lumiv_int(v, 0) : 0;
    if (lumiv_is_num(v) && lumiv_dbl(v) == (double) r && (r >= 1 || (r == -1 && !once_only)) && r <= 100) return (int16_t) r;
    LUMILOG(W, 98, "repeat: an integer 1-100%s is read; this one is not", once_only ? "" : " or -1");
    if (c->rep) c->rep->ignored_props++;
    return once_only ? 1 : 0;
}

static const unsigned char STATE_KEY[] = { LUMIVV_PRESSED, LUMIVV_CHECKED, LUMIVV_DISABLED, LUMIVV_FOCUSED, LUMIVV_DRAGGING, LUMIVV_EDITED };
/* The keys an entry reads besides its look: the rest are named, never applied. */
static const unsigned char LOOK_KEYS[] = { LUMIK_STATE, LUMIK_DURATION, LUMIK_MIN,
                                           LUMIK_TIMING_FUNCTION, LUMIK_REPEAT, LUMIK_ALTERNATE, LUMIK_DIRECTION, LUMIK_EMIT, LUMIK_NAV, LUMIK_SET };

/* An entry's LVGL state, or a value string read as its condition; false, logged, when it names none of them. */
static bool look_state_of(ctx_t *c, look_entry_t *en, lumiv_t obj)
{
    lumiv_t st = lumiv_get(obj, LUMIK_STATE);
    if (value_is(st)) return en->cond = LC_BIND, true;
    for (unsigned i = 0; i < sizeof STATE_KEY; i++)
        if (lumiv_is_str(st) && lumiv_vocab(st) == STATE_KEY[i]) en->state = STATE_LV[i];
    if (en->state) return true;
    LUMILOG(W, 61, "a while entry's state is not one of pressed, checked, disabled, focused, dragging, edited");
    if (c->rep) c->rep->ignored_props++;
    return false;
}

/* An entry's state, passes and direction; false: not an entry. A key it does not read is named. */
/* @cost O(keys) per entry; keys <= 48 (luminode_get's bound), each tested against LP__N + 18 names; bounded: LP__N is 11 looks */
static bool look_kind(ctx_t *c, look_entry_t *en, lumiv_t obj)
{
    if (en->cond == LC_STATE && !look_state_of(c, en, obj)) return false;
    LUMIV_FOREACH(v, obj) {
        int k = lumiv_key(v);
        bool look = false;
        for (uint8_t lp = 0; lp < LP__N; lp++) look |= LOOK_OF[lp].key == k;
        if (look || key_in(LOOK_KEYS, sizeof LOOK_KEYS, k)) continue;
        unsigned klen = 0;
        const char *ks = luminode_key_span(v.d, v.h, &klen);
        LUMILOG(W, 60, "'%.*s' in a while entry is not a look; not applied", (int) klen, ks ? ks : "");
        if (c->rep) c->rep->ignored_props++;
    }
    bool oneshot = look_oneshot(en);
    en->repeat = look_repeat(c, lumiv_get(obj, LUMIK_REPEAT), oneshot);
    lumiv_t alt = lumiv_get(obj, LUMIK_ALTERNATE), dir = lumiv_get(obj, LUMIK_DIRECTION);
    en->alternate = lumiv_ok(alt) ? lumiv_is_true(alt) : oneshot || en->repeat < 0;
    en->dir = !lumiv_is_str(dir) ? DIR_ANY : lumiv_vocab(dir) == LUMIVV_UP ? DIR_UP : lumiv_vocab(dir) == LUMIVV_DOWN ? DIR_DOWN : DIR_ANY;
    return true;
}

/* An entry's timing: its own, else the state role's - a `pressed` look in at press_down and out at press_up. */
/* @cost O(1) per entry; as look_ms_pair */
static void look_timing(look_entry_t *en, lumiv_t obj, uint16_t *in, uint16_t *out, uint8_t *curve)
{
    lumilang_motion_t st = trig_state_motion();
    bool press = en->state == LV_STATE_PRESSED;
    lumilang_display_t disp = lumilang_theme_cfg()->display;
    *in = press ? (uint16_t) lumilang_motion_for(LUMILANG_MOTION_PRESS_DOWN, disp, 0).ms : (uint16_t) st.ms;
    *out = press ? (uint16_t) lumilang_motion_for(LUMILANG_MOTION_PRESS_UP, disp, 0).ms : (uint16_t) st.ms;
    lumiv_t d = lumiv_get(obj, LUMIK_DURATION);
    if (lumiv_ok(d)) en->split = look_ms_pair(d, (uint16_t) st.ms, in, out);
    *curve = look_curve(lumiv_get(obj, LUMIK_TIMING_FUNCTION), (uint8_t) (press ? LUMILANG_ROLE_PRESS_UP_CURVE : st.curve));
    en->ms = lumiv_ok(d) ? *in : LUMILANG_ROLE_VALUE_MS;
    en->min = lumiv_ok(lumiv_get(obj, LUMIK_MIN)) ? look_ms(lumiv_get(obj, LUMIK_MIN), 0, lumilang_motion_cap_ms(), "min") : 0;
    if (en->repeat && !en->ms) en->repeat = 0;
}

/* A fill on a node with none of its own paints opaque, as a class's does. */
/* @cost O(sets) per entry; sets <= LP__N */
static void look_fill_opaque(ctx_t *context, look_entry_t *entry, uint16_t in, uint16_t out, uint8_t curve)
{
    bool fill = false, opacity = false;
    for (uint8_t set = 0; set < entry->n_sets; set++) {
        fill |= s_scr_set[entry->first_set + set].lp == LP_BG;
        opacity |= s_scr_set[entry->first_set + set].lp == LP_BG_OPA;
    }
    look_set_t *opaque = fill && !opacity && !context->base_fill ? look_set(context, entry, LP_BG_OPA, lumiv_none(), in, out, curve) : NULL;
    if (opaque) opaque->to.num = LV_OPA_COVER;
}

/* The properties `obj` names that this node draws. */
/* @cost O(props + sets) per entry; props and sets <= LP__N */
static void look_sets(ctx_t *c, look_node_t *n, look_entry_t *en, lumiv_t obj, uint16_t in, uint16_t out, uint8_t curve)
{
    for (uint8_t lp = 0; lp < LP__N; lp++) {
        lumiv_t v = lumiv_get(obj, LOOK_OF[lp].key);
        bool drawn = lumiv_ok(v) && (lp != LP_TINT || n->image) && ((lp != LP_ARC && lp != LP_TRACK) || n->arc);
        if (drawn && !look_set(c, en, lp, v, in, out, curve)) return;
    }
    look_fill_opaque(c, en, in, out, curve);
}

/* An entry of the node being collected, from `obj`: a `while` entry, or an `on` trigger's motion. */
/* @cost O(keys + props + sets) per entry; as look_kind and look_sets */
static void look_entry(ctx_t *c, look_node_t *n, lumiv_t obj, uint8_t cond)
{
    if (s_n_scr_entry >= LOOK_NODE_ENTRIES || !lumiv_is_obj(obj) ||
        !trig_grow((void **) &s_scr_entry, &s_cap_scr_entry, s_n_scr_entry, sizeof *s_scr_entry, 4)) return;
    look_entry_t *en = &s_scr_entry[s_n_scr_entry];
    *en = (look_entry_t) { .en = obj, .cond = cond, .first_set = s_n_scr_set };
    if (!look_kind(c, en, obj)) return;
    uint16_t in, out;
    uint8_t curve;
    look_timing(en, obj, &in, &out, &curve);
    look_sets(c, n, en, obj, in, out, curve);
    if (en->n_sets) s_n_scr_entry++;
    else s_n_scr_set = en->first_set;
}

/* The nearest tappable node, itself or an ancestor: whose `pressed` a look reads, and whose tap plays a motion.
 * A scrolling container is clickable only so LVGL scrolls it: no control, or a press anywhere in a list lights
 * every inert card in it (TOUCH.md 2). */
static bool look_is_control(lv_obj_t *t)
{
    return lv_obj_has_flag(t, LV_OBJ_FLAG_CLICKABLE) && !lv_obj_has_flag(t, LV_OBJ_FLAG_SCROLLABLE);
}

/* @cost O(depth) per node; depth = the widget's ancestors */
static lv_obj_t *look_control(lv_obj_t *o)
{
    lv_obj_t *t = o;
    while (t && lv_obj_get_parent(t) && !look_is_control(t)) t = lv_obj_get_parent(t);
    return t && lv_obj_get_parent(t) ? t : NULL;
}

static const unsigned char ON_KEY[] = { LUMIK_TAP, LUMIK_HOLD, LUMIK_CHANGE };
static const uint8_t ON_COND[] = { LC_TAP, LC_HOLD, LC_CHANGE };

/* @cost O(props) per call; props <= LP__N */
static bool look_moves(lumiv_t act)
{
    for (uint8_t lp = 0; lumiv_is_obj(act) && lp < LP__N; lp++)
        if (lumiv_ok(lumiv_get(act, LOOK_OF[lp].key))) return true;
    return false;
}

/* @cost O(items x keys + items x props) per list; items = the list's entries (schema maxItems 16), as look_entry */
static void look_list(ctx_t *c, look_node_t *n, lumiv_t list)
{
    LUMIV_FOREACH(en, list) look_entry(c, n, en, LC_STATE);   /* look_state_of() makes a value string LC_BIND */
}

/* The node's classes' entries, in `class` order, then its own `while`, then its `on` motions. */
/* @cost O(classes x items x keys + classes x items x props) per node; classes <= 8, the node's class names, as look_list */
static void look_collect(ctx_t *c, look_node_t *n, lumiv_t node)
{
#if !LUMILANG_RECORDS
    n->scope = (look_scope_t) { c->fs, { c->in_repeat, c->repeat_i, c->repeat_total, c->repeat_binding } };
#endif
    for (int i = 0; i < c->n_cls; i++) look_list(c, n, lumiv_get(cls_node(c, i), LUMIK_WHILE));
    look_list(c, n, P(c, node, LUMIK_WHILE));
    lumiv_t on = P(c, node, LUMIK_ON);
    for (unsigned i = 0; i < sizeof ON_KEY; i++)
        if (look_moves(lumiv_get(on, ON_KEY[i]))) look_entry(c, n, lumiv_get(on, ON_KEY[i]), ON_COND[i]);
}

/* @cost O(looks) per call; looks = the nodes on the list walked */
static void look_unlink(look_node_t **head, look_node_t *n, size_t next_off)
{
    for (look_node_t **p = head; *p; p = (look_node_t **) ((char *) *p + next_off)) {
        if (*p != n) continue;
        *p = *(look_node_t **) ((char *) n + next_off);
        return;
    }
}

/* A node's sets: contiguous, to its last entry's end. */
static size_t look_n_sets(const look_node_t *n)
{
    return n->n ? (size_t) n->entry[n->n - 1].first_set + n->entry[n->n - 1].n_sets : 0;
}

/* A node's block size: its entries, their sets and its tracks. */
static size_t look_bytes(const look_node_t *n)
{
    return sizeof *n + n->n * sizeof *n->entry + look_n_sets(n) * sizeof *n->set + n->n_tracks * sizeof *n->track;
}

/* The node off its control's chain: the handler moves to the next node when it headed it. */
/* @cost O(chain) per call; chain = nodes reading one control */
static void look_off_control(look_node_t *n)
{
    look_node_t *head = event_user_data(n->control, look_on_control);
    if (head == n) {
        lv_obj_remove_event_cb_with_user_data(n->control, look_on_control, n);
        if (n->next_ctl) lv_obj_add_event_cb(n->control, look_on_control, LV_EVENT_STATE_CHANGED, n->next_ctl);
        return;
    }
    for (look_node_t *p = head; p; p = p->next_ctl) {
        if (p->next_ctl != n) continue;
        p->next_ctl = n->next_ctl;
        return;
    }
}

/* The widget goes: its node with it, and the handlers it left on its control. */
/* @cost O(looks + backdrops + chain) per widget delete; as look_unlink, bd_end and look_off_control */
static void look_on_delete(lv_event_t *e)
{
    look_node_t *n = lv_event_get_user_data(e);
    if (!s_look_gone) look_carry_add(n);   /* the screen may go before the build that replaces it */
    look_unlink(&s_looks, n, offsetof(look_node_t, next));
    look_unlink(&s_moving, n, offsetof(look_node_t, next_moving));
    look_unlink(&s_pending, n, offsetof(look_node_t, next_pending));
    bd_end(n->obj, true);   /* a copy kept for its last frame, too */
    s_look_bytes -= look_bytes(n);
    if (n->layered) s_layer_dirty = true;
    if (n->control && n->control != n->obj) lv_obj_remove_event_cb_with_user_data(n->control, look_on_event, n);
    if (n->in_ctl) look_off_control(n);
    free(n);
}

/* The node onto its control's chain: one handler a control, its user data the chain's head. */
static void look_on_control_join(look_node_t *n)
{
    look_node_t *head = event_user_data(n->control, look_on_control);
    if (head) {
        n->next_ctl = head->next_ctl;
        head->next_ctl = n;
    } else {
        lv_obj_add_event_cb(n->control, look_on_control, LV_EVENT_STATE_CHANGED, n);
    }
    n->in_ctl = true;
}

static void look_on_resize(lv_event_t *e)
{
    (void) e;
    s_layer_dirty = true;
}

/* The node's own widget: its delete, its state if it can move, its size if a look can draw it through a layer. */
static void look_listen_obj(look_node_t *n, bool stateful)
{
    lv_obj_add_event_cb(n->obj, look_on_delete, LV_EVENT_DELETE, n);
    if (stateful) lv_obj_add_event_cb(n->obj, look_on_state, LV_EVENT_STATE_CHANGED, n);   /* none on a widget whose state never moves */
    if (n->layered) lv_obj_add_event_cb(n->obj, look_on_resize, LV_EVENT_SIZE_CHANGED, NULL);
}

typedef struct { bool state, tap, hold, change; } look_triggers_t;

/* The triggers a node's entries read: a state, a tap, a hold, a watched value of its own. */
/* @cost O(entries) per node; entries <= LOOK_NODE_ENTRIES */
static look_triggers_t look_triggers(const look_node_t *node)
{
    look_triggers_t on = { false, false, false, false };
    for (uint8_t entry = 0; entry < node->n; entry++) {
        on.state |= node->entry[entry].cond == LC_STATE;
        on.tap |= node->entry[entry].cond == LC_TAP;
        on.hold |= node->entry[entry].cond == LC_HOLD;
        on.change |= node->entry[entry].cond == LC_CHANGE && !is_cond_ref(node->entry[entry].en);
    }
    return on;
}

/* Where a trigger reaches the node: its state, its control's, and its taps. */
/* @cost O(entries) per node; as look_triggers */
static void look_listen(look_node_t *n, bool stateful)
{
    look_triggers_t on = look_triggers(n);
    look_listen_obj(n, on.state || stateful);
    if ((on.tap || on.hold) && !n->control) {
        lv_obj_add_flag(n->obj, LV_OBJ_FLAG_CLICKABLE);
        n->control = n->obj;
    }
    lv_obj_t *t = n->control ? n->control : n->obj;
    if (on.tap) lv_obj_add_event_cb(t, look_on_event, LV_EVENT_CLICKED, n);
    if (on.hold) lv_obj_add_event_cb(t, look_on_event, LV_EVENT_LONG_PRESSED, n);
    if (on.change) lv_obj_add_event_cb(n->obj, look_on_event, LV_EVENT_VALUE_CHANGED, n);
    if (on.state && n->control && n->control != n->obj) look_on_control_join(n);
}

/* A node's looks as a carry matches them: each entry's node, condition and properties (a conditional class swaps these). */
/* @cost O(node_sets) per node; bounded: each set visited once */
static uint32_t look_sig(const look_node_t *n)
{
    uint32_t sig = LUMIM_FNV0;
    for (uint8_t k = 0; k < n->n; k++) {
        uint32_t parts[3] = { n->entry[k].en.h, n->entry[k].cond, n->entry[k].n_sets };
        for (int j = 0; j < 3; j++) sig = lumim_fnv_word(sig, parts[j]);
        for (uint8_t j = 0; j < n->entry[k].n_sets; j++) sig = lumim_fnv_word(sig, n->set[n->entry[k].first_set + j].lp);
    }
    return sig;
}

/* The node's block, its entries, sets and one track per property they name. */
/* @cost O(node_sets + tracks) per node; as look_sig */
static look_node_t *look_block(const look_node_t *one)
{
    uint8_t lps[LP__N], nt = 0;
    int8_t track_of[LP__N];
    memset(track_of, -1, sizeof track_of);
    for (uint16_t i = 0; i < s_n_scr_set; i++) {
        uint8_t lp = s_scr_set[i].lp;
        if (track_of[lp] < 0) {
            track_of[lp] = (int8_t) nt;
            lps[nt++] = lp;
        }
    }
    size_t sz = sizeof *one + s_n_scr_entry * sizeof *s_scr_entry + s_n_scr_set * sizeof *s_scr_set + nt * sizeof(look_track_t);
    look_node_t *n = lumilang_malloc(sz);
    if (!n) return NULL;
    *n = *one;
    n->entry = (look_entry_t *) (n + 1);
    n->set = (look_set_t *) (n->entry + s_n_scr_entry);
    n->track = (look_track_t *) (n->set + s_n_scr_set);
    s_look_bytes += sz;
    n->n = (uint8_t) s_n_scr_entry;
    n->n_tracks = nt;
    memcpy(n->entry, s_scr_entry, s_n_scr_entry * sizeof *s_scr_entry);
    memcpy(n->set, s_scr_set, s_n_scr_set * sizeof *s_scr_set);
    for (uint8_t i = 0; i < nt; i++) n->track[i] = (look_track_t) { .owner = -1, .lp = lps[i] };
    n->sig = look_sig(n);
    return n;
}

/* A carried node's entries and tracks, as the screen before the rebuild left them; false: a new node. */
/* @cost O(carry + node_sets + tracks) per node; carry = nodes kept across a rebuild; bounded: the copies run once, on the match that returns */
static bool look_restore(look_node_t *n)
{
    for (uint16_t i = s_n_carry; n->key && i-- > 0;) {   /* the latest copy of a key: a widget kept past a build left an older one */
        look_node_t *was = s_carry[i];
        if (!was || was->key != n->key || was->sig != n->sig) continue;
        for (uint8_t k = 0; k < n->n; k++) {
            n->entry[k].tl = was->entry[k].tl;
            n->entry[k].holds = was->entry[k].holds;
            if (n->entry[k].cond == LC_CHANGE) memcpy(n->entry[k].last, was->entry[k].last, sizeof n->entry[k].last);
            else n->entry[k].since = was->entry[k].since;
            n->entry[k].has_last = was->entry[k].has_last;
        }
        size_t sets = look_n_sets(n);
        for (size_t k = 0; k < sets; k++) {
            n->set[k].u0 = was->set[k].u0;
            n->set[k].back_ms = was->set[k].back_ms;
        }
        for (uint8_t k = 0; k < n->n_tracks; k++) {
            n->track[k] = was->track[k];
            if (n->track[k].flags & LT_DRAWN) n->track[k].flags |= LT_HELD;   /* the glass showed it; the new widget has not */
            n->track[k].flags &= (uint8_t) ~(LT_DRAWN | LT_EXACT);
        }
        free(was);
        s_carry[i] = NULL;
        return true;
    }
    return false;
}

/* Where an entry stood at the build: a state or a data condition read now; a carried timeline runs on. */
/* @cost O(sets x node_sets + texts + instr + keys + len) per entry; as look_eval and look_turn */
static void look_stand(ctx_t *c, look_node_t *n, look_entry_t *en, uint32_t now)
{
    if (en->cond == LC_STATE || en->cond == LC_BIND) {
        bool on = en->cond == LC_STATE ? look_state_on(n, en->state) : look_holds(c, n, en);
        if (on && !en->holds) en->since = now;
        en->wants = on;
        bool carried = en->holds && !on && now - en->since < look_min_ms(n, en);   /* a press carried across the rebuild, still inside `min` */
        if (!carried) en->holds = on;
    } else if (en->cond == LC_CHANGE) {
        (void) look_eval(n, en, c, now);
    }
    if (look_oneshot(en)) en->holds = en->tl.phase == LE_ON;
    else if (en->repeat && en->holds != (en->tl.phase != LE_IDLE)) look_turn(n, en, en->holds, now);
}

/* Every build of a node, once its styles and actions are on - a screen's, an `each` item's or a sheet's. */
/* @cost O(classes x items x keys + node_sets x node_sets + depth) per widget build; as look_collect and, for each entry, look_stand; bounded: an entry's sets x node_sets summed over a node's entries is node_sets x node_sets */
static void look_node(ctx_t *c, lv_obj_t *o, lumiv_t node)
{
    if (c->template_mode) return;   /* the hidden template item a virtual list measures, never seen */
    line_draw_t *ld = line_draw_of(o);
    look_node_t one = { .obj = o, .shape = ld && ld->projects ? ld : NULL, .image = picture_is(o), .arc = arc_is(o),
                        .control = look_control(o), .key = c->record || c->keyed ? node_key(c, node, 0) | 1u : 0,
                        .own_state = !c->record };
    s_n_scr_entry = s_n_scr_set = 0;
    look_collect(c, &one, node);
    look_node_t *n = s_n_scr_entry ? look_block(&one) : NULL;
    if (!n) return;
    bool carried = look_restore(n);
    for (uint8_t i = 0; i < n->n_tracks; i++) n->layered |= look_layer_lp(n, n->track[i].lp);
    s_layer_dirty |= n->layered;
    bool stateful = lv_obj_has_flag(o, LV_OBJ_FLAG_CLICKABLE) || lv_obj_has_flag(o, LV_OBJ_FLAG_CHECKABLE) ||
                    lumiv_ok(P(c, node, LUMIK_CHECKED)) || lumiv_ok(P(c, node, LUMIK_DISABLED));
    look_listen(n, stateful);
    uint32_t now = lv_tick_get();
    bool waits = false;
    for (uint8_t entry_index = 0; entry_index < n->n; entry_index++) {
        look_stand(c, n, &n->entry[entry_index], now);
        waits |= look_waits(&n->entry[entry_index]);
    }
    if (waits) look_move(n);
    n->snap = s_trig_fresh || !carried;   /* a node new to the glass is drawn as it stands */
    n->pending = true;
    n->next = s_looks;
    s_looks = n;
    n->next_pending = s_pending;
    s_pending = n;
    trig_run();
}

/* look_eval() after a patch, as patch_keyed() reads an entry: passed over on a finger's write that moved none of its keys. */
/* @cost O(sets x node_sets + backdrops + texts + instr + keys + len) per entry; as look_eval, O(1) when a finger write moved none of the entry's keys */
static bool look_eval_keyed(look_node_t *n, look_entry_t *en, const ctx_t *c, uint32_t now)
{
    if (s_wr_on && en->keys && !(en->keys & write_mask())) {
        LUMILANG_COUNT(s_keys_skipped++);
        if (!s_keys_verify) return false;
        look_entry_t was = *en;
        bool any = look_eval(n, en, c, now);
        LUMILANG_COUNT(s_keys_missed += any || memcmp(&was, en, sizeof was) != 0);
        return any;
    }
    bool on = s_rd_on;
    uint8_t outer = s_rd_keys;
    s_rd_on = true;
    s_rd_keys = 0;
    bool any = look_eval(n, en, c, now);
    en->keys = s_rd_keys;
    s_rd_keys |= outer;
    s_rd_on = on;
    return any;
}

/* After a patch: each data condition and watched change, in its own scope and instance. */
/* @cost O(looks x node_sets x node_sets) per patch; as look_eval_keyed for each data condition; bounded: an entry's sets x node_sets summed over a node's entries is node_sets x node_sets */
static void look_restate(ctx_t base)
{
    uint32_t now = lv_tick_get();
    for (look_node_t *n = s_looks; n; n = n->next) {
        if (n->own_state) continue;   /* an `each` item or a sheet reads its own state when it is built */
        bool any = false, waits = false;
        for (uint8_t k = 0; k < n->n; k++) {
            look_entry_t *en = &n->entry[k];
            if (en->cond != LC_BIND && en->cond != LC_CHANGE) continue;
            look_scope_t scope = look_scope(n);
            base.fs = scope.fs;
            repeat_scope_swap(&base, &scope.rs);
            any |= look_eval_keyed(n, en, &base, now);
            waits |= look_waits(en);
            repeat_scope_swap(&base, &scope.rs);
        }
        if (waits) look_move(n);
        if (any) look_changed(n, now);
    }
}

static uint16_t s_cap_carry;

/* A recorded node as it stands, kept to carry across a rebuild of its screen. */
static void look_carry_add(const look_node_t *p)
{
    if (!p->key || !trig_grow((void **) &s_carry, &s_cap_carry, s_n_carry, sizeof *s_carry, 4)) return;
    look_node_t *copy = lumilang_malloc(look_bytes(p));
    if (!copy) return;
    *copy = *p;
    copy->entry = (look_entry_t *) (copy + 1);
    copy->set = (look_set_t *) (copy->entry + p->n);
    copy->track = (look_track_t *) (copy->set + look_n_sets(p));
    memcpy(copy->entry, p->entry, p->n * sizeof *p->entry);
    memcpy(copy->set, p->set, look_n_sets(p) * sizeof *p->set);
    memcpy(copy->track, p->track, p->n_tracks * sizeof *p->track);
    s_carry[s_n_carry++] = copy;
}

/* Before a screen build: a new document carries nothing; the same one carries its live nodes, and those its old widgets left. */
/* @cost O(looks + carry) per screen build; carry = nodes kept across a rebuild */
static void look_begin(bool fresh)
{
    s_look_gone = false;
    if (fresh) {
        look_carry_drop();
        s_layer_said = false;
    }
    for (look_node_t *p = s_looks; !fresh && p; p = p->next) look_carry_add(p);
}

/* @cost O(carry) per call; carry = s_n_carry */
static void look_carry_drop(void)
{
    for (uint16_t i = 0; i < s_n_carry; i++) free(s_carry[i]);
    free(s_carry);
    s_carry = NULL;
    s_n_carry = s_cap_carry = 0;
}

/* A build done: the scratch its nodes were collected in goes, so a screen at rest holds none. */
static void look_stop(void)
{
    free(s_scr_entry);
    free(s_scr_set);
    s_scr_entry = NULL;
    s_scr_set = NULL;
    s_cap_scr_entry = s_cap_scr_set = s_n_scr_entry = s_n_scr_set = 0;
}

/* The tracked screen went with no build after it: the carry goes, and the widgets it leaves carry nothing. */
/* @cost O(carry) per call; as look_carry_drop */
static void look_forget(void)
{
    look_stop();
    look_carry_drop();
    s_look_gone = true;
}

/* A retheme recoloured the looks: each drawn one written again, at rest and under its node's state. @req UI-66 */
/* @cost O(looks x tracks + looks x looks + looks x ptx x instr) per retheme; bounded: look_put_object's other write terms reach only the rotate and scale tracks */
static void look_rewrite(void)
{
    for (look_node_t *n = s_looks; n; n = n->next)
        for (uint8_t i = 0; i < n->n_tracks; i++)
            if (n->track[i].flags & LT_DRAWN) look_put_object(n, &n->track[i], n->track[i].drawn, false);
}
