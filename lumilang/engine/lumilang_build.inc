#pragma once
/* One LVGL widget per document node. A part of lumilang.c. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* ----------------------------------------------------------------- build -- */

/* @req UI-31 - the schema's own `maximum` bound on `scale-ticks`
 * (lumilang.schema.json), restated here because the firmware parses the wire
 * document itself and does not re-run jsonschema against it - a build must
 * not trust that every document it is handed already passed lumilangcheck.
 * Ticks cost no extra widget regardless of count (repeats of one shape in
 * the scale's own group, lumilang_scale.inc), so this bound is a sanity
 * ceiling, not a budget one; it keeps a run inside a repeat's 127. */
#define LUMILANG_SCALE_MAX_TICKS 121

/* Whether an `each` is virtualised: only a row or col that scrolls along the axis its items line up on, the
 * one virt_measure() lays out; any other list builds in place. @req UI-15 */
static bool each_scrolls_along(ctx_t *context, lumiv_t node, flow_t flow, bool wrap)
{
    lumiv_t scroll = P(context, node, LUMIK_SCROLL);
    int axis = lumiv_is_str(scroll) ? lumiv_vocab(scroll) : LUMIVV_NONE;
    bool vertical = axis == LUMIVV_Y || axis == LUMIVV_BOTH;
    if ((flow != FLOW_ROW && flow != FLOW_COL) || (!vertical && axis != LUMIVV_X)) return false;
    return vertical == ((flow == FLOW_COL) != wrap);
}

/* An `each` that is not virtualised: its first `count` items built where literal children would be, so a grid gives
 * each a cell and a row, a wrap or a hugging col sizes to them. One build level deep: build_each() has returned. @req UI-15 */
/* @cost O(count) per build; count <= the each's limit */
static __attribute__((noinline)) void build_each_in_place(ctx_t *context, lv_obj_t *list, flow_t flow, lumiv_t kids, lumiv_t each,
                                                          int count, int cap)
{
    lumiv_t template_node = lumiv_at(kids, 0), items = bound(context, each);
    lumiv_t outer = context->scope;
    int outer_index = context->scope_idx;
    bool outer_keyed = context->keyed, outer_record = context->record;
    context->keyed = context->record;
    /* On the patch path its rows are recorded by its one LUMIP_LIST entry, not one by one. */
    if (context->record && list_place_record(context, list, items, template_node, each, flow, cap)) context->record = false;
    else if (context->record) lumip_stop_recording();
    int built = 0;
    LUMIV_FOREACH(item, items) {
        if (built == count) break;
        context->scope = item;
        context->scope_idx = built++;
        build(context, list, template_node, flow);
    }
    context->scope = outer;
    context->scope_idx = outer_index;
    context->keyed = outer_keyed;
    context->record = outer_record;
}

/* The most items an `each` built in place holds: the window each_charge() paid for, or the whole limit for a
 * wrapping list, which each_may_wrap() charged that. @req UI-15 @req CAP-1 */
static int each_room(lumiv_t each, bool wrap)
{
    bool paged;
    int margin, max = each_params(each, &paged, &margin), window = virt_window(margin);
    return wrap || max < window ? max : window;
}

/* The items past each_room() counted and named: a list that cannot scroll shows no more. */
static int each_in_place_count(ctx_t *context, lumiv_t node, int listed, int room)
{
    if (listed <= room) return listed;
    unsigned id_length = 0;
    const char *id = lumiv_span(P(context, node, LUMIK_ID), &id_length);
    context->rep->truncated += listed - room;
    LUMILOG(W, 163, "each '%.*s': %d of %d items built; a list that does not scroll along its items builds at most %d",
         (int) id_length, id ? id : "", room, listed, room);
    return room;
}

/* The list `list` binds, set up for realisation; NULL when it holds none or builds in place, `*in_place` items then. */
/* @cost O(1) per build; bounded: lumiv_at reads the one template child; a virtualised list builds in virt_resync() */
static __attribute__((noinline)) lumilang_virt_state_t *each_list(ctx_t *context, lv_obj_t *list, lumiv_t node, flow_t flow,
                                                              lumiv_t kids, lumiv_t each, int *in_place)
{
    unsigned nkids = lumiv_is_arr(kids) ? lumiv_len(kids) : 0;
    lumiv_t tmpl = nkids ? lumiv_at(kids, 0) : lumiv_none();
    if (!lumiv_ok(tmpl) || nkids != 1) {
        LUMILOG(W, 17, "each needs exactly one template child, has %u", nkids);
        context->rep->ignored_props++;
        return NULL;
    }
    lumiv_t items = bound(context, each);
    if (!lumiv_is_arr(items)) return NULL;           /* no items: an empty list */

    bool paged;
    int margin;
    int max = each_params(each, &paged, &margin);

    int total = (int) lumiv_len(items);
    if (total > max) {
        context->rep->truncated += total - max;
        LUMILOG(W, 18, "each: %d item(s) past limit %d were dropped", total - max, max);
    }
    bool wrap = lumiv_is_true(P(context, node, LUMIK_WRAP));
    if (!each_scrolls_along(context, node, flow, wrap)) {
        *in_place = each_in_place_count(context, node, total < max ? total : max, each_room(each, wrap));
        if (!*in_place) *in_place = -1;   /* in place with no rows: still recorded, so a patch can fill it */
        return NULL;
    }

    if (s_n_virt >= LUMILANG_VIRT_MAX) {
        LUMILOG(W, 19, "each: no room to virtualise a %dth list on one screen",
                 s_n_virt + 1);
        return NULL;
    }
    lumilang_virt_state_t *vt = lumilang_calloc(1, sizeof(*vt));
    if (!vt) return NULL;
    vt->doc = context->doc;
    vt->styles = context->styles.h;
    vt->state = context->state;
    vt->names = context->names;
    vt->arr = items;
    memcpy(vt->active, context->active, sizeof(vt->active));
    vt->at = later_of(context, tmpl, flow);
    vt->wrap = wrap;
    vt->keyed = context->record;
    vt->max = max;
    vt->pub.paged = paged;
    vt->pub.margin = margin;

    /* Realisation happens in settle_virt() and on every scroll, programmatic
     * ones included: both go through lv_obj_scroll_to_y/x(). */
    lv_obj_add_event_cb(list, virt_scroll_cb, LV_EVENT_SCROLL, vt);
    lv_obj_add_event_cb(list, virt_free_cb, LV_EVENT_DELETE, vt);

    s_virt_objs[s_n_virt] = list;
    s_virt_states[s_n_virt] = vt;
    s_n_virt++;
    return vt;
}

/* Its rows are realised long after build() has returned, so no widget inside a list is recorded. A list whose rows
 * read only their item stays on the patch path as one LUMIP_LIST entry; any other takes the screen off it. How many items
 * the caller then builds in place (build_each_in_place()), -1 for none yet, 0 for a virtualised list or none. @req UI-15 @req DEV-3 */
/* @cost O(nodes) per build; nodes = the template's subtree, list_record's walk */
static __attribute__((noinline)) int build_each(ctx_t *context, lv_obj_t *list, lumiv_t node, flow_t flow,
                                                lumiv_t kids, lumiv_t each)
{
    int in_place = 0;
    lumilang_virt_state_t *view = each_list(context, list, node, flow, kids, each, &in_place);
    if (in_place || !context->record) return in_place;   /* build_each_in_place() records it */
    if (!(view && list_record(context, list, view->arr, lumiv_at_scope(view->doc, view->at.node, view->at.fs), each)))
        lumip_stop_recording();
    return 0;
}

/* @cost O(1) per call; bounded: at most 10 digits */
static unsigned decimal_digits(int32_t v)
{
    unsigned d = 1;
    for (; v >= 10; v /= 10) d++;
    return d;
}

/* Nested repeats multiply past 2^32 widgets: a count is held here and refused, never wrapped and admitted. @req CAP-1 */
#define LUMILANG_COUNT_HELD (1 << 22)   /* 2^23 times a 255 repeat's 257 overflows int32 */
_Static_assert(LUMILANG_COUNT_HELD <= INT32_MAX / (LUMILANG_REPEAT_MAX_COUNT + 2), "a count plus a held count times a repeat's must fit int32");
_Static_assert(LUMILANG_EACH_LIMIT_MAX <= LUMILANG_REPEAT_MAX_COUNT, "a held count times an each's must fit int32");

/* repeat_count() of a repeat in the document, counted in sizes_clamped and logged when its written count is past the
 * schema's cap and so held there: numbered_walk() meets each repeat once per load. @req CAP-1 @req SEC-22 */
static int32_t repeat_count_reported(lumiv_t node)
{
    int32_t written = lumiv_int(lumiv_get(node, LUMIK_COUNT), 0);
    if (written > LUMILANG_REPEAT_MAX_COUNT) {
        s_guard.sizes_clamped++;
        LUMILOG(W, 171, "a repeat count of %d is past %d: %d copies are built, the rest dropped", (int) written,
             LUMILANG_REPEAT_MAX_COUNT, LUMILANG_REPEAT_MAX_COUNT);
    }
    return repeat_count(node);
}

/* The arena room instance_id_of() can take under `node`: inside `mult`
 * instances (0 outside any), every `id` numbered 0..mult-1, `*left` ids at most. */
/* @cost O(subtree + ids) per call; ids <= LUMILANG_INSTANCE_IDS, counted down in *left */
static size_t numbered_walk(lumiv_t node, int32_t mult, int *left)
{
    size_t n = 0;
    unsigned len = 0;
    lumiv_span(lumiv_get(node, LUMIK_ID), &len);
    /* Every number at the widest one's digits: a scrolled list numbers any 64. */
    size_t one = (len > 19 ? 19u : len) + 2 + decimal_digits(mult - 1);
    for (int32_t i = 0; len && i < mult && *left > 0; i++, (*left)--)
        n += one < LUMILANG_INSTANCE_ID_LEN ? one : LUMILANG_INSTANCE_ID_LEN;
    int32_t below = mult ? mult : 1, own = 0;
    lumiv_t each = lumiv_get(node, LUMIK_EACH);
    if (lumiv_is_obj(each)) {
        bool paged;
        int margin;
        own = each_params(each, &paged, &margin);
    } else if (lumiv_vocab(lumiv_get(node, LUMIK_TYPE)) == LUMIVV_REPEAT) {
        own = repeat_count_reported(node);
    }
    below = own ? below * own : mult;
    if (below > LUMILANG_COUNT_HELD) below = LUMILANG_COUNT_HELD;
    LUMIV_FOREACH(k, lumiv_get(node, LUMIK_CHILDREN)) n += numbered_walk(k, below, left);
    return n;
}

/* Room for every numbered id a render of `doc` can make, however it scrolls;
 * each instance numbers its definition's own. */
/* @cost O(scopes x definition) per build; scopes <= 2047, each walking its definition once */
static size_t numbered_needed(lumiv_t doc, const lumilang_scopes_t *t)
{
    int left = LUMILANG_INSTANCE_IDS;
    size_t n = numbered_walk(lumiv_get(doc, LUMIK_ROOT), 0, &left);
    LUMIV_FOREACH(l, lumiv_get(doc, LUMIK_LAYERS)) n += numbered_walk(lumiv_get(l, LUMIK_ROOT), 0, &left);
    for (uint16_t s = 1; s < t->n; s++)
        if (!t->s[s].copy) n += numbered_walk(lumiv_of(doc.d, t->s[s].def), 0, &left);
    return n;
}

/* A repeat's walk: what `c` held before it, and its children; its instance is `c`'s own repeat_i. */
typedef struct { repeat_scope_t rs; lumiv_t kids; uint32_t seed, outer; } repeat_walk_t;

/* The child after `k` to build, instance by instance; none once `c` holds what it held before. */
/* @cost O(count) per call; count <= 255 (LUMILANG_REPEAT_MAX_COUNT), the instances with no children it steps over */
static __attribute__((noinline)) lumiv_t repeat_next(ctx_t *c, repeat_walk_t *w, lumiv_t k)
{
    for (k = lumiv_next(k); !lumiv_ok(k); k = lumiv_first(w->kids)) {
        if (++c->repeat_i >= c->repeat_total) {
            c->repeat_path = w->outer;
            repeat_scope_swap(c, &w->rs);
            return lumiv_none();
        }
        c->repeat_path = lumim_fnv_word(w->seed, (uint32_t) c->repeat_i);
    }
    return k;
}

/* Repeat `node`'s walk begun, its first instance swapped into `c`; its first child to build. */
/* @cost O(count) per repeat; count <= 255, as repeat_next */
static __attribute__((noinline)) lumiv_t repeat_first(ctx_t *c, lumiv_t node, repeat_walk_t *w)
{
    w->rs = (repeat_scope_t) { true, -1, repeat_count(node), lumiv_get(node, LUMIK_BINDING) };
    w->rs.binding.s = c->fs;
    repeat_scope_swap(c, &w->rs);
    w->kids = lumiv_get(node, LUMIK_CHILDREN);
    w->outer = c->repeat_path;
    w->seed = lumim_fnv_word(w->outer, node.h);
    return repeat_next(c, w, lumiv_none());
}

/* A `repeat` node draws nothing: its children are built `count` times into
 * its parent `o`, each instance's `i`/`total`/`binding` swapped into `c`. The
 * walk's state is one record, so this frame is the loop's alone. @req UI-51 */
/* @cost O(count x kids) per build; count <= 255 (LUMILANG_REPEAT_MAX_COUNT), kids = the repeat's children */
static __attribute__((noinline)) void build_repeat(ctx_t *c, lv_obj_t *o, lumiv_t node, flow_t flow)
{
    repeat_walk_t w;
    for (lumiv_t k = repeat_first(c, node, &w); lumiv_ok(k); k = repeat_next(c, &w, k)) {
        lv_obj_t *k_obj = build(c, o, k, flow);
        if (flow == FLOW_CENTER && k_obj) lv_obj_center(k_obj);
    }
}

#if LUMILANG_RECORDS
/* The children of repeat `rep`'s copy number `index` (lumis_copy()), read in that copy's scope; none past the last copy,
 * and for a repeat that is not one of instances. */
/* @cost O(scopes) per call; scopes <= 2047 (lumis_copy searches linearly) */
static lumiv_t repeat_copy_children(const ctx_t *c, lumiv_t rep, int32_t index)
{
    uint16_t copy = lumis_copy(c->scopes, rep.h, LUMIS_INDEX(rep.s), index);
    if (!copy) return lumiv_none();
    lumiv_t kids = lumiv_get_out(rep, LUMIK_CHILDREN);
    kids.s = (uint16_t) (copy | (rep.s & LUMIS_BARE));
    return kids;
}

#endif
/* A repeat of instances, built as the copies it unrolls into, each in its
 * own scope; false when `rep` is not one. @req UI-58 */
/* @cost O(copies x scopes) per build; copies = a repeat's instances, scopes <= 2047 (lumis_copy searches linearly) */
static __attribute__((noinline)) bool build_copies(ctx_t *c, lv_obj_t *o, lumiv_t rep, flow_t flow)
{
#if LUMILANG_RECORDS
    lumiv_t kids = repeat_copy_children(c, rep, 0);
    if (!lumiv_ok(kids)) return false;
    for (int32_t i = 0; lumiv_ok(kids); kids = repeat_copy_children(c, rep, ++i)) {
        LEVEL_FOREACH(k, kids) {
            lv_obj_t *k_obj = build(c, o, k, flow);
            if (flow == FLOW_CENTER && k_obj) lv_obj_center(k_obj);
        }
    }
#else
    uint16_t at = LUMIS_INDEX(rep.s), copy = lumis_copy(c->scopes, rep.h, at, 0);
    if (!copy) return false;
    for (int32_t i = 0; copy; copy = lumis_copy(c->scopes, rep.h, at, ++i)) {
        lumiv_t kids = lumiv_get_out(rep, LUMIK_CHILDREN);
        kids.s = (uint16_t) (copy | (rep.s & LUMIS_BARE));
        LEVEL_FOREACH(k, kids) {
            lv_obj_t *k_obj = build(c, o, k, flow);
            if (flow == FLOW_CENTER && k_obj) lv_obj_center(k_obj);
        }
    }
#endif
    return true;
}

typedef struct { const char *key; unsigned len; long n; } page_t;   /* a page's KEY and N: page_of() */

/* @cost O(shapes x (pts x count x instr + ptx x len)) per node; a shapes node builds its group */
LEVEL_PART void build_children_inner(ctx_t *c, lv_obj_t *o, lumiv_t node, flow_t flow)
{
    if (flow == FLOW_SHAPES) {
        if (lumiv_ok(lumiv_get_out(node, LUMIK_CAMERA))) s3_build(c, o, node);
        else shapes_build(c, o, node);
        return;
    }
    lumiv_t kids = lumiv_get_out(node, LUMIK_CHILDREN);
    /* An arc centres its children as concentric rings and has no `each`: KNOWN_KINDS and count_ignored() say so. @req UI-26 @req UI-15 */
    bool centred = flow == FLOW_CENTER;
    lumiv_t each = centred ? lumiv_none() : lumiv_get_out(node, LUMIK_EACH);
    if (lumiv_is_obj(each)) {
        int in_place = build_each(c, o, node, flow, kids, each);
        if (in_place)
            build_each_in_place(c, o, flow, kids, each, in_place < 0 ? 0 : in_place, each_room(each, lumiv_is_true(P(c, node, LUMIK_WRAP))));
        return;
    }
    LEVEL_FOREACH(k, kids) {
        if (lumiv_vocab(lumiv_get_out(k, LUMIK_TYPE)) == LUMIVV_REPEAT) {
            if (!build_copies(c, o, k, flow)) build_repeat(c, o, k, flow);
            continue;
        }
        lv_obj_t *k_obj = build(c, o, k, flow);
        if (centred && k_obj) lv_obj_center(k_obj);
    }
}

/* Saved and restored round the children as `scope` is: else a nested grid fills its parent's line and every later cell is one out. */
/* Reached on `hosts_children`, not `container`: that is a layout claim (stretch, scroll, card defaults undone) and would move every arc. @req UI-26 */
static __attribute__((noinline)) void grid_enter(ctx_t *c, lumiv_t node, flow_t flow)
{
    if (flow == FLOW_GRID) {
        c->grid_cols = lumiv_int(P(c, node, LUMIK_COLUMNS), 0);
        c->grid_col = 0;
        c->grid_row = 0;
        c->grid_x = grid_align_of(c, P(c, node, LUMIK_JUSTIFY));
        c->grid_y = grid_align_of(c, P(c, node, LUMIK_ALIGN));
    } else {
        c->grid_cols = 0;
    }
}

LEVEL_PART void build_children(ctx_t *c, lv_obj_t *o, lumiv_t node, flow_t flow)
{
    int s_cols = c->grid_cols, s_col = c->grid_col, s_row = c->grid_row;
    lv_grid_align_t s_x = c->grid_x, s_y = c->grid_y;
    grid_enter(c, node, flow);
    build_children_inner(c, o, node, flow);

    c->grid_cols = s_cols;
    c->grid_col = s_col;
    c->grid_row = s_row;
    c->grid_x = s_x;
    c->grid_y = s_y;
}

/* `transition` is FINITE and is rendered, off lv_tick - the clock the harness
 * owns - so `render --tick N` is the picture at N ms. `motion` is AMBIENT and
 * never settles; the slot exists so the report can tell "not rendered" from
 * "not understood". @req UI-9 */
static void free_transition(lv_event_t *e)
{
    free(lv_event_get_user_data(e));
}

/* @req UI-9 */
/* One style property eases to its new value over `ms`, freed with the
 * object. Used by a document's `transition` and by a button's release. */
static void add_transition(lv_obj_t *o, lv_style_prop_t sp, lumilang_motion_t m, uint32_t ms)
{
    struct { lv_style_transition_dsc_t dsc; lv_style_prop_t props[2]; } *t
        = lumilang_calloc(1, sizeof(*t));
    if (!t) return;
    t->props[0] = sp;
    t->props[1] = 0;
    lv_style_transition_dsc_init(&t->dsc, t->props, anim_path_of(m.curve), ms, 0, NULL);
    lv_obj_set_style_transition(o, &t->dsc, LV_PART_MAIN);
    lv_obj_add_event_cb(o, free_transition, LV_EVENT_DELETE, t);
}

/* @req UI-35 - a native button's release, one static descriptor shared by every button: 0 B per object. */
static const lv_style_prop_t PRESS_PROPS[] = {
    LV_STYLE_BG_COLOR, LV_STYLE_BG_OPA, LV_STYLE_TEXT_COLOR,
    LV_STYLE_BORDER_COLOR, LV_STYLE_OPA, LV_STYLE_ARC_COLOR, 0,
};
static const lv_style_transition_dsc_t PRESS_UP = {
    .props = PRESS_PROPS, .path_xcb = LUMILANG_LV_PATH(LUMILANG_ROLE_PRESS_UP_CURVE),
    .time = LUMILANG_ROLE_PRESS_UP_MS,
};

static bool press_animates(void)
{
    return lumilang_motion_for(LUMILANG_MOTION_PRESS_UP, lumilang_theme_cfg()->display, 0).ms != 0;
}

/* press_up: the release eases back on a colour panel. */
static void button_release_motion(lv_obj_t *o)
{
    if (press_animates()) lv_obj_set_style_transition(o, &PRESS_UP, LV_PART_MAIN);
}

/* On e-paper the pressed state is the ONLY tap feedback there is - a partial
 * refresh into this exact style - so it is set here rather than left to a
 * document that might forget; on a colour panel the release eases back. */
static void button_pressed_styles(ctx_t *c, lv_obj_t *o)
{
    lv_obj_set_style_bg_color(o, token_by_id(LUMIVV_SURFACE_3),
                              LV_PART_MAIN | LV_STATE_PRESSED);
    button_release_motion(o);
    hairline_if_no_ladder(c, o, lumiv_none(), lumiv_none(), LUMIVV_SURFACE_2);
}

/* @req UI-35 - a transition's timing is the state role's on this glass; a
 * document's `transition-duration` only shortens it. */
