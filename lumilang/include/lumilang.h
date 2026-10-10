#pragma once
/*
 * LumiLang renderer — builds an LVGL widget tree from a panel document.
 *
 * Maps onto LVGL's MIT-licensed C API only. It uses no part of the LVGL XML
 * Specification, which is separately licensed and forbids distributing tools
 * that read or write it (see LIC-1). A consequence worth noting: this needs
 * no XML loader, so it runs on any LVGL 9.x and does not pin the project to
 * 9.4.
 */
/* @req LIC-1 */
/* This is the shipping renderer, and it is where that constraint is met: the
 * document it takes is LumiLang - the format lumilang/SPEC.md defines and
 * lumilang-tools/packages/lumilangcheck/lumilang.schema.json validates - and nothing
 * here reads or writes an LVGL XML Specification document. The marker used to
 * sit only on the pre-merge copy of this renderer, which nothing built and
 * which has since been deleted; a licence constraint anchored solely in dead
 * code is a constraint nobody is holding. */
#include <stdbool.h>
#include <stdio.h>
#include <stddef.h>
#include "esp_err.h"
#include "lvgl.h"
#include "lumilang_expr.h"   /* @req UI-42 - the expression evaluator's public API */
#include "keyscheme.h"

/* @req CAP-1 - lumilang_report_t used to carry a second copy of every node id
 * (ids[48][24], 1152 bytes) alongside n_ids. Nothing read it: the ids are
 * already on the objects (lv_obj_set_user_data) and lumilang_dump.c's @@W walk
 * already reads them back for every consumer that exists. It nested on the
 * LVGL task's stack across seven render call sites at once and cost 1152
 * bytes of static DIRAM and of every lumilang_virt_state_t on the heap.
 * ~/research/lumilang-lvgl-duplicate-state.md has the measurements. */
typedef struct {
    int  nodes;                       /* how many widgets were actually built */
    int  excluded;                    /* nodes that claimed a gesture strip back */
    int  unknown_types;               /* named in the log; counted here */
    int  ignored_props;
    int  motion_declared;             /* `motion` nodes: declared, not yet drawn */
    int  layers;                      /* document layers built on the top layer */
    int  truncated;                   /* `each` items past the declared max, dropped and logged */
    int  image_placeholders;          /* images drawn as their `alt`: absent, pending or refused */
    char classes[64];                 /* the size classes this device resolved */
    int  err_line, err_col;           /* where a refused document broke; 0 when it parsed */
    int  depth;                       /* widget levels it nests, an instance one (LUMILANG_MAX_DEPTH) @req DEV-21 */
} lumilang_report_t;

/* Called when a document emits, with the verb it chose and the id of the node
 * it came from. The renderer stays ignorant of what is listening: main.c
 * points this at the plugin runtime, and a host-tier build that has no
 * runtime points it nowhere. */
typedef void (*lumilang_emit_cb_t)(const char *verb, const char *from);
void lumilang_set_emit_cb(lumilang_emit_cb_t cb);
/* Called on the LVGL task around a live drag's write of its values: `after`
 * false just before it, true just after it with `moved` saying whether a value
 * changed. The board's touch instrument times the write and the move's way to
 * the glass from it; NULL, the default, costs one compare. @req UI-90 */
typedef void (*lumilang_drag_probe_t)(bool after, bool moved);
void lumilang_set_drag_probe(lumilang_drag_probe_t probe);
#if LUMILANG_DEBUG_HOOKS
/* Called each time a screen has been built; NULL unless a module PANEL_DEBUG_MODULES links sets it. Internal
 * builds only (LUMILANG_DEBUG_HOOKS, beside tools/lumilangdump): a shipped image has neither. @req WEB-22 */
extern void (*lumilang_built_hook)(void);
#endif
/* The screen document's `on.swipe` verb for `dir` ("left", "right", "up"),
 * "" for a claim with a `set` and no emit, or NULL. lumilang_swipe() writes the
 * `set` locally, emits the verb, and answers whether the document claimed the
 * swipe; false leaves it to the system. @req UI-53 */
