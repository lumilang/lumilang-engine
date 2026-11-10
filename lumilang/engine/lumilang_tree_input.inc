/* POC, not for merge. The record path, input: from the one object's press events, the press's target
 * (lumilang_tree_input_zone.inc), a drag on a record (lumilang_tree_input_drag.inc), scroll (lumilang_tree_input_scroll.inc), a
 * slider's drag, tap and hold.
 * Included by lumilang_tree.inc. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

#include "lumilang_tree_input_zone.inc"
#include "lumilang_tree_input_drag.inc"
#include "lumilang_tree_input_scroll.inc"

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

/* The topmost scroller whose box holds `p`; -1 none. */
/* @cost O(nodes x depth) per press; as tree_press_box */
static int tree_scroller_at(lv_point_t p)
{
    int found = -1;
    for (uint16_t record = 0; record < s_tree.count; record++) {
        const tree_node_t *r = &s_tree.n[record];
        lv_area_t area, seen;
        if (!(r->flags & (TF_SCROLL_X | TF_SCROLL_Y)) || !tree_press_box(r, &area, &seen)) continue;
        if (lv_area_is_point_on(&seen, &p, 0)) found = record;
    }
    return found;
}

/* A number on a whole grid written to the local store: min + steps x step, as text. */
/* @cost O(locals) per write; as local_put */
static void tree_put_steps(const char *name, int32_t value, bool held)
{
    char text[16];
    snprintf(text, sizeof text, "%d", (int) value);
    local_put(name, (unsigned) strlen(name), text, held);
}

/* @cost O(locals + fp x names + groups x shapes x ptx x instr) per move; as local_put and local_repaint's patch */
static void tree_slide(ctx_t *c, tree_node_t *r, int32_t x, bool held)
{
    int32_t min, max, step;
    lumiv_t bind = tree_bind(c, lumiv_at_scope(s_doc_owned, r->node, r->scope), &min, &max, &step);
    unsigned len = 0;
    const char *key = binding_key(bind, &len);
    if (!key || len >= LUMILANG_LOCAL_KEY) return;
    char name[LUMILANG_LOCAL_KEY];
    memcpy(name, key, len);
    name[len] = '\0';
    int32_t total = (max - min) / step;
    int32_t steps = (int32_t) (((int64_t) (x - r->x) * total + r->w / 2) / LV_MAX(r->w, 1));
    steps = tree_clamp(0, steps, total);
    tree_put_steps(name, min + steps * step, held);
    local_repaint(true, true);
}

/* A `set` under `on.<verb>` of the record, written. */
/* @cost O(keys + locals + fp x names + groups x shapes x ptx x instr) per call; as set_write and the patch it runs */
static void tree_fire(ctx_t *c, const tree_node_t *r, int verb)
{
    lumiv_t set = lumiv_get(lumiv_get(P(c, lumiv_at_scope(s_doc_owned, r->node, r->scope), LUMIK_ON), verb), LUMIK_SET);
    if (lumiv_ok(set)) set_write(set.h, set.s);
    tlook_trigger(r, verb == LUMIK_TAP ? LC_TAP : LC_HOLD);   /* looks: the one-shots of that trigger play */
}

/* The press's target by lumilang_zone.inc's rules, moved into its box by a grab pad's win; the drag it is in or over hears it. */
/* @cost O(nodes x depth + cands x cands x depth + looks x entries x tracks x entries x sets + parts x locals) per press; as tree_hit, tree_pressed and tree_drag_press; bounded: entries <= TREE_LOOK_ENTRIES, sets <= TREE_LOOK_SETS */
static void tree_on_press(ctx_t *c, lv_point_t p)
{
    int under;
    int hit = tree_hit(p, &s_tree_input.shift, &under);
    p.x += s_tree_input.shift.x;
    p.y += s_tree_input.shift.y;
    s_tree.scroller = (int16_t) tree_scroller_at(p);
    s_tree.down = s_tree.last = p;
    s_tree.down_ms = lv_tick_get();
    s_tree.dragging = s_tree.held = false;
    s_tree_scroll.sum = (lv_point_t) { 0, 0 };
    s_tree_input.target = (int16_t) hit;
    tree_pressed((int16_t) hit);
    tree_drag_press(hit, under);
    if (hit >= 0 && s_tree.n[hit].kind == TK_SLIDER) tree_slide(c, &s_tree.n[hit], p.x, true);
}

