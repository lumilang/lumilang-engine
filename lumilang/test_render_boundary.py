#!/usr/bin/env python3
# @req UI-20
"""
Checks that LVGL is the renderer's dependency and not the panel's.

Same argument as plugin/test/test_boundaries.py, applied to a different
boundary: an architecture that is only written down is an intention. These
are the statements UI-20 makes, each turned into something that fails.

  1. A file that speaks LVGL is one of five things. LVGL is how a screen is
     built, and lumilang is the one thing in this tree that builds screens: a
     document arrives, lumilang lays it out, and nothing above lumilang needs to
     know that lv_obj_create() exists. So a file that includes an LVGL
     header, or names an `lv_*`/`LV_*` symbol, is the renderer, the port, a
     double, generated code nobody here wrote, or the benchmark that
     measures LVGL itself - and anything else fails.

     The five are not a file list dressed up as categories. Each is a
     different answer to "why can this not go behind lumilang":

       renderer   it *is* lumilang. Not an exception - the subject.
       port       it is what lumilang is drawn into. A display, an input
                  device, a tick and the timer loop have to exist before
                  there is anything to render, so this code is below the
                  renderer rather than beside it.
       double     it *is* LVGL, for a test - or it is the test that asserts
                  against the stand-in. A stand-in for a dependency is not
                  a client of it - the same reasoning test_boundaries.py's
                  statement 5 already makes about a capability's host
                  double - and neither is a test whose assertion is that
                  the renderer touched the stand-in in a particular order.
       generated  it is lv_font_conv's output, or a vendored component's
                  own example. A generated font table is an lv_font_t; the
                  way it changes is that somebody re-runs the generator. A
                  rule these could only satisfy by not existing is a rule
                  nobody will keep.
       benchmark  it measures LVGL. The dependency is the subject of the
                  measurement, so it cannot be hidden from it: put a
                  benchmark of LVGL's own draw cost behind lumilang and it
                  measures lumilang (MEASURING.md).

     Four of these five were seeded as allowlist entries when this check
     landed, and that was a mistake in the same shape the check exists to
     prevent. An allowlist is a number that is supposed to fall to zero;
     four files that will never leave it are four files making that number
     mean less every time somebody reads it. They are classified here
     instead, each with the argument for its class written beside it.

  2. The port is bounded by the symbols it may use, not only by its file
     list. panel/main/panel_display.c has to call lv_display_create(). That
     is not a reason for it to be allowed to call lv_label_create(), and an
     exception with no width is not a boundary, it is a hole with a name on
     it (test_boundaries.py, statement 4). So what the port may name is
     written out below and a port file that reaches past it fails - which
     is what keeps this exception from becoming the place UI code goes to
     escape the rule.

  3. The files that break the rule today are listed here, each with the
     route that takes it off the list, and the list can only get shorter. On
     the day this was written 21 files broke the rule, so a check that simply
     asserted it would have failed on everything and been switched off within
     the week, which costs the signal permanently. The list is instead seeded
     with every violator, each on its own line with its own reason and its
     own route, so that:

       - a *new* violation fails, because it is not on the list;
       - the counts are written here, so adding a line is an admission in a
         diff, exactly the way EXPECTED_ENTRY_POINTS works next door;
       - and an entry that is no longer true fails too. Migrate a file and
         this check goes red until its line is deleted and the number below
         is decremented. That is the whole retirement mechanism: a stale
         entry is the reason nobody looks again (test_boundaries.py,
         statement 8), and here it is also the thing that makes the ratchet
         turn rather than merely permitting it to.

  4. An entry retires two ways, and the two are not the same debt.

       migrate  the file keeps its job and stops naming LVGL, because lumilang
                now offers the thing it reached past lumilang for. Work owed by
                whoever owns the file, and it can start today.
       delete   the file stops existing, because lumilang covering that part of
                LVGL made it redundant. Rewriting it against lumilang would
                rebuild, in a worse position, the thing lumilang already is -
                so this route must NOT be started early, and a file migrated
                onto lumilang when it was scheduled for deletion is effort
                spent entrenching it.

     So a `delete` line still on the list is not a reproach to whoever owns
     the file: it is a lumilang coverage gap, and the two are printed in
     different words because they shrink for different reasons and on
     different timetables. One number mixing them is a number that stops
     meaning anything, and it also hides the useful reading - the delete
     entries, ranked by how much LVGL they take with them, are lumilang's own
     roadmap.

     One asymmetry follows, deliberately. A `migrate` entry whose file has
     vanished fails: a file that moved takes its exception with it. A
     `delete` entry whose file has vanished does not, because the file going
     away is the entire point of the route, and a check that went red for
     the outcome it asked for teaches the wrong thing. It is reported as
     retired on every run, with the line and the number to remove, and it
     can grant nothing in the meantime because there is no file for it to
     cover.

     The counts are printed on every run, passing or not, the way PLAB-4
     prints an image size. A number nobody prints is a number nobody
     defends.

  Comments are stripped before anything is matched. A comment naming
  lv_obj_center() is documentation, not a dependency - three files in this
  tree explain an LVGL behaviour in prose and none of them links against it -
  and a checker that could not tell the difference would be answered by
  rewording rather than by fixing, which teaches the wrong thing. String
  literals are stripped for the symbol scan and kept for the include scan,
  because `#include "lvgl.h"` is a string literal and the whole point.

Runs on a host in milliseconds. No toolchain, no device, no LVGL.
"""

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

sys.path.insert(0, str(ROOT / "tools"))
import csource  # noqa: E402  - comment/string blanker, see tools/csource.py

