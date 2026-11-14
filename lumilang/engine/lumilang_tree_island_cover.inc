/* The records' refusal table: one row per kind and one per key the records draw as main's objects do, the walk that
 * holds a document to those rows once before it is built, and the reasons it is refused for, counted by name. Included by
 * lumilang_tree.inc. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* ------------------------------------------------------------------------------------------------------ reasons -- */

#define TREE_REASONS 48u   /* the reasons one document's count keeps by name; one past them is counted in `lost` */

typedef struct {
    char name[30];
    uint16_t nodes, sole;   /* the nodes that have it, and those that have no other */
} tree_reason_t;

static struct {
    tree_reason_t reason[TREE_REASONS];
    uint16_t count, lost;
    uint32_t walked;        /* the nodes of the last screen document the cover walk counted */
    uint32_t refused;       /* documents refused since the start: no test counter, so a board image keeps it */
} s_tree_cover;
static char s_tree_refusal[sizeof s_tree_cover.reason[0].name + 24];   /* the last refusal's reasons, as its log line names them */

/* The reason called `what:name` and `detail`, found or added; -1 with the table full. */
/* @cost O(reasons x len) per call; reasons <= TREE_REASONS, len <= 30 */
static int tree_reason(const char *what, const char *name, const char *detail)
{
    char full[sizeof s_tree_cover.reason[0].name];
    snprintf(full, sizeof full, "%s:%s%s", what, name ? name : "other", detail ? detail : "");
    for (uint16_t at = 0; at < s_tree_cover.count; at++)
        if (!strcmp(s_tree_cover.reason[at].name, full)) return at;
    if (s_tree_cover.count >= TREE_REASONS) {
        s_tree_cover.lost++;
        return -1;
    }
    memcpy(s_tree_cover.reason[s_tree_cover.count].name, full, sizeof full);
    s_tree_cover.reason[s_tree_cover.count].nodes = s_tree_cover.reason[s_tree_cover.count].sole = 0;
    return s_tree_cover.count++;
}

/* A reason that stands for itself: a document key, a host, a limit. */
/* @cost O(reasons x len) per call; as tree_reason */
static void tree_reason_once(const char *what, const char *name)
{
    int at = tree_reason(what, name, NULL);
    if (at >= 0) s_tree_cover.reason[at].nodes++;
}

/* A build a limit refused, named in the report. */
/* @cost O(reasons x len) per call; as tree_reason */
static void tree_refused(const char *name)
{
    tree_reason_once("limit", name);
}

/* A document refused: counted, and its reasons kept as the first and how many more, since a refused screen load walks the
 * document before it again. */
static void tree_refusal(void)
{
    s_tree_cover.refused++;
    if (!s_tree_cover.count)
        snprintf(s_tree_refusal, sizeof s_tree_refusal, "no reason filed");
    else if (s_tree_cover.count == 1)
        snprintf(s_tree_refusal, sizeof s_tree_refusal, "%s", s_tree_cover.reason[0].name);
    else
        snprintf(s_tree_refusal, sizeof s_tree_refusal, "%s and %u more", s_tree_cover.reason[0].name, (unsigned) (s_tree_cover.count - 1 + s_tree_cover.lost));
}

unsigned lumilang_records_refused(const char **reasons)
{
    if (reasons) *reasons = s_tree_refusal;
    return s_tree_cover.refused;
}

/* render_harness's @@RECORDS line: reason `index` of the last document walked and the nodes that have it; false past the last. */
bool lumilang_records_reason_debug(unsigned index, const char **name, unsigned *nodes)
{
    if (index >= s_tree_cover.count) return false;
    *name = s_tree_cover.reason[index].name;
    *nodes = s_tree_cover.reason[index].nodes;
    return true;
}

/* -------------------------------------------------------------------------------------------------- cover table -- */

/* The kinds, by TK_*: the document's word for each, its bit in KNOWN_KINDS (which keys it reads), and the type a dump
 * gives the object it stands for. */
static const struct { uint16_t type, reads; const char *name, *dumped; } TREE_KIND[] = {
    [TK_BOX] = { LUMIVV_BOX, K_BOX, "box", "obj" },             [TK_ROW] = { LUMIVV_ROW, K_ROW, "row", "obj" },
    [TK_COL] = { LUMIVV_COL, K_ROW, "col", "obj" },             [TK_SPACER] = { LUMIVV_SPACER, K_SPACER, "spacer", "obj" },
    [TK_LABEL] = { LUMIVV_LABEL, K_LABEL, "label", "label" },   [TK_BUTTON] = { LUMIVV_BUTTON, K_BUTTON, "button", "button" },
    [TK_IMAGE] = { LUMIVV_IMAGE, K_IMAGE, "image", "image" },   [TK_SLIDER] = { LUMIVV_SLIDER, K_SLIDER, "slider", "slider" },
    [TK_SHAPES] = { LUMIVV_SHAPES, K_SHAPES, "shapes", "obj" }, [TK_BAR] = { LUMIVV_BAR, K_BAR, "bar", "bar" },
    [TK_LINE] = { LUMIVV_LINE, K_LINE, "line", "obj" },         [TK_POLYGON] = { LUMIVV_POLYGON, K_POLYGON, "polygon", "obj" },   /* shapes */
    [TK_ARC] = { LUMIVV_ARC, K_ARC, "arc", "arc" },             [TK_TOGGLE] = { LUMIVV_TOGGLE, K_TOGGLE, "toggle", "toggle" },
    [TK_INPUT] = { LUMIVV_INPUT, K_INPUT, "input", "input" },   /* controls */
};

/* @cost O(kinds) per node; kinds <= 15 */
static int tree_kind(int type)
{
    for (size_t kind = 0; kind < sizeof TREE_KIND / sizeof TREE_KIND[0]; kind++)
        if (TREE_KIND[kind].type == type) return (int) kind;
    return -1;
}

enum { TC_NODE = 1, TC_CLASS = 2, TC_LOOK = 4 };   /* where a key is covered: on a node, in a class, in a `while` entry */
#define TCK(kind) (1u << (kind))
#define TCK_DRAWN 0xFFu   /* round 2's kinds: box, row, col, spacer, label, button, image, slider */
#define TCK_SHAPE (TCK(TK_LINE) | TCK(TK_POLYGON))   /* shapes: a line or a polygon the layout places */
#define TCK_ALL (TCK_DRAWN | TCK(TK_SHAPES) | TCK(TK_BAR) | TCK_SHAPE | TCK(TK_ARC) | TCK(TK_TOGGLE) | TCK(TK_INPUT))
#define TCK_VALUED (TCK(TK_BAR) | TCK(TK_SLIDER))
#define TCK_FLOW (TCK(TK_ROW) | TCK(TK_COL))
#define TCK_BOXES (TCK_FLOW | TCK(TK_BOX))
#define TCK_HOSTS (TCK_BOXES | TCK(TK_BUTTON))
#define TCK_FILLED (TCK_HOSTS | TCK(TK_SPACER))
#define TCK_PAINTED (TCK_FILLED | TCK(TK_LABEL) | TCK(TK_ARC))   /* paint: the kinds whose box takes a border, a ramp and a fill; a label's is its text's box, an arc's the box behind its ring */
#define TCK_TEXT (TCK(TK_LABEL) | TCK(TK_BUTTON))
#define TCK_CAST (TCK_FILLED | TCK_TEXT | TCK(TK_IMAGE) | TCK_SHAPE | TCK(TK_ARC))   /* compose: the kinds whose record draws its classes' shadow */
#define TCK_KIND_PAINT (TCK(TK_IMAGE) | TCK_SHAPE)   /* paint: the kinds a class paints a box under, as a card's (tree_painted()) */
/* The form of a value a key is covered in. */
enum {
    TV_ANY,        /* whatever the schema takes */
    TV_PLAIN,      /* a number, a flag or a word: read once at the build, so not a value the state may move */
    TV_VALUE,      /* that, or a value: a state change reads it again */
    TV_TEXT,       /* a text, but one with a `min` and a `max`: the label keeps the wider end's width, a record does not */
    TV_CHILDREN,   /* an array, each child held to the table in its turn */
    TV_SCROLL,     /* `x` */
    TV_CLASS,      /* names; one a value picks holds every class of the document to the table */
    TV_STYLE,      /* an object held to the class rows */
    TV_ON,         /* a tap's or a hold's `set` and nothing reported */
    TV_BIND,       /* a state key with numbers for `min`, `max` and `step` */
    TV_WHILE,      /* entries on pressed, disabled, checked or a value, each key a TC_LOOK row */
    TV_SIZES,      /* `when`: per size class, keys of this table in a plain form */
    TV_AT,         /* a value with no `ease`: a toggle's value (its eased one is a slot the objects alone track) */
    TV_ALONG,      /* input: a scroll on one axis the layout offsets: a row's `x` or `y`, a col's or a box's `y` */
    TV_MARGIN,     /* layout: on a child of a row or a col, where the objects keep room for it */
    TV_UNEASED,    /* shapes: any value but one with an `ease` (an arc's eased width would jump on records) */
    TV_BOUND,      /* values: plain, or on a node a binding or a value the bound table reads again (tree_bound_miss()) */
    TV_FLOW,       /* motion: the one kind a record runs: `flow` on a line or a polygon (apply_flow()), `none` on an arc (tree_arc_lands()) */
    TV_DECLARED,   /* motion: on a box, a row or a col an ambient kind nothing draws there (tree_cover_declared()) */
    TV_KIND_PAINT, /* paint: plain, a class's on a kind a card's box paint is drawn under; the document's records of it read it */
    TV_IGNORED,    /* input: whatever the schema takes, ignored; the walk marks the document so its records count it */
    TV_CLAIM,      /* input: plain; the walk marks the document so its records read the claim (tree_claim_read()) */
    TV_UNREAD,     /* read by neither path: named in the log and counted at the walk (tree_ignored()), drawn as nothing. @req FMT-2 */
};