const char *lumilang_swipe_verb(const char *dir);
bool lumilang_swipe(const char *dir);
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

/* Test-only: how many times a shape or an `at` box has been laid out since
 * boot - one per change of its size, never more (UI-50, UI-51). */
uint32_t lumilang_layout_debug_count(void);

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
/* A change that carries a number: the widget's own value when its
 * `on.change` fired. Beside the verb callback rather than in it - every
 * listener today is a (verb, from) function and a tap has no value.
 * @req PLG-92 */
/* `from` is the node id for an `on.change`, the part's `set` key for a drag;
 * the value is the document's own number, 22.5 as written. @req PLG-92 @req UI-57 */
typedef void (*lumilang_value_cb_t)(const char *verb, const char *from, double value);
void lumilang_set_value_cb(lumilang_value_cb_t cb);

/* @req HW-33 @req UI-100. Keypad focus. Once started, every node with a tap, hold or set joins the keypad's
 * group in build order, and a built document takes focus: its first such node, or the one with the focused
 * id. Started on no board without keys. lumilang_focus_key moves focus by a key's role (keyscheme.h) and
 * returns the LVGL key to deliver (ENTER for act), or 0 when focus moved here or was under a sheet. */
bool lumilang_focus_start(lv_indev_t *keypad, bool animate, bool can_back);
uint32_t lumilang_focus_key(ks_role_t role);
/* BACK's first rungs: leave slider edit mode (restoring the value), then a focus group. False: use the system's back. */
bool lumilang_focus_back(void);
/* A slider or arc being edited goes back to its value; the panel calls this as it goes off. */
void lumilang_focus_cancel_edit(void);

/* The focus ring shown (a key) or hidden (a touch). @req UI-101 */
void lumilang_focus_ring(bool show);

/* Whether the ring also hides after ten idle seconds: a board with a touch screen that is not e-paper. @req UI-101 */
void lumilang_focus_ring_idles(bool on);

/* A key is down: from 300 ms the ring thickens until it is released. Not on e-paper. @req UI-101 */
void lumilang_focus_hold(bool held);
/* The navigation bar's holder is one stop: act enters it, back leaves. Idempotent. */
void lumilang_focus_group(lv_obj_t *holder);
/* A value-bearing widget's current value: arc, bar, slider. False otherwise. */
bool lumilang_node_value(lv_obj_t *obj, int32_t *out);

/* The panel's pixel density, so a document can ask for a physical size.
 *
 * A touch target is a property of the finger, not of the framebuffer: 44 px is
 * 6.7 mm on the 2.4" board this project owns and 2.4 mm on a 1.43" round
 * panel, and only one of those can be hit deliberately. With a density set,
 * `{"h": "7mm"}` means the same thing everywhere - which is what
 * lumilang/TOUCH.md asks for and what a checker can be written against.
 *
 * Defaults to 150, mid-range for the rectangular boards here, so a panel that
 * was never told still lays out sensibly. It is a stated default rather than a
 * silent one: panel_dpi() logs when it is guessing, because a measurement
 * nobody can question is worse than an admission.
 */
void lumilang_set_dpi(int dpi);
int  lumilang_dpi(void);

/* The panel's shape: "rect" or "round".
 *
 * Advisory to the renderer in exactly one way - it is what activates the
 * `round` size class, which documents may patch on. That class has been first
 * in CLASS_ORDER since size classes existed and was never activated by
 * anything, because resolve_classes() derives every other class from the
 * resolution and a shape cannot be derived from a resolution: 240x240 is a
 * 1.28" round display or a 2.4" square one, which is the same argument
 * lumilang_set_dpi() exists for.
 *
 * A device tells it from its board file: panel.shape reaches panel_config_t
 * through tools/boardgen.py and the probe's handover, and
 * panel_display_start() sets it from there before the first layout (HW-11).
 * The host harness still passes it on the command line, which is how a
 * document laid out for a round panel is looked at where no such board
 * exists, and a board that states a shape overrides that. A board that
 * states none is "rect" - stated here rather than left as a silent default,
 * and announced by panel_shape() rather than assumed quietly. */
