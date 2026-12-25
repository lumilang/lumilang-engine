/* POC, not for merge. The record path, a drag on a record: lumilang_drag.inc's one gesture runs with the tree as its
 * owner, and this part answers what it reads off its owner - the box, the finger, the `dragging` state, a tap over
 * it - and sends it the press. Declared in lumilang_tree_input_seam.inc. Included by lumilang_tree_input.inc. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* The drag part's gesture is on a record: every read of its owner is this part's to answer. */
static bool tree_drag_hosts(const void *owner)
{
    const tree_t *tree = s_tree_pointer;
    return tree && tree_live(tree) && owner == tree && s_tree_input.host >= 0;
}

/* The press landed on a tap inside or over the drag record, not on it (drag_on_tap()). */
static bool tree_drag_on_tap(void) { return s_tree_input.target != s_tree_input.host; }

/* The one part a bound host record drags on: the angle over an arc's ring, else a slider's own axis, along its width
 * where it is at least as wide as tall, as lv_slider reads its box (slider_across()). */
/* @cost O(trees) per call; as tree_leave */
static unsigned char tree_drag_bind_kind(void)
{
    tree_t *was = tree_enter(s_tree_pointer);
    const tree_node_t *host = &s_tree.n[s_tree_input.host];
    unsigned char kind = host->kind == TK_ARC ? DRAG_ANGLE : host->w >= host->h ? DRAG_X : DRAG_Y;
    tree_leave(was);
    return kind;
}

/* A bound arc record's ring on its drag part: its track's angles, as arc_track_in() reads them. */
/* @cost O(trees + hosts + readings) per call; as tree_leave, tree_host_of and tree_reading_of */
static void tree_drag_ring(drag_axis_t *axis)
{
    tree_t *was = tree_enter(s_tree_pointer);
    const tree_arc_t *block = tree_host_of((uint16_t) s_tree_input.host);
    const tree_reading_t *reading = tree_reading_of((uint16_t) s_tree_input.host);
    if (block && reading) {
        arc_shape_t ring = tree_arc_shape(block, reading);
        arc_track_in(&ring, axis);
    }
    tree_leave(was);
}

/* `dragging` on the drag record and everything in it (drag_state_tree()); a tap the press was handed over from stops looking pressed. */
/* @cost O(nodes x depth + looks x entries x tracks x entries x sets) per claim or lift; the records after the host as the tree is drawn, asked for their ancestor, then tlook_states; bounded: entries <= TREE_LOOK_ENTRIES, sets <= TREE_LOOK_SETS */
static void tree_drag_state(bool on)
{
    tree_t *was = tree_enter(s_tree_pointer);   /* the drag part asks from its own gesture, outside every tree */
    uint16_t host = (uint16_t) s_tree_input.host;
    for (uint16_t record = host; record != TREE_NONE && (record == host || tree_is_above(host, record)); record = tree_after(record)) {
        tree_node_t *r = &s_tree.n[record];
        r->state = (uint8_t) (on ? r->state | TST_DRAGGING : r->state & ~TST_DRAGGING);
    }
    if (on && tree_drag_on_tap()) tree_pressed(-1);
    else tlook_states(lv_tick_get());
    tree_leave(was);
}

/* What the drag maps over: the record's content box, inside its padding and its border as lv_obj_get_content_coords()
 * gives an object's, the whole box on an axis they empty (drag_area()). */

static drag_box_t tree_drag_area_in(void)
{
    const tree_node_t *r = &s_tree.n[s_tree_input.host];
    drag_box_t box = { r->x, r->y, r->x + r->w - 1, r->y + r->h - 1 };
    return drag_area((drag_box_t) { box.x1 + tree_inset(r, 3), box.y1 + tree_inset(r, 0), box.x2 - tree_inset(r, 1), box.y2 - tree_inset(r, 2) }, box);
}

/* The drag part asks from its own gesture, outside every tree: the pointer's tree is entered for the answer. */
/* @cost O(trees) per call; as tree_leave */
static drag_box_t tree_drag_area(void)
{
    tree_t *was = tree_enter(s_tree_pointer);
    drag_box_t box = tree_drag_area_in();
    tree_leave(was);
    return box;
}

/* The finger as the pointer reads it, moved by a grab pad's win. */
static void tree_drag_shift(const void *owner, lv_point_t *point)
{
    if (!tree_drag_hosts(owner)) return;
    point->x += s_tree_input.shift.x;
    point->y += s_tree_input.shift.y;
}

