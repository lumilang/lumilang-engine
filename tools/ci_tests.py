#!/usr/bin/env python3
"""ci_tests - the engine's test files, which CI shard runs each, and which run only where the panel firmware is.

    python3 tools/ci_tests.py check            exit 1 when a test file is in neither list, or a listed one is gone
    python3 tools/ci_tests.py list [K/N|alone|graphics] the commands of shard K of N, of ALONE or of GRAPHICS (TESTS without), one a line
    python3 tools/ci_tests.py run K/N|alone|graphics    build the renderer they need, then run them through tools/ci_par.py -j 1
    python3 tools/ci_tests.py run package              build the browser package (web/build.py), twice, and test it
    python3 tools/ci_tests.py run examples             build it once, pack it, and run the examples in a browser

ALONE need no lumilang-tools; the shards hold the rest, filled by the measured seconds below, longest first into
the emptiest shard, so the shards end together. GRAPHICS need a browser and OpenGL ES, which one job has.
TESTS run from this repository alone. PANEL names each test file that needs the panel firmware's tree (display-fleet:
plugins, the plugin harness, the wasm simulator, board data, panel tests); display-fleet runs those.
"""
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import ci_par  # noqa: E402

TEST_FILE = re.compile(r"(^|/)test_[^/]*\.(py|mjs)$")

