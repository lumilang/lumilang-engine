/* The record path, a press's target: what a record's press reads beyond its box (a drag, a hit shape, 3D items, a
 * stated grab pad), the candidates under a finger and the one rule among them. The arithmetic is lumilang_zone_math.h's,
 * lumilang_hit_math.h's and hit_compile()'s. Included by lumilang_tree_input.inc. @req UI-57 @req UI-64 */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

enum { TIN_DRAG = 1, TIN_ITEMS = 2, TIN_SNAP = 4, TIN_STOP = 8, TIN_CLAIM = 32 };   /* tree_node_t.press_kind: a drag node, a target on 3D items, a scroller that snaps to a child, a keypad stop, `touch-action: none` (a drag claims its gesture strip back too); 0x10 is TREE_IMAGE_CAPTION */

#define TREE_GRABS_MAX 255u    /* tree_node_t.zone is a byte */

/* A record's grab block: a stated pad, 3D items, a hit shape's compiled words. */
typedef struct tree_grab_s {
    int16_t pad;               /* `zone.pad` in px; -1 unstated */
    uint8_t words;             /* the shape's words (hit_compile); 0: the box */
    lumiv_t items;                /* `hit-items` */
    int16_t blob[];
} tree_grab_t;

#define TREE_CANDIDATES 12
/* A record whose area holds the press: `exact` its drawn box or hit shape, else only its grab pad. */
typedef struct { const tree_node_t *record; bool exact, drag; } tree_candidate_t;

static struct {
    tree_candidate_t candidate[TREE_CANDIDATES];  /* past TREE_CANDIDATES a press goes by draw order */
    uint8_t n_candidates;
    bool full;
    int16_t top;               /* the last record drawn whose area holds the press, also past the cap; -1 none */
    int16_t near;              /* the target whose hit area's edge is nearest a press none holds, within reach; -1 none */
    int32_t near_d2;
    int16_t scroller;          /* the last scroller drawn that the press lands on; -1 none */
    bool claimed;              /* a drag or `touch-action: none` the press lands on claimed its gesture strip back */
    int16_t target, host;      /* the record that owns the press; the drag record the drag part's one gesture runs on; -1 none */
    bool stroked;              /* the press's finger travelled past a tap */
    bool hears;                /* this press goes to the drag on `host` too */
    lv_point_t shift;          /* a grab pad's win moves the press into the box, until the lift */
    uint32_t refused;          /* what a cap turned away: grab blocks, presses past TREE_CANDIDATES */
} s_tree_input = { .top = -1, .scroller = -1, .target = -1, .host = -1 };

/* The tree the pointer pressed last: the drag part's gesture, its sweeps and timers, read it from outside every tree. */
static tree_t *s_tree_pointer;

static bool tree_takes_press(const tree_node_t *r) { return (r->flags & (TF_TAP | TF_HOLD)) || r->kind == TK_SLIDER; }

static bool tree_answers(const tree_node_t *r) { return tree_takes_press(r) || (record_get_press_kind(r) & TIN_DRAG); }
static const tree_grab_t *tree_grab(const tree_node_t *r) { return record_get_zone(r) ? s_tree.grab[record_get_zone(r) - 1] : NULL; }
static bool tree_drags(const tree_node_t *r) { return (record_get_press_kind(r) & TIN_DRAG) || r->kind == TK_SLIDER; }   /* a press that may move it */

/* @cost O(depth) per call; depth <= LUMILANG_MAX_DEPTH */
static bool tree_is_above(int ancestor, int record)
{
    for (const tree_node_t *r = tree_parent(&s_tree.n[record]); r; r = tree_parent(r))
        if (r - s_tree.n == ancestor) return true;
    return false;
}

static uint16_t tree_candidate_record(const tree_candidate_t *candidate) { return (uint16_t) (candidate->record - s_tree.n); }

