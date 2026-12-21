/* The record path, composing: what the object path draws through a kept bitmap or a layer. A
 * `cache` record's subtree is one more surface of lumilang_cache.inc's store, under its budget, refusals and stale
 * rule; a record answers only what its copy is drawn over (tree_copy_ground). A `clip` record cuts its lines as an
 * object does, and a record's shadow is lumilang_shadow.inc's, drawn under it. Included twice by lumilang_tree.inc: what
 * the other record parts call (TREE_COMPOSE_SEAMS) before them, the rest after the values. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

#ifdef TREE_COMPOSE_SEAMS
/* ---------------------------------------------------------------------------- what the other record parts call -- */

/* What the record parts before the compose part ask of it; lumilang.c fills the table. @req CI-31 */
typedef struct {
    bool (*copy_shown)(lv_layer_t *layer, ctx_t *context, uint16_t at, const lv_area_t *box, const lv_area_t *reach,
                       const lv_area_t *here, lv_color32_t above);                         /* tree_copy_shown() */
    void (*copy_touch)(uint16_t at);                                                       /* tree_copy_touch() */
    bool (*copy_held)(uint16_t at);                                                        /* tree_copy_held() */
    int32_t (*clip_of)(uint16_t parent, lv_area_t *box, const lv_area_t **cut);            /* tree_clip_of() */
    int32_t (*shadow_reach)(uint16_t at);                                                  /* tree_shadow_reach() */
    void (*shadow_draw)(lv_layer_t *layer, uint16_t at, const lv_area_t *box, lv_color32_t recolor);   /* tree_shadow_draw() */
    void (*copy_moved)(void);                                                              /* tree_copy_moved() */
} tree_compose_hooks_t;
static const tree_compose_hooks_t s_tree_compose;

/* The radius the paint read gives an image record: its own `radius` over its class's, as image_fit() sets an
 * object's, so its picture's corners are cut round by the one draw (tree_draw_image()). Any other kind's as read. */
/* @cost O(program) per call; as image_radius */
static int16_t tree_image_corner(ctx_t *context, const tree_node_t *record, lumiv_t node)
{
    return record->kind == TK_IMAGE ? (int16_t) image_radius(context, node, record_get_radius(record)) : record_get_radius(record);
}

#else
#if LUMILANG_CACHE_PART
/* ------------------------------------------------------------------------------------- a `cache` record's copy -- */

/* One `cache` record and its surface; the list in record order (tree_side_of). */
struct tree_copy {
    uint16_t record;
    surf_t surface;
};

/* `cache` on a record whose object keeps a copy: a row, a col or a box (build_node()), and a group that reads no
 * `tick`; one that does keeps the shapes under its first moving one itself (shapes_build()). A button's and a
 * spacer's object keeps one too and tells the key unread: the refusal table has no row for those. Out of memory: no
 * copy, drawn directly. */
/* @cost O(classes + log hosts + shapes) per record; as P(), tree_group_of and shapes_prefix */
static void tree_copy_read(ctx_t *context, uint16_t at, lumiv_t node)
{
    const tree_node_t *record = &s_tree.n[at];
    if (!lumiv_is_true(P(context, node, LUMIK_CACHE))) return;
    shapes_t *group = tree_group_of(at);
    if (group && group->tick) shapes_prefix(group);
    if (!(record->kind <= TK_COL || (group && !group->tick))) return;
    struct tree_copy *copy = tree_block_add(&s_tree.copy, &s_tree.copy_count, &s_tree.copy_room, sizeof *copy);
    if (copy) *copy = (struct tree_copy) { .record = at, .surface = { .dirty_at = s_refr } };
}

/* @cost O(copies) per cut; copies = the tree's `cache` records */
static void tree_copy_cut(uint16_t from)
{
    for (uint16_t at = from; at < s_tree.copy_count; at++) cache_px_drop(&s_tree.copy[at].surface.px);
    s_tree.copy_count = from;
}

