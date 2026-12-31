#pragma once
/* LumiLang's test and tool seams: counters, a node's internals, the tree dump. Debug and host builds include it; a
 * shipped integration does not need it. @req FMT-12 */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "lumilang.h"
#include "lumilang_dump.h"

#if LUMILANG_DEBUG_HOOKS
/* Called each time a screen has been built; NULL unless a module PANEL_DEBUG_MODULES links sets it. Internal
 * builds only (LUMILANG_DEBUG_HOOKS, beside tools/lumilangdump): a shipped image has neither. @req WEB-22 */
extern void (*lumilang_built_hook)(void);
#endif
#if LUMILANG_TREE_DUMP
/* Records: line `id`'s flow as its dots are drawn, the phase on the LVGL tick (it runs on past loop_ms, which a reader
 * takes modulo) and the loop's period; false for no flowing line of that name. @req UI-36 */
bool lumilang_line_debug_state(const char *id, uint32_t *phase_ms, uint32_t *loop_ms);
#endif
#if LUMILANG_TEST_HOOKS
/* Test-only, records: line `id`'s points as its draw takes them, in its own box, at most `cap` x,y pairs into `xy`;
 * how many it holds, -1 for no line of that name. */
int lumilang_line_debug_points(const char *id, int32_t *xy, int cap);
/* Test-only, records: the point `permille` of the way along line `id` by length, the walk its flow's dots are placed
 * by; false for no flowing line of that name. @req UI-36 */
bool lumilang_line_debug_flow(const char *id, int permille, int32_t *x, int32_t *y);
#endif

/* Test-only: the line point compiles the documents up hold, and of them the compiles of AUTHORED points text `source`
 * (one per document that reads it). plugin/host/render/test_expr_pool_dedup.py reads these (UI-44). */
int lumilang_expr_debug_count(void);
int lumilang_expr_debug_compiles_of(const char *source, unsigned length);
/* Test-only: the keys compiled values read, alive now, every document's (UI-44). */
int lumilang_value_debug_keys_live(void);
/* Test-only: trig results computed rather than recalled, a value's or a shape's turn. */
uint32_t lumilang_value_debug_trig_runs(void);
/* Test and fuzzer seam into the value language (FMT-29): a key's number, or its text in `*text` (`*n` bytes); false
 * when the state lacks it. */
typedef bool (*lumilang_value_debug_key_fn)(const char *key, unsigned len, float *number, const char **text, unsigned *n);
/* What one run reads: its index and count, the clock, its keys by `key` or as numbers in their order (`named`), and
 * which keys are a repeat's index and count (bits, for the index class). */
typedef struct {
    int32_t index, total;
    uint32_t uptime;
    lumilang_value_debug_key_fn key;
    const float *named;
    uint8_t index_keys, total_keys;
} lumilang_value_debug_in_t;
/* What a compile made and its run gave: `status` 0, or 1 empty, 2 refused, 3 no memory; the result's number, a
 * text, an absent key, a key the state lacked; the program's size, keys and their names, whether it reads the clock,
 * is a constant, reads a percent, picks between written texts, and its index class (0 varies, 1 same, 2 linear). */
typedef struct {
    int status;
    float number;
    bool text, absent, missing, ticks, constant, percent, picks;
    unsigned keys, size;
    int index_class;
    const char *key[8];
    char line[161];   /* a template's whole line, 160 bytes */
} lumilang_value_debug_t;
int lumilang_value_debug_eval(const char *src, size_t len, const lumilang_value_debug_in_t *in, lumilang_value_debug_t *out);
/* `src`'s keys as its program reads them, one a line in `out`; 0, or why it did not compile (1 empty, 2 refused, 3 no
 * memory). */
int lumilang_value_debug_keys(const char *src, char *out, size_t cap);

/* Test-only: how many times a shape or an `at` box has been laid out since
 * boot - one per change of its size, never more (UI-50, UI-51). */
uint32_t lumilang_layout_debug_count(void);

/* Test-only: the pool a screen may come to hold, its own blocks and every ease slot sweeping, the same for every
 * document; a load starts with this and LUMILANG_POOL_RESERVE free (CAP-1). @req MEA-8 */
