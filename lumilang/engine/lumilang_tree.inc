#pragma once
/* POC, not for merge: a document drawn from LumiLang's own node records, with no lv_obj per node; the one object is the
 * screen, or an island's host in a document the objects build. Layout, paint, hit test, scroll, taps, holds, a bound
 * slider, looks on LumiLang's own clock and, under LUMILANG_TREE_REFR, the dirty areas, bands and flushes are this part's.
 * Kinds: row, col, box, spacer, label, button, image, slider, shapes, bar, line, polygon, arc.
 * This file: the switches, constants, record, tree state and the sections in order (owners: research/lv-obj-poc/r3/README.md). */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* LUMILANG_TREE, whether the record path is built, is decided in lumilang.c ahead of every part, as the seams to it read it. */
#ifndef LUMILANG_TREE_REFR
#define LUMILANG_TREE_REFR 1   /* LumiLang owns the refresh of a record screen: its invalid areas, bands and flushes */
#endif

#ifndef LUMILANG_TREE_MODE
/* What picks records: 0 nothing; 1 an `id` that begins `tree` (the POC's switch); 2 that, and a document the cover
 * table covers whole; 3 that, and a covered subtree as an island under its host object. */
#define LUMILANG_TREE_MODE 3
#endif

#if LUMILANG_TREE
#include "lumilang_dump.h"   /* the record dump hook */

#define TREE_NONE 0xFFFFu
#define TREE_MAX 32767u             /* one tree's records, which `press` and `scroller` index in an int16; a build past it is refused, logged and counted */
#define TREE_INV_MAX 32u            /* LV_INV_BUF_SIZE: the dirty areas kept between two refreshes */
#define TREE_LOOK_ENTRIES 16u       /* a record's `while` entries, the schema's maxItems, plus its native looks */
#define TREE_LOOK_SETS 32u
#define TREE_HOLD_MS 400            /* LV_INDEV_DEF_LONG_PRESS_TIME: a hold fires at this */
enum { TK_BOX, TK_ROW, TK_COL, TK_SPACER, TK_LABEL, TK_BUTTON, TK_IMAGE, TK_SLIDER, TK_SHAPES, TK_BAR, TK_LINE, TK_POLYGON, TK_ARC };   /* shapes: line, polygon, arc */
enum { TF_SCROLL_X = 1, TF_SCROLL_Y = 2, TF_TAP = 4, TF_DYN = 8, TF_GROW = 16, TF_WRAP = 32, TF_HIDDEN = 64, TF_HOLD = 128 };
enum { TST_PRESSED = 1, TST_DISABLED = 2, TST_CHECKED = 4, TST_OWN_COLOR = 8 };   /* a record's own states; OWN_COLOR: it states a `color` */
enum { TST_FOCUSED = 16, TST_EDITED = 32, TST_DRAGGING = 64, TST_SCROLLED = 128 };   /* the keypad's focus is on it, its value is being edited, a drag has it or the record it is in (input sets these, looks read them through tree_state_set), a scroll of it is under way */
/* A size as stated: px >= 0, else one of these, or TS_PCT - percent */
#define TS_HUG (-1)
#define TS_FILL (-2)
#define TS_PCT (-1000)