/* Record `at` asked to be redrawn: its copy and every copy holding it are stale. */
/* @cost O(depth x log copies) per repaint; depth <= LUMILANG_MAX_DEPTH; bounded: nothing on a tree with no copy */
/* @lv-obj-del CA1 cache_touch: lv_obj_get_parent -> tree_copy_touch */
/* @lv-obj-del D3b invalidation_hook,in_fresh: lv_obj_get_parent -> tree_copy_touch */
static void tree_copy_touch(uint16_t at)
{
    if (!s_tree.copy_count) return;
    for (; at != TREE_NONE; at = s_tree.n[at].parent) {
        int found = tree_side_of(s_tree.copy, sizeof *s_tree.copy, s_tree.copy_count, at);
        if (found >= 0) surf_stale(&s_tree.copy[found].surface);
    }
}

/* @cost O(copies) per call; as tree_side_of; copies = the tree's `cache` records */
static bool tree_copy_held(uint16_t at) { return tree_side_of(s_tree.copy, sizeof *s_tree.copy, s_tree.copy_count, at) >= 0; }

/* The tree was laid out again with no record of what moved: every copy is stale. */
/* @cost O(copies) per relayout; copies = the tree's `cache` records */
static void tree_copy_moved(void)
{
    for (uint16_t at = 0; at < s_tree.copy_count; at++) surf_stale(&s_tree.copy[at].surface);
}

/* Whether record `above`'s background is one opaque plain colour all over `box`. */
/* @lv-obj-del CA1 plain_over: lv_obj_get_coords lv_obj_get_style_bg_grad_dir lv_obj_get_style_bg_image_src lv_obj_get_style_bg_opa -> tree_copy_plain */
/* @lv-obj-del CA1 plain_over: lv_obj_get_style_border_width lv_obj_get_style_radius -> tree_copy_plain */
static bool tree_copy_plain(const tree_node_t *above, const lv_area_t *box)
{
    const tree_paint_t *paint = tree_paint_of(above);
    lv_area_t inside;
    tree_area(above, &inside);
    int32_t inset = LV_MAX(record_get_radius(above), tree_border_width(above));
    lv_area_increase(&inside, -inset, -inset);
    return record_get_background_opacity(above) >= LV_OPA_MAX && !(paint && paint->ramp.direction != LV_GRAD_DIR_NONE) && lv_area_is_in(box, &inside, 0);
}

/* Whether record `at` paints its box at all, fill, border or focus ring. */
/* @lv-obj-del CA1 style_paints: lv_obj_get_style_bg_image_src lv_obj_get_style_bg_opa lv_obj_get_style_border_opa -> tree_copy_paints */
/* @lv-obj-del CA1 style_paints: lv_obj_get_style_border_width lv_obj_get_style_outline_opa lv_obj_get_style_outline_width -> tree_copy_paints */
/* @lv-obj-del CA1 style_paints,draws_under: lv_obj_get_style_shadow_opa lv_obj_get_style_shadow_width lv_obj_check_type -> tree_copy_paints */
static bool tree_copy_paints(uint16_t at)
{
    const tree_node_t *record = &s_tree.n[at];
#if FILL_KEYS_READ
    const tree_paint_t *paint = tree_paint_of(record);
    if (paint && paint->fill) return true;
#endif
    return record_get_background_opacity(record) > LV_OPA_MIN || tree_border_width(record) || tree_focus_ringed(at);
}

/* Whether a shown record before `child` among `parent`'s children draws on `box`. */
/* @cost O(siblings x tracks) per call; siblings = a parent's children, as tree_reach and tlook_grow_of; bounded: tree_reach's shadow read is a binary search, log shadows steps */
/* @lv-obj-del CA1 lower_sibling_over: lv_obj_get_child lv_obj_get_child_count lv_obj_get_coords -> tree_copy_under_sibling */
/* @lv-obj-del CA1 lower_sibling_over: lv_obj_get_ext_draw_size lv_obj_is_hidden -> tree_copy_under_sibling */
static bool tree_copy_under_sibling(uint16_t parent, uint16_t child, const lv_area_t *box)
{
    for (uint16_t sibling = s_tree.n[parent].first; sibling != child && sibling != TREE_NONE; sibling = s_tree.n[sibling].next) {
        const tree_node_t *record = &s_tree.n[sibling];
        if (!tree_shown(record)) continue;
        lv_area_t area, reach;
        tree_area(record, &area);
        tree_reach(sibling, &area, tlook_grow_of(record), &reach);
        if (lv_area_intersect(&area, &reach, box)) return true;
    }
    return false;
}