size_t lumilang_pool_debug_load_bytes(void);
/* Test-only: allocations refused where documents live since boot, each refusing its build whole (CAP-6, DEV-24). */
unsigned lumilang_mem_debug_refused(void);

/* Test-only: the bytes this document's names arena was sized for (CAP-5); 0 when it has none. */
size_t lumilang_names_debug_cap(void);

/* Test-only: the compiles the screen's document keeps past its build, one per distinct text (UI-58). */
int lumilang_scope_debug_compiles(void);

/* Test-only, since boot: state keys looked up past the name memo, and point coordinates evaluated (UI-84, UI-59). */
void lumilang_eval_debug_counts(uint32_t *state_reads, uint32_t *point_evals);
/* Test-only, since boot: bound properties and looks a finger's write passed over, and those that, verifying, read
 * anyway would have moved: always 0 (UI-57). Verifying reads every passed-over one. */
void lumilang_keys_debug_counts(uint32_t *skipped, uint32_t *missed);
void lumilang_keys_debug_verify(bool on);
/* Test-only: how many times a node's `class` was resolved. */
uint32_t lumilang_class_debug_count(void);
/* Test-only, since boot: keys a `set` action wrote (a tap's, a swipe's) (CI-35). */
uint32_t lumilang_set_debug_writes(void);
/* Test-only: the local key store's allocations since boot, and its table's slots now (UI-57). */
unsigned lumilang_local_debug_allocations(void);
unsigned lumilang_local_debug_slots(void);
/* Test-only: members compared by lookups by name, a class's among them. */
uint32_t lumilang_class_debug_probes(void);
/* Test-only: compiles compared by lookups in a document's table (UI-44). */
uint32_t lumilang_expr_debug_probes(void);
/* Test-only: numbers parsed from a document or state text (UI-84). */
uint32_t lumilang_eval_debug_parses(void);

/* Read every routed line's anchors now and route again if one moved -
 * what the renderer does before each refresh (LV_EVENT_REFR_START); a
 * test or a harness may ask directly. Returns how many lines are routed.
 * @req UI-37 */
int lumilang_route_refresh(void);
typedef struct {
    const char *id, *side;        /* the element and the side that ran out of room */
    int routes, shortfall_px;
} lumilang_route_short_t;
/* The sides the last routing found too short for the connectors on them
 * (spread evenly and touching there); the count, `out` filled to `cap`. */
int lumilang_route_short(lumilang_route_short_t *out, int cap);

/* Whether the node carries a `drag`: its action is the finger's. @req UI-57 */
bool lumilang_node_is_drag(lv_obj_t *obj);

/* A virtualised `each` container's current state: what lumilang/TREEDUMP.md's
 * "A virtualised container" calls the nine fields, minus `virt` itself
 * (`paged` says the same thing as a bool, since a node either has this
 * struct or does not), as lumilang_tree_scroll_debug() gives its window. @req UI-15 */
typedef struct {
    bool paged;                 /* false: "scroll", true: "page" */
    int  items;                 /* N, the logical count after each.max */
    int  real_first, real_n;    /* the realised window: [real_first, +real_n) */
    int  view_first, view_n;    /* what the viewport actually shows */
    int  margin;                /* items realised either side of the viewport */
    int  offset, offset_max;    /* device pixels for scroll, a page index for page */
} lumilang_virt_t;

/* Records by the document's ids, for the harnesses and the fuzz scripts (lumilang_tree_dump.inc): a shown record's box,
 * false none; a scroller, NULL none; that scroller put at `offset` px held to its content, its last offset returned;
 * the records of the trees alive. */
bool lumilang_tree_find_debug(const char *id, size_t length, lv_area_t *box);
/* An internal tool's hit search (LUMILANG_DEBUG_HOOKS): the screen tree's record a press at (`x`, `y`) goes to and the
 * scroller it would scroll (a dump row's `record`); -1 none, -2 another tree's; presses nothing. @req WEB-22 */
int lumilang_tree_hit_debug(int32_t x, int32_t y, int *scroller);
void *lumilang_tree_scroller_debug(const char *id, size_t length);
void *lumilang_tree_first_scroller_debug(void);
int32_t lumilang_tree_carry_audit_debug(void);
int32_t lumilang_tree_sweep_debug(void *scroller, int32_t to, int32_t *offset);
int32_t lumilang_tree_scroll_debug(void *scroller, int32_t offset, const lumilang_virt_t **window);
uint32_t lumilang_tree_records_debug(void);