/* One drawn node: 76 B on a 32-bit target, text, icon and looks outside it. */
typedef struct {
    uint16_t node, scope;              /* the document node and the scope it is read in */
    uint16_t parent, first, next;      /* record indexes; TREE_NONE: none */
    uint8_t kind, flags, justify, align;
    int16_t w_spec, h_spec;            /* TS_* or px */
    int16_t min_w, min_h, max_w, max_h;   /* a floor and a ceiling on a worked-out size; 0 and INT16_MAX unstated */
    int16_t x, y, w, h;                /* the box on the screen, scroll applied */
    int16_t pad[4], gap;               /* top, right, bottom, left */
    int16_t scroll, extent;            /* a scroller's offset along its axis and its content's length */
    int16_t radius;
    lv_color_t bg, color;
    lv_opa_t bg_opa;
    uint8_t grow;                      /* a flex weight along the parent's flow; 0 none */
    uint8_t state;                     /* TST_* */
    uint16_t font;                     /* a role's vocabulary id; 0: the parent's */
    uint16_t look;                     /* 1 + the record's look block; 0 none */
    int16_t value;                     /* a slider's value in steps from min */
    char *text;                        /* lumilang_malloc'd; a label's or a button's */
    const lv_image_dsc_t *pic;
    /* layout: */
    uint16_t lay;                      /* 1 + the record's layout block (`at`, a percent's hundredths); 0 none */
    /* input: */
    uint8_t press_kind;                /* TIN_*: what its press does beyond a tap or a hold */
    uint8_t zone;                      /* 1 + its grab block (a hit shape, 3D items, a stated pad); 0 none */
    /* paint: */
    uint16_t paint;                    /* 1 + the record's paint block (a border's colour, a ramp, a fill); 0 none */
} tree_node_t;

#define TREE_KINDS_TYPES
#include "lumilang_tree_kinds.inc"      /* its types, which the tree's state holds */
#undef TREE_KINDS_TYPES
#define TREE_LOOKS_TYPES
#include "lumilang_tree_looks.inc"      /* its types, which the tree's state holds */
#undef TREE_LOOKS_TYPES
#define TREE_SHAPES_TYPES
#include "lumilang_tree_shapes.inc"     /* its types, which the tree's state holds */
#undef TREE_SHAPES_TYPES

typedef struct tree_s {
    tree_node_t *n;
    uint16_t count, cap;
    lv_obj_t *root;                    /* the one object: the screen, or an island's host */
    const lv_font_t *font;             /* the root's text font and colour, which every record inherits */
    lv_color_t color;
    int16_t press, scroller;           /* the record pressed and the scroller a drag moves; -1 none */
    lv_point_t down, last;
    uint32_t down_ms;
    int16_t theme_gap;                 /* the gap a container states none of: the theme's, from the look the object path's containers keep */
    bool dragging, held;               /* held: the hold fired on this press */
    tlook_t **look;                    /* the look blocks, by tree_node_t.look - 1 */
    uint16_t n_look, cap_look;
    lv_timer_t *timer;                 /* the looks' heartbeat, and under LUMILANG_TREE_REFR the refresh */
    lv_area_t *inv, *sync;             /* TREE_INV_MAX each, one block held while this tree owns the refresh (tree_refr_own): the dirty areas of the next refresh, and what the last one drew, owed to the other buffer of a double-buffered full or direct display */
    uint16_t n_inv, n_sync;
    bool refr_owned;                   /* LVGL's refresh timer is deleted: this file refreshes the display */
    uint32_t refreshes, bands, px;     /* what the owned refresh drew, for a measurement */
    /* island: */
    struct tree_s *next;               /* the trees alive, the newest first */
    const luminode_doc_t *doc;            /* the document its records read; its entry points wait until that is the one held */
    lv_obj_t *host;                    /* an island's host, an object the object path built; NULL: a whole document */
    lv_area_t host_at;                 /* the host's box its records were last laid in */
    lumilang_icon_t *icons;               /* the icons its images hold, grown as they come */
    uint16_t n_icons, cap_icons;
    uint8_t entered;                   /* the entry points running on it; freed meanwhile, it goes when the last leaves */
    bool dead;
    bool cut;                          /* an island's label its parent cuts was counted */
    lv_opa_t host_opa;                 /* an island's host's opacity with its ancestors', as it was drawn last; LVGL fades an object's own draws by it, records here */
    /* layout: */
    struct tree_lay *lay;              /* the layout blocks, by tree_node_t.lay - 1 */
    uint16_t n_lay, cap_lay;
    /* kinds: */
    tree_kinds_t kinds;                /* the hosted groups and the bars' and sliders' readings */
    /* looks: */
    bool fades;                        /* a record states an `opacity` or a look names one: tlook_fade() walks the ancestors */
    bool tl_running;                   /* a document look moved on the last pass */
    uint8_t n_swap;                    /* how many of `swap` are on */
    tswap_t swap[TREE_LOOK_SWAPS];     /* the picked texts fading through */
    /* input: */
    struct tree_grab_s **grab;         /* the grab blocks, by tree_node_t.zone - 1 */
    uint16_t n_grab, cap_grab;
    /* paint: */
    struct tree_paint *paint;          /* the paint blocks, by tree_node_t.paint - 1 */
    uint16_t n_paint, cap_paint;
    /* shapes: */
    tree_shapes_t shapes;              /* the repeat instances runs of records were built in */
    /* compose: */
    struct tree_copy *copy;            /* the `cache` records and their surfaces in the cache's store, in record order */
    uint16_t copy_count, copy_room;
    uint16_t *clip;                    /* the records whose classes state `clip`, in record order */
    uint16_t clip_count, clip_room;
    struct tree_shadow *shadow;        /* the records whose classes state a shadow key, in record order */
    uint16_t shadow_count, shadow_room;
} tree_t;

