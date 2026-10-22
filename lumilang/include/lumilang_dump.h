#pragma once
/*
 * The widget tree, as one line of JSON per widget.
 *
 * This used to live inside sim_control.c, which meant it was only reachable
 * from a firmware running under QEMU. The host harness (plugin/host/) renders
 * the same documents with the same renderer and wants to make the same
 * assertions, and a second copy of the format would have drifted the first
 * time somebody added a field. So the dumper moved here and sim_control.c
 * calls it; `espsim tree` and `harness.py render --tree` now emit bytes from
 * the same function.
 */
/* @req PLG-21 */
#include <stdio.h>

#include "lvgl.h"

/* @@PANEL, then @@TREE_BEGIN, one @@W line per widget depth-first,
 * @@TREE_END. The wire form of the document lumilang/TREEDUMP.md describes;
 * lumilang/uicheck.py is the consumer this exists for. */
void lumilang_dump_tree(lv_obj_t *root);

/* The @@PANEL line on its own, for a producer that dumps a panel description
 * without a tree. */
void lumilang_dump_panel(void);

/* `root`'s tree as one JSON document on `out`: a flat array of nodes with a
 * `parent` index in place of console dump's `depth`, meant for an LLM's
 * verify-retry loop rather than a UART. render_harness's `--dump`. No
 * dependency on ctrl_channel.c or the console framing - a plain lv_obj_t*
 * walk, same as lumilang_dump_tree(). @req UI-27 */
void lumilang_dump_json(lv_obj_t *root, FILE *out);

/* A text field and the keyboard's keys, which draw themselves and have no widget each: whether `obj` is a field and
 * what it shows (a password's bullets); the keys of the keyboard's sheet, each one's area and name. @req UI-106 */
bool lumilang_input_is(lv_obj_t *widget);
const char *lumilang_input_text(lv_obj_t *widget, char *out, size_t cap);
int lumilang_keyboard_keys(lv_obj_t *sheet);
bool lumilang_keyboard_key(lv_obj_t *sheet, int index, lv_area_t *area, char name[32]);

/* A text node's own object (lumilang_text.inc): whether `object` is one, and its text as drawn (until the next draw), NULL for anything else. */
bool lumilang_text_is(lv_obj_t *object);
/* One text's worth of scratch for the LVGL task: a cut text being drawn, or the dump's widget text. */
#define LUMILANG_TEXT_SCRATCH 260
extern char lumilang_text_scratch[LUMILANG_TEXT_SCRATCH];
const char *lumilang_text_shown(lv_obj_t *object);

/* Extra fields appended to every non-template node, set by a tool that links one
 * (tools/lumilangdump); NULL in a shipped image. */
extern void (*lumilang_dump_extra_fn)(lv_obj_t *obj, const lv_area_t *a, const char *text,
                                   lv_obj_t *owner, FILE *out);