typedef struct { uint16_t key; uint16_t kinds; uint8_t where, form; } tree_cover_key_t;

/* One row per key the record path reads as the object path does. A key with no row, or on a kind its row does not
 * name, refuses its document under a counted reason. */
static const tree_cover_key_t TREE_COVER[] = {
    { LUMIK_TYPE, TCK_ALL, TC_NODE, TV_ANY },
    { LUMIK_ID, TCK_ALL, TC_NODE, TV_PLAIN },
    { LUMIK_NOTE, TCK_ALL, TC_NODE, TV_PLAIN },   /* a dump row's `note` and nothing drawn (apply_note()) */
    { LUMIK_CHILDREN, TCK_HOSTS | TCK(TK_SHAPES) | TCK(TK_ARC), TC_NODE, TV_CHILDREN },   /* shapes: an arc's, centred */
    { LUMIK_WIDTH, TCK_ALL, TC_NODE | TC_CLASS, TV_BOUND },
    { LUMIK_HEIGHT, TCK_ALL, TC_NODE | TC_CLASS, TV_BOUND },
    { LUMIK_MIN_WIDTH, TCK_ALL, TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_MIN_HEIGHT, TCK_ALL, TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_MAX_WIDTH, TCK_ALL, TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_MAX_HEIGHT, TCK_ALL, TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_GROW, TCK_ALL, TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_WRAP, TCK_FLOW, TC_NODE, TV_PLAIN },
    { LUMIK_EACH, TCK_BOXES, TC_NODE, TV_ANY },   /* built in place, its rows the one template child once per item (tree_add_rows()); a list the objects realise as it scrolls keeps its window (tree_virt_add()) */
    { LUMIK_EACH, TCK(TK_ARC), TC_NODE, TV_UNREAD },   /* shapes: an arc's children are built once and centred (tree_children()) */
    { LUMIK_PADDING, TCK_HOSTS | TCK(TK_LABEL) | TCK(TK_ARC), TC_NODE | TC_CLASS, TV_PLAIN },   /* a label: its text object's, around the text; an arc: its ring inside it (arc_centre_in()) */
    { LUMIK_GAP, TCK_ALL, TC_NODE | TC_CLASS, TV_PLAIN },   /* layout: a gap, a justify, an align and a text-align on a kind with no flow or no text are read by neither path */
    { LUMIK_JUSTIFY, TCK_ALL, TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_ALIGN, TCK_ALL, TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_SCROLL, TCK_BOXES, TC_NODE | TC_CLASS, TV_ALONG },   /* input: a class's too, read through P() on both paths */
    { LUMIK_SCROLL, TCK(TK_SPACER), TC_CLASS, TV_ALONG },   /* input: a spacer holds nothing to scroll (tree_spacing() reads it on a box, a row and a col) */
    { LUMIK_CLASS, TCK_ALL, TC_NODE, TV_CLASS },
    { LUMIK_STYLE, TCK_ALL, TC_NODE, TV_STYLE },
    { LUMIK_WHEN, TCK_ALL, TC_NODE | TC_CLASS, TV_SIZES },
    { LUMIK_TEXT, TCK_TEXT | TCK(TK_ARC), TC_NODE, TV_TEXT },   /* controls: an arc's, centred in its ring */
    { LUMIK_ALT, TCK(TK_IMAGE), TC_NODE, TV_PLAIN },
    /* values: the keys the bound table reads again on a state change; a class's or a look's stays plain */
    { LUMIK_SRC, TCK(TK_IMAGE), TC_NODE, TV_BOUND },
    { LUMIK_TINT, TCK(TK_IMAGE), TC_NODE | TC_CLASS | TC_LOOK, TV_BOUND },
    { LUMIK_TINT, TCK_ALL & ~TCK(TK_IMAGE), TC_CLASS, TV_PLAIN },   /* colours a picture alone (apply_paint_in()): nothing to read on another kind */
    /* values: end */
    { LUMIK_BIND, TCK(TK_SLIDER) | TCK(TK_ARC), TC_NODE, TV_BIND },   /* an arc's: the angle over its ring (tree_drag_ring()) */
    { LUMIK_BIND, TCK_ALL & ~(TCK(TK_SLIDER) | TCK(TK_ARC)), TC_NODE, TV_IGNORED },   /* input: ignored and counted (tree_drag_read()) */
    { LUMIK_ON, TCK_DRAWN | TCK(TK_TOGGLE) | TCK(TK_ARC) | TCK(TK_INPUT), TC_NODE, TV_ON },   /* controls: a toggle's and an arc's is its `change`, a field's its `submit` (tree_cover_on()) */
    { LUMIK_WHILE, TCK_DRAWN | TCK(TK_ARC) | TCK(TK_POLYGON), TC_NODE | TC_CLASS, TV_WHILE },   /* an arc's looks move its box's paint and its opacity; a polygon's its opacity, pressed through its control */
    { LUMIK_DISABLED, TCK_DRAWN | TCK(TK_TOGGLE) | TCK(TK_ARC), TC_NODE, TV_ANY },   /* controls: a disabled arc takes no press and no key */
    { LUMIK_CHECKED, TCK_DRAWN, TC_NODE, TV_ANY },
    { LUMIK_HIDDEN, TCK_ALL, TC_NODE, TV_ANY },
    { LUMIK_BACKGROUND_COLOR, TCK_FILLED | TCK_VALUED | TCK(TK_ARC) | TCK(TK_LABEL), TC_NODE | TC_CLASS | TC_LOOK, TV_VALUE },   /* shapes: an arc's object paints its box too; a label's text object too */
    { LUMIK_BACKGROUND_COLOR, TCK(TK_SHAPES), TC_CLASS, TV_PLAIN },   /* shapes: a group's box, painted as a card's (tree_paint) */
    { LUMIK_BORDER_RADIUS, TCK_FILLED | TCK_VALUED | TCK(TK_ARC) | TCK(TK_LABEL), TC_NODE | TC_CLASS | TC_LOOK, TV_PLAIN },
    { LUMIK_COLOR, (TCK_DRAWN & ~TCK(TK_IMAGE)) | TCK(TK_ARC), TC_NODE | TC_CLASS | TC_LOOK, TV_VALUE },   /* shapes: a text colour an arc has no text for */
    { LUMIK_FONT, TCK_DRAWN | TCK(TK_ARC), TC_NODE | TC_CLASS, TV_PLAIN },   /* controls: an arc's is its text's */
    { LUMIK_BACKGROUND_OPACITY, TCK_FILLED | TCK(TK_ARC), TC_NODE | TC_CLASS | TC_LOOK, TV_PLAIN },   /* paint: read as the class rows; an arc's box behind its ring */
    /* kinds: a bar's value, a bar's and a slider's fill */
    { LUMIK_VALUE, TCK_VALUED | TCK(TK_ARC), TC_NODE, TV_ANY },   /* shapes: an arc's too; controls: a slider's, which a finger on its knob moves (lumilang_tree_input_value.inc) */
    { LUMIK_MIN, TCK(TK_SLIDER) | TCK(TK_ARC) | TCK(TK_INPUT), TC_NODE, TV_ANY },   /* controls: on the node neither path reads them: the range is its value's; a number field's range */
    { LUMIK_MAX, TCK(TK_SLIDER) | TCK(TK_ARC) | TCK(TK_INPUT), TC_NODE, TV_ANY },
    { LUMIK_STEP, TCK(TK_SLIDER) | TCK(TK_ARC), TC_NODE, TV_ANY },
    { LUMIK_VALUE, TCK(TK_TOGGLE), TC_NODE, TV_AT },   /* controls: on or off; an `ease` on it is a slot the object path alone tracks */
    /* controls: a text field, read by lumilang_input.inc's own readers (input_read()) */
    { LUMIK_VALUE, TCK(TK_INPUT), TC_NODE, TV_ANY },
    { LUMIK_KIND, TCK(TK_INPUT), TC_NODE, TV_PLAIN },
    { LUMIK_PLACEHOLDER, TCK(TK_INPUT), TC_NODE, TV_PLAIN },
    { LUMIK_MAX_LENGTH, TCK(TK_INPUT), TC_NODE, TV_PLAIN },
    { LUMIK_MIN_LENGTH, TCK(TK_INPUT), TC_NODE, TV_PLAIN },
    { LUMIK_PATTERN, TCK(TK_INPUT), TC_NODE, TV_PLAIN },
    { LUMIK_DECIMALS, TCK(TK_INPUT), TC_NODE, TV_PLAIN },
    { LUMIK_OPTIONS, TCK(TK_INPUT), TC_NODE, TV_ANY },
    { LUMIK_GRADIENT_TO, TCK_VALUED | TCK_PAINTED | TCK(TK_ARC), TC_NODE | TC_CLASS, TV_PLAIN },   /* paint: a box's LVGL ramp too; shapes: a ramp an arc's ring does not take */
    { LUMIK_GRADIENT_DIRECTION, TCK_VALUED | TCK_PAINTED | TCK(TK_ARC), TC_NODE | TC_CLASS, TV_PLAIN },
    /* paint: a border, the fill the paint kernel draws (every fill key goes through apply_fill_to) */
    { LUMIK_BORDER_WIDTH, TCK_PAINTED, TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_BORDER_COLOR, TCK_PAINTED, TC_NODE | TC_CLASS | TC_LOOK, TV_PLAIN },
    { LUMIK_GRADIENT_SHAPE, TCK_PAINTED, TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_GRADIENT_VIA, TCK_PAINTED, TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_GRADIENT_VIA_AT, TCK_PAINTED, TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_FILL_COLOR, TCK_PAINTED, TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_FILL_DITHER, TCK_PAINTED, TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_FILL_GRAIN, TCK_PAINTED, TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_FILL_SEED, TCK_PAINTED, TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_FILL_PATTERN, TCK_PAINTED, TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_FILL_LEVEL, TCK_PAINTED, TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_FILL_PITCH, TCK_PAINTED, TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_FILL_ANGLE, TCK_PAINTED, TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_FILL_JITTER, TCK_PAINTED, TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_FILL_ALPHA, TCK_PAINTED, TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_FILL_COUNT, TCK_PAINTED, TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_FILL_GLOW, TCK_PAINTED, TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_FILL_GLOW_AT, TCK_PAINTED, TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_FILL_BLUR, TCK_PAINTED, TC_NODE | TC_CLASS, TV_PLAIN },
    /* layout */
    { LUMIK_AT, TCK_ALL, TC_NODE | TC_CLASS, TV_ANY },   /* an eased one moves with its sweep (tree_at_eased()) */
    { LUMIK_COLUMNS, TCK_BOXES, TC_NODE | TC_CLASS, TV_ANY },
    { LUMIK_SPAN, TCK_ALL, TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_RESERVE, TCK(TK_LABEL), TC_NODE | TC_CLASS, TV_ANY },
    { LUMIK_TEXT_ALIGN, TCK_ALL, TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_MAX_LINES, TCK_TEXT, TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_TEXT_OVERFLOW, TCK_TEXT, TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_FIT, TCK(TK_IMAGE), TC_NODE, TV_PLAIN },
    { LUMIK_MARGIN, TCK_ALL, TC_NODE | TC_CLASS, TV_MARGIN },
    { LUMIK_MARGIN_TOP, TCK_ALL, TC_NODE | TC_CLASS, TV_MARGIN },
    { LUMIK_MARGIN_RIGHT, TCK_ALL, TC_NODE | TC_CLASS, TV_MARGIN },
    { LUMIK_MARGIN_BOTTOM, TCK_ALL, TC_NODE | TC_CLASS, TV_MARGIN },
    { LUMIK_MARGIN_LEFT, TCK_ALL, TC_NODE | TC_CLASS, TV_MARGIN },
    /* looks */
    { LUMIK_OPACITY, TCK_BOXES | TCK_TEXT | TCK(TK_IMAGE) | TCK(TK_ARC), TC_NODE | TC_CLASS | TC_LOOK, TV_VALUE },
    { LUMIK_OPACITY, TCK_SHAPE, TC_CLASS, TV_PLAIN },   /* compose: a class's fade of a line or polygon (a node's own `opacity` is unread on objects) */
    { LUMIK_OPACITY, TCK(TK_POLYGON), TC_LOOK, TV_PLAIN },   /* looks: a polygon's fade in a `while` entry, as the objects' look fades it */
    { LUMIK_REPEAT, TCK_BOXES | TCK_TEXT | TCK(TK_IMAGE) | TCK(TK_POLYGON), TC_LOOK, TV_ANY },   /* looks: a polygon's passes, its fade's and its turn's */
    { LUMIK_ALTERNATE, TCK_BOXES | TCK_TEXT | TCK(TK_IMAGE) | TCK(TK_POLYGON), TC_LOOK, TV_ANY },
    { LUMIK_FROM, TCK_BOXES | TCK_TEXT | TCK(TK_IMAGE), TC_LOOK, TV_ANY },
    { LUMIK_DURATION, TCK_BOXES | TCK_TEXT | TCK(TK_IMAGE), TC_LOOK, TV_ANY },
    { LUMIK_MIN, TCK_BOXES | TCK_TEXT | TCK(TK_IMAGE), TC_LOOK, TV_ANY },   /* looks: an entry's shortest hold, which look_release() waits out on both paths */
    { LUMIK_TIMING_FUNCTION, TCK_BOXES | TCK_TEXT | TCK(TK_IMAGE), TC_LOOK, TV_ANY },
    { LUMIK_TRANSITION_PROPERTY, TCK_BOXES | TCK_TEXT, TC_NODE | TC_CLASS | TC_LOOK, TV_ANY },
    /* input */
    { LUMIK_HIT, TCK_DRAWN, TC_NODE, TV_ANY },
    { LUMIK_HIT_ITEMS, TCK_DRAWN, TC_NODE, TV_ANY },   /* input: a target on 3D items, asked of the scene's own press test (s3_hit()) */
    { LUMIK_ZONE, TCK_DRAWN, TC_NODE, TV_ANY },   /* input: a tappable's stated grab pad (tree_grab_read(), as apply_zone()) */
    { LUMIK_DRAG, TCK_BOXES, TC_NODE, TV_ANY },
    { LUMIK_TOUCH_ACTION, TCK_ALL, TC_NODE, TV_CLAIM },   /* input: a gesture strip claimed back (tree_claim_read(), as apply_gesture()) */
    { LUMIK_SCROLL_SNAP, TCK_BOXES, TC_NODE | TC_CLASS, TV_PLAIN },
    /* shapes: a line's or a polygon's points and paints; a paint key on the node itself is read by neither path */
    { LUMIK_POINTS, TCK_SHAPE, TC_NODE, TV_ANY },
    { LUMIK_TICKS, TCK(TK_LINE), TC_NODE, TV_UNREAD },   /* shapes: as written; a sender lowers it to its std instance (lumilang/libdoc.py) */
    { LUMIK_NEEDLE, TCK(TK_LINE), TC_NODE, TV_UNREAD },
    { LUMIK_ROTATE, TCK_SHAPE, TC_NODE, TV_ANY },   /* motion: one that reads the state keeps its `ease` in a slot that feeds the line (tree_turns_eased()) */
    { LUMIK_ROTATE, TCK(TK_IMAGE) | TCK(TK_POLYGON), TC_LOOK, TV_ANY },   /* motion: a look's turn of a picture by its own transform (tree_picture_place()), of a polygon through its points (tlook_own_put()) */
    { LUMIK_SCALE, TCK(TK_IMAGE), TC_LOOK, TV_ANY },
    { LUMIK_ROUTE, TCK(TK_LINE), TC_NODE, TV_ANY },   /* motion: a line routed between two records by lumilang_route.inc (lumilang_tree_route.inc) */
    { LUMIK_ROUTE_GAP, TCK_ALL, TC_CLASS, TV_PLAIN },   /* the gap the routed lines under the node keep (tree_route_gap()) */
    { LUMIK_MOTION, TCK(TK_ARC), TC_NODE, TV_FLOW },   /* motion: an arc's value that never sweeps */
    { LUMIK_MOTION, TCK_SHAPE, TC_NODE, TV_FLOW },   /* motion: particles along a line or a polygon's edge (lumilang_flow.inc) */
    { LUMIK_MOTION, TCK_BOXES, TC_NODE, TV_DECLARED },
    { LUMIK_TRANSITION_DURATION, TCK_BOXES | TCK_TEXT, TC_NODE | TC_CLASS, TV_PLAIN },   /* looks: the time a transition-property takes (tlook_transition(), as apply_transition()) */
    { LUMIK_STROKE_COLOR, TCK_SHAPE, TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_STROKE_WIDTH, TCK_SHAPE, TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_STROKE_COLOR, TCK_PAINTED | TCK(TK_IMAGE), TC_CLASS, TV_PLAIN },   /* a line's and a polygon's stroke: a class shared with one states nothing these kinds paint */
    { LUMIK_STROKE_WIDTH, TCK_PAINTED | TCK(TK_IMAGE), TC_CLASS, TV_PLAIN },
    { LUMIK_FILL_COLOR, TCK_SHAPE | TCK(TK_ARC), TC_NODE | TC_CLASS, TV_PLAIN },   /* a polygon's fill; nothing on an arc */
    /* shapes: an arc's ring and its colours; `from` and `to` are its track here and a look's elsewhere (tree_cover_row) */
    { LUMIK_ARC_WIDTH, TCK(TK_ARC), TC_NODE | TC_CLASS, TV_UNEASED },   /* shapes: a value string read by length_of(), as the object */
    { LUMIK_ARC_KNOB, TCK(TK_ARC), TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_ARC_MODE, TCK(TK_ARC), TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_ARC_COLOR, TCK(TK_ARC), TC_NODE | TC_CLASS | TC_LOOK, TV_PLAIN },
    { LUMIK_TRACK_COLOR, TCK(TK_ARC), TC_NODE | TC_CLASS | TC_LOOK, TV_PLAIN },
    { LUMIK_FROM, TCK(TK_ARC), TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_TO, TCK(TK_ARC), TC_NODE | TC_CLASS, TV_PLAIN },
    /* A ring's keys in a class shared with another kind: an arc's object alone reads them (apply_arc_style(), apply_paint_in()). */
    { LUMIK_ARC_WIDTH, TCK_ALL & ~TCK(TK_ARC), TC_CLASS, TV_PLAIN },
    { LUMIK_ARC_KNOB, TCK_ALL & ~TCK(TK_ARC), TC_CLASS, TV_PLAIN },
    { LUMIK_ARC_MODE, TCK_ALL & ~TCK(TK_ARC), TC_CLASS, TV_PLAIN },
    { LUMIK_ARC_COLOR, TCK_ALL & ~TCK(TK_ARC), TC_CLASS, TV_PLAIN },
    { LUMIK_TRACK_COLOR, TCK_ALL & ~TCK(TK_ARC), TC_CLASS, TV_PLAIN },
    { LUMIK_FROM, TCK_ALL & ~TCK(TK_ARC), TC_CLASS, TV_PLAIN },
    { LUMIK_TO, TCK_ALL & ~TCK(TK_ARC), TC_CLASS, TV_PLAIN },
    /* compose: what the object path draws through a kept bitmap (lumilang_tree_compose.inc) */
    { LUMIK_CACHE, TCK_BOXES | TCK(TK_SHAPES), TC_NODE, TV_PLAIN },   /* the kinds that read it; on any other the object path tells it unread */
    { LUMIK_CLIP, TCK_ALL, TC_CLASS, TV_PLAIN },   /* a class's on any kind; the kinds that host children cut their lines by it */
    { LUMIK_RADIUS, TCK(TK_IMAGE), TC_NODE, TV_PLAIN },   /* an image's corners, cut by the picture's own draw */
    { LUMIK_BORDER_RADIUS, TCK(TK_IMAGE), TC_CLASS, TV_PLAIN },   /* a class's, the corners its `radius` leaves (tree_image_corner()) */
    { LUMIK_SHADOW_X, TCK_CAST, TC_CLASS, TV_PLAIN },   /* a class's shadow, drawn under the record by shadow_draw() */
    { LUMIK_SHADOW_Y, TCK_CAST, TC_CLASS, TV_PLAIN },
    { LUMIK_SHADOW_BLUR, TCK_CAST, TC_CLASS, TV_PLAIN },
    { LUMIK_SHADOW_SPREAD, TCK_CAST, TC_CLASS, TV_PLAIN },
    { LUMIK_SHADOW_COLOR, TCK_CAST, TC_CLASS, TV_PLAIN },
    { LUMIK_SHADOW_OPACITY, TCK_CAST, TC_CLASS, TV_PLAIN },
    /* compose: end */
    /* paint: a class's box under a picture, a line or a polygon, as apply_box_paint() and apply_shape_in() paint any object */
    { LUMIK_BACKGROUND_COLOR, TCK_KIND_PAINT, TC_CLASS, TV_KIND_PAINT },
    { LUMIK_BORDER_COLOR, TCK_KIND_PAINT, TC_CLASS, TV_KIND_PAINT },
    { LUMIK_GRADIENT_TO, TCK_KIND_PAINT, TC_CLASS, TV_KIND_PAINT },
    { LUMIK_GRADIENT_VIA, TCK_KIND_PAINT, TC_CLASS, TV_KIND_PAINT },
    { LUMIK_FILL_COLOR, TCK(TK_IMAGE), TC_CLASS, TV_KIND_PAINT },   /* a line's and a polygon's is their own row's */
    { LUMIK_COLOR, TCK_KIND_PAINT, TC_CLASS, TV_PLAIN },   /* a text colour neither kind has a text for */
    { LUMIK_POC_TREND, TCK(TK_LINE), TC_NODE, TV_ANY },   /* motion: a line's samples, kept by its line as build_line_trend() keeps them */
    /* looks: a box's scale, its subtree drawn through a transform layer (tree_draw_layered()); last, where a lookup
     * that finds its row earlier never reaches it */
    { LUMIK_SCALE, TCK_BOXES, TC_LOOK, TV_ANY },
    { LUMIK_BACKGROUND_OPACITY, TCK(TK_LABEL), TC_NODE | TC_CLASS, TV_PLAIN },   /* paint: a label's text box, as apply_styles() fades it */
};