/* Which of the six type roles a face is, or "" for one this build did not
 * compile. The tree dump carries it so a contrast floor can be stated per
 * role rather than guessed from a box height. @req UI-11 */
const char *lumilang_font_role(const lv_font_t *f);

/* lumilang_screen_t's fields one at a time, as the harness's flags set them. */
void lumilang_set_dpi(int dpi);
int  lumilang_dpi(void);
void lumilang_set_shape(const char *shape);
const char *lumilang_shape(void);
void lumilang_set_safe_inset(int px);
int  lumilang_safe_inset(void);
void lumilang_set_bar_inset(int px);
int  lumilang_bar_inset(void);
void        lumilang_set_nav(const char *mode);
const char *lumilang_nav(void);
void  lumilang_set_scale(float scale);
float lumilang_scale(void);
void lumilang_set_seed(uint32_t seed);
#if LUMILANG_DENSITY
void lumilang_set_density(int d);
void lumilang_set_layers_twice(bool on);
#endif

/* The renderer's one random source, seeded by lumilang_set_seed(): the picture at tick N the same picture twice. */
uint32_t lumilang_rand(void);
/* Test-only: patches lumilang_values_apply() made, and the keys registered. */
int  lumilang_values_debug(int *n_keys);
/* Shapes a `shapes` group has rasterised since boot: what a cached static layer spares (#1660). */
extern uint32_t lumilang_shapes_drawn;
/* Test-only, since boot: `cache` copies drawn and blitted (UI-94). */
extern uint32_t lumilang_cache_fills, lumilang_cache_blits;
/* Test-only: the PSRAM every `cache` holds now, headers included (UI-94). */
size_t lumilang_cache_debug_bytes(void);
/* Test-only: what the scaled copies of still images hold now, and since boot the draws from a copy, the copies made,
 * let go and refused for want of room (F119), the sources changed again too soon to keep, and the copies over a
 * quarter of the budget (F120) (UI-94). */
typedef struct { uint32_t bytes, hits, misses, dropped, refused, unsteady, oversized; } lumilang_scaled_stats_t;
void lumilang_scaled_stats(lumilang_scaled_stats_t *stats);
/* The pixel meter (LUMILANG_PIXEL_METER, 0 in every board image): pixels a draw rasterised and the calls that wrote them, by kind,
 * beside the area flushed, so overdraw shows where flushed area (screen coverage) does not. One add a call, never a pixel.
 * Kinds, calls, exactness, est_instr and the JSON keys are in lumilang/fuzz/README.md. @req MEA-8 */
