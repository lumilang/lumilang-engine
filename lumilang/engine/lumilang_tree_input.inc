/* POC, not for merge. The record path, input: from the one object's press events, the press's target
 * (lumilang_tree_input_zone.inc), a drag on a record or a bound slider (lumilang_tree_input_drag.inc), scroll
 * (lumilang_tree_input_scroll.inc), tap and hold.
 * Included by lumilang_tree.inc after them. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* -------------------------------------------------------------------------------------------------------- input -- */

/* What a record's press does beyond a tap or a hold, read at the build: a drag, a hit shape, 3D items, a grab pad, a snap. */
/* @cost O(depth + pieces x pts^2) per node; as tree_drag_read and tree_grab_read */
static void tree_input_read(ctx_t *c, tree_node_t *r, lumiv_t node)
{
    tree_scroll_read(c, r, node);
    tree_drag_read(c, r, node);
    tree_grab_read(c, r, node);
}

/* @cost O(grabs + parts x locals + sweeps x areas x areas) per free; grabs <= TREE_GRABS_MAX, as tree_drag_free; sweeps <= TREE_MAX, the scrollers still coming to rest, as tree_sweep_gone */
static void tree_input_free(void)
{
    for (uint16_t at = 0; at < s_tree.count; at++)   /* this tree's scrollers' sweeps and fades; another tree's run on */
        if (s_tree.n[at].flags & (TF_SCROLL_X | TF_SCROLL_Y)) {
            lv_anim_delete(&s_tree.n[at], tree_sweep_step);
            lv_anim_delete(&s_tree.n[at], tree_bar_step);
        }
    for (uint16_t grab = 0; grab < s_tree.n_grab; grab++) free(s_tree.grab[grab]);
    free(s_tree.grab);
    s_tree.grab = NULL;
    s_tree.n_grab = s_tree.cap_grab = 0;
    if (s_tree_pointer != s_tree_now) return;   /* the press is another tree's */
    tree_drag_free();
    s_tree_input.top = s_tree_input.target = s_tree_input.host = -1;
    s_tree_input.hears = false;
    s_tree_pointer = NULL;
}

/* controls: the press's long press as LVGL's indev times it, for a held button's run (`on.repeat`, UI-108). */
static struct {
    uint32_t at;          /* the long press, then the last repeat */
    bool sent, runs;      /* the long press came; the pressed record states a run */
} s_tree_run;

/* A held button's run: a repeat LV_INDEV_DEF_LONG_PRESS_REP_TIME
 * after the long press and after each one since, a step where repeat_due() lets it through. */
/* @cost O(keys + locals + fp x names + groups x shapes x ptx x instr) per move; as tree_fire */
static void tree_repeat(ctx_t *c, tree_node_t *pressed)
{
    uint32_t now = lv_tick_get();
    if (!s_tree_run.sent) {
        if (now - s_tree.down_ms < TREE_HOLD_MS) return;
        scope_read_in(c, pressed->scope);
        s_tree_run.sent = true;
        s_tree_run.at = now;
        s_tree_run.runs = pressed->kind == TK_BUTTON && lumiv_ok(lumiv_get(P(c, lumiv_at_scope(c->doc, pressed->node, pressed->scope), LUMIK_ON), LUMIK_REPEAT));
        return;
    }
    if (now - s_tree_run.at < LV_INDEV_DEF_LONG_PRESS_REP_TIME) return;
    s_tree_run.at = now;
    if (s_tree_run.runs && !(pressed->state & TST_DISABLED) && repeat_due(now)) tree_fire(c, pressed, LUMIK_REPEAT);
}