/* The top-level keys a document may carry and still be drawn from records whole; a `_` key and an unknown one are no
 * key to either path. */
static const uint16_t TREE_COVER_DOCUMENT[] = {
    LUMIK_LUMILANG, LUMIK_ROOT, LUMIK_ID, LUMIK_CLASSES, LUMIK_COMPONENTS,
    LUMIK_GLOBALS,   /* values: a host's value is read through lumilang_scope.inc as a state name is, and a feed patches as a state does */
    LUMIK_LAYERS,   /* layers: each one that is up as records beside the root (tree_layers_add()) */
    LUMIK_STILL,   /* lumilangcheck's goal (SPEC "still": the checker holds the document to it); neither path draws by it */
    LUMIK_SHARED,   /* its stamped keys: shared_set() reads them for the set and the report in either build */
    LUMIK_ON,   /* its swipes: swipes_adopt() keeps them for lumilang_swipe() in either build, no record reads them */
};

/* ---------------------------------------------------------------------------------------------------- the walk -- */

/* The table's rows by key, made on the walk's stack once it has looked up TREE_COVER_LINEAR keys (a tiny document scans
 * the table instead): each key's first row and each row's next of the same key, so a lookup reads its key's rows alone. */
#define TREE_COVER_ROWS (sizeof TREE_COVER / sizeof TREE_COVER[0])
#define TREE_COVER_END 0xFFu
#define TREE_COVER_LINEAR 8u
typedef struct {
    uint8_t first[LUMIK__COUNT], next[TREE_COVER_ROWS];
    uint8_t looked;   /* lookups so far, up to TREE_COVER_LINEAR, where the index is made */
} tree_cover_index_t;
_Static_assert(TREE_COVER_ROWS < TREE_COVER_END, "a row's index fits a byte beside the end mark");

