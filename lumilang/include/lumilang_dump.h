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

/* Extra fields appended to every non-template node, set by a tool that links one
 * (tools/lumilangdump); NULL in a shipped image. */
extern void (*lumilang_dump_extra_fn)(lv_obj_t *obj, const lv_area_t *a, const char *text,
                                   lv_obj_t *owner, FILE *out);
