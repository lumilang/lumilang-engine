/* POC, not for merge. The record path's drag host as the drag part reads it: a drag on a record runs lumilang_drag.inc's
 * one state machine with the screen as its object, and these answer what that asks of the object - the box, the
 * finger, the `dragging` state, a tap over it. Declared here, ahead of the drag part; defined in
 * lumilang_tree_input_drag.inc; nothing when the records are compiled out. Included by lumilang_drag.inc. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

#if !defined(LUMILANG_TREE) || LUMILANG_TREE
static bool tree_drag_hosts(const lv_obj_t *object);
static bool tree_drag_on_tap(void);
static bool tree_drag_across(void);
static void tree_drag_state(bool on);
static drag_box_t tree_drag_area(void);
static void tree_drag_shift(const lv_obj_t *object, lv_point_t *point);
static drag_pt_t tree_drag_point_at(lv_point_t point);
#else
static inline bool tree_drag_hosts(const lv_obj_t *object) { (void) object; return false; }
static inline bool tree_drag_on_tap(void) { return false; }
static inline bool tree_drag_across(void) { return true; }
static inline void tree_drag_state(bool on) { (void) on; }
static inline drag_box_t tree_drag_area(void) { return (drag_box_t) { 0, 0, 0, 0 }; }
static inline void tree_drag_shift(const lv_obj_t *object, lv_point_t *point) { (void) object; (void) point; }
static inline drag_pt_t tree_drag_point_at(lv_point_t point) { return drag_coordinates(tree_drag_area(), point.x, point.y, 0, 1, 0); }
#endif