# The projects UI-20 binds, as the directories the register's `projects:`
# block gives them: lumilang, panel and plugins. ui-client/ and waveshare-ui/
# are deliberately outside it - they are a frozen reference client that
# predates lumilang, so "route it through the renderer" is a rewrite rather
# than a migration, and nineteen allowlist entries nobody would ever retire
# is how a ratchet stops turning. They come under this rule the day that
# code moves into panel/, which is what the register already says will
# happen to it. android/ belongs to no project in the register at all.
ROOTS = ["lumilang", "panel", "plugin"]
SKIP = {"build", "managed_components", "__pycache__", ".git", "node_modules"}
SUFFIXES = {".c", ".h", ".inc", ".cpp", ".hpp", ".cc"}

# --- the four classes ------------------------------------------------------

# 1. The renderer. The thing the contract exists to protect, and the reason
#    it is a file list rather than a directory: the renderer is NOT in
#    lumilang/. lumilang/ is the format and its validators; the renderer that a
#    panel actually runs is lumilang/engine/lumilang.c, 157 KB of it, and
#    lumilang/renderer/ was a 17 KB reference copy of it until that duplicate
#    was deleted on 2026-09-04. Writing the rule as "only lumilang/ may import
#    LVGL" would have been false on the day it was written.
#
#    lumilang_dump is here because reading a built tree back is the other half
#    of building it: the widget-tree dump every checker in lumilang/ grades is
#    produced by walking the objects lumilang.c created, and a dumper outside
#    this boundary would need a second copy of the tree to walk.
#    theme/lumilang_fonts.{c,h} are here for the same reason, and it took
#    measuring them to see it. Between them they name two symbols -
#    lv_font_t and LV_FONT_DECLARE - and they are the hand-written half of
#    the generated class below: the wiring of lv_font_conv's tables into a
#    fallback chain that lumilang.h's own lumilang_font_role(const lv_font_t *)
#    hands back. That makes them *inside* the renderer's font model rather
#    than above it, and a rule they could only satisfy by not existing is
#    the rule this file's own preamble says nobody will keep. The theme's
#    colour and type model next door (lumilang_theme.c, 38 KB) contains no
#    LVGL at all, which is the evidence that the split is real: only the
#    faces touch LVGL.
#
#    lumilang.c is an amalgamation since the split: lumilang/engine/lumilang_internal.h
#    and the lumilang_*.inc parts below are #included by it and compiled only as
#    part of it, so they are the same translation unit and the same class. They
#    are named one by one rather than globbed, because this list is meant to be
#    a diff when the rendering boundary moves.
RENDERER = [
    "lumilang/engine/lumilang.c",
    "lumilang/include/lumilang.h",
    "lumilang/include/lumilang_colors.h",   # the integration API's groups: an LVGL engine's contract names LVGL (UI-20)
    "lumilang/include/lumilang_debug.h",
    "lumilang/include/lumilang_doc.h",
    "lumilang/include/lumilang_input.h",
    "lumilang/engine/lumilang_internal.h",
    "lumilang/engine/lumilang_theme.inc",
    "lumilang/engine/lumilang_hold.inc",
    "lumilang/engine/lumilang_prop.inc",
    "lumilang/engine/lumilang_layout.inc",
    "lumilang/engine/lumilang_line_geom.inc",
    "lumilang/engine/lumilang_line_expr.inc",
    "lumilang/engine/lumilang_dial.inc",
    "lumilang/engine/lumilang_flow.inc",
    "lumilang/engine/lumilang_route.inc",
    "lumilang/engine/lumilang_poly_raster.inc",
    "lumilang/engine/lumilang_paint.inc",
    "lumilang/engine/lumilang_path.inc",
    "lumilang/engine/lumilang_shadow.inc",
    "lumilang/engine/lumilang_pixel_meter.inc",   # the pixel meter (MEA-8): host and wasm builds only, a board compiles none of it
    "lumilang/engine/lumilang_native.inc",
    "lumilang/engine/lumilang_arc.inc",
    "lumilang/engine/lumilang_cache.inc",
    "lumilang/engine/lumilang_line_frame.inc",
    "lumilang/engine/lumilang_line_draw.inc",
    "lumilang/engine/lumilang_text.inc",
    "lumilang/engine/lumilang_toggle.inc",
    "lumilang/engine/lumilang_button.inc",
    "lumilang/engine/lumilang_image_object.inc",
    "lumilang/engine/lumilang_style.inc",
    "lumilang/engine/lumilang_report.inc",
    "lumilang/engine/lumilang_action.inc",
    "lumilang/engine/lumilang_trigger.inc",
    "lumilang/engine/lumilang_look.inc",
    "lumilang/engine/lumilang_virt.inc",
    "lumilang/engine/lumilang_text_value.inc",
    "lumilang/engine/lumilang_build.inc",
    "lumilang/engine/lumilang_shapes.inc",
    "lumilang/engine/lumilang_scene3d.inc",
    "lumilang/engine/lumilang_ink.inc",
    "lumilang/engine/lumilang_image_bin.inc",
    "lumilang/engine/lumilang_bar.inc",
    "lumilang/include/lumilang_icons.h",
    "lumilang/engine/lumilang_icons.inc",
    "lumilang/engine/lumilang_slider.inc",
    "lumilang/engine/lumilang_image.inc",
    "lumilang/engine/lumilang_input.inc",
    # The icons compiled in, as the store lumilang_icons.h describes (UI-71), and
    # LVGLImage.py's tables it #includes (UI-60).
    "panel/main/images/icons_compiled.c",
    "panel/main/images/lumilang_img_pause.c",
    "panel/main/images/lumilang_img_play.c",
    "panel/main/images/lumilang_img_skip_back.c",
    "panel/main/images/lumilang_img_skip_forward.c",
    "lumilang/engine/lumilang_document.inc",
    "lumilang/engine/lumilang_screen.inc",
    "lumilang/engine/lumilang_layer.inc",
    "lumilang/engine/lumilang_focus.inc",
    "lumilang/engine/lumilang_budget.inc",
    "lumilang/engine/lumilang_tree.inc",
    "lumilang/engine/lumilang_tree_values.inc",
    "lumilang/engine/lumilang_tree_route.inc",
    "lumilang/engine/lumilang_tree_island_cover.inc",
    "lumilang/engine/lumilang_tree_read.inc",
    "lumilang/engine/lumilang_tree_layout_read.inc",
    "lumilang/engine/lumilang_tree_paint_read.inc",
    "lumilang/engine/lumilang_tree_build.inc",
    "lumilang/engine/lumilang_tree_layout.inc",
    "lumilang/engine/lumilang_tree_refresh.inc",
    "lumilang/engine/lumilang_tree_kinds.inc",
    "lumilang/engine/lumilang_tree_paint.inc",
    "lumilang/engine/lumilang_tree_repeat.inc",
    "lumilang/engine/lumilang_tree_shapes.inc",
    "lumilang/engine/lumilang_tree_toggle.inc",
    "lumilang/engine/lumilang_tree_field.inc",
    "lumilang/engine/lumilang_tree_input_value.inc",
    "lumilang/engine/lumilang_tree_looks.inc",
    "lumilang/engine/lumilang_tree_compose.inc",
    "lumilang/engine/lumilang_tree_values_bound.inc",
    "lumilang/engine/lumilang_tree_input_seam.inc",
    "lumilang/engine/lumilang_tree_input_zone.inc",
    "lumilang/engine/lumilang_tree_input_drag.inc",
    "lumilang/engine/lumilang_tree_input_scroll.inc",
    "lumilang/engine/lumilang_tree_input.inc",
    "lumilang/engine/lumilang_tree_focus.inc",
    "lumilang/engine/lumilang_tree_island.inc",
    "lumilang/engine/lumilang_tree_dump.inc",
    "lumilang/engine/lumilang_tree_document.inc",
    "lumilang/engine/lumilang_motion.inc",
    "lumilang/engine/lumilang_local.inc",
    "lumilang/engine/lumilang_global.inc",
    "lumilang/engine/lumilang_claim.inc",
    "lumilang/engine/lumilang_press.inc",
    "lumilang/engine/lumilang_set.inc",
    "lumilang/engine/lumilang_drag.inc",
    "lumilang/engine/lumilang_python.inc",
    "lumilang/engine/lumilang_hit.inc",
    "lumilang/engine/lumilang_hit_math.h",
    "lumilang/engine/lumilang_math.h",
    "lumilang/include/lumilang_imath.h",
    "lumilang/engine/lumilang_drag_math.h",
    "lumilang/engine/lumilang_zone.inc",
    "lumilang/engine/lumilang_zone_math.h",
    "lumilang/engine/lumilang_dump.c",
    "lumilang/include/lumilang_dump.h",
    "lumilang/include/lumilang_fonts.h",
    "lumilang/engine/theme/lumilang_fonts.c",
    # LVGL's draw-sw RGB565 loops on the esp32s3's vector unit, which lumilang's spans call too (UI-95): below the
    # renderer's drawing, through LVGL's own LV_DRAW_SW_ASM_CUSTOM hooks.
    "panel/main/lvhook/lv_blend_pie.c",
    "panel/main/lvhook/lv_blend_pie.h",
    # --density 2's LVGL theme (lumilang.h's LUMILANG_DENSITY): lumilang_fonts.c's
    # class, the same widgets' looks at twice the pixels. Host and wasm only.
    "plugin/host/render/hidpi/density_theme.h",
    "plugin/host/render/hidpi/density_theme.c",
]

