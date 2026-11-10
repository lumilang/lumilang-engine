/* POC, not for merge. The record path, input: the hit test, the scroller under a finger, a slider's drag, scroll,
 * tap and hold, from the one object's press events. Included by lumilang_tree.inc. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* -------------------------------------------------------------------------------------------------------- input -- */

/* A record's box as drawn: cut by every ancestor's box, as lv_obj_area_is_visible() cuts it. */
/* @cost O(depth) per call; depth <= LUMILANG_MAX_DEPTH */
static bool tree_visible_box(const tree_node_t *r, lv_area_t *box)
{
    tree_area(r, box);
    for (const tree_node_t *a = r->parent == TREE_NONE ? NULL : &s_tree.n[r->parent]; a; a = a->parent == TREE_NONE ? NULL : &s_tree.n[a->parent]) {
        lv_area_t cut;
        tree_area(a, &cut);
        if (!lv_area_intersect(box, box, &cut)) return false;
    }
    return true;
}

/* The record a press at `p` goes to (lumilang_zone.inc's arbitration for a flat screen): a record whose drawn box holds
 * the point, the topmost; else, among the records whose box grown by its pad holds it, the one whose centre is
 * nearest; -1 none. The pad grows a target's shorter side to 7 mm (zone_pad_auto()); a slider's knob reach is its
 * drawn box. */
/* @cost O(nodes x depth) per press; as tree_visible_box over every record */
static int tree_hit(lv_point_t p)
{
    int exact = -1, padded = -1;
    int64_t best = 0;
    int32_t floor = mm_milli_px(7000);
    for (uint16_t i = 0; i < s_tree.count; i++) {
        const tree_node_t *r = &s_tree.n[i];
        if (!tree_takes_press(r) || !tree_shown(r)) continue;
        lv_area_t box;
        if (!tree_visible_box(r, &box)) continue;
        if (r->kind == TK_SLIDER) lv_area_increase(&box, 0, LUMILANG_PX(lv_dpx(6)));
        zone_box_t zb = { box.x1, box.y1, box.x2, box.y2 };
        if (lv_area_is_point_on(&box, &p, 0)) { exact = i; continue; }   /* a later record draws over an earlier one */
        int32_t pad = zone_pad_auto(r->w, r->h + (r->kind == TK_SLIDER ? 2 * LUMILANG_PX(lv_dpx(6)) : 0), floor);   /* its own size, not the cut box (zone_pad_of) */
        if (!pad || !zone_holds(zb, pad, p.x, p.y)) continue;
        int64_t d2 = zone_d2(zb, p.x, p.y);
        if (padded < 0 || d2 < best) { padded = i; best = d2; }
    }
    return exact >= 0 ? exact : padded;
}