/* The paint properties `transition-property` may name -
 * lumilang-tools/packages/lumilangcheck/motion.json's transition_props, the ones
 * LVGL repaints without a layout pass. 0: none. */
static lv_style_prop_t transition_prop(lumiv_t prop)
{
    switch (lumiv_is_str(prop) ? lumiv_vocab(prop) : (int) LUMIVV_FREE) {
    case LUMIVV_BACKGROUND_COLOR: return LV_STYLE_BG_COLOR;
    case LUMIVV_BACKGROUND_OPACITY: return LV_STYLE_BG_OPA;
    case LUMIVV_COLOR:            return LV_STYLE_TEXT_COLOR;
    case LUMIVV_OPACITY:          return LV_STYLE_OPA;
    case LUMIVV_BORDER_COLOR:     return LV_STYLE_BORDER_COLOR;
    case LUMIVV_BORDER_RADIUS:    return LV_STYLE_RADIUS;
    case LUMIVV_STROKE_COLOR:     return LV_STYLE_LINE_COLOR;
    case LUMIVV_STROKE_WIDTH:     return LV_STYLE_LINE_WIDTH;
    default:                   return 0;
    }
}

/* False, logged and counted, when the pair is not a transition; the span is held to the motion cap. */
/* @cost O(1) per node; bounded: a node's keys */
static bool transition_read(ctx_t *context, lumiv_t property_name, lumiv_t duration, lumilang_motion_t role, lv_style_prop_t *named, int32_t *span_ms)
{
    *named = transition_prop(property_name);
    *span_ms = lumiv_is_num(duration) ? lumiv_int(duration, 0) : (int32_t) role.ms;
    if (*span_ms > (int32_t) lumilang_motion_cap_ms()) *span_ms = (int32_t) lumilang_motion_cap_ms();
    if (*named && !(lumiv_ok(duration) && !lumiv_is_num(duration))) return true;
    unsigned plen = 0;
    const char *name_text = lumiv_span(property_name, &plen);
    LUMILOG(W, 20, "transition-property '%.*s' / transition-duration: not a transition here",
             (int) plen, name_text ? name_text : "");
    context->rep->ignored_props++;
    return false;
}

static void apply_transition(ctx_t *c, lv_obj_t *o, lumiv_t prop, lumiv_t ms,
                             lumilang_display_t disp)
{
    lv_style_prop_t style_property;
    int32_t span_ms;
    lumilang_motion_t m = lumilang_motion_for(LUMILANG_MOTION_STATE, disp, 0);
    if (transition_read(c, prop, ms, m, &style_property, &span_ms) && m.ms > 0 && span_ms > 0) add_transition(o, style_property, m, (uint32_t) span_ms);
}

static void reveal_exec(void *var, int32_t v)
{
    lv_obj_set_style_opa((lv_obj_t *) var, (lv_opa_t) v, LV_PART_MAIN);
}

/* @req UI-35 reveal - opacity only: LVGL flags translate_x/y as a parent
 * layout update, so a slide would cost a layout pass per frame. */
static void reveal_start(lv_obj_t *o, lumilang_display_t disp)
{
    lumilang_motion_t m = lumilang_motion_for(LUMILANG_MOTION_REVEAL, disp, 0);
    if (!m.ms) return;
    lv_opa_t end = lv_obj_get_style_opa(o, LV_PART_MAIN);
    lv_obj_set_style_opa(o, LV_OPA_TRANSP, LV_PART_MAIN);
    anim_run(o, reveal_exec, LV_OPA_TRANSP, end, m,
             lumilang_motion_reveal_delay_ms(disp, lv_obj_get_index(o)));
}

/* @req UI-36 - `flow` on a `line`: `count` particles, the loop period from
 * the bound `value` through the model. Declared is counted; drawn only where
 * the class draws it. A stated `value` that will not read as a number falls
 * to `min`, which bound_value() (lumilang.c) already does for every other bound
 * magnitude and which now means rest; it used to fall to `max`. */
/* @cost O(names) per node; names = state names */
static void apply_flow(ctx_t *c, lv_obj_t *o, line_draw_t *ld, lumiv_t mo, lumilang_display_t disp)
{
    int32_t cnt = lumiv_int(lumiv_get(mo, LUMIK_COUNT), 3);
    cnt = clampi(cnt, 1, LUMILANG_FLOW_COUNT_MAX);
    lumiv_t val = lumiv_get(mo, LUMIK_VALUE);
    bound_range_t range = bound_range_of(val);
    lumiv_t n = lumiv_ok(val) ? bound(c, val) : lumiv_none();
    if (lumiv_ok(val) && !lumiv_is_num(n))
        LUMILOG(W, 21, "flow: bound value is not a number; drawn at rest");
    int32_t reading = lumiv_ok(val) ? bound_reading(n, range, range.min) : range.max;
    c->rep->motion_declared++;
    if (!lumilang_motion_draws(disp, "flow")) return;
    line_flow_init(ld, (uint8_t) cnt, range, reading);
#if LUMILANG_RECORDS
    if (o && state_binding(val)) lumip_add_value(c, o, val, LUMIP_VALUE_LINE_FLOW, reading);   /* no object: a record's line, which its tree patches */
#else
    if (state_binding(val)) lumip_add_value(c, o, val, LUMIP_VALUE_LINE_FLOW, reading);
#endif
}

/* `motion: none` opts a value out; any other kind is ambient - drawn only
 * where the class draws it, and counted either way. */
/* @cost O(fp) per node; fp = patch entries (lumip_mark_snap) */
static void apply_ambient(ctx_t *c, lv_obj_t *o, lumiv_t mo, lumilang_display_t disp)
{
    lumiv_t kind = lumiv_get(mo, LUMIK_KIND);
    if (lumiv_is_str(kind) && lumiv_vocab(kind) == LUMIVV_NONE) {
        lumip_mark_snap(o);
        return;
    }
    unsigned klen = 0;
    const char *ks = lumiv_is_str(kind) ? lumiv_span(kind, &klen) : NULL;
    if (ks && klen == 6 && !memcmp(ks, "reveal", 6)) {
        reveal_start(o, disp);
        return;
    }
    line_draw_t *ld = (ks && klen == 4 && !memcmp(ks, "flow", 4)) ? line_draw_of(o) : NULL;
    if (ld) {
        apply_flow(c, o, ld, mo, disp);
        return;
    }
    char kb[24];
    snprintf(kb, sizeof kb, "%.*s", ks ? (int) klen : 1, ks ? ks : "?");
    LUMILOG(W, 22, "motion '%s' declared; %s", kb,
             lumilang_motion_draws(disp, kb) ? "no such kind is rendered yet"
                                          : "this display draws no ambient kind");
    c->rep->motion_declared++;
}

/* @cost O(fp) per node; as apply_ambient */
static void apply_motion(ctx_t *c, lv_obj_t *o, lumiv_t node)
{
    lumilang_display_t disp = lumilang_theme_cfg()->display;
    lumiv_t tp = P(c, node, LUMIK_TRANSITION_PROPERTY);
    lumiv_t td = P(c, node, LUMIK_TRANSITION_DURATION);
    if (lumiv_ok(tp)) apply_transition(c, o, tp, td, disp);
    else if (lumiv_ok(td)) c->rep->ignored_props++;
    lumiv_t mo = P(c, node, LUMIK_MOTION);
    if (lumiv_is_obj(mo)) apply_ambient(c, o, mo, disp);
    else if (lumiv_ok(mo)) c->rep->ignored_props++;
}

/* `[x, y]`, `{x, y}` or `{radius, angle}` - one point, not a `repeat`. @req UI-50 */
static bool line_pt_is_position(lumiv_t item)
{
    return lumiv_is_arr(item) || lumiv_ok(lumiv_get(item, LUMIK_X)) || lumiv_ok(lumiv_get(item, LUMIK_RADIUS));
}

/* How many expanded points a single `points`-array ITEM contributes: 1 for
 * a position, a `repeat` block's own `count` (clamped to
 * LUMILANG_POINTS_MAX_EXPANDED). @req UI-43 */
static unsigned line_pt_item_count(lumiv_t item)
{
    if (line_pt_is_position(item)) return 1;
    lumiv_t rep = lumiv_get(item, LUMIK_REPEAT);
    if (!lumiv_is_obj(rep)) return 0;
    int32_t count = clampi(lumiv_int(lumiv_get(rep, LUMIK_COUNT), 0), 1, LUMILANG_POINTS_MAX_EXPANDED);
    return (unsigned) count;
}

/* `line_pt_item_count()`, clamped against however much of the
 * LUMILANG_POINTS_MAX_EXPANDED budget `seen` points have already used - the
 * ONE place that clamp is computed, called identically by both
 * line_pt_expand_count() and the classify/seed passes below, so all three
 * walks of the same array agree on exactly where every item's points
 * start. @req UI-43 */
static unsigned line_pt_item_count_clamped(lumiv_t item, unsigned seen, unsigned n_expanded)
{
    if (seen >= n_expanded) return 0;
    unsigned n = line_pt_item_count(item);
    return (seen + n > n_expanded) ? n_expanded - seen : n;
}

/* The expanded point count `points` resolves to, once every `repeat` block is
 * expanded and literal entries counted 1 each - mirrors lumilangcheck.js's
 * count so a document that passes the checker allocates exactly what it is
 * given. @req UI-43 */
/* @cost O(items) per line; items = one `points` array's entries, the walk stopping at LUMILANG_POINTS_MAX_EXPANDED points */
static unsigned line_pt_expand_count(lumiv_t pts)
{
    unsigned seen = 0;
    LUMIV_FOREACH(item, pts) {
        if (seen >= LUMILANG_POINTS_MAX_EXPANDED) break;
        seen += line_pt_item_count_clamped(item, seen, LUMILANG_POINTS_MAX_EXPANDED);
    }
    return seen;
}

/* How many lv_point_precise_t slots this node's own kind needs, in
 * build_line_shape()'s own precedence (points, needle, ticks, route,
 * trend). Called before line_draw_init() creates the struct; `route`'s
 * real count is only known later, repeatedly, by route_take()
 * (lumilang_route.inc), so it gets the router's own hard ceiling
 * (LUMILANG_ROUTE_CURVE_SEGMENTS + 1) instead of a guess. An ESTIMATE only:
 * every writer (build_line_points/ticks/trend, route_take) clamps against
 * ld->n_alloc, the real allocated count, so a mismatch here truncates a
 * render rather than overflowing the allocation. @req UI-32 */
/* @cost O(items) per line; as line_pt_expand_count */
static unsigned line_points_needed(ctx_t *c, lumiv_t node, bool closed)
{
    lumiv_t pts = P(c, node, LUMIK_POINTS);
    if (lumiv_packed_len(pts)) return LV_MIN(lumiv_packed_len(pts), LUMILANG_POINTS_MAX_EXPANDED);
    if (lumiv_ok(pts) || closed) {
        return lumiv_is_arr(pts) ? line_pt_expand_count(pts) : 0;
    }
    if (lumiv_ok(P(c, node, LUMIK_NEEDLE))) return 2;
    /* lumiv_ok() here, not lumiv_is_obj() - build_line_shape() below dispatches
     * on the same lumiv_ok() gate, so a malformed `ticks`/`trend` (present,
     * not an object) still lands in the same branch in both places; only
     * the count read inside falls back to a safe default. Two identical
     * precedence chains is the point: a future kind or reordering that
     * updates one and not the other is a text diff away from being
     * caught, not a silent drift. @req UI-32 */
    lumiv_t ticks = P(c, node, LUMIK_TICKS);
    if (lumiv_ok(ticks)) {
        int32_t count = lumiv_is_obj(ticks) ? lumiv_int(lumiv_get(ticks, LUMIK_COUNT), 0) : 0;
        return (unsigned) clampi(count, 2, 16) * 2;    /* ticks.count maximum, same schema */
    }
    if (lumiv_ok(P(c, node, LUMIK_ROUTE))) return LUMILANG_ROUTE_CURVE_SEGMENTS + 1;
    lumiv_t trend = P(c, node, LUMIK_POC_TREND);
    if (!lumiv_ok(trend)) return 0;
    int32_t count = lumiv_is_obj(trend) ? lumiv_int(lumiv_get(trend, LUMIK_COUNT), 16) : 16;
    return (unsigned) clampi(count, 2, LUMILANG_LINE_MAX_POINTS);
}

/* Registered before apply_styles() runs, on purpose: apply_line_style()
 * (lumilang_line_draw.inc) finds this draw state via line_draw_of(), which walks
 * the object's registered events - a class's `stroke-color`/`stroke-width` mutate
 * nothing if line_draw_cb was not registered yet. Pixels come later still,
 * once the box is laid out: line_layout(). @req UI-29
 *
 * `pt[]` (lumilang_line_geom.inc) is sized here, once, to
 * line_points_needed()'s estimate; `ld` never moves after (no realloc),
 * so LVGL's event descriptors and a route/flow sibling's own reference to
 * it stay valid. @req UI-32 */
/* @cost O(items) per line; as line_points_needed */
static line_draw_t *line_draw_alloc(ctx_t *c, lumiv_t node, lv_obj_t *o, bool closed)
{
    unsigned n_alloc = line_points_needed(c, node, closed);
    lumiv_t pts = P(c, node, LUMIK_POINTS);
    bool projects = closed || lumiv_ok(pts), packed = lumiv_packed_len(pts) > 0;
    size_t per_point = sizeof(lv_point_precise_t) + (projects && !packed ? 2 * sizeof(float) : 0);
    bool has_ext = !projects || lumiv_ok(P(c, node, LUMIK_MOTION));   /* needle, ticks, route, trend, or a flow */
    size_t tail = (sizeof(line_draw_t) + n_alloc * per_point + 7u) & ~(size_t) 7u;
    line_draw_t *ld = lumilang_calloc(1, tail + (has_ext ? sizeof(line_ext_t) : 0));
    if (!ld) return NULL;
    ld->x = has_ext ? (line_ext_t *) ((char *) ld + tail) : (line_ext_t *) &line_ext_none;
    ld->projects = projects;
    ld->self = o;
    ld->color = token_by_id(LUMIVV_OUTLINE);
    ld->fill_color = ld->color;
    ld->closed = closed;
    ld->stroke = !closed;
    ld->width = LUMILANG_PX(2);
    ld->n_alloc = (uint8_t) n_alloc;
    ld->repeat_binding = c->in_repeat ? c->repeat_binding : lumiv_none();
    ld->repeat_binding.s = c->fs;   /* the scope a tick reads in, set even outside a repeat */
    ld->repeat_i = (uint8_t) repeat_i_of(c);
    if (packed) {
        ld->packed = true;
        ld->packed_pts = pts;
    }
    ld->lay_w = ld->lay_h = -1;
    return ld;
}

/* @cost O(items) per line; as line_draw_alloc */
static line_draw_t *line_draw_init(ctx_t *c, lumiv_t node, lv_obj_t *o, bool closed)
{
    line_draw_t *ld = line_draw_alloc(c, node, o, closed);
    if (!ld) return NULL;
    lv_obj_add_event_cb(o, line_draw_cb, LV_EVENT_DRAW_MAIN, ld);
    lv_obj_add_event_cb(o, line_draw_cb, LV_EVENT_REFR_EXT_DRAW_SIZE, ld);
    lv_obj_add_event_cb(o, line_draw_delete_cb, LV_EVENT_DELETE, ld);
    return ld;
}

/* A `points` coordinate, or a `repeat` block's own `x`/`y`, written as `{"expr": "..."}` (UI-43): its document's one
 * compile of the text with a line's units (lumis_expr_take()); NULL for a plain literal, a malformed object or a failed
 * compile, reported unless `report` is false (build_line_points() looks each up twice; only the second pass's failure
 * counts). @req UI-43 @req UI-44 */
/* @cost O(log compiles + len) per coordinate; len <= 200, compiled once a document */
static lumis_expr_t *line_pt_coord_expr(ctx_t *c, lumiv_t coord, bool report)
{
    const lumilang_scopes_t *table = lumiv_is_obj(coord) ? lumis_table_of(coord.d) : NULL;   /* none: not a document's point */
    if (!table || !lumiv_is_str(lumiv_get(coord, LUMIK_EXPR))) return NULL;
    lumis_expr_t *entry = lumis_expr_take(table, coord, true, false);
    if (entry && entry->e.valid) return entry;
    if (report) {
        LUMILOG(W, 23, "line point expression: %s", entry ? "it does not compile" : "no memory for its compile");
        c->rep->ignored_props++;
    }
    return NULL;
}

/* True: `e` needs its own re-evaluation trigger (`tick` or any name, a state key or a box
 * identifier), not a one-off value baked into `ld->pt[]` at build. @req UI-43 */
static bool line_pt_coord_dynamic(const value_code_t *e)
{
    return e->uses_tick || e->n_names > 0;
}

/* `e` is dynamic (line_pt_coord_dynamic()): counts one more dynamic run and folds its tick use into `any_tick`. */
/* @cost O(xnames) per point; xnames <= 8 */
static uint8_t line_pt_note_dynamic(const value_code_t *e, bool *any_tick, uint8_t runs)
{
    /* `progress` needs the tick path a literal `tick` does, though `uses_tick` never saw it; else it freezes. @req UI-44 */
    *any_tick |= e->uses_tick || (line_pt_expr_names(e) >> PT_PROGRESS & 1u);
    return (uint8_t) (runs + 1);
}

/* A coordinate's compile counted: one more dynamic run when it is dynamic. */
/* @cost O(log compiles + len) per point; as line_pt_coord_expr */
static uint8_t line_pt_classify_coord(ctx_t *c, lumiv_t coord, bool *any_tick, uint8_t n_dyn)
{
    const lumis_expr_t *entry = line_pt_coord_expr(c, coord, false);
    return entry && line_pt_coord_dynamic(&entry->e) ? line_pt_note_dynamic(&entry->e, any_tick, n_dyn) : n_dyn;
}

/* Pass 1 of build_line_points(): how many dynamic runs the expanded points need (one per
 * dynamic axis; a `repeat` block's x or y counts 1 whatever its `count`, UI-43.md) and whether
 * any references `tick`, so the caller knows which trigger to wire. @req UI-43 */
/* @cost O(items x len) per line; items = the points array's entries, the walk stopping at the expanded count, len <= 200 (a coordinate's text, interned once) */
static uint8_t line_pt_classify(ctx_t *c, lumiv_t pts, unsigned n_expanded, bool *any_tick)
{
    uint8_t n_dyn = 0;
    *any_tick = false;
    unsigned seen = 0;
    LUMIV_FOREACH(item, pts) {
        if (seen >= n_expanded) break;
        unsigned count = line_pt_item_count_clamped(item, seen, n_expanded);
        if (line_pt_is_position(item)) {
            lumiv_t comp[2];
            line_pt_comps(item, comp);
            for (uint8_t coord = 0; coord < 2; coord++) n_dyn = line_pt_classify_coord(c, comp[coord], any_tick, n_dyn);
            seen += count;
            continue;
        }
        lumiv_t rep = lumiv_get(item, LUMIK_REPEAT);
        if (!lumiv_is_obj(rep) || count == 0) continue;
        n_dyn = line_pt_classify_coord(c, lumiv_get(rep, LUMIK_X), any_tick, n_dyn);
        n_dyn = line_pt_classify_coord(c, lumiv_get(rep, LUMIK_Y), any_tick, n_dyn);
        seen += count;
    }
    return n_dyn;
}

/* @cost O(xnames x names) per point expression; xnames <= 8, names = state names */
static bool line_pt_run_eased(const value_code_t *e, lumiv_t binding)
{
    if (e->uses_tick) return true;
    for (uint8_t k = 0; k < e->n_names; k++) {
        unsigned len = 0;
        const char *nm = value_key(e, k, &len);
        if (lumiv_eased(lumiv_get_name(binding, nm, len))) return true;
    }
    return false;
}

/* Stores one dynamic run into `ld->pt_expr[next_dyn]` when it needs one: a static one-off was seeded and needs nothing
 * more. `keep`: the line reads it after the build (a shapes group decides that in shape_points_fix()). `period_ms` is
 * this run's share of its `repeat` block's `period` (0 for a plain point), eval-time context like `pt_idx`. @req UI-43
 * @req UI-44 */
/* @cost O(xnames x names) per point expression; as line_pt_run_eased */
static uint8_t line_pt_expr_store(line_draw_t *ld, uint8_t pt_idx, uint8_t count, uint8_t coord, lumis_expr_t *entry,
                                  uint32_t period_ms, bool keep, uint8_t n_dyn, uint8_t next_dyn)
{
    if (!entry || !line_pt_coord_dynamic(&entry->e) || !ld->pt_expr || next_dyn >= n_dyn) return next_dyn;
    entry->keep |= keep;
    ld->pt_expr[next_dyn] = (line_pt_expr_t) { .pt_idx = pt_idx, .count = count, .coord = coord, .compile = entry,
                                               .period_ms = period_ms, .eased = line_pt_run_eased(&entry->e, ld->repeat_binding) };
    return (uint8_t) (next_dyn + 1u);
}

/* One literal `[x, y]` item's own two coordinates, into `ld->pt[seen]` and,
 * for any dynamic one, `ld->pt_expr[]`. Returns the updated `next_dyn`.
 * @req UI-43 */
/* @cost O(xnames x names) per point; as line_pt_expr_store */
static uint8_t line_pt_seed_literal(ctx_t *c, line_draw_t *ld, lumiv_t item, unsigned seen,
                                    unsigned n_expanded, uint8_t n_dyn, uint8_t next_dyn)
{
    lumiv_t comp[2];
    if (line_pt_comps(item, comp)) ld->polar |= (uint16_t) (1u << seen);
    for (uint8_t coord = 0; coord < 2; coord++) {
        lumiv_t raw = comp[coord];
        if (lumiv_is_num(raw)) {
            line_pt_put(ld, (uint8_t) seen, coord, lumiv_number(raw));
            continue;
        }
        lumis_expr_t *entry = line_pt_coord_expr(c, raw, true);
        if (!entry) {
            line_pt_put(ld, (uint8_t) seen, coord, 0);
            continue;
        }
        /* A plain point's own `{"expr":...}` is never part of a `repeat`
         * block, so it has no `period` to read - `period_ms` stays 0
         * (`progress` resolves to 0.0 here; lumilangcheck.js refuses a
         * `progress` reference with no `period` sibling in scope at
         * author time, same as a `repeat`'s own missing `period`).
         * @req UI-44 */
        pt_expr_lookup_ctx_t lc = { .axis = coord, .tick = lv_tick_get(), .context = c };
        line_pt_put(ld, (uint8_t) seen, coord, line_point_evaluate(&entry->e, (int32_t) seen, (int32_t) n_expanded, &lc));
        next_dyn = line_pt_expr_store(ld, (uint8_t) seen, 1, coord, entry, 0, !c->shapes, n_dyn, next_dyn);
    }
    return next_dyn;
}