/* The tree every section reads and writes as `s_tree`: the one an entry point entered (tree_enter), else the empty one. */
static tree_t s_tree_none = { .press = -1, .scroller = -1 };
static tree_t *s_tree_now = &s_tree_none;
#define s_tree (*s_tree_now)

static bool tree_active(void) { return s_tree.n != NULL; }

static tree_t *s_tree_list;                        /* the trees alive, the newest first */

/* Whether a tree's entry points may run: alive, and the document its records read is the one held. */
static bool tree_live(const tree_t *tree) { return !tree->dead && tree->n && tree->doc == s_doc_owned; }

/* `tree` becomes `s_tree` until tree_leave(); what was `s_tree` is handed back for it. */
static tree_t *tree_enter(tree_t *tree)
{
    tree_t *was = s_tree_now;
    tree->entered++;
    s_tree_now = tree;
    return was;
}

/* @cost O(trees) per release; trees = the trees alive */
static void tree_release(tree_t *tree)
{
    for (tree_t **link = &s_tree_list; *link; link = &(*link)->next)
        if (*link == tree) {
            *link = tree->next;
            break;
        }
    if (tree->timer) lv_timer_delete(tree->timer);
    free(tree);
}

/* @cost O(trees) per leave; as tree_release, when the tree was dropped while entered */
static void tree_leave(tree_t *was)
{
    tree_t *tree = s_tree_now;
    s_tree_now = was;
    if (--tree->entered == 0 && tree->dead) tree_release(tree);
}

/* The tree whose records hold `record` entered, else the one entered again: LVGL's animation timer runs a record's
 * sweep or fade outside every tree. */
/* @cost O(trees) per call; trees = the trees alive */
static tree_t *tree_enter_of(const void *record)
{
    tree_t *holder = s_tree_now;
    for (tree_t *tree = s_tree_list; tree; tree = tree->next)
        if (tree->n && (const tree_node_t *) record >= tree->n && (const tree_node_t *) record < tree->n + tree->count) holder = tree;
    return tree_enter(holder);
}

static int32_t tree_slop(void) { return mm_milli_px(2000); }   /* SCROLL_LIMIT_MILLI: the drag threshold main sets on LVGL's pointer */

/* @cost O(depth) per call; depth <= LUMILANG_MAX_DEPTH, the record's ancestors; bounded: scaled_role_v walks the six roles */
static const lv_font_t *tree_font(const tree_node_t *r)
{
    for (; r; r = r->parent == TREE_NONE ? NULL : &s_tree.n[r->parent])
        if (r->font) return font_role_v(scaled_role_v(r->font));
    return s_tree.font;
}

