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

/* What a shape paints, one copy a group for every shape painting it (g->look): two instances of a repeat, two polygons of
 * a colour. A line's stroke is in `bg`, its fill in `border` and its width in `border_w`; a text's colour in `bg`, its font
 * role in `radius`. */
LUMILANG_UNPADDED_BEGIN
typedef struct {
    lv_color_t bg, border;   // namecheck: ok existing name, only moved off a line that held the ramp's colour
    ramp_t ramp;
    lv_opa_t bg_opa, opa;
    uint16_t picks;    /* the branches its classes' conditions took (class_picks()), 0 unknown */
    int16_t border_w, radius;   /* a record's width already: no screen is 32 K px, so lengths clamp (shape_paint_class()) */   // namecheck: ok existing name, only narrowed
    uint8_t reads;     /* while `picks` is known, the keys its classes read (SHAPES_KEY_*); not what it paints */
    uint8_t shadow;    /* 1 + the group's shadow[] entry its classes state (shapes_shadow()), 0 none */
#if LUMILANG_LIGHTS
    paint_light_t light;      /* a box's `fill-glow` (0: no light) and `fill-glow-at` */
#endif
    uint16_t form;     /* FORM_*, and a line record's point count */
} shape_paint_t;
LUMILANG_UNPADDED_END
_Static_assert(sizeof(shape_paint_t) == (LUMILANG_LIGHTS ? 24 : 22), "a look is 24 B, 22 without lights");
#define FORM_POINTS 0x1Fu   /* the points of a line kept as a record */
#define FORM_CLOSED 0x20u
#define FORM_STROKE 0x40u
#define FORM_KEPT 0x80u     /* its points are pairs of g->kept, not its document node's */
#define FORM_TURNED 0x100u  /* and before them there, a pair holding its turn as a float */
#define FORM_LIVE 0x200u    /* a line no record holds: g->line */
#define FORM_TEXT 0x400u
#define SHAPE_PATH_RADIUS INT16_MIN   /* a box's radius no class gives: the box is a path's (lumilang_path.inc) */

/* An area in int16 px, as shapes, records and frames keep one; lv_area_t only where LVGL takes it. */
LUMILANG_UNPADDED_BEGIN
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

/* One shape as a layout, an update or a draw reads it: on the stack, from its record (shape_load()). */
typedef struct {
    uint16_t node, rbind;       /* the node, and its repeat's `binding` */
    uint8_t i, total;
    bool hidden, vis;
    uint8_t box_dyn, paint_dyn, pts_dyn;   /* what each part reads: READ_STATE | READ_TICK, the box's with BOX_STILL */
    uint8_t rep;                /* 1 + its entry in g->rep, which carries an outer repeat's index (0: none) */
    uint16_t pts, look;         /* its record's; `look` as last found, LOOK_NONE before */
    uint16_t resolved;          /* the picks shape_paint() just resolved it with, for the pass's memo; 0 none */
    area16_t box, drawn;        /* in the group's content box; `drawn` what it paints, when `vis` */
    shape_paint_t paint;
    line_draw_t *ld;            /* a polygon's or line's points; NULL for a box */
} shape_t;  /* .total's uint8_t fit is asserted at LUMILANG_REPEAT_MAX_COUNT's #define */
#define LOOK_NONE UINT16_MAX
/* A shape's line, read: NULL without the lines part, where shape_init() refuses a line and shape_load() and shape_keep()
 * keep none, so what only a line reaches is not linked (test_minimal.py's boxes build holds it). @req UI-208 */
#define SHAPE_LINE(line) (LUMILANG_LINES ? (line) : NULL)

/* A path, turned or not: it is drawn from its own curves, not from its box or its line. */
static inline bool shape_is_path(const shape_t *shape) { return LUMILANG_PATHS && shape->paint.radius == SHAPE_PATH_RADIUS; }

/* A shape as its group keeps it, every kind alike. `reads`: its box's READ_*, the paint's shifted by 2. `pts`: a line's points,
 * as its document node or, with FORM_KEPT, their first pair in g->kept; a FORM_LIVE one's place in g->line; a text's in
 * g->text, 0 while none was read. */
LUMILANG_UNPADDED_BEGIN
typedef struct {
    uint16_t node;             /* the node it draws */
    int16_t x1, y1, x2, y2;    /* its box in the group's content box */
    uint16_t look : 10, reads : 4, hidden : 1, still : 1;   /* `still`: BOX_STILL */
    uint8_t i, rep;            /* `rep`: 1 + its g->rep entry, 0 none */
    uint16_t pts;
} shape_st_t;
LUMILANG_UNPADDED_END
_Static_assert(sizeof(shape_st_t) == 16, "shape_st_t is 16 B: one a repeat instance");
_Static_assert(LUMILANG_SHAPES_MAX <= 1u << 10, "a record's look fits its 10 bits: a group holds no more looks than shapes (look_of())");

/* A record's box from a shape's. */
LUMIV_INLINE void record_box_take(shape_st_t *record, area16_t box)
{
    record->x1 = box.x1, record->y1 = box.y1, record->x2 = box.x2, record->y2 = box.y2;
}
#define BOX_STILL 4u   /* in box_dyn: only `hidden` reads; `at`, `width` and `height` read nothing, so the box holds */
#define KEPT_FINE 0x8000u   /* in a FORM_KEPT `pts`: the points are two floats each (two pairs), not hundredths of a percent */
#define KEPT_AT_MAX 0x7FFFu   /* the last pair a record's `pts` can index */

/* A line no record holds (FORM_LIVE), and what it painted. */
typedef struct { line_draw_t *line; area16_t drawn; } shapes_line_t;

/* A repeat that shapes were built in: its `binding` and count, and its outer repeat's `as`, index and count, what
 * shape_eval() re-reads them with. */
typedef struct { uint16_t rbind; uint8_t total, oi; uint16_t as; uint8_t ot; } shapes_rep_t;

#define SHAPES_REPS_MAX 255

#define RECORD_POINTS_MAX 16u   /* a line record's points (line_record_fits()); a longer line keeps its line_draw_t */
_Static_assert(RECORD_POINTS_MAX <= FORM_POINTS, "a look keeps its line's point count in 5 bits");
typedef union { line_draw_t ld; char room[sizeof(line_draw_t) + RECORD_POINTS_MAX * sizeof(lv_point_precise_t)]; } shape_ld_t;   // namecheck: ok ld and shape_ld_t as before; the room is sized by RECORD_POINTS_MAX

/* The looks a build or update of a group just resolved, by template and the branches its class conditions took: every
 * instance taking them paints alike, since a class's paint keys are literals. The oldest replaced; none outlives its pass
 * (a look keeps its branches, so a later patch resolves only what flips). */
#define LOOK_MEMOS 8u
static struct { uint16_t node, picks, look; } s_look_memo[LOOK_MEMOS];
static uint8_t s_look_memos, s_look_memo_next;
#define SHAPES_SHADOWS 6   /* distinct shadows one group's shapes state */

/* A state key a shape of the group read, as the key reader reads it, and a hash of the value the group last saw. @req UI-59 */
typedef struct { const char *name; uint32_t sig; uint16_t s; uint8_t len; bool local; } shapes_key_t;
#define SHAPES_KEY_EXACT 6          /* keys 0..5 a bit each in a shape's mask; the rest share bit 6 */
#define SHAPES_KEY_REST  (1u << SHAPES_KEY_EXACT)   /* bit 7, SHAPES_KEY_BIND, is in lumilang_internal.h */
#define SHAPES_KEYS_MAX  UINT8_MAX
/* A later key sets SHAPES_KEY_REST, all a shape's byte keeps, and one of 24 bits above, all a scene matches it by. */
LUMIV_INLINE unsigned shapes_key_bits(unsigned key) { return key < SHAPES_KEY_EXACT ? 1u << key : SHAPES_KEY_REST | 0x100u << (key % 24u); }

/* The point expressions a repeat's line evaluates, held once for every instance kept as a record whose points read
 * (line_records()): a patch hands them to the record's stack line (#3678). */
typedef struct point_runs {
    struct point_runs *next;
    uint16_t node;          /* the line's document node */
    uint8_t count;
    bool usable;            /* false: its instances keep a line each */
    line_pt_expr_t run[];   /* the line's runs, their compiles the document's */
} point_runs_t;

/* A group's turn cache, one block: the point runs its records evaluate, then record_slot()'s words. */
typedef struct { point_runs_t *runs; uint16_t word[]; } turn_cache_t;
static point_runs_t *s_point_runs;   /* the runs of the group being built, until shapes_turn_init() hands them over */

struct shapes_s {
    const luminode_doc_t *doc;
    uint16_t node, end;               /* the group and the handle just past its subtree */
    uint16_t n, room;                 /* its records, and those its block has room for: shapes_count() counts every shape the build makes */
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
    uint8_t repeat_from;              /* shapes_rep_of() reads rep[] from here: an `as` repeat's instance has none before it. In padding */
    shape_paint_t *look;              /* n_look paints its shapes take */
    shapes_line_t *line;              /* n_line lines no record holds */
    uint16_t *kept;                   /* its line records' pairs (FORM_KEPT) */
    shapes_rep_t *rep;                /* n_rep repeats the records were built in */
    shapes_key_t *key;                /* what its shapes read, once a shape reads state */
    uint8_t *km;                      /* per shape the keys it read: SHAPES_KEY_*; none while one key is read */
    uint8_t *name_mask;               /* after km in its block, per shape the `binding` names it read, a bit each; NULL
                                       * unless the group names two or more */
#if LUMILANG_CACHE_PART
    cache_px_t *cache;                /* `cache`: shapes [0, pre) over the one colour under the group, in PSRAM (#1660) */
#endif
    uint16_t n_look, n_line, pre;
    uint8_t n_key;
    bool fickle;                      /* a shape reads `tick` or a name a frame moves: what it reads moves between patches */
    bool stirs;                       /* a shape reads a state key or the clock itself, so a patch with no name moved may move it (shapes_make(), shapes_key()) */
    bool pre_moved;                   /* this update moved one of [0, pre): drawn directly till they rest */
    uint32_t *snap;                   /* per shape, the edges a later shape shares: this refresh's, NULL between refreshes */
    uint32_t *mov;                    /* in motion: [0] the last move's tick, then a bit per shape drawn coarse; NULL at rest */
    turn_cache_t *turn;               /* records' points as last projected (record_project()), and their point runs; NULL: none */
    char *text;                       /* the text records' texts, each NUL-terminated in its record's room, whose size is the byte before it */
    uint16_t text_used;
    bool texts;                       /* it holds a text record */
    bool hides;                       /* a look it holds, or held, hides what lies under a box (look_hides()) */
    uint16_t record;                  /* the record that hosts it, in `tree` */
    uint8_t tree;                     /* the number of the tree whose record hosts it (tree_numbered()); 0 while it builds */
};
typedef struct shapes_s shapes_t;
_Static_assert(offsetof(shapes_t, tree) == offsetof(shapes_t, record) + 2 && offsetof(shapes_t, tree) % sizeof(void *),
               "a group's tree number lies in the room after record, at the end");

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
/* @cost O(trees) per call; as s_group_hooks.coords; bounded: the trees alive are a screen's, its sheets' and the one replacing it */
/* @lv-obj-del FH1 group_coords.arm: lv_obj_get_content_coords lv_obj_get_coords -> none */
static void group_coords(const shapes_t *group, lv_area_t *outer, lv_area_t *content)
{
    s_group_hooks.coords(group, outer, content);
}

/* @cost O(trees + depth + areas x areas) per call; as s_group_hooks.invalidate */
/* @lv-obj-del FH1 group_invalidate.arm: lv_obj_invalidate_area -> none */
static void group_invalidate(const shapes_t *group, const lv_area_t *area)
{
    s_group_hooks.invalidate(group, area);
}

/* The text style a group's texts inherit, where a text object in the group would. */
/* @cost O(trees + depth) per call; as s_group_hooks.font; bounded: the trees alive are a screen's, its sheets' and the one replacing it */
/* @lv-obj-del FH1 group_text_font.arm: lv_obj_get_style_text_font -> none */
static const lv_font_t *group_text_font(const shapes_t *group)
{
    return s_group_hooks.font(group);
}

/* @cost O(trees) per call; as s_group_hooks.color; bounded: the trees alive are a screen's, its sheets' and the one replacing it */
/* @lv-obj-del FH1 group_text_color.arm: lv_obj_get_style_text_color -> none */
static lv_color_t group_text_color(const shapes_t *group)
{
    return s_group_hooks.color(group);
}

/* The group's cap_bind `binding` slots, right after it in its block, then its records. */
#define SHAPES_BIND_AT ((sizeof(shapes_t) + _Alignof(shapes_bind_t) - 1u) / _Alignof(shapes_bind_t) * _Alignof(shapes_bind_t))
_Static_assert(_Alignof(shapes_bind_t) % _Alignof(shape_st_t) == 0, "the records right after bind[] are aligned (shapes_new())");
static inline shapes_bind_t *group_bind(const shapes_t *group) { return (shapes_bind_t *) ((char *) group + SHAPES_BIND_AT); }

