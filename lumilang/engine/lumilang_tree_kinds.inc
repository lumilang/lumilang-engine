/* POC, not for merge. The record path, kinds that are more than a box. A shapes group is hosted by a record and has no
 * object: lumilang_shapes.inc builds, lays out, updates and draws it as on the object path, and what that code asks its
 * object (boxes, inherited text style, an area to repaint) the record answers here. A bar and a slider keep value and
 * range beside the record, read by the object path's range and reading functions. Included by lumilang_tree.inc. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

#ifdef TREE_KINDS_TYPES
/* What a shapes, line or polygon record has outside the record: its group, or (shapes track) its line_draw_t, told
 * apart by `kind`. In record order. */
typedef struct {
    uint16_t record;
    uint8_t kind;   /* TK_* of the record */
    union { shapes_t *group; void *hosted; };
} tree_host_t;

/* What only a bar or a slider record has, outside the record: its value and range on the bound grid (steps of
 * 2^-shift of the document's unit): min <= max, `reversed` a range given high to low. In
 * record order. */
typedef struct {
    uint16_t record;
    uint8_t shift;
    bool reversed;
    int32_t value, min, max;
    uint8_t ease;         /* 1 + the ease slot its value sweeps on (ease_slot_of()); 0: no `ease`, or no slot was free and it snaps */
} tree_reading_t;

typedef struct {
    tree_host_t *host;
    uint16_t count, cap;
    tree_reading_t *reading;
    uint16_t readings, readings_cap;
    uint16_t building;   /* 1 + the record whose group is being built, which host[] does not hold yet; 0 none */
    bool drawing;        /* a group is laid out inside a draw: what its layout moved is in the pass being drawn */
    bool framing;        /* the owned refresh is reading its groups again: their areas go to its own list */
} tree_kinds_t;
#else

/* ------------------------------------------------------------------------------------------------ hosted groups -- */

#define s_tree_kinds (s_tree.kinds)   /* the entered tree's */

/* What a hosted group that is a 3D scene asks of lumilang_scene3d.inc, which comes after every part; lumilang.c fills the
 * table. Each answers false (NULL) for a group or a line that is no scene's. @req CI-31 */
typedef struct {
    bool (*draw)(shapes_t *group, lv_layer_t *layer, const lv_area_t *content);   /* scene_record_draw(); no layer: laid out only */
    bool (*patch)(shapes_t *group, lumiv_t state);               /* scene_record_patch() */
    bool (*free)(shapes_t *group);                            /* scene_record_free() */
    bool (*owns)(const shapes_t *group);                      /* scene_record_owns() */
    const shapes_t *(*flow_group)(const line_draw_t *line);   /* scene_flow_group(): the scene a flow line is drawn in */
} tree_scene_hooks_t;
static const tree_scene_hooks_t s_tree_scene;

/* The entry for `record` in a list of `count` side blocks kept in record order, each `stride` bytes and beginning
 * with its record's index; -1 for none. The hosted groups and lines, the readings and the repeat frames share it. */
/* @cost O(count) per call; count <= TREE_MAX; bounded: a binary search, log count steps */
static int tree_side_of(const void *list, size_t stride, uint16_t count, uint16_t record)
{
    for (uint16_t low = 0, high = count; low < high;) {
        uint16_t middle = (uint16_t) ((low + high) / 2u);
        uint16_t at = *(const uint16_t *) ((const char *) list + middle * stride);
        if (at == record) return middle;
        if (at < record) low = (uint16_t) (middle + 1u);
        else high = middle;
    }
    return -1;
}

/* The entry at `here` and the one before it trade places. */
/* @cost O(stride) per call; stride <= 24 B */
static void tree_side_swap(char *here, size_t stride)
{
    char *before = here - stride;
    for (size_t byte = 0; byte < stride; byte++) {
        char kept = here[byte];
        here[byte] = before[byte];
        before[byte] = kept;
    }
}

/* The last entry of such a list moved down to its place in record order, and where that is: a record that first shows
 * after the build (tree_show), or takes a shadow at a patch, has its own entry added after those of later records. */
/* @cost O(count x stride) per call; count <= TREE_MAX, the entries after its place moved up one; stride <= 24 B */
static uint16_t tree_side_place(void *list, size_t stride, uint16_t count)
{
    uint16_t slot = count;
    for (; slot > 1; slot--) {
        char *here = (char *) list + (slot - 1u) * stride, *before = here - stride;
        if (*(const uint16_t *) before <= *(const uint16_t *) here) break;
        for (size_t byte = 0; byte < stride; byte++) {
            char kept = here[byte];
            here[byte] = before[byte];
            before[byte] = kept;
        }
    }
    return (uint16_t) (slot - 1u);
}

/* What record `record` hosts: its group, its line, its arc; NULL for none. */
/* @cost O(hosts) per call; as tree_side_of; hosts = the document's hosted groups and lines, <= TREE_MAX */
static void *tree_host_of(uint16_t record)
{
    int at = tree_side_of(s_tree_kinds.host, sizeof s_tree_kinds.host[0], s_tree_kinds.count, record);
    return at < 0 ? NULL : s_tree_kinds.host[at].hosted;
}

/* @cost O(hosts) per call; as tree_host_of; bounded: a binary search, log hosts steps */
static shapes_t *tree_group_of(uint16_t record)
{
    return s_tree.n[record].kind == TK_SHAPES ? tree_host_of(record) : NULL;
}

/* `hosted` kept beside record `at` (a group, a line), the list doubled as it fills. False: no memory for one more. */
static bool tree_host_add(uint16_t at, uint8_t kind, void *hosted)
{
    tree_host_t *host = tree_block_add(&s_tree_kinds.host, &s_tree_kinds.count, &s_tree_kinds.cap, sizeof *host);
    if (host) *host = (tree_host_t) { .record = at, .kind = kind, .hosted = hosted };
    return host != NULL;
}

/* The record a hosted block (a group, a line, a field) keeps as its host, `record` of the tree numbered `number`, with
 * that tree entered: a tree's cut frees the block before the tree goes. Number 0: not hosted yet, so the one entered
 * again and, while a group is built, the record it is built for; lumilang_shapes.inc asks a group's questions from LVGL's
 * refresh start and an ease's frame too, outside every tree. The tree entered before goes to `was`. */
/* @cost O(trees) per call; as tree_numbered */
static const tree_node_t *tree_enter_host(uint8_t number, uint16_t record, tree_t **was)
{
    tree_t *tree = tree_numbered(number);
    *was = tree_enter(tree ? tree : s_tree_now);
    if (tree) return &s_tree.n[record];
    return s_tree_kinds.building ? &s_tree.n[s_tree_kinds.building - 1] : NULL;
}