# (command, seconds measured in a 16-CPU lab; the shard balance only needs the proportions)
TESTS = [
    ("python3 lumilang/test_example_labels.py", 168),   # on CI: 4 CPUs
    ("python3 lumilang/test_layer_dismiss.py", 51),
    ("python3 lumilang/test_paint.py", 49),
    ("python3 lumilang/test_lazy.py", 39),
    ("node lumilang/test_lumilangcheck.mjs", 35),
    ("python3 lumilang/test_scale.py", 25),
    ("python3 lumilang/test_theme.py", 23),
    ("python3 lumilang/test_shadow.py", 22),
    ("python3 lumilang/examples/garden/test_garden.py", 21),
    ("python3 lumilang/examples/test_keys_read.py", 21),
    ("python3 lumilang/test_paint_alloc.py", 21),
    ("python3 lumilang/test_scroll_elastic.py", 21),
    ("python3 lumilang/test_epaper_off.py", 20),
    ("python3 lumilang/test_bound_range.py", 17),
    ("python3 lumilang/test_ha_look.py", 17),
    ("python3 lumilang/test_reload.py", 14),
    ("python3 lumilang/test_lumilang.py", 12),
    ("python3 lumilang/test_minimal.py", 12),
    ("python3 lumilang/test_esphome_globals.py", 1),
    ("python3 lumilang/test_esphome_parts.py", 42),
    ("python3 lumilang/test_esphome_screen.py", 4),
    ("python3 lumilang/test_esphome_values.py", 3),
    ("python3 lumilang/test_glow_soft.py", 10),
    ("python3 lumilang/test_inline_style.py", 6),
    ("python3 lumilang/test_shapes.py", 6),
    ("python3 lumilang/test_uicheck.py", 4),
    ("python3 lumilang/test_leftovers.py", 2),
    ("python3 lumilang/examples/room_pixel/test_room_pixel.py", 3),
    ("python3 lumilang/test_percent_budget.py", 3),
    ("python3 lumilang/test_specification_layout.py", 3),
    ("python3 lumilang/examples/room_glass/test_room.py", 2),
    ("python3 lumilang/examples/room_iso/test_room.py", 2),
    ("python3 lumilang/examples/ha_controls/test_ha_controls.py", 2),
    ("python3 lumilang/examples/room_scene/test_room.py", 2),
    ("python3 lumilang/test_displaysim.py", 2),
    ("python3 lumilang/test_hostile_render.py", 2),
    ("python3 lumilang/test_faces.py", 1),
    ("python3 lumilang/test_libdoc.py", 2),
    ("python3 lumilang/test_overspecified_layout.py", 2),
    ("python3 lumilang/test_vocabulary_refusal.py", 2),
    ("python3 lumilang/examples/espresso/test_corner.py", 1),
    ("python3 lumilang/examples/std-instrument/test_identical.py", 1),
    ("python3 lumilang/fuzz/test_triage_file.py", 1),
    ("python3 lumilang/test_drag_path.py", 1),
    ("python3 lumilang/test_expression_logic.py", 1),
    ("python3 lumilang/test_focus_spatial.py", 1),
    ("python3 lumilang/test_hit_golden.py && node lumilang/test_hit_golden.mjs", 1),   # the .mjs reads what the .py writes
    ("python3 lumilang/test_image_pivot.py", 1),
    ("python3 lumilang/test_image_position.py", 1),
    ("python3 lumilang/test_keyboard_keys.py", 1),
    ("python3 lumilang/test_label_check.py", 1),
    ("python3 lumilang/test_motion.py", 1),
    ("python3 lumilang/test_patch_steps.py", 1),
    ("python3 lumilang/test_picture_in_layer.py", 1),
    ("python3 lumilang/test_pixel_mix.py", 1),
    ("python3 lumilang/test_route.py", 1),
    ("python3 lumilang/test_set_ease.py", 1),
    ("python3 lumilang/test_shared_kernels.py", 3),
    ("python3 lumilang/test_stretch_hug.py", 1),
    ("python3 lumilang/test_text_list.py", 1),
    ("python3 tools/lumilangdump/test_lumilangdump.py", 1),
    ("python3 tools/lumilangdump/test_ha_dump.py", 20),
    ("python3 tools/lumilangpack/test_lumilangpack.py", 1),
    ("node lumilang/examples/test_scenes_parity.mjs", 1),
    ("node lumilang/test_keyword_words.mjs", 1),
    ("python3 lumilang/examples/scene3d_text/test_scene3d_text.py", 1),
    ("python3 lumilang/fuzz/test_worst.py && python3 lumilang/fuzz/test_worst.py selftest", 1),
    ("python3 lumilang/render_harness/build.py --sanitize && python3 lumilang/fuzz/test_regress.py --no-boards", 30),
    ("python3 lumilang/test_bind_native.py", 1),
    ("python3 lumilang/test_each_layout.py", 1),
    ("python3 lumilang/test_focus_edit.py", 1),
    ("python3 lumilang/test_focus_keys.py", 1),
    ("python3 lumilang/test_focus_layers.py", 1),
    ("python3 lumilang/test_focus_mono.py", 1),
    ("python3 lumilang/test_fold.py", 1),
    ("python3 lumilang/test_ha_lib.py", 1),
    ("python3 lumilang/test_scroll_pull.py", 1),
    ("python3 lumilang/test_set_snapshot.py", 1),
    ("python3 lumilang/test_states.py", 1),
    ("python3 lumilang/test_text_label.py", 1),
    ("python3 lumilang/test_repeat_index.py", 1),
    ("python3 lumilang/test_computed_colour.py", 2),
    ("python3 lumilang/test_unrun_paths.py", 20),
    ("python3 lumilang/ports/esp-idf/test_parts_names.py", 1),
    ("python3 lumilang/minimal/test_log_level.py", 1),
    ("python3 host/test/test_stock_lvgl.py", 10),
    # The engine's C tests (host/test), each linked with the whole engine over the host LVGL; 30 s more for the first
    # in a job, which compiles the engine for them all.
    ("python3 host/test/test_lumilang_action.py", 2),
    ("python3 host/test/test_lumilang_bind.py", 2),
    ("python3 host/test/test_lumilang_cc.py", 1),
    ("python3 host/test/test_lumilang_drag.py", 12),
    ("python3 host/test/test_lumilang_ease.py", 1),
    ("python3 host/test/test_lumilang_expand.py", 18),
    ("python3 host/test/test_lumilang_expr.py", 3),
    ("python3 host/test/test_lumilang_fling.py", 1),
    ("python3 host/test/test_lumilang_global.py", 1),
    ("python3 host/test/test_lumilang_guard.py", 23),
    ("python3 host/test/test_lumilang_hit.py", 1),
    ("python3 host/test/test_lumilang_input.py", 1),
    ("python3 host/test/test_lumilang_lifetime.py", 24),
    ("python3 host/test/test_lumilang_line_points.py", 1),
    ("python3 host/test/test_lumilang_list_rows.py", 3),
    ("python3 host/test/test_lumilang_local.py", 1),
    ("python3 host/test/test_lumilang_oom.py", 1),
    ("python3 host/test/test_lumilang_picture_age.py", 3),
    ("python3 host/test/test_lumilang_picture_source.py", 23),
    ("python3 host/test/test_lumilang_press.py", 1),
    ("python3 host/test/test_lumilang_repeat.py", 2),
    ("python3 host/test/test_lumilang_scope.py", 14),
    ("python3 host/test/test_lumilang_scroll_room.py", 1),
    ("python3 host/test/test_lumilang_shapes.py", 5),
    ("python3 host/test/test_lumilang_shift.py", 2),
    ("python3 host/test/test_lumilang_round_fill.py", 1),
    ("python3 host/test/test_lumilang_snap.py", 1),
    ("python3 host/test/test_lumilang_stamp.py", 1),
    ("python3 host/test/test_lumilang_swipe.py", 1),
    ("python3 host/test/test_lumilang_templates.py", 39),
    ("python3 host/test/test_lumilang_value_corpus.py", 1),
    ("python3 host/test/test_lumilang_value_v5.py", 1),
    ("python3 host/test/test_luminode.py", 15),
    ("node lumilang/test_lumiexpr.mjs", 1),
    ("python3 host/test/test_strlcpy_compat.py", 1),
    ("python3 tools/test_fetchdep.py", 1),
    ("python3 tools/test_loopscan.py", 8),
    ("python3 tools/test_partgraph.py", 1),
    ("python3 tools/test_version.py", 1),
    ("python3 web/test/test_copies.py", 1),
]