typedef struct {
    ctx_t *c;
    bool count;         /* the document's counting walk: every node visited, every reason filed */
    bool control;       /* the node being read takes a press, or a record above it would */
    bool missed;        /* the node being read has a reason */
    bool repeat;        /* the node being read is a `repeat` */
    bool unread;        /* the walk met a nameless key; tree_cover_style() clears it before a style and reads it after */
    int8_t kind;        /* the node being read's TK_* */
    int8_t parent;      /* its parent's TK_*, -1 none */
    int8_t found[6];    /* the reasons of the node being read, each once */
    uint8_t n_found;
    uint8_t depth;      /* tree_cover_key()s open, at most TREE_COVER_DEPTH */
    uint8_t marks;      /* TREE_BOX_PAINT: a class paints a box under a picture, a line or a polygon (TV_KIND_PAINT); TREE_BIND_IGNORED: a TV_IGNORED `bind`; TREE_STRIP_CLAIM: a TV_CLAIM key */
    lumiv_t node;          /* the node being read, its instance's root */
    tree_cover_index_t *index;   /* the table's rows by key (tree_cover_row()) */
} tree_cover_t;
/* stack: a node's key, a class's key under its `style` or a picked `class`, a `while` entry's key; stackbound holds a level */
#define TREE_COVER_DEPTH 3u

/* @cost O(reasons x len) per miss; as tree_reason */
static void tree_cover_miss(tree_cover_t *cover, const char *what, const char *name, const char *detail)
{
    cover->missed = true;
    if (!cover->count) return;
    int at = tree_reason(what, name, detail);
    for (uint8_t seen = 0; seen < cover->n_found; seen++)
        if (cover->found[seen] == at) return;
    if (cover->n_found < sizeof cover->found) cover->found[cover->n_found++] = (int8_t) at;
}

/* @cost O(keys + rows) per walk that reaches TREE_COVER_LINEAR lookups; keys = LUMIK__COUNT */
static void tree_cover_index(tree_cover_index_t *index)
{
    memset(index->first, TREE_COVER_END, sizeof index->first);
    for (size_t row = TREE_COVER_ROWS; row-- > 0;) {   /* from the end: a key's rows chained in table order */
        index->next[row] = index->first[TREE_COVER[row].key];
        index->first[TREE_COVER[row].key] = (uint8_t) row;
    }
}

/* The row for `key`: the one naming `kind` and `where` where a key has a row per kind or per place (`from` on an arc,
 * in a look elsewhere, in a class shared with an arc), else the first naming the kind, else the first. */
/* @cost O(rows of the key) per key once indexed, O(rows) for the walk's first TREE_COVER_LINEAR; rows = the cover table's */
static const tree_cover_key_t *tree_cover_row(tree_cover_index_t *index, int key, int kind, int where)
{
    const tree_cover_key_t *first = NULL, *named = NULL;
    if (index->looked < TREE_COVER_LINEAR && ++index->looked == TREE_COVER_LINEAR) tree_cover_index(index);
    bool indexed = index->looked == TREE_COVER_LINEAR;
    for (size_t row = indexed ? index->first[key] : 0; row < TREE_COVER_ROWS; row = indexed ? index->next[row] : row + 1) {
        if (TREE_COVER[row].key != key) continue;
        if ((TREE_COVER[row].kinds & TCK(kind)) && (TREE_COVER[row].where & where)) return &TREE_COVER[row];
        if (!named && (TREE_COVER[row].kinds & TCK(kind))) named = &TREE_COVER[row];
        if (!first) first = &TREE_COVER[row];
    }
    return named ? named : first;
}

static bool tree_cover_value(lumiv_t value) { return lumiv_ok(value) && !lumiv_is_bound(value) && !lumiv_is_arr(value); }