/* A grab block of `words` shape words for the record; NULL, logged and counted, past the cap or out of memory. */
/* @cost O(grabs) per block; the pointer table doubled as it fills */
static tree_grab_t *tree_grab_new(ctx_t *c, tree_node_t *r, int words)
{
    tree_grab_t *grab = s_tree.n_grab < TREE_GRABS_MAX ? lumilang_malloc(sizeof *grab + (size_t) words * sizeof(int16_t)) : NULL;
    if (grab && s_tree.n_grab == s_tree.cap_grab) {
        uint16_t room = (uint16_t) LV_MAX(s_tree.cap_grab * 2, 4);
        tree_grab_t **more = lumilang_realloc(s_tree.grab, sizeof *more * room);
        if (more) {
            s_tree.grab = more;
            s_tree.cap_grab = room;
        } else {
            free(grab);
            grab = NULL;
        }
    }
    if (!grab) {
        LUMILOG(W, 196, "tree POC: no room for a grab area past %u: the record keeps its box and the default pad", (unsigned) s_tree.n_grab);
        s_tree_input.refused++;
        c->rep->ignored_props++;
        return NULL;
    }
    *grab = (tree_grab_t) { .pad = -1, .words = (uint8_t) words, .items = lumiv_none() };
    s_tree.grab[s_tree.n_grab++] = grab;
    if (!s_tree_showing) s_tree.page = 0;   /* as tree_block_add */
    record_set_zone(r, (uint8_t) s_tree.n_grab);
    return grab;
}

/* A drag on a kind that is no box, row, col or polygon is refused unless a `bind` takes it or it is a shapes group's own node. */
static bool tree_drag_refused(const tree_node_t *r, lumiv_t node, bool bound)
{
    return r->kind > TK_COL && r->kind != TK_POLYGON && !bound && !(r->kind == TK_SHAPES && lumiv_ok(node_member(node, LUMIK_DRAG)));
}

/* `drag` on a box, row, col, or a shapes group's own node: the record takes the finger and hears every press inside it (apply_drag()); a `bind`
 * that binds nothing (beside `value`, on another kind) is logged and counted as bind_refused() does it; another kind
 * looks it up only in a document whose walk met one (TREE_BIND_IGNORED, tree_walk_mark()). */
/* @cost O(depth) per node; the ancestors asked for a drag */
static void tree_drag_read(ctx_t *c, tree_node_t *r, lumiv_t node)
{
    bool layered = s_tree.layered;   /* a layer reads no device key, so its finger writes none @req SEC-32 */
    bool binds = r->kind == TK_SLIDER || r->kind == TK_ARC;
    lumiv_t bind = binds || (s_tree.marks & TREE_BIND_IGNORED) ? lumiv_get(node, LUMIK_BIND) : lumiv_none();
    bool bound = !layered && binds && control_bound(P(c, node, LUMIK_VALUE), LUMIVV_SLIDER) && lumiv_ok(bind);   /* a one-part drag with no `drag` object (apply_drag()): along a slider, round an arc's ring */
    if (lumiv_ok(bind) && !bound) bind_refused(c);
    if (!lumiv_ok(P(c, node, LUMIK_DRAG)) && !bound) return;
    bool inside = false;
    for (const tree_node_t *above = tree_parent(r); above && !inside; above = tree_parent(above)) inside = record_get_press_kind(above) & TIN_DRAG;
    if (layered || tree_drag_refused(r, node, bound) || inside) {
        LUMILOG(W, 197, "tree POC: 'drag' on a node that is no box, row, col or polygon, in another drag or in a layer");
        c->rep->ignored_props++;
        return;
    }
    record_set_press_kind(r, (uint8_t) (record_get_press_kind(r) | TIN_DRAG));
    ++c->rep->excluded;
}

/* `touch-action: none` claims the node's gesture strip back as a drag does, counted once a node; read only in a
 * document whose walk met the key (TREE_STRIP_CLAIM, tree_input_read()). @req UI-4 */
