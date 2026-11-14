/* POC, not for merge. The record path, a `toggle`: a record drawn as lumilang_toggle.inc draws its object (the track, its
 * fill once checked, the knob placed by toggle_knob_in()), turned by a tap, a key's act or a state change as the object
 * is, the knob's slide and the track's ease on LVGL's animation clock as the object's are. Included by lumilang_tree.inc
 * after the looks and the shapes; not what a press is (lumilang_tree_input.inc) or what a turn reports
 * (lumilang_tree_values.inc). */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* What a toggle record keeps beside it (hosted as TK_TOGGLE): the knob's way, as lumilang_toggle_t keeps an object's,
 * and the track's ease, as LVGL's style transition keeps one (NATIVE_EASE on the indicator). */
typedef struct {
    tree_t *tree;      /* whose record it is: its animations run outside every tree */
    uint16_t record;
    int16_t travel;    /* the knob's way across while it slides, 0..TOGGLE_TRAVEL; TOGGLE_AT_REST when it does not */
    tval_t from;       /* the track's colour and opacity where its ease began */
    uint8_t eased;     /* how far that ease is, of 255; 255: at rest in its state's look */
    bool drawn;        /* drawn once: a turn before that shows at once, as an object not yet rendered (toggle_slide()) */
} tree_toggle_t;

/* @cost O(hosts) per call; as tree_host_of; bounded: a binary search, log hosts steps */
static tree_toggle_t *tree_toggle_of(uint16_t record)
{
    return s_tree.n[record].kind == TK_TOGGLE ? tree_host_of(record) : NULL;
}

/* The track's look in a state, as apply_kind_part_styles() and s_toggle_track_on give the object's indicator: clear over
 * the third surface, the accent covering once checked. */
static tval_t tree_toggle_look(bool checked)
{
    return tlook_val(token_by_id(checked ? LUMIVV_ACCENT : LUMIVV_SURFACE_3), checked ? LV_OPA_COVER : LV_OPA_TRANSP);
}

/* The track as it is drawn now: its state's look, or between where its ease began and that look, mixed as LVGL's style
 * transition mixes a colour and a number (tlook_mix()). */
static tval_t tree_toggle_track(const tree_toggle_t *toggle, bool checked)
{
    tval_t to = tree_toggle_look(checked), now = tlook_mix(TLP_BG, toggle->from, to, toggle->eased);
    now.num = tlook_mix(TLP_BG_OPA, toggle->from, to, toggle->eased).num;
    return now;
}

/* A toggle record as toggle_draw() and lv_obj_draw() draw its object: the round track on the third surface, the
 * track's fill over it, the knob (`muted`, on the accent's ink once checked) where toggle_knob_in() puts it. */
/* @cost O(hosts + readings + depth x tracks) per draw; as tree_toggle_of, tree_draw_ring and tlook_fade */
/* Out of line: inlined, its locals would widen every level of tree_draw()'s recursion. */
static __attribute__((noinline)) void tree_draw_toggle(lv_layer_t *layer, uint16_t at, const lv_area_t *box, tree_recolor_t recolor)
{
    const tree_node_t *record = &s_tree.n[at];
    tree_toggle_t *toggle = tree_toggle_of(at);
    if (!toggle) return;
    bool checked = record->state & TST_CHECKED;
    tval_t track = tree_toggle_track(toggle, checked);
    lv_draw_rect_dsc_t paint;
    lv_draw_rect_dsc_init(&paint);
    paint.base.layer = layer;
    paint.radius = LV_RADIUS_CIRCLE;
    paint.bg_color = tree_recolored(token_by_id(LUMIVV_SURFACE_3), recolor);
    paint.bg_opa = tlook_fade(record, LV_OPA_COVER);
    lv_draw_rect(layer, &paint, box);
    tree_draw_ring(layer, at, box, 0, tree_recolored(token_by_id(LUMIVV_FG), recolor), true);   /* focus: the ring follows the object's own fill */
    paint.bg_color = tree_recolored(track.color, recolor);
    paint.bg_opa = tlook_fade(record, track.num);
    lv_draw_rect(layer, &paint, box);
    lv_area_t knob = toggle_knob_in(*box, toggle->travel, checked, false);
    paint.bg_color = tree_recolored(token_by_id(checked ? LUMIVV_ON_ACCENT : LUMIVV_MUTED), recolor);
    paint.bg_opa = tlook_fade(record, LV_OPA_COVER);
    lv_draw_rect(layer, &paint, &knob);
    toggle->drawn = true;
}

/* One frame of the knob's slide or of the track's ease: the record repaints. */
/* @cost O(areas x areas) per frame; as tree_invalidate */
static void tree_toggle_frame(tree_toggle_t *toggle)
{
    if (toggle->tree->dead || !toggle->tree->n) return;
    tree_t *was = tree_enter(toggle->tree);
    tree_invalidate(&s_tree.n[toggle->record], 0);
    tree_leave(was);
}

/* @cost O(areas x areas) per frame; as tree_toggle_frame */
static void tree_toggle_slid(void *block, int32_t travel)
{
    tree_toggle_t *toggle = block;
    toggle->travel = (int16_t) travel;
    tree_toggle_frame(toggle);
}