static bool tree_cover_plain(lumiv_t value) { return tree_cover_value(value) && !value_is(value); }

/* A `when` entry's value: of a row whose form is a plain one, and plain itself. */
static bool tree_cover_fixed(const tree_cover_key_t *row, lumiv_t value)
{
    if (row->form != TV_PLAIN && row->form != TV_VALUE && row->form != TV_BOUND && row->form != TV_UNEASED) return false;
    return tree_cover_plain(value);
}

/* tree_cover_key() reads a member whose value holds members: the walks below reach it by this pointer, set below it. */
typedef void (*tree_cover_key_function)(tree_cover_t *cover, lumiv_t member, int kind, int where, const char *what);
static const tree_cover_key_function s_tree_cover_key;

/* @cost O(keys x rows) per object; as tree_cover_key over its members */
static void tree_cover_members(tree_cover_t *cover, lumiv_t object, int kind, int where, const char *what)
{
    LUMIV_FOREACH(member, object) s_tree_cover_key(cover, member, kind, where, what);
}

/* controls: whether `on.<verb>` is a toggle's, a slider's or an arc's change reported by name: a string, or an object
 * that is its `emit` alone (on_change(); a `set` under `change` is applied by neither path). */
/* @cost O(keys) per action; keys <= 4 */
static bool tree_cover_change(int verb, lumiv_t action)
{
    action = lumiv_val(action);
    if (verb != LUMIK_CHANGE || !lumiv_ok(action)) return false;
    if (lumiv_is_obj(action)) LUMIV_FOREACH(member, action)
        if (lumiv_key(member) != LUMIK_EMIT && lumiv_key(member) != LUMIK_NONE && lumiv_key(member) != LUMIK_UNKNOWN) return false;
    return lumiv_is_obj(action) || lumiv_is_str(action);
}

/* A kind whose value a finger changes, which its own `on.change` reports (SPEC section 7); on any other it is unread. */
static bool tree_kind_changes(int kind) { return TCK(kind) & (TCK(TK_TOGGLE) | TCK(TK_SLIDER) | TCK(TK_ARC) | TCK(TK_INPUT)); }

/* 1: the walk names and counts the keys it does not read, a host's and the browser's diagnostic; 0: a chip image's. */
#ifndef LUMILANG_IGNORED_COUNT
#define LUMILANG_IGNORED_COUNT 1
#endif

/* Key `name` (`length` bytes) on a node of `kind` is not read: counted and named, the document drawn (SPEC section 10). */
static void tree_ignored(ctx_t *context, const char *name, unsigned length, int kind)
{
    if (!LUMILANG_IGNORED_COUNT) return;
    context->rep->ignored_props++;
    LUMILOG(W, 12, "'%.*s' on a %s is not read here", (int) length, name ? name : "", TREE_KIND[kind].name);
}

/* Whether a control's `on` verb is one its kind reports: a toggle's, a slider's and an arc's `change`; a field's
 * `submit`, which input_report() reports by name and whose `set` is written as a tap's (tree_field_submitted()). */
/* @cost O(keys x looks) per verb; as tree_action_miss */
static bool tree_cover_control(int kind, int key, lumiv_t verb)
{
    if (kind == TK_INPUT && key == LUMIK_SUBMIT) return tree_action_miss(LUMIK_TAP, verb) < 0;
    return tree_kind_changes(kind) && tree_cover_change(key, verb);
}

/* looks: a key of a watched change beyond its `$`, `expr` and `direction`: its timing, or a plain look on its TC_LOOK
 * row for this kind. */
/* @cost O(looks + rows) per key; as tree_action_look and tree_cover_row */
static bool tree_cover_watch_key(tree_cover_index_t *index, int kind, lumiv_t member)
{
    int key = lumiv_key(member);
    if (key == LUMIK__ || key == LUMIK_EXPR || key == LUMIK_DIRECTION || key == LUMIK_NONE || key == LUMIK_UNKNOWN || key == LUMIK_DURATION || key == LUMIK_TIMING_FUNCTION) return true;
    const tree_cover_key_t *row = tree_action_look(key) ? tree_cover_row(index, key, kind, TC_LOOK) : NULL;
    return row && (row->where & TC_LOOK) && (row->kinds & TCK(kind)) && tree_cover_plain(lumiv_val(member));
}

/* looks: an `on.change` that watches a state key (`$` or `expr`): a one-shot motion and no action, which look_eval()
 * plays at a patch on both builds. A control's own change is not one. */
/* @cost O(keys x (looks + rows)) per action; keys <= 16, as tree_cover_watch_key */
static bool tree_cover_watched(tree_cover_index_t *index, int kind, int verb, lumiv_t action)
{
    action = lumiv_val(action);
    if (verb != LUMIK_CHANGE || tree_kind_changes(kind) || !is_cond_ref(action)) return false;
    LUMIV_FOREACH(member, action) if (!tree_cover_watch_key(index, kind, member)) return false;
    return true;
}

/* What the records do with `on.<verb>` on a record of `kind`: -1 all of it, else as tree_action_miss(); a control's
 * verbs and a run off a button are misses, a watched change is not. */
/* @cost O(keys x (looks + rows)) per verb; as tree_action_miss and tree_cover_watched */
static int tree_cover_on_miss(tree_cover_index_t *index, int kind, int key, lumiv_t verb)
{
    int missed = kind == TK_TOGGLE || kind == TK_ARC || kind == TK_INPUT || (key == LUMIK_REPEAT && kind != TK_BUTTON) ? 0 : tree_action_miss(key, verb);   /* controls: a run is a button's */
    return missed >= 0 && tree_cover_watched(index, kind, key, verb) ? -1 : missed;
}

/* `on`: each verb's action one the records do (tree_action_miss(), lumilang_tree_values.inc); a miss named by verb and key.
 * A toggle's and an arc's is its `change` alone (tree_cover_change()): any other verb on it is a miss. */
/* @cost O(verbs x keys) per node; verbs <= 8, keys <= 4; bounded: a miss is counted as tree_reason, reasons <= TREE_REASONS */
static void tree_cover_on(tree_cover_t *cover, lumiv_t on, int kind)
{
    char detail[24];
    LUMIV_FOREACH(verb, on) {
        int key = lumiv_key(verb);
        if (key == LUMIK_NONE || key == LUMIK_UNKNOWN) continue;
        if (tree_cover_control(kind, key, verb)) continue;
        int missed = tree_cover_on_miss(cover->index, kind, key, verb);
        if (missed < 0) continue;
        if (key == LUMIK_CHANGE && !missed && !tree_kind_changes(kind)) {   /* no value of its own to change: unread, as tree_cover_unread() counts a key */
            if (cover->count) tree_ignored(cover->c, "on.change", sizeof "on.change" - 1, kind);
            continue;
        }
        const char *name = lumilang_key_name(key), *what = lumilang_key_name(missed);
        snprintf(detail, sizeof detail, ".%s%s%s", name ? name : "other", missed ? "." : lumiv_is_obj(verb) ? "" : "=name", missed ? what ? what : "other" : "");
        tree_cover_miss(cover, "key", "on", detail);
    }
}

/* `bind`: a state key, with numbers for its range; the finger and the keypad write it as the object path's do. */
/* @cost O(keys) per node; keys <= 4 */
static bool tree_cover_bind(lumiv_t bind)
{
    unsigned length = 0;
    if (!lumiv_is_obj(bind) || !binding_key(bind, &length)) return false;   /* the key its drag part writes (drag_config()) */
    LUMIV_FOREACH(member, bind) {
        int key = lumiv_key(member);
        if (key == LUMIK__ || key == LUMIK_NONE || key == LUMIK_UNKNOWN) continue;
        if ((key != LUMIK_MIN && key != LUMIK_MAX && key != LUMIK_STEP) || !lumiv_is_num(member)) return false;
    }
    return true;
}

/* Whether a `while` entry is one the looks read: an object on a state the records keep, or on a value. Any other
 * look_entry() drops on both paths, look_state_of() naming it, so it is no reason to refuse. */
static bool tree_cover_state(lumiv_t entry)
{
    lumiv_t state = lumiv_get(entry, LUMIK_STATE);
    int word = lumiv_is_str(state) ? lumiv_vocab(state) : -1;
    bool kept = word == LUMIVV_PRESSED || word == LUMIVV_DISABLED || word == LUMIVV_CHECKED || word == LUMIVV_DRAGGING || word == LUMIVV_FOCUSED || word == LUMIVV_EDITED;
    return lumiv_is_obj(entry) && (value_is(state) || kept);
}

/* `while`: each entry on a state the records keep or on a value, each of its keys a TC_LOOK row. */
/* @cost O(entries x keys x rows) per node; entries <= TREE_LOOK_ENTRIES */
static void tree_cover_while(tree_cover_t *cover, lumiv_t list, int kind)
{
    if (!lumiv_is_arr(list)) { tree_cover_miss(cover, "value", "while", NULL); return; }
    LUMIV_FOREACH(entry, list) {
        if (!tree_cover_state(entry)) continue;
        LUMIV_FOREACH(member, entry) {
            int key = lumiv_key(member);
            if (key == LUMIK_STATE || key == LUMIK_NONE || key == LUMIK_UNKNOWN) continue;
            if ((key == LUMIK_DURATION || key == LUMIK_TIMING_FUNCTION) && tree_cover_plain(member)) continue;
            s_tree_cover_key(cover, member, kind, TC_LOOK, "while");
        }
    }
}