# 2. The port: the code that brings LVGL up and runs it. One per target,
#    plus the host answer to the same board.h. plugin-host/main/main.c was
#    the second host answer until plugin-host/ was deleted on 2026-09-04.
#
#    panel_gesture.h is here from 2026-09-06, reclassified off the migrate
#    list with no code change, because its one LVGL name is the input device
#    the port hands it: `lv_indev_t *` in panel_gesture_start(), already
#    inside PORT_PREFIXES below. Recognition happens inside the read callback
#    that panel_display.c installs on that pointer - below the renderer, not
#    beside it - and this header is the declaration of that seam. Its .c is a
#    separate question and stays on the delete route: the drawing half of the
#    overlay is what goes when lumilang covers it, and none of that is declared
#    here. The symbol-width check applies to it from now on, so the header
#    cannot quietly grow past the input surface the way an allowlist line
#    would have let it.
PORT = [
    "panel/main/board.h",
    "panel/main/board_qemu.c",
    "panel/main/panel_display.c",
    "panel/main/panel_input.c",   # the touch read callback and the flush hooks panel_display.c moved here
    "panel/main/panel_input.h",
    "panel/main/panel_rotation.c",   # HW-70: the display's rotation and its flush turn, for every backend above
    "panel/main/panel_rotation.h",
    "panel/main/epd_frame.h",   # panel_display.c's e-paper buffer layout, split out for its host test
    "panel/main/panel_gesture.h",
    "panel/main/panel_keys.c",   # HW-33: the board keys' input device; focus itself is lumilang's
    "panel/main/lvhook/lv_assert_hook.c",
    "panel/main/lvhook/lv_assert_hook.h",
    "panel/main/lvhook/lv_pool_alloc.c",
    "plugin/host/board/host_board.c",
    "plugin/host/render/fb_format.h",   # the host renderers' flush and draw buffer, in the board's format
    "plugin/host/lv_host_pool.h",   # CAP-1: the host LVGL's pool size, as the board's sdkconfig sets the panel's
]

# What the port may name, and nothing else. Prefixes for the four families
# that are the port by definition - a display, an input device, the tick,
# and the area a flush is handed - and then exact names, because `lv_event_`
# as a prefix would grant every widget event in LVGL to a file that needs
# three display ones.
PORT_PREFIXES = ("lv_display_", "LV_DISPLAY_", "lv_indev_", "LV_INDEV_",
                 "lv_tick_", "lv_area_", "LV_COLOR_FORMAT_")
