#!/usr/bin/env python3
# @req UI-27
"""
build.py — compile and link render_harness, exactly once.

This is the compilation step the tool itself has none of: run this script
once, and the resulting binary (build/render_harness) answers any number of CLI renders or HTTP requests, for any document, without
ever invoking `cc` again. Re-run this script by hand after editing one of
this directory's own .c files, or after LVGL/lumilang.c change underneath it -
there is no watcher and no implicit rebuild, on purpose: a render tool that
silently recompiled on every request is the "even tinier... without
compilation" ask, defeated quietly.

Uses host/harness.py, the host build this repository keeps: build_lvgl() (LVGL compiled once into one .so, configured
from host/lv_target_config.h, the panel's LV_COLOR_DEPTH=16, so a render here shows the same RGB565 rounding a real
panel would) and theme_sources() (the compiled theme's faces, read out of lumilang/engine/sources.cmake). No plugin
runtime is linked. See render_harness.c's header and lumilang/CLAUDE.md's "Where the renderer is".
"""
import argparse
import importlib.util
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent   # the engine repository, also through the firmware's lumilang link
FRAME_LIST = ROOT / "lumilang" / "frame_list"
HOST = ROOT / "host"   # the host build of LVGL and the engine (host/harness.py)

spec = importlib.util.spec_from_file_location("host_harness", HOST / "harness.py")
harness = importlib.util.module_from_spec(spec)
sys.modules["host_harness"] = harness
spec.loader.exec_module(harness)

BUILD = HERE / "build"


# The parts of text input, fills and shadows that --minimal-inputs-paint leaves out (lumilang/engine/lumilang_parts.h).
SUBPARTS_LEFT_OUT = ("INPUT_SELECT", "INPUT_MULTISELECT", "INPUT_SEGMENTED", "INPUT_NUMBER", "INPUT_PATTERNS", "FILL_RADIAL", "FILL_GRAIN", "FILL_GLOW")


def part_variant(**parts):
    """The binary suffix and the -D flags of an image built with fewer parts: fewer fills (LUMILANG_FILL, UI-134), without
    shadows (LUMILANG_SHADOW, UI-137), without `cache` (LUMILANG_CACHE, UI-94), without e-paper (LUMILANG_EPAPER, UI-96), without a dense panel's larger text (LUMILANG_LARGE_TEXT, UI-237) or without the elastic scroll option (LUMILANG_OVERSCROLL, UI-198), or of the records-only build (LUMILANG_RECORDS, UI-157). Each part given is its own binary, render_harness-<part><n>, and the
    engine's LUMILANG_<PART>=<n>."""
    given = {name: value for name, value in parts.items() if value is not None}
    return "".join(f"-{name}{value}" for name, value in given.items()), [f"-DLUMILANG_{name.upper()}={value}" for name, value in given.items()]


SCENE_PARTS = ("TEXT", "SHADOWS", "LEADS", "PRESS", "TURN")   # lumilang_parts.h's LUMILANG_SCENE_<part>