/* The one colour under `box`, record `at`'s: the first opaque plain background up the records over it, with no darken,
 * no sibling and no other paint between (its callers found no opacity above), else the tree's own ground where it is
 * opaque under all of `box` (tree_ground). False: none. */
/* @cost O(depth x siblings x tracks) per call; depth <= LUMILANG_MAX_DEPTH, as tree_copy_under_sibling */
/* @lv-obj-del CA1 cache_base,cache_base_inside: lv_obj_check_type*2 lv_obj_get_parent*2 lv_obj_get_style_bg_color*2 -> tree_copy_base */
/* @lv-obj-del CA1 cache_base: lv_obj_get_ext_draw_size -> tree_copy_base */
static bool tree_copy_base(uint16_t at, const lv_area_t *box, lv_color_t *base)
{
    for (uint16_t above = s_tree.n[at].parent; above != TREE_NONE; at = above, above = s_tree.n[above].parent) {
        const tree_node_t *record = &s_tree.n[above];
        if (tlook_darken_of(record).opa || tree_copy_under_sibling(above, at, box)) return false;
        if (tree_copy_plain(record, box)) {
            *base = record_get_background(record);
            return true;
        }
        if (!tree_card(record) || tree_copy_paints(above)) return false;   /* a button's or an arc's object is no plain lv_obj */
    }
    lv_area_t ground;
    return tree_ground(base, &ground) >= LV_OPA_MAX && lv_area_is_in(box, &ground, 0);
}

/* What a hosted group's kept prefix is drawn over: its record's plain background, else what lies under a record that
 * paints nothing. None under a darken of its own or of a record between, and none under any fade, where a record's
 * parts blend alone into `layer`. */
/* @cost O(trees x hosts + depth x siblings x tracks) per call; as tree_enter_of_host, tlook_fade and tree_copy_base */
static bool tree_group_base(const shapes_t *group, const lv_layer_t *layer, const lv_area_t *box, lv_color_t *base)
{
    tree_t *was;
    const tree_node_t *record = tree_enter_of_host(group, &was);
    bool found = record && layer->opa >= LV_OPA_MAX && tlook_fade(record, LV_OPA_COVER) >= LV_OPA_MAX && !tlook_darken_of(record).opa;
    if (found && tree_copy_plain(record, box)) *base = record_get_background(record);
    else if (found) found = !tree_copy_paints((uint16_t) (record - s_tree.n)) && tree_copy_base((uint16_t) (record - s_tree.n), box, base);
    tree_leave(was);
    return found;
}

/* The id a hosted group's refusal is told by: its record's. */
/* @cost O(trees x hosts + bytes) per refusal; as tree_enter_of_host and tree_node_id */
static const char *tree_group_name(const shapes_t *group, char *out, size_t capacity)
{
    tree_t *was;
    const tree_node_t *record = tree_enter_of_host(group, &was);
    ctx_t context = tree_ctx();
    if (record) tree_node_id(&context, record, out, capacity);
    tree_leave(was);
    return record && out[0] ? out : "(no id)";
}

/* What record `at`'s copy is drawn over. None for one with an opacity or a darken of its own (drawn as a layer;
 * tree_copy_shown found no opacity above), and none for one that draws past its box (its press look grows it). */
