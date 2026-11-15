#pragma once
/*
 * The LumiLang engine's integration API: what firmware calls to put a LumiLang document on an LVGL display.
 * Optional groups: lumilang_input.h (keys, swipes, focus), lumilang_assets.h (images, icons), lumilang_colors.h (theme
 * colours), lumilang_doc.h (documents parsed elsewhere). A platform implements lumilang_port.h; lumilang_debug.h is for
 * tests and tools. @req FMT-12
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
#include <stddef.h>
#include <stdint.h>
#include "lumilang_port.h"
#include "lvgl.h"
#ifndef LUMILANG_RECORDS   /* 1: the records-only build, a document drawn whole from LumiLang's node records or refused; a unit reads it only after this header. @req UI-157 */
#define LUMILANG_RECORDS 1
#endif

/* Bumped by a change that breaks a caller of this header or a group header. */
#define LUMILANG_API_VERSION 1

/* What a lumilang call returns: 0 or a code numerically equal to ESP-IDF's, so an esp_err_t caller stays right. */
typedef int lumilang_err_t;
#define LUMILANG_OK                   0
#define LUMILANG_ERR_NO_MEM           0x101
#define LUMILANG_ERR_INVALID_ARG      0x102
#define LUMILANG_ERR_INVALID_STATE    0x103
#define LUMILANG_ERR_INVALID_SIZE     0x104
#define LUMILANG_ERR_NOT_SUPPORTED    0x106
#define LUMILANG_ERR_INVALID_RESPONSE 0x108
/* A code's name as ESP-IDF's esp_err_to_name() spells it; "UNKNOWN ERROR" for one lumilang never returns. */
const char *lumilang_err_name(lumilang_err_t code);

/* A LumiLang object's id, NULL for none: user_data may hold its record, so read it here. @req UI-55 */
const char *lumilang_obj_id(const lv_obj_t *o);
void lumilang_obj_set_id(lv_obj_t *o, const char *id);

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

/* The screen a document is laid out for. dpi: 60..700 (150 if never told); shape: "rect" or "round"; scale: the
 * text-size preference, 0.5..2.0; safe_inset: the gesture strips; bar_inset: the navigation bar, taken off the
 * bottom; nav: "gesture", "buttons" or "edge". A value outside its range leaves the current one. */
typedef struct {
    int dpi;
    const char *shape;
    float scale;
    int safe_inset, bar_inset;
    const char *nav;
} lumilang_screen_t;

/* A change of screen at runtime, as lumilang_screen() with fields changed; the next load lays out for it. */
void lumilang_set_screen(const lumilang_screen_t *screen);
lumilang_screen_t lumilang_screen(void);
/* One field of it changed: LUMILANG_SCREEN_SET(dpi, 160). */
#define LUMILANG_SCREEN_SET(field, value)                                                                          \
    do {                                                                                                        \
        lumilang_screen_t lumilang_screen_ = lumilang_screen();                                                          \
        lumilang_screen_.field = (value);                                                                          \
        lumilang_set_screen(&lumilang_screen_);                                                                       \
    } while (0)

/* Device pixels per document pixel: 1, or 2 where LUMILANG_DENSITY is built (the host and wasm renderers). */
int lumilang_density(void);
#if LUMILANG_DENSITY
#define LUMILANG_PX(v)   ((v) * lumilang_density())
#define LUMILANG_UNPX(v) ((v) / lumilang_density())
#else
#define LUMILANG_PX(v)   (v)
#define LUMILANG_UNPX(v) (v)
#endif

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

/* Render a document into a container somebody else owns, without touching the
 * active screen. The settings sheet is drawn this way, onto lv_layer_top(), so
 * that pulling it down over an app neither disturbs the app nor is disturbed
 * by the app repainting. No safe-area inset is applied: a sheet on the top
 * layer is not competing with the gesture strips.
 *
 * `parent` and `report` are both required; either NULL is LUMILANG_ERR_INVALID_ARG.
 * The report is written from the first line of the build onwards, so there is
 * no useful render to do without somewhere to put it. */