/* @req PLG-21 */
void lumilang_set_shape(const char *shape);
const char *lumilang_shape(void);

/* The report from the last successful render, for a consumer that has to
 * describe the screen it is looking at - the widget-tree dump's `panel`
 * header needs the size classes, and recomputing them somewhere else would be
 * a second copy of the rule in resolve_classes(). NULL before the first
 * render. */
const lumilang_report_t *lumilang_last_report(void);

/* The size classes a document is laid out in on this panel now - its display's resolution at its dpi and shape, the
 * rule resolve_classes() applies to every render - as a render's report writes them ("regular,landscape"), whether
 * or not anything has been rendered yet. For the announce, so a server can drop the `when` patches that do not apply
 * before it sends a document. False with no display, or when `n` is smaller than lumilang_report_t's `classes`.
 * @req DEV-25 */
bool lumilang_display_classes(char *out, size_t n);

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

/* 0 compiles out `hit` (UI-88): a document that states one keeps every node its box and the panel logs nothing. */
#ifndef LUMILANG_HIT_SHAPES
#define LUMILANG_HIT_SHAPES 1
#endif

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

/* The logical item a realised item's root is showing, or -1 for a node that
 * is not one - never the slot it was built in. @req UI-15 */
int lumilang_node_item(lv_obj_t *obj);

/* One item's template, laid out once at its own origin (item 0, always) -
 * NULL for a container that is not virtualised, or has nothing bound. The
 * tree dump's `@@TEMPLATE`/`@@TW` block. @req UI-15 */
lv_obj_t *lumilang_node_template(lv_obj_t *obj);

/* A theme colour by name, for the few things the core draws that are not
 * documents - the gesture overlay - so they follow the same palette rather
 * than carrying a second one that drifts from it. @req UI-3
 *
 * The names, the derivation and the display classes are theme/lumilang_theme.h;
 * this is the renderer's door to it, and it also accepts a `#rrggbb` literal
 * for the rare thing that genuinely is a colour rather than a role. An
 * unrecognised name resolves to `fg`, so a bad document is readable while it
 * is being fixed. @req UI-11 */
lv_color_t lumilang_token(const char *name);

/* Whether `name` is a token this build knows (or a hex literal). For a
 * checker: an unknown name is silently readable at render time on purpose, and
 * something has to be able to say it was unknown. */
bool lumilang_token_known(const char *name);

/* Which of the six type roles a face is, or "" for one this build did not
 * compile. The tree dump carries it so a contrast floor can be stated per
 * role rather than guessed from a box height. @req UI-11 */
const char *lumilang_font_role(const lv_font_t *f);

/* The system gesture strip width, in device pixels. No document root is
 * inset by it any more (`bleed` and the automatic inset were removed
 * 2026-09-20, @req UI-4) - this is read only by `panel/main/ui_wifi.c`'s own
 * provisioning screen, which is not a LumiLang document and pads itself away
 * from the strips on purpose, and by the tree dump's `panel.safe` field,
 * which `lumilang/uicheck.py` needs to grade a `"gesture": "exclude"` claim. */
void lumilang_set_safe_inset(int px);
int  lumilang_safe_inset(void);

/* The system navigation bar, in device pixels, taken off the *bottom* of every
 * document - including one that bleeds, because the strips are transparent
 * glass a document may draw under and the bar is not. Zero in `gesture` and
 * `edge` navigation (panel.h: panel_nav_mode_t), where nothing opaque sits on
 * the glass; the bar height in `buttons`. Reported in the tree dump's @@PANEL
 * as `bar`, so lumilang/uicheck.py grades against the glass a document actually
 * has rather than the framebuffer. */
void lumilang_set_bar_inset(int px);
int  lumilang_bar_inset(void);

/* The navigation mode the panel is in - "gesture", "buttons" or "edge" - as
 * told by the runtime (panel_nav_mode() in panel.h) or the host harness.
 * Advisory: it changes nothing the renderer draws, and exists so the tree
 * dump's @@PANEL can say which mode a screen was graded in. */
