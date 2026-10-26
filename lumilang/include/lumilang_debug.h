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
/* Where a `flow` dot sits at `permille` of the way along a line's path, by
 * length, in the line's own box. False for a node that is not a line.
 * @req UI-36 */
bool lumilang_line_flow_point(lv_obj_t *line, int permille, int32_t *x, int32_t *y);
/* The flow's own timing state (its lv_anim_t's current position and the
 * loop it is currently running), for a caller checking that a resumed
 * session keeps it continuous rather than inferring it from pixels. False
 * for a node that is not a line or has no active flow. @req UI-36 */
bool lumilang_line_flow_state(lv_obj_t *line, uint32_t *phase_ms, uint32_t *loop_ms);

/* Test-only introspection into the lumiexpr interning pool (UI-44 part 2) - no
 * production caller. How many distinct compiled expressions are pooled
 * right now, and the live refcount for a given AUTHORED (pre-desugar)
 * points-expr source string (0 if it is not currently interned).
 * plugin/host/render/test_expr_pool_dedup.py is what uses these. */
int lumilang_expr_pool_debug_count(void);
uint16_t lumilang_expr_pool_debug_refcount(const char *src, unsigned len);
/* Test-only: compiled-expression templates and names alive now, every document's and the pool's (UI-44). */
void lumilang_expr_debug_counts(int *templates, int *names);
/* Test-only: trig results computed rather than recalled, an expression's or a shape's turn. */
uint32_t lumilang_expr_debug_trig_runs(void);
#if LUMILANG_TEST_HOOKS
/* In an LUMIEXPR_INT_TIER build: integer-tier results (#3312), and the tier off or on. */
uint32_t lumilang_expr_debug_int_runs(void);   // namecheck: ok the lumilang_expr_debug_ family
void lumilang_expr_debug_int_tier(bool on);   // namecheck: ok the lumilang_expr_debug_ family
/* Evaluations the g.uptime fast path served, in int32 instead of double (#3311's follow-up). */
uint32_t lumilang_expr_debug_tickq_runs(void);
/* Off forces every `uses_tick` expression through lumiexpr_run_d(), for a pixel/value A-B compare. */
void lumilang_expr_debug_tickq_tier(bool on);
#endif

/* Test-only: how many times a shape or an `at` box has been laid out since
 * boot - one per change of its size, never more (UI-50, UI-51). */
uint32_t lumilang_layout_debug_count(void);

/* Test-only: what budget_check() charged the document on screen before building it, every page when all fit (CAP-1).
 * @req MEA-8 */
void lumilang_budget_debug_estimate(size_t *pool_bytes, int *nodes);

/* Test-only: the bytes this document's names arena was sized for (CAP-5); 0 when it has none. */
size_t lumilang_names_debug_cap(void);

/* Test-only: this document's scope compiles - one per distinct text - and the template nodes that read them (UI-58). */
void lumilang_scope_debug_compiles(int *texts, int *nodes);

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
/* Test-only: members compared by lookups by name, a class's among them. */
uint32_t lumilang_class_debug_probes(void);
/* Test-only: expression pool entries compared by lookups (UI-44). */
uint32_t lumilang_expr_pool_debug_probes(void);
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
/* A value-bearing widget's current value: arc, bar, slider. False otherwise. */
bool lumilang_node_value(lv_obj_t *obj, int32_t *out);

/* The verbs a node emits, or NULL for a node that emits nothing.
 *
 * A dump has to say which widgets are touch *targets* and which are merely
 * clickable - LVGL leaves the screen object clickable, and grading a 320x240
 * ancestor of everything as a touch target puts a failure on every screen in
 * the fleet. The verb is the difference, and it is held in the event
 * callback's user data, so the only place that can read it back is the file
 * that put it there. lumilang/TREEDUMP.md is the contract this serves. */
void lumilang_node_verbs(lv_obj_t *obj, const char **tap, const char **change);
/* And the verb `on.hold` emits, kept apart so the two-pointer reader above
 * did not have to change shape for a third verb. */
const char *lumilang_node_hold_verb(lv_obj_t *obj);
/* Whether the node carries a `drag`: its action is the finger's. @req UI-57 */
bool lumilang_node_is_drag(lv_obj_t *obj);

/* A press target's box grows by `*pad` px; false if the node takes no press (read by tools/lumilangdump). @req UI-65 */
bool lumilang_node_grab_area(lv_obj_t *obj, int32_t *pad);

/* A shaped node's hit pieces as `,"hit":[...]` in box units (1/100 %); nothing for a node with none (read by tools/lumilangdump). @req UI-88 */
void lumilang_node_hit_json(lv_obj_t *obj, FILE *out);