PORT_NAMES = {
    "lv_init", "lv_deinit",
    "lv_timer_handler", "LV_NO_TIMER_READY",
    # Registered through lv_display_add_event_cb: these three are display
    # events, not widget events. HW-15 rounds an invalidated area in one of
    # them, which is a bus fact and cannot be a document's business.
    "lv_display_add_event_cb", "lv_event_t", "lv_event_get_param",
    "LV_EVENT_INVALIDATE_AREA", "LV_EVENT_REFR_READY", "LV_EVENT_REFR_START",
    # HW-23. Sizing the EPD draw buffer before lv_display_set_buffers() -
    # LVGL's own I1 (1bpp) row layout is packed, not width*bytes-per-pixel,
    # so the port asks LVGL for it rather than hand-deriving a stride LVGL
    # itself would silently disagree with. Buffer sizing, same family as
    # lv_display_set_buffers() and LV_COLOR_FORMAT_* above it, not a draw
    # call - nothing is rendered here.
    "lv_draw_buf_width_to_stride",
    # PWR-2. A waking e-paper sends nothing while its screen comes in, then asks for one more whole-screen render.
    "lv_obj_invalidate",
    # HW-176. A controller blanked in sleep gets its first frame rendered synchronously before display-on (0x29).
    "lv_refr_now",
    # A display's colour format and an indexed one's palette in front of the pixels a flush hands over.
    "lv_color_format_t", "LV_COLOR_INDEXED_PALETTE_SIZE", "lv_color32_t",
    # lvhook/lv_assert_hook.c: how LVGL dies on a failed assert (restart, not a freeze), the pool it reports.
    "LV_ASSERT_HANDLER", "lv_mem_monitor", "lv_mem_monitor_t",
    # lv_host_pool.h: the pool a 64-bit host brings LVGL up with, so it admits what a board admits (CAP-1).
    "LV_MEM_SIZE",
    # UI-127 (patch 0019). How many pixels a join may add to save a band: the board's bus and CPU price it, a port fact.
    "lv_refr_join_slack_px",
}

# 3. The double, and the test that asserts against it. lvmock/ carries its
#    own lvgl.h: it is not a consumer of LVGL, it is the thing standing where
#    LVGL would be, so that panel/test/test_lumilang_algo.c can assert lumilang.c's
#    orderings in 31 ms with no LVGL built (CI-3, DEV-9).
#
#    That test is in this class rather than on the allowlist because it is a
#    client of the double and not of LVGL: ten of its fourteen LVGL names are
#    lv_screen_active() paired with lvmock_serial(), asserting that lumilang.c
#    swapped screens in the right order. The assertion *is* the LVGL name,
#    with LVGL faked away - there is nothing to migrate it to, and it would
#    have sat in a shrinking list forever. (Its four lv_obj_* probe sites
#    could ask lumilang instead one day; that is a tidy-up, not a route.)
#
#    panel/test/lumilangprof/bench_lumilang.c is in this class for the same reason
#    and by the same argument its own header makes: it is a driver that calls
#    lumilang_load() in a loop so a profiler has something to measure, and it
#    links what test_lumilang_algo.c links - lumilang.c, and the fake LVGL standing
#    where LVGL would be. Its one LVGL name is the double's own lvmock_*
#    boot, not an LVGL call. It is not a benchmark of LVGL the way
#    vividbench.c is, so it does not go in that class: the thing being
#    measured is lumilang, and the mock is there to keep it the only thing being
#    measured. The skill that drives it (.claude/skills/profiling/) says in
#    its first section that a *share* measured this way has the wrong
#    denominator and must be re-taken against real LVGL, which is a separate
#    link of the same driver and adds no LVGL name to this file.
#    panel/test/test_lumilang_dev3.c is the same class, for the same reason.
#    It asserts DEV-3's "updating a subject redraws only the widgets bound
#    to it", and the only way to express "did this rebuild the tree" is to
#    read lv_screen_active() beside lvmock_serial() and lvmock_created():
#    seven of its LVGL names are exactly that pairing. The assertion *is*
#    the LVGL name, with LVGL faked away, so there is nothing to migrate it
#    to and it would sit in a shrinking list forever.
#
#    panel/test/test_lumilang_action.c is the same class again. It asks what a
#    built widget CARRIES - the verbs, the `note`, the names a document's ids
#    become - and lumilang.h is explicit that "the only place that can read it
#    back is the file that put it there": an LVGL object has one user-data
#    slot and an event descriptor is the one other place a string can be hung
#    off a widget. So the probe is `lv_obj_get_user_data()` walked over
#    `lv_obj_get_child()`, which is how lumilang_dump.c and every checker above
#    it find a widget too. There is nothing to migrate that to: asking lumilang
#    for the answer is what the file already does through lumilang_node_verbs()
#    and friends, and the LVGL names are how it reaches the widget to ask
#    about.
#
#    panel/test/test_lumilang_repeat.c (UI-47) is the same class as
#    test_lumilang_dev3.c beside it - rebuild-vs-patch and by_id() are the
#    same two questions, asked of a `repeat` block instead.
DOUBLE = [
    "panel/test/lvmock/",
    "panel/test/test_lumilang_algo.c",
    "panel/test/test_lumilang_action.c",
    "panel/test/test_lumilang_dev3.c",
    "panel/test/test_lumilang_repeat.c",
    # UI-58: the same by_id() and rebuild-vs-patch questions of two component instances.
    "panel/test/test_lumilang_expand.c",
    "panel/test/test_lumilang_shapes.c",  # UI-59: test_lumilang_repeat.c's class, of a `shapes` group
    "panel/test/test_lumilang_templates.c",  # UI-58: test_lumilang_expand.c's class, walking and tapping the faked tree
    "panel/test/test_lumilang_swipe.c",  # UI-53: test_lumilang_dev3.c's class, a swipe's set read back off the faked tree
    "panel/test/test_lumilang_snap.c",  # UI-5: test_lumilang_swipe.c's class, a swipe's release read off the faked scroller
    "panel/test/test_lumilang_global.c",  # UI-89: the same rebuild-vs-patch question of a host global
    "panel/test/test_panel_globals.c",  # UI-89: the injector on a fake clock, reading the faked tree
    "panel/test/test_lumilang_oom.c",  # DEV-24: test_lumilang_algo.c's class, a build refused for memory
    "panel/test/test_lumilang_stamp.c",  # PRO-7: the same fake-LVGL class, a tap and a patch on a shared key
    "panel/test/test_lumilang_guard.c",  # SEC-20: the same fake-LVGL class, a hostile document's taps on the faked tree
    "panel/test/test_ota_screen.c",  # OTA-14: the same fake-LVGL class, the notice read off the faked tree
    "panel/test/test_lumilang_line_points.c",  # UI-50: test_lumilang_action.c's class, a line's drawn points read off the faked draw
    "panel/test/test_lumilang_input.c",  # UI-106: test_lumilang_swipe.c's class, a field tapped and its keyboard read off the faked tree
    "panel/test/test_lumilang_shift.c",  # UI-106: test_lumilang_input.c's class, the keyboard's capitals read off the faked tree
    "panel/test/test_lumilang_value_v5.c",  # FMT-29: test_lumilang_algo.c's class, a value string read off the faked tree
    "panel/test/test_lumilang_ease.c",  # UI-49: test_lumilang_swipe.c's class, an eased binding's frames read off the faked tree
    "panel/test/test_lumilang_press.c",  # UI-57: test_lumilang_ease.c's class, a drag's lift, tap and cancel read off the faked tree
    "panel/test/test_lumilang_bind.c",  # UI-141: test_lumilang_press.c's class, a bound control's finger and key commit read off the faked tree
    "panel/test/test_lumilang_fling.c",  # UI-91: test_lumilang_ease.c's class, a flung release read off the faked tree
    # DEV-49: test_lumilang_action.c's class again. lumilang.render()/lumilang.document() from a dev Python session are asked
    # "is the document I rendered on the tree, and only it" - the probe is the same lv_obj_get_user_data() walked over
    # lv_obj_get_child() that lumilang_dump.c and every checker above it use to find a widget, over panel/test's faked
    # LVGL. There is nothing to migrate it to: asking lumilang for the answer is what lumilang.document() already does: the
    # LVGL names are how the test reaches the widget to check against it.
    "plugin/test/test_cap_python_dev_render.c",
    # start()/broke()/passed()/world()/by_id()/render()/rebuilt() - the
    # harness test_lumilang_dev3.c and test_lumilang_repeat.c share rather than
    # each carrying its own copy (copycheck/jscpd caught the duplicate).
    # Same class as either file alone: the LVGL names here ARE the
    # rebuild-vs-patch assertion, with LVGL faked away.
    "panel/test/lumilang_test_util.h",
    # UI-157: lumilang_test_util.h's successor on the records build, the board its host tests run on: the real host
    # LVGL brought up as a port brings it up, the document read back only through lumilang_dump's records.
    "panel/test/lumilang_records_rig.c",
    "panel/test/lumilangprof/bench_lumilang.c",
]