void        lumilang_set_nav(const char *mode);
const char *lumilang_nav(void);

/* A person's text-size preference, as a factor: 1.0 is the document as
 * written. Applied to font *roles* only - the role ladder xs/sm/md/lg/xl is
 * stepped up or down by round(log(scale) / log(1.25)), so 1.25 reads every
 * `md` as `lg` and 0.8 reads it as `sm`. What each role maps to is the design
 * language's and is not touched here. Millimetre sizes are not scaled: a 7 mm
 * target is a property of the finger, and a preference for bigger text is not
 * a preference for a bigger thumb. Refused outside 0.5..2.0. */
void  lumilang_set_scale(float scale);
float lumilang_scale(void);

/* Device pixels per document pixel (1 or 2): the same layout drawn with d x
 * the pixels, as a browser's devicePixelRatio. Compiled only where
 * LUMILANG_DENSITY is defined (the host and wasm renderers); a firmware build has
 * no such variable and LUMILANG_PX() is the identity, so it costs no code. Call
 * before the display's first render: the fonts are chosen once. */
#if LUMILANG_DENSITY
extern int lumilang_density_d;
void lumilang_set_density(int d);
#define LUMILANG_PX(v)   ((v) * lumilang_density_d)
#define LUMILANG_UNPX(v) ((v) / lumilang_density_d)
#else
#define LUMILANG_PX(v)   (v)
#define LUMILANG_UNPX(v) (v)
#endif

/* The renderer's one random source, seeded by whoever needs the picture at
 * tick N to be the same picture twice - the host harness, for uicheck and
 * for screenshots that can be compared. SPEC.md section 9. */
void     lumilang_set_seed(uint32_t seed);
uint32_t lumilang_seed(void);
uint32_t lumilang_rand(void);

/* The widget budget, and the device's own refusal to build past it. @req CAP-1
 *
 * `lumilangcheck` has counted a document's nodes against a manifest since CAP-1
 * was first answered, and that is the right place for it: an error can be
 * reported on a server. What was still open is the other end - a device
 * receiving an over-budget document from an older or buggy server built it
 * anyway, and LVGL does not truncate quietly when its pool runs out, it halts
 * inside LV_ASSERT_MALLOC's `while (1)`. A panel that stops where it stands is
 * a DEV-9 failure as well as a CAP-1 one.
 *
 * So the same arithmetic runs here, before a single widget is created, and the
 * render is refused with ESP_ERR_NO_MEM rather than attempted. A refusal
 * leaves the screen that is already on the glass exactly as it was, which is
 * what makes it safe to be strict: the cost of refusing is a screen that did
 * not change, and the cost of not refusing is a panel that never comes back.
 *
 * Three numbers, because they answer three different questions:
 *
 *  - `lumilang_max_nodes()` is the stated ceiling - "the maximum widgets per
 *    screen is documented and enforced", CAP-1's first line. It is derived
 *    from this build's pool and the *cheapest* widget in it, so it is a bound
 *    rather than a budget: no screen can hold more widgets than this, whatever
 *    kind they are. It is not reachable and is not meant to be - the same pool
 *    holds the navigation bar and the draw - so it is the number to check a
 *    document against for absurdity, not the number to write one against. Zero
 *    means derive it at first use and keep it; a board with a bigger pool is
 *    not held to a smaller board's constant.
 *  - `lumilang_fit_nodes()` is the effective ceiling and it is the number a
 *    document should be written against. It is what is free right now, less
 *    the reserve, in average widgets - and asked with the app's own screen
 *    already up, which is when a refresh asks it, it is about *half* the
 *    stated ceiling. It also moves with the chrome: the bar's own widgets come
 *    out of this pool, so a panel in `nav: gesture` carries about 9% more
 *    document than the same panel in `nav: buttons`.
 *    lumilang_render() builds the replacement screen before
 *    deleting the one it replaces, so a document redrawing itself is charged
 *    against a pool that still holds the copy on the glass. That ordering is
 *    what makes a refusal survivable and this is its price.
 *  - the per-kind cost below, which is what the check actually spends. One
 *    number for every widget was twice what a label costs and less than a
 *    slider costs; panel/main/lumilang.c has the measurements and the command
 *    that reproduces them.
 */