static int16_t tree_size_spec(lumiv_t v, int16_t dflt)
{
    if (!lumiv_ok(v)) return dflt;
    if (lumiv_is_str(v) && lumiv_vocab(v) == LUMIVV_FILL) return TS_FILL;
    if (lumiv_is_str(v) && lumiv_vocab(v) == LUMIVV_HUG) return TS_HUG;
    if (lumiv_is_str(v) && lumiv_vocab(v) == LUMIVV_PCT) return (int16_t) (TS_PCT - luminode_int(v.d, v.h) / 100);
    int32_t px = size_of(v, 0);
    return (int16_t) (px < 0 ? 0 : px > INT16_MAX ? INT16_MAX : px);
}

/* A key as the object path reads it: a layout key from the node then its classes (P()); padding from the node, else
 * its classes (build_box(), then apply_box_shape() where the node states none); a paint key from the classes alone
 * (class_paint_key(): a paint key on the node itself is not read). */
/* @cost O(classes) per key; classes <= 8, the node's class names */
static lumiv_t tree_key(ctx_t *c, lumiv_t node, int key)
{
    if (class_key_index(key) >= 0) return P(c, node, key);
    lumiv_t value = key == LUMIK_PADDING ? P(c, node, key) : lumiv_none();
    return lumiv_ok(value) ? value : class_paint_key(c, node, key);
}

/* @cost O(classes) per key; as tree_key */
static int16_t tree_length(ctx_t *c, lumiv_t node, int key)
{
    lumiv_t v = tree_key(c, node, key);
    return lumiv_ok(v) ? (int16_t) length_of(c, v, key, "node", 0) : 0;
}

static uint8_t tree_place(lumiv_t v, uint8_t dflt)
{
    return lumiv_ok(v) ? (uint8_t) flex_align(v, (lv_flex_align_t) dflt) : dflt;
}

static int32_t tree_clamp(int32_t low, int32_t v, int32_t high) { return v < low ? low : v > high ? high : v; }

/* One more block of `size` bytes, zeroed, in a list beside the records (`list_address` holds its pointer) that doubles
 * as it fills; NULL with no memory for it, the list as it was. */
static void *tree_block_add(void *list_address, uint16_t *count, uint16_t *capacity, size_t size)
{
    void *list;
    memcpy(&list, list_address, sizeof list);
    if (*count == *capacity) {
        uint16_t room = (uint16_t) (*capacity ? *capacity * 2u : 8u);
        void *more = lumilang_realloc(list, size * room);
        if (!more) return NULL;
        list = more;
        memcpy(list_address, &list, sizeof list);
        *capacity = room;
    }
    void *block = (char *) list + size * (*count)++;
    memset(block, 0, size);
    return block;
}

#define TREE_VALUES_COVER
#include "lumilang_tree_values.inc"     /* the forms of `on` and `when` the cover takes, the placeholder */
#undef TREE_VALUES_COVER
#define TREE_COMPOSE_SEAMS
#include "lumilang_tree_compose.inc"    /* what the other record parts call */
#undef TREE_COMPOSE_SEAMS
#include "lumilang_tree_island_cover.inc"
#include "lumilang_tree_paint_read.inc"
#include "lumilang_tree_read.inc"
#include "lumilang_tree_layout_read.inc"
#include "lumilang_tree_build.inc"
#include "lumilang_tree_layout.inc"
#define TREE_REFRESH_AREAS
#include "lumilang_tree_refresh.inc"    /* the invalid areas */
#undef TREE_REFRESH_AREAS
#include "lumilang_tree_kinds.inc"
#define TREE_FOCUS_STATE
#include "lumilang_tree_focus.inc"      /* the focused record and its ring */
#undef TREE_FOCUS_STATE
#include "lumilang_tree_paint.inc"
#include "lumilang_tree_shapes.inc"
#include "lumilang_tree_looks.inc"
#include "lumilang_tree_refresh.inc"    /* the band loop, the flush and the heartbeat */
#include "lumilang_tree_values.inc"     /* a record's id, a tap's or a hold's `set` and report */
#include "lumilang_tree_compose.inc"    /* a `cache` record's copy in the cache's store */
#include "lumilang_tree_input.inc"
#include "lumilang_tree_focus.inc"      /* the stops, a key's act and edit mode */
#include "lumilang_tree_island.inc"
#include "lumilang_tree_dump.inc"
#include "lumilang_tree_document.inc"