/* Every class a picked name may land on: the document's, each held to the class rows for this kind. */
/* @cost O(classes x keys x rows) per node; classes = the document's */
static void tree_cover_picked(tree_cover_t *cover, int kind)
{
    LUMIV_FOREACH(style, cover->c->styles)
        if (lumiv_is_obj(style)) tree_cover_members(cover, style, kind, TC_CLASS, "class");
}

/* values: a `$` naming a field of an `each` row's item (`.icon`), which bound() reads in the row's scope. */
/* @cost O(len) per call; as binding_key */
static bool tree_item_bound(lumiv_t value)
{
    unsigned length = 0;
    const char *name = lumiv_is_obj(value) ? binding_key(value, &length) : NULL;
    return name && length > 1 && name[0] == '.';
}

/* looks: a look key's passes as look_set() reads them: a plain `to`, and a plain `from`, `duration` and `timing-function`. */
/* @cost O(keys) per value; keys <= 4 */
static bool tree_cover_passes(lumiv_t value)
{
    if (!lumiv_is_obj(value) || !tree_cover_plain(lumiv_get(value, LUMIK_TO))) return false;
    LUMIV_FOREACH(member, value) {
        int key = lumiv_key(member);
        if ((key != LUMIK_FROM && key != LUMIK_TO && key != LUMIK_DURATION && key != LUMIK_TIMING_FUNCTION) || !tree_cover_plain(member)) return false;
    }
    return true;
}

/* values: a key the bound table reads again: plain, or on the node itself a binding or a value; a form counted by its
 * own name is refused under that name. */
/* @cost O(reasons x len) per miss; as tree_cover_miss */
static bool tree_cover_bound(tree_cover_t *cover, lumiv_t member, const char *name, int where)
{
    if (tree_cover_plain(member)) return true;
    if (cover->kind == TK_IMAGE && lumiv_is_obj(member) && !h_binding(member) && lumiv_is_str(lumiv_get(member, LUMIK_DATA))) return true;   /* values: an inline picture */
    if (where == TC_LOOK) return tree_cover_passes(member);   /* looks: a tint's own timing (look_set()) */
    if (where != TC_NODE) return false;
    const char *detail = tree_bound_miss(member);
    if (detail && !*detail && cover->kind == TK_IMAGE && tree_item_bound(member)) return true;   /* values: a row's item, as image_src() reads it */
    if (detail && *detail) tree_cover_miss(cover, "value", name, detail);
    return !detail || *detail;
}

/* A scroll the records offset: `y`, and on a row `x` along its flow as well (`x` on a col or a box is the objects'
 * alone; `both` on a row is tree_cover_both()'s). */
static bool tree_scroll_covered(lumiv_t scroll, int kind)
{
    int axis = lumiv_is_str(scroll) ? lumiv_vocab(scroll) : LUMIVV_NONE;
    return axis == LUMIVV_Y || (axis == LUMIVV_X && kind == TK_ROW);
}

/* values: a key inside a `when` patch beyond the plain forms: one the records read through P() at the build, as the
 * objects do (the kind itself, hidden, disabled, checked, a grid's columns, a reserve), a plain class list (resolved
 * with the node's, which tree_cover_own walks), or a scroll along the flow. */
static bool tree_when_patched(const tree_cover_key_t *row, lumiv_t patch, int kind)
{
    switch (row->form) {
    case TV_ANY:
        return row->key == LUMIK_TYPE || row->key == LUMIK_HIDDEN || row->key == LUMIK_DISABLED || row->key == LUMIK_CHECKED
            || row->key == LUMIK_COLUMNS || row->key == LUMIK_RESERVE;
    case TV_CLASS: return !value_is(patch);
    case TV_ALONG:   /* tree_cover_flow()'s rule, or no scroll at this size: tree_spacing() reads the patched word, as apply_scroll() */
        return lumiv_is_str(patch) && (lumiv_vocab(patch) == LUMIVV_NONE || tree_scroll_covered(patch, kind));
    default: return false;
    }
}

/* Whether a node of `kind` reads `key` (KNOWN_KINDS, the schema's). */
static bool tree_kind_reads(int key, int kind) { return KNOWN_KINDS[key] & TREE_KIND[kind].reads; }

/* Whether the walk passes over `key`, which no row takes there: a node's key no node of `kind` reads, the document drawn
 * (SPEC section 10); a class's key and a shapes group's are held to their rows. @req FMT-1 */
static bool tree_cover_unread(int key, int kind, int where) { return where == TC_NODE && kind != TK_SHAPES && !tree_kind_reads(key, kind); }

/* Key `member` on a node, named and counted if it is nameless or no node of `kind` reads it, taken by a row or not. */
LUMIV_INLINE void tree_cover_count(tree_cover_t *cover, lumiv_t member, int key, int kind, int where)
{
    if (!LUMILANG_IGNORED_COUNT || !cover->count || where != TC_NODE || key == LUMIK_NONE || (key != LUMIK_UNKNOWN && tree_kind_reads(key, kind))) return;
    unsigned length = 0;
    const char *name = luminode_key_span(member.d, member.h, &length);
    tree_ignored(cover->c, name, length, kind);
}

/* `when`: per size class, keys of this table in a plain form or one read patched; one that is not is counted. False: not that shape. */
/* @cost O(sizes x keys x rows) per key; as tree_cover_row over each size's keys, sizes <= 8; bounded: a miss is counted as tree_reason, reasons <= TREE_REASONS */
static bool tree_cover_sizes(tree_cover_t *cover, lumiv_t member, int kind, int where, const char *what)
{
    if (!lumiv_is_obj(member) || where == TC_LOOK) return false;
    LUMIV_FOREACH(size, member) {
        if (!lumiv_is_obj(size)) return false;
        LUMIV_FOREACH(patch, size) {
            int key = lumiv_key(patch);
            tree_cover_count(cover, patch, key, kind, where);
            if (key == LUMIK_NONE || key == LUMIK_UNKNOWN) {
                cover->unread |= key == LUMIK_UNKNOWN;
                continue;
            }
            const tree_cover_key_t *inner = tree_cover_row(cover->index, key, kind, where);
            if (kind == TK_SHAPES && !inner) continue;   /* the group's own key, read by lumilang_shapes.inc on both paths */
            if (!(inner && (inner->where & where) && (inner->kinds & TCK(kind))
                  && (tree_cover_fixed(inner, patch) || tree_when_patched(inner, patch, kind))) && !tree_cover_unread(key, kind, where))
                tree_cover_miss(cover, what, "when", ".key");
        }
    }
    return true;
}

/* A value with an `ease`, or a list holding one. */
/* @cost O(items) per key; items <= 4, an `at`'s */
static bool tree_cover_eased(lumiv_t value)
{
    if (lumiv_ok(value) && lumiv_eased(value)) return true;
    if (lumiv_is_arr(value)) LUMIV_FOREACH(item, value) if (lumiv_ok(item) && lumiv_eased(item)) return true;
    return false;
}

/* A node's own style against the class rows; one holding a key the walk could not read is counted again as a nameless
 * class's (`states`, SPEC section 10). False: not an object. */
/* @cost O(keys x rows) per style; as tree_cover_members, and count_ignored_style_body only for a style with such a key */
static bool tree_cover_style(tree_cover_t *cover, lumiv_t style, int kind)
{
    if (!lumiv_is_obj(style)) return false;
    if (!LUMILANG_IGNORED_COUNT) {
        tree_cover_members(cover, style, kind, TC_CLASS, "class");
        return true;
    }
    bool missed = cover->missed;
    cover->missed = cover->unread = false;
    tree_cover_members(cover, style, kind, TC_CLASS, "class");
    if (cover->count && (cover->unread || cover->missed)) count_ignored_style_body(cover->c, style, "(inline)", 8, false, true, NULL);
    cover->missed |= missed;
    return true;
}

/* A form that holds keys of its own, each read against the table in its turn, or one that marks the document. False:
 * the value is not of that form. */
/* @cost O(classes x keys x rows) per key; as tree_cover_picked, tree_cover_members, tree_cover_on, tree_cover_while and tree_cover_sizes */
static bool tree_cover_nested(tree_cover_t *cover, const tree_cover_key_t *row, lumiv_t member, int kind, int where, const char *what)
{
    switch (row->form) {
    case TV_CLASS:
        if (value_is(member)) tree_cover_picked(cover, kind);
        return true;
    case TV_STYLE: return tree_cover_style(cover, member, kind);
    case TV_ON:
        if (lumiv_is_obj(member)) tree_cover_on(cover, member, kind);
        return lumiv_is_obj(member);
    case TV_WHILE:
        if (where != TC_LOOK) tree_cover_while(cover, member, kind);
        return where != TC_LOOK;
    case TV_SIZES: return tree_cover_sizes(cover, member, kind, where, what);
    case TV_IGNORED: cover->marks |= TREE_BIND_IGNORED; return true;
    case TV_CLAIM: cover->marks |= TREE_STRIP_CLAIM; return tree_cover_plain(member);
    case TV_UNREAD: {
        const char *name = lumilang_key_name(row->key);
        if (LUMILANG_IGNORED_COUNT && cover->count) tree_ignored(cover->c, name, (unsigned) strlen(name), kind);
        return true;
    }
    default: return true;
    }
}

/* motion: whether a record of `kind` runs this `motion`: `flow` on a line or a polygon, `none` (no value role) on an arc. */
static bool tree_cover_ambient(lumiv_t motion, int kind) { return tree_motion_is(motion, kind == TK_ARC ? "none" : "flow"); }

