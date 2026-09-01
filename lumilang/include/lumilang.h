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
    int  excluded;                    /* nodes that claimed a gesture strip back */
    int  inset;                       /* the safe-area inset actually applied */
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

/* A theme colour by name, for the few things the core draws that are not
 * documents - the gesture overlay - so they follow the same palette rather
 * than carrying a second one that drifts from it. @req UI-3 */
lv_color_t lumilang_token(const char *name);

/* The verb a node emits, on tap or on change, or "" for a node that emits
 * nothing. Read back off the widget so a tree dump can carry it, which is what
 * separates a touch *target* from a mere blocker in lumilang/uicheck.py - and
 * without which every geometry check passes for want of anything to check.
 * @req UI-2 */
const char *lumilang_emit_of(lv_obj_t *o, bool change);

/* The system gesture strips, in device pixels, as a safe-area inset applied to
 * the root of every document that does not say `"bleed": true`. @req UI-4
 *
 * This is what makes "defined once, so all apps can use them" true rather than
 * aspirational: a plugin author declares nothing and changes nothing, and
 * their content is out of the strips because the renderer put it there. */
void lumilang_set_safe_inset(int px);
int  lumilang_safe_inset(void);

/* Render a document into a container somebody else owns, without touching the
 * active screen. The settings sheet is drawn this way, onto lv_layer_top(), so
 * that pulling it down over an app neither disturbs the app nor is disturbed
 * by the app repainting. No safe-area inset is applied: a sheet on the top
 * layer is not competing with the gesture strips. */
esp_err_t lumilang_render_into(lv_obj_t *parent, const char *doc_json,
                            const char *state_json, lumilang_report_t *report);

/* Render `doc_json` onto a fresh screen and load it. `state_json` supplies
 * values for bindings and may be NULL, in which case bound properties fall
 * back to the document's declared defaults. */
esp_err_t lumilang_render(const char *doc_json, const char *state_json,
                       lumilang_report_t *report);