#ifndef LUMILANG_PIXEL_METER
#define LUMILANG_PIXEL_METER 0
#endif
#define LUMILANG_PIXEL_METER_VERSION 1
typedef enum {
    LUMILANG_PX_FLAT,     /* an opaque rect LVGL blends whole: a plain box, a border side. Exact */
    LUMILANG_PX_BLEND,    /* a rect LVGL blends with alpha or a gradient. Exact */
    LUMILANG_PX_MASKED,   /* a blend through a mask: a rounded corner, an arc, a line, a shadow edge. The area: an upper bound */
    LUMILANG_PX_KERNEL,   /* LumiLang's per-pixel kernels: a fill's ramp, grain, marks and glow; a shadow. Exact */
    LUMILANG_PX_POLY,     /* polygon and line spans LumiLang's rasteriser writes: shapes, lines, 3D faces. Exact */
    LUMILANG_PX_IMAGE,    /* an image or icon blended, a cached surface blitted. The area drawn */
    LUMILANG_PX_TEXT,     /* a glyph's box: an upper bound */
    LUMILANG_PX_OTHER,    /* a layer composited (an opacity group), any blend no other category names */
    LUMILANG_PX_KINDS
} lumilang_pixel_kind_t;
/* One draw: a refresh that rasterised or flushed anything, a band after band of one `lv_refr` run. */
typedef struct {
    uint64_t px[LUMILANG_PX_KINDS];      /* pixels by lumilang_pixel_kind_t */
    uint64_t calls[LUMILANG_PX_KINDS];   /* calls by lumilang_pixel_kind_t */
    uint64_t raster_px;              /* the sum of px[] */
    uint64_t raster_calls;           /* the sum of calls[] */
    uint64_t flushed_px;             /* the area handed to the display's flush callback */
} lumilang_pixel_meter_draw_t;
/* Little-endian, 8-byte aligned, 4 x 4 + 3 x 152 = 472 B; a field is only ever added at the end, and `version` says so. */
typedef struct {
    uint32_t version;                /* LUMILANG_PIXEL_METER_VERSION */
    uint32_t screen_px;              /* the display's width x height */
    uint32_t draws;                  /* refreshes that drew since the document was built or the meter reset */
    uint32_t reserved;
    lumilang_pixel_meter_draw_t first;     /* the first draw since then: a document's first full draw */
    lumilang_pixel_meter_draw_t last;      /* the latest draw: a patch's redraw, or the last animation frame */
    lumilang_pixel_meter_draw_t total;     /* every draw since then */
} lumilang_pixel_meter_t;
_Static_assert(sizeof(lumilang_pixel_meter_t) == 16 + 3 * sizeof(lumilang_pixel_meter_draw_t), "lumilang_pixel_meter_t is a wire layout");
/* Zeroes the meter: the next draw is the first. A build or replace of a screen does it too. Needs LUMILANG_PIXEL_METER. */
void lumilang_pixel_meter_reset(void);
/* The meter as it stands. Needs LUMILANG_PIXEL_METER. */
const lumilang_pixel_meter_t *lumilang_pixel_meter(void);
/* The instructions a draw's counts cost on a C3, fitted on host callgrind and carried over by QEMU rows (tools/pixel_meter_fit.py,
 * prices in tools/pixel-meter-prices.json): its pixels and calls times a price each, plus `refreshes` times a refresh's own.
 * [I] guidance, never a gate: it leaves out what the meter does not count (docs: lumilang/fuzz/README.md). Needs LUMILANG_PIXEL_METER. */
uint64_t lumilang_pixel_meter_estimate_instructions(const lumilang_pixel_meter_draw_t *draw, uint32_t refreshes);
/* One draw (`refreshes` of them), or with `meter` the whole struct, as JSON a caller may forward as it is, no newline; bytes
 * written, 0 when `cap` is too small. A draw: raster_px, raster_calls, px and calls per kind (flat, ..., other; calls as
 * flat_calls...), flushed_px, overdraw, vs_flushed, kernel_share, est_instr, est_frames (est_instr over 2.5 M, a C3 frame);
 * the struct adds v, screen_px, draws, first, last, total. Ratios: three decimals. Needs LUMILANG_PIXEL_METER. */
size_t lumilang_pixel_meter_draw_json(const lumilang_pixel_meter_draw_t *draw, uint32_t screen_px, uint32_t refreshes, char *out, size_t cap);
size_t lumilang_pixel_meter_json(const lumilang_pixel_meter_t *meter, char *out, size_t cap);

#if LUMILANG_TEST_HOOKS
/* Test: each 3D face a ramp shades, by index, as it is shaded (UI-104). */
extern void (*lumilang_s3_shade_hook)(unsigned face, uint16_t rgb565);
/* Test: -1 a 3D scene draws cheap edges while it turns and full quality once it rests; always 0 full, 1 whole, 2 cheap. */
extern int lumilang_s3_moving;
/* Test: a 3D scene's settle repaints, and its faces filled at less than full quality, since boot. */
extern uint32_t lumilang_s3_settles, lumilang_s3_moving_fills;
/* Test: shapes an update judged due, or not, from their record otherwise than from the shape loaded from it. */
extern uint32_t lumilang_due_differs;
/* Test: classes a resolution took from class_picks() that a read of the value then named otherwise (none). */
extern uint32_t lumilang_picks_differ;
extern uint32_t lumilang_rest_checked, lumilang_group_reads;   /* shapes a resting clock group left unread and had read after all; shapes updates re-read */
/* Test: a 3D scene's live items placed again, since boot. */
extern uint32_t lumilang_scene_placed_again;
/* Test: of those, the faces and lines placed on their noted axes alone that a read of every axis then moved (none). */
extern uint32_t lumilang_scene_placed_stale;
#endif