# 4. Generated and vendored. Detected rather than listed where it can be:
#    lv_font_conv writes its own command line into the banner, so a font
#    table says it was generated and a hand-written file cannot claim to
#    have been. Empty since esp_lcd_qemu_rgb moved from a vendored copy
#    under panel/components/ to a component-manager dependency
#    (panel/main/idf_component.yml): its example app - the file this list
#    used to name - no longer sits in a git checkout to be scanned.
GENERATED_MARK = "--format lvgl"
VENDORED = []

# 5. The benchmark. vividbench.c renders gradients through LVGL configured
#    exactly the way the panel configures it (plugin/host/lv_target_config.h)
#    and measures what LVGL's own draw costs; research/vivid.md's published
#    figures were computed with it and lumilang/test_displaysim.py asserts
#    against them. Putting it behind lumilang would measure lumilang instead - its
#    own ALLOW reason said so, which is how it was found. The dependency is
#    the subject of the measurement, so unlike an allowlist entry there is no
#    day on which this stops being true, and it does not belong in a number
#    that is supposed to reach zero.
#
#    panel/test/lvglcmp/ is the same class, and it is the clearest case of it
#    in the tree: the whole point of that harness is to draw one screen twice,
#    once from a LumiLang document and once as hand-written lv_*() calls, into
#    framebuffers that must hash identically - and then price the difference.
#    `arm_raw.c` names LVGL *because that is the thing being measured*; asking
#    it to go through lumilang would delete the measurement. `cmp_main.c` owns the
#    display and the pool sampling and `cmp_tree.c` walks the built tree, both
#    shared by every arm so that a difference in a figure is a difference in
#    the arm; `arm_lumilang.c` reaches lvgl.h only for lv_color_t and the
#    find-by-id walk the scroll step needs. Like vividbench.c there is no day
#    on which this stops being true, so it is a class and not a migration.
#    ~/research/reports/lumilang-vs-raw-lvgl.md is what it produced.
BENCHMARK = [
    "lumilang/vivid/vividbench.c",
    "panel/test/lvglcmp/cmp_main.c",
    "panel/test/lvglcmp/cmp_tree.c",
    "panel/test/lvglcmp/arm_lumilang.c",
    "panel/test/lvglcmp/arm_raw.c",
    # The flash comparison app (flashcompare): LVGL linked on a chip, raw and behind LumiLang, is its subject.
    "panel/test/lvglcmp/chip/main/chip_main.c",
    "panel/test/lvglcmp/chip/main/raw_tier.c",
    # Measures nothing, but by the same argument: LVGL as patched (panel/main/patches/lvgl/) is its subject.
    "panel/test/test_lvgl_patches.c",
    # LVGL's own I1 draw buffer, palette first, is its subject (HW-23).
    "panel/test/test_epd_frame.c",
    # LVGL's own invalidation and refresh are what it counts (UI-92).
    "plugin/host/render/host_inval.inc",
    # LVGL's own RGB565 blend loops are what it compares the vector ones against (UI-95).
    "panel/test/blend_pie/main/test_blend_pie.c",
    # LVGL's own pool, as patched, is what it sizes and reads back with lv_mem_monitor (HW-55).
    "panel/test/pool_s3/main/test_pool_s3.c",
    # The renderer's fuzz targets (DEV-21): real LVGL under ASan is half of what a hostile document reaches.
    "lumilang/fuzz/fuzz_lumilang.c",
    # #included by it for patchperf: LVGL's own invalidations and widget creations are what it counts (CI-33).
    "lumilang/fuzz/patch_cost.inc",
    # LVGL's pool for them, a malloc per block so ASan sees each, the board's 96 KB still its limit.
    "lumilang/fuzz/lv_mem_core_fuzz.c",
    # LVGL's own invalidations, flushes and pool are what it counts for them and render_harness (MEA-8).
    "lumilang/fuzz/cost_probe.c",
    "lumilang/fuzz/cost_probe.h",
]