static void tree_claim_read(ctx_t *context, tree_node_t *record, lumiv_t node)
{
    if (record_get_press_kind(record) & TIN_DRAG) return;
    lumiv_t touch = P(context, node, LUMIK_TOUCH_ACTION);
    if (!lumiv_is_str(touch) || lumiv_vocab(touch) != LUMIVV_NONE) return;
    record_set_press_kind(record, (uint8_t) (record_get_press_kind(record) | TIN_CLAIM));
    ++context->rep->excluded;
}

/* A record's `hit` as words; 0, logged and counted, where hit_words_of() refuses it: no press answered, a zone stated. */
/* @cost O(pieces x pts^2) per node; as hit_compile */
static int tree_hit_words(ctx_t *c, const tree_node_t *r, lumiv_t node, lumiv_t drag_zone, int16_t *words)
{
    return hit_words_of(c, tree_answers(r), node, drag_zone, words);
}

/* `hit`, `hit-items` and `zone.pad` of a record: a shape only on a record that answers
 * a press and states no zone; 3D items in place of a shape; refused, the record keeps its box. */
/* @cost O(pieces x pts^2) per node; as hit_compile */
static void tree_grab_read(ctx_t *c, tree_node_t *r, lumiv_t node)
{
    lumiv_t items = lumiv_get(node, LUMIK_HIT_ITEMS), hit = lumiv_get(node, LUMIK_HIT);
    lumiv_t zone = P(c, node, LUMIK_ZONE), drag_zone = lumiv_get(lumiv_get(node, LUMIK_DRAG), LUMIK_ZONE);
    lumiv_t pad = lumiv_ok(lumiv_get(zone, LUMIK_PAD)) ? lumiv_get(zone, LUMIK_PAD) : (record_get_press_kind(r) & TIN_DRAG) ? lumiv_get(drag_zone, LUMIK_PAD) : lumiv_none();
    bool on_items = (lumiv_is_str(items) || lumiv_is_arr(items)) && tree_answers(r);
    if (LUMILANG_SCENE3D && !LUMILANG_SCENE_PRESS && on_items) s_part_left_out = "scene-press";   /* the part is left out @req UI-208 */
    int16_t words[HIT_WORDS_MAX];
    int count = lumiv_ok(hit) && !on_items ? tree_hit_words(c, r, node, drag_zone, words) : 0;
    if (!count && !on_items && !lumiv_ok(pad)) return;
    tree_grab_t *grab = tree_grab_new(c, r, count);
    if (!grab) return;
    memcpy(grab->blob, words, (size_t) count * sizeof(int16_t));
    if (lumiv_ok(pad)) grab->pad = (int16_t) tree_clamp(0, length_of(c, pad, LUMIK_PAD, "zone", 0), INT16_MAX);
    if (on_items) {
        grab->items = items;
        record_set_press_kind(r, (uint8_t) (record_get_press_kind(r) | TIN_ITEMS));
    }
}

static int32_t tree_knob_reach(const tree_node_t *r) { return r->kind == TK_SLIDER ? LUMILANG_PX(lv_dpx(6)) : 0; }   /* a slider's knob stands out of its bar */

/* A target's pad in px: none around a shape, the stated one, else enough to grow its shorter side to rule 1's floor. */
static int32_t tree_grab_pad(const tree_node_t *r, int32_t floor)
{
    const tree_grab_t *grab = tree_grab(r);
    if (grab && (grab->words || (record_get_press_kind(r) & TIN_ITEMS))) return 0;   /* the shape or 3D items alone */
    if (grab && grab->pad >= 0) return grab->pad;
    if (r->kind == TK_POLYGON) return 0;   /* a polygon's drawn area alone, but a stated pad */
    return zone_pad_auto(r->w, r->h + 2 * tree_knob_reach(r), floor);
}

/* A record's box as it answers a press, and that box cut by every ancestor's (lv_obj_area_is_visible()); false when it or an ancestor is hidden or nothing of it is left. */
/* @cost O(depth) per call; as tree_cut_up */
static bool tree_press_box(const tree_node_t *r, lv_area_t *area, lv_area_t *seen)
{
    tree_area(r, area);
    lv_area_increase(area, 0, tree_knob_reach(r));
    *seen = *area;
    return tree_shown(r) && tree_cut_up(tree_parent(r), seen);
}

