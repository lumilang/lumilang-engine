/* POC, not for merge. The record path, what it covers: one row per kind and one per key it draws as the objects do,
 * the walk that holds a subtree to those rows, the reasons a node stays on objects (counted, by name) and the mode
 * that says what records may take. A track adds its rows to TREE_KIND and TREE_COVER and nowhere else. Included by
 * lumilang_tree.inc. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* --------------------------------------------------------------------------------------------------------- mode -- */

enum { TREE_MODE_OBJECTS, TREE_MODE_ID, TREE_MODE_WHOLE, TREE_MODE_ISLANDS };

static int s_tree_mode = -1;

/* LUMILANG_TREE_MODE, which a host run may override through the environment so an unchanged test runs in any mode. */
static int tree_mode(void)
{
    if (s_tree_mode >= 0) return s_tree_mode;
    s_tree_mode = LUMILANG_TREE_MODE;
#ifdef LUMILANG_LVGL_MOCK
    s_tree_mode = LV_MIN(s_tree_mode, TREE_MODE_ID);   /* the fake LVGL's tests read objects; the environment may still ask for more */
#endif
#ifndef ESP_PLATFORM
    const char *given = getenv("LUMILANG_TREE_MODE");
    if (given && given[0] >= '0' && given[0] <= '3' && !given[1]) s_tree_mode = given[0] - '0';
#endif
    return s_tree_mode;
}

void lumilang_tree_mode_debug(int mode) { s_tree_mode = mode; }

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
    uint32_t refused;       /* builds a limit turned back to objects, since the start */
} s_tree_cover;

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

/* A build a limit turned back to objects: counted, and named in the report. */
/* @cost O(reasons x len) per call; as tree_reason */
static void tree_refused(const char *name)
{
    tree_reason_once("limit", name);
    s_tree_cover.refused++;
}

/* The cover table chose records for the build running: what it could not have seen (an icon the store lacks) refuses
 * the build. Off for a document the `id` switch forced, which draws what it can. */
static bool s_tree_strict;

/* -------------------------------------------------------------------------------------------------- cover table -- */

/* The kinds, by TK_*: the document's word for each, and the type a dump gives the object it stands for. */
static const struct { uint16_t type; const char *name, *dumped; } TREE_KIND[] = {
    [TK_BOX] = { LUMIVV_BOX, "box", "obj" },          [TK_ROW] = { LUMIVV_ROW, "row", "obj" },
    [TK_COL] = { LUMIVV_COL, "col", "obj" },          [TK_SPACER] = { LUMIVV_SPACER, "spacer", "obj" },
    [TK_LABEL] = { LUMIVV_LABEL, "label", "label" },  [TK_BUTTON] = { LUMIVV_BUTTON, "button", "button" },
    [TK_IMAGE] = { LUMIVV_IMAGE, "image", "image" },  [TK_SLIDER] = { LUMIVV_SLIDER, "slider", "slider" },
    [TK_SHAPES] = { LUMIVV_SHAPES, "shapes", "obj" }, [TK_BAR] = { LUMIVV_BAR, "bar", "bar" },
    [TK_LINE] = { LUMIVV_LINE, "line", "obj" },       [TK_POLYGON] = { LUMIVV_POLYGON, "polygon", "obj" },   /* shapes */
    [TK_ARC] = { LUMIVV_ARC, "arc", "arc" },
};