#define LUMILANG_NODE_BYTES_MIN      384   /* the cheapest widget: a spacer      */
#define LUMILANG_NODE_BYTES_TYPICAL  576   /* the average one in this tree       */
#define LUMILANG_NODE_BYTES_MAX      896   /* the dearest: a styled slider       */
#define LUMILANG_SCREEN_BYTES        512   /* the screen a document is built on  */
#define LUMILANG_POOL_RESERVE       2048   /* left free for the frame to draw in */

/* How deep a document's widgets may nest, an instance counting as a level:
 * deeper is refused before anything is built (cost_walk()) and never built
 * (build()). The deepest shipped document is 8. 14 is the deepest the LVGL
 * task holds with 25% of its stack free on the worst measured shape (QEMU
 * esp32s3, #1534); 16 left 24%. lumilangcheck's LUMILANG_MAX_DEPTH restates it.
 * tools/stackbound.json bounds a level of build() and of LVGL's walks. @req DEV-21 */
#define LUMILANG_MAX_DEPTH 14

void lumilang_set_max_nodes(int n);
int  lumilang_max_nodes(void);
int  lumilang_fit_nodes(void);

/* A screen that keeps a widget tree resident across navigation registers an
 * evict callback (none does today). A document refused for want of free pool
 * calls each once and measures again; a callback must not disturb a view on
 * screen and must be safe with nothing to give back. A name past the small
 * fixed bound is logged and dropped. */
void lumilang_register_evictable(const char *name, void (*evict)(void));

/* Copy `in` into `out` as the body of a JSON string - `"` and `\` escaped,
 * control characters as \u00XX - truncating rather than overrunning.
 *
 * Here because the panel's own screens build their state documents out of
 * strings nobody in this tree chose: an SSID is whatever a router broadcast,
 * a version is whatever was compiled in, an OTA progress line is whatever the
 * update server said. One of those containing a quote is a state document
 * that does not parse, a render that is refused, and - before this existed -
 * a screen that did not come back. */
void lumilang_json_escape(char *out, size_t n, const char *in);

/* Whether a finger is on the glass right now.
 *
 * A screen built from a document is replaced wholesale when its state
 * changes, so a press whose target is deleted between the finger going down
 * and coming up is a press that does nothing. A screen that re-renders on a
 * timer therefore asks this first and waits: one late tick is cheaper than a
 * button that ignores one press in five. lumilang/TOUCH.md rule 6. */
bool lumilang_touch_down(void);

/* Render a document into a container somebody else owns, without touching the
 * active screen. The settings sheet is drawn this way, onto lv_layer_top(), so
 * that pulling it down over an app neither disturbs the app nor is disturbed
 * by the app repainting. No safe-area inset is applied: a sheet on the top
 * layer is not competing with the gesture strips.
 *
 * `parent` and `report` are both required; either NULL is ESP_ERR_INVALID_ARG.
 * The report is written from the first line of the build onwards, so there is
 * no useful render to do without somewhere to put it. */
esp_err_t lumilang_render_into(lv_obj_t *parent, const char *doc_json,
                            const char *state_json, lumilang_report_t *report);

