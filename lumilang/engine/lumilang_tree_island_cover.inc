/* The records' kinds, the reasons a build is refused for, counted by name, and the walk before a build that names and
 * counts the keys no record reads (SPEC section 10) and marks what the document's records read of it (tree_t.marks).
 * Included by lumilang_tree.inc. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* ------------------------------------------------------------------------------------------------------ reasons -- */

#define TREE_REASONS 4u   /* the reasons one build keeps by name; one past them is counted in `lost` */

typedef struct {
    char name[30];
    uint16_t nodes;   /* the times it was filed */
} tree_reason_t;

static struct {
    tree_reason_t reason[TREE_REASONS];
    uint16_t count, lost;
    uint32_t refused;       /* documents refused since the start: no test counter, so a board image keeps it */
} s_tree_reasons;
static char s_tree_refusal[sizeof s_tree_reasons.reason[0].name + 24];   /* the last refusal's reasons, as its log line names them */

/* A reason called `what:name`: a document key, a kind, a limit. */
/* @cost O(reasons x len) per call; reasons <= TREE_REASONS, len <= 30 */
static void tree_reason_once(const char *what, const char *name)
{
    char full[sizeof s_tree_reasons.reason[0].name];
    snprintf(full, sizeof full, "%s:%s", what, name ? name : "other");
    for (uint16_t at = 0; at < s_tree_reasons.count; at++)
        if (!strcmp(s_tree_reasons.reason[at].name, full)) {
            s_tree_reasons.reason[at].nodes++;
            return;
        }
    if (s_tree_reasons.count >= TREE_REASONS) {
        s_tree_reasons.lost++;
        return;
    }
    memcpy(s_tree_reasons.reason[s_tree_reasons.count].name, full, sizeof full);
    s_tree_reasons.reason[s_tree_reasons.count++].nodes = 1;
}

/* A build a limit refused, named in the report. */
/* @cost O(reasons x len) per call; as tree_reason_once */
static void tree_refused(const char *name)
{
    tree_reason_once("limit", name);
}

/* Every part met through s_part_left_out kept: neither a build nor a show (tree_show()) need ask. */
#define TREE_PARTS_ALL_KEPT (!LUMILANG_FACE_REFUSE && LUMILANG_EASE && LUMILANG_TIMED && LUMILANG_MATH && LUMILANG_COLOR_VALUES && (!LUMILANG_TEXT_INPUT || INPUT_PARTS_KEPT) && (!LUMILANG_FILL || FILL_PARTS_KEPT) \
                             && (!LUMILANG_IMAGES || LUMILANG_IMAGE_TRANSFORM) && (!LUMILANG_SCENE3D || SCENE3D_PARTS_KEPT) \
                             && (!LUMILANG_SHAPES || SHAPE_PARTS_KEPT))

/* Whether the build met no part this image leaves out (s_part_left_out); else it is filed as part:<name>. @req UI-208 */
/* @cost O(reasons x len) per call; as tree_reason_once */
static bool tree_parts_kept(void)
{
    if (TREE_PARTS_ALL_KEPT || !s_part_left_out) return true;
    tree_reason_once("part", s_part_left_out);
    s_part_left_out = NULL;
    return false;
}

static void tree_reasons_reset(void)
{
    s_tree_reasons.count = s_tree_reasons.lost = 0;
    s_tree_sized = false;
}

/* A build refused for a size limit, named in the report: LUMILANG_ERR_INVALID_SIZE, not a kind the records lack. */
/* @cost O(reasons x len) per call; as tree_refused */
static void tree_refused_size(const char *name)
{
    s_tree_sized = true;
    tree_refused(name);
}

/* A document refused: counted, and its reasons kept as the first and how many more, since a refused screen load builds
 * the document before it again. */