/* The topmost scroller whose box holds `p`; -1 none. */
/* @cost O(nodes x depth) per press; as tree_visible_box */
static int tree_scroller_at(lv_point_t p)
{
    int found = -1;
    for (uint16_t i = 0; i < s_tree.count; i++) {
        const tree_node_t *r = &s_tree.n[i];
        lv_area_t box;
        if (!(r->flags & (TF_SCROLL_X | TF_SCROLL_Y)) || !tree_shown(r) || !tree_visible_box(r, &box)) continue;
        if (lv_area_is_point_on(&box, &p, 0)) found = i;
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

/* @cost O(nodes + areas x areas) per move; as tree_layout of the scroller and tree_invalidate */
static void tree_scroll_by(tree_node_t *r, int32_t delta)
{
    int32_t view = r->w - r->pad[1] - r->pad[3];
    int32_t to = tree_clamp(0, r->scroll - delta, LV_MAX(r->extent - view, 0));   /* no momentum, no elastic end */
    if (to == r->scroll) return;
    r->scroll = (int16_t) to;
    tree_layout((uint16_t) (r - s_tree.n));
    tree_invalidate(r, 0);
}

/* A `set` under `on.<verb>` of the record, written. */
/* @cost O(keys + locals + fp x names + groups x shapes x ptx x instr) per call; as set_write and the patch it runs */
static void tree_fire(ctx_t *c, const tree_node_t *r, int verb)
{
    lumiv_t set = lumiv_get(lumiv_get(P(c, lumiv_at_scope(s_doc_owned, r->node, r->scope), LUMIK_ON), verb), LUMIK_SET);
    if (lumiv_ok(set)) set_write(set.h, set.s);
    tlook_trigger(r, verb == LUMIK_TAP ? LC_TAP : LC_HOLD);   /* looks: the one-shots of that trigger play */
}

/* @cost O(nodes x depth + looks x entries x tracks x entries x sets) per press; as tree_hit and tree_pressed; bounded: entries <= TREE_LOOK_ENTRIES, sets <= TREE_LOOK_SETS */
static void tree_on_press(ctx_t *c, lv_point_t p)
{
    int hit = tree_hit(p);
    s_tree.scroller = (int16_t) tree_scroller_at(p);
    s_tree.down = s_tree.last = p;
    s_tree.down_ms = lv_tick_get();
    s_tree.dragging = s_tree.held = false;
    tree_pressed((int16_t) hit);
    if (hit >= 0 && s_tree.n[hit].kind == TK_SLIDER) tree_slide(c, &s_tree.n[hit], p.x, true);
}

/* A slider follows the finger; past the 2 mm slop a scroller does, and the press is no longer the target's; a hold
 * fires once at TREE_HOLD_MS. */
/* @cost O(nodes + locals + fp x names + groups x shapes x ptx x instr + looks x entries x tracks x entries x sets) per move; as tree_scroll_by, tree_slide and tree_pressed; bounded: entries <= TREE_LOOK_ENTRIES, sets <= TREE_LOOK_SETS */
static void tree_on_move(ctx_t *c, tree_node_t *pressed, lv_point_t p)
{
    if (pressed && pressed->kind == TK_SLIDER) {
        if (p.x != s_tree.last.x) tree_slide(c, pressed, p.x, true);
    } else if (s_tree.scroller >= 0) {
        if (!s_tree.dragging && LV_ABS(p.x - s_tree.down.x) >= tree_slop()) {
            s_tree.dragging = true;
            s_tree.last = s_tree.down;
            tree_pressed(-1);   /* LVGL takes the pressed state off a target once the scroll has the finger */
        }
        if (s_tree.dragging) tree_scroll_by(&s_tree.n[s_tree.scroller], p.x - s_tree.last.x);
    }
    if (pressed && (pressed->flags & TF_HOLD) && !s_tree.held && !s_tree.dragging && lv_tick_get() - s_tree.down_ms >= TREE_HOLD_MS) {
        s_tree.held = true;
        tree_fire(c, pressed, LUMIK_HOLD);
    }
    s_tree.last = p;
}

/* A lift that was no drag: a slider lands on its step, a tap target fires its `set` (LVGL's CLICKED: anywhere the
 * press began on it, as the indev keeps its target). */
/* @cost O(keys + locals + fp x names + groups x shapes x ptx x instr) per lift; as tree_fire and tree_slide */
static void tree_on_release(ctx_t *c, tree_node_t *pressed, lv_point_t p)
{
    if (pressed->kind == TK_SLIDER) {
        tree_slide(c, pressed, p.x, false);
        return;
    }
    if ((pressed->flags & TF_TAP) && !(pressed->state & TST_DISABLED) && !s_tree.held) tree_fire(c, pressed, LUMIK_TAP);
}

/* @cost O(nodes x depth + looks x entries x tracks x entries x sets + locals + fp x names + groups x shapes x ptx x instr) per event; as tree_on_press, tree_on_move and tree_on_release; bounded: entries <= TREE_LOOK_ENTRIES, sets <= TREE_LOOK_SETS */
static void tree_press_cb(lv_event_t *e)
{
    if (!tree_active() || !s_doc_owned) return;
    lv_event_code_t code = lv_event_get_code(e);
    lv_point_t p;
    lv_indev_get_point(lv_indev_active(), &p);
    ctx_t c = tree_ctx();
    tree_node_t *pressed = s_tree.press >= 0 ? &s_tree.n[s_tree.press] : NULL;
    if (code == LV_EVENT_PRESSED) tree_on_press(&c, p);
    else if (code == LV_EVENT_PRESSING) tree_on_move(&c, pressed, p);
    else if (code == LV_EVENT_RELEASED && pressed && !s_tree.dragging) tree_on_release(&c, pressed, p);
    if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        tree_pressed(-1);
        s_tree.scroller = -1;
    }
}