/* The drag hears the move first, as LVGL sends PRESSING before it looks for a scroll, and loses the press on the read
 * after a scroller took it (drag_scroll_lost()); a slider follows the finger; any other press may become a scroll; a
 * hold fires once at TREE_HOLD_MS unless a drag claimed the press, and ends the press as press_answer() does. */
/* @cost O(nodes + depth + children + locals + fp x names + groups x shapes x ptx x instr + looks x entries x tracks x entries x sets) per move; as tree_drag_send, tree_scroll_on_move, tree_slide and tree_pressed; bounded: entries <= TREE_LOOK_ENTRIES, sets <= TREE_LOOK_SETS */
static void tree_on_move(ctx_t *c, int target, lv_point_t p)
{
    if (s_tree.dragging) tree_drag_end(LV_EVENT_PRESS_LOST);
    else if (s_tree_input.hears) tree_drag_send(LV_EVENT_PRESSING);
    tree_node_t *pressed = target >= 0 ? &s_tree.n[target] : NULL;
    if (pressed && pressed->kind == TK_SLIDER) {
        if (p.x != s_tree.last.x) tree_slide(c, pressed, p.x, true);
    } else {
        tree_scroll_on_move();
    }
    if (pressed && (pressed->flags & TF_HOLD) && !s_tree.held && !s_tree.dragging && !s_press_claimed && lv_tick_get() - s_tree.down_ms >= TREE_HOLD_MS) {
        s_tree.held = true;
        tree_fire(c, pressed, LUMIK_HOLD);
        lv_indev_wait_release(lv_indev_active());   /* as press_answer(): no move reaches the drag, and the lift is its PRESS_LOST */
    }
    s_tree.last = p;
}

/* The lift: the drag hears it first; a scroll comes to rest; if it was no scroll, a slider lands on its step and a tap
 * target fires its `set` (LVGL's CLICKED: anywhere the press began on it), silent under a drag that claimed the press. */
/* @cost O(keys + locals + fp x names + groups x shapes x ptx x instr + parts x moves + children + nodes + areas x areas) per lift; as tree_drag_end, tree_fire, tree_slide and tree_scroll_lift */
static void tree_on_release(ctx_t *c, int target, lv_point_t p)
{
    tree_drag_end(s_tree.dragging ? LV_EVENT_PRESS_LOST : LV_EVENT_RELEASED);
    if (s_tree.dragging && s_tree.scroller >= 0) tree_scroll_lift();   /* island: an ancestor object scrolled, no record did */
    tree_node_t *pressed = target >= 0 ? &s_tree.n[target] : NULL;
    if (!pressed || s_tree.dragging) return;
    if (pressed->kind == TK_SLIDER) {
        tree_slide(c, pressed, p.x, false);
        return;
    }
    if ((pressed->flags & TF_TAP) && !(pressed->state & TST_DISABLED) && !s_tree.held && !s_press_claimed) tree_fire(c, pressed, LUMIK_TAP);
}

/* @cost O(nodes x depth + cands x cands x depth + looks x entries x tracks x entries x sets + locals + fp x names + groups x shapes x ptx x instr) per event; as tree_on_press, tree_on_move and tree_on_release; bounded: entries <= TREE_LOOK_ENTRIES, sets <= TREE_LOOK_SETS */
static void tree_touch(lv_event_code_t code, lv_point_t p)
{
    ctx_t c = tree_ctx();
    if (code == LV_EVENT_PRESSED) {
        s_tree_pointer = s_tree_now;
        tree_on_press(&c, p);
        return;
    }
    p.x += s_tree_input.shift.x;
    p.y += s_tree_input.shift.y;
    if (code == LV_EVENT_PRESSING) tree_on_move(&c, s_tree_input.target, p);
    else if (code == LV_EVENT_RELEASED) tree_on_release(&c, s_tree_input.target, p);
    else tree_drag_end(LV_EVENT_PRESS_LOST);
    if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        tree_pressed(-1);
        s_tree.scroller = -1;
        s_tree_input.target = -1;
    }
}

/* The one object's press event: its phase and the pointer's point, one touch sample (focus: a display with no object
 * world calls tree_touch itself, once per sample, as the indev sends PRESSING for the hold timer). */
/* @cost O(nodes x depth + cands x cands x depth + looks x entries x tracks x entries x sets + locals + fp x names + groups x shapes x ptx x instr) per event; as tree_touch */
static void tree_press_cb(lv_event_t *e)
{
    if (!tree_active() || !s_doc_owned) return;
    lv_point_t p;
    lv_indev_get_point(lv_indev_active(), &p);
    tree_touch(lv_event_get_code(e), p);
}
