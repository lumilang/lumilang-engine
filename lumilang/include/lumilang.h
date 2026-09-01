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

/* Render `doc_json` onto a fresh screen and load it. `state_json` supplies
 * values for bindings and may be NULL, in which case bound properties fall
 * back to the document's declared defaults. */
esp_err_t lumilang_render(const char *doc_json, const char *state_json,
                       lumilang_report_t *report);