/* The topmost scroller whose box holds `p`; -1 none. */
/* @cost O(nodes x depth) per press; as tree_press_box over the records near p */
static int tree_scroller_at(lv_point_t p)
{
    int found = -1;
    for (uint16_t record = tree_modal(); record != TREE_NONE;) {   /* as drawn: the last is the topmost; layers: none under the topmost layer */
        const tree_node_t *r = &s_tree.n[record];
        bool near = tree_press_near(r, p, 0);   /* a scroller is no slider: no knob reach */
        lv_area_t area, seen;
        if (near && (r->flags & (TF_SCROLL_X | TF_SCROLL_Y)) && tree_press_box(r, &area, &seen) && lv_area_is_point_on(&seen, &p, 0)) found = record;
        record = tree_step(record, near);
    }
    return found;
}

/* The press's target by lumilang_zone.inc's rules, moved into its box by a grab pad's win; the drag it is in or over hears it. */
/* @cost O(nodes x depth + cands x cands x depth + looks x entries x tracks x entries x sets + parts x locals + areas x areas) per press; as tree_hit, tree_pressed, tree_press_into_view and tree_drag_press; bounded: entries <= TREE_LOOK_ENTRIES, sets <= TREE_LOOK_SETS */
static void tree_on_press(lv_point_t point)
{
    int under;
    int hit = tree_hit(point, &s_tree_input.shift, &under);
    point.x += s_tree_input.shift.x;
    point.y += s_tree_input.shift.y;
    s_tree.scroller = (int16_t) tree_scroller_at(point);
    s_tree.down = point;
    s_tree.down_ms = lv_tick_get();
    s_tree.dragging = s_tree.held = false;
    s_tree_run.sent = false;   /* controls: and a run's count from the press, as repeat_gate() hears it */
    s_repeat.at = s_tree.down_ms;
    s_repeat.steps = 0;
    s_tree_scroll.sum = (lv_point_t) { 0, 0 };
    s_tree_input.target = (int16_t) hit;
    tree_pressed((int16_t) hit);
    tree_press_into_view(hit);
    tree_drag_press(hit, under);
}

/* The drag hears the move first, as LVGL sends PRESSING before it looks for a scroll, and loses the press on the read
 * after a scroller took it (drag_scroll_lost()); a bound slider's finger is that drag's; the press may become a scroll; a
 * hold fires once at TREE_HOLD_MS unless a drag claimed the press, and ends the press as press_answer() does. */
/* @cost O(nodes + depth + children + locals + fp x names + groups x shapes x ptx x instr + looks x entries x tracks x entries x sets) per move; as tree_drag_send, tree_scroll_on_move and tree_pressed; bounded: entries <= TREE_LOOK_ENTRIES, sets <= TREE_LOOK_SETS */
static void tree_on_move(ctx_t *c, int target, lv_point_t p)
{
    if (s_tree.dragging) tree_drag_end(LV_EVENT_PRESS_LOST);
    else if (s_tree_input.hears) tree_drag_send(LV_EVENT_PRESSING);
    tree_node_t *pressed = target >= 0 ? &s_tree.n[target] : NULL;
    if (tree_value_follows(target, p, false)) tree_fire(c, pressed, LUMIK_CHANGE);   /* controls: before a scroll is looked for, as the slider's object hears PRESSING */
    tree_scroll_on_move();
    if (pressed && (pressed->flags & TF_HOLD) && !(pressed->state & TST_DISABLED) && !s_tree.held && !s_tree.dragging && !s_press_claimed && lv_tick_get() - s_tree.down_ms >= TREE_HOLD_MS) {
        s_tree.held = true;
        tree_fire(c, pressed, LUMIK_HOLD);
        lv_indev_wait_release(lv_indev_active());   /* as press_answer(): no move reaches the drag, and the lift is its PRESS_LOST */
    }
    if (pressed && !s_tree.dragging) tree_repeat(c, pressed);
}

/* The lift: the drag hears it first, a bound slider's too, which lands on its step there; a scroll comes to rest; if it was
 * no scroll, a tap target fires its `set` (LVGL's CLICKED: anywhere the press began on it), silent under a drag that claimed the press. */