/* A hosted group's box: its record `r`'s, and that inside its padding and a scroller's lane. */
/* @lv-obj-del FH1 tree_group_coords_in.arm: lv_obj_get_content_coords lv_obj_get_coords -> none */
static void tree_group_coords_in(const tree_node_t *r, lv_area_t *outer, lv_area_t *content)
{
    lv_area_t box = { 0, 0, -1, -1 };
    if (r) tree_area(r, &box);
    if (outer) *outer = box;
    int32_t padding = r ? record_get_padding(r) : 0;
    if (content) *content = (lv_area_t) { box.x1 + padding, box.y1 + padding, box.x2 - (r ? record_get_side_padding(r, 1) : 0), box.y2 - (r ? record_get_side_padding(r, 2) : 0) };   /* a scroller's lane narrows it */
}

/* A hosted group's repaint: the area cut by its record's box, grown by its `overflow` (`reach`), and every ancestor's, nothing while one
 * of them is hidden or while the group is being drawn. Into the owned refresh's list only from that refresh's own
 * frame step; anywhere else (a patch, LVGL's own refresh start) into LVGL's list, which a refresh by LVGL
 * draws and an owned refresh collects. */
/* @cost O(depth + areas x areas) per call; as tree_cut_up and tree_inv; depth <= LUMILANG_MAX_DEPTH */
/* @lv-obj-del FH1 tree_group_invalidate_in.arm: lv_obj_invalidate_area -> none */
static void tree_group_invalidate_in(const tree_node_t *r, const lv_area_t *area, int32_t reach)
{
    if (s_tree_kinds.drawing) return;
    if (!r || !tree_shown(r)) return;
    lv_area_t box, cut = *area;
    tree_area(r, &box);
    lv_area_increase(&box, reach, reach);
    if (!line_area_clip(&cut, &box) || !tree_cut_up(tree_parent(r), &cut)) return;
    s_tree_compose.copy_touch((uint16_t) (r - s_tree.n));   /* compose: the copies holding the group are stale */
    if (s_tree_kinds.framing) tree_inv(&cut);
    else surface_dirty(&cut);
}

/* @cost O(trees) per call; as tree_enter_host, the group's tree entered for tree_group_coords_in */
static LUMILANG_NOCLONE void tree_group_coords(const shapes_t *group, lv_area_t *outer, lv_area_t *content)
{
    tree_t *was;
    tree_group_coords_in(tree_enter_host(group->tree, group->record, &was), outer, content);
    tree_leave(was);
}

/* @cost O(trees + depth + areas x areas) per call; as tree_enter_host, then tree_group_invalidate_in in the group's tree */
static void tree_group_invalidate(const shapes_t *group, const lv_area_t *area)
{
    tree_t *was;
    tree_group_invalidate_in(tree_enter_host(group->tree, group->record, &was), area, group->reach);
    tree_leave(was);
}

/* The text font and colour a hosted group's texts inherit: its record's. */
/* @cost O(trees + depth) per call; as tree_enter_host and tree_font */
static const lv_font_t *tree_group_font(const shapes_t *group)
{
    tree_t *was;
    const lv_font_t *answer = tree_font(tree_enter_host(group->tree, group->record, &was));
    tree_leave(was);
    return answer;
}

/* @cost O(trees) per call; as tree_leave */
static lv_color_t tree_group_color(const shapes_t *group)
{
    tree_t *was;
    const tree_node_t *r = tree_enter_host(group->tree, group->record, &was);
    lv_color_t answer = r ? record_get_color(r) : s_tree.color;
    tree_leave(was);
    return answer;
}

/* motion: an animation started under record `at` (a flow, a group reading `tick`): no part above it is kept hidden,
 * each stops its animations as it hides and starts them as it shows (tree_flows_gate()). */
/* @cost O(depth) per call; depth <= LUMILANG_MAX_DEPTH */
static void tree_runs_mark(uint16_t at)
{
    for (uint16_t up = at; up != TREE_NONE; up = s_tree.n[up].parent) s_tree.n[up].bound |= TREE_RUNS;
}

/* Record `at`'s group, just added, read again every frame where it reads `tick`. It is the list's last entry: a part first
 * shown by a patch is not yet in record order, which tree_group_of() searches. */
/* @cost O(depth) per build; as tree_runs_mark */
static void tree_group_runs(uint16_t at)
{
    const tree_host_t *host = s_tree_kinds.count ? &s_tree_kinds.host[s_tree_kinds.count - 1u] : NULL;
    if (!host || host->record != at || !host->group->tick) return;
    anim_every_frame(host->group, shapes_frame_cb);
    tree_runs_mark(at);
}

/* Record `at`'s group, built by shapes_make() with no object, so with no event and no patch entry of its own: the tree
 * draws, patches, moves and frees it; a group with a `camera` built by lumilang_scene3d.inc with no object, its host group
 * kept here, which reads the state as its patch entry does. False: no room to keep the group. */
/* @cost O(shapes x (pts x count x instr + ptx x len) + binds x (texts + instr)) per build; as shapes_make, a scene as s3_build */
static bool tree_group_build(ctx_t *c, uint16_t at, lumiv_t node)
{
    if (s_tree_trial) return true;   /* a trial hosts nothing: the group refuses no document past here */
    bool dynamic = false;
    s_tree_kinds.building = (uint16_t) (at + 1u);
    if (!LUMILANG_SCENE3D && lumiv_ok(lumiv_get_out(node, LUMIK_CAMERA))) {   /* the part is left out: the document is refused by name */
        tree_reason_once("part", "scene3d");
        return false;
    }
    if (lumiv_ok(lumiv_get_out(node, LUMIK_CAMERA))) {   /* past a cap, logged there: the record is its box, as the object is */
        s3_build(c, node);
        s_tree_kinds.building = 0;
        s_tree.n[at].flags |= TF_DYN;
        s_scene_frame = s_tree_scene.patch;   /* a frame reads a scene as a patch does */
        tree_group_runs(at);
        return true;
    }
    shapes_t *group = shapes_make(c, node, &dynamic);
    s_tree_kinds.building = 0;
    if (!group) return true;   /* past a limit or out of memory, logged there: the record is its box, as the object is */
    if (!tree_host_add(at, (uint8_t) TK_SHAPES, group)) {
        shapes_free(group);
        return false;
    }
    group->tree = s_tree.number;
    group->record = at;
    if (dynamic) s_tree.n[at].flags |= TF_DYN;
    shapes_reach_read(c, group, node);   /* shapes: `overflow`, the room its object's ext draw size leaves */
    tree_group_runs(at);
    return true;
}

