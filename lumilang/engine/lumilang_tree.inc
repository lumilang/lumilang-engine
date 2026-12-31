#pragma once
/* The records-only build (LUMILANG_RECORDS): a document drawn from LumiLang's own node records, with no lv_obj per node; the
 * one object is the screen, or the container a sheet is drawn into. Layout, paint, hit test, scroll, taps, holds, a
 * bound slider, looks on LumiLang's own clock, the dirty areas, bands and flushes and the display's refresh clock are this
 * part's.
 * Kinds: row, col, box, spacer, label, button, image, slider, shapes, bar, line, polygon, arc, toggle, input.
 * This file: the switches, constants, record, tree state and the sections in order (owners: research/lv-obj-poc/r3/README.md). */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

#include "lumilang_dump.h"   /* the record dump hook */

#define TREE_NONE SURFACE_NO_RECORD
#define TREE_MAX 32767u             /* one tree's records, which `press` and `scroller` index in an int16; a build past it is refused, logged and counted */
_Static_assert(TREE_MAX == LUMILANG_RECORDS_MAX_NODES, "lumilang_max_nodes() states the records' own ceiling (CAP-1)");
#define TREE_INV_MAX 32u            /* LV_INV_BUF_SIZE: the dirty areas kept between two refreshes */
#define TREE_LOOK_ENTRIES 16u       /* a record's `while` entries, the schema's maxItems, plus its native looks */
#define TREE_LOOK_SETS 32u
#define TREE_LEAF __attribute__((noinline))   /* off tree_draw()'s frame, which recurses a record level each */
#define TREE_HOLD_MS 400            /* LV_INDEV_DEF_LONG_PRESS_TIME: a hold fires at this */
#define LUMILANG_MAX_LAYERS 4          /* a document's layers up at once (SPEC.md section 11); one past is not built, logged */
/* A kind its part leaves out (LUMILANG_SHAPES, LUMILANG_LINES, LUMILANG_SLIDER, LUMILANG_BAR, LUMILANG_ARC, LUMILANG_TOGGLE, LUMILANG_TEXT_INPUT, LUMILANG_IMAGES at 0) is numbered past what tree_node_t.kind
 * holds: no record is one, every test of it is false at compile time, and what only it reaches is not in the image. */
#define KIND_LEFT_OUT 0x100
#define KIND_NUMBER(part, number) ((part) ? (number) : KIND_LEFT_OUT + (number))
enum { TK_BOX, TK_ROW, TK_COL, TK_SPACER, TK_LABEL, TK_BUTTON, TK_IMAGE = KIND_NUMBER(LUMILANG_IMAGES, 6), TK_SLIDER = KIND_NUMBER(LUMILANG_SLIDER, 7),
       TK_SHAPES = KIND_NUMBER(LUMILANG_SHAPES, 8), TK_BAR = KIND_NUMBER(LUMILANG_BAR, 9), TK_LINE = KIND_NUMBER(LUMILANG_LINES, 10),
       TK_POLYGON = KIND_NUMBER(LUMILANG_LINES, 11), TK_ARC = KIND_NUMBER(LUMILANG_ARC, 12), TK_TOGGLE = KIND_NUMBER(LUMILANG_TOGGLE, 13),
       TK_INPUT = KIND_NUMBER(LUMILANG_TEXT_INPUT, 14), TK_REPEAT = 15 };   /* shapes: line, polygon, arc; controls: toggle, input; repeat: a `repeat` outside a group (lane C) */
#define KINDS_LEFT_OUT (!(LUMILANG_IMAGES && LUMILANG_SLIDER && LUMILANG_BAR && LUMILANG_ARC && LUMILANG_TOGGLE && LUMILANG_SHAPES && LUMILANG_LINES && LUMILANG_TEXT_INPUT))   /* some kind is left out */
#if KINDS_LEFT_OUT
#define KIND_BIT(kind) ((unsigned) (kind) >> 8 ? 0u : 1u << ((kind) & 31))   /* a kind's bit in a set of kinds; a kind left out has none */
#pragma GCC diagnostic ignored "-Wtype-limits"       /* a test of a kind left out is always false: that is the mechanism */
#pragma GCC diagnostic ignored "-Wunused-function"   /* and what only it called is unused */
#pragma GCC diagnostic ignored "-Wswitch-outside-range"   /* and a case of it is never taken */
#else
#define KIND_BIT(kind) (1u << (kind))
#endif
/* Without the scroll part (LUMILANG_SCROLL) TF_SCROLL_X and TF_SCROLL_Y are 0, so what reads them drops out, and their
 * bit marks a node that asks to scroll, whose document tree_read() refuses; with it TF_SCROLL_LEFT_OUT is 0. */
enum { TF_SCROLL_X = LUMILANG_SCROLL ? 1 : 0, TF_SCROLL_Y = LUMILANG_SCROLL ? 2 : 0, TF_SCROLL_LEFT_OUT = LUMILANG_SCROLL ? 0 : 1, TF_TAP = 4, TF_DYN = 8, TF_GROW = 16, TF_WRAP = 32, TF_HIDDEN = 64, TF_HOLD = 128 };
enum { TREE_FADES = 1, TREE_SCALES = 2 };   /* tree_t.fades */
enum { TREE_BOX_PAINT = 1, TREE_BIND_IGNORED = 2, TREE_STRIP_CLAIM = 4, TREE_REVEALS = 8, TREE_TRANSITIONS = 16 };   /* tree_t.marks: what the walk before the build found in the document (tree_walk_document()) */
/* On tree_node_t.bound, above the TREE_BOUND rows: a record whose node was hidden when the build came to it and has
 * not shown since holds its node, its links and `hidden` and nothing else (tree_add); it is read, and its children
 * are added, when it first shows (tree_show), as the object path builds a hidden node at its first show. REFUSED: that
 * first show was turned back (a limit, a layout the records do not lay out); shown again, the patch fails at once. */