/* @cost O(depth x siblings x tracks) per call; as tlook_fade and tree_copy_base */
/* @lv-obj-del CA1 composited: lv_obj_get_layer_type lv_obj_get_style_bitmap_mask_src lv_obj_get_style_blend_mode -> tree_copy_ground */
/* @lv-obj-del CA1 composited: lv_obj_get_style_opa lv_obj_get_style_opa_layered lv_obj_get_style_recolor_opa -> tree_copy_ground */
/* @lv-obj-del CA1 composited: lv_obj_get_style_transform_rotation lv_obj_get_style_transform_scale_x -> tree_copy_ground */
/* @lv-obj-del CA1 composited: lv_obj_get_style_transform_scale_y lv_obj_get_style_transform_skew_x lv_obj_get_style_transform_skew_y -> tree_copy_ground */
/* @lv-obj-del CA1 surf_ground: lv_obj_get_ext_draw_size lv_obj_get_parent -> tree_copy_ground */
static void tree_copy_ground(uint16_t at, const lv_area_t *box, const lv_area_t *reach, surf_ground_t *ground)
{
    const tree_node_t *record = &s_tree.n[at];
    bool boxed = !memcmp(box, reach, sizeof *box);
    bool layered = tlook_fade(record, LV_OPA_COVER) < LV_OPA_MAX || tlook_darken_of(record).opa;
    ground->own = boxed && tree_fill_covers(record);
    ground->base = (lv_color_t) { 0 };
    ground->found = boxed && !layered && (ground->own || tree_copy_base(at, box, &ground->base));
}

/* The record a copy is being drawn of: surf_show()'s `draw` takes the copy's layer alone. */
static struct {
    ctx_t *context;
    uint16_t record;
    const lv_area_t *box;
} s_tree_copy;

/* @cost O(nodes x tracks + shapes x pts x rows x w) per fill; as tree_draw */
static void tree_copy_draw(lv_layer_t *layer)
{
    tree_draw(layer, s_tree_copy.context, s_tree_copy.record, s_tree_copy.box, (tree_recolor_t) { 0 });
}

/* Out of line: inlined, its id and ground would widen every level of tree_draw()'s recursion. */
/* @cost O(depth x siblings x tracks + w x h + tasks) per draw; as tree_copy_shown */
static TREE_LEAF bool tree_copy_show(lv_layer_t *layer, ctx_t *context, uint16_t at, const lv_area_t *box, const lv_area_t *reach,
                                     const lv_area_t *here, lv_color32_t above)
{
    int found = tree_side_of(s_tree.copy, sizeof *s_tree.copy, s_tree.copy_count, at);
    surf_t *surface = found < 0 ? NULL : &s_tree.copy[found].surface;
    const tree_node_t *record = &s_tree.n[at];
    if (!surface || surface->off || layer->opa < LV_OPA_MAX) return false;
    if (record->parent != TREE_NONE && tlook_fade(&s_tree.n[record->parent], LV_OPA_COVER) < LV_OPA_MAX) return false;
    surf_ground_t ground;
    tree_copy_ground(at, box, reach, &ground);
    s_tree_copy.context = context;
    s_tree_copy.record = at;
    s_tree_copy.box = box;
    const lv_area_t clip_was = layer->_clip_area;
    const lv_color32_t recolor_was = layer->recolor;
    layer->_clip_area = *here;
    layer->recolor = above;
    bool shown = surf_show(layer, surface, box, &ground, tree_copy_draw);
    s_tree_copy.box = NULL;   /* the caller's box: never kept past this draw (-Wdangling-pointer) */
    layer->_clip_area = clip_was;
    layer->recolor = recolor_was;
    if (!shown && surface->off) {
        char id[XP_PREFIX + LUMILANG_INSTANCE_ID_LEN];
        tree_node_id(context, record, id, sizeof id);
        surf_tell(id[0] ? id : "(no id)", &ground, box);
    }
    return shown;
}

/* tree_draw()'s question: record `at` drawn from its copy over `box`, made now if it is due (surf_show), the blit under
 * the darken `above` it as a layer's recolour. False: it draws directly, which it does while a copy is being drawn,
 * under an opacity from above (each part blends alone there), and once the store refused it: a layer of its own, no
 * one plain colour under it, or no room, told once by its id. */