/* The group record whose shape hides the area being drawn (tree_shape_hider()), drawn from that shape on; TREE_NONE: none. */
static struct { uint16_t record, shape; } s_tree_hiding = { TREE_NONE, 0 };

/* A shapes record's group into `layer`, whose clip is the record's box: laid out where the box's size moved, then
 * drawn, under the recolour the looks over it lay on the layer and under `opa`, its ancestors' opacity, which
 * shapes_draw() reads off the layer as an object's refresh hands it down. */
/* @cost O(log hosts + shapes x pts x rows x w) per draw; as tree_group_of, shapes_layout_in and shapes_draw */
static void tree_draw_group(lv_layer_t *layer, uint16_t at, lv_color32_t recolor, lv_opa_t opa)
{
    shapes_t *group = tree_group_of(at);
    if (!group) return;
    lv_color32_t recolor_was = layer->recolor;
    lv_opa_t opa_was = layer->opa;
    layer->recolor = recolor;
    layer->opa = opa;
    s_tree_kinds.drawing = true;
    lv_area_t coords, content;
    tree_group_coords_in(&s_tree.n[at], &coords, &content);   /* the record drawn is the group's host: no hook asked */
    if (!s_tree_scene.draw(group, layer, &content)) {   /* a scene draws itself */
        shapes_layout_in(group, &coords, &content);
        shapes_draw(group, layer, s_tree_hiding.record == at ? s_tree_hiding.shape : 0, &coords);
    }
    s_tree_kinds.drawing = false;
    layer->recolor = recolor_was;
    layer->opa = opa_was;
}

/* The groups of the tree on `root` the first draw reaches laid out, so that draw reads records only: each record above
 * shown, its box meeting the glass and every box above it (one off the glass fails at once). The draw lays out the
 * rest when it reaches them. @req UI-160 */
/* @cost O(trees + hosts x (depth + shapes x ptx x instr)) per build; as tree_cut_up and shapes_layout_in; bounded: the trees alive are a screen's, its sheets' and the one replacing it */
static void tree_groups_layout(bool layered)
{
    for (tree_t *tree = s_tree_list; tree; tree = tree->next) {
        if (tree->dead || tree->layered != layered || !tree->kinds.count) continue;
        const lv_area_t glass = surface_area();
        tree_t *was = tree_enter(tree);
        s_tree_kinds.drawing = true;   /* a new tree is drawn whole: no area to mark */
        for (const tree_host_t *host = s_tree_kinds.host; host < s_tree_kinds.host + s_tree_kinds.count; host++) {
            if (host->kind != TK_SHAPES || host->group->tick) continue;   /* a tick's shapes lay out again at each frame */
            lv_area_t seen = glass, coords, content;
            if (!tree_cut_up(&s_tree.n[host->record], &seen)) continue;
            tree_group_coords_in(&s_tree.n[host->record], &coords, &content);
            if (!s_tree_scene.draw(host->group, NULL, &content)) shapes_layout_in(host->group, &coords, &content);
        }
        s_tree_kinds.drawing = false;
        tree_leave(was);
    }
}

/* A state change, read by record `at`'s group: what moved repaints, as the group's patch entry has it. */
/* @cost O(log hosts + shapes x ptx x instr) per patch; as group_patch */
static void tree_group_patch(uint16_t at, lumiv_t state)
{
    shapes_t *group = tree_group_of(at);
    if (group && !s_tree_scene.patch(group, state)) group_patch(group, state, NULL);
}

/* A reading moved: its record repaints, a slider's with the reach of its knob. */
/* @cost O(areas x areas) per call; as tree_invalidate */
static void tree_reading_moved(tree_node_t *r)
{
    tree_invalidate(r, r->kind == TK_SLIDER ? LUMILANG_PX(lv_dpx(6)) + LV_MIN(r->w, r->h) : 0);
}

/* An ease slot's frame: the hosted groups it feeds read again at the next refresh, and the bars, sliders and arcs whose value sweeps on it take where it stands, held to their range. */
/* @cost O(hosts x binds + eases + readings x areas x areas) per frame; binds <= 8, as group_feeds, ease_find and tree_reading_moved; readings <= TREE_MAX */
static void tree_kinds_eased(uint16_t binding, uint16_t scope)
{
    for (uint16_t i = 0; i < s_tree_kinds.count; i++)
        if (s_tree_kinds.host[i].kind == TK_SHAPES && group_feeds(s_tree_kinds.host[i].group, binding, scope)) shapes_pend(s_tree_kinds.host[i].group);
    const ease_slot_t *slot = ease_find(binding, ease_key(scope, 0));
    uint8_t fed = slot ? (uint8_t) (1 + (slot - s_ease)) : 0;
    for (uint16_t at = 0; fed && at < s_tree_kinds.readings; at++) {
        tree_reading_t *have = &s_tree_kinds.reading[at];
        if (have->ease != fed) continue;
        int32_t reading = LV_CLAMP(have->min, ease_slot_reading(fed), have->max);
        if (reading == have->value) continue;
        have->value = reading;
        tree_reading_moved(&s_tree.n[have->record]);
    }
}

/* @cost O(trees x hosts x binds + trees x readings x areas x areas) per frame; binds <= 8, as tree_kinds_eased for each tree */
static void tree_eased(uint16_t binding, uint16_t scope)
{
    for (tree_t *tree = s_tree_list; tree; tree = tree->next) {
        if (tree->dead) continue;
        tree_t *was = tree_enter(tree);
        tree_kinds_eased(binding, scope);
        tree_leave(was);
    }
}

/* Before a refresh collects its areas: the groups `tick` or an ease moved this frame read again. LVGL's refresh does
 * that at REFR_START, which an owned refresh sends only with an area to draw. */
/* @cost O(groups x shapes x ptx x instr) per frame; as shapes_flush_pending */
static void tree_kinds_frame(void)
{
    if (!s_shapes_pending) return;
    s_tree_kinds.framing = true;
    shapes_flush_pending();
    s_tree_kinds.framing = false;
}

/* ---------------------------------------------------------------------------------------------------- instances -- */

/* ------------------------------------------------------------------------------------------------- bound values -- */

/* @cost O(readings) per call; as tree_side_of; readings = the document's bars and sliders, <= TREE_MAX */
static tree_reading_t *tree_reading_of(uint16_t record)
{
    int at = tree_side_of(s_tree_kinds.reading, sizeof s_tree_kinds.reading[0], s_tree_kinds.readings, record);
    return at < 0 ? NULL : &s_tree_kinds.reading[at];
}