/* @cost O(kinds) per node; kinds <= 10 */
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
#define TCK_ALL (TCK_DRAWN | TCK(TK_SHAPES) | TCK(TK_BAR) | TCK_SHAPE | TCK(TK_ARC))
#define TCK_VALUED (TCK(TK_BAR) | TCK(TK_SLIDER))
#define TCK_FLOW (TCK(TK_ROW) | TCK(TK_COL))
#define TCK_BOXES (TCK_FLOW | TCK(TK_BOX))
#define TCK_HOSTS (TCK_BOXES | TCK(TK_BUTTON))
#define TCK_FILLED (TCK_HOSTS | TCK(TK_SPACER))
#define TCK_TEXT (TCK(TK_LABEL) | TCK(TK_BUTTON))
#define TCK_CAST (TCK_FILLED | TCK_TEXT | TCK(TK_IMAGE) | TCK_SHAPE)   /* compose: the kinds whose record draws its classes' shadow */
/* The form of a value a key is covered in. */
enum {
    TV_ANY,        /* whatever the schema takes */
    TV_PLAIN,      /* a number, a flag or a word: read once at the build, so not a value the state may move */
    TV_VALUE,      /* that, or a value: a state change reads it again */
    TV_TEXT,       /* a text, but one with a `min` and a `max`: the label keeps the wider end's width, a record does not */
    TV_SIZE,       /* that, a percent only in whole percents: a record keeps no fraction of one */
    TV_CHILDREN,   /* an array, each child held to the table in its turn */
    TV_SCROLL,     /* `x`, and not under a host object */
    TV_CLASS,      /* names; one a value picks holds every class of the document to the table */
    TV_STYLE,      /* an object held to the class rows */
    TV_ON,         /* a tap's or a hold's `set` and nothing reported */
    TV_BIND,       /* a state key with whole `min`, `max` and `step` */
    TV_WHILE,      /* entries on pressed, disabled, checked or a value, each key a TC_LOOK row */
    TV_SIZES,      /* `when`: per size class, keys of this table in a plain form */
    TV_AT,         /* layout: a place, not eased (an eased `at` jumps on records) */
    TV_ALONG,      /* input: a scroll along the flow, a row's `x`, a col's or a box's `y`, and not under a host object */
    TV_MARGIN,     /* layout: on a child of a row or a col, where the objects keep room for it */
    TV_UNEASED,    /* shapes: any value but one with an `ease` (an eased turn jumps on records) */
    TV_NEEDLE,     /* shapes: a needle whose `value` has no `ease` */
};

typedef struct { uint16_t key; uint16_t kinds; uint8_t where, form; } tree_cover_key_t;

/* One row per key the record path reads as the object path does. A key with no row, or on a kind its row does not
 * name, keeps its subtree on objects under a counted reason. */