#define TREE_UNBUILT 0x4000u
#define TREE_SHOW_REFUSED 0x2000u
/* motion: on tree_node_t.bound too: a flow started while the record's subtree was built. The object path never parks
 * such a part when its own `hidden` hides it (gate_park(): PARK_OK needs a build that started no animation): it is torn
 * down and built again at its next show, so its flows stop and start over (tree_flows_gate()). */
#define TREE_RUNS 0x1000u
/* On tree_node_t.bound too: a row of a list in place past its array's end, hidden and kept for the array to grow back
 * into (tree_rows_fit()), as a list realised as it scrolls parks its slots past its window. */
#define TREE_ROW_PARKED 0x0020u
/* On tree_node_t.bound too: a container whose rows an `each` adds (tree_add_rows()), the one record a patch asks how
 * its rows moved (tree_rows_fit()). */
#define TREE_LIST (LUMILANG_LISTS ? 0x0010u : 0u)   /* no list without the lists part (LUMILANG_LISTS) */
/* On tree_node_t.bound as well: what else of the record its reader found to read the state, which a patch reads again:
 * its `hidden`, its text, its `disabled` or `checked`. */
#define TREE_READS_HIDDEN 0x0800u
#define TREE_READS_TEXT 0x0400u
#define TREE_READS_STATES 0x0200u
/* On tree_node_t.bound: a value its build read (its `hidden`, its read, its looks' binds) read a component param,
 * directly or through an expression (s_param_read): the record differs between instances of its definition by more
 * than its state and place. Without it, every value it holds is its definition's alone. A part first shown after the
 * build may carry it without reading one: the patch that shows it does not clear apart from its read. */
#define TREE_READS_PARAM 0x0040u
/* On tree_node_t.bound: its `class` pick moves in place (tree_picks_read()), with a box key too or with paint alone. */
#define TREE_PICK_RESHAPE 0x0100u
#define TREE_PICK_PAINT 0x0080u
#define TREE_IMAGE_CAPTION 0x10u   /* tree_node_t.press_kind, above the TIN_* bits: an image's slot holds its caption, its `alt`, not a picture */
/* On tree_node_t.press_kind, above the TIN_* bits: the record stands for a node whose `type` no kind answers to, the
 * red 24 px card build_placeholder() makes: it reads its node's `hidden` and nothing else, has no children and answers
 * no press, which goes to what lies under it. */
#define TREE_PLACEHOLDER 0x80u
/* On tree_node_t.press_kind too: the record showed in this patch and never drew where it stands, which a hidden record
 * is not laid out to; tree_relayout() repaints what it paints once laid out, and clears it. */
#define TREE_JUST_SHOWN 0x40u
/* On tree_node_t.justify, above its ALIGN_* place: a scroller's slot holds its offset across (tree_scroll_down());
 * a flow's placement masks it (tree_place_track()). */
#define TREE_SLOT_ACROSS 0x80u
/* LUMILANG_OVERSCROLL 0 leaves out `overscroll: bounce`: every scroller clamps at its ends and stops at the lift. @req UI-198 */
#ifndef LUMILANG_OVERSCROLL
#define LUMILANG_OVERSCROLL 1
#endif
#if !LUMILANG_SCROLL
#undef LUMILANG_OVERSCROLL
#define LUMILANG_OVERSCROLL 0   /* no scroller to bounce: the scroll part is left out */
#endif
/* On tree_node_t.justify too: a scroller states `overscroll: bounce` (tree_bounces()), or `on.pull` (tree_pulls()). */
#if LUMILANG_OVERSCROLL
#define TREE_OVERSCROLL 0x40u
#define TREE_PULL 0x20u
#else
#define TREE_OVERSCROLL 0u
#define TREE_PULL 0u
#endif
#define TREE_JUSTIFY_FLAGS (TREE_SLOT_ACROSS | TREE_OVERSCROLL | TREE_PULL)
_Static_assert(0x20u > ALIGN_SPACE_BETWEEN, "a place leaves the justify bits above it to the scroller's flags");
/* A size as stated: px >= 0, else one of these, or TS_PCT - a percent in hundredths, so a written fraction needs no
 * layout block (a bound one up to 327 %) */
#define TS_HUG (-1)
#define TS_FILL (-2)
#define TS_PCT (-3)
_Static_assert(TS_PCT - 32700 >= INT16_MIN, "a size spec holds a percent up to 327 % in hundredths");

/* A scroller's offset along one axis and its content's length there. */
LUMILANG_UNPADDED_BEGIN
typedef struct { int16_t scroll, extent; } tree_scroll_t;
LUMILANG_UNPADDED_END