/* @cost O(depth x siblings x tracks + w x h + tasks) per draw; as tree_copy_ground, tlook_fade and surf_show */
/* @lv-obj-del CA1 surf_redraw,surf_object_shown: lv_obj_get_coords lv_obj_redraw lv_obj_refr*2 -> tree_copy_shown */
static bool tree_copy_shown(lv_layer_t *layer, ctx_t *context, uint16_t at, const lv_area_t *box, const lv_area_t *reach,
                            const lv_area_t *here, lv_color32_t above)
{
    return s_tree.copy_count && !s_surf_filling && tree_copy_show(layer, context, at, box, reach, here, above);
}

#else
/* ---------------------------------------------------------- an image with no external RAM keeps no copy at all -- */

/* @cost O(classes + bytes) per record; as P() and tree_node_id */
static void tree_copy_read(ctx_t *context, uint16_t at, lumiv_t node)
{
    const tree_node_t *record = &s_tree.n[at];
    if (!lumiv_is_true(P(context, node, LUMIK_CACHE))) return;
    const shapes_t *group = tree_group_of(at);
    if (!(record->kind <= TK_COL || (group && !group->tick))) return;
    char id[XP_PREFIX + LUMILANG_INSTANCE_ID_LEN];
    tree_node_id(context, record, id, sizeof id);
    cache_tell_none(id[0] ? id : "(no id)");
}

static bool tree_copy_shown(lv_layer_t *layer, ctx_t *context, uint16_t at, const lv_area_t *box, const lv_area_t *reach,
                            const lv_area_t *here, lv_color32_t above)
{
    (void) layer; (void) context; (void) at; (void) box; (void) reach; (void) here; (void) above;
    return false;
}

static void tree_copy_touch(uint16_t at) { (void) at; }
static bool tree_copy_held(uint16_t at) { (void) at; return false; }
static void tree_copy_moved(void) {}
static void tree_copy_cut(uint16_t from) { (void) from; }
#endif

/* ----------------------------------------------------------------------------------------------- a `clip` record -- */

/* `clip` on a record that hosts children, read once at the build as set_clip_flag() sets it on an object: the last
 * of its classes to state it. Kept in record order. False: no memory to keep it, the build refused. */
/* @cost O(classes + reasons x len) per record; as class_paint_key and tree_refused */
static bool tree_clip_read(ctx_t *context, uint16_t at, lumiv_t node)
{
    uint8_t kind = s_tree.n[at].kind;
    bool hosts = kind <= TK_COL || kind == TK_BUTTON || kind == TK_ARC;
    if (!hosts || !lumiv_is_true(class_paint_key(context, node, LUMIK_CLIP))) return true;
    uint16_t *kept = tree_block_add(&s_tree.clip, &s_tree.clip_count, &s_tree.clip_room, sizeof *kept);
    if (kept) *kept = at;
    else tree_refused("memory");
    return kept != NULL;
}

/* What a line or a polygon under record `parent` is cut by: its radius and,
 * where that rounds, its box (`*cut` set to `box`). 0: the record states no `clip`. */
/* @cost O(clips) per call; as tree_side_of; clips = the tree's `clip` records */
/* @lv-obj-del DC1 line_parent_clip: lv_obj_get_parent lv_obj_has_flag lv_obj_get_style_radius lv_obj_get_coords -> tree_clip_of */
static int32_t tree_clip_of(uint16_t parent, lv_area_t *box, const lv_area_t **cut)
{
    if (parent == TREE_NONE || tree_side_of(s_tree.clip, sizeof s_tree.clip[0], s_tree.clip_count, parent) < 0) return 0;
    const tree_node_t *record = &s_tree.n[parent];
    if (record_get_radius(record) > 0) {
        tree_area(record, box);
        *cut = box;
    }
    return record_get_radius(record);
}