static void tree_refusal(void)
{
    s_tree_reasons.refused++;
    if (!s_tree_reasons.count)
        snprintf(s_tree_refusal, sizeof s_tree_refusal, "no reason filed");
    else if (s_tree_reasons.count == 1)
        snprintf(s_tree_refusal, sizeof s_tree_refusal, "%s", s_tree_reasons.reason[0].name);
    else
        snprintf(s_tree_refusal, sizeof s_tree_refusal, "%s and %u more", s_tree_reasons.reason[0].name, (unsigned) (s_tree_reasons.count - 1 + s_tree_reasons.lost));
}

unsigned lumilang_records_refused(const char **reasons)
{
    if (reasons) *reasons = s_tree_refusal;
    return s_tree_reasons.refused;
}

/* render_harness's @@RECORDS line: reason `index` of the last build and the times it was filed; false past the last. */
bool lumilang_records_reason_debug(unsigned index, const char **name, unsigned *nodes)
{
    if (index >= s_tree_reasons.count) return false;
    *name = s_tree_reasons.reason[index].name;
    *nodes = s_tree_reasons.reason[index].nodes;
    return true;
}

/* -------------------------------------------------------------------------------------------------------- kinds -- */

/* The kinds, by TK_*: the document's word for each and its bit in KNOWN_KINDS (which keys it reads). */
static const struct { uint16_t type, reads; const char *name; } TREE_KIND[] = {
    [TK_BOX] = { LUMIVV_BOX, K_BOX, "box" },             [TK_ROW] = { LUMIVV_ROW, K_ROW, "row" },
    [TK_COL] = { LUMIVV_COL, K_ROW, "col" },             [TK_SPACER] = { LUMIVV_SPACER, K_SPACER, "spacer" },
    [TK_LABEL] = { LUMIVV_LABEL, K_LABEL, "label" },     [TK_BUTTON] = { LUMIVV_BUTTON, K_BUTTON, "button" },
#if LUMILANG_IMAGES
    [TK_IMAGE] = { LUMIVV_IMAGE, K_IMAGE, "image" },
#endif
#if LUMILANG_SLIDER
    [TK_SLIDER] = { LUMIVV_SLIDER, K_SLIDER, "slider" },
#endif
#if LUMILANG_BAR
    [TK_BAR] = { LUMIVV_BAR, K_BAR, "bar" },
#endif
#if LUMILANG_ARC
    [TK_ARC] = { LUMIVV_ARC, K_ARC, "arc" },
#endif
#if LUMILANG_TOGGLE
    [TK_TOGGLE] = { LUMIVV_TOGGLE, K_TOGGLE, "toggle" },
#endif
#if LUMILANG_SHAPES
    [TK_SHAPES] = { LUMIVV_SHAPES, K_SHAPES, "shapes" },
#endif
#if LUMILANG_LINES
    [TK_LINE] = { LUMIVV_LINE, K_LINE, "line" }, [TK_POLYGON] = { LUMIVV_POLYGON, K_POLYGON, "polygon" },
#endif
#if LUMILANG_TEXT_INPUT
    [TK_INPUT] = { LUMIVV_INPUT, K_INPUT, "input" },
#endif
};

/* @cost O(kinds) per node; kinds <= 15 */
static int tree_kind(int type)
{
    for (size_t kind = 0; kind < sizeof TREE_KIND / sizeof TREE_KIND[0]; kind++)
        if ((!KINDS_LEFT_OUT || TREE_KIND[kind].name) && TREE_KIND[kind].type == type) return (int) kind;
    return -1;
}

#if GROUPS_AS_BOXES
/* shapes: a key a group's box states that draws as the group draws it; another (anchor, rotate, children, a min- or
 * max- side, drag ...) the box layout reads its own way. */
static bool tree_group_box_key(int key)
{
    return key == LUMIK_TYPE || key == LUMIK_ID || key == LUMIK_CLASS || key == LUMIK_STYLE || key == LUMIK_WIDTH || key == LUMIK_HEIGHT
        || key == LUMIK_AT || key == LUMIK_HIDDEN || key == LUMIK_ON;
}