/* One drawn node: 68 B on a 32-bit target (wasm32), 72 B on a 64-bit host, looks and blocks outside it. */
typedef struct {
    uint16_t node, scope;              /* the document node and the scope it is read in */
    uint16_t parent, first, next;      /* record indexes; TREE_NONE: none */
    uint8_t kind, flags, justify, align;
    int16_t w_spec, h_spec;            /* TS_* or px */
    /* a bound that is a percent holds a size spec's code, which tree_limit() reads */
    int16_t min_w, min_h, max_w, max_h;   /* a floor and a ceiling on a worked-out size; 0 and INT16_MAX unstated */
    int16_t x, y, w, h;                /* the box on the screen, scroll applied */
    int16_t padding, gap;              /* every side's; a scroller's lane adds to its right or bottom (record_get_side_padding) */
    uint8_t border;                    /* the border width that applies: `border-width`, or the no-ladder hairline's */
    uint8_t grow;                      /* a flex weight along the parent's flow; 0 none */
    int16_t radius;
    lv_color_t bg, color;
    lv_opa_t bg_opa;
    uint8_t state;                     /* TST_* */
    uint8_t keys;                      /* the key buckets its build and patches read (s_rd_keys): 0 unknown, read again; 1 + the one bucket; TREE_KEYS_SLOT + its slot in tree_t.key_sets; 255 every bucket */
    uint8_t font;                      /* a role's vocabulary id (LUMIVV__COUNT <= 255, luminode.c); 0: the parent's */
    uint16_t look;                     /* 1 + the record's look block; 0 none */
    uint16_t picks;                    /* the branches its `class` took where a value picks one by the state (class_picks()), in the room ahead of the pointers; 0: none does */
    union {                            /* by kind, never two at once */
        char *text;                    /* lumilang_malloc'd: a label's, a button's, an arc's, an image's caption (TREE_IMAGE_CAPTION) */
        const lv_image_dsc_t *picture; /* an image's */
        tree_scroll_t scroller;        /* a box's, a row's or a col's along the axis a drag moves (tree_axis()) */
    } slot;
    /* layout: */
    uint16_t lay;                      /* 1 + the record's layout block (`at`, a percent's hundredths); 0 none */
    /* input: */
    uint8_t press_kind;                /* TIN_*: what its press does beyond a tap or a hold */
    uint8_t zone;                      /* 1 + its grab block (a hit shape, 3D items, a stated pad); 0 none */
    /* paint: */
    uint16_t paint;                    /* 1 + the record's paint block (a border's colour, a ramp, a fill); 0 none */
    /* values: */
    uint16_t bound;                    /* the TREE_BOUND rows the state moves on it, one bit each; TREE_BOUND_HELD, TREE_UNBUILT, TREE_SHOW_REFUSED, TREE_RUNS */
} tree_node_t;
_Static_assert(sizeof(tree_node_t) == (sizeof(void *) == 8 ? 72 : 68), "a record is 68 B on a 32-bit target and 72 B on a 64-bit host (UI-159)");

#define TREE_KINDS_TYPES
#include "lumilang_tree_kinds.inc"      /* its types, which the tree's state holds */
#undef TREE_KINDS_TYPES
#define TREE_LOOKS_TYPES
#include "lumilang_tree_looks.inc"      /* its types, which the tree's state holds */
#undef TREE_LOOKS_TYPES
#define TREE_SHAPES_TYPES
#include "lumilang_tree_shapes.inc"     /* its types, which the tree's state holds */
#undef TREE_SHAPES_TYPES

/* How far the lists a subtree's read adds to had come before it: what a trial read past them goes (tree_trial_cut). */
typedef struct { uint16_t count, lay, readings, icons; } tree_mark_t;

/* How far every list the shown page's show adds to had come before it, in s_tree_marked's order: hidden again, all
 * past these goes (tree_cut). @req UI-15 */
typedef struct {
    union {
        struct { tree_mark_t mark; uint16_t look, paint, grab, hosts, frames, copies, clips, shadows, key_sets; };
        uint16_t count[13];
    };
} tree_page_t;