/* A value; in a look an opacity's or a background colour's passes too (look_set()). */
/* @cost O(keys) per value; as tree_cover_passes */
static inline __attribute__((always_inline)) bool tree_cover_valued(const tree_cover_key_t *row, lumiv_t member, int where)
{
    return tree_cover_value(member) || (where == TC_LOOK && (row->key == LUMIK_OPACITY || row->key == LUMIK_BACKGROUND_COLOR) && tree_cover_passes(member));
}

/* motion: an ambient kind on a box, a row or a col, which nothing draws there: named in the log and counted as
 * apply_ambient() names it, at the walk as the objects' build does; `none` and `reveal` are the objects' alone. */
/* @cost O(len) per node; as lumiv_span */
static bool tree_cover_declared(tree_cover_t *cover, lumiv_t motion)
{
    unsigned length = 0;
    lumiv_t kind = lumiv_get(motion, LUMIK_KIND);
    const char *name = lumiv_is_obj(motion) && lumiv_is_str(kind) ? lumiv_span(kind, &length) : NULL;
    if (!lumiv_is_obj(motion) || (name && lumiv_vocab(kind) == LUMIVV_NONE) || (name && length == 6 && !memcmp(name, "reveal", 6))) return false;
    if (cover->count) motion_declared(cover->c, name, length, lumilang_theme_cfg()->display);
    return true;
}

/* input: `both` on a row whose children cannot reach past its content box down it, so it scrolls along its flow alone,
 * as LVGL's scroll finds no room down it (lv_obj_get_scroll_bottom()): a row that neither wraps nor is a grid, each child
 * `height: fill` with no margin, no floor, no place, no class and no size patch of its own. */
/* @cost O(children x keys) per node; as lumiv_get over the row's children, for a `both` alone */
static bool tree_cover_both(const tree_cover_t *cover, lumiv_t scroll, int kind)
{
    static const uint16_t REACH[] = { LUMIK_MARGIN, LUMIK_MARGIN_TOP, LUMIK_MARGIN_BOTTOM, LUMIK_MIN_HEIGHT, LUMIK_AT, LUMIK_CLASS, LUMIK_STYLE, LUMIK_WHEN };
    if (kind != TK_ROW || !lumiv_is_str(scroll) || lumiv_vocab(scroll) != LUMIVV_BOTH || lumiv_is_true(P(cover->c, cover->node, LUMIK_WRAP))
        || lumiv_ok(P(cover->c, cover->node, LUMIK_COLUMNS))) return false;
    LUMIV_FOREACH(child, lumiv_get(cover->node, LUMIK_CHILDREN)) {
        lumiv_t height = lumiv_get(child, LUMIK_HEIGHT);
        if (!lumiv_is_obj(child) || !lumiv_is_str(height) || lumiv_vocab(height) != LUMIVV_FILL) return false;
        for (size_t at = 0; at < sizeof REACH / sizeof REACH[0]; at++)
            if (lumiv_ok(lumiv_get(child, REACH[at]))) return false;
    }
    return true;
}

/* The forms that read the node's place in the flow: a scroll along it, a margin under a row or a col. */
/* @cost O(children x keys) per node; as tree_cover_both, for a `both` alone */
static bool tree_cover_flow(const tree_cover_t *cover, int form, lumiv_t member, int kind)
{
    if (form == TV_MARGIN) return cover->parent == TK_ROW || cover->parent == TK_COL;
    if (form == TV_ALONG) return tree_scroll_covered(member, kind) || tree_cover_both(cover, member, kind);
    return lumiv_is_str(member) && lumiv_vocab(member) == LUMIVV_X;
}

/* Whether `member` is of its row's form. A form with reasons of its own counts them and answers true. */
/* @cost O(classes x keys x rows) per key; as tree_cover_nested */
static bool tree_cover_form(tree_cover_t *cover, const tree_cover_key_t *row, lumiv_t member, int kind, int where, const char *what)
{
    const char *name = lumilang_key_name(row->key);
    switch (row->form) {
    case TV_PLAIN: return tree_cover_plain(member);
    case TV_KIND_PAINT: cover->marks |= TREE_BOX_PAINT; return tree_cover_plain(member);
    case TV_BOUND: return tree_cover_bound(cover, member, name, where);
    case TV_VALUE: return tree_cover_valued(row, member, where);
    case TV_TEXT: return true;   /* a picked caption of a button or an arc snaps on both paths (LUMIP_TEXT_SUB), a label's fades on both (looks) */
    case TV_CHILDREN: return lumiv_is_arr(member);
    case TV_SCROLL: case TV_ALONG: case TV_MARGIN: return tree_cover_flow(cover, row->form, member, kind);
    case TV_AT: case TV_UNEASED: return !tree_cover_eased(member);
    case TV_BIND: return tree_cover_bind(member);
    case TV_FLOW: return tree_cover_ambient(member, kind);
    case TV_DECLARED: return tree_cover_declared(cover, member);
    default: return tree_cover_nested(cover, row, member, kind, where, what);
    }
}

/* looks: the one-shot motion a tap's or a hold's action carries, which look_collect() makes an entry of on both builds:
 * each look key held to its TC_LOOK row for this kind in the row's form, `repeat`, `alternate` and `from` to theirs; its
 * `duration` and `timing-function` are look_timing()'s whatever the kind. A miss is named as the action's other keys
 * are (tree_cover_on()). */
/* @cost O(verbs x keys x (looks + rows)) per node; verbs = 2, keys <= 16, as tree_action_look and tree_cover_row; bounded: a miss is counted as tree_reason, reasons <= TREE_REASONS */
static void tree_cover_motion(tree_cover_t *cover, lumiv_t on, int kind)
{
    static const uint16_t VERBS[] = { LUMIK_TAP, LUMIK_HOLD };
    char detail[24];
    for (size_t verb = 0; verb < sizeof VERBS / sizeof VERBS[0]; verb++) {
        lumiv_t action = lumiv_get(on, VERBS[verb]);
        if (!lumiv_is_obj(action)) continue;
        LUMIV_FOREACH(member, action) {
            int key = lumiv_key(member);
            if (!tree_action_look(key) || key == LUMIK_DURATION || key == LUMIK_TIMING_FUNCTION) continue;
            const tree_cover_key_t *row = tree_cover_row(cover->index, key, kind, TC_LOOK);
            if (row && (row->where & TC_LOOK) && (row->kinds & TCK(kind)) && tree_cover_form(cover, row, lumiv_val(member), kind, TC_LOOK, "on")) continue;
            snprintf(detail, sizeof detail, ".%s.%s", lumilang_key_name(VERBS[verb]), lumilang_key_name(key));
            tree_cover_miss(cover, "key", "on", detail);
        }
    }
}

/* One member of a node, a class or a `while` entry against its row. */
/* @cost O(rows + keys x rows) per key; as tree_cover_row, the form's own read and tree_cover_motion; bounded: a miss is counted as tree_reason, reasons <= TREE_REASONS; depth <= TREE_COVER_DEPTH */
static void tree_cover_key(tree_cover_t *cover, lumiv_t member, int kind, int where, const char *what)
{
    int key = lumiv_key(member);
    tree_cover_count(cover, member, key, kind, where);
    if (key == LUMIK_NONE || key == LUMIK_UNKNOWN) {
        cover->unread |= key == LUMIK_UNKNOWN;
        return;
    }
    if (cover->depth >= TREE_COVER_DEPTH) { tree_cover_miss(cover, "limit", "nesting", NULL); return; }
    const tree_cover_key_t *row = tree_cover_row(cover->index, key, kind, where);
    const char *name = lumilang_key_name(key);
    char detail[12];
    member = lumiv_val(member);   /* values: a param reads as its value, as lumiv_get() hands it to both builds */
    if (!lumiv_ok(member)) return;
    bool placed = row && (row->where & where);
    if (!placed || !(row->kinds & TCK(kind))) {
        if (tree_cover_unread(key, kind, where)) return;
        if (placed) snprintf(detail, sizeof detail, "@%s", TREE_KIND[kind].name);
        tree_cover_miss(cover, what, name, placed ? detail : NULL);
        return;
    }
    cover->depth++;
    bool formed = tree_cover_form(cover, row, member, kind, where, what);
    cover->depth--;
    if (!formed) tree_cover_miss(cover, "value", name, NULL);
    else if (key == LUMIK_ON && lumiv_is_obj(member)) tree_cover_motion(cover, member, kind);   /* looks */
}

static const tree_cover_key_function s_tree_cover_key = tree_cover_key;

/* kinds: a shapes group: lumilang_shapes.inc builds, lays out and draws it whole from its own keys, a camera scene
 * lumilang_scene3d.inc, so a key without a row is the group's; a key with a row is held to it. */
/* @cost O(keys x keys x rows) per group; as tree_cover_key for each of the group's keys */
static int tree_cover_group(tree_cover_t *cover, lumiv_t node)
{
    LUMIV_FOREACH(member, node) {
        int key = lumiv_key(member);
        if (key != LUMIK_NONE && key != LUMIK_UNKNOWN && tree_cover_row(cover->index, key, TK_SHAPES, TC_NODE)) tree_cover_key(cover, member, TK_SHAPES, TC_NODE, "key");
        else tree_cover_count(cover, member, key, TK_SHAPES, TC_NODE);   /* the group's own key, counted when no group reads it */
    }
    return TK_SHAPES;
}