/* shapes: a side a group's box states that the box layout reads as the group does: px, mm, a whole percent up to 100,
 * fill, content or a value. Not a written fraction of a percent, which the layout rounds and the group truncates, nor
 * another (a percent past 100, a fraction of a px), which the group reads as its whole side and the layout as 0. */
static bool tree_group_box_side(lumiv_t side)
{
    if (!lumiv_ok(side) || lumiv_type(side) == LUMIN_INT || lumiv_is_bound(side)) return true;
    int word = lumiv_is_str(side) ? lumiv_vocab(side) : LUMIVV_FREE;
    if (word == LUMIVV_PCT) return luminode_int(side.d, side.h) % 100 == 0;
    return word == LUMIVV_FILL || word == LUMIVV_HUG || word == LUMIVV_MM;
}

/* shapes: a group's child a box draws as the group would: a box stating only tree_group_box_key()'s keys and sides of
 * tree_group_box_side(), or (`nests`) a repeat of such boxes with no `as`. */
/* @cost O(children x keys) per child; a repeat's children, one level */
static bool tree_group_box(lumiv_t child, bool nests)
{
    int type = lumiv_vocab(lumiv_get(child, LUMIK_TYPE));
    if (type == LUMIVV_REPEAT && nests && !lumiv_ok(lumiv_get(child, LUMIK_AS))) {
        LUMIV_FOREACH(inner, lumiv_get(child, LUMIK_CHILDREN)) if (!tree_group_box(inner, false)) return false;
        return true;
    }
    if (type != LUMIVV_BOX) return false;
    LUMIV_FOREACH(member, child) if (!tree_group_box_key(lumiv_key(member))) return false;
    return tree_group_box_side(lumiv_get(child, LUMIK_WIDTH)) && tree_group_box_side(lumiv_get(child, LUMIK_HEIGHT));
}

/* A node's kind by its type, as tree_kind(); a group of boxes alone is a box, its boxes records read under TK_SHAPES
 * (tree_flow_kind()) and drawn as the group draws them. Not one with a `binding` or a `camera`, or one reading the
 * clock, which only a group's own frames move, nor one stating a border, which the group draws its boxes over and the
 * box layout insets them by. @req UI-208 */
/* @cost O(kinds + nodes + len + classes + children x inner x keys) per node; as tree_kind, subtree_reads_tick, tree_key, and tree_group_box on each child */
static int tree_node_kind(ctx_t *context, lumiv_t node, lumiv_t type)
{
    int vocabulary = lumiv_is_str(type) ? lumiv_vocab(type) : -1;
    if (vocabulary != LUMIVV_SHAPES) return vocabulary < 0 ? -1 : tree_kind(vocabulary);
    if (lumiv_ok(lumiv_get(node, LUMIK_BINDING)) || lumiv_ok(lumiv_get(node, LUMIK_CAMERA)) || subtree_reads_tick(context, node)) return -1;
    if (lumiv_ok(tree_key(context, node, LUMIK_BORDER_WIDTH))) return -1;
    LUMIV_FOREACH(child, lumiv_get(node, LUMIK_CHILDREN)) if (!tree_group_box(child, true)) return -1;
    return TK_BOX;
}
#else
#define tree_node_kind(context, node, type) (lumiv_is_str(type) ? tree_kind(lumiv_vocab(type)) : -1)   /* as tree_kind() */
#endif

/* The kind record `at`'s children are read under: its own, or TK_SHAPES for a box that stands for a group (tree_node_kind()). */
static int tree_flow_kind(const ctx_t *context, uint16_t at)
{
    const tree_node_t *record = &s_tree.n[at];
    if (!GROUPS_AS_BOXES || record->kind != TK_BOX) return record->kind;
    lumiv_t type = lumiv_get(lumiv_at_scope(context->doc, record->node, record->scope), LUMIK_TYPE);
    return lumiv_vocab(type) == LUMIVV_SHAPES ? TK_SHAPES : TK_BOX;
}