typedef struct tree_s {
    tree_node_t *n;
    uint16_t count, cap;
    bool layered;                      /* its records draw on the layers, else on the screen */
    uint8_t number;                    /* 1.. among the trees alive, by which a hosted block names it (tree_numbered()); 0 none; in padding */
    uint16_t virt_count;               // namecheck: ok an existing field, read as s_tree.virt_count in four parts; the lists in `virt`
    const lv_font_t *font;             /* the root's text font and colour, which every record inherits */
    lv_color_t color;
    bool eased_at;                     /* layout: a record's `at` reads an eased value, which each frame of its sweep reads again (tree_at_eased()); in the room ahead of `press` */
    bool local;                        /* its document shipped with the host: its text is the panel's own (tree_role_font()) */
    int16_t press, scroller;           /* the record pressed and the scroller a drag moves; -1 none */
    struct { int16_t x, y; } down;     /* the press point, px on the glass: 16 bits a coordinate, room for any screen */
    uint32_t down_ms;
    int16_t theme_gap;                 /* the gap a container states none of: the card's (s_box) */
    bool dragging, held;               /* held: the hold fired on this press */
    tlook_t **look;                    /* the look blocks, by tree_node_t.look - 1 */
    uint16_t n_look, cap_look;
    lv_timer_t *timer;                 /* the looks' heartbeat */
    lv_area_t *sync;                   /* held while this tree owns the refresh (tree_refr_own), from its first use: what the last refresh drew, owed to the other buffer of a double-buffered direct display (tree_sync_room) */
    uint8_t n_sync, cap_sync;          /* <= TREE_INV_MAX; the areas it has room for */
    /* trees: */
    struct tree_s *next;               /* the trees alive, the newest first */
    const luminode_doc_t *doc;            /* the document its records read; its entry points wait until that is the one held */
    lumilang_icon_t *icons;               /* the icons its images hold, grown as they come */
    uint16_t n_icons, cap_icons;
    image_block_t **blocks;            /* the inline pictures its images hold, grown as they come */
    uint16_t n_blocks, cap_blocks;
    uint8_t entered;                   /* the entry points running on it; freed meanwhile, it goes when the last leaves */
    bool dead;
    bool refr_owned;                   /* this tree refreshes the display: its callback is on the display's refresh start (tree_refr_own) */
    bool unbuilt;                      /* its build left a part unread (TREE_UNBUILT): its lists grow when that part first shows */
    tree_page_t page_mark;             /* how far its lists had come before `page` showed */
    uint16_t fill_from;                /* paint: the lowest record under the root holding a fill when tree_fill_scan() looked; 0 not yet; in the room ahead of `lay` */
    /* layout: */
    struct tree_lay *lay;              /* the layout blocks, by tree_node_t.lay - 1 */
    uint16_t n_lay, cap_lay;
    /* kinds: */
    tree_kinds_t kinds;                /* the hosted groups and the bars' and sliders' readings */
    /* looks: */
    uint8_t fades;                     /* TREE_FADES: a record states an `opacity` or a look names one, tlook_fade() walks the ancestors; TREE_SCALES: a look names a box's `scale` as well, tree_draw() asks for a layer */
    bool tl_running;                   /* a document look moved on the last pass */
    uint8_t n_swap;                    /* how many of `swap` are on */
    uint8_t marks;                     /* paint: TREE_BOX_PAINT, a class of its document paints a box under a picture, a line or a polygon (tree_painted()); input: TREE_BIND_IGNORED, a node states a `bind` its kind ignores (tree_drag_read()), TREE_STRIP_CLAIM, a `touch-action` (tree_claim_read()); looks: TREE_REVEALS, a node's `motion` is a reveal (tlook_collect()), TREE_TRANSITIONS, a node or a class states `transition-property` (tlook_transition()) */
    tswap_t *swap;                     /* TREE_LOOK_SWAPS slots for the picked texts fading through, from the first fade (tlook_swap_start); NULL before it */
    /* input: */
    struct tree_grab_s **grab;         /* the grab blocks, by tree_node_t.zone - 1 */
    uint16_t n_grab, cap_grab;
    int16_t page_shift;                /* px the screen's root is laid out to the side of its room (lumilang_screen_shift()) */
    uint16_t page;                     /* 1 + the page its last show read, which goes when it hides; 0 none. A show outside its records, or a list grown outside a show, ends it */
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
    /* patch: */
    uint32_t *key_sets;                /* the key buckets of each record that reads several, at its tree_node_t.keys - TREE_KEYS_SLOT */
    uint16_t key_set_count, key_set_room;
    /* lists: */
    struct tree_virt *virt;            /* its lists realised as they scroll (tree_virt_add()), in record order */
} tree_t;
_Static_assert(offsetof(tree_t, virt_count) == offsetof(tree_t, number) + 1, "a tree's number lies in the room after layered");

/* The tree every section reads and writes as `s_tree`: the one an entry point entered (tree_enter), else the empty one.
 * All zero and const, in flash: a write to it faults, and tree_enter() counts no entry on it. Its press and scroller of
 * 0 are never read, as only a tree with records is pressed or dragged. */
static const tree_t s_tree_none;

/* Where the counts a page's mark holds lie in a tree, in tree_page_t's order. */
static const uint16_t s_tree_marked[] = { offsetof(tree_t, count), offsetof(tree_t, n_lay), offsetof(tree_t, kinds.readings), offsetof(tree_t, n_icons),
                                          offsetof(tree_t, n_look), offsetof(tree_t, n_paint), offsetof(tree_t, n_grab),
                                          offsetof(tree_t, kinds.count), offsetof(tree_t, shapes.frames), offsetof(tree_t, copy_count),
                                          offsetof(tree_t, clip_count), offsetof(tree_t, shadow_count),
                                          offsetof(tree_t, key_set_count) };
_Static_assert(sizeof s_tree_marked / sizeof s_tree_marked[0] == sizeof ((tree_page_t *) 0)->count / sizeof(uint16_t), "a mark holds every count");
static tree_t *s_tree_now = (tree_t *) &s_tree_none;
#define s_tree (*s_tree_now)

static bool tree_active(void) { return s_tree.n != NULL; }

/* A record's fields outside its header are read and written through these alone, so where one sits changes in one
 * place; macros, so each read compiles to one load. @req UI-159 */