static inline shape_st_t *group_records(const shapes_t *group) { return (shape_st_t *) (group_bind(group) + group->cap_bind); }

static inline const shape_paint_t *record_look(const shapes_t *group, const shape_st_t *record) { return &group->look[record->look]; }

static inline bool record_text(const shapes_t *group, const shape_st_t *record) { return LUMILANG_SHAPE_TEXT && (record_look(group, record)->form & FORM_TEXT); }   /* shape_text_init() alone makes one */

/* The first of a line record's pairs in g->kept, KEPT_FINE set for floats, or -1 if its points are a document node's (or it
 * is no line of a record). */
static int32_t record_kept_at(const shapes_t *group, const shape_st_t *record) { return LUMILANG_LINES && (record_look(group, record)->form & FORM_KEPT) ? record->pts : -1; }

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
    if (shared) g->tick |= value_code_ticks(shared);
    *reads |= lumiv_ok(src) || lumiv_ok(lumiv_get(v, LUMIK__));
    LUMIV_FOREACH(k, v) if (lumiv_key(k) != LUMIK_POINTS) shapes_compile(g, k, reads);
}

static uint16_t s_build_as;   /* the outer repeat's `as` node while a group builds: its names are no state */

/* Whether `e` names anything but the outer repeat's index and count. */
/* @cost O(xnames x names) per call; xnames <= 8, names = state names (turntable 22); bounded: xnames <= 8 */
static bool names_state(const luminode_doc_t *d, const value_code_t *e)
{
    for (unsigned k = 0; k < value_code_names(e); k++) {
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
    if (code && value_code_ticks(code)) r |= READ_TICK;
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
        p->bg = color_of(c, v);
        p->bg_opa = LV_OPA_COVER;
        shape_hairline(c, st, when, v, p);
    }
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_BORDER_COLOR))) p->border = color_of(c, v);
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
        if (path && lumiv_ok(v = patched_in(c, st, when, LUMIK_FILL_COLOR))) fill = color_of(c, v);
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
    if (shadowed) p->shadow = shapes_shadow(c, (shapes_t *) c->shapes, &shadow);   /* the group's own table, filled as a class states a shadow */
}

/* `shape`'s paint as its look keeps it: a line's own colours and width in place of a box's keys, and its stroke. */
static void shape_look_take(shape_t *shape)
{
    const line_draw_t *line = SHAPE_LINE(shape->ld);
    if (!line) return;
    shape_paint_t *paint = &shape->paint;
    paint->form = (uint16_t) ((paint->form & ~FORM_STROKE) | (line->stroke ? FORM_STROKE : 0u));
    if (shape_is_path(shape)) {   /* its background is its fill already */
        paint->border = line->color;
        paint->border_w = to_i16(line->width);
        return;
    }
    *paint = (shape_paint_t) { .bg = line->color, .border = line->fill_color, .border_w = to_i16(line->width), .opa = paint->opa,
                               .shadow = paint->shadow, .picks = paint->picks, .reads = paint->reads, .form = paint->form };
}

/* The colours, width and stroke `line` paints with, from its look. */
static void line_look_apply(line_draw_t *line, const shape_paint_t *look)
{
    bool path = look->radius == SHAPE_PATH_RADIUS;
    line->color = path ? look->border : look->bg;
    line->fill_color = path ? look->bg : look->border;
    line->width = look->border_w;
    line->stroke = look->form & FORM_STROKE;
}

/* A look of `group` nothing paints with, `except` (LOOK_NONE: none) its record or the pass's memo aside; n_look for none. */
/* @cost O(shapes + looks) per call; shapes <= 1024; bounded: called for a paint no look holds */
static uint16_t look_unused(const shapes_t *group, uint16_t except)
{
    uint32_t used[LUMILANG_SHAPES_MAX / 32] = { 0 };
    const shape_st_t *record = group_records(group);
    for (uint16_t shape = 0; shape < group->n; shape++)
        if (shape != except) used[record[shape].look >> 5] |= 1u << (record[shape].look & 31u);
    for (uint8_t memo = 0; memo < s_look_memos; memo++) used[s_look_memo[memo].look >> 5] |= 1u << (s_look_memo[memo].look & 31u);
    uint16_t look = 0;
    while (look < group->n_look && (used[look >> 5] >> (look & 31u) & 1u)) look++;
    return look;
}

/* Whether `look` fills a box with one opaque colour: not a line, a text, a path or a light, and faded nowhere. */
static bool look_hides(const shape_paint_t *look)
{
#if LUMILANG_LIGHTS
    if (look->light.glow) return false;
#endif
    return !look->form && look->radius != SHAPE_PATH_RADIUS && look->bg_opa >= LV_OPA_MAX && look->opa >= LV_OPA_MAX && look->ramp.direction == LV_GRAD_DIR_NONE;
}

/* The look painting as `paint`, `near` tried first: one the group holds, else a new one, in the place of one nothing paints
 * with, record `shape`'s own included, once the group is built (`shape` LOOK_NONE: it builds). LOOK_NONE with no memory. */
/* @cost O(looks) per call, a new one as look_unused; looks <= 1024, a group's distinct paints */
static uint16_t look_of(shapes_t *group, const shape_paint_t *paint, uint16_t near, uint16_t shape)
{
    if (near < group->n_look && !memcmp(&group->look[near], paint, sizeof *paint)) return near;
    for (uint16_t look = group->n_look; look-- > 0;)
        if (!memcmp(&group->look[look], paint, sizeof *paint)) return look;
    uint16_t place = shape == LOOK_NONE ? group->n_look : look_unused(group, shape);
    if (place == group->n_look) {   /* grown as used: most groups hold a few */
        shape_paint_t *grown = lumilang_realloc(group->look, (group->n_look + 1u) * sizeof *group->look);
        if (!grown) return LOOK_NONE;
        group->look = grown;
        group->n_look++;
    }
    group->look[place] = *paint;
    group->hides |= look_hides(paint);
    return place;
}

/* `node`'s paint taken as resolved with `picks`, not resolved: `context` holds no class list for other branches. */
static inline void classes_took(ctx_t *context, lumiv_t node, uint16_t picks)
{
    if (context->cls_node != node.h || context->cls_picks != picks) context->cls_valid = false;
    context->cls_picks = picks;
}

/* shape_paint() of a repeat's instance through the pass's memo, `picks` being class_picks() of `node` (0 unknown):
 * a class is resolved once per template and branches, not once per instance. */
/* @cost O(memos) per hit, memos <= LOOK_MEMOS; a miss as shape_paint; bounded: memos <= 8 */
static void shape_paint_looked(ctx_t *context, const shapes_t *group, lumiv_t node, shape_t *shape, uint16_t picks)
{
    if (!LUMILANG_SHAPES) return;   /* the part is left out */
    uint16_t form = shape->paint.form;
    shape->resolved = 0;
    if (!(picks & 1u)) picks = 0;   /* a colour that is a value is each instance's own */
    for (uint8_t memo = 0; shape->total && picks && memo < s_look_memos; memo++) {
        if (s_look_memo[memo].node != node.h || s_look_memo[memo].picks != picks) continue;
        shape->look = s_look_memo[memo].look;
        shape->paint = group->look[shape->look];
        if (SHAPE_LINE(shape->ld)) line_look_apply(SHAPE_LINE(shape->ld), &shape->paint);
        shape->paint.form = form;
        classes_took(context, node, picks);
        return;
    }
    shape_paint(context, node, shape);
    shape->paint.form = form;
    if (shape->total && picks && context->cls_picks == picks) shape->resolved = picks;
}

/* The look `shape` paints with, found or made for it (look_of()) and, resolved in this pass, told to the shapes after it. */
/* @cost O(looks) per call; as look_of */
static uint16_t shape_look_find(shapes_t *group, shape_t *shape, uint16_t at)
{
    shape_look_take(shape);
    uint16_t look = look_of(group, &shape->paint, shape->look, at);
    if (look == LOOK_NONE || !shape->resolved) return look;
    s_look_memo[s_look_memo_next] = (typeof(s_look_memo[0])) { shape->node, shape->resolved, look };
    if (s_look_memos < LOOK_MEMOS) s_look_memos++;
    s_look_memo_next = (uint8_t) ((s_look_memo_next + 1u) % LOOK_MEMOS);
    return look;
}

/* A build's or update's memo dropped at its end. */
static void look_memos_drop(void) { s_look_memos = s_look_memo_next = 0; }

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

/* Both of a shape's shape_size() into `sides`, found once for a repeat's instances unless a condition picks their class. */
/* @cost O(refs) per call; as shape_size and, on a node's first read, swaps_size */
static void shape_sizes(ctx_t *c, lumiv_t node, lumiv_t sides[2])
{
    size_hoisted_t *held = c->hoist && c->in_repeat ? &c->hoist->size[node.h & (SIZE_HOISTS - 1u)] : NULL;
    bool known = held && held->node == node.h;
    if (known && !held->by_instance) {
        for (int side = 0; side < 2; side++) sides[side] = held->side[side] ? lumiv_at_scope(node.d, held->side[side], held->scope[side]) : lumiv_none();
        return;
    }
    sides[0] = shape_size(c, node, LUMIK_WIDTH);
    sides[1] = shape_size(c, node, LUMIK_HEIGHT);
    if (held && !known)
        *held = (size_hoisted_t) { .node = node.h, .side = { sides[0].h, sides[1].h }, .scope = { sides[0].s, sides[1].s },
                                   .by_instance = swaps_size(c, lumiv_get(node, LUMIK_CLASS)) };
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
    if (code && value_code_ticks(code)) return true;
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
        lumiv_t sides[2];
        shape_sizes(c, node, sides);
        w = shape_side(c, sides[0], g->layout_width, sh->i, sh->total);
        h = shape_side(c, sides[1], g->layout_height, sh->i, sh->total);
    }
    shape_at_box(c, g, node, w, h, sh->i, sh->total, &sh->box);
}

/* A line's turn read again, as its points are: inlined into each caller, so the double the value language reads `rotate`
 * as is cut to a float where math-helpers.json stages that (shapes_update), not in shape_points(). */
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
/* @cost O(groups) per shape; as group_shadows */
static __attribute__((noinline)) area16_t shape_shadow_drawn(const shapes_t *group, const shape_t *sh, lv_area_t drawn)
{
    int8_t across, down;
    uint8_t grow;
    shadow_reach_of(&group_shadows(group)[sh->paint.shadow - 1], true, &across, &down, &grow);
    shadow_area(across, down, grow, &drawn, SHAPE_LINE(sh->ld) && !SHAPE_LINE(sh->ld)->closed ? SHAPE_LINE(sh->ld)->width / 2 : 0);
    return area16_clamped(drawn.x1, drawn.y1, drawn.x2, drawn.y2);
}
#endif

/* What a shape paints, in the group's content box, into `drawn`; `vis` false if nothing. */
/* @cost O(pts) per shape; pts <= LUMILANG_POINTS_MAX_EXPANDED */
LUMILANG_HOT static void shape_bounds(const shapes_t *group, shape_t *sh)
{
    sh->vis = !sh->hidden && (SHAPE_LINE(sh->ld) ? SHAPE_LINE(sh->ld)->n >= 2 : sh->box.x2 >= sh->box.x1 && sh->box.y2 >= sh->box.y1);
    if (!sh->vis) return;
    if (!SHAPE_LINE(sh->ld)) {
        sh->drawn = sh->box;
#if LUMILANG_SHADOW
        if (sh->paint.shadow) sh->drawn = shape_shadow_drawn(group, sh, area_wide(sh->box));
#endif
        return;
    }
    lv_area_t points = line_bounds(SHAPE_LINE(sh->ld));
    int32_t m = line_paint_reach(SHAPE_LINE(sh->ld), shape_is_path(sh));   /* a polygon keeps the wide one: its shared edges hang on the neighbours the area takes in (shapes_snap()) */
    lv_area_t drawn = { points.x1 + sh->box.x1 - m, points.y1 + sh->box.y1 - m, points.x2 + sh->box.x1 + m, points.y2 + sh->box.y1 + m };
#if LUMILANG_SHADOW
    if (sh->paint.shadow) {
        sh->drawn = shape_shadow_drawn(group, sh, drawn);
        return;
    }
#endif
    sh->drawn = area16(&drawn);
}