#else
static lv_obj_t *tree_or_objects(ctx_t *c, lv_obj_t *parent, lumiv_t doc, lumiv_t root, bool record)
{
    (void) c; (void) parent; (void) doc; (void) root; (void) record;
    return NULL;
}
static void tree_patch(lumiv_t state) { (void) state; }
static void tree_free(void) {}
static bool tree_island(ctx_t *c, lv_obj_t *host, lumiv_t node, flow_t flow)
{
    (void) c; (void) host; (void) node; (void) flow;
    return false;
}
void lumilang_tree_mode_debug(int mode) { (void) mode; }
void lumilang_tree_report_debug(FILE *out) { (void) out; }
bool lumilang_tree_find_debug(const char *id, size_t len, lv_area_t *box)
{
    (void) id; (void) len; (void) box;
    return false;
}
bool lumilang_tree_press_debug(const char *id, size_t len, bool down)
{
    (void) id; (void) len; (void) down;
    return false;
}
static void tree_eased(uint16_t binding, uint16_t scope) { (void) binding; (void) scope; }
/* focus: no record is a stop */
typedef struct tree_s tree_t;
typedef struct { lv_obj_t *obj; tree_t *tree; uint16_t record; } focus_stop_t;
static focus_stop_t tree_focus_none(void) { return (focus_stop_t) { NULL, NULL, 0 }; }
static uint32_t tree_focus_count(void) { return 0; }
static focus_stop_t tree_focus_at(uint32_t index) { (void) index; return tree_focus_none(); }
static focus_stop_t tree_focus_focused(void) { return tree_focus_none(); }
static lv_obj_t *tree_focus_root(focus_stop_t stop) { (void) stop; return NULL; }
static lv_obj_t *tree_focus_host(focus_stop_t stop) { (void) stop; return NULL; }
static bool tree_focus_plain(focus_stop_t stop) { (void) stop; return false; }
static int tree_focus_path(focus_stop_t stop, uint16_t *out, int room) { (void) stop; (void) out; (void) room; return 0; }
static void tree_focus_coords(focus_stop_t stop, lv_area_t *area) { (void) stop; lv_area_set(area, 0, 0, -1, -1); }
static const char *tree_focus_id(focus_stop_t stop, char *out, size_t cap) { (void) stop; (void) cap; out[0] = '\0'; return out; }
static void tree_focus_take(focus_stop_t stop, bool key) { (void) stop; (void) key; }
static void tree_focus_repaint(void) {}
static void tree_focus_show(focus_stop_t stop) { (void) stop; }
static void tree_focus_screen(lv_obj_t *screen) { (void) screen; }
static void tree_focus_act(focus_stop_t stop) { (void) stop; }
static bool tree_focus_editable(focus_stop_t stop) { (void) stop; return false; }
static int32_t tree_focus_value(focus_stop_t stop) { (void) stop; return 0; }
static void tree_focus_range(focus_stop_t stop, int32_t *min, int32_t *max) { (void) stop; *min = 0; *max = 100; }
static void tree_focus_value_set(focus_stop_t stop, int32_t value) { (void) stop; (void) value; }
static void tree_focus_edited(focus_stop_t stop, bool on) { (void) stop; (void) on; }
static void tree_focus_commit(focus_stop_t stop) { (void) stop; }
#endif