#define TCK(kind) KIND_BIT(kind)   // namecheck: ok TCK is this macro's name since before the parts
#define TCK_DRAWN 0xFFu   /* box, row, col, spacer, label, button, image, slider */
#define TCK_SHAPE (TCK(TK_LINE) | TCK(TK_POLYGON))   /* shapes: a line or a polygon the layout places */
#define TCK_ALL (TCK_DRAWN | TCK(TK_SHAPES) | TCK(TK_BAR) | TCK_SHAPE | TCK(TK_ARC) | TCK(TK_TOGGLE) | TCK(TK_INPUT))
#define TCK_KIND_PAINT (TCK(TK_IMAGE) | TCK_SHAPE)   /* paint: the kinds a class paints a box under, as a card's (tree_painted()) */

/* A kind whose value a finger changes, which its own `on.change` reports (SPEC section 7); on any other it is unread. */
static bool tree_kind_changes(int kind) { return TCK(kind) & (TCK(TK_TOGGLE) | TCK(TK_SLIDER) | TCK(TK_ARC) | TCK(TK_INPUT)); }

/* Whether the node's `each` is a list the objects realise as its viewport scrolls (each_scrolls_along(): a row or a col
 * that scrolls along the line its items form). */
static bool tree_list_scrolls(ctx_t *c, lumiv_t node, int kind)
{
    flow_t flow = lumiv_ok(P(c, node, LUMIK_COLUMNS)) ? FLOW_GRID : kind == TK_ROW ? FLOW_ROW : kind == TK_COL ? FLOW_COL : FLOW_NONE;
    return each_scrolls_along(c, node, flow, lumiv_is_true(P(c, node, LUMIK_WRAP)));
}

/* An instance is its definition's root read in the instance's scope, as build_instance() has it, and that root may be
 * an instance again; any other node is itself. A record keeps the node and the scope it was read in, so every later
 * read of it (a patch, a look, a tap's `set`) is in that scope. */
/* @cost O(depth x scopes) per node; depth <= LUMILANG_MAX_DEPTH, scopes <= 2047 (lumis_find searches linearly) */
static lumiv_t tree_instance_hops(const ctx_t *context, lumiv_t node, uint8_t *hops)
{
    for (*hops = 0; *hops < LUMILANG_MAX_DEPTH; ++*hops) {
        lumiv_t root = instance_root_of(context, node);
        if (!lumiv_ok(root)) return node;
        node = root;
    }
    return node;
}

/* @cost O(depth x scopes) per node; as tree_instance_hops */
static lumiv_t tree_instance(const ctx_t *context, lumiv_t node)
{
    uint8_t hops;
    return tree_instance_hops(context, node, &hops);
}

/* ---------------------------------------------------------------------------------------------------- the walk -- */

/* 1: the walk names and counts the keys no record reads, a host's and the browser's diagnostic; 0: a chip image's. */
#ifndef LUMILANG_IGNORED_COUNT
#define LUMILANG_IGNORED_COUNT 1
#endif

/* Key `name` (`length` bytes) on a node of `kind` is not read: counted and named, the document drawn (SPEC section 10). */
static void tree_ignored(ctx_t *context, const char *name, unsigned length, int kind)
{
    context->rep->ignored_props++;
    LUMILOG(W, 12, "'%.*s' on a %s is not read here", (int) length, name ? name : "", TREE_KIND[kind].name);
}

/* Key `member` of a node of `kind`, or of a size of its `when`: counted if it is nameless or no node of the kind reads
 * it (KNOWN_KINDS, the schema's). @req FMT-1 */
/* @cost O(len) per key; as luminode_key_span */
static void tree_walk_count(ctx_t *c, lumiv_t member, int kind)
{
    int key = lumiv_key(member);
    if (key == LUMIK_NONE || (key != LUMIK_UNKNOWN && (KNOWN_KINDS[key] & TREE_KIND[kind].reads))) return;
    unsigned length = 0;
    const char *name = luminode_key_span(member.d, member.h, &length);
    tree_ignored(c, name, length, kind);
}