/* Render `doc_json` onto a fresh screen and load it. `state_json` supplies
 * values for bindings and may be NULL, in which case bound properties fall
 * back to the document's declared defaults.
 *
 * Not always onto a fresh screen, and this is the one thing a caller has to
 * know about it. When the document text is unchanged and only the state
 * moved, and the change reaches nothing but bound *values* - a label's text,
 * a bar's reading, a disabled state - the widgets already on the glass are
 * patched in place and no screen is built or loaded. Anything structural
 * (a `hidden` or a conditional style resolving differently, an `each`, a
 * layer, a verb bound out of the state, any change of geometry, density,
 * scale, shape or bar inset, or any change to the document text) takes the
 * full rebuild below, unchanged. panel/main/lumilang.c's "a state change,
 * patched in" states the whole list.
 *
 * What that means for a caller:
 *
 *  - `lv_screen_active()` does not change across such a render, and neither
 *    do the widget pointers. A press in flight is not lost, and a scrolled
 *    list stays where the person left it without going through
 *    collect_scroll/restore_scroll at all.
 *  - `*report` is the report of the screen that is up - the same value
 *    lumilang_last_report() returns. It describes a build that did not
 *    happen and is still correct: the fallbacks above are precisely the
 *    cases in which a rebuild could have produced different counts. It is
 *    not a measurement taken during this call.
 *
 * On failure the glass is never left blank (DEV-9), but what is on it is not
 * the same screen object as before: a screen this file built is deleted
 * before its replacement is built, so that a redraw is not charged for two
 * trees (CAP-1), and if the replacement is refused the previous document is
 * rebuilt from the parsed tree this file retains, not from text. A caller
 * that compares lv_screen_active() across a call to learn whether it was refused can only
 * do so when the screen it started from was not one of ours - main.c's boot
 * check - and should otherwise read the return value.
 *
 * `report` is required: NULL is ESP_ERR_INVALID_ARG and nothing is drawn. */
esp_err_t lumilang_render(const char *doc_json, const char *state_json,
                       lumilang_report_t *report);

/* As lumilang_render(), for a tree parsed as it arrived (plug.h's document
 * reader) - `fp` and `len` are its text's fingerprint and length, standing in
 * for the text. `doc` is taken: kept while it is on the glass, freed when
 * refused or already up. @req CAP-6 */
struct luminode_doc;
esp_err_t lumilang_render_doc(struct luminode_doc *doc, uint64_t fp, size_t len,
                           const char *state_json, lumilang_report_t *report);

/* A state parsed already: given here, then taken by the next entry point
 * whose `state_json` is `lumilang_state_tree`, in place of parsing text. A new
 * one replaces (and frees) one not yet taken; NULL drops it. @req CAP-6 */
extern const char lumilang_state_tree[];
void lumilang_state_give(struct luminode_doc *state);

/* A view as a plugin's view() returned it - text, plug_view_keep (NULL
 * here), or plug_view_doc and the tree plug_view_parsed() handed over - onto
 * the glass, with a state as text or plug_state_doc and the tree
 * plug_refresh_doc() handed over (panel/main/plug_view.c). */
esp_err_t lumilang_render_view(const char *doc, const char *state_json, lumilang_report_t *report);

/* Image nodes whose `src` is a link, and the frames a plugin fetches for
 * them (PLG-95): plug.h's plug_image_* calls, answered. UI task, except
 * begin() and abandon(). */
typedef struct {
    uint32_t    slot;   /* the node, the same while it lives */
    const char *src;    /* its link now; valid until the next render or patch */
    uint16_t    w, h;
    bool        full;   /* the box is the whole glass */
} lumilang_image_want_t;
bool  lumilang_image_want(size_t i, lumilang_image_want_t *out);   /* the `i`th slot; false past the last */
void *lumilang_image_begin(size_t bytes);   /* room for one LVGL binary image, or NULL over the limit */
void *lumilang_image_lend(uint32_t slot, size_t *bytes);   /* the slot's frame to write in place, or NULL */
bool  lumilang_image_put(uint32_t slot, void *image, size_t bytes);   /* drawn, or refused and freed */
void  lumilang_image_abandon(void *image);

/* A theme a server set, as plug_theme() hands it (plug.h): derived, graded,
 * the glass redrawn, and what happened written to `report` as JSON. NULL puts
 * the panel's own theme back. `msg` is taken. @req UI-61 */
struct plug_doc;
bool lumilang_theme_view(struct plug_doc *msg, char *report, size_t cap);

/* E-paper: light from here on, a server's dark or night ignored and reported. Mono, or the palette class in
 * `palette` ("bwr", "bwy") when the glass carries a colour ink; NULL is mono. @req UI-97 @req UI-102 */