# The job that has a browser and OpenGL ES (`run graphics`): the frame list, which no chip has (CAP-15).
GRAPHICS = [
    "python3 lumilang/frame_list/test/test_frame_list.py",
    "python3 lumilang/frame_list/test/test_frame_list_layers.py",
    "python3 lumilang/frame_list/test/test_frame_list_macro.py",
    "python3 lumilang/frame_list/test/test_frame_mesh.py",
]

# The commands that need no lumilang-tools: `run alone` runs them, in the job that reads no private submodule.
ALONE = {
    "python3 host/test/test_strlcpy_compat.py",
    "python3 tools/test_fetchdep.py",
    "python3 tools/test_loopscan.py",
    "python3 tools/test_partgraph.py",
    "python3 web/test/test_copies.py",
    "python3 lumilang/ports/esp-idf/test_parts_names.py",
    "python3 lumilang/minimal/test_log_level.py",
    "python3 host/test/test_stock_lvgl.py",
    "python3 lumilang/examples/scene3d_text/test_scene3d_text.py",
    "python3 lumilang/fuzz/test_triage_file.py",
    "python3 lumilang/test_bind_native.py",
    "python3 lumilang/test_displaysim.py",
    "python3 lumilang/test_drag_path.py",
    "python3 lumilang/test_each_layout.py",
    "python3 lumilang/test_epaper_off.py",
    "python3 lumilang/test_expression_logic.py",
    "python3 lumilang/test_focus_edit.py",
    "python3 lumilang/test_focus_keys.py",
    "python3 lumilang/test_focus_layers.py",
    "python3 lumilang/test_focus_mono.py",
    "python3 lumilang/test_focus_spatial.py",
    "python3 lumilang/test_fold.py",
    "python3 lumilang/test_glow_soft.py",
    "python3 lumilang/test_ha_lib.py",
    "python3 lumilang/test_image_pivot.py",
    "python3 lumilang/test_keyboard_keys.py",
    "python3 lumilang/test_label_check.py",
    "python3 lumilang/test_libdoc.py",
    "python3 lumilang/test_paint_alloc.py",
    "python3 lumilang/test_patch_steps.py",
    "python3 lumilang/test_percent_budget.py",
    "python3 lumilang/test_picture_in_layer.py",
    "python3 lumilang/test_pixel_mix.py",
    "python3 lumilang/test_scroll_elastic.py",
    "python3 lumilang/test_scroll_pull.py",
    "python3 lumilang/test_set_ease.py",
    "python3 lumilang/test_set_snapshot.py",
    "python3 lumilang/test_shared_kernels.py",
    "python3 lumilang/test_shapes.py",
    "python3 lumilang/test_states.py",
    "python3 lumilang/test_stretch_hug.py",
    "python3 lumilang/test_text_label.py",
    "python3 lumilang/test_text_list.py",
    "python3 lumilang/test_repeat_index.py",
    "python3 lumilang/test_computed_colour.py",
    "python3 lumilang/test_unrun_paths.py",
    "python3 lumilang/fuzz/test_worst.py && python3 lumilang/fuzz/test_worst.py selftest",
}