/* Whether p lies inside polygon record `r`'s laid-out outline (even-odd) or within `pad` px of it; the points and the
 * pixel are doubled, so a pixel is its centre. @req UI-88 */
/* @cost O(pts) per call; pts <= LUMILANG_LINE_MAX_POINTS */
static bool tree_outline_holds(const tree_node_t *r, lv_point_t p, int32_t pad)
{
    _Static_assert((lv_value_precise_t) 0.5 == 0 && sizeof(lv_point_precise_t) == 2 * sizeof(int32_t), "the line's points are int32 x, y pairs");
    const line_draw_t *line = tree_line_of((uint16_t) (r - s_tree.n));
    return line && line->n >= 3 && hit_outline(&line->pt[0].x, line->n, (hit_pt_t) { 2 * (p.x - r->x) + 1, 2 * (p.y - r->y) + 1 }, 2 * pad);
}

/* Whether p lands on what the record draws, or within `pad` px of it: `visible`, its box cut by its ancestors', and its
 * hit shape, 3D items or polygon outline (tree_grab_pad() gives a shape and 3D items none). */
/* @cost O(pieces x vertices) per record; as hit_test and tree_outline_holds */
static bool tree_lands(const tree_node_t *record, zone_box_t visible, lv_point_t point, int32_t pad)
{
    const tree_grab_t *grab = tree_grab(record);
    if (!zone_holds(visible, pad, point.x, point.y)) return false;
    if (record_get_press_kind(record) & TIN_ITEMS) return s_scene_hit && s_scene_hit(grab->items, point.x, point.y);
    if (grab && grab->words) return hit_test(grab->blob, record->w, record->h, point.x - record->x, point.y - record->y);
    return record->kind != TK_POLYGON || tree_outline_holds(record, point, pad);
}

/* The farthest a press may lie outside a target's box and reach it: the auto pad's most, the largest stated one, a knob. */
/* @cost O(grabs) per press; grabs <= TREE_GRABS_MAX */
static int32_t tree_press_reach(int32_t floor)
{
    int32_t reach = (floor + 1) / 2;
    for (uint16_t grab = 0; grab < s_tree.n_grab; grab++)
        if (s_tree.grab[grab]->pad > reach) reach = s_tree.grab[grab]->pad;
    return reach + mm_milli_px(ZONE_EDGE_REACH_MILLI_MM) + LUMILANG_PX(lv_dpx(6));   /* the last: tree_knob_reach's */
}

/* Whether a press at p may land on `r` or under it: tree_press_box clips by every ancestor, so not if `r` is hidden or
 * its box grown by `reach` misses p. @req UI-114 */
static bool tree_press_near(const tree_node_t *r, lv_point_t p, int32_t reach)
{
    return tree_shown(r) && zone_holds((zone_box_t) { r->x, r->y, r->x + r->w - 1, r->y + r->h - 1 }, reach, p.x, p.y);
}

/* A press no hit area holds goes to the nearest edge within the reach, a tie to the one drawn above. Shapes, polygons
 * and 3D items take none, and nothing inside a scroller takes one from outside it. */
/* @cost O(depth) per record a press misses; depth <= LUMILANG_MAX_DEPTH */
static void tree_near_consider(uint16_t at, zone_box_t visible, lv_point_t p, int32_t pad)
{
    const tree_node_t *r = &s_tree.n[at];
    const tree_grab_t *grab = tree_grab(r);
    if ((grab && grab->words) || (record_get_press_kind(r) & TIN_ITEMS) || r->kind == TK_POLYGON) return;
    for (const tree_node_t *over = tree_parent(r); over; over = tree_parent(over))   /* what scrolled out of its list is not under a neighbour */
        if ((over->flags & (TF_SCROLL_X | TF_SCROLL_Y)) && !zone_holds((zone_box_t) { over->x, over->y, over->x + over->w - 1, over->y + over->h - 1 }, 0, p.x, p.y)) return;
    int32_t reach = mm_milli_px(ZONE_EDGE_REACH_MILLI_MM), d2 = zone_edge_d2(visible, pad, p.x, p.y);
    if (d2 > reach * reach || (s_tree_input.near >= 0 && d2 > s_tree_input.near_d2)) return;
    s_tree_input.near = (int16_t) at;
    s_tree_input.near_d2 = d2;
}