lumilang_err_t lumilang_load_into(lv_obj_t *parent, const char *doc_json,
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
 *    tree_scroll_keep() at all.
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
 * `report` is required: NULL is LUMILANG_ERR_INVALID_ARG and nothing is drawn. */
lumilang_err_t lumilang_load(const char *doc_json, const char *state_json,
                       lumilang_report_t *report);

/* A document that shipped with the host - compiled into its firmware - loaded as lumilang_load() and lumilang_load_into()
 * load any other; every event it emits says so (lumilang_event_t.local). LumiLang gives no verb a meaning: which verbs a
 * host acts on, and from which documents, is the host's decision. @req SEC-20 */
lumilang_err_t lumilang_load_local(const char *doc_json, const char *state_json, lumilang_report_t *report);
lumilang_err_t lumilang_load_into_local(lv_obj_t *parent, const char *doc_json, const char *state_json,
                                  lumilang_report_t *report);

/* The host's own parts as local documents in named layers over the glass, no object of their own; `names`, outliving
 * them, is given once, bottom to top. A layer's room is the glass above the bar, or all of it when loaded while the
 * bar's inset is 0 (the bar's own). A press its widgets do not take reaches the layer below. A refused load leaves none
 * up; close takes it off at once, freed after the event. A name that is no layer is refused and logged. @req UI-162 */
lumilang_err_t lumilang_layers_name(const char *const *names, unsigned count);
lumilang_err_t lumilang_layer_load(const char *name, const char *doc_json, const char *state_json, lumilang_report_t *report);
/* The document up in layer `name` patched, not loaded again: `state_json`'s members over its state, a null removing one
 * (a merge patch). LUMILANG_ERR_INVALID_STATE, logged, when none is up there. @req UI-162 */
lumilang_err_t lumilang_layer_patch(const char *name, const char *state_json);
void lumilang_layer_close(const char *name);
/* The layer `sys_overlay`, the tree dump naming its document `name` (a literal). @req UI-118 @req UI-20 */
lumilang_err_t lumilang_overlay_load(const char *name, const char *doc_json, const char *state_json, lumilang_report_t *report);
lumilang_err_t lumilang_overlay_patch(const char *state_json);
void lumilang_overlay_close(void);
/* The pixels a document is laid out on, the turn applied; false with no display. */
bool lumilang_display_size(int *width, int *height);
/* The whole glass, every layer included, drawn again by the next frame: for a display that kept no picture. */
void lumilang_redraw(void);
/* Node `id`, shown on the screen or a sheet: brought into view (LUMILANG_INTO_VIEW) or, a scroller, put at `scroll` px; its
 * box and the part of it its ancestors leave on the glass in *seen (x2 < x1: none). False: no such node. @req LAB-13 */
#define LUMILANG_INTO_VIEW INT32_MIN
bool lumilang_node_reveal(const char *id, int32_t scroll, lv_area_t *box, lv_area_t *seen);

/* What the renderer refused or held of a document since boot, each also logged. */
typedef struct {
    unsigned percent_of_content;   /* a `%` size of a parent sized by its content, resolved parent first (SEC-22) */
    unsigned camera_held;          /* a 3D camera's scale, at or pitch outside SPEC.md's range, held at its edge (SEC-22) */
    unsigned states_refused;       /* a state over LUMILANG_STATE_MAX_BYTES, refused whole (SEC-22) */
    unsigned duplicate_keys;    /* a document or state with a member name twice in one object (SEC-7) */
    unsigned sizes_clamped;        /* a size, length or line count outside the schema's range, held at its edge (SEC-22) */
    unsigned numbers_held;         /* a value's number past +-3.4e38, held at that edge, logged at the 1st, 2nd, 4th... (UI-42, SEC-22) */
    unsigned units_refused;        /* a `%` or `mm` read in a key that takes none (`at`): the coordinate reads 0, logged at the 1st, 2nd, 4th... (UI-139) */
    unsigned kinds_refused;        /* a state value of another kind than its place reads (a string for a number, a number for an image's name): the place's default, logged at the 1st, 2nd, 4th... (UI-142) */
    unsigned pages_refused;        /* a parent that holds a page and more than LUMILANG_PAGE_KIDS_MAX children: its document is refused whole, logged each time (CAP-1) */
} lumilang_guard_t;
lumilang_guard_t lumilang_guard(void);
/* The documents the records-only build (PANEL_RECORDS=1, which alone defines it) refused since boot, each also logged; with
 * `reasons`, the last one's first reason and how many more, as its log line names them (UI task only). @req UI-157 */
unsigned lumilang_records_refused(const char **reasons);

/* A new state for the document on the glass, with no document text: the
 * renderer patches against the parsed tree it retained from the last
 * lumilang_load(), in place where only bound values moved, else rebuilt from
 * that tree (DEV-9 as above). A caller holding no copy of its document
 * redraws with this. LUMILANG_ERR_INVALID_STATE when the screen up is not one a
 * lumilang_load() built, or is a local one (lumilang_load_local()); `report` as lumilang_load(). @req DEV-3 */
lumilang_err_t lumilang_patch(const char *state_json, lumilang_report_t *report);
/* As lumilang_patch(), for the document lumilang_load_into() keeps in `container`, a local one included: the host owns the
 * container. LUMILANG_ERR_INVALID_STATE when no sheet is kept there. Records-only build (LUMILANG_RECORDS). @req DEV-3 */
lumilang_err_t lumilang_patch_into(lv_obj_t *container, const char *state_json);

/* Which document the screen up was built from, as a number that changes with
 * the document text; 0 when the screen up is not one lumilang_load() built.
 * For a caller that must know its document is still the one on the glass
 * before patching it. @req CAP-5 */
uint64_t lumilang_doc_id(void);


/* Global state (SPEC.md "Global state", lumilang-tools globals.json): keys the host feeds, read where a
 * document declares them in `globals`. UI task only. A set only stores; false: refused and logged. @req UI-89 */
bool lumilang_value_set_number(const char *key, double value);
bool lumilang_value_set_string(const char *key, const char *text);
bool lumilang_value_clear(const char *key);
/* 0: nothing wanted moved; 1: patched in place; 2: a rebuild is queued. */
int  lumilang_values_apply(void);
/* The document on the glass declares `key`: the host feeds only what this says. */
bool lumilang_value_wanted(const char *key);
/* Called on the UI task when the wanted set changes, before the build that changed it reads a
 * value, so a host feeding from it is read by that build. */
void lumilang_values_on_want(void (*cb)(void));
/* A harness's values as one JSON object, each member set (null clears); how many were taken,
 * -1 when it is not an object. Then lumilang_values_apply(), as after any set. */
int  lumilang_values_set_json(const char *json);

/* What a document reports: a tap's or hold's verb (LUMILANG_EVENT_VERB), a change carrying a number
 * (LUMILANG_EVENT_VALUE: `value` is the document's own, 22.5 as written), or a field's submitted text
 * (LUMILANG_EVENT_TEXT: `text`, UTF-8, at most 64 characters; `secret` for a password or PIN, which nothing may log or
 * keep). `from` is the node id, or a drag's `set` key. One gesture is one event. Called on the UI task.
 * @req PLG-92 @req UI-106 */
typedef enum { LUMILANG_EVENT_VERB, LUMILANG_EVENT_VALUE, LUMILANG_EVENT_TEXT } lumilang_event_kind_t;
typedef struct {
    lumilang_event_kind_t kind;
    const char *verb, *from;
    double value;
    const char *text;
    bool secret;
    bool local;   /* the emitting document shipped with the host (lumilang_load_local()); which verbs that allows is the host's. @req SEC-20 */
} lumilang_event_t;
typedef void (*lumilang_event_cb_t)(const lumilang_event_t *event);
void lumilang_on_event(lumilang_event_cb_t cb);

/* The on-screen keyboard's language, a tag (`en`, `de`, `fr`, `it`, `es`; others type English): the letter rows
 * (QWERTY, QWERTZ, AZERTY) and the accented letters it offers. A device setting, never a document's. @req UI-106 */
void lumilang_set_keyboard_language(const char *tag);

/* Every pointer sample a port's read reports to LVGL, at that read, on the UI task: the point in display px, the
 * finger down, lv_tick_get() milliseconds. @req UI-113 */
void lumilang_touch_sample(int32_t x, int32_t y, bool down, uint32_t ms);

/* The caches of drawn pixels, at runtime: what the port's lumilang_port_cache_policy() said until now. A surface
 * already held past a smaller budget is kept until its screen goes; a scaled image's copy is let go, same pixels. An image
 * built without the cache part (LUMILANG_CACHE 0, lumilang_port.h) keeps nothing whatever the policy. @req UI-94 */
void lumilang_set_cache_policy(const lumilang_cache_policy_t *policy);
void lumilang_get_cache_policy(lumilang_cache_policy_t *policy);

/* The features this build carries, as a JSON array of names ("[\"drag\",...]"), for an announce. @req DEV-18 */
const char *lumilang_capabilities(void);

#if PANEL_PYTHON
/* A document's `script` (PLG-102): up() takes the python capability's heap and stack once, before the first
 * announce; ready() says whether `python` is among lumilang_capabilities(). */
bool lumilang_python_up(void);
bool lumilang_python_ready(void);
#endif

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
 * render is refused with LUMILANG_ERR_NO_MEM rather than attempted. A refusal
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
 *    lumilang_load() builds the replacement screen before
 *    deleting the one it replaces, so a document redrawing itself is charged
 *    against a pool that still holds the copy on the glass. That ordering is
 *    what makes a refusal survivable and this is its price.
 *  - the per-kind cost below, which is what the check actually spends. One
 *    number for every widget was twice what a label costs and less than a
 *    slider costs; lumilang_budget.inc's node_bytes() has the measurements.
 */
/* A 32-bit board's charge, or a 64-bit build's (the host tier): pointers, and so LVGL's objects, differ. */
#define LUMILANG_BYTES(b32, b64) (UINTPTR_MAX > 0xffffffffu ? (b64) : (b32))
#define LUMILANG_NODE_BYTES_MIN      LUMILANG_BYTES(240, 384)   /* the cheapest widget: a bare spacer */
#define LUMILANG_NODE_BYTES_TYPICAL  LUMILANG_BYTES(352, 576)   /* the average one in this tree       */
#define LUMILANG_NODE_BYTES_MAX      LUMILANG_BYTES(656, 896)   /* the dearest: a styled slider       */
#define LUMILANG_SCREEN_BYTES        LUMILANG_BYTES(192, 512)   /* the screen a document is built on  */
#define LUMILANG_POOL_RESERVE       2048   /* left free for the frame to draw in */

/* How deep a document's widgets may nest, an instance counting as a level:
 * deeper is refused before anything is built (cost_walk()) and never built
 * (build()). The deepest shipped document is 8. 14 is the deepest the LVGL
 * task holds with 25% of its stack free on the worst measured shape (QEMU
 * esp32s3, #1534); 16 left 24%. lumilangcheck's LUMILANG_MAX_DEPTH restates it.
 * tools/stackbound.json bounds a level of build() and of LVGL's walks. @req DEV-21 */
#define LUMILANG_MAX_DEPTH 14

/* A parent that holds a page (`hidden: {expr: "KEY != N"}`, no `when`) has at most this many children, or the document
 * is refused whole (F189, counted in lumilang_guard().pages_refused). Admitting pages asks every sibling about every page:
 * at 128 the worst shape is some 10 frames on an esp32c3 (inferred), at 800 some 380. The busiest shipped parent has 57.
 * @req CAP-1 */
#define LUMILANG_PAGE_KIDS_MAX 128

/* A state key the device writes itself, instance prefix and all ("F63815ch3.fader.v"), NUL included. */
#define LUMILANG_LOCAL_KEY 32

void lumilang_set_max_nodes(int n);
int  lumilang_max_nodes(void);
int  lumilang_fit_nodes(void);

/* An update about to write (OTA-14): the screen and everything retained for documents go, one label (set by
 * lumilang_unload_notice()) is the screen, the top layer hides, and every load is refused until lumilang_resume(). */
void lumilang_unload(void);
void lumilang_unload_notice(const char *notice);
void lumilang_resume(void);
bool lumilang_unloaded(void);


/* LumiLang's own text object, for a screen the panel draws itself rather than through a document: content sized and
 * wrapping, as a text node; the panel links no lv_label (CAP-1). Call on the LVGL task. */
typedef enum { LUMILANG_TEXT_WRAP, LUMILANG_TEXT_CLIP, LUMILANG_TEXT_ELLIPSIS } lumilang_text_mode_t;
lv_obj_t *lumilang_text_create(lv_obj_t *parent);
void lumilang_text_set(lv_obj_t *text, const char *string);
/* As lumilang_text_set(), formatted; cut at LUMILANG_TEXT_MAX bytes. */
void lumilang_text_format(lv_obj_t *text, const char *format, ...) __attribute__((format(printf, 2, 3)));
void lumilang_text_set_mode(lv_obj_t *text, lumilang_text_mode_t mode);
const char *lumilang_text_get(lv_obj_t *text);

/* Copy `in` into `out` as the body of a JSON string - `"` and `\` escaped, control characters as \u00XX -
 * truncating rather than overrunning: a state built from an SSID or a version must still parse. */
void lumilang_json_escape(char *out, size_t n, const char *in);

#if LUMILANG_DEBUG_HOOKS   /* an internal tool's module (PANEL_DEBUG_MODULES, lumilang-mcp's debug/) reaches every group */
#include "lumilang_assets.h"
#include "lumilang_colors.h"
#include "lumilang_debug.h"
#include "lumilang_doc.h"
#include "lumilang_input.h"
#endif