#define record_get_justify(record) ((record)->justify)
#define record_set_justify(record, value) ((record)->justify = (value))
#define record_get_align(record) ((record)->align)
#define record_set_align(record, value) ((record)->align = (value))
#define record_get_min_width(record) tree_limit((record), true, false)
#define record_set_min_width(record, value) ((record)->min_w = (value))
#define record_get_min_height(record) tree_limit((record), false, false)
#define record_set_min_height(record, value) ((record)->min_h = (value))
#define record_get_max_width(record) tree_limit((record), true, true)
#define record_set_max_width(record, value) ((record)->max_w = (value))
#define record_get_max_height(record) tree_limit((record), false, true)
#define record_set_max_height(record, value) ((record)->max_h = (value))
/* The scrollbar lane apply_scroll() adds to a scroller's padding (2.5 mm at the panel's dpi): right for y, bottom for x. */
static int16_t s_scroll_lane;
#define record_lane_flag(side) ((side) == 1 ? TF_SCROLL_Y : (side) == 2 ? TF_SCROLL_X : 0)
#define record_get_padding(record) ((record)->padding)   /* no lane: only where the kind cannot scroll (tree_spacing) */
#define record_get_side_padding(record, side) (record_get_padding(record) + (((record)->flags & record_lane_flag(side)) ? s_scroll_lane : 0))
#define record_set_padding(record, value) ((record)->padding = (value))
#define record_get_gap(record) ((record)->gap)
#define record_set_gap(record, value) ((record)->gap = (value))
#define record_get_scroll(record) ((record)->slot.scroller.scroll)
#define record_set_scroll(record, value) ((record)->slot.scroller.scroll = (value))
#define record_get_extent(record) ((record)->slot.scroller.extent)
#define record_set_extent(record, value) ((record)->slot.scroller.extent = (value))
#define record_get_radius(record) ((record)->radius)
#define record_set_radius(record, value) ((record)->radius = (value))
#define record_get_background(record) ((record)->bg)
#define record_set_background(record, value) ((record)->bg = (value))
#define record_get_color(record) ((record)->color)
#define record_set_color(record, value) ((record)->color = (value))
#define record_get_background_opacity(record) ((record)->bg_opa)
#define record_set_background_opacity(record, value) ((record)->bg_opa = (value))
#define record_get_border(record) ((record)->border)
#define record_set_border(record, value) ((record)->border = (value))
#define record_get_grow(record) ((record)->grow)
#define record_set_grow(record, value) ((record)->grow = (value))
#define TREE_KEYS_SLOT 32u
static inline uint32_t record_get_keys(const tree_node_t *record)
{
    if (record->keys == UINT8_MAX) return LUMIP_KEYS_ALL;
    return record->keys < TREE_KEYS_SLOT ? (1u << record->keys) >> 1 : s_tree.key_sets[record->keys - TREE_KEYS_SLOT];
}
#define record_get_font(record) ((record)->font)
#define record_set_font(record, value) ((record)->font = (uint8_t) (value))
#define record_get_look(record) ((record)->look)
#define record_set_look(record, value) ((record)->look = (value))
#define record_get_picks(record) ((record)->picks)
#define record_set_picks(record, value) ((record)->picks = (value))
#define record_get_text(record) ((record)->slot.text)
#define record_scrolls(record) ((record)->flags & (TF_SCROLL_X | TF_SCROLL_Y))   /* a scrolling button's slot is its scroller: no caption */
#define tree_bar_space(record) ((record)->kind == TK_BUTTON ? 0 : LUMILANG_PX(LV_DPX_CALC(LV_DPI_DEF, 7)))   /* the theme's scrollbar pad: a button's object takes none */
#define tree_bar_thick(down) ((down) ? mm_milli_px(1500) : LUMILANG_PX(LV_DPX_CALC(LV_DPI_DEF, 5)))   /* the bar's width: apply_scroll()'s down, the theme's across */
#define record_set_text(record, value) ((record)->slot.text = (value))
#define record_get_picture(record) ((record)->slot.picture)
#define record_set_picture(record, value) ((record)->slot.picture = (value))
#define record_get_layout(record) ((record)->lay)
#define record_set_layout(record, value) ((record)->lay = (value))
#define record_get_press_kind(record) ((record)->press_kind)
#define record_set_press_kind(record, value) ((record)->press_kind = (value))
#define record_get_zone(record) ((record)->zone)
#define record_set_zone(record, value) ((record)->zone = (value))
#define record_get_paint(record) ((record)->paint)
#define record_set_paint(record, value) ((record)->paint = (value))

/* Whether the record's node has been read into it: not one that began hidden and has not shown yet (TREE_UNBUILT). */
static bool tree_built(const tree_node_t *r) { return !(r->bound & TREE_UNBUILT); }

/* The record after `at` in the order the tree is drawn and dumped in: its first child (unless `into` is false), else the
 * next of its parent's children, else that of the nearest record above with one; TREE_NONE past the last. A build adds records in this
 * order; a part that first shows later has its records at the array's end (tree_show), in their place by these links. */
/* @cost O(depth) per step; depth <= LUMILANG_MAX_DEPTH, the climb from a last child */
static uint16_t tree_step(uint16_t at, bool into)
{
    if (into && s_tree.n[at].first != TREE_NONE) return s_tree.n[at].first;
    for (; at != TREE_NONE; at = s_tree.n[at].parent)
        if (s_tree.n[at].next != TREE_NONE) return s_tree.n[at].next;
    return TREE_NONE;
}

/* @cost O(depth) per step; as tree_step */
static uint16_t tree_after(uint16_t at) { return tree_step(at, true); }

/* layers: a layer that is up is a scrim beside the document's root (no parent; the root is the first record and the
 * scrims follow it by `next`, in the document's order), its sheet the scrim's one child, the layer's root under that. */
static bool tree_scrim(const tree_node_t *r) { return LUMILANG_DOC_LAYERS && r->parent == TREE_NONE && r != s_tree.n; }
static bool tree_sheet(const tree_node_t *r) { return r->parent != TREE_NONE && tree_scrim(&s_tree.n[r->parent]); }