/* @lv-obj-del A4a zone_walk,zone_consider: lv_obj_get_coords lv_obj_area_is_visible*5 -> tree_consider */
/* @lv-obj-del A4a zone_hidden,zone_child_count,zone_child: lv_obj_has_flag lv_obj_get_child_count lv_obj_get_child -> tree_consider */
/* The record joins the candidates if it answers a press and its drawn area or its grab pad holds p; a scroller or a
 * strip claim that p lands on is noted. */
/* @cost O(depth + pieces x vertices) per record; as tree_press_box and hit_test */
static void tree_consider(uint16_t at, lv_point_t p, int32_t floor)
{
    const tree_node_t *r = &s_tree.n[at];
    lv_area_t area, seen;
    if (!tree_press_box(r, &area, &seen)) return;
    zone_box_t visible = { seen.x1, seen.y1, seen.x2, seen.y2 };
    bool exact = tree_lands(r, visible, p, 0);
    if (exact && (r->flags & (TF_SCROLL_X | TF_SCROLL_Y))) s_tree_input.scroller = (int16_t) at;
    s_tree_input.claimed |= exact && (record_get_press_kind(r) & (TIN_DRAG | TIN_CLAIM));
    if (!tree_answers(r)) return;
    if (!exact) {
        int32_t pad = tree_grab_pad(r, floor);
        if (!pad || !tree_lands(r, visible, p, pad)) {
            tree_near_consider(at, visible, p, pad);
            return;
        }
    }
    if (exact) s_tree_input.top = (int16_t) at;
    if (s_tree_input.n_candidates == TREE_CANDIDATES) s_tree_input.full = true;
    else s_tree_input.candidate[s_tree_input.n_candidates++] = (tree_candidate_t) { r, exact, tree_drags(r) };
}

/* Candidate `holder` holds another one of its kind (`drag` -1: any) with this `exact`: the inner one competes, not `holder`. */
/* @cost O(cands x depth) per candidate; cands <= TREE_CANDIDATES, depth as tree_is_above */
static bool tree_holds_candidate(const tree_candidate_t *holder, bool exact, int drag)
{
    for (int other = 0; other < s_tree_input.n_candidates; other++) {
        const tree_candidate_t *held = &s_tree_input.candidate[other];
        if (held != holder && held->exact == exact && (drag < 0 || held->drag == holder->drag)
            && tree_is_above(tree_candidate_record(holder), tree_candidate_record(held))) return true;
    }
    return false;
}

/* @lv-obj-del A4a zone_pick,zone_is_above,zone_box_of: lv_obj_get_coords*2 lv_obj_get_parent*2 -> tree_pick */
/* The candidate that gets a press at p among those with this `exact` and `drag` (-1: any), skipping `except` and its
 * ancestors and any that holds another such candidate: nearest centre (the box's, also for a shaped node), a tie to the
 * one drawn above. @req UI-57 */
/* @cost O(cands x cands x depth) per press; as tree_holds_candidate */
static const tree_candidate_t *tree_pick(lv_point_t p, bool exact, int drag, const tree_node_t *except)
{
    const tree_candidate_t *best = NULL;
    int32_t best_squared_distance = 0;
    for (int index = 0; index < s_tree_input.n_candidates; index++) {
        const tree_candidate_t *candidate = &s_tree_input.candidate[index];
        const tree_node_t *record = candidate->record;
        if (candidate->exact != exact || (drag >= 0 && candidate->drag != (drag == 1))) continue;
        if (except && (record == except || tree_is_above(tree_candidate_record(candidate), (int) (except - s_tree.n)))) continue;
        if (tree_holds_candidate(candidate, exact, drag)) continue;
        int32_t squared_distance = zone_d2((zone_box_t) { record->x, record->y, record->x + record->w - 1, record->y + record->h - 1 }, p.x, p.y);
        if (!best || squared_distance <= best_squared_distance) {
            best = candidate;
            best_squared_distance = squared_distance;
        }
    }
    return best;
}