/* @cost O(areas x areas) per landing; as tree_toggle_slid */
static void tree_toggle_landed(lv_anim_t *slide)
{
    tree_toggle_slid(slide->var, TOGGLE_AT_REST);
}

/* @cost O(areas x areas) per frame; as tree_toggle_frame */
static void tree_toggle_eased(void *block, int32_t eased)
{
    tree_toggle_t *toggle = block;
    toggle->eased = (uint8_t) eased;
    tree_toggle_frame(toggle);
}

/* Toggle record `at` turns to `on`, as its object's checked state does (lv_obj_set_state(), then toggle_event()): the
 * track eases from where it stands to its new look in NATIVE_EASE_MS, started as LVGL starts a style transition (no
 * early frame), and the knob slides from where it is (toggle_slide()) once the toggle has been drawn; one not drawn
 * yet shows its new state at once. */
/* @cost O(hosts + anims + areas x areas) per turn; as tree_toggle_of, lv_anim_start and tree_invalidate; anims = the animations running */
static void tree_toggle_turn(uint16_t at, bool on)
{
    tree_node_t *record = &s_tree.n[at];
    tree_toggle_t *toggle = tree_toggle_of(at);
    if (!toggle || (bool) (record->state & TST_CHECKED) == on) return;
    toggle->from = tree_toggle_track(toggle, !on);
    toggle->eased = 0;
    record->state = (uint8_t) (on ? record->state | TST_CHECKED : record->state & ~TST_CHECKED);
    lv_anim_t ease;
    lv_anim_init(&ease);
    lv_anim_set_var(&ease, toggle);
    lv_anim_set_exec_cb(&ease, tree_toggle_eased);
    lv_anim_set_values(&ease, 0, 255);
    lv_anim_set_duration(&ease, NATIVE_EASE_MS);
    lv_anim_set_early_apply(&ease, false);
    lv_anim_start(&ease);
    if (toggle->drawn) {
        int32_t end = on ? TOGGLE_TRAVEL : 0;
        int32_t start = toggle->travel != TOGGLE_AT_REST ? toggle->travel : on ? 0 : TOGGLE_TRAVEL;
        lv_anim_t slide;
        lv_anim_init(&slide);
        lv_anim_set_var(&slide, toggle);
        lv_anim_set_exec_cb(&slide, tree_toggle_slid);
        lv_anim_set_values(&slide, start, end);
        lv_anim_set_completed_cb(&slide, tree_toggle_landed);
        lv_anim_set_duration(&slide, TOGGLE_SLIDE_MS * (uint32_t) LV_ABS(start - end) / TOGGLE_TRAVEL);
        lv_anim_start(&slide);
    }
    tree_invalidate(record, 0);
}

/* What the toggle's `value` reads: on for a number that is not 0, as apply_bound_value() and patch_one() read it; a
 * value of another kind is off, counted. */
/* @cost O(names) per read; as bound */
static bool tree_toggle_reading(ctx_t *c, lumiv_t value)
{
    lumiv_t reading = bound(c, value);
    read_as_number(reading);
    return lumiv_int(reading, 0) != 0;
}

/* Record `at`'s toggle, kept beside it: it takes the press whatever its `on` says, as its checkable object does, and
 * starts off, turned on by its `value` as apply_bound_value() adds the object's state. A trial hosts nothing. False:
 * no room to keep it. */
/* @cost O(names + hosts + anims + reasons x len) per build; as tree_toggle_reading, tree_toggle_turn and tree_refused */
static bool tree_toggle_build(ctx_t *c, uint16_t at, lumiv_t node)
{
    lumiv_t value = P(c, node, LUMIK_VALUE);
    s_tree.n[at].flags |= TF_TAP;
    if (state_binding(value)) s_tree.n[at].flags |= TF_DYN;
    record_set_radius(&s_tree.n[at], LV_RADIUS_CIRCLE);
    if (s_tree_trial) return true;
    tree_toggle_t *toggle = lumilang_calloc(1, sizeof *toggle);
    if (!toggle || !tree_host_add(at, TK_TOGGLE, toggle)) {
        free(toggle);
        tree_refused("memory");
        return false;
    }
    *toggle = (tree_toggle_t) { .tree = s_tree_now, .record = at, .travel = TOGGLE_AT_REST, .eased = 255 };
    if (lumiv_ok(value)) tree_toggle_turn(at, tree_toggle_reading(c, value));
    return true;
}

/* A state change at toggle record `at`: its state-bound `value` read again, the toggle turned where it differs, as
 * patch_toggle_value() sets an object's state; its rounding is the kind's, whatever its classes were read to. */
/* @cost O(names + hosts + anims + areas x areas) per patch; as tree_toggle_reading and tree_toggle_turn */
static void tree_toggle_patch(ctx_t *c, uint16_t at, lumiv_t node)
{
    lumiv_t value = P(c, node, LUMIK_VALUE);
    record_set_radius(&s_tree.n[at], LV_RADIUS_CIRCLE);
    if (tree_toggle_of(at) && state_binding(value)) tree_toggle_turn(at, tree_toggle_reading(c, value));   /* none yet: the build's own read comes (tree_toggle_build()) */
}
