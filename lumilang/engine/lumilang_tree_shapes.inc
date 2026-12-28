/* POC, not for merge. The record path's shape kinds and repeats. A `line` or a `polygon` the layout places is drawn by
 * the object path's line code (lumilang_line_*.inc: one line_draw_t with no object), which asks the record for its
 * box. An `arc` is drawn by lumilang_arc.inc's own ring code from a ring kept beside the record and its reading. A
 * `repeat` under a record adds its children once per instance through the object path's own walk; the instance a
 * run of records was built in is kept for their reads. Included after lumilang_tree_paint.inc. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

#ifdef TREE_SHAPES_TYPES
/* The `repeat` instance records first..end-1 were built in, packed as a patch entry packs it (lumip_repeat_pack()); a nested
 * instance's run is listed before the run that holds it, as it was built. A run built for one item of an `each` in
 * place is listed the same way: `packed` is tree_row_pack() of the item's index, its low 16 bits clear (which no repeat
 * instance packs to: its total is in the second byte), and the list is the parent of the run's first record. */
typedef struct { uint16_t first, end; int32_t packed; } tree_frame_t;

LUMIV_INLINE int32_t tree_row_pack(int item) { return (int32_t) (item + 1) << 16; }
/* The item a run's `packed` names; -1 for a repeat instance's. */
LUMIV_INLINE int tree_row_item(int32_t packed) { return packed > 0 && !(packed & 0xFFFF) ? (packed >> 16) - 1 : -1; }

typedef struct {
    tree_frame_t *frame;
    uint16_t frames, frames_cap;
    uint16_t unsorted;   /* 1 + the first frame noted out of order (its run starts before the last one's ends: a nested run's holder); 0: every run starts at or past the one before's end */
    uint16_t repeats;    /* the TK_REPEAT records (lumilang_tree_repeat.inc); 0 until C1 */
} tree_shapes_t;

/* A recolour over a subtree, as a layer's recolor is: nothing at alpha 0. */
typedef struct { lv_color_t color; lv_opa_t opa; } tree_recolor_t;

/* What only an arc record has, outside the record: its ring (lumilang_arc.inc's), its track and sweep colours, and
 * whether it shows no value yet (lv_arc's unset sweep). Its value and range are its reading (tree_reading_t); while
 * that value sweeps to a new reading (the value role, SPEC section 9) `behind` is how far the drawn value still is
 * from it, 0 at rest. */
LUMILANG_UNPADDED_BEGIN
typedef struct {
    arc_shape_t shape;
    struct tree_s *tree;   /* whose record it is: its sweep's frames run outside every tree */
    int32_t behind;
    uint16_t record;
    lv_color_t track, sweep;
    bool unset;
    bool dark;             /* its last read found it in a hidden part: what it reads next lands, as a part shown is drawn as built */
    uint8_t unused[2];
} tree_arc_t;
LUMILANG_UNPADDED_END
#else

#define s_tree_shapes (s_tree.shapes)   /* the entered tree's */

/* -------------------------------------------------------------------------------------------------- hosted lines -- */

/* lv_obj_get_coords() of a line with no object: its record's box, in the tree that hosts it. lumilang_line_frame.inc
 * asks from a patch, an expression's frame and the draw, outside every tree. */
/* @cost O(scenes x flows) per call, for a line no record hosts; as scene_flow_group */
static void tree_line_box(const line_draw_t *line, lv_area_t *box)
{
    const shapes_t *scene = line->tree ? NULL : s_tree_scene.flow_group(line);
    if (scene) {   /* a scene's flow line: its group's box */
        group_coords(scene, box, NULL);
        return;
    }
    tree_t *was;
    const tree_node_t *r = tree_enter_host(line->tree, line->record, &was);
    *box = (lv_area_t) { 0, 0, -1, -1 };
    if (r) tree_area(r, box);
    tree_leave(was);
}