/* The value a bar or a slider shows: its `value`, or for a slider that states none its `bind` (control_bound()). */
static lumiv_t tree_reading_source(ctx_t *c, const tree_node_t *r, lumiv_t node, int *stands_in)
{
    lumiv_t value = P(c, node, LUMIK_VALUE);
    int bound_type = control_bound(value, r->kind == TK_SLIDER ? LUMIVV_SLIDER : r->kind == TK_ARC ? LUMIVV_ARC : LUMIVV_BAR);   /* shapes: an arc's bind stands in too */
    if (stands_in) *stands_in = bound_type;
    return bound_type ? lumiv_get(node, LUMIK_BIND) : value;
}

/* Whether a patch reads `value` again: a key's, or an expression that reads state. */
/* @cost O(len + program) per call; as state_binding and expr_reads */
static bool tree_value_reads(const ctx_t *context, lumiv_t value)
{
    return state_binding(value) || expr_reads(context, value);
}

/* `value` read into a kept reading, as apply_bound_value() and the patch of the object path read it: the range on its
 * grid (bound_range_of()), the reading on that grid (bound_value_reading()), held to the range. True when what the record
 * draws moved. */
/* @cost O(names + program + len + eases) per read; as bound_value_reading, bound_range_of and ease_reading */
static bool tree_reading_set(ctx_t *c, tree_reading_t *have, lumiv_t value, bool sweeps)
{
    bound_range_t range = bound_range_of(value);
    int32_t low = LV_MIN(range.min, range.max), high = LV_MAX(range.min, range.max);
    int32_t raw = bound_value_reading(c, value, range, range.min);
    if (sweeps && lumiv_eased(value)) raw = ease_reading(value, raw);   /* a patch: through its ease, as bound_value(); the build shows the reading itself (apply_bound_value()) */
    int32_t reading = LV_CLAMP(low, raw, high);
    bool reversed = range.min > range.max;
    bool moved = have->value != reading || have->min != low || have->max != high || have->shift != range.shift || have->reversed != reversed;
    have->shift = range.shift;
    have->reversed = reversed;
    have->value = reading;
    have->min = low;
    have->max = high;
    return moved;
}

/* A state change: a bar's or a slider's value read again where it names or works out of state. True when what the record
 * draws moved. */
/* @cost O(readings + names + len) per read; as tree_reading_of and tree_reading_set */
static bool tree_reading_read(ctx_t *c, tree_node_t *r, lumiv_t node)
{
    uint16_t at = (uint16_t) (r - s_tree.n);
    tree_reading_t *have = tree_reading_of(at);
    lumiv_t value = tree_reading_source(c, r, node, NULL);
    if (LUMILANG_KNOB && have && s_turned.tree == s_tree_now && s_turned.record == at) {   /* kept, and what the host says noted */
        tree_reading_t host = *have;
        if (!tree_value_reads(c, value)) return false;
        tree_reading_set(c, &host, value, false);
        s_turned.said = host.value;
        return false;
    }
    return have && tree_value_reads(c, value) && tree_reading_set(c, have, value, true);
}

/* Record `at`'s value and range, kept: 0 in 0..100 until it reads one, as a bar object starts (its fill's ramp is its
 * classes', tree_paint_class()). A state-bound value with an `ease` is tracked on its slot as lumip_add_value() tracks an
 * object's; a part first shown at a patch cannot make the slot (tree_show() turns it back, as gate_build() fails), and
 * a trial tracks none. False, refused by name: no room. */
/* @cost O(names + len + eases + reasons x len) per build; as tree_reading_set and ease_track; a refusal counted as tree_reason_once */
static bool tree_reading_build(ctx_t *c, uint16_t at, lumiv_t node)
{
    int stands_in = 0;
    lumiv_t value = tree_reading_source(c, &s_tree.n[at], node, &stands_in);
    tree_reading_t *have = tree_block_add(&s_tree_kinds.reading, &s_tree_kinds.readings, &s_tree_kinds.readings_cap, sizeof *have);
    if (!have) {
        tree_refused("memory");
        return false;
    }
    *have = (tree_reading_t) { .record = at, .max = 100 };
    if (!lumiv_ok(value)) return true;
    if (s_tree.n[at].kind != TK_BAR && !stands_in) whole_reports(bound_range_of(value));   /* a slider's or an arc's, as apply_bound_value() */
    bool reads = tree_value_reads(c, value);
    if (reads) s_tree.n[at].flags |= TF_DYN;
    tree_reading_set(c, have, value, false);
    if (reads && lumiv_eased(value) && !s_tree_trial) {
        ease_keep(value.h, ease_of(value, 0), have->value, 0, false);
        have->ease = ease_slot_of(value);
    }
    return true;
}

/* -------------------------------------------------------------------------------------------- the build's hooks -- */

/* A kind's default sizes where none is stated: a group stretches across its parent's flow as a box does, a bar is
 * 14 px high (kind_size_default()). */
#define TK_SHAPE_KIND(kind) ((kind) == TK_LINE || (kind) == TK_POLYGON)   /* shapes: the kinds lumilang_tree_shapes.inc hosts */

/* controls: a toggle's sides where none is stated: 52 by 28 px (kind_size_default()). */
static void tree_toggle_sizes(tree_node_t *r, const lumiv_t size[2])
{
    if (!lumiv_ok(size[0])) r->w_spec = (int16_t) LUMILANG_PX(52);
    if (!lumiv_ok(size[1])) r->h_spec = (int16_t) LUMILANG_PX(28);
}

/* controls: a field's sides where none is stated: 40 by 9 mm (size_default()). */
static void tree_field_sizes(tree_node_t *r)
{
    if (r->w_spec == TS_HUG) r->w_spec = (int16_t) mm_milli_px(40000);
    if (r->h_spec == TS_HUG) r->h_spec = (int16_t) mm_milli_px(9000);
}

/* `size`: the stated width and height (tree_sizes()). */
static void tree_kind_sizes(tree_node_t *r, const lumiv_t size[2], int pkind)
{
    if (r->kind == TK_SHAPES && pkind == TK_COL) r->w_spec = tree_size_spec(size[0], TS_FILL);
    if (r->kind == TK_SHAPES && pkind == TK_ROW) r->h_spec = tree_size_spec(size[1], TS_FILL);
    if (GROUPS_AS_BOXES && pkind == TK_SHAPES) {   /* a group's box: a side stated as none or as content is the group's (shape_side()) */
        if (r->w_spec == TS_HUG) r->w_spec = TS_FILL;
        if (r->h_spec == TS_HUG) r->h_spec = TS_FILL;
    }
    if (r->kind == TK_BAR && r->h_spec == TS_HUG) r->h_spec = (int16_t) LUMILANG_PX(14);
    if (r->kind == TK_TOGGLE) tree_toggle_sizes(r, size);   /* controls */
    if (r->kind == TK_INPUT) tree_field_sizes(r);   /* controls */
    if (TK_SHAPE_KIND(r->kind) && !lumiv_ok(size[0])) r->w_spec = (int16_t) LUMILANG_PX(24);   /* shapes: kind_size_default()'s side */
    if (TK_SHAPE_KIND(r->kind) && !lumiv_ok(size[1])) r->h_spec = (int16_t) LUMILANG_PX(24);
}