/* The node's stated exemption, or NULL for a node that carries none.
 *
 * `TOUCH.md` rule 17 makes a per-node `note` the only sanctioned way to record
 * a design-guide exemption, and `uicheck.py` has read one off a dump since it
 * was written - but no producer emitted it, so the only notes that ever
 * reached a checker were the ones in hand-typed fixtures. On a real panel the
 * escape hatch did not exist. It is carried the same way a verb is, and for
 * the same reason: an LVGL object has one user-data slot, the id already has
 * it, and an event descriptor is the one other place a string can be hung off
 * a widget and read back. UI-2 and TOUCH-20 both lean on this. @req UI-5 */
const char *lumilang_node_note(lv_obj_t *obj);

/* A virtualised `each` container's current state: what lumilang/TREEDUMP.md's
 * "A virtualised container" calls the nine fields, minus `virt` itself
 * (`paged` says the same thing as a bool, since a node either has this
 * struct or does not). NULL from lumilang_node_virt() for a node that is not
 * one. @req UI-15 */
typedef struct {
    bool paged;                 /* false: "scroll", true: "page" */
    int  items;                 /* N, the logical count after each.max */
    int  real_first, real_n;    /* the realised window: [real_first, +real_n) */
    int  view_first, view_n;    /* what the viewport actually shows */
    int  margin;                /* items realised either side of the viewport */
    int  offset, offset_max;    /* device pixels for scroll, a page index for page */
} lumilang_virt_t;

const lumilang_virt_t *lumilang_node_virt(lv_obj_t *obj);

/* A node that paints its own fill (UI-134): its near and far stop, for the ground a label over it is graded on. */
bool lumilang_node_fill_ends(lv_obj_t *node, lv_color_t *near_stop, lv_color_t *far_stop);

/* The logical item a realised item's root is showing, or -1 for a node that
 * is not one - never the slot it was built in. @req UI-15 */
int lumilang_node_item(lv_obj_t *obj);

/* One item's template, laid out once at its own origin (item 0, always) -
 * NULL for a container that is not virtualised, or has nothing bound. The
 * tree dump's `@@TEMPLATE`/`@@TW` block. @req UI-15 */
lv_obj_t *lumilang_node_template(lv_obj_t *obj);

/* Which of the six type roles a face is, or "" for one this build did not
 * compile. The tree dump carries it so a contrast floor can be stated per
 * role rather than guessed from a box height. @req UI-11 */
const char *lumilang_font_role(const lv_font_t *f);

/* lumilang_screen_t's fields and lumilang_init()'s one at a time, as the harness's flags set them. */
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
#endif

/* The renderer's one random source, seeded by lumilang_init(): the picture at tick N the same picture twice. */
uint32_t lumilang_seed(void);
uint32_t lumilang_rand(void);
/* Test-only: patches lumilang_values_apply() made, and the keys registered. */
int  lumilang_values_debug(int *n_keys);
/* Shapes a `shapes` group has rasterised since boot: what a cached static layer spares (#1660). */
extern uint32_t lumilang_shapes_drawn;
/* Test-only, since boot: `cache` copies drawn and blitted (UI-94). */
extern uint32_t lumilang_cache_fills, lumilang_cache_blits;
/* Test-only, since boot: copies of what lies under a moving look drawn and blitted (UI-94). */
extern uint32_t lumilang_backdrop_fills, lumilang_backdrop_blits;
/* Test-only, since boot: backdrops the cache policy had no room for, drawn without one (UI-94). */
extern uint32_t lumilang_backdrop_refused;
/* Test-only: the PSRAM every `cache` holds now, headers included (UI-94). */
size_t lumilang_cache_debug_bytes(void);
/* Test-only: what the scaled copies of still images hold now, and since boot the draws from a copy, the copies made,
 * let go and refused for want of room (F119), the sources changed again too soon to keep, and the copies over a
 * quarter of the budget (F120) (UI-94). */
typedef struct { uint32_t bytes, hits, misses, dropped, refused, unsteady, oversized; } lumilang_scaled_stats_t;
void lumilang_scaled_stats(lumilang_scaled_stats_t *stats);
#if LUMILANG_TEST_HOOKS
/* Test: each 3D face a ramp shades, by index, as it is shaded (UI-104). */
extern void (*lumilang_s3_shade_hook)(unsigned face, uint16_t rgb565);
/* Test: -1 a 3D scene draws cheap edges while it turns and full quality once it rests; always 0 full, 1 whole, 2 cheap. */
extern int lumilang_s3_moving;
/* Test: a 3D scene's settle repaints, and its faces filled at less than full quality, since boot. */
extern uint32_t lumilang_s3_settles, lumilang_s3_moving_fills;
#endif