/* shapes: a `repeat` is no record: its children are added to its parent once per instance (tree_add_repeat()); its own
 * keys are a literal count and a binding. Answers the parent's kind, which its children are under. */
/* @cost O(keys x reasons x len) per node; keys <= 8, as tree_cover_miss */
static int tree_cover_repeat(tree_cover_t *cover, lumiv_t node)
{
    LUMIV_FOREACH(member, node) {
        int key = lumiv_key(member);
        if (key == LUMIK_NONE || key == LUMIK_UNKNOWN || key == LUMIK_TYPE || key == LUMIK_ID || key == LUMIK_CHILDREN || key == LUMIK_BINDING) continue;
        if (key == LUMIK_COUNT && lumiv_is_num(member)) continue;   /* a number repeat_count() reads on both paths */
        if (key == LUMIK_AS) continue;   /* named in a shapes group only (SPEC Repeat): out here neither path binds it */
        tree_cover_miss(cover, "key", lumilang_key_name(key), "@repeat");
    }
    return cover->parent;
}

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
static lumiv_t tree_instance(const ctx_t *c, lumiv_t node)
{
    for (int depth = 0; depth < LUMILANG_MAX_DEPTH; depth++) {
        lumiv_t root = instance_root_of(c, node);
        if (!lumiv_ok(root)) return node;
        node = root;
    }
    return node;
}

/* A node whose `type` is no kind of the table. One no kind answers to at all is build_placeholder()'s card, covered as a
 * spacer: no key of the node is read and no child built; any other is a miss named by its type, -1. */
/* @cost O(rows + reasons x len) per node; as node_kind_known and tree_cover_miss */
static int tree_cover_unknown(tree_cover_t *cover, lumiv_t type)
{
    if (lumiv_is_str(type) && !node_kind_known(lumiv_vocab(type))) return TK_SPACER;
    tree_cover_miss(cover, "kind", lumiv_is_str(type) ? lumilang_value_name(lumiv_vocab(type)) : NULL, NULL);
    return -1;
}

/* Whether the node takes a press of its own, as its record will. */
/* @cost O(keys) per node; as lumiv_get */
static bool tree_cover_pressed(lumiv_t node, int kind)
{
    return kind == TK_BUTTON || kind == TK_SLIDER || kind == TK_TOGGLE || kind == TK_INPUT || lumiv_ok(lumiv_get(node, LUMIK_ON)) || lumiv_ok(lumiv_get(node, LUMIK_BIND));
}

/* The node's own keys and its classes' against the table; its kind, -1 for one the records do not draw. */
/* @cost O(keys x rows + classes x keys x rows) per node; classes <= 8, the node's names */
static int tree_cover_own(tree_cover_t *cover, lumiv_t node)
{
    ctx_t *c = cover->c;
    node = tree_instance(c, node);   /* kinds: an instance is its definition's root, in its scope, as the records build it */
    scope_read_in(c, node.s);
    c->cls_valid = false;
    cover->node = node;
    lumiv_t type = lumiv_get(node, LUMIK_TYPE);
    int kind = lumiv_is_str(type) ? tree_kind(lumiv_vocab(type)) : -1;
    if (kind < 0) return tree_cover_unknown(cover, type);
    cover->kind = (int8_t) kind;
    if (kind == TK_SHAPES) return tree_cover_group(cover, node);
    cover->control |= tree_cover_pressed(node, kind);
    tree_cover_members(cover, node, kind, TC_NODE, "key");
    if (lumiv_ok(lumiv_get(node, LUMIK_CLASS))) {
        resolve_node_classes(c, node);
        bool own = lumiv_ok(lumiv_get(node, LUMIK_STYLE));   /* the node's `style` is the last class and was read as a member */
        for (int index = 0; index < c->n_cls - (own ? 1 : 0); index++)
            tree_cover_members(cover, cls_node(c, index), kind, TC_CLASS, "class");
    }
    return kind;
}

/* shapes: the node's kind as tree_cover_own() reads it, a `repeat` as tree_cover_repeat() reads it. */
/* @cost O(keys x rows + classes x keys x rows) per node; as tree_cover_own */
static int tree_cover_kind(tree_cover_t *cover, lumiv_t node)
{
    lumiv_t type = lumiv_get(node, LUMIK_TYPE);
    cover->repeat = lumiv_is_str(type) && lumiv_vocab(type) == LUMIVV_REPEAT;
    return cover->repeat ? tree_cover_repeat(cover, node) : tree_cover_own(cover, node);
}

/* tree_cover_node() walks a node's children through tree_cover_children(), which reaches it by this pointer, set below it. */
typedef bool (*tree_cover_node_function)(tree_cover_t *cover, lumiv_t node);
static const tree_cover_node_function s_tree_cover_node;

/* Each child in `children` held to the table under a parent of `kind`. False: one is not covered (the counting walk
 * visits them all, the other stops at the first). */
/* @cost O(nodes x (keys x rows + classes x keys x rows)) per call; nodes = the children's subtrees, as tree_cover_node */
static bool tree_cover_children(tree_cover_t *cover, lumiv_t children, int kind)
{
    bool covered = true, control = cover->control;
    int8_t parent = cover->parent;
    if (lumiv_is_arr(children)) LUMIV_FOREACH(child, children) {
        if (!lumiv_is_obj(child)) continue;
        cover->control = control;
        cover->parent = (int8_t) kind;
        if (!s_tree_cover_node(cover, child)) covered = false;
        cover->parent = parent;
        if (!covered && !cover->count) return false;
    }
    return covered;
}

/* Whether the subtree at `node` is covered. The counting walk visits every node it can reach and files each node's
 * reasons; the other stops at the first. */
/* @cost O(nodes x (keys x rows + classes x keys x rows)) per subtree; as tree_cover_own and tree_cover_children; depth <= LUMILANG_MAX_DEPTH; bounded: a child is visited once per copy it stands in, which the nodes factor counts */
static bool tree_cover_node(tree_cover_t *cover, lumiv_t node)
{
    cover->missed = false;
    cover->n_found = 0;
    int kind = tree_cover_kind(cover, node);
    bool covered = !cover->missed;
    if (cover->count) {
        s_tree_cover.walked++;
        for (uint8_t seen = 0; seen < cover->n_found; seen++) {
            if (cover->found[seen] < 0) continue;
            s_tree_cover.reason[cover->found[seen]].nodes++;
            if (cover->n_found == 1) s_tree_cover.reason[cover->found[seen]].sole++;
        }
    }
    if (!covered && !cover->count) return false;
    if (kind == TK_SHAPES || kind == TK_SPACER) return covered;   /* a group's children are its shapes; a spacer and a placeholder build none */
    lumiv_t copy = cover->repeat ? repeat_copy_children(cover->c, node, 0) : lumiv_none();
    if (!lumiv_ok(copy)) return tree_cover_children(cover, lumiv_get(tree_instance(cover->c, node), LUMIK_CHILDREN), kind) && covered;
    for (int32_t index = 0; lumiv_ok(copy); copy = repeat_copy_children(cover->c, node, ++index)) {   /* a repeat of instances: each copy's children in its scope, as tree_add_repeat() adds them */
        if (tree_cover_children(cover, copy, kind)) continue;
        covered = false;
        if (!cover->count) return false;
    }
    return covered;
}

static const tree_cover_node_function s_tree_cover_node = tree_cover_node;

static void tree_cover_reset(void)
{
    s_tree_cover.count = s_tree_cover.lost = 0;
    s_tree_cover.walked = 0;
}

/* A screen document's count: its reasons from nothing, its top-level keys, then every node. Whether it is covered whole;
 * `*marks`: what its records read of the walk (TREE_BOX_PAINT, TREE_BIND_IGNORED, TREE_STRIP_CLAIM). */
/* @cost O(nodes x (keys x rows + classes x keys x rows)) per document; as tree_cover_node; bounded: a layer's nodes are the document's, counted in nodes */
static bool tree_cover_document(ctx_t *c, lumiv_t doc, lumiv_t root, uint8_t *marks)
{
    tree_cover_reset();
    bool covered = true;
    LUMIV_FOREACH(member, doc) {
        int key = lumiv_key(member);
        bool known = key == LUMIK_NONE || key == LUMIK_UNKNOWN;
        for (size_t at = 0; !known && at < sizeof TREE_COVER_DOCUMENT / sizeof TREE_COVER_DOCUMENT[0]; at++)
            known = TREE_COVER_DOCUMENT[at] == key;
        if (known) continue;
        tree_reason_once("doc", lumilang_key_name(key));
        covered = false;
    }
    tree_cover_index_t index;
    index.looked = 0;
    tree_cover_t cover = { .c = c, .count = true, .parent = -1, .index = &index };
    uint16_t scope = c->fs;
    if (!tree_cover_node(&cover, root)) covered = false;
    LUMIV_FOREACH(layer, lumiv_get(doc, LUMIK_LAYERS)) {   /* layers: every layer's root, up or not: one that shows later is built from the same rows */
        lumiv_t top = lumiv_get(layer, LUMIK_ROOT);
        cover.parent = -1;
        cover.control = false;
        if (lumiv_is_obj(top) && !tree_cover_node(&cover, top)) covered = false;   /* a root that hugs gives a stretching child its content as floor, as on a screen (DEC-265 2) */
    }
    c->fs = scope;
    c->cls_valid = false;
    *marks = cover.marks;
    return covered;
}
