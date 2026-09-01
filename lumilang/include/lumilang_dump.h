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
#include "lvgl.h"

/* @@TREE_BEGIN, one @@W line per widget depth-first, @@TREE_END. */
void lumilang_dump_tree(lv_obj_t *root);