# The job that builds the browser package (`run package`): the WebAssembly modules and the folder `npm pack` takes, built twice
# for the same bytes (web/build.py). It needs the wasi-sdk, which web/build.py fetches at web/deps/wasi-sdk.json's pin.
PACKAGE = ["python3 web/test/test_package.py"]

# The job that runs the package's examples in a browser (`run examples`): the package built, packed, installed into each example (plain HTML, Vite with
# TypeScript, React with Vite, React rendered on a server), built and driven in headless Chromium. It needs node 20 and the browser: `npx playwright install --with-deps chromium`.
EXAMPLES = ["python3 web/build.py", "node web/test/test_engine.mjs web/build/package", "node web/test/browser/test_examples.mjs web/build/package",
            "node web/test/browser/test_touch.mjs web/build/package"]

# Test files run by hand, each with what it needs that no job has.
BY_HAND = {
    "web/test/test_same_pixels.py": "draws every document with the package's modules and with another build's, which a reference directory supplies (web/test/test_same_pixels.py --against DIR)",
}

_PLUGIN_HARNESS = "renders through display-fleet's plugin harness (plugin/host/harness.py render <plugin>)"
_WASM = "drives the wasm simulator display-fleet builds (tools/websim, tools/wasmsim)"
PANEL = {
    "lumilang/examples/animations/test_animations.mjs": _WASM,
    "lumilang/examples/heatpump_house/test_taps.mjs": _WASM,
    "lumilang/examples/living_room/test_taps.mjs": _WASM,
    "lumilang/examples/pages/test_pages.mjs": _WASM,
    "lumilang/examples/room_glass/test_room.mjs": _WASM,
    "lumilang/examples/room_scene/test_room.mjs": _WASM,
    "lumilang/examples/thermostat/test_thermostat.mjs": _WASM,
    "lumilang/examples/watch-launcher/test_tap.mjs": _WASM,
    "lumilang/examples/energy_house/test_energy_house.py": _PLUGIN_HARNESS,
    "lumilang/examples/heatpump_house/test_boards.py": _PLUGIN_HARNESS,
    "lumilang/examples/hero-calendar/test_hero.py": _PLUGIN_HARNESS,
    "lumilang/examples/living_room/test_boards.py": _PLUGIN_HARNESS,
    "lumilang/examples/sonos_mixer/test_sonos_mixer.py": _PLUGIN_HARNESS,
    "lumilang/examples/watch-launcher/test_launcher.py": _PLUGIN_HARNESS,
    "lumilang/examples/weather-epaper/test_weather.py": _PLUGIN_HARNESS,
    "lumilang/test_arc.py": _PLUGIN_HARNESS,
    "lumilang/test_colour_format.py": _PLUGIN_HARNESS,
    "lumilang/test_image.py": _PLUGIN_HARNESS,
    "lumilang/test_layout.py": _PLUGIN_HARNESS,
    "lumilang/test_line.py": _PLUGIN_HARNESS,
    "lumilang/test_shadow_torture.py": _PLUGIN_HARNESS,
    "lumilang/test_while.py": _PLUGIN_HARNESS,
    "lumilang/test_while_edges.py": _PLUGIN_HARNESS,
    "lumilang/examples/test_example_scope.py": "reads display-fleet's board data (tools/fleetboards.py, boards/)",
    "lumilang/fuzz/test_differential.py": "reads the panel's sdkconfig of each image class (panel/sdkconfig.*)",
    "lumilang/test_full_colour.py": "samples display-fleet's benchmark band (tools/corpus_parity.py, tools/lvbase.py)",
    "tools/lumilangdump/test_lumilangdump.mjs": "taps through the panel's touch test (panel/test/touch_panel.mjs)",
}