/* layers: the record a press starts from: the topmost layer's scrim, the root with none up. A layer is modal (SPEC.md
 * section 11, Layers): nothing under it hears a finger or a key while it is up. */
/* @cost O(layers) per call; layers <= LUMILANG_MAX_LAYERS */
static uint16_t tree_modal(void)
{
    if (!LUMILANG_DOC_LAYERS) return 0;
    uint16_t top = 0;
    while (s_tree.n[top].next != TREE_NONE) top = s_tree.n[top].next;
    return top;
}

/* layers: whether the keys reach record `at`: with a layer up only what lies in the topmost one's sheet. */
/* @cost O(depth + layers) per call; depth <= LUMILANG_MAX_DEPTH, as tree_modal */
static bool tree_reached(uint16_t at)
{
    uint16_t modal = tree_modal();
    if (!modal) return true;
    int depth = 0;
    for (; s_tree.n[at].parent != TREE_NONE; at = s_tree.n[at].parent) depth++;
    return at == modal && depth > 1;
}

static tree_t *s_tree_list;                        /* the trees alive, the newest first */

/* A trial is under way (tree_add): a node hidden at the build and all under it are read only for what can refuse the
 * document by name (a bound size, a picture, a bar's value, a grid) and for what the layout checks read (sizes,
 * places); no text, paint, press, look, hosted group, line or copy is made. */
static bool s_tree_trial;

/* The trial to close (tree_trial_close): 1 + its record (0: none), the record's flags before it, how far the lists it
 * adds to had come (all past these goes when it closes), and the records it read and let go of already, which count
 * against TREE_MAX as if held. */
static struct { uint16_t record, frames, dropped; uint8_t flags; tree_mark_t mark; } s_tree_tried;
/* The widget levels open in tree_add(), an instance and a repeat one each, and the most a build reached (the report's depth). @req DEV-21 */
static uint8_t s_tree_depth, s_tree_deepest;
/* The records one build or one later show may read, its hidden subtrees' trials among them: each trial alone is held to
 * the record limit, so without this a document of many hidden subtrees is read for minutes. @req CAP-1 */
#define TREE_READ_MAX (4u * TREE_MAX)
static uint32_t s_tree_read;
static bool s_tree_sized;   /* the build in hand was refused for a size limit: depth, records, records read */

static bool s_tree_showing;   /* a part is being added at its first show: the records, fitted to the build's, grow by a quarter and not by doubling */

/* Whether a tree's entry points may run: alive, and the document its records read is held: the screen's, a sheet's. */
static bool tree_live(const tree_t *tree) { return !tree->dead && tree->n && (tree->doc == s_doc_owned || sheet_holding(tree->doc)); }

/* A layer's tree (the bar, a sheet, an overlay), drawn from the layer table over the screen's. */
static bool tree_contained(const tree_t *tree) { return tree->layered; }

/* The document's tree on the glass, NULL with none: what the surface shows. At most one screen tree is live. */
/* @cost O(trees) per call; trees = the trees alive */
static tree_t *surface_tree(void)
{
    for (tree_t *tree = s_tree_list; tree; tree = tree->next)
        if (!tree->layered && tree_live(tree)) return tree;
    return NULL;
}

/* The tree alive numbered `number`, NULL for 0 or none: a hosted block keeps its tree's number, a byte, not its address. */
/* @cost O(trees) per call; trees = the trees alive, a screen's, the one replacing it and the layers' */
LUMIV_INLINE tree_t *tree_numbered(uint8_t number)
{
    tree_t *tree = s_tree_list;   /* none is numbered 0 */
    while (tree && tree->number != number) tree = tree->next;
    return tree;
}

#if LUMILANG_DENSITY
static void tree_density(bool twice)
{
    if (!density_switch(twice)) return;
    card_values_set();
    s_scroll_lane = (int16_t) (mm_milli_px(1500) + mm_milli_px(1000));
}
#else
#define tree_density(twice) ((void) 0)
#endif

