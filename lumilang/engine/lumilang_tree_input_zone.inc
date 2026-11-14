/* POC, not for merge. The record path, a press's target: what a record's press reads beyond its box (a drag, a hit
 * shape, 3D items, a stated grab pad), the candidates under a finger and lumilang_zone.inc's rules among them, over
 * records. The arithmetic is the object path's own (lumilang_zone_math.h, lumilang_hit_math.h, hit_compile()). Included by
 * lumilang_tree_input.inc. */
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

static struct {
    arb_t candidate[ARB_MAX];  /* lumilang_zone.inc's candidate, its ref a record (tree_node_t *); past ARB_MAX a press goes by draw order */
    uint8_t n_candidates;
    bool full;
    int16_t top;               /* the last record drawn whose area holds the press, also past the cap; -1 none */
    int16_t target, host;      /* the record that owns the press; the drag record the drag part's one gesture runs on; -1 none */
    bool hears;                /* this press goes to the drag on `host` too */
    lv_point_t shift;          /* a grab pad's win moves the press into the box, until the lift */
    uint32_t refused;          /* what a cap turned away: grab blocks, presses past TREE_CANDIDATES */
} s_tree_input = { .top = -1, .target = -1, .host = -1 };

/* The tree the pointer pressed last: the drag part's gesture, its sweeps and timers, read it from outside every tree. */
static tree_t *s_tree_pointer;

static bool tree_takes_press(const tree_node_t *r) { return (r->flags & (TF_TAP | TF_HOLD)) || r->kind == TK_SLIDER; }

static bool tree_answers(const tree_node_t *r) { return tree_takes_press(r) || (record_get_press_kind(r) & TIN_DRAG); }
static const tree_grab_t *tree_grab(const tree_node_t *r) { return record_get_zone(r) ? s_tree.grab[record_get_zone(r) - 1] : NULL; }
static const tree_node_t *tree_parent(const tree_node_t *r) { return r->parent == TREE_NONE ? NULL : &s_tree.n[r->parent]; }

/* @cost O(depth) per call; depth <= LUMILANG_MAX_DEPTH */
static bool tree_is_above(int ancestor, int record)
{
    for (const tree_node_t *r = tree_parent(&s_tree.n[record]); r; r = tree_parent(r))
        if (r - s_tree.n == ancestor) return true;
    return false;
}

/* How the records answer the one arbitration (arb_pick, lumilang_zone.inc): a candidate's ref is its tree_node_t. */
static uint16_t tree_candidate_record(const arb_t *candidate) { return (uint16_t) ((const tree_node_t *) candidate->ref - s_tree.n); }

/* @cost O(depth) per call; as tree_is_above */
static bool tree_above(const void *ancestor, const void *ref)
{
    return tree_is_above((int) ((const tree_node_t *) ancestor - s_tree.n), (int) ((const tree_node_t *) ref - s_tree.n));
}

static zone_box_t tree_box_of(const void *ref)
{
    const tree_node_t *record = ref;
    return (zone_box_t) { record->x, record->y, record->x + record->w - 1, record->y + record->h - 1 };
}

static const arb_world_t TREE_RECORDS = { tree_above, tree_box_of };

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
    record_set_zone(r, (uint8_t) s_tree.n_grab);
    return grab;
}

/* `drag` on a box, row or col: the record takes the finger and hears every press inside it (apply_drag()); a `bind`
 * that binds nothing (beside `value`, on another kind) is logged and counted as bind_refused() does it; another kind
 * looks it up only in a document whose cover walk met one (TREE_BIND_IGNORED). */
/* @cost O(depth) per node; the ancestors asked for a drag */
static void tree_drag_read(ctx_t *c, tree_node_t *r, lumiv_t node)
{
    bool binds = r->kind == TK_SLIDER || r->kind == TK_ARC;
    lumiv_t bind = binds || (s_tree.marks & TREE_BIND_IGNORED) ? lumiv_get(node, LUMIK_BIND) : lumiv_none();
    bool bound = binds && control_bound(P(c, node, LUMIK_VALUE), LUMIVV_SLIDER) && lumiv_ok(bind);   /* a one-part drag with no `drag` object (apply_drag()): along a slider, round an arc's ring */
    bind_refused(c, bind, bound);
    if (!lumiv_ok(P(c, node, LUMIK_DRAG)) && !bound) return;
    bool inside = false;
    for (const tree_node_t *above = tree_parent(r); above && !inside; above = tree_parent(above)) inside = record_get_press_kind(above) & TIN_DRAG;
    if ((r->kind > TK_COL && !bound) || inside) {
        LUMILOG(W, 197, "tree POC: 'drag' on a node that is no box, row or col, or in another drag: not a drag");
        c->rep->ignored_props++;
        return;
    }
    record_set_press_kind(r, (uint8_t) (record_get_press_kind(r) | TIN_DRAG));
    ++c->rep->excluded;
}