#define DRAG_PARTS_BUILT (LUMILANG_DRAG_POLAR ? ~0u : DRAG_PART(DRAG_X) | DRAG_PART(DRAG_Y))   /* the part kinds this image reads */
/* @cost O(trees) per call; as tree_drag_area */
static drag_pt_t tree_drag_point_at_in(lv_point_t point)
{
    const tree_node_t *r = &s_tree.n[s_tree_input.host];
    int32_t side = LV_MAX(LV_MIN(r->w, r->h), 1);
    return drag_coordinates(tree_drag_area(), point.x, point.y, s_drag.parts & DRAG_PARTS_BUILT, side,
                            s_drag.parts & DRAG_PARTS_BUILT & DRAG_PART(DRAG_ANGLE) ? tree_grab_pad(r, mm_milli_px(ZONE_FLOOR_MILLI_MM)) : 0);
}

/* @cost O(trees) per call; as tree_drag_point_at_in */
static drag_pt_t tree_drag_point_at(lv_point_t point)
{
    tree_t *was = tree_enter(s_tree_pointer);
    drag_pt_t at = tree_drag_point_at_in(point);
    tree_leave(was);
    return at;
}

/* One press event to the drag on the host record, as its node's callback would hear it bubbled. */
/* @cost O(parts x moves + parts x locals + parts x depth x sheets + fp x names + groups x shapes x ptx x instr) per event; as drag_on */
static void tree_drag_send(lv_event_code_t code)
{
    if (!LUMILANG_DRAG) return;   /* the part is left out */
    const tree_node_t *r = &s_tree.n[s_tree_input.host];
    drag_on(s_tree_now, code, (void *) (uintptr_t) (r->node | (uint32_t) r->scope << 16));
}

/* The drag record a press on `target` reaches: itself or the nearest drag it is in, else `under`, the drag a tap is handed over to; -1 none. */
/* @cost O(depth) per press; depth <= LUMILANG_MAX_DEPTH */
static int tree_drag_of(int target, int under)
{
    for (const tree_node_t *r = target >= 0 ? &s_tree.n[target] : NULL; r; r = tree_parent(r))
        if (record_get_press_kind(r) & TIN_DRAG) return (int) (r - s_tree.n);
    return under;
}

/* A new press: a release sweep still running on the old host lands first (drag_settle()), then the drag hears PRESSED. */
/* @cost O(depth + parts x locals + parts x depth x sheets + fp x names + groups x shapes x ptx x instr) per press; as tree_drag_of, drag_settle and drag_on */
static void tree_drag_press(int target, int under)
{
    int host = tree_drag_of(target, under);
    if (host >= 0 && host == target && (s_tree.n[host].state & TST_DISABLED)) host = -1;   /* a disabled record takes no press (SPEC section 5): a bound slider or arc that is disabled is not dragged */
    s_tree_input.hears = host >= 0;
    if (host < 0) return;
    if (drag_owner() == s_tree_now) drag_settle();
    s_tree_input.host = (int16_t) host;
    tree_drag_send(LV_EVENT_PRESSED);
}

/* The press ends for the drag: the lift, or PRESS_LOST when a scroll or a hold took it. */
/* @cost O(parts x moves + parts x locals + parts x depth x sheets + fp x names + groups x shapes x ptx x instr) per event; as drag_on */
static void tree_drag_end(lv_event_code_t code)
{
    if (!LUMILANG_DRAG) return;   /* the part is left out */
    if (!s_tree_input.hears) return;
    s_tree_input.hears = false;
    tree_drag_send(code);
}

/* Whether the drag, or a slider the finger moves, keeps a scroller above it from moving along x (`across`) or y: a part on that axis or a polar part
 * (the chain flags apply_drag() takes off), and any axis once the press is the drag's (drag_pin()). */
/* @cost O(depth) per move; as tree_is_above */
static bool tree_drag_blocks(int scroller, bool across)
{
    if (tree_value_holds(across)) return true;   /* controls: a slider with a `value` has the finger (lumilang_tree_input_value.inc) */
    if (!s_tree_input.hears || drag_owner() != s_tree_now) return false;
    if (s_drag.claimed && !s_drag.yielded) return true;
    if (scroller != s_tree_input.host && !tree_is_above(scroller, s_tree_input.host)) return false;
    if (s_tree.n[s_tree_input.host].kind == TK_SLIDER) return false;   /* a bound slider keeps its chain flags (apply_drag()) */
    unsigned polar = DRAG_PART(DRAG_ANGLE) | DRAG_PART(DRAG_RADIUS);
    return s_drag.parts & (polar | DRAG_PART(across ? DRAG_X : DRAG_Y));
}

/* A document freed with a drag on one of its records: the gesture goes with it, unreported. */
/* @cost O(parts x locals) per free; as drag_cancel; bounded: the delete event only cancels, no move, patch or report runs */
static void tree_drag_free(void)
{
    if (s_tree_input.host >= 0 && drag_owner() == s_tree_now) tree_drag_send(LV_EVENT_DELETE);
}