# --- the ratchet -----------------------------------------------------------

# Every file in the bound projects that breaks the rule today, with why it
# is not one of the five classes above and the route that takes it off the
# list. Retiring a `migrate` entry is two edits - delete the line, decrement
# the number below - and the check will not let it be only one of them: an
# entry whose file no longer names LVGL fails.
#
# The list can only get shorter. A new file here is a diff that says out
# loud that the fleet's rendering boundary was widened.
MIGRATE = "migrate"   # the file keeps its job and stops naming LVGL
DELETE = "delete"     # the file stops existing, once lumilang covers its work

ALLOW = {
    # The panel's own screens. UI-10 says these are documents; they are
    # LVGL. The largest and most valuable group to migrate, and the one
    # this contract was really asked for.
    "panel/main/ui_wifi.c": (MIGRATE,
        "the provisioning screens are lumilang documents (UI-10); what is left "
        "is scan and join timers, a screen-identity check and LV_SYMBOL_* "
        "codepoints"),
    "panel/main/ui_settings.c": (MIGRATE,
        "the settings sheet, built widget by widget (UI-10); the body is "
        "already a lumilang document and what is left is the lv_layer_top() "
        "holder around it"),
    "panel/main/ui_clock.c": (MIGRATE,
        "the idle clock, built widget by widget (UI-10); every site is a "
        "redraw timer, a screen-identity check or an LV_SYMBOL_* codepoint"),
    "panel/main/ui_lock.c": (MIGRATE,
        "the lock screen, built widget by widget (UI-10); same shape as the "
        "clock"),

    # System chrome the core draws. UI-6 says the way out of an app belongs
    # to the system, and today the system draws it with lv_obj_create()
    # rather than by rendering a document of its own.
    "panel/main/navbar.c": (MIGRATE,
        "the navigation bar draws itself in LVGL rather than in lumilang (UI-6)"),
    "panel/main/fps_overlay.c": (MIGRATE,
        "the debug FPS chart counts the display's refreshes and draws an "
        "lv_chart directly (UI-33) - LumiLang has no chart node kind, and this "
        "is a debug overlay rather than something a document renders, the "
        "same class as navbar.c one line up"),

    # Boot and the control channel.
    "panel/main/main.c": (MIGRATE,
        "the boot check reads lv_screen_active() to learn whether the first "
        "render was refused - lumilang.h documents this caller by name (DEV-9); "
        "13 of its 15 sites are already port-legal"),
    "panel/main/ctrl_channel.c": (MIGRATE,
        "walks the built tree and injects synthetic input for the control "
        "channel, rather than asking lumilang_dump for either"),
    "panel/main/panel_proof.c": (MIGRATE,
        "the setup's QR proof (HW-39) draws its modules as whole-pixel rectangles straight onto "
        "lv_layer_top(): as a document it would be one widget per run of modules, about 330 "
        "objects against the round board's 48 KB pool; migrates once lumilang has a node that "
        "draws a 1-bit bitmap 1:1"),
    "panel/main/panel_confirm.c": (MIGRATE,
        "the board-settings test (HW-73) shows one target at a time on lv_layer_top() and reads every pointer "
        "press, hit or miss, with its time and place, from the input device; migrates once lumilang has a named "
        "system layer and a press event carrying its point"),
    "panel/main/confirm_pattern.c": (MIGRATE,
        "the board-settings test's picture (HW-73, HW-106): corner targets, marks, the code and a one-bit dither "
        "strip drawn straight into the confirm layer, split from panel_confirm.c so a host test renders it; "
        "migrates with it, once lumilang has a named system layer and a node that draws a 1-bit bitmap 1:1"),
    "panel/main/confirm_pattern.h": (MIGRATE,
        "the picture's lv_obj_t handles; goes with confirm_pattern.c"),
    "panel/main/net_console.c": (MIGRATE,
        "draws the on-glass console overlay directly on lv_layer_top()"),
    "panel/main/ui_recycler.c": (MIGRATE,
        "the swipe strip (UI-23) builds its own screen, a scrolling track, "
        "two panes and a sizer, and reads lv_obj_get_scroll_x() to know which "
        "pages to realise. It is here with a route rather than a shrug: the "
        "strip is already expressible as a lumilang document - SPEC.md's "
        "`scroll: x` with `snap: child` on a `row`, whose children are "
        "full-size pages - and what stands in the way is two additions to "
        "lumilang.h. One is a node lookup by id, so lumilang_load_into() can be "
        "pointed at a page; ctrl_channel.c hand-walks the tree for exactly "
        "that and is on this list one line up for it, so the lookup retires "
        "part of two entries. The other is a settle notification saying which "
        "page the snap landed on - `emit_change` already exists for a value "
        "and a scrolling container that emits its settled child is the same "
        "idea. With both, this file keeps only which two pages hold "
        "documents, which is the one thing that is genuinely its own"),

    # The host tiers. plugin/host/board/ is the port and is above; these
    # are the tiers that drive a built tree from outside it.
    "plugin/host/render/host_render.c": (MIGRATE,
        "tier 2 brings LVGL up itself and then walks the tree it rendered; "
        "20 of its 32 sites are already port-legal, so it reclassifies into "
        "the port once the walk goes"),
    "plugin/host/os/host_scenario.c": (MIGRATE,
        "a scenario finds and taps widgets by walking lv_obj_t children"),
    "plugin/host/os/host_os.c": (MIGRATE,
        "reports pool state and forces a refresh between scenario steps"),
    "plugin/host/os/host_os_env.c": (MIGRATE,
        "reads lv_mem_monitor() for the harness's own environment report"),
    "lumilang/render_harness/render_harness.c": (MIGRATE,
        "the build-once static-document render tool (UI-27): bringing the "
        "display up, flushing and ticking are already port-legal; what is "
        "not is the same by-id tree walk host_render.c's own entry above "
        "already carries (there for --scroll, here for the id-named runtime "
        "image overlay this file's header documents), plus creating an "
        "lv_image_t widget directly rather than through a LumiLang node kind - "
        "a deliberate choice, argued at length in this file's own header, "
        "over adding a schema/dispatch node kind to the one renderer every "
        "panel in the fleet also compiles (the K_* bitmask itself widened "
        "to a uint16_t, issue #331, so is no longer the objection) for a "
        "capability no shipped panel needs. Migrates once "
        "lumilang.h grows a node lookup by id (the same primitive "
        "host_render.c's entry asks for) that hands back a positionable "
        "child slot an image could be dropped into from outside this walk"),

    # Route 2. These come off the list by being deleted rather than by being
    # migrated - which is a thing an allowlist should be able to say, and
    # the reason the two counts below are separate. Ranked by how much LVGL
    # each takes with it, they are also lumilang's coverage roadmap.
    "panel/main/panel_gesture.c": (DELETE,
        "the gesture overlay and edge strips draw themselves in LVGL (UI-3); "
        "the largest crossing in the tree and the one genuinely blocked - the "
        "drawing half goes when lumilang has a named system layer and declared "
        "transitions, and the recogniser remnant reclassifies into the port"),
}

