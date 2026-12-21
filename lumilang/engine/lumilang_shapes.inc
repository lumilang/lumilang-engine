#pragma once
/* A `shapes` group: one widget that draws its children itself, repainting only
 * the ones whose box or paint moved. A part of lumilang.c. @req UI-59 */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* Children once every repeat is expanded: sh[] is sized to exactly them, so this is a sanity ceiling, not a pool.
 * A group past it is refused with F100; lumilangcheck.js's SHAPES_MAX is this number (lumilang/test_lumilang.py). */
#define LUMILANG_SHAPES_MAX 1024
/* Invalid areas one update adds: LVGL keeps 32 (LV_INV_BUF_SIZE) and joins them into one box past it (patches/lvgl/0014). */
#define LUMILANG_SHAPES_DIRTY 4
#define LUMILANG_SHAPES_BINDINGS 8

LUMILANG_UNPADDED_BEGIN
typedef struct {
    lv_color_t bg, border;   // namecheck: ok existing name, only moved off a line that held the ramp's colour
    ramp_t ramp;
    lv_opa_t bg_opa, pad, opa;   /* pad zero: a border draws opaque under `opa` */
    uint8_t reads;     /* while `picks` is known, the keys its classes read (SHAPES_KEY_*); not what it paints */
    uint16_t picks;    /* the branches its classes' conditions took (class_picks()), 0 unknown */
    int16_t border_w, radius;   /* a record's width already: no screen is 32 K px, so lengths clamp (shape_paint_class()) */   // namecheck: ok existing name, only narrowed
    uint8_t shadow;           /* 1 + the group's shadow[] entry its classes state (shapes_shadow()), 0 none */
    int8_t shadow_x, shadow_y;   /* that shadow's offset, and how far past it reaches: what shape_bounds() grows `drawn` by */
    uint8_t shadow_grow;
#if LUMILANG_LIGHTS
    paint_light_t light;      /* a box's `fill-glow` (0: no light) and `fill-glow-at` */
    uint8_t unused[2];        /* zero: a word multiple is copied and compared in words, smaller code than 26 B */
#endif
} shape_paint_t;
#define SHAPE_PATH_RADIUS INT16_MIN   /* a box's radius no class gives: the box is a path's (lumilang_path.inc) */

/* An area in int16 px, as shapes, records and frames keep one; lv_area_t only where LVGL takes it. */
typedef struct { int16_t x1, y1, x2, y2; } area16_t;
LUMILANG_UNPADDED_END

static __attribute__((noinline)) area16_t area16_clamped(int32_t x1, int32_t y1, int32_t x2, int32_t y2)
{
    return (area16_t) { to_i16(x1), to_i16(y1), to_i16(x2), to_i16(y2) };
}

/* `area` in int16; a side past +-32767 px is off any glass and stays off it clamped (box_clamped()). */
LUMIV_INLINE area16_t area16(const lv_area_t *area)
{
    uint32_t past = ((uint32_t) area->x1 + 0x8000u) | ((uint32_t) area->y1 + 0x8000u) | ((uint32_t) area->x2 + 0x8000u)
                  | ((uint32_t) area->y2 + 0x8000u);
    if (past > 0xFFFFu) return area16_clamped(area->x1, area->y1, area->x2, area->y2);
    return (area16_t) { (int16_t) area->x1, (int16_t) area->y1, (int16_t) area->x2, (int16_t) area->y2 };
}

LUMIV_INLINE lv_area_t area_wide(area16_t area) { return (lv_area_t) { area.x1, area.y1, area.x2, area.y2 }; }

static bool fits16_area(const lv_area_t *area)
{
    return area->x1 >= INT16_MIN && area->y1 >= INT16_MIN && area->x2 <= INT16_MAX && area->y2 <= INT16_MAX;
}

typedef struct {
    uint16_t node, rbind;       /* the template, and its repeat's `binding` */
    uint8_t i, total;
    bool hidden, vis;
    uint8_t box_dyn, paint_dyn, pts_dyn;   /* what each part reads: READ_STATE | READ_TICK, the box's with BOX_STILL */
    uint8_t rep;                /* 1 + its entry in g->rep, which carries an outer repeat's index (0: none) */
    area16_t box, drawn;        /* in the group's content box; `drawn` what it paints, when `vis` */
    shape_paint_t paint;
    line_draw_t *ld;            /* a polygon's or line's points; NULL for a box */
} shape_t;  /* .total's uint8_t fit is asserted at LUMILANG_REPEAT_MAX_COUNT's #define */
/* A shape's line, read: NULL without the lines part, where shape_init() refuses a line and shape_load() and shape_keep()
 * keep none, so what only a line reaches is not linked (test_minimal.py's boxes build holds it). @req UI-208 */
#define SHAPE_LINE(line) (LUMILANG_LINES ? (line) : NULL)

/* A shape kept as what it paints, in place of its shape_t (56 B, 60 with lights) and line_draw_t: packed points, a box
 * with no gradient, or a text. `reads`: its box's READ_*, the paint's shifted by 2; one that reads is evaluated through a
 * stack shape_t (shape_load()). Every kind starts with `rep` (1 + its g->rep entry, 0 none) and `bits` (ST_STILL, a
 * line's n and ST_KEPT; a box's `fill-glow-at` from bit 1). A line's `pts` is its points' document node or, with
 * ST_KEPT, their first pair in group_kept(). An initialiser zeroes only the union's first member, so it covers the union. */
LUMILANG_UNPADDED_BEGIN
typedef struct {
    uint16_t node;             /* the template */
    int16_t x1, y1, x2, y2;    /* its box in the group's content box */
    uint8_t flags : 4, reads : 4;
    uint8_t i;
    union {
        struct { uint8_t rep, bits; int16_t border_w, radius; lv_color_t bg, border; lv_opa_t bg_opa, pad, opa; uint8_t glow; } b;   // namecheck: ok existing names, a light's glow added
        struct { uint8_t rep, bits; } c;   /* what every kind starts with */
        struct { uint8_t rep, bits; uint16_t pts; uint8_t width, opa; lv_color_t color, fill; float rot; } l;   /* packed `points` */
        /* a `label`: its text at g->text + text, its font role (0: the group's font) and colour; its box hugs the text */
        struct { uint8_t rep, bits; uint16_t text, role; uint8_t cap; lv_color_t color; lv_opa_t opa; uint8_t unused; } t;
    };
} shape_st_t;
LUMILANG_UNPADDED_END
_Static_assert(sizeof(void *) != 4 || sizeof(shape_st_t) == 28, "shape_st_t is 28 B on a 32-bit target");
_Static_assert(offsetof(shape_st_t, b) + sizeof(((shape_st_t *) 0)->b) == sizeof(shape_st_t), "the union's first member covers it");
enum { ST_CLOSED = 1, ST_STROKE = 2, ST_HIDDEN = 4, ST_BOX = 8 };
#define ST_TEXT (ST_BOX | ST_CLOSED)   /* no box is closed: the pair marks a text record */

/* A record's box from a shape's. */
LUMIV_INLINE void record_box_take(shape_st_t *record, area16_t box)
{
    record->x1 = box.x1, record->y1 = box.y1, record->x2 = box.x2, record->y2 = box.y2;
}
#define BOX_STILL 4u   /* in box_dyn: only `hidden` reads; `at`, `width` and `height` read nothing, so the box holds */
#define ST_STILL 1u    /* in a record's bits: BOX_STILL */
#define ST_UNREAD 2u   /* in a text record's bits: hidden since it was built, so nothing of it read yet (no room, paint or size) */
#define ST_KEPT 0x80u  /* in a line record's bits: its `pts` is a pair's index in group_kept() */
#define KEPT_FINE 0x8000u   /* in such a `pts`: the points are two floats each (two pairs), not hundredths of a percent */
#define KEPT_AT_MAX 0x7FFFu   /* the last pair a record's `pts` can index */
#define ST_KIND_TEXT 1u   /* in a group's `kinds`: it holds a text record */
#define ST_KIND_PATH 2u   /* in a group's `kinds`: it holds a turned path, whose record shape_load() marks a path */   // namecheck: ok the record kinds share ST_KIND_TEXT's prefix

static inline bool st_text(const shape_st_t *t) { return LUMILANG_SHAPE_TEXT && (t->flags & ST_TEXT) == ST_TEXT; }   /* shape_text_init() alone makes one */
static inline uint8_t st_points(const shape_st_t *record) { return (uint8_t) (record->l.bits >> 1 & 0x3Fu); }
/* The first of a record's pairs in group_kept(), KEPT_FINE set for floats, or -1 if its points are a document node's (or it
 * is a box or a text). */
static int32_t record_kept_at(const shape_st_t *record) { return LUMILANG_LINES && !(record->flags & ST_BOX) && (record->l.bits & ST_KEPT) ? record->l.pts : -1; }

/* A repeat that shapes were built in: its `binding` and count, and its outer repeat's `as`, index and count, what
 * shape_eval() re-reads them with. */
typedef struct { uint16_t rbind; uint8_t total, oi; uint16_t as; uint8_t ot, run; } shapes_rep_t;
/* `run`: its one record is a template every instance is drawn from (shapes_run()), RUN_FLAT over `total` instances or
 * RUN_NESTED over `ot` x `total`, the outer index read by `as`; 0: its records are its instances. */
enum { RUN_FLAT = 1, RUN_NESTED = 2 };
#define RUN_KIND(run) ((run) & 3u)
#define RUN_SLOT(run) ((run) >> 2)   /* its group_runs() entry */
#define RUNS_MAX 63u

/* What a run's instances take from their indexes, laid out once per layout (run_tabulate()): instance t's place and turn
 * are its record's plus t x step, or kept in `per`, after a RUN_HEADER header (run_part()) if any part past the places
 * is kept: places (int16 x, y), sizes less the record's, turns (floats), a hidden bit each, a paint index each, the paints,
 * then (RV_TEXT) a text's start for each instance (uint16) and the texts, each NUL-terminated, equal neighbours shared. */
typedef struct {
    uint8_t varies;   /* RV_* */
    uint8_t kind;     /* how its instances differ, run_kind(): decided by the document, once */
    int16_t step_x, step_y;
    uint8_t parts;    /* a template's first part: its parts, the next records in ord drawn instance-major; else 0 or 1 */
    uint8_t period;   /* RV_PAINT: its paint indexes repeat every `period` instances and are kept once (0: one an instance). In padding */
    uint16_t picks;   /* the branches instance 0's classes took (class_picks()), its record's paint resolved with them: 0 unknown */
    float turn_step;
    void *per;
} shapes_run_t;
enum { RV_PLACE = 1, RV_TURN = 2, RV_HIDE = 4, RV_LOOSE = 8, RV_SIZE = 16, RV_PAINT = 32, RV_TEXT = 64, RV_PIXELS = 128 };   /* RV_LOOSE: read per frame, as built */
/* RV_PIXELS: a line whose points read (its template evaluates its node's point runs): each instance's pixels, int16 x and
 * y a point in its box, where a text run keeps its texts; a hidden instance past the first keeps none it reads. Such a
 * template has at most RUN_PIXEL_POINTS points: an instance's floats and pixels fit a stack line (shape_ld_t). */
#define RUN_PIXEL_POINTS 8u
#define RUN_TEXTS_MAX 240u   /* a text run's instances: their texts stay within the table's 16-bit starts */
#define RUN_LOOKS 8u   /* more paints than this read per frame */
#define RUN_PARTS_MAX 8u   /* a template's parts: a repeat's children, each its own run, drawn instance-major */
#define SHAPES_REPS_MAX 255

/* g->ord[k]: the k-th shape is g->st[ord] or, with ORD_DYN, g->dyn[ord & ~ORD_DYN]. */
#define ORD_DYN 0x8000u
#define RECORD_POINTS_MAX 16u   /* a line record's points (line_record_fits()); a longer line keeps its shape_t */
_Static_assert(RECORD_POINTS_MAX <= 0x3Fu, "a record keeps its point count in 6 bits (st_points())");
typedef union { line_draw_t ld; char room[sizeof(line_draw_t) + RECORD_POINTS_MAX * sizeof(lv_point_precise_t)]; } shape_ld_t;   // namecheck: ok ld and shape_ld_t as before; the room is sized by RECORD_POINTS_MAX
_Static_assert(RUN_PIXEL_POINTS * (sizeof(lv_point_precise_t) + 2u * sizeof(float)) <= RECORD_POINTS_MAX * sizeof(lv_point_precise_t),
               "a run instance's floats fit its stack line after its pixels (run_instance_points())");

/* A paint resolved once per template and the branches its class conditions took: every instance taking them paints
 * alike, since a class's paint keys are literals. Up to SHAPES_LOOKS, the oldest replaced; held for one build or update
 * of the group, so a group at rest holds none (a record keeps its branches, so a later patch resolves only what flips). */
LUMILANG_UNPADDED_BEGIN
typedef struct { shape_paint_t paint; lv_color_t color, fill; uint8_t spare[2]; int32_t width; uint16_t node, picks; bool stroke; uint8_t unused[3]; } shapes_look_t;
LUMILANG_UNPADDED_END
#define SHAPES_LOOKS 8
#define SHAPES_SHADOWS 6   /* distinct shadows one group's shapes state */

/* A state key a shape of the group read, as the key reader reads it, and a hash of the value the group last saw. @req UI-59 */
typedef struct { const char *name; uint32_t sig; uint16_t s; uint8_t len; bool local; } shapes_key_t;
#define SHAPES_KEY_EXACT 6          /* keys 0..5 a bit each in a shape's mask; the rest share bit 6 */
#define SHAPES_KEY_REST  (1u << SHAPES_KEY_EXACT)   /* bit 7, SHAPES_KEY_BIND, is in lumilang_internal.h */
#define SHAPES_KEYS_MAX  UINT8_MAX
/* A later key sets SHAPES_KEY_REST, all a shape's byte keeps, and one of 24 bits above, all a scene matches it by. */
LUMIV_INLINE unsigned shapes_key_bits(unsigned key) { return key < SHAPES_KEY_EXACT ? 1u << key : SHAPES_KEY_REST | 0x100u << (key % 24u); }

/* The point expressions a repeat's line evaluates, held once for every instance kept as a record whose points read
 * (shape_records_points()): a patch hands them to the record's stack line (#3678). */
typedef struct point_runs {
    struct point_runs *next;
    uint16_t node;          /* the line's document node */
    uint8_t count;
    bool usable;            /* false: its instances stay shape_t */
    line_pt_expr_t run[];   /* the line's runs, their compiles the document's */
} point_runs_t;

/* A group's turn cache, one block: the point runs its records evaluate, then record_slot()'s words. */
typedef struct { point_runs_t *runs; uint16_t word[]; } turn_cache_t;
static point_runs_t *s_point_runs;   /* the runs of the group being built, until shapes_turn_init() hands them over */

struct shapes_s {
    const luminode_doc_t *doc;
    uint16_t node, end;               /* the group and the handle just past its subtree */
    uint16_t n;
    uint8_t n_bind, cap_bind, n_rep;
    uint8_t tick;                     /* it reads the clock: 1 named, over 1 through a component's parameter (subtree_reads_tick()) */
    bool pending, child_eased;
    when_set_t active;
    uint16_t scope;                   /* the component scope it was built in, UI-58: in padding */
    struct shapes_s *next;            /* the groups an ease frame moved, updated once at refresh start */
    int16_t layout_width, layout_height;   /* the box it was laid out in (shapes_box()); 0 while it builds, then -1 until laid out */
    int16_t inset_x, inset_y;         /* that box's top left from the object's, as the last layout found it */
    lv_color_t outline;
    uint16_t reach;                   /* `overflow`: how far past its box it paints, px (a scale's numbers) */
    uint8_t cap_runs;                 /* runs' tables, after bind[] in this block (group_runs()): in padding */
    uint8_t repeat_from;              /* shapes_rep_of() reads rep[] from here: an `as` repeat's instance has none before it. In padding */
    uint16_t *ord;                    /* cap_order, in this block until it grows; a run of a repeat's instances one shape */
    shape_st_t *st;                   /* the static shapes, then the ones that read something */
    shapes_rep_t *rep;                /* n_rep repeats the records were built in */
    shape_t *dyn;
    shapes_key_t *key;                /* what its shapes read, once a shape reads state */
    uint8_t *km;                      /* per shape (ord order) the keys it read: SHAPES_KEY_*; none while one key is read */
    uint8_t *name_mask;               /* after km in its block, per shape the `binding` names it read, a bit each; NULL
                                       * unless the group names two or more */
#if LUMILANG_CACHE_PART
    cache_px_t *cache;                /* `cache`: shapes [0, pre) over the one colour under the group, in PSRAM (#1660) */
#endif
    uint16_t n_st, n_dyn, cap_st, cap_dyn, pre;
    uint8_t n_key;
    bool fickle;                      /* a shape reads `tick` or a name a frame moves: what it reads moves between patches */
    bool pre_moved;                   /* this update moved one of [0, pre): drawn directly till they rest */
    bool order_own;                   /* ord grew out of this block into its own (order_room()): in padding */
    uint32_t *snap;                   /* per shape, the edges a later shape shares: this refresh's, NULL between refreshes */
    uint32_t *mov;                    /* in motion: [0] the last move's tick, then a bit per shape drawn coarse; NULL at rest */
    shapes_look_t *look;              /* during a build or update: look_count paints its templates resolved */
    turn_cache_t *turn;               /* records' points as last projected (record_project()), and their point runs; NULL: none */
    char *text;                       /* the text records' texts, each NUL-terminated in its record's room */
    uint16_t text_used;
    uint8_t look_count, next_look;
    uint8_t kinds;                    /* ST_KIND_*: the record kinds the draw and update loops look out for */
    uint8_t run_count;
    uint16_t cap_order;               /* where main's ord[] began: shapes_t keeps its size */
};
typedef struct shapes_s shapes_t;

/* A group is drawn from a record of the tree (lumilang_tree_kinds.inc), which answers what a group asks: its boxes, its
 * inherited text style, an area to repaint. */
/* What a hosted group asks of the tree parts above this one; lumilang.c fills the table. @req CI-31 */
typedef struct {
    void (*coords)(const shapes_t *group, lv_area_t *outer, lv_area_t *content);   /* tree_group_coords() */
    void (*invalidate)(const shapes_t *group, const lv_area_t *area);              /* tree_group_invalidate() */
    const lv_font_t *(*font)(const shapes_t *group);                               /* tree_group_font() */
    lv_color_t (*color)(const shapes_t *group);                                    /* tree_group_color() */
#if LUMILANG_CACHE_PART   /* lumilang_tree_compose.inc: what a kept prefix asks its object */
    bool (*base)(const shapes_t *group, const lv_layer_t *layer, const lv_area_t *box, lv_color_t *base);   /* tree_group_base() */
    const char *(*name)(const shapes_t *group, char *out, size_t capacity);        /* tree_group_name() */
#endif
} group_hooks_t;
static const group_hooks_t s_group_hooks;

/* The group's box on the screen and the box inside its padding; either may be NULL. */
/* @cost O(hosts) per call; hosts = the groups a record tree hosts, <= TREE_MAX, as s_group_hooks.coords; bounded: the trees alive are a screen's and the one replacing it */
/* @lv-obj-del FH1 group_coords.arm: lv_obj_get_content_coords lv_obj_get_coords -> none */
static void group_coords(const shapes_t *group, lv_area_t *outer, lv_area_t *content)
{
    s_group_hooks.coords(group, outer, content);
}

/* @cost O(hosts + depth + areas x areas) per call; as s_group_hooks.invalidate */
/* @lv-obj-del FH1 group_invalidate.arm: lv_obj_invalidate_area -> none */
static void group_invalidate(const shapes_t *group, const lv_area_t *area)
{
    s_group_hooks.invalidate(group, area);
}

/* The text style a group's texts inherit, where a text object in the group would. */
/* @cost O(hosts + depth) per call; as s_group_hooks.font; bounded: the trees alive are a screen's and the one replacing it */
/* @lv-obj-del FH1 group_text_font.arm: lv_obj_get_style_text_font -> none */
static const lv_font_t *group_text_font(const shapes_t *group)
{
    return s_group_hooks.font(group);
}

/* @cost O(hosts) per call; as s_group_hooks.color; bounded: the trees alive are a screen's and the one replacing it */
/* @lv-obj-del FH1 group_text_color.arm: lv_obj_get_style_text_color -> none */
static lv_color_t group_text_color(const shapes_t *group)
{
    return s_group_hooks.color(group);
}

/* A run's instance as this refresh placed it: what it paints in the group's content box (x2 < x1: nothing), its box,
 * and its pixels at px[at]. `cut`: the screen area outside which instances were noted empty, not placed (x2 < x1: none
 * was), so the frame serves a draw clipped inside it. */
typedef struct { area16_t drawn, box; uint16_t at; } frame_place_t;
struct shapes_frame { frame_place_t *place; uint16_t *slot; area16_t cut; int16_t px[]; };   /* slot[run]: its first place, then each run's span */

/* The group's cap_bind `binding` slots, right after it in its block; a group with runs keeps after them its frame's
 * slot (shapes_frame(), NULL between refreshes) and cap_runs runs' tables. */
#define SHAPES_BIND_AT ((sizeof(shapes_t) + _Alignof(shapes_bind_t) - 1u) / _Alignof(shapes_bind_t) * _Alignof(shapes_bind_t))
static inline shapes_bind_t *group_bind(const shapes_t *group) { return (shapes_bind_t *) ((char *) group + SHAPES_BIND_AT); }

static inline char *group_runs_base(const shapes_t *group)
{
    uintptr_t at = (uintptr_t) (group_bind(group) + group->cap_bind), align = _Alignof(shapes_run_t);
    return (char *) ((at + align - 1u) / align * align);
}
static inline struct shapes_frame **group_frame_slot(const shapes_t *group) { return (struct shapes_frame **) group_runs_base(group); }
static inline struct shapes_frame *group_frame(const shapes_t *group) { return group->cap_runs ? *group_frame_slot(group) : NULL; }
static inline shapes_run_t *group_runs(const shapes_t *group) { return (shapes_run_t *) group_runs_base(group) + 1; }
/* The kept pairs, after the group's n_st records in their block (shapes_records_fit()). */
static inline const uint16_t *group_kept(const shapes_t *group) { return (const uint16_t *) (group->st + group->n_st); }

static lumiv_t s_tr_state;

/* `context` reads for `group` (NULL: none) from here on, with the names a lower part looks up in it; the one place either is set. A host with no names has no slots to point at. */
static void context_group_set(ctx_t *context, const shapes_t *group)
{
    context->shapes = group;
    context->group_names = group ? (shapes_names_t) { .bind = group->n_bind ? group_bind(group) : NULL, .scope = LUMIS_INDEX(group->scope), .count = group->n_bind } : (shapes_names_t) { 0 };
}

/* An eased value a group re-reads: its slot, seeded by a recording build. */
/* @cost O(1) per call; bounded: ease slots <= 16 */
static void shapes_track(const ctx_t *c, lumiv_t v, double now)
{
    if (lumiv_eased(v) && s_ease_mode == EASE_TRACK) ease_track(v.h, ease_of(v, repeat_i_of(c)), now, false);
}

/* ---------------------------------------------------------- the walk --- */

static bool is_repeat(lumiv_t v) { return lumiv_vocab(lumiv_get(v, LUMIK_TYPE)) == LUMIVV_REPEAT; }

/* Every `expr` under `v`, compiled once for the group's updates; `points` stay the line's. */
/* @cost O(texts + len) per expression; texts as expr_compiled, len <= 200 */
static void shapes_compile(shapes_t *g, lumiv_t v, bool *reads)
{
    if (lumiv_is_arr(v)) {
        LUMIV_FOREACH(k, v) shapes_compile(g, k, reads);
        return;
    }
    if (!lumiv_is_bound(v)) return;
    lumiv_t src = lumis_expr_src(v);
    const value_code_t *shared = lumis_expr_source_is_text(src) ? lumis_expr_compile(lumis_table_of(g->doc), v) : NULL;
    if (shared) g->tick |= shared->uses_tick;
    *reads |= lumiv_ok(src) || lumiv_ok(lumiv_get(v, LUMIK__));
    LUMIV_FOREACH(k, v) if (lumiv_key(k) != LUMIK_POINTS) shapes_compile(g, k, reads);
}

static uint8_t s_build_run;   /* RUN_*: instance 0 of a run is being built (shapes_run()) */
#ifndef LUMILANG_TEMPLATES
#define LUMILANG_TEMPLATES 1   /* host proofs only, never a release image: 0 expands every repeat, the oracle a template is held to */
#endif
static uint16_t s_build_as;   /* the outer repeat's `as` node while a group builds: its names are no state */

/* Whether `e` names anything but the outer repeat's index and count. */
/* @cost O(xnames x names) per call; xnames <= 8, names = state names (turntable 22); bounded: xnames <= 8 */
static bool names_state(const luminode_doc_t *d, const value_code_t *e)
{
    for (unsigned k = 0; k < e->n_names; k++) {
        unsigned len = 0;
        bool tot;
        const char *n = value_key(e, k, &len);
        if (!outer_name(d, s_build_as, n, len, &tot)) return true;
    }
    return false;
}

/* What a value's bindings read: a `$` or an expression naming anything is state; `tick` is the clock. */
/* @cost O(xnames x names) per call; xnames <= 8, names = state names */
static uint8_t value_reads(const luminode_doc_t *doc, lumiv_t v)
{
    uint8_t r = 0;
    if (lumiv_is_obj(v) && lumiv_ok(lumiv_get(v, LUMIK__))) r |= READ_STATE;
    const value_code_t *code = lumiv_is_bound(v) && lumis_expr_has(v) ? lumis_expr_compile(lumis_table_of(doc), v) : NULL;
    if (code && names_state(doc, code)) r |= READ_STATE;
    if (code && code->uses_tick) r |= READ_TICK;
    LUMIV_FOREACH(k, v) if (lumiv_key(k) != LUMIK_POINTS) r |= value_reads(doc, k);
    return r;
}

/* ---------------------------------------------------------- the paint --- */

/* hairline_if_no_ladder()'s substitute for depth, on a panel with no `surface-2`. @req UI-11 */
static void shape_hairline(ctx_t *c, lumiv_t st, lumiv_t when, lumiv_t bg, shape_paint_t *p)
{
    int voc = lumiv_vocab(bg);
    if (voc == LUMIVV_FREE || voc == LUMIVV_HEX || voc == LUMIVV_BG || lumilang_theme_has_ladder()) return;
    if (lumiv_ok(patched_in(c, st, when, LUMIK_BORDER_WIDTH))) return;
    p->border_w = 1;
    p->border = c->shapes->outline;
}

/* @cost O(keys) per shape; keys <= 48 (a style's) */
static void shape_paint_class(ctx_t *c, lumiv_t st, lumiv_t when, shape_paint_t *p)
{
    lumiv_t v;
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_BACKGROUND_COLOR))) {
        p->bg = token_of(v);
        p->bg_opa = LV_OPA_COVER;
        shape_hairline(c, st, when, v, p);
    }
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_BORDER_COLOR))) p->border = token_of(v);
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_OPACITY))) p->opa = lumim_percent_opa(lumiv_int(v, 100));
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_BORDER_WIDTH))) p->border_w = to_i16(length_of(c, v, LUMIK_BORDER_WIDTH, "style", 0));
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_BORDER_RADIUS))) p->radius = to_i16(length_of(c, v, LUMIK_BORDER_RADIUS, "style", 0));
    apply_gradient_read(c, st, when, &p->ramp);
#if LUMILANG_LIGHTS
    apply_fill_glow(c, st, when, &p->light);
#elif LUMILANG_FILL   /* a light needs fill-glow's part: refused as part:fill-glow, as a node's glow is */
    FILL_PART_LEFT_OUT(fill_number(patched_in(c, st, when, LUMIK_FILL_GLOW), 0, 0, 100) > 0, "fill-glow");
#endif
}

#if LUMILANG_SHADOW
/* The groups whose shapes cast a shadow, each with its SHAPES_SHADOWS shadows (an entry of opacity 0 is free): kept
 * beside the groups, so a group that casts none carries no field for it. */
typedef struct group_shadow_list { const shapes_t *group; struct group_shadow_list *next; shadow_t table[SHAPES_SHADOWS]; } group_shadows_t;
static group_shadows_t *s_group_shadows;

/* `group`'s shadows; NULL: it casts none. */
/* @cost O(groups) per call; bounded: the groups of the screen that cast a shadow */
static shadow_t *group_shadows(const shapes_t *group)
{
    for (group_shadows_t *entry = s_group_shadows; entry; entry = entry->next)
        if (entry->group == group) return entry->table;
    return NULL;
}

/* `group`'s shadows gone with it. */
/* @cost O(groups) per call; as group_shadows */
static void group_shadows_free(const shapes_t *group)
{
    for (group_shadows_t **link = &s_group_shadows; *link; link = &(*link)->next) {
        if ((*link)->group != group) continue;
        group_shadows_t *gone = *link;
        *link = gone->next;
        free(gone);
        return;
    }
}
#endif

/* The group's one copy of a shadow, shared by every shape that states it: its 1-based place in the table; 0, named, past
 * SHAPES_SHADOWS of them or with a shadow of opacity 0 (stated off). */
/* @cost O(SHAPES_SHADOWS + groups) per call; bounded: six entries, as group_shadows */
static uint8_t shapes_shadow(ctx_t *context, shapes_t *group, const shadow_t *want)
{
#if LUMILANG_SHADOW
    if (!want->opacity) return 0;
    shadow_t *table = group_shadows(group);
    if (!table) {
        group_shadows_t *entry = lumilang_calloc(1, sizeof *entry);
        if (!entry) return 0;   /* lumilang_calloc counted it: the build is refused for memory */
        *entry = (group_shadows_t) { .group = group, .next = s_group_shadows };
        s_group_shadows = entry;
        table = entry->table;
    }
    for (uint8_t at = 0; at < SHAPES_SHADOWS; at++) {
        if (!table[at].opacity) table[at] = *want;
        if (!memcmp(&table[at], want, sizeof *want)) return (uint8_t) (at + 1);
    }
    LUMILOG(W, 183, "shadow: a shapes group holds %d different shadows; the rest are not drawn", SHAPES_SHADOWS);
    context->rep->ignored_props++;
#else
    (void) context; (void) group; (void) want;
#endif
    return 0;
}

/* apply_styles()'s answer, as values: the last `background-opacity` any class states holds. */
/* @cost O(cls x keys) per shape; cls <= 8, keys a style's <= 48 */
static void shape_paint(ctx_t *c, lumiv_t node, shape_t *sh)
{
    shape_paint_t *p = &sh->paint;
    memset(p, 0, sizeof *p);
    p->border = c->shapes->outline;
    p->bg_opa = LV_OPA_TRANSP;
    p->opa = LV_OPA_COVER;
    line_draw_t *ld = SHAPE_LINE(sh->ld);
    if (ld) {
        ld->color = ld->fill_color = c->shapes->outline;
        ld->width = LUMILANG_PX(2);
        ld->stroke = !ld->closed;
    }
    bool path = LUMILANG_PATHS && lumiv_vocab(lumiv_get(node, LUMIK_TYPE)) == LUMIVV_PATH;   /* with the part out, shape_init() refuses a path */
    lv_color_t fill = c->shapes->outline;   /* a path is a box record whose background is its fill: its class's fill-color */
    if (path) p->bg_opa = LV_OPA_COVER;
    c->cls_valid = false;
    resolve_node_classes(c, node);
    lumiv_t opa = lumiv_none();
    shadow_t shadow;
    bool shadowed = false;
    shadow_default(&shadow);
    for (int k = 0; k < c->n_cls; k++) {
        lumiv_t st = cls_node(c, k), when = lumiv_get(st, LUMIK_WHEN), v;
        shape_paint_class(c, st, when, p);
        if (ld) apply_line_style_ld(c, ld, st, when);
        if (path && lumiv_ok(v = patched_in(c, st, when, LUMIK_FILL_COLOR))) fill = token_of(v);
        if (!path && lumiv_ok(v = patched_in(c, st, when, LUMIK_BACKGROUND_OPACITY))) opa = v;   /* a path fades by `opacity` alone */
        if (shadow_states(st)) {
            apply_shadow_keys(c, st, when, &shadow);
            shadowed = true;
        }
    }
    if (lumiv_ok(opa)) p->bg_opa = lumim_percent_opa(lumiv_int(opa, 100));
    if (path) {   /* its fill alone (no background-color): no border, no shadow, and the radius that marks it */
        p->bg = fill;
        p->border_w = 0;
        p->radius = SHAPE_PATH_RADIUS;
        return;
    }
#if LUMILANG_LIGHTS
    shadowed = shadowed && !p->light.glow;   /* a light is soft by itself: a box's shadow would frame it */
#endif
    if (shadowed) {   /* the group's own table, filled as a class states a shadow */
        p->shadow = shapes_shadow(c, (shapes_t *) c->shapes, &shadow);
        shadow_reach_of(&shadow, p->shadow != 0, &p->shadow_x, &p->shadow_y, &p->shadow_grow);
    }
}

/* `placed`'s paint as a look, what two instances compare and a table keeps with the branches it was resolved with. */
static void run_look_make(shapes_look_t *look, const shape_t *placed)
{
    memset(look, 0, sizeof *look);
    look->paint = placed->paint;
    look->paint.reads = 0;
    if (!SHAPE_LINE(placed->ld)) return;
    look->color = SHAPE_LINE(placed->ld)->color;
    look->fill = SHAPE_LINE(placed->ld)->fill_color;
    look->width = SHAPE_LINE(placed->ld)->width;
    look->stroke = SHAPE_LINE(placed->ld)->stroke;
}

/* `look` painted onto `placed`. */
static void run_look_apply(shape_t *placed, const shapes_look_t *look)
{
    placed->paint = look->paint;
    if (!SHAPE_LINE(placed->ld)) return;
    SHAPE_LINE(placed->ld)->color = look->color;
    SHAPE_LINE(placed->ld)->fill_color = look->fill;
    SHAPE_LINE(placed->ld)->width = look->width;
    SHAPE_LINE(placed->ld)->stroke = look->stroke;
}

/* `node`'s paint taken as resolved with `picks`, not resolved: `context` holds no class list for other branches. */
static inline void classes_took(ctx_t *context, lumiv_t node, uint16_t picks)
{
    if (context->cls_node != node.h || context->cls_picks != picks) context->cls_valid = false;
    context->cls_picks = picks;
}

/* shape_paint() of a repeat's instance through the group's looks, `picks` being class_picks() of `node` (0 unknown):
 * a class is resolved once per template and branches, not once per instance. */
/* @cost O(looks) per hit, looks <= SHAPES_LOOKS; a miss as shape_paint; bounded: looks <= 8 */
static void shape_paint_looked(ctx_t *context, shapes_t *group, lumiv_t node, shape_t *shape, uint16_t picks)
{
    if (!LUMILANG_SHAPES) return;   /* the part is left out */
    for (uint8_t look_index = 0; shape->total && picks && look_index < group->look_count; look_index++) {
        const shapes_look_t *look = &group->look[look_index];
        if (look->node != node.h || look->picks != picks) continue;
        run_look_apply(shape, look);
        classes_took(context, node, picks);
        return;
    }
    shape_paint(context, node, shape);
    if (!shape->total || !picks || context->cls_picks != picks) return;
    if (group->look_count < SHAPES_LOOKS) {   /* grown as used: a pass resolving one look holds one */
        shapes_look_t *grown = lumilang_realloc(group->look, (group->look_count + 1u) * sizeof *group->look);
        if (!grown) return;
        group->look = grown;
        group->next_look = group->look_count++;
    }
    shapes_look_t *look = &group->look[group->next_look];
    group->next_look = (uint8_t) ((group->next_look + 1u) % SHAPES_LOOKS);
    run_look_make(look, shape);
    look->node = node.h;
    look->picks = picks;
}

/* The looks one build or update of `group` resolved, dropped at its end. */
static void shapes_looks_drop(shapes_t *group)
{
    free(group->look);
    group->look = NULL;
    group->look_count = group->next_look = 0;
}

/* ------------------------------------------------------------ the box --- */

/* Whether any key in `h`'s subtree is `width` or `height`. */
/* @cost O(keys) per call; keys of one state object */
static bool states_size(const luminode_doc_t *d, uint16_t h)
{
    for (uint16_t k = h, end = (uint16_t) (h + (luminode_container(luminode_meta(d, h)) ? luminode_at(d, h)->pl : 1u)); k < end; k = luminode_step(d, k))
        if (luminode_key(d, k) == LUMIK_WIDTH || luminode_key(d, k) == LUMIK_HEIGHT) return true;
    return false;
}

/* A shape's `width`/`height` as P() reads it, past the class walk when no class of the document states a size: a
 * size the defaults pass dropped (shapes_drop_defaults()) then costs no walk to find absent. */
/* @cost O(1) per call; bounded: a node's keys */
LUMILANG_HOT static lumiv_t shape_size(ctx_t *c, lumiv_t node, int key)
{
    lumiv_t own = lumiv_get(node, LUMIK_STYLE);   /* the nameless class P() reads last, `when` and all */
    if (!c->scopes->sizes_own || (lumiv_ok(own) && states_size(own.d, own.h))) return P(c, node, key);
    return patched_node(c, node, key);
}

/* A side of a shape's box in px: its `width`/`height` against the group's content side `full`. `hug` is held at `full`:
 * size_of() would hand back LVGL's content code, 2^30 - 1 read as pixels (fuzz #2095). @req SEC-22 */
/* @cost O(texts + instr) per side; as size_value */
static int32_t shape_side(ctx_t *c, lumiv_t v, int32_t full, int32_t i, int32_t total)
{
    if (!lumiv_ok(v)) return full;
    if (lumiv_is_str(v) && lumiv_vocab(v) == LUMIVV_FILL) return full;
    if (lumiv_is_str(v) && lumiv_vocab(v) == LUMIVV_HUG) {
        s_guard.sizes_clamped++;
        LUMILOG(W, 132, "a shape's size is 'hug', which a shape cannot take: %d px used", (int) full);
        return full;
    }
    if (lumiv_vocab(v) == LUMIVV_PCT) return full * luminode_int(v.d, v.h) / 10000;   /* hundredths of a percent */
    if (!lumiv_is_bound(v)) return size_of(v, full);
    return size_px(size_value(c, v, i, total), full);
}

/* Whether an `expr` in `v` reads `tick`, as value_reads()'s READ_TICK, without its walk of the names. */
/* @cost O(1) per call; bounded: a value's keys */
static bool value_ticks(const shapes_t *g, lumiv_t v)
{
    const value_code_t *code = lumiv_is_bound(v) ? lumis_expr_find(lumis_table_of(g->doc), v) : NULL;   /* compiled once for every instance, UI-58 */
    if (code && code->uses_tick) return true;
    LUMIV_FOREACH(k, v) if (lumiv_key(k) != LUMIK_POINTS && value_ticks(g, k)) return true;
    return false;
}

/* A box area16() clamped: its size cannot be read back from it. */
static bool box_clamped(const area16_t *a)
{
    return a->x1 == INT16_MIN || a->y1 == INT16_MIN || a->x2 == INT16_MAX || a->y2 == INT16_MAX;
}

/* A side of `sh`'s box on a frame, where only `tick` moved: one reading no `tick` and easing nothing is the box's own.
 * @req UI-59 */
/* @cost O(1) per call; bounded: as shape_side */
static int32_t shape_frame_side(ctx_t *c, const shapes_t *g, lumiv_t node, const shape_t *sh, int key)
{
    lumiv_t v = shape_size(c, node, key);
    bool wide = key == LUMIK_WIDTH;
    if (!value_ticks(g, v) && !lumiv_eased(v)) return wide ? sh->box.x2 - sh->box.x1 + 1 : sh->box.y2 - sh->box.y1 + 1;
    return shape_side(c, v, wide ? g->layout_width : g->layout_height, sh->i, sh->total);
}

/* One coordinate of a shape's `anchor`, in px of its `side`: a number or a value string (which reads the group's `w`
 * and `h`), percent of the side to the hundredth and within +-ANCHOR_MAX, so an anchor past 0..100 puts the shape
 * anywhere about its `at`. */
#define ANCHOR_MAX 100000   /* hundredths of a percent: +-1000 %, whose product with a side stays in int32 */
/* @cost O(program) per shape; a value string's program <= 64 instructions */
static int32_t anchor_part(const ctx_t *context, lumiv_t value, int32_t side, int32_t index, int32_t total)
{
    float percent = 0.0f;
    if (lumiv_is_num(value)) percent = lumiv_number(value);
    else if (lumiv_is_expr_binding(value)) value_number(context, value, index, total, &percent, NULL);
    else return side / 2;
    int32_t part = side * clampi(number_scaled(percent, 100, 0), -ANCHOR_MAX, ANCHOR_MAX);
    return part >= 0 ? part / 10000 : -((9999 - part) / 10000);   /* floor */
}

/* An anchored shape's `at` coordinate held at its edge (0 or 100, `position` as at_pos() packed it) may lie past it: the
 * shape stands outside its group, its offset read again into `*dx`, `*dy`, held only at +-AT_PAST and placed by
 * at_offset()'s own arithmetic. */
#define AT_PAST (500 * AT_UNIT)   /* +-500 %: as far as int32 carries a LUMILANG_SIZE_MAX side */
/* @cost O(at) per shape; as at_coord */
static void at_past_edge(const ctx_t *context, const shapes_t *group, lumiv_t at, uintptr_t position, int32_t index, int32_t total, int32_t *dx, int32_t *dy)
{
    lumiv_t components[2];
    if (line_pt_comps(at, components)) return;   /* polar: never held */
    for (int axis = 0; axis < 2; axis++) {
        uint32_t units = axis ? (uint32_t) (position & 0xFFFFu) : (uint32_t) (position >> 16);
        if (units != 0 && units != 100u * AT_UNIT) continue;
        int32_t unheld = clampi(number_scaled(number_of_double(at_coord(context, components[axis], index, total, NULL)), 5, 7), -AT_PAST, AT_PAST);   /* x AT_UNIT */
        if (unheld < 0 || unheld > 100 * AT_UNIT)
            *(axis ? dy : dx) = lumim_scale_rounded(unheld - 50 * AT_UNIT, axis ? group->layout_height : group->layout_width, 100 * AT_UNIT);
    }
}

/* Where a shape of `width` x `height` px sits in its group: its `anchor` (the point of its own box, in percent, default its
 * centre) on its `at`; an `at` expression reads the group's laid-out size as `w` and `h` (px). @req UI-31 */
/* @cost O(at) per shape; as at_pos */
static void shape_at_box(const ctx_t *context, const shapes_t *group, lumiv_t node, int32_t width, int32_t height, int32_t index, int32_t total,
                         area16_t *box)
{
    int32_t dx = 0, dy = 0, ax = width / 2, ay = height / 2;
    lumiv_t at = lumiv_get(node, LUMIK_AT), anchor = lumiv_get(node, LUMIK_ANCHOR);
    s_group_width = group->layout_width, s_group_height = group->layout_height;
    uintptr_t position = lumiv_ok(at) ? at_pos(context, at, index, total, NULL) : 0;
    if (lumiv_ok(at)) at_offset(position, group->layout_width, group->layout_height, &dx, &dy);
    if (lumiv_ok(at) && lumiv_is_arr(anchor)) at_past_edge(context, group, at, position, index, total, &dx, &dy);
    if (lumiv_is_arr(anchor)) {
        ax = anchor_part(context, lumiv_first(anchor), width, index, total);
        ay = anchor_part(context, lumiv_next(lumiv_first(anchor)), height, index, total);
    }
    s_group_width = -1;
    int32_t x = group->layout_width / 2 - ax + dx, y = group->layout_height / 2 - ay + dy;
    *box = area16(&(lv_area_t) { x, y, x + width - 1, y + height - 1 });
}

/* at_place()'s arithmetic: LVGL's centre alignment plus the offset `at` asks for. A `frame` re-reads the sides only
 * where `tick` reaches them: no class condition reading it, no clamped box, none a hidden shape_t left stale. */
/* @cost O(1) per call; bounded: a node's keys */
static void shape_box(ctx_t *c, const shapes_t *g, lumiv_t node, shape_t *sh, bool frame, bool was_hidden)
{
    int32_t w, h;
    if (frame && !was_hidden && !(sh->paint_dyn & READ_TICK) && !box_clamped(&sh->box)) {
        w = shape_frame_side(c, g, node, sh, LUMIK_WIDTH);
        h = shape_frame_side(c, g, node, sh, LUMIK_HEIGHT);
    } else {
        w = shape_side(c, shape_size(c, node, LUMIK_WIDTH), g->layout_width, sh->i, sh->total);
        h = shape_side(c, shape_size(c, node, LUMIK_HEIGHT), g->layout_height, sh->i, sh->total);
    }
    shape_at_box(c, g, node, w, h, sh->i, sh->total, &sh->box);
}

/* A line's turn read again, as its points are: inlined into each caller, so the double the value language reads `rotate`
 * as is cut to a float where math-helpers.json stages that (shapes_update, run_instance_table), not in shape_points(). */
/* @cost O(instr) per shape; bounded: one expression */
LUMIV_INLINE void shape_turn_read(ctx_t *c, lumiv_t node, shape_t *sh)
{
    lumiv_t rv = lumiv_get(node, LUMIK_ROTATE);
    if (SHAPE_LINE(sh->ld) && SHAPE_LINE(sh->ld)->n >= 2 && lumiv_ok(rv)) SHAPE_LINE(sh->ld)->rot = (float) rotate_value(c, rv, sh->i, sh->total, NULL);
}

/* A polygon's or line's points in its box, at the turn the caller read (shape_turn_read()); true if a pixel moved. */
/* @cost O(ptx x instr) per shape; as line_pt_expr_apply */
static bool shape_points(ctx_t *c, shape_t *sh)
{
    line_draw_t *ld = SHAPE_LINE(sh->ld);
    if (!ld || ld->n < 2) return false;
    int32_t w = sh->box.x2 - sh->box.x1 + 1, h = sh->box.y2 - sh->box.y1 + 1;
    if (ld->n_pt_expr) return line_pt_expr_apply(ld, w, h, c->tick, c);
    return line_project(ld, w, h);
}

#if LUMILANG_SHADOW
/* `drawn` grown by `sh`'s shadow; out of line, so shape_bounds() keeps no area in memory. */
static __attribute__((noinline)) area16_t shape_shadow_drawn(const shape_t *sh, lv_area_t drawn)
{
    shadow_area(sh->paint.shadow_x, sh->paint.shadow_y, sh->paint.shadow_grow, &drawn, SHAPE_LINE(sh->ld) && !SHAPE_LINE(sh->ld)->closed ? SHAPE_LINE(sh->ld)->width / 2 : 0);
    return area16_clamped(drawn.x1, drawn.y1, drawn.x2, drawn.y2);
}
#endif

/* What a shape paints, in the group's content box, into `drawn`; `vis` false if nothing. */
/* @cost O(pts) per shape; pts <= LUMILANG_POINTS_MAX_EXPANDED */
LUMILANG_HOT static void shape_bounds(shape_t *sh)
{
    sh->vis = !sh->hidden && (SHAPE_LINE(sh->ld) ? SHAPE_LINE(sh->ld)->n >= 2 : sh->box.x2 >= sh->box.x1 && sh->box.y2 >= sh->box.y1);
    if (!sh->vis) return;
    if (!SHAPE_LINE(sh->ld)) {
        sh->drawn = sh->box;
#if LUMILANG_SHADOW
        if (sh->paint.shadow) sh->drawn = shape_shadow_drawn(sh, area_wide(sh->box));
#endif
        return;
    }
    lv_area_t points = line_bounds(SHAPE_LINE(sh->ld));
    int32_t m = line_paint_reach(SHAPE_LINE(sh->ld), false);
    lv_area_t drawn = { points.x1 + sh->box.x1 - m, points.y1 + sh->box.y1 - m, points.x2 + sh->box.x1 + m, points.y2 + sh->box.y1 + m };
#if LUMILANG_SHADOW
    if (sh->paint.shadow) {
        sh->drawn = shape_shadow_drawn(sh, drawn);
        return;
    }
#endif
    sh->drawn = area16(&drawn);
}

/* A record's or a run instance's pixels and bounds, from its packed points: what a draw or an update needs before it
 * reads `vis`/`drawn`. In a group with a turned record, shape_place_kept() instead. */
/* @cost O(pts) per shape; pts <= LUMILANG_POINTS_MAX_EXPANDED */
static void shape_place(shape_t *sh)
{
    if (SHAPE_LINE(sh->ld)) line_project(SHAPE_LINE(sh->ld), sh->box.x2 - sh->box.x1 + 1, sh->box.y2 - sh->box.y1 + 1);
    shape_bounds(sh);
}

/* What box record `record` paints, onto a zeroed `paint`. */
static void record_box_paint(shape_paint_t *paint, const shape_st_t *record)
{
    paint->bg = record->b.bg;
    paint->border = record->b.border;
    paint->bg_opa = record->b.bg_opa;
    paint->opa = record->b.opa;
    paint->border_w = record->b.border_w;
    paint->radius = record->b.radius;
#if LUMILANG_LIGHTS
    paint->light = (paint_light_t) { record->b.glow, (uint8_t) (record->b.bits >> 1) };
#endif
}

/* A static shape as a shape_t over a line_draw_t, for one layout or draw: `one` and `b` are the caller's. */
/* @cost O(paths) per load; paths: the screen's path nodes, walked only for a closed line in a group holding a turned path */
LUMILANG_HOT static shape_t *shape_load(const shapes_t *g, uint16_t k, shape_t *one, shape_ld_t *b)
{
    if (g->ord[k] & ORD_DYN) return &g->dyn[g->ord[k] & ~ORD_DYN];
    const shape_st_t *t = &g->st[g->ord[k]];
    uint8_t rep = t->c.rep;
    *one = (shape_t) { .node = t->node, .hidden = t->flags & ST_HIDDEN, .box = { t->x1, t->y1, t->x2, t->y2 },
                       .box_dyn = (uint8_t) ((t->reads & 3u) | (t->c.bits & ST_STILL ? BOX_STILL : 0u)),
                       .paint_dyn = t->reads >> 2, .i = t->i,
                       .total = rep ? g->rep[rep - 1].total : 0, .rbind = rep ? g->rep[rep - 1].rbind : 0, .rep = rep };
    if (!LUMILANG_LINES || (t->flags & ST_BOX)) {   /* without the part shape_keep() keeps no line */
        if (t->flags & ST_CLOSED) {   /* a text, drawn by shape_text_draw(); as a shape it paints nothing but takes its box */
            one->paint = (shape_paint_t) { .bg_opa = LV_OPA_TRANSP, .opa = t->t.opa };
            return one;
        }
        record_box_paint(&one->paint, t);
        return one;
    }
    one->paint.opa = t->l.opa;
    line_draw_t *ld = &b->ld;
    uint8_t points = st_points(t);
    memset(ld, 0, sizeof *ld + points * sizeof ld->pt[0]);   /* pt[] too: the first projection compares with it, as with a calloc'd line's */
    ld->n = ld->n_alloc = points;
    ld->color = t->l.color;
    ld->fill_color = t->l.fill;
    ld->width = t->l.width;
    ld->closed = t->flags & ST_CLOSED;
    ld->stroke = t->flags & ST_STROKE;
    ld->projects = ld->packed = true;
    if (t->l.bits & ST_KEPT) {
        ld->kept.pairs = group_kept(g) + 2u * (t->l.pts & KEPT_AT_MAX);   /* kept.none stays NULL */
        if (t->l.pts & KEPT_FINE) {   /* floats are read as src[], pairs in place */
            ld->packed = false;
            ld->kept.none = LINE_KEPT_FLOATS;
        }
    } else {
        ld->packed_pts = lumiv_at_scope(g->doc, t->l.pts, g->scope);
    }
    ld->rot = t->l.rot;
    ld->x = (line_ext_t *) &line_ext_none;
    ld->lay_w = ld->lay_h = -1;
    one->ld = ld;
    if (LUMILANG_PATHS && (g->kinds & ST_KIND_PATH) && ld->closed && path_of(g, t->node))   /* its line is its box's corners, drawn from its path */
        one->paint = (shape_paint_t) { .bg = t->l.fill, .bg_opa = LV_OPA_COVER, .opa = t->l.opa, .radius = SHAPE_PATH_RADIUS };
    return one;
}

/* Record `record`'s run entry when it is a run's template; NULL for one instance's record. */
static inline const shapes_rep_t *record_run(const shapes_t *g, const shape_st_t *record)
{
    const shapes_rep_t *entry = record->c.rep ? &g->rep[record->c.rep - 1] : NULL;
    return entry && entry->run ? entry : NULL;
}

/* How many instances a run draws. */
static inline uint32_t run_instances(const shapes_rep_t *run)
{
    return RUN_KIND(run->run) == RUN_NESTED ? (uint32_t) run->ot * run->total : run->total;
}

static inline shapes_run_t *run_table(const shapes_t *group, const shapes_rep_t *run) { return &group_runs(group)[RUN_SLOT(run->run)]; }

/* The shapes of the unit of draw order `shape` starts: a template's parts, whose instances draw each in turn; else 1. */
static inline uint16_t shape_parts(const shapes_t *group, uint16_t shape)
{
    const shapes_rep_t *run = group->run_count && !(group->ord[shape] & ORD_DYN) ? record_run(group, &group->st[group->ord[shape]]) : NULL;
    uint16_t parts = run ? run_table(group, run)->parts : 1u;
    return parts > 1u && shape + parts <= group->n ? parts : 1u;
}

static inline uint32_t run_words(uint32_t count) { return (count + 31u) / 32u; }

/* Where run table `table` keeps its parts: after the header, the places first, then each of these (kept by run_keep(), 0
 * where absent); the header is 5 uint16 starts, a paint count and, for a text run whose hidden instances are never read
 * (run_unplaced()), how many instances its places, sizes and text starts keep: instance 0 and the shown, 0 for all. */
#define RUN_HEADER 12u
#define RUN_HEADER_LOOKS 10u
#define RUN_HEADER_SHOWN 11u
enum { PART_SIZE, PART_TURN, PART_HIDE, PART_PAINT, PART_LOOKS };
static inline const void *run_part(const shapes_run_t *table, unsigned part)
{
    return (const char *) table->per + ((const uint16_t *) table->per)[part];
}

static inline uint8_t run_looks(const shapes_run_t *table) { return ((const uint8_t *) table->per)[RUN_HEADER_LOOKS]; }

static inline bool run_bit(const uint32_t *bits, uint32_t instance) { return bits[instance / 32u] >> (instance % 32u) & 1u; }

/* The instances a text run's places, sizes and text starts keep, out of `count`: instance 0 and the shown (RUN_HEADER_SHOWN),
 * else all. */
static inline uint32_t run_kept(const shapes_run_t *table, uint32_t count)
{
    uint8_t shown = (table->varies & RV_TEXT) ? ((const uint8_t *) table->per)[RUN_HEADER_SHOWN] : 0u;
    return shown ? shown : count;
}

/* run_kept_at() where the table keeps instance 0 and the shown alone: the rank among them. */
/* @cost O(instances / 32) per call; instances <= RUN_TEXTS_MAX */
static __attribute__((noinline)) uint32_t run_kept_rank(const shapes_run_t *table, uint32_t instance)
{
    const uint32_t *hide = (const uint32_t *) ((const char *) table->per + ((const uint16_t *) table->per)[PART_HIDE]);
    if (!instance) return 0;
    if (run_bit(hide, instance)) return UINT32_MAX;
    uint32_t hidden = (uint32_t) __builtin_popcount(hide[instance / 32u] & ((1u << (instance % 32u)) - 1u)) - (hide[0] & 1u);
    for (uint32_t word = 0; word < instance / 32u; word++) hidden += (uint32_t) __builtin_popcount(hide[word]);
    return instance - hidden;   /* less the hidden past the first before it */
}

/* Where instance `instance` sits among those its run's places, sizes and text starts keep; UINT32_MAX where it is hidden
 * past the first and they keep none of it, its values then those it was read with: on the run's step, no size, no text. */
/* @cost O(instances / 32) per call; as run_kept_rank */
LUMIV_INLINE uint32_t run_kept_at(const shapes_run_t *table, uint32_t instance)
{
    if (!(table->varies & RV_TEXT) || !((const uint8_t *) table->per)[RUN_HEADER_SHOWN]) return instance;
    return run_kept_rank(table, instance);
}

static inline bool run_headed(unsigned varies) { return varies & (RV_SIZE | RV_TURN | RV_HIDE | RV_PAINT | RV_TEXT | RV_PIXELS); }

/* Instance `instance`'s paint index in `table` (RV_PAINT): kept once a period where its paints repeat. */
static inline uint8_t run_paint_index(const shapes_run_t *table, uint32_t instance)
{
    return ((const uint8_t *) run_part(table, PART_PAINT))[table->period ? instance % table->period : instance];
}

#define PIXELS_WIDE INT16_MIN   /* a pixel table's origin x where its pixels are kept as read, an int16 each */

/* `table`'s pixels (RV_PIXELS), after the paints as a text run's texts: an origin (x, y), then each instance's: a byte
 * each past the origin where every pixel of the run is within 255 of it, else as read (origin x PIXELS_WIDE). */
static inline const int16_t *run_pixels_head(const shapes_run_t *table)
{
    return (const int16_t *) ((const char *) run_part(table, PART_LOOKS) + run_looks(table) * sizeof(shapes_look_t));
}

/* Instance `instance`'s `points` pixels in `table` into `out`, x then y each. */
/* @cost O(pts) per instance; pts <= RUN_PIXEL_POINTS */
static void run_pixels_read(const shapes_run_t *table, uint8_t points, uint32_t instance, int16_t *out)
{
    const int16_t *head = run_pixels_head(table);
    uint32_t from = 2u * points * instance;
    if (head[0] == PIXELS_WIDE) {
        memcpy(out, head + 2 + from, 2u * points * sizeof(int16_t));
        return;
    }
    const uint8_t *near = (const uint8_t *) (head + 2) + from;
    for (uint32_t at = 0; at < 2u * points; at++) out[at] = (int16_t) (head[at & 1u] + near[at]);
}

/* Instance `instance`'s pixels from `table` (RV_PIXELS) onto `line`. */
/* @cost O(pts) per instance; pts <= RUN_PIXEL_POINTS */
static void run_pixels_load(const shapes_run_t *table, line_draw_t *line, uint32_t instance)
{
    const int16_t *head = run_pixels_head(table);
    uint32_t from = 2u * line->n * instance;
    if (head[0] == PIXELS_WIDE) {
        const int16_t *wide = head + 2 + from;
        for (uint8_t point = 0; point < line->n; point++) line->pt[point] = (lv_point_precise_t) { wide[2u * point], wide[2u * point + 1u] };
        return;
    }
    const uint8_t *near = (const uint8_t *) (head + 2) + from;
    for (uint8_t point = 0; point < line->n; point++)
        line->pt[point] = (lv_point_precise_t) { head[0] + near[2u * point], head[1] + near[2u * point + 1u] };
}

/* The box instance `instance`'s `points` pixels span, into `span`, read where a table keeps them from `head`
 * (run_pixels_head()). */
/* @cost O(pts) per instance; pts <= RUN_PIXEL_POINTS */
static void run_pixels_span(const int16_t *head, uint8_t points, uint32_t instance, lv_area_t *span)
{
    uint32_t from = 2u * points * instance;
    int32_t x1 = INT16_MAX, y1 = INT16_MAX, x2 = INT16_MIN, y2 = INT16_MIN, x = 0, y = 0;
    if (head[0] == PIXELS_WIDE) {
        for (const int16_t *pixel = head + 2 + from, *end = pixel + 2u * points; pixel < end; pixel += 2)
            x1 = LV_MIN(x1, pixel[0]), x2 = LV_MAX(x2, pixel[0]), y1 = LV_MIN(y1, pixel[1]), y2 = LV_MAX(y2, pixel[1]);
    } else {
        for (const uint8_t *near = (const uint8_t *) (head + 2) + from, *end = near + 2u * points; near < end; near += 2)
            x1 = LV_MIN(x1, near[0]), x2 = LV_MAX(x2, near[0]), y1 = LV_MIN(y1, near[1]), y2 = LV_MAX(y2, near[1]);
        x = head[0], y = head[1];
    }
    *span = (lv_area_t) { x1 + x, y1 + y, x2 + x, y2 + y };
}

/* run_pixels_same() where both keep pixels. */
/* @cost O(pts) per instance; as run_pixels_read */
static __attribute__((noinline)) bool run_pixels_equal(const shapes_run_t *before, const shapes_run_t *now, uint8_t points, uint32_t instance)
{
    int16_t was[2u * RUN_PIXEL_POINTS], is[2u * RUN_PIXEL_POINTS];
    run_pixels_read(before, points, instance, was);
    run_pixels_read(now, points, instance, is);
    return !memcmp(was, is, 2u * points * sizeof(int16_t));
}

/* Whether instance `instance` has the same `points` pixels in `before` and `now`; true where neither keeps them. */
/* @cost O(pts) per instance; as run_pixels_equal */
LUMIV_INLINE bool run_pixels_same(const shapes_run_t *before, const shapes_run_t *now, uint8_t points, uint32_t instance)
{
    if (!((before->varies | now->varies) & RV_PIXELS)) return true;
    return (before->varies & now->varies & RV_PIXELS) && run_pixels_equal(before, now, points, instance);
}

/* The text `table` of `count` instances keeps at `at` (run_kept_at(): "" for none): after the paints, their starts then
 * the texts. */
LUMIV_INLINE const char *run_text_kept(const shapes_run_t *table, uint32_t count, uint32_t at)
{
    const char *starts = (const char *) run_part(table, PART_LOOKS) + run_looks(table) * sizeof(shapes_look_t);
    return at == UINT32_MAX ? "" : starts + run_kept(table, count) * sizeof(uint16_t) + ((const uint16_t *) starts)[at];
}

/* Instance `instance`'s text in `table` of `count` instances. */
/* @cost O(instances / 32) per call; as run_kept_at */
static inline const char *run_text_at(const shapes_run_t *table, uint32_t count, uint32_t instance)
{
    return run_text_kept(table, count, run_kept_at(table, instance));
}

static inline const int16_t *run_places(const shapes_run_t *table)
{
    return (const int16_t *) ((const char *) table->per + (run_headed(table->varies) ? RUN_HEADER : 0u));
}

/* Instance `instance`'s box from its run's table, `at` where it keeps its place and size (run_kept_at(), not UINT32_MAX). */
LUMIV_INLINE area16_t run_box_kept(const shapes_run_t *table, const shape_st_t *record, uint32_t instance, uint32_t at)
{
    const int16_t *places = (table->varies & RV_PLACE) ? run_places(table) : NULL;
    const int16_t *sizes = (table->varies & RV_SIZE) ? (const int16_t *) run_part(table, PART_SIZE) : NULL;
    int32_t dx = places ? places[2u * at] : (int32_t) instance * table->step_x;
    int32_t dy = places ? places[2u * at + 1u] : (int32_t) instance * table->step_y;
    int32_t wider = sizes ? sizes[2u * at] : 0, taller = sizes ? sizes[2u * at + 1u] : 0;
    return (area16_t) { (int16_t) (record->x1 + dx), (int16_t) (record->y1 + dy), (int16_t) (record->x2 + dx + wider),   /* fits: run_read() */
                        (int16_t) (record->y2 + dy + taller) };
}

/* Instance `instance`'s box from its run's table; one a text run's table keeps no place of (hidden past the first) on the
 * run's step at the record's size. */
/* @cost O(instances / 32) per call; as run_kept_at */
static void run_box(const shapes_run_t *table, const shape_st_t *record, uint32_t instance, area16_t *box)
{
    uint32_t at = run_kept_at(table, instance);
    if (at != UINT32_MAX) {
        *box = run_box_kept(table, record, instance, at);
        return;
    }
    int32_t dx = (int32_t) instance * table->step_x, dy = (int32_t) instance * table->step_y;
    *box = (area16_t) { (int16_t) (record->x1 + dx), (int16_t) (record->y1 + dy), (int16_t) (record->x2 + dx),   /* fits: run_read() */
                        (int16_t) (record->y2 + dy) };
}

/* What a run's table holds for instance `instance` of `count`: whether it is hidden, and its turn (a line's). */
static inline bool run_hidden(const shapes_run_t *table, uint32_t instance)
{
    return (table->varies & RV_HIDE) && run_bit((const uint32_t *) run_part(table, PART_HIDE), instance);
}

static inline float run_turn(const shapes_run_t *table, const shape_st_t *record, uint32_t instance)
{
    return (table->varies & RV_TURN) ? ((const float *) run_part(table, PART_TURN))[instance]
                                     : record->l.rot + (float) instance * table->turn_step;
}

/* Whether two paints paint differently: what a paint remembers about its classes is not paint. */
static bool paint_differs(shape_paint_t a, const shape_paint_t *b)
{
    a.reads = b->reads;
    a.picks = b->picks;
    return memcmp(&a, b, sizeof a);
}

/* Whether two looks paint alike: a line by its ink and opacity, a box by its paint. */
static bool run_look_same(const shapes_look_t *first, const shapes_look_t *second, bool line)
{
    if (!line) return !paint_differs(first->paint, &second->paint);
    return first->paint.opa == second->paint.opa && first->paint.shadow == second->paint.shadow && lv_color_eq(first->color, second->color) && lv_color_eq(first->fill, second->fill)
        && first->width == second->width && first->stroke == second->stroke;
}

/* Instance `instance`'s look in `table` of `count`, NULL where it takes its record's. */
static inline const shapes_look_t *run_look_at(const shapes_run_t *table, uint32_t instance)
{
    if (!(table->varies & RV_PAINT)) return NULL;
    return (const shapes_look_t *) run_part(table, PART_LOOKS) + run_paint_index(table, instance);
}

/* What a band reads of run `run`'s table once for all its instances: the table and its paints (RV_PAINT) as
 * run_look_at() reads them. */
typedef struct { const shapes_run_t *table; const shapes_look_t *looks; const uint8_t *paint; uint8_t period; } run_paints_t;

LUMIV_INLINE run_paints_t run_paints_of(const shapes_t *group, const shapes_rep_t *run)
{
    const shapes_run_t *table = run_table(group, run);
    bool painted = table->varies & RV_PAINT;
    return (run_paints_t) { table, painted ? (const shapes_look_t *) run_part(table, PART_LOOKS) : NULL,
                            painted ? (const uint8_t *) run_part(table, PART_PAINT) : NULL, table->period };
}

/* Instance `instance` of a run of `count` placed from `table` against `record` over `placed`, the template
 * shape_load()ed, at `box` where the caller read its run_box() (else NULL); false where the table is read per frame
 * (RV_LOOSE), for run_instance(). */
/* @cost O(pts) per instance; pts <= 16 */
static bool run_place_at(const shapes_run_t *table, const shape_st_t *record, shape_t *placed, uint32_t instance, const area16_t *box)
{
    if (table->varies & RV_LOOSE) return false;
    placed->hidden = run_hidden(table, instance);
    if (box) placed->box = *box;
    else run_box(table, record, instance, &placed->box);
    if (table->varies & RV_PAINT) run_look_apply(placed, run_look_at(table, instance));
    if (SHAPE_LINE(placed->ld)) SHAPE_LINE(placed->ld)->rot = run_turn(table, record, instance);
    if (!(table->varies & RV_PIXELS)) {
        shape_place(placed);
        return true;
    }
    run_pixels_load(table, SHAPE_LINE(placed->ld), instance);
    shape_bounds(placed);
    return true;
}

/* Instance `instance` of `run` placed from the group's table for it. */
/* @cost O(pts) per instance; pts <= 16 */
static bool run_place(const shapes_t *group, const shapes_rep_t *run, const shape_st_t *record, shape_t *placed, uint32_t instance)
{
    return run_place_at(run_table(group, run), record, placed, instance, NULL);
}

/* A turned record's points are kept with the box size and turn they were projected for, so each band, the seam pass
 * and a patch read them instead of projecting again in soft float (#3205); so are the points of a record whose points
 * read (#3678), which a patch keeps again with its paint's picks and reads after them (SLOT_PAINT). word[0] is the
 * records it was sized for, word[1 + record] that record's slot (TURN_NONE: none); a slot is w, h, the turn's bits
 * in two words, then x, y. */
#define TURN_NONE UINT16_MAX
#define TURN_HEAD 4u
#define SLOT_PAINT 2u

/* Whether `record` turns: its turn is a literal or reads no state (shape_recordable()), so a zero one never turns. */
static bool record_turns(const shape_st_t *record)
{
    uint32_t bits;
    memcpy(&bits, &record->l.rot, sizeof bits);
    return !(record->flags & ST_BOX) && (bits << 1) != 0u;   /* not +-0 */
}

/* The group's point runs: its build's until its cache holds them. */
static inline point_runs_t *point_runs_head(const shapes_t *group) { return group->turn ? group->turn->runs : s_point_runs; }

/* @cost O(templates) per call; templates = the group's lines whose points read, a few */
static point_runs_t *point_runs_find(const shapes_t *group, uint16_t node)
{
    point_runs_t *held = point_runs_head(group);
    while (held && held->node != node) held = held->next;
    return held;
}

/* The runs `record` evaluates when its points read: a line kept as floats whose node holds usable ones; else NULL. */
/* @cost O(templates) per call; as point_runs_find */
static point_runs_t *record_point_runs(const shapes_t *group, const shape_st_t *record)
{
    int32_t kept = point_runs_head(group) ? record_kept_at(record) : -1;
    point_runs_t *runs = kept >= 0 && (kept & KEPT_FINE) ? point_runs_find(group, record->node) : NULL;
    return runs && runs->usable ? runs : NULL;
}

/* Whether `line`'s kept runs are those `held` holds: each the same expression on the same coordinates. */
/* @cost O(ptx) per line; ptx <= 2 x RECORD_POINTS_MAX */
static bool point_runs_same(const point_runs_t *held, const line_draw_t *line)
{
    if (held->count != line->n_pt_expr) return false;
    for (uint8_t run = 0; run < held->count; run++) {
        const line_pt_expr_t *mine = &held->run[run], *its = &line->pt_expr[run];
        if (mine->compile != its->compile || mine->pt_idx != its->pt_idx || mine->count != its->count || mine->coord != its->coord
            || mine->eased != its->eased || mine->period_ms != its->period_ms) return false;
    }
    return true;
}

/* An entry for node `node` from its first instance's `line`: usable unless its stroke is `wide`, a run eases (not shown
 * equal to the shape_t it would replace) or a reference cannot be taken. NULL without memory. */
/* @cost O(ptx) per line; as point_runs_same */
static point_runs_t *point_runs_make(uint16_t node, const line_draw_t *line, bool wide)
{
    point_runs_t *held = lumilang_malloc(sizeof *held + line->n_pt_expr * sizeof *held->run);
    if (!held) return NULL;
    *held = (point_runs_t) { .next = s_point_runs, .node = node, .usable = !wide };
    s_point_runs = held;
    for (unsigned run = 0; run < line->n_pt_expr; run++) held->usable &= !line->pt_expr[run].eased;
    for (unsigned run = 0; held->usable && run < line->n_pt_expr; run++) held->run[held->count++] = line->pt_expr[run];
    return held;
}

/* Every entry made after `kept` (NULL: every entry) and the references it holds. */
/* @cost O(templates x ptx) per group; as point_runs_same */
static void point_runs_drop(point_runs_t **head, const point_runs_t *kept)
{
    while (*head != kept) {
        point_runs_t *held = *head;
        *head = held->next;
        free(held);
    }
}

/* The words `record` holds in the turn cache: a turned or reading record's key and pixels, a reading one's paint too. */
/* @cost O(templates) per call; as point_runs_find */
static uint32_t record_slot_words(const shapes_t *group, uint16_t record)
{
    const shape_st_t *kept = &group->st[record];
    if (record_run(group, kept)) return 0u;
    if (record_point_runs(group, kept)) return TURN_HEAD + 2u * st_points(kept) + SLOT_PAINT;
    return record_turns(kept) ? TURN_HEAD + 2u * st_points(kept) : 0u;
}

/* Whether a run's template evaluates its node's point runs (RV_PIXELS): the cache then holds them with no slot. */
/* @cost O(records x templates) per build; as shapes_turn_init */
static bool run_points_held(const shapes_t *group)
{
    for (uint16_t record = 0; s_point_runs && record < group->n_st; record++)
        if (record_run(group, &group->st[record]) && record_point_runs(group, &group->st[record])) return true;
    return false;
}

/* A slot for every record that turns or reads its points, once its records are built, and the build's point runs handed
 * to the cache; none when there is none or memory is short. With no slot, a cache of no record's holds a run's runs. */
/* @cost O(records x templates) per build; records <= 1024, templates as point_runs_find */
static void shapes_turn_init(shapes_t *group)
{
    uint32_t words = 1u + group->n_st;
    for (uint16_t record = 0; record < group->n_st; record++) words += record_slot_words(group, record);
    bool needed = words > 1u + group->n_st && words < TURN_NONE, held = !needed && run_points_held(group);
    turn_cache_t *turn = needed || held ? lumilang_calloc(1, sizeof *turn + (needed ? words : 1u) * sizeof *turn->word) : NULL;
    if (!turn) {   /* a NULL after a need is counted by lumilang_mem(): the build is refused whole */
        point_runs_drop(&s_point_runs, NULL);
        return;
    }
    if (held) {
        turn->runs = s_point_runs;   /* word[0] 0: no record has a slot */
        s_point_runs = NULL;
        group->turn = turn;
        return;
    }
    turn->word[0] = group->n_st;
    uint32_t at = 1u + group->n_st;
    for (uint16_t record = 0; record < group->n_st; record++) {
        uint32_t slot = record_slot_words(group, record);
        turn->word[1 + record] = slot ? (uint16_t) at : TURN_NONE;
        if (slot) turn->word[at] = TURN_NONE;   /* no box yet */
        at += slot;
    }
    turn->runs = s_point_runs;
    s_point_runs = NULL;
    group->turn = turn;
}

/* Record `record`'s slot in the turn cache; NULL for none. */
static inline uint16_t *record_slot(const shapes_t *group, uint16_t record)
{
    uint16_t at = group->turn && record < group->turn->word[0] ? group->turn->word[1 + record] : TURN_NONE;
    return at == TURN_NONE ? NULL : group->turn->word + at;
}

/* A slot's first TURN_HEAD words: the box size and turn its pixels were kept for. */
typedef struct { uint32_t size, turn; } slot_key_t;
_Static_assert(sizeof(slot_key_t) == TURN_HEAD * sizeof(uint16_t), "a slot key is its head");

/* The key of a width x height box turned by `turn`; one no slot holds past 0..INT16_MAX (TURN_NONE heads a slot kept for none). */
static inline slot_key_t slot_key(int32_t width, int32_t height, float turn)
{
    bool fits = width >= 0 && height >= 0 && width <= INT16_MAX && height <= INT16_MAX;
    slot_key_t key = { fits ? (uint32_t) width | (uint32_t) height << 16 : UINT32_MAX, 0u };
    memcpy(&key.turn, &turn, sizeof key.turn);
    return key;
}

static inline bool slot_keyed(const uint16_t *slot, slot_key_t key)
{
    slot_key_t kept;
    memcpy(&kept, slot, sizeof kept);
    return kept.size == key.size && kept.turn == key.turn;
}

/* `line`'s pixels, just projected for a width x height box, kept in `slot` with that box and its turn; none off any glass. */
/* @cost O(pts) per call; pts <= 16 (a record's) */
static void record_pixels_keep(uint16_t *slot, const line_draw_t *line, int32_t width, int32_t height)
{
    slot[0] = TURN_NONE;
    if (width < 0 || height < 0 || width > INT16_MAX || height > INT16_MAX) return;
    int16_t *kept = (int16_t *) slot + TURN_HEAD;
    for (uint8_t point = 0; point < line->n; point++) {
        lv_point_precise_t pixel = line->pt[point];
        if (pixel.x < INT16_MIN || pixel.x > INT16_MAX || pixel.y < INT16_MIN || pixel.y > INT16_MAX) return;
        kept[2 * point] = (int16_t) pixel.x;
        kept[2 * point + 1] = (int16_t) pixel.y;
    }
    slot_key_t key = slot_key(width, height, line->rot);
    memcpy(slot, &key, sizeof key);
}

/* Record `record`'s points for a width x height box: kept ones when they were projected for that box and turn, else
 * projected and kept. Exact: the projection reads nothing else, and a record whose points read keeps them again
 * whenever a patch moves them (record_points_keep()). */
/* @cost O(pts) per call; pts <= 16 (a record's) */
static void record_project(const shapes_t *group, uint16_t record, line_draw_t *line, int32_t width, int32_t height)
{
    uint16_t *slot = record_slot(group, record);
    if (slot && slot_keyed(slot, slot_key(width, height, line->rot))) {
        const int16_t *kept = (const int16_t *) slot + TURN_HEAD;
        for (uint8_t point = 0; point < line->n; point++)
            line->pt[point] = (lv_point_precise_t) { kept[2 * point], kept[2 * point + 1] };
        return;
    }
    line_project(line, width, height);
    if (slot) record_pixels_keep(slot, line, width, height);
}

/* shape_place() for record `record` of a group that keeps records' points (group->turn). */
/* @cost O(pts) per shape; pts <= 32 */
static void shape_place_kept(const shapes_t *group, uint16_t record, shape_t *shape)
{
    const area16_t *box = &shape->box;
    if (SHAPE_LINE(shape->ld)) record_project(group, record, SHAPE_LINE(shape->ld), box->x2 - box->x1 + 1, box->y2 - box->y1 + 1);
    shape_bounds(shape);
}

/* The one record `record` of `group` takes. */
/* @cost O(pts) per shape; pts <= 32 */
static inline __attribute__((always_inline)) void record_place(const shapes_t *group, uint16_t record, shape_t *shape)
{
    if (group->turn) shape_place_kept(group, record, shape);
    else shape_place(shape);
}

/* What a record keeps of `shape`, built in repeat entry `entry` (0: none), its points the pairs from `kept` on in
 * group_kept() (-1: its document node's). */
static void shape_keep(shape_st_t *record, const shape_t *shape, uint8_t entry, int32_t kept)
{
    const line_draw_t *line = SHAPE_LINE(shape->ld);
    *record = (shape_st_t) { .node = shape->node, .x1 = shape->box.x1, .y1 = shape->box.y1, .x2 = shape->box.x2, .y2 = shape->box.y2,
                             .reads = (uint8_t) ((shape->box_dyn & 3u) | shape->paint_dyn << 2),
                             .flags = (uint8_t) (shape->hidden ? ST_HIDDEN : 0), .i = shape->i };
    if (!line) {
        record->b.rep = entry;
        record->b.bits = (shape->box_dyn & BOX_STILL) ? ST_STILL : 0u;
        const shape_paint_t *paint = &shape->paint;
#if LUMILANG_LIGHTS
        record->b.glow = paint->light.glow;
        record->b.bits |= (uint8_t) (paint->light.at << 1);
#endif
        record->flags |= ST_BOX;
        record->b.border_w = paint->border_w;
        record->b.radius = paint->radius;
        record->b.bg = paint->bg;
        record->b.border = paint->border;
        record->b.bg_opa = paint->bg_opa;
        record->b.opa = paint->opa;
        return;
    }
    record->flags |= (uint8_t) ((line->closed ? ST_CLOSED : 0) | (line->stroke ? ST_STROKE : 0));
    record->l.rep = entry;
    record->l.bits = (uint8_t) (((line->n & 0x3Fu) << 1) | ((shape->box_dyn & BOX_STILL) ? ST_STILL : 0u)   /* n <= RECORD_POINTS_MAX */
                                | (kept >= 0 ? ST_KEPT : 0u));
    record->l.pts = kept >= 0 ? (uint16_t) kept : line->packed_pts.h;
    record->l.width = (uint8_t) line->width;
    record->l.opa = shape->paint.opa;
    record->l.color = line->color;
    record->l.fill = line->fill_color;
    record->l.rot = line->rot;
}

/* Whether a record holds `line`'s frame and paint: two to RECORD_POINTS_MAX points, no motion, an 8-bit stroke. */
static bool line_record_fits(const line_draw_t *line)
{
    return line->n - 2u <= RECORD_POINTS_MAX - 2u && line->x == &line_ext_none && (uint32_t) line->width <= UINT8_MAX;   /* one compare a range */
}

/* Whether `shape` can be kept as a record: its points (a line's) read nothing and its paint fits one; `kept`: as if
 * its computed points were kept beside the records (shape_records()). */
static bool shape_recordable(const shape_t *shape, bool kept)
{
    const line_draw_t *line = SHAPE_LINE(shape->ld);
    if (shape->pts_dyn || shape->paint.shadow) return false;   /* a shadow is kept in the shape's paint, which no record holds */
    if (line) return (line->packed || kept) && !line->n_pt_expr && line_record_fits(line);
    const shape_paint_t *paint = &shape->paint;   /* a box: a class a condition swaps could bring a gradient, which no record holds, but a run keeps its paints apart */
    return (!shape->paint_dyn || s_build_run) && paint->ramp.direction == LV_GRAD_DIR_NONE;
}

/* A line's own paint, as shape_eval() compares it. */
LUMILANG_UNPADDED_BEGIN
typedef struct { lv_color_t color, fill; uint8_t spare[2]; int32_t width; bool stroke; uint8_t unused[3]; } ink_t;
LUMILANG_UNPADDED_END

LUMILANG_HOT static ink_t ink_of(const line_draw_t *ld)
{
    ink_t k = { 0 };
    if (ld) k = (ink_t) { .color = ld->color, .fill = ld->fill_color, .width = ld->width, .stroke = ld->stroke };
    return k;
}

/* Whether what `sh` paints differs from `was`, whose line ink was `ink`. */
static bool shape_changed(const shape_t *was, const shape_t *sh, const ink_t *ink)
{
    ink_t now = ink_of(SHAPE_LINE(sh->ld));
    return was->hidden != sh->hidden || memcmp(&was->box, &sh->box, sizeof was->box) || was->paint.opa != sh->paint.opa
        || was->paint.shadow != sh->paint.shadow
        || (!SHAPE_LINE(sh->ld) && paint_differs(was->paint, &sh->paint)) || memcmp(ink, &now, sizeof now);   /* a line paints its ink */
}

/* `sh`'s outer repeat index into `c`, a shapes ctx and the group's alone: nothing to restore. */
static void shape_outer(ctx_t *c, const shapes_t *g, const shape_t *sh)
{
    shapes_rep_t re = sh->rep ? g->rep[sh->rep - 1] : (shapes_rep_t) { 0 };
    c->outer_as = re.as;
    c->outer_i = re.oi;
    c->outer_total = re.ot;
}

/* A conditional class resolved again unless a patch moved no key it read (`keys`, NULL: any) or its conditions take the
 * branches the held paint was resolved with; a resolution records both. @req UI-59 */
/* @cost O(texts + instr) per shape; as class_picks, a changed pick in shape_paint_looked() */
static void shape_paint_due(ctx_t *c, shapes_t *g, lumiv_t node, shape_t *sh, bool all, const uint8_t *keys)
{
    shape_paint_t *p = &sh->paint;
    bool known = !all && p->picks && !(sh->paint_dyn & READ_TICK);
    if (known && keys && !(p->reads & *keys)) {
        s_tr_bits |= p->reads;   /* what it read still holds: the shape's trace keeps it */
        if (p->reads & SHAPES_KEY_BIND) s_names_read = 0xFF;   /* which names is not kept */
        return;
    }
    uint8_t outer = s_tr_bits;
    s_tr_bits = 0;
    uint16_t picks = known || sh->total ? class_picks(c, node) : 0;   /* read here: `reads` records what it read */
    if (!known || picks != p->picks) {
        shape_paint_looked(c, g, node, sh, picks);
        p->picks = c->cls_picks;
    }
    if (!s_tr_g) p->picks = 0;   /* untraced, what it read is not known */
    p->reads = s_tr_bits;
    s_tr_bits |= outer;
}

/* Whether shape_eval() reads the box again: after a resize, or where it reads something other than `hidden`, or a
 * dynamic shape coming out of hiding (its box was not read while hidden). */
static bool box_due(const shape_t *sh, bool all, bool dyn, bool was_hidden)
{
    return all || (sh->box_dyn && (!(sh->box_dyn & BOX_STILL) || (dyn && was_hidden)));
}

/* One shape evaluated in its instance, its outer index already in `c` (shape_outer()), only the parts that read
 * something unless `all`; true if what it paints changed. `keys`: the keys a patch moved, so a class reading none of them is not resolved again; NULL resolves it. `frame`: only
 * `tick` moved since the last read. */
/* @cost O(ptx x instr) per shape; as shape_points, its class and `hidden` reads O(texts + instr) */
static bool shape_eval(ctx_t *c, shapes_t *g, shape_t *sh, bool all, bool dyn, const uint8_t *keys, bool frame)
{
    lumiv_t node = lumiv_at_scope(g->doc, sh->node, g->scope);
    repeat_scope_t rs = { sh->total > 0, sh->i, sh->total, lumiv_at_scope(g->doc, sh->rbind, g->scope) };
    repeat_scope_swap(c, &rs);
    shape_t was = *sh;
    ink_t ink = ink_of(SHAPE_LINE(sh->ld));
    if (all || sh->box_dyn) {
        lumiv_t hid = lumiv_get(node, LUMIK_HIDDEN);
        sh->hidden = lumiv_ok(hid) && truthy(c, hid);
    }
    if (sh->hidden && dyn) {   /* nothing more is drawn; its `hidden` reads state, so the box is read again once shown */
        repeat_scope_swap(c, &rs);
        sh->vis = false;
        return !was.hidden;
    }
    if (box_due(sh, all, dyn, was.hidden)) shape_box(c, g, node, sh, frame, was.hidden);
    if (sh->paint_dyn) shape_paint_due(c, g, node, sh, all, was.hidden ? NULL : keys);
    bool resized = was.box.x2 - was.box.x1 != sh->box.x2 - sh->box.x1
                || was.box.y2 - was.box.y1 != sh->box.y2 - sh->box.y1;
    bool moved = false;
    if (all || sh->pts_dyn || resized) {
        shape_turn_read(c, node, sh);
        moved = shape_points(c, sh);
    }
    repeat_scope_swap(c, &rs);
    shape_bounds(sh);
    return moved || shape_changed(&was, sh, &ink);
}

/* Instance `instance` of run `shape` loaded and given its indexes in `context` (a shapes ctx). */
/* @cost O(paths) per instance; as shape_load */
static shape_t *run_open(ctx_t *context, const shapes_t *group, uint16_t shape, uint32_t instance, shape_t *view, shape_ld_t *line)
{
    shape_t *placed = shape_load(group, shape, view, line);
    const shapes_rep_t *run = &group->rep[placed->rep - 1];
    bool nested = RUN_KIND(run->run) == RUN_NESTED;
    placed->i = (uint8_t) (nested ? instance % run->total : instance);
    context->outer_as = run->as;
    context->outer_i = (uint8_t) (nested ? instance / run->total : run->as ? instance : run->oi);
    context->outer_total = run->ot;
    return placed;
}

/* A `class` a condition can change, so a shape's paint is read again on every update. */
/* @cost O(refs) per class reference; refs <= LUMILANG_NODE_CLASSES (8), depth <= 8 */
static bool class_is_conditional(lumiv_t ref, int depth)
{
    if (is_cond_ref(ref)) return true;
    if (!lumiv_is_arr(ref) || depth > LUMILANG_NODE_CLASSES) return false;
    LUMIV_FOREACH(r, ref) if (class_is_conditional(r, depth + 1)) return true;
    return false;
}

/* What a run's instances take alike or by a line, so run_tabulate() reads instance 0 and two more, not each: `box` and
 * `hide` as the record holds them; a `turn` the record's (TURN_SAME) or its plus t x `step` (TURN_LINEAR) from the turns
 * of instance 1 (`one`) and the first of the second outer index (`far`). `flag`: the hiding reads only the indexes, one
 * expression run answers it; `fast`: nothing else varies, an instance is not opened. @req UI-59 */
enum { TURN_EACH, TURN_SAME, TURN_LINEAR };
typedef struct {
    bool box, hide, fast, cached, painted, kept;   /* painted: the class holds a condition; kept: the hiding is the held table's */
    bool points_kept, paint_kept; /* the held table's pixels and turns, its paints: what moved reaches neither */
    bool share;                   /* the point runs read nothing of an instance's own: run_points_shared() */
    uint8_t turn, index, total;   /* `code`'s names that are the index and the count */
    bool untraced;                /* the class pick's trace was refused at the table's first layout: never tried again */
    point_runs_t *runs;           /* the template's point runs, each instance's pixels its own (RV_PIXELS); NULL: none */
    int32_t shared_w, shared_h;   /* the box size `shared` was evaluated at; -1: not yet */
    float *shared;                /* with `share`: the first instance's evaluated floats, the rest's too (the tabulate's room) */
    const value_code_t *flag;          /* the hiding's code, when it reads only the indexes */
    value_code_t code;            /* where `flag` is not kept for the document; freed with value_free() */
    float one, far, step;
    char *text;                   /* a text run's scratch for an instance's text, LUMILANG_TEXT_MAX bytes; NULL: not a text run */
    const shapes_run_t *texts;    /* a layout's last table, whose texts and sizes it keeps (a text run reading no state) */
    struct index_trace *trace;    /* the values, class pick and point runs as an index trace, for this layout; NULL: none */
    bool traced, valued;          /* trace_open() tried; run_pick_open() tried */
    bool pick_same, same_read;    /* the classes pick alike on every instance; `same` read: class_picks() of them */
    bool picked;                  /* run_picks() gives the classes (pick_same or a traced pick) */
    lumiv_t hidden;                  /* the hiding, once an instance found it */
    run_values_t *values;         /* the values its instances fold while it is tabulated; NULL: none fold */
    uint16_t same, record_picks;  /* record_picks: what the record's paint is resolved with, the held table's until instance 0 */
} run_known_t;

/* Whether `run`'s point runs read nothing an instance has of its own: no `binding` and no name its outer index (the
 * names ctx_lookup_in() answers per instance), so instances of one box size evaluate them alike. */
/* @cost O(ptx x xnames) per run; ptx <= 2 x RUN_PIXEL_POINTS, xnames <= 8 (VALUE_KEYS) */
static bool run_points_shared(const shapes_t *group, const shapes_rep_t *run, const point_runs_t *runs)
{
    if (run->rbind) return false;
    for (uint8_t k = 0; k < runs->count; k++) {
        const value_code_t *code = &runs->run[k].compile->e;
        for (uint8_t at = 0; at < code->n_names; at++) {
            unsigned length = 0;
            bool total;
            const char *name = value_key(code, at, &length);
            if (outer_name(group->doc, run->as, name, length, &total)) return false;
        }
    }
    return true;
}

/* An index trace: a run's point expressions, hiding and class value walked once, names but the run's index read once;
 * what the index does not reach is folded to a literal by the evaluator, the rest kept as the program's own ops. An
 * instance runs that residual program through value_run() (trace_result()): the same operations on the same floats. A
 * text, a unit, a side effect or, in a point, the clock refuses it. */
#define TRACE_CODE 512u      /* the residual programs' bytes, every coordinate's and value's */
#define RUN_TRACE_MIN 8u     /* the fewest instances whose points, or values folding state, are traced: under it the trace costs more */
#define TRACE_LITERAL 5u     /* a literal's most bytes: OP_NUMBER + 4 and its float's */
typedef struct { uint16_t at; uint8_t size; } trace_code_t;   /* a residual program: code[at], `size` bytes; 0 none */
typedef struct { uint8_t point, coord; trace_code_t program; } trace_coord_t;   /* the line point and axis it puts */
struct index_trace {
    int32_t w, h;                  /* the box its names were read at */
    uint16_t used;                 /* code bytes taken */
    uint8_t coords, texts;         /* the point coordinates traced; the text literals met, slot k the k-th */
    bool points;                   /* the point runs are traced */
    bool values;                   /* a value of run_values_t is traced */
    trace_code_t pick;             /* the class value's program, size 0 where not traced */
    trace_coord_t coord[2u * RUN_PIXEL_POINTS];
    uint16_t picks_known;          /* a bit a slot of `picks`: read */
    uint16_t picks[VALUE_TEXTS];   /* class_picks() as each text literal the class pick gives it */
    uint8_t code[TRACE_CODE];
};

/* A stack slot of a trace: a constant's bits (a text literal's VALUE_TAG + its slot), or a value the index reaches,
 * written at code[start] on to the next such slot's start or the end. */
typedef struct { uint32_t bits; uint16_t start; bool dynamic, text; } trace_slot_t;

/* How many stack values operation `op` takes, 0 where a trace takes no such operation. */
static unsigned trace_arity(uint8_t op)
{
    if ((op >= OP_NEGATE && op <= OP_RAND) || op == OP_HAS || op == OP_NOT) return 1u;
    if (op == OP_PICK || op == OP_CLAMP) return 3u;
    return (op >= OP_OR && op <= OP_WRAP) ? 2u : 0u;   /* or, and, the comparisons and value_binary()'s */
}

/* `bits` as the shortest literal value_evaluate() reads back to them (its float's top bytes), into `out` at `at`; past it. */
/* @cost O(1) per literal; bounded: <= 4 bytes */
static unsigned trace_literal(uint8_t *out, unsigned at, uint32_t bits)
{
    unsigned bytes = value_literal_size(bits);
    out[at++] = (uint8_t) (OP_NUMBER + bytes);
    for (unsigned k = 0; k < bytes; k++) out[at++] = (uint8_t) (bits >> (24u - 8u * k));
    return at;
}

/* Operation `operation` on the constants `bits`, as value_run() computes it over them as its keys. */
/* @cost O(1) per operation; bounded: one run of <= 3 keys and an operation */
static uint32_t trace_fold(uint8_t operation, unsigned operand_count, const uint32_t *bits)
{
    uint8_t program[] = { OP_KEY, 0, OP_KEY, 1, OP_KEY, 2, 0 };
    program[2u * operand_count] = operation;
    value_context_t context;
    return value_run(program, program + 2u * operand_count + 1u, bits, &context);
}

/* Constant `bits` of `trace` written as a literal at code[at] (a text literal as its slot, a number), the code after it
 * moved on; false past the room or for a tag: the one writer of a residual's literals keeps them numbers. */
/* @cost O(code) per literal; code <= TRACE_CODE */
static bool trace_insert(struct index_trace *trace, unsigned at, uint32_t bits, bool text)
{
    if (!text && value_is_tag(bits)) return false;   /* trace_result() reads numbers only */
    uint8_t literal[TRACE_LITERAL];
    unsigned bytes = trace_literal(literal, 0, text ? float_bits(number_of_int((int32_t) VALUE_TEXT_INDEX(bits))) : bits);
    if (trace->used + bytes > TRACE_CODE) return false;
    memmove(trace->code + at + bytes, trace->code + at, trace->used - at);
    memcpy(trace->code + at, literal, bytes);
    trace->used = (uint16_t) (trace->used + bytes);
    return true;
}

/* Whether operation `op` reads the `arity` slots at `args` (a text only as a pick's branch, both branches alike): their
 * bits into `bits`, how many are values the index reaches into *dynamic. */
/* @cost O(arity) per operation; arity <= 3 */
static bool trace_operands(uint8_t op, unsigned arity, const trace_slot_t *args, uint32_t *bits, unsigned *dynamic)
{
    bool text = op == OP_PICK && args[1].text;
    for (unsigned at = 0; at < arity; at++) {
        if (args[at].text != (op == OP_PICK && at && text)) return false;
        *dynamic += args[at].dynamic;
        bits[at] = args[at].bits;
    }
    return true;
}

/* Operation `op` over the `arity` slots at `args`: computed where all are constants, or a pick whose constant branches
 * give one value either way (its condition's code, the last written, dropped: value_evaluate() computes the same); else
 * written after its operands' code, each constant put as a literal before the next value's code, from the last so no
 * place moves. False past the room or where it would read a text. */
/* @cost O(arity x code) per operation; arity <= 3, code <= TRACE_CODE */
static bool trace_operation(struct index_trace *trace, uint8_t op, unsigned arity, trace_slot_t *args)
{
    bool text = op == OP_PICK && args[1].text;
    uint32_t bits[3] = { 0 };
    unsigned dynamic = 0;
    if (!trace_operands(op, arity, args, bits, &dynamic)) return false;
    if (!dynamic || (op == OP_PICK && dynamic == 1u && args[0].dynamic && bits[1] == bits[2])) {
        if (dynamic) trace->used = args[0].start;
        args[0] = (trace_slot_t) { dynamic ? bits[1] : trace_fold(op, arity, bits), 0u, false, text };
        return text || !value_is_tag(args[0].bits);
    }
    unsigned place = trace->used;
    for (unsigned at = arity; at-- > 0;) {
        if (args[at].dynamic) place = args[at].start;
        else if (!trace_insert(trace, place, args[at].bits, args[at].text)) return false;
    }
    if (trace->used >= TRACE_CODE) return false;
    trace->code[trace->used++] = op;
    args[0] = (trace_slot_t) { 0u, (uint16_t) place, true, text };
    return true;
}

/* What a trace reads for a program's names and indexes: `named` its names' numbers, those in `dynamic` (a bit a name) the
 * index; `index` and `total` what OP_INDEX and OP_TOTAL read (the point's). `values`: a value's, whose OP_INDEX is the
 * instance's own `i` and which may pick between text literals. */
typedef struct { const float *named; uint8_t dynamic; int32_t index, total; bool values; uint32_t uptime; } trace_in_t;

/* The text literal at *pc of `program` (after its OP_BEGIN: one OP_RUN or none, then OP_END) as a constant of its own
 * slot, *pc past it; false for a template that puts a value, a literal past a class name's room or past VALUE_TEXTS. */
/* @cost O(1) per literal; bounded: a literal's length is skipped, not read */
static bool trace_text(struct index_trace *trace, const uint8_t *program, unsigned *pc, trace_slot_t *slot)
{
    unsigned length = program[*pc] == OP_RUN ? program[*pc + 1u] : 0u;
    if (length) *pc += 2u + length;
    if (program[*pc] != OP_END || length >= 47u || trace->texts >= VALUE_TEXTS) return false;   /* value_class()'s 48 B line */
    (*pc)++;
    *slot = (trace_slot_t) { VALUE_TAG + trace->texts++, 0u, false, true };
    return true;
}

/* The value op `op` pushes from `program` at *pc (a literal, a name or an index), as value_evaluate() pushes it, into
 * `slot`, *pc past it: the index written as its name (key 0) or OP_INDEX; false where `op` pushes none of these or the
 * trace is full. */
/* @cost O(1) per value; bounded: a count read as number_of_int() finds its leading bit, 32 steps */
static bool trace_leaf(struct index_trace *trace, uint8_t op, const uint8_t *program, unsigned *pc, const trace_in_t *in, trace_slot_t *slot)
{
    uint32_t bits = 0;
    if (op == OP_BEGIN && in->values) return trace_text(trace, program, pc, slot);
    bool index = op == OP_KEY && (in->dynamic >> program[*pc] & 1u);
    if (index || (op == OP_INDEX && in->values)) {   /* kept as the residual program's own op, the index as key 0 */
        *pc += index;
        if (trace->used + 2u > TRACE_CODE) return false;
        *slot = (trace_slot_t) { 0u, trace->used, true, false };
        trace->code[trace->used] = op, trace->code[trace->used + 1u] = 0u;
        trace->used = (uint16_t) (trace->used + 1u + index);
        return true;
    }
    if (op <= OP_NUMBER + 4) {
        bits = value_literal_bits(program + *pc, op);
        *pc += op;
    } else if (op == OP_KEY) {
        bits = float_bits(in->named[program[(*pc)++]]);
    } else if (op == OP_UPTIME && in->values) {   /* one clock for every instance, noted as read */
        s_tr_bits |= SHAPES_KEY_BIND;
        bits = float_bits(number_of_int((int32_t) (in->uptime % UPTIME_WRAP_MS)));
    } else if (op == OP_INDEX || op == OP_TOTAL) {
        bits = float_bits(number_of_int(op == OP_INDEX ? in->index : in->total));   /* (float) of it, exactly: <= 2^24 */
    } else {
        return false;
    }
    *slot = (trace_slot_t) { bits, 0u, false, false };
    return true;
}

/* Program `code` traced into `trace` over what `in` reads: its residual program into `out`, `*text` whether its result is
 * a text (a literal's slot then); false where it is not traced (a text, a unit, the clock or a side effect:
 * value_evaluate() runs it). As value_evaluate() walks it. */
/* @cost O(program x code) per expression; program <= VALUE_PROGRAM_MAX (255), code <= TRACE_CODE; bounded: an operation's
 * literals move the code once each, arity <= 3 */
static bool trace_program(struct index_trace *trace, const value_code_t *code, const trace_in_t *in, trace_code_t *out, bool *text)
{
    trace_slot_t stack[VALUE_STACK + 1];
    unsigned top = 0, end = code->valid ? value_code_end(code) : 0u, base = trace->used;
    if (base + 1u >= TRACE_CODE) return false;
    trace->code[trace->used++] = 0u;   /* program[0], which value_evaluate() does not read */
    stack[0] = (trace_slot_t) { 0u, 0u, false, false };   /* value_run() leaves 0 for a program that pushes nothing */
    for (unsigned pc = 1; pc < end;) {
        uint8_t op = code->program[pc++];
        unsigned arity = trace_arity(op);
        if (!arity) {
            if (top >= VALUE_STACK || !trace_leaf(trace, op, code->program, &pc, in, &stack[top])) return false;
            top++;
            continue;
        }
        if (top < arity) return false;
        top -= arity;
        if (!trace_operation(trace, op, arity, &stack[top])) return false;
        top++;
    }
    if (top > 1u || (!stack[0].dynamic && !trace_insert(trace, trace->used, stack[0].bits, stack[0].text))) return false;
    if (trace->used - base > UINT8_MAX - 2u) return false;   /* value_code_t's size */
    *out = (trace_code_t) { (uint16_t) base, (uint8_t) (trace->used - base) };
    *text = stack[0].text;
    return true;
}

/* Residual `program`'s result for the index `index` (a name's number, as ctx_lookup_in() answers it, its key 0) and
 * instance `i` (OP_INDEX): numbers alone, as trace_program() leaves them, so value_run() reads `context` for the index only. */
/* @cost O(program) per run; program <= 255 bytes */
static float trace_result(const struct index_trace *trace, trace_code_t program, float index, int32_t i)
{
    value_context_t context;
    context.index = i;
    return float_of_bits(value_run(trace->code + program.at + 1, trace->code + program.at + program.size, (const value_slot_t *) &index, &context));
}

/* Every coordinate `trace` holds for the index `index`, put on `line` as line_expression_points() puts them. */
/* @cost O(coords x program) per instance; coords <= 2 x RUN_PIXEL_POINTS */
static void trace_run(const struct index_trace *trace, float index, line_draw_t *line)
{
    for (uint8_t at = 0; at < trace->coords; at++)
        line_pt_put(line, trace->coord[at].point, trace->coord[at].coord, trace_result(trace, trace->coord[at].program, index, 0));
}

/* Which of `code`'s names are the index of the run whose `as` is `as`: read apart per instance, so a trace keeps them;
 * `progress` (the tick) refuses the trace (UINT8_MAX). A box name is checked first, as point_name_number() does. */
/* @cost O(xnames) per expression; xnames <= 8 (VALUE_KEYS) */
static uint8_t trace_dynamic(const shapes_t *group, uint16_t as, const value_code_t *code)
{
    uint8_t dynamic = 0;
    for (uint8_t k = 0; k < code->n_names; k++) {
        unsigned length = 0;
        bool total = false;
        const char *name = value_key(code, k, &length);
        int reserved = pt_expr_reserved(name, length);
        if (reserved == PT_PROGRESS) return UINT8_MAX;
        if (reserved < 0 && outer_name(group->doc, as, name, length, &total) && !total) dynamic |= (uint8_t) (1u << k);
    }
    return dynamic;
}

/* Point run `entry` of `line` traced into `trace` at `trace`'s box in `context`, each point it puts, its names read as
 * line_pt_expr_apply() reads them (`names` its memo); false where it is not traced. */
/* @cost O(count x program x code + xnames) per run; count <= 2 x RUN_PIXEL_POINTS */
static bool trace_entry(struct index_trace *trace, const shapes_t *group, ctx_t *context, const line_draw_t *line,
                        const line_pt_expr_t *entry, pt_names_t *names)
{
    const value_code_t *code = &entry->compile->e;
    uint8_t count = entry->count ? entry->count : 1u, dynamic = trace_dynamic(group, context->outer_as, code);
    if (dynamic == UINT8_MAX || trace->coords + count > 2u * RUN_PIXEL_POINTS) return false;
    pt_expr_lookup_ctx_t lc = { .box_w = trace->w, .box_h = trace->h, .axis = entry->coord, .tick = context->tick,
                                .period_ms = entry->period_ms, .context = context, .binding = line->repeat_binding,
                                .repeat_i = line->repeat_i, .tx = code };
    float named[VALUE_KEYS] = { 0 };
    if (code->valid && code->n_names && s_xr) point_names_read(code, &lc, names, named);
    else if (code->valid && code->n_names) point_names_read_outermost(code, &lc, names, named);
    for (uint8_t point = 0; point < count; point++) {
        trace_coord_t *put = &trace->coord[trace->coords++];
        trace_in_t in = { named, dynamic, count == 1 ? entry->pt_idx : point, count == 1 ? line->n : count, false, 0u };
        bool text = false;
        put->point = (uint8_t) (entry->pt_idx + point);
        put->coord = entry->coord;
        if (!trace_program(trace, code, &in, &put->program, &text) || text) return false;
    }
    return true;
}

/* An empty trace; its code is written before it is read. */
static __attribute__((noinline)) struct index_trace *trace_new(void)
{
    struct index_trace *trace = lumilang_malloc(sizeof *trace);
    if (!trace) return NULL;
    memset(trace, 0, offsetof(struct index_trace, code));
    trace->used = 1;   /* a program at 0 is none (run_values_t) */
    return trace;
}

/* `runs` traced for instances of `placed`'s box in `context` (its instance's) after the values `trace` holds, into a new
 * trace where it is NULL; the points refused where one is not traced, the run then read by the evaluator. NULL where
 * nothing is traced. */
/* @cost O(ptx x (program x code + xnames)) per layout; ptx <= 2 x RUN_PIXEL_POINTS; bounded: trace_entry's points count among the ptx */
static __attribute__((noinline)) struct index_trace *trace_open(const shapes_t *group, ctx_t *context, const shape_t *placed,
                                                                const point_runs_t *runs, struct index_trace *trace)
{
    unsigned bytes = trace ? trace->used : 1u;
    for (const line_pt_expr_t *entry = runs->run; entry < runs->run + runs->count; entry++)
        bytes += (entry->count ? entry->count : 1u) * value_code_end(&entry->compile->e);
    if (bytes > TRACE_CODE) return trace;   /* past the room as written: a trace that ends refused costs as much as it saves */
    if (!trace && !(trace = trace_new())) return NULL;
    uint16_t used = trace->used;
    trace->w = placed->box.x2 - placed->box.x1 + 1;
    trace->h = placed->box.y2 - placed->box.y1 + 1;
    trace->points = true;
    pt_names_t names = { .n = 0 };
    for (uint8_t k = 0; trace->points && k < runs->count; k++) trace->points = trace_entry(trace, group, context, SHAPE_LINE(placed->ld), &runs->run[k], &names);
    if (trace->points) return trace;
    trace->used = used;
    trace->coords = 0;
    if (trace->pick.size || trace->values) return trace;
    free(trace);
    return NULL;
}

/* Instance `placed`'s points from `known`'s trace of `runs` (opened at the first instance read), its index the one
 * `context` gives; false where the run is not traced or this instance's box is not the trace's. */
/* @cost O(coords x program) per instance; as trace_run; bounded: trace_open runs once a layout */
static bool run_trace_points(const shapes_t *group, ctx_t *context, shape_t *placed, const point_runs_t *runs, run_known_t *known)
{
    if (!known->traced) {
        known->traced = true;
        const shapes_rep_t *run = &group->rep[placed->rep - 1];
        if (!run->rbind && RUN_KIND(run->run) == RUN_FLAT && run->total >= RUN_TRACE_MIN && context)
            known->trace = trace_open(group, context, placed, runs, known->trace);
    }
    const struct index_trace *trace = known->trace;
    if (!trace || !trace->points || trace->w != placed->box.x2 - placed->box.x1 + 1 || trace->h != placed->box.y2 - placed->box.y1 + 1)
        return false;
    trace_run(trace, number_of_int((int32_t) context->outer_i), SHAPE_LINE(placed->ld));
    return true;
}

/* `code`'s names as a value trace of `value` reads them in `context`: a name ctx_lookup_in() answers as the run's index
 * read per instance (a bit each in `*dynamic`), as its count the count into `named`, any other (a state key, a
 * parameter: alike on every instance of a run with no `binding`, as run_points_shared() takes them) read once into
 * `named` as value_read() reads it; false where one is a text or absent. */
/* @cost O(xnames x keys) per value; xnames <= 8 (VALUE_KEYS); keys as value_lookup */
static bool trace_value_names(const ctx_t *context, lumiv_t value, const value_code_t *code, const value_code_t *kept, float *named,
                              uint8_t *dynamic)
{
    value_user_t user = { context, value.s, kept };
    for (uint8_t k = 0; k < code->n_names; k++) {
        unsigned length = 0;
        bool total = false;
        value_result_t found;
        const char *name = value_key(code, k, &length);
        bool size = s_group_width >= 0 && length == 1u && (*name == 'w' || *name == 'h');   /* value_lookup() answers a group's size first */
        if (size || !outer_name(context->doc, context->outer_as, name, length, &total)) {
            if (!value_lookup(&user, name, length, &found) || found.is_text) return false;
            named[k] = number_hold(found.number);
        } else if (total) {
            named[k] = number_of_int((int32_t) context->outer_total);
        } else {
            *dynamic |= (uint8_t) (1u << k);
        }
    }
    return true;
}

/* Value `value` of a run instance (its hiding, or the class value its classes pick by) traced into `trace` where its
 * names are the run's indexes or numbers alike on every instance, as value_read() reads it in `context`: its residual
 * program, a text literal's slot where `text`; size 0 where it is not traced. */
/* @cost O(program x code + xnames x keys) per value; program <= VALUE_PROGRAM_MAX (255), xnames <= 8 (VALUE_KEYS) */
static trace_code_t trace_value(struct index_trace *trace, const ctx_t *context, lumiv_t value, int32_t total, bool text)
{
    value_code_t scratch = { 0 };
    const value_code_t *code = lumiv_is_expr_binding(value) ? expr_compiled(context, value, &scratch) : NULL;
    float named[VALUE_KEYS] = { 0 };
    trace_in_t in = { named, 0u, 0, total, true, context->tick };
    uint16_t used = trace->used;
    uint8_t texts = trace->texts;
    trace_code_t program = { 0u, 0u };
    bool is_text = false, ok = code && code->valid
            && trace_value_names(context, value, code, code == &scratch ? NULL : code, named, &in.dynamic);
    if (!ok || !trace_program(trace, code, &in, &program, &is_text) || is_text != text) {
        trace->used = used;
        trace->texts = texts;
        program = (trace_code_t) { 0u, 0u };
    }
    value_free(&scratch);
    return program;
}

/* The values a run's instances read (a place, a side, a turn, a hiding), each traced at its RUN_VALUE_OPEN-th read, the
 * hiding at its first: the trace reads the names and notes their keys as a read does. */
#define RUN_VALUES 10u
#define RUN_VALUE_OPEN 3u    /* the read that opens a value's trace: a patch that reads a held run's value once or twice does not trace it */
#define RUN_VALUE_MIN 16u    /* the fewest instances whose values other than the hiding fold: under it a trace costs more than it saves */
enum { RUN_VALUE_SEEN, RUN_VALUE_REFUSED, RUN_VALUE_TRACED };
typedef struct { uint16_t value, scope; trace_code_t program; uint8_t state, reads; } run_value_t;
struct run_values {
    struct run_values_head head;
    run_known_t *known;            /* whose trace holds the programs */
    float outer;                   /* the outer index as a trace reads it */
    uint32_t outer_index;          /* the integer `outer` is of: number_of_int() runs once an outer index */
    uint8_t count;
    const run_value_t *hiding, *last;   /* the hiding's entry once it folds; the entry run_value() last folded */
    run_value_t value[RUN_VALUES];
};

/* `entry`, `value`'s, traced. */
/* @cost O(program x code + xnames x keys) per value and layout; as trace_value */
static __attribute__((noinline)) void run_value_open(run_values_t *values, run_value_t *entry, const ctx_t *context, lumiv_t value)
{
    run_known_t *known = values->known;
    entry->state = RUN_VALUE_REFUSED;
    if (!context->in_repeat || (!known->trace && !(known->trace = trace_new()))) return;
    s_parameter_reads = LUMIS_PARAMETER_READS, s_value_used = 0;   /* as an outermost value_read() starts */
    s_value_depth++;   /* what its names read is no instance's own value */
    s_outer_read = false;
    entry->program = trace_value(known->trace, context, value, repeat_total_of(context), false);
    s_value_depth--;
    if (!entry->program.size || s_outer_read) return;   /* a param that names the index is each instance's own */
    entry->state = RUN_VALUE_TRACED;
    known->trace->values = true;
}

/* `value`'s entry in `values`, a new one where it is not listed; NULL for a name, a text or past RUN_VALUES. */
/* @cost O(values) per read; values <= RUN_VALUES */
static run_value_t *run_value_entry(run_values_t *values, lumiv_t value)
{
    run_value_t *entry = values->value, *end = entry + values->count;
    while (entry < end && (entry->value != value.h || entry->scope != value.s)) entry++;
    if (entry < end) return entry;
    int key = lumiv_key(value);
    if (values->count == RUN_VALUES || key == LUMIK_CLASS || key == LUMIK_TEXT) return NULL;   /* no number: run_picks() has the class */
    *entry = (run_value_t) { .value = value.h, .scope = value.s, .state = RUN_VALUE_SEEN,
                             .reads = key == LUMIK_HIDDEN ? RUN_VALUE_OPEN - 1u : 0u };   /* a hiding opens at its first */
    values->count++;
    return entry;
}

/* `context`'s outer index as the number a trace reads, kept in `values`: number_of_int() once an outer index. */
/* @cost O(bits) per outer index; bits <= 32 (number_of_int) */
static float run_values_outer(run_values_t *values, const ctx_t *context)
{
    if (values->outer_index != context->outer_i)
        values->outer_index = context->outer_i, values->outer = number_of_int((int32_t) context->outer_i);
    return values->outer;
}

/* The run_value_fn of a run: `value`'s entry, its trace opened at its RUN_VALUE_OPEN-th read, run for instance `index`. */
/* @cost O(values + program) per read; values <= RUN_VALUES, program <= 255 bytes; bounded: run_value_open traces a value once a layout */
static bool run_value(run_values_t *values, const ctx_t *context, lumiv_t value, int32_t index, float *number)
{
    run_value_t *entry = run_value_entry(values, value);
    if (entry && entry->state == RUN_VALUE_SEEN && ++entry->reads >= RUN_VALUE_OPEN) run_value_open(values, entry, context, value);
    if (!entry || entry->state != RUN_VALUE_TRACED) return false;
    values->last = entry;
    *number = trace_result(values->known->trace, entry->program, run_values_outer(values, context), index);
    return true;
}

/* `values` opened for `known`'s run `run` of `count` instances: where it has no `binding` of its own, its hiding folds
 * from RUN_TRACE_MIN instances and value_read()'s values from RUN_VALUE_MIN. */
LUMIV_INLINE void run_values_open(run_values_t *values, run_known_t *known, const shapes_rep_t *run, uint32_t count)
{
    values->head.read = run_value, values->known = known, values->count = 0;
    values->outer_index = UINT32_MAX, values->hiding = NULL;
    known->values = count >= RUN_TRACE_MIN && !run->rbind ? values : NULL;
    if (known->values && count >= RUN_VALUE_MIN) s_run_values = &values->head;   /* a shorter run folds its hiding alone */
}


/* The class value `reference` (a node's `class`, as class_picks() reads it) picks by: the one value among its entries,
 * the names beside it being the same in each instance; lumiv_none() where it has none, more or a list in a list. */
/* @cost O(refs) per call; refs <= LUMILANG_NODE_CLASSES (8) */
static lumiv_t run_pick_value(lumiv_t reference)
{
    lumiv_t one = lumiv_none();
    reference = lumiv_val(reference);
    if (value_is(reference)) return reference;
    LUMIV_FOREACH(item, lumiv_is_arr(reference) ? reference : lumiv_none()) {
        lumiv_t entry = lumiv_val(item);
        if (lumiv_is_arr(entry) || (value_is(entry) && lumiv_ok(one))) return lumiv_none();
        if (value_is(entry)) one = entry;
    }
    return one;
}

/* How the `expr` of `v` varies with the run's instances, VALUE_SAME when it has none; `as` names the outer index. With
 * `known`: the code (`scratch` kept for it, if it must be) and the names that are the indexes, if it reads nothing else. */
/* @cost O(instr) per call; instr <= 64 */
static int run_class(const ctx_t *context, lumiv_t value, uint16_t as, run_known_t *known)
{
    if (!lumiv_is_expr_binding(value)) return VALUE_SAME;
    value_code_t scratch = { 0 };
    const value_code_t *code = expr_compiled(context, value, &scratch);
    uint8_t index = 0, total = 0;
    for (uint8_t at = 0; code && at < code->n_names; at++) {
        unsigned length;
        bool is_total;
        const char *name = value_key(code, at, &length);
        if (outer_name(context->doc, as, name, length, &is_total)) *(is_total ? &total : &index) |= (uint8_t) (1u << at);
    }
    int kind = code ? value_index_class(code, index, total) : VALUE_VARIES;
    if (known && code && !code->uses_tick && (uint8_t) (index | total) == (uint8_t) ((1u << code->n_names) - 1u)) {
        known->code = scratch;
        known->flag = code == &scratch ? &known->code : code;
        known->index = index;
        known->total = total;
        return kind;
    }
    value_free(&scratch);
    return kind;
}

/* `value`, of a node, with its `$`, `expr` and ease the same on every instance (a run with no `binding` of its own). */
/* @cost O(keys x instr) per call; bounded: a node's keys */
static bool run_same(const ctx_t *context, lumiv_t value, uint16_t as)
{
    if (!lumiv_is_bound(value) && !lumiv_is_arr(value)) return true;
    if (lumiv_eased(value) || run_class(context, value, as, NULL) != VALUE_SAME) return false;
    LUMIV_FOREACH(part, value) if (!run_same(context, part, as)) return false;
    return true;
}

/* Run `node`'s classes as one layout reads them in `context`: alike on every instance (`known`'s pick_same), else the
 * class value they pick by (run_pick_value()). */
/* @cost O(keys x instr + refs) per layout; as run_same */
static lumiv_t run_pick_classes(ctx_t *context, lumiv_t node, const shapes_rep_t *run, run_known_t *known)
{
    lumiv_t reference = lumiv_ok(context->styles) || context->scopes->rewrites ? patched(context, node, LUMIK_CLASS) : lumiv_none();
    known->pick_same = run_same(context, reference, run->as);
    return known->pick_same ? lumiv_none() : run_pick_value(reference);
}

/* What of run `node`'s class pick is read once a layout, in instance `context`: classes alike on every instance, or the
 * class value traced (trace_value()) where it reads the indexes and numbers alike on every instance, so an instance runs
 * its residual program. Not in a run of an item's reads each, nor what the held table keeps, nor under RUN_TRACE_MIN
 * instances where the paint `reads` state or the tick: a trace folding them costs more than it saves. */
/* @cost O(program x code + xnames + refs) per layout; none once the kind byte has it untraced */
static __attribute__((noinline)) void run_pick_open(ctx_t *context, const shapes_t *group, lumiv_t node, const shape_t *placed,
                                                    run_known_t *known, uint8_t reads)
{
    known->valued = true;
    const shapes_rep_t *run = &group->rep[placed->rep - 1];
    if (!known->painted || known->paint_kept || known->untraced || run->rbind || (run_instances(run) < RUN_TRACE_MIN && (reads >> 2 & 3u))
        || !context->in_repeat || lumiv_ok(context->repeat_binding)) return;
    lumiv_t pick = run_pick_classes(context, node, run, known);
    if (lumiv_ok(pick) && (known->trace || (known->trace = trace_new())))
        known->trace->pick = trace_value(known->trace, context, pick, repeat_total_of(context), true);
    known->picked = known->pick_same || (known->trace && known->trace->pick.size);
    known->untraced = !known->picked;
}

/* The text literal slot a class value's residual program gives as its number (number_of_int() of the slot), from its
 * bits: no float conversion; VALUE_TEXTS for none. */
static unsigned trace_slot_of(float number)
{
    uint32_t bits = float_bits(number);
    int shift = 150 - (int) (bits >> 23);   /* 127 + 23 less the exponent */
    if (!bits) return 0u;
    return shift > 0 && shift < 24 ? ((bits & 0x7FFFFFu) | 0x800000u) >> shift : VALUE_TEXTS;
}

/* class_picks() of run instance `node` where `known` has them (`picked`): read once where its classes are alike on every
 * instance, or once for each text literal its class value's trace picks, the rest as the first read. */
/* @cost O(program) per instance; as trace_result; bounded: class_picks() once a literal */
static uint16_t run_picks(ctx_t *context, lumiv_t node, run_known_t *known)
{
    if (known->pick_same) {
        if (!known->same_read) known->same = class_picks(context, node), known->same_read = true;
        return known->same;
    }
    struct index_trace *trace = known->trace;
    unsigned slot = trace_slot_of(trace_result(trace, trace->pick, number_of_int((int32_t) context->outer_i), repeat_i_of(context)));
    if (slot >= VALUE_TEXTS) return class_picks(context, node);
    if (!(trace->picks_known >> slot & 1u)) {
        trace->picks[slot] = class_picks(context, node);
        trace->picks_known |= (uint16_t) (1u << slot);
    }
    return trace->picks[slot];
}

/* class_picks() of `node`, from the resolution a size read already made in this instance if it did; what it read is
 * then not traced again, so only a build, which traces nothing, reads it so. */
/* @cost O(cls) per call, as class_picks(); bounded: none when the size read resolved it */
static uint16_t held_picks(ctx_t *context, lumiv_t node)
{
    return classes_held(context, node) ? context->cls_picks : class_picks(context, node);
}

/* Whether `placed` paints as the `held` table's paint for `picks`: the record's that shape_load()
 * gave, resolved with them (`known`'s record_picks), or a look `held` keeps resolved with them. */
/* @cost O(looks) per instance; looks <= RUN_LOOKS */
static bool run_look_held(ctx_t *context, lumiv_t node, shape_t *placed, const run_known_t *known, const shapes_run_t *held, uint16_t picks)
{
    if (!held || !known || !picks) return false;
    bool found = picks == known->record_picks;
    const shapes_look_t *looks = (held->varies & RV_PAINT) ? (const shapes_look_t *) run_part(held, PART_LOOKS) : NULL;
    for (uint8_t look = 0; !found && looks && look < run_looks(held); look++) {
        if (looks[look].paint.picks != picks) continue;
        run_look_apply(placed, &looks[look]);
        found = true;
    }
    if (found) classes_took(context, node, picks);
    return found;
}

/* `placed`'s paint as its class's conditions take it in this instance: held_picks()'s, a run's as run_picks() has it;
 * the `held` table's where it resolved them, as an expanded record keeps its picks. */
/* @cost O(cls) per instance; as class_picks(); bounded: none when the size read resolved it or `known` holds it */
static void run_instance_paint(ctx_t *context, const shapes_t *group, lumiv_t node, shape_t *placed, run_known_t *known,
                               const shapes_run_t *held)
{
    uint16_t picks = classes_held(context, node) ? context->cls_picks : known && known->picked ? run_picks(context, node, known) : class_picks(context, node);
    if (!run_look_held(context, node, placed, known, held, picks)) shape_paint_looked(context, (shapes_t *) group, node, placed, picks);
    placed->paint.picks = context->cls_picks == picks && !(placed->paint_dyn & READ_TICK) ? picks : 0u;   /* a tick paint is not its picks' */
}

/* Whether `known`'s trace puts instance `placed`'s points (run_trace_points()), tried while it may: none once refused. */
/* @cost O(coords x program) per instance; as run_trace_points */
LUMIV_INLINE bool run_points_traced(const shapes_t *group, ctx_t *context, shape_t *placed, const point_runs_t *runs, run_known_t *known)
{
    return known && !known->share && (known->trace || !known->traced) && run_trace_points(group, context, placed, runs, known);
}

/* Instance `placed` of a run whose template's points read: the template's floats copied onto the stack line (room for
 * RUN_PIXEL_POINTS, shape_records_points()), then every run evaluated in the instance at its box and projected, as
 * shape_eval() evaluates an instance's own record. Runs that `known` shares are evaluated at the first instance of a box
 * size; the rest take its floats and only turn and project them. */
/* @cost O(ptx x instr) per instance; as line_pt_expr_apply */
static void run_instance_points(const shapes_t *group, ctx_t *context, shape_t *placed, const point_runs_t *runs, run_known_t *known)
{
    line_draw_t *line = SHAPE_LINE(placed->ld);
    float *own = (float *) (line->pt + line->n_alloc);
    int32_t w = placed->box.x2 - placed->box.x1 + 1, h = placed->box.y2 - placed->box.y1 + 1;
    bool shared = known && known->share && known->shared_w == w && known->shared_h == h;
    memmove(own, shared ? known->shared : line_src(line), 2u * line->n * sizeof *own);
    line->kept.none = NULL;   /* line_src() is now `own` */
    line->kept.pairs = NULL;
    line->pt_expr = (line_pt_expr_t *) runs->run;   /* read, never released: the stack line is not freed */
    bool traced = !shared && run_points_traced(group, context, placed, runs, known);
    line->n_pt_expr = shared || traced ? 0u : runs->count;   /* shared or traced: shape_points() turns and projects */
    shape_points(context, placed);
    if (shared || !known || !known->share || known->shared_w >= 0) return;
    memcpy(known->shared, own, 2u * line->n * sizeof *own);
    known->shared_w = w;
    known->shared_h = h;
}

/* Instance `instance`'s turn, `placed`'s, except what `known` has. */
/* @cost O(instr) per instance; bounded: one expression */
static void run_instance_turn(ctx_t *context, const shape_st_t *record, shape_t *placed, lumiv_t node, uint32_t instance, const run_known_t *known)
{
    if (!SHAPE_LINE(placed->ld) || SHAPE_LINE(placed->ld)->n < 2) return;
    lumiv_t turn = lumiv_get(node, LUMIK_ROTATE);
    if (!lumiv_ok(turn)) return;
    if (known && instance && known->turn == TURN_LINEAR) SHAPE_LINE(placed->ld)->rot = record->l.rot + (float) instance * known->step;
    else if (!known || !instance || known->turn != TURN_SAME) SHAPE_LINE(placed->ld)->rot = (float) rotate_value(context, turn, placed->i, placed->total, NULL);
}

/* `placed`'s paint in instance `instance`: the `held` table's where what moved reaches no paint (`known`'s paint_kept),
 * else read where its class holds a condition. */
/* @cost O(cls) per instance; as class_picks() */
static void run_instance_look(ctx_t *context, const shapes_t *group, lumiv_t node, shape_t *placed, run_known_t *known,
                              const shapes_run_t *held, uint32_t instance)
{
    if (held && known && known->paint_kept) {
        const shapes_look_t *look = run_look_at(held, instance);
        if (look) run_look_apply(placed, look);   /* else the record's, which shape_load() gave */
    } else if (known ? known->painted : class_is_conditional(lumiv_get(node, LUMIK_CLASS), 0)) {
        run_instance_paint(context, group, node, placed, known, held);
    }
}

/* Instance `instance`, `placed` and in its scope, read for its box and turn, except what `known` has, and its points where
 * its template's read (a hidden one past the first reads none). `held`: the run's table while its box holds still, its
 * place and size kept. */
/* @cost O(instr + ptx x instr) per instance; bounded: two expressions and a line's point runs */
static void run_instance_read(ctx_t *context, const shapes_t *group, const shape_st_t *record, shape_t *placed, lumiv_t node,
                              uint32_t instance, run_known_t *known, const shapes_run_t *held)
{
    if (held) run_box(held, record, instance, &placed->box);
    else if (!known || !known->box || !instance) shape_box(context, group, node, placed, false, false);
    run_instance_look(context, group, node, placed, known, held, instance);
    const point_runs_t *runs = known ? known->runs : SHAPE_LINE(placed->ld) ? record_point_runs(group, record) : NULL;
    if (runs && !(placed->hidden && instance)) {
        shape_turn_read(context, node, placed);   /* as rotate_value() reads it, before its points */
        run_instance_points(group, context, placed, runs, known);
    }
    else run_instance_turn(context, record, placed, node, instance, known);
}

/* Whether text instance `instance`, `placed`, is hidden past the first in a run that is not still: nothing of it is read
 * (text, size or place), since it draws nothing and a change that shows it tabulates the run whole again; a still run
 * keeps its table's texts and places on a patch (run_update()), so its hidden instances are read. */
static inline bool run_unplaced(const shape_st_t *record, const shape_t *placed, uint32_t instance)
{
    return placed->hidden && instance && st_text(record) && !(record->c.bits & ST_STILL);
}

/* @cost O(hosts + depth) per call; as group_text_font */
/* @lv-obj-del FH1 shape_text_font.arm: lv_obj_get_style_text_font -> none */
static inline const lv_font_t *shape_text_font(const shapes_t *group, uint16_t role)
{
    return role ? font_role_v(role) : group_text_font(group);
}

/* Instance `placed` of a text run, in its scope: its text into `text` (LUMILANG_TEXT_MAX bytes, a scratch of its own where
 * NULL) and its box, the text's size centred on its `at`, as shape_text_read() and shape_text_place() make a record's;
 * with `texts`, the text and size that table keeps. Before the group's first layout the box is the size alone, as
 * shape_text_init() leaves a record's. A hidden one past the first reads neither (run_unplaced()): its table notes it
 * on the run's step. */
/* @cost O(bytes + at) per instance; as text_read */
static __attribute__((noinline)) void run_instance_text(ctx_t *context, const shapes_t *group, const shape_st_t *record, shape_t *placed, lumiv_t node, char *text,
                                                       uint32_t instance, const shapes_run_t *texts)
{
    if (run_unplaced(record, placed, instance)) return;
    lv_point_t size = { 0, 0 };
    if (texts) {
        area16_t kept;
        run_box(texts, record, instance, &kept);   /* instance 0's size is the record's: its text is kept */
        size = (lv_point_t) { kept.x2 - kept.x1 + 1, kept.y2 - kept.y1 + 1 };
    } else {
        char own[LUMILANG_TEXT_MAX];
        if (!text) text = own;
        lumiv_t value = P(context, node, LUMIK_TEXT);
        const char *shown = lumiv_ok(value) ? node_text(context, LUMIVV_LABEL, value, text, LUMILANG_TEXT_MAX, NULL) : NULL;
        size_t length = shown ? strnlen(shown, UINT8_MAX) : 0u;
        if (shown != text) memmove(text, shown ? shown : "", length);
        text[length] = '\0';
        /* @lv-obj-del D1b run_instance_text.arm: lv_obj_get_style_text_letter_space lv_obj_get_style_text_line_space -> lv_text_get_size */
        lv_text_get_size(&size, text, shape_text_font(group, record->t.role), 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    }
    if (group->layout_width < 0) placed->box = (area16_t) { 0, 0, (int16_t) (size.x - 1), (int16_t) (size.y - 1) };
    else shape_at_box(context, group, node, size.x, size.y, placed->i, placed->total, &placed->box);
}

/* Whether `held` keeps all of an instance's box part: a run with no points of its own, or none that what moved reaches. */
static inline bool run_held_whole(const shapes_run_t *held, const run_known_t *known)
{
    return held && (!known || !known->runs || known->points_kept);
}

/* Instance `instance`, `placed`, from the `held` table: its place, size, turn and pixels kept, its paint as
 * run_instance_look() takes it. */
/* @cost O(pts + cls) per instance; pts <= RUN_PIXEL_POINTS, as run_instance_look */
static void run_instance_kept(ctx_t *context, const shapes_t *group, const shape_st_t *record, shape_t *placed, lumiv_t node,
                              run_known_t *known, const shapes_run_t *held, uint32_t instance)
{
    run_box(held, record, instance, &placed->box);
    if (SHAPE_LINE(placed->ld)) SHAPE_LINE(placed->ld)->rot = run_turn(held, record, instance);
    if (SHAPE_LINE(placed->ld) && (held->varies & RV_PIXELS)) run_pixels_load(held, SHAPE_LINE(placed->ld), instance);
    run_instance_look(context, group, node, placed, known, held, instance);
}

/* repeat_scope_swap() for a run's instance `placed`, inlined: two calls fewer an instance of every tabulate. */
LUMIV_INLINE repeat_scope_t run_scope_enter(ctx_t *context, const shapes_t *group, const shape_t *placed)
{
    repeat_scope_t was = { context->in_repeat, context->repeat_i, context->repeat_total, context->repeat_binding };
    context->in_repeat = placed->total > 0;
    context->repeat_i = placed->i;
    context->repeat_total = placed->total;
    context->repeat_binding = lumiv_at_scope(group->doc, placed->rbind, group->scope);
    return was;
}

/* The caller's repeat scope put back after run_scope_enter(). */
LUMIV_INLINE void run_scope_leave(ctx_t *context, const repeat_scope_t *was)
{
    context->in_repeat = was->in, context->repeat_i = was->i, context->repeat_total = was->total, context->repeat_binding = was->binding;
}

/* The first read of a run's hiding `hidden` with `values`: folded, its entry kept, or read as written from here on. */
/* @cost O(values + program) per layout; as run_value, else as truthy */
static __attribute__((noinline)) bool run_hidden_open(ctx_t *context, lumiv_t hidden, run_known_t *known, run_values_t *values)
{
    float number;
    if (run_value(values, context, hidden, repeat_i_of(context), &number)) return values->hiding = values->last, number_nonzero(number);
    known->values = NULL;   /* the hiding does not fold */
    return truthy(context, hidden);
}

/* truthy() of instance `node`'s hiding, folded where the run's values give it; `known` keeps the hiding once found, a key
 * lookup costing more than the read. */
/* @cost O(instr) per instance; as trace_result, else as truthy */
static bool run_hidden_read(ctx_t *context, lumiv_t node, run_known_t *known)
{
    lumiv_t hidden = known && lumiv_ok(known->hidden) ? known->hidden : lumiv_get(node, LUMIK_HIDDEN);
    if (!lumiv_ok(hidden)) return false;
    run_values_t *values = known ? known->values : NULL;
    if (known) known->hidden = hidden;
    if (values && values->hiding) {   /* as truthy() reads it, without its steps */
        return number_nonzero(trace_result(known->trace, values->hiding->program, run_values_outer(values, context), repeat_i_of(context)));
    }
    return values ? run_hidden_open(context, hidden, known, values) : truthy(context, hidden);
}

/* Instance `placed`'s hiding, the first instance opening the run's class pick (run_pick_open()): the `held` table's where
 * `known` keeps it, else read, else the record's. */
/* @cost O(instr) per instance; as truthy; bounded: run_pick_open() runs once a layout, at the first instance */
LUMIV_INLINE void run_instance_hidden(ctx_t *context, const shapes_t *group, const shape_st_t *record, shape_t *placed, lumiv_t node,
                                   uint32_t instance, run_known_t *known, const shapes_run_t *held)
{
    bool kept = known && known->kept;
    if (!kept && known && known->hide && instance) return;   /* alike: instance 0's */
    if (!instance && known && !known->valued) run_pick_open(context, group, node, placed, known, record->reads);
    placed->hidden = kept ? run_hidden(held, instance) : run_hidden_read(context, node, known);
}

/* What a run's table keeps of instance `instance`: its hiding, box and turn as shape_eval() reads them, and its pixels;
 * with `held`, the table the run had while its box holds still: its place and size, and where `known` keeps them its
 * turn, pixels and paint, so only what moved is read. */
/* @cost O(instr) per instance; bounded: three expressions and a line's point runs */
static shape_t *run_instance_table(ctx_t *context, shapes_t *group, uint16_t shape, uint32_t instance, shape_t *view,
                                   shape_ld_t *line, const shapes_run_t *held, run_known_t *known)
{
    shape_t *placed = run_open(context, group, shape, instance, view, line);
    const shape_st_t *record = &group->st[group->ord[shape]];
    lumiv_t node = lumiv_at_scope(group->doc, placed->node, group->scope);
    repeat_scope_t scope = run_scope_enter(context, group, placed);
    run_instance_hidden(context, group, record, placed, node, instance, known, held);
    if (run_held_whole(held, known)) {   /* no points of its own read: place, turn and pixels kept */
        run_instance_kept(context, group, record, placed, node, known, held, instance);
    } else if (st_text(record)) {   /* a text: its text and its box the text's size on `at`, no paint or turn of its own */
        run_instance_text(context, group, record, placed, node, known ? known->text : NULL, instance, known ? known->texts : NULL);
    } else {
        run_instance_read(context, group, record, placed, node, instance, known, held);
    }
    run_scope_leave(context, &scope);
    return placed;
}

/* Whether `v`, a flag, is an `expr` and nothing else, reading only the indexes: truthy() is its value, not 0. Sets
 * `known`'s code if so. */
/* @cost O(keys + instr) per call; bounded: a node's keys */
static bool run_flag(const ctx_t *context, lumiv_t value, uint16_t as, run_known_t *known)
{
    if (!lumiv_is_expr_binding(value) || state_binding(value) || lumiv_eased(value)) return false;
    run_class(context, value, as, known);
    return known->flag != NULL;
}

/* Instance `instance` of `run`, hidden by the code `known` holds, run with its indexes: truthy()'s answer. */
/* @cost O(instr) per instance; instr <= 64 */
static bool run_flag_at(const shapes_rep_t *run, const run_known_t *known, uint32_t instance)
{
    bool nested = RUN_KIND(run->run) == RUN_NESTED;
    float outer = (float) (nested ? instance / run->total : instance), named[VALUE_KEYS];
    for (uint8_t at = 0; at < known->flag->n_names; at++) named[at] = known->index >> at & 1u ? outer : (float) run->ot;
    return number_nonzero(value_run_named(known->flag, (int32_t) (nested ? instance % run->total : instance), run->total, 0, named));
}

/* A class's test: `style`, named in a condition's branch if `branch`. */
typedef bool class_test_fn(ctx_t *context, lumiv_t style, bool branch);

typedef struct { ctx_t *c; lumiv_t v; class_test_fn *test; bool any; } class_any_t;

/* One name a class value can give, tested as a branch. */
/* @cost O(1) per name; bounded: class_by_name is indexed */
static bool class_any_name(void *user, const char *name, unsigned len)
{
    class_any_t *a = user;
    a->any = a->any || (len && a->test(a->c, class_by_name(a->c, a->v, name, len), true));
    return true;
}

/* Whether `test` holds for a class `ref` names, each name a value can give included. */
/* @cost O(refs) per class reference; refs <= LUMILANG_NODE_CLASSES (8), depth <= 8, a value's texts <= VALUE_TEXTS (12); bounded: class_get is indexed */
static bool class_any(ctx_t *context, lumiv_t reference, bool branch, int depth, class_test_fn *test)
{
    if (depth > LUMILANG_NODE_CLASSES) return false;
    if (lumiv_is_str(reference)) return test(context, class_named(context, reference), branch);
    if (value_is(reference)) {   /* each name the value can give, as a branch; one it cannot list may be any @req FMT-29 */
        class_any_t a = { context, reference, test, false };
        return !value_names_each(context, reference, class_any_name, &a) || a.any;
    }
    LUMIV_FOREACH(item, lumiv_is_arr(reference) ? reference : lumiv_none()) if (class_any(context, item, branch, depth + 1, test)) return true;
    return false;
}

static bool style_sizes_branch(ctx_t *context, lumiv_t style, bool branch)
{
    return branch && (lumiv_ok(patched(context, style, LUMIK_WIDTH)) || lumiv_ok(patched(context, style, LUMIK_HEIGHT)));
}

/* Whether a class a condition swaps in states a size, so the shape's box moves with it. */
/* @cost O(refs) per class reference; as class_any */
static bool swaps_size(ctx_t *context, lumiv_t reference) { return class_any(context, reference, false, 0, style_sizes_branch); }

/* A stroke a record's 8-bit width cannot hold (shape_keep()). */
/* @cost O(program) per call; a length may be a value string, one program of <= 64 instructions */
static bool style_strokes_wide(ctx_t *context, lumiv_t style, bool branch)
{
    (void) branch;
    lumiv_t width = patched(context, style, LUMIK_STROKE_WIDTH);
    /* a value string (a component's param) is read in its scope; anything else is counted where it is drawn */
    int32_t pixels = lumiv_ok(width) ? length_of(lumiv_is_expr_binding(width) ? context : NULL, width, LUMIK_STROKE_WIDTH, "style", 0) : 0;
    return pixels < 0 || pixels > UINT8_MAX;
}

/* Whether a paint `node` may resolve to, in any branch of its classes or its own style, strokes past a record's width. */
/* @cost O(refs) per node; as class_any */
static bool strokes_wide(ctx_t *context, lumiv_t node)
{
    return style_strokes_wide(context, lumiv_get(node, LUMIK_STYLE), false) || class_any(context, lumiv_get(node, LUMIK_CLASS), false, 0, style_strokes_wide);
}

/* Whether the box of `node` in run `run` is the same on each instance: no `when`, no class a condition swaps, and an
 * `at` and sides that read nothing of the index. */
/* @cost O(keys x instr) per call; bounded: a node's keys */
static bool run_known_box(ctx_t *context, lumiv_t node, const shapes_rep_t *run)
{
    return !lumiv_ok(lumiv_get(node, LUMIK_WHEN)) && !swaps_size(context, lumiv_get(node, LUMIK_CLASS)) && run_same(context, lumiv_get(node, LUMIK_AT), run->as)
        && run_same(context, shape_size(context, node, LUMIK_WIDTH), run->as) && run_same(context, shape_size(context, node, LUMIK_HEIGHT), run->as);
}

/* Run `shape` classified from its document: what its instances take alike or by a line. */
/* @cost O(keys x instr) per run, once; bounded: a node's keys, three values */
static void run_classify(ctx_t *context, shapes_t *group, uint16_t shape, run_known_t *known, shape_t *view, shape_ld_t *line)
{
    shape_t *placed = run_open(context, group, shape, 0, view, line);
    const shapes_rep_t *run = &group->rep[placed->rep - 1];
    lumiv_t node = lumiv_at_scope(group->doc, placed->node, group->scope);
    repeat_scope_t scope = { placed->total > 0, placed->i, placed->total, lumiv_at_scope(group->doc, placed->rbind, group->scope) };
    repeat_scope_swap(context, &scope);
    lumiv_t hid = lumiv_get(node, LUMIK_HIDDEN);
    known->hide = run_same(context, hid, run->as);
    known->box = !known->text && run_known_box(context, node, run);   /* a text's box is its text's size */
    repeat_scope_swap(context, &scope);
    lumiv_t turn = lumiv_get(node, LUMIK_ROTATE);
    known->turn = !SHAPE_LINE(placed->ld) || !lumiv_ok(turn) || run_same(context, turn, run->as) ? TURN_SAME : TURN_EACH;   /* a box does not turn */
    if (known->turn == TURN_EACH && !state_binding(turn) && !lumiv_eased(turn) && run_class(context, turn, run->as, NULL) == VALUE_LINEAR)
        known->turn = TURN_LINEAR;
    if (!known->hide) run_flag(context, hid, run->as, known);   /* last: the code is kept to the end */
}

/* run_known_t's classification as the table byte: set when decided, then the box, hiding, flag, turn and untraced. */
static uint8_t run_kind(const run_known_t *known, bool box)
{
    return (uint8_t) (1u | box << 1 | known->hide << 2 | (known->flag != NULL) << 3 | known->turn << 4 | known->untraced << 6);
}

/* What run `shape` takes alike on its instances, from the document once and then from `was`, its table; a run of one
 * instance takes none alike, one with a `binding` of its own only an unbound hiding. A turn by a line reads instances 1
 * and `far` unless `was` has its step. */
/* @cost O(keys x instr) per layout, once; a patch reads the table's byte, and a line's two instances */
static void run_known(ctx_t *context, shapes_t *group, uint16_t shape, uint32_t count, run_known_t *known, shape_t *view,
                      shape_ld_t *line, const shapes_run_t *was)
{
    const shape_st_t *record = &group->st[group->ord[shape]];
    const shapes_rep_t *run = record_run(group, record);
    if (count < 2) return;
    if (run->rbind) {
        lumiv_t hidden = lumiv_get(lumiv_at_scope(group->doc, record->node, group->scope), LUMIK_HIDDEN);
        known->hide = !lumiv_is_bound(hidden) && !lumiv_is_arr(hidden);
        return;
    }
    if (!(was->kind & 1u)) {
        run_classify(context, group, shape, known, view, line);
    } else {
        known->box = was->kind >> 1 & 1u;
        known->hide = was->kind >> 2 & 1u;
        known->turn = was->kind >> 4 & 3u;
        if (was->kind >> 3 & 1u) run_flag(context, lumiv_get(lumiv_at_scope(group->doc, record->node, group->scope), LUMIK_HIDDEN), run->as, known);
        known->cached = true;
    }
    if (known->turn != TURN_LINEAR) return;
    run_known_t probe = { .box = true, .hide = true, .valued = true };   /* only the turn of an instance is read */
    known->step = was->turn_step;
    if (known->cached) return;
    known->one = run_instance_table(context, group, shape, 1, view, line, NULL, &probe)->ld->rot;
    if (RUN_KIND(run->run) == RUN_NESTED && run->total > 1 && run->ot > 1)
        known->far = run_instance_table(context, group, shape, run->total, view, line, NULL, &probe)->ld->rot;
}

/* Instance 0, `placed`, read: the picks its paint was resolved with; a box the record clamps is read for each
 * instance; a turn by a line has its step, if the second outer index agrees; what then is left to read is only a
 * hiding that is alike or one expression. */
static void run_known_settle(run_known_t *known, const shapes_rep_t *run, const shape_t *placed)
{
    float turned = SHAPE_LINE(placed->ld) ? SHAPE_LINE(placed->ld)->rot : 0.0f;
    if (!known->paint_kept) known->record_picks = placed->paint.picks;   /* else the held table's, as its paint */
    known->box &= !box_clamped(&placed->box);
    if (known->turn == TURN_LINEAR && !known->cached) {
        known->step = known->one - turned;
        if (RUN_KIND(run->run) == RUN_NESTED && run->total > 1 && run->ot > 1 && known->far != turned + (float) run->total * known->step)
            known->turn = TURN_EACH;
    }
    known->fast = known->box && known->turn != TURN_EACH && (known->hide || known->flag) && !known->runs;   /* points: each its own */
}

/* Instance `instance` of a `fast` run over instance 0's `placed`: its hiding and turn, nothing else varies. */
/* @cost O(instr) per instance; bounded: one expression */
static void run_instance_fast(const shapes_rep_t *run, const run_known_t *known, const shape_st_t *record,
                              shape_t *placed, uint32_t instance)
{
    if (known->flag) placed->hidden = run_flag_at(run, known, instance);
    if (SHAPE_LINE(placed->ld) && known->turn == TURN_LINEAR) SHAPE_LINE(placed->ld)->rot = record->l.rot + (float) instance * known->step;
}

/* Instance `instance` of run `shape`, placed from its template in `context`: read with its indexes, and its pixels. */
/* @cost O(pts + instr) per instance; bounded: three expressions and one projection */
static shape_t *run_instance(ctx_t *context, const shapes_t *group, uint16_t shape, uint32_t instance, shape_t *view,
                             shape_ld_t *line)
{
    shape_t *placed = run_instance_table(context, (shapes_t *) group, shape, instance, view, line, NULL, NULL);
    shape_place(placed);
    return placed;
}

/* What run_tabulate() reads per instance: places against the record, turns, hidden bits; which of them step evenly. */
typedef struct {
    int16_t *place, *size;
    float *turn;
    uint32_t *hide;
    uint8_t *paint;
    shapes_look_t looks[RUN_LOOKS];
    uint8_t look_count;
    bool even, turns, hides, sizes, paints;
    char *texts;                /* a text run's: each instance's start (uint16), then the texts, as the table keeps them */
    uint32_t used, room;        /* the texts' bytes after the starts, and what `texts` holds of them */
    int16_t *pixels;            /* RV_PIXELS: `points` pixels an instance, as the table keeps them; NULL: none */
    uint8_t points;
    bool unplaced;              /* a text run whose hidden instances past the first are read for nothing (run_unplaced()) */
    bool period_find;           /* RV_PAINT read at a layout alone (no state or tick): its period searched */
    uint8_t period;             /* else the period its paints keep: a held table's, where they are its (paint_kept) */
} run_read_t;

/* Whether an instance's offsets fit int16, and an unplaced one's box, which run_box() rebuilds from them, too. */
static bool run_offsets_fit(const shape_st_t *record, bool unplaced, int32_t dx, int32_t dy, int32_t wider, int32_t taller)
{
    if (dx != (int16_t) dx || dy != (int16_t) dy || wider != (int16_t) wider || taller != (int16_t) taller) return false;
    return !unplaced || fits16_area(&(lv_area_t) { record->x1 + dx, record->y1 + dy, record->x2 + dx, record->y2 + dy });
}

/* Instance `instance`, `placed`, noted in `read` against `record`, instance 1 setting `made`'s steps; false where its
 * box's size is not the record's or its place leaves int16. */
static bool run_read(const shape_st_t *record, const shape_t *placed, uint32_t instance, shapes_run_t *made, run_read_t *read)
{
    bool unplaced = run_unplaced(record, placed, instance);   /* on the step, the record's size */
    int32_t dx = unplaced ? (int32_t) instance * made->step_x : placed->box.x1 - record->x1;
    int32_t dy = unplaced ? (int32_t) instance * made->step_y : placed->box.y1 - record->y1;
    float base = SHAPE_LINE(placed->ld) ? record->l.rot : 0.0f, turn = SHAPE_LINE(placed->ld) ? SHAPE_LINE(placed->ld)->rot : 0.0f;
    if (instance == 1) *made = (shapes_run_t) { .step_x = (int16_t) dx, .step_y = (int16_t) dy, .turn_step = turn - base };
    int32_t wider = unplaced ? 0 : placed->box.x2 - placed->box.x1 - (record->x2 - record->x1);
    int32_t taller = unplaced ? 0 : placed->box.y2 - placed->box.y1 - (record->y2 - record->y1);
    if (!run_offsets_fit(record, unplaced, dx, dy, wider, taller)) return false;
    read->even &= dx == (int32_t) instance * made->step_x && dy == (int32_t) instance * made->step_y;
    read->turns &= turn == base + (float) instance * made->turn_step;
    read->place[2u * instance] = (int16_t) dx;
    read->place[2u * instance + 1u] = (int16_t) dy;
    read->size[2u * instance] = (int16_t) wider;
    read->size[2u * instance + 1u] = (int16_t) taller;
    read->sizes |= wider || taller;
    read->turn[instance] = turn;
    read->hide[instance / 32u] |= (uint32_t) placed->hidden << (instance % 32u);
    read->hides |= placed->hidden;
    return true;
}

/* run_read() of an instance of a `fast` run: its place is the record's and its turn the line known, so only its
 * hiding is noted; instance 1 sets `made`'s steps. */
static bool run_read_fast(const run_known_t *known, const shape_t *placed, uint32_t instance, shapes_run_t *made, run_read_t *read)
{
    if (instance == 1) *made = (shapes_run_t) { .turn_step = known->turn == TURN_LINEAR ? known->step : 0.0f };
    read->hide[instance / 32u] |= (uint32_t) placed->hidden << (instance % 32u);
    read->hides |= placed->hidden;
    return true;
}

/* `bytes` of a section the table keeps, none if `kept` is false (or a flag of it, as the same test). */
static inline size_t run_section(size_t kept, size_t bytes)
{
    return kept ? bytes : 0u;
}

/* A text run's places, sizes and text starts in `read` cut to instance 0 and the shown, those of the hidden ones past
 * the first holding only what they were read with; how many are left, or `count` where none is hidden or the run reads them. */
/* @cost O(instances) per layout; instances <= RUN_TEXTS_MAX */
static uint32_t run_shown_cut(run_read_t *read, uint32_t count)
{
    if (!read->unplaced || !read->texts || !read->hides) return count;
    uint32_t kept = 1;
    uint16_t *starts = (uint16_t *) read->texts;
    for (uint32_t instance = 1; instance < count; instance++) {
        if (run_bit(read->hide, instance)) continue;
        if (kept != instance) {
            read->place[2u * kept] = read->place[2u * instance], read->place[2u * kept + 1u] = read->place[2u * instance + 1u];
            read->size[2u * kept] = read->size[2u * instance], read->size[2u * kept + 1u] = read->size[2u * instance + 1u];
            starts[kept] = starts[instance];
        }
        kept++;
    }
    memmove(starts + kept, starts + count, read->used);
    return kept;
}

/* `read`'s pixels' origin, x then y, from which each of them is within a byte, as `origin` holds it; false if they
 * span more than that (`origin` x PIXELS_WIDE). */
/* @cost O(instances x pts) per layout; instances <= 255, pts <= RUN_PIXEL_POINTS */
static bool run_pixels_near(const run_read_t *read, uint32_t count, int16_t origin[2])
{
    int32_t low[2] = { INT16_MAX, INT16_MAX }, high[2] = { INT16_MIN, INT16_MIN };
    for (uint32_t at = 0; at < count * 2u * read->points; at++) {
        low[at & 1u] = LV_MIN(low[at & 1u], read->pixels[at]);
        high[at & 1u] = LV_MAX(high[at & 1u], read->pixels[at]);
    }
    bool near = high[0] - low[0] <= UINT8_MAX && high[1] - low[1] <= UINT8_MAX && low[0] != PIXELS_WIDE;
    origin[0] = near ? (int16_t) low[0] : PIXELS_WIDE;
    origin[1] = (int16_t) low[1];
    return near;
}

/* `read`'s pixels written at `to` as run_pixels_head() reads them, from `origin` (run_pixels_near()). */
/* @cost O(instances x pts) per layout; as run_pixels_near */
static void run_pixels_put(char *to, const run_read_t *read, uint32_t count, const int16_t origin[2])
{
    memcpy(to, origin, 2u * sizeof(int16_t));
    uint32_t values = count * 2u * read->points;
    if (origin[0] == PIXELS_WIDE) {
        memcpy(to + 2u * sizeof(int16_t), read->pixels, values * sizeof(int16_t));
        return;
    }
    for (uint32_t at = 0; at < values; at++) ((uint8_t *) to)[2u * sizeof(int16_t) + at] = (uint8_t) (read->pixels[at] - origin[at & 1u]);
}

#define RUN_PERIOD_MAX 32u   /* the longest period of paints a table keeps once */

/* The fewest instances, under `count` and at most RUN_PERIOD_MAX, after which `paint`'s indexes repeat; 0 if none. */
/* @cost O(instances x RUN_PERIOD_MAX) per layout; instances <= 255; bounded: a period is dropped at its first mismatch */
static uint8_t run_paint_period(const uint8_t *paint, uint32_t count)
{
    for (uint32_t period = 1; period < count && period <= RUN_PERIOD_MAX; period++) {
        uint32_t instance = period;
        while (instance < count && paint[instance] == paint[instance - period]) instance++;
        if (instance == count) return (uint8_t) period;
    }
    return 0;
}

/* The bytes `read`'s paint indexes take, `made`'s period set where they repeat: searched (run_paint_period()) where the
 * paints are read at a layout alone, else the one `read` was given. */
/* @cost O(instances x RUN_PERIOD_MAX) per layout; as run_paint_period */
static size_t run_paints_kept(const run_read_t *read, uint32_t count, shapes_run_t *made)
{
    made->period = !read->paints ? 0u : read->period_find ? run_paint_period(read->paint, count) : read->period;
    return run_section(read->paints, made->period ? made->period : count);
}

/* The bytes `read`'s pixels take as run_pixels_put() writes them from `origin`, which run_pixels_near() sets; 0: none. */
/* @cost O(instances x pts) per layout; as run_pixels_near */
static size_t run_pixels_bytes(const run_read_t *read, uint32_t count, int16_t origin[2])
{
    if (!read->pixels) return 0u;
    bool near = run_pixels_near(read, count, origin);
    return 2u * sizeof(int16_t) + count * 2u * read->points * (near ? 1u : sizeof(int16_t));
}

/* What a table's RUN_HEADER_SHOWN byte holds for `kept` instances of `count`: 0 where all are. */
static inline char run_shown_byte(uint32_t kept, uint32_t count) { return (char) (kept < count ? kept : 0u); }

/* What `read` (in block `per`) holds that does not step, packed to the block's front and cut to it, into `made`; false
 * without memory, `per` freed. */
/* @cost O(instances x RUN_PERIOD_MAX) per layout; as run_shown_cut and run_paint_period */
static bool run_keep(char *per, uint32_t count, run_read_t *read, shapes_run_t *made)
{
    uint32_t kept = run_shown_cut(read, count);
    size_t places = run_section(!read->even, kept * 2u * sizeof(int16_t)), sizes = run_section(read->sizes, kept * 2u * sizeof(int16_t));
    size_t turns = run_section(!read->turns, count * sizeof(float)), hide = run_section(read->hides, run_words(count) * sizeof(uint32_t));
    size_t paint = run_paints_kept(read, count, made), front = places + sizes + turns + hide, total = front + paint;
    size_t texts = run_section(read->texts != NULL, kept * sizeof(uint16_t) + read->used);
    int16_t origin[2] = { PIXELS_WIDE, 0 };
    size_t pixels = run_pixels_bytes(read, count, origin);
    size_t tail = texts + pixels;   /* one or neither */
    memmove(per + places, read->size, sizes);
    memmove(per + places + sizes, read->turn, turns);
    memmove(per + places + sizes + turns, read->hide, hide);
    memmove(per + front, read->paint, paint);
    size_t header = run_headed(run_section(sizes, RV_SIZE) | run_section(turns, RV_TURN) | run_section(hide, RV_HIDE) | run_section(paint, RV_PAINT)
                               | run_section(texts, RV_TEXT) | run_section(pixels, RV_PIXELS)) ? RUN_HEADER : 0u;
    size_t looks_at = (total + 3u) & ~3u, text_at = looks_at + (paint ? read->look_count * sizeof(shapes_look_t) : 0u);
    total = (paint || tail ? text_at : total) + tail + header;
    if (total > UINT16_MAX) {   /* past what the parts' starts hold: read per frame */
        free(per);
        return false;
    }
    made->per = total ? lumilang_realloc(per, total) : NULL;
    if (!made->per) free(per);
    made->varies = (uint8_t) (run_section(places, RV_PLACE) | run_section(sizes, RV_SIZE) | run_section(turns, RV_TURN) | run_section(hide, RV_HIDE)
                              | run_section(paint, RV_PAINT) | run_section(texts, RV_TEXT) | run_section(pixels, RV_PIXELS));
    if (made->per && header) {
        char *at = made->per;
        uint16_t part[5] = { (uint16_t) (header + places), (uint16_t) (header + places + sizes), (uint16_t) (header + places + sizes + turns),
                             (uint16_t) (header + front), (uint16_t) (header + looks_at) };
        memmove(at + header, at, front + paint);
        memcpy(at, part, sizeof part);
        at[RUN_HEADER_LOOKS] = (char) (paint ? read->look_count : 0);
        at[RUN_HEADER_SHOWN] = run_shown_byte(kept, count);
        if (paint) memcpy(at + header + looks_at, read->looks, read->look_count * sizeof(shapes_look_t));
        if (texts) memcpy(at + header + text_at, read->texts, texts);
        if (pixels) run_pixels_put(at + header + text_at, read, count, origin);
    }
    return made->per || !total;
}

/* Whether `record`'s instances may paint differently: its class holds a condition. */
/* @cost O(refs) per run; as class_is_conditional */
static bool run_painted(const shapes_t *group, const shape_st_t *record)
{
    return class_is_conditional(lumiv_get(lumiv_at_scope(group->doc, record->node, group->scope), LUMIK_CLASS), 0);
}

/* Instance `instance`, `placed`, noted in `read` as a `fast` run's or any other's. */
static bool run_read_any(const shape_st_t *record, const run_known_t *known, const shape_t *placed, uint32_t instance, shapes_run_t *made,
                         run_read_t *read)
{
    return known->fast && instance ? run_read_fast(known, placed, instance, made, read) : run_read(record, placed, instance, made, read);
}

/* `placed`'s paint among `read`'s looks when the run `painted`, noted in its instance's byte; false where there are more than RUN_LOOKS. */
/* @cost O(looks) per instance; looks <= RUN_LOOKS */
static bool run_read_paint(run_read_t *read, bool painted, const shape_t *placed, uint32_t instance)
{
    if (!painted) return true;
    shapes_look_t look;
    run_look_make(&look, placed);
    uint8_t found = 0;
    while (found < read->look_count && !run_look_same(&look, &read->looks[found], SHAPE_LINE(placed->ld) != NULL)) found++;
    if (found == read->look_count) {
        if (found == RUN_LOOKS) return false;
        read->looks[read->look_count++] = look;
    }
    read->paint[instance] = found;
    read->paints |= found != 0;
    return true;
}

/* The start of instance `instance`'s text among `read`'s texts. */
static inline uint16_t *run_text_start(const run_read_t *read, uint32_t instance) { return (uint16_t *) read->texts + instance; }

/* Instance `instance`'s text, `known`'s scratch or the `held` table's, noted in `read`, an equal neighbour kept once; false
 * where the texts outgrow a table's 16-bit starts or memory is short. */
/* @cost O(bytes) per instance; bytes <= LUMILANG_TEXT_MAX */
static bool run_read_text(run_read_t *read, const run_known_t *known, const shapes_run_t *held, uint32_t count, uint32_t instance)
{
    const shapes_run_t *kept = held ? held : known->texts;
    const char *text = kept ? run_text_at(kept, count, instance) : known->text;
    char *arena = read->texts + count * sizeof(uint16_t);
    size_t length = strlen(text) + 1u;
    if (instance && !strcmp(text, arena + *run_text_start(read, instance - 1u))) {
        *run_text_start(read, instance) = *run_text_start(read, instance - 1u);
        return true;
    }
    if (count * sizeof(uint16_t) + read->used + length > UINT16_MAX) return false;
    if (read->used + length > read->room) {
        size_t grown = LV_MAX(2u * read->room, read->used + length + 32u);
        char *block = lumilang_realloc(read->texts, count * sizeof(uint16_t) + grown);
        if (!block) return false;
        read->texts = block;
        read->room = (uint32_t) grown;
        arena = block + count * sizeof(uint16_t);
    }
    memcpy(arena + read->used, text, length);
    *run_text_start(read, instance) = (uint16_t) read->used;
    read->used += (uint32_t) length;
    return true;
}

/* A text run's scratch for an instance's text and `read`'s texts, one start for each instance; false without memory. */
static bool run_text_open(const shape_st_t *record, run_read_t *read, run_known_t *known, uint32_t count)
{
    if (!st_text(record)) return true;
    known->text = lumilang_malloc(LUMILANG_TEXT_MAX);
    read->texts = lumilang_calloc(1, count * sizeof(uint16_t));
    return known->text && read->texts;
}

/* Instance `instance`'s pixels, `placed`'s, noted in `read`; false where one leaves int16. */
/* @cost O(pts) per instance; pts <= RUN_PIXEL_POINTS */
static bool run_read_pixels(run_read_t *read, const shape_t *placed, uint32_t instance)
{
    int16_t *kept = read->pixels + 2u * read->points * instance;
    for (uint8_t point = 0; point < read->points; point++) {
        lv_point_precise_t pixel = SHAPE_LINE(placed->ld)->pt[point];
        if (pixel.x < INT16_MIN || pixel.x > INT16_MAX || pixel.y < INT16_MIN || pixel.y > INT16_MAX) return false;
        kept[2u * point] = (int16_t) pixel.x;
        kept[2u * point + 1u] = (int16_t) pixel.y;
    }
    return true;
}

/* A run whose template's points read (`known`'s runs): `read`'s pixels, `points` an instance; false without memory. */
static bool run_pixels_open(const shape_st_t *record, run_read_t *read, const run_known_t *known, uint32_t count)
{
    if (!known->runs) return true;
    read->points = st_points(record);
    read->pixels = lumilang_calloc(1, count * 2u * read->points * sizeof(int16_t));
    return read->pixels != NULL;
}

/* Instance `instance`, `placed`, noted in `read` beyond its box: its paint, in a text run its text, in a run whose points
 * read its pixels. */
/* @cost O(looks + bytes + pts) per instance; looks <= RUN_LOOKS, bytes <= LUMILANG_TEXT_MAX, pts <= RUN_PIXEL_POINTS */
static bool run_read_more(run_read_t *read, const run_known_t *known, const shapes_run_t *held, uint32_t count, bool painted,
                          const shape_t *placed, uint32_t instance)
{
    return run_read_paint(read, painted, placed, instance) && (!read->texts || run_read_text(read, known, held, count, instance))
        && (!read->pixels || run_read_pixels(read, placed, instance));
}

/* Instance `instance`, `placed`, noted in `read` entire: its box, paint and text; false where the table is read per frame. */
/* @cost O(looks + bytes) per instance; as run_read_more */
static bool run_read_all(const shape_st_t *record, const run_known_t *known, const shapes_run_t *held, uint32_t count,
                         const shape_t *placed, uint32_t instance, shapes_run_t *made, run_read_t *read)
{
    return run_read_any(record, known, placed, instance, made, read)
        && run_read_more(read, known, held, count, known->painted, placed, instance);
}

/* Instance 0, `placed`, kept as the run's record: all of it but a text's, which is its paint and takes the box and hiding. */
static void run_record_keep(shape_st_t *record, const shape_t *placed)
{
    if (!st_text(record)) {
        shape_keep(record, placed, record->c.rep, record_kept_at(record));
        return;
    }
    record_box_take(record, placed->box);
    record->flags = (uint8_t) ((record->flags & ~ST_HIDDEN) | (placed->hidden ? ST_HIDDEN : 0));
}

/* What run_tabulate() knows of `record`'s run before an instance is read: its paint, its point runs, whether they are
 * shared, what the `held` table keeps where `due` (READ_*) reaches no part, and at a layout the texts and sizes `was`
 * keeps where they read no state. */
/* @cost O(refs + ptx x xnames) per run; as run_painted, run_points_shared */
static run_known_t run_known_open(const shapes_t *group, const shape_st_t *record, const shapes_run_t *held, uint8_t due,
                                  const shapes_run_t *was)
{
    bool texts = !held && st_text(record) && !record->reads && !(was->varies & RV_LOOSE);
    run_known_t known = { .painted = run_painted(group, record), .kept = held && !(record->reads & 3u),
                          .runs = record_point_runs(group, record), .points_kept = held && !(record->reads & due & 3u),
                          .paint_kept = held && !(record->reads >> 2 & due & 3u), .shared_w = -1, .texts = texts ? was : NULL,
                          .record_picks = held ? held->picks : 0u };
    known.share = known.runs && run_points_shared(group, record_run(group, record), known.runs);
    return known;
}

/* How `read`'s paint period is found: searched where the paints are read at a layout alone (no state or tick: a state
 * or tick paint is read again, so no period is kept), else the `held` table's where its paints are kept. */
static inline void run_read_period(run_read_t *read, const shape_st_t *record, const shapes_run_t *held, const run_known_t *known)
{
    read->period_find = !held && !(record->reads >> 2 & 3u);
    read->period = held && known->paint_kept ? held->period : 0u;
}

/* What a tabulate holds to its end, freed: only what it holds (most runs hold one block or none). */
/* @cost O(xnames) per layout; as value_free */
LUMIV_INLINE void run_tabulate_free(run_read_t *read, run_known_t *known)
{
    if (known->code.valid) value_free(&known->code);   /* the hiding's scratch code, where run_class() kept one */
    if (read->texts) free(read->texts);   /* a text run's */
    if (read->pixels) free(read->pixels);   /* a reading line run's */
    if (known->text) free(known->text);
    if (known->trace) free(known->trace);
}

/* What a tabulate kept of its `held` table on every instance (RUN_SAME_*), so a patch compares only the rest. */
enum { RUN_SAME_BOX = 1, RUN_SAME_PAINT = 2 };

/* The RUN_SAME_* parts a tabulate of `record`'s run kept from `held` as `known` read it: a box with its turn and pixels
 * (not a text's, whose text is compared too), a paint. */
static uint8_t run_same_parts(const shape_st_t *record, const shapes_run_t *held, const run_known_t *known)
{
    return (uint8_t) ((run_held_whole(held, known) && !st_text(record) ? RUN_SAME_BOX : 0u) | (known->paint_kept ? RUN_SAME_PAINT : 0u));
}

/* Every instance of run `shape` read with its indexes into the table `made` (instance 0 into the run's record, the places'
 * origin), so a band reads no expression; RV_LOOSE where a box's size is not the record's, a place leaves int16 or memory
 * is short. `held`: its table while its box holds still; a part `due` (READ_*, what moved) does not reach keeps it. What
 * it kept of `held`, as RUN_SAME_*. @req UI-59 */
/* @cost O(instances x instr) per layout or patch; instances <= 255 */
static uint8_t run_tabulate(ctx_t *context, shapes_t *group, uint16_t shape, shapes_run_t *table, const shapes_run_t *held, uint8_t due)
{
    shape_st_t *record = &group->st[group->ord[shape]];
    shapes_run_t made = { 0 }, was = *table;
    const shapes_rep_t *run = record_run(group, record);
    uint32_t count = run_instances(run), places = count * 2u * sizeof(int16_t);
    *table = (shapes_run_t) { .varies = RV_LOOSE, .parts = was.parts };
    char *per = lumilang_calloc(1, 2u * places + count * sizeof(float) + run_words(count) * sizeof(uint32_t) + count);
    run_read_t read = { .place = (int16_t *) per, .size = (int16_t *) (per + places), .turn = (float *) (per + 2u * places),
                        .hide = (uint32_t *) (per + 2u * places + count * sizeof(float)),
                        .paint = (uint8_t *) (per + 2u * places + count * sizeof(float) + run_words(count) * sizeof(uint32_t)) };
    read.even = read.turns = true;
    read.unplaced = st_text(record) && !(record->c.bits & ST_STILL);   /* as run_unplaced() */
    run_known_t known = run_known_open(group, record, held, due, &was);
    known.untraced = was.kind >> 6 & 1u;   /* what the first layout's traces refused; 0 for a new table */
    float shared[2u * RUN_PIXEL_POINTS];   /* written by the first instance before it is read: run_known_t holds no copy */
    known.shared = shared;
    run_read_period(&read, record, held, &known);
    if (!run_text_open(record, &read, &known, count) || !run_pixels_open(record, &read, &known, count)) {
        free(per);   /* read per frame */
        per = NULL;
    }
    shape_t view;
    shape_ld_t line;
    if (!held) run_known(context, group, shape, count, &known, &view, &line, &was);
    bool classified_box = known.box;   /* a clamped box is for this layout alone */
    run_values_t values;
    run_values_open(&values, &known, run, count);
    for (uint32_t instance = 0; instance < count; instance++) {
        shape_t *placed = &view;
        if (known.fast && instance) run_instance_fast(run, &known, record, placed, instance);
        else placed = run_instance_table(context, group, shape, instance, &view, &line, held, &known);
        if (!instance) {
            run_record_keep(record, placed);
            run_known_settle(&known, run, placed);
            known.fast &= !known.painted;   /* a paint is read for each instance */
        }
        if (per && !run_read_all(record, &known, held, count, placed, instance, &made, &read)) {
            free(per);   /* read per frame: a box or place past int16, more paints than a table names, or texts past its starts */
            per = NULL;
        }
        if (!per) break;
    }
    s_run_values = NULL;
    made.kind = held ? was.kind : run_kind(&known, classified_box);
    made.parts = was.parts;
    made.picks = known.record_picks;
    if (per && run_keep(per, count, &read, &made)) *table = made;   /* instance 0's values are the record's own */
    run_tabulate_free(&read, &known);
    return run_same_parts(record, held, &known);
}

/* ------------------------------------------------------- invalidation --- */

typedef struct { lv_area_t a[LUMILANG_SHAPES_DIRTY]; int n; } shapes_dirty_t;   /* only a[0 .. n) is read: set n alone, no zero fill */

/* @cost O(areas) per call; areas <= 4 (LUMILANG_SHAPES_DIRTY) */
LUMILANG_HOT static void dirty_add(shapes_dirty_t *d, const lv_area_t *r)
{
    areas_add(d->a, &d->n, LUMILANG_SHAPES_DIRTY, r, AREAS_LOOSE);
}

/* A shape's area added to `d`: the list is what LVGL invalidates, in its areas. */
/* @cost O(areas) per call; as dirty_add */
static void dirty_add_narrow(shapes_dirty_t *d, const area16_t *r)
{
    lv_area_t area = area_wide(*r);
    dirty_add(d, &area);
}

/* `a`, from the group's content box to the screen's coordinates. */
LUMILANG_HOT static lv_area_t area_on_screen(const lv_area_t *a, const lv_area_t *cc)
{
    return (lv_area_t) { a->x1 + cc->x1, a->y1 + cc->y1, a->x2 + cc->x1, a->y2 + cc->y1 };
}

LUMIV_INLINE lv_area_t area16_on_screen(area16_t a, const lv_area_t *cc) { return (lv_area_t) { a.x1 + cc->x1, a.y1 + cc->y1, a.x2 + cc->x1, a.y2 + cc->y1 }; }

/* The box `g` is laid out in and drawn from, on the screen: its content box. */
/* @cost O(hosts) per call; as group_coords */
/* @lv-obj-del FH1 shapes_box.arm: lv_obj_get_content_coords -> none */
static void shapes_box(const shapes_t *group, lv_area_t *box)
{
    group_coords(group, NULL, box);
}

/* shapes_box() from the inset the last layout kept: no style walk. A style change between invalidates the whole object,
 * and LVGL clips the draw to it, so an area placed on a stale inset is redrawn anyway. */
/* @cost O(hosts) per call; as group_coords */
/* @lv-obj-del FH1 shapes_kept_box.arm: lv_obj_get_coords -> none */
static void shapes_kept_box(const shapes_t *group, lv_area_t *box)
{
    if (group->layout_width < 0) {
        shapes_box(group, box);
        return;
    }
    group_coords(group, box, NULL);
    box->x1 += group->inset_x;
    box->y1 += group->inset_y;
    box->x2 = box->x1 + group->layout_width - 1;
    box->y2 = box->y1 + group->layout_height - 1;
}

/* @cost O(areas) per patch; areas <= 4 (LUMILANG_SHAPES_DIRTY); bounded: group_invalidate walks the hosting tree's hosts and its refresh list (<= TREE_MAX, <= 32) */
/* @lv-obj-del FH1 dirty_flush.arm: lv_obj_invalidate_area -> none */
static void dirty_flush(const shapes_t *g, const shapes_dirty_t *d)
{
    if (!d->n) return;   /* an update that moved nothing: no style walk for the content box */
    lv_area_t cc;
    shapes_kept_box(g, &cc);
    for (int k = 0; k < d->n; k++) {
        lv_area_t a = area_on_screen(&d->a[k], &cc);
        group_invalidate(g, &a);
    }
}

/* ------------------------------------------------------------ in motion --- */

/* A shape a finger or `tick` moves again within LUMILANG_SHAPES_REST ms draws cheaper soft edges (s_rast_coarse); a first move or
 * any other draws it whole at full quality, and a group LUMILANG_SHAPES_REST ms without a move repaints what is still coarse.
 * An ease is left out: its few frames saved less than that repaint cost (instrument_attitude +4.7 % host Ir). @req UI-93 */
#define LUMILANG_SHAPES_REST 50u   /* a frame and a half: a finger pausing between two moves stays coarse */

static bool s_shapes_frame;    /* a frame of a group reading `tick` */
static bool s_shapes_moved;    /* this update moved a shape of the group by a finger or `tick` */
static shapes_t **s_mov;       /* the groups in motion */
static uint16_t s_n_mov, s_cap_mov;
static lv_timer_t *s_mov_timer;

static bool shape_coarse(const shapes_t *g, uint16_t k)
{
    return g->mov && (g->mov[1 + k / 32] >> (k % 32) & 1u);
}

/* What `g`'s shapes paint, into `dirty`, with `coarse` only those drawn coarse; a run read per frame, the whole group. */
/* @cost O(shapes x pts) per call; shapes <= 1024, pts <= 32; bounded: a run's instances count among the 1024 */
static void shapes_painted(const shapes_t *g, bool coarse, shapes_dirty_t *dirty)
{
    for (uint16_t shape_index = 0; shape_index < g->n; shape_index++) {
        if (coarse && !shape_coarse(g, shape_index)) continue;
        uint16_t order = g->ord[shape_index];
        const shapes_rep_t *run = g->run_count && !(order & ORD_DYN) ? record_run(g, &g->st[order]) : NULL;
        for (uint32_t instance = 0, count = run ? run_instances(run) : 1u; instance < count; instance++) {   /* a run: each of its instances */
            shape_t one;
            shape_ld_t loaded;
            shape_t *shape = shape_load(g, shape_index, &one, &loaded);
            if (run && !run_place(g, run, &g->st[order], shape, instance)) {   /* read per frame: not known here */
                dirty_add(dirty, &(lv_area_t) { 0, 0, g->layout_width - 1, g->layout_height - 1 });
                break;
            }
            if (!run && !(order & ORD_DYN)) record_place(g, order, shape);
            if (shape->vis) dirty_add_narrow(dirty, &shape->drawn);
        }
    }
}

/* `g` at rest: with `repaint`, what its coarse shapes cover is drawn again. */
/* @cost O(shapes x pts) per rest; shapes <= 1024, only the coarse ones placed */
static void shapes_rest(shapes_t *g, bool repaint)
{
    if (!g->mov) return;
    for (uint16_t i = 0; i < s_n_mov; i++)
        if (s_mov[i] == g) {
            s_mov[i] = s_mov[--s_n_mov];
            break;
        }
    shapes_dirty_t d;
    d.n = 0;
    if (repaint) shapes_painted(g, true, &d);
    free(g->mov);
    g->mov = NULL;
    dirty_flush(g, &d);
}

/* @cost O(groups x shapes x pts) per tick; groups in motion, as shapes_rest */
static void shapes_rest_cb(lv_timer_t *t)
{
    for (uint16_t i = s_n_mov; i-- > 0;)
        if (lv_tick_get() - s_mov[i]->mov[0] >= LUMILANG_SHAPES_REST) shapes_rest(s_mov[i], true);
    if (s_n_mov) return;
    lv_timer_pause(t);   /* at rest no list is held */
    free(s_mov);
    s_mov = NULL;
    s_cap_mov = 0;
}

/* Shape `k` moved, its whole area invalidated: a polygon or line is coarse while a finger or `tick` keeps moving its group. */
/* @cost O(1) per move; amortised: the group list grows by doubling */
static void shape_moving(shapes_t *g, uint16_t k, const shape_t *sh)
{
    if (!SHAPE_LINE(sh->ld)) return;
#if LUMILANG_EXACT_MOTION
    if (s_exact_motion) return;   /* never coarse, so no rest repaint either */
#endif
    if (!s_shapes_frame && !s_local_finger) {
        if (g->mov) g->mov[1 + k / 32] &= ~(1u << (k % 32));
        return;
    }
    s_shapes_moved = true;
    if (!g->mov) {
        if (s_n_mov == s_cap_mov) {
            uint16_t cap = s_cap_mov ? 2 * s_cap_mov : 4;
            shapes_t **m = realloc(s_mov, cap * sizeof *m);
            if (!m) return;
            s_mov = m;
            s_cap_mov = cap;
        }
        g->mov = calloc(1 + (g->n + 31u) / 32, sizeof *g->mov);
        if (!g->mov) return;
        s_mov[s_n_mov++] = g;
        if (!s_mov_timer) s_mov_timer = lv_timer_create(shapes_rest_cb, LV_DEF_REFR_PERIOD, NULL);
        else lv_timer_resume(s_mov_timer);
        g->mov[0] = lv_tick_get() - LUMILANG_SHAPES_REST;   /* a first move draws whole: a hand ticking once a second pays no rest */
    }
    if (lv_tick_get() - g->mov[0] < LUMILANG_SHAPES_REST) g->mov[1 + k / 32] |= 1u << (k % 32);
}

/* -------------------------------------------------------- the update --- */

/* The report a read writes into when nobody reads it back: a group's own reads, and the records' (tree_ctx()). */
static lumilang_report_t s_report_sink;

static void shapes_ctx(const shapes_t *g, lumiv_t state, ctx_t *c)
{
    memset(c, 0, sizeof *c);
    c->doc = g->doc;
    c->styles = lumiv_get(lumiv_of(g->doc, luminode_root(g->doc)), LUMIK_CLASSES);
    c->state = state;
    c->rep = &s_report_sink;
    context_group_set(c, g);
    c->scopes = lumis_table_of(g->doc);
    c->fs = LUMIS_INDEX(g->scope);
    c->tick = lv_tick_get();
    c->active = g->active;
}

/* LVGL's own curves, as lv_anim_path_*() draw them, at `t` of LV_BEZIER_VAL_MAX. */
static int32_t curve_at(uint8_t curve, int32_t t)
{
    switch (curve) {
    case LUMILANG_CURVE_EASE_IN:     return lv_cubic_bezier(t, LV_BEZIER_VAL_FLOAT(0.42), 0, LV_BEZIER_VAL_MAX, LV_BEZIER_VAL_MAX);
    case LUMILANG_CURVE_EASE_OUT:    return lv_cubic_bezier(t, 0, 0, LV_BEZIER_VAL_FLOAT(0.58), LV_BEZIER_VAL_MAX);
    case LUMILANG_CURVE_EASE_IN_OUT: return lv_cubic_bezier(t, LV_BEZIER_VAL_FLOAT(0.42), 0, LV_BEZIER_VAL_FLOAT(0.58), LV_BEZIER_VAL_MAX);
    case LUMILANG_CURVE_STEP:        return t >= LV_BEZIER_VAL_MAX ? LV_BEZIER_VAL_MAX : 0;
    default:                      return t;
    }
}

/* Whether a group that updates every frame eases this value itself: its curve is one curve_at() draws. */
static bool shapes_eases_itself(const shapes_t *g, lumiv_t v)
{
    if (!LUMILANG_EASE) return lumiv_eased(v);   /* false: the part is left out, and lumiv_eased() files it */
    lumiv_t spec = lumiv_get(v, LUMIK_EASE);
    if (!g->tick || !lumiv_ok(spec)) return false;
    if (lumiv_is_str(spec)) return true;
    lumilang_curve_t curve = ease_curve_of(spec);
    return curve != LUMILANG_CURVE_OVERSHOOT && curve != LUMILANG_CURVE_BOUNCE;
}

/* The value now, retargeted from where it is when `raw` moves, as ease_live() does. */
static double shapes_eased(shapes_ease_t *e, lumiv_t spec, double raw, uint32_t now)
{
    if (!e->seeded) *e = (shapes_ease_t) { .from = (float) raw, .to = (float) raw, .start = now, .last_ms = now, .self = true, .seeded = true };
    double cur = e->to;
    uint32_t el = now - e->start;
    if (e->ms && el < e->ms)
        cur = e->from + (e->to - e->from) * curve_at(e->curve, (int32_t) (el * LV_BEZIER_VAL_MAX / e->ms)) / LV_BEZIER_VAL_MAX;
    if ((float) raw == e->to) return cur;
    lumilang_motion_t m = ease_motion_of(spec, &e->last_ms, &e->interval);
    e->from = (float) cur;
    e->to = (float) raw;
    e->start = now;
    e->ms = m.ms;
    e->curve = (uint8_t) m.curve;
    return m.ms ? cur : raw;   /* a snap lands now, as ease_retarget() does */
}

/* A value on a loop `cyclic` long (a number or a value string; 0 or absent: none), moved to the turn nearest `was`,
 * so an ease takes the short way round: 59 after 1 on a loop of 60 is -1. The turns are counted in integers, the loop
 * and the way there to 1/4096; half a loop away turns on, either way. @req UI-30 */
#define CYCLIC_SHIFT 12
/* @cost O(program) per call; as value_number */
static float cyclic_near(ctx_t *context, lumiv_t cyclic, float raw, float was)
{
    float loop = 0.0f;
    if (lumiv_is_num(cyclic)) loop = lumiv_number(cyclic);
    else if (lumiv_ok(cyclic)) value_number(context, cyclic, 0, 0, &loop, NULL);
    int32_t length = number_scaled(loop, 1, CYCLIC_SHIFT), away = number_scaled(raw - was, 1, CYCLIC_SHIFT);
    if (length <= 0) return raw;
    int32_t turns = ((away < 0 ? -away : away) + (length >> 1)) / length;   /* both held at 2^30: the sum stays in int32 */
    if (!turns) return raw;
    return raw - (float) (away < 0 ? -turns : turns) * loop;
}

/* `named`'s value read now into its raw: a number, a value string, else its `min` or 0; on a loop, the turn nearest
 * what it read last. */
/* @cost O(texts + instr) per binding; as value_number */
static void binding_read(ctx_t *context, shapes_bind_t *named, lumiv_t value)
{
    bool program = lumiv_is_expr_binding(value);
    lumiv_t number = program ? lumiv_none() : bound(context, value);
    float read = 0.0f;
    bool ok = program ? value_number(context, value, 0, 0, &read, NULL) : lumiv_is_num(number);
    double raw = program ? number_to_double(read) : lumiv_is_num(number) ? lumiv_dbl(number) : 0.0;
    if (!ok) raw = lumiv_is_num(lumiv_get(value, LUMIK_MIN)) ? lumiv_dbl(lumiv_get(value, LUMIK_MIN)) : 0.0;
    float now = (float) raw;
    named->raw = named->read ? cyclic_near(context, lumiv_get(value, LUMIK_CYCLIC), now, named->raw) : now;
    named->read = true;
}

/* The group's named values, once per update, each through its own `ease`, reading its laid-out size as `w` and `h`;
 * the ones that moved, a bit each. @req UI-31 */
/* @cost O(binds x (texts + instr)) per patch; binds <= 8; bounded: binds <= 8 by the schema */
static uint8_t shapes_bindings(ctx_t *context, shapes_t *group, bool frame)
{
    uint8_t moved = 0;
    context->group_own = true;
    s_group_width = group->layout_width, s_group_height = group->layout_height;
    for (uint8_t index = 0; index < group->n_bind; index++) {
        shapes_bind_t *named = &group_bind(group)[index];
        lumiv_t value = lumiv_val(lumiv_at_scope(group->doc, named->h, group->scope));   /* a param binding reads its value */
        bool fresh = !frame || group->tick || !named->read;   /* a frame moved no state: only an ease or `tick` moves */
        if (fresh) binding_read(context, named, value);
        double raw = fresh || (LUMILANG_EASE && named->ease.self) || lumiv_eased(value) ? named->raw : named->v;   /* no ease: its value is what it read */
        double now = raw;
        if (LUMILANG_EASE && named->ease.self) {   /* never set without the part: shapes_eases_itself() */
            now = shapes_eased(&named->ease, lumiv_get(value, LUMIK_EASE), raw, context->tick);
        } else if (lumiv_eased(value)) {
            shapes_track(context, value, raw);
            now = ease_live(value.h, ease_of(value, 0), raw);
        }
        if (now != named->v) moved |= bind_bit(index);
        named->v = now;
    }
    s_group_width = -1;
    context->group_own = false;
    return moved;
}

/* ------------------------------------------------- what a patch moved --- */

/* A hash of a state value: its kind and content, a container's members in order. A decimal is hashed as its text, not
 * parsed (no double on a chip): another spelling of one number reads as moved, and what reads it finds no change. */
/* @cost O(keys) per call; keys = the group's read keys hashed */
static uint32_t shapes_sig(lumiv_t v, uint32_t h)
{
    unsigned len = 0;
    if (!lumiv_ok(v)) return lumim_fnv(h, "-", 1);
    int type = luminode_type(v.d, v.h);
    if (type == LUMIN_INT) {
        int32_t whole = luminode_int(v.d, v.h);
        return lumim_fnv(h, &whole, sizeof whole);
    }
    if (type == LUMIN_TRUE || type == LUMIN_FALSE) return lumim_fnv(h, type == LUMIN_TRUE ? "t" : "f", 1);
    const char *text = type == LUMIN_STRING || type == LUMIN_NUMBER ? lumiv_span(v, &len) : NULL;
    if (text) return lumim_fnv(lumim_fnv(h, type == LUMIN_NUMBER ? "n" : "s", 1), text, len);
    h = lumim_fnv(h, "[", 1);
    LUMIV_FOREACH(k, v) {
        const char *ks = luminode_key_span(k.d, k.h, &len);
        if (ks) h = lumim_fnv(h, ks, len);
        h = shapes_sig(k, h);
    }
    return h;
}

/* @cost O(keys) per call; keys = the group's read keys hashed */
static uint32_t key_sig(const shapes_t *g, const shapes_key_t *k, lumiv_t state)
{
    struct shapes_s *tr = s_tr_g;
    s_tr_g = NULL;   /* hashing a key reads it: untraced, or the read would add the key it is hashing */
    uint32_t h = shapes_sig(lumis_state(state, lumis_table_of(g->doc), k->s, k->name, k->len, k->local), LUMIM_FNV0);
    s_tr_g = tr;
    return h;
}

/* A second key, or a second `binding` name: from now on each shape keeps which it read, unknown (all) until it is read
 * again. */
static void shapes_masks(shapes_t *g)
{
    size_t bytes = (size_t) g->n * (g->n_bind > 1 ? 2u : 1u);
    if (g->km || !(g->km = lumilang_malloc(bytes))) return;
    memset(g->km, 0xFF, bytes);
    g->name_mask = g->n_bind > 1 ? g->km + g->n : NULL;
}

/* Two or more `binding` names: a patch re-reads only the shapes that read a name that moved. */
static void shapes_name_masks(shapes_t *g)
{
    if (g->n_bind > 1) shapes_masks(g);
}

static bool key_is(const shapes_key_t *k, uint16_t s, const char *name, unsigned len, bool local)
{
    return k->len == len && k->s == s && k->local == local && (k->name == name || !memcmp(k->name, name, len));
}

/* `name`'s entry in the group's keys, added with the value it has now; n_key when there is no room. */
/* @cost O(keys) per call; keys = the group's read keys (n_key) */
static uint8_t shapes_key(shapes_t *g, uint16_t s, const char *name, unsigned len, bool local)
{
    uint8_t i = 0;
    while (i < g->n_key && !key_is(&g->key[i], s, name, len, local)) i++;
    if (i < g->n_key || len > UINT8_MAX || g->n_key == SHAPES_KEYS_MAX) return i;
    shapes_key_t *t = lumilang_realloc(g->key, (g->n_key + 1u) * sizeof *t);   /* a group reads few keys: no slack */
    if (!t) return g->n_key;
    g->key = t;
    g->key[i] = (shapes_key_t) { .name = name, .s = s, .len = (uint8_t) len, .local = local };
    g->key[i].sig = key_sig(g, &g->key[i], s_tr_state);
    if (++g->n_key == 2) shapes_masks(g);
    return i;
}

/* The key reader reading `name` for a shape of s_tr_g: its key noted, 0xFF when it cannot be kept. */
/* @cost O(keys) per call; keys = the group's read keys (n_key); as shapes_key */
LUMILANG_HOT static void shapes_trace(uint16_t s, const char *name, unsigned len, bool local)
{
    static uint8_t last;   /* the key the read before read: most reads repeat it */
    shapes_t *g = s_tr_g;
    if (s_value_transient) {   /* its name is freed after this read: re-read on every patch instead */
        s_tr_bits = ~0u;
        return;
    }
    uint8_t i = last < g->n_key && g->key[last].name == name && key_is(&g->key[last], s, name, len, local)
              ? last : shapes_key(g, s, name, len, local);
    if (i < g->n_key) last = i;
    s_tr_bits |= i == g->n_key ? ~0u : shapes_key_bits(i);
}

/* Each state key read from here on is noted for `group` (NULL: none), until s_tr_g is cleared. */
static __attribute__((noinline)) void shapes_trace_from(struct shapes_s *group, lumiv_t state)
{
    s_trace_key_read = shapes_trace;
    s_tr_g = group;
    s_tr_state = state;
    s_tr_bits = 0;
}

/* The keys whose value moved since the group last looked, as SHAPES_KEY_* bits; the hashes kept. */
/* @cost O(keys) per patch; keys = the group's read keys (n_key); bounded: key_sig is one hash */
static unsigned shapes_moved_keys(shapes_t *g, lumiv_t state)   // namecheck: ok the file's short names, renamed with it
{
    unsigned moved = 0;
    for (uint8_t i = 0; i < g->n_key; i++) {
        uint32_t h = key_sig(g, &g->key[i], state);
        if (h == g->key[i].sig) continue;
        g->key[i].sig = h;
        moved |= shapes_key_bits(i);
    }
    return moved;
}

/* Whether a frame can move the group's `binding` names: `tick`, or a name eased. */
/* @cost O(binds) per call; binds <= 8 */
static bool binding_frames(const shapes_t *g)
{
    if (g->tick) return true;
    for (uint8_t k = 0; k < g->n_bind; k++)
        if ((LUMILANG_EASE && group_bind(g)[k].ease.self) || lumiv_eased(lumiv_val(lumiv_at_scope(g->doc, group_bind(g)[k].h, g->scope)))) return true;
    return false;
}

/* What shape `k` read, kept: 0xFF, read on any patch, where `tick`, or a name a frame moves, decides what it reads. */
/* @cost O(binds) per call; binds <= 8 */
static void shape_traced(shapes_t *g, uint16_t k, const shape_t *sh)
{
    if (((s_tr_bits & SHAPES_KEY_BIND) && binding_frames(g)) || ((sh->box_dyn | sh->paint_dyn | sh->pts_dyn) & READ_TICK)) {
        s_tr_bits = 0xFF;
        g->fickle = true;
        shapes_masks(g);
    }
    if (g->km) g->km[k] = s_tr_bits;
    if (g->name_mask) g->name_mask[k] = (uint8_t) s_tr_bits == 0xFF ? 0xFF : s_names_read;
}

/* Whether an update re-reads `sh`: every shape after a resize, else one that reads; a frame only `tick` ones unless a
 * named value moved. */
static bool shape_due(const shape_t *sh, bool all, bool frame, bool named)
{
    uint8_t reads = sh->box_dyn | sh->paint_dyn | sh->pts_dyn;
    return all || (reads && (!frame || named || (reads & READ_TICK)));
}

static void shapes_cache_stale(shapes_t *g);

/* A frame where only `tick` moved: no named value of the group's did, no relayout. */
static bool tick_only(bool frame, bool named, bool all) { return frame && !named && !all; }

/* Shape `k` re-read: one of the cached ones that moved, or a relayout, stales the layer. */
static void shapes_cache_moved(shapes_t *g, uint16_t k, bool moved, bool all)
{
    if (k >= g->pre || !(moved || all)) return;
    shapes_cache_stale(g);
    g->pre_moved |= !all;
}

/* A box shape that only moved or resized, its paint unchanged: the strips its moved edges sweep. */
/* @cost O(areas) per call; areas <= 4 (LUMILANG_SHAPES_DIRTY); bounded: four strips, one dirty_add() each */
static bool box_reshaped(shapes_dirty_t *d, const shape_t *sh, const area16_t *before, const shape_paint_t *paint)
{
#if LUMILANG_LIGHTS
    if (sh->paint.light.glow) return false;   /* every pixel of a light follows its box: it repaints whole */
#endif
    if (SHAPE_LINE(sh->ld) || sh->paint.shadow || paint->opa != sh->paint.opa || paint_differs(*paint, &sh->paint)) return false;
    lv_area_t from = area_wide(*before), to = area_wide(sh->drawn);
    if (!grad_holds(sh->paint.ramp.direction, &from, &to)) return false;
    int32_t reach = edge_reach(sh->paint.radius, sh->paint.border_w, &from, &to);
    if (!reach) return false;
    lv_area_t e[4];
    for (int i = 0, n = edge_strips(&from, &to, reach, e); i < n; i++) dirty_add(d, &e[i]);
    return true;
}

/* What a shape that moved repaints: the strips a box swept, else the area it left and the area it took. */
/* @cost O(areas) per call; areas <= 4 (LUMILANG_SHAPES_DIRTY); bounded: at most four dirty_add() calls */
static void shape_dirty(shapes_dirty_t *d, const shape_t *sh, bool had, const area16_t *before, const shape_paint_t *paint)
{
    if (had && sh->vis && box_reshaped(d, sh, before, paint)) return;
    if (had) dirty_add_narrow(d, before);
    if (sh->vis) dirty_add_narrow(d, &sh->drawn);
}

/* ------------------------------------------------------------ texts --- */

/* A `label` in a group is a record: its text in g->text, its box the text's size centred on `at`, drawn with
 * lv_draw_label as a text object of that size placed by `at` in a box of the group's size draws it. @req UI-128 */

/* apply_style_obj()'s text half: the last class's colour, font and opacity win. */
/* @cost O(cls) per text; cls <= 8, three keys through class_paint_key */
/* @lv-obj-del FH1 shape_text_paint.arm: lv_obj_get_style_text_color -> none */
static void shape_text_paint(ctx_t *context, const shapes_t *group, lumiv_t node, shape_st_t *record)
{
    lumiv_t value;
    context->cls_valid = false;
    record->t.color = lumiv_ok(value = class_paint_key(context, node, LUMIK_COLOR)) ? token_of(value) : group_text_color(group);
    record->t.role = lumiv_ok(value = class_paint_key(context, node, LUMIK_FONT)) ? (uint16_t) scaled_role_v(lumiv_vocab(value)) : 0;
    record->t.opa = lumiv_ok(value = class_paint_key(context, node, LUMIK_OPACITY)) ? lumim_percent_opa(lumiv_int(value, 100)) : LV_OPA_COVER;
}

/* `text` into the record's room, which grows (doubling, to 255 bytes) only when it is too small; true if it changed. */
/* @cost O(bytes) per call; bytes <= LUMILANG_TEXT_MAX */
static bool shape_text_keep(shapes_t *group, shape_st_t *record, const char *text, bool fresh)
{
    size_t length = strnlen(text, UINT8_MAX);
    fresh |= !group->text;   /* an arena that could not be had is tried again */
    if (!fresh && strlen(group->text + record->t.text) == length && !memcmp(group->text + record->t.text, text, length)) return false;
    if (fresh || length > record->t.cap) {
        size_t room = fresh ? length : LV_MIN(UINT8_MAX, LV_MAX(length, 2u * record->t.cap));
        if (group->text_used + room + 1u > UINT16_MAX) return false;   /* past 64 KB of text: the old one stays */
        char *grown = lumilang_realloc(group->text, group->text_used + room + 1u);
        if (!grown) return false;
        group->text = grown;
        record->t.text = group->text_used;
        record->t.cap = (uint8_t) room;
        group->text_used = (uint16_t) (group->text_used + room + 1u);
    }
    memcpy(group->text + record->t.text, text, length);
    group->text[record->t.text + length] = '\0';
    return true;
}

/* What `record`'s text reads now: its colour and font, its text, and its box's size; true if any changed. */
/* @cost O(cls x keys + bytes) per text; as text_paint and lv_text_get_size */
static bool shape_text_read(ctx_t *context, shapes_t *group, lumiv_t node, shape_st_t *record, bool fresh)
{
    fresh |= (record->t.bits & ST_UNREAD) != 0;   /* first shown: its room is its own from here */
    record->t.bits &= (uint8_t) ~ST_UNREAD;
    shape_st_t was = *record;
    shape_text_paint(context, group, node, record);
    lumiv_t text = P(context, node, LUMIK_TEXT);
    char scratch[LUMILANG_TEXT_MAX];
    const char *shown = lumiv_ok(text) ? node_text(context, LUMIVV_LABEL, text, scratch, sizeof scratch, NULL) : NULL;
    bool changed = shape_text_keep(group, record, shown ? shown : "", fresh);
    lv_point_t size = { 0, 0 };
    /* @lv-obj-del D1b shape_text_read.arm: lv_obj_get_style_text_letter_space lv_obj_get_style_text_line_space -> lv_text_get_size */
    lv_text_get_size(&size, group->text + record->t.text, shape_text_font(group, record->t.role), 0, 0, LV_COORD_MAX,
                     LV_TEXT_FLAG_NONE);
    record->x2 = to_i16(record->x1 + size.x - 1);
    record->y2 = to_i16(record->y1 + size.y - 1);
    return changed || was.t.role != record->t.role || !lv_color_eq(was.t.color, record->t.color) || was.t.opa != record->t.opa
        || was.x2 - was.x1 != record->x2 - record->x1 || was.y2 - was.y1 != record->y2 - record->y1;
}

/* `record` centred on its `at` in the group as laid out, its size kept: at_place()'s arithmetic. */
/* @cost O(at) per text; as at_pos */
static void shape_text_place(ctx_t *context, const shapes_t *group, lumiv_t node, shape_st_t *record)
{
    area16_t box;
    shape_at_box(context, group, node, record->x2 - record->x1 + 1, record->y2 - record->y1 + 1, record->i, repeat_total_of(context), &box);
    record_box_take(record, box);
}

/* A text record's `hidden`, and while shown what it reads; true if either changed. */
/* @cost O(cls x keys + bytes) per text; as text_read */
static bool shape_text_reread(ctx_t *context, shapes_t *group, lumiv_t node, shape_st_t *record)
{
    lumiv_t hidden = lumiv_get(node, LUMIK_HIDDEN);
    bool hides = lumiv_ok(hidden) && truthy(context, hidden);
    bool moved = hides != (bool) (record->flags & ST_HIDDEN);
    record->flags = (uint8_t) ((record->flags & ~ST_HIDDEN) | (hides ? ST_HIDDEN : 0));
    return hides ? moved : shape_text_read(context, group, node, record, false) || moved;
}

/* Text `k` of `group` re-read as shape_update() re-reads a shape: all of it when it reads something, else only its place
 * after a resize; what it left and took added to `dirty`. Kept out of line, so the loops over other shapes stay small. */
/* @cost O(cls x keys + bytes) per text; as text_read */
static __attribute__((noinline)) void shape_text_update(ctx_t *context, shapes_t *group, uint16_t k, bool all, bool frame, bool named, shapes_dirty_t *dirty)
{
    shape_st_t *record = &group->st[group->ord[k]];
    uint8_t reads = (uint8_t) ((record->reads & 3u) | record->reads >> 2);
    if (!all && !(reads && (!frame || named || (reads & READ_TICK)))) return;
    shape_t view;
    shape_place(shape_load(group, k, &view, NULL));   /* a text record is a box: no line room is written */
    bool had = view.vis;
    area16_t before = view.drawn;
    lumiv_t node = lumiv_at_scope(group->doc, record->node, group->scope);
    repeat_scope_t scope = { view.total > 0, view.i, view.total, lumiv_at_scope(group->doc, view.rbind, group->scope) };
    repeat_scope_swap(context, &scope);
    shape_outer(context, group, &view);
    shapes_trace_from(frame ? NULL : group, context->state);
    s_names_read = 0;
    bool moved = reads && shape_text_reread(context, group, node, record);
    if (!(record->flags & ST_HIDDEN)) shape_text_place(context, group, node, record);   /* placed once shown: its `at` is not read before */
    s_tr_g = NULL;
    repeat_scope_swap(context, &scope);
    shape_t now;
    shape_place(shape_load(group, k, &now, NULL));
    if (!frame) shape_traced(group, k, &now);
    moved |= memcmp(&before, &now.drawn, sizeof before) != 0;
    shapes_cache_moved(group, k, moved, all);
    if (!moved || all) return;
    if (had) dirty_add_narrow(dirty, &before);
    if (now.vis) dirty_add_narrow(dirty, &now.drawn);
}

/* Shape `k` of `g` if it is a text record, else NULL: only a group holding one looks. */
static inline const shape_st_t *shape_text_record(const shapes_t *g, uint16_t k)
{
    if (!g->kinds || (g->ord[k] & ORD_DYN)) return NULL;
    const shape_st_t *record = &g->st[g->ord[k]];
    return st_text(record) && !record_run(g, record) ? record : NULL;
}

/* Instance `instance`'s paint in `table` of `count`, or its `record`'s where the table names none. */
static void run_look_of(shapes_look_t *look, const shapes_run_t *table, const shape_st_t *record, uint32_t instance)
{
    const shapes_look_t *kept = run_look_at(table, instance);
    if (kept) {
        *look = *kept;
        return;
    }
    shape_t as_record;
    line_draw_t line_room;
    memset(&as_record, 0, sizeof as_record);
    if (!LUMILANG_LINES || (record->flags & ST_BOX)) {
        record_box_paint(&as_record.paint, record);
    } else {
        memset(&line_room, 0, sizeof line_room);
        line_room.color = record->l.color;
        line_room.fill_color = record->l.fill;
        line_room.width = record->l.width;
        line_room.stroke = record->flags & ST_STROKE;
        as_record.ld = &line_room;
        as_record.paint.opa = record->l.opa;
    }
    run_look_make(look, &as_record);
}

/* Whether a change of hiding and place paints nothing: both hidden, or only the place held and the hiding too. */
static bool run_unseen(bool hidden_was, bool hidden_now, bool in_place)
{
    return (hidden_was && hidden_now) || (in_place && hidden_was == hidden_now);
}

/* Whether instance `instance` paints alike under `before` (with its record `was`) and `now` (with `record`), `*earlier` its paint before and `*look` now. */
static bool run_paint_same(const shapes_run_t *before, const shape_st_t *was, const shapes_run_t *now, const shape_st_t *record,
                           uint32_t instance, shapes_look_t *earlier, shapes_look_t *look)
{
    run_look_of(earlier, before, was, instance);
    run_look_of(look, now, record, instance);
    return run_look_same(earlier, look, !(record->flags & ST_BOX));
}

/* run_repaint() of a text instance of `count`: it paints differently where its box, its text, its font or its colour changed. */
/* @cost O(bytes) per instance; bytes <= LUMILANG_TEXT_MAX */
static bool run_repaint_text(const shape_st_t *was, const shapes_run_t *before, const shape_st_t *record, const shapes_run_t *now,
                             uint32_t count, uint32_t instance, shapes_dirty_t *dirty)
{
    area16_t left, took;
    run_box(before, was, instance, &left);
    run_box(now, record, instance, &took);
    bool hidden_was = run_hidden(before, instance), hidden_now = run_hidden(now, instance);
    bool same = !memcmp(&left, &took, sizeof left) && !strcmp(run_text_at(before, count, instance), run_text_at(now, count, instance))
             && was->t.role == record->t.role && lv_color_eq(was->t.color, record->t.color) && was->t.opa == record->t.opa;
    if (run_unseen(hidden_was, hidden_now, same)) return false;   /* nothing painted changes */
    if (!hidden_was && left.x2 >= left.x1 && left.y2 >= left.y1) dirty_add_narrow(dirty, &left);
    if (!hidden_now && took.x2 >= took.x1 && took.y2 >= took.y1) dirty_add_narrow(dirty, &took);
    return true;
}

/* Whether line instance `instance` keeps its turn and pixels from `before` (its record `was`) to `now`; a box always does,
 * and so does one whose tabulate kept them (`same`, RUN_SAME_BOX). */
/* @cost O(pts) per instance; as run_pixels_same */
static bool run_line_same(const shapes_run_t *before, const shape_st_t *was, const shapes_run_t *now, const shape_st_t *record, uint32_t instance,
                          uint8_t same)
{
    return (record->flags & ST_BOX) || (same & RUN_SAME_BOX)
        || (run_turn(before, was, instance) == run_turn(now, record, instance) && run_pixels_same(before, now, st_points(record), instance));
}

/* Instance `instance`'s points as `now` places them, over those `before` placed on `line`; true if a pixel moved: its
 * own pixels where the table keeps them, else the template's turned and projected in its box `took`. */
/* @cost O(pts) per instance; pts <= 16 */
static bool run_repaint_points(const shapes_run_t *before, const shapes_run_t *now, const shape_st_t *record, line_draw_t *line,
                               const area16_t *took, uint32_t instance)
{
    line->rot = run_turn(now, record, instance);
    if (!(now->varies & RV_PIXELS)) return line_project(line, took->x2 - took->x1 + 1, took->y2 - took->y1 + 1);
    bool moved = !run_pixels_same(before, now, line->n, instance);
    run_pixels_load(now, line, instance);
    return moved;
}

/* Whether instance `instance` keeps its box, turn, pixels and paint (`paint_same`) from `before` (its record `was`) to `now`
 * (with `record`): without a box read where its tabulate kept the boxes (`same`, RUN_SAME_BOX), else its boxes read
 * into `left` and `took`. */
/* @cost O(pts) per instance; as run_line_same */
static bool run_in_place(const shape_st_t *was, const shapes_run_t *before, const shapes_run_t *now, const shape_st_t *record,
                         uint32_t instance, uint8_t same, bool paint_same, area16_t *left, area16_t *took)
{
    if ((same & RUN_SAME_BOX) && paint_same) return true;
    run_box(before, was, instance, left);
    run_box(now, record, instance, took);
    return !memcmp(left, took, sizeof *left) && paint_same && run_line_same(before, was, now, record, instance, same);
}

/* Instance `instance` of run `shape`, painted as `before` (its table, with its record `was`) and as `now`: the areas it
 * left and took are added to `dirty`. True if it paints differently. */
/* @cost O(pts) per instance; pts <= 16 */
static bool run_repaint(const shapes_t *group, uint16_t shape, const shape_st_t *was, const shapes_run_t *before,
                        const shapes_run_t *now, uint32_t instance, uint8_t same, const shapes_look_t *alike, shapes_dirty_t *dirty)
{
    const shape_st_t *record = &group->st[group->ord[shape]];
    if (st_text(record)) return run_repaint_text(was, before, record, now, run_instances(record_run(group, record)), instance, dirty);
    bool hidden_was = run_hidden(before, instance), hidden_now = run_hidden(now, instance);
    if (run_unseen(hidden_was, hidden_now, same == (RUN_SAME_BOX | RUN_SAME_PAINT))) return false;   /* kept: only a hiding moves */
    shapes_look_t paint_was, paint_now;
    bool paint_same = alike || run_paint_same(before, was, now, record, instance, &paint_was, &paint_now);
    area16_t left = { 0 }, took = { 0 };
    bool in_place = run_in_place(was, before, now, record, instance, same, paint_same, &left, &took);
    if (run_unseen(hidden_was, hidden_now, in_place)) return false;   /* nothing painted changes */
    const shapes_look_t *look_was = &paint_was, *look_now = &paint_now;
    if (alike) look_was = look_now = alike;
    shape_t view;
    shape_ld_t points;
    shape_t *placed = shape_load(group, shape, &view, &points);
    area16_t drawn;
    bool had;
    if (in_place) {   /* only its hiding changed: placed once, as shown */
        run_place_at(now, record, placed, instance, NULL);
        if (placed->hidden) {
            placed->hidden = false;
            shape_bounds(placed);
        }
        had = placed->vis && !hidden_was;
        drawn = placed->drawn;
        placed->vis = placed->vis && !hidden_now;
    } else {
        run_place_at(before, was, placed, instance, &left);
        had = placed->vis;
        drawn = placed->drawn;
        placed->hidden = hidden_now;   /* the new place over the old points: a turn that moves no pixel changes nothing */
        placed->box = took;
        bool pixels = !SHAPE_LINE(placed->ld) || run_repaint_points(before, now, record, SHAPE_LINE(placed->ld), &took, instance);
        shape_bounds(placed);
        run_look_apply(placed, look_now);
        if (!memcmp(&left, &took, sizeof left) && paint_same && hidden_was == hidden_now && !pixels) return false;
    }
    shape_dirty(dirty, placed, had, &drawn, &look_was->paint);
    return true;
}

/* The instances of run `shape` that paint differently between `was` (its record, with `before` its table) and its
 * record now (with `now` its table), `same` the parts its tabulate kept (RUN_SAME_*), every paint alike where neither
 * table keeps paints and both records paint alike: the areas they left and took are added to `dirty`. A table read per
 * frame on either side leaves the whole group to repaint. True if any differ. */
/* @cost O(instances x pts) per update; instances <= 255, pts <= 16 */
static bool run_dirty(const shapes_t *group, uint16_t shape, const shape_st_t *was, const shapes_run_t *before,
                      const shapes_run_t *now, uint8_t same, shapes_dirty_t *dirty)
{
    if ((before->varies | now->varies) & RV_LOOSE) {
        dirty_add(dirty, &(lv_area_t) { 0, 0, group->layout_width - 1, group->layout_height - 1 });
        return true;
    }
    const shape_st_t *record = &group->st[group->ord[shape]];
    shapes_look_t paint_was, paint_now;
    const shapes_look_t *alike = NULL;
    if (!((before->varies | now->varies) & RV_PAINT)) {
        run_look_of(&paint_was, before, was, 0);
        run_look_of(&paint_now, now, record, 0);
        if (!memcmp(&paint_was, &paint_now, sizeof paint_was)) {   /* run_look_make() zeroes the rest */
            alike = &paint_now;
            same |= RUN_SAME_PAINT;
        }
    }
    bool moved = false;
    for (uint32_t instance = 0, count = run_instances(record_run(group, record)); instance < count; instance++)
        moved |= run_repaint(group, shape, was, before, now, instance, same, alike, dirty);
    return moved;
}

/* The table run_update() holds run record `record` against: `before` while its box holds still, its places and sizes
 * kept; NULL after a resize or where it was read per frame. */
static const shapes_run_t *run_still(const shape_st_t *record, const shapes_run_t *before, bool all)
{
    return !all && ((record->c.bits & ST_STILL) || !(record->reads & 3u)) && !(before->varies & RV_LOOSE) ? before : NULL;
}

/* What an update moved, as READ_*: a frame that moved no named value moved only `tick`. */
static inline uint8_t update_due(bool frame, bool named) { return frame && !named ? READ_TICK : READ_STATE | READ_TICK; }

/* Run `shape` read again: every instance into a table, and instance 0 into the record the table is taken against;
 * the areas of the instances that changed are added to `dirty`. Everything is read after a resize (`all`); else only a run
 * that reads, and on a frame only one that reads `tick` or a name that moved. @req UI-59 */
/* @cost O(instances x instr) per update; instances <= 255 */
static void run_update(ctx_t *context, shapes_t *group, uint16_t shape, bool all, bool frame, bool named, shapes_dirty_t *dirty)
{
    shape_st_t *record = &group->st[group->ord[shape]];
    uint8_t reads = (uint8_t) ((record->reads | record->reads >> 2) & 3u);
    if (!all && !(reads && (!frame || named || (reads & READ_TICK)))) return;
    shapes_run_t *table = run_table(group, record_run(group, record)), before = *table, now = before;
    shape_st_t was = *record;
    shapes_trace_from(frame ? NULL : group, context->state);
    s_names_read = 0;
    uint8_t same = run_tabulate(context, group, shape, &now, run_still(record, &before, all), update_due(frame, named));
    s_tr_g = NULL;
    shape_t view;
    shape_ld_t points;
    shape_t *placed = shape_load(group, shape, &view, &points);
    if (!frame) {
        if (now.varies & RV_LOOSE) s_tr_bits = s_names_read = 0xFF;   /* instances left unread: any patch reads it again */
        shape_traced(group, shape, placed);
    }
    bool moved = !all && run_dirty(group, shape, &was, &before, &now, same, dirty);
    free(before.per);
    *table = now;
    shapes_cache_moved(group, shape, moved, all);
    if (moved) shape_moving(group, shape, placed);
}

static void shapes_snap_forget(shapes_t *g);

/* Shape `shape` when it is a run or a text, re-read as such; false for any other. */
/* @cost O(instances x instr) per update; as run_update */
static bool shape_update_kept(ctx_t *context, shapes_t *group, uint16_t shape, bool all, bool frame, bool named, shapes_dirty_t *dirty)
{
    if (group->run_count && !(group->ord[shape] & ORD_DYN) && record_run(group, &group->st[group->ord[shape]])) {
        run_update(context, group, shape, all, frame, named, dirty);
        return true;
    }
    if (!shape_text_record(group, shape)) return false;
    shape_text_update(context, group, shape, all, frame, named, dirty);
    return true;
}

/* Shape `position`, loaded into `shape` for a patch, as the shape_t it stands for when it is a record whose points read: its
 * node's runs on its stack line, its points due on what its box reads, and the picks and reads its paint resolved with.
 * Those runs; NULL for any other shape. */
/* @cost O(templates) per call; as point_runs_find */
static point_runs_t *record_points_open(const shapes_t *group, uint16_t position, shape_t *shape)
{
    if (group->ord[position] & ORD_DYN) return NULL;
    uint16_t record = group->ord[position];
    point_runs_t *runs = record_point_runs(group, &group->st[record]);
    if (!runs) return NULL;
    SHAPE_LINE(shape->ld)->pt_expr = runs->run;   /* read, never released: the stack line is not freed */
    SHAPE_LINE(shape->ld)->n_pt_expr = runs->count;
    shape->pts_dyn = shape->box_dyn & 3u;
    const uint16_t *slot = record_slot(group, record);
    if (slot) {
        shape->paint.picks = slot[TURN_HEAD + 2u * SHAPE_LINE(shape->ld)->n];
        shape->paint.reads = (uint8_t) slot[TURN_HEAD + 2u * SHAPE_LINE(shape->ld)->n + 1u];
    }
    return runs;
}

/* Record `record` after a patch, if record_points_open() gave `runs`: the pixels shape_eval() projected unless it stayed
 * hidden, and its paint's picks. */
/* @cost O(pts) per record; pts <= 16 */
static void record_points_keep(const shapes_t *group, uint16_t record, const point_runs_t *runs, const shape_t *shape)
{
    uint16_t *slot = runs ? record_slot(group, record) : NULL;
    if (!slot) return;
    if (!shape->hidden) record_pixels_keep(slot, SHAPE_LINE(shape->ld), shape->box.x2 - shape->box.x1 + 1, shape->box.y2 - shape->box.y1 + 1);
    slot[TURN_HEAD + 2u * SHAPE_LINE(shape->ld)->n] = shape->paint.picks;
    slot[TURN_HEAD + 2u * SHAPE_LINE(shape->ld)->n + 1u] = shape->paint.reads;
}

/* Shape `k` re-read if what it reads moved (everything, after a resize), the areas it left and took added to `d`. */
/* @cost O(instances x instr + ptx x instr) per shape; a run as shape_update_kept, a record as shape_eval */
static void shape_update(ctx_t *c, shapes_t *g, uint16_t k, bool all, bool frame, bool named, const uint8_t *keys,
                         shapes_dirty_t *d)
{
    bool is_dyn = g->ord[k] & ORD_DYN;
    if (!is_dyn && !all && !g->st[g->ord[k]].reads) return;   /* a record that reads nothing */
    if (shape_update_kept(c, g, k, all, frame, named, d)) return;
    shape_t one;
    shape_ld_t b;
    shape_t *sh = shape_load(g, k, &one, &b);
    point_runs_t *runs = record_points_open(g, k, sh);
    if (!shape_due(sh, all, frame, named)) return;
    if (!is_dyn && !all) record_place(g, g->ord[k], sh);   /* what it painted, to invalidate */
    bool had = sh->vis;
    area16_t before = sh->drawn;
    shape_paint_t paint = sh->paint;
    s_trace_key_read = shapes_trace;
    s_tr_g = frame ? NULL : g;   /* a frame reads what the last patch traced, but where `tick` or a name decides */
    s_tr_state = c->state;
    s_tr_bits = 0;
    s_names_read = 0;
    shape_outer(c, g, sh);
    bool moved = shape_eval(c, g, sh, all, is_dyn || runs, frame ? NULL : keys, tick_only(frame, named, all));
    s_tr_g = NULL;
    if (!frame) shape_traced(g, k, sh);
    if (!is_dyn) shape_keep(&g->st[g->ord[k]], sh, g->st[g->ord[k]].c.rep, record_kept_at(&g->st[g->ord[k]]));
    record_points_keep(g, g->ord[k], runs, sh);
    shapes_cache_moved(g, k, moved, all);
    if (!moved || all) return;
    shape_moving(g, k, sh);
    shape_dirty(d, sh, had, &before, &paint);
}

/* Whether a patch re-reads `shape`: it read a key that `moved`, or a `binding` name of `names` (any, unless the group
 * keeps which). */
static bool shape_keyed(const shapes_t *group, uint16_t shape, uint8_t moved, uint8_t names)
{
    if (!group->km) return true;
    uint8_t read = group->km[shape] & moved;
    return (read & (uint8_t) ~SHAPES_KEY_BIND)
        || ((read & SHAPES_KEY_BIND) && (!group->name_mask || (group->name_mask[shape] & names)));
}

/* records: a layout's pass keeps what each shape reads from the group's first key on, not from its second (shapes_key()),
 * so that the first patch after it reads only the shapes whose keys moved; the masks are made before the pass. */
static bool shapes_learn_open(shapes_t *g)
{
    if (g->km) return false;
    shapes_masks(g);
    return true;
}

/* After such a pass: a group that reads one key or none keeps no masks, as before. */
static void shapes_learn_close(shapes_t *g, bool learn)
{
    if (!learn || g->n_key >= 2 || g->n_bind >= 2 || g->fickle) return;
    free(g->km);
    g->km = NULL;
}

/* Whether a value no shape tracks moved: a `binding` name, or on a frame a component parameter that reads the clock. */
static inline bool shapes_named(const shapes_t *group, uint8_t names, bool frame) { return names || (frame && group->tick > 1); }

/* Re-reads what moves and invalidates what changed: everything after a resize (`all`), else a frame only reads `tick`
 * shapes unless a named value moved, and a patch (`keyed`) only the shapes that read a key or name that moved. */
/* @cost O(shapes x (ptx x instr)) per patch; shapes <= 1024 a group, only those whose keys moved (#1665) */
LUMILANG_HOT static int shapes_update(shapes_t *g, lumiv_t state, bool all, bool frame, bool keyed)
{
    if (g->layout_width < 0) return 0;
    if (group_frame(g)) shapes_snap_forget(g);   /* records it placed may move */
    ctx_t c;
    shapes_ctx(g, state, &c);
    uint8_t names = shapes_bindings(&c, g, frame);   /* a frame is never keyed nor a relayout */
    bool named = shapes_named(g, names, frame);
    g->pre_moved = false;
    uint8_t moved = keyed ? (uint8_t) (shapes_moved_keys(g, state) | (named || g->fickle ? SHAPES_KEY_BIND : 0u)) : 0xFF;
    if (!moved) return 0;
    shapes_dirty_t d;
    d.n = 0;
    s_shapes_moved = false;
    for (uint16_t k = 0; k < g->n; k++)
        if (!keyed || shape_keyed(g, k, moved, g->fickle ? 0xFF : names)) shape_update(&c, g, k, all, frame, named, keyed ? &moved : NULL, &d);
    shapes_looks_drop(g);
    if (s_shapes_moved && g->mov) g->mov[0] = lv_tick_get();
    dirty_flush(g, &d);
    return d.n;
}

static shapes_t *s_shapes_pending;

/* Drained at LV_EVENT_REFR_START; the request resumes a refresh timer LVGL paused with nothing to draw. */
/* @lv-obj-del FH1 shapes_pend.arm: lv_obj_get_display -> none */
static void shapes_pend(shapes_t *g)
{
    if (g->pending) return;
    g->pending = true;
    g->next = s_shapes_pending;
    s_shapes_pending = g;
    /* @lv-obj-del FH1 group_display: lv_obj_get_display -> surface_frame_request */
    surface_frame_request();
}

/* Coalesced: ease slots and `tick` each run per frame, the group re-reads once at REFR_START. */
/* @cost O(shapes x ptx x instr) per patch; shapes <= 1024, only those whose keys moved (#1665) */
static void group_patch(shapes_t *g, lumiv_t state, int *moved)
{
    if (s_ease_mode == EASE_FRAME) shapes_pend(g);
    else if (shapes_update(g, state, false, false, true) && moved) (*moved)++;
}

/* @cost O(groups x shapes x ptx x instr) per frame; groups pended this frame, shapes <= 1024 each */
static void shapes_flush_pending(void)
{
    if (!LUMILANG_SHAPES) return;   /* the part is left out */
    while (s_shapes_pending) {
        shapes_t *g = s_shapes_pending;
        s_shapes_frame = g->tick;
        s_shapes_pending = g->next;
        g->pending = false;
        lumiv_t state = lumilang_live_state(g->doc);
        if (!s_scene_frame || !s_scene_frame(g, state)) shapes_update(g, state, false, !g->child_eased, false);
        g->child_eased = false;
    }
    s_shapes_frame = false;
}

/* @cost O(groups) per call; groups = groups pended this frame, a linked list */
static void shapes_unpend(shapes_t *g)
{
    for (shapes_t **at = &s_shapes_pending; *at; at = &(*at)->next) {
        if (*at != g) continue;
        *at = g->next;
        return;
    }
}

/* An ease slot inside the group's subtree, in its scope, moves it; one that is not a named value moves every shape. */
/* @cost O(binds) per call; binds <= 8 */
static bool group_feeds(shapes_t *g, uint16_t binding, uint16_t scope)
{
    if (!g || binding <= g->node || binding >= g->end || scope != LUMIS_INDEX(g->scope)) return false;
    bool named = false;
    for (uint8_t k = 0; k < g->n_bind; k++) named |= group_bind(g)[k].h == binding;
    g->child_eased |= !named;
    return true;
}

static void shapes_frame_cb(void *var, int32_t v)
{
    (void) v;
    shapes_pend(var);
}

/* ------------------------------------------------------- stated defaults --- */

static void drop_bit(uint8_t *bits, uint16_t h) { bits[h >> 3] |= (uint8_t) (1u << (h & 7u)); }

/* `at` stated as the centre, [50, 50]. */
static bool at_centre(const luminode_doc_t *d, uint16_t at)
{
    uint16_t x = at && luminode_type(d, at) == LUMIN_ARRAY ? luminode_first(d, at) : 0, y = x ? luminode_next(d, x) : 0;
    return y && !luminode_next(d, y) && luminode_type(d, x) == LUMIN_INT && luminode_type(d, y) == LUMIN_INT && luminode_int(d, x) == 50
        && luminode_int(d, y) == 50;
}

/* A side stated as the whole of the group's: "100%" or "fill". */
static bool side_full(const luminode_doc_t *d, uint16_t v)
{
    int vv = v ? luminode_vocab(d, v) : LUMIVV_FREE;
    return (vv == LUMIVV_PCT && luminode_int(d, v) == 10000) || vv == LUMIVV_FILL;
}

/* What shape `s` keeps no node for: `at` [50, 50], and a full `width`/`height` unless a class or its own style could
 * state a size its own value would have hidden. */
/* @cost O(keys) per call; keys of one state object */
static void shape_defaults(const luminode_doc_t *d, uint16_t s, bool class_sized, uint8_t *bits)
{
    uint16_t at = luminode_get(d, s, LUMIK_AT), own = luminode_get(d, s, LUMIK_STYLE);
    if (at_centre(d, at)) drop_bit(bits, at);
    if (class_sized || (own && states_size(d, own))) return;
    uint16_t w = luminode_get(d, s, LUMIK_WIDTH), h = luminode_get(d, s, LUMIK_HEIGHT);
    if (side_full(d, w)) drop_bit(bits, w);
    if (side_full(d, h)) drop_bit(bits, h);
}

/* Whether any class of the document, or of one of its components, states a size. */
/* @cost O(comps x keys) per build; comps = component definitions */
static bool classes_size(const luminode_doc_t *d)
{
    uint16_t root = luminode_root(d), cls = luminode_get(d, root, LUMIK_CLASSES);
    if (cls && states_size(d, cls)) return true;
    for (uint16_t c = luminode_first(d, luminode_get(d, root, LUMIK_COMPONENTS)); c; c = luminode_next(d, c))
        if ((cls = luminode_type(d, c) == LUMIN_OBJECT ? luminode_get(d, c, LUMIK_CLASSES) : 0) && states_size(d, cls)) return true;
    return false;
}

/* Group `g`'s children, and every repeat's in it, marked in `*bits`, allocated on the first: false with no memory for it. */
/* @cost O(shapes x keys) per build; shapes <= 1024 a group */
static bool group_defaults(const luminode_doc_t *d, uint16_t g, bool class_sized, uint8_t **bits)
{
    for (uint16_t s = luminode_first(d, luminode_get(d, g, LUMIK_CHILDREN)); s; s = luminode_next(d, s)) {
        if (luminode_type(d, s) != LUMIN_OBJECT) continue;
        uint16_t kt = luminode_get(d, s, LUMIK_TYPE);
        if (kt && luminode_vocab(d, kt) == LUMIVV_REPEAT) {
            if (!group_defaults(d, s, class_sized, bits)) return false;
            continue;
        }
        if (!*bits && !(*bits = lumilang_calloc((d->n + 7u) / 8u, 1))) return false;
        shape_defaults(d, s, class_sized, *bits);
    }
    return true;
}

/* A document's shapes children keep no node for a value they state as its default: Gaudi's 224 polygons each
 * stated all three. Before anything keeps a handle; with no memory for the marks, nothing is dropped, nor when what
 * would go is too little to pay for moving the nodes after it. Whether any class states a size, which shape_size()
 * reads. @req UI-59 */
/* Whether `bits` (n of them) marks at least `min`. */
/* @cost O(n / 8) per call; n = shapes marked */
static bool marks_reach(const uint8_t *bits, unsigned n, unsigned min)
{
    unsigned marked = 0;
    for (unsigned k = 0; k < (n + 7u) / 8u && marked < min; k++) marked += (unsigned) __builtin_popcount(bits[k]);
    return marked >= min;
}

#define SHAPES_DROP_MIN 32   /* members: under it moving every node after the first costs more than it gives back */
/* @cost O(groups x shapes x keys) per build; bounded: each group's children are walked once */
static bool shapes_drop_defaults(luminode_doc_t *d)
{
    if (!LUMILANG_SHAPES) return true;   /* the part is left out: no shape reads the proof */
    uint16_t root = luminode_root(d), tree = root ? luminode_get(d, root, LUMIK_ROOT) : 0;
    bool class_sized = root && classes_size(d);
    uint8_t *bits = NULL;
    bool ok = tree && luminode_container(luminode_meta(d, tree));
    for (uint16_t g = tree, end = ok ? (uint16_t) (tree + luminode_at(d, tree)->pl) : 0; ok && g < end;) {
        uint16_t f = luminode_type(d, g) == LUMIN_OBJECT ? luminode_first(d, g) : 0;   /* `type` first, as written: else no drop */
        if (!f || luminode_key(d, f) != LUMIK_TYPE || luminode_vocab(d, f) != LUMIVV_SHAPES) { g = luminode_step(d, g); continue; }
        ok = group_defaults(d, g, class_sized, &bits);
        g = (uint16_t) (g + luminode_at(d, g)->pl);
    }
    if (ok && bits && marks_reach(bits, d->n, SHAPES_DROP_MIN)) luminode_drop(d, bits);
    free(bits);
    return class_sized;
}

/* ------------------------------------------------------------ drawing --- */

/* @cost O(w x h) per draw; as paint_draw */
static void shape_draw_box(lv_layer_t *layer, const shape_paint_t *p, const lv_area_t *a)
{
    /* The whole node's `opa`, under its ancestors' (the layer's). */
    lv_opa_t opacity = layer->opa < LV_OPA_MAX ? LV_OPA_MIX2(p->opa, layer->opa) : p->opa;
    if (!p->radius && !p->border_w && p->ramp.direction == LV_GRAD_DIR_NONE   /* a plain box: its colour alone, no descriptor */
        && box_fill_direct(layer, p->bg, opacity < LV_OPA_MAX ? LV_OPA_MIX2(p->bg_opa, opacity) : p->bg_opa, a)) return;
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.radius = p->radius;
    d.bg_color = p->bg;
    d.bg_opa = p->bg_opa;
    d.border_width = p->border_w;
    d.border_color = p->border;
    d.border_opa = p->border_w ? LV_OPA_COVER : LV_OPA_TRANSP;
    d.border_side = LV_BORDER_SIDE_FULL;
    /* @lv-obj-del FH1 shape_draw_box.arm: lv_obj_init_draw_rect_dsc -> none */
    if (opacity < LV_OPA_MAX) {
        d.bg_opa = LV_OPA_MIX2(d.bg_opa, opacity);
        d.border_opa = LV_OPA_MIX2(d.border_opa, opacity);
    }
    if (p->ramp.direction != LV_GRAD_DIR_NONE && d.bg_opa > LV_OPA_MIN) {   /* the kernel's ramp, under the border */
        paint_ramp_draw(layer, p->bg, &p->ramp, d.bg_opa, a, a, p->radius);
        d.bg_opa = LV_OPA_TRANSP;
    }
    lv_draw_rect(layer, &d, a);
}

#if LUMILANG_LIGHTS
/* A light: a box whose class states `fill-glow`, drawn by the fill's kernel as a flat fill of its `background-color` at
 * shape_draw_box()'s fill opacity (paint_draw()): the ellipse inscribed in `box`, dithered, a stipple on two inks, no
 * border and no hairline. A shapes child is never its own cache surface. @req UI-134 */
/* @cost O(w x h) per draw; as paint_draw */
static void shape_draw_light(lv_layer_t *layer, const shape_paint_t *paint, const lv_area_t *box)
{
    const paint_t light = { .recipe = { .light = paint->light }, .stop = { paint->bg },
                            .opacity = paint->opa < LV_OPA_MAX ? LV_OPA_MIX2(paint->bg_opa, paint->opa) : paint->bg_opa };
    paint_draw(layer, &light, box, 0);
}
#endif

/* @cost O(pts x rows x w) per shape draw; as line_draw_in */
LUMILANG_HOT static void shape_draw(const shape_t *sh, lv_layer_t *layer, const lv_area_t *cc, uint32_t snap)
{
    lv_area_t a = area16_on_screen(sh->box, cc);
#if LUMILANG_LIGHTS
    if (!SHAPE_LINE(sh->ld) && sh->paint.light.glow) {
        shape_draw_light(layer, &sh->paint, &a);
        return;
    }
#endif
    if (!SHAPE_LINE(sh->ld)) {
        shape_draw_box(layer, &sh->paint, &a);
        return;
    }
    lv_opa_t opacity = layer->opa < LV_OPA_MAX ? LV_OPA_MIX2(sh->paint.opa, layer->opa) : sh->paint.opa;   /* the class's `opacity` on fill and stroke alike (#1658), under its ancestors' */
    if (SHAPE_LINE(sh->ld)->closed) line_fill(SHAPE_LINE(sh->ld), layer, &a, NULL, opacity, snap);
    if (SHAPE_LINE(sh->ld)->stroke) line_draw_segments(SHAPE_LINE(sh->ld), layer, &a, line_track_color(SHAPE_LINE(sh->ld)), opacity, NULL);
}

/* ------------------------------------------------------- shared edges --- */

/* An edge two polygons of one pass both have, keyed by its ends in either order: the last shape drawing it. A
 * polygon whose edge a later one shares fills that edge hard and outward, and the later one's soft edge blends
 * over it, not over the background: no seam. @req UI-93 */
typedef struct { int16_t ax, ay, bx, by; uint16_t last; } shared_edge_t;
typedef struct { shared_edge_t *e; uint32_t cap; } shared_edges_t;
#define EDGE_NONE UINT16_MAX   /* an empty slot's `last`, and a slot index for an edge not kept */

/* Laid out against the group's box (shapes_box()), evaluating every child, when that box's size moved. */
/* @cost O(shapes x ptx x instr) per layout; shapes <= 1024 */
/* @lv-obj-del FH1 shapes_resized: lv_obj_get_content_height lv_obj_get_content_width -> shapes_layout */
/* @lv-obj-del FH1 shapes_layout.arm: lv_obj_get_coords -> none */
static bool shapes_layout(shapes_t *g)
{
    lv_area_t box, coords;
    group_coords(g, &coords, &box);
    g->inset_x = (int16_t) (box.x1 - coords.x1);
    g->inset_y = (int16_t) (box.y1 - coords.y1);
    int32_t width = lv_area_get_width(&box), height = lv_area_get_height(&box);
    if (width == g->layout_width && height == g->layout_height) return false;
    g->layout_width = (int16_t) clampi(width, 0, INT16_MAX);
    g->layout_height = (int16_t) clampi(height, 0, INT16_MAX);
    shapes_snap_forget(g);   /* laid out in a refresh: its shared edges are read again */
    bool learn = shapes_learn_open(g);
    shapes_update(g, lumilang_live_state(g->doc), true, false, false);
    shapes_learn_close(g, learn);
    return true;
}

/* ------------------------------------------------- the static layer --- */

/* `cache` on a group reading `tick`: the shapes under its first moving one are drawn once into a cache and blitted
 * under it each frame, not rasterised again (#1660). Exact only over one flat colour, so the cache is made where
 * nothing but an opaque ancestor's plain background lies under the group: a translucent, transformed or custom-drawn
 * object between them, or a lower sibling over it, and the group draws directly. @req UI-59 @req UI-94 */
#if LUMILANG_TEST_COUNTERS
uint32_t lumilang_shapes_drawn;
#endif

/* What shape `k` reads: READ_* of its box, paint and points. */
static uint8_t shape_reads(const shapes_t *g, uint16_t k)
{
    if (!(g->ord[k] & ORD_DYN)) return (uint8_t) (g->st[g->ord[k]].reads | g->st[g->ord[k]].reads >> 2);
    const shape_t *sh = &g->dyn[g->ord[k] & ~ORD_DYN];
    return sh->box_dyn | sh->paint_dyn | sh->pts_dyn;
}

/* Shapes [0, pre) read no `tick`: a frame moves none of them. Worth a cache only with a shape above them that does. A
 * template's parts stay on one side, drawn instance-major. */
/* @cost O(shapes) per call; shapes <= 1024; bounded: a template's parts count among them */
static void shapes_prefix(shapes_t *g)
{
    uint16_t k = 0;
    for (uint16_t parts; k < g->n; k = (uint16_t) (k + parts)) {
        uint8_t reads = 0;
        parts = shape_parts(g, k);
        for (uint16_t part = 0; part < parts; part++) reads |= shape_reads(g, (uint16_t) (k + part));
        if (reads & READ_TICK) break;
    }
    g->pre = g->tick && k < g->n ? k : 0;
}

#define KEPT_FINE_SHIFT 7   /* a float's bounds in 1/128 %, a unit either side of it */
#define KEPT_FINE_REACH (1 << 17)   /* past 1024 % or 8192 px a record is not culled: the products stay in 32 bits */

/* A line record's points, a pair each: uint16 hundredths of a percent of its box, two floats, or int16 pixels. */
enum { KEPT_HUNDREDTHS, KEPT_FLOATS, KEPT_PIXELS };

/* The point value at `at` of pairs of `kind`, in its own unit (a float in 1/128 %). */
LUMIV_INLINE int32_t kept_value(const uint16_t *pairs, unsigned at, unsigned kind)
{
    return kind == KEPT_FLOATS ? line_fixed(((const float *) pairs)[at], KEPT_FINE_SHIFT) : kind ? (int16_t) pairs[at] : pairs[at];
}

/* Where a record's points are read: its pairs, of `kind`, in `unit`ths of its box (`width` x `height`; 1 x 1 for pixels),
 * from its document's packed pairs when `doc`. */
typedef struct { const uint16_t *pairs; const luminode_doc_t *doc; unsigned kind; int32_t width, height, unit; } kept_walk_t;

/* `walk` set for `record`: the pixels its slot keeps for its box and turn, else, unturned, its kept pairs or its document's
 * packed pairs; false if they cannot be placed (turned, empty, or floats on a box past 8192 px). */
LUMIV_INLINE bool kept_walk_of(const shapes_t *group, const shape_st_t *record, kept_walk_t *walk)
{
    *walk = (kept_walk_t) { record_slot(group, (uint16_t) (record - group->st)), NULL, KEPT_PIXELS,
                            record->x2 - record->x1 + 1, record->y2 - record->y1 + 1, 1 };
    if (walk->pairs && slot_keyed(walk->pairs, slot_key(walk->width, walk->height, record->l.rot))) {
        walk->pairs += TURN_HEAD;
        walk->width = walk->height = 1;   /* pixels already */
        return true;
    }
    uint32_t turn;
    memcpy(&turn, &record->l.rot, sizeof turn);
    if ((turn & 0x7FFFFFFFu) || walk->width <= 0 || walk->height <= 0) return false;
    int32_t at = record_kept_at(record);
    walk->pairs = group_kept(group) + 2u * (uint32_t) (at & KEPT_AT_MAX);
    if (at < 0) walk->doc = group->doc;   /* its pairs are its document's */
    walk->kind = at > 0 && (at & KEPT_FINE) ? KEPT_FLOATS : KEPT_HUNDREDTHS;
    if (walk->kind && (walk->width > 8192 || walk->height > 8192)) return false;
    walk->unit = walk->kind ? 100 << KEPT_FINE_SHIFT : 10000;
    return true;
}

/* `past` (bit k: every point so far is past side k of `side`: left, right, top, bottom) kept for the `run` points at
 * `pairs`, stopping at the first point inside; -1 for a float far off the box. */
/* @cost O(run) per call; run <= 32 */
LUMIV_INLINE int kept_run_past(const kept_walk_t *walk, const uint16_t *pairs, unsigned run, const int32_t side[4], unsigned past)
{
    for (unsigned at = 0; past && at < 2u * run; at += 2) {
        int32_t across = kept_value(pairs, at, walk->kind), down = kept_value(pairs, at + 1, walk->kind);
        if (walk->kind == KEPT_FLOATS && (LV_ABS(across) > KEPT_FINE_REACH || LV_ABS(down) > KEPT_FINE_REACH)) return -1;   /* far off the box */
        across = across * walk->width / walk->unit, down = down * walk->height / walk->unit;   /* pixels from the box's corner */
        past &= (unsigned) (across < side[0]) | (unsigned) (across > side[1]) << 1 | (unsigned) (down < side[2]) << 2
                | (unsigned) (down > side[3]) << 3;
    }
    return (int) past;
}

/* True if each of `record`'s points lies past the same side of `side`, read in runs: kept pairs or pixels one run, its
 * document's packed pairs one run a node chunk. */
/* @cost O(pts) per record; pts <= 32, a record that meets the clip stops at its first point inside it; bounded: the runs split the points, each scanned once by kept_run_past */
LUMIV_INLINE bool kept_points_past(const shape_st_t *record, const kept_walk_t *walk, const int32_t side[4])
{
    const uint16_t *pairs = walk->pairs;
    int past = 15;
    for (unsigned done = 0, run; done < st_points(record); done += run) {
        run = st_points(record) - done;
        if (walk->doc) {   /* there a node lies as a kept pair does, x in km, y in pl */
            uint32_t node = record->l.pts + 1u + done;
            run = LV_MIN(run, LUMINODE_NODE_CHUNK - (node & (LUMINODE_NODE_CHUNK - 1u)));
            pairs = &luminode_nd(walk->doc, (uint16_t) node)->km;
        }
        past = kept_run_past(walk, pairs, run, side, (unsigned) past);
        if (past <= 0) return false;
    }
    return true;
}

/* True if `record` paints nothing in `clip`: it is hidden, or each of its points lies past the same side of `clip`, by
 * line_paint_box()'s margin and a pixel for rounding (three for floats). Its points (kept_walk_of()) are each placed in
 * pixels from the box's corner by truncated division, so a record that meets `clip` stops at its first point inside it. */
/* @cost O(pts) per record; pts <= 32, a record that meets the clip stops at its first point inside it */
static inline bool record_kept_outside(const shapes_t *group, const shape_st_t *record, const lv_area_t *content,
                                       const lv_area_t *clip)
{
    if (record->flags & ST_HIDDEN) return true;   /* it paints nothing anywhere */
    if ((record->flags & ST_BOX) || !st_points(record)) return false;
    if (clip->x1 <= content->x1 && clip->x2 >= content->x2 && clip->y1 <= content->y1 && clip->y2 >= content->y2)
        return false;   /* `clip` holds the group's box: only a record painting off it could be culled */
    kept_walk_t walk;
    if (!kept_walk_of(group, record, &walk)) return false;
    int32_t margin = LV_MAX(LUMILANG_LINE_EXT_DRAW, record->l.width / 2 + 2) + 1 + 2 * (walk.kind == KEPT_FLOATS);
    int32_t x = content->x1 + record->x1, y = content->y1 + record->y1;
    const int32_t side[4] = { clip->x1 - margin - x, clip->x2 + margin - x, clip->y1 - margin - y, clip->y2 + margin - y };
    return kept_points_past(record, &walk, side);
}
_Static_assert(sizeof(luminode_t) == 2 * sizeof(uint16_t), "a node is a pair as a kept pair is: x in km, y in pl");

/* Shape `k` placed, if it paints inside `clip` (screen coordinates). */
/* @cost O(pts) per shape; pts <= LUMILANG_POINTS_MAX_EXPANDED */
LUMILANG_HOT static shape_t *shape_in(const shapes_t *g, uint16_t k, shape_t *one, shape_ld_t *b, const lv_area_t *cc,
                         const lv_area_t *clip)
{
    if (!(g->ord[k] & ORD_DYN) && record_kept_outside(g, &g->st[g->ord[k]], cc, clip)) return NULL;   /* not even loaded */
    shape_t *sh = shape_load(g, k, one, b);
    if (!(g->ord[k] & ORD_DYN)) record_place(g, g->ord[k], sh);   /* a record: its pixels, in this call's stack */
    if (!sh->vis) return NULL;
    lv_area_t abs = area16_on_screen(sh->drawn, cc);
    return line_area_clip(&abs, clip) ? sh : NULL;
}

static uint32_t edge_hash(const shared_edge_t *k)
{
    uint32_t h = (uint32_t) k->ax * 0x9E3779B1u ^ (uint32_t) k->ay * 0x85EBCA77u;
    return h ^ (uint32_t) k->bx * 0xC2B2AE3Du ^ (uint32_t) k->by * 0x27D4EB2Fu;
}

/* A table for `n` edges, at most three quarters full, and `n` slots; false holding nothing (past 49 K points a slot no
 * longer fits a uint16: no shared edges). */
/* @cost O(n) per table; n <= 49 K edges */
static bool shared_edges_new(shared_edges_t *t, uint16_t **slot, uint32_t n)
{
    uint32_t cap = n + n / 3 + 1;
    if (n < 2 || cap >= EDGE_NONE) return false;
    *t = (shared_edges_t) { malloc(cap * sizeof *t->e), cap };
    *slot = malloc(n * sizeof **slot);
    if (t->e && *slot) {
        for (uint32_t i = 0; i < cap; i++) t->e[i].last = EDGE_NONE;
        return true;
    }
    free(*slot);
    free(t->e);
    return false;
}

static bool fits16(lv_point_precise_t p) { return p.x >= INT16_MIN && p.x <= INT16_MAX && p.y >= INT16_MIN && p.y <= INT16_MAX; }

/* The slot of edge (ax, ay)-(bx, by), ends ordered so both polygons find one key; EDGE_NONE past a full table. */
/* @cost O(1) per edge; bounded: open addressing, the table is sized to the edges */
static uint16_t edge_slot_of(shared_edges_t *t, int16_t ax, int16_t ay, int16_t bx, int16_t by)
{
    shared_edge_t k = ax > bx || (ax == bx && ay > by) ? (shared_edge_t) { bx, by, ax, ay, 0 } : (shared_edge_t) { ax, ay, bx, by, 0 };
    for (uint32_t i = edge_hash(&k) % t->cap, n = 0; n < t->cap; i = i + 1 == t->cap ? 0 : i + 1, n++) {
        shared_edge_t *e = &t->e[i];
        if (e->last == EDGE_NONE) { *e = k; return (uint16_t) i; }
        if (e->ax == k.ax && e->ay == k.ay && e->bx == k.bx && e->by == k.by) return (uint16_t) i;
    }
    return EDGE_NONE;
}

/* edge_slot_of() for edge p-q; EDGE_NONE off any glass. */
static uint16_t edge_slot(shared_edges_t *t, lv_point_precise_t p, lv_point_precise_t q)
{
    if (!fits16(p) || !fits16(q)) return EDGE_NONE;
    return edge_slot_of(t, (int16_t) p.x, (int16_t) p.y, (int16_t) q.x, (int16_t) q.y);
}

/* Point `index` (< n) of `sh`'s polygon in the group's content box. */
static lv_point_precise_t shape_pt(const shape_t *sh, unsigned index)   // namecheck: ok shape_pt and sh as before; only the index widened
{
    const lv_point_precise_t *point = &SHAPE_LINE(sh->ld)->pt[index];
    return (lv_point_precise_t) { point->x + sh->box.x1, point->y + sh->box.y1 };
}

/* What this refresh redraws: its invalid areas' bounds, or the whole screen when LVGL says nothing. */
/* @cost O(areas) per call; areas <= 32 (LVGL's invalid areas) */
static lv_area_t refresh_area(void)
{
    lv_display_t *d = lv_refr_get_disp_refreshing();
    lv_area_t a = { 0, 0, -1, -1 };
    for (uint32_t i = 0; d && i < d->inv_p; i++) {
        if (d->inv_area_joined[i]) continue;
        if (a.x2 < a.x1) a = d->inv_areas[i];
        else area_join(&a, &d->inv_areas[i]);
    }
    if (a.x2 < a.x1) a = (lv_area_t) { INT16_MIN, INT16_MIN, INT16_MAX, INT16_MAX };
    return a;
}

/* Shape `k`'s points if it is a filled polygon a mask can mark (SNAP_POINTS_MAX), read off its record without placing it;
 * else 0, and its shared edges stay soft. */
LUMILANG_HOT static uint8_t shape_poly_n(const shapes_t *g, uint16_t k)
{
    if (g->ord[k] & ORD_DYN) {
        const line_draw_t *ld = SHAPE_LINE(g->dyn[g->ord[k] & ~ORD_DYN].ld);
        return ld && ld->closed && ld->n <= SNAP_POINTS_MAX ? (uint8_t) ld->n : 0;
    }
    const shape_st_t *t = &g->st[g->ord[k]];
    return (t->flags & (ST_BOX | ST_CLOSED)) == ST_CLOSED ? st_points(t) : 0;
}

static shapes_t **s_snap_held;   /* the groups holding masks or a frame this refresh */
static uint16_t s_n_held, s_cap_held;

/* `group` among the groups whose masks and frame go at the refresh's end; false if it cannot be noted (then it holds
 * none). */
static bool shapes_hold(shapes_t *group)
{
    if (group->snap || group_frame(group)) return true;
    if (s_n_held == s_cap_held) {
        uint16_t cap = s_cap_held ? 2 * s_cap_held : 4;
        shapes_t **held = realloc(s_snap_held, cap * sizeof *held);
        if (!held) return false;
        s_snap_held = held;
        s_cap_held = cap;
    }
    s_snap_held[s_n_held++] = group;
    return true;
}

#define FRAME_BYTES_MAX 16384u   /* past it a refresh places each instance per band, as with no frame */

/* `placed` noted in `place`, its pixels from px[*at] on; false where a pixel leaves int16. */
/* @cost O(pts) per instance; pts <= 16 */
static bool frame_note(struct shapes_frame *frame, frame_place_t *place, const shape_t *placed, uint16_t *at)
{
    *place = (frame_place_t) { { 0, 0, -1, -1 }, { 0, 0, -1, -1 }, *at };
    if (!placed->vis) return true;
    for (unsigned point = 0; SHAPE_LINE(placed->ld) && point < SHAPE_LINE(placed->ld)->n; point++) {
        lv_point_precise_t pixel = SHAPE_LINE(placed->ld)->pt[point];
        if (pixel.x < INT16_MIN || pixel.x > INT16_MAX || pixel.y < INT16_MIN || pixel.y > INT16_MAX) return false;
        frame->px[(*at)++] = (int16_t) pixel.x;
        frame->px[(*at)++] = (int16_t) pixel.y;
    }
    place->drawn = placed->drawn;
    place->box = placed->box;
    return true;
}

/* A frame's bytes for every run instance of `group`: places, pixel words, and a slot and a span a run; 0 past FRAME_BYTES_MAX or
 * what its uint16 indexes reach. */
/* @cost O(records) per refresh; records <= 1024 */
static size_t frame_bytes(const shapes_t *group, uint32_t *words, uint32_t *places)
{
    *words = *places = 0;
    for (uint16_t record = 0; record < group->n_st; record++) {
        const shapes_rep_t *run = record_run(group, &group->st[record]);
        uint32_t count = run ? run_instances(run) : 0u;
        *places += count;
        *words += group->st[record].flags & ST_BOX ? 0u : count * 2u * st_points(&group->st[record]);
    }
    size_t bytes = sizeof(struct shapes_frame) + *words * sizeof(int16_t) + *places * sizeof(frame_place_t)
                 + 3u * group->run_count * sizeof(uint16_t);   /* each run's first place and its span */
    return bytes > FRAME_BYTES_MAX || *words > UINT16_MAX || *places > UINT16_MAX ? 0u : bytes;
}

/* What frame_run() culls a run's instances by, set once a run (frame_cull_open()): the frame's cut in the group's content
 * box (less the record's box origin where every instance keeps that box: `fixed`), and line_paint_box()'s margin for each
 * paint the table names (one where it names none); `on` false where only placing tells (a shadow, read per frame). */
typedef struct {
    lv_area_t near;
    int32_t margin[RUN_LOOKS];
    const int16_t *pixels;   /* the table's pixels (run_pixels_head()) where it keeps them (RV_PIXELS); NULL: none */
    const uint8_t *paint;    /* its paint indexes (RV_PAINT), kept once a `period`; NULL: none */
    uint8_t period, points;
    bool on, fixed;
} frame_cull_t;

/* @cost O(looks) per run; looks <= RUN_LOOKS */
static void frame_cull_open(frame_cull_t *cull, const shapes_run_t *table, const shape_st_t *record, const lv_area_t *cut,
                            const lv_area_t *content)
{
    cull->on = cut->x1 <= cut->x2 && !(table->varies & RV_LOOSE);
    cull->fixed = !(table->varies & (RV_PLACE | RV_SIZE)) && !table->step_x && !table->step_y;
    int32_t dx = content->x1 + (cull->fixed ? record->x1 : 0), dy = content->y1 + (cull->fixed ? record->y1 : 0);
    cull->near = (lv_area_t) { cut->x1 - dx, cut->y1 - dy, cut->x2 - dx, cut->y2 - dy };
    cull->pixels = cull->on && (table->varies & RV_PIXELS) ? run_pixels_head(table) : NULL;
    cull->paint = cull->on && (table->varies & RV_PAINT) ? (const uint8_t *) run_part(table, PART_PAINT) : NULL;
    cull->period = table->period;
    cull->points = cull->pixels ? st_points(record) : 0u;
    uint8_t looks = (table->varies & RV_PAINT) ? run_looks(table) : 0u;
    const shapes_look_t *look = looks ? (const shapes_look_t *) run_part(table, PART_LOOKS) : NULL;
    cull->margin[0] = LV_MAX(LUMILANG_LINE_EXT_DRAW, record->l.width / 2 + 2);
    for (uint8_t at = 0; at < looks; at++) {
        cull->on &= !look[at].paint.shadow;
        cull->margin[at] = LV_MAX(LUMILANG_LINE_EXT_DRAW, look[at].width / 2 + 2);
    }
}

/* True if box `box` of an instance of `record` paints nothing in `cull`'s area: a box's or a text's `drawn` is its box. */
static inline bool box_outside(area16_t box, const shape_st_t *record, const frame_cull_t *cull)
{
    const lv_area_t *area = &cull->near;
    int32_t dx = cull->fixed ? record->x1 : 0, dy = cull->fixed ? record->y1 : 0;   /* `near` is the record's then */
    return box.x1 - dx > area->x2 || box.x2 - dx < area->x1 || box.y1 - dy > area->y2 || box.y2 - dy < area->y1;
}

/* True if line instance `instance` of `table`'s run paints nothing in `cull`'s area, told from the table without placing
 * it: `drawn` as shape_bounds() makes it, its kept pixels (RV_PIXELS) grown by line_paint_box()'s margin; false where
 * only placing tells (points projected). */
/* @cost O(pts) per instance; pts <= RUN_PIXEL_POINTS */
static bool run_outside(const shapes_run_t *table, const shape_st_t *record, uint32_t instance, const frame_cull_t *cull)
{
    if (!cull->pixels) return false;
    const lv_area_t *area = &cull->near;
    lv_area_t span;
    run_pixels_span(cull->pixels, cull->points, instance, &span);
    int32_t margin = cull->margin[cull->paint ? cull->paint[cull->period ? instance % cull->period : instance] : 0u];
    if (!cull->fixed) {
        area16_t box;
        run_box(table, record, instance, &box);
        lv_area_move(&span, box.x1, box.y1);
    }
    return span.x1 - margin > area->x2 || span.x2 + margin < area->x1 || span.y1 - margin > area->y2 || span.y2 + margin < area->y1;
}

/* Instance `instance` of `table`'s run (over `record`) placed into `placed` for frame_run(), unless it paints nothing in
 * `cull`'s area; a box's or a text's at its box from where the table keeps it (`at`, run_kept_at()). NULL: noted empty. */
/* @cost O(pts) per instance; pts <= RUN_PIXEL_POINTS */
static shape_t *frame_place(shapes_t *group, ctx_t *context, uint16_t shape, const shapes_run_t *table, const shape_st_t *record,
                            const frame_cull_t *cull, uint32_t instance, uint32_t at, shape_t *placed, shape_t *view, shape_ld_t *line)
{
    area16_t box;
    bool boxed = record->flags & ST_BOX;
    if (boxed) box = run_box_kept(table, record, instance, at);
    if (cull->on && (boxed ? box_outside(box, record, cull) : run_outside(table, record, instance, cull))) return NULL;
    return run_place_at(table, record, placed, instance, boxed ? &box : NULL) ? placed : run_instance(context, group, shape, instance, view, line);
}

/* Every instance of `run`, the template at `shape`, noted in `frame` from place *place and pixel *pixels on, those
 * painting nothing in the frame's cut noted empty, and the span from the first that paints to past the last; a box's or a
 * text's place `at` its rank where its table keeps it (run_kept_at(), counted along); false where one leaves int16. */
/* @cost O(instances x (pts + instr)) per refresh; instances <= 1024, pts <= 16; bounded: placing one loops its <= 16 points */
static bool frame_run(shapes_t *group, struct shapes_frame *frame, ctx_t *context, const lv_area_t *content, uint16_t shape,
                      const shapes_rep_t *run, uint16_t *place, uint16_t *pixels)
{
    frame->slot[RUN_SLOT(run->run)] = *place;
    shape_t view;
    shape_ld_t line;
    shape_t *template = shape_load(group, shape, &view, &line);
    const shape_st_t *record = &group->st[group->ord[shape]];
    const shapes_run_t *table = run_table(group, run);
    const uint32_t *hide = (table->varies & (RV_HIDE | RV_LOOSE)) == RV_HIDE ? run_part(table, PART_HIDE) : NULL;
    uint32_t count = run_instances(run), next = 1;   /* the rank of the next shown instance past the first */
    bool ranked = (record->flags & ST_BOX) && run_kept(table, count) < count;
    frame_cull_t cull;
    lv_area_t cut = area_wide(frame->cut);
    frame_cull_open(&cull, table, record, &cut, content);
    uint16_t *span = &frame->slot[group->run_count + 2u * RUN_SLOT(run->run)];
    span[0] = span[1] = 0;
    for (uint32_t instance = 0; instance < count; instance++) {
        frame_place_t *noted = &frame->place[(*place)++];
        uint32_t at = instance;
        shape_t *placed = NULL;
        if (!hide || !run_bit(hide, instance)) {
            if (ranked && instance) at = next++;
            placed = frame_place(group, context, shape, table, record, &cull, instance, at, template, &view, &line);
        }
        if (!placed) {
            *noted = (frame_place_t) { { 0, 0, -1, -1 }, { 0, 0, -1, -1 }, *pixels };   /* not placed */
            continue;
        }
        template = placed;
        if (!frame_note(frame, noted, placed, pixels)) return false;
        if (record->flags & ST_BOX) noted->at = (uint16_t) at;   /* a box keeps no pixels: run_text_one() reads its text there */
        if (noted->drawn.x2 < noted->drawn.x1) continue;
        if (span[1] == 0) span[0] = (uint16_t) instance;
        span[1] = (uint16_t) (instance + 1u);
    }
    return true;
}

static bool area_within(const lv_area_t *inner, const lv_area_t *outer)
{
    return inner->x1 >= outer->x1 && inner->y1 >= outer->y1 && inner->x2 <= outer->x2 && inner->y2 <= outer->y2;
}

/* Whether `group`, with runs, wants a frame for a draw clipped to `clip` (screen): it holds none, or a cut one that clip
 * passes, which is dropped; `cut` then the area outside which its instances are noted empty: this refresh's areas, unless
 * they hold the group's `content` box or the clip passes them (a kept copy's fill), and then none. */
/* @cost O(held + areas) per refresh; as shapes_snap_forget and refresh_area */
static bool frame_wanted(shapes_t *group, const lv_area_t *content, const lv_area_t *clip, lv_area_t *cut)
{
    if (!group->run_count) return false;   /* runs only: no peak elsewhere */
    const struct shapes_frame *held = group_frame(group);
    lv_area_t was = held ? area_wide(held->cut) : (lv_area_t) { 0, 0, -1, -1 };
    if (held && (was.x2 < was.x1 || area_within(clip, &was))) return false;   /* this refresh's serves it */
    if (held) shapes_snap_forget(group);   /* a cut one, and a draw past its cut */
    *cut = refresh_area();
    if (!area_within(clip, cut) || area_within(content, cut)) *cut = (lv_area_t) { 0, 0, -1, -1 };
    return true;
}

/* Every run instance of `group` that paints in this refresh's areas placed once, so each band reads where they paint
 * instead of placing them again, the rest noted empty unplaced (frame_wanted()); none past FRAME_BYTES_MAX, past int16
 * or without memory, and then they are placed per band. `content`: the group's content box on the screen, `clip` the
 * draw's. */
/* @cost O(instances x (pts + instr)) per refresh; instances <= 1024, pts <= 16; bounded: frame_run() places a run's instances, which count
 * among the 1024, each loop over its <= 16 points */
static void shapes_frame(shapes_t *group, const lv_area_t *content, const lv_area_t *clip)
{
    lv_area_t cut;
    uint32_t words, places;
    size_t bytes = frame_wanted(group, content, clip, &cut) ? frame_bytes(group, &words, &places) : 0u;
    struct shapes_frame *frame = bytes ? malloc(bytes) : NULL;
    if (!frame) return;
    frame->place = (frame_place_t *) ((char *) frame + sizeof *frame + words * sizeof(int16_t));
    frame->slot = (uint16_t *) (frame->place + places);
    frame->cut = area16_clamped(cut.x1, cut.y1, cut.x2, cut.y2);   /* screen rows and columns */
    ctx_t context;
    shapes_ctx(group, lumilang_live_state(group->doc), &context);
    uint16_t pixels = 0, place = 0;
    bool fits = true;
    for (uint16_t shape = 0; fits && shape < group->n; shape++) {
        const shapes_rep_t *run = group->ord[shape] & ORD_DYN ? NULL : record_run(group, &group->st[group->ord[shape]]);
        if (run) fits = frame_run(group, frame, &context, content, shape, run, &place, &pixels);
    }
    if (fits && shapes_hold(group)) *group_frame_slot(group) = frame;
    else free(frame);
}

/* The instance `place` notes, over its template shape_load()ed into `view`, if it paints inside `clip`; its paint and
 * turn from `paints`, its run's. */
/* @cost O(pts) per instance; pts <= 16 */
LUMILANG_HOT static shape_t *frame_in(const shapes_t *group, const struct shapes_frame *frame, const frame_place_t *place,
                                   uint16_t shape, uint32_t instance, shape_t *view, shape_ld_t *line, const lv_area_t *content,
                                   const lv_area_t *clip, const run_paints_t *paints)
{
    if (place->drawn.x2 < place->drawn.x1) return NULL;
    lv_area_t on_screen = area16_on_screen(place->drawn, content);
    if (!line_area_clip(&on_screen, clip)) return NULL;
    shape_t *placed = shape_load(group, shape, view, line);
    const int16_t *pixels = frame->px + place->at;
    for (unsigned point = 0; SHAPE_LINE(placed->ld) && point < SHAPE_LINE(placed->ld)->n; point++)
        SHAPE_LINE(placed->ld)->pt[point] = (lv_point_precise_t) { pixels[2u * point], pixels[2u * point + 1u] };
    placed->box = place->box;
    placed->hidden = false;
    placed->vis = true;
    placed->drawn = place->drawn;
    const shape_st_t *record = &group->st[group->ord[shape]];
    const shapes_run_t *table = paints->table;
    if (paints->looks) run_look_apply(placed, paints->looks + paints->paint[paints->period ? instance % paints->period : instance]);
    if (SHAPE_LINE(placed->ld) && !(table->varies & RV_LOOSE)) SHAPE_LINE(placed->ld)->rot = run_turn(table, record, instance);   /* line_project() reads it */
    return placed;
}

static void shapes_frame_free(shapes_t *group)
{
    if (!group->cap_runs) return;
    free(*group_frame_slot(group));
    *group_frame_slot(group) = NULL;
}

/* At LV_EVENT_REFR_READY: masks live for the bands of one refresh, never between refreshes. */
/* @cost O(held) per refresh; held = groups holding masks this refresh */
static void shapes_snap_release(void)
{
    if (!LUMILANG_SHAPES) return;   /* the part is left out */
    for (uint16_t i = 0; i < s_n_held; i++) {
        free(s_snap_held[i]->snap);
        s_snap_held[i]->snap = NULL;
        shapes_frame_free(s_snap_held[i]);
    }
    free(s_snap_held);
    s_snap_held = NULL;
    s_n_held = s_cap_held = 0;
}

/* `g`'s masks dropped before the refresh is ready: it is laid out again, or deleted. */
/* @cost O(held) per relayout or delete; held as shapes_snap_release */
static void shapes_snap_forget(shapes_t *g)
{
    if (!g->snap && !group_frame(g)) return;
    for (uint16_t i = 0; i < s_n_held; i++)
        if (s_snap_held[i] == g) s_snap_held[i] = s_snap_held[--s_n_held];
    free(g->snap);
    g->snap = NULL;
    shapes_frame_free(g);
}

/* A fill held back so that the next drawn, of its colour and opacity and running one of its edges backwards, joins it:
 * one outline whose shared edge is gone, its cells and rows no longer walked twice, and no seam left where two
 * translucent fills each blended it. Whole pixels on screen. @req UI-93 */
typedef struct { int16_t x, y; } held_pt_t;
typedef struct { held_pt_t pt[LUMILANG_LINE_MAX_POINTS]; uint32_t snap; lv_color_t color; lv_opa_t opa; uint8_t n; } held_fill_t;

/* @cost O(rows x w) per draw; as rast_fill. Out of line: its points stay off the draws' stack. */
static __attribute__((noinline)) void held_fill_draw(held_fill_t *h, lv_layer_t *layer)
{
    rast_pt_t outline[LUMILANG_LINE_MAX_POINTS];
    for (unsigned point = 0; point < h->n; point++) outline[point] = (rast_pt_t) { h->pt[point].x * RAST_PX, h->pt[point].y * RAST_PX };
    rast_fill(layer, outline, h->n, h->color, h->opa, h->snap, NULL, 0);
    h->n = 0;
}

/* What is held drawn, tested here at each caller: most find nothing held. */
/* @cost O(rows x w) per draw; as held_fill_draw */
static inline void held_draw(held_fill_t *h, lv_layer_t *layer)
{
    if (LUMILANG_LINES && h->n >= 3) held_fill_draw(h, layer);   /* only a line's fill is held */
}

/* Point `i` of `ld` placed at `a`. */
static held_pt_t held_at(const line_draw_t *ld, const lv_area_t *a, uint8_t i)
{
    return (held_pt_t) { (int16_t) (ld->pt[i].x + a->x1), (int16_t) (ld->pt[i].y + a->y1) };
}

/* The one edge `later` marks in the held outline that ld runs backwards: its index there in *i and in ld in *j. */
/* @cost O(pts^2) per call; pts <= 32 */
static bool held_shared(const held_fill_t *h, uint32_t later, const line_draw_t *ld, const lv_area_t *at, uint8_t *i,
                        uint8_t *j)
{
    uint8_t m = h->n, n = ld->n, found = 0;
    for (; later; later &= later - 1) {
        uint8_t e = (uint8_t) __builtin_ctz(later);
        held_pt_t a = h->pt[e], b = h->pt[e + 1 < m ? e + 1 : 0];
        for (uint8_t f = 0; f < n; f++) {
            held_pt_t c = held_at(ld, at, f), d = held_at(ld, at, f + 1 < n ? f + 1 : 0);
            if (c.x != b.x || c.y != b.y || d.x != a.x || d.y != a.y) continue;
            if (found++) return false;
            *i = e;
            *j = f;
        }
    }
    return found;
}

/* ld's outline after the held one's, from the shared edge's end round to its start and on round ld. An opaque one looks
 * only where the seam pass found a later shape sharing an edge; two shared edges would leave a slit, one side hard, and
 * translucent ones stay convex so that no part is covered twice: neither is joined. */
/* @cost O(pts^2) per call; pts <= 32. Out of line: its outlines stay off the stack the draws below run on. */
static __attribute__((noinline)) bool held_join(held_fill_t *h, const line_draw_t *ld, const lv_area_t *at, uint32_t snap)
{
    uint8_t m = h->n, n = ld->n, i = 0, j = 0;
    bool opaque = h->opa >= LV_OPA_MAX;
    if (m + n - 2 > LUMILANG_LINE_MAX_POINTS || !held_shared(h, opaque ? h->snap : m < 32 ? (1u << m) - 1u : ~0u, ld, at, &i, &j))
        return false;
    held_pt_t u[LUMILANG_LINE_MAX_POINTS];
    uint32_t us = 0;
    uint8_t k = 0;
    for (uint8_t t = 1; t <= m; t++, k++) {   /* each point's outgoing edge: the held one's, then ld's from the shared start */
        uint8_t v = (uint8_t) ((i + t) % m);
        u[k] = h->pt[v];
        us |= ((t < m ? h->snap >> v : snap >> (j + 1) % n) & 1u) << k;
    }
    for (uint8_t t = 2; t < n; t++, k++) {
        uint8_t v = (uint8_t) ((j + t) % n);
        u[k] = held_at(ld, at, v);
        us |= ((snap >> v) & 1u) << k;
    }
    if (!opaque) {
        rast_pt_t r[LUMILANG_LINE_MAX_POINTS];
        for (uint8_t t = 0; t < k; t++) r[t] = (rast_pt_t) { u[t].x, u[t].y };
        if (!rast_convex(r, k, false)) return false;   /* rare: a translucent join, its points unbounded here */
    }
    memcpy(h->pt, u, k * sizeof *u);
    h->n = k;
    h->snap = us;
    return true;
}

/* `sh` held, joined to what is held, or (false) left to draw as it is: only a fill alone, on 16-bit glass. */
/* @cost O(pts^2 + rows x w) per shape; pts <= 32, as held_join and held_draw */
static bool held_take(held_fill_t *h, const shape_t *sh, lv_layer_t *layer, const lv_area_t *cc, uint32_t snap)
{
    const line_draw_t *ld = SHAPE_LINE(sh->ld);
    lv_area_t a = area16_on_screen(sh->box, cc);
    bool fill = ld && ld->closed && !ld->stroke && ld->n - 3u <= LUMILANG_LINE_MAX_POINTS - 3u;   /* 3 points to held_fill_t's room */
    for (uint8_t i = 0; fill && i < ld->n; i++) fill = fits16((lv_point_precise_t) { ld->pt[i].x + a.x1, ld->pt[i].y + a.y1 });
    if (fill && h->n && lv_color_eq(h->color, ld->fill_color) && h->opa == sh->paint.opa && held_join(h, ld, &a, snap))
        return true;
    held_draw(h, layer);
    if (!fill) return false;
    for (uint8_t i = 0; i < ld->n; i++) h->pt[i] = held_at(ld, &a, i);
    h->snap = snap;
    h->color = ld->fill_color;
    h->opa = sh->paint.opa;
    h->n = (uint8_t) ld->n;
    return true;
}

/* Instance `instance` of run `shape` if it paints inside `clip`: as the refresh placed it (`paints` its run's), or placed
 * now without a frame. */
/* @cost O(pts + instr) per instance; pts <= 16 */
LUMILANG_HOT static shape_t *run_in(const shapes_t *group, const struct shapes_frame *frame, const frame_place_t *places,
                                 uint16_t shape, uint32_t instance, shape_t *view, shape_ld_t *line, const lv_area_t *content,
                                 const lv_area_t *clip, const run_paints_t *paints)
{
    if (frame) return frame_in(group, frame, &places[instance], shape, instance, view, line, content, clip, paints);
    shape_t *placed = shape_load(group, shape, view, line);
    if (!run_place(group, record_run(group, &group->st[group->ord[shape]]), &group->st[group->ord[shape]], placed, instance)) {
        ctx_t context;
        shapes_ctx(group, lumilang_live_state(group->doc), &context);
        placed = run_instance(&context, group, shape, instance, view, line);
    }
    lv_area_t on_screen = area16_on_screen(placed->drawn, content);
    return placed->vis && line_area_clip(&on_screen, clip) ? placed : NULL;
}

/* Where polygon `instance` of `shape` keeps its mask: its shape's entry, or its run's after the shapes'. */
static inline uint32_t snap_slot(const shapes_t *group, uint16_t shape, const shapes_rep_t *run, uint32_t instance)
{
    return run ? group->snap[shape] + instance : shape;
}

/* The run of `shape` when it is a template, else NULL. */
static inline const shapes_rep_t *shape_run_of(const shapes_t *group, uint16_t shape)
{
    return group->run_count && !(group->ord[shape] & ORD_DYN) ? record_run(group, &group->st[group->ord[shape]]) : NULL;
}

/* The polygons `shape` draws: its run's instances, else one for a polygon and none for anything else. */
static uint32_t snap_polygons(const shapes_t *group, uint16_t shape, const shapes_rep_t *run)
{
    return !shape_poly_n(group, shape) ? 0u : run ? run_instances(run) : 1u;
}

/* A walk over the polygons in draw order: `tail` where the next run's masks start in g->snap, past the shapes' own;
 * `at` the next polygon's place in that order, `moving` that of the group's first moving shape. */
typedef struct { uint32_t tail; uint16_t at, moving; } snap_walk_t;

/* Unit `shape` of the draw order (shape_parts() shapes) begun in `walk`: where the moving shapes start, and each run's masks
 * after the shapes', from the start g->snap[shape] holds; `run[]` each part's run and `poly[]` whether it fills polygons.
 * Its instances, each with its parts in turn. */
/* @cost O(parts) per unit; parts <= RUN_PARTS_MAX */
static uint32_t snap_unit(shapes_t *group, uint16_t shape, uint16_t parts, snap_walk_t *walk, const shapes_rep_t **run, bool *poly)
{
    uint32_t count = 1;
    if (shape <= group->pre && group->pre < shape + parts) walk->moving = walk->at;
    for (uint16_t part = 0; part < parts; part++) {
        run[part] = shape_run_of(group, (uint16_t) (shape + part));
        uint32_t polygons = snap_polygons(group, (uint16_t) (shape + part), run[part]);
        poly[part] = polygons != 0;
        if (!run[part]) continue;
        group->snap[shape + part] = walk->tail;
        walk->tail += polygons;
        count = run_instances(run[part]);
    }
    return count;
}

/* What snap_note() and snap_mask() share of one polygon; `used` counts the slots noted so far. */
typedef struct { shared_edges_t *table; uint16_t *slot; uint32_t used; const lv_area_t *content; lv_area_t clip; } snap_pass_t;

/* A polygon placed once: each edge noted in the pass's table as drawn last by it, its slots in the pass's `slot`, and
 * where they start and how many in its mask until snap_mask() turns that into the mask. */
/* @cost O(pts) per polygon; pts <= 32; bounded: edge_slot is a hash probe */
static void snap_note(shapes_t *group, uint16_t part, const shapes_rep_t *run, uint32_t instance, const snap_walk_t *walk,
                      snap_pass_t *pass)
{
    const struct shapes_frame *frame = group_frame(group);
    const frame_place_t *places = run && frame ? &frame->place[frame->slot[RUN_SLOT(run->run)]] : NULL;
    shape_t one;
    shape_ld_t points;
    run_paints_t paints = run && frame ? run_paints_of(group, run) : (run_paints_t) { NULL, NULL, NULL, 0u };
    shape_t *placed = run ? run_in(group, frame, places, part, instance, &one, &points, pass->content, &pass->clip, &paints)
                          : shape_in(group, part, &one, &points, pass->content, &pass->clip);
    if (!placed || !SHAPE_LINE(placed->ld) || !SHAPE_LINE(placed->ld)->closed || placed->paint.opa < LV_OPA_MAX) return;   /* a translucent edge stays soft */
    group->snap[snap_slot(group, part, run, instance)] = pass->used | (uint32_t) SHAPE_LINE(placed->ld)->n << 24;
    unsigned count = SHAPE_LINE(placed->ld)->n;
    lv_point_precise_t from = shape_pt(placed, 0);
    for (unsigned point = 0; point < count; point++) {   /* edge `point` runs from point `point` to the next, the last closing */
        lv_point_precise_t to = shape_pt(placed, point + 1 < count ? point + 1 : 0);
        uint16_t edge = edge_slot(pass->table, from, to);
        from = to;
        if (edge != EDGE_NONE) pass->table->e[edge].last = walk->at;
        pass->slot[pass->used++] = edge;
    }
}

/* Whether `last`, the place of the last polygon with an edge of the one at `at`, blends over it: a cached shape only
 * under another cached one, since a moving one over the cache may have left that edge by the time it draws. */
static bool shares_later(uint16_t moving, uint16_t at, uint16_t last)
{
    return last > at && (at >= moving || last < moving);
}

/* A polygon's mask: its edges a later polygon drew last. */
/* @cost O(pts) per polygon; pts <= 32 */
static void snap_mask(shapes_t *group, uint16_t part, const shapes_rep_t *run, uint32_t instance, const snap_walk_t *walk,
                      snap_pass_t *pass)
{
    uint32_t *entry = &group->snap[snap_slot(group, part, run, instance)], from = *entry & 0xFFFFFFu, mask = 0;
    for (uint8_t point = 0; point < *entry >> 24; point++)
        if (pass->slot[from + point] != EDGE_NONE && shares_later(walk->moving, walk->at, pass->table->e[pass->slot[from + point]].last))
            mask |= 1u << point;
    *entry = mask;
}

/* Every polygon this refresh draws, in draw order (a template's instances each with its parts in turn), noted
 * (snap_note()) or, once all are noted, given its mask (snap_mask()), with its place in that order in `walk`. */
/* @cost O(shapes x pts) per draw; shapes <= 1024, pts <= 32; bounded: a run's instances count among the 1024, each visit is O(pts) */
static void snap_each(shapes_t *group, snap_pass_t *pass, bool masks)
{
    snap_walk_t walk = { group->n, 0, 0 };
    const shapes_rep_t *runs[RUN_PARTS_MAX];
    bool poly[RUN_PARTS_MAX];
    for (uint16_t shape = 0, parts; shape < group->n; shape = (uint16_t) (shape + parts)) {
        parts = shape_parts(group, shape);
        for (uint32_t instance = 0, count = snap_unit(group, shape, parts, &walk, runs, poly); instance < count; instance++)
            for (uint16_t part = 0; part < parts; part++) {
                if (!poly[part]) continue;
                if (masks) snap_mask(group, (uint16_t) (shape + part), runs[part], instance, &walk, pass);
                else snap_note(group, (uint16_t) (shape + part), runs[part], instance, &walk, pass);
                walk.at++;
            }
    }
}

/* Each shape's shared edges, once a refresh for every band, in a table at most three quarters full. */
/* @cost O(shapes x pts) per refresh; shapes <= 1024, pts <= 32, as snap_each */
static void shapes_snap(shapes_t *group, const lv_area_t *content)
{
    if (group->snap || !shapes_hold(group)) return;
    uint32_t edges = 0, masks = group->n;
    for (uint16_t shape = 0; shape < group->n; shape++) {
        const shapes_rep_t *run = shape_run_of(group, shape);
        uint32_t count = snap_polygons(group, shape, run);
        edges += shape_poly_n(group, shape) * count;
        masks += run ? count : 0u;
    }
    group->snap = calloc(masks, sizeof *group->snap);
    if (!group->snap) return;
    shared_edges_t table;
    uint16_t *slot;
    if (!shared_edges_new(&table, &slot, edges)) return;
    snap_pass_t pass = { &table, slot, 0, content, refresh_area() };
    snap_each(group, &pass, false);   /* every edge's last polygon, then each polygon's mask */
    snap_each(group, &pass, true);
    free(slot);
    free(table.e);
}

/* run_draw() of a text record, its font and colour read on the group; its `text` (NULL: none to draw), which stays
 * where it is until the refresh is drawn if `kept`, else is copied. */
/* @cost O(bytes) per draw of a text; as lv_draw_label */
/* @lv-obj-del FH1 group_letter_space: lv_obj_get_style_text_letter_space -> shape_text_draw */
/* @lv-obj-del FH1 group_line_space: lv_obj_get_style_text_line_space -> shape_text_draw */
/* @lv-obj-del FH1 shape_text_draw.arm: lv_obj_get_style_text_decor lv_obj_get_style_text_opa lv_obj_init_draw_label_dsc -> none */
static __attribute__((noinline)) void shape_text_draw(const shapes_t *group, const shape_st_t *record, const char *text, bool kept, lv_layer_t *layer, const lv_area_t *content)
{
    lv_area_t box = { record->x1 + content->x1, record->y1 + content->y1, record->x2 + content->x1, record->y2 + content->y1 }, clip;
    if ((record->flags & ST_HIDDEN) || !text || !lv_area_intersect(&clip, &box, &layer->_clip_area)) return;
    lv_draw_label_dsc_t label;
    /* @lv-obj-del D1b shape_text_draw.arm: lv_obj_get_style_text_letter_space lv_obj_get_style_text_line_space -> lv_draw_label_dsc_init */
    /* @lv-obj-del D1b shape_text_draw.arm: lv_obj_get_style_text_decor -> lv_draw_label_dsc_init */
    lv_draw_label_dsc_init(&label);
    label.base.layer = layer;
    label.base.part = LV_PART_MAIN;
    label.text_size = (lv_point_t) { lv_area_get_width(&box), lv_area_get_height(&box) };
    label.flag = LV_TEXT_FLAG_FIT;
    lv_opa_t opa = record->t.opa < LV_OPA_MAX ? LV_OPA_MIX2(layer->opa, record->t.opa) : layer->opa;   /* the group's layer */
    /* @lv-obj-del D1b shape_text_draw.arm: lv_obj_get_style_text_opa -> LV_OPA_COVER */
    label.opa = LV_OPA_COVER;
    if (opa < LV_OPA_MAX) label.opa = LV_OPA_MIX2(label.opa, opa);
    if (label.opa <= LV_OPA_MIN) return;
    label.color = lv_color_mix(lv_color_make(layer->recolor.red, layer->recolor.green, layer->recolor.blue), record->t.color, layer->recolor.alpha);
    label.font = shape_text_font(group, record->t.role);
    label.align = LV_TEXT_ALIGN_LEFT;
    label.text = text;
    label.text_static = kept;   /* a room moves only in an update, never while a refresh draws */
    draw_label_clipped(layer, &label, &box, &clip);
}

/* The shadow `shape` states, in the layer: a box's rounded rectangle, a line's capsule or an outline's hull. */
/* @cost O(w x h) per draw; as shadow_rows */
static void shape_shadow(const shapes_t *group, const shape_t *shape, lv_layer_t *layer, const lv_area_t *content)
{
#if LUMILANG_SHADOW
    lv_area_t box = area16_on_screen(shape->box, content);
    const shadow_t *table = group_shadows(group);
    if (!table) return;
    shadow_t shadow = table[shape->paint.shadow - 1];
    if (shape->paint.opa < LV_OPA_MAX) shadow.opacity = LV_OPA_MIX2(shadow.opacity, shape->paint.opa);   /* fades with its shape */
    if (SHAPE_LINE(shape->ld)) shadow_draw_line(layer, &shadow, &box, SHAPE_LINE(shape->ld));
    else shadow_draw_box(layer, &shadow, &box, shape->paint.radius);
#else
    (void) group; (void) shape; (void) layer; (void) content;
#endif
}

/* Placed shape `placed`, the group's `shape`-th, drawn into `layer`, or held to join the next fill. */
/* @cost O(pts x rows x w) per shape; as shape_draw */
LUMILANG_HOT static __attribute__((noinline)) void shape_drawn(shapes_t *group, uint16_t shape, const shapes_rep_t *run, uint32_t instance,
                                                            shape_t *placed, lv_layer_t *layer, const lv_area_t *content, held_fill_t *held)
{
    if (LUMILANG_PATHS && placed->paint.radius == SHAPE_PATH_RADIUS) {   /* a turned path's too: its line is its box's corners */
        held_draw(held, layer);   /* what lies under it first */
        const path_entry_t *path = path_of(group, placed->node);
        lv_area_t box = area16_on_screen(placed->box, content), reach = SHAPE_LINE(placed->ld) ? area16_on_screen(placed->drawn, content) : box;
        if (path) path_fill(layer, path, &box, SHAPE_LINE(placed->ld), &reach, placed->paint.bg, LV_OPA_MIX2(placed->paint.bg_opa, placed->paint.opa));
        LUMILANG_COUNT(lumilang_shapes_drawn++);
        return;
    }
    bool fills = SHAPE_LINE(placed->ld) && SHAPE_LINE(placed->ld)->closed;
    if (fills) shapes_snap(group, content);   /* once a refresh, and only once a band fills a polygon */
    uint32_t snap = fills && group->snap ? group->snap[snap_slot(group, shape, run, instance)] : 0;
    bool coarse = shape_coarse(group, shape);
    if (coarse != s_rast_coarse) { held_draw(held, layer); s_rast_coarse = coarse; }   /* a held outline draws in its own edge quality */
    if (placed->paint.shadow) {   /* under the shape, and under what lies held for it */
        held_draw(held, layer);
        shape_shadow(group, placed, layer, content);
    }
    if (!held_take(held, placed, layer, content, snap)) shape_draw(placed, layer, content, snap);
    LUMILANG_COUNT(lumilang_shapes_drawn++);
}

/* Text instance `instance` of a run read per frame (RV_LOOSE), drawn as `one`'s record at the box it reads now. */
/* @cost O(instr + bytes) per instance; bounded: three expressions and one text */
static __attribute__((noinline)) void run_text_loose(shapes_t *group, uint16_t shape, uint32_t instance, shape_st_t *one,
                                                    lv_layer_t *layer, const lv_area_t *content)
{
    char text[LUMILANG_TEXT_MAX];
    ctx_t context;
    shape_t view;
    shape_ld_t line;
    run_known_t probe = { .text = text, .valued = true };   /* one instance: nothing traced */
    text[0] = '\0';   /* a hidden instance reads none */
    shapes_ctx(group, lumilang_live_state(group->doc), &context);
    shape_t *placed = run_instance_table(&context, group, shape, instance, &view, &line, NULL, &probe);
    record_box_take(one, placed->box);
    one->flags = (uint8_t) ((one->flags & ~ST_HIDDEN) | (placed->hidden ? ST_HIDDEN : 0));
    shape_text_draw(group, one, text, false, layer, content);   /* a stack's text: copied */
}

/* The instances of `run` a band walks: the frame's span of those that paint this refresh (frame_run()), all without a
 * frame. */
LUMIV_INLINE void run_span(const shapes_t *group, const struct shapes_frame *frame, const shapes_rep_t *run, uint32_t *from, uint32_t *to)
{
    *from = frame ? frame->slot[group->run_count + 2u * RUN_SLOT(run->run)] : 0u;
    *to = frame ? frame->slot[group->run_count + 2u * RUN_SLOT(run->run) + 1u] : run_instances(run);
}

/* Text instance `instance` of run `shape`, placed at `placed`, drawn at the box its table holds, over its record's font and
 * colour; its text where the table keeps it, `at` (run_kept_at()). */
/* @cost O(rows x w + bytes) per instance; bounded: held_draw() fills a held outline once */
static void run_text_one(shapes_t *group, uint16_t shape, const shapes_run_t *table, uint32_t count, uint32_t instance,
                         uint32_t at, const shape_t *placed, lv_layer_t *layer, const lv_area_t *content, held_fill_t *held)
{
    held_draw(held, layer);   /* what lies under it first */
    shape_st_t one = group->st[group->ord[shape]];
    if (table->varies & RV_LOOSE) {
        run_text_loose(group, shape, instance, &one, layer, content);
        return;
    }
    record_box_take(&one, placed->box);
    one.flags &= (uint8_t) ~ST_HIDDEN;
    shape_text_draw(group, &one, run_text_kept(table, count, at), true, layer, content);
}

/* Instance `instance` of run `run`, the template at `shape`, drawn if it paints inside the layer's clip: as the refresh's
 * frame placed it (`places` and `paints`, its run's) or placed here; a text run's (`texts` its table) at the box its table
 * holds. */
/* @cost O(pts x rows x w + bytes) per instance; as shape_drawn and run_text_one */
LUMIV_INLINE void run_draw_one(shapes_t *group, uint16_t shape, const shapes_rep_t *run, const shapes_run_t *texts,
                            const struct shapes_frame *frame, const frame_place_t *places, const run_paints_t *paints,
                            uint32_t count, uint32_t instance, lv_layer_t *layer, const lv_area_t *content, held_fill_t *held)
{
    shape_t view;
    shape_ld_t line;
    shape_t *placed = run_in(group, frame, places, shape, instance, &view, &line, content, &layer->_clip_area, paints);
    if (placed && texts) run_text_one(group, shape, texts, count, instance, places ? places[instance].at : run_kept_at(texts, instance), placed, layer, content, held);
    else if (placed) shape_drawn(group, shape, run, instance, placed, layer, content, held);
}

/* A run's places in `frame` (NULL without one). */
static inline const frame_place_t *frame_places(const struct shapes_frame *frame, const shapes_rep_t *run)
{
    return frame ? &frame->place[frame->slot[RUN_SLOT(run->run)]] : NULL;
}

/* Whether `place` may paint in a band of content rows `top` to `bottom`: it paints (a cut frame notes the rest empty) and
 * its drawn rows meet the band's, as frame_in() tells first. */
static inline bool frame_meets(const frame_place_t *place, int32_t top, int32_t bottom)
{
    return place->drawn.x1 <= place->drawn.x2 && place->drawn.y1 <= bottom && place->drawn.y2 >= top;
}

/* The `parts` runs of the template `shape` starts that paint inside the layer's clip, instance-major as their expansion
 * draws them: each instance's parts in turn, over the frame's spans; a place that paints nothing or not in this band
 * skipped unread. */
/* @cost O(instances x parts x pts x rows x w) per band; instances <= 255, parts <= RUN_PARTS_MAX */
static __attribute__((noinline)) void run_parts_draw(shapes_t *group, uint16_t shape, uint16_t parts, lv_layer_t *layer,
                                                     const lv_area_t *content, held_fill_t *held)
{
    const struct shapes_frame *frame = group_frame(group);
    const shapes_rep_t *run[RUN_PARTS_MAX];
    const shapes_run_t *texts[RUN_PARTS_MAX];
    const frame_place_t *places[RUN_PARTS_MAX];
    run_paints_t paints[RUN_PARTS_MAX];
    uint32_t from = UINT32_MAX, to = 0, count = run_instances(record_run(group, &group->st[group->ord[shape]]));
    for (uint16_t part = 0; part < parts; part++) {
        run[part] = record_run(group, &group->st[group->ord[shape + part]]);
        places[part] = frame_places(frame, run[part]);
        uint32_t first, past;
        run_span(group, frame, run[part], &first, &past);
        if (first >= past) continue;   /* none of it paints this refresh: no place of it meets a band, its paints unread */
        from = LV_MIN(from, first), to = LV_MAX(to, past);
        paints[part] = run_paints_of(group, run[part]);
        texts[part] = st_text(&group->st[group->ord[shape + part]]) ? paints[part].table : NULL;
    }
    int32_t top = layer->_clip_area.y1 - content->y1, bottom = layer->_clip_area.y2 - content->y1;   /* the band, content rows */
    for (uint32_t instance = from; instance < to; instance++)
        for (uint16_t part = 0; part < parts; part++)
            if (!frame || frame_meets(&places[part][instance], top, bottom))
                run_draw_one(group, shape + part, run[part], texts[part], frame, places[part], &paints[part], count, instance, layer, content, held);
}

/* Run `shape`'s instances that paint inside the layer's clip, over the frame's span: the places that paint in this band
 * (the rest skipped unread), all without a frame. */
/* @cost O(instances x (pts x rows x w + bytes)) per band; instances <= 255 */
static __attribute__((noinline)) void shape_run_draw(shapes_t *group, uint16_t shape, const shapes_rep_t *run, lv_layer_t *layer,
                                                     const lv_area_t *content, held_fill_t *held)
{
    const struct shapes_frame *frame = group_frame(group);
    uint32_t from, to, count = run_instances(run);
    run_span(group, frame, run, &from, &to);
    if (from >= to) return;   /* none of it paints this refresh */
    run_paints_t paints = run_paints_of(group, run);
    const shapes_run_t *texts = st_text(&group->st[group->ord[shape]]) ? paints.table : NULL;   /* a text run's table */
    const frame_place_t *places = frame_places(frame, run);
    if (frame) {   /* a place that paints nothing, or not in this band, skipped unread */
        int32_t top = layer->_clip_area.y1 - content->y1, bottom = layer->_clip_area.y2 - content->y1;
        for (uint32_t instance = from; instance < to; instance++)
            if (frame_meets(&places[instance], top, bottom)) run_draw_one(group, shape, run, texts, frame, places, &paints, count, instance, layer, content, held);
        return;
    }
    for (uint32_t instance = from; instance < to; instance++) run_draw_one(group, shape, run, texts, frame, places, &paints, count, instance, layer, content, held);
}

static bool shape_hidden(const shapes_t *g, uint16_t k)
{
    return g->ord[k] & ORD_DYN ? g->dyn[g->ord[k] & ~ORD_DYN].hidden : (g->st[g->ord[k]].flags & ST_HIDDEN);
}

/* The outline of `group` whose fill line_fill() found no memory for this draw, said by its shape's id: one past
 * RECORD_POINTS_MAX points, so a shape of its own (g->dyn), never a record. */
/* @cost O(shapes) per refusal; shapes <= 1024, its own ones */
static __attribute__((noinline)) void shapes_fill_refused(const shapes_t *group)
{
    lumiv_t node = lumiv_none();
    for (const shape_t *own = group->dyn; own < group->dyn + group->n_dyn; own++)
        if (SHAPE_LINE(own->ld) == s_raster_scratch.refused_line) node = lumiv_at_scope(group->doc, own->node, group->scope);
    line_fill_refused(node);
}

/* @cost O(shapes x pts x rows x w) per draw; shapes <= 1024, the rest as shape_draw; bounded: a run's instances count among the 1024 */
LUMILANG_HOT static void shapes_draw_range(shapes_t *g, lv_layer_t *layer, const lv_area_t *cc, uint16_t from, uint16_t to)
{
    held_fill_t held = { .n = 0 };
    shapes_frame(g, cc, &layer->_clip_area);   /* once a refresh */
    for (uint16_t k = from; k < to; k++) {
        const shape_st_t *text = shape_text_record(g, k);
        if (text) {
            held_draw(&held, layer);   /* what lies under it first */
            shape_text_draw(g, text, g->text ? g->text + text->t.text : NULL, true, layer, cc);
            continue;
        }
        const shapes_rep_t *run = g->run_count && !(g->ord[k] & ORD_DYN) ? record_run(g, &g->st[g->ord[k]]) : NULL;
        uint16_t parts = run ? shape_parts(g, k) : 1u;
        if (parts > 1u && k + parts <= to) {   /* a template's parts: instance-major */
            run_parts_draw(g, k, parts, layer, cc, &held);
            k = (uint16_t) (k + parts - 1u);
            continue;
        }
        if (run) {
            shape_run_draw(g, k, run, layer, cc, &held);
            continue;
        }
        shape_t one;
        shape_ld_t b;
        shape_t *sh = shape_in(g, k, &one, &b, cc, &layer->_clip_area);
        if (sh) shape_drawn(g, k, NULL, 0, sh, layer, cc, &held);
        else if (held.n && !shape_hidden(g, k)) held_draw(&held, layer);   /* culled here, drawn in another band: no join across it there either */
    }
    held_draw(&held, layer);
    s_rast_coarse = false;
    if (LUMILANG_LINES && s_raster_scratch.refused_line) shapes_fill_refused(g);   /* only a line's fill is refused */
    rast_release();
}

#if LUMILANG_CACHE_PART   /* groups draw directly where an image has no external RAM */
static void shapes_cache_stale(shapes_t *g)
{
    if (g->cache) g->cache->ok = false;
}

static void shapes_cache_drop(shapes_t *g) { cache_px_drop(&g->cache); }

/* Told once: the group keeps no prefix and draws directly from now on, by its record's id. `bytes`: the room its
 * copy found none of; 0: nothing plain lies under it. */
/* @cost O(trees x hosts + bytes) per refusal; bytes = the id's; as s_group_hooks.name */
static void group_cache_refused(const shapes_t *group, size_t bytes)
{
    char id[XP_PREFIX + LUMILANG_INSTANCE_ID_LEN];
    const char *name = s_group_hooks.name(group, id, sizeof id);
    if (bytes) cache_tell_room(name, bytes);
    else cache_tell_base(name);
}

/* Shapes [0, pre) drawn over `base` into the cache. */
/* @cost O(w x h + shapes x pts x rows x w) per fill; as shapes_draw_range, over the prefix */
static bool shapes_cache_fill(shapes_t *g, const lv_area_t *at, lv_color_t base, const lv_area_t *cc)
{
    uint32_t w = (uint32_t) lv_area_get_width(at), h = (uint32_t) lv_area_get_height(at);
    if (!cache_px_get(&g->cache, w, h)) {
        group_cache_refused(g, (size_t) lv_draw_buf_width_to_stride(w, LV_COLOR_FORMAT_RGB565) * h);
        g->pre = 0;   /* no PSRAM, or none left: this group draws directly from now on */
        return false;
    }
    cache_px_clear(g->cache, base);
    lv_layer_t layer;
    lv_layer_t *head = cache_layer_open(&layer, g->cache, at);
    uint32_t *mov = g->mov;
    g->mov = NULL;   /* the cache outlives a rest's repaint: drawn at full quality */
    shapes_draw_range(g, &layer, cc, 0, g->pre);
    g->mov = mov;
    cache_layer_close(&layer, head, g->cache, base);
    return true;
}

/* The cache, current and blitted under this pass: shapes from `pre` on are left to draw. */
/* @cost O(w x h + shapes x pts x rows x w) per draw while the cache is stale, else O(w x h); as shapes_cache_fill */
static uint16_t shapes_cached(shapes_t *g, lv_layer_t *layer, const lv_area_t *cc)
{
    if (!g->pre) return 0;
    lv_area_t at;
    lv_color_t base;
    /* @lv-obj-del CA1 shapes_cached.arm: lv_obj_get_coords -> group_coords */
    group_coords(g, &at, NULL);
    if (!s_group_hooks.base(g, layer, &at, &base)) {
        group_cache_refused(g, 0);
        g->pre = 0;
        shapes_cache_drop(g);
        return 0;
    }
    const cache_px_t *k = g->cache;
    bool fresh = k && k->ok && k->buf.header.w == (uint32_t) lv_area_get_width(&at)
                 && k->buf.header.h == (uint32_t) lv_area_get_height(&at) && lv_color_eq(base, k->base);
    if (!fresh && (g->pre_moved || !shapes_cache_fill(g, &at, base, cc))) return 0;
    cache_blit(layer, g->cache, &at);
    return g->pre;
}

#else
static void shapes_cache_stale(shapes_t *g) { (void) g; }
static void shapes_cache_drop(shapes_t *g) { (void) g; }
static uint16_t shapes_cached(shapes_t *g, lv_layer_t *layer, const lv_area_t *cc)
{
    (void) g, (void) layer, (void) cc;
    return 0;
}
#endif

/* @cost O(shapes x pts x rows x w) per draw; as shapes_draw_range */
static void shapes_draw(shapes_t *g, lv_layer_t *layer)
{
    lv_area_t cc;
    shapes_kept_box(g, &cc);   /* shapes_layout() just kept it */
    shapes_draw_range(g, layer, &cc, shapes_cached(g, layer, &cc), g->n);
}

/* All `group` holds, not `group` itself: a 3D scene's host group lies inside the scene's block. */
/* @cost O(dyn x ptx) per free; dyn = shapes with expressions, ptx <= 64 */
static void shapes_release(shapes_t *group)
{
    if (group->tick) lv_anim_delete(group, shapes_frame_cb);
    if (group->pending) shapes_unpend(group);
    shapes_cache_drop(group);
    for (uint16_t dynamic = 0; LUMILANG_LINES && dynamic < group->n_dyn; dynamic++) line_draw_free(group->dyn[dynamic].ld);
    free(group->dyn);
    free(group->st);
    free(group->rep);
    free(group->key);
    free(group->km);
    free(group->look);
    paths_drop(group);
#if LUMILANG_SHADOW
    group_shadows_free(group);
#endif
    if (group->turn) point_runs_drop(&group->turn->runs, NULL);
    free(group->turn);
    free(group->text);
    if (group->order_own) free(group->ord);
    for (uint8_t run = 0; run < group->run_count; run++) free(group_runs(group)[run].per);
    shapes_snap_forget(group);
    shapes_rest(group, false);
}

/* @cost O(dyn x ptx) per free; as shapes_release */
static void shapes_free(shapes_t *group)
{
    if (!group) return;
    shapes_release(group);
    free(group);
}

/* ----------------------------------------------------------- building --- */

_Static_assert(LUMILANG_SHAPES_MAX + 16 <= UINT16_MAX, "a group's 16-bit capacities cannot wrap: shapes_new() holds it to the limit");

/* Room for one more shape in group->ord, which shapes_count() sized for a run as one shape. */
static bool order_room(shapes_t *group)
{
    if (group->n < group->cap_order) return true;
    size_t bytes = ((size_t) group->cap_order + 16u) * sizeof *group->ord;
    uint16_t *grown = group->order_own ? lumilang_realloc(group->ord, bytes) : lumilang_malloc(bytes);
    if (!grown) return false;
    if (!group->order_own) memcpy(grown, group->ord, group->cap_order * sizeof *grown);
    group->ord = grown;
    group->order_own = true;
    group->cap_order = (uint16_t) (group->cap_order + 16u);
    return true;
}

/* Room for one more of `size` bytes in `*arr`, grown eight at a time and cut back when the group is built. */
static bool shape_room(void **arr, uint16_t *cap, uint16_t n, size_t size)
{
    if (n < *cap) return true;
    void *t = lumilang_realloc(*arr, (size_t) (*cap + 8) * size);
    if (!t) return false;
    *arr = t;
    *cap = (uint16_t) (*cap + 8);
    return true;
}

/* 1 + the entry of `sh`'s repeat in g->rep, added if new; 0 if it is in none, or with no room for one. */
/* @cost O(entries) per call; entries = one `as` instance's (g->repeat_from), else a group's repeat records (<= 255) */
static uint8_t shapes_rep_of(shapes_t *g, const shape_t *sh, const ctx_t *c)
{
    if (!sh->total) return 0;
    shapes_rep_t e = { sh->rbind, sh->total, c->outer_i, c->outer_as, c->outer_total, s_build_run };
    for (uint8_t entry = g->repeat_from; entry < g->n_rep; entry++) {
        const shapes_rep_t *known = &g->rep[entry];
        if (known->rbind == e.rbind && known->total == e.total && known->oi == e.oi && known->as == e.as && known->ot == e.ot && known->run == e.run)
            return (uint8_t) (entry + 1u);
    }
    if (g->n_rep == SHAPES_REPS_MAX) return 0;
    shapes_rep_t *t = lumilang_realloc(g->rep, (g->n_rep + 1u) * sizeof *g->rep);
    if (!t) return 0;
    g->rep = t;
    g->rep[g->n_rep++] = e;
    return g->n_rep;
}

#define KEPT_STEP 32u   /* pairs s_kept_pairs grows by while a group builds */
static uint16_t *s_kept_pairs;        /* the building group's kept pairs, placed after its records once it is built */
static uint16_t s_kept_pair_count;

/* `count` pairs appended to the building group's kept ones; false with no memory or past a record's 15-bit index. */
/* @cost O(pts) per shape, amortised; pts <= 32 */
static bool shape_points_keep(const uint16_t *pairs, uint8_t count)
{
    uint32_t used = s_kept_pair_count, room = (used + KEPT_STEP - 1u) / KEPT_STEP * KEPT_STEP;
    if (used + count > KEPT_AT_MAX) return false;
    if (!s_kept_pairs || used + count > room) {
        size_t bytes = (used + count + KEPT_STEP - 1u) / KEPT_STEP * KEPT_STEP * 2u * sizeof *s_kept_pairs;
        uint16_t *grown = lumilang_realloc(s_kept_pairs, bytes);
        if (!grown) return false;
        s_kept_pairs = grown;
    }
    memcpy(s_kept_pairs + 2u * used, pairs, 2u * count * sizeof *pairs);
    s_kept_pair_count = (uint16_t) (used + count);
    return true;
}

/* `line`'s computed points appended to the build's kept ones as the floats they are, `*kept` their pairs (2n); false with
 * no room. */
/* @cost O(pts) per shape; pts <= 32 */
static bool line_floats_keep(const line_draw_t *line, uint8_t *kept)
{
    uint8_t count = (uint8_t) (2u * line->n);
    if (!shape_points_keep((const uint16_t *) line_src(line), count)) return false;
    *kept = count;
    return true;
}

/* Whether `shape` becomes a record; `*kept`: how many pairs of its computed points were appended to the build's kept ones
 * for it, `2n` for its floats as they are (KEPT_FINE: drawn as a shape_t draws them, DEC-264); 0 for none. */
/* @cost O(pts) per shape; pts <= 32 */
static bool shape_records(const shape_t *shape, uint8_t *kept)
{
    *kept = 0;
    if (shape_recordable(shape, false)) return true;
    const line_draw_t *line = SHAPE_LINE(shape->ld);
    if (!shape_recordable(shape, true) || !line_src(line) || line->polar) return false;   /* a box: the first answer */
    return line_floats_keep(line, kept);
}

/* Whether `shape`, an instance of document node `node` whose points read, may be a record: its node's entry, made by its
 * first instance, is usable and holds its runs; a class branch stroking wider than a record's 8-bit width (shape_keep())
 * makes it unusable. */
/* @cost O(templates + ptx + refs) per line; as point_runs_find, point_runs_same and class_any */
static bool point_runs_hold(ctx_t *context, shapes_t *group, const shape_t *shape, lumiv_t node)
{
    point_runs_t *held = point_runs_find(group, shape->node);
    if (!held) held = point_runs_make(shape->node, SHAPE_LINE(shape->ld), shape->paint_dyn && strokes_wide(context, node));
    return held && held->usable && point_runs_same(held, SHAPE_LINE(shape->ld));
}

/* Whether `shape`'s points or turn read, or it is a run's template holding point runs (each instance's points its own). */
static bool line_points_held(const shape_t *shape)
{
    return shape->pts_dyn || (s_build_run && SHAPE_LINE(shape->ld)->n_pt_expr);
}

/* Whether `shape`, a repeat's line whose points or turn read, becomes a record (#3678): its points kept as floats a patch
 * evaluates into, its node's runs held once (point_runs_hold()); `*kept` as shape_records()'s. A polar or packed line,
 * one past RECORD_POINTS_MAX points or whose runs are not its node's keeps its shape_t. */
/* @cost O(pts + templates + ptx) per shape; pts <= 16, as point_runs_hold */
static bool shape_records_points(ctx_t *context, shapes_t *group, const shape_t *shape, lumiv_t node, uint8_t *kept)
{
    const line_draw_t *line = SHAPE_LINE(shape->ld);
    *kept = 0;
    if (!line || !line_points_held(shape) || shape->paint.shadow || shape->total < 2 || !line_src(line) || line->polar
        || (s_build_run && line->n > RUN_PIXEL_POINTS) || !line_record_fits(line)
        || !point_runs_hold(context, group, shape, node))   /* a run's template: its instances' floats fit a stack line */
        return false;
    return line_floats_keep(line, kept);
}

/* A record whose points or turn read: what they read is its box's, which holds still unless its geometry reads. */
static void shape_points_read(shape_t *shape)
{
    bool geometry = (shape->box_dyn & 3u) && !(shape->box_dyn & BOX_STILL);
    shape->box_dyn = (uint8_t) (((shape->box_dyn | shape->pts_dyn) & 3u) | (geometry ? 0u : BOX_STILL));
}

/* A shape the group has no room for is left out, reported once. */
static void shape_refused(ctx_t *c)
{
    LUMILOG(W, 103, "no memory for a shape; it is not drawn");
    c->rep->ignored_props++;
}

/* `group`'s records fitted to their count once it is built, its kept pairs after them; with no memory for the pairs,
 * the records holding some draw nothing, reported once. */
/* @cost O(shapes) per build; shapes <= 1024 */
static void shapes_records_fit(ctx_t *context, shapes_t *group)
{
    size_t records = group->n_st * sizeof *group->st, pairs = 2u * s_kept_pair_count * sizeof *s_kept_pairs;
    void *fitted = !pairs ? (group->n_st < group->cap_st ? lumilang_trim(group->st, records) : NULL)
                          : lumilang_realloc(group->st, records + pairs);
    if (fitted) {
        group->st = fitted;
        group->cap_st = group->n_st;
        if (pairs) memcpy(group->st + group->n_st, s_kept_pairs, pairs);
    } else if (pairs) {
        shape_refused(context);
        for (uint16_t record = 0; record < group->n_st; record++)
            if (record_kept_at(&group->st[record]) >= 0) group->st[record].l.bits &= ST_STILL;   /* no points, no pairs */
    }
    free(s_kept_pairs);
    s_kept_pairs = NULL;
    s_kept_pair_count = 0;
}

/* Where a record of `shape` keeps its points, its last `slots` pairs of the build's (KEPT_FINE set for floats); -1: none kept. */
static int32_t kept_index(const shape_t *shape, uint8_t slots)
{
    return slots ? (int32_t) ((s_kept_pair_count - slots) | (slots > SHAPE_LINE(shape->ld)->n ? KEPT_FINE : 0u)) : -1;
}

/* Whether `shape` fits a record, `*kept` as shape_records()'s and `*points` set for one whose points read
 * (shape_records_points()). */
/* @cost O(ptx + refs) per shape; ptx <= 64, refs as point_runs_hold */
static bool shape_record_choice(ctx_t *context, shapes_t *group, const shape_t *shape, lumiv_t node, uint8_t *kept, bool *points)
{
    if (shape_records(shape, kept)) return true;
    *points = shape_records_points(context, group, shape, node, kept);
    return *points;
}

/* Where a built shape lives: a record if what it reads fits one, else a shape_t; one that lost its outer index, nowhere. */
/* @cost O(ptx + refs) per shape; as shape_record_choice */
static void shape_store(ctx_t *context, shapes_t *group, shape_t *shape, lumiv_t node)
{
    uint8_t kept = 0;
    bool points = false;
    bool recordable = shape_record_choice(context, group, shape, node, &kept, &points);
    uint8_t entry = shape->rep = recordable || context->outer_as ? shapes_rep_of(group, shape, context) : 0;   /* a shape_t holds its own i, total */
    bool fixed = recordable && (!shape->total || entry);
    bool room = (entry || !context->outer_as) && order_room(group)
             && (fixed ? shape_room((void **) &group->st, &group->cap_st, group->n_st, sizeof *group->st)
                       : shape_room((void **) &group->dyn, &group->cap_dyn, group->n_dyn, sizeof *group->dyn));
    if (kept && !(room && fixed)) s_kept_pair_count = (uint16_t) (s_kept_pair_count - kept);   /* no record uses them */
    if (!room) {
        shape_refused(context);
        if (LUMILANG_LINES) line_draw_free(shape->ld);
        return;
    }
    if (fixed) {
        if (points) shape_points_read(shape);
        shape_keep(&group->st[group->n_st], shape, entry, kept_index(shape, kept));
        if (LUMILANG_LINES) line_draw_free(shape->ld);
        group->ord[group->n++] = group->n_st++;
    } else {
        group->dyn[group->n_dyn] = *shape;
        group->ord[group->n++] = (uint16_t) (ORD_DYN | group->n_dyn++);
    }
}

/* What the box and the paint of `sh` read; BOX_STILL where only `hidden` does. */
/* @cost O(xnames x names) per shape; as value_reads */
static void shape_box_reads(ctx_t *c, const shapes_t *g, lumiv_t node, shape_t *sh, const lumiv_t *sides)
{
    lumiv_t cls = lumiv_get(node, LUMIK_CLASS);
    uint8_t geometry = value_reads(g->doc, lumiv_get(node, LUMIK_AT)) | value_reads(g->doc, sides[0]) | value_reads(g->doc, sides[1]);
    sh->box_dyn = geometry | value_reads(g->doc, lumiv_get(node, LUMIK_HIDDEN));
    sh->paint_dyn = class_is_conditional(cls, 0) ? value_reads(g->doc, cls) : 0;
    if (swaps_size(c, cls)) geometry = sh->box_dyn |= sh->paint_dyn;
    if (sh->box_dyn && !geometry) sh->box_dyn |= BOX_STILL;
}

/* Whether point expression `expression` names nothing but the outer repeat's index and count: it holds one value an instance. */
/* @cost O(xnames x names) per expression; xnames <= 8, names = state names; as names_state */
LUMIV_INLINE bool shape_run_fixed(const shapes_t *group, const value_code_t *expression)
{
    return !expression->uses_tick && !names_state(group->doc, expression);
}

/* Point expressions naming nothing but the outer repeat's index and count hold one value an instance, which the build
 * seeded: each is dropped, so a patch no longer evaluates it and the line holds only the runs that read. */
/* @cost O(ptx x xnames x names) per shape; as shape_run_fixed */
static void shape_points_fix(const shapes_t *group, line_draw_t *line)
{
    uint16_t kept = 0;
    for (unsigned run = 0; run < line->n_pt_expr; run++) {
        if (shape_run_fixed(group, &line->pt_expr[run].compile->e)) continue;
        line->pt_expr[run].compile->keep = true;   /* read by every patch: past the build (lumis_trim()) */
        line->pt_expr[kept++] = line->pt_expr[run];
    }
    if (kept == line->n_pt_expr) return;
    line_pt_expr_t *fitted = kept ? lumilang_trim(line->pt_expr, kept * sizeof *line->pt_expr) : NULL;
    if (!kept) free(line->pt_expr);
    line->pt_expr = kept ? (fitted ? fitted : line->pt_expr) : NULL;
    line->n_pt_expr = kept;
}

/* Bit k set: run k of `line` is shape_run_fixed(). */
/* @cost O(ptx x xnames x names) per line; as shape_run_fixed */
static uint16_t line_runs_fixed(const shapes_t *group, const line_draw_t *line)
{
    uint16_t fixed = 0;
    for (unsigned run = 0; run < line->n_pt_expr; run++)
        fixed |= (uint16_t) (shape_run_fixed(group, &line->pt_expr[run].compile->e) << run);
    return fixed;
}

/* A repeat's line, its points resolved once: what the first instance's build_line_points() found, which every instance
 * after it takes whole - its literal coordinates as they stand, each expression's compile and what it names - and
 * only evaluates. Held while the top-level repeat of a group builds. A line it cannot hold (a `repeat` block among the
 * points, over LINE_TEMPLATE_POINTS points, a refused expression) has an entry that is not `usable`: it builds in full. */
#define LINE_TEMPLATE_POINTS 8u
#define LINE_TEMPLATES 4u   /* lines of one repeat that hold one; past it the rest build in full */
typedef struct line_template_node {
    struct line_template_node *next;
    uint16_t node;      /* the line's document node */
    uint8_t points, runs;   /* points; dynamic coordinates */
    bool usable, polar, tick, resize;   /* polar, tick, resize: line_draw_t's polar, pt_expr_tick, pt_expr_resize */
    uint16_t fixed;     /* bit k: run k is shape_run_fixed(): evaluated for each instance, not kept */
    float source[2 * LINE_TEMPLATE_POINTS];   /* the line's src[] as the first instance built it: the dynamic ones are overwritten */
    line_pt_expr_t run[];   /* `runs` of them, in the line's order, their compiles the document's */
} line_template_t;
static line_template_t *s_line_templates;   /* newest first */
static bool s_line_templates_open;   /* the top-level repeat of a group is building: its lines may hold templates */

/* What an instance's node reads, found by its first instance and taken by the rest while their top-level repeat builds
 * (as the line templates are): its compiles, what its `at`, sides, `hidden`, `text` and class read and whether a class
 * swaps its size are the node's, not the instance's. */
#define NODE_READS 8u   /* nodes of one repeat; past it the rest read in full */
typedef struct { uint16_t node; uint8_t box, paint; bool still; } node_reads_t;
static node_reads_t s_node_reads[NODE_READS];
static uint8_t s_node_reads_count;

/* @cost O(nodes) per shape; nodes <= NODE_READS */
static const node_reads_t *node_reads_find(uint16_t node)
{
    for (uint8_t at = 0; s_line_templates_open && at < s_node_reads_count; at++)
        if (s_node_reads[at].node == node) return &s_node_reads[at];
    return NULL;
}

static void node_reads_keep(uint16_t node, uint8_t box, uint8_t paint, bool still)
{
    if (!s_line_templates_open || s_node_reads_count >= NODE_READS) return;
    s_node_reads[s_node_reads_count++] = (node_reads_t) { node, box, paint, still };
}

/* @cost O(templates) per line; templates <= LINE_TEMPLATES */
static line_template_t *line_template_find(uint16_t node)
{
    line_template_t *found = s_line_templates;
    while (found && found->node != node) found = found->next;
    return found;
}

/* Every template and the references it held. */
/* @cost O(templates x runs) per repeat; templates <= LINE_TEMPLATES, runs <= 2 x LINE_TEMPLATE_POINTS */
static void line_templates_drop(void)
{
    while (s_line_templates) {
        line_template_t *template = s_line_templates;
        s_line_templates = template->next;
        free(template);
    }
    s_line_templates_open = false;
    s_node_reads_count = 0;
}

/* Whether every item of `node`'s points is a position, and how many of them there are. */
/* @cost O(items) per line; as line_pt_expand_count */
static bool line_template_positions(ctx_t *context, lumiv_t node, unsigned *count)
{
    *count = 0;
    LUMIV_FOREACH(item, P(context, node, LUMIK_POINTS)) {
        if (!line_pt_is_position(item)) return false;
        ++*count;
    }
    return true;
}

/* An entry for `node` after its first instance built `line` (before shape_points_fix()); `clean`: that build refused nothing. */
/* @cost O(items + ptx x xnames x names) per line; as line_template_positions and shape_points_fixed */
static void line_template_record(ctx_t *context, const shapes_t *group, lumiv_t node, const line_draw_t *line, bool clean)
{
    unsigned templates = 0, positions;
    if (line->packed) return;   /* literal pairs read in place: nothing to resolve */
    for (const line_template_t *held = s_line_templates; held; held = held->next) templates++;
    if (templates >= LINE_TEMPLATES) return;
    bool usable = clean && line->projects && !line->packed && line->n >= 2 && line->n <= LINE_TEMPLATE_POINTS
                  && line_template_positions(context, node, &positions) && positions == line->n;
    line_template_t *template = lumilang_calloc(1, sizeof *template + (usable ? line->n_pt_expr : 0u) * sizeof *template->run);
    if (!template) return;
    template->next = s_line_templates;
    s_line_templates = template;
    template->node = node.h;
    template->usable = usable;
    if (!usable) return;
    if (line->n_pt_expr) memcpy(template->run, line->pt_expr, line->n_pt_expr * sizeof *template->run);
    template->runs = (uint8_t) line->n_pt_expr;
    template->points = (uint8_t) line->n;
    template->polar = line->polar;
    template->fixed = line_runs_fixed(group, line);
    template->tick = line->pt_expr_tick;
    template->resize = line->pt_expr_resize;
    memcpy(template->source, line_src(line), 2u * line->n * sizeof *template->source);
}

/* `line` built from `template` as build_line_points() and shape_points_fix() build it: the same points and runs, with
 * each expression evaluated once and nothing classified, looked up or named. False, nothing done, with no memory. */
/* @cost O(ptx x instr) per line; ptx <= 2 x LINE_TEMPLATE_POINTS, instr <= 64 */
static bool line_template_apply(ctx_t *context, lumiv_t node, line_draw_t *line, const line_template_t *template)
{
    uint8_t kept = 0;   /* the runs a patch evaluates stay with the line */
    for (uint8_t run = 0; run < template->runs; run++) kept += !(template->fixed >> run & 1u);
    if (kept && !(line->pt_expr = lumilang_calloc(kept, sizeof *line->pt_expr))) return false;
    build_line_rotate(context, node, line);
    line->n = template->points;
    line->polar = template->polar;
    memcpy(line_src(line), template->source, 2u * template->points * sizeof *template->source);
    for (uint8_t run = 0; run < template->runs; run++) {
        const line_pt_expr_t *dynamic = &template->run[run];
        pt_expr_lookup_ctx_t lookup = { .axis = dynamic->coord, .tick = lv_tick_get(), .context = context, .tx = &dynamic->compile->e };
        line_pt_put(line, dynamic->pt_idx, dynamic->coord, line_point_evaluate(&dynamic->compile->e, dynamic->pt_idx, template->points, &lookup));
        if (template->fixed >> run & 1u) continue;
        line->pt_expr[line->n_pt_expr++] = *dynamic;
    }
    line->pt_expr_tick = template->tick;
    line->pt_expr_resize = template->resize;
    return true;
}

/* A `label` built as a text record: what it reads, its paint, text and size; placed at the group's first layout. */
/* @cost O(cls x keys + bytes) per text; as text_read */
static __attribute__((noinline)) void shape_text_init(ctx_t *context, shapes_t *group, lumiv_t node)
{
    if (!LUMILANG_SHAPE_TEXT) return (void) (s_part_left_out = "shape-text");   /* the part is left out @req UI-208 */
    bool reads = false, still;
    uint8_t box, paint;
    const node_reads_t *known = node_reads_find(node.h);
    if (known) {
        box = known->box, paint = known->paint, still = known->still;
    } else {
        shapes_compile(group, node, &reads);
        lumiv_t cls = lumiv_get(node, LUMIK_CLASS);
        uint8_t at = value_reads(group->doc, lumiv_get(node, LUMIK_AT)), text = value_reads(group->doc, lumiv_get(node, LUMIK_TEXT));
        box = (uint8_t) (at | value_reads(group->doc, lumiv_get(node, LUMIK_HIDDEN)) | text);
        paint = class_is_conditional(cls, 0) ? value_reads(group->doc, cls) : 0;
        still = box && !at && !text;
        node_reads_keep(node.h, box, paint, still);
    }
    shape_t probe = { .total = (uint8_t) repeat_total_of(context), .rbind = context->in_repeat ? context->repeat_binding.h : 0 };
    uint8_t rep = shapes_rep_of(group, &probe, context);
    if ((probe.total && !rep) || !order_room(group) || !shape_room((void **) &group->st, &group->cap_st, group->n_st, sizeof *group->st)) {
        shape_refused(context);
        return;
    }
    shape_st_t *record = &group->st[group->n_st];
    *record = (shape_st_t) { .node = node.h, .flags = ST_TEXT, .reads = (uint8_t) ((box & 3u) | (paint & 3u) << 2),
                             .i = (uint8_t) repeat_i_of(context) };
    record->t.rep = rep;
    record->t.bits = still ? ST_STILL : 0u;
    group->kinds |= ST_KIND_TEXT;
    lumiv_t hidden = lumiv_get(node, LUMIK_HIDDEN);
    if (lumiv_ok(hidden) && truthy(context, hidden)) record->flags |= ST_HIDDEN;
    if (s_build_run) shape_text_paint(context, group, node, record);   /* a run's texts and boxes are its table's, at the first layout */
    else if (record->flags & ST_HIDDEN) record->t.bits |= ST_UNREAD;   /* hidden: formatted, measured and placed once it shows */
    else shape_text_read(context, group, node, record, true);
    group->ord[group->n++] = group->n_st++;
}

/* A run's template that turns by what it reads: its instances' turns are kept with their places, so the box reads it. */
static void run_turn_reads(shape_t *shape)
{
    if (!s_build_run || !shape->pts_dyn || SHAPE_LINE(shape->ld)->n_pt_expr) return;
    shape->box_dyn = (uint8_t) ((shape->box_dyn | shape->pts_dyn) & ~BOX_STILL);   /* the turn is not `hidden` */
    shape->pts_dyn = 0;
}

/* Seeds the ease slots a later update reads, at_pos() its own. The first layout places every shape, so a coordinate
 * or side with no `ease` is not read here (#3511). */
/* @cost O(texts + instr) per eased value; bounded: two coordinates and two sides */
static void shape_seed_eases(const ctx_t *c, lumiv_t at, const lumiv_t sides[2], const shape_t *sh)
{
    lumiv_t comp[2];
    if (lumiv_ok(at) && (line_pt_comps(at, comp), lumiv_eased(comp[0]) || lumiv_eased(comp[1])))
        at_pos(c, at, sh->i, sh->total, NULL);
    for (int k = 0; k < 2; k++) {
        if (!lumiv_is_obj(sides[k]) || !lumiv_eased(sides[k])) continue;
        size_val_t s = size_value(c, sides[k], sh->i, sh->total);
        if (s_ease_mode == EASE_TRACK) ease_keep(sides[k].h, ease_of(sides[k], repeat_i_of(c)), s.pct ? s.pct100 : s.px, 0, false);
    }
}

/* The points of a line in an open repeat: from its template where it holds a usable one, else in full, and the first
 * instance then leaves a template for the rest. */
/* @cost O(pts x count x instr + ptx x len) per shape; as shape_init */
static __attribute__((noinline)) void shape_line_points(ctx_t *context, shapes_t *group, lumiv_t node, line_draw_t *line)
{
    line_template_t *template = line_template_find(node.h);
    if (template && template->usable && line_template_apply(context, node, line, template)) return;
    int refused = context->rep->ignored_props;
    build_line_points(context, node, line);
    if (!template) line_template_record(context, group, node, line, context->rep->ignored_props == refused);
    shape_points_fix(group, line);
}

/* A shape's points: from its repeat's line template, or in full; a run's template keeps the runs that read only the index
 * (shapes_run()), which every other instance drops once evaluated. True where a patch evaluates a run again: one that reads
 * more than the indexes (shape_run_fixed()), as an instance of its own would keep. */
/* @cost O(pts x count x instr + ptx x len) per shape; as shape_line_points */
static bool shape_points_build(ctx_t *context, shapes_t *group, lumiv_t node, line_draw_t *line)
{
    if (s_line_templates_open) {
        shape_line_points(context, group, node, line);
        return line->n_pt_expr;
    }
    build_line_points(context, node, line);
    if (!s_build_run) shape_points_fix(group, line);
    else if (line->n_pt_expr <= 16u) return line_runs_fixed(group, line) != (uint16_t) ((1u << line->n_pt_expr) - 1u);   /* a bit a run */
    return line->n_pt_expr;
}

/* Path `node`'s `d` read once, and the kind it is built as: turned, a polygon of its box's corners; else a box, drawn from
 * its path. */
/* @cost O(len) per node; as path_keep */
static int path_kind(ctx_t *context, shapes_t *group, lumiv_t node)
{
    path_keep(context, group, node);
    if (!lumiv_ok(lumiv_get(node, LUMIK_ROTATE))) return LUMIVV_BOX;
    group->kinds |= ST_KIND_PATH;
    return LUMIVV_POLYGON;
}

/* A turned path's line: its box's corners and its `rotate`; false, as its points read nothing. */
/* @cost O(texts + instr) per path; as rotate_value */
static bool path_turn_build(ctx_t *context, lumiv_t node, line_draw_t *line)
{
    path_corners(line);
    build_line_rotate(context, node, line);
    return false;
}

/* @cost O(pts x count x instr + ptx x len) per shape; pts <= LUMILANG_POINTS_MAX_EXPANDED, ptx <= 2 x pts, len <= 200 */
static void shape_init(ctx_t *c, shapes_t *g, lumiv_t node)
{
    int t = lumiv_vocab(lumiv_get(node, LUMIK_TYPE));
    if (t == LUMIVV_LABEL) {
        shape_text_init(c, g, node);
        return;
    }
    bool path = t == LUMIVV_PATH;
    if (path && !LUMILANG_PATHS) return (void) (s_part_left_out = "paths");   /* the part is left out @req UI-208 */
    if (path) t = path_kind(c, g, node);
    if (t != LUMIVV_BOX && t != LUMIVV_POLYGON && t != LUMIVV_LINE) {
        LUMILOG(W, 90, "a shapes group draws box, polygon, path, line, label and repeat; a child is not drawn");
        c->rep->ignored_props++;
        return;
    }
    if (!LUMILANG_LINES && t != LUMIVV_BOX) return (void) (s_part_left_out = "lines");   /* the part is left out @req UI-208 */
    shape_t loc, *sh = &loc;
    *sh = (shape_t) { .node = node.h, .i = (uint8_t) repeat_i_of(c),
                      .total = (uint8_t) repeat_total_of(c), .rbind = c->in_repeat ? c->repeat_binding.h : 0 };
    bool reads = false;   /* shapes_compile() ORs into it: UBSan read an uninitialised bool */
    const node_reads_t *known = node_reads_find(node.h);
    if (!known) shapes_compile(g, node, &reads);
    lumiv_t at = lumiv_get(node, LUMIK_AT);
    lumiv_t sides[2] = { shape_size(c, node, LUMIK_WIDTH), shape_size(c, node, LUMIK_HEIGHT) };
    if (known) {
        sh->box_dyn = known->box, sh->paint_dyn = known->paint;
    } else {
        shape_box_reads(c, g, node, sh, sides);
        node_reads_keep(node.h, sh->box_dyn, sh->paint_dyn, false);
    }
    if (t != LUMIVV_BOX && !(sh->ld = line_draw_alloc(c, node, t == LUMIVV_POLYGON)))
        LUMILOG(W, 101, "no memory for a shape's points; it is not drawn");
    if (SHAPE_LINE(sh->ld)) {
        bool rereads = path ? path_turn_build(c, node, SHAPE_LINE(sh->ld)) : shape_points_build(c, g, node, SHAPE_LINE(sh->ld));
        g->tick |= SHAPE_LINE(sh->ld)->pt_expr_tick;
        sh->pts_dyn = value_reads(g->doc, lumiv_get(node, LUMIK_ROTATE)) | (rereads ? READ_STATE : 0) | (SHAPE_LINE(sh->ld)->pt_expr_tick ? READ_TICK : 0);
        run_turn_reads(sh);
    }
    shape_paint_looked(c, g, node, sh, sh->total ? held_picks(c, node) : 0);
    shape_seed_eases(c, at, sides, sh);
    shape_store(c, g, sh, node);
}

/* How many children `repeat` has, the first in `*first`, when it takes a `binding` only if `bound` and none of its names
 * eases (an eased name has a slot an instance); else 0. */
/* @cost O(names + children) per repeat; names = its `binding`'s, children = its own */
static unsigned run_children(lumiv_t repeat, bool bound, lumiv_t *first)
{
    lumiv_t binding = lumiv_get(repeat, LUMIK_BINDING);
    unsigned children = 0;
    *first = lumiv_none();
    if (lumiv_ok(binding) && !bound) return 0;
    LUMIV_FOREACH(name, binding) if (lumiv_eased(name)) return 0;
    LUMIV_FOREACH(child, lumiv_get(repeat, LUMIK_CHILDREN)) if (children++ == 0) *first = child;
    return children;
}

/* What part `leaf` of a run reads outside its `at`, `hidden`, `rotate`, `text`, sides, class and points. */
/* @cost O(keys x xnames x names) per part; keys = its own, the rest as value_reads */
static uint8_t run_leaf_reads(lumiv_t leaf)
{
    uint8_t reads = 0;
    LUMIV_FOREACH(part, leaf) {
        uint16_t key = lumiv_key(part);
        if (key != LUMIK_AT && key != LUMIK_HIDDEN && key != LUMIK_ROTATE && key != LUMIK_WIDTH && key != LUMIK_HEIGHT && key != LUMIK_CLASS && key != LUMIK_TEXT
            && key != LUMIK_POINTS)
            reads |= value_reads(leaf.d, part);
    }
    return reads;
}

/* What `node` of a run's repeat chain reads outside its parts' (the children of `inner`, run_leaf_reads()) and the
 * `binding` of the repeat. */
/* @cost O(nodes x keys x xnames x names) per repeat; keys = a part's own, the rest as value_reads; bounded: a node's keys are its few */
static uint8_t run_other_reads(lumiv_t node, lumiv_t inner)
{
    uint8_t reads = 0;
    LUMIV_FOREACH(part, node) {
        uint16_t key = lumiv_key(part);
        if (key == LUMIK_CHILDREN) {
            LUMIV_FOREACH(child, part) reads |= node.h == inner.h ? run_leaf_reads(child) : run_other_reads(child, inner);
        } else if (key != LUMIK_BINDING) {
            reads |= value_reads(node.d, part);
        }
    }
    return reads;
}

/* Whether `repeat` reads state only in its parts' (`inner`'s children) `at`, sides, `hidden`, `rotate` and points and in
 * its own `binding`, which a run's table keeps per instance and reads again when a key moves (run_update()), and elsewhere
 * only its indexes (value_reads(), its `as` the outer one). Reading points are a template's runs, each instance's pixels its
 * table's (RV_PIXELS); shapes_run() refuses those a record cannot hold. A reading paint is kept per instance in a shape_t. */
/* @cost O(nodes x keys x xnames x names) per repeat; as run_other_reads */
static bool run_reads_boxes(lumiv_t repeat, lumiv_t inner)
{
    uint16_t outer = s_build_as;
    lumiv_t as = lumiv_get(repeat, LUMIK_AS);
    s_build_as = lumiv_is_str(as) ? as.h : 0;
    bool eased = false;
    LUMIV_FOREACH(leaf, lumiv_get(inner, LUMIK_CHILDREN))
        LUMIV_FOREACH(part, leaf) eased |= (lumiv_key(part) == LUMIK_AT || lumiv_key(part) == LUMIK_HIDDEN || lumiv_key(part) == LUMIK_ROTATE
                                         || lumiv_key(part) == LUMIK_WIDTH || lumiv_key(part) == LUMIK_HEIGHT) && lumiv_eased(part);
    bool fits = !run_other_reads(repeat, inner) && !(eased && value_reads(repeat.d, repeat));
    s_build_as = outer;
    return fits;
}

/* Whether `leaf`'s points are more than a run's template holds (RUN_PIXEL_POINTS) while one of them reads. */
/* @cost O(pts) per run; pts <= 32 (LUMILANG_LINE_MAX_POINTS); bounded: a point's two coordinates */
static bool run_points_past(lumiv_t leaf)
{
    lumiv_t points = lumiv_get(leaf, LUMIK_POINTS);
    if (lumiv_len(points) <= RUN_PIXEL_POINTS) return false;
    LUMIV_FOREACH(point, points) LUMIV_FOREACH(coordinate, point) if (!lumiv_is_num(coordinate)) return true;
    return false;
}

/* Whether `leaf` is a kind a run draws: a line or polygon whose points a template holds, a box, a path (a box drawn from
 * its one outline, its `d` read once a node by path_keep()), or a label whose paint is its record's (no class condition)
 * and whose `instances` texts stay within a table's 16-bit starts. */
/* @cost O(refs + pts) per run; as class_is_conditional and run_points_past */
static bool run_leaf_kind(lumiv_t leaf, int instances)
{
    int type = lumiv_vocab(lumiv_get(leaf, LUMIK_TYPE));
    if (type == LUMIVV_LABEL) return LUMILANG_SHAPE_TEXT && !class_is_conditional(lumiv_get(leaf, LUMIK_CLASS), 0) && instances <= (int) RUN_TEXTS_MAX;
    if (type == LUMIVV_LINE || type == LUMIVV_POLYGON) return LUMILANG_LINES && !run_points_past(leaf);
    return type == LUMIVV_BOX || (LUMILANG_PATHS && type == LUMIVV_PATH);
}

/* The parts of a top-level `repeat`, its lines, polygons, boxes and labels, when each can be one template record (a
 * run of its own, drawn instance-major with the others): the repeat (or the one it nests, its only child, under an `as`) holds only
 * those, at most RUN_PARTS_MAX, and, flat, a `binding` none of whose names eases; no part's class reads `tick` and they
 * read state only where run_reads_boxes() allows; else 0. `*inner`: the repeat holding the parts. shapes_run() confirms
 * them on instance 0. */
/* @cost O(nodes x keys x xnames x names) per repeat; as run_reads_boxes */
static unsigned run_parts(lumiv_t repeat, bool *nested, lumiv_t *inner)
{
    lumiv_t first;
    unsigned parts = run_children(repeat, true, &first);
    *inner = repeat;
    *nested = parts == 1u && is_repeat(first);
    if (*nested) {
        *inner = first;
        parts = !lumiv_is_str(lumiv_get(repeat, LUMIK_AS)) || lumiv_ok(lumiv_get(repeat, LUMIK_BINDING)) ? 0u : run_children(first, false, &first);
    }
    int instances = repeat_count(repeat) * (*nested ? repeat_count(*inner) : 1);
    if (!parts || parts > RUN_PARTS_MAX || instances < 1) return 0;   /* no instance: nothing to template */
    LUMIV_FOREACH(leaf, lumiv_get(*inner, LUMIK_CHILDREN))
        if (is_repeat(leaf) || !run_leaf_kind(leaf, instances) || (value_reads(leaf.d, lumiv_get(leaf, LUMIK_CLASS)) & READ_TICK)) return 0;
    return run_reads_boxes(repeat, *inner) ? parts : 0u;
}

/* Nested repeats multiply past 32 bits, so a count is held here: still past the limit, never wrapped under it. */
#define SHAPES_COUNT_HELD (1u << 20)
_Static_assert(SHAPES_COUNT_HELD > LUMILANG_SHAPES_MAX && SHAPES_COUNT_HELD <= UINT32_MAX / (LUMILANG_REPEAT_MAX_COUNT + 1u),
               "a held count stays past the limit, and a count plus a repeat's times it fits 32 bits");

/* Shapes once every repeat is expanded, as lumilangcheck's shapesIn() counts them, exact up to SHAPES_COUNT_HELD; `*reps`
 * (top level only) at most the g->rep entries they take: one per repeat, or with `as` one per instance of each repeat or
 * run of shapes inside; `*spared` the shapes the `*templates` runs (shapes_run()) likely to be built stand for beyond
 * their one each. @req SEC-27 */
/* @cost O(nodes x xnames x names) per build; nodes = the group's subtree, each repeat's read once (run_leaf) */
static unsigned shapes_count(lumiv_t kids, unsigned *reps, unsigned *spared, unsigned *templates)
{
    unsigned n = 0;
    LUMIV_FOREACH(k, kids) {
        if (n > SHAPES_COUNT_HELD) n = SHAPES_COUNT_HELD;
        if (!is_repeat(k)) { n++; continue; }
        unsigned grown = (unsigned) repeat_count(k) * shapes_count(lumiv_get(k, LUMIK_CHILDREN), NULL, NULL, NULL), runs;
        bool nested;
        lumiv_t inner;
        if (spared && grown && (runs = run_parts(k, &nested, &inner))) {   /* one template of `runs` parts; order_room() grows past it */
            *spared += grown - runs;
            *templates += runs;
        }
        n += grown;
        if (!reps) continue;
        unsigned parts = 0;
        bool shapes = false;
        LUMIV_FOREACH(s, lumiv_get(k, LUMIK_CHILDREN)) is_repeat(s) ? parts++ : (shapes = true);
        *reps += (lumiv_ok(lumiv_get(k, LUMIK_AS)) ? (unsigned) repeat_count(k) : 1u) * (parts + shapes);
    }
    return n < SHAPES_COUNT_HELD ? n : SHAPES_COUNT_HELD;
}

/* Whether no entry of g->rep stands for an `as` repeat of this name and count: all of its instances' entries are then its own,
 * one index each, so a lookup need read only the entries made since its instance began. */
/* @cost O(reps) per repeat; reps <= 255 */
static bool repeat_unshared(const shapes_t *group, uint16_t as, uint8_t total)
{
    for (uint8_t entry = 0; entry < group->n_rep; entry++)
        if (group->rep[entry].as == as && group->rep[entry].ot == total) return false;
    return true;
}

/* What a top-level repeat's build sets up for its instances: its `as` for the names they read (and whether its instances'
 * table entries are all its own, repeat_unshared()) and, past one instance, room for its lines' templates. */
/* @cost O(reps) per repeat; reps <= 255 */
static bool shapes_repeat_begin(ctx_t *context, shapes_t *group, lumiv_t as, bool top)
{
    if (top) s_line_templates_open = context->repeat_total > 1;
    if (!lumiv_is_str(as)) return false;
    s_build_as = context->outer_as = as.h;
    context->outer_total = (uint8_t) context->repeat_total;
    return repeat_unshared(group, as.h, context->outer_total);
}

/* shapes_repeat_begin()'s state, put back; the lines' templates go with the repeat. */
/* @cost O(templates x runs) per repeat; as line_templates_drop */
static void shapes_repeat_end(ctx_t *context, shapes_t *group, lumiv_t as, bool top)
{
    if (top) line_templates_drop();
    if (!lumiv_is_str(as)) return;
    s_build_as = context->outer_as = context->outer_i = context->outer_total = 0;
    group->repeat_from = 0;
}

/* Counted each time it is met, logged once a build: an outer repeat with no `as` meets it every instance. @req SEC-27 */
static void shapes_too_deep(ctx_t *context)
{
    if (!context->deep_repeat_logged) LUMILOG(W, 112, "a repeat nests one level deep in a shapes group; a deeper one is not drawn");
    context->deep_repeat_logged = true;
    context->rep->ignored_props++;
}

/* A repeat's instances; inside a top-level one (`depth` 0) a repeat nests, its index read by the outer's `as`. `depth`
 * -1: instance 0 alone, of a top-level one and of the one it nests (shapes_run()). One with no shape in it is not walked:
 * the group's shape limit does not bound the instances of nothing. @req SEC-27 */
/* @cost O(reps x (pts x count x instr + ptx x len) + nodes) per build; reps <= 255, nodes = its subtree, counted once a call */
static void shapes_repeat(ctx_t *c, shapes_t *g, lumiv_t k, int depth)
{
    if (!shapes_count(lumiv_get(k, LUMIK_CHILDREN), NULL, NULL, NULL)) return;
    bool first = depth < 0;
    if (first) depth = c->in_repeat ? 1 : 0;
    repeat_scope_t rs = { true, 0, repeat_count(k), lumiv_get(k, LUMIK_BINDING) };
    rs.binding.s = c->fs;
    lumiv_t as = depth ? lumiv_none() : lumiv_get(k, LUMIK_AS);
    repeat_scope_swap(c, &rs);
    bool top = !depth && !first, unshared = shapes_repeat_begin(c, g, as, top);
    for (int32_t i = 0; i < (first ? 1 : c->repeat_total); i++) {
        c->repeat_i = i;
        if (lumiv_is_str(as)) {
            c->outer_i = (uint8_t) i;
            g->repeat_from = unshared ? g->n_rep : 0;
        }
        LUMIV_FOREACH(s, lumiv_get(k, LUMIK_CHILDREN)) {
            if (!is_repeat(s)) {
                shape_init(c, g, s);
                if (first) s_build_run = (uint8_t) (s_build_run + 4u);   /* a template's next part: the next run slot */
            }
            else if (!depth) shapes_repeat(c, g, s, first ? -1 : 1);
            else if (!c->repeat_i && !c->outer_i) {   /* once, not per instance */
                shapes_too_deep(c);
            }
        }
    }
    repeat_scope_swap(c, &rs);
    shapes_repeat_end(c, g, as, top);
}

/* Whether the shapes built last, group->ord[from] on, are `parts` templates a run draws every instance from: records,
 * each in its run's own repeat entry. */
/* @cost O(parts) per repeat; parts <= RUN_PARTS_MAX */
static bool run_records(const shapes_t *group, uint16_t from, unsigned parts)
{
    if (group->n != from + parts) return false;
    for (uint16_t shape = from; shape < group->n; shape++)
        if ((group->ord[shape] & ORD_DYN) || !record_run(group, &group->st[group->ord[shape]])) return false;
    return true;
}

/* A top-level repeat of lines, polygons, boxes and labels reading only its indexes, built as one template record a part
 * (instance 0), each part a run: its build is one instance's, whatever its count, and its instances are placed from it
 * when drawn, each instance's parts in turn. False, building nothing, where it is not such a repeat. @req UI-59 */
/* @cost O(parts x (pts + ptx x len)) per repeat; as shape_init() a part; bounded: shapes_repeat() builds instance 0 alone */
static bool shapes_run(ctx_t *context, shapes_t *group, lumiv_t repeat)
{
    bool nested;
    lumiv_t inner;
    unsigned parts = LUMILANG_TEMPLATES ? run_parts(repeat, &nested, &inner) : 0u;
    if (!parts || group->run_count + parts > group->cap_runs) return false;
    uint16_t from = group->n, records = group->n_st, dynamic = group->n_dyn;
    uint8_t entries = group->n_rep;   /* the run entry goes too: SHAPES_REPS_MAX counts what is kept */
    uint16_t pairs = s_kept_pair_count;
    const point_runs_t *held = s_point_runs;
    s_build_run = (uint8_t) ((nested ? RUN_NESTED : RUN_FLAT) | group->run_count << 2);
    shapes_repeat(context, group, repeat, -1);   /* instance 0 */
    s_build_run = 0;
    if (run_records(group, from, parts)) {
        ctx_t reader;   /* a text run reading no state reads its texts and sizes now, as an expanded label (shape_text_init()) */
        shapes_ctx(group, lumilang_live_state(group->doc), &reader);
        for (unsigned part = 0; part < parts; part++) {   /* the rest is read at the first layout */
            shapes_run_t *table = &group_runs(group)[group->run_count++];
            *table = (shapes_run_t) { .varies = RV_LOOSE, .parts = (uint8_t) (part ? 0u : parts) };
            const shape_st_t *record = &group->st[group->ord[from + part]];
            const point_runs_t *runs = record_point_runs(group, record);
            for (uint8_t run = 0; runs && run < runs->count; run++) runs->run[run].compile->keep = true;   /* read by every layout: past the build (lumis_trim()) */
            if (st_text(record) && !record->reads) {
                run_tabulate(&reader, group, (uint16_t) (from + part), table, NULL, 0);
                table->kind = 0;   /* classified at the first layout, which knows the box */
            }
        }
        return true;
    }
    for (uint16_t shape = dynamic; LUMILANG_LINES && shape < group->n_dyn; shape++) line_draw_free(group->dyn[shape].ld);
    group->n = from;
    group->n_st = records;
    group->n_dyn = dynamic;
    group->n_rep = entries;
    s_kept_pair_count = pairs;
    point_runs_drop(&s_point_runs, held);   /* a later instance would find them and read compiles lumis_trim() freed */
    return false;
}

/* @cost O(shapes x (pts x count x instr + ptx x len)) per build; shapes <= 1024 */
static void shapes_children(ctx_t *c, shapes_t *g, lumiv_t kids)
{
    LUMIV_FOREACH(kid, kids) {
        if (!is_repeat(kid)) shape_init(c, g, kid);
        else if (!shapes_run(c, g, kid)) shapes_repeat(c, g, kid, 0);
    }
}

/* @cost O(1) per build; bounded: a node's keys */
static shapes_t *shapes_new(ctx_t *c, lumiv_t node)
{
    unsigned reps = 0, spared = 0, templates = 0, n = shapes_count(lumiv_get(node, LUMIK_CHILDREN), &reps, &spared, &templates), nb = 0;
    LUMIV_FOREACH(b, lumiv_get(node, LUMIK_BINDING)) if (nb < LUMILANG_SHAPES_BINDINGS) nb++;
    if (n > LUMILANG_SHAPES_MAX) {
        LUMILOG(E, 102, "a shapes group of %u shapes is past the limit of %u; nothing inside it is drawn", n, (unsigned) LUMILANG_SHAPES_MAX);
        c->rep->ignored_props++;
        return NULL;
    }
    if (reps > SHAPES_REPS_MAX) {   /* a shape past the table would lose its outer index */
        LUMILOG(E, 113, "a shapes group of %u repeat instances is past the limit of %u; nothing inside it is drawn", reps, (unsigned) SHAPES_REPS_MAX);
        c->rep->ignored_props++;
        return NULL;
    }
    templates = templates < RUNS_MAX ? templates : RUNS_MAX;
    size_t runs_at, order_at;
    runs_at = SHAPES_BIND_AT + nb * sizeof(shapes_bind_t);
    runs_at = (runs_at + _Alignof(shapes_run_t) - 1) / _Alignof(shapes_run_t) * _Alignof(shapes_run_t);
    order_at = runs_at + (templates ? (1u + templates) * sizeof(shapes_run_t) : 0u);   /* bind[], frame, runs[], ord[]: one block */
    shapes_t *g = lumilang_calloc(1, order_at + (n - spared) * sizeof(uint16_t));
    if (!g) {
        LUMILOG(W, 91, "no memory for a shapes group of %u shapes; the document is refused", n);
        c->rep->ignored_props++;
        return NULL;
    }
    *g = (shapes_t) { .doc = c->doc, .node = node.h,
                      .end = luminode_end(node.d, node.h),
                      .outline = token_by_id(LUMIVV_OUTLINE), .scope = node.s,
                      .cap_bind = (uint8_t) nb,
                      .cap_runs = (uint8_t) templates,
                      .ord = (uint16_t *) ((char *) g + order_at), .cap_order = (uint16_t) (n - spared) };
    g->active = c->active;
    return g;
}

/* Whether expression text `chars` names `g.uptime`, `tick` or `progress`. */
/* @cost O(len) per call; len <= 200 (an expression's text); bounded: one cursor, value_name_end() advances it */
static bool text_reads_tick(const char *chars, unsigned count)
{
    for (unsigned at = 0; chars && at < count; at++) {   /* only a name's first letter can start one of the three */
        const char *name = chars + at;
        if ((*name != 't' && *name != 'p' && *name != 'g') || (at && (is_letter(name[-1]) || is_digit(name[-1]) || name[-1] == '.'))) continue;
        unsigned length = (unsigned) (value_name_end(name, chars + count) - name);
        if ((length == 4 && !memcmp(name, "tick", 4)) || (length == 8 && (!memcmp(name, "progress", 8) || !memcmp(name, "g.uptime", 8))))
            return true;
        at += length - 1;
    }
    return false;
}

/* Whether a value program or `expr` under `root`, points included, names `g.uptime`, `tick` or `progress`. */
/* @cost O(nodes + len) per call; nodes = the subtree's, len = its expression text; bounded: one cursor */
LUMILANG_HOT static bool nodes_name_tick(const luminode_doc_t *document, uint16_t root)
{
    for (uint16_t node = luminode_step(document, root), end = luminode_end(document, root); node < end; node = luminode_step(document, node)) {
        const luminode_t *at = luminode_at(document, node);
        if ((luminode_mt(at) & LUMINODE_TYPE_MASK) != LUMIN_PROGRAM && luminode_ky(at) != LUMIK_EXPR) continue;
        unsigned length = 0;
        const char *text = luminode_program_text(document, node, &length);
        if (text && text_reads_tick(text, length)) return true;
    }
    return false;
}

/* Whether group `v` reads the clock, known before its children compile: 2 where a param or a default of its instance, or
 * of one it was made in, names it (a name or a `{"param"}` may reach it; no program is compiled to ask), else 1 where a
 * program under `v` names it. */
/* @cost O(nodes + len) per call; as nodes_name_tick; bounded: an instance's chain, each one's `params` and instance node once */
LUMILANG_HOT static uint8_t subtree_reads_tick(const ctx_t *context, lumiv_t v)   // namecheck: ok the file's short names, renamed with it
{
    const lumilang_scope_t *scopes = context->scopes->s;
    for (uint16_t scope = LUMIS_INDEX(v.s); scope && (scope = lumis_owner(scopes, scope)) != 0; scope = scopes[scope].caller)   /* a copy: its caller */
        if (nodes_name_tick(v.d, scopes[scope].node) || (scopes[scope].params && nodes_name_tick(v.d, scopes[scope].params))) return 2;
    return nodes_name_tick(v.d, v.h);
}

/* `node`'s `binding` entries into the group's cap_bind slots, their values compiled; `*reads` set where one reads state. */
/* @cost O(binds x texts) per build; binds <= 8 */
static void shapes_names_take(shapes_t *group, lumiv_t node, bool *reads)
{
    LUMIV_FOREACH(b, lumiv_get(node, LUMIK_BINDING)) {
        unsigned len = 0;
        const char *name = luminode_key_span(b.d, b.h, &len);
        if (name && len <= UINT8_MAX && group->n_bind < group->cap_bind)
            group_bind(group)[group->n_bind++] = (shapes_bind_t) { .name = name, .len = (uint8_t) len, .h = b.h };
        shapes_compile(group, lumiv_val(b), reads);
    }
}

/* Group `node` built for `o` with no event of its own yet: shapes_build() adds them.
 * `dyn`: something in it reads state. */
/* @cost O(shapes x (pts x count x instr + ptx x len) + binds x (texts + instr)) per build; shapes <= 1024, binds <= 8 */
static __attribute__((noinline)) shapes_t *shapes_make(ctx_t *context, lumiv_t node, bool *dynamic)
{
    shapes_t *group = shapes_new(context, node);
    if (!group) return NULL;
    bool reads = false;
    shapes_names_take(group, node, &reads);
    group->tick = subtree_reads_tick(context, node);
    for (shapes_bind_t *binding = group_bind(group); binding < group_bind(group) + group->n_bind; binding++)
        binding->ease.self = shapes_eases_itself(group, lumiv_val(lumiv_at_scope(group->doc, binding->h, group->scope)));
    const shapes_t *outer = context->shapes;
    uint32_t tick = context->tick;
    context_group_set(context, group);
    context->tick = lv_tick_get();
    shapes_bindings(context, group, false);   /* still 0 x 0: `w` and `h` read 0, never a state key */
    group->layout_width = group->layout_height = -1;
    s_points_unsized = true;   /* its first layout (shapes_layout()) evaluates every point reading its box */
    shapes_children(context, group, lumiv_get(node, LUMIK_CHILDREN));
    s_points_unsized = false;
    shapes_looks_drop(group);
    shapes_name_masks(group);
    context_group_set(context, outer);
    context->tick = tick;
    *dynamic = reads;
    for (uint16_t dynamic_index = 0; dynamic_index < group->n_dyn; dynamic_index++)
        *dynamic |= (group->dyn[dynamic_index].box_dyn | group->dyn[dynamic_index].paint_dyn | group->dyn[dynamic_index].pts_dyn) != 0;
    for (uint16_t static_index = 0; static_index < group->n_st; static_index++) *dynamic |= group->st[static_index].reads != 0;
    void *t;
    shapes_records_fit(context, group);
    if (group->n_dyn < group->cap_dyn && (t = lumilang_trim(group->dyn, group->n_dyn * sizeof *group->dyn))) { group->dyn = t; group->cap_dyn = group->n_dyn; }
    shapes_turn_init(group);
    return group;
}

/* A group stating `overflow` (a length) paints that far past its box: kept on the group, both builds read it. @req UI-31 */
/* @cost O(program) per call; as length_of */
static uint16_t shapes_reach_read(ctx_t *c, shapes_t *group, lumiv_t node)
{
    lumiv_t reach = P(c, node, LUMIK_OVERFLOW);
    if (lumiv_ok(reach)) group->reach = (uint16_t) clampi(length_of(c, reach, LUMIK_OVERFLOW, "shapes", 0), 0, INT16_MAX);
    return group->reach;
}