/* `touch-action: none` claims the node's gesture strip back as a drag does, counted once a node; read only in a
 * document whose cover walk met the key (TREE_STRIP_CLAIM, tree_input_read()). @req UI-4 */
/* Out of line: inlined into tree_read(), it pushes look_collect() out of line there on every build. */
static __attribute__((noinline)) void tree_claim_read(ctx_t *context, tree_node_t *record, lumiv_t node)
{
    if (record_get_press_kind(record) & TIN_DRAG) return;
    lumiv_t touch = P(context, node, LUMIK_TOUCH_ACTION);
    if (!lumiv_is_str(touch) || lumiv_vocab(touch) != LUMIVV_NONE) return;
    record_set_press_kind(record, (uint8_t) (record_get_press_kind(record) | TIN_CLAIM));
    ++context->rep->excluded;
}

/* A record's `hit` as words; 0, logged and counted, where apply_hit() refuses it: no press answered, a zone stated. */
/* @cost O(pieces x pts^2) per node; as hit_compile */
static int tree_hit_words(ctx_t *c, const tree_node_t *r, lumiv_t node, lumiv_t drag_zone, int16_t *words)
{
    return hit_words_of(c, tree_answers(r), node, drag_zone, words);
}

/* `hit`, `hit-items` and `zone.pad` as apply_hit() and apply_zone() take them: a shape only on a record that answers
 * a press and states no zone; 3D items in place of a shape; refused, the record keeps its box. */