# The size of the debt, kept as two numbers because it is two debts. Changing
# either is the point of it existing: it cannot be done without saying so
# here. EXPECTED_MIGRATE is work owed by the files' owners; EXPECTED_DELETE is
# a lumilang coverage gap, and the day lumilang covers it these files go away rather
# than getting rewritten.
#
# These two are the gate. The distinct LVGL names each entry still holds are
# printed beside them as the gauge, because a file only leaves ALLOW at zero:
# ui_clock.c and ui_lock.c are nine names each and most of the way out, and the
# file count reads the same as it did when they were thirty. A number that
# cannot move until the work is finished says nothing about whether the work is
# happening. Names per file, summed rather than unioned, so one file dropping a
# name another still uses reads as the progress it is.
EXPECTED_MIGRATE = 19
EXPECTED_DELETE = 1

INCLUDE = re.compile(r'^\s*#\s*include\s+[<"]([^>"]+)[>"]', re.M)
LVHEADER = re.compile(r'(^|/)(lvgl|lv_[a-z0-9_]+)\.h$')
SYMBOL = re.compile(r'\b(lv_[a-z0-9_]+|LV_[A-Z0-9_]+)\b')


def strip_comments(text):
    """csource.blank_c_comments_and_strings (tools/) - one pass blanks
    comments and string/char literals together; see that module's
    docstring for why (lizard's own tokenizer, not a hand-rolled regex)."""
    return csource.blank_c_comments_and_strings(text)


def under(rel, prefixes):
    return any(rel.startswith(p) for p in prefixes)


def sources():
    for r in ROOTS:
        base = ROOT / r
        if not base.exists():
            continue
        for f in sorted(base.rglob("*")):
            if f.suffix not in SUFFIXES or not f.is_file():
                continue
            if SKIP & set(f.relative_to(ROOT).parts):
                continue
            yield f


def lvgl_use(f):
    """(headers included, symbols named), comments never counted."""
    raw = f.read_text(errors="replace")
    body = strip_comments(raw)   # comments AND strings gone in one pass
    heads = [i for i in INCLUDE.findall(body) if LVHEADER.search(i)]
    syms = set(SYMBOL.findall(body))
    return heads, syms


def port_names_outside_surface(relative_path, symbols, fail):
    loose = sorted(symbol for symbol in symbols
                   if not symbol.startswith(PORT_PREFIXES)
                   and symbol not in PORT_NAMES)
    if loose:
        fail(f"{relative_path} is the port and names {loose}. Bringing LVGL up "
             f"is a display, an input device, a tick and the timer "
             f"loop, and that list is at the top of this file. "
             f"Anything else belongs behind lumilang, or the port's "
             f"surface grows here first - an exception with no width "
             f"is not a boundary.")


def unlisted_lvgl_use(relative_path, heads, symbols, fail):
    what = (f"includes {heads[0]}" if heads
            else f"names {sorted(symbols)[:4]}")
    fail(f"{relative_path} {what}. LVGL is the renderer's dependency, not the "
         f"panel's: a document arrives, lumilang lays it out, and "
         f"nothing above lumilang needs lv_obj_create() to exist "
         f"(UI-20). Render it from a lumilang document, or ask lumilang.h "
         f"for what you need. If it is genuinely the port, the "
         f"double, or generated, say which at the top of this file; "
         f"if it is none of those, it is a new exception and goes in "
         f"ALLOW with its reason and the count raised - which is a "
         f"diff that says the fleet's rendering boundary got wider.")