def main(depth=None, sanitize=False, extra_srcs=(), variant="", fill=None, shadow=None, cache=None, trace=False, meter=True,   # namecheck: ok `sanitize` is the existing parameter
         epaper=None, records=None, label_check=False, overscroll=None, exact_motion=None, large_text=None, minimal=False,
         minimal_shapes=False, minimal_boxes=False, minimal_icons=False, minimal_controls=False, minimal_inputs_paint=False, scene_out=False, keep=(), frame_list=False):
    """Build render_harness, or - with `depth` - its full-colour-depth
    twin: the identical sources, LVGL configured at LV_COLOR_DEPTH=`depth`
    instead of the real panel's 16 (harness.ref_lv_config()), into its own
    binary and object directory so the two never share a stale object.
    No target this project ships is anything but 16-bit; a `depth` build
    exists to answer "does this survive at full colour", not to render
    anything a board would show - lumilang/vivid's banding measurements are
    the worked example.
    """
    if minimal or minimal_shapes or minimal_boxes or minimal_icons or minimal_controls:   # LumiLang-minimal (MEA-22): every optional part out, as lumilang/minimal builds the engine for a chip
        fill, shadow, cache, epaper = 0, 0, 0, 0
    if minimal_boxes:   # with ramps but no fill keys (LUMILANG_FILL_KEYS 0), as the Home Assistant cards build keeps them
        fill = 1
    if minimal_inputs_paint:   # the minimal engine with text input, fills, shadows, the faces, ease, timed and math, but none of their own parts (UI-208)
        fill, shadow, cache, epaper = 2, 1, 0, 0
    parts_suffix, parts_flags = part_variant(fill=fill, shadow=shadow, cache=cache, epaper=epaper, records=records,
                                             overscroll=overscroll, exact_motion=exact_motion, large_text=large_text)
    if minimal:   # `keep`: the parts of lumilang_parts.h it keeps, each in the binary's name (render_harness-minimal-face_title_22)
        parts_suffix = "-minimal" + "".join("-" + part.lower() for part in keep)
        parts_flags = parts_flags + ["-DLUMILANG_MINIMAL=1"] + [f"-DLUMILANG_{part}=1" for part in keep]
    if minimal_icons:   # and `image` kept without its own parts: pictures and their transform (UI-208); the grid, which stretches an image
        parts_suffix, parts_flags = "-minimal-icons", parts_flags + ["-DLUMILANG_MINIMAL=1", "-DLUMILANG_IMAGES=1", "-DLUMILANG_GRID=1"] + [
            f"-DLUMILANG_IMAGE_{part}=0" for part in ("PICTURES", "TRANSFORM")]
    if minimal_shapes:   # and shapes kept without their own parts: routes, flows, paths, text in a group, 3D scenes (UI-208)
        parts_suffix, parts_flags = "-minimal-shapes", parts_flags + ["-DLUMILANG_MINIMAL=1", "-DLUMILANG_SHAPES=1"] + [
            f"-DLUMILANG_{part}=0" for part in ("SCENE3D", "ROUTES", "FLOWS", "PATHS", "SHAPE_TEXT")]
    if minimal_boxes:   # and shapes kept as groups of boxes alone: no line or polygon, and so none of what draws as one (UI-208)
        parts_suffix, parts_flags = "-minimal-boxes", parts_flags + ["-DLUMILANG_MINIMAL=1", "-DLUMILANG_SHAPES=1"] + [
            f"-DLUMILANG_{part}=0" for part in ("LINES", "SHAPE_TEXT")]
    if minimal_controls:   # and the bar, the arc and a drag kept, but a slider, a toggle and a drag's own parts left out (UI-208)
        parts_suffix, parts_flags = "-minimal-controls", parts_flags + ["-DLUMILANG_MINIMAL=1", "-DLUMILANG_CONTROLS=1", "-DLUMILANG_DRAG=1"] + [
            f"-DLUMILANG_{part}=0" for part in ("SLIDER", "TOGGLE", "DRAG_POLAR", "DRAG_FLING", "DRAG_SPRING", "DRAG_THRESHOLD", "DRAG_EASE")]
    if minimal_inputs_paint:
        parts_suffix, parts_flags = "-minimal-inputs-paint", parts_flags + ["-DLUMILANG_MINIMAL=1", "-DLUMILANG_TEXT_INPUT=1", "-DLUMILANG_FACES=1",
            "-DLUMILANG_EASE=1", "-DLUMILANG_TIMED=1", "-DLUMILANG_MATH=1"] + [
            f"-DLUMILANG_{part}=0" for part in SUBPARTS_LEFT_OUT]
    if scene_out:   # a 3D scene without its parts (UI-208): what lumilang/test_minimal.py holds the refusals to
        parts_suffix, parts_flags = parts_suffix + "-scene-out", parts_flags + [f"-DLUMILANG_SCENE_{part}=0" for part in SCENE_PARTS]
    if frame_list:   # @req CAP-15 every draw into the list a graphics chip draws, at the phones' 32-bit colour
        depth, variant = "android", variant + "-list"
        extra_srcs = [*extra_srcs, harness.ENGINE / "lumilang_frame_list.c", harness.ENGINE / "lumilang_frame_mesh.c", FRAME_LIST / "test" / "frame_list_file.c"]
        parts_flags = parts_flags + ["-DLUMILANG_FRAME_LIST=1", f"-I{FRAME_LIST / 'test'}"]
    if label_check:
        variant += "-labels"
    suffix = (harness.depth_suffix(depth) + ("-san" if sanitize else "") + variant + parts_suffix
              + ("-trace" if trace else "") + ("" if meter else "-nometer"))
    # float-cast-overflow: gcc's undefined leaves it out, and a cast past an int's range is UB all the same (B-F04/B-F05)
    san = ["-fsanitize=address,undefined,float-cast-overflow", "-fno-omit-frame-pointer"] if sanitize else []
    exe = BUILD / f"render_harness{suffix}"
    lib = harness.build_lvgl(depth=depth)

    srcs = [
        harness.ENGINE / "lumilang.c",
        harness.ENGINE / "lumilang_dump.c",
        harness.ENGINE / "luminode.c",
        harness.lwjson_source(),
        harness.ENGINE / "luminode_merge.c",
        harness.ENGINE / "lumibundle.c",
        harness.ENGINE / "lumilazy.c",
        harness.PORT_HOST_SRC,
        harness.PORT_HOST / "lumibundle_host.c",
        harness.ENGINE / "generated" / "lumilang_words.c",
        harness.ENGINE / "generated" / "lumilang_value.c",
        harness.LVGL / "src" / "libs" / "lodepng" / "lodepng.c",
        HOST / "render" / "png_write.c",
        HERE / "shim.c",
        HERE / "dither.c",
        HERE / "render_harness.c",
        ROOT / "lumilang" / "fuzz" / "cost_probe.c",   # --counters (MEA-8)
    ] + harness.theme_sources() + list(extra_srcs) + ([HERE / "label_check.c"] if label_check else []) + ([] if sanitize else [HOST / "cmp_heap.c"])   # a caller's own additions, e.g. an internal tool
    if epaper == 0:   # the 1-bit faces left out as lumilang/ports/esp-idf leaves them, the Hearth cut named instead
        srcs = [source for source in srcs if not source.name.startswith("mono_d_")]
        parts_flags.append("-DLUMILANG_MONO_FACES=0")

    incs = [harness.HOST / "shim", harness.PANEL_MAIN, *harness.ENGINE_INCS, harness.lwjson_dir(), harness.mdi_dir(),
           HOST / "render", HERE, ROOT / "lumilang" / "fuzz",
           harness.LVGL / "src" / "libs" / "lodepng"]
    flags = ([harness.OPT, "-std=gnu17", "-g"] + harness.WARN
            + [f"-I{p}" for p in incs] + harness.lv_flags(depth) + san
            + ["-DLUMILANG_PAINT_CHECK=1"]   # host renders check paint_blend_plain never gets an opaque row
            + (["-DLUMILANG_DEBUG_HOOKS=1"] if extra_srcs and not frame_list else [])   # an internal tool's seams (WEB-22)
            + parts_flags + (["-DLABEL_CHECK=1"] if label_check else [])
            + (["-DLUMILANG_KEY_TRACE=1"] if trace else [])   # every key lumiv_get() finds, counted for --probe (FMT-24)
            + ([] if meter else ["-ULUMILANG_PIXEL_METER"]))   # the engine as a board's image has it, no pixel meter (MEA-8)

    # lodepng.c and render_harness.c are the only sources that read
    # LV_USE_LODEPNG - see render_harness.c's header for why this is a
    # per-file -D and not a change to lv_target_config.h (which is derived
    # from, and checked against, the real target's sdkconfig - PLG-21 - and
    # must not gain a host-only capability no board build asked for).
    lodepng_flag = ["-DLV_USE_LODEPNG=1", "-DLODEPNG_NO_COMPILE_ALLOCATORS"]
    per_src = {
        harness.LVGL / "src" / "libs" / "lodepng" / "lodepng.c": lodepng_flag,
        HERE / "render_harness.c": lodepng_flag,
    }

    units = [(s, s.stem, per_src.get(s, [])) for s in srcs]
    objs, built = harness.compile_all(units, flags, BUILD / f"obj{suffix}", "render_harness")
    # --counters' heap_built/heap_peak: every byte the engine holds, counted; never under ASan, whose redzones a header would hide
    counted = [] if sanitize else ["-Wl,--wrap=malloc,--wrap=calloc,--wrap=realloc,--wrap=free,--wrap=strdup"]
    # @req DES-4
    # label_check.c steers these two draw calls.
    if label_check:
        counted.append("-Wl,--wrap=lv_draw_label,--wrap=lv_draw_dispatch_wait_for_request")
    harness.link(objs, exe, extra=[str(lib), f"-Wl,-rpath,{lib.parent}", "-ldl"] + san + counted)   # -ldl: --split's libcrypto, zlib
    print(f"render_harness{suffix}: {len(objs)} objects, {built} compiled -> "
         f"{exe.relative_to(ROOT)}")
    return 0


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--depth", type=int, default=None,
                    help="build the full-colour-depth reference binary "
                         "(32 = ARGB/XRGB8888, no quantisation) instead of "
                         "the real render_harness")
    ap.add_argument("--sanitize", action="store_true",
                    help="build render_harness-san under ASan+UBSan, for lumilang/test_while.py --san")
    ap.add_argument("--fill", type=int, choices=(0, 1, 2), default=None,
                    help="build render_harness-fillN, an image that draws no fills (0), ramps only (1) or all (2)")
    ap.add_argument("--shadow", type=int, choices=(0, 1), default=None,
                    help="build render_harness-shadowN, an image built without shadows (0) or with them (1)")
    ap.add_argument("--cache", type=int, choices=(0, 1), default=None,
                    help="build render_harness-cacheN, an image built without the `cache` part (0) or with it (1)")
    ap.add_argument("--epaper", type=int, choices=(0, 1), default=None,
                    help="build render_harness-epaperN, an image built for colour glass alone (0) or with e-paper (1)")
    ap.add_argument("--overscroll", type=int, choices=(0, 1), default=None,
                    help="build render_harness-overscrollN, an image built without the scroll option `overscroll: bounce` (0) or with it (1)")
    ap.add_argument("--large-text", type=int, choices=(0, 1), default=None,
                    help="build render_harness-large_textN, an image without the larger text of a dense panel (0) or with it (1)")
    ap.add_argument("--records", type=int, choices=(0, 1), default=None,
                    help="build render_harness-records1, the records-only build every build is, under a name of its "
                         "own; 0, the object build, is refused (lumilang.c)")
    ap.add_argument("--exact-motion", type=int, choices=(0, 1), default=None, dest="exact_motion",
                    help="build render_harness-exact_motion1, which draws moving edges as at rest, as a phone's wallpaper does (UI-205)")
    ap.add_argument("--trace", action="store_true",
                    help="build render_harness-trace, whose --probe also counts the keys the renderer reads")
    ap.add_argument("--no-pixel-meter", action="store_true",
                    help="build render_harness-nometer, the engine without the pixel meter, as a board image has it (MEA-8)")
    ap.add_argument("--label-check", action="store_true", help="build render_harness-labels, whose --label-check names each text's contrast and covered ink (DES-4)")
    ap.add_argument("--frame-list", action="store_true", dest="frame_list",
                    help="build render_harness_android-list, which writes each frame's list for a graphics chip into $FRAME_LIST_OUT (CAP-15)")
    ap.add_argument("--minimal", action="store_true",
                    help="build render_harness-minimal, the engine with every optional part out (LUMILANG_MINIMAL, MEA-22)")
    ap.add_argument("--minimal-shapes", action="store_true", dest="minimal_shapes",
                    help="build render_harness-minimal-shapes, the minimal engine with shapes but none of its own parts (UI-208)")
    ap.add_argument("--minimal-boxes", action="store_true", dest="minimal_boxes",
                    help="build render_harness-minimal-boxes, the minimal engine with shapes groups of boxes alone and ramps without the fill keys (UI-208)")
    ap.add_argument("--minimal-icons", action="store_true", dest="minimal_icons",
                    help="build render_harness-minimal-icons, the minimal engine with `image` and the grid but none of the image's own parts (UI-208)")
    ap.add_argument("--scene-out", action="store_true", dest="scene_out",
                    help="build render_harness-scene-out, the full engine with every part of a 3D scene out (UI-208)")
    ap.add_argument("--minimal-controls", action="store_true", dest="minimal_controls",
                    help="build render_harness-minimal-controls, the minimal engine with a bar, an arc and a drag but none of a drag's own parts (UI-208)")
    ap.add_argument("--minimal-inputs-paint", action="store_true", dest="minimal_inputs_paint",
                    help="build render_harness-minimal-inputs-paint, the minimal engine with text input, fills, shadows, the faces, ease, timed and math, but none of their own parts (UI-208)")
    ap.add_argument("--keep", nargs="+", default=[], metavar="PART",
                    help="with --minimal, keep these parts of lumilang/engine/lumilang_parts.h (FACE_TITLE_22 GRID ...)")
    a = ap.parse_args()
    if a.keep and not a.minimal:
        ap.error("--keep names the parts a --minimal build keeps")
    flags_named = (ROOT / "lumilang" / "engine" / "lumilang_parts.h").read_text().split("#ifndef LUMILANG_")[1:]
    unknown = sorted(set(a.keep) - {flag.split()[0] for flag in flags_named})
    if unknown:
        ap.error(f"--keep names {' '.join(unknown)}, which lumilang/engine/lumilang_parts.h does not")
    sys.exit(main(a.depth, a.sanitize, fill=a.fill, shadow=a.shadow, cache=a.cache, trace=a.trace, meter=not a.no_pixel_meter,
                  epaper=a.epaper, records=a.records, label_check=a.label_check,
                  overscroll=a.overscroll, exact_motion=a.exact_motion, large_text=a.large_text, minimal=a.minimal, minimal_icons=a.minimal_icons, minimal_shapes=a.minimal_shapes, minimal_boxes=a.minimal_boxes,
                  minimal_controls=a.minimal_controls, minimal_inputs_paint=a.minimal_inputs_paint,
                  scene_out=a.scene_out, keep=a.keep, frame_list=a.frame_list))
