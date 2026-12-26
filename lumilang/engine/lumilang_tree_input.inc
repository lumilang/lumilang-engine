/* POC, not for merge. The record path, input: from the one object's press events, the press's target
 * (lumilang_tree_input_zone.inc), a drag on a record or a bound slider (lumilang_tree_input_drag.inc), scroll
 * (lumilang_tree_input_scroll.inc), tap and hold.
 * Included by lumilang_tree.inc after them. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* -------------------------------------------------------------------------------------------------------- input -- */

/* What a record's press does beyond a tap or a hold, read at the build: a drag, a hit shape, 3D items, a grab pad, a snap,
 * a gesture strip claimed back. */
/* @cost O(depth + pieces x pts^2) per node; as tree_drag_read and tree_grab_read */
static void tree_input_read(ctx_t *c, tree_node_t *r, lumiv_t node)
{
    tree_scroll_read(c, r, node);
    tree_drag_read(c, r, node);
    if (s_tree.marks & TREE_STRIP_CLAIM) tree_claim_read(c, r, node);
    tree_grab_read(c, r, node);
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

/* The press's target by lumilang_zone_math.h's rules, moved into its box by a grab pad's win; the drag it is in or over hears it. */
/* @cost O(nodes x depth + cands x cands x depth + looks x entries x tracks x entries x sets + parts x locals + areas x areas) per press; as tree_hit, tree_pressed, tree_press_into_view and tree_drag_press; bounded: entries <= TREE_LOOK_ENTRIES, sets <= TREE_LOOK_SETS */
static void tree_on_press(lv_point_t point)
{
    int under;
    int hit = tree_hit(point, &s_tree_input.shift, &under);
    point.x += s_tree_input.shift.x;
    point.y += s_tree_input.shift.y;
    s_tree.scroller = s_tree_input.scroller;   /* tree_hit()'s walk, at the finger */
    s_tree.down.x = (int16_t) point.x;
    s_tree.down.y = (int16_t) point.y;
    s_tree.down_ms = lv_tick_get();
    s_tree.dragging = s_tree.held = s_tree_input.stroked = false;
    s_tree_run.sent = false;   /* controls: and a run's count from the press, as repeat_gate() hears it */
    s_repeat.at = s_tree.down_ms;
    s_repeat.steps = 0;
    s_tree_scroll.sum = (lv_point_t) { 0, 0 };
    s_tree_input.target = (int16_t) hit;
    int scroller = s_tree_input.scroller;   /* a scrolling button over the target is the object LVGL presses */
    tree_pressed((int16_t) (scroller > hit && s_tree.n[scroller].kind == TK_BUTTON ? scroller : hit));
    tree_press_into_view(hit);
    tree_drag_press(hit, under);
}

/* The press's target, read again after a `set`: it may have moved the records, or taken the target (tree_press_cut()). */
static tree_node_t *tree_pressed_record(int target)
{
    return target >= 0 && target == s_tree_input.target ? &s_tree.n[target] : NULL;
}

/* The drag hears the move first, as LVGL sends PRESSING before it looks for a scroll, and loses the press on the read
 * after a scroller took it (tree_drag_end()); a bound slider's finger is that drag's; the press may become a scroll; a
 * hold fires once at TREE_HOLD_MS unless a drag claimed the press, and ends the press as press_answer() does. */
/* @cost O(nodes + depth + children + locals + fp x names + groups x shapes x ptx x instr + looks x entries x tracks x entries x sets) per move; as tree_drag_send, tree_scroll_on_move and tree_pressed; bounded: entries <= TREE_LOOK_ENTRIES, sets <= TREE_LOOK_SETS */
static void tree_on_move(ctx_t *c, int target, lv_point_t p)
{
    if (s_tree.dragging) tree_drag_end(LV_EVENT_PRESS_LOST);
    else if (s_tree_input.hears) tree_drag_send(LV_EVENT_PRESSING);
    tree_node_t *pressed = tree_pressed_record(target);
    if (tree_value_follows(pressed ? target : -1, p, false)) tree_fire(c, pressed, LUMIK_CHANGE);   /* controls: before a scroll is looked for, as the slider's object hears PRESSING */
    tree_scroll_on_move();
    pressed = tree_pressed_record(target);
    if (pressed && (pressed->flags & TF_HOLD) && !(pressed->state & TST_DISABLED) && !s_tree.held && !s_tree.dragging && !s_press_claimed && lv_tick_get() - s_tree.down_ms >= TREE_HOLD_MS) {
        s_tree.held = true;
        tree_fire(c, pressed, LUMIK_HOLD);
        s_pointer.lost = true;   /* lumilang_input_cancel(), as press_answer(): no move reaches the drag, and the lift is its PRESS_LOST */
        pressed = tree_pressed_record(target);
    }
    if (pressed && !s_tree.dragging) tree_repeat(c, pressed);
}

/* A lift past the pull's reach: the scroller's `on.pull`, unless its `refreshing` holds, read in its scope. @req UI-207 */
#if LUMILANG_OVERSCROLL
/* @cost O(keys + locals + fp x names + groups x shapes x ptx x instr + depth x sheets + frames) per pull; as truthy and tree_fire */
static void tree_pull(ctx_t *context, uint16_t at)
{
    const tree_node_t *record = &s_tree.n[at];
    repeat_scope_t frame = tree_frame_enter(context, at);
    scope_read_in(context, record->scope);
    lumiv_t node = lumiv_at_scope(context->doc, record->node, record->scope), refreshing = P(context, node, LUMIK_REFRESHING);
    bool held = lumiv_ok(refreshing) && (lumiv_is_true(refreshing) || truthy(context, refreshing));
    repeat_scope_swap(context, &frame);
    if (!held) tree_fire(context, record, LUMIK_PULL);
}
#else
#define tree_pull(context, at) ((void) 0)
#endif

/* The lift: the drag hears it first, a bound slider's too, which lands on its step there; a scroll comes to rest, and may pull; if it was
 * no scroll and no stroke, which turns a toggle alone, a tap target fires its `set`, silent under a drag that claimed the press. */
/* @cost O(keys + locals + fp x names + groups x shapes x ptx x instr + parts x moves + children + nodes + areas x areas) per lift; as tree_drag_end, tree_fire and tree_scroll_lift */
static void tree_on_release(ctx_t *c, int target)
{
    tree_drag_end(s_tree.dragging ? LV_EVENT_PRESS_LOST : LV_EVENT_RELEASED);
    int pulled = s_tree.dragging && s_tree.scroller >= 0 ? tree_scroll_lift() : -1;   /* island: an ancestor object scrolled, no record did */
    if (pulled >= 0) tree_pull(c, (uint16_t) pulled);
    tree_node_t *pressed = tree_pressed_record(target);
    if (!pressed || s_tree.dragging) return;
    if (!(pressed->flags & TF_TAP) || (pressed->state & TST_DISABLED) || s_tree.held || (s_tree_input.stroked && pressed->kind != TK_TOGGLE) || s_press_claimed || s_repeat.steps) return;   /* controls: a release after a run is no tap */
    if (tree_scrim(pressed)) tree_scrim_tap(c, pressed);   /* layers: its layer's way out, if that is a tap outside */
    else if (!tree_sheet(pressed)) tree_fire(c, pressed, LUMIK_TAP);   /* layers: a sheet takes the press and says nothing */
}

/* The finger at `point` is past what a tap may travel, scroller or none: 2 mm, or the longer slop of the drag that hears the press. */
static bool tree_past_tap(lv_point_t point)
{
    int32_t across = point.x - s_tree.down.x, down = point.y - s_tree.down.y, slop = tree_slop();
    if (s_tree_input.hears) slop = LV_MAX(slop, s_drag.slop);
    return across * across + down * down >= slop * slop;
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
    s_tree_input.stroked |= tree_past_tap(p);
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

/* Whether the entered tree takes a press at `point`: a record whose hit area holds it, or a scroller its walk found
 * there. A gap press does not count, so a layer that leaves the glass uncovered takes nothing beside its own targets. */
/* @cost O(nodes x depth + cands x cands x depth) per press; as tree_hit */
static bool tree_takes_point(lv_point_t point)
{
    tree_gather(point);
    return s_tree_input.n_candidates > 0 || s_tree_input.scroller >= 0;
}