/* motion: lv_obj_invalidate_area() of a line with no object, for the dots of its flow: `area` of the screen repainted
 * where the record is shown, the copies it lies in stale; NULL: all its record paints (lv_obj_invalidate()). */
/* @cost O(depth + areas x areas) per call, and O(scenes x flows) for a line no record hosts; as tree_invalidate, tree_inv and scene_flow_group; depth <= LUMILANG_MAX_DEPTH */
static void tree_line_repaint(const line_draw_t *line, const lv_area_t *area)
{
    const shapes_t *scene = line->tree ? NULL : s_tree_scene.flow_group(line);
    if (scene) {   /* a scene's flow line: its group repaints there */
        lv_area_t box;
        if (!area) group_coords(scene, &box, NULL);
        tree_group_invalidate(scene, area ? area : &box);
        return;
    }
    tree_t *was;
    const tree_node_t *record = tree_enter_host(line->tree, line->record, &was);
    bool shown = record && tree_shown_up((uint16_t) (record - s_tree.n));
    if (shown && !area) {
        tree_invalidate(record, line_ext_draw(line));
    } else if (shown) {
        s_tree_inv_at = (uint16_t) (record - s_tree.n);   /* the area's record, as tree_invalidate() hands it */
        s_tree_compose.copy_touch(s_tree_inv_at);
        tree_inv(area);
    }
    tree_leave(was);
}

/* motion: the flows of the lines in record `at`'s subtree stopped, and with `restart` started over from their first
 * phase at the magnitude each keeps; a group reading `tick` stops its frames and with `restart` starts them again;
 * whether one runs. A part inside that is hidden is built again at its own show. */
/* @cost O(nodes x log hosts) per flip; nodes = the record's subtree, each once, as tree_line_of; bounded: the recursion is the subtree's depth, <= LUMILANG_MAX_DEPTH */
static bool tree_flows_restart(uint16_t at, bool restart)
{
    bool runs = false;
    line_draw_t *line = tree_line_of(at);
    if (line && line->flow_active) {
        uint32_t loop = restart && line->x->flow_mag ? lumilang_motion_flow_loop_ms(lumilang_theme_cfg()->display, line->x->flow_mag) : 0;
        line_flow_retime(line, 0, false);
        line_flow_retime(line, loop, false);
        runs = loop != 0;
    }
    shapes_t *group = (s_tree.n[at].bound & TREE_RUNS) && s_tree.n[at].kind == TK_SHAPES ? tree_group_of(at) : NULL;   /* a `tick` marked it (tree_runs_mark()) */
    if (group && group->tick) {
        lv_anim_delete(group, shapes_frame_cb);
        if (restart) anim_every_frame(group, shapes_frame_cb);
        runs |= restart;
    }
    for (uint16_t child = s_tree.n[at].first; child != TREE_NONE; child = s_tree.n[child].next) {
        tree_node_t *part = &s_tree.n[child];
        bool hidden = !tree_shown(part);
        if (hidden && tree_built(part)) part->bound |= TREE_RUNS;
        runs |= tree_flows_restart(child, restart && !hidden);
    }
    return runs;
}

/* motion: record `at` hid or showed again where it was built. A part whose build started a flow or a `tick` (TREE_RUNS) is torn
 * down by the object path as it hides and built again as it shows (gate_park() parks no gate whose build started an
 * animation): what of that the glass shows is its flows stopping and starting over, and the build's verdict again. */
/* @cost O(nodes x log hosts) per flip; as tree_flows_restart */
static void tree_flows_gate(uint16_t at)
{
    if (!LUMILANG_SHAPES) return;   /* the part is left out */
    tree_node_t *gate = &s_tree.n[at];
    if (!(gate->bound & TREE_RUNS)) return;
    bool shows = tree_shown(gate);
    if (!tree_flows_restart(at, shows) && shows) gate->bound &= (uint16_t) ~TREE_RUNS;
}