/* @cost O(keys + locals + fp x names + groups x shapes x ptx x instr + parts x moves + children + nodes + areas x areas) per lift; as tree_drag_end, tree_fire and tree_scroll_lift */
static void tree_on_release(ctx_t *c, int target)
{
    tree_drag_end(s_tree.dragging ? LV_EVENT_PRESS_LOST : LV_EVENT_RELEASED);
    if (s_tree.dragging && s_tree.scroller >= 0) tree_scroll_lift();   /* island: an ancestor object scrolled, no record did */
    tree_node_t *pressed = target >= 0 ? &s_tree.n[target] : NULL;
    if (!pressed || s_tree.dragging) return;
    if (!(pressed->flags & TF_TAP) || (pressed->state & TST_DISABLED) || s_tree.held || s_press_claimed || s_repeat.steps) return;   /* controls: a release after a run is no tap */
    if (tree_scrim(pressed)) tree_scrim_tap(c, pressed);   /* layers: its layer's way out, if that is a tap outside */
    else if (!tree_sheet(pressed)) tree_fire(c, pressed, LUMIK_TAP);   /* layers: a sheet takes the press and says nothing */
}

/* @cost O(nodes x depth + cands x cands x depth + looks x entries x tracks x entries x sets + locals + fp x names + groups x shapes x ptx x instr) per event; as tree_on_press, tree_on_move and tree_on_release; bounded: entries <= TREE_LOOK_ENTRIES, sets <= TREE_LOOK_SETS */
static void tree_touch(lv_event_code_t code, lv_point_t p)
{
    if (tree_keyboard_press(code, p)) return;   /* controls: the keyboard up over the tree takes every press */
    ctx_t c = tree_ctx();
    if (code == LV_EVENT_PRESSED) {
        s_tree_pointer = s_tree_now;
        tree_on_press(p);
        return;
    }
    p.x += s_tree_input.shift.x;
    p.y += s_tree_input.shift.y;
    if (code == LV_EVENT_PRESSING) {
        tree_on_move(&c, s_tree_input.target, p);
        return;
    }
    tree_pressed(-1);   /* the pressed state goes before the lift is heard, as LVGL's object takes it off ahead of the drag's and the tap's listeners */
    if (tree_value_follows(s_tree_input.target, p, true)) tree_fire(&c, &s_tree.n[s_tree_input.target], LUMIK_CHANGE);   /* controls: a slider lands under the finger */
    if (code == LV_EVENT_RELEASED) tree_on_release(&c, s_tree_input.target);
    else tree_drag_end(LV_EVENT_PRESS_LOST);
    s_tree.scroller = -1;
    s_tree_input.target = -1;
}

/* Whether the entered tree takes a press at `point`: a scroller there, or a record that answers it. */
/* @cost O(nodes x depth + cands x cands x depth) per press; as tree_scroller_at and tree_hit */
static bool tree_takes_point(lv_point_t point)
{
    lv_point_t shift;
    int under;
    return tree_scroller_at(point) >= 0 || tree_hit(point, &shift, &under) >= 0;
}

/* A container its caller left unclickable takes a press only where the records would: a blank part lets it through. */
/* @cost O(nodes x depth + cands x cands x depth) per press; as tree_takes_point */
static void tree_hit_test(lv_event_t *event)
{
    lv_hit_test_info_t *info = lv_event_get_param(event);
    info->res = lumilang_keyboard_open() || tree_takes_point(*info->point);
}

/* The one object's press event: its phase and the pointer's point, one touch sample (focus: a display with no object
 * world calls tree_touch itself, once per sample, as the indev sends PRESSING for the hold timer). */
/* @cost O(nodes x depth + cands x cands x depth + looks x entries x tracks x entries x sets + locals + fp x names + groups x shapes x ptx x instr) per event; as tree_touch */
static void tree_press_cb(lv_event_t *e)
{
    lv_point_t p;
    lv_indev_get_point(lv_indev_active(), &p);
    tree_touch(lv_event_get_code(e), p);
}