/* @cost O(pieces x pts^2) per node; as hit_compile */
static void tree_grab_read(ctx_t *c, tree_node_t *r, lumiv_t node)
{
    lumiv_t items = lumiv_get(node, LUMIK_HIT_ITEMS), hit = lumiv_get(node, LUMIK_HIT);
    lumiv_t zone = P(c, node, LUMIK_ZONE), drag_zone = lumiv_get(lumiv_get(node, LUMIK_DRAG), LUMIK_ZONE);
    lumiv_t pad = lumiv_ok(lumiv_get(zone, LUMIK_PAD)) ? lumiv_get(zone, LUMIK_PAD) : (record_get_press_kind(r) & TIN_DRAG) ? lumiv_get(drag_zone, LUMIK_PAD) : lumiv_none();
    bool on_items = (lumiv_is_str(items) || lumiv_is_arr(items)) && tree_answers(r);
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

/* A target's pad in px (zone_pad_of()): none around a shape, the stated one, else enough to grow its shorter side to 7 mm. */
static int32_t tree_grab_pad(const tree_node_t *r, int32_t floor)
{
    const tree_grab_t *grab = tree_grab(r);
    if (grab && (grab->words || (record_get_press_kind(r) & TIN_ITEMS))) return 0;
    if (grab && grab->pad >= 0) return grab->pad;
    if (r->kind == TK_TOGGLE) return 0;   /* controls: its object has no press listener of LumiLang's (press_answers()): its drawn area alone takes the press */
    return zone_pad_auto(r->w, r->h + 2 * tree_knob_reach(r), floor);
}

/* A record's box as it answers a press, and that box cut by every ancestor's (lv_obj_area_is_visible()); false when it or an ancestor is hidden or nothing of it is left. */
/* @cost O(depth) per call; depth <= LUMILANG_MAX_DEPTH */
static bool tree_press_box(const tree_node_t *r, lv_area_t *area, lv_area_t *seen)
{
    tree_area(r, area);
    lv_area_increase(area, 0, tree_knob_reach(r));
    *seen = *area;
    if (!tree_shown(r)) return false;
    for (const tree_node_t *above = tree_parent(r); above; above = tree_parent(above)) {
        lv_area_t cut;
        tree_area(above, &cut);
        if (!tree_shown(above) || !lv_area_intersect(seen, seen, &cut)) return false;
    }
    return true;
}

/* Whether p lands on what the record draws: `visible`, its box cut by its ancestors', and its hit shape or 3D items. */
/* @cost O(pieces x vertices) per record; as hit_test */
static bool tree_lands(const tree_node_t *record, zone_box_t visible, lv_point_t point)
{
    const tree_grab_t *grab = tree_grab(record);
    if (!zone_holds(visible, 0, point.x, point.y)) return false;
    if (record_get_press_kind(record) & TIN_ITEMS) return s_scene_hit && s_scene_hit(grab->items, point.x, point.y);
    return !grab || !grab->words || hit_test(grab->blob, record->w, record->h, point.x - record->x, point.y - record->y);
}

/* The record joins the candidates if its drawn area or its grab pad holds p (zone_consider()). */
/* @cost O(depth + pieces x vertices) per record; as tree_press_box and hit_test */
static void tree_consider(uint16_t at, lv_point_t p, int32_t floor)
{
    const tree_node_t *r = &s_tree.n[at];
    const tree_grab_t *grab = tree_grab(r);
    lv_area_t area, seen;
    if (!tree_press_box(r, &area, &seen)) return;
    zone_box_t visible = { seen.x1, seen.y1, seen.x2, seen.y2 };
    bool shaped = grab && (grab->words || (record_get_press_kind(r) & TIN_ITEMS));
    bool exact = tree_lands(r, visible, p);
    if (!exact && (shaped || !zone_holds(visible, tree_grab_pad(r, floor), p.x, p.y))) return;
    if (exact) s_tree_input.top = (int16_t) at;
    if (s_tree_input.n_candidates == ARB_MAX) s_tree_input.full = true;
    else s_tree_input.candidate[s_tree_input.n_candidates++] = (arb_t) { r, exact, (record_get_press_kind(r) & TIN_DRAG) || r->kind == TK_SLIDER };
}

/* The records' candidates of this press, arbitrated by lumilang_zone.inc's one rule (arb_pick). */
/* @cost O(cands x cands x depth) per press; as arb_pick */
static const arb_t *tree_pick(lv_point_t p, bool exact, int drag, const tree_node_t *except)
{
    return arb_pick(s_tree_input.candidate, s_tree_input.n_candidates, &TREE_RECORDS, p.x, p.y, exact, drag, except);
}

/* The record a press at `p` goes to (zone_shift()). Drawn areas first: the nearest centre among the topmost one's kind
 * (tap or drag) owns it; else the nearest grab pad, the press moved into its box by *shift. *under: the drag drawn
 * under a tap owner, which a moving press is handed to; -1 none. Past ARB_MAX the topmost drawn area has it. */
/* @cost O(nodes x depth + cands x cands x depth) per press; as tree_consider over every record, then arb_pick */
static int tree_hit(lv_point_t p, lv_point_t *shift, int *under)
{
    int32_t floor = mm_milli_px(7000);
    s_tree_input.n_candidates = 0;
    s_tree_input.full = false;
    s_tree_input.top = -1;
    *shift = (lv_point_t) { 0, 0 };
    *under = -1;
    for (uint16_t record = tree_modal(); record != TREE_NONE; record = tree_after(record))   /* as drawn: the last that holds p is the topmost; layers: from the topmost layer's scrim */
        if (!tree_repeat_consider(record, p, floor) && tree_answers(&s_tree.n[record])) tree_consider(record, p, floor);   /* repeat: a TK_REPEAT's candidates are its instances near p */
    if (s_tree_input.full) {
        LUMILOG(W, 203, "tree POC: more than %d targets under one press: the topmost drawn one has it", ARB_MAX);
        s_tree_input.refused++;
        return s_tree_input.top;
    }
    const arb_t *own = s_tree_input.top >= 0 ? tree_pick(p, true, (record_get_press_kind(&s_tree.n[s_tree_input.top]) & TIN_DRAG) || s_tree.n[s_tree_input.top].kind == TK_SLIDER, NULL)
                                             : tree_pick(p, false, -1, NULL);
    if (!own) return -1;
    if (s_tree_input.top < 0) {
        lv_area_t area, seen;
        tree_press_box(own->ref, &area, &seen);
        int32_t x = p.x, y = p.y;
        zone_clamp((zone_box_t) { area.x1, area.y1, area.x2, area.y2 }, &x, &y);
        *shift = (lv_point_t) { x - p.x, y - p.y };
    } else if (!own->drag) {
        const arb_t *drag = tree_pick(p, true, 1, own->ref);
        if (drag) *under = tree_candidate_record(drag);
    }
    return tree_candidate_record(own);
}

/* The topmost record a press at `point` lands on (tree_lands()) whose flags hold `flags` or whose press_kind holds
 * `kinds`: a scroller, or a gesture strip claimed back; -1 none. */
/* @cost O(nodes x (depth + pieces x vertices)) per call; as tree_press_box and tree_lands over every record */
static int tree_topmost_at(lv_point_t point, uint8_t flags, uint8_t kinds)
{
    int found = -1;
    for (uint16_t at = tree_modal(); at != TREE_NONE; at = tree_after(at)) {   /* as drawn: the last is the topmost; layers: none under the topmost layer */
        const tree_node_t *record = &s_tree.n[at];
        lv_area_t area, seen;
        if (((record->flags & flags) || (record_get_press_kind(record) & kinds)) && tree_press_box(record, &area, &seen)
            && tree_lands(record, (zone_box_t) { seen.x1, seen.y1, seen.x2, seen.y2 }, point))
            found = at;
    }
    return found;
}

/* @cost O(trees + nodes x (depth + pieces x vertices)) per call; as tree_drawing and tree_topmost_at */
bool lumilang_strip_claimed(int32_t x, int32_t y)
{
    tree_t *tree = tree_drawing(lv_screen_active());
    if (!tree) return false;
    tree_t *was = tree_enter(tree);
    bool claimed = tree_topmost_at((lv_point_t) { x, y }, 0, TIN_DRAG | TIN_CLAIM) >= 0;
    tree_leave(was);
    return claimed;
}