/* Record `at`'s line into `layer`, whose clip is the record's box grown by the line's reach: laid out where the box
 * moved and drawn by line_draw_in(), under the recolour the looks over it lay on the layer, faded as the record is.
 * A `clip` lives on the parent box, a record (compose). */
/* @cost O(hosts + pts x rows x w) per draw; as tree_line_of and line_draw_in */
/* @lv-obj-del DC1 line_draw_cb,line_fill_clip_of,line_draw_of: lv_obj_get_coords*2 lv_obj_get_parent lv_obj_check_type -> tree_draw_line */
static void tree_draw_line(lv_layer_t *layer, uint16_t at, lv_color32_t recolor)
{
    line_draw_t *line = tree_line_of(at);
    if (!line) return;
    const tree_node_t *r = &s_tree.n[at];
    lv_area_t box, clip_area;
    const lv_area_t *clip_rect = NULL;
    tree_area(r, &box);
    int32_t clip_r = s_tree_compose.clip_of(r->parent, &clip_area, &clip_rect);   /* compose: a record parent's `clip` */
    lv_color32_t recolor_was = layer->recolor;
    layer->recolor = recolor;
    /* line_draw_in() strokes at the opacity given: the layer's, faded by the record's own looks */
    bool drew = line_draw_in(line, layer, &box, tlook_layer_opa(layer, r), clip_r, clip_rect);
    layer->recolor = recolor_was;
    if (!drew) return;
    if (s_raster_scratch.refused_line) line_fill_refused(lumiv_at_scope(s_tree.doc, r->node, r->scope));
    rast_release();
}

/* --------------------------------------------------------------------------------------------------------- arcs -- */

static lv_color_t tree_recolored(lv_color_t c, tree_recolor_t rc)
{
    return rc.opa ? lv_color_mix(rc.color, c, rc.opa) : c;   /* normal_apply_layer_recolor() */
}

/* Record `at`'s ring into `layer` in `box` (tree_arc_shape()), drawn by arc_draw_in() in its colours under the looks' recolour and fade, the knob in the foreground. */
/* @cost O(hosts + readings + depth x tracks) per draw; as tree_host_of, tree_reading_of and tlook_fade; the strokes are rows of cover (arc_stroke()) */
static void tree_draw_arc(lv_layer_t *layer, uint16_t at, const lv_area_t *box, tree_recolor_t rc)
{
    const tree_arc_t *block = tree_host_of(at);
    const tree_reading_t *reading = tree_reading_of(at);
    const tree_node_t *r = &s_tree.n[at];
    if (!block || !reading) return;
    arc_shape_t arc = tree_arc_shape(block, reading);
    lv_point_t centre;
    int32_t padding = record_get_padding(r), radius = arc_centre_in(box, padding, padding, padding, padding, &centre);
    if (radius <= 0) return;   /* an arc with no room draws nothing, its knob neither */
    lv_opa_t fade = tlook_fade(r, LV_OPA_COVER);
    lv_color_t color[3] = { tree_recolored(block->track, rc), tree_recolored(block->sweep, rc), tree_recolored(token_by_id(LUMIVV_FG), rc) };
    lv_opa_t opa[3] = { fade, fade, s_tree.fades ? (lv_opa_t) tlook_opa_under(r) : LV_OPA_COVER };   /* the knob takes the opacity over it unmixed, its strokes mix their own with it */
    arc_draw_in(&arc, layer, centre, radius, color, opa);
}

/* ------------------------------------------------------------------------------------------------------ repeats -- */

/* One more run of records first..end-1, packed as `packed`; the runs stay in record order while each starts at or past
 * the end of the one before (a build and a first show add records at the end), which tree_frame_find() searches.
 * False: no memory. */