static const tree_cover_key_t TREE_COVER[] = {
    { LUMIK_TYPE, TCK_ALL, TC_NODE, TV_ANY },
    { LUMIK_ID, TCK_ALL, TC_NODE, TV_PLAIN },
    { LUMIK_CHILDREN, TCK_HOSTS | TCK(TK_SHAPES) | TCK(TK_ARC), TC_NODE, TV_CHILDREN },   /* shapes: an arc's, centred */
    { LUMIK_WIDTH, TCK_ALL, TC_NODE | TC_CLASS, TV_SIZE },
    { LUMIK_HEIGHT, TCK_ALL, TC_NODE | TC_CLASS, TV_SIZE },
    { LUMIK_MIN_WIDTH, TCK_ALL, TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_MIN_HEIGHT, TCK_ALL, TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_MAX_WIDTH, TCK_ALL, TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_MAX_HEIGHT, TCK_ALL, TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_GROW, TCK_ALL & ~TCK_HOSTS, TC_NODE | TC_CLASS, TV_PLAIN },   /* a grown container lays its children in its width before the grow */
    { LUMIK_WRAP, TCK_FLOW, TC_NODE, TV_PLAIN },
    { LUMIK_PADDING, TCK_HOSTS, TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_GAP, TCK_BOXES, TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_JUSTIFY, TCK_FLOW, TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_ALIGN, TCK_FLOW, TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_SCROLL, TCK_BOXES, TC_NODE, TV_ALONG },
    { LUMIK_CLASS, TCK_ALL, TC_NODE, TV_CLASS },
    { LUMIK_STYLE, TCK_ALL, TC_NODE, TV_STYLE },
    { LUMIK_WHEN, TCK_ALL, TC_NODE | TC_CLASS, TV_SIZES },
    { LUMIK_TEXT, TCK_TEXT, TC_NODE, TV_TEXT },
    { LUMIK_SRC, TCK(TK_IMAGE), TC_NODE, TV_PLAIN },
    { LUMIK_ALT, TCK(TK_IMAGE), TC_NODE, TV_PLAIN },
    { LUMIK_TINT, TCK(TK_IMAGE), TC_NODE | TC_LOOK, TV_PLAIN },
    { LUMIK_BIND, TCK(TK_SLIDER), TC_NODE, TV_BIND },
    { LUMIK_ON, TCK_DRAWN, TC_NODE, TV_ON },
    { LUMIK_WHILE, TCK_DRAWN, TC_NODE | TC_CLASS, TV_WHILE },
    { LUMIK_DISABLED, TCK_DRAWN, TC_NODE, TV_ANY },
    { LUMIK_CHECKED, TCK_DRAWN, TC_NODE, TV_ANY },
    { LUMIK_HIDDEN, TCK_ALL, TC_NODE, TV_ANY },
    { LUMIK_BACKGROUND_COLOR, TCK_FILLED | TCK_VALUED | TCK(TK_ARC), TC_NODE | TC_CLASS | TC_LOOK, TV_VALUE },   /* shapes: an arc's object paints its box too */
    { LUMIK_BORDER_RADIUS, TCK_FILLED | TCK_VALUED | TCK(TK_ARC), TC_NODE | TC_CLASS | TC_LOOK, TV_PLAIN },
    { LUMIK_COLOR, (TCK_DRAWN & ~TCK(TK_IMAGE)) | TCK(TK_ARC), TC_NODE | TC_CLASS | TC_LOOK, TV_VALUE },   /* shapes: a text colour an arc has no text for */
    { LUMIK_FONT, TCK_DRAWN, TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_BACKGROUND_OPACITY, TCK_FILLED, TC_NODE | TC_CLASS | TC_LOOK, TV_PLAIN },   /* paint: read as the class rows */
    /* kinds: a bar's value, a bar's and a slider's fill */
    { LUMIK_VALUE, TCK(TK_BAR) | TCK(TK_ARC), TC_NODE, TV_ANY },   /* shapes: an arc's too */
    { LUMIK_GRADIENT_TO, TCK_VALUED | TCK_FILLED | TCK(TK_ARC), TC_NODE | TC_CLASS, TV_PLAIN },   /* paint: a box's LVGL ramp too; shapes: a ramp an arc's ring does not take */
    { LUMIK_GRADIENT_DIRECTION, TCK_VALUED | TCK_FILLED | TCK(TK_ARC), TC_NODE | TC_CLASS, TV_PLAIN },
    /* paint: a border, the fill the paint kernel draws (every fill key goes through apply_fill_to) */
    { LUMIK_BORDER_WIDTH, TCK_FILLED, TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_BORDER_COLOR, TCK_FILLED, TC_NODE | TC_CLASS | TC_LOOK, TV_PLAIN },
    { LUMIK_GRADIENT_SHAPE, TCK_FILLED, TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_GRADIENT_VIA, TCK_FILLED, TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_GRADIENT_VIA_AT, TCK_FILLED, TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_FILL_COLOR, TCK_FILLED, TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_FILL_DITHER, TCK_FILLED, TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_FILL_GRAIN, TCK_FILLED, TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_FILL_SEED, TCK_FILLED, TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_FILL_PATTERN, TCK_FILLED, TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_FILL_LEVEL, TCK_FILLED, TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_FILL_PITCH, TCK_FILLED, TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_FILL_ANGLE, TCK_FILLED, TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_FILL_JITTER, TCK_FILLED, TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_FILL_ALPHA, TCK_FILLED, TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_FILL_COUNT, TCK_FILLED, TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_FILL_GLOW, TCK_FILLED, TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_FILL_GLOW_AT, TCK_FILLED, TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_FILL_BLUR, TCK_FILLED, TC_NODE | TC_CLASS, TV_PLAIN },
    /* layout */
    { LUMIK_AT, TCK_ALL, TC_NODE | TC_CLASS, TV_AT },
    { LUMIK_COLUMNS, TCK_BOXES, TC_NODE | TC_CLASS, TV_ANY },
    { LUMIK_SPAN, TCK_ALL, TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_RESERVE, TCK(TK_LABEL), TC_NODE | TC_CLASS, TV_ANY },
    { LUMIK_TEXT_ALIGN, TCK_TEXT, TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_MAX_LINES, TCK_TEXT, TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_TEXT_OVERFLOW, TCK_TEXT, TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_MARGIN, TCK_ALL, TC_NODE | TC_CLASS, TV_MARGIN },
    { LUMIK_MARGIN_TOP, TCK_ALL, TC_NODE | TC_CLASS, TV_MARGIN },
    { LUMIK_MARGIN_RIGHT, TCK_ALL, TC_NODE | TC_CLASS, TV_MARGIN },
    { LUMIK_MARGIN_BOTTOM, TCK_ALL, TC_NODE | TC_CLASS, TV_MARGIN },
    { LUMIK_MARGIN_LEFT, TCK_ALL, TC_NODE | TC_CLASS, TV_MARGIN },
    /* looks */
    { LUMIK_OPACITY, TCK_BOXES | TCK_TEXT | TCK(TK_IMAGE), TC_NODE | TC_CLASS | TC_LOOK, TV_VALUE },
    { LUMIK_OPACITY, TCK_SHAPE, TC_CLASS, TV_PLAIN },   /* compose: a class's fade of a line or polygon (a node's own `opacity` is unread on objects) */
    { LUMIK_REPEAT, TCK_BOXES | TCK_TEXT, TC_LOOK, TV_ANY },
    { LUMIK_ALTERNATE, TCK_BOXES | TCK_TEXT, TC_LOOK, TV_ANY },
    { LUMIK_FROM, TCK_BOXES | TCK_TEXT, TC_LOOK, TV_ANY },
    { LUMIK_DURATION, TCK_BOXES | TCK_TEXT, TC_LOOK, TV_ANY },
    { LUMIK_TIMING_FUNCTION, TCK_BOXES | TCK_TEXT, TC_LOOK, TV_ANY },
    { LUMIK_TRANSITION_PROPERTY, TCK_BOXES | TCK_TEXT, TC_NODE | TC_CLASS | TC_LOOK, TV_ANY },
    /* input */
    { LUMIK_HIT, TCK_DRAWN, TC_NODE, TV_ANY },
    { LUMIK_DRAG, TCK_BOXES, TC_NODE, TV_ANY },
    { LUMIK_SCROLL_SNAP, TCK_BOXES, TC_NODE | TC_CLASS, TV_PLAIN },
    /* shapes: a line's or a polygon's points and paints; a paint key on the node itself is read by neither path */
    { LUMIK_POINTS, TCK_SHAPE, TC_NODE, TV_ANY },
    { LUMIK_NEEDLE, TCK(TK_LINE), TC_NODE, TV_NEEDLE },
    { LUMIK_TICKS, TCK(TK_LINE), TC_NODE, TV_ANY },
    { LUMIK_ROTATE, TCK_SHAPE, TC_NODE, TV_UNEASED },
    { LUMIK_STROKE_COLOR, TCK_SHAPE, TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_STROKE_WIDTH, TCK_SHAPE, TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_FILL_COLOR, TCK_SHAPE | TCK(TK_ARC), TC_NODE | TC_CLASS, TV_PLAIN },   /* a polygon's fill; nothing on an arc */
    /* shapes: an arc's ring and its colours; `from` and `to` are its track here and a look's elsewhere (tree_cover_row) */
    { LUMIK_ARC_WIDTH, TCK(TK_ARC), TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_ARC_KNOB, TCK(TK_ARC), TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_ARC_MODE, TCK(TK_ARC), TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_ARC_COLOR, TCK(TK_ARC), TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_TRACK_COLOR, TCK(TK_ARC), TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_FROM, TCK(TK_ARC), TC_NODE | TC_CLASS, TV_PLAIN },
    { LUMIK_TO, TCK(TK_ARC), TC_NODE | TC_CLASS, TV_PLAIN },
    /* compose: what the object path draws through a kept bitmap (lumilang_tree_compose.inc) */
    { LUMIK_CACHE, TCK_BOXES | TCK(TK_SHAPES), TC_NODE, TV_PLAIN },   /* the kinds that read it; on any other the object path tells it unread */
    { LUMIK_CLIP, TCK_ALL, TC_CLASS, TV_PLAIN },   /* a class's on any kind; the kinds that host children cut their lines by it */
    { LUMIK_RADIUS, TCK(TK_IMAGE), TC_NODE, TV_PLAIN },   /* an image's corners, cut by the picture's own draw */
    { LUMIK_SHADOW_X, TCK_CAST, TC_CLASS, TV_PLAIN },   /* a class's shadow, drawn under the record by shadow_draw() */
    { LUMIK_SHADOW_Y, TCK_CAST, TC_CLASS, TV_PLAIN },
    { LUMIK_SHADOW_BLUR, TCK_CAST, TC_CLASS, TV_PLAIN },
    { LUMIK_SHADOW_SPREAD, TCK_CAST, TC_CLASS, TV_PLAIN },
    { LUMIK_SHADOW_COLOR, TCK_CAST, TC_CLASS, TV_PLAIN },
    { LUMIK_SHADOW_OPACITY, TCK_CAST, TC_CLASS, TV_PLAIN },
    /* compose: end */
};