/* The node's classes laid over its line in apply_styles()' order, the node's own `style` last: stroke colour and
 * width, a polygon's fill (apply_line_style_ld(), which the object path's classes go through). True when a colour or
 * the width moved. */
/* @cost O(classes) per call; classes <= 8 (LUMILANG_NODE_CLASSES), as apply_line_style_ld */
static bool tree_line_style(ctx_t *c, line_draw_t *line, lumiv_t node)
{
    lv_color_t color = line->color, fill = line->fill_color;
    int32_t width = line->width;
    line_style_classes(c, line, node);
    return !lv_color_eq(color, line->color) || !lv_color_eq(fill, line->fill_color) || width != line->width;
}

/* motion: whether a `rotate` reads the state: a `$` binding, or a value or an `expr` naming a key, as rotate_value() tells
 * the object path to keep a patch entry for it. */
/* Whether a state change moves record `at`'s line: a point expression naming a state key (one naming `tick` runs
 * itself), or a `rotate` reading the state, as the object path's patch entries for them. */
/* @cost O(ptx x xnames + program) per build; ptx <= 64, xnames <= 8, as line_pt_expr_names and tree_value_reads */
static bool tree_line_dynamic(ctx_t *c, const line_draw_t *line, lumiv_t node)
{
    unsigned names = 0;
    for (unsigned run = 0; run < line->n_pt_expr; run++) names |= line_pt_expr_names(&line->pt_expr[run].compile->e);
    if ((names & PT_NAMES_STATE) && !line->pt_expr_tick) return true;
    return tree_value_reads(c, P(c, node, LUMIK_ROTATE)) || (line->trend_val && state_binding(lumiv_get(P(c, node, LUMIK_TREND), LUMIK_VALUE)));
}

/* motion: an eased `rotate` that reads the state keeps a slot for its sweep: a patch then reads the turn through it
 * (rotate_value(): ease_live()) and each frame of the sweep feeds the line (tree_turns_eased()). False: no slot could
 * be kept in a part first shown by a patch (ease_track() tracks in a recording build only); tree_show() refuses that
 * part ("ease") and the document is built again. */
/* @cost O(eases + program) per line; eases <= LUMILANG_EASE_SLOTS, as ease_track and tree_value_reads */
static bool tree_turn_tracked(ctx_t *c, const line_draw_t *line, lumiv_t node)
{
    lumiv_t turn = P(c, node, LUMIK_ROTATE);
    if (!line->turns || !lumiv_eased(turn) || !tree_value_reads(c, turn)) return true;
    bool missed = s_ease_missed;
    s_ease_missed = false;
    ease_track(turn.h, ease_of(turn, repeat_i_of(c)), line->rot, false);
    bool tracked = !s_ease_missed;
    s_ease_missed = missed;
    return tracked;
}

/* motion: the gap a routed line keeps from what it passes, as build() hands a class's `route-gap` down its subtree:
 * each record from the root down to `at` that states one sets it for what is under it (apply_style_ctx()); 0 none.
 * The context is left reading the last record's classes: the caller reads `at`'s node again. */
/* @cost O(depth x classes) per routed line; depth <= LUMILANG_MAX_DEPTH, classes <= 8, as class_paint_key; bounded: one call per record above the line */
static int32_t tree_route_gap(ctx_t *c, uint16_t at)
{
    if (at == TREE_NONE) return 0;
    int32_t outer = tree_route_gap(c, s_tree.n[at].parent);
    const tree_node_t *record = &s_tree.n[at];
    scope_read_in(c, record->scope);
    c->cls_valid = false;
    lumiv_t stated = class_paint_key(c, lumiv_at_scope(c->doc, record->node, record->scope), LUMIK_ROUTE_GAP);
    return lumiv_ok(stated) ? length_of(c, stated, LUMIK_ROUTE_GAP, "style", outer) : outer;
}

/* Record `at`'s line, built as build() builds one on an object: its shape read (points, a turn or a route), its classes laid over it. A routed line keeps its own id and the gap its classes above state; a `motion`
 * flow runs as apply_flow() starts an object's; a `trend` keeps its samples as build_line_trend() seeds them. False: no room. */
/* @cost O(pts x (count x instr + xnames x names) + classes + depth x classes) per build; as build_line_shape_in, tree_line_style and tree_route_gap; depth <= LUMILANG_MAX_DEPTH, the parts above a flow that runs */
static bool tree_line_build(ctx_t *c, uint16_t at, lumiv_t node)
{
    if (s_tree_trial) return true;   /* a trial hosts nothing: the line refuses no document past here */
    bool closed = s_tree.n[at].kind == TK_POLYGON;
    line_draw_t *line = line_draw_alloc(c, node, closed);
    if (!line || !tree_host_add(at, s_tree.n[at].kind, line)) {
        line_draw_free(line);
        tree_refused("memory");
        return false;
    }
    line->tree = s_tree.number;
    line->record = at;
    int32_t gap_outer = c->route_gap;
    if (!closed && line_is_route(c, node)) {   /* motion: read ahead of the shape, which registers the route by its id */
        line->x->r_own = node_id_of(c, node, NULL);
        c->route_gap = tree_route_gap(c, at);
        scope_read_in(c, node.s);
        c->cls_valid = false;
    }
    build_line_shape_in(c, node, closed, line);
    c->route_gap = gap_outer;
    if (!tree_turn_tracked(c, line, node)) return false;
    lumiv_t motion = P(c, node, LUMIK_MOTION);
    if (lumiv_is_obj(motion)) apply_flow(c, line, motion, lumilang_theme_cfg()->display);   /* motion: the cover took a flow alone (TV_FLOW) */
    if (line->flow_active && line->x->flow_loop_ms) tree_runs_mark(at);
    if (tree_value_reads(c, lumiv_get(motion, LUMIK_VALUE))) s_tree.n[at].flags |= TF_DYN;
    tree_line_style(c, line, node);
    record_set_color(&s_tree.n[at], s_box.theme_text);   /* what a line's object carries, for the dump: the theme's text colour, not the parent's */
    s_tree.n[at].state |= TST_OWN_COLOR;
    if (tree_line_dynamic(c, line, node)) s_tree.n[at].flags |= TF_DYN;
    return true;
}