static bool tree_frame_add(uint16_t first, uint16_t end, int32_t packed)
{
    uint16_t before = s_tree_shapes.frames;
    if (s_tree_shapes.unsorted > before) s_tree_shapes.unsorted = 0;   /* the run out of order went with a trial (tree_trial_close) */
    tree_frame_t *frame = tree_block_add(&s_tree_shapes.frame, &s_tree_shapes.frames, &s_tree_shapes.frames_cap, sizeof *frame);
    if (!frame) return false;
    *frame = (tree_frame_t) { first, end, packed };
    if (before && !s_tree_shapes.unsorted && first < s_tree_shapes.frame[before - 1].end) s_tree_shapes.unsorted = (uint16_t) (before + 1u);
    return true;
}

/* Records first..end-1 were built in the `repeat` instance `c` holds: kept for their later reads. False: no memory. */
static bool tree_frame_note(const ctx_t *c, uint16_t first, uint16_t end)
{
    return tree_frame_add(first, end, lumip_repeat_pack(c->repeat_i, c->repeat_total, c->repeat_binding.h));
}

/* Records first..end-1 were built for item `row` of the list their first record is a child of. False: no memory. */
static bool tree_row_note(uint16_t first, uint16_t end, int row) { return tree_frame_add(first, end, tree_row_pack(row)); }

/* The first run in the list that holds record `at`, NULL for none. Runs in record order (no nested run noted, the
 * build's order: SPEC lets no repeat nest outside a group) hold `at` in at most one, found by halving; a list with a run
 * out of order is walked from its start, as it was noted, so a nested run is found before its holder. */
/* @cost O(frames) per call; frames <= TREE_MAX, walked only on a tree that noted a run out of order, else halved: O(log frames) */
static const tree_frame_t *tree_frame_find(uint16_t at)
{
    uint16_t frames = s_tree_shapes.frames;
    if (s_tree_shapes.unsorted && s_tree_shapes.unsorted <= frames) {
        for (uint16_t index = 0; index < frames; index++)
            if (at >= s_tree_shapes.frame[index].first && at < s_tree_shapes.frame[index].end) return &s_tree_shapes.frame[index];
        return NULL;
    }
    uint16_t low = 0, high = frames;   /* the runs before `low` start at or before `at`; those from `high` after it */
    while (low < high) {
        uint16_t mid = (uint16_t) ((low + high) / 2u);
        if (s_tree_shapes.frame[mid].first <= at) low = (uint16_t) (mid + 1u);
        else high = mid;
    }
    const tree_frame_t *frame = low ? &s_tree_shapes.frame[low - 1] : NULL;
    return frame && at < frame->end ? frame : NULL;
}

/* Whether record `at` is a list's row parked, hidden whatever it reads: a row of a list in place past its array's end
 * (TREE_ROW_PARKED), or a slot of a list realised as it scrolls past its window. Its slot is its run's place after the
 * first row's run (slot k's is frame0 + k), found in O(log runs): a list of any length asks this of every row. */
/* @cost O(LUMILANG_VIRT_MAX + log frames) per call; as tree_virt_of and tree_frame_find */
static bool tree_parked(uint16_t at)
{
    if (s_tree.n[at].bound & TREE_ROW_PARKED) return true;
    uint16_t list = s_tree.n[at].parent;
    const tree_virt_t *v = list != TREE_NONE ? tree_virt_of(list) : NULL;
    if (!v) return false;
    const tree_frame_t *row = tree_frame_find(at), *first = tree_frame_find(s_tree.n[list].first);
    return row && first && (row - first + v->slots) % v->slots >= v->pub.real_n;
}

/* The item a run of an `each` in place was built for put into `c` as its scope, as build_each_in_place() has it: the
 * list's array read again in the state `c` holds, in the list's own scope; `at` is the record being read, whose scope is
 * read in again after. An item the array no longer has leaves no scope: the list's patch has failed by then. */