/* The top-level keys a document may carry and still be drawn from records whole; a `_` key and an unknown one are no
 * key to either path. */
static const uint16_t TREE_COVER_DOCUMENT[] = {
    LUMIK_LUMILANG, LUMIK_ROOT, LUMIK_ID, LUMIK_CLASSES, LUMIK_COMPONENTS,
    LUMIK_LAYERS,   /* compose: build_layers() puts them on LVGL's top layer, over the records; their sheets host islands */
};

/* ---------------------------------------------------------------------------------------------------- the walk -- */

typedef struct {
    ctx_t *c;
    bool count;         /* the document's counting walk: every node visited, every reason filed */
    bool hosted;        /* under a host object: what only a whole document covers is refused */
    bool control;       /* the node being read takes a press, or a record above it would */
    bool missed;        /* the node being read has a reason */
    int8_t kind;        /* the node being read's TK_* */
    int8_t parent;      /* its parent's TK_*, -1 a host object or none */
    int8_t found[6];    /* the reasons of the node being read, each once */
    uint8_t n_found;
} tree_cover_t;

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

/* The row for `key`: the one naming `kind` where a key has a row per kind (shapes: `from` on an arc, in a look elsewhere),
 * else the first. */
/* @cost O(rows) per key; rows = the cover table's */
static const tree_cover_key_t *tree_cover_row(int key, int kind)
{
    const tree_cover_key_t *first = NULL;
    for (size_t row = 0; row < sizeof TREE_COVER / sizeof TREE_COVER[0]; row++) {
        if (TREE_COVER[row].key != key) continue;
        if (TREE_COVER[row].kinds & TCK(kind)) return &TREE_COVER[row];
        if (!first) first = &TREE_COVER[row];
    }
    return first;
}