/* One `repeat` block's own `count` points, from its ONE compiled x/y
 * expression each, into src[seen .. seen+count) and, for either axis
 * that turned out dynamic, `ld->pt_expr[]`. One lookup context, its own
 * `axis` flipped between the x and y evaluation, rather than two
 * near-identical ones. Returns the updated `next_dyn`. @req UI-43 */
/* @cost O(count x instr) per point; count <= 32 points, instr <= 64 */
static uint8_t line_pt_seed_repeat(ctx_t *c, line_draw_t *ld, lumiv_t rep, unsigned seen,
                                   unsigned count, uint8_t n_dyn, uint8_t next_dyn)
{
    lumis_expr_t *ex = line_pt_coord_expr(c, lumiv_get(rep, LUMIK_X), true);
    lumis_expr_t *ey = line_pt_coord_expr(c, lumiv_get(rep, LUMIK_Y), true);
    /* ONE period for the whole block, shared by its x- and y-run alike
     * (UI-44's own `need`: "one period per repeat block, not per-axis") -
     * read once here, not duplicated per axis. 0: no `period` stated (a
     * document with no `progress` reference has no reason to). */
    uint32_t period_ms = (uint32_t) lumiv_int(lumiv_get(rep, LUMIK_PERIOD), 0);
    pt_expr_lookup_ctx_t lc = { .tick = lv_tick_get(), .period_ms = period_ms, .context = c };
    for (unsigned k = 0; k < count; k++) {
        uint8_t idx = (uint8_t) (seen + k);
        lc.axis = 0;
        line_pt_put(ld, idx, 0, ex ? line_point_evaluate(&ex->e, (int32_t) k, (int32_t) count, &lc) : 0.0f);
        lc.axis = 1;
        line_pt_put(ld, idx, 1, ey ? line_point_evaluate(&ey->e, (int32_t) k, (int32_t) count, &lc) : 0.0f);
    }
    next_dyn = line_pt_expr_store(ld, (uint8_t) seen, (uint8_t) count, 0, ex, period_ms, !c->shapes, n_dyn, next_dyn);
    next_dyn = line_pt_expr_store(ld, (uint8_t) seen, (uint8_t) count, 1, ey, period_ms, !c->shapes, n_dyn, next_dyn);
    return next_dyn;
}

/* Pass 2: every point of the expanded array into src[], and every
 * dynamic RUN also into `ld->pt_expr[]` (sized to `n_dyn` by the caller) -
 * `line_pt_seed_literal()`/`_repeat()` do the two item shapes. Returns how
 * many runs it actually stored - matches `n_dyn` unless `ld->pt_expr` is
 * NULL (the allocation failed). @req UI-43 */
/* @cost O(points x instr + items x xnames x names) per line; as its two seeds, the items' counts summing to points <= LUMILANG_POINTS_MAX_EXPANDED */
static uint8_t line_pt_seed(ctx_t *c, line_draw_t *ld, lumiv_t pts, unsigned n_expanded,
                            uint8_t n_dyn)
{
    uint8_t next_dyn = 0;
    unsigned seen = 0;
    LUMIV_FOREACH(item, pts) {
        if (seen >= n_expanded) break;
        unsigned count = line_pt_item_count_clamped(item, seen, n_expanded);
        if (line_pt_is_position(item)) {
            if (count == 0) break;
            next_dyn = line_pt_seed_literal(c, ld, item, seen, n_expanded, n_dyn, next_dyn);
            seen += count;
            continue;
        }
        lumiv_t rep = lumiv_get(item, LUMIK_REPEAT);
        if (!lumiv_is_obj(rep) || count == 0) continue;
        next_dyn = line_pt_seed_repeat(c, ld, rep, seen, count, n_dyn, next_dyn);
        seen += count;
    }
    return next_dyn;
}

/* `rotate`'s degrees now: a number, a `$` binding or an `expr`, through its own
 * `ease`. `*reads` (may be NULL): it reads state, so a patch must re-read it. @req UI-50 */
/* @cost O(texts + program) per node; as value_number */
static double rotate_value(const ctx_t *c, lumiv_t v, int32_t i, int32_t total, bool *reads)
{
    if (reads) *reads = state_binding(v);
    if (lumiv_is_num(v)) return lumiv_dbl(v);
    double raw = 0.0;
    if (lumiv_is_expr_binding(v)) {
        float number = 0.0f;
        raw = value_number(c, v, i, total, &number, reads) ? number_to_double(number) : 0.0;
    } else {
        lumiv_t n = bound(c, v);
        raw = read_as_number(n) ? lumiv_dbl(n) : 0.0;
    }
    bound_group(c, v, &raw);
    return lumiv_eased(v) ? ease_live(v.h, ease_of(v, i), raw) : raw;
}

/* A patch entry for a value read in this `repeat` instance; NULL if not recorded. */
/* @cost O(1) per entry; bounded: a node's keys */
static lumip_entry_t *lumip_add_in_scope(ctx_t *c, lv_obj_t *o, lumiv_t v, lumip_kind_t kind)
{
    lumip_entry_t *e = lumip_add(c, o, v, kind, false);
    if (e) e->anim_target = lumip_repeat_pack(repeat_i_of(c), repeat_total_of(c),
                                           c->in_repeat ? c->repeat_binding.h : 0);
    return e;
}

/* lumip_add_in_scope(), its ease slot seeded. */
/* @cost O(1) per entry; bounded: a node's keys */
static void lumip_add_scoped(ctx_t *c, lv_obj_t *o, lumiv_t v, lumip_kind_t kind, double now)
{
    if (lumip_add_in_scope(c, o, v, kind) && lumiv_eased(v)) ease_track(v.h, ease_of(v, repeat_i_of(c)), now, false);
}

/* Sets `ld->rot`; one that reads state is recorded in its repeat instance's
 * scope, as resolve_size() records `height`. @req UI-50 */
/* @cost O(texts + instr) per node; as rotate_value */
static void build_line_rotate(ctx_t *c, lv_obj_t *o, lumiv_t node, line_draw_t *ld)
{
    lumiv_t rv = P(c, node, LUMIK_ROTATE);
    if (!lumiv_ok(rv)) return;
    bool reads = false;
    ld->turns = true;
    ld->rot = (float) rotate_value(c, rv, repeat_i_of(c), repeat_total_of(c), &reads);
    if (reads && c->shapes) shapes_track(c, rv, ld->rot);
#if LUMILANG_RECORDS
    else if (reads && o) lumip_add_scoped(c, o, rv, LUMIP_VALUE_LINE_ROTATE, ld->rot);   /* no object: a record's line, which its tree patches */
#else
    else if (reads) lumip_add_scoped(c, o, rv, LUMIP_VALUE_LINE_ROTATE, ld->rot);
#endif
}

/* A shape's vertices, kept as the document states them (src[]) until
 * line_layout() (lumilang_line_frame.inc) turns them into pixels of the laid-out box.
 * A coordinate may also be `{"expr":...}` (UI-43), read on the same 0-100
 * scale - see line_pt_coord_expr()/line_pt_coord_dynamic() above for the
 * classification this function seeds ld->pt_expr[] from. @req UI-29 @req UI-50 */
/* @cost O(pts x (count x instr + xnames x names)) per line; pts <= 32 */
static void build_line_points(ctx_t *c, lv_obj_t *o, lumiv_t node, line_draw_t *ld)
{
    lumiv_t pts = P(c, node, LUMIK_POINTS);
    /* Expanded (literal entries + every `repeat.count`); a second clamp against
     * n_alloc, so a mismatch truncates a render, never overflows. @req UI-32 */
    unsigned n = lumiv_packed_len(pts) ? LV_MIN(lumiv_packed_len(pts), LUMILANG_POINTS_MAX_EXPANDED)
               : lumiv_is_arr(pts) ? line_pt_expand_count(pts) : 0;
    if (n > ld->n_alloc) n = ld->n_alloc;
    if (n < 2) {
        LUMILOG(W, 24, "line has fewer than 2 points; nothing to draw");
        c->rep->ignored_props++;
        return;
    }

    build_line_rotate(c, o, node, ld);
    if (ld->packed) {   /* literal pairs: read in place, nothing to classify or seed */
        ld->n = (uint8_t) n;
        return;
    }
    bool any_tick;
    uint8_t n_dyn = line_pt_classify(c, pts, n, &any_tick);
    if (n_dyn > 0) {
        ld->pt_expr = lumilang_calloc(n_dyn, sizeof(*ld->pt_expr));
        if (!ld->pt_expr) {
            LUMILOG(W, 25, "line: no memory for %u dynamic point run(s); frozen", n_dyn);
            c->rep->ignored_props++;
            n_dyn = 0;
        }
    }
    ld->n = (uint8_t) n;
    ld->n_pt_expr = line_pt_seed(c, ld, pts, n, n_dyn);
    /* Trigger wiring (UI-43 #6): `tick` beats everything, continuous
     * re-evaluation already covers a state patch or a resize. Otherwise a
     * real state name gets the existing LUMIP_VALUE_LINE_POINTS patch entry
     * and/or a reserved geometry name (`vw`/`vh`/`mm`/`pct`) is re-read by
     * line_layout() - independent, and a single dynamic run may need both
     * (`"vh - level"` with no `tick`). */
    unsigned names = 0;
    for (uint8_t k = 0; k < ld->n_pt_expr; k++) names |= line_pt_expr_names(&ld->pt_expr[k].compile->e);
    ld->pt_expr_resize = (names & PT_NAMES_BOX) != 0;
    if (c->shapes) ld->pt_expr_tick = any_tick;
    else if (any_tick) line_pt_expr_run(ld);
#if LUMILANG_RECORDS
    else if ((names & PT_NAMES_STATE) && o) lumip_add(c, o, lumiv_none(), LUMIP_VALUE_LINE_POINTS, false);   /* no object: a record's line */
#else
    else if (names & PT_NAMES_STATE) lumip_add(c, o, lumiv_none(), LUMIP_VALUE_LINE_POINTS, false);
#endif
}

/* `needle`'s closed set (lumilang.schema.json), read once here at the value
 * the document (or its state, at render time) states; line_layout() and
 * every frame of a sweep (anim_apply(), lumilang_motion.inc) place it
 * through line_needle_point() (lumilang_dial.inc). @req UI-30 */
/* `value`'s own min/max, the $defs/binding shape arc's/bar's `value`
 * already carries - build()'s own `--- value and text ---` section
 * reads them the identical way, just off a different key. Split out of
 * build_line_needle() itself (tools/complexcheck.py's own CCN/length
 * gate) so that function stays the closed-parameter-parsing shell it
 * reads as, not a second place the value-binding shape is spelled out. */
/* @cost O(names) per node; names = state names */
static void build_line_needle_value(ctx_t *c, line_draw_t *ld, lumiv_t needle, lv_obj_t *o)
{
    lumiv_t val = lumiv_get(needle, LUMIK_VALUE);
    bound_range_t range = bound_range_of(val);
    ld->x->n_min = range.min;
    ld->x->n_max = range.max;
    int32_t reading = bound_reading(bound(c, val), range, range.min);
    ld->x->cur_value = reading;
    ld->n = 2;
#if LUMILANG_RECORDS
    if (o && state_binding(val)) lumip_add_value(c, o, val, LUMIP_VALUE_LINE_NEEDLE, reading);   /* no object: a record's line */
    ld->x->n_reading = reading;
#else
    if (state_binding(val)) lumip_add_value(c, o, val, LUMIP_VALUE_LINE_NEEDLE, reading);
#endif
}

/* @cost O(names) per node; as build_line_needle_value */
static void build_line_needle(ctx_t *c, lv_obj_t *o, lumiv_t node, line_draw_t *ld)
{
    lumiv_t needle = P(c, node, LUMIK_NEEDLE);
    if (!lumiv_is_obj(needle)) return;
    lumiv_t lenv = lumiv_get(needle, LUMIK_LENGTH);
    lumiv_t fromv = lumiv_get(needle, LUMIK_FROM), tov = lumiv_get(needle, LUMIK_TO);
    ld->has_needle = true;
    /* Radius units (50 reaches the edge); n_length is lv_scale's percent. */
    ld->x->n_length = lumiv_is_num(lenv) ? held_doubled(lenv, LUMILANG_RADIUS_MAX) : 0;
    ld->x->n_from = lumiv_is_num(fromv) ? held_int(fromv, 0, LUMILANG_ANGLE_MAX) : 0;
    ld->x->n_to = lumiv_is_num(tov) ? held_int(tov, 360, LUMILANG_ANGLE_MAX) : 360;
    build_line_needle_value(c, ld, needle, o);
}

/* `ticks`'s closed set: `count` independent radial segments, evenly spaced
 * across `from`..`to` (line_tick_angle(), lumilang_dial.inc) and each drawn
 * `inner` to `outer` (line_polar_point(), same file) - never a connected
 * polyline (ld->paired, read by line_draw_cb()). Nothing stated here is a
 * bound value; line_layout() places them. @req UI-32 */
static void build_line_ticks(ctx_t *c, lumiv_t node, line_draw_t *ld)
{
    lumiv_t ticks = P(c, node, LUMIK_TICKS);
    if (!lumiv_is_obj(ticks)) return;
    lumiv_t countv = lumiv_get(ticks, LUMIK_COUNT);
    lumiv_t fromv = lumiv_get(ticks, LUMIK_FROM), tov = lumiv_get(ticks, LUMIK_TO);
    lumiv_t innerv = lumiv_get(ticks, LUMIK_INNER), outerv = lumiv_get(ticks, LUMIK_OUTER);
    int32_t count = lumiv_is_num(countv) ? lumiv_int(countv, 0) : 0;
    /* Against ld->n_alloc, not LUMILANG_LINE_MAX_POINTS - line_points_needed()
     * already sized `pt[]` to this same count*2 for a valid document; this
     * is the defensive floor for a malformed one. @req UI-32 */
    if (count < 2 || count > ld->n_alloc / 2) {
        LUMILOG(W, 26, "line: 'ticks.count' %d outside 2..%d; not drawn",
                 (int) count, ld->n_alloc / 2);
        c->rep->ignored_props++;
        return;
    }
    ld->x->n_from = lumiv_is_num(fromv) ? held_int(fromv, 0, LUMILANG_ANGLE_MAX) : 0;
    ld->x->n_to = lumiv_is_num(tov) ? held_int(tov, 360, LUMILANG_ANGLE_MAX) : 360;
    ld->x->n_min = lumiv_is_num(innerv) ? held_doubled(innerv, LUMILANG_RADIUS_MAX) : 0;
    ld->x->n_max = lumiv_is_num(outerv) ? held_doubled(outerv, LUMILANG_RADIUS_MAX) : 0;
    ld->paired = true;
    ld->n = (uint8_t) (count * 2);
}

/* `points` wins if a document states more than one - `needle` and `ticks`
 * are both computed, not written, so a document that wrote real `points`
 * meant them, and `needle` (a single value) reads as more specific intent
 * than `ticks` (a whole ring) when both are somehow stated. Split out of
 * build() itself so its own dispatch chain does not grow build()'s own
 * complexity figure every time `line` gains a shape - tools/complexcheck.py
 * bounds build() the same as any other function. @req UI-29 @req UI-30
 * @req UI-32 */
/* `trend`: its points are recomputed from the live box every paint. This
 * seeds the ring with the reading the document arrived with (so the first
 * frame is a flat line at the current value, not a spike from zero) and
 * registers the one scalar binding that feeds it. @req UI-38 */
/* @cost O(trend) per node; trend <= 32 */
static void build_line_trend(ctx_t *c, lv_obj_t *o, lumiv_t node, line_draw_t *ld)
{
    lumiv_t trend = P(c, node, LUMIK_POC_TREND);
    if (!lumiv_is_obj(trend)) return;
    int32_t count = lumiv_int(lumiv_get(trend, LUMIK_COUNT), 16);
    /* Against ld->n_alloc, not LUMILANG_LINE_MAX_POINTS - same reasoning as
     * build_line_ticks() above. @req UI-32 */
    if (count < 2 || count > ld->n_alloc) {
        LUMILOG(W, 27, "line: 'poc-trend.count' %d is outside 2..%d; not drawn",
                 (int) count, ld->n_alloc);
        c->rep->ignored_props++;
        return;
    }
    if (!(ld->trend_val = lumilang_calloc((size_t) count, sizeof *ld->trend_val))) {
        LUMILOG(W, 28, "line: no room for %d trend samples; not drawn", (int) count);
        c->rep->ignored_props++;
        return;
    }
    bound_range_t range = bound_range_of(trend);
    ld->x->trend_min = range.min;
    ld->x->trend_max = range.max;
    ld->x->trend_shift = range.shift;
    lumiv_t val = lumiv_get(trend, LUMIK_VALUE);
    int32_t first_reading = bound_reading(bound(c, val), range, (range.min + range.max) / 2);
    ld->x->trend_count = (uint8_t) count;
    for (int32_t index = 0; index < count; index++) ld->trend_val[index] = first_reading;
    ld->n = (uint8_t) count;
#if LUMILANG_RECORDS
    if (o && state_binding(val)) lumip_add_value(c, o, val, LUMIP_VALUE_LINE_TREND, first_reading);
#else
    if (state_binding(val)) lumip_add_value(c, o, val, LUMIP_VALUE_LINE_TREND, first_reading);
#endif
}

/* The side a route end names; `*length` drops the port only when it is one: `house.x` stays an id. */
static lumilang_side_t route_end_side(const char *name, unsigned *length)
{
    lumilang_side_t side = LUMILANG_SIDE_ANY;
    if (*length > 2 && name[*length - 2] == '.') {
        char port[2] = { name[*length - 1], 0 };
        if (lumilang_side_from(port, &side)) *length -= 2;
    }
    return side;
}

/* `house.n` -> the id span and a port; `house` alone -> the id and ANY; in a
 * component scope the ref takes its prefix, composed into the arena. @req UI-58 */
/* @cost O(1) per end; bounded: a scoped name */
static bool route_end(ctx_t *c, lumiv_t v, const char **id, uint8_t *len, uint8_t *port)
{
    unsigned n = 0;
    const char *s = lumiv_is_str(v) ? lumiv_span(v, &n) : NULL;
    if (s && lumiv_scope(v)) {
        s = scoped_name(c, v, LUMIS_REF);
        n = s ? (unsigned) strlen(s) : 0;
    }
    if (!s || n == 0 || n > 255) return false;
    lumilang_side_t side = route_end_side(s, &n);
    *id = s;
    *len = (uint8_t) n;
    *port = (uint8_t) side;
    return true;
}

/* `route`: the points come from the layout, not the document. The two ends
 * are ids, found once the whole tree exists (a connector is listed before
 * its targets), and the line fills its parent outside the flex flow so it
 * never takes a cell. SPEC 5. @req UI-37 */
/* @cost O(routes) per node; routes = connector lines, a sorted linked-list insert */
static void build_line_route(ctx_t *c, lv_obj_t *o, lumiv_t node, line_draw_t *ld)
{
    lumiv_t r = P(c, node, LUMIK_ROUTE);
#if LUMILANG_RECORDS
    if (o) {   /* no object: a record's line, which its tree's layout lays over its parent's content (tree_routed()) */
        lv_obj_add_flag(o, LV_OBJ_FLAG_IGNORE_LAYOUT);
        lv_obj_set_pos(o, 0, 0);
        lv_obj_set_size(o, lv_pct(100), lv_pct(100));
    }
#else
    lv_obj_add_flag(o, LV_OBJ_FLAG_IGNORE_LAYOUT);
    lv_obj_set_pos(o, 0, 0);
    lv_obj_set_size(o, lv_pct(100), lv_pct(100));
#endif
    if (!route_end(c, lumiv_get(r, LUMIK_FROM), &ld->x->r_id[0], &ld->x->r_len[0], &ld->x->r_port[0])
            || !route_end(c, lumiv_get(r, LUMIK_TO), &ld->x->r_id[1], &ld->x->r_len[1], &ld->x->r_port[1])) {
        LUMILOG(W, 29, "line: 'route' needs 'from' and 'to' ids; not drawn");
        c->rep->ignored_props++;
        return;
    }
    lumiv_t sh = lumiv_get(r, LUMIK_SHAPE);
    int v = lumiv_is_str(sh) ? lumiv_vocab(sh) : LUMIVV_CURVE;
    ld->x->r_shape = v == LUMIVV_ORTHOGONAL ? LUMILANG_ROUTE_ORTHO
                : v == LUMIVV_STRAIGHT ? LUMILANG_ROUTE_STRAIGHT : LUMILANG_ROUTE_CURVE;
    ld->x->r_gap = c->route_gap > 0 ? c->route_gap : mm_milli_px(LUMILANG_ROUTE_GAP_MM_X100 * 10);
    ld->x->r_slot = -1;
    if (!route_register(ld)) {
        LUMILOG(W, 30, "line: more than %d routes on one screen; not drawn",
                 LUMILANG_ROUTE_MAX_ROUTES);
        c->rep->ignored_props++;
        return;
    }
    ld->routed = true;
}

/* The shape read into `ld`: `points` (a polygon's always), else a needle, ticks, a route or a trend. `o` is NULL for
 * a record's line (lumilang_tree_shapes.inc), which records no patch entry (lumip_add()) and hosts no trend. */
