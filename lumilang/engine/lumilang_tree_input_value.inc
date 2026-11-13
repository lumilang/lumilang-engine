/* POC, not for merge. The record path, a control under a finger: a slider record with a `value` follows the finger
 * along its track and an arc record with a change turns under it, each read by its object's own arithmetic
 * (lumilang_slider.inc's slider_reach_in() and slider_value_at(), lumilang_arc.inc's arc_turn_in()), and keeps the scroller
 * above it still while it does. Included by lumilang_tree.inc after the toggle; not which record a press lands on
 * (lumilang_tree_input_zone.inc), a bound control's finger (lumilang_tree_input_drag.inc) or what a change reports
 * (lumilang_tree_values.inc). */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* The control under the finger: a slider past its slop along its track, or an arc past its dead centre, follows it until
 * the lift (slider_follow()'s `dragging`); an arc's value running past an end and its last angle, as s_arc_turn keeps them. */
static struct { bool follows; float run, angle; } s_tree_held;

/* A slider record the finger moves itself: one with a `value`; a bound one is the drag's (tree_drag_read()). */
static bool tree_value_slider(const tree_node_t *record) { return record->kind == TK_SLIDER && !(record_get_press_kind(record) & TIN_DRAG); }

/* An arc record a finger turns: one with a change to report (tree_arc_build()). */
static bool tree_value_arc(const tree_node_t *record) { return record->kind == TK_ARC && (record->flags & TF_TAP); }

/* Whether the control the press is on keeps a scroller above it from moving along x (`across`) or y: an arc always
 * (arc_init() chains no scroll), a slider along its own track (slider_chain()) and either way once it follows the finger. */
static bool tree_value_holds(bool across)
{
    const tree_node_t *record = s_tree_input.target >= 0 ? &s_tree.n[s_tree_input.target] : NULL;
    if (!record || tree_value_arc(record)) return record != NULL;
    return tree_value_slider(record) && (s_tree_held.follows || across == (record->w >= record->h));
}

/* A finger at `point` on arc record `at`, as arc_turn() has it for an object: it lands on its angle once past the dead
 * centre (`landed` before), then turns by each move. True when the reading moved. */
/* @cost O(hosts + readings + areas x areas) per sample; as tree_host_of, tree_reading_of and tree_invalidate */
static bool tree_arc_follows(uint16_t at, lv_point_t point, bool landed)
{
    tree_node_t *record = &s_tree.n[at];
    tree_arc_t *block = tree_host_of(at);
    tree_reading_t *reading = tree_reading_of(at);
    s_tree_held.follows = landed;
    if (!block || !reading) return false;
    arc_shape_t arc = tree_arc_shape(block, reading);
    lv_area_t box;
    lv_point_t centre;
    tree_area(record, &box);
    int32_t value, radius = arc_centre_in(&box, record_get_padding(record, 3), record_get_padding(record, 1), record_get_padding(record, 0), record_get_padding(record, 2), &centre);
    if (!arc_turn_in(&arc, radius, point.x - centre.x, point.y - centre.y, landed, &s_tree_held.run, &s_tree_held.angle, &value)) return false;
    s_tree_held.follows = true;
    value = tree_clamp(reading->min, value, reading->max);
    if (value == reading->value && !block->unset) return false;
    reading->value = value;
    block->unset = false;
    tree_invalidate(record, tree_shape_reach(at));
    return true;
}

/* A finger at `point` on the pressed record `target`. A slider with a `value`, as slider_follow() has it for an object:
 * nothing until it has moved the slop along the track, and nothing once a scroller took the press first; then the value
 * under it, and at the lift (`lifted`) the value under it even with no move. An arc: tree_arc_follows(), nothing at the
 * lift. True when the reading moved: the caller reports the change. */
/* @cost O(hosts + readings + areas x areas) per sample; as tree_arc_follows, tree_reading_of and tree_reading_moved */
static bool tree_value_follows(int target, lv_point_t point, bool lifted)
{
    static const int32_t no_padding[4] = { 0, 0, 0, 0 };
    tree_node_t *record = target >= 0 ? &s_tree.n[target] : NULL;
    bool followed = s_tree_held.follows;
    s_tree_held.follows = false;
    if (!record || (record->state & TST_DISABLED)) return false;
    lv_point_t finger = { point.x - s_tree_input.shift.x, point.y - s_tree_input.shift.y };   /* where it is: a grab pad's win moved the press, not the finger */
    if (tree_value_arc(record)) return !lifted && tree_arc_follows((uint16_t) target, finger, followed);
    if (!tree_value_slider(record) || (s_tree.dragging && !followed)) return false;
    tree_reading_t *reading = tree_reading_of((uint16_t) target);
    int32_t along = record->w >= record->h ? point.x - s_tree.down.x : point.y - s_tree.down.y;
    if (!reading || (!lifted && !followed && LV_ABS(along) < tree_slop())) return false;
    s_tree_held.follows = !lifted;
    lv_area_t box;
    tree_area(record, &box);
    int32_t length, reach = slider_reach_in(&box, no_padding, finger, reading->reversed, &length);
    int32_t value = slider_value_at(reach, length, reading->min, reading->max);
    if (value == reading->value) return false;
    reading->value = value;
    tree_reading_moved(record);
    return true;
}