/* One class's arc keys onto a record's ring, as apply_arc_style() lays them on an arc object through its setters: the
 * stroke's width, the knob, the sweep (`from` equal to `to` is the whole ring, turned to where it starts) and the mode. */
/* @cost O(program) per call; as length_of */
static void tree_arc_class(ctx_t *c, arc_shape_t *arc, lumiv_t style, lumiv_t when)
{
    lumiv_t value, from = patched_in(c, style, when, LUMIK_FROM), to = patched_in(c, style, when, LUMIK_TO);
    if (lumiv_ok(value = patched_in(c, style, when, LUMIK_ARC_WIDTH))) arc->width = (int16_t) LV_CLAMP(0, length_of(c, value, LUMIK_ARC_WIDTH, "style", 0), INT16_MAX);
    if (lumiv_ok(value = patched_in(c, style, when, LUMIK_ARC_KNOB))) arc->knob = lumiv_is_true(value);
    if (lumiv_ok(from) || lumiv_ok(to)) {
        int start = lumiv_is_num(from) ? lumiv_int(from, 0) : (int) arc->start, end = lumiv_is_num(to) ? lumiv_int(to, 0) : (int) arc->end;
        bool whole = start == end;
        arc->start = (int16_t) arc_angle_norm(whole ? 0 : start);
        arc->end = (int16_t) arc_angle_norm(whole ? 360 : end);
        if (whole) arc->rotation = (int16_t) (((start % 360) + 360) % 360);
    }
    if (lumiv_ok(value = patched_in(c, style, when, LUMIK_ARC_MODE))) {
        int mode = lumiv_vocab(value);
        arc->mode = (uint8_t) (mode == LUMIVV_REVERSE ? ARC_REVERSE : mode == LUMIVV_SYMMETRICAL ? ARC_SYMMETRICAL : ARC_NORMAL);
        arc->value = LV_CLAMP(arc->min, arc->value, arc->max);
    }
}

/* The node's classes laid over its ring in apply_styles()' order and its colours read as apply_paint_in() leaves them:
 * the last class stating `track-color` and `arc-color`, else the kind's defaults (apply_kind_part_styles()). True when
 * the ring or a colour moved. */
/* @cost O(classes x program) per call; classes <= 8 (LUMILANG_NODE_CLASSES), as tree_key and tree_arc_class */
static bool tree_arc_style(ctx_t *c, tree_arc_t *arc, lumiv_t node)
{
    tree_arc_t was = *arc;
    lumiv_t track = tree_key(c, node, LUMIK_TRACK_COLOR), sweep = tree_key(c, node, LUMIK_ARC_COLOR);
    arc->track = lumiv_ok(track) ? color_of(c, track) : token_by_id(LUMIVV_SURFACE_3);
    arc->sweep = lumiv_ok(sweep) ? color_of(c, sweep) : token_by_id(LUMIVV_ACCENT);
    for (int class_index = 0; class_index < c->n_cls; class_index++) {   /* resolved by tree_key */
        lumiv_t style = cls_node(c, class_index);
        tree_arc_class(c, &arc->shape, style, lumiv_get(style, LUMIK_WHEN));
    }
    return memcmp(&was, arc, sizeof was) != 0;
}

/* Record `at`'s ring, kept beside its reading: lv_arc's defaults, its classes over them. False: no room to keep it. */
/* @cost O(classes + reasons x len) per build; as tree_arc_style and tree_refused */
static bool tree_arc_build(ctx_t *c, uint16_t at, lumiv_t node)
{
    if (lumiv_ok(lumiv_get(P(c, node, LUMIK_ON), LUMIK_CHANGE))) s_tree.n[at].flags |= TF_TAP;   /* controls: it takes the press: a finger turns it (lumilang_tree_input_value.inc) */
    if (s_tree_trial) return true;   /* a trial hosts nothing: its reading has been asked */
    tree_arc_t *arc = lumilang_calloc(1, sizeof *arc);
    if (!arc || !tree_host_add(at, (uint8_t) TK_ARC, arc)) {
        free(arc);
        tree_refused("memory");
        return false;
    }
    arc_shape_init(&arc->shape);
    arc->tree = s_tree_now;
    arc->record = at;
    arc->unset = !lumiv_ok(tree_reading_source(c, &s_tree.n[at], node, NULL));
    tree_arc_style(c, arc, node);
    return true;
}

/* What record `at`'s kind keeps beside it: a group, hosted; a bar's or a slider's value and range. False: the
 * document is drawn by objects, as tree_group_build() and tree_reading_build() say. */
/* @cost O(shapes x (pts x count x instr + ptx x len) + binds x (texts + instr) + names + len + classes) per build; as tree_group_build and tree_reading_build */
static bool tree_kind_build(ctx_t *c, uint16_t at, lumiv_t node)
{
    uint8_t kind = s_tree.n[at].kind;
    if (kind == TK_SHAPES) return tree_group_build(c, at, node);
    if (tree_valued(&s_tree.n[at])) return tree_reading_build(c, at, node);
    if (TK_SHAPE_KIND(kind)) return tree_line_build(c, at, node);   /* shapes */
    if (kind == TK_ARC) return tree_reading_build(c, at, node) && tree_arc_build(c, at, node);   /* shapes: its value as a bar's, its ring */
    return true;
}

/* @cost O(hosts) per call; as tree_host_of; bounded: a binary search, log hosts steps */
static line_draw_t *tree_line_of(uint16_t record)
{
    return TK_SHAPE_KIND(s_tree.n[record].kind) ? tree_host_of(record) : NULL;
}

/* How far record `at`'s shape paints past its box: a line's stroke caps and a turn's reach (line_ext_draw()), a group's
 * `overflow`; 0 for another kind (an arc's knob edge is tree_knob_draw_reach()'s, in every repaint of it). */
/* @cost O(hosts + scenes x flows) per call; as tree_group_of, tree_line_of and line_ext_draw */
static int32_t tree_shape_reach(uint16_t at)
{
    if (s_tree.n[at].kind == TK_SHAPES) {
        const shapes_t *group = tree_group_of(at);
        return group ? group->reach : 0;   /* shapes: a group's `overflow` */
    }
    const line_draw_t *line = tree_line_of(at);
    return line ? line_ext_draw(line) : 0;
}