/* Whether a node's own `style` holds a nameless key, or a size of its `when` does: its keys are counted as a class's. */
/* @cost O(keys) per style; keys <= 48 (schema $defs/style), one `when` level; bounded: the size loop runs for the one `when` member and its patches' keys are counted in keys */
static bool tree_walk_nameless(lumiv_t style)
{
    LUMIV_FOREACH(member, style) {
        int key = lumiv_key(member);
        if (key == LUMIK_UNKNOWN) return true;
        lumiv_t when = key == LUMIK_WHEN ? lumiv_val(member) : lumiv_none();
        if (lumiv_is_obj(when)) LUMIV_FOREACH(size, when)
            if (lumiv_is_obj(size)) LUMIV_FOREACH(patch, size) if (lumiv_key(patch) == LUMIK_UNKNOWN) return true;
    }
    return false;
}

/* Whether `motion` asks for its node's entrance, `reveal` (tlook_reveal()). Its `kind` is read alone: lumiv_get() would
 * take one of the two key index slots the walk's node reads keep (MEMBER_INDEX_SLOTS). */
/* @cost O(keys) per call; keys = the motion's members, a handful */
static bool motion_reveals(lumiv_t motion)
{
    unsigned length = 0;
    lumiv_t kind = lumiv_is_obj(motion) ? lumiv_in(motion, luminode_get(motion.d, motion.h, LUMIK_KIND)) : lumiv_none();
    const char *name = lumiv_is_str(kind) ? lumiv_span(kind, &length) : NULL;
    return name && length == 6 && !memcmp(name, "reveal", 6);
}

/* A node's `motion`: a reveal marks the document (TREE_REVEALS); an ambient kind on a box, a row or a col, which nothing
 * draws there, is named in the log and counted as apply_ambient() names it; `none` is no ambient kind. */
/* @cost O(len) per key; as lumiv_span */
static uint8_t tree_walk_motion(ctx_t *c, lumiv_t motion, int kind)
{
    if (LUMILANG_TIMED && motion_reveals(motion)) return TREE_REVEALS;
    if (kind > TK_COL) return 0;
    unsigned length = 0;
    lumiv_t name = lumiv_get(motion, LUMIK_KIND);
    const char *text = lumiv_is_str(name) ? lumiv_span(name, &length) : NULL;
    if (!text || lumiv_vocab(name) != LUMIVV_NONE) motion_declared(c, text, length, lumilang_theme_cfg()->display);
    return 0;
}

/* An `on.change` on a kind without a value of its own, unless it watches a state key (look_eval() plays it). */
/* @cost O(verbs) per node; verbs <= 8 */
static void tree_walk_change(ctx_t *c, lumiv_t on, int kind)
{
    if (!(TCK(kind) & TCK_DRAWN) || tree_kind_changes(kind)) return;
    LUMIV_FOREACH(verb, on)
        if (lumiv_key(verb) == LUMIK_CHANGE && !is_cond_ref(lumiv_val(verb))) tree_ignored(c, "on.change", sizeof "on.change" - 1, kind);
}

/* What no record of `kind` reads in node key `key` beyond its name: its `when` sizes' keys, its own style's nameless
 * keys, an `on.change` (tree_walk_change()), an arc's `each`, a line's `ticks` and `needle`. @req FMT-2 */