static bool tree_cover_value(lumiv_t value) { return lumiv_ok(value) && !lumiv_is_obj(value) && !lumiv_is_arr(value); }

static bool tree_cover_plain(lumiv_t value) { return tree_cover_value(value) && !value_is(value); }

static bool tree_cover_fraction(lumiv_t value) { return lumiv_is_str(value) && lumiv_vocab(value) == LUMIVV_PCT && luminode_int(value.d, value.h) % 100; }

/* A `when` entry's value: of a row whose form is a plain one, and plain itself. */
static bool tree_cover_fixed(const tree_cover_key_t *row, lumiv_t value)
{
    if (row->form != TV_PLAIN && row->form != TV_SIZE && row->form != TV_VALUE) return false;
    return tree_cover_plain(value) && !(row->form == TV_SIZE && tree_cover_fraction(value));
}

static void tree_cover_key(tree_cover_t *cover, lumiv_t member, int kind, int where, const char *what);
static lumiv_t tree_instance(const ctx_t *c, lumiv_t node);

/* @cost O(keys x rows) per object; as tree_cover_key over its members */
static void tree_cover_members(tree_cover_t *cover, lumiv_t object, int kind, int where, const char *what)
{
    LUMIV_FOREACH(member, object) tree_cover_key(cover, member, kind, where, what);
}

/* `on`: each verb's action one the records do (tree_action_miss(), lumilang_tree_values.inc); a miss named by verb and key. */
/* @cost O(verbs x keys) per node; verbs <= 8, keys <= 4; bounded: a miss is counted as tree_reason, reasons <= TREE_REASONS */
static void tree_cover_on(tree_cover_t *cover, lumiv_t on)
{
    char detail[24];
    LUMIV_FOREACH(verb, on) {
        int key = lumiv_key(verb);
        if (key == LUMIK_NONE || key == LUMIK_UNKNOWN) continue;
        int missed = tree_action_miss(key, verb);
        if (missed < 0) continue;
        const char *name = lumilang_key_name(key), *what = lumilang_key_name(missed);
        snprintf(detail, sizeof detail, ".%s%s%s", name ? name : "other", missed ? "." : lumiv_is_obj(verb) ? "" : "=name", missed ? what ? what : "other" : "");
        tree_cover_miss(cover, "key", "on", detail);
    }
}

/* `bind`: a state key, with whole numbers for its range. */
/* @cost O(keys) per node; keys <= 4 */
static bool tree_cover_bind(lumiv_t bind)
{
    unsigned length = 0;
    if (!lumiv_is_obj(bind) || !binding_key(bind, &length)) return false;   /* the key tree_slide() writes */
    LUMIV_FOREACH(member, bind) {
        int key = lumiv_key(member);
        if (key == LUMIK__ || key == LUMIK_NONE || key == LUMIK_UNKNOWN) continue;
        if ((key != LUMIK_MIN && key != LUMIK_MAX && key != LUMIK_STEP) || lumiv_type(member) != LUMIN_INT) return false;
    }
    return true;
}