/* A record's line moved its points: the copies its record lies in are stale (line_repaint()). */
/* @cost O(trees x hosts + depth x log copies) per repaint; as tree_enter_of_host and tree_copy_touch */
static void tree_line_touch(const line_draw_t *line)
{
    tree_t *was;
    const tree_node_t *record = tree_enter_of_host(line, &was);
    if (record) tree_copy_touch((uint16_t) (record - s_tree.n));
    tree_leave(was);
}

/* --------------------------------------------------------------------------------------------- a record's shadow -- */

#if LUMILANG_SHADOW
/* One record whose classes state a shadow key, and the shadow they give it now; the list in record order. */
struct tree_shadow {
    uint16_t record;
    shadow_t shadow;
};

/* Record `at`'s shadow, or NULL: none stated, or one with no opacity, which draws none and asks for no room. */
/* @cost O(shadows) per call; as tree_side_of; shadows = the tree's records with a shadow; bounded: a binary search, log shadows steps */
LUMIV_INLINE const shadow_t *tree_shadow_of(uint16_t at)
{
    int found = s_tree.shadow_count ? tree_side_of(s_tree.shadow, sizeof *s_tree.shadow, s_tree.shadow_count, at) : -1;
    return found >= 0 && s_tree.shadow[found].shadow.opacity ? &s_tree.shadow[found].shadow : NULL;
}

/* The room past its box record `at`'s shadow asks for: shadow_room(), its object's ext draw size. 0: no shadow. */
/* @cost O(log shadows + trees x hosts) per call; as tree_shadow_of and tree_line_of */
static int32_t tree_shadow_reach(uint16_t at)
{
    const shadow_t *shadow = tree_shadow_of(at);
    return shadow ? shadow_room(shadow, tree_line_of(at)) : 0;
}

/* Record `at`'s shadow under what it paints: shadow_draw(), the object path's, with the record's radius or its line.
 * The layer carries for the call what LVGL's refresh hands the record's object: the opacity folded down to it
 * (tlook_layer_opa) and the recolour the looks over it lay. */
/* @cost O(log shadows + depth x tracks + trees x hosts + w x h + ptx x instr) per draw; as tree_shadow_of, tlook_layer_opa, tree_line_of and shadow_draw */
/* @lv-obj-del DC1 shadow_event: lv_obj_get_coords lv_obj_get_style_radius -> tree_shadow_draw */
static void tree_shadow_draw(lv_layer_t *layer, uint16_t at, const lv_area_t *box, lv_color32_t recolor)
{
    const shadow_t *shadow = tree_shadow_of(at);
    if (!shadow) return;
    const tree_node_t *record = &s_tree.n[at];
    const lv_opa_t opacity_was = layer->opa;
    const lv_color32_t recolor_was = layer->recolor;
    layer->opa = tlook_layer_opa(layer, record);
    layer->recolor = recolor;
    shadow_draw(layer, shadow, box, tree_line_of(at), record_get_radius(record));
    layer->opa = opacity_was;
    layer->recolor = recolor_was;
}

/* The shadow the node's classes state now, a later one's keys over an earlier one's and its own `style` last:
 * apply_shape_in()'s walk with the object path's read (apply_shadow_keys). False: no class states a shadow key. */
/* @cost O(classes x keys) per call; classes <= 8 (LUMILANG_NODE_CLASSES), as shadow_states and apply_shadow_keys */
static bool tree_shadow_stated(ctx_t *context, lumiv_t node, shadow_t *shadow)
{
    bool stated = false;
    shadow_default(shadow);
    resolve_node_classes(context, node);
    for (int class_index = 0; class_index < context->n_cls; class_index++) {
        lumiv_t style = cls_node(context, class_index);
        if (!shadow_states(style)) continue;
        apply_shadow_keys(context, style, lumiv_get(style, LUMIK_WHEN), shadow);
        stated = true;
    }
    return stated;
}

/* A place for record `at` in the list, kept in record order: the build adds records in order, a patch moves the
 * later ones up. -1: no room, refused by name. */