# The renderer variants a test runs and does not build itself; every shard builds the plain one first.
NEEDS = {
    "test_bound_range.py": "--sanitize",
    "test_reload.py": "--sanitize",
    "test_label_check.py": "--label-check",
    "test_example_labels.py": "--label-check",
    "test_minimal.py": "--minimal",
    "test_frame_list.py": "--frame-list",
}


def with_builds(commands):
    """The build.py runs these commands need, first and in order, then the commands."""
    flags = sorted({flag for command in commands for name, flag in NEEDS.items() if name in command})
    return [" ".join(["python3 lumilang/render_harness/build.py", flag]).strip() for flag in [""] + flags] + commands


def test_files():
    listed = subprocess.run(["git", "ls-files"], cwd=ROOT, capture_output=True, text=True, check=True).stdout.split()
    return sorted(path for path in listed if TEST_FILE.search(path) and not path.startswith("lumilang-tools/"))


def check():
    named = " ".join([command for command, _ in TESTS] + GRAPHICS + PACKAGE + EXAMPLES)
    problems = [f"{path}: in none of TESTS, GRAPHICS, PACKAGE, BY_HAND and PANEL of tools/ci_tests.py" for path in test_files()
                if path not in named and path not in PANEL and path not in BY_HAND]
    problems += [f"{path}: listed in BY_HAND, and not in the repository" for path in BY_HAND if not (ROOT / path).exists()]
    problems += [f"{path}: listed in PANEL, and not in the repository" for path in PANEL if not (ROOT / path).exists()]
    problems += [f"{command}: in ALONE, and not in TESTS" for command in sorted(ALONE - {command for command, _ in TESTS})]
    problems += [f"{word}: listed in TESTS or GRAPHICS, and not in the repository" for command in [command for command, _ in TESTS] + GRAPHICS + PACKAGE + EXAMPLES
                 for word in command.split() if TEST_FILE.search(word) and not (ROOT / word).exists()]
    print("\n".join(problems) or f"ci_tests: {len(test_files())} test files, {len(TESTS) + len(GRAPHICS)} commands here, {len(PANEL)} in display-fleet")
    return 1 if problems else 0


def shard(spec):
    """GRAPHICS's or ALONE's commands, or those of shard K of N of the rest: longest first, each into the shard with the fewest seconds so far."""
    if spec == "graphics":
        return GRAPHICS
    if spec == "alone":
        return [command for command, _ in TESTS if command in ALONE]
    index, count = (int(part) for part in spec.split("/"))
    if not 1 <= index <= count:
        sys.exit(f"ci_tests: shard {spec} is not K/N with 1 <= K <= N")
    loads = [[0, []] for _ in range(count)]
    for command, seconds in sorted((test for test in TESTS if test[0] not in ALONE), key=lambda test: -test[1]):
        emptiest = min(loads, key=lambda load: load[0])
        emptiest[0] += seconds
        emptiest[1].append(command)
    return loads[index - 1][1]


def main(argv):
    if argv[:1] == ["check"]:
        return check()
    if argv[:1] == ["list"]:
        print("\n".join(shard(argv[1]) if len(argv) > 1 else [command for command, _ in TESTS]))
        return 0
    if argv[:2] == ["run", "package"]:
        return ci_par.run(PACKAGE, 1, 1500)
    if argv[:2] == ["run", "examples"]:
        return ci_par.run(EXAMPLES, 1, 1500)
    if argv[:1] == ["run"] and len(argv) == 2:
        return ci_par.run(with_builds(shard(argv[1])), 1, 600)
    print(__doc__, file=sys.stderr)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