/* Item `at` of the array `items`, onward from the one read last in `c` when it is this array and not past it. */
/* @cost O(at - last) per call, O(at) from the front; a pass in row order walks the array once; bounded: at < LUMILANG_EACH_ITEMS */
static lumiv_t tree_row_item_at(ctx_t *c, lumiv_t items, int at)
{
    int from = 0;
    uint16_t item = 0;
    if (c->row_item && c->row_list == items.h && c->row_doc == items.d && c->row_at <= at) item = c->row_item, from = c->row_at;
    else item = luminode_first(items.d, items.h);
    for (; from < at && item; from++) item = luminode_next(items.d, item);
    c->row_doc = items.d;
    c->row_list = items.h;
    c->row_item = item;
    c->row_at = (uint16_t) at;
    return lumiv_in(items, item);
}

/* @cost O(items) per call, O(1) for the row after the last one entered; as tree_row_item_at */
static void tree_row_enter(ctx_t *c, const tree_frame_t *frame, uint16_t at)
{
    const tree_node_t *list = &s_tree.n[s_tree.n[frame->first].parent];
    scope_read_in(c, list->scope);
    lumiv_t items = bound(c, lumiv_get_out(lumiv_at_scope(c->doc, list->node, list->scope), LUMIK_EACH));
    scope_read_in(c, s_tree.n[at].scope);
    c->scope_idx = tree_row_item(frame->packed);
    c->scope = lumiv_is_arr(items) ? tree_row_item_at(c, items, c->scope_idx) : lumiv_none();
}

/* The `repeat` instance record `at` was built in put into `c` (none outside one; of nested instances the innermost,
 * listed first), or the item of the `each` in place it was built for as `c`'s scope (none outside one); what
 * repeat_scope_swap() takes to leave the instance. The scope stays until the next record is entered. */
/* @cost O(frames + items) per call; as tree_frame_find (O(log frames) on a tree with its runs in order); bounded: tree_row_enter runs once, for the one run that holds the record */
static repeat_scope_t tree_frame_enter(ctx_t *c, uint16_t at)
{
    c->scope = lumiv_none();
    const tree_frame_t *frame = tree_frame_find(at);
    if (frame && tree_row_item(frame->packed) < 0) return repeat_enter_packed(frame->packed, c);
    if (frame) tree_row_enter(c, frame, at);
    return repeat_enter_packed(0, c);
}

/* tree_add() and tree_add_repeat() call tree_add_child() and it calls them: it reaches them by this table, set below them. */
typedef struct {
    int (*add)(ctx_t *c, lumiv_t node, uint16_t parent, int pkind);                  /* tree_add() */
    bool (*repeat)(ctx_t *c, lumiv_t rep, uint16_t at, int kind, uint16_t *last);    /* tree_add_repeat() */
} tree_add_hooks_t;
static const tree_add_hooks_t s_tree_add;

/* How far the lists a subtree's read adds to had come. */
static tree_mark_t tree_mark(void)
{
    return (tree_mark_t) { s_tree.count, s_tree.n_lay, s_tree_kinds.readings, s_tree.n_icons };
}

/* All a trial read past `mark` let go of: the records, their layout blocks and readings, the icons and inline pictures
 * held, the link slots of the records. */
/* @cost O(icons + blocks x masks + slots) per cut; as image_block_release and tree_slots_cut */
static void tree_trial_cut(const tree_mark_t *mark)
{
    tree_slots_cut(mark->count);
    for (uint16_t held = mark->icons; held < s_tree.n_icons; held++) icon_release(s_tree.icons[held]);
    tree_blocks_close(mark->count);
    s_tree.n_icons = mark->icons;
    s_tree_kinds.readings = mark->readings;
    s_tree.n_lay = mark->lay;
    s_tree.count = mark->count;
}

/* The trial tree_add() made of a hidden node closed: all it added goes but the record and its own layout block, which
 * a parent's layout asks of a child: the records under it, their readings and repeat runs, the icons and inline pictures held.
 * The record is unread (TREE_UNBUILT) until it first shows. */