/* Record `record`'s line onto `line`: as its look paints it, its points where the record says. */
/* @cost O(pts) per record; pts <= RECORD_POINTS_MAX */
static void line_load(const shapes_t *group, const shape_st_t *record, const shape_paint_t *look, line_draw_t *line)
{
    unsigned points = look->form & FORM_POINTS;
    memset(line, 0, sizeof *line + points * sizeof line->pt[0]);   /* pt[] too: the first projection compares with it, as with a calloc'd line's */
    line->n = line->n_alloc = (uint16_t) points;
    line->closed = look->form & FORM_CLOSED;
    line_look_apply(line, look);
    line->projects = line->packed = true;
    if (look->form & FORM_KEPT) {
        const uint16_t *pairs = group->kept + 2u * (record->pts & KEPT_AT_MAX);
        if (look->form & FORM_TURNED) {
            memcpy(&line->rot, pairs, sizeof line->rot);
            pairs += 2;
        }
        line->kept.pairs = pairs;   /* kept.none stays NULL */
        if (record->pts & KEPT_FINE) {   /* floats are read as src[], pairs in place */
            line->packed = false;
            line->kept.none = LINE_KEPT_FLOATS;
        }
    } else {
        line->packed_pts = lumiv_at_scope(group->doc, record->pts, group->scope);
    }
    line->x = (line_ext_t *) &line_ext_none;
    line->lay_w = line->lay_h = -1;
}

/* Shape `k` as its record keeps it, for one layout, update or draw: `one` and `b` are the caller's. */
/* @cost O(pts) per load; pts <= RECORD_POINTS_MAX, a FORM_LIVE line's own */
LUMILANG_HOT static shape_t *shape_load(const shapes_t *g, uint16_t k, shape_t *one, shape_ld_t *b)
{
    const shape_st_t *record = &group_records(g)[k];
    const shape_paint_t *look = record_look(g, record);
    const shapes_rep_t *rep = record->rep ? &g->rep[record->rep - 1] : NULL;
    *one = (shape_t) { .node = record->node, .rbind = rep ? rep->rbind : 0, .i = record->i, .total = rep ? rep->total : 0, .hidden = record->hidden,
                       .box_dyn = (uint8_t) ((record->reads & 3u) | (record->still ? BOX_STILL : 0u)), .paint_dyn = record->reads >> 2,
                       .rep = record->rep, .pts = record->pts, .look = record->look, .box = { record->x1, record->y1, record->x2, record->y2 },
                       .paint = *look };
    if (!LUMILANG_LINES) return one;   /* without the part shape_init() refuses a line */
    if (look->form & FORM_LIVE) {
        one->ld = g->line[record->pts].line;
        one->drawn = g->line[record->pts].drawn;
        one->pts_dyn = one->ld->reads;
        one->vis = !one->hidden && one->ld->n >= 2;
    } else if (look->form & FORM_POINTS) {
        line_load(g, record, look, &b->ld);
        one->ld = &b->ld;
    }
    return one;
}

/* Whether two paints paint differently: what a paint remembers about its classes is not paint. */
static bool paint_differs(shape_paint_t a, const shape_paint_t *b)
{
    a.reads = b->reads;
    a.picks = b->picks;
    return memcmp(&a, b, sizeof a);
}

/* A turned record's points are kept with the box size and turn they were projected for, so each band, the seam pass
 * and a patch read them instead of projecting again in soft float (#3205); so are the points of a record whose points
 * read (#3678), which a patch keeps again. word[0] is the
 * records it was sized for, word[1 + record] that record's slot (TURN_NONE: none); a slot is w, h, the turn's bits
 * in two words, then x, y. */
#define TURN_NONE UINT16_MAX
#define TURN_HEAD 4u