/* @cost O(keys) per key; keys <= 48, one `when` level, as tree_walk_count and count_ignored_style_body; bounded: the size loop runs for the one `when` member and its patches' keys are counted in keys */
static void tree_walk_unread(ctx_t *c, int key, lumiv_t value, int kind)
{
    bool object = lumiv_is_obj(value);
    if (key == LUMIK_WHEN && object) LUMIV_FOREACH(size, value) {
        if (!lumiv_is_obj(size)) break;
        LUMIV_FOREACH(patch, size) tree_walk_count(c, patch, kind);
    }
    if (key == LUMIK_STYLE && object && tree_walk_nameless(value)) count_ignored_style_body(c, value, "(inline)", 8, false, true, NULL);
    if (key == LUMIK_ON && object) tree_walk_change(c, value, kind);
    if ((kind == TK_ARC && key == LUMIK_EACH) || (kind == TK_LINE && (key == LUMIK_TICKS || key == LUMIK_NEEDLE))) {
        const char *name = lumilang_key_name(key);
        tree_ignored(c, name, (unsigned) strlen(name), kind);
    }
}

/* Node key `member` of a node of `kind`: counted if no record reads it (tree_walk_count(), tree_walk_unread()); its
 * `motion` read (tree_walk_motion()), a reveal marking the document in `*marks`. */
/* @cost O(keys) per key; as tree_walk_unread */
static void tree_walk_key(ctx_t *c, lumiv_t member, int kind, uint8_t *marks)
{
    int key = lumiv_key(member);
    if (LUMILANG_IGNORED_COUNT) tree_walk_count(c, member, kind);
    lumiv_t value = lumiv_val(member);
    if (key == LUMIK_MOTION && lumiv_is_obj(value)) *marks |= tree_walk_motion(c, value, kind);
    if (LUMILANG_IGNORED_COUNT && lumiv_ok(value)) tree_walk_unread(c, key, value, kind);
}

/* Whether class `style` paints a box under a node of `kind`, a picture, a line or a polygon (apply_box_paint(), or a
 * fill key, fill_key()). */
/* @cost O(keys) per class */
static bool tree_class_box(lumiv_t style, int kind)
{
    if (lumiv_is_obj(style)) LUMIV_FOREACH(member, style) {
        int key = lumiv_key(member);
        if (fill_key(key)) return true;
        bool paints = key == LUMIK_BACKGROUND_COLOR || key == LUMIK_BORDER_COLOR || key == LUMIK_GRADIENT_TO || (key == LUMIK_FILL_COLOR && kind == TK_IMAGE);
        if (paints && lumiv_ok(lumiv_val(member))) return true;
    }
    return false;
}

/* Whether a class of `node`, a picture, a line or a polygon, paints a box under it: its own style, its classes, or with
 * a `class` a value picks every class of the document. */
/* @cost O(classes x keys) per node; as resolve_node_classes */
static bool tree_walk_paints(ctx_t *c, lumiv_t node, int kind)
{
    if (!(TCK(kind) & TCK_KIND_PAINT)) return false;
    lumiv_t names = lumiv_get(node, LUMIK_CLASS), own = lumiv_val(lumiv_get(node, LUMIK_STYLE));
    if (tree_class_box(own, kind)) return true;
    if (value_is(lumiv_val(names))) LUMIV_FOREACH(style, c->styles) if (tree_class_box(style, kind)) return true;
    if (!lumiv_ok(names)) return false;
    resolve_node_classes(c, node);
    for (int index = 0; index < c->n_cls - (lumiv_ok(lumiv_get(node, LUMIK_STYLE)) ? 1 : 0); index++)
        if (tree_class_box(cls_node(c, index), kind)) return true;
    return false;
}

/* What node key `member` marks the document for (tree_t.marks): a `bind` its kind ignores, which its record looks up to
 * count (tree_drag_read()); a `touch-action`, which its record reads (tree_claim_read()). */
static uint8_t tree_walk_mark(lumiv_t member, int kind)
{
    int key = lumiv_key(member);
    if ((key != LUMIK_BIND || kind == TK_SLIDER || kind == TK_ARC) && key != LUMIK_TOUCH_ACTION) return 0;
    return lumiv_ok(lumiv_val(member)) ? (key == LUMIK_BIND ? TREE_BIND_IGNORED : TREE_STRIP_CLAIM) : 0;
}