/* The span an arc record's value wraps over: a whole ring's range, as arc_is_full_circle() and arc_range() answer for
 * an object; 0 for an arc with a gap, whose short way round would cross it. */
static int32_t tree_arc_loop(const tree_arc_t *arc, const tree_reading_t *reading)
{
    return arc->shape.end - arc->shape.start == 360 && !reading->reversed ? reading->max - reading->min : 0;
}

/* The value an arc record draws: its reading, or while it sweeps there the place that sweep has reached, round a whole
 * ring and else held to the range. */
static int32_t tree_arc_shown(const tree_arc_t *arc, const tree_reading_t *reading)
{
    int32_t loop = tree_arc_loop(arc, reading), along = reading->value + arc->behind;
    if (!arc->behind) return reading->value;
    return loop > 0 ? wrap_into_range(along, reading->min, loop) : LV_CLAMP(reading->min, along, reading->max);
}

/* An arc record's ring with the value it draws (its reading's, or where its sweep there stands) on the range as the
 * document gave it (high to low stays so). */
static arc_shape_t tree_arc_shape(const tree_arc_t *block, const tree_reading_t *reading)
{
    arc_shape_t arc = block->shape;
    arc.min = reading->reversed ? reading->max : reading->min;
    arc.max = reading->reversed ? reading->min : reading->max;
    arc.value = block->unset ? ARC_UNSET : tree_arc_shown(block, reading);
    return arc;
}

/* Record `at`'s ring moved from `was` to `now`: what moved repaints, as lv_arc_set_angles() has it: each end of
 * the swept part that moved, the stroke between where it was and is, and the knob where it was and is; all the ring
 * paints for a ring as thin as its stroke or an end that moved more than half a turn. The copies holding it are stale. */
/* @cost O(areas x areas) per call; as tree_inv; bounded: four areas a frame at most, two moved ends and the knob where it was and is */
/* @lv-obj-del FA1 arc_repaint,arc_range_set,native_repaint: lv_obj_invalidate*2 lv_obj_invalidate_area*4 -> tree_arc_moved */
static void tree_arc_moved(uint16_t at, const arc_shape_t *was, const arc_shape_t *now)
{
    int32_t ends[2][2];   /* the swept part's from and to: where each was, where it is */
    arc_sweep_of(was, &ends[0][0], &ends[1][0]);
    arc_sweep_of(now, &ends[0][1], &ends[1][1]);
    if (ends[0][0] == ends[0][1] && ends[1][0] == ends[1][1]) return;
    const tree_node_t *r = &s_tree.n[at];
    lv_area_t reach, moved[4];
    lv_point_t centre;
    tree_area(r, &reach);
    int32_t padding = record_get_padding(r), radius = arc_centre_in(&reach, padding, padding, padding, padding, &centre), grow = tree_knob_draw_reach(r);
    lv_area_increase(&reach, grow, grow);
    s_tree_compose.copy_touch(at);   /* compose: the copies holding it are stale */
    int n = 0;
    for (int end = 0; end < 2; end++) {
        int32_t a = arc_spread(now->start, ends[end][0]), b = arc_spread(now->start, ends[end][1]);   /* along the track: no compare breaks where an angle wraps past 0 */
        if (a == b) continue;
        if (radius <= now->width || LV_ABS(a - b) > 180) {
            tree_inv(&reach);
            return;
        }
        arc_bounds(centre, radius, now->width, now->start + LV_MIN(a, b) + now->rotation, LV_ABS(a - b), &moved[n++]);
    }
    if (now->knob) {
        moved[n++] = arc_knob_area(was, centre, radius, arc_knob_angle(was, ends[0][0], ends[1][0]));
        moved[n++] = arc_knob_area(now, centre, radius, arc_knob_angle(now, ends[0][1], ends[1][1]));   /* where the two meet the refresh's join makes them one */
    }
    for (int i = 0; i < n; i++)
        if (lv_area_intersect(&moved[i], &moved[i], &reach)) tree_inv(&moved[i]);
}

/* One frame of an arc's sweep: how far the drawn value still is from its reading; what of the ring moved repaints
 * (most frames of a slow sweep round to the one on the glass). */
/* @cost O(hosts + readings + areas x areas) per frame; as tree_reading_of and tree_arc_moved */
static void tree_arc_swept(void *hosted, int32_t behind)
{
    tree_arc_t *arc = hosted;
    if (arc->tree->dead || !arc->tree->n) return;
    tree_t *was = tree_enter(arc->tree);
    const tree_reading_t *reading = tree_reading_of(arc->record);
    arc_shape_t drawn = reading ? tree_arc_shape(arc, reading) : arc->shape;
    arc->behind = behind;
    if (reading) {
        arc_shape_t now = tree_arc_shape(arc, reading);
        tree_arc_moved(arc->record, &drawn, &now);
    }
    tree_leave(was);
}

/* Whether an arc's new reading lands in the call that reads it: its binding has an `ease` (its slot sweeps the reading
 * itself), its `motion` is `none`, a hidden part or one just shown (drawn as a build draws it, as gate_show() patches
 * an object's). */
/* @cost O(classes) per call; as tree_reading_source */
static bool tree_arc_lands(ctx_t *c, const tree_node_t *r, lumiv_t node, const tree_arc_t *arc, bool dark)
{
    return dark || arc->dark || lumiv_eased(tree_reading_source(c, r, node, NULL)) || tree_motion_is(P(c, node, LUMIK_MOTION), "none");
}

/* How a bound arc's new reading is reached (SPEC section 9 `value`, as anim_retarget() moves an object's):
 * at once where it `lands`, in a local pass (a finger's or a `set`'s write is the motion) and on a panel that does not
 * animate; else in the follow role's time, `slot` keeping its history. */
/* @cost O(1) per call; as follow_period_of */
static lumilang_motion_t tree_value_motion(bool lands, const void *slot)
{
    return s_local_pass || lands ? (lumilang_motion_t) {0, LUMILANG_CURVE_STEP}
                                 : lumilang_motion_for(LUMILANG_MOTION_FOLLOW, lumilang_theme_cfg()->display, follow_period_of(slot));
}

/* A state change at an arc record: its reading read again. A value that moved sweeps there by the value role (SPEC
 * section 9) under the rule anim_retarget() sweeps an object's by: from where the ring stands, the short way round a
 * whole ring, in the follow role's time; on a panel that does not animate that time is none. */