def stale_allow_entries(seen_allow, fail):
    """An ALLOW entry that is no longer true fails, so the list ratchets down instead of permitting.

    A `delete` entry whose file is gone has succeeded: it is returned as retired, not failed, and grants nothing.
    """
    retired = []
    for rel in sorted(set(ALLOW) - seen_allow):
        route, _ = ALLOW[rel]
        expected = EXPECTED_MIGRATE if route == MIGRATE else EXPECTED_DELETE
        name = "EXPECTED_MIGRATE" if route == MIGRATE else "EXPECTED_DELETE"
        if not (ROOT / rel).exists():
            if route == DELETE:
                retired.append(rel)
                continue
            fail(f"ALLOW names {rel} on the migrate route and it is not in "
                 f"this tree. A file that moved takes its exception with it "
                 f"or loses it; either way the line here is now a grant "
                 f"nobody meant to renew. If it was deleted rather than "
                 f"moved, then its route was `delete` and the line should "
                 f"have said so before it went.")
        else:
            fail(f"{rel} no longer names LVGL and is still in ALLOW. Delete "
                 f"the line and set {name} to {expected - 1}. A stale "
                 f"exception is worse than none, because it is the reason "
                 f"nobody looks again.")
    return retired


def allow_counts_match(fail):
    listed = {r: sum(1 for route, _ in ALLOW.values() if route == r)
              for r in (MIGRATE, DELETE)}
    for route, expect, name in ((MIGRATE, EXPECTED_MIGRATE, "EXPECTED_MIGRATE"),
                                (DELETE, EXPECTED_DELETE, "EXPECTED_DELETE")):
        if listed[route] != expect:
            fail(f"ALLOW lists {listed[route]} {route} entries and this file "
                 f"expects {name} = {expect}. The list may only shrink: if a "
                 f"file retired, lower the number in the same diff; if the "
                 f"boundary really has to widen, raise it and say why in the "
                 f"commit.")


def named_classes_exist(fail):
    for rel in RENDERER + PORT + BENCHMARK + [d for d in DOUBLE
                                              if not d.endswith("/")]:
        if not (ROOT / rel).exists():
            which = ("renderer" if rel in RENDERER else
                     "port" if rel in PORT else
                     "benchmark" if rel in BENCHMARK else "double")
            fail(f"{rel} is named as the {which} and is not in this tree. A "
                 f"class with no file behind it is an argument nobody can "
                 f"check.")


def check(fail):
    renderer, port, double, generated, benchmark = [], [], [], [], []
    allowed = {MIGRATE: {}, DELETE: {}}
    seen_allow = set()

    for f in sources():
        rel = f.relative_to(ROOT).as_posix()
        heads, syms = lvgl_use(f)
        if not heads and not syms:
            continue

        if rel in RENDERER:
            renderer.append(rel)
        elif rel in PORT:
            port.append(rel)
            port_names_outside_surface(rel, syms, fail)
        elif under(rel, DOUBLE):
            double.append(rel)
        elif rel in BENCHMARK:
            benchmark.append(rel)
        elif under(rel, VENDORED) or GENERATED_MARK in f.read_text(
                errors="replace")[:4096]:
            generated.append(rel)
        elif rel in ALLOW:
            allowed[ALLOW[rel][0]][rel] = len(syms)
            seen_allow.add(rel)
        else:
            unlisted_lvgl_use(rel, heads, syms, fail)

    retired = stale_allow_entries(seen_allow, fail)
    allow_counts_match(fail)
    named_classes_exist(fail)

    print(f"render boundary: {len(renderer)} renderer file(s), {len(port)} "
          f"port file(s), {len(double)} double, {len(generated)} generated or "
          f"vendored, {len(benchmark)} benchmark")
    report(allowed, retired)


def report(allowed, retired):
    """What the ledger says out loud, on every run, passing or not.

    Two populations in two sets of words, because a `delete` line is not debt
    owed by whoever owns the file. Each carries its file count - the gate,
    which cannot move until a file reaches zero - and the LVGL names still
    behind it, which is the gauge that can: ui_clock.c and ui_lock.c are nine
    names each and most of the way out, and the file count reads exactly as it
    did when they were thirty. Names per file, summed rather than unioned, so
    one file dropping a name another still uses reads as the progress it is.
    @req UI-20
    """
    print(f"migrate: {len(allowed[MIGRATE])} file(s) and "
          f"{sum(allowed[MIGRATE].values())} name(s) still speak LVGL and "
          f"should stop (expected {EXPECTED_MIGRATE}) - work owed by whoever "
          f"owns the file, and it can start today")
    for rel in sorted(allowed[MIGRATE]):
        print(f"  {rel} ({allowed[MIGRATE][rel]}): {ALLOW[rel][1]}")

    print(f"delete: {len(allowed[DELETE])} file(s) and "
          f"{sum(allowed[DELETE].values())} name(s) wait on lumilang coverage "
          f"before they can be removed (expected {EXPECTED_DELETE}) - a lumilang "
          f"coverage gap, not debt owed by the file's owner, and starting "
          f"these early entrenches a file that is scheduled to go")
    for rel in sorted(allowed[DELETE]):
        print(f"  {rel} ({allowed[DELETE][rel]}): {ALLOW[rel][1]}")

    if retired:
        print(f"retired: {len(retired)} delete-route file(s) are gone. Remove "
              f"their lines and set EXPECTED_DELETE to "
              f"{EXPECTED_DELETE - len(retired)}.")
        for rel in retired:
            print(f"  {rel}")


def main():
    bad = []
    check(bad.append)
    for msg in bad:
        print("\nFAIL " + msg)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
