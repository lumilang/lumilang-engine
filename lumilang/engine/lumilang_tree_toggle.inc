/* POC, not for merge. The record path, a `toggle`: a record drawn as lumilang_toggle.inc draws its object (the track, its
 * fill once checked, the knob placed by toggle_knob_in()), turned by a tap, a key's act or a state change as the object
 * is, the knob's slide and the track's ease the look engine's (a kind entry on the checked state, lumilang_look.inc). Included by lumilang_tree.inc
 * after the looks and the shapes; not what a press is (lumilang_tree_input.inc) or what a turn reports
 * (lumilang_tree_values.inc). */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* A row of a toggle's block as it is drawn: the track's drawn value while the look holds it, else `rest`, the state's own. */
/* @cost O(tracks) per call; tracks <= LP__N */
static look_value_t tree_toggle_row(const tlook_t *look, uint8_t row, look_value_t rest)
{
    const look_track_t *track = tlook_own_tracks(look);
    for (uint8_t at = 0; at < look->n_own_tracks; at++)
        if (track[at].lp == row) return (track[at].flags & LT_DRAWN) ? track[at].drawn : rest;
    return rest;
}

/* A toggle record over its ground (a box's, round on the third surface unless a class paints it): the track's fill,
 * the knob (`muted`, on the accent's ink once checked) where toggle_knob_in() puts it. A toggle at rest has no block:
 * its state says the track and the knob; moving, its block says them. */
/* @cost O(depth x tracks) per draw; as tlook_fade and tree_toggle_row */
/* Out of line: inlined, its locals would widen every level of tree_draw()'s recursion. */
/* @lv-obj-del WG1 toggle_draw,toggle_event: lv_obj_draw lv_obj_set_state -> tree_draw_toggle */
/* @req UI-166 */
static __attribute__((noinline)) void tree_draw_toggle(lv_layer_t *layer, uint16_t at, const lv_area_t *box, tree_recolor_t recolor)
{
    const tree_node_t *record = &s_tree.n[at];
    bool checked = record->state & TST_CHECKED;
    look_value_t color = { .color = token_by_id(checked ? LUMIVV_ACCENT : LUMIVV_SURFACE_3) }, opacity = { .num = checked ? LV_OPA_COVER : LV_OPA_TRANSP }, travel = { .num = checked ? TOGGLE_TRAVEL : 0 };
    if (record_get_look(record)) {
        const tlook_t *look = s_tree.look[record_get_look(record) - 1];
        color = tree_toggle_row(look, LP_SHADE, color);
        opacity = tree_toggle_row(look, LP_SHADE_OPA, opacity);
        travel = tree_toggle_row(look, LP_SLIDE, travel);
    }
    lv_draw_fill_dsc_t paint;   /* plain fills: no rectangle's border, outline or shadow to describe */
    lv_draw_fill_dsc_init(&paint);
    paint.base.layer = layer;
    paint.radius = LV_RADIUS_CIRCLE;
    paint.color = tree_recolored(color.color, recolor);
    paint.opa = tlook_fade(record, (lv_opa_t) tree_clamp(0, opacity.num, 255));
    lv_draw_fill(layer, &paint, box);
    lv_area_t knob = toggle_knob_in(*box, travel.num);
    paint.color = tree_recolored(token_by_id(checked ? LUMIVV_ON_ACCENT : LUMIVV_MUTED), recolor);
    paint.opa = tlook_fade(record, LV_OPA_COVER);
    lv_draw_fill(layer, &paint, &knob);
}

/* Toggle record `at` turns to `on`: its block is made at the state it has (snapped there), then the state flips and the
 * look engine moves the track and the knob; a block that cannot be had leaves the turn showing at once. */
/* @cost O(looks x entries x tracks x node_sets) per turn; as tlook_make and tree_state_set */
/* @req UI-166 */
static void tree_toggle_turn(uint16_t at, bool on)
{
    tree_node_t *record = &s_tree.n[at];
    if ((bool) (record->state & TST_CHECKED) == on) return;
    tlook_make(record, true);
    if (record_get_look(record)) {   /* snapped to the state it turns from, kept: tlook_states() would free it as idle */
        tlook_t *look = s_tree.look[record_get_look(record) - 1];
        tlook_block_states(look, 0, false, lv_tick_get());
        look->fresh = false;
    }
    tree_state_set(at, TST_CHECKED, on);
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

/* Record `at`'s toggle: it takes the press whatever its `on` says, as its checkable object does. Its state starts off,
 * turned on by its `value` at once as apply_bound_value() adds the object's state (tree_toggle_patch()). */
/* @cost O(len) per build; as state_binding */
static bool tree_toggle_build(ctx_t *c, uint16_t at, lumiv_t node)
{
    s_tree.n[at].flags |= TF_TAP;
    if (state_binding(P(c, node, LUMIK_VALUE))) s_tree.n[at].flags |= TF_DYN;
    return true;
}

/* The toggle's `value` read, from its build (the state is set at once) or from a patch (the toggle turned where it
 * differs, as patch_toggle_value() sets an object's state). */
/* @cost O(names + looks x entries x tracks x node_sets) per read; as tree_toggle_reading and tree_toggle_turn */
static void tree_toggle_patch(ctx_t *c, uint16_t at, lumiv_t node, bool patched)
{
    lumiv_t value = P(c, node, LUMIK_VALUE);
    if (!lumiv_ok(value)) return;
    bool on = tree_toggle_reading(c, value);
    if (patched && state_binding(value)) tree_toggle_turn(at, on);
    else if (!patched && on) s_tree.n[at].state |= TST_CHECKED;
}