/* @cost O(hosts + readings + depth + names + len + anims + areas x areas) per patch; as tree_shown_up, tree_reading_read, lv_anim_delete and tree_invalidate; anims = the animations running */
static void tree_arc_read(ctx_t *c, uint16_t at, lumiv_t node)
{
    tree_node_t *r = &s_tree.n[at];
    tree_arc_t *arc = tree_host_of(at);
    const tree_reading_t *reading = tree_reading_of(at);
    if (!arc || !reading) return;
    int32_t old = tree_arc_shown(arc, reading), low = reading->min, high = reading->max;
    bool dark = arc->dark;
    arc->dark = !tree_shown_up(at);
    if (arc->dark && arc->behind) {   /* hidden mid-sweep: it is on its value when it shows again */
        lv_anim_delete(arc, tree_arc_swept);
        arc->behind = 0;
    }
    if (!tree_reading_read(c, r, node)) return;
    lumilang_motion_t motion = tree_value_motion(tree_arc_lands(c, r, node, arc, dark), arc);
    int32_t behind = motion.ms ? old - shortest_target(old, reading->value, tree_arc_loop(arc, reading)) : 0;
    if (!behind) lv_anim_delete(arc, tree_arc_swept);
    arc->behind = behind;   /* before its first frame: the sweep begins on the value the glass shows */
    if (behind) anim_run(arc, tree_arc_swept, behind, 0, motion, 0);
    if (!behind || low != reading->min || high != reading->max || tree_arc_shown(arc, reading) != old)
        tree_reading_moved(r);   /* landed, its range moved under it, or a whole ring at its last value begins a turn back, on its start */
}

/* A state change at record `at`: its classes laid over its ring again (a picked class); what moved repaints. */
/* @cost O(hosts + classes + areas x areas) per patch; as tree_host_of, tree_arc_style and tree_invalidate */
static void tree_arc_patch(ctx_t *c, uint16_t at, lumiv_t node)
{
    tree_arc_t *arc = tree_host_of(at);
    if (arc && tree_arc_style(c, arc, node)) tree_invalidate(&s_tree.n[at], 0);
}

/* A state change at record `at`: with `classes`, its classes laid over its line again (a picked class; without, a
 * structural pick holds them as built), its state-bound points and turn read again, each through the object
 * path's own patch code; with `sample`, a trend's newest reading (patch_line_trend()); what moved repaints. */
/* @cost O(classes + ptx x instr + texts + trend) per patch; as tree_line_style, line_points_patch, rotate_value and line_trend_push */
static void tree_line_patch(ctx_t *c, uint16_t at, lumiv_t node, bool classes, bool sample)
{
    line_draw_t *line = tree_line_of(at);
    if (!line) return;
    int moved = 0;
    if (sample && line->trend_val) {   /* a repeated reading is a sample too: no skip of an unchanged one; what is no number holds the last one */
        bound_range_t range = { line->x->trend_min, line->x->trend_max, line->x->trend_shift };
        line_trend_push(line, bound_value_reading(c, lumiv_get(P(c, node, LUMIK_TREND), LUMIK_VALUE), range, line->trend_val[line->x->trend_count - 1]));
    }
    if (classes && tree_line_style(c, line, node)) tree_invalidate(&s_tree.n[at], line_ext_draw(line));
    if (line->pt_expr && !line->pt_expr_tick) line_points_patch(line, c, &moved);
    lumiv_t turn = P(c, node, LUMIK_ROTATE);
    bool parked = lumiv_ok(turn) && lumiv_eased(turn) && !tree_shown_up(at);   /* motion: a hidden part's entries are not read (gate_park()), so its sweep starts as it shows */
    if (line->turns && !lumiv_is_num(turn) && !parked) {   /* motion: one reading no state turns to where it stood */
        float degrees = (float) rotate_value(c, turn, repeat_i_of(c), repeat_total_of(c), NULL);   /* hazard: line_scope_enter() would zero `total` */
        line_rotate_set(line, degrees, &moved);
    }
    lumiv_t magnitude = line->flow_active ? lumiv_get(P(c, node, LUMIK_MOTION), LUMIK_VALUE) : lumiv_none();
    if (tree_value_reads(c, magnitude)) {   /* motion: the loop retuned, as patch_line_flow() */
        bound_range_t range = bound_range_of(magnitude);
        line_flow_run(line, line_flow_loop_for(line, bound_value_reading(c, magnitude, range, range.min)));
    }
}

/* A state change at record `at`: its group reads its bindings, its bar or slider its value on its own grid; a value
 * that moved repaints, with the knob's reach for a slider. `classes`: a line's or a ring's classes are read again. */
/* @cost O(log hosts + shapes x ptx x instr + readings + names + len) per record; as tree_group_patch and tree_reading_read */
static void tree_kind_patch(ctx_t *c, uint16_t at, lumiv_t node, lumiv_t state, bool classes)
{
    tree_node_t *r = &s_tree.n[at];
    if (r->kind == TK_SHAPES) tree_group_patch(at, state);
    if (TK_SHAPE_KIND(r->kind)) tree_line_patch(c, at, node, classes, true);   /* shapes */
    if (r->kind == TK_ARC && classes) tree_arc_patch(c, at, node);   /* shapes: its ring's classes */
    if (r->kind == TK_ARC) tree_arc_read(c, at, node);   /* its value sweeps (the value role) */
    if (tree_valued(r) && tree_reading_read(c, r, node)) tree_reading_moved(r);
}

/* A hosted group freed: a 3D scene with its own block (lumilang_scene3d.inc), any other by shapes_free(). */
/* @cost O(scenes + dyn x ptx) per free; as scene_record_free and shapes_free */
static void tree_group_free(shapes_t *group)
{
    if (!s_tree_scene.free(group)) shapes_free(group);
}

/* The hosts from `from` on let go of, with what each holds. */
/* @cost O(hosts x (dyn x ptx + anims)) per cut; as shapes_free, line_draw_free and lv_anim_delete; anims = the animations running */
static void tree_hosts_cut(uint16_t from)
{
    for (uint16_t i = from; i < s_tree_kinds.count; i++) {
        if (s_tree_kinds.host[i].kind == TK_SHAPES) tree_group_free(s_tree_kinds.host[i].group);
        else if (s_tree_kinds.host[i].kind == TK_INPUT) input_record_gone(s_tree_kinds.host[i].hosted);   /* controls: a field's typing may carry over */
        else if (s_tree_kinds.host[i].kind == TK_ARC) {   /* an arc's sweep stops with it */
            lv_anim_delete(s_tree_kinds.host[i].hosted, NULL);
            free(s_tree_kinds.host[i].hosted);
        } else {
            line_draw_free(s_tree_kinds.host[i].hosted);   /* shapes: a line's draw state */
        }
    }
    s_tree_kinds.count = from;
}
#endif