/* Whether `record` turns: its turn is a literal or reads no state (shape_recordable()), so a zero one never turns. */
static bool record_turns(const shapes_t *group, const shape_st_t *record)
{
    if (!(record_look(group, record)->form & FORM_TURNED)) return false;
    uint32_t bits;
    memcpy(&bits, group->kept + 2u * (record->pts & KEPT_AT_MAX), sizeof bits);
    return (bits << 1) != 0u;   /* not +-0 */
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
    int32_t kept = point_runs_head(group) ? record_kept_at(group, record) : -1;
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

/* An entry for node `node` from its first instance's `line`: usable unless a run eases (not shown
 * equal to the shape_t it would replace) or a reference cannot be taken. NULL without memory. */
/* @cost O(ptx) per line; as point_runs_same */
static point_runs_t *point_runs_make(uint16_t node, const line_draw_t *line)
{
    point_runs_t *held = lumilang_malloc(sizeof *held + line->n_pt_expr * sizeof *held->run);
    if (!held) return NULL;
    *held = (point_runs_t) { .next = s_point_runs, .node = node, .usable = true };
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

/* The words `record` holds in the turn cache: a turned or reading record's key and pixels. */
/* @cost O(templates) per call; as point_runs_find */
static uint32_t record_slot_words(const shapes_t *group, const shape_st_t *record)
{
    return record_turns(group, record) || record_point_runs(group, record) ? TURN_HEAD + 2u * (record_look(group, record)->form & FORM_POINTS) : 0u;
}

/* A slot for every record that turns or reads its points, once its records are built, and the build's point runs handed
 * to the cache; none when there is none or memory is short. */
/* @cost O(records x templates) per build; records <= 1024, templates as point_runs_find */
static void shapes_turn_init(shapes_t *group)
{
    uint32_t words = 1u + group->n;
    for (uint16_t record = 0; record < group->n; record++) words += record_slot_words(group, &group_records(group)[record]);
    turn_cache_t *turn = words > 1u + group->n && words < TURN_NONE ? lumilang_calloc(1, sizeof *turn + words * sizeof *turn->word) : NULL;
    if (!turn) {   /* a NULL after a need is counted by lumilang_mem(): the build is refused whole */
        point_runs_drop(&s_point_runs, NULL);
        return;
    }
    turn->word[0] = group->n;
    uint32_t at = 1u + group->n;
    for (uint16_t record = 0; record < group->n; record++) {
        uint32_t slot = record_slot_words(group, &group_records(group)[record]);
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

/* Shape `k`'s pixels and bounds: a record's projected onto its stack line, a FORM_LIVE line's as it was last evaluated. */
/* @cost O(pts) per shape; pts <= RECORD_POINTS_MAX */
static void record_place(const shapes_t *group, uint16_t k, shape_t *shape)
{
    if (shape->paint.form & FORM_LIVE) return;
    const area16_t *box = &shape->box;
    if (SHAPE_LINE(shape->ld)) record_project(group, k, SHAPE_LINE(shape->ld), box->x2 - box->x1 + 1, box->y2 - box->y1 + 1);
    shape_bounds(group, shape);
}

/* What `group`'s record `k` keeps of `shape`; false, its look as it was, with no memory for a new one. `at`: k once the
 * group is built, LOOK_NONE while it builds (look_of()). */
/* @cost O(looks) per shape; as shape_look_find */
static bool shape_keep(shapes_t *group, uint16_t k, shape_t *shape, uint16_t at)
{
    uint16_t look = shape_look_find(group, shape, at);
    shape_st_t *record = &group_records(group)[k];
    if (look == LOOK_NONE && at == LOOK_NONE) return false;
    *record = (shape_st_t) { .node = shape->node, .x1 = shape->box.x1, .y1 = shape->box.y1, .x2 = shape->box.x2, .y2 = shape->box.y2,
                             .look = look == LOOK_NONE ? record->look : look, .reads = (shape->box_dyn & 3u) | shape->paint_dyn << 2,
                             .hidden = shape->hidden, .still = (shape->box_dyn & BOX_STILL) != 0, .i = shape->i, .rep = shape->rep, .pts = shape->pts };
    if (shape->paint.form & FORM_LIVE) group->line[shape->pts].drawn = shape->drawn;
    else if (at != LOOK_NONE && (shape->paint.form & FORM_TURNED)) memcpy(group->kept + 2u * (shape->pts & KEPT_AT_MAX), &SHAPE_LINE(shape->ld)->rot, sizeof(float));
    return look != LOOK_NONE;
}

/* Whether a record holds `line`'s frame: two to RECORD_POINTS_MAX points and no motion. */
static bool line_record_fits(const line_draw_t *line)
{
    return line->n - 2u <= RECORD_POINTS_MAX - 2u && line->x == &line_ext_none;   /* one compare a range */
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
    bool known = p->picks && !(sh->paint_dyn & READ_TICK) && !(all && (!keys || ((p->reads & SHAPES_KEY_BIND) && g->name_mask && !g->tick)));   /* a layout learns which names are read, where that is asked (shape_traced()) */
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
    s_class_picked.count = 0;   /* taken by this paint only: the state may move before the next */
    if (!s_tr_g) p->picks = 0;   /* untraced, what it read is not known */
    p->reads = s_tr_bits;
    s_tr_bits |= outer;
}

/* Whether shape_eval() reads the box again: after a resize, or where it reads something other than `hidden`, or a
 * shape coming out of hiding (its box was not read while hidden). */
static bool box_due(const shape_t *sh, bool all, bool was_hidden)
{
    return all || (sh->box_dyn && (!(sh->box_dyn & BOX_STILL) || was_hidden));
}

/* One shape evaluated in its instance, its outer index already in `c` (shape_outer()), only the parts that read
 * something unless `all`; true if what it paints changed. `keys`: the keys a patch moved, so a class reading none of them is not resolved again; NULL resolves it. `frame`: only
 * `tick` moved since the last read. */
/* @cost O(ptx x instr) per shape; as shape_points, its class and `hidden` reads O(texts + instr) */
static bool shape_eval(ctx_t *c, shapes_t *g, shape_t *sh, bool all, const uint8_t *keys, bool frame)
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
    if (sh->hidden) {   /* nothing more is drawn; its `hidden` reads state, so the box is read again once shown */
        repeat_scope_swap(c, &rs);
        sh->vis = false;
        return !was.hidden;
    }
    if (box_due(sh, all, was.hidden)) shape_box(c, g, node, sh, frame, was.hidden);
    if (sh->paint_dyn) shape_paint_due(c, g, node, sh, all, was.hidden ? NULL : keys);
    bool resized = was.box.x2 - was.box.x1 != sh->box.x2 - sh->box.x1
                || was.box.y2 - was.box.y1 != sh->box.y2 - sh->box.y1;
    bool moved = false;
    if (all || sh->pts_dyn || resized) {
        bool turns = shape_is_path(sh) && SHAPE_LINE(sh->ld);
        float turn_was = turns ? SHAPE_LINE(sh->ld)->rot : 0;
        shape_turn_read(c, node, sh);
        moved = shape_points(c, sh);
        if (turns) moved |= memcmp(&turn_was, &SHAPE_LINE(sh->ld)->rot, sizeof turn_was) != 0;   /* drawn at its exact turn, not from its rounded corners */
    }
    repeat_scope_swap(c, &rs);
    shape_bounds(g, sh);
    return moved || shape_changed(&was, sh, &ink);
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

/* Whether a class of `node` states a colour that is a value, read again whatever its classes pick. */
/* @cost O(cls) per call; as resolve_node_classes */
static bool classes_live_read(ctx_t *context, lumiv_t node)
{
    resolve_node_classes(context, node);
    return context->cls_keys & CLASS_COLOR_VALUE;
}
/* classes_live_read(), skipped inline where the parser saw no colour that is a value. */
/* @cost O(cls) per call; as classes_live_read */
static inline bool classes_live(ctx_t *context, lumiv_t node) { return CLASS_VALUES_SEEN(node.d) && classes_live_read(context, node); }


/* @cost O(hosts + depth) per call; as group_text_font */
/* @lv-obj-del FH1 shape_text_font.arm: lv_obj_get_style_text_font -> none */
static inline const lv_font_t *shape_text_font(const shapes_t *group, uint16_t role)
{
    return role ? font_role_v(role) : group_text_font(group);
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
/* @cost O(trees) per call; as group_coords */
/* @lv-obj-del FH1 shapes_box.arm: lv_obj_get_content_coords -> none */
static void shapes_box(const shapes_t *group, lv_area_t *box)
{
    group_coords(group, NULL, box);
}

/* `box`, the group's outer box, made the box its last layout kept: that layout's inset and size. */
static void shapes_kept_in(const shapes_t *group, lv_area_t *box)
{
    box->x1 += group->inset_x;
    box->y1 += group->inset_y;
    box->x2 = box->x1 + group->layout_width - 1;
    box->y2 = box->y1 + group->layout_height - 1;
}

/* shapes_box() from the inset the last layout kept: no style walk. A style change between invalidates the whole object,
 * and LVGL clips the draw to it, so an area placed on a stale inset is redrawn anyway. */
/* @cost O(trees) per call; as group_coords */
/* @lv-obj-del FH1 shapes_kept_box.arm: lv_obj_get_coords -> none */
static void shapes_kept_box(const shapes_t *group, lv_area_t *box)
{
    if (group->layout_width < 0) {
        shapes_box(group, box);
        return;
    }
    group_coords(group, box, NULL);
    shapes_kept_in(group, box);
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

/* What `g`'s shapes paint, into `dirty`, with `coarse` only those drawn coarse. */
/* @cost O(shapes x pts) per call; shapes <= 1024, pts <= 32 */
static void shapes_painted(const shapes_t *g, bool coarse, shapes_dirty_t *dirty)
{
    for (uint16_t shape_index = 0; shape_index < g->n; shape_index++) {
        if (coarse && !shape_coarse(g, shape_index)) continue;
        shape_t one;
        shape_ld_t loaded;
        shape_t *shape = shape_load(g, shape_index, &one, &loaded);
        record_place(g, shape_index, shape);
        if (shape->vis) dirty_add_narrow(dirty, &shape->drawn);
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
    if (i < g->n_key) return i;
    g->stirs = true;
    if (len > UINT8_MAX || g->n_key == SHAPES_KEYS_MAX) return i;
    shapes_key_t *t = lumilang_realloc(g->key, (g->n_key + 1u) * sizeof *t);   /* a group reads few keys: no slack */
    if (!t) return g->n_key;
    g->key = t;
    g->key[i] = (shapes_key_t) { .name = name, .s = s, .len = (uint8_t) len, .local = local };
    g->key[i].sig = key_sig(g, &g->key[i], s_tr_state);
    if (++g->n_key == 2 && g->layout_width >= 0) shapes_masks(g);   /* while it builds its shapes are not counted yet: its first layout makes them */
    return i;
}

/* The key reader reading `name` for a shape of s_tr_g: its key noted, 0xFF when it cannot be kept. */
/* @cost O(keys) per call; keys = the group's read keys (n_key); as shapes_key */
LUMILANG_HOT static void shapes_trace(uint16_t s, const char *name, unsigned len, bool local)
{
    static uint8_t last;   /* the key the read before read: most reads repeat it */
    shapes_t *g = s_tr_g;
    if (s_value_transient) {   /* its name is freed after this read: re-read on every patch instead */
        g->stirs = true;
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

/* Whether an update re-reads `record`: every shape after a resize, else one that reads; a frame only `tick` ones unless a
 * named value moved. Read from the record, as shape_load() would make the shape's box_dyn, paint_dyn and pts_dyn, so a
 * record that is not due is never loaded. */
static bool record_due(const shapes_t *group, const shape_st_t *record, bool all, bool frame, bool named)
{
    if (all) return true;
    bool ticks = frame && !named;   /* only what reads `tick` is due; `reads` holds the box's READ_* and, by 2 up, the paint's */
    if (record->reads & (ticks ? READ_TICK | READ_TICK << 2 : 0xFu)) return true;   /* its own reads decide: no look read */
    if (!LUMILANG_LINES || !(record_look(group, record)->form & FORM_LIVE)) return false;   /* nothing else reads */
    uint8_t reads = group->line[record->pts].line->reads | (record->still ? BOX_STILL : 0u);
    return ticks ? (reads & READ_TICK) != 0 : reads != 0;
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
    if (shape_is_path(sh)) return false;   /* a path's outline crosses its whole box */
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

/* apply_style_obj()'s text half: the last class's colour, font and opacity win; as a text's look. */
/* @cost O(cls) per text; cls <= 8, three keys through class_paint_key */
/* @lv-obj-del FH1 shape_text_paint.arm: lv_obj_get_style_text_color -> none */
static shape_paint_t shape_text_paint(ctx_t *context, const shapes_t *group, lumiv_t node)
{
    lumiv_t value;
    shape_paint_t paint = { .form = FORM_TEXT };
    context->cls_valid = false;
    paint.bg = lumiv_ok(value = class_paint_key(context, node, LUMIK_COLOR)) ? color_of(context, value) : group_text_color(group);
    paint.radius = lumiv_ok(value = class_paint_key(context, node, LUMIK_FONT)) ? (int16_t) scaled_role_v(lumiv_vocab(value)) : 0;
    paint.opa = lumiv_ok(value = class_paint_key(context, node, LUMIK_OPACITY)) ? lumim_percent_opa(lumiv_int(value, 100)) : LV_OPA_COVER;
    return paint;
}

/* `text` into the record's room, which grows (doubling, to 255 bytes) only when it is too small; true if it changed. */
/* @cost O(bytes) per call; bytes <= LUMILANG_TEXT_MAX */
static bool shape_text_keep(shapes_t *group, shape_st_t *record, const char *text)
{
    size_t length = strnlen(text, UINT8_MAX);
    bool fresh = !record->pts;
    char *room = fresh ? NULL : group->text + record->pts;
    if (!fresh && strlen(room) == length && !memcmp(room, text, length)) return false;
    size_t held = fresh ? 0 : (uint8_t) room[-1];
    if (fresh || length > held) {
        size_t bytes = fresh ? length : LV_MIN(UINT8_MAX, LV_MAX(length, 2u * held));
        if (group->text_used + bytes + 2u > UINT16_MAX) return false;   /* past 64 KB of text: the old one stays */
        char *grown = lumilang_realloc(group->text, group->text_used + bytes + 2u);
        if (!grown) return false;
        group->text = grown;
        room = grown + group->text_used + 1u;
        room[-1] = (char) bytes;
        record->pts = (uint16_t) (group->text_used + 1u);
        group->text_used = (uint16_t) (group->text_used + bytes + 2u);
    }
    memcpy(room, text, length);
    room[length] = '\0';
    return true;
}

/* What record `at` of `group` reads now: its colour and font, its text, and its box's size; true if any changed. */
/* @cost O(cls x keys + bytes + looks) per text; as text_paint, look_of and lv_text_get_size */
static bool shape_text_read(ctx_t *context, shapes_t *group, lumiv_t node, uint16_t at)
{
    shape_st_t *record = &group_records(group)[at], was = *record;
    shape_paint_t paint = shape_text_paint(context, group, node);
    bool changed = memcmp(&paint, record_look(group, record), sizeof paint) != 0;   /* read first: look_of() may write a look only this text has in place */
    uint16_t look = look_of(group, &paint, was.look, at);
    if (look != LOOK_NONE) record->look = look;   /* no memory: the old one stays */
    lumiv_t text = P(context, node, LUMIK_TEXT);
    char scratch[LUMILANG_TEXT_MAX];
    const char *shown = lumiv_ok(text) ? node_text(context, LUMIVV_LABEL, text, scratch, sizeof scratch, NULL) : NULL;
    changed |= shape_text_keep(group, record, shown ? shown : "");
    lv_point_t size = { 0, 0 };
    /* @lv-obj-del D1b shape_text_read.arm: lv_obj_get_style_text_letter_space lv_obj_get_style_text_line_space -> lv_text_get_size */
    if (record->pts) lv_text_get_size(&size, group->text + record->pts, shape_text_font(group, (uint16_t) record_look(group, record)->radius), 0, 0, LV_COORD_MAX,
                                      LV_TEXT_FLAG_NONE);
    record->x2 = to_i16(record->x1 + size.x - 1);
    record->y2 = to_i16(record->y1 + size.y - 1);
    return changed || was.x2 - was.x1 != record->x2 - record->x1 || was.y2 - was.y1 != record->y2 - record->y1;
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
/* @cost O(cls x keys + bytes + looks) per text; as text_read */
static bool shape_text_reread(ctx_t *context, shapes_t *group, lumiv_t node, uint16_t at)
{
    shape_st_t *record = &group_records(group)[at];
    lumiv_t hidden = lumiv_get(node, LUMIK_HIDDEN);
    bool hides = lumiv_ok(hidden) && truthy(context, hidden), moved = hides != record->hidden;
    record->hidden = hides;
    return hides ? moved : shape_text_read(context, group, node, at) || moved;
}

/* The room a pass over `count` shapes holds its repeats' values in; NULL for a few shapes, or with no memory: each is read. */
static value_hoist_t *shapes_hoist(uint16_t count) { return count > 4 ? lumilang_calloc(1, sizeof(value_hoist_t)) : NULL; }

/* shapes_update()'s pass makes that room at its first repeated shape that is due, the only reads it serves, so a frame that
 * re-reads none zeroes none; till then `hoist` is NULL, which every read already takes as none. */
LUMIV_INLINE void shapes_hoist_take(ctx_t *context, const shapes_t *group, const shape_st_t *record)
{
    if (!record->rep || !context->hoist_later) return;
    context->hoist_later = false;
    context->hoist = shapes_hoist(group->n);
}

/* Text `k` of `group` re-read as shape_update() re-reads a shape: all of it when it reads something, else only its place
 * after a resize; what it left and took added to `dirty`. Kept out of line, so the loops over other shapes stay small. */
/* @cost O(cls x keys + bytes) per text; as text_read */
static __attribute__((noinline)) void shape_text_update(ctx_t *context, shapes_t *group, uint16_t k, bool all, bool frame, shapes_dirty_t *dirty)
{
    shape_st_t *record = &group_records(group)[k];
    uint8_t reads = (uint8_t) ((record->reads & 3u) | record->reads >> 2);   /* due: shape_update() asked record_due() */
    shape_t view;
    record_place(group, k, shape_load(group, k, &view, NULL));   /* a text record is a box: no line room is written */
    bool had = view.vis;
    area16_t before = view.drawn;
    lumiv_t node = lumiv_at_scope(group->doc, record->node, group->scope);
    repeat_scope_t scope = { view.total > 0, view.i, view.total, lumiv_at_scope(group->doc, view.rbind, group->scope) };
    repeat_scope_swap(context, &scope);
    shape_outer(context, group, &view);
    shapes_trace_from(frame && group->stirs ? NULL : group, context->state);
    s_names_read = 0;
    bool moved = reads && shape_text_reread(context, group, node, k);
    if (!record->hidden) shape_text_place(context, group, node, record);   /* placed once shown: its `at` is not read before */
    s_tr_g = NULL;
    repeat_scope_swap(context, &scope);
    shape_t now;
    record_place(group, k, shape_load(group, k, &now, NULL));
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
    const shape_st_t *record = &group_records(g)[k];
    return g->texts && record_text(g, record) ? record : NULL;
}

static void shapes_snap_forget(shapes_t *g);

/* Shape `position`, loaded into `shape` for a patch, as the line it stands for when it is a record whose points read: its
 * node's runs on its stack line and its points due on what its box reads. Those runs; NULL for any other shape. */
/* @cost O(templates) per call; as point_runs_find */
static point_runs_t *record_points_open(const shapes_t *group, uint16_t position, shape_t *shape)
{
    point_runs_t *runs = record_point_runs(group, &group_records(group)[position]);
    if (!runs) return NULL;
    SHAPE_LINE(shape->ld)->pt_expr = runs->run;   /* read, never released: the stack line is not freed */
    SHAPE_LINE(shape->ld)->n_pt_expr = runs->count;
    shape->pts_dyn = shape->box_dyn & 3u;
    return runs;
}

/* Record `record` after a patch, if record_points_open() gave `runs`: the pixels shape_eval() projected unless it stayed
 * hidden. */
/* @cost O(pts) per record; pts <= 16 */
static void record_points_keep(const shapes_t *group, uint16_t record, const point_runs_t *runs, const shape_t *shape)
{
    uint16_t *slot = runs && !shape->hidden ? record_slot(group, record) : NULL;
    if (slot) record_pixels_keep(slot, SHAPE_LINE(shape->ld), shape->box.x2 - shape->box.x1 + 1, shape->box.y2 - shape->box.y1 + 1);
}

#if LUMILANG_TEST_HOOKS
uint32_t lumilang_due_differs;   /* test: records record_due() judged otherwise than the shape loaded from them */
/* record_due()'s verdict `due` on shape `k` set against what the shape loaded from it reads, as updates judged before. */
/* @cost O(pts) per shape, in host tests only; pts <= LUMILANG_POINTS_MAX_EXPANDED */
static void record_due_check(const shapes_t *group, uint16_t k, bool due, bool all, bool frame, bool named)
{
    shape_t one;
    shape_ld_t points;
    shape_t *shape = shape_load(group, k, &one, &points);
    record_points_open(group, k, shape);
    uint8_t reads = shape->box_dyn | shape->paint_dyn | shape->pts_dyn;
    lumilang_due_differs += due != (all || (reads && (!frame || named || (reads & READ_TICK))));
}

uint32_t lumilang_rest_checked, lumilang_group_reads;   /* test: shapes a patch left unread, each read after all; one it would move counts in lumilang_due_differs */
/* @cost O(shapes x ptx x instr) per patch, in host tests only; shapes <= 1024 */
static void group_rest_check(ctx_t *context, shapes_t *group)
{
    for (uint16_t shape_index = 0; group->fickle && shape_index < group->n; shape_index++) {
        const shape_st_t *record = &group_records(group)[shape_index];
        if (record_look(group, record)->form & (FORM_TEXT | FORM_LIVE)) continue;   /* read in place, not on the stack */
        shape_t one;
        shape_ld_t points;
        shape_t *shape = shape_load(group, shape_index, &one, &points);
        record_points_open(group, shape_index, shape);
        shape_outer(context, group, shape);
        lumilang_rest_checked++;
        lumilang_due_differs += shape_eval(context, group, shape, false, NULL, false);
    }
}
#endif

/* Shape `k` re-read if what it reads moved (everything, after a resize), the areas it left and took added to `d`. */
/* @cost O(ptx x instr) per shape; a text as shape_text_update, a record as shape_eval */
static void shape_update(ctx_t *c, shapes_t *g, uint16_t k, bool all, bool frame, bool named, const uint8_t *keys,
                         shapes_dirty_t *d)
{
    const shape_st_t *record = &group_records(g)[k];
    bool due = record_due(g, record, all, frame, named);
#if LUMILANG_TEST_HOOKS
    if (!(g->texts && record_text(g, record))) record_due_check(g, k, due, all, frame, named);
    lumilang_group_reads += due;
#endif
    if (!due) return;   /* a text too: its record's 4 read bits decide as its box's and paint's would */
    shapes_hoist_take(c, g, record);
    if (g->texts && record_text(g, record)) {
        shape_text_update(c, g, k, all, frame, d);
        return;
    }
    shape_t one;
    shape_ld_t b;
    shape_t *sh = shape_load(g, k, &one, &b);
    point_runs_t *runs = record_points_open(g, k, sh);
    if (!all) record_place(g, k, sh);   /* what it painted, to invalidate */
    bool had = sh->vis;
    area16_t before = sh->drawn;
    shape_paint_t paint = sh->paint;
    s_trace_key_read = shapes_trace;
    s_tr_g = frame && g->stirs ? NULL : g;   /* a frame reads what the last patch traced, but where `tick` or a name decides; traced until a shape reads state */
    s_tr_state = c->state;
    s_tr_bits = 0;
    s_names_read = 0;
    shape_outer(c, g, sh);
    bool moved = shape_eval(c, g, sh, all, frame ? NULL : keys, tick_only(frame, named, all));
    s_tr_g = NULL;
    if (!frame) shape_traced(g, k, sh);
    shape_keep(g, k, sh, k);   /* with no memory for a new look (counted, lumilang_mem()) it keeps the one it has, and the next patch tries again */
    record_points_keep(g, k, runs, sh);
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
    ctx_t c;
    shapes_ctx(g, state, &c);
    uint8_t names = shapes_bindings(&c, g, frame);   /* a frame is never keyed nor a relayout */
    bool named = shapes_named(g, names, frame);
    g->pre_moved = false;
    uint8_t moved = keyed || all ? (uint8_t) (shapes_moved_keys(g, state) | (named || (g->fickle && g->stirs) ? SHAPES_KEY_BIND : 0u)) : 0xFF;
    if (keyed && !moved) {
#if LUMILANG_TEST_HOOKS
        group_rest_check(&c, g);
#endif
        return 0;
    }
    shapes_dirty_t d;
    d.n = 0;
    s_shapes_moved = false;
    c.hoist_later = true;   /* c.hoist stays NULL till then: shapes_ctx() zeroed it */
    for (uint16_t k = 0; k < g->n; k++)
        if (!keyed || shape_keyed(g, k, moved, g->fickle ? 0xFF : names)) shape_update(&c, g, k, all, frame, named, keyed || all ? &moved : NULL, &d);
    free(c.hoist);
    look_memos_drop();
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
    if (!p->border_w && p->ramp.direction == LV_GRAD_DIR_NONE   /* a plain box: its colour alone, no descriptor */
        && box_fill_direct(layer, p->bg, opacity < LV_OPA_MAX ? LV_OPA_MIX2(p->bg_opa, opacity) : p->bg_opa, a, p->radius)) return;
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.radius = p->radius;
    d.bg_color = p->bg;
    d.bg_opa = p->bg_opa;
    d.border_width = LV_MIN(p->border_w, LV_MIN(lv_area_get_width(a), lv_area_get_height(a)));   /* a wider one LVGL draws past the box, where no repaint reaches */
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

/* Laid out against `box`, its content box, inside `coords`, its outer box, evaluating every child, when that box's size
 * moved. */
/* @cost O(shapes x ptx x instr) per layout; shapes <= 1024 */
/* @lv-obj-del FH1 shapes_resized: lv_obj_get_content_height lv_obj_get_content_width -> shapes_layout_in */
static bool shapes_layout_in(shapes_t *g, const lv_area_t *coords, const lv_area_t *box)
{
    g->inset_x = (int16_t) (box->x1 - coords->x1);
    g->inset_y = (int16_t) (box->y1 - coords->y1);
    int32_t width = lv_area_get_width(box), height = lv_area_get_height(box);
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
    const shape_st_t *record = &group_records(g)[k];
    uint8_t reads = (uint8_t) (record->reads | record->reads >> 2);
    return record_look(g, record)->form & FORM_LIVE ? reads | g->line[record->pts].line->reads : reads;
}

/* Shapes [0, pre) read no `tick`: a frame moves none of them. Worth a cache only with a shape above them that does. */
/* @cost O(shapes) per call; shapes <= 1024 */
static void shapes_prefix(shapes_t *g)
{
    uint16_t k = 0;
    while (k < g->n && !(shape_reads(g, k) & READ_TICK)) k++;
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
LUMIV_INLINE bool kept_walk_of(const shapes_t *group, const shape_st_t *record, const shape_paint_t *look, kept_walk_t *walk)
{
    *walk = (kept_walk_t) { record_slot(group, (uint16_t) (record - group_records(group))), NULL, KEPT_PIXELS,
                            record->x2 - record->x1 + 1, record->y2 - record->y1 + 1, 1 };
    const uint16_t *pairs = look->form & FORM_KEPT ? group->kept + 2u * (record->pts & KEPT_AT_MAX) : NULL;
    float rotation = 0.0f;
    if (look->form & FORM_TURNED) {
        memcpy(&rotation, pairs, sizeof rotation);
        pairs += 2;
    }
    if (walk->pairs && slot_keyed(walk->pairs, slot_key(walk->width, walk->height, rotation))) {
        walk->pairs += TURN_HEAD;
        walk->width = walk->height = 1;   /* pixels already */
        return true;
    }
    uint32_t turn;
    memcpy(&turn, &rotation, sizeof turn);
    if ((turn & 0x7FFFFFFFu) || walk->width <= 0 || walk->height <= 0) return false;
    walk->pairs = pairs;
    if (!pairs) walk->doc = group->doc;   /* its pairs are its document's */
    walk->kind = pairs && (record->pts & KEPT_FINE) ? KEPT_FLOATS : KEPT_HUNDREDTHS;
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
LUMIV_INLINE bool kept_points_past(const shape_st_t *record, unsigned count, const kept_walk_t *walk, const int32_t side[4])
{
    const uint16_t *pairs = walk->pairs;
    int past = 15;
    for (unsigned done = 0, run; done < count; done += run) {
        run = count - done;
        if (walk->doc) {   /* there a node lies as a kept pair does, x in km, y in pl */
            uint32_t node = record->pts + 1u + done;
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
    if (record->hidden) return true;   /* it paints nothing anywhere */
    const shape_paint_t *look = record_look(group, record);
    unsigned count = look->form & FORM_POINTS;
    if (!LUMILANG_LINES || !count || look->shadow) return false;   /* a shadow lies past the points: shape_in() asks `drawn` */
    if (clip->x1 <= content->x1 && clip->x2 >= content->x2 && clip->y1 <= content->y1 && clip->y2 >= content->y2)
        return false;   /* `clip` holds the group's box: only a record painting off it could be culled */
    kept_walk_t walk;
    if (!kept_walk_of(group, record, look, &walk)) return false;
    int32_t margin = LV_MAX(LUMILANG_LINE_EXT_DRAW, look->border_w / 2 + 2) + 1 + 2 * (walk.kind == KEPT_FLOATS);
    int32_t x = content->x1 + record->x1, y = content->y1 + record->y1;
    const int32_t side[4] = { clip->x1 - margin - x, clip->x2 + margin - x, clip->y1 - margin - y, clip->y2 + margin - y };
    return kept_points_past(record, count, &walk, side);
}
_Static_assert(sizeof(luminode_t) == 2 * sizeof(uint16_t), "a node is a pair as a kept pair is: x in km, y in pl");

/* Shape `k` placed, if it paints inside `clip` (screen coordinates). */
/* @cost O(pts) per shape; pts <= LUMILANG_POINTS_MAX_EXPANDED */
LUMILANG_HOT static shape_t *shape_in(const shapes_t *g, uint16_t k, shape_t *one, shape_ld_t *b, const lv_area_t *cc,
                         const lv_area_t *clip)
{
    if (record_kept_outside(g, &group_records(g)[k], cc, clip)) return NULL;   /* not even loaded */
    shape_t *sh = shape_load(g, k, one, b);
    record_place(g, k, sh);   /* a record: its pixels, in this call's stack */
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
    const shape_st_t *record = &group_records(g)[k];
    uint16_t form = record_look(g, record)->form;
    if (!LUMILANG_LINES || !(form & FORM_CLOSED)) return 0;
    if (!(form & FORM_LIVE)) return form & FORM_POINTS;
    const line_draw_t *line = g->line[record->pts].line;
    return line->n <= SNAP_POINTS_MAX ? (uint8_t) line->n : 0;
}

static shapes_t **s_snap_held;   /* the groups holding masks this refresh */
static uint16_t s_n_held, s_cap_held;

/* `group` among the groups whose masks go at the refresh's end; false if it cannot be noted (then it holds
 * none). */
static bool shapes_hold(shapes_t *group)
{
    if (group->snap) return true;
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

/* At LV_EVENT_REFR_READY: masks live for the bands of one refresh, never between refreshes. */
/* @cost O(held) per refresh; held = groups holding masks this refresh */
static void shapes_snap_release(void)
{
    if (!LUMILANG_SHAPES) return;   /* the part is left out */
    for (uint16_t i = 0; i < s_n_held; i++) {
        free(s_snap_held[i]->snap);
        s_snap_held[i]->snap = NULL;
    }
    free(s_snap_held);
    s_snap_held = NULL;
    s_n_held = s_cap_held = 0;
}

/* `g`'s masks dropped before the refresh is ready: it is laid out again, or deleted. */
/* @cost O(held) per relayout or delete; held as shapes_snap_release */
static void shapes_snap_forget(shapes_t *g)
{
    if (!g->snap) return;
    for (uint16_t i = 0; i < s_n_held; i++)
        if (s_snap_held[i] == g) s_snap_held[i] = s_snap_held[--s_n_held];
    free(g->snap);
    g->snap = NULL;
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

/* What snap_note() and snap_mask() share of one polygon; `used` counts the slots noted so far. */
typedef struct { shared_edges_t *table; uint16_t *slot; uint32_t used; const lv_area_t *content; lv_area_t clip; } snap_pass_t;

/* Polygon `shape`, the `at`-th in draw order, placed once: each edge noted in the pass's table as drawn last by it, its
 * slots in the pass's `slot`, and where they start and how many in its mask until snap_mask() turns that into the mask. */
/* @cost O(pts) per polygon; pts <= 32; bounded: edge_slot is a hash probe */
static void snap_note(shapes_t *group, uint16_t shape, uint16_t at, snap_pass_t *pass)
{
    shape_t one;
    shape_ld_t points;
    shape_t *placed = shape_in(group, shape, &one, &points, pass->content, &pass->clip);
    if (!placed || !SHAPE_LINE(placed->ld) || !SHAPE_LINE(placed->ld)->closed || placed->paint.opa < LV_OPA_MAX) return;   /* a translucent edge stays soft */
    group->snap[shape] = pass->used | (uint32_t) SHAPE_LINE(placed->ld)->n << 24;
    unsigned count = SHAPE_LINE(placed->ld)->n;
    lv_point_precise_t from = shape_pt(placed, 0);
    for (unsigned point = 0; point < count; point++) {   /* edge `point` runs from point `point` to the next, the last closing */
        lv_point_precise_t to = shape_pt(placed, point + 1 < count ? point + 1 : 0);
        uint16_t edge = edge_slot(pass->table, from, to);
        from = to;
        if (edge != EDGE_NONE) pass->table->e[edge].last = at;
        pass->slot[pass->used++] = edge;
    }
}

/* Whether `last`, the place of the last polygon with an edge of the one at `at`, blends over it: a cached shape only
 * under another cached one, since a moving one over the cache may have left that edge by the time it draws. */
static bool shares_later(uint16_t moving, uint16_t at, uint16_t last)
{
    return last > at && (at >= moving || last < moving);
}

/* Polygon `shape`'s mask, the `at`-th in draw order, `moving` that of the group's first moving shape: its edges a later
 * polygon drew last. */
/* @cost O(pts) per polygon; pts <= 32 */
static void snap_mask(shapes_t *group, uint16_t shape, uint16_t at, uint16_t moving, snap_pass_t *pass)
{
    uint32_t *entry = &group->snap[shape], from = *entry & 0xFFFFFFu, mask = 0;
    for (uint8_t point = 0; point < *entry >> 24; point++)
        if (pass->slot[from + point] != EDGE_NONE && shares_later(moving, at, pass->table->e[pass->slot[from + point]].last))
            mask |= 1u << point;
    *entry = mask;
}

/* Every polygon this refresh draws, in draw order, noted (snap_note()) or, once all are noted, given its mask (snap_mask()). */
/* @cost O(shapes x pts) per draw; shapes <= 1024, pts <= 32 */
static void snap_each(shapes_t *group, snap_pass_t *pass, bool masks)
{
    uint16_t at = 0, moving = 0;   /* the next polygon's place in draw order, and the first moving shape's */
    for (uint16_t shape = 0; shape < group->n; shape++) {
        if (shape == group->pre) moving = at;
        if (!shape_poly_n(group, shape)) continue;
        if (masks) snap_mask(group, shape, at, moving, pass);
        else snap_note(group, shape, at, pass);
        at++;
    }
}

/* Each shape's shared edges, once a refresh for every band, in a table at most three quarters full. */
/* @cost O(shapes x pts) per refresh; shapes <= 1024, pts <= 32, as snap_each */
static void shapes_snap(shapes_t *group, const lv_area_t *content)
{
    if (group->snap || !shapes_hold(group)) return;
    uint32_t edges = 0;
    for (uint16_t shape = 0; shape < group->n; shape++) edges += shape_poly_n(group, shape);
    group->snap = calloc(group->n, sizeof *group->snap);
    if (!group->snap) {   /* no masks: off the list shapes_hold() just appended it to, or a later free leaves it dangling there */
        s_n_held--;
        return;
    }
    shared_edges_t table;
    uint16_t *slot;
    if (!shared_edges_new(&table, &slot, edges)) return;
    snap_pass_t pass = { &table, slot, 0, content, refresh_area() };
    snap_each(group, &pass, false);   /* every edge's last polygon, then each polygon's mask */
    snap_each(group, &pass, true);
    free(slot);
    free(table.e);
}

/* A text record drawn, its font and colour read on the group; its `text` (NULL: none to draw), which stays
 * where it is until the refresh is drawn if `kept`, else is copied. */
/* @cost O(bytes) per draw of a text; as lv_draw_label */
/* @lv-obj-del FH1 group_letter_space: lv_obj_get_style_text_letter_space -> shape_text_draw */
/* @lv-obj-del FH1 group_line_space: lv_obj_get_style_text_line_space -> shape_text_draw */
/* @lv-obj-del FH1 shape_text_draw.arm: lv_obj_get_style_text_decor lv_obj_get_style_text_opa lv_obj_init_draw_label_dsc -> none */
static __attribute__((noinline)) void shape_text_draw(const shapes_t *group, const shape_st_t *record, const char *text, bool kept, lv_layer_t *layer, const lv_area_t *content)
{
    lv_area_t box = { record->x1 + content->x1, record->y1 + content->y1, record->x2 + content->x1, record->y2 + content->y1 }, clip;
    if (record->hidden || !text || !lv_area_intersect(&clip, &box, &layer->_clip_area)) return;
    const shape_paint_t *look = record_look(group, record);
    lv_draw_label_dsc_t label;
    /* @lv-obj-del D1b shape_text_draw.arm: lv_obj_get_style_text_letter_space lv_obj_get_style_text_line_space -> lv_draw_label_dsc_init */
    /* @lv-obj-del D1b shape_text_draw.arm: lv_obj_get_style_text_decor -> lv_draw_label_dsc_init */
    lv_draw_label_dsc_init(&label);
    label.base.layer = layer;
    label.base.part = LV_PART_MAIN;
    label.text_size = (lv_point_t) { lv_area_get_width(&box), lv_area_get_height(&box) };
    label.flag = LV_TEXT_FLAG_FIT;
    lv_opa_t opa = look->opa < LV_OPA_MAX ? LV_OPA_MIX2(layer->opa, look->opa) : layer->opa;   /* the group's layer */
    /* @lv-obj-del D1b shape_text_draw.arm: lv_obj_get_style_text_opa -> LV_OPA_COVER */
    label.opa = LV_OPA_COVER;
    if (opa < LV_OPA_MAX) label.opa = LV_OPA_MIX2(label.opa, opa);
    if (label.opa <= LV_OPA_MIN) return;
    label.color = lv_color_mix(lv_color_make(layer->recolor.red, layer->recolor.green, layer->recolor.blue), look->bg, layer->recolor.alpha);
    label.font = shape_text_font(group, (uint16_t) look->radius);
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
LUMILANG_HOT static __attribute__((noinline)) void shape_drawn(shapes_t *group, uint16_t shape, shape_t *placed, lv_layer_t *layer,
                                                            const lv_area_t *content, held_fill_t *held)
{
    if (shape_is_path(placed)) {   /* a turned path's too: its line is its bounds' corners */
        held_draw(held, layer);   /* what lies under it first */
        const path_entry_t *path = path_of(group, placed->node);
        lv_area_t box = area16_on_screen(placed->box, content), reach = SHAPE_LINE(placed->ld) ? area16_on_screen(placed->drawn, content) : box;
        if (path) path_fill(layer, path, &box, SHAPE_LINE(placed->ld), &reach, placed->paint.bg, LV_OPA_MIX2(placed->paint.bg_opa, placed->paint.opa));
        LUMILANG_COUNT(lumilang_shapes_drawn++);
        return;
    }
    bool fills = SHAPE_LINE(placed->ld) && SHAPE_LINE(placed->ld)->closed;
    if (fills) shapes_snap(group, content);   /* once a refresh, and only once a band fills a polygon */
    uint32_t snap = fills && group->snap ? group->snap[shape] : 0;
    bool coarse = shape_coarse(group, shape);
    if (coarse != s_rast_coarse) { held_draw(held, layer); s_rast_coarse = coarse; }   /* a held outline draws in its own edge quality */
    if (placed->paint.shadow) {   /* under the shape, and under what lies held for it */
        held_draw(held, layer);
        shape_shadow(group, placed, layer, content);
    }
    if (!held_take(held, placed, layer, content, snap)) shape_draw(placed, layer, content, snap);
    LUMILANG_COUNT(lumilang_shapes_drawn++);
}

static bool shape_hidden(const shapes_t *g, uint16_t k) { return group_records(g)[k].hidden; }

/* The outline of `group` whose fill line_fill() found no memory for this draw, said by its shape's id: one past
 * RECORD_POINTS_MAX points, so a line of its own (g->line), never a record. */
/* @cost O(shapes) per refusal; shapes <= 1024, its own ones */
static __attribute__((noinline)) void shapes_fill_refused(const shapes_t *group)
{
    lumiv_t node = lumiv_none();
    for (const shape_st_t *record = group_records(group), *end = record + group->n; record < end; record++)
        if ((record_look(group, record)->form & FORM_LIVE) && group->line[record->pts].line == s_raster_scratch.refused_line)
            node = lumiv_at_scope(group->doc, record->node, group->scope);
    line_fill_refused(node);
}

/* @cost O(shapes x pts x rows x w) per draw; shapes <= 1024, the rest as shape_draw */
LUMILANG_HOT static void shapes_draw_range(shapes_t *g, lv_layer_t *layer, const lv_area_t *cc, uint16_t from, uint16_t to)
{
    held_fill_t held = { .n = 0 };
    for (uint16_t k = from; k < to; k++) {
        const shape_st_t *text = shape_text_record(g, k);
        if (text) {
            held_draw(&held, layer);   /* what lies under it first */
            shape_text_draw(g, text, text->pts ? g->text + text->pts : NULL, true, layer, cc);
            continue;
        }
        shape_t one;
        shape_ld_t b;
        shape_t *sh = shape_in(g, k, &one, &b, cc, &layer->_clip_area);
        if (sh) shape_drawn(g, k, sh, layer, cc, &held);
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
/* @cost O(trees + bytes) per refusal; bytes = the id's; as s_group_hooks.name */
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

/* Whether `group` was laid out in the box it has now, which its next draw would else do first, starting its eases. */
/* @cost O(hosts) per call; as shapes_box */
static bool shapes_laid_out(const shapes_t *group, lv_area_t *content)
{
    shapes_box(group, content);
    return lv_area_get_width(content) == group->layout_width && lv_area_get_height(content) == group->layout_height;
}

/* The last shape of `group` that hides all of `clip`: a plain opaque box, its rounded corners outside `clip`; -1 for none.
 * What lies under it is not drawn (tree_shape_hider()). */
/* @cost O(shapes) per call; shapes <= 1024, only a box that holds `clip` reads its paint */
static int32_t shapes_hiding(const shapes_t *group, const lv_area_t *clip)
{
    lv_area_t content;
    if (!group->hides || !shapes_laid_out(group, &content)) return -1;
    const area16_t seen = area16_clamped(clip->x1 - content.x1, clip->y1 - content.y1, clip->x2 - content.x1, clip->y2 - content.y1);
    const shape_st_t *records = group_records(group);
    for (int32_t position = group->n; position-- > 0;) {
        const shape_st_t *record = &records[position];
        if (record->hidden || seen.x1 < record->x1 || seen.y1 < record->y1 || seen.x2 > record->x2 || seen.y2 > record->y2) continue;
        const shape_paint_t *look = record_look(group, record);
        if (!look_hides(look)) continue;
        const lv_area_t across = area_wide(seen), held = { record->x1, record->y1, record->x2, record->y2 };
        if (area_in_rounded(&across, &held, look->radius)) return position;
    }
    return -1;
}

/* Laid out (shapes_layout_in()) in its outer box `coords`; `from`: the first shape to draw, one that hides those before it
 * in this clip (shapes_hiding()); 0: all of them. */
/* @cost O(shapes x pts x rows x w) per draw; as shapes_draw_range */
static void shapes_draw(shapes_t *g, lv_layer_t *layer, uint16_t from, const lv_area_t *coords)
{
    lv_area_t cc = *coords;
    shapes_kept_in(g, &cc);
    shapes_draw_range(g, layer, &cc, from ? from : shapes_cached(g, layer, &cc), g->n);
}

/* All `group` holds, not `group` itself: a 3D scene's host group lies inside the scene's block. */
/* @cost O(dyn x ptx) per free; dyn = shapes with expressions, ptx <= 64 */
static void shapes_release(shapes_t *group)
{
    if (group->tick) lv_anim_delete(group, shapes_frame_cb);
    if (group->pending) shapes_unpend(group);
    shapes_cache_drop(group);
    for (uint16_t line = 0; LUMILANG_LINES && line < group->n_line; line++) line_draw_free(group->line[line].line);
    free(group->line);
    free(group->look);
    free(group->kept);
    free(group->rep);
    free(group->key);
    free(group->km);
    paths_drop(group);
#if LUMILANG_SHADOW
    group_shadows_free(group);
#endif
    if (group->turn) point_runs_drop(&group->turn->runs, NULL);
    free(group->turn);
    free(group->text);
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

/* `line`, which no record holds, taken into g->line; its place there, or LOOK_NONE with no memory. */
/* @cost O(1) per line, amortised: grown four at a time and cut back when the group is built */
static uint16_t shapes_line_take(shapes_t *group, line_draw_t *line)
{
    if (!(group->n_line % 4u)) {
        shapes_line_t *grown = lumilang_realloc(group->line, (group->n_line + 4u) * sizeof *group->line);
        if (!grown) return LOOK_NONE;
        group->line = grown;
    }
    group->line[group->n_line] = (shapes_line_t) { .line = line };
    return group->n_line++;
}

/* 1 + the entry of `sh`'s repeat in g->rep, added if new; 0 if it is in none, or with no room for one. */
/* @cost O(entries) per call; entries = one `as` instance's (g->repeat_from), else a group's repeat records (<= 255) */
static uint8_t shapes_rep_of(shapes_t *g, const shape_t *sh, const ctx_t *c)
{
    if (!sh->total) return 0;
    shapes_rep_t e = { sh->rbind, sh->total, c->outer_i, c->outer_as, c->outer_total };
    for (uint8_t entry = g->repeat_from; entry < g->n_rep; entry++) {
        const shapes_rep_t *known = &g->rep[entry];
        if (known->rbind == e.rbind && known->total == e.total && known->oi == e.oi && known->as == e.as && known->ot == e.ot)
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
static uint16_t *s_kept_pairs;        /* the building group's kept pairs, its own once it is built */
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

/* `line`'s turn, where its node states one, and its points appended to the build's kept ones: computed ones as the floats they
 * are (KEPT_FINE: drawn as a shape_t draws them, DEC-264), a packed line's as its document's pairs; `*kept` how many pairs
 * they took. False with no room. */
/* @cost O(pts) per shape; pts <= RECORD_POINTS_MAX */
static bool line_points_keep(const line_draw_t *line, uint8_t *kept)
{
    uint16_t pair[2 * (1 + 2 * RECORD_POINTS_MAX)], *next = pair;
    if (line->turns) {
        memcpy(next, &line->rot, sizeof line->rot);
        next += 2;
    }
    if (!line->packed) {
        memcpy(next, line_src(line), 2u * line->n * sizeof(float));
        next += 4u * line->n;
    }
    for (unsigned point = 0; line->packed && point < line->n; point++, next += 2) line_packed_pair(line, point, &next[0], &next[1]);
    uint8_t count = (uint8_t) ((next - pair) / 2);
    if (!shape_points_keep(pair, count)) return false;
    *kept = count;
    return true;
}
_Static_assert(sizeof(float) == 2 * sizeof(uint16_t), "a turn is one kept pair, a float point two");

/* Whether `shape`, an instance of document node `node` whose points read, may be a record: its node's entry, made by its
 * first instance, is usable and holds its runs. */
/* @cost O(templates + ptx + refs) per line; as point_runs_find, point_runs_same and class_any */
static bool point_runs_hold(const shapes_t *group, const shape_t *shape)
{
    point_runs_t *held = point_runs_find(group, shape->node);
    if (!held) held = point_runs_make(shape->node, SHAPE_LINE(shape->ld));
    return held && held->usable && point_runs_same(held, SHAPE_LINE(shape->ld));
}

/* Whether line shape `shape` becomes a record, `*kept` the pairs line_points_keep() appended for it: at most
 * RECORD_POINTS_MAX plane points that read nothing, or a repeat's whose points or turn read (#3678), its points kept as floats
 * a patch evaluates into and its node's runs held once (point_runs_hold()). */
/* @cost O(pts + templates + ptx) per shape; pts <= 16, as point_runs_hold */
static bool line_records(const shapes_t *group, const shape_t *shape, uint8_t *kept)
{
    const line_draw_t *line = SHAPE_LINE(shape->ld);
    if (!line_record_fits(line)) return false;
    if (line->packed && !line->turns && !shape->pts_dyn) return true;   /* read in its document */
    if (line->polar || !line_src(line) != line->packed) return false;
    if (shape->pts_dyn ? line->packed || !point_runs_hold(group, shape) : line->n_pt_expr) return false;
    return line_points_keep(line, kept);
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

/* Where a built shape lives: its record, and its line, if that does not hold it, in g->line; one that lost its repeat's entry,
 * nowhere. */
/* @cost O(pts + looks) per shape; as line_records and look_of */
static void shape_store(ctx_t *context, shapes_t *group, shape_t *shape)
{
    line_draw_t *line = SHAPE_LINE(shape->ld);
    uint8_t kept = 0;
    bool held = !line || line_records(group, shape, &kept);
    shape->rep = shapes_rep_of(group, shape, context);
    bool room = (shape->rep || !shape->total) && group->n < group->room;
    if (line) {
        uint16_t form = line->closed ? FORM_CLOSED : 0;
        if (held) {
            form |= (uint16_t) (line->n | (kept ? FORM_KEPT : 0u) | (kept && line->turns ? FORM_TURNED : 0u));
            shape->pts = kept ? (uint16_t) ((s_kept_pair_count - kept) | (line->packed ? 0u : KEPT_FINE)) : line->packed_pts.h;
            if (shape->pts_dyn) shape_points_read(shape);
        } else if (room) {
            form |= FORM_LIVE;
            line->reads = shape->pts_dyn;
            shape->pts = shapes_line_take(group, line);
            room = shape->pts != LOOK_NONE;
        }
        shape->paint.form = form;
    }
    room = room && shape_keep(group, group->n, shape, LOOK_NONE);
    if (room) group->n++;
    else {
        shape_refused(context);
        s_kept_pair_count = (uint16_t) (s_kept_pair_count - kept);   /* no record uses them */
        if (!held && shape->paint.form & FORM_LIVE && shape->pts != LOOK_NONE) group->n_line--;
    }
    if (LUMILANG_LINES && (held || !room)) line_draw_free(shape->ld);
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
    return !value_code_ticks(expression) && !names_state(group->doc, expression);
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
 * only evaluates. Held in its node's node_reads_t while the top-level repeat of a group builds. A line it cannot hold (a
 * `repeat` block among the points, over LINE_TEMPLATE_POINTS points, a refused expression) has none: it builds in full. */
#define LINE_TEMPLATE_POINTS 8u
_Static_assert(2u * LINE_TEMPLATE_POINTS <= 16u, "a template's runs, two coordinates a point, fit its uint16_t `fixed` and `boxed` bits");
typedef struct {
    uint8_t points, runs;   /* points; dynamic coordinates */
    bool polar, tick, resize;   /* line_draw_t's polar, pt_expr_tick, pt_expr_resize */
    uint16_t fixed;     /* bit k: run k is shape_run_fixed(): evaluated for each instance, not kept */
    uint16_t boxed;     /* bit k: run k reads its box (line_pt_expr_names()), so the build leaves it at 0 */
    float source[2 * LINE_TEMPLATE_POINTS];   /* the line's src[] as the first instance built it: the dynamic ones are overwritten */
    line_pt_expr_t run[];   /* `runs` of them, in the line's order, their compiles the document's */
} line_template_t;
static bool s_line_templates_open;   /* the top-level repeat of a group is building: its lines may hold templates */

/* What an instance's node reads, found by its first instance and taken by the rest while their top-level repeat builds
 * (its line's template too): its compiles, what its `at`, sides, `hidden`, `text` and class read and whether a class
 * swaps its size are the node's, not the instance's. */
#define NODE_READS 8u   /* nodes of one repeat; past it the rest read in full */
typedef struct {
    uint16_t node;
    uint8_t box, paint, turn;   /* READ_* of its box, its class and its `rotate` */
    bool still, eased;          /* eased: its `at` eases (shape_seed_eases()) */
    bool classed;               /* `classes` holds its class_of(): it has no `when` to pick another */
    bool picks_fixed;           /* and no value in it names a class: every instance picks 1, as its first walk found */
    lumiv_t classes;
    line_form_t line;           /* its line's form, for a line */
    line_template_t *template;  /* its line's points, where its first instance could hold them */
} node_reads_t;
static node_reads_t *s_node_reads;   /* NODE_READS of them while a top-level repeat builds, held on the heap for it alone */
static uint8_t s_node_reads_count;

/* @cost O(nodes) per shape; nodes <= NODE_READS */
static node_reads_t *node_reads_find(uint16_t node)
{
    for (uint8_t at = 0; s_line_templates_open && at < s_node_reads_count; at++)
        if (s_node_reads[at].node == node) return &s_node_reads[at];
    return NULL;
}

/* Room for what `node` reads, zeroed: the entry the rest of its repeat's instances find, else `own`. */
static node_reads_t *node_reads_room(node_reads_t *own, uint16_t node)
{
    if (s_line_templates_open && s_node_reads && s_node_reads_count < NODE_READS) own = &s_node_reads[s_node_reads_count++];
    *own = (node_reads_t) { .node = node };
    return own;
}

/* Every entry and the template it held. */
/* @cost O(nodes) per repeat; nodes <= NODE_READS */
static void node_reads_drop(void)
{
    for (uint8_t at = 0; at < s_node_reads_count; at++) free(s_node_reads[at].template);
    s_line_templates_open = false;
    s_node_reads_count = 0;
    free(s_node_reads);
    s_node_reads = NULL;
}

/* `read`'s template after its node's first instance built `line` (before shape_points_fix()); `clean`: that build refused nothing. */
/* @cost O(items + ptx x xnames x names) per line; items <= LINE_TEMPLATE_POINTS, as shape_points_fixed */
static void line_template_record(const shapes_t *group, const line_draw_t *line, bool clean, node_reads_t *read)
{
    unsigned positions = 0;
    if (!clean || !line->projects || line->packed || line->n < 2 || line->n > LINE_TEMPLATE_POINTS) return;   /* packed: literal pairs read in place */
    LUMIV_FOREACH(item, read->line.points)   /* every item a position, none dropped: no `repeat` block among them */
        if (!line_pt_is_position(item) || ++positions > line->n) return;
    if (positions != line->n) return;
    line_template_t *template = lumilang_calloc(1, sizeof *template + line->n_pt_expr * sizeof *template->run);
    if (!(read->template = template)) return;
    if (line->n_pt_expr) memcpy(template->run, line->pt_expr, line->n_pt_expr * sizeof *template->run);
    template->runs = (uint8_t) line->n_pt_expr;
    template->points = (uint8_t) line->n;
    template->polar = line->polar;
    template->fixed = line_runs_fixed(group, line);
    for (uint8_t run = 0; run < template->runs; run++)
        template->boxed |= (uint16_t) ((line_pt_expr_names(&template->run[run].compile->e) & PT_NAMES_BOX ? 1u : 0u) << run);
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
    if (kept && !(line->pt_expr = lumilang_malloc(kept * sizeof *line->pt_expr))) return false;   /* the loop writes each */
    build_line_rotate(context, node, line);
    uint32_t tick = lv_tick_get();
    line->n = template->points;
    line->polar = template->polar;
    memcpy(line_src(line), template->source, 2u * template->points * sizeof *template->source);
    pt_names_t names;   /* one line's names, read once for all its runs (as line_pt_expr_apply()) */
    names.n = 0;
    for (uint8_t run = 0; run < template->runs; run++) {
        const line_pt_expr_t *dynamic = &template->run[run];
        pt_expr_lookup_ctx_t lookup = { .axis = dynamic->coord, .tick = tick, .context = context, .tx = &dynamic->compile->e };
        line_pt_put(line, dynamic->pt_idx, dynamic->coord,
                    line_point_evaluate(&dynamic->compile->e, dynamic->pt_idx, template->points, &lookup, template->boxed >> run & 1u, &names));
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
    bool reads = false;
    node_reads_t own, *read = node_reads_find(node.h);
    if (!read) {
        shapes_compile(group, node, &reads);
        lumiv_t cls = lumiv_get(node, LUMIK_CLASS);
        uint8_t at = value_reads(group->doc, lumiv_get(node, LUMIK_AT)), text = value_reads(group->doc, lumiv_get(node, LUMIK_TEXT));
        read = node_reads_room(&own, node.h);
        read->box = (uint8_t) (at | value_reads(group->doc, lumiv_get(node, LUMIK_HIDDEN)) | text);
        read->paint = class_is_conditional(cls, 0) ? value_reads(group->doc, cls) : 0;
        if (classes_live(context, node)) read->paint |= READ_STATE;
        read->still = read->box && !at && !text;
    }
    shape_t probe = { .total = (uint8_t) repeat_total_of(context), .rbind = context->in_repeat ? context->repeat_binding.h : 0 };
    uint8_t rep = shapes_rep_of(group, &probe, context);
    uint16_t look = look_of(group, &(shape_paint_t) { .form = FORM_TEXT }, LOOK_NONE, LOOK_NONE);
    if ((probe.total && !rep) || group->n >= group->room || look == LOOK_NONE) {
        shape_refused(context);
        return;
    }
    lumiv_t hidden = lumiv_get(node, LUMIK_HIDDEN);
    shape_st_t *record = &group_records(group)[group->n];
    *record = (shape_st_t) { .node = node.h, .look = look, .reads = (read->box & 3u) | (read->paint & 3u) << 2, .hidden = lumiv_ok(hidden) && truthy(context, hidden),
                             .still = read->still, .i = (uint8_t) repeat_i_of(context), .rep = rep };
    group->texts = true;
    if (!record->hidden) shape_text_read(context, group, node, group->n);   /* hidden: formatted, measured and placed once it shows */
    group->n++;
}

/* Whether `at` eases a coordinate. */
/* @cost O(1) per call; bounded: two coordinates */
static bool at_eases(lumiv_t at)
{
    lumiv_t comp[2];
    return lumiv_ok(at) && (line_pt_comps(at, comp), lumiv_eased(comp[0]) || lumiv_eased(comp[1]));
}

/* Seeds the ease slots a later update reads, at_pos() its own, `at` where it eases (at_eases()). The first layout places
 * every shape, so a coordinate or side with no `ease` is not read here (#3511). */
/* @cost O(texts + instr) per eased value; bounded: two coordinates and two sides */
static void shape_seed_eases(const ctx_t *c, lumiv_t at, bool eased, const lumiv_t sides[2], const shape_t *sh)
{
    if (eased) at_pos(c, at, sh->i, sh->total, NULL);
    for (int k = 0; k < 2; k++) {
        if (!lumiv_is_obj(sides[k]) || !lumiv_eased(sides[k])) continue;
        size_val_t s = size_value(c, sides[k], sh->i, sh->total);
        if (s_ease_mode == EASE_TRACK) ease_keep(sides[k].h, ease_of(sides[k], repeat_i_of(c)), s.pct ? s.pct100 : s.px, 0, false);
    }
}

/* A shape's points: from its node's line template where it holds one, else in full, and a first instance whose entry its
 * repeat's instances share (`shared`) then leaves one for them. True where a patch evaluates a run again: one that reads
 * more than the indexes (shape_run_fixed()). */
/* @cost O(pts x count x instr + ptx x len) per shape; pts <= LUMILANG_POINTS_MAX_EXPANDED */
static __attribute__((noinline)) bool shape_points_build(ctx_t *context, shapes_t *group, lumiv_t node, line_draw_t *line, node_reads_t *read, bool shared)
{
    if (read->template && line_template_apply(context, node, line, read->template)) return line->n_pt_expr;
    int refused = context->rep->ignored_props;
    build_line_points(context, node, line);
    if (shared && !read->template) line_template_record(group, line, context->rep->ignored_props == refused, read);
    shape_points_fix(group, line);
    return line->n_pt_expr;
}

/* Path `node`'s `d` read once, and the kind it is built as: turned, a polygon of its bounds' corners; else a box, drawn from
 * its path. */
/* @cost O(len) per node; as path_keep */
static int path_kind(ctx_t *context, shapes_t *group, lumiv_t node)
{
    path_keep(context, group, node);
    return lumiv_ok(lumiv_get(node, LUMIK_ROTATE)) ? LUMIVV_POLYGON : LUMIVV_BOX;
}

/* A turned path's line: its bounds' corners and its `rotate`; false, as its points read nothing. */
/* @cost O(texts + instr) per path; as rotate_value */
static bool path_turn_build(ctx_t *context, const shapes_t *group, lumiv_t node, line_draw_t *line)
{
    path_corners(line, path_of(group, node.h));
    build_line_rotate(context, node, line);
    return false;
}

/* A new shape's paint. In a repeat its class's branches are picked traced, so the first layout picks them again only where
 * a key they read has moved since; the ones a size read already picked were not. */
/* @cost O(cls + memos) per shape; as class_picks and shape_paint_looked */
static void shape_paint_built(ctx_t *context, shapes_t *group, lumiv_t node, shape_t *shape, node_reads_t *read)
{
    bool held = classes_held(context, node);   /* a size read resolved them in this instance: not traced again, so only a build reads them so */
    bool traced = shape->total && shape->paint_dyn && !held;
    if (traced) shapes_trace_from(group, context->state);
    uint16_t picks = !shape->total ? 0 : held ? context->cls_picks : read->picks_fixed ? 1u
                                       : class_picks_of(context, read->classed ? read->classes : class_of(context, node));
    if (shape->total && read->classed && !held && !read->picks_fixed) read->picks_fixed = !s_class_picked.count;   /* the walk met no value: every instance picks 1 */
    uint32_t reads = s_tr_bits;
    s_tr_g = NULL;
    shape_paint_looked(context, group, node, shape, picks);
    s_class_picked.count = 0;   /* as shape_paint_due() */
    if (LUMILANG_COLOR_VALUES && !(context->cls_picks & 1u)) shape->paint_dyn |= READ_STATE;   /* a colour that is a value */
    if (!traced || !(context->cls_picks & 1u) || (reads & ~0xFFu)) return;   /* a colour that is a value, or a pick past the keys kept, is read again */
    shape->paint.picks = context->cls_picks;
    shape->paint.reads = (uint8_t) reads;
}

/* What `node`'s instances take from its first one (node_reads_t): read again from the node and held equal, in the C tests. */
/* @cost O(items) per shape; as line_form_read; bounded: the C tests alone */
static void node_reads_check(ctx_t *context, lumiv_t node, int type, const node_reads_t *known)
{
#if LUMILANG_TEST_HOOKS
    line_form_t form = { 0 };
    if (type != LUMIVV_BOX) line_form_read(context, node, type == LUMIVV_POLYGON, &form);
    assert(known->turn == (type != LUMIVV_BOX ? value_reads(context->doc, lumiv_get(node, LUMIK_ROTATE)) : 0) && known->eased == at_eases(lumiv_get(node, LUMIK_AT)));
    lumiv_t classes = class_of(context, node);
    assert(!known->classed || (classes.h == known->classes.h && classes.s == known->classes.s && classes.d == known->classes.d));
    assert(!known->picks_fixed || class_picks_of(context, classes) == 1);
    assert(form.points.h == known->line.points.h && form.bytes == known->line.bytes && form.tail == known->line.tail
           && form.count == known->line.count && form.projects == known->line.projects && form.packed == known->line.packed
           && form.extension == known->line.extension);
#else
    (void) context, (void) node, (void) type, (void) known;
#endif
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
    *sh = (shape_t) { .node = node.h, .look = LOOK_NONE, .i = (uint8_t) repeat_i_of(c),
                      .total = (uint8_t) repeat_total_of(c), .rbind = c->in_repeat ? c->repeat_binding.h : 0 };
    bool reads = false;   /* shapes_compile() ORs into it: UBSan read an uninitialised bool */
    node_reads_t own, *read = node_reads_find(node.h);
    bool known = read != NULL;
    if (!known) shapes_compile(g, node, &reads);
    lumiv_t at = lumiv_get(node, LUMIK_AT);
    lumiv_t sides[2];
    shape_sizes(c, node, sides);
    if (known) {
        sh->box_dyn = read->box, sh->paint_dyn = read->paint;
        node_reads_check(c, node, t, read);
    } else {
        shape_box_reads(c, g, node, sh, sides);
        read = node_reads_room(&own, node.h);
        read->box = sh->box_dyn, read->paint = sh->paint_dyn;
        read->turn = t != LUMIVV_BOX ? value_reads(g->doc, lumiv_get(node, LUMIK_ROTATE)) : 0;   /* a line's alone */
        read->classed = sh->total && !lumiv_ok(lumiv_get(node, LUMIK_WHEN));   /* a repeat's instances share it */
        if (read->classed) read->classes = class_of(c, node);
        if (t != LUMIVV_BOX) line_form_read(c, node, t == LUMIVV_POLYGON, &read->line);
    }
    if (t != LUMIVV_BOX && !(sh->ld = line_draw_new(c, &read->line, t == LUMIVV_POLYGON)))
        LUMILOG(W, 101, "no memory for a shape's points; it is not drawn");
    if (SHAPE_LINE(sh->ld)) {
        bool rereads = path ? path_turn_build(c, g, node, SHAPE_LINE(sh->ld)) : shape_points_build(c, g, node, SHAPE_LINE(sh->ld), read, !known && read != &own);
        g->tick |= SHAPE_LINE(sh->ld)->pt_expr_tick;
        sh->pts_dyn = read->turn | (rereads ? READ_STATE : 0) | (SHAPE_LINE(sh->ld)->pt_expr_tick ? READ_TICK : 0);
    }
    shape_paint_built(c, g, node, sh, read);
    if (!known) read->eased = at_eases(at);   /* after the paint: reading `at`'s parts first evicts the node's member index */
    shape_seed_eases(c, at, read->eased, sides, sh);
    shape_store(c, g, sh);
}

/* Nested repeats multiply past 32 bits, so a count is held here: still past the limit, never wrapped under it. */
#define SHAPES_COUNT_HELD (1u << 20)
_Static_assert(SHAPES_COUNT_HELD > LUMILANG_SHAPES_MAX && SHAPES_COUNT_HELD <= UINT32_MAX / (LUMILANG_REPEAT_MAX_COUNT + 1u),
               "a held count stays past the limit, and a count plus a repeat's times it fits 32 bits");

/* Shapes once every repeat is expanded, as lumilangcheck's shapesIn() counts them, exact up to SHAPES_COUNT_HELD; `*reps`
 * (top level only) at most the g->rep entries they take: one per repeat, or with `as` one per instance of each repeat or
 * run of shapes inside. @req SEC-27 */
/* @cost O(nodes) per build; nodes = the group's subtree */
static unsigned shapes_count(lumiv_t kids, unsigned *reps)
{
    unsigned n = 0;
    LUMIV_FOREACH(k, kids) {
        if (n > SHAPES_COUNT_HELD) n = SHAPES_COUNT_HELD;
        if (!is_repeat(k)) { n++; continue; }
        n += (unsigned) repeat_count(k) * shapes_count(lumiv_get(k, LUMIK_CHILDREN), NULL);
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
    if (!context->hoist) context->hoist = shapes_hoist(group->room);   /* shapes_make() frees it */
    if (top) s_line_templates_open = context->repeat_total > 1;
    if (s_line_templates_open && top) s_node_reads = lumilang_malloc(NODE_READS * sizeof *s_node_reads);
    if (!lumiv_is_str(as)) return false;
    s_build_as = context->outer_as = as.h;
    context->outer_total = (uint8_t) context->repeat_total;
    return repeat_unshared(group, as.h, context->outer_total);
}

/* shapes_repeat_begin()'s state, put back; the lines' templates go with the repeat. */
/* @cost O(nodes) per repeat; as node_reads_drop */
static void shapes_repeat_end(ctx_t *context, shapes_t *group, lumiv_t as, bool top)
{
    if (top) node_reads_drop();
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

/* A repeat's instances, one record each; inside a top-level one (`depth` 0) a repeat nests, its index read by the outer's
 * `as`. One with no shape in it is not walked: the group's shape limit does not bound the instances of nothing. @req SEC-27 */
/* @cost O(reps x (pts x count x instr + ptx x len) + nodes) per build; reps <= 255, nodes = its subtree, counted once a call */
static void shapes_repeat(ctx_t *c, shapes_t *g, lumiv_t k, int depth)
{
    if (!shapes_count(lumiv_get(k, LUMIK_CHILDREN), NULL)) return;
    repeat_scope_t rs = { true, 0, repeat_count(k), lumiv_get(k, LUMIK_BINDING) };
    rs.binding.s = c->fs;
    lumiv_t as = depth ? lumiv_none() : lumiv_get(k, LUMIK_AS);
    repeat_scope_swap(c, &rs);
    bool top = !depth, unshared = shapes_repeat_begin(c, g, as, top);
    for (int32_t i = 0; i < c->repeat_total; i++) {
        c->repeat_i = i;
        if (lumiv_is_str(as)) {
            c->outer_i = (uint8_t) i;
            g->repeat_from = unshared ? g->n_rep : 0;
        }
        LUMIV_FOREACH(s, lumiv_get(k, LUMIK_CHILDREN)) {
            if (!is_repeat(s)) shape_init(c, g, s);
            else if (!depth) shapes_repeat(c, g, s, 1);
            else if (!c->repeat_i && !c->outer_i) {   /* once, not per instance */
                shapes_too_deep(c);
            }
        }
    }
    repeat_scope_swap(c, &rs);
    shapes_repeat_end(c, g, as, top);
}

/* @cost O(shapes x (pts x count x instr + ptx x len)) per build; shapes <= 1024 */
static void shapes_children(ctx_t *c, shapes_t *g, lumiv_t kids)
{
    LUMIV_FOREACH(kid, kids) {
        if (!is_repeat(kid)) shape_init(c, g, kid);
        else shapes_repeat(c, g, kid, 0);
    }
}

/* @cost O(1) per build; bounded: a node's keys */
static shapes_t *shapes_new(ctx_t *c, lumiv_t node)
{
    unsigned reps = 0, n = shapes_count(lumiv_get(node, LUMIK_CHILDREN), &reps), nb = 0;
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
    shapes_t *g = lumilang_calloc(1, SHAPES_BIND_AT + nb * sizeof(shapes_bind_t) + n * sizeof(shape_st_t));   /* bind[], its records: one block */
    if (!g) {
        LUMILOG(W, 91, "no memory for a shapes group of %u shapes; the document is refused", n);
        c->rep->ignored_props++;
        return NULL;
    }
    *g = (shapes_t) { .doc = c->doc, .node = node.h,
                      .end = luminode_end(node.d, node.h),
                      .outline = token_by_id(LUMIVV_OUTLINE), .scope = node.s,
                      .cap_bind = (uint8_t) nb, .room = (uint16_t) n };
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
    s_points_unsized = true;   /* its first layout (shapes_layout_in()) evaluates every point reading its box */
    shapes_children(context, group, lumiv_get(node, LUMIK_CHILDREN));
    free(context->hoist);
    context->hoist = NULL;
    s_points_unsized = false;
    look_memos_drop();
    shapes_name_masks(group);
    context_group_set(context, outer);
    context->tick = tick;
    *dynamic = reads;
    uint8_t shape_read = 0;
    for (uint16_t shape = 0; shape < group->n; shape++) shape_read |= shape_reads(group, shape);
    *dynamic |= shape_read != 0;
    group->stirs |= group->tick > 1 || (shape_read & READ_TICK);
    group->kept = s_kept_pairs ? lumilang_trim(s_kept_pairs, 2u * s_kept_pair_count * sizeof *s_kept_pairs) : NULL;
    if (!group->kept) group->kept = s_kept_pairs;
    s_kept_pairs = NULL;
    s_kept_pair_count = 0;
    void *fitted = group->n_line ? lumilang_trim(group->line, group->n_line * sizeof *group->line) : NULL;
    if (fitted) group->line = fitted;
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