/* @cost O(icons + blocks x masks) per hidden node; as tree_trial_cut */
static void tree_trial_close(void)
{
    tree_node_t *r = &s_tree.n[s_tree_tried.record - 1u];
    tree_mark_t mark = s_tree_tried.mark;   /* its count is the record's own end: the trial began past it */
    mark.lay = (uint16_t) LV_MAX(record_get_layout(r), mark.lay);
    s_tree_tried.record = s_tree_tried.dropped = 0;
    record_set_picture(r, NULL);   /* ahead of the cut, which keeps what a record before the mark shows */
    tree_trial_cut(&mark);
    s_tree_shapes.frames = s_tree_tried.frames;
    r->first = TREE_NONE;
    r->flags = s_tree_tried.flags;
    r->bound = TREE_UNBUILT;
    s_tree.unbuilt = true;
}

/* One child of record `at` added as a record (a `repeat` child's children once per instance), linked after *last; in
 * a trial read and let go of at once, so a trial holds its subtree's depth in records and not its size. False: it
 * refused the build. */
/* @cost O(count x nodes x classes x items x keys) per child; as tree_add, tree_add_repeat, tree_trial_cut and tree_trial_close */
static bool tree_add_child(ctx_t *c, lumiv_t child, uint16_t at, int kind, uint16_t *last)
{
    if (lumiv_vocab(lumiv_get_out(child, LUMIK_TYPE)) == LUMIVV_REPEAT) {
        s_tree_depth++;   /* a repeat is a level of LUMILANG_MAX_DEPTH, as lumilangcheck counts it */
        bool copied = s_tree_add.repeat(c, child, at, kind, last);
        s_tree_depth--;
        return copied;
    }
    tree_mark_t mark = tree_mark();
    int added = s_tree_add.add(c, child, at, kind);
    if (added < 0) return false;
    if (s_tree_trial) {   /* its repeat runs stay to the close: a row's check counts them */
        s_tree_tried.dropped = (uint16_t) (s_tree_tried.dropped + s_tree.count - mark.count);
        tree_trial_cut(&mark);
        return true;
    }
    if (s_tree_tried.record == added + 1) {
        uint16_t param = s_tree.n[added].bound & TREE_READS_PARAM;   /* what its `hidden` and the trial read */
        tree_trial_close();
        s_tree.n[added].bound |= param;
    }
    if (*last == TREE_NONE) s_tree.n[at].first = (uint16_t) added;
    else s_tree.n[*last].next = (uint16_t) added;
    *last = (uint16_t) added;
    return true;
}

/* A `repeat` child of record `at`: its children added as records under `at` once per instance, each instance's i,
 * total and binding swapped into `c` as build_repeat() has it and noted for the records' later reads; for a repeat of
 * component instances each child is read in the copy scope the component copy made, as build_copies() reads it. The chain of
 * `at`'s children continues from *last. False: a child refused the build, or no memory to note an instance. */
/* @cost O(count x nodes x classes x items x keys) per repeat; count <= 255 (LUMILANG_REPEAT_MAX_COUNT), as tree_add_child; bounded: each child goes through tree_add_child once per instance, whose recursion into tree_add the nodes factor counts */
static bool tree_add_repeat(ctx_t *c, lumiv_t rep, uint16_t at, int kind, uint16_t *last)
{
    lumiv_t kids = repeat_copy_children(c, rep, 0);
    if (lumiv_ok(kids)) {
        for (int32_t index = 0; lumiv_ok(kids); kids = repeat_copy_children(c, rep, ++index))
            LEVEL_FOREACH(child, kids) if (!tree_add_child(c, child, at, kind, last)) return false;
        return true;
    }
    repeat_walk_t walk;
    lumiv_t child = repeat_first(c, rep, &walk);
    while (lumiv_ok(child)) {
        uint16_t first = s_tree.count;
        if (!tree_add_child(c, child, at, kind, last) || !tree_frame_note(c, first, s_tree.count)) {
            c->repeat_path = walk.outer;   /* the walk left as repeat_next() leaves it at its end */
            repeat_scope_swap(c, &walk.rs);
            return false;
        }
        child = repeat_next(c, &walk, child);
    }
    return true;
}
#endif

