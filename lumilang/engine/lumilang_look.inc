#pragma once
/* A node's `while` looks, layered in list order, and its `on` motions (SPEC.md section 9). A part of lumilang.c. @req UI-66 @lumilang-cap while */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

#define LOOK_NODE_ENTRIES 35      /* a node's classes' entries and its own, and its built-in kind's three; the schema's while maxItems is 16 */

/* The rows a document states, then the rows only a built-in kind's looks name: the recolour laid over a control and its opacity, the px a press grows it, and how far a toggle's knob has slid (a toggle's track is the recolour row's). */
enum { LP_BG, LP_BG_OPA, LP_TEXT, LP_TINT, LP_BORDER, LP_RADIUS, LP_OPA, LP_ARC, LP_TRACK, LP_ROTATE, LP_SCALE, LP__DOC, LP_SHADE = LP__DOC, LP_SHADE_OPA, LP_GROW, LP_SLIDE, LP__N };
enum { LC_STATE, LC_BIND, LC_TAP, LC_HOLD, LC_CHANGE };   /* what an entry's condition is */
enum { LE_IDLE, LE_ON, LE_DONE };                         /* a timeline: off, running, a count played out and held */

/* The document key each look is stated under, and which looks are colours (the rest are numbers). */
static const unsigned char LOOK_KEY[LP__N] = {
    [LP_BG] = LUMIK_BACKGROUND_COLOR, [LP_BG_OPA] = LUMIK_BACKGROUND_OPACITY, [LP_TEXT] = LUMIK_COLOR, [LP_TINT] = LUMIK_TINT,
    [LP_BORDER] = LUMIK_BORDER_COLOR, [LP_RADIUS] = LUMIK_BORDER_RADIUS, [LP_OPA] = LUMIK_OPACITY, [LP_ARC] = LUMIK_ARC_COLOR,
    [LP_TRACK] = LUMIK_TRACK_COLOR, [LP_ROTATE] = LUMIK_ROTATE, [LP_SCALE] = LUMIK_SCALE,
};
#define LOOK_COLOURS (1u << LP_BG | 1u << LP_TEXT | 1u << LP_TINT | 1u << LP_BORDER | 1u << LP_ARC | 1u << LP_TRACK | 1u << LP_SHADE)
#define LOOK_IS_COLOUR(lp) ((LOOK_COLOURS >> (lp)) & 1u)

/* A look's value: a colour or a number, by its property; a document set's is compared whole: look_value() sets all of it. */
typedef union {
    int32_t num;   // namecheck: ok the field name the look files read as v.num, as LVGL's style value had it
    lv_color_t color;
} look_value_t;
_Static_assert(sizeof(look_value_t) == sizeof(int32_t), "the union's first member covers it");

/* A colour as a look value with all four bytes set: storing `color` alone leaves the fourth unspecified (C11 6.2.6.1). */
static look_value_t look_colour(lv_color_t colour)
{
    uint32_t word = 0;
    memcpy(&word, &colour, sizeof colour);
    return (look_value_t) { .num = (int32_t) word };
}

/* One property an entry sets: its look, and the pass or the move that takes it there. */
LUMILANG_UNPADDED_BEGIN
typedef struct {
    look_value_t to, from;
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
    uint8_t unused[3];
} look_time_t;
LUMILANG_UNPADDED_END

/* One entry of a node. */
LUMILANG_UNPADDED_32BIT_BEGIN
typedef struct {
    lumiv_t en;                      /* re-read after a patch, in its node's scope */
    uint16_t ms, min;             /* the entry's own pass; the least it stays once on (`min`) */
    uint16_t first_set;
    int16_t repeat;               /* 0: held; N passes; -1 until it drops */
    union {
        struct {
            uint8_t state;        /* LC_STATE: a TST bit */
            uint8_t spare[3];
            uint32_t since;       /* LC_STATE, LC_BIND: when it last came on */
        };
        uint32_t last[2];         /* LC_CHANGE: the value last seen, a double's bits copied in and out: no 8-byte alignment */
    };
    bool kind;                    /* a built-in's: its sets are the tree's (look_node_t.kind_set) */
    uint8_t cond, dir, n_sets;
    bool alternate : 1, holds : 1, has_last : 1, wants : 1, split : 1, names_state : 1, spare_bit : 1, unused_bit : 1;   /* wants: the condition itself; holds: the entry, kept on through `min`; names_state: its value string names an interaction state */
    uint8_t keys;                 /* the key buckets its last restate read (s_rd_keys, UI-57) */
    uint8_t unused[2];
    look_time_t tl;
} look_entry_t;
LUMILANG_UNPADDED_32BIT_END
_Static_assert(offsetof(look_entry_t, since) + sizeof(uint32_t) == offsetof(look_entry_t, kind), "the union's first member covers it");