/* The records near `point` as candidates, the topmost scroller it lands on and whether a strip claim holds it. */
/* @cost O(nodes x (depth + pieces x vertices)) per press; as tree_consider over the records near point */
static void tree_gather(lv_point_t point)
{
    int32_t floor = mm_milli_px(ZONE_FLOOR_MILLI_MM), reach = tree_press_reach(floor);
    s_tree_input.n_candidates = 0;
    s_tree_input.full = s_tree_input.claimed = false;
    s_tree_input.top = s_tree_input.scroller = s_tree_input.near = -1;
    for (uint16_t record = tree_modal(); record != TREE_NONE;) {   /* as drawn: the last that holds point is the topmost; layers: from the topmost layer's scrim */
        bool near = tree_press_near(&s_tree.n[record], point, reach);
        if (near && !tree_repeat_consider(record, point, floor)) tree_consider(record, point, floor);   /* repeat: a TK_REPEAT's candidates are its instances near point */
        record = tree_step(record, near);
    }
}

/* @lv-obj-del A4a zone_root_at,zone_gather,zone_pad_win: lv_obj_get_child_count lv_obj_get_parent*6 lv_obj_get_coords -> tree_hit */
/* @lv-obj-del A4a zone_own,zone_suppress: lv_obj_has_flag lv_obj_remove_flag lv_obj_add_event_cb -> tree_hit */
/* @lv-obj-del A4a zone_restore: lv_obj_remove_event_cb lv_obj_add_flag -> tree_hit */
/* @lv-obj-del BL2 zone_handover_arm,zone_handover_callback,zone_handover_off: lv_obj_add_event_cb lv_obj_remove_event_cb -> tree_hit */
/* The record a press at `p` goes to. Drawn areas first: the nearest centre among the topmost one's kind
 * (tap or drag) owns it; else the nearest grab pad, else the nearest hit-area edge within reach, the press moved
 * into its box by *shift. *under: the drag drawn
 * under a tap owner, which a moving press is handed to; -1 none. Past TREE_CANDIDATES the topmost drawn area has it. */
/* @cost O(nodes x depth + cands x cands x depth) per press; as tree_gather, then tree_pick; @req UI-114 */
static int tree_hit(lv_point_t p, lv_point_t *shift, int *under)
{
    tree_gather(p);
    *shift = (lv_point_t) { 0, 0 };
    *under = -1;
    if (s_tree_input.full) {
        LUMILOG(W, 203, "tree POC: more than %d targets under one press: the topmost drawn one has it", TREE_CANDIDATES);
        s_tree_input.refused++;
        return s_tree_input.top;
    }
    const tree_candidate_t *own = s_tree_input.top >= 0 ? tree_pick(p, true, tree_drags(&s_tree.n[s_tree_input.top]), NULL)
                                                        : tree_pick(p, false, -1, NULL);
    int owner = own ? tree_candidate_record(own) : s_tree_input.near;
    if (owner < 0) return -1;
    if (s_tree_input.top < 0) {
        lv_area_t area, seen;
        tree_press_box(&s_tree.n[owner], &area, &seen);
        int32_t x = p.x, y = p.y;
        zone_clamp((zone_box_t) { area.x1, area.y1, area.x2, area.y2 }, &x, &y);
        *shift = (lv_point_t) { x - p.x, y - p.y };
    } else if (!own->drag) {   /* top holds p, so `own` is a candidate */
        const tree_candidate_t *drag = tree_pick(p, true, 1, own->record);
        if (drag) *under = tree_candidate_record(drag);
    }
    return owner;
}
