/* POC, not for merge. The record path, a control under a finger: a slider record with a `value` follows the finger
 * along its track, read by lumilang_slider.inc's own arithmetic (slider_reach_in(), slider_value_at()), and keeps the
 * scroller above it still while it does. Included by lumilang_tree.inc after the toggle; not which record a press lands
 * on (lumilang_tree_input_zone.inc), a bound slider's finger (lumilang_tree_input_drag.inc) or what a change reports
 * (lumilang_tree_values.inc). */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* The slider under the finger has moved its slop along its track: it follows until the lift (slider_follow()'s `dragging`). */
static bool s_tree_follows;

/* A slider record the finger moves itself: one with a `value`; a bound one is the drag's (tree_drag_read()). */
static bool tree_value_slider(const tree_node_t *record) { return record->kind == TK_SLIDER && !(record->press_kind & TIN_DRAG); }

/* Whether the slider the press is on keeps a scroller above it from moving along x (`across`) or y: along its own
 * track always (slider_chain()), and either way once it follows the finger. */
static bool tree_value_holds(bool across)
{
    const tree_node_t *record = s_tree_input.target >= 0 ? &s_tree.n[s_tree_input.target] : NULL;
    return record && tree_value_slider(record) && (s_tree_follows || across == (record->w >= record->h));
}

/* A finger at `point` on the pressed record `target`, a slider with a `value`, as slider_follow() has it for an
 * object: nothing until it has moved the slop along the track, and nothing once a scroller took the press first; then
 * the value under it, and at the lift (`lifted`) the value under it even with no move. True when the reading moved:
 * the caller reports the change. */
/* @cost O(readings + areas x areas) per sample; as tree_reading_of and tree_reading_moved */
static bool tree_value_follows(int target, lv_point_t point, bool lifted)
{
    static const int32_t no_padding[4] = { 0, 0, 0, 0 };
    tree_node_t *record = target >= 0 ? &s_tree.n[target] : NULL;
    bool followed = s_tree_follows;
    s_tree_follows = false;
    if (!record || !tree_value_slider(record) || (record->state & TST_DISABLED) || (s_tree.dragging && !followed)) return false;
    tree_reading_t *reading = tree_reading_of((uint16_t) target);
    int32_t along = record->w >= record->h ? point.x - s_tree.down.x : point.y - s_tree.down.y;
    if (!reading || (!lifted && !followed && LV_ABS(along) < tree_slop())) return false;
    s_tree_follows = !lifted;
    lv_area_t box;
    tree_area(record, &box);
    int32_t length, reach = slider_reach_in(&box, no_padding, point, reading->reversed, &length);
    int32_t value = slider_value_at(reach, length, reading->min, reading->max);
    if (value == reading->value) return false;
    reading->value = value;
    tree_reading_moved(record);
    return true;
}