/* @cost O(pts x (count x instr + xnames x names)) per line; as build_line_points */
static void build_line_shape_in(ctx_t *c, lv_obj_t *o, lumiv_t node, bool closed, line_draw_t *ld)
{
    if (closed || lumiv_ok(P(c, node, LUMIK_POINTS))) {
        build_line_points(c, o, node, ld);
        return;
    }
    if (lumiv_ok(P(c, node, LUMIK_ROTATE))) {
        LUMILOG(W, 32, "line: 'rotate' turns 'points' only; not read here");
        c->rep->ignored_props++;
    }
    if (lumiv_ok(P(c, node, LUMIK_NEEDLE))) build_line_needle(c, o, node, ld);
    else if (lumiv_ok(P(c, node, LUMIK_TICKS))) build_line_ticks(c, node, ld);
    else if (lumiv_ok(P(c, node, LUMIK_ROUTE))) build_line_route(c, o, node, ld);
    else if (lumiv_ok(P(c, node, LUMIK_POC_TREND))) build_line_trend(c, o, node, ld);
}

/* @cost O(pts x (count x instr + xnames x names)) per line; as build_line_shape_in */
static void build_line_shape(ctx_t *c, lv_obj_t *o, lumiv_t node, bool closed)
{
    line_draw_t *ld = line_draw_of(o);
    if (!ld) {
        LUMILOG(W, 31, "line: no draw state (out of memory at build); not drawn");
        c->rep->ignored_props++;
        return;
    }
    build_line_shape_in(c, o, node, closed, ld);
}

/* A stated `width`/`height` always wins; only an absent one gets this kind's own
 * fallback. Shared by every kind whose box would otherwise default to
 * LV_SIZE_CONTENT with nothing inside it to size against (a toggle's
 * knob, a line's own percentage-of-box shape) - factored out of build()
 * itself so each one costs this function one call, not three branches
 * (tools/complexcheck.py's own gate on build()). */
/* A label's own long-mode/line-clamp/align handling - split out of
 * build_text() below (lumilang_build.inc's own CCN gate). */
/* A label's padding and border across one axis, which its text does not fill. */
static int32_t label_chrome(lv_obj_t *o, bool across)
{
    return (across ? lv_obj_get_style_pad_left(o, LV_PART_MAIN) + lv_obj_get_style_pad_right(o, LV_PART_MAIN)
                   : lv_obj_get_style_pad_top(o, LV_PART_MAIN) + lv_obj_get_style_pad_bottom(o, LV_PART_MAIN))
         + 2 * lv_obj_get_style_border_width(o, LV_PART_MAIN);
}

/* The schema's `max-lines` maximum, restated: more lines times a line height overflowed int32 (fuzz #2078). @req SEC-22 */
#define LABEL_LINES_MAX 16

/* `max-lines` as a count, 0 when unset; past LABEL_LINES_MAX held there, counted and logged. */
static int label_lines_of(lumiv_t written)
{
    int lines = lumiv_is_num(written) && lumiv_int(written, 0) >= 1 ? lumiv_int(written, 0) : 0;
    if (lines <= LABEL_LINES_MAX) return lines;
    s_guard.sizes_clamped++;
    LUMILOG(W, 133, "max-lines %d is outside 1..%d: %d used", lines, LABEL_LINES_MAX, LABEL_LINES_MAX);
    return LABEL_LINES_MAX;
}

/* `n` lines as the OBJECT's max height, chrome included: capped at a bare line
 * height, a padded label left DOTS no room and drew nothing. */
static void label_max_lines(lv_obj_t *o, int32_t n)
{
    const lv_font_t *f = lv_obj_get_style_text_font(o, LV_PART_MAIN);
    int32_t lh = lv_font_get_line_height(f) + lv_obj_get_style_text_line_space(o, LV_PART_MAIN);
    lv_obj_set_style_max_height(o, n * lh + label_chrome(o, false), LV_PART_MAIN);
}

/* What a node's text shows: a label's whole bound text, a button's or an arc's only a string or a value string. */
/* @cost O(1) per node; as label_text */
static const char *node_text(const ctx_t *context, int type, lumiv_t value, lumiv_t binding, char *line, size_t capacity, bool *reads)
{
    bool shows = type == LUMIVV_LABEL || lumiv_is_str(value) || value_is(binding);   /* a value string on any text @req FMT-29 */
    return shows ? label_text(context, value, binding, line, capacity, reads) : NULL;
}

/* The width a text keeps at every value: `reserve`, else the wider end of a
 * number bound with `min` and `max`; -1 for neither. `buf` is scratch. @req UI-7 */
