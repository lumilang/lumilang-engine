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
#include <stdbool.h>
#include "esp_err.h"
#include "lvgl.h"

#define LUMILANG_MAX_REPORT_IDS 48

typedef struct {
    int  nodes;                       /* how many widgets were actually built */
    int  n_ids;
    char ids[LUMILANG_MAX_REPORT_IDS][24];
    int  unknown_types;               /* named in the log; counted here */
    int  ignored_props;
    char classes[64];                 /* the size classes this device resolved */
} lumilang_report_t;

/* Called when a document emits, with the verb it chose and the id of the node
 * it came from. The renderer stays ignorant of what is listening: plugin-host
 * points this at the plugin runtime, and lumilang-render/ points it nowhere. */
typedef void (*lumilang_emit_cb_t)(const char *verb, const char *from);
void lumilang_set_emit_cb(lumilang_emit_cb_t cb);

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
 * Nothing on a device tells it yet. panel_config_t carries a diagonal and no
 * shape, so a real panel is "rect" until the board files carry one; the host
 * harness passes it on the command line, which is how a document laid out for
 * a round panel can be looked at at all. Stated here rather than left as a
 * silent default. */
/* @req PLG-21 */
void lumilang_set_shape(const char *shape);
const char *lumilang_shape(void);

/* The report from the last successful render, for a consumer that has to
 * describe the screen it is looking at - the widget-tree dump's `panel`
 * header needs the size classes, and recomputing them somewhere else would be
 * a second copy of the rule in resolve_classes(). NULL before the first
 * render. */
const lumilang_report_t *lumilang_last_report(void);

/* The verbs a node emits, or NULL for a node that emits nothing.
 *
 * A dump has to say which widgets are touch *targets* and which are merely
 * clickable - LVGL leaves the screen object clickable, and grading a 320x240
 * ancestor of everything as a touch target puts a failure on every screen in
 * the fleet. The verb is the difference, and it is held in the event
 * callback's user data, so the only place that can read it back is the file
 * that put it there. lumilang/TREEDUMP.md is the contract this serves. */
void lumilang_node_verbs(lv_obj_t *obj, const char **tap, const char **change);

/* Render `doc_json` onto a fresh screen and load it. `state_json` supplies
 * values for bindings and may be NULL, in which case bound properties fall
 * back to the document's declared defaults. */
esp_err_t lumilang_render(const char *doc_json, const char *state_json,
                       lumilang_report_t *report);