/* One property a node's looks name: its own look, what is drawn, and a move in flight. */
typedef struct {
    look_value_t base, drawn, tw_from;
    uint32_t tw_t0;
    uint16_t tw_ms;
    int8_t owner;                 /* the entry that has it, -1 none */
    uint8_t lp, tw_curve, flags;
    uint8_t tw_fin;               /* 1 + the entry whose pass this move finishes, 0 none: it ends on that pass's end (UI-67) */
} look_track_t;

enum { LT_DRAWN = 1, LT_TWEEN = 2, LT_HELD = 4, LT_DIRTY = 8, LT_KIND = 16, LT_AWAY = 32, LT_SHARED = 64 };   /* LT_HELD: `drawn` is what the glass showed before a rebuild; LT_DIRTY: look_frame wants the record written, the caller writes it and calls look_written; LT_AWAY: a transform off its identity; LT_KIND: a built-in's entry names it, LT_SHARED: so does a document's */

/* A record's document looks as lumilang_look.inc reads them (tlook_open(), tlook_carried()); a carry copies it with its block. */
typedef struct {
    look_entry_t *entry;          /* a built-in kind's entries first (kind_count), then the document's */
    look_set_t *set;              /* the document's sets */
    look_set_t *kind_set;         /* the built-in entries' sets: the tree's, read only (tlook_kind_resolve) */
    look_track_t *track;
    uint32_t key;                 /* 0: not carried across a rebuild */
    uint32_t sig;                 /* its looks: each entry's node, condition and properties - a carry matches it too */
    uint8_t n, n_tracks;
    uint8_t kind_count;           /* the first kind_count of n are a built-in's */
    uint8_t states;               /* the record's TST bits its `while` entries read: set where a pass reads them (tlook_states, tlook_binds) */
    look_value_t shown;           /* what look_frame leaves to write while a track is LT_DIRTY */
    bool image, arc;              /* the record draws a picture's tint, or an arc's lit and unlit strokes */
} look_node_t;

static bool s_layer_said, s_layer_dirty;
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

