/* What lumilang_drag.inc asks of a record screen: a drag on a record runs its one state machine with the screen as its
 * object, and these answer what that asks of the object - the box, the finger, the `dragging` state, a tap over it.
 * lumilang.c fills the table from lumilang_tree_input_drag.inc. Included by lumilang_drag.inc under LUMILANG_RECORDS. @req CI-31 */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

typedef struct {
    bool (*hosts)(const lv_obj_t *object);                         /* tree_drag_hosts() */
    bool (*on_tap)(void);                                          /* tree_drag_on_tap() */
    unsigned char (*bind_kind)(void);                              /* tree_drag_bind_kind() */
    void (*ring)(drag_axis_t *axis);                               /* tree_drag_ring() */
    void (*state)(bool on);                                        /* tree_drag_state() */
    drag_box_t (*area)(void);                                      /* tree_drag_area() */
    void (*shift)(const lv_obj_t *object, lv_point_t *point);      /* tree_drag_shift() */
    drag_pt_t (*point_at)(lv_point_t point);                       /* tree_drag_point_at() */
} drag_hooks_t;
static const drag_hooks_t s_drag_hooks;