/* @cost O(shadows + reasons x len) per call; as tree_block_add and tree_refused; shadows = the tree's records with a shadow */
static int tree_shadow_add(uint16_t at)
{
    struct tree_shadow *added = tree_block_add(&s_tree.shadow, &s_tree.shadow_count, &s_tree.shadow_room, sizeof *s_tree.shadow);
    if (!added) {
        tree_refused("memory");
        return -1;
    }
    added->record = at;   /* the rest of a new block is zero */
    return tree_side_place(s_tree.shadow, sizeof *s_tree.shadow, s_tree.shadow_count);
}

/* Record `at`'s shadow read from its classes and kept: made the first time a class states a shadow key, and left
 * with no opacity once none does. A line keeps the reach its repaint takes (shadow_line_reach()).
 * `*moved`: what is drawn changed. False: no room to keep it. */
/* @cost O(classes x keys + shadows + trees x hosts) per read; as tree_shadow_stated, tree_shadow_add and tree_line_of */
static bool tree_shadow_read(ctx_t *context, uint16_t at, lumiv_t node, bool *moved)
{
    shadow_t shadow;
    bool stated = tree_shadow_stated(context, node, &shadow);
    int found = s_tree.shadow_count ? tree_side_of(s_tree.shadow, sizeof *s_tree.shadow, s_tree.shadow_count, at) : -1;
    if (!stated && found < 0) return true;
    if (!stated) shadow.opacity = 0;
    if (found < 0) found = tree_shadow_add(at);
    if (found < 0) return false;
    *moved = memcmp(&s_tree.shadow[found].shadow, &shadow, sizeof shadow) != 0;
    s_tree.shadow[found].shadow = shadow;
    line_draw_t *line = tree_line_of(at);
    if (line) shadow_line_reach(&shadow, line);
    return true;
}

/* Record `at`, whose `class` picks by the state, read again (tree_pick_reread): the classes it has now may state another
 * shadow, or none; the room the old and the new one take repaints. */
/* @cost O(classes x keys + shadows + trees x hosts + areas x areas) per patch; as tree_shadow_read and tree_invalidate */
static void tree_compose_patch(ctx_t *context, uint16_t at, lumiv_t node)
{
    int32_t reach = tree_shadow_reach(at);
    bool moved = false;
    tree_shadow_read(context, at, node, &moved);
    if (moved) tree_invalidate(&s_tree.n[at], reach);   /* the old shadow's room; the new one is in the reach */
}

#else
/* ------------------------------------------------------------------ a build with no shadow code draws none here -- */

static int32_t tree_shadow_reach(uint16_t at) { (void) at; return 0; }
static void tree_shadow_draw(lv_layer_t *layer, uint16_t at, const lv_area_t *box, lv_color32_t recolor)
{
    (void) layer; (void) at; (void) box; (void) recolor;
}
static bool tree_shadow_read(ctx_t *context, uint16_t at, lumiv_t node, bool *moved)
{
    (void) context; (void) at; (void) node; (void) moved;
    return true;
}
static void tree_compose_patch(ctx_t *context, uint16_t at, lumiv_t node) { (void) context; (void) at; (void) node; }
#endif

/* @cost O(classes x keys + log hosts + shapes + shadows + reasons x len) per record; as tree_copy_read, tree_clip_read and tree_shadow_read */
static bool tree_compose_read(ctx_t *context, uint16_t at, lumiv_t node)
{
    bool moved = false;
    tree_copy_read(context, at, node);
    return tree_clip_read(context, at, node) && tree_shadow_read(context, at, node, &moved);
}

/* The copies from `copies` on, the clips from `clips` and the shadows from `shadows` let go of. */
/* @cost O(copies) per cut; as tree_copy_cut */
static void tree_compose_cut(uint16_t copies, uint16_t clips, uint16_t shadows)
{
    tree_copy_cut(copies);
    s_tree.clip_count = clips;
    s_tree.shadow_count = shadows;
}
#endif