/* @cost O(1) per node; bounded: at most two ends */
static int32_t reserve_width(ctx_t *c, lumiv_t node, lumiv_t text, const lv_font_t *font, int32_t letter_space, char *scratch, size_t capacity)   // namecheck: ok lumilang/test_lumilang.py reads P(c, node, ...) in this shape
{
    lumiv_t reserve = P(c, node, LUMIK_RESERVE), low = lumiv_get(text, LUMIK_MIN), high = lumiv_get(text, LUMIK_MAX);
    bool ends = !lumiv_is_str(reserve) && lumiv_is_num(low) && lumiv_is_num(high);
    if (!lumiv_is_str(reserve) && !ends) return -1;
    int32_t width = 0;
    for (int end_index = 0; end_index < (ends ? 2 : 1); end_index++) {
        if (ends) number_node_text(end_index ? high : low, step_decimals(text), scratch, capacity);
        else lumiv_text(reserve, scratch, capacity);
        lv_point_t size;
        lv_text_get_size(&size, scratch, font, letter_space, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
        if (size.x > width) width = size.x;
    }
    return width;
}

/* @cost O(1) per node; as reserve_width */
static void label_reserve(ctx_t *c, lv_obj_t *o, lumiv_t node, lumiv_t txt, char *buf, size_t cap)
{
    int32_t width = reserve_width(c, node, txt, lv_obj_get_style_text_font(o, LV_PART_MAIN),
                              lv_obj_get_style_text_letter_space(o, LV_PART_MAIN), buf, cap);
    if (width >= 0) lv_obj_set_style_min_width(o, width + label_chrome(o, true), LV_PART_MAIN);
}

#if LUMILANG_RECORDS
/* A label's overflow: as written, else a wrap for more than one line and an ellipsis for one. */
static int label_mode_of(lumiv_t overflow, int lines)
{
    int mode = lumiv_is_str(overflow) ? lumiv_vocab(overflow) : (lines > 1 ? (int) LUMIVV_WRAP : (int) LUMIVV_ELLIPSIS);
    return mode == LUMIVV_CLIP || mode == LUMIVV_WRAP ? mode : LUMIVV_ELLIPSIS;
}

#endif
/* @cost O(1) per node; bounded: a node's keys */
static void build_label_text(ctx_t *context, lv_obj_t *label, lumiv_t node, lumiv_t text, const char *shown, bool patched)
{
    text_set(label, shown ? shown : "");
    /* A label always exists whatever the state resolves to, so this is
     * a value entry with no condition on it. */
    if (patched) lumip_add(context, label, text, LUMIP_TEXT, false);

    /* LVGL's default is to wrap forever, drawing the second line over
     * the row below. `max-lines` is expressed as a HEIGHT because LVGL has
     * no line count: DOTS truncates to the height the object has, so a
     * max height of N lines is exactly "N lines, then dots". */
    lumiv_t overflow = P(context, node, LUMIK_TEXT_OVERFLOW), max_lines = P(context, node, LUMIK_MAX_LINES);
#if LUMILANG_RECORDS
    int lines = label_lines_of(max_lines), mode = label_mode_of(overflow, lines);
    text_mode_set(label, mode);
#else
    int lines = label_lines_of(max_lines);
    int mode = lumiv_is_str(overflow) ? lumiv_vocab(overflow)
             : (lines > 1 ? (int) LUMIVV_WRAP : (int) LUMIVV_ELLIPSIS);
    text_mode_set(label, mode == LUMIVV_CLIP || mode == LUMIVV_WRAP ? mode : LUMIVV_ELLIPSIS);
#endif
    if (lines > 0 || mode != LUMIVV_WRAP) label_max_lines(label, lines > 0 ? lines : 1);
    lumiv_t text_alignment = P(context, node, LUMIK_TEXT_ALIGN);
    if (lumiv_is_str(text_alignment)) lv_obj_set_style_text_align(label, text_align_of(text_alignment), LV_PART_MAIN);
}

/* --- value and text --- everything build()'s own dispatch does with a
 * document's `text` property, split out of build() itself (its own CCN
 * gate). */
/* @cost O(cls x keys) per node; cls <= 8, keys <= 48, apply_styles */
static void build_text(ctx_t *c, lv_obj_t *o, lumiv_t node, int t)
{
    lumiv_t txt = P(c, node, LUMIK_TEXT);
    if (!lumiv_ok(txt)) return;
    lumiv_t sv = lumiv_is_obj(txt) ? bound(c, txt) : txt;
    bool reads = false;
    /* LVGL copies the text, so a stack buffer is its whole lifetime. */
    char tb[LUMILANG_TEXT_MAX];
    const char *shown = node_text(c, t, sv, txt, tb, sizeof tb, &reads);
    bool patched = state_binding(txt) || reads;   /* @req UI-132 */
    if (t == LUMIVV_LABEL) {
        build_label_text(c, o, node, txt, shown, patched);
        label_reserve(c, o, node, txt, tb, sizeof tb);
    } else if (shown || (patched && c->record && !s_lumip_unpatchable)) {
        /* The one place a child is positioned rather than flowed. A bound text that is no string is a hidden caption,
         * so the patch shows it when one comes (#3139): LVGL lays out and draws a hidden child as none. */
        lv_obj_t *caption = batch_rearm(text_create(o));
        text_set(caption, shown ? shown : "");
        if (!shown) lv_obj_add_flag(caption, LV_OBJ_FLAG_HIDDEN);
        lv_obj_center(caption);
        c->text_label = true;
        apply_styles(c, caption, node);
        c->text_label = false;
        batch_finish(caption);
        c->rep->nodes++;
        if (patched) lumip_add(c, caption, txt, LUMIP_TEXT_SUB, true);
    }
}

/* ------------------------------ what a box re-places when it resizes -- */

/* `at`'s x and y, each in 1/AT_UNIT of a percent. @req UI-51 */
#define AT_UNIT 640

static void hold_drop(lv_obj_t *o, int slot)
{
    hold_t *h = hold_of(o);
    if (h) h->v[slot] = HOLD_NONE;
}

static void floor_carrier(lv_event_t *e) { (void) e; }   /* a bound `%` stretched into a hugging parent: axis 1 w / 2 h, plus 4 while floored */
static void wrap_carrier(lv_event_t *e) { (void) e; }   /* on a wrapping flex parent: a `%` in it is its own content */

/* A packed `at` as its offset from the centre of a `w` x `h` content box, rounded half away from zero exactly. */
static void at_offset(uintptr_t pos, int32_t w, int32_t h, int32_t *dx, int32_t *dy)
{
    int32_t x = (int32_t) (pos >> 16) - 50 * AT_UNIT, y = (int32_t) (pos & 0xFFFFu) - 50 * AT_UNIT;
    *dx = lumim_scale_rounded(x, w, 100 * AT_UNIT);
    *dy = lumim_scale_rounded(y, h, 100 * AT_UNIT);
}

/* One `at` child's centre at its position of the box's content area, as laid out now. */
static void at_place(lv_obj_t *o, lv_obj_t *box, uintptr_t pos)
{
    int32_t dx, dy;
    at_offset(pos, lv_obj_get_content_width(box), lv_obj_get_content_height(box), &dx, &dy);
    lv_obj_align(o, LV_ALIGN_CENTER, dx, dy);
}

/* A bound size: pixels, plus hundredths of a percent of the parent's content
 * box when its expression names `%`. @req UI-41 @req UI-55 */
typedef struct { int32_t px, pct100; bool pct; } size_val_t;

static int16_t to_i16(int32_t v)
{
    return (int16_t) (v < INT16_MIN ? INT16_MIN : v > INT16_MAX ? INT16_MAX : v);
}

static uintptr_t size_pack(size_val_t s)
{
    int16_t px = to_i16(s.px), pc = to_i16(s.pct100);
    return (uintptr_t) (uint16_t) px << 16 | (uintptr_t) (uint16_t) pc;
}

static size_val_t size_unpack(uintptr_t u)
{
    return (size_val_t) { (int16_t) (uint16_t) (u >> 16), (int16_t) (uint16_t) (u & 0xFFFFu), true };
}

static bool carried(const lv_obj_t *o, bool w, size_val_t *s)
{
    uint32_t v;
    if (!hold_get(o, w ? HOLD_W : HOLD_H, &v)) return false;
    *s = size_unpack(v);
    return true;
}

/* A bound size in px against a content side `base`. */
static int32_t size_px(size_val_t s, int32_t base)
{
    return s.pct ? LV_MAX(0, s.px + lumim_scale_rounded(s.pct100, base, 10000)) : s.px;
}

/* 100% and nothing beside it: `100% - 8` is not whole. */
static bool size_whole(size_val_t size) { return size.pct && size.px == 0 && size.pct100 == 10000; }

/* Layout resolution order (SPEC.md): a box that hugs is measured without its `%` children (its shares, written or
 * bound), fixed, and each share gets its part in pixels, so LVGL never gets a size that asks for itself (B-F03: an
 * assert and a restart; bound ones grew without end). 100% across a flow is floor_axis()'s; in a wrapping row a `%` is
 * content (B-F03b). The pass runs after a build and after a patch that moved a share or resized a widget in a hugging
 * box, never from a resize. @req SEC-22 */
static void pct_box_carrier(lv_event_t *e) { (void) e; }   /* axis 1 w / 2 h holds shares, 4 / 8 hugs it, 32 / 64 its main; 16 moved */

/* `box`'s track place, START if it hugs `wide`: LVGL sizes a 100% across a track by the track a pass ago, so a centred box settles tall and an end-aligned one never settles (B-F03d). @req SEC-22 */
static lv_flex_align_t lagging_place(lv_obj_t *box, bool wide)
{
    if ((wide ? lv_obj_get_style_width(box, LV_PART_MAIN) : lv_obj_get_style_height(box, LV_PART_MAIN)) == LV_SIZE_CONTENT) return LV_FLEX_ALIGN_START;
    return lv_obj_get_style_flex_track_place(box, LV_PART_MAIN);
}

/* A `%` that asks its box for a part of itself: 100% does only along a flow's main axis (`main`) - across it, it is
 * floor_axis()'s stretch, and LVGL leaves a box with no flow out of its own measure (B-F03c: a line 100% wide in a
 * hugging row) - and across a box that `lags` (lagging_place()). */
static bool share_asks(bool whole, bool main, bool lags) { return !whole || main || lags; }

/* share_asks() of `box`, whose track place is read only when nothing else makes the size a share. In a wrapping box a `%` is content (percent_of_hug()). */
static bool share_of(size_val_t size, lv_obj_t *box, bool wide, bool main)
{
    if (!size.pct) return false;
    bool whole = size_whole(size);
    bool lags = !share_asks(whole, main, false) && lagging_place(box, wide) != LV_FLEX_ALIGN_START;
    if (!share_asks(whole, main, lags)) return false;
    return !event_dsc_of(box, wrap_carrier);
}

/* `o`'s size on one axis, as carried, when it is a share of `box`. */
static bool share_in(lv_obj_t *o, lv_obj_t *box, bool w, size_val_t *s)
{
    if (!carried(o, w, s)) return false;
    uintptr_t m = (uintptr_t) event_user_data(box, pct_box_carrier);
    return share_of(*s, box, w, m & (w ? 32u : 64u));
}

/* Whether `box` resolves its shares on that axis itself. */
static bool percent_box_of(lv_obj_t *box, bool w)
{
    return box && ((uintptr_t) event_user_data(box, pct_box_carrier) & (w ? 1u : 2u));
}

/* `s` in px against the content of `o`'s box as it stands; 0 of a box not sized yet, whose SIZE_CHANGED comes later. */
static int32_t size_in_box(lv_obj_t *o, size_val_t s, bool w)
{
    lv_obj_t *box = lv_obj_get_parent(o);
    return s.pct && box ? size_px(s, w ? lv_obj_get_content_width(box) : lv_obj_get_content_height(box)) : s.px;
}

/* Whether the size changed. */
static bool size_place_px(lv_obj_t *widget, int32_t px, bool wide)
{
    if ((wide ? lv_obj_get_style_width(widget, LV_PART_MAIN) : lv_obj_get_style_height(widget, LV_PART_MAIN)) == px) return false;
    if (wide) lv_obj_set_width(widget, px);
    else lv_obj_set_height(widget, px);
    return true;
}

static void size_place(lv_obj_t *o, size_val_t s, bool w, int *moved)
{
    if (size_place_px(o, size_in_box(o, s, w), w) && moved) (*moved)++;
}

/* `o`'s `at` and `%` sizes against its box as it is now. */
static void box_child_placed(lv_obj_t *o, lv_obj_t *box)
{
    uint32_t at;
    if (hold_get(o, HOLD_AT, &at)) at_place(o, box, at);
    size_val_t s, held;
    if (carried(o, true, &held) && !(percent_box_of(box, true) && share_in(o, box, true, &s)))
        size_place(o, held, true, NULL);
    if (carried(o, false, &held) && !(percent_box_of(box, false) && share_in(o, box, false, &s)))
        size_place(o, held, false, NULL);
}

/* A box's SIZE_CHANGED: its `at` children and `%` sizes move before LVGL lays
 * them out again, which it does after every such event anyway - no pass of
 * its own. A child built into a box already sized has no such event: its
 * builder places it (gate_flip()). @req UI-51 @req UI-55 */
/* @cost O(children) per resize; children of one box */
static void box_resized(lv_event_t *e)
{
    lv_obj_t *box = lv_event_get_target_obj(e);
    LUMILANG_COUNT(s_layouts++);
    for (uint32_t k = 0; k < lv_obj_get_child_count(box); k++) box_child_placed(lv_obj_get_child(box, (int32_t) k), box);
}

/* A value held for a box to place `o` by: the box answers its resizes from here on. */
/* @cost O(objects) per full block; O(1) per put else, as hold_put */
static void held_put(lv_obj_t *o, int slot, uint32_t v)
{
    hold_put(o, slot, v);
    lv_obj_t *box = lv_obj_get_parent(o);
    if (box && !event_dsc_of(box, box_resized))
        lv_obj_add_event_cb(box, box_resized, LV_EVENT_SIZE_CHANGED, NULL);
}

/* -1 px and -0.01% as a pack is HOLD_NONE: the next value down keeps it held. */
/* @cost O(objects) per full block; O(1) per put else, as held_put */
static void size_put(lv_obj_t *o, bool w, size_val_t s)
{
    uint32_t v = (uint32_t) size_pack(s);
    held_put(o, w ? HOLD_W : HOLD_H, v == HOLD_NONE ? v - 1 : v);
}

/* A carrier's value, replaced: LVGL publishes no setter for a descriptor's
 * user_data, and removing one keeps the list's capacity. */
static void carrier_put(lv_obj_t *o, lv_event_cb_t cb, uintptr_t v)
{
    lv_event_dsc_t *d = event_dsc_of(o, cb);
    if (d && (uintptr_t) lv_event_dsc_get_user_data(d) == v) return;
    if (d) lv_obj_remove_event_cb(o, cb);
    lv_obj_add_event_cb(o, cb, LV_EVENT_DELETE, (void *) v);
}

static int s_n_percent;        /* shares made by this build, for its log line */
static bool s_percent_open;    /* render_tree()'s build, until percent_resolve() or a refusal closes it */
static bool s_percent_moved;   /* a patch moved a share: some box is marked 16 */

static void percent_open(bool open)
{
    s_percent_open = open;
    s_n_percent = 0;
}

static void percent_flags(lv_obj_t *box, uintptr_t was, uintptr_t now)
{
    if (now == was) return;
    if (was) lv_obj_remove_event_cb(box, pct_box_carrier);
    lv_obj_add_event_cb(box, pct_box_carrier, LV_EVENT_DELETE, (void *) now);
}

/* `box` resolves its shares on one axis from now on; the first mark says whether it hugs that axis. */
static void percent_mark(lv_obj_t *box, bool w, bool main)
{
    uintptr_t was = (uintptr_t) event_user_data(box, pct_box_carrier), axis = w ? 1u : 2u;
    int32_t side = w ? lv_obj_get_style_width(box, LV_PART_MAIN) : lv_obj_get_style_height(box, LV_PART_MAIN);
    if (!(was & axis))
        percent_flags(box, was, was | axis | (side == LV_SIZE_CONTENT ? axis << 2 : 0) | (main ? axis << 5 : 0));
}

/* Where a flex box puts its children across its flow, within a track and the track itself. */
static void flex_places(lv_obj_t *box, lv_flex_align_t place)
{
    lv_obj_set_style_flex_cross_place(box, place, LV_PART_MAIN);
    lv_obj_set_style_flex_track_place(box, place, LV_PART_MAIN);
}

/* `share` out of or back in its box's measure. Hidden, no layout places it, so LVGL sizes a grown one by its content, which a `%` child of its own asks back without end (B-F03e): pinned, it keeps its size. @req SEC-22 */
static void share_hidden(lv_obj_t *share, bool hidden)
{
    if (hidden) lv_obj_add_flag(share, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_remove_flag(share, LV_OBJ_FLAG_HIDDEN);
    share->w_layout = share->h_layout = hidden;
}

/* `box`'s visible shares hidden and pinned, the first 512 (`ours` marks them, to be shown again); how many shares it has. */
/* @cost O(children) per box */
static unsigned percent_hide(lv_obj_t *box, bool w, uint8_t ours[64])
{
    unsigned shares = 0;
    size_val_t s;
    for (uint32_t k = 0; k < lv_obj_get_child_count(box); k++) {
        lv_obj_t *o = lv_obj_get_child(box, (int32_t) k);
        if (!share_in(o, box, w, &s)) continue;
        shares++;
        if (k >= 512 || lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN)) continue;   /* hidden by the document: left so */
        ours[k >> 3] |= (uint8_t) (1u << (k & 7));
        share_hidden(o, true);
    }
    return shares;
}

/* `box` on one axis: when it hugs, measured without its shares (they and their gaps count as nothing) and fixed at
 * that size; then every `%` child its part of it in pixels. With no share left it hugs again. */
/* @cost O(children + 2 layouts) per box */
static void percent_box(lv_obj_t *box, bool w, bool hugs)
{
    uint8_t ours[64] = { 0 };
    if (hugs) {
        size_place_px(box, LV_SIZE_CONTENT, w);
        if (percent_hide(box, w, ours)) {
            lv_obj_update_layout(box);   /* its screen: a layer's is the top layer */
            size_place_px(box, w ? lv_obj_get_width(box) : lv_obj_get_height(box), w);
            for (uint32_t k = 0; k < 512 && k < lv_obj_get_child_count(box); k++)
                if (ours[k >> 3] & (1u << (k & 7))) share_hidden(lv_obj_get_child(box, (int32_t) k), false);
        }
    }
    lv_obj_update_layout(box);
    int32_t base = w ? lv_obj_get_content_width(box) : lv_obj_get_content_height(box);
    if (base < 0 || LV_COORD_IS_SPEC(base)) base = 0;
    lv_flex_align_t place = lagging_place(box, w);
    if (place != LV_FLEX_ALIGN_START) {   /* placed by the size it had: from the start while it is sized */
        flex_places(box, LV_FLEX_ALIGN_START);
        lv_obj_update_layout(box);
    }
    for (uint32_t k = 0; k < lv_obj_get_child_count(box); k++) {
        lv_obj_t *o = lv_obj_get_child(box, (int32_t) k);
        size_val_t s;
        if (carried(o, w, &s)) size_place_px(o, size_px(s, base), w);
    }
    if (place != LV_FLEX_ALIGN_START) {
        lv_obj_update_layout(box);
        flex_places(box, place);
    }
}

/* Phase one: every box that hugs an axis it has shares on, its children's first - a box is measured with its
 * descendants settled. A moved mark is cleared here. */
/* @cost O(nodes) per walk, + 2 layouts a hugging box */
static void percent_measure(lv_obj_t *o)
{
    for (uint32_t k = 0; k < lv_obj_get_child_count(o); k++) percent_measure(lv_obj_get_child(o, (int32_t) k));
    uintptr_t m = (uintptr_t) event_user_data(o, pct_box_carrier);
    if (m & 16u) percent_flags(o, m, m & ~(uintptr_t) 16u);
    if ((m & 5u) == 5u) percent_box(o, true, true);
    if ((m & 10u) == 10u) percent_box(o, false, true);
}

/* Phase two: every resolving box, its parent's first, its shares placed against the size it has now. */
/* @cost O(nodes) per walk, + 1 layout a resolving box */
static void percent_place(lv_obj_t *o)
{
    uintptr_t m = (uintptr_t) event_user_data(o, pct_box_carrier);
    if (m & 1u) percent_box(o, true, false);
    if (m & 2u) percent_box(o, false, false);
    for (uint32_t k = 0; k < lv_obj_get_child_count(o); k++) percent_place(lv_obj_get_child(o, (int32_t) k));
}

/* @cost O(nodes) per pass, + 3 layouts a resolving box; resolving boxes <= the shares a document has */
static void percent_pass(lv_obj_t *root)
{
    percent_measure(root);
    percent_place(root);
}

/* After a build: every share it made, placed. */
/* @cost O(nodes) per build with a share, as percent_pass */
static void percent_resolve(lv_obj_t *parent, bool layers)
{
    if (s_n_percent) {
        percent_pass(parent);
        if (layers) percent_pass(lv_layer_top());
        LUMILOG(I, 128, "%d %% size(s) resolved against parents sized by their content", s_n_percent);
    }
    percent_open(false);
}

/* After a patch that moved a share: the screen's boxes resolved again. */
/* @cost O(nodes) per patch that moved a share, as percent_pass */
static void percent_settle(void)
{
    if (!s_percent_moved) return;
    s_percent_moved = false;
    percent_pass(lv_screen_active());
    percent_pass(lv_layer_top());
}

/* A share of `box` moved: placed by the next percent_settle(). */
static void percent_dirty(lv_obj_t *box)
{
    uintptr_t m = (uintptr_t) event_user_data(box, pct_box_carrier);
    percent_flags(box, m, m | 16u);
    s_percent_moved = true;
}

/* A patch changed `widget`'s size (a text, an image, a bound size): the nearest box above it that hugs with shares is
 * measured again by the next percent_settle(), or it keeps the size its old content had. @req SEC-22 */
/* @cost O(depth) per changed entry */
static void percent_content_moved(lv_obj_t *widget)
{
    for (lv_obj_t *box = text_parent(widget); box; box = lv_obj_get_parent(box)) {
        if ((uintptr_t) event_user_data(box, pct_box_carrier) & 12u) {
            percent_dirty(box);
            return;
        }
    }
}

/* `v` as a size that asks for a part of its parent, written (lv_pct()) or as `o` carries it bound; false when neither. */
static bool percent_asked(lv_obj_t *o, int32_t v, bool w, size_val_t *s)
{
    size_val_t held;
    bool bound = carried(o, w, &held);   /* a bound `%`, as resolve_size() left it */
    int32_t plain = v & ~LV_COORD_TYPE_SPEC;
    if (LV_COORD_IS_SPEC(v) && plain <= 2000 && v != LV_SIZE_CONTENT)
        *s = (size_val_t) { 0, to_i16((plain > 1000 ? 1000 - plain : plain) * 100), true };
    else if (bound) *s = held;
    else return false;
    return true;
}

/* A `%` size, written or bound, of a parent that hugs it on this axis (`hugs`): a share, 0 until the pass places it,
 * the parent marked and the share counted; in a wrapping parent, whose lines it would otherwise size (B-F03b), its own
 * content. Any other size comes back as it went in. A grid stretches nothing, so 100% asks along both axes. */
/* @cost O(objects) per full block; O(1) per put else, as hold_put */
static int32_t percent_of_hug(lv_obj_t *widget, int32_t size, bool hugs, bool wide, flow_t parent_flow)
{
    bool main = parent_flow == FLOW_GRID || parent_flow == (wide ? FLOW_ROW : FLOW_COL);
    lv_obj_t *box = lv_obj_get_parent(widget);
    size_val_t s;
    bool bound = carried(widget, wide, &s);
    if (!hugs || !box || !percent_asked(widget, size, wide, &s)) return size;
    if (event_dsc_of(box, wrap_carrier)) {
        hold_drop(widget, wide ? HOLD_W : HOLD_H);   /* size_set() keeps it content */
        s_guard.percent_of_content++;
        return LV_SIZE_CONTENT;
    }
    if (bound) percent_mark(box, wide, main);   /* a bound one may become a share at a patch */
    if (!share_of(s, box, wide, main)) return size;
    if (!bound) size_put(widget, wide, s);
    percent_mark(box, wide, main);
    s_guard.percent_of_content++;
    s_n_percent++;
    if (!s_percent_open) percent_dirty(box);   /* a subtree built in a patch (a gate, a list row): its settle places it */
    return 0;
}

/* A bound `%` whose names are unresolved at build: unmarked, its hugging box would grow with a patch's share until LVGL asserts. */
/* @cost O(compiles + program) per bound size; as expr_compiled and value_holds */
static void percent_unresolved(const ctx_t *context, lv_obj_t *widget, lumiv_t size, bool hugs, bool wide, flow_t parent_flow)
{
    lv_obj_t *box = lv_obj_get_parent(widget);
    if (!hugs || !box || !lumiv_is_expr_binding(size) || carried(widget, wide, &(size_val_t) {0}) ||
        event_dsc_of(box, wrap_carrier)) return;
    value_code_t scratch = {0};
    const value_code_t *code = expr_compiled(context, size, &scratch);
    if (code && value_holds(code, OP_PERCENT, OP_PERCENT))
        percent_mark(box, wide, parent_flow == FLOW_GRID || parent_flow == (wide ? FLOW_ROW : FLOW_COL));
    value_free(&scratch);
}

/* A size in whole pixels from a float: half away from zero, held far past LUMILANG_SIZE_MAX for size_in_range_int(). */
static int32_t size_round(float px)
{
    return lumilang_round_float(px > 65536.0f ? 65536.0f : px < -65536.0f ? -65536.0f : px);
}

/* A size a value gives as text: px, %, mm or fill, as a written size reads. @req FMT-29 */
/* @cost O(len) per size text; len <= 255 */
static bool value_size_text(const char *p, unsigned n, size_val_t *out)
{
    unsigned k = 0;
    if (n == 4 && !memcmp(p, "fill", 4)) return *out = (size_val_t) { 0, 10000, true }, true;
    while (k < n && (is_digit(p[k]) || p[k] == '.')) k++;
    if (!k) return false;
    float v = number_of_text(p, k);
    p += k, n -= k;
    if (n == 1 && *p == '%') return *out = (size_val_t) { 0, size_round(v * 100.0f), true }, true;
    if (n == 2 && !memcmp(p, "mm", 2)) return out->px = size_round(number_of_mm(v)), true;
    if (n && (n != 2 || memcmp(p, "px", 2))) return false;
    out->px = size_round(v);
    return true;
}

/* A size slot's value, a value string or an `expr`: a number in px with its % part apart, read twice (100% as 0 px,
 * then as 10000) so a `%` enters as its own part; a text through value_size_text(). False on a compile error or an
 * absent key. @req UI-55 @req FMT-29 */
/* @cost O(program) per size; program <= VALUE_PROGRAM_MAX; bounded: a program runs once, twice for a % part */
static bool value_size(const ctx_t *c, lumiv_t v, int32_t i, int32_t total, size_val_t *out)
{
    value_context_t x;
    value_result_t r, full;
    s_percent_full = 0.0f;
    s_units_read = 0;
    bool ok = value_read(c, v, i, total, &x, &r, NULL, value_lookup, NULL);
    s_percent_full = 10000.0f;
    full = r;
    if (ok && !r.is_text && (s_units_read & UNIT_PERCENT)) value_read(c, v, i, total, &x, &full, NULL, value_lookup, NULL);
    s_percent_full = 1.0f;
    if (!ok) return false;
    if (r.is_text) {
        if (value_size_text(r.chars, r.length, out)) return true;
        kind_refused();
        return false;
    }
    float percent = full.number - r.number;
    out->pct = number_nonzero(percent);
    out->px = size_round(r.number);
    out->pct100 = size_round(percent > INT16_MAX ? INT16_MAX : percent < -INT16_MAX ? -INT16_MAX : percent);
    return !x.missing;
}

/* A bound `width`/`height`, either arm, falling back to its `min` on an
 * absent value or an unresolved name. `ease` sweeps the part that moves: the
 * percent when there is one. Build and patch both read it here. @req UI-41 */
/* @cost O(texts + program) per size; as value_size */
static size_val_t size_value(const ctx_t *c, lumiv_t v, int32_t i, int32_t total)
{
    lumiv_t a = lumiv_get(v, LUMIK_MIN);
    int32_t min = lumiv_ok(a) ? lumiv_int(a, 0) : 0;
    size_val_t s = { min, 0, false };
    if (value_is(v) || lumiv_is_expr_binding(v)) {
        if (!value_size(c, v, i, total, &s)) s = (size_val_t) { min, 0, false };
    } else {
        lumiv_t n = bound(c, v);
        s.px = read_as_number(n) ? lumiv_int(n, min) : min;
    }
    s.px = LUMILANG_PX(size_in_range_int(s.px, s.pct ? -LUMILANG_SIZE_MAX : 0));
    if (!lumiv_eased(v)) return s;
    int32_t *moving = s.pct ? &s.pct100 : &s.px;
    *moving = (int32_t) lround(ease_live(v.h, ease_of(v, i), *moving));
    return s;
}

/* A minimum on one axis. */
static void min_axis(lv_obj_t *o, int32_t v, bool w) { if (w) lv_obj_set_style_min_width(o, v, LV_PART_MAIN); else lv_obj_set_style_min_height(o, v, LV_PART_MAIN); }

/* A bound `%` stretch into a parent that hugs is floored while it is 100%, as a written one is. */
static void floor_bound(lv_obj_t *o, bool w, size_val_t s)
{
    uintptr_t axis = w ? 1 : 2, was = (uintptr_t) event_user_data(o, floor_carrier);
    uintptr_t on = size_whole(s) ? 4 : 0;
    if ((was & 3) != axis || (was & 4) == on) return;
    carrier_put(o, floor_carrier, axis | on);
    min_axis(o, on ? LV_SIZE_CONTENT : 0, w);
}

/* A bound size, set; one naming `%` also carries its parts for the resize,
 * and one that fell back to its `min` drops them. */
/* @cost O(objects) per full block; O(1) per put else, as hold_put */
static void size_set(lv_obj_t *o, size_val_t s, bool w, int *moved)
{
    lv_obj_t *box = lv_obj_get_parent(o);
    if (s.pct && box && event_dsc_of(box, wrap_carrier)) return;   /* its own content, as percent_of_hug() set it */
    size_val_t held;
    bool was_share = carried(o, w, &held);
    if (s.pct) size_put(o, w, s);
    else hold_drop(o, w ? HOLD_W : HOLD_H);
    floor_bound(o, w, s);
    if (!percent_box_of(box, w)) {
        size_place(o, s, w, moved);
        return;
    }
    int placed = 0;
    if (!s.pct) size_place(o, s, w, &placed);   /* px: the pass places only shares */
    if (!s.pct && !placed && !was_share) return;
    percent_dirty(box);   /* placed with its siblings, its box resolved first */
    if (moved) (*moved)++;
}

/* `width`/`height` may be a binding (SPEC.md section 6), resolved once here
 * and recorded in its repeat instance's scope - every instance's binding is
 * the one template node. A shape's points follow a patched `height`
 * (line_layout(), lumilang_line_frame.inc). @req UI-41 @req UI-55 */
/* @cost O(texts + instr) per size; as size_value */
static int32_t resolve_size(ctx_t *c, lv_obj_t *o, lumiv_t v, bool w, bool fill_flex, int32_t dflt)
{
    size_val_t s;
    if (h_binding(v)) {
        s = size_value(c, v, repeat_i_of(c), repeat_total_of(c));
        lumip_add_scoped(c, o, v, w ? LUMIP_WIDTH : LUMIP_HEIGHT, s.pct ? s.pct100 : s.px);
    } else {
        if (fill_flex) return LV_SIZE_CONTENT;
        s = (size_val_t) { 0, 0, true };
        if (lumiv_vocab(v) != LUMIVV_PCT || (s.pct100 = (int32_t) luminode_int(v.d, v.h)) % 100 == 0) return size_of(v, dflt);   /* LVGL holds whole percents only */
    }
    if (s.pct) size_put(o, w, s);
    return size_in_box(o, s, w);   /* a box already sized sends no SIZE_CHANGED: the screen, under a root */
}

/* `idv`'s own name, numbered `<id>_<n>` when this build is one instance of
 * many - an `each` LIST item (`scope`) or a `repeat` instance (`in_repeat`,
 * UI-51), `scope.d` winning if somehow both are set. Pulled out of build()
 * to hold its own complexity down (complexcheck). @req UI-51 */
/* The id a number is added to: an instance root's, else `idv` in its scope (UI-58), into `full` when composed. */
static const char *id_text(const ctx_t *c, lumiv_t idv, const char *root, char *full, size_t cap, unsigned *len)
{
    if (root) {
        *len = (unsigned) strlen(root);
        return root;
    }
    const char *sp = lumiv_span(idv, len);
    int w = lumiv_scope(idv) ? lumis_compose(c->scopes, lumiv_scope(idv), LUMIS_ID, sp, *len, full, cap) : -1;
    if (w < 0) return sp;
    *len = (unsigned) w;
    return full;
}

/* @cost O(1) per instance; bounded: a scoped name */
static const char *instance_id_of(ctx_t *c, lumiv_t idv, const char *root)
{
    if (!((c->scope.d || c->in_repeat) && !c->template_mode))
        return root ? root : scoped_name(c, idv, LUMIS_ID);
    /* Numbered in the document's arena; one that runs out leaves the
     * template's own id, which uicheck's check_ids sees as a duplicate. */
    unsigned ilen = 0;
    char full[XP_PREFIX + LUMILANG_INSTANCE_ID_LEN];
    const char *isp = id_text(c, idv, root, full, sizeof full, &ilen);
    int n = c->scope.d ? c->scope_idx : (int) c->repeat_i;
    char id[LUMILANG_INSTANCE_ID_LEN];
    snprintf(id, sizeof id, "%.*s_%d", (int) (ilen > 19 ? 19u : ilen), isp, n);
    /* A rebuild from the retained tree (a local write, DEV-9's restore) finds
     * the ids the first build numbered rather than running out. */
    names_t *names = c->names;
    const char *out = names ? names_find(names, id) : NULL;
    if (out) return out;
    out = names && names->numbered < LUMILANG_INSTANCE_IDS ? names_append(names, id) : NULL;
    if (!out) {
        LUMILOG(W, 33, "each: no room to number '%.*s'; %d is the bound",
                 (int) ilen, isp, LUMILANG_INSTANCE_IDS);
        return root ? root : scoped_name(c, idv, LUMIS_ID);
    }
    names->numbered++;
    return out;
}

/* The box-side half of `clip` (@req UI-48): a `line` child's draw callback reads this flag off its parent. */
static void set_clip_flag(lv_obj_t *o, bool hosts_children, bool want)
{
    /* Set only: the object is new, so the flag is clear, and clearing it allocates LVGL's per-object record. */
    if (hosts_children && want) lv_obj_add_flag(o, LV_OBJ_FLAG_USER_3);
}

/* @cost O(children x (texts + instr)) per node; as grid_row_count, which counts the node's children (or its `each` items) before rows <= 16 (LUMILANG_GRID_MAX_ROWS) is judged */
static void apply_cols(ctx_t *c, lumiv_t node, const char *tname, unsigned tlen,
                        flow_t *flow, int *grid_cols, int *grid_rows)
{
    /* A row's and nowhere else: on a `col` it would mean a second fill
     * order, and a language with two of those is one where a reader has to
     * work out which this node is in. lumilangcheck.js refuses it earlier. */
    lumiv_t cv = P(c, node, LUMIK_COLUMNS);
    if (lumiv_ok(cv) && *flow != FLOW_ROW) {
        LUMILOG(W, 34, "'columns' on a %.*s is not read here; it is a row's",
                 (int) tlen, tname);
        c->rep->ignored_props++;
    } else if (lumiv_ok(cv)) {
        int n = lumiv_int(cv, 0);
        if (n < 1 || n > LUMILANG_GRID_MAX_COLS) {
            LUMILOG(W, 35, "columns %d is outside 1..%d; laid out as a row",
                     n, LUMILANG_GRID_MAX_COLS);
            c->rep->ignored_props++;
        } else if ((*grid_rows = grid_row_count(c, node, n, each_room(lumiv_get(node, LUMIK_EACH), false))) > LUMILANG_GRID_MAX_ROWS) {
            /* Refused, not clamped: clamping would stack every child past
             * the last row on top of the ones in it, which reads as a fault
             * somewhere else. The dump reports cols 0. */
            LUMILOG(W, 36, "columns %d needs %d rows and %d is the bound; "
                     "laid out as a row", n, *grid_rows, LUMILANG_GRID_MAX_ROWS);
            c->rep->ignored_props++;
            *grid_rows = 0;
        } else {
            *grid_cols = n;
            *flow = FLOW_GRID;
        }
    }
}

/* A `line` or a `polygon`: one draw state, one box of points. @req UI-50 */
static inline bool is_shape(int t) { return t == LUMIVV_LINE || t == LUMIVV_POLYGON; }

/* A kind's own fallback for a side the document leaves unstated: a shape
 * has no content to hug, so its box needs a size of its own. */
static void kind_size_default(int t, lumiv_t wv, lumiv_t hv, int32_t *w, int32_t *h)
{
    if ((t == LUMIVV_SLIDER || t == LUMIVV_BAR) && !lumiv_ok(hv)) *h = LUMILANG_PX(14);
    if (t == LUMIVV_TOGGLE) size_default(wv, hv, LUMILANG_PX(52), LUMILANG_PX(28), w, h);
    if (is_shape(t)) size_default(wv, hv, LUMILANG_PX(24), LUMILANG_PX(24), w, h);
    if (t == LUMIVV_INPUT) size_default(wv, hv, mm_milli_px(40000), mm_milli_px(9000), w, h);   /* @req UI-106 */
}

/* What a node's kind decides at construction: build() reads these after. */
typedef struct {
    bool container, hosts_children, value_display, boxed;
    flow_t flow;
    int grid_cols, grid_rows;
} node_kind_t;

enum { NK_CONTAINER = 1, NK_HOSTS = 2, NK_VALUE = 4 };

#ifndef LUMILANG_LVGL_MOCK
/* The one look every row, col, box, spacer and shapes group starts from: lv_theme_default's card with what no container
 * keeps of it taken off. A style slot in place of three and of eight local properties: 59 B of pool a bare box, 18 B a
 * styled one (benchmarks/box-shared-look.yml). A box that scrolls keeps the theme, for its scrollbar's styles. @req CAP-1 */
#if LUMILANG_RECORDS
/* theme_text: the theme card's, which a line's object keeps (its dump's fg). card, gap: what the record path reads of the look, kept
 * as values so that the look itself, 76 B of the pool, is built only for a box object (held). card_*: the theme card's radius,
 * border, padding and scrollbar, which a placeholder keeps. */
static struct { lv_style_t look; lv_color_t text, theme_text, card_bar; uint32_t key; lv_style_value_t card[3]; int16_t gap, card_radius; uint8_t card_border, card_pad, card_bar_opa; bool held; } s_box;
static const lv_style_prop_t BOX_CARD_PROPS[3] = { LV_STYLE_BORDER_COLOR, LV_STYLE_BORDER_POST, LV_STYLE_BG_COLOR };
#else
static struct { lv_style_t look; lv_color_t text; uint32_t key; } s_box;
#endif

/* @cost O(1) per render; bounded: the rebuild below runs once a display and a theme */
static void box_look_made(void)
{
    lv_color_t text = token_by_id(LUMIVV_FG);
    /* The theme sizes its card by the display. */
    uint32_t key = (uint32_t) (lv_dpx(100) * lumilang_density()) << 20 ^ (uint32_t) lv_display_get_horizontal_resolution(NULL) << 10
                   ^ (uint32_t) lv_display_get_vertical_resolution(NULL);
    if (s_box.key == key && lv_color_eq(s_box.text, text)) return;
    lv_obj_t *probe = lv_obj_create(lv_layer_sys());
    s_box.key = key;
    s_box.text = text;
    lv_style_copy(&s_box.look, probe->styles[probe->style_cnt - 1].style);   /* the theme adds its card first, so it is last */
#if LUMILANG_RECORDS
    s_box.theme_text = lv_obj_get_style_text_color(probe, LV_PART_MAIN);
    s_box.card_radius = (int16_t) lv_obj_get_style_radius(probe, LV_PART_MAIN);
    s_box.card_border = (uint8_t) lv_obj_get_style_border_width(probe, LV_PART_MAIN);
    s_box.card_pad = (uint8_t) lv_obj_get_style_pad_top(probe, LV_PART_MAIN);
    s_box.card_bar = lv_obj_get_style_bg_color(probe, LV_PART_SCROLLBAR);
    s_box.card_bar_opa = lv_obj_get_style_bg_opa(probe, LV_PART_SCROLLBAR);
#endif
    lv_obj_delete(probe);
    batch_rearm(NULL);
    lv_style_set_radius(&s_box.look, 0);
    lv_style_set_bg_opa(&s_box.look, LV_OPA_TRANSP);
    lv_style_set_border_width(&s_box.look, 0);
    lv_style_set_pad_all(&s_box.look, 0);
    lv_style_set_text_color(&s_box.look, text);
    lv_obj_report_style_change(&s_box.look);
#if LUMILANG_RECORDS
    for (int at = 0; at < 3; at++)
        if (lv_style_get_prop(&s_box.look, BOX_CARD_PROPS[at], &s_box.card[at]) != LV_STYLE_RES_FOUND)
            s_box.card[at] = lv_style_prop_get_default(BOX_CARD_PROPS[at]);
    lv_style_value_t gap;
    s_box.gap = lv_style_get_prop(&s_box.look, LV_STYLE_PAD_COLUMN, &gap) == LV_STYLE_RES_FOUND ? (int16_t) gap.num : 0;
    if (!s_box.held) lv_style_reset(&s_box.look);   /* no object attaches it: the values above are all a record reads */
#endif
}

#if LUMILANG_RECORDS
/* An object is about to attach the look: built again if it was let go, and kept from here on. */
/* @cost O(1) per call; as box_look_made */
static void box_look_hold(void)
{
    if (s_box.held) return;
    s_box.held = true;
    s_box.key = 0;
    box_look_made();
}
#endif

/* A plain object no theme is applied to, as on a display with none: its styles would only be overridden. */
static lv_obj_t *box_create(lv_obj_t *parent)
{
#if LUMILANG_RECORDS
    box_look_hold();
#endif
    lv_display_t *display = lv_obj_get_display(parent);
    lv_theme_t *theme = display->theme;
    display->theme = NULL;
    lv_obj_t *box = batch_rearm(lv_obj_create(parent));
    display->theme = theme;
    lv_obj_add_style(box, &s_box.look, LV_PART_MAIN);
    return box;
}
enum { NK_BOX = 16 };
#else
enum { NK_BOX = 0 };
#define box_create lv_obj_create
#define box_look_made() ((void) 0)
#endif

/* No lv_line_create(): a shape draws itself onto a plain lv_obj. @req UI-29 */
static const struct {
    uint8_t t, flags, flow;
    lv_obj_t *(*create)(lv_obj_t *parent);
} NODE_KINDS[] = {
    { LUMIVV_ROW, NK_CONTAINER | NK_HOSTS | NK_BOX, FLOW_ROW, lv_obj_create },
    { LUMIVV_COL, NK_CONTAINER | NK_HOSTS | NK_BOX, FLOW_COL, lv_obj_create },
    { LUMIVV_BOX, NK_CONTAINER | NK_HOSTS | NK_BOX, FLOW_NONE, lv_obj_create },
    { LUMIVV_LABEL, 0, FLOW_NONE, text_create },
    { LUMIVV_BUTTON, NK_CONTAINER | NK_HOSTS, FLOW_NONE, button_create },   /* @req UI-124 */
    { LUMIVV_ARC, NK_HOSTS | NK_VALUE, FLOW_CENTER, arc_create },   /* @req UI-124 */
    { LUMIVV_BAR, NK_VALUE, FLOW_NONE, bar_create },   /* @req UI-124 */
    { LUMIVV_SLIDER, 0, FLOW_NONE, slider_create },   /* @req UI-124 */
    { LUMIVV_TOGGLE, 0, FLOW_NONE, toggle_create },   /* @req UI-124 */
    { LUMIVV_SCALE, NK_VALUE, FLOW_NONE, scale_create },   /* @req UI-31 @req UI-124 */
    { LUMIVV_LINE, NK_VALUE, FLOW_NONE, lv_obj_create },
    { LUMIVV_POLYGON, NK_VALUE, FLOW_NONE, lv_obj_create },
    { LUMIVV_IMAGE, NK_VALUE, FLOW_NONE, picture_create },   /* @req UI-60 @req UI-124 */
    { LUMIVV_SHAPES, NK_CONTAINER | NK_HOSTS | NK_BOX, FLOW_SHAPES, lv_obj_create },
    { LUMIVV_INPUT, 0, FLOW_NONE, lv_obj_create },   /* @req UI-106 */
};

/* The kind's lv_*_create() and what it decides; NULL for a `type` the schema does
 * not know, which build() answers with a placeholder. */
/* @cost O(rows) per node; bounded: NODE_KINDS is fixed; rows <= 16 */
static lv_obj_t *create_node_obj(ctx_t *c, lv_obj_t *parent, lumiv_t node, int t,
                                  const char *tname, unsigned tlen, node_kind_t *k)
{
    for (size_t i = 0; i < sizeof NODE_KINDS / sizeof NODE_KINDS[0]; i++) {
        if (NODE_KINDS[i].t != (t == LUMIVV_SPACER ? LUMIVV_BOX : t)) continue;   /* a spacer is a box: spacer_defaults() */
        unsigned f = NODE_KINDS[i].flags;
        k->boxed = (f & NK_BOX) && !lumiv_ok(P(c, node, LUMIK_SCROLL));
        lv_obj_t *o = k->boxed ? box_create(parent) : NODE_KINDS[i].create(parent);
        k->container = f & NK_CONTAINER;
        k->hosts_children = (f & NK_HOSTS) && t != LUMIVV_SPACER;   /* set_clip_flag() on a host allocates LVGL's per-object record */
        k->value_display = f & NK_VALUE;
        k->flow = (flow_t) NODE_KINDS[i].flow;
        if (t == LUMIVV_ROW || t == LUMIVV_COL || t == LUMIVV_BOX)
            apply_cols(c, node, tname, tlen, &k->flow, &k->grid_cols, &k->grid_rows);
        return o;
    }
    return NULL;
}

#if LUMILANG_RECORDS
/* Whether create_node_obj() makes an object for type `t`; any other `type` gets build_placeholder()'s. */
/* @cost O(rows) per node; bounded: NODE_KINDS is fixed; rows <= 16 */
static bool node_kind_known(int t)
{
    for (size_t i = 0; i < sizeof NODE_KINDS / sizeof NODE_KINDS[0]; i++)
        if (NODE_KINDS[i].t == (t == LUMIVV_SPACER ? LUMIVV_BOX : t)) return true;
    return false;
}
#endif

/* LVGL's default lv_obj is a card: an opaque theme background and a border. */
static void no_card(lv_obj_t *obj)
{
    lv_obj_set_style_border_width(obj, 0, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(obj, LV_OPA_TRANSP, LV_PART_MAIN);
}

/* A slider's knob and a switch's indicator are LVGL PARTS, which
 * lv_theme_default reaches directly - styling the container does not touch
 * them; an arc's track and swept part are the parts lumilang_arc.inc draws.
 * apply_style_obj() runs after this, from build(). @req UI-11 */
/* @cost O(items) per node; a shape's line_draw_init(), as line_draw_alloc, the other kinds O(1) */
static void apply_kind_part_styles(ctx_t *c, lv_obj_t *o, lumiv_t node, int t)
{
    if (t == LUMIVV_ARC) {
        lv_obj_set_style_arc_color(o, token_by_id(LUMIVV_SURFACE_3), LV_PART_MAIN);
        lv_obj_set_style_arc_color(o, token_by_id(LUMIVV_ACCENT), LV_PART_INDICATOR);
    } else if (t == LUMIVV_BAR || t == LUMIVV_SLIDER) {
        lv_obj_set_style_bg_color(o, token_by_id(LUMIVV_SURFACE_3), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(o, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_bg_color(o, token_by_id(LUMIVV_ACCENT), LV_PART_INDICATOR);
        lv_obj_set_style_bg_opa(o, LV_OPA_COVER, LV_PART_INDICATOR);
        lv_obj_set_style_bg_color(o, token_by_id(LUMIVV_FG), LV_PART_KNOB);
        lv_obj_set_style_bg_opa(o, LV_OPA_COVER, LV_PART_KNOB);
        lv_obj_set_style_border_width(o, 0, LV_PART_KNOB);
        lv_obj_set_style_shadow_width(o, 0, LV_PART_KNOB);
    } else if (t == LUMIVV_TOGGLE) {
        lv_obj_set_style_bg_color(o, token_by_id(LUMIVV_SURFACE_3), LV_PART_MAIN);
        lv_obj_set_style_bg_color(o, token_by_id(LUMIVV_SURFACE_3), LV_PART_INDICATOR);
        lv_obj_set_style_bg_color(o, token_by_id(LUMIVV_ACCENT),
                                  LV_PART_INDICATOR | LV_STATE_CHECKED);
        lv_obj_set_style_bg_color(o, token_by_id(LUMIVV_MUTED), LV_PART_KNOB);
        lv_obj_set_style_bg_color(o, token_by_id(LUMIVV_ON_ACCENT),
                                  LV_PART_KNOB | LV_STATE_CHECKED);
        lv_obj_set_style_border_width(o, 0, LV_PART_MAIN);
        lv_obj_set_style_border_width(o, 0, LV_PART_KNOB);
        lv_obj_set_style_shadow_width(o, 0, LV_PART_KNOB);
    } else if (is_shape(t)) {
        /* A bare lv_obj_create() carries the theme's opaque card background,
         * suppressed the same way `container` (below) suppresses it for a
         * row/col/button - a line paints a stroke, nothing behind it.
         * line_draw_init() registers the draw state HERE, before
         * apply_styles() runs below: apply_line_style() (lumilang_line_draw.inc)
         * has to find it already registered to override its default stroke.
         * `points` is filled in once the box is sized - build_line_points(),
         * near lv_obj_set_size() below. @req UI-29 */
        no_card(o);
        line_draw_init(c, node, o, t == LUMIVV_POLYGON);
    } else if (t == LUMIVV_BUTTON) {
        lv_obj_set_style_bg_color(o, token_by_id(LUMIVV_SURFACE_2), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(o, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_text_color(o, token_by_id(LUMIVV_FG), LV_PART_MAIN);
        lv_obj_set_style_shadow_width(o, 0, LV_PART_MAIN);
        button_pressed_styles(c, o);
    } else if (t == LUMIVV_INPUT) {   /* a field: a box with an edge, the accent's while it types @req UI-106 */
        lv_obj_set_style_bg_color(o, token_by_id(LUMIVV_SURFACE_2), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(o, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_border_color(o, token_by_id(LUMIVV_OUTLINE), LV_PART_MAIN);
        lv_obj_set_style_border_width(o, 1, LV_PART_MAIN);
        lv_obj_set_style_border_color(o, token_by_id(LUMIVV_ACCENT), LV_PART_MAIN | LV_STATE_EDITED);
        lv_obj_set_style_border_width(o, LV_MAX(2, mm_milli_px(500)), LV_PART_MAIN | LV_STATE_EDITED);
        lv_obj_set_style_radius(o, mm_milli_px(1000), LV_PART_MAIN);
        lv_obj_set_style_pad_all(o, mm_milli_px(1500), LV_PART_MAIN);
        lv_obj_set_style_text_color(o, token_by_id(LUMIVV_FG), LV_PART_MAIN);
        lv_obj_set_style_text_font(o, font_role_v(LUMIVV_BODY), LV_PART_MAIN);
        lv_obj_set_style_shadow_width(o, 0, LV_PART_MAIN);
    } else if (t == LUMIVV_SCALE) {
        /* No unlit/lit split (apply_scale_style()'s own comment says why),
         * so one default per part: the ring/track dim like an unswept arc,
         * major ticks readable, minor ticks quieter. A class's `scale-color`
         * overrides all three at once. */
        no_card(o);
        lv_obj_set_style_line_color(o, token_by_id(LUMIVV_SURFACE_3), LV_PART_MAIN);
        lv_obj_set_style_arc_color(o, token_by_id(LUMIVV_SURFACE_3), LV_PART_MAIN);
        lv_obj_set_style_line_color(o, token_by_id(LUMIVV_FG), LV_PART_INDICATOR);
        lv_obj_set_style_line_color(o, token_by_id(LUMIVV_MUTED), LV_PART_ITEMS);
    }
}

/* A bound `value` moved in steps reports the nearest whole number: a fractional range is counted and logged. */
static void whole_reports(bound_range_t range)
{
    if (bound_is_whole(range)) return;
    unsigned counted = ++s_guard.sizes_clamped;
    if (!(counted & (counted - 1))) LUMILOG(W, 176, "an arc or slider over a range of fractions or one unit reports whole numbers");
}

/* The type of a slider or arc with no `value`, which shows its `bind` instead; else 0. @req UI-141 */
static int control_bound(lumiv_t value, int type)
{
    return !lumiv_ok(value) && (type == LUMIVV_ARC || type == LUMIVV_SLIDER) ? type : 0;
}

/* SPEC.md section 2 gives arc/bar/slider/toggle one generic bound `value` -
 * `scale` is the one exception (scale_build(), called from build() - a dial
 * has a RANGE, not one number). Returns control_bound()'s type when `bind`
 * stands in, else 0. @req UI-31 */
/* @cost O(names) per node; names = state names */
static int apply_bound_value(ctx_t *c, lv_obj_t *o, lumiv_t node, int t)   // namecheck: ok the apply_* parts' own ctx, object and type
{
    lumiv_t val = P(c, node, LUMIK_VALUE);
    int bound_type = control_bound(val, t);
    if (bound_type) val = lumiv_get(node, LUMIK_BIND);
    if (!lumiv_ok(val)) return 0;
    lumiv_t number = bound(c, val);
    int32_t reading = 0;
    lumip_kind_t k = 0;
    if (t == LUMIVV_TOGGLE) {
        reading = lumiv_int(number, 0) != 0;
        read_as_number(number);   /* a value of another kind is off, counted */
        if (reading) lv_obj_add_state(o, LV_STATE_CHECKED);
        k = LUMIP_VALUE_TOGGLE;
    } else if (t == LUMIVV_ARC || t == LUMIVV_BAR || t == LUMIVV_SLIDER) {
        bound_range_t range = bound_range_of(val);
        reading = bound_reading(number, range, range.min);
        if (t != LUMIVV_BAR && !bound_type) whole_reports(range);
        native_range_set(o, range);
        native_value_set(o, reading);
        k = t == LUMIVV_ARC ? LUMIP_VALUE_ARC : t == LUMIVV_BAR ? LUMIP_VALUE_BAR : LUMIP_VALUE_SLIDER;
    }
    /* Only when a widget actually took the number. The range is the
     * document's and does not move, so the patch re-sets the value alone.
     */
    if (k && state_binding(val)) lumip_add_value(c, o, val, k, reading);
    return bound_type;
}

/* A `%` or `mm` read in an `at` coordinate: `at` is percent of the box as a bare number, so the coordinate reads 0 and is
 * counted, logged at the 1st, 2nd, 4th... @req UI-139 */
static void at_unit_refused(void)
{
    unsigned counted = ++s_guard.units_refused;
    if (!(counted & (counted - 1))) LUMILOG(W, 186, "an at coordinate names a unit (percent sign or mm), which it takes none of: it reads 0 (%u so far)", counted);
}

/* One coordinate of `at`: a number, a `$` or an `expr`, through its own
 * `ease`; `*reads` (NULL: not asked) is set when a state change must place it again. @req UI-55 */
/* @cost O(texts + program) per coordinate; as value_number */
static double at_coord(const ctx_t *c, lumiv_t comp, int32_t i, int32_t total, bool *reads)
{
    double v = 0.0;
    if (lumiv_is_num(comp)) return lumiv_dbl(comp);
    if (lumiv_is_expr_binding(comp)) {
        bool r = false;
        float number = 0.0f;
        s_units_read = 0;
        value_number(c, comp, i, total, &number, reads ? &r : NULL);   /* what it reads is a walk of its names: asked once, at build */
        v = number_to_double(number);
        if (s_units_read) {
            v = 0.0;
            at_unit_refused();
        }
        if (reads) *reads = *reads || r;
    } else if (lumiv_is_obj(comp)) {
        lumiv_t n = bound(c, comp);
        v = read_as_number(n) ? lumiv_dbl(n) : 0.0;
        if (reads) *reads = true;
    }
    bound_group(c, comp, &v);
    return lumiv_eased(comp) ? ease_live(comp.h, ease_of(comp, i), v) : v;
}

/* A written `at` coordinate in 1/AT_UNIT of a percent: a whole number held to 0-100, or a decimal of up to two places
 * (as lumilangcheck allows) in it, whose 6.4 units a hundredth is never half a unit away from the nearest, so this is
 * also the double's answer. False for anything else, read in double instead. @req UI-51 */
static bool at_written_units(lumiv_t comp, int32_t *units)
{
    unsigned length = 0;
    const char *text = lumiv_type(comp) == LUMIN_NUMBER ? luminode_span(comp.d, comp.h, &length) : NULL;
    int32_t hundredths = lumiv_type(comp) == LUMIN_INT ? clampi(luminode_int(comp.d, comp.h), 0, 100) * 100
                         : text ? luminode_decimal_hundredths(text, length) : -1;
    *units = (hundredths * (AT_UNIT / 20) + 2) / 5;   /* x 640 / 100, to the nearest */
    return hundredths >= 0;
}

/* Clamped into its coordinate's range: 0-100, a polar radius 0-50, an angle only finite. */
static double line_pt_clamp(bool polar, uint8_t coord, double v)
{
    if (polar && coord) return isfinite(v) ? v : 0.0;
    v = line_pt_clamp_pct(v);
    return polar && v > 50.0 ? 50.0 : v;
}

/* `at` as the packed position at_place() reads. @req UI-51 @req UI-55 */
/* @cost O(texts + instr) per node; bounded: two coordinates */
static uintptr_t at_pos(const ctx_t *c, lumiv_t at, int32_t i, int32_t total, bool *reads)
{
    lumiv_t comp[2];
    bool polar = line_pt_comps(at, comp);
    double v[2];
    int32_t units[2];
    for (int k = 0; k < 2; k++) {
        if (!polar && at_written_units(comp[k], &units[k])) continue;
        v[k] = at_coord(c, comp[k], i, total, reads);
        if (lumiv_eased(comp[k]) && s_ease_mode == EASE_TRACK) ease_track(comp[k].h, ease_of(comp[k], i), v[k], false);
        v[k] = line_pt_clamp(polar, (uint8_t) k, v[k]);
        if (!polar) units[k] = (int32_t) lround(v[k] * AT_UNIT);
    }
    if (polar) {
        units[0] = (int32_t) lround(line_pt_clamp_pct(50.0 + v[0] * fx_sin_d(v[1] + 90.0)) * AT_UNIT);
        units[1] = (int32_t) lround(line_pt_clamp_pct(50.0 + v[0] * fx_sin_d(v[1])) * AT_UNIT);
    }
    return (uintptr_t) units[0] << 16 | (uintptr_t) units[1];
}

/* `at` under a row, a col or a grid: logged, counted and not placed, by objects and by records alike. */
static void at_refused(ctx_t *c)
{
    LUMILOG(W, 37, "'at' places a widget in a box, not a row, col or grid; not placed");
    c->rep->ignored_props++;
}

/* `at`: this widget's centre at a position of its parent box, offset from the
 * box's content centre, out of flow so it never sizes the box. Placed now,
 * again whenever the box's size changes, and on a state change when it
 * reads one. @req UI-51 @req UI-55 */
/* @cost O(texts + instr) per node; as at_pos */
static void apply_at(ctx_t *c, lv_obj_t *o, lumiv_t node, lv_obj_t *parent, flow_t pflow)
{
    lumiv_t at = P(c, node, LUMIK_AT);
    if (!lumiv_ok(at)) return;
    if (pflow != FLOW_NONE) {
        at_refused(c);
        return;
    }
    bool reads = false;
    uintptr_t pos = at_pos(c, at, repeat_i_of(c), repeat_total_of(c), &reads);
    lv_obj_add_flag(o, LV_OBJ_FLAG_FLOATING);
    held_put(o, HOLD_AT, (uint32_t) pos);
    if (reads) lumip_add_in_scope(c, o, at, LUMIP_AT);
    at_place(o, parent, pos);
}

/* A `set` action: the device writes its own state, on the screen document
 * alone - the handle is read back from it (on_set(), lumilang_set.inc). @req UI-57 */
static void apply_set(ctx_t *c, lv_obj_t *o, lumiv_t act, lv_event_code_t code)
{
#if LUMILANG_RECORDS
    lumiv_t set = action_set(act);
#else
    lumiv_t set = lumiv_is_obj(act) ? lumiv_get(act, LUMIK_SET) : lumiv_none();
#endif
    if (!lumiv_is_obj(set)) return;
    if (!c->record) {
        LUMILOG(W, 11, "set: only the screen's own document writes local state; ignored");
        c->rep->ignored_props++;
        return;
    }
    lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(o, on_set, code, (void *) (uintptr_t) (set.h | (uint32_t) set.s << 16));
}

/* The keypad's focus lives in lumilang_focus.inc, which comes after the sheets it reads. */
static void focus_join(ctx_t *c, lv_obj_t *o);

/* A value display takes no press unless it has an action or a `bind`. */
static bool press_refused(ctx_t *context, lumiv_t node, int bound_type, bool value_display)
{
    return value_display && !bound_type && !lumiv_ok(P(context, node, LUMIK_ON));
}

/* @cost O(1) per node; bounded: a node's keys */
static void apply_actions(ctx_t *c, lv_obj_t *o, lumiv_t node)
{
    lumiv_t on = P(c, node, LUMIK_ON);
    if (!lumiv_ok(on)) return;
    const char *tap = action_verb(c, o, lumiv_get(on, LUMIK_TAP));
    const char *hold = action_verb(c, o, lumiv_get(on, LUMIK_HOLD));
    const char *chg = action_verb(c, o, lumiv_get(on, LUMIK_CHANGE));
    lumiv_t run = lumiv_get(on, LUMIK_REPEAT);
    const char *repeat = action_verb(c, o, run);
    if (lumiv_ok(run)) {   /* first: its gate stops what it holds back (repeat_gate, lumilang_action.inc) @req UI-108 */
        lv_obj_add_event_cb(o, repeat_gate, LV_EVENT_PRESSED, NULL);
        lv_obj_add_event_cb(o, repeat_gate, LV_EVENT_CLICKED, NULL);
        lv_obj_add_event_cb(o, repeat_gate, LV_EVENT_LONG_PRESSED_REPEAT, NULL);
    }
    if (tap || hold) {
        /* Including a bare row or box the document hung an action on. */
        lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE);
    }
    if (lumiv_ok(lumiv_get(on, LUMIK_TAP)) || lumiv_ok(lumiv_get(on, LUMIK_HOLD))) {
        apply_zone(c, o, P(c, node, LUMIK_ZONE));
        focus_join(c, o);
    }
    apply_set(c, o, lumiv_get(on, LUMIK_TAP), LV_EVENT_CLICKED);
    apply_set(c, o, lumiv_get(on, LUMIK_HOLD), LV_EVENT_LONG_PRESSED);
    apply_set(c, o, run, LV_EVENT_LONG_PRESSED_REPEAT);
    if (tap)  lv_obj_add_event_cb(o, on_tap, LV_EVENT_CLICKED, (void *) tap);
    if (hold) lv_obj_add_event_cb(o, on_hold, LV_EVENT_LONG_PRESSED, (void *) hold);
    if (repeat) lv_obj_add_event_cb(o, on_hold, LV_EVENT_LONG_PRESSED_REPEAT, (void *) repeat);
    if (chg)  lv_obj_add_event_cb(o, on_change, LV_EVENT_VALUE_CHANGED, (void *) chg);
    if (chg && (native_editable(o) || toggle_is(o))) {
        focus_join(c, o);   /* a control the person sets is a stop whether or not it also has a tap */
    }
}

/* Recorded BEFORE the early return: a node hidden right now builds nothing,
 * so a later state that unhides it is a widget appearing out of nothing. */
/* @cost O(texts + instr) per node; as truthy */
static bool build_hidden(ctx_t *c, lumiv_t node)
{
    lumiv_t hid = P(c, node, LUMIK_HIDDEN);
    bool is_hidden = lumiv_ok(hid) && (lumiv_is_true(hid) || truthy(c, hid));
    if (!state_binding(hid) && !expr_reads(c, hid)) return is_hidden;
    lumip_entry_t *e = lumip_add(c, NULL, hid, LUMIP_COND, is_hidden);
    if (e && s_mark && e == s_fp + s_mark->at && !is_hidden) {   /* the gate this node closes is its `hidden`'s */
        s_mark->hid = true;
        s_mark->runs = (uint16_t) runs_now();
    }
    return is_hidden;
}

static void (*s_reach_after)(void);
static bool s_reach_pending;

static void reach_after(void *unused)
{
    (void) unused;
    s_reach_pending = false;
    if (s_reach_after) s_reach_after();
}

/* After the build that reached it, before the next frame: lv_async_call() runs ahead of the refresh timer. A call
 * left over from a hook since cleared finds `after` gone, or runs the new one, which has nothing to join. */
static void reach_due(void)
{
    if (s_reach_pending || !s_reach_after) return;
    s_reach_pending = true;
    lv_async_call(reach_after, NULL);
}

/* A document-scope node with an id, built: a split document's screen reached (lumilazy.h). @req FMT-15 */
static void reach(lumiv_t node)
{
    unsigned len = 0;
    const char *id = lumis_document_id(node, &len);
    if (id && len && s_reach_hook(id, len)) reach_due();
}

/* What a `type` the schema does not know leaves beside its placeholder: the warning that names it and the report's
 * count. The placeholder's object and its record (tree_placeholder_read()) both file it here. */
static void placeholder_filed(ctx_t *c, const char *tname, unsigned tlen)
{
    LUMILOG(W, 38, "unknown node type '%.*s' — placeholder", (int) tlen, tname);
    c->rep->unknown_types++;
}

/* A `type` the schema does not know arrives as LUMIVV_FREE: a visible placeholder,
 * named, rather than dropped. */
static lv_obj_t *build_placeholder(ctx_t *c, lv_obj_t *parent, const char *tname, unsigned tlen)
{
    placeholder_filed(c, tname, tlen);
    lv_obj_t *o = batch_rearm(lv_obj_create(parent));
    lv_obj_set_size(o, LUMILANG_PX(24), LUMILANG_PX(24));
    lv_obj_set_style_bg_color(o, token_by_id(LUMIVV_DANGER), LV_PART_MAIN);
    batch_finish(o);
    return o;
}

/* Before anything else, so the log reads top-down like the document; a key
 * nobody reads is as unread inside a `when` patch. */
/* @cost O(patches x keys) per node; keys, patches <= 48 (schema $defs/style, a node's `when`) */
static void report_ignored(ctx_t *c, lumiv_t node, int t, const char *tstr)
{
    unsigned kind = kind_of(t);
    count_ignored(c, node, kind, tstr);
    LUMIV_FOREACH(patch, lumiv_get(node, LUMIK_WHEN)) {
        if (lumiv_is_obj(patch)) count_ignored(c, patch, kind, tstr);
    }
    lumiv_t own = lumiv_get(node, LUMIK_STYLE);   /* a nameless class: its unread keys named as a class's are (`states`, SPEC 10) */
    if (lumiv_is_obj(own)) count_ignored_style_body(c, own, "(inline)", 8, false, true, NULL);
}

/* A widget build just made, not drawn yet, loses SCROLLABLE. lv_obj_set_scrollable() first measures and invalidates
 * its scrollbars' area (lv_obj_get_scrollbar_area(), most of what the flag costs a widget) to repaint pixels nothing
 * has drawn: the widget's whole box is invalid from its creation anyway. */
static void fresh_unscrollable(lv_obj_t *widget)
{
#ifdef LUMILANG_LVGL_MOCK
    lv_obj_remove_flag(widget, LV_OBJ_FLAG_SCROLLABLE);
#else
    widget->scrollable = 0;
#endif
}

/* LVGL's container default is a scrollable, clickable, theme-grey card. A box_create() object has its look already. */
static void container_defaults(lv_obj_t *o, bool boxed)
{
    if (!boxed) {
        no_card(o);
        lv_obj_set_style_pad_all(o, 0, LV_PART_MAIN);
        lv_obj_set_style_radius(o, 0, LV_PART_MAIN);
        /* The theme's text colour on every lv_obj blocks inheritance from the screen. */
        lv_obj_set_style_text_color(o, token_by_id(LUMIVV_FG), LV_PART_MAIN);
    }
    fresh_unscrollable(o);
    /* LVGL hit-tests the TOPMOST clickable object, so a row inside a button ate
     * the tap; apply_actions() puts CLICKABLE back where it was asked for. */
    lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);
}

/* A node's id as the names arena keeps it; NULL with none. */
/* @cost O(1) per node; bounded: a scoped name */
static const char *node_id_of(ctx_t *context, lumiv_t node)
{
    lumiv_t id_value = P(context, node, LUMIK_ID);
    const char *root = NULL;
    if (lumis_is_root(context->scopes, LUMIS_INDEX(node.s), node.h)) {   /* an instance's root: the instance's id, its prefix @req UI-58 */
        unsigned prefix_length;
        const char *prefix = lumis_prefix(context->scopes, context->fs, &prefix_length);
        root = names_printf(context->names, "%.*s", (int) prefix_length - 1, prefix);
        if (!root) return NULL;
    } else if (!lumiv_is_str(id_value)) {
        return NULL;
    }
    return instance_id_of(context, id_value, root);
}

/* @cost O(1) per node; as node_id_of */
static void apply_id(ctx_t *c, lv_obj_t *o, lumiv_t node)
{
    const char *id = node_id_of(c, node);
    if (id) lumilang_obj_set_id(o, id);
}

/* The dump reports `enabled:false`, so uicheck can tell a control that is off
 * from one that is broken. A value, not structure: patched, never rebuilt. */
/* @cost O(texts + instr) per node; as truthy */
static void apply_state_flag(ctx_t *c, lv_obj_t *o, lumiv_t v, lv_state_t state, lumip_kind_t k)
{
    bool on = lumiv_ok(v) && (lumiv_is_true(v) || truthy(c, v));
    if (on) lv_obj_add_state(o, state);
    if (state_binding(v) || expr_reads(c, v)) lumip_add(c, o, v, k, on);
}

/* @cost O(texts + instr) per node; as truthy */
static void apply_disabled(ctx_t *c, lv_obj_t *o, lumiv_t node)
{
    apply_state_flag(c, o, P(c, node, LUMIK_DISABLED), LV_STATE_DISABLED, LUMIP_DISABLED);
}

/* Never LV_OBJ_FLAG_CHECKABLE: the server sets it, a tap only asks
 * (USER_4 marks the node for on_tap). @req UI-56 */
/* @cost O(texts + instr) per node; as truthy */
static void apply_checked(ctx_t *c, lv_obj_t *o, lumiv_t node)
{
    lumiv_t v = P(c, node, LUMIK_CHECKED);
    if (!lumiv_ok(v)) return;
    lv_obj_add_flag(o, LV_OBJ_FLAG_USER_4);
    apply_state_flag(c, o, v, LV_STATE_CHECKED, LUMIP_CHECKED);
}

/* `wrap` on a grid: logged and counted, by objects and by records alike. */
static void grid_wrap_refused(ctx_t *c, lumiv_t node)
{
    if (!lumiv_ok(P(c, node, LUMIK_WRAP))) return;
    LUMILOG(W, 39, "wrap beside columns: the column count is the wrap point");
    c->rep->ignored_props++;
}

static void apply_layout(ctx_t *c, lv_obj_t *o, lumiv_t node, const node_kind_t *k, flow_t pflow)
{
    if (k->flow == FLOW_GRID) {
        /* The columns are equal by construction, so `justify` and `align` place a
         * child inside its CELL; `columns` IS the wrap point. @req UI-16 */
        grid_wrap_refused(c, node);
        lv_obj_set_grid_dsc_array(o, GRID_TRACK(GRID_FR, k->grid_cols),
                                  grid_rows_dsc(c, node, pflow, k->grid_rows));
    } else if (k->flow == FLOW_ROW || k->flow == FLOW_COL) {
        /* LVGL SPLITS THE CROSS AXIS IN TWO - within the track and the track
         * itself - and one `align` drives both, with different fallbacks. */
        bool wraps = lumiv_is_true(P(c, node, LUMIK_WRAP));
        if (wraps && !event_dsc_of(o, wrap_carrier)) lv_obj_add_event_cb(o, wrap_carrier, LV_EVENT_DELETE, NULL);
        lv_obj_set_flex_flow(o, k->flow == FLOW_ROW
            ? (wraps ? LV_FLEX_FLOW_ROW_WRAP : LV_FLEX_FLOW_ROW)
            : (wraps ? LV_FLEX_FLOW_COLUMN_WRAP : LV_FLEX_FLOW_COLUMN));
        lv_obj_set_flex_align(o,
            flex_align(P(c, node, LUMIK_JUSTIFY), LV_FLEX_ALIGN_START),
            flex_align(P(c, node, LUMIK_ALIGN), LV_FLEX_ALIGN_CENTER),
            flex_align(P(c, node, LUMIK_ALIGN), LV_FLEX_ALIGN_START));
    }
}

/* LENGTHS, so TOUCH.md rule 3's gap between two tappable edges is something a
 * document can express; a bare number is device pixels. @req UI-7 */
/* @cost O(1) per node; bounded: a node's keys */
static void apply_spacing(ctx_t *c, lv_obj_t *o, lumiv_t node, const char *tstr)
{
    lumiv_t gap = P(c, node, LUMIK_GAP);
    if (lumiv_ok(gap)) {
        int32_t g = length_of(c, gap, LUMIK_GAP, tstr, 0);
        lv_obj_set_style_pad_column(o, g, LV_PART_MAIN);
        lv_obj_set_style_pad_row(o, g, LV_PART_MAIN);
    }
    lumiv_t pad = P(c, node, LUMIK_PADDING);
    if (lumiv_ok(pad))
        lv_obj_set_style_pad_all(o, length_of(c, pad, LUMIK_PADDING, tstr, 0), LV_PART_MAIN);
}

/* A floor under whatever the flow works out, for TOUCH.md rule 1, and a
 * ceiling: a minimum, not a fixed height that leaves dead space. @req UI-7 */
/* @cost O(1) per node; bounded: a node's keys */
static void apply_min_max(ctx_t *c, lv_obj_t *o, lumiv_t node)
{
    lumiv_t min_w = P(c, node, LUMIK_MIN_WIDTH), min_h = P(c, node, LUMIK_MIN_HEIGHT);
    if (lumiv_ok(min_w)) lv_obj_set_style_min_width(o, size_of(min_w, 0), LV_PART_MAIN);
    if (lumiv_ok(min_h)) lv_obj_set_style_min_height(o, size_of(min_h, 0), LV_PART_MAIN);
    lumiv_t max_w = P(c, node, LUMIK_MAX_WIDTH), max_h = P(c, node, LUMIK_MAX_HEIGHT);
    if (lumiv_ok(max_w)) lv_obj_set_style_max_width(o, size_of(max_w, LV_COORD_MAX), LV_PART_MAIN);
    if (lumiv_ok(max_h)) lv_obj_set_style_max_height(o, size_of(max_h, LV_COORD_MAX), LV_PART_MAIN);
}

/* A spacer is a box that takes the free space: an axis with no size is 1 px, and with no size along its flow it grows; whether it does. @req UI-7 */
static bool spacer_defaults(ctx_t *context, lv_obj_t *widget, lumiv_t node, flow_t parent_flow)
{
    lumiv_t width = P(context, node, LUMIK_WIDTH), height = P(context, node, LUMIK_HEIGHT);
    if (!lumiv_ok(width)) {
        lv_obj_set_width(widget, LUMILANG_PX(1));
        hold_drop(widget, HOLD_W);   /* a share apply_size() made of the stretch it replaces */
    }
    if (!lumiv_ok(height)) {
        lv_obj_set_height(widget, LUMILANG_PX(1));
        hold_drop(widget, HOLD_H);
    }
    bool grows = !lumiv_ok(parent_flow == FLOW_ROW ? width : height);
    if (grows) lv_obj_set_flex_grow(widget, 1);
    return grows;
}

/* Whether the node takes a share of its row's or col's free space. */
static bool apply_grow(ctx_t *context, lv_obj_t *widget, lumiv_t node, bool from_fill, bool spacer, flow_t parent_flow)
{
    lumiv_t grow = P(context, node, LUMIK_GROW);
    uint8_t share = lumiv_ok(grow) ? (uint8_t) lumiv_int(grow, 0) : from_fill;
    if (lumiv_ok(grow) || from_fill) lv_obj_set_flex_grow(widget, share);
    return (spacer && spacer_defaults(context, widget, node, parent_flow)) || share;
}

/* Cross axis: containers stretch, leaves hug. Main axis: `fill` is flex-grow,
 * or 100% would let the first child consume the row. */
/* Whether a size leaves this node hugging its content: content, or a percent, share
 * or grid cell of a parent that hugs. A stated length is never hugging, `grow` or not:
 * its children stretch into that length. A minimum or maximum only bounds a hugging size. */
static bool hugs_axis(int32_t size, bool shares, bool parent_hugs)
{
    if (LV_COORD_IS_SPEC(size) && size != LV_SIZE_CONTENT) return parent_hugs;   /* a percent */
    return size == LV_SIZE_CONTENT && (parent_hugs || !shares);
}

/* Only of a parent that hugs the axis; a stated minimum is the floor instead. */
static bool floor_stretches(bool whole, bool min_stated) { return whole && !min_stated; }

/* A cross-axis stretch into a parent that hugs it is pct(100) of a size that does
 * not count it: its siblings', or 0 alone, and a 0-wide row takes no tap (#1117).
 * Its own content is its floor, whatever a max or a scroll says (LVGL's min wins over max). */
static void floor_axis(ctx_t *c, lv_obj_t *o, lumiv_t node, bool hugs, int32_t v, bool w)
{
    if (!hugs) return;
    size_val_t held;
    bool bound = carried(o, w, &held);
    bool stretch = bound || v == lv_pct(100);   /* a bound one is floored only while it is whole: floor_bound() */
    if (!floor_stretches(stretch, stretch && lumiv_ok(P(c, node, w ? LUMIK_MIN_WIDTH : LUMIK_MIN_HEIGHT)))) return;   /* the minimum is looked up for a stretch only */
    if (bound) {
        carrier_put(o, floor_carrier, w ? 1 : 2);
        floor_bound(o, w, held);
    } else {
        min_axis(o, LV_SIZE_CONTENT, w);
    }
}

/* What a node's children read as its size: a bound `%` is a percent, as a written one is. */
static int32_t hug_size(lv_obj_t *o, bool w, int32_t v) { size_val_t held; return carried(o, w, &held) ? lv_pct(100) : v; }

static void floor_stretch(ctx_t *c, lv_obj_t *o, lumiv_t node, flow_t pflow, int32_t w, int32_t h)
{
    if (pflow != FLOW_COL && pflow != FLOW_ROW) return;
    floor_axis(c, o, node, pflow == FLOW_COL ? c->hug_w : c->hug_h, pflow == FLOW_COL ? w : h, pflow == FLOW_COL);
}

/* What this node's children stretch into: content, or a share or cell of a parent that hugs. */
static void hug_of(ctx_t *c, lumiv_t node, flow_t pflow, int32_t w, int32_t h, bool w_fill, bool h_fill,
                   bool grow_from_fill, bool hug[2])
{
    bool cell = pflow == FLOW_GRID;
    bool w_cell = cell && (w_fill || !lumiv_ok(P(c, node, LUMIK_WIDTH)));
    bool h_cell = cell && (h_fill || !lumiv_ok(P(c, node, LUMIK_HEIGHT)));
    lumiv_t gv = P(c, node, LUMIK_GROW);
    bool grows = lumiv_ok(gv) ? lumiv_int(gv, 0) > 0 : grow_from_fill;
    hug[0] = hugs_axis(w, (pflow == FLOW_ROW && grows) || w_cell, c->hug_w);
    hug[1] = hugs_axis(h, (pflow == FLOW_COL && grows) || h_cell, c->hug_h);
}

/* @cost O(pts x (count x instr + xnames x names)) per node; a line's points, else O(1) */
/* Whether the node grows along its parent's main axis. */
static bool apply_size(ctx_t *c, lv_obj_t *o, lumiv_t node, int t, const node_kind_t *k, flow_t pflow, bool hug[2])
{
    lumiv_t wv = P(c, node, LUMIK_WIDTH), hv = P(c, node, LUMIK_HEIGHT);
    bool w_is_main = (pflow == FLOW_ROW), h_is_main = (pflow == FLOW_COL);
    bool w_fill = lumiv_is_str(wv) && lumiv_vocab(wv) == LUMIVV_FILL;
    bool h_fill = lumiv_is_str(hv) && lumiv_vocab(hv) == LUMIVV_FILL;
    bool grow_from_fill = (w_fill && w_is_main) || (h_fill && h_is_main);

    int32_t cross_default = k->container ? lv_pct(100) : LV_SIZE_CONTENT;
    int32_t wd = LV_SIZE_CONTENT, hd = LV_SIZE_CONTENT;
    if (pflow == FLOW_ROW) hd = cross_default;
    else if (pflow == FLOW_COL) wd = cross_default;

    /* In a grid `fill` is the cell's (LV_GRID_ALIGN_STRETCH): pct(100) would claim
     * the whole grid for a pass, the circular case LVGL resolves by guessing. */
    bool fill_is_cell = (pflow == FLOW_GRID);
    int32_t w = resolve_size(c, o, wv, true, w_fill && (w_is_main || fill_is_cell), wd);
    int32_t h = resolve_size(c, o, hv, false, h_fill && (h_is_main || fill_is_cell), hd);
    kind_size_default(t, wv, hv, &w, &h);
    if (t == LUMIVV_IMAGE) image_build(c, o, node, wv, hv, &w, &h);
    w = percent_of_hug(o, w, c->hug_w, true, pflow);
    h = percent_of_hug(o, h, c->hug_h, false, pflow);
    percent_unresolved(c, o, wv, c->hug_w, true, pflow);
    percent_unresolved(c, o, hv, c->hug_h, false, pflow);
    size_place_px(o, w, true);
    size_place_px(o, h, false);
    if (is_shape(t)) build_line_shape(c, o, node, t == LUMIVV_POLYGON);

    floor_stretch(c, o, node, pflow, w, h);
    apply_min_max(c, o, node);
    bool grows = apply_grow(c, o, node, grow_from_fill, t == LUMIVV_SPACER, pflow);
    hug_of(c, node, pflow, hug_size(o, true, w), hug_size(o, false, h), w_fill, h_fill, grow_from_fill, hug);
    return grows;
}

/* `margin` and its sides: room outside the box that a row, col or grid keeps beside its `gap`; a press lands on the box
 * alone, and a side of 0 sets no style. LVGL's flex gives a growing child its share before its main-axis margin, which
 * would push the line past its end: that margin is refused (lumilangcheck's rule `margin`). @req UI-7 */
static void (*const MARGIN_SETTERS[4])(lv_obj_t *, int32_t, lv_style_selector_t) = {
    lv_obj_set_style_margin_top, lv_obj_set_style_margin_right, lv_obj_set_style_margin_bottom, lv_obj_set_style_margin_left };

/* Each side's length, its own key beating `margin`; whether any is not 0. */
/* @cost O(1) per node; bounded: five keys */
static bool margin_sides(ctx_t *context, lumiv_t node, const char *type_name, int32_t side[4])
{
    lumiv_t every = P(context, node, LUMIK_MARGIN);
    lumiv_t own[4] = { P(context, node, LUMIK_MARGIN_TOP), P(context, node, LUMIK_MARGIN_RIGHT), P(context, node, LUMIK_MARGIN_BOTTOM), P(context, node, LUMIK_MARGIN_LEFT) };
    bool any = false;
    for (int side_index = 0; side_index < 4; side_index++) {
        lumiv_t stated = lumiv_ok(own[side_index]) ? own[side_index] : every;
        side[side_index] = lumiv_ok(stated) ? length_of(context, stated, LUMIK_MARGIN, type_name, 0) : 0;
        any |= side[side_index] != 0;
    }
    return any;
}

/* `margin` as a layout keeps it, by objects and by records alike: the four sides, none outside a row, col or grid,
 * and none along the main axis of a child that grows there. False: nothing to keep. */
/* @cost O(1) per node; bounded: five keys */
static bool margin_kept(ctx_t *context, lumiv_t node, const char *type_name, flow_t parent_flow, bool grows, int32_t side[4])
{
    if (!margin_sides(context, node, type_name, side)) return false;
    if (parent_flow != FLOW_ROW && parent_flow != FLOW_COL && parent_flow != FLOW_GRID) {
        LUMILOG(W, 184, "'margin' on a %s outside a row, col or grid: nothing keeps room for it", type_name);
        context->rep->ignored_props++;
        return false;
    }
    int start = parent_flow == FLOW_ROW ? 3 : 0, end = parent_flow == FLOW_ROW ? 1 : 2;
    if (parent_flow != FLOW_GRID && grows && (side[start] || side[end])) {
        LUMILOG(W, 185, "'margin' along a growing %s's main axis: its share leaves no room for it", type_name);
        context->rep->ignored_props++;
        side[start] = side[end] = 0;
    }
    return true;
}

/* @cost O(1) per node; bounded: five keys */
static void apply_margin(ctx_t *context, lv_obj_t *widget, lumiv_t node, const char *type_name, flow_t parent_flow, bool grows)
{
    int32_t side[4];
    if (!margin_kept(context, node, type_name, parent_flow, grows, side)) return;
    for (int side_index = 0; side_index < 4; side_index++)
        if (side[side_index]) MARGIN_SETTERS[side_index](widget, side[side_index], LV_PART_MAIN);
}

/* `span` on a child of anything but a grid: reported, not ignored, by objects and by records alike; it gets a plain row. */
static void span_refused(ctx_t *c, flow_t pflow)
{
    LUMILOG(W, 40, "'span' on a child of a %s: only a grid has cells",
             pflow == FLOW_ROW ? "row" : pflow == FLOW_COL ? "col" : "non-container");
    c->rep->ignored_props++;
}

/* lv_obj_set_grid_cell() writes six local style properties and creates
 * NOTHING, so a grid costs less than the nested rows it replaces. */
static void apply_cell(ctx_t *c, lv_obj_t *o, lumiv_t node, flow_t pflow)
{
    if (pflow == FLOW_GRID && c->grid_cols > 0) {
        if (line_is_route(c, node)) return;
        int span = grid_span_of(c, node, c->grid_cols);
        int cell_row = 0, cell_col = 0;
        grid_place(&c->grid_row, &c->grid_col, span, c->grid_cols, &cell_row, &cell_col);
        lv_obj_set_grid_cell(o, grid_cell_align(P(c, node, LUMIK_WIDTH), c->grid_x), cell_col, span,
                                grid_cell_align(P(c, node, LUMIK_HEIGHT), c->grid_y), cell_row, 1);
    } else if (lumiv_ok(P(c, node, LUMIK_SPAN))) {
        span_refused(c, pflow);
    }
}

/* Rule 17's stated exemption, read off `node` and not through P(): a `when`
 * swapping one class's reason for another's is harder to audit. @req UI-5 */
/* @cost O(1) per node; bounded: a scoped name */
static void apply_note(ctx_t *c, lv_obj_t *o, lumiv_t node)
{
    lumiv_t nt = lumiv_get(node, LUMIK_NOTE);
    if (!lumiv_is_str(nt)) return;
    unsigned nlen = 0;
    lumiv_span(nt, &nlen);
    const char *note = nlen ? name_of(c, nt) : NULL;
    if (note) lv_obj_add_event_cb(o, note_carrier, LV_EVENT_DELETE, (void *) note);
}

/* A node dragged against the panel's edge may ask for its rectangle back; this
 * only MARKS it (USER_1), and gesture.c honours it on the side strips alone,
 * never over home and settings. @req UI-4 */
static void apply_gesture(ctx_t *c, lv_obj_t *o, lumiv_t node)
{
    lumiv_t gx = P(c, node, LUMIK_TOUCH_ACTION);
    if (!lumiv_is_str(gx) || lumiv_vocab(gx) != LUMIVV_NONE) return;
    lv_obj_add_flag(o, LV_OBJ_FLAG_USER_1);
    c->rep->excluded++;
}

/* ---- texts a row or col lays out and draws itself (lumilang_text.inc's runs, #3183) ---- */
#ifndef LUMILANG_LVGL_MOCK

/* Whether every key of `object` is one of `keys`. */
/* @cost O(keys x n) per object; keys <= 48, n <= 7 */
static bool keys_within(lumiv_t object, const unsigned char *keys, size_t count)
{
    LUMIV_FOREACH(member, object) {
        int key = lumiv_key(member);
        if (key != LUMIK_NONE && !key_in(keys, count, key)) return false;
    }
    return true;
}

/* A literal text, or one bound plainly: a state path with at most a step and its ends. */
/* @cost O(keys) per text; keys <= 4; bounded: a binding holds a few keys */
static bool run_text_ok(lumiv_t text)
{
    static const unsigned char BINDING[] = { LUMIK__, LUMIK_STEP, LUMIK_MIN, LUMIK_MAX };
    if (lumiv_is_obj(text)) return state_binding(text) && keys_within(text, BINDING, sizeof BINDING);
    return !lumiv_ok(text) || lumiv_is_str(text) || lumiv_is_num(text);
}

/* Classes named outright, none a condition picks. */
/* @cost O(names) per node; names <= 8 */
static bool run_class_ok(lumiv_t cls)
{
    if (!lumiv_is_arr(cls)) return !lumiv_ok(cls) || lumiv_is_str(cls);
    LUMIV_FOREACH(name, cls) if (!lumiv_is_str(name)) return false;
    return true;
}

/* Whether the document draws a route: a route's end finds its element by id among the objects (lumilang_route.inc), so a
 * text with an id keeps its object there. Read once per document; a packed array's points may read as one, the safe side. */
/* @cost O(nodes) per document; nodes <= 65535, one key read each */
static bool doc_routes(const luminode_doc_t *doc)
{
    static uint32_t serial;   /* the document's serial + 1; 0: none read */
    static bool routes;
    if (serial == doc->serial + 1) return routes;
    serial = doc->serial + 1;
    routes = false;
    for (uint16_t handle = 1; handle < doc->n && !routes; handle++) routes = luminode_key(doc, handle) == LUMIK_ROUTE;
    return routes;
}

/* A label a run stands for exactly: no size, place, look, press, motion or condition of its own; a literal or plainly
 * bound text; classes that only pick its font, colour and alignment. Anything else keeps its object. */
/* @cost O(cls x keys + scopes) per child; cls <= 8, keys <= 48; bounded: keys_within scans one node's keys */
static bool run_node_ok(ctx_t *context, lumiv_t child)
{
    static const unsigned char NODE[] = { LUMIK_TYPE, LUMIK_TEXT, LUMIK_CLASS, LUMIK_STYLE, LUMIK_ID, LUMIK_TEXT_ALIGN, LUMIK_RESERVE };
    static const unsigned char PAINT[] = { LUMIK_FONT, LUMIK_COLOR, LUMIK_TEXT_ALIGN };
    if (!lumiv_is_obj(child) || lumiv_vocab(lumiv_get(child, LUMIK_TYPE)) != LUMIVV_LABEL || !keys_within(child, NODE, sizeof NODE)) return false;
    if (lumis_find(context->scopes, child.h, LUMIS_INDEX(child.s))) return false;   /* an instance: its definition's root builds */
    if (!run_text_ok(lumiv_get(child, LUMIK_TEXT)) || !run_class_ok(lumiv_get(child, LUMIK_CLASS))) return false;
    if (lumiv_ok(P(context, child, LUMIK_ID)) && doc_routes(context->doc)) return false;
    resolve_node_classes(context, child);
    for (int class_index = 0; class_index < context->n_cls; class_index++)
        if (!keys_within(cls_node(context, class_index), PAINT, sizeof PAINT)) return false;
    return true;
}

/* Whether `node`, a row or col built as `widget`, lays its children out itself: all plain texts, one track. */
/* @cost O(children x (cls x keys + scopes)) per container; children <= TEXT_RUNS_MAX */
static __attribute__((noinline)) bool runs_host_ok(ctx_t *context, lv_obj_t *widget, lumiv_t node, flow_t flow)
{
    if ((flow != FLOW_ROW && flow != FLOW_COL) || lv_obj_has_flag(widget, LV_OBJ_FLAG_SCROLLABLE) || lumiv_is_true(P(context, node, LUMIK_WRAP))
        || lumiv_ok(lumiv_get(node, LUMIK_EACH)) || lumiv_is_true(P(context, node, LUMIK_CACHE)) || lv_obj_get_child_count(widget)) return false;
    int count = 0;
    LUMIV_FOREACH(child, lumiv_get(node, LUMIK_CHILDREN)) {
        if (++count > TEXT_RUNS_MAX || !run_node_ok(context, child)) return false;
    }
    return count > 0;
}

/* apply_style_obj()'s text half for a run: the last class's font and colour win. */
/* @cost O(cls) per text; cls <= 8; bounded: a font role resolves from a short table */
static void run_paint(ctx_t *context, text_run_t *run, lumiv_t node)
{
    context->clip_want = context->base_fill = false;   /* as apply_styles() leaves them */
    lumiv_t value;
    if (lumiv_ok(value = class_paint_key(context, node, LUMIK_COLOR))) {
        run->color = token_of(value);
        run->own |= RUN_COLOR;
    }
    if (lumiv_ok(value = class_paint_key(context, node, LUMIK_FONT))) {
        run->font = font_role_v(scaled_role_v(lumiv_vocab(value)));
        run->own |= RUN_FONT;
    }
}

/* What build_self() and build_text() make of a label run_node_ok() took, with no object: its id, its classes' font,
 * colour and alignment, its text and the entry that patches it, the one line it is cut to and its `reserve`. */
/* @cost O(cls x keys + texts) per text; as build_text */
static void build_run(ctx_t *context, text_runs_t *runs, lumiv_t node)
{
    text_run_t *run = &runs->run[runs->count];
    *run = (text_run_t) { .marker = &s_run_marker, .index = runs->count, .dots_at = TEXT_DOTS_STALE, .max_height = INT16_MAX, .text_height = -1 };
    if (s_reach_hook) reach(node);
    context->rep->nodes++;
    report_ignored(context, node, LUMIVV_LABEL, "label");
    run->id = node_id_of(context, node);
    run_paint(context, run, node);
    runs->count++;
    lumiv_t text = P(context, node, LUMIK_TEXT);
    if (!lumiv_ok(text)) {
        run->text = lv_strdup("");
        return;
    }
    char scratch[LUMILANG_TEXT_MAX];
    bool reads = false;
    const char *shown = label_text(context, lumiv_is_obj(text) ? bound(context, text) : text, text, scratch, sizeof scratch, &reads);
    run->text = lv_strdup(shown ? shown : "");
    if (state_binding(text) || reads) lumip_add(context, (lv_obj_t *) run, text, LUMIP_TEXT, false);
    const lv_font_t *font = run_font(runs, run);
    run->max_height = (int16_t) (lv_font_get_line_height(font) + lv_obj_get_style_text_line_space(runs->host, LV_PART_MAIN));
    lumiv_t text_align = P(context, node, LUMIK_TEXT_ALIGN);
    if (lumiv_is_str(text_align)) {
        run->align = text_align_of(text_align);
        run->own |= RUN_ALIGN;
    }
    run->min_width = (int16_t) LV_MAX(0, reserve_width(context, node, text, font, lv_obj_get_style_text_letter_space(runs->host, LV_PART_MAIN),
                                                  scratch, sizeof scratch));
}

/* `node`'s children built as runs of `widget`, as build() would build each: in its scope, one level down. False when there is
 * no pool for the block, and the children are built as objects. */
/* @cost O(children x (cls x keys + texts)) per container; children <= TEXT_RUNS_MAX */
static __attribute__((noinline)) bool build_runs(ctx_t *context, lv_obj_t *widget, lumiv_t node, flow_t flow)
{
    int count = 0;
    LUMIV_FOREACH(child, lumiv_get(node, LUMIK_CHILDREN)) count++;
    text_runs_t *runs = text_runs_create(widget, count, flow == FLOW_ROW);
    if (!runs) return false;
    uint16_t scope_was = context->fs;
    context->depth++;
    LUMIV_FOREACH(child, lumiv_get(node, LUMIK_CHILDREN)) {
        context->fs = LUMIS_INDEX(child.s);
        build_run(context, runs, child);
    }
    context->depth--;
    context->fs = scope_was;
    return true;
}
#else   /* the mock's widgets are all objects */
static bool runs_host_ok(ctx_t *context, lv_obj_t *widget, lumiv_t node, flow_t flow) { (void) context; (void) widget; (void) node; (void) flow; return false; }
static bool build_runs(ctx_t *context, lv_obj_t *widget, lumiv_t node, flow_t flow) { (void) context; (void) widget; (void) node; (void) flow; return false; }
#endif

/* An instance: its definition's root, built in the instance's scope;
 * `*was_one` false and nothing built when `node` has no scope. @req UI-58 */
/* @cost O(scopes) per instance; scopes <= 2047 (lumis_find searches linearly) */
LEVEL_PART lv_obj_t *build_instance(ctx_t *c, lv_obj_t *parent, lumiv_t node, flow_t pflow, bool *was_one)
{
#if LUMILANG_RECORDS
    lumiv_t root = instance_root_of(c, node);
    *was_one = lumiv_ok(root);
    return *was_one ? build(c, parent, root, pflow) : NULL;
#else
    uint16_t s = lumis_find(c->scopes, node.h, LUMIS_INDEX(node.s));
    *was_one = s != 0;
    return s ? build(c, parent, lumiv_at_scope(c->doc, c->scopes->s[s].def, s), pflow) : NULL;
#endif
}

LEVEL_PART lv_obj_t *build_node(ctx_t *c, lv_obj_t *parent, lumiv_t node, flow_t pflow);

/* `node` built in the scope it is read in, which `c->fs` names while it builds. @req UI-58 */
/* @cost O(scopes + pts x (count x instr + xnames x names)) per node; the recursion over children is the build's O(nodes) */
static lv_obj_t *build(ctx_t *c, lv_obj_t *parent, lumiv_t node, flow_t pflow)
{
    if (c->depth >= LUMILANG_MAX_DEPTH) return NULL;   /* adopt_doc() refused this deep @req DEV-21 */
    gate_mark_t m, *outer = s_mark;
    bool gated = gate_open(c, parent, pflow, &m);
    c->depth++;
    uint16_t was = c->fs;
#if LUMILANG_RECORDS
    scope_read_in(c, node.s);
#else
    c->fs = LUMIS_INDEX(node.s);
#endif
    bool instance = false;
    s_mark = gated ? &m : NULL;
    lv_obj_t *o = build_instance(c, parent, node, pflow, &instance);
    if (!instance) o = build_node(c, parent, node, pflow);
    s_mark = outer;
    c->fs = was;
    c->depth--;
    if (gated) gate_close(c, &m, parent, node, pflow, o);
    return o;
}

/* What build_node() carries across the build of a node's children. */
typedef struct {
    flow_t flow;
    bool hosts, hug[2], drag_outer;
    int32_t route_gap_outer;
} built_t;

/* One node's own widget, everything but its children. Out of line on purpose:
 * the apply_*() helpers inline into it and their locals are most of a frame,
 * which would otherwise sit on the stack once per level of the recursion
 * below. @req DEV-21 */
/* @cost O(cls x keys + pts x (count x instr + xnames x names)) per node; cls <= 8, keys <= 48 */
static __attribute__((noinline)) lv_obj_t *build_self(ctx_t *c, lv_obj_t *parent, lumiv_t node,
                                                      flow_t pflow, built_t *b)
{
    lumiv_t tv = P(c, node, LUMIK_TYPE);
    if (!lumiv_is_str(tv)) return NULL;
    const int t = lumiv_vocab(tv);
    unsigned tlen = 0;
    const char *tname = lumiv_span(tv, &tlen);
    if (build_hidden(c, node)) return NULL;
    if (s_reach_hook) reach(node);

    node_kind_t k = { .flow = FLOW_NONE };
    lv_obj_t *o = create_node_obj(c, parent, node, t, tname, tlen, &k);
    if (!o) return build_placeholder(c, parent, tname, tlen);

    /* Every lv_*_create() ends in lv_obj_class_init_obj(), which turns style
     * refreshing back on; one re-arm covers all of them. */
    batch_rearm(o);
    c->rep->nodes++;
    apply_kind_part_styles(c, o, node, t);

    char tbuf[24];
    const char *tstr = lumiv_text(tv, tbuf, sizeof tbuf);
    report_ignored(c, node, t, tstr);

    /* LVGL sets SCROLLABLE in the base constructor, so every leaf reported
     * `"scroll":"xy"` to the dump. @req UI-5 */
    fresh_unscrollable(o);
    if (k.container) container_defaults(o, k.boxed);
    apply_id(c, o, node);

    b->route_gap_outer = c->route_gap;   /* a class's route_gap is the subtree's */
    apply_styles(c, o, node);
    set_clip_flag(o, k.hosts_children, c->clip_want);
    apply_disabled(c, o, node);
    apply_checked(c, o, node);

    apply_layout(c, o, node, &k, pflow);
    apply_spacing(c, o, node, tstr);
    bool grows = apply_size(c, o, node, t, &k, pflow, b->hug);
    apply_margin(c, o, node, tstr, pflow, grows);
    apply_cell(c, o, node, pflow);
    /* After `padding`: the lane is added to the document's padding, not instead. */
    if (k.container && t != LUMIVV_SPACER) apply_scroll(c, o, node);

    int bound_type = apply_bound_value(c, o, node, t);
    /* A dial has a RANGE, not one `value`. @req UI-31 */
    if (t == LUMIVV_SCALE) scale_build(c, o, node);   /* lumilang_scale.inc */
    build_text(c, o, node, t);

    apply_actions(c, o, node);
    if (t == LUMIVV_INPUT) {   /* @req UI-106 */
        build_input(c, o, node);
        apply_set(c, o, lumiv_get(P(c, node, LUMIK_ON), LUMIK_SUBMIT), LV_EVENT_READY);   /* after the report: a `set` may rebuild */
        focus_join(c, o);
    }
    b->drag_outer = apply_drag(c, o, node, bound_type);
    if (bound_type) focus_join(c, o);   /* a bound control is a keypad stop */
    apply_hit(c, o, node);
    apply_at(c, o, node, parent, pflow);
    /* A clickable arc, bar, scale or line eats a tap meant for its ancestor (UI-31.md, UI-32.md).
     * @req UI-2 @req UI-10 @req UI-31 @req UI-32 */
    if (press_refused(c, node, bound_type, k.value_display))
        lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);
    apply_note(c, o, node);
    apply_gesture(c, o, node);
    apply_motion(c, o, node);
    look_node(c, o, node);
    if (k.container && t != LUMIVV_SHAPES && lumiv_is_true(P(c, node, LUMIK_CACHE))) surf_add(o);   /* a group: shapes_build() */

    /* NOTHING BELOW MAY WRITE A STYLE TO `o`. */
    batch_finish(o);
    b->hosts = k.hosts_children;
    b->flow = k.flow;
    return o;
}

/* @cost O(cls x keys + pts x (count x instr + xnames x names)) per node; as build_self */
LEVEL_PART lv_obj_t *build_node(ctx_t *c, lv_obj_t *parent, lumiv_t node, flow_t pflow)
{
    built_t b = { .route_gap_outer = c->route_gap, .drag_outer = c->in_drag };
    lv_obj_t *o = build_self(c, parent, node, pflow, &b);
    if (!o || !b.hosts) {
        c->route_gap = b.route_gap_outer;
        c->in_drag = b.drag_outer;
        return o;
    }
    bool hug_w = c->hug_w, hug_h = c->hug_h, chain = c->kids_chain;
    c->hug_w = b.hug[0];
    c->hug_h = b.hug[1];
    c->kids_chain = kids_chain_of(c, o, node, chain);
    gate_swap(c, node, o, b.flow);
    if (!runs_host_ok(c, o, node, b.flow) || !build_runs(c, o, node, b.flow)) build_children(c, o, node, b.flow);
    c->hug_w = hug_w;
    c->hug_h = hug_h;
    c->kids_chain = chain;
    c->route_gap = b.route_gap_outer;
    c->in_drag = b.drag_outer;
    return o;
}