/* Whether a `while` entry is on a state the records keep, or on a value; one that is not is counted. */
/* @cost O(reasons x len) per miss; as tree_cover_miss */
static bool tree_cover_state(tree_cover_t *cover, lumiv_t entry)
{
    lumiv_t state = lumiv_get(entry, LUMIK_STATE);
    int word = lumiv_is_str(state) ? lumiv_vocab(state) : -1;
    bool kept = word == LUMIVV_PRESSED || word == LUMIVV_DISABLED || word == LUMIVV_CHECKED || word == LUMIVV_DRAGGING || word == LUMIVV_FOCUSED || word == LUMIVV_EDITED;
    if (!lumiv_is_obj(entry) || !(value_is(state) || kept)) {
        tree_cover_miss(cover, "while", "state", NULL);
        return false;
    }
    if (!value_is(state) && cover->hosted && !cover->control) {   /* its control is the host or above it: an object's state */
        tree_cover_miss(cover, "while", "state", "@host");
        return false;
    }
    return true;
}

/* `while`: each entry on a state the records keep or on a value, each of its keys a TC_LOOK row. */
/* @cost O(entries x keys x rows) per node; entries <= TREE_LOOK_ENTRIES */
static void tree_cover_while(tree_cover_t *cover, lumiv_t list, int kind)
{
    if (!lumiv_is_arr(list)) { tree_cover_miss(cover, "value", "while", NULL); return; }
    LUMIV_FOREACH(entry, list) {
        if (!tree_cover_state(cover, entry)) continue;
        LUMIV_FOREACH(member, entry) {
            int key = lumiv_key(member);
            if (key == LUMIK_STATE || key == LUMIK_NONE || key == LUMIK_UNKNOWN) continue;
            if ((key == LUMIK_DURATION || key == LUMIK_TIMING_FUNCTION) && tree_cover_plain(member)) continue;
            tree_cover_key(cover, member, kind, TC_LOOK, "while");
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

/* A size: plain. A fraction of a percent is counted under its own name. */
/* @cost O(reasons x len) per miss; as tree_cover_miss */
static bool tree_cover_size(tree_cover_t *cover, lumiv_t member, const char *name)
{
    if (!tree_cover_plain(member)) return false;
    if (tree_cover_fraction(member)) tree_cover_miss(cover, "value", name, "=fraction");
    return true;
}

/* A text: any, a range's width kept as the objects keep it (tree_reserve_read()); one that fades between picked values
 * is counted under its own name. */
/* @cost O(reasons x len) per miss; as tree_cover_miss */
static bool tree_cover_text(tree_cover_t *cover, lumiv_t member, const char *name)
{
    if (cover->kind != TK_LABEL && value_is(member) && value_fades(cover->c, member))   /* a button's caption fades on objects only; a label's on both (looks) */
        tree_cover_miss(cover, "value", name, "=fades");
    return true;
}

/* values: a key inside a `when` patch beyond the plain forms: one the records read through P() at the build, as the
 * objects do (the kind itself, hidden, disabled, checked, a grid's columns, a reserve), a plain class list (resolved
 * with the node's, which tree_cover_own walks), or a scroll along the flow. */
static bool tree_when_patched(const tree_cover_t *cover, const tree_cover_key_t *row, lumiv_t patch, int kind)
{
    switch (row->form) {
    case TV_ANY:
        return row->key == LUMIK_TYPE || row->key == LUMIK_HIDDEN || row->key == LUMIK_DISABLED || row->key == LUMIK_CHECKED
            || row->key == LUMIK_COLUMNS || row->key == LUMIK_RESERVE;
    case TV_CLASS: return !value_is(patch);
    case TV_ALONG: return lumiv_is_str(patch) && lumiv_vocab(patch) == (kind == TK_ROW ? LUMIVV_X : LUMIVV_Y) && !cover->hosted;   /* tree_cover_flow()'s rule */
    default: return false;
    }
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
            if (key == LUMIK_NONE || key == LUMIK_UNKNOWN) continue;
            const tree_cover_key_t *inner = tree_cover_row(key, kind);
            if (kind == TK_SHAPES && !inner) continue;   /* the group's own key, read by lumilang_shapes.inc on both paths */
            if (!(inner && (inner->where & where) && (inner->kinds & TCK(kind))
                  && (tree_cover_fixed(inner, patch) || tree_when_patched(cover, inner, patch, kind))))
                tree_cover_miss(cover, what, "when", ".key");
        }
    }
    return true;
}

/* layout: a value with an `ease`, or a list holding one; records place it where it ends. */
/* @cost O(items) per key; items <= 4, an `at`'s */
static bool tree_cover_eased(lumiv_t value)
{
    if (lumiv_ok(value) && lumiv_eased(value)) return true;
    if (lumiv_is_arr(value)) LUMIV_FOREACH(item, value) if (lumiv_ok(item) && lumiv_eased(item)) return true;
    return false;
}

/* A form that holds keys of its own, each read against the table in its turn. False: the value is not of that form. */
/* @cost O(classes x keys x rows) per key; as tree_cover_picked, tree_cover_members, tree_cover_on, tree_cover_while and tree_cover_sizes */
static bool tree_cover_nested(tree_cover_t *cover, const tree_cover_key_t *row, lumiv_t member, int kind, int where, const char *what)
{
    switch (row->form) {
    case TV_CLASS:
        if (value_is(member)) tree_cover_picked(cover, kind);
        return true;
    case TV_STYLE:
        if (lumiv_is_obj(member)) tree_cover_members(cover, member, kind, TC_CLASS, "class");
        return lumiv_is_obj(member);
    case TV_ON:
        if (lumiv_is_obj(member)) tree_cover_on(cover, member);
        return lumiv_is_obj(member);
    case TV_WHILE:
        if (where != TC_LOOK) tree_cover_while(cover, member, kind);
        return where != TC_LOOK;
    case TV_SIZES: return tree_cover_sizes(cover, member, kind, where, what);
    default: return true;
    }
}

/* The forms that read the node's place in the flow: a scroll along it and not under a host object, a margin under a
 * row or a col. */
static bool tree_cover_flow(const tree_cover_t *cover, int form, lumiv_t member, int kind)
{
    if (form == TV_MARGIN) return cover->parent == TK_ROW || cover->parent == TK_COL;
    int along = form == TV_SCROLL || kind == TK_ROW ? LUMIVV_X : LUMIVV_Y;
    return lumiv_is_str(member) && lumiv_vocab(member) == along && !cover->hosted;
}

/* Whether `member` is of its row's form. A form with reasons of its own counts them and answers true. */
/* @cost O(classes x keys x rows) per key; as tree_cover_nested */
static bool tree_cover_form(tree_cover_t *cover, const tree_cover_key_t *row, lumiv_t member, int kind, int where, const char *what)
{
    const char *name = lumilang_key_name(row->key);
    switch (row->form) {
    case TV_PLAIN: return tree_cover_plain(member);
    case TV_SIZE: return tree_cover_size(cover, member, name);
    case TV_VALUE: return tree_cover_value(member);
    case TV_TEXT: return tree_cover_text(cover, member, name);
    case TV_CHILDREN: return lumiv_is_arr(member);
    case TV_SCROLL: case TV_ALONG: case TV_MARGIN: return tree_cover_flow(cover, row->form, member, kind);
    case TV_AT: case TV_UNEASED: return !tree_cover_eased(member);
    case TV_NEEDLE: return lumiv_is_obj(member) && !tree_cover_eased(lumiv_get(member, LUMIK_VALUE));
    case TV_BIND: return tree_cover_bind(member);
    default: return tree_cover_nested(cover, row, member, kind, where, what);
    }
}

/* One member of a node, a class or a `while` entry against its row. */
/* @cost O(rows + keys x rows) per key; as tree_cover_row and the form's own read; bounded: a miss is counted as tree_reason, reasons <= TREE_REASONS */
static void tree_cover_key(tree_cover_t *cover, lumiv_t member, int kind, int where, const char *what)
{
    int key = lumiv_key(member);
    if (key == LUMIK_NONE || key == LUMIK_UNKNOWN) return;
    const tree_cover_key_t *row = tree_cover_row(key, kind);
    const char *name = lumilang_key_name(key);
    char detail[12];
    if (!row || !(row->where & where)) { tree_cover_miss(cover, what, name, NULL); return; }
    if (!(row->kinds & TCK(kind))) {
        snprintf(detail, sizeof detail, "@%s", TREE_KIND[kind].name);
        tree_cover_miss(cover, what, name, detail);
        return;
    }
    if (!tree_cover_form(cover, row, member, kind, where, what)) tree_cover_miss(cover, "value", name, NULL);
}

/* kinds: a shapes group: lumilang_shapes.inc builds, lays out and draws it whole from its own keys, so a key without a
 * row is the group's; a camera scene is not hosted, and a key with a row is held to it. */
/* @cost O(keys x rows) per group; as tree_cover_key */
static int tree_cover_group(tree_cover_t *cover, lumiv_t node)
{
    if (lumiv_ok(lumiv_get_out(node, LUMIK_CAMERA))) {
        tree_cover_miss(cover, "kind", "scene3d", NULL);
        return TK_SHAPES;
    }
    LUMIV_FOREACH(member, node) {
        int key = lumiv_key(member);
        if (key != LUMIK_NONE && key != LUMIK_UNKNOWN && tree_cover_row(key, TK_SHAPES)) tree_cover_key(cover, member, TK_SHAPES, TC_NODE, "key");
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
        if (key == LUMIK_COUNT && lumiv_type(member) == LUMIN_INT) continue;
        tree_cover_miss(cover, "key", lumilang_key_name(key), "@repeat");
    }
    return cover->parent;
}

/* The node's own keys and its classes' against the table; its kind, -1 for one the records do not draw. */
/* @cost O(keys x rows + classes x keys x rows) per node; classes <= 8, the node's names */
static int tree_cover_own(tree_cover_t *cover, lumiv_t node)
{
    ctx_t *c = cover->c;
    node = tree_instance(c, node);   /* kinds: an instance is its definition's root, in its scope, as the records build it */
    scope_read_in(c, node.s);
    c->cls_valid = false;
    lumiv_t type = lumiv_get(node, LUMIK_TYPE);
    int kind = lumiv_is_str(type) ? tree_kind(lumiv_vocab(type)) : -1;
    if (kind < 0) {
        tree_cover_miss(cover, "kind", lumiv_is_str(type) ? lumilang_value_name(lumiv_vocab(type)) : NULL, NULL);
        return -1;
    }
    cover->kind = (int8_t) kind;
    if (kind == TK_SHAPES) return tree_cover_group(cover, node);
    bool pressed = kind == TK_BUTTON || kind == TK_SLIDER || lumiv_ok(lumiv_get(node, LUMIK_ON)) || lumiv_ok(lumiv_get(node, LUMIK_BIND));
    cover->control |= pressed;
    tree_cover_members(cover, node, kind, TC_NODE, "key");
    if (kind == TK_LABEL && !lumiv_ok(lumiv_get(node, LUMIK_TEXT))) tree_cover_miss(cover, "value", "text", "=none");   /* the objects' is a line high */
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
    return lumiv_is_str(type) && lumiv_vocab(type) == LUMIVV_REPEAT ? tree_cover_repeat(cover, node) : tree_cover_own(cover, node);
}

/* Whether the subtree at `node` is covered. The counting walk visits every node it can reach and files each node's
 * reasons; the other stops at the first. */
/* @cost O(nodes x (keys x rows + classes x keys x rows)) per subtree; as tree_cover_own; depth <= LUMILANG_MAX_DEPTH */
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
    bool control = cover->control;
    int8_t parent = cover->parent;
    lumiv_t children = kind == TK_SHAPES ? lumiv_none() : lumiv_get(tree_instance(cover->c, node), LUMIK_CHILDREN);   /* a group's children are its shapes */
    if (lumiv_is_arr(children)) LUMIV_FOREACH(child, children) {
        if (!lumiv_is_obj(child)) continue;
        cover->control = control;
        cover->parent = (int8_t) kind;
        if (!tree_cover_node(cover, child)) covered = false;
        cover->parent = parent;
        if (!covered && !cover->count) return false;
    }
    return covered;
}