/* An entry's sets: the node's own, or for a built-in's the tree's. */
static look_set_t *look_entry_sets(const look_node_t *node, const look_entry_t *entry)
{
    return (entry->kind ? node->kind_set : node->set) + entry->first_set;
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
    for (uint8_t set_index = 0; set_index < en->n_sets; set_index++) {
        uint32_t span = look_span(en, &look_entry_sets(n, en)[set_index]);
        if (span > hi) hi = span;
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

static look_value_t look_mix(uint8_t lp, look_value_t a, look_value_t b, int32_t p)
{
    look_value_t v;
    if (LOOK_IS_COLOUR(lp)) {
        int32_t m = p * 255 / TRIG_SPAN;
        v.color = lv_color_mix(b.color, a.color, (uint8_t) (m < 0 ? 0 : m > 255 ? 255 : m));
        return v;
    }
    int32_t gap = b.num - a.num;   /* hazard: exact while b - a fits int32 (look_value()'s clamps) and |p| < 2^21 (a curve's) */
    v.num = (int32_t) ((uint32_t) a.num + (uint32_t) (gap / TRIG_SPAN) * (uint32_t) p + (uint32_t) (gap % TRIG_SPAN * p / TRIG_SPAN));
    if (lp == LP_BG_OPA || lp == LP_OPA || lp == LP_SHADE_OPA) v.num = v.num < 0 ? 0 : v.num > 255 ? 255 : v.num;
    else if (lp != LP_ROTATE && v.num < 0) v.num = 0;
    return v;
}

static bool look_same(uint8_t lp, look_value_t a, look_value_t b)
{
    return LOOK_IS_COLOUR(lp) ? lv_color_eq(a.color, b.color) : a.num == b.num;
}

/* ------------------------------------------------------------ resolve --- */

/* @cost O(sets) per call; sets <= LP__N */
static const look_set_t *look_set_of(const look_node_t *n, const look_entry_t *en, uint8_t lp)
{
    for (uint8_t i = 0; i < en->n_sets; i++)
        if (look_entry_sets(n, en)[i].lp == lp) return &look_entry_sets(n, en)[i];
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
static look_value_t look_target(look_node_t *n, uint8_t lp, int i, uint32_t now)
{
    if (i < 0) return look_track(n, lp)->base;
    const look_entry_t *en = &n->entry[i];
    const look_set_t *s = look_set_of(n, en, lp);
    if (!LUMILANG_TIMED || !en->repeat || !s->ms_pass) return s->to;   /* held, or a duration of 0: it snaps and holds `to` */
    look_value_t from = s->from_given ? s->from : look_target(n, lp, look_owner_below(n, lp, i), now);
    /* A class that does not animate: a count shows its end; a loop is not drawn. */
    if (!look_animates()) return en->repeat > 0 ? look_mix(lp, from, s->to, look_frac(en, s, look_span(en, s))) : from;
    return look_mix(lp, from, s->to, look_frac(en, s, look_su(n, en, s, now)));
}

/* ------------------------------------------------------------- glass --- */

/* A look's turn of a shape, drawn through its points. */
/* @cost O(ptx x instr + depth x surfs) per write; as line_layout and line_repaint */
static void look_turn_shape(line_draw_t *shape, look_value_t v)
{
    int moved = 0;
    shape->spin = (float) v.num / 10.0f;
    line_layout(shape);
    line_was_t was;
    line_was_take(shape, &was);
    line_repaint(shape, &was, line_project(shape, shape->lay_w, shape->lay_h), &moved);
}

/* What `t` shows at `now` under its owner, a move included; `*moving` whether it will move again. */
/* @cost O(node_sets) per call; as look_target */
static look_value_t look_shows(look_node_t *n, const look_track_t *t, uint32_t now, bool *moving)
{
    look_value_t v = look_target(n, t->lp, t->owner, now);
    *moving = false;
    if (t->owner >= 0 && look_animates()) {
        const look_entry_t *en = &n->entry[t->owner];
        *moving = en->repeat && en->tl.phase == LE_ON && look_set_of(n, en, t->lp)->ms_pass;
    }
    int32_t in = (int32_t) (now - t->tw_t0);   /* below 0: a move that starts later (a reveal's stagger) holds its `tw_from` */
    if ((t->flags & LT_TWEEN) && in < (int32_t) t->tw_ms) {
        if (t->tw_fin && t->tw_fin <= n->n) v = look_set_of(n, &n->entry[t->tw_fin - 1], t->lp)->to;
        v = in < 0 ? t->tw_from : look_mix(t->lp, t->tw_from, v, trig_curve(t->tw_curve, (uint32_t) in, t->tw_ms));
        *moving = true;
    }
    return v;
}

/* Whether `v` of `lp` draws nothing: an opacity LVGL's draw skips (LV_OPA_MIN and under). */
static bool look_unseen(uint8_t lp, look_value_t v)
{
    return (lp == LP_BG_OPA || lp == LP_OPA) && v.num <= LV_OPA_MIN;
}

/* Whether the glass shows `a` and `b` of `lp` alike. */
static bool look_shown_same(uint8_t lp, look_value_t a, look_value_t b)
{
    return look_same(lp, a, b) || (look_unseen(lp, a) && look_unseen(lp, b));
}

/* Whether `t`'s move, at `v` now, draws nothing more: on a curve that does not overshoot, to a look that holds still
 * and draws nothing either. */
/* @cost O(node_sets + tracks) per call; as look_target */
static bool look_move_unseen(look_node_t *n, const look_track_t *t, look_value_t v, uint32_t now)
{
    return (t->flags & LT_TWEEN) && !t->tw_fin && t->tw_curve < LUMILANG_CURVE_OVERSHOOT && look_unseen(t->lp, v)
           && (t->owner < 0 || !n->entry[t->owner].repeat) && look_unseen(t->lp, look_target(n, t->lp, t->owner, now));
}

/* Whether a property rests: no entry owns it and no move is in flight. */
static bool look_settled(const look_track_t *track)
{
    return track->owner < 0 && !(track->flags & LT_TWEEN);
}

/* A property's frame at `now`; whether it still moves. Marked LT_DIRTY only when the glass would show it differently
 * from the last one set (the record is written with `n->shown`, or its own look back, before look_written); a move
 * ends where it stops showing. */
/* @cost O(node_sets) per property per frame; as look_shows */
static bool look_frame(look_node_t *n, look_track_t *t, uint32_t now)
{
    bool moving;
    look_value_t v = look_shows(n, t, now, &moving);
    if ((t->flags & LT_TWEEN) && (int32_t) (now - t->tw_t0) >= (int32_t) t->tw_ms) {
        t->flags &= (uint8_t) ~LT_TWEEN;
        if (t->tw_fin && t->tw_fin <= n->n) ((look_set_t *) look_set_of(n, &n->entry[t->tw_fin - 1], t->lp))->u0 = 0;   /* its pass is done: on again starts a new one */
        t->tw_fin = 0;
    }
    if (look_move_unseen(n, t, v, now)) {
        t->flags &= (uint8_t) ~LT_TWEEN;
        v = look_shows(n, t, now, &moving);
    }
    if (look_settled(t)) {
        if (t->flags & LT_DRAWN) t->flags |= LT_DIRTY;
        else t->flags &= (uint8_t) ~LT_HELD;
        return false;
    }
    if (!(t->flags & LT_DRAWN) || (t->flags & LT_HELD) || !look_shown_same(t->lp, v, t->drawn)) {   /* held: `drawn` is where the move began, not what the glass shows */
        n->shown = v;
        t->flags |= LT_DIRTY;
    }
    return moving;
}

/* The record has been written for a track look_frame marked LT_DIRTY: the track stands as drawn, or, settled, gone. The write reads the track as it was, so this follows it. */
static void look_written(const look_node_t *node, look_track_t *track)
{
    if (look_settled(track)) {
        track->flags &= (uint8_t) ~(LT_DRAWN | LT_HELD | LT_DIRTY);
        return;
    }
    track->drawn = node->shown;
    track->flags = (uint8_t) ((track->flags | LT_DRAWN) & ~(LT_HELD | LT_DIRTY));
}

/* Where a property is at `now`: what the glass shows, or showed before a rebuild made the widget again. */
/* @cost O(node_sets) per call; as look_shows */
static look_value_t look_now(look_node_t *n, const look_track_t *t, uint32_t now)
{
    bool moving;
    return (t->flags & LT_HELD) ? t->drawn : look_shows(n, t, now, &moving);
}

/* How long a move to a new owner takes, and the set that times it: the entry arriving on top, else the one leaving; a move turning back takes the time it had run, so in and out stay symmetric. */
/* @cost O(sets) per call; as look_set_of */
static uint16_t look_move_ms(look_node_t *n, const look_track_t *t, int was, int now_owner, look_value_t to, uint32_t now,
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
    look_value_t from = look_now(n, t, now);
    t->owner = (int8_t) now_owner;
    look_value_t to = look_target(n, t->lp, now_owner, now);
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

/* One track's owner found again and its frame at `now`: `snap` takes a new owner at once and drops a move in flight, else the change is retimed as a move; whether it still moves. */
/* @cost O(node_sets) per track; as look_frame */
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

/* How far apart two values are: a number's difference, a colour's largest channel difference. */
static int32_t look_gap(uint8_t lp, look_value_t a, look_value_t b)
{
    if (!LOOK_IS_COLOUR(lp)) return a.num > b.num ? a.num - b.num : b.num - a.num;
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
    look_value_t shows = look_target(n, s->lp, i, now), under = look_target(n, s->lp, look_owner_below(n, s->lp, i), now);
    look_value_t from = s->from_given ? s->from : under;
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
        look_set_t *set = &look_entry_sets(n, en)[k];
        set->back_ms = look_back_ms(n, i, set, now);
        if (en->repeat < 0) set->u0 = look_su(n, en, set, now);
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

/* Records: an entry that comes on again with neither a finish of its own (look_resume()'s test) nor its way back
 * running starts its passes over, its phase counted from the tick its condition turned true, as a fresh build at that
 * state starts it (DEC-264); one back on mid-way goes on forward, its count kept (SPEC section 9, UI-67). */
/* @cost O(tracks + sets) per entry that comes on; tracks and sets <= LP__N */
static bool look_restarts(look_node_t *node, look_entry_t *entry, uint32_t now)
{
    for (const look_track_t *track = node->track; track < node->track + node->n_tracks; track++)
        if (track->tw_fin == (uint8_t) (entry - node->entry) + 1 && (track->flags & LT_TWEEN) && now - track->tw_t0 < track->tw_ms) return false;
    look_set_t *set = look_entry_sets(node, entry), *end = set + entry->n_sets;
    for (const look_set_t *pass = set; pass < end; pass++)
        if (now - entry->tl.t0 < pass->back_ms) return false;   /* look_drop() timed the way back from the entry's tl.t0 */
    for (; set < end; set++) set->u0 = 0;
    return true;
}

/* An entry's condition turned. On, its passes run from where they stopped; off, they stop and its properties move back from where they are. */
/* @cost O(sets x node_sets) per condition change; as look_drop */
static void look_turn(look_node_t *n, look_entry_t *en, bool on, uint32_t now)
{
    if (!LUMILANG_TIMED || !en->repeat) {
        en->holds = on;
        return;
    }
    look_time_t *t = &en->tl;
    if (on && t->phase == LE_IDLE) {
        if (en->repeat < 0) look_resume(n, en, now);
        uint32_t hi = look_entry_span(n, en), u = t->u0;
        if (look_restarts(n, en, now)) u = 0;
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
    for (uint8_t set_index = 0; w && set_index < en->n_sets; set_index++) w = LV_MAX(w, look_entry_sets(n, en)[set_index].ms_in);
    return look_animates() ? w : 0;
}

/* A `state` or data condition turned: the entry comes on at once, and goes once `min` has run; true when it turned now. */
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
/* Out of line: inlined into tlook_tick(), it costs every moving look's frame more. */
static __attribute__((noinline)) bool look_release(look_node_t *n, look_entry_t *en, uint32_t now, bool *waits)
{
    if (!en->holds || en->wants || look_oneshot(en)) return false;   /* the test inline: -Os calls a helper out of line, once per entry per frame */
    if (now - en->since < look_min_ms(n, en)) return *waits = true, false;
    look_turn(n, en, false, now);
    return true;
}

/* A running timeline at `now`: a count that played out is held; true where a one-shot ended. */
/* @cost O(tracks x node_sets + sets x sets) per entry per frame; a one-shot that ended walks look_target once per track, a loop calls look_su once per set */
/* Out of line: inlined into tlook_tick(), it costs every moving look's frame more. */
static __attribute__((noinline)) bool look_tick(look_node_t *n, look_entry_t *en, uint32_t now)
{
    look_time_t *t = &en->tl;
    if (!LUMILANG_TIMED || !en->repeat || t->phase != LE_ON) return false;
    if (en->repeat < 0) {   /* a loop keeps each property's phase in its own cycle: time never wraps it */
        for (uint8_t k = 0; k < en->n_sets; k++) {
            look_set_t *s = &look_entry_sets(n, en)[k];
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

static void look_carry_drop(void);
static void look_carry_add(const look_node_t *p);

/* -------------------------------------------------------------- layers --- */

#define LOOK_LAYER_RESERVE (8u * 1024u)   /* hazard: a transform's scratch rows and masks come from the same pool */
#define LOOK_LAYER_HYST (4u * 1024u)      /* a node drawn untransformed takes its layer back only with this to spare */

/* One transform layer's pool for a `width` x `height` node: its area + `pad` a side at 4 B, cut to the display and,
 * unless it turns, to a band's rows back through `scale`. A record's layer is counted here too (tlook_layer_need()). */
static uint32_t look_layer_area(int32_t width, int32_t height, int32_t pad, int32_t scale, bool turns)
{
    width = LV_MIN(width, surface_width()) + 2 * pad;
    height = LV_MIN(height, surface_height()) + 2 * pad;
    const lv_draw_buf_t *band = lv_display_get_buf_active(surface_display());
    if (band && !turns) height = LV_MIN(height, (int32_t) band->header.h * LV_SCALE_NONE / scale + 2 * pad);
    return (uint32_t) width * (uint32_t) height * 4u;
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

/* ------------------------------------------------------------ triggers --- */

static const uint8_t LOOK_STATE_BITS[] = { TST_PRESSED, TST_CHECKED, TST_DISABLED, TST_FOCUSED, TST_DRAGGING, TST_EDITED };
static const char LOOK_NAMES[] = "pressed checked disabled focused dragging edited ";

typedef struct {
    value_user_t user;
    uint8_t states;   /* the node's TST bits */
} look_user_t;

/* An interaction state as a read-only name (LOOK_STATE_BITS's order, in the node's states), else the context's key. */
/* @cost O(1) per lookup; bounded: six names, then as value_lookup */
static bool look_lookup(void *user, const char *name, unsigned len, value_result_t *out)
{
    const char *f = LOOK_NAMES;
    unsigned k = 0;
    for (const char *sp; (sp = strchr(f, ' ')); f = sp + 1, k++) {
        if ((unsigned) (sp - f) != len || memcmp(f, name, len)) continue;
        *out = (value_result_t) { .number = ((const look_user_t *) user)->states & LOOK_STATE_BITS[k] ? 1.0f : 0.0f };
        return true;
    }
    return value_lookup(user, name, len, out);
}

/* A `while` entry's condition, the value string in its `state`, read in `c` against the node's states. @req FMT-29 */
/* @cost O(program) per read; program <= VALUE_PROGRAM_MAX bytes */
static bool look_holds(const look_node_t *node, const ctx_t *c, const look_entry_t *en)
{
    lumiv_t st = lumiv_get(en->en, LUMIK_STATE);
    value_context_t x;
    value_result_t r;
    look_user_t user = { { c, st.s, NULL }, node->states };
    return value_read(c, st, repeat_i_of(c), repeat_total_of(c), &x, &r, NULL, look_lookup, &user) && (r.is_text ? r.length != 0 : number_nonzero(r.number));
}

/* A one-shot's trigger: it plays through, and a trigger mid-play does not restart it; true when it starts now. */
static bool look_play(look_entry_t *entry, uint32_t now)
{
    if (!LUMILANG_TIMED || !entry->repeat || entry->tl.phase == LE_ON || !look_animates()) return false;   /* a duration of 0, or a still class: nothing to see */
    entry->tl = (look_time_t) { .t0 = now, .phase = LE_ON };
    entry->holds = true;
    return true;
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
        return look_want(n, en, look_holds(n, c, en), now);
    }
    if (en->cond != LC_CHANGE || !en->repeat || !is_cond_ref(en->en)) return false;
    double v;
    if (!look_read_value(c, en->en, &v)) return false;
    bool turned = look_watch_moved(en, v);
    memcpy(en->last, &v, sizeof v);
    en->has_last = true;
    return turned && look_play(en, now);
}

/* -------------------------------------------------------------- build --- */

#define LOOK_ROTATE_MAX 100000   /* degrees; hazard: look_back_ms multiplies a gap by a pass of up to LUMILANG_EASE_CAP_MS in 32 bits */
#define LOOK_SCALE_MAX 400000    /* percent; the same gap bound in 256ths, and 256 x it fits int32 */

/* A document's value in LVGL's units: tenths of a degree for a turn, a share of 256 for a scale. */
/* @cost O(program) per call; a length may be a value string, one program of <= 64 instructions */
static look_value_t look_value(ctx_t *c, uint8_t lp, lumiv_t v)
{
    look_value_t out = { 0 };
    if (LOOK_IS_COLOUR(lp)) out = look_colour(token_of(v));
    else if (lp == LP_RADIUS) out.num = length_of(c, v, LUMIK_BORDER_RADIUS, "while", 0);
    else if (lp == LP_SCALE) out.num = clampi(lumiv_int(v, 100), -LOOK_SCALE_MAX, LOOK_SCALE_MAX) * LV_SCALE_NONE / 100;
    else if (lp == LP_ROTATE) out.num = clampi(lumiv_int(v, 0), -LOOK_ROTATE_MAX, LOOK_ROTATE_MAX) * 10;
    else out.num = lumim_percent_opa(lumiv_int(v, 100));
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
/* The keys an entry reads besides its look: the rest are named, never applied. `$` and `expr` are the value an on.change
 * entry watches. */
static const unsigned char LOOK_KEYS[] = { LUMIK_STATE, LUMIK_DURATION, LUMIK_MIN, LUMIK__, LUMIK_EXPR,
                                           LUMIK_TIMING_FUNCTION, LUMIK_REPEAT, LUMIK_ALTERNATE, LUMIK_DIRECTION, LUMIK_EMIT, LUMIK_NAV, LUMIK_SET };

/* The built-in kinds' looks, as row data. A kind is a run of state entries, each a run of sets; a set's value is a colour,
 * a theme token, a number or dpx. Checked is a covering red fill with white text, pressed the third surface darkened by
 * 35 and grown 3 dpx, disabled a grey recolour over half; a later entry lies over an earlier one. */
enum { LK_NUMBER, LK_COLOUR, LK_TOKEN, LK_DPX };
typedef struct { uint8_t row, source; uint32_t value; } look_kind_set_t;
static const look_kind_set_t LOOK_KIND_SETS[] = {
    { LP_BG, LK_COLOUR, 0xF44336 }, { LP_BG_OPA, LK_NUMBER, LV_OPA_COVER }, { LP_TEXT, LK_COLOUR, 0xFFFFFF },   /* checked */
    { LP_BG, LK_TOKEN, LUMIVV_SURFACE_3 }, { LP_SHADE, LK_COLOUR, 0x000000 }, { LP_SHADE_OPA, LK_NUMBER, 35 }, { LP_GROW, LK_DPX, 3 },   /* pressed */
    { LP_SHADE, LK_COLOUR, 0xE0E0E0 }, { LP_SHADE_OPA, LK_NUMBER, LV_OPA_50 },   /* disabled */
    { LP_GROW, LK_DPX, 3 },   /* a slider's pressed knob */
    { LP_SHADE, LK_TOKEN, LUMIVV_ACCENT }, { LP_SHADE_OPA, LK_NUMBER, LV_OPA_COVER }, { LP_SLIDE, LK_NUMBER, 256 },   /* a toggle's checked: the accent track covering, the knob across */
};
static const struct { uint8_t state, n_sets; } LOOK_KIND_ENTRIES[] = {
    { TST_CHECKED, 3 }, { TST_PRESSED, 4 }, { TST_DISABLED, 2 }, { TST_PRESSED, 1 }, { TST_CHECKED, 3 },
};
#define LOOK_KIND_ENTRY_MAX 3u   /* the most entries a kind has */
static const struct { uint8_t first, n; } LOOK_KINDS[] = { { 0, 3 }, { 3, 1 }, { 4, 1 } };   /* a button's, a slider's, a toggle's */

/* Whether a value string names an interaction state, as text: only then does its condition read the record's states. */
/* @cost O(len x names) per string; names = 6 */
static bool look_names_state(lumiv_t value)
{
    unsigned len = 0;
    const char *text = lumiv_span(value, &len);
    const char *name = LOOK_NAMES;
    for (const char *end; text && (end = strchr(name, ' ')); name = end + 1) {
        unsigned size = (unsigned) (end - name);
        for (unsigned at = 0; at + size <= len; at++)
            if (!memcmp(text + at, name, size)) return true;
    }
    return false;
}

/* An entry's state bit, or a value string read as its condition; false, logged, when it names none of them. */
/* @cost O(len x names) per entry; len = a value string's bytes, names = 6 */
static bool look_state_of(ctx_t *c, look_entry_t *en, lumiv_t obj)
{
    lumiv_t st = lumiv_get(obj, LUMIK_STATE);
    if (value_is(st)) return en->names_state = look_names_state(st), en->cond = LC_BIND, true;
    for (unsigned i = 0; i < sizeof STATE_KEY; i++)
        if (lumiv_is_str(st) && lumiv_vocab(st) == STATE_KEY[i]) en->state = LOOK_STATE_BITS[i];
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
        for (uint8_t lp = 0; lp < LP__DOC; lp++) look |= LOOK_KEY[lp] == k;
        if (look || key_in(LOOK_KEYS, sizeof LOOK_KEYS, k)) continue;
        unsigned klen = 0;
        const char *ks = luminode_key_span(v.d, v.h, &klen);
        LUMILOG(W, 60, "'%.*s' in a while entry is not a look; not applied", (int) klen, ks ? ks : "");
        if (c->rep) c->rep->ignored_props++;
    }
    bool oneshot = look_oneshot(en);
    if (!LUMILANG_TIMED && (oneshot || lumiv_ok(lumiv_get(obj, LUMIK_REPEAT)))) s_part_left_out = "timed";   /* the part is left out */
    en->repeat = look_repeat(c, lumiv_get(obj, LUMIK_REPEAT), oneshot);
    lumiv_t alt = lumiv_get(obj, LUMIK_ALTERNATE), dir = lumiv_get(obj, LUMIK_DIRECTION);
    en->alternate = lumiv_ok(alt) ? lumiv_is_true(alt) : oneshot || en->repeat < 0;
    en->dir = !lumiv_is_str(dir) ? DIR_ANY : lumiv_vocab(dir) == LUMIVV_UP ? DIR_UP : lumiv_vocab(dir) == LUMIVV_DOWN ? DIR_DOWN : DIR_ANY;
    return true;
}

/* A state's role timing: a `pressed` look in at press_down and out at press_up, any other over the state role. */
static void look_role(uint8_t state, uint16_t *in, uint16_t *out, uint8_t *curve)
{
    lumilang_motion_t st = trig_state_motion();
    bool press = state == TST_PRESSED;
    lumilang_display_t disp = lumilang_theme_cfg()->display;
    *in = press ? (uint16_t) lumilang_motion_for(LUMILANG_MOTION_PRESS_DOWN, disp, 0).ms : (uint16_t) st.ms;
    *out = press ? (uint16_t) lumilang_motion_for(LUMILANG_MOTION_PRESS_UP, disp, 0).ms : (uint16_t) st.ms;
    *curve = (uint8_t) (press ? LUMILANG_ROLE_PRESS_UP_CURVE : st.curve);
}

/* An entry's timing: its own, else its state's role. */
/* @cost O(1) per entry; as look_ms_pair */
static void look_timing(look_entry_t *en, lumiv_t obj, uint16_t *in, uint16_t *out, uint8_t *curve)
{
    look_role(en->state, in, out, curve);
    lumiv_t d = lumiv_get(obj, LUMIK_DURATION);
    if (lumiv_ok(d)) en->split = look_ms_pair(d, (uint16_t) trig_state_motion().ms, in, out);
    *curve = look_curve(lumiv_get(obj, LUMIK_TIMING_FUNCTION), *curve);
    en->ms = lumiv_ok(d) ? *in : LUMILANG_ROLE_VALUE_MS;
    en->min = lumiv_ok(lumiv_get(obj, LUMIK_MIN)) ? look_ms(lumiv_get(obj, LUMIK_MIN), 0, lumilang_motion_cap_ms(), "min") : 0;
    if ((en->repeat && !en->ms) || !LUMILANG_TIMED) en->repeat = 0;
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
    for (uint8_t lp = 0; lp < LP__DOC; lp++) {
        lumiv_t v = lumiv_get(obj, LOOK_KEY[lp]);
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

static const unsigned char ON_KEY[] = { LUMIK_TAP, LUMIK_HOLD, LUMIK_CHANGE };
static const uint8_t ON_COND[] = { LC_TAP, LC_HOLD, LC_CHANGE };

/* @cost O(props) per call; props <= LP__N */
static bool look_moves(lumiv_t act)
{
    for (uint8_t lp = 0; lumiv_is_obj(act) && lp < LP__DOC; lp++)
        if (lumiv_ok(lumiv_get(act, LOOK_KEY[lp]))) return true;
    return false;
}

/* @cost O(items x keys + items x props) per list; items = the list's entries (schema maxItems 16), as look_entry */
static void look_list(ctx_t *c, look_node_t *n, lumiv_t list)
{
    LUMIV_FOREACH(en, list) look_entry(c, n, en, LC_STATE);   /* look_state_of() makes a value string LC_BIND */
}

/* The node's classes' entries, in `class` order, then its own `while`, then its `on` motions. */
/* @cost O(classes x items x keys + classes x items x props) per node; classes <= 8, the node's class names, as look_list */
/* Always inline: in a grown tree_read() the compiler puts it out of line, a call per node on every build. */
LUMIV_INLINE void look_collect(ctx_t *c, look_node_t *n, lumiv_t node)
{
    for (int i = 0; i < c->n_cls; i++) look_list(c, n, lumiv_get(cls_node(c, i), LUMIK_WHILE));
    look_list(c, n, P(c, node, LUMIK_WHILE));
    lumiv_t on = P(c, node, LUMIK_ON);
    for (unsigned i = 0; i < sizeof ON_KEY; i++)
        if (look_moves(lumiv_get(on, ON_KEY[i]))) look_entry(c, n, lumiv_get(on, ON_KEY[i]), ON_COND[i]);
}

/* A node's sets: contiguous, to its last entry's end. */
static size_t look_n_sets(const look_node_t *n)
{
    return n->n > n->kind_count ? (size_t) n->entry[n->n - 1].first_set + n->entry[n->n - 1].n_sets : 0;
}

/* A node's block size: its entries, their sets and its tracks. */
static size_t look_bytes(const look_node_t *n)
{
    return sizeof *n + n->n * sizeof *n->entry + look_n_sets(n) * sizeof *n->set + n->n_tracks * sizeof *n->track;
}

typedef struct { bool state, tap, hold, change; } look_triggers_t;

/* A node's looks as a carry matches them: each entry's node, condition and properties (a conditional class swaps these). */
/* @cost O(node_sets) per node; bounded: each set visited once */
static uint32_t look_sig(const look_node_t *n)
{
    uint32_t sig = LUMIM_FNV0;
    for (uint8_t k = 0; k < n->n; k++) {
        uint32_t parts[3] = { n->entry[k].en.h, n->entry[k].cond, n->entry[k].n_sets };
        for (int j = 0; j < 3; j++) sig = lumim_fnv_word(sig, parts[j]);
        for (uint8_t set_index = 0; set_index < n->entry[k].n_sets; set_index++) sig = lumim_fnv_word(sig, look_entry_sets(n, &n->entry[k])[set_index].lp);
    }
    return sig;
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
            n->track[k].flags &= (uint8_t) ~LT_DRAWN;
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
        bool on = en->cond == LC_STATE ? (n->states & en->state) != 0 : look_holds(n, c, en);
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
    copy->kind_set = NULL;   /* the tree's table goes with the tree: a carried node is read by its signature and tracks only */
    memcpy(copy->entry, p->entry, p->n * sizeof *p->entry);
    memcpy(copy->set, p->set, look_n_sets(p) * sizeof *p->set);
    memcpy(copy->track, p->track, p->n_tracks * sizeof *p->track);
    s_carry[s_n_carry++] = copy;
}

/* Before a screen build: a new document carries nothing; the same one keeps what its records carried (tlook_carry). */
/* @cost O(carry) per screen build; carry = nodes kept across a rebuild */
static void look_begin(bool fresh)
{
    s_look_gone = false;
    if (fresh) {
        look_carry_drop();
        s_layer_said = false;
    }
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