void lumilang_theme_for_paper(const char *palette);

/* Every colour a widget took from token i's `from[i]` becomes `to[i]`, in place:
 * no widget built, no layout run. A screen where two tokens shared a colour
 * that now differ, or with a hex literal, is built again from the retained
 * document instead; true when it was. @req UI-61 */
bool lumilang_retheme(const uint32_t *from, const uint32_t *to, int n);
/* PRO-7, the stamp rule for the keys a document lists in `shared`. Whether a dn/ state or patch (a parsed object)
 * is to be applied: false for one naming a shared key older than this panel holds. Network task. */
bool lumilang_stamp_admit(const struct luminode_doc *msg);
/* The counter and origin ('p') an emit reporting `from` carries; 0 when `from` is no shared key. UI task. */
unsigned lumilang_stamp_emit(const char *from, char *origin);
/* lumilang_patch_state() for such a state. */
esp_err_t lumilang_patch_view(const char *state_json, lumilang_report_t *report);

/* As lumilang_render_into(), for a tree parsed as it arrived; `doc` is taken.
 * @req CAP-6 */
esp_err_t lumilang_render_into_doc(lv_obj_t *parent, struct luminode_doc *doc, uint64_t fp, size_t len,
                                const char *state_json, lumilang_report_t *report);

/* A new state for the document on the glass, with no document text: the
 * renderer patches against the parsed tree it retained from the last
 * lumilang_render(), in place where only bound values moved, else rebuilt from
 * that tree (DEV-9 as above). A caller holding no copy of its document
 * redraws with this. ESP_ERR_INVALID_STATE when the screen up is not one a
 * lumilang_render() built; `report` as lumilang_render(). @req DEV-3 */
esp_err_t lumilang_patch_state(const char *state_json, lumilang_report_t *report);

/* Which document the screen up was built from, as a number that changes with
 * the document text; 0 when the screen up is not one lumilang_render() built.
 * For a caller that must know its document is still the one on the glass
 * before patching it. @req CAP-5 */
uint64_t lumilang_doc_id(void);

/* Global state (SPEC.md "Global state", lumilang-tools globals.json): keys the host feeds, read where a
 * document declares them in `globals`. UI task only. A set only stores; false: refused and logged. @req UI-89 */
bool lumilang_global_set_num(const char *key, double v);
bool lumilang_global_set_str(const char *key, const char *s);
bool lumilang_global_clear(const char *key);
/* 0: nothing wanted moved; 1: patched in place; 2: a rebuild is queued. */
int  lumilang_global_apply(void);
/* The document on the glass declares `key`: the host feeds only what this says. */
bool lumilang_global_wanted(const char *key);
/* Called on the UI task when the wanted set changes, before the build that changed it reads a
 * value, so a host feeding from it is read by that build. */
void lumilang_global_on_want(void (*cb)(void));
/* A harness's globals as one JSON object, each member set (null clears); how many were taken,
 * -1 when it is not an object. Then lumilang_global_apply(), as after any set. */
int  lumilang_global_set_json(const char *json);
/* Test-only: patches lumilang_global_apply() made, and the keys registered. */
int  lumilang_global_debug(int *n_keys);
/* Shapes a `shapes` group has rasterised since boot: what a cached static layer spares (#1660). */
extern uint32_t lumilang_shapes_drawn;
/* Test-only, since boot: `cache` copies drawn and blitted (UI-94). */
extern uint32_t lumilang_cache_fills, lumilang_cache_blits;
/* Test-only, since boot: copies of what lies under a moving look drawn and blitted (UI-94). */
extern uint32_t lumilang_backdrop_fills, lumilang_backdrop_blits;
/* Test-only: the PSRAM every `cache` holds now, headers included (UI-94). */
size_t lumilang_cache_debug_bytes(void);
#ifndef ESP_PLATFORM
/* The PSRAM a `cache` may take from on the host, which a test lowers to refuse one (UI-94). */
extern size_t lumilang_cache_psram;
#endif