static void tree_cover_reset(void)
{
    s_tree_cover.count = s_tree_cover.lost = 0;
    s_tree_cover.walked = 0;
}

/* A screen document's count: its reasons from nothing, its top-level keys, then every node. Whether it is covered whole. */
/* @cost O(nodes x (keys x rows + classes x keys x rows)) per document; as tree_cover_node */
static bool tree_cover_document(ctx_t *c, lumiv_t doc, lumiv_t root)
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
    tree_cover_t cover = { .c = c, .count = true, .parent = -1 };
    uint16_t scope = c->fs;
    if (!tree_cover_node(&cover, root)) covered = false;
    c->fs = scope;
    c->cls_valid = false;
    return covered;
}

/* Whether every child of `node` is covered as a record under a host object; nothing counted. */
/* @cost O(nodes x (keys x rows + classes x keys x rows)) per host; as tree_cover_node; bounded: depth <= LUMILANG_MAX_DEPTH */
static bool tree_cover_children(ctx_t *c, lumiv_t node)
{
    lumiv_t type = lumiv_get(node, LUMIK_TYPE);
    tree_cover_t cover = { .c = c, .hosted = true, .parent = (int8_t) (lumiv_is_str(type) ? tree_kind(lumiv_vocab(type)) : -1) };   /* the host's kind */
    uint16_t scope = c->fs;
    bool covered = true, any = false;
    LUMIV_FOREACH(child, lumiv_get(node, LUMIK_CHILDREN)) {
        any = true;
        cover.control = false;
        if (!lumiv_is_obj(child) || !tree_cover_node(&cover, child)) { covered = false; break; }
    }
    c->fs = scope;
    c->cls_valid = false;
    return covered && any;
}
