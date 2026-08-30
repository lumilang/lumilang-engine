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
/* @req FMT-1 */
/* @req LIC-1 */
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

/* Render `doc_json` onto a fresh screen and load it. `state_json` supplies
 * values for bindings and may be NULL, in which case bound properties fall
 * back to the document's declared defaults. */
esp_err_t lumilang_render(const char *doc_json, const char *state_json,
                       lumilang_report_t *report);