/* Node `node`'s own keys, in its instance's scope: its kind, -1 for none of the table's, TK_SPACER for
 * build_placeholder()'s card, whose keys no record reads. `*marks`: what they mark the document for. */
/* @cost O(keys x keys + classes x keys + children x inner x keys) per node; as tree_walk_key, tree_walk_paints and tree_node_kind */
static TREE_LEAF int tree_walk_own(ctx_t *c, lumiv_t node, uint8_t *marks)
{
    node = tree_instance(c, node);   /* kinds: an instance is its definition's root, in its scope, as the records build it */
    scope_read_in(c, node.s);
    c->cls_valid = false;
    lumiv_t type = lumiv_get(node, LUMIK_TYPE);
    int kind = tree_node_kind(c, node, type);
    if (kind < 0) return lumiv_is_str(type) && !node_kind_known(lumiv_vocab(type)) ? TK_SPACER : -1;
    LUMIV_FOREACH(member, node) {
        tree_walk_key(c, member, kind, marks);
        *marks |= tree_walk_mark(member, kind);
    }
    if (!(*marks & TREE_BOX_PAINT) && tree_walk_paints(c, node, kind)) *marks |= TREE_BOX_PAINT;
    return kind;
}

/* The subtree at `node`. A `repeat` is no record: its children are walked once per instance (tree_add_repeat()); a
 * shapes group's children are its shapes, a spacer and a placeholder hold none. */
/* @cost O(nodes x (keys x keys + classes x keys)) per subtree; as tree_walk_own; depth <= LUMILANG_MAX_DEPTH; bounded: a child is walked once per copy it stands in, which the nodes factor counts */
static void tree_walk(ctx_t *context, lumiv_t node, uint8_t *marks, int depth)
{
    if (depth >= LUMILANG_MAX_DEPTH) return;   /* tree_add() refuses the document there: nothing deeper is walked */
    lumiv_t type = lumiv_get(node, LUMIK_TYPE);
    bool repeat = lumiv_is_str(type) && lumiv_vocab(type) == LUMIVV_REPEAT;
    int kind = repeat ? -1 : tree_walk_own(context, node, marks);
    if (kind == TK_SHAPES || kind == TK_SPACER) return;
    lumiv_t copy = repeat ? repeat_copy_children(context, node, 0) : lumiv_none();
    bool copies = lumiv_ok(copy);
    if (!copies) copy = lumiv_get(tree_instance(context, node), LUMIK_CHILDREN);
    for (int32_t index = 0; lumiv_ok(copy); copy = copies ? repeat_copy_children(context, node, ++index) : lumiv_none())   /* a repeat of instances: each copy's children in its scope */
        if (lumiv_is_arr(copy)) LUMIV_FOREACH(child, copy) if (lumiv_is_obj(child)) tree_walk(context, child, marks, depth + 1);
}

/* A screen document's walk: its root, then every layer's root, up or not (one that shows later is built from the same
 * rows). What it marks the document for: TREE_BOX_PAINT, TREE_BIND_IGNORED, TREE_STRIP_CLAIM. */
/* @cost O(nodes x (keys x keys + classes x keys)) per document; as tree_walk; bounded: a layer's nodes are the document's, counted in nodes */
static uint8_t tree_walk_document(ctx_t *c, lumiv_t doc, lumiv_t root)
{
    uint8_t marks = 0;
    uint16_t scope = c->fs;
    if (doc.d->keys_seen & LUMINODE_SEEN_TRANSITION) marks |= TREE_TRANSITIONS;   /* the parser noted one: a document that states none reads none per node */
    tree_walk(c, root, &marks, 0);
    if (LUMILANG_DOC_LAYERS) LUMIV_FOREACH(layer, lumiv_get(doc, LUMIK_LAYERS)) {
        lumiv_t top = lumiv_get(layer, LUMIK_ROOT);
        if (lumiv_is_obj(top)) tree_walk(c, top, &marks, 0);
    }
    c->fs = scope;
    c->cls_valid = false;
    return marks;
}