/* `tree` becomes `s_tree` until tree_leave(); what was `s_tree` is handed back for it. */
static tree_t *tree_enter(tree_t *tree)
{
    tree_t *was = s_tree_now;
    if (tree != &s_tree_none) tree->entered++;
    s_tree_now = tree;
    s_layer_entered = tree->layered;
    tree_density(tree->layered);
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
    s_layer_entered = was->layered;
    tree_density(was->layered);
    if (tree != &s_tree_none && --tree->entered == 0 && tree->dead) tree_release(tree);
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

static __attribute__((noinline)) int32_t tree_slop(void) { return mm_milli_px(2000); }   /* SCROLL_LIMIT_MILLI: the drag threshold main sets on LVGL's pointer */

/* The face the entered tree draws a role in: the reader's text size, and the panel's own where the host shipped its document. */
static const lv_font_t *tree_role_font(int voc)
{
    voc = scaled_role_v(voc);
    return font_role_v(LUMILANG_DENSE_TEXT && s_tree.local ? panel_role_v(voc) : voc);
}

/* @cost O(depth) per call; depth <= LUMILANG_MAX_DEPTH, the record's ancestors; bounded: scaled_role_v walks the six roles */
static const lv_font_t *tree_font(const tree_node_t *r)
{
    for (; r; r = r->parent == TREE_NONE ? NULL : &s_tree.n[r->parent])
        if (record_get_font(r)) return tree_role_font(record_get_font(r));
    return s_tree.font;
}

static int16_t tree_size_spec(lumiv_t v, int16_t dflt)
{
    if (!lumiv_ok(v)) return dflt;
    if (lumiv_is_str(v) && lumiv_vocab(v) == LUMIVV_FILL) return TS_FILL;
    if (lumiv_is_str(v) && lumiv_vocab(v) == LUMIVV_HUG) return TS_HUG;
    if (lumiv_is_str(v) && lumiv_vocab(v) == LUMIVV_PCT) return (int16_t) (TS_PCT - luminode_int(v.d, v.h));
    int32_t px = size_of(v, dflt);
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

/* A length as tree_key() finds it, `unstated` where it finds none. */
/* @cost O(classes) per key; as tree_key */
static int16_t tree_length(ctx_t *c, lumiv_t node, int key, int16_t unstated)
{
    lumiv_t v = tree_key(c, node, key);
    return lumiv_ok(v) ? (int16_t) length_of(c, v, key, "node", 0) : unstated;
}

static uint8_t tree_place(lumiv_t v, uint8_t dflt)
{
    return lumiv_ok(v) ? (uint8_t) flex_align(v, (align_t) dflt) : dflt;
}

static int32_t tree_clamp(int32_t low, int32_t v, int32_t high) { return v < low ? low : v > high ? high : v; }

/* controls: the kinds whose `text` is a caption centred on them, a label their object holds (build_text()): a button, an arc. */
static bool tree_captioned(uint8_t kind) { return kind == TK_BUTTON || kind == TK_ARC; }

/* Whether the record's slot holds a text it owns: a label's, a captioned kind's, an image's caption. */
static bool tree_holds_text(const tree_node_t *record) { return record->kind == TK_LABEL || (tree_captioned(record->kind) && !record_scrolls(record)) || (record_get_press_kind(record) & TREE_IMAGE_CAPTION); }

/* The picture an image shows: none while its slot holds its caption. */
static const lv_image_dsc_t *tree_picture_of(const tree_node_t *record) { return (record_get_press_kind(record) & TREE_IMAGE_CAPTION) ? NULL : record_get_picture(record); }

/* An image's caption let go of, its slot then empty. */
static void tree_caption_free(tree_node_t *record)
{
    if (!(record_get_press_kind(record) & TREE_IMAGE_CAPTION)) return;
    free(record_get_text(record));
    record_set_text(record, NULL);
    record_set_press_kind(record, (uint8_t) (record_get_press_kind(record) & ~TREE_IMAGE_CAPTION));
}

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
    if (!s_tree_showing) s_tree.page = 0;   /* grown outside a show: what is past the page's mark is not all its own */
    return block;
}

/* Whether an entry of the tree's inline pictures in [from, to) is `block`: the list holds one entry per image that
 * shows a picture, and images that show the same data share its block (image_inline_held). */
/* @cost O(to - from) per call; <= the tree's inline pictures */
static bool tree_block_in(const image_block_t *block, uint16_t from, uint16_t to)
{
    for (uint16_t at = from; at < to; at++)
        if (s_tree.blocks[at] == block) return true;
    return false;
}

/* The list cut to an entry for each image before record `from` that shows a block, every other block released once. By
 * record, never by place in the list: a patch that lets a picture go moves entries (tree_block_drop). @req SEC-28 */
/* @cost O(from x blocks + blocks x blocks) per call; blocks = the tree's inline pictures */
static void tree_blocks_close(uint16_t from)
{
    uint16_t kept = 0;
    for (uint16_t at = 0; at < from && kept < s_tree.n_blocks; at++) {
        const lv_image_dsc_t *picture = s_tree.n[at].kind == TK_IMAGE ? tree_picture_of(&s_tree.n[at]) : NULL;
        for (uint16_t entry = kept; picture && entry < s_tree.n_blocks; entry++) {
            image_block_t *block = s_tree.blocks[entry];
            if (&block->dsc != picture) continue;
            s_tree.blocks[entry] = s_tree.blocks[kept];
            s_tree.blocks[kept++] = block;
            break;
        }
    }
    for (uint16_t at = kept; at < s_tree.n_blocks; at++) {
        image_block_t *block = s_tree.blocks[at];
        if (!tree_block_in(block, 0, kept) && !tree_block_in(block, (uint16_t) (at + 1u), s_tree.n_blocks)) image_block_release(block);
    }
    s_tree.n_blocks = kept;
}

/* Every link slot of the entered tree's records from `from` on let go of with them, as an object's goes with it
 * (image_slot_free()). */
/* @cost O(slots) per cut; as image_slot_drop */
static void tree_slots_cut(uint16_t from)
{
    for (image_slot_t **at = &s_slots; *at;) {
        image_slot_t *slot = *at;
        if (slot->tree != s_tree_now || slot->record < from) {
            at = &slot->next;
            continue;
        }
        *at = slot->next;
        free(slot);
    }
}

/* ------------------------------------------------------------------------------------------- a list's window -- */

/* A list that scrolls along its items (each_scrolls_along()), as the objects keep one in lumilang_virt_state_t: its rows are
 * `slots` records built once, as many as its window may hold, each bound to the item it shows by its run's frame, linked in
 * the items' order; a slot past the window is hidden. `pitch` (a row's extent along the scroll with the gap) and `row` (without it) are measured
 * once, from the first row as laid out; 0 until then. The view and the window are the dump's (`pub`). @req UI-15 */
typedef struct tree_virt {
    uint16_t record, slots;
    uint16_t said;            /* the items tree_virt_view() last judged against the scroll range */
    uint16_t frame0;          /* slot k's run is frame frame0 + k (tree_row_note(), in build order); item i lives in slot i mod slots */
    int16_t pitch, row;       /* a wrapping list's along its lines: a line's extent down the scroll */
    bool logged;              /* the window's under-fill was named (W58), as virt_clamp() names it once */
    bool wrap;                /* a wrapping row that scrolls down: `ipl` items a line, every item a slot */
    uint8_t ipl;              /* items a line, measured with `pitch`; 1 for any other list */
    lumilang_virt_t pub;
} tree_virt_t;

/* Record `at`'s list window in the entered tree, NULL for a record that is none. */
/* @cost O(LUMILANG_VIRT_MAX) per call; bounded: the entered tree's lists, at most 8 */
static tree_virt_t *tree_virt_of(uint16_t at)
{
    if (!LUMILANG_LISTS) return NULL;   /* the part is left out */
    for (uint16_t list = 0; list < s_tree.virt_count; list++)
        if (s_tree.virt[list].record == at) return &s_tree.virt[list];
    return NULL;
}

/* The run of records list slot `first` holds, its frame (tree_row_note()). */
/* @cost O(frames) per call; frames = the runs noted, <= TREE_MAX */
static tree_frame_t *tree_virt_frame(uint16_t first)
{
    for (uint16_t index = 0; index < s_tree.shapes.frames; index++)
        if (s_tree.shapes.frame[index].first == first && tree_row_item(s_tree.shapes.frame[index].packed) >= 0) return &s_tree.shapes.frame[index];
    return NULL;
}

/* Whether record `at` is a list's row parked, hidden whatever it reads: a row of a list in place past its array's end
 * (TREE_ROW_PARKED), or a slot of a list realised as it scrolls past its window. */
/* @cost O(slots + LUMILANG_VIRT_MAX) per call; slots = the window's, or every item of a wrapping list */
static bool tree_parked(uint16_t at)
{
    if (s_tree.n[at].bound & TREE_ROW_PARKED) return true;
    uint16_t list = s_tree.n[at].parent;
    const tree_virt_t *v = list != TREE_NONE ? tree_virt_of(list) : NULL;
    int slot = 0;
    for (uint16_t row = v ? s_tree.n[list].first : at; row != at; row = s_tree.n[row].next) slot++;
    return v && slot >= v->pub.real_n;
}

#define TREE_VALUES_COVER
#include "lumilang_tree_values.inc"     /* the forms of `on` and `motion` a record reads */
#undef TREE_VALUES_COVER
#define TREE_COMPOSE_SEAMS
#include "lumilang_tree_compose.inc"    /* what the other record parts call */
#undef TREE_COMPOSE_SEAMS
#include "lumilang_tree_island_cover.inc"
#include "lumilang_tree_paint_read.inc"
#include "lumilang_tree_layout_read.inc"
#define TREE_REPEAT_SEAMS
#include "lumilang_tree_repeat.inc"    /* what the layout, paint, hit test and stops ask of a TK_REPEAT */
#undef TREE_REPEAT_SEAMS
#include "lumilang_tree_layout.inc"
#define TREE_REFRESH_AREAS
#include "lumilang_tree_refresh.inc"    /* the invalid areas */
#undef TREE_REFRESH_AREAS
#include "lumilang_tree_kinds.inc"
#include "lumilang_tree_input_zone.inc"   /* after the kinds: a polygon target reads its line */
#define TREE_FOCUS_STATE
#include "lumilang_tree_focus.inc"      /* the focused record and its ring */
#undef TREE_FOCUS_STATE
#include "lumilang_tree_looks.inc"
#include "lumilang_tree_shapes.inc"
#include "lumilang_tree_toggle.inc"     /* a toggle record: its draw, its turn, its slide and ease */
#include "lumilang_tree_field.inc"      /* a text field record and the keyboard over the tree */
#include "lumilang_tree_input_value.inc"   /* a slider record with a `value`, an arc record with a change, under a finger */
#include "lumilang_tree_input_drag.inc"
#include "lumilang_tree_read.inc"
#include "lumilang_tree_input_scroll.inc"
#include "lumilang_tree_paint.inc"
#include "lumilang_tree_repeat.inc"    /* a TK_REPEAT record: its template, its instances by index */
#include "lumilang_tree_refresh.inc"    /* the band loop, the flush and the heartbeat */
#include "lumilang_tree_values.inc"     /* a record's id, a tap's or a hold's `set` and report */
#include "lumilang_tree_compose.inc"    /* a `cache` record's copy in the cache's store */
#include "lumilang_tree_values_bound.inc"   /* the keys a state change reads again, by one table */
#include "lumilang_tree_route.inc"      /* what lumilang_route.inc asks for a routed line with no object */
#include "lumilang_tree_input.inc"
#include "lumilang_tree_build.inc"
#include "lumilang_tree_focus.inc"      /* the stops, a key's act and edit mode */
#include "lumilang_tree_island.inc"
#if LUMILANG_TREE_DUMP
#include "lumilang_tree_dump.inc"
#endif
#include "lumilang_tree_document.inc"

