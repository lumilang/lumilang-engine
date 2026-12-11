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

CI runs this step only when a change touches what it reads, and otherwise restores the last build from the runner's ci-trees, built by
a job of any branch: `ci_when.py --kept` runs it anyway when that tree's record names other bytes, or none (tools/ci_kept.py).

Reuses, rather than reinvents, the two things plugin/host/harness.py already
gets right for a host-tier LVGL build: build_lvgl() (the real host LVGL,
compiled once into one .so, configured from plugin/host/lv_target_config.h -
this project's derived-from-the-target-sdkconfig LV_COLOR_DEPTH=16 - so a
render here shows the same RGB565 rounding a real panel would) and
theme_sources() (the compiled default theme's own six faces and derivation,
read out of lumilang/engine/sources.cmake rather than re-listed).
Imported from harness.py, not copied - and harness.py itself is untouched;
this file only reads functions off it.

What this links that harness.py's own tiers do not: nothing from
plugin/plugc.py's set resolution, no plugin.json, no capability, no
hostplug.h, no plugin runtime object at all. See render_harness.c's own
header for what that buys and lumilang/CLAUDE.md's "Where the renderer is" for
why lumilang.c is still the one true renderer to link against.
"""
import argparse
import importlib.util
import sys
from pathlib import Path

HERE = Path(__file__).absolute().parent
ROOT = HERE.parent.parent
PLUGIN_HOST = ROOT / "plugin" / "host"

spec = importlib.util.spec_from_file_location("host_harness", PLUGIN_HOST / "harness.py")
harness = importlib.util.module_from_spec(spec)
sys.modules["host_harness"] = harness
spec.loader.exec_module(harness)

BUILD = HERE / "build"


def part_variant(**parts):
    """The binary suffix and the -D flags of an image built with fewer parts: fewer fills (LUMILANG_FILL, UI-134), without
    shadows (LUMILANG_SHADOW, UI-137), without `cache` (LUMILANG_CACHE, UI-94), without e-paper (LUMILANG_EPAPER, UI-96) without the elastic scroll option (LUMILANG_OVERSCROLL, UI-198) or with every
    repeat expanded (LUMILANG_TEMPLATES, UI-59), or of the records-only build (LUMILANG_RECORDS, UI-157). Each part given is its own binary, render_harness-<part><n>, and the
    engine's LUMILANG_<PART>=<n>."""
    given = {name: value for name, value in parts.items() if value is not None}
    return "".join(f"-{name}{value}" for name, value in given.items()), [f"-DLUMILANG_{name.upper()}={value}" for name, value in given.items()]


def main(depth=None, sanitize=False, extra_srcs=(), variant="", fill=None, shadow=None, cache=None, trace=False, meter=True,   # namecheck: ok `sanitize` is the existing parameter
         epaper=None, records=None, templates=None, label_check=False, overscroll=None, exact_motion=None, minimal=False):
    """Build render_harness, or - with `depth` - its full-colour-depth
    twin: the identical sources, LVGL configured at LV_COLOR_DEPTH=`depth`
    instead of the real panel's 16 (harness.ref_lv_config()), into its own
    binary and object directory so the two never share a stale object.
    No target this project ships is anything but 16-bit; a `depth` build
    exists to answer "does this survive at full colour", not to render
    anything a board would show - lumilang/vivid's banding measurements are
    the worked example.
    """
    if minimal:   # LumiLang-minimal (MEA-22): every optional part out, as lumilang/minimal builds the engine for a chip
        fill, shadow, cache, epaper = 0, 0, 0, 0
    parts_suffix, parts_flags = part_variant(fill=fill, shadow=shadow, cache=cache, epaper=epaper, records=records,
                                             templates=templates, overscroll=overscroll, exact_motion=exact_motion)
    if minimal:
        parts_suffix, parts_flags = "-minimal", parts_flags + ["-DLUMILANG_MINIMAL=1"]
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
        harness.ENGINE / "luminode_merge.c",
        harness.ENGINE / "lumibundle.c",
        harness.ENGINE / "lumilazy.c",
        harness.PORT_HOST_SRC,
        harness.PORT_HOST / "lumibundle_host.c",
        harness.ENGINE / "generated" / "lumilang_words.c",
        harness.ENGINE / "generated" / "lumilang_value.c",
        harness.LVGL / "src" / "libs" / "lodepng" / "lodepng.c",
        PLUGIN_HOST / "render" / "png_write.c",
        HERE / "shim.c",
        HERE / "dither.c",
        HERE / "render_harness.c",
        ROOT / "lumilang" / "fuzz" / "cost_probe.c",   # --counters (MEA-8)
    ] + harness.theme_sources() + list(extra_srcs) + ([HERE / "label_check.c"] if label_check else []) + ([] if sanitize else [ROOT / "panel" / "test" / "lvglcmp" / "cmp_heap.c"])   # a caller's own additions, e.g. an internal tool
    if epaper == 0:   # the 1-bit faces left out as lumilang/ports/esp-idf leaves them, the Hearth cut named instead
        srcs = [source for source in srcs if not source.name.startswith("mono_d_")]
        parts_flags.append("-DLUMILANG_MONO_FACES=0")

    incs = [harness.HOST / "shim", harness.PANEL_MAIN, *harness.ENGINE_INCS, harness.lwjson_dir(), harness.mdi_dir(),
           PLUGIN_HOST / "render", HERE, ROOT / "lumilang" / "fuzz",
           harness.LVGL / "src" / "libs" / "lodepng"]
    flags = ([harness.OPT, "-std=gnu17", "-g"] + harness.WARN
            + [f"-I{p}" for p in incs] + harness.lv_flags(depth) + san
            + ["-DLUMILANG_PAINT_CHECK=1"]   # host renders check paint_blend_plain never gets an opaque row
            + (["-DLUMILANG_DEBUG_HOOKS=1"] if extra_srcs else [])   # an internal tool's seams (WEB-22)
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
    ap.add_argument("--records", type=int, choices=(0, 1), default=None,
                    help="build render_harness-records1, the records-only build every build is, under a name of its "
                         "own; 0, the object build, is refused (lumilang.c)")
    ap.add_argument("--exact-motion", type=int, choices=(0, 1), default=None, dest="exact_motion",
                    help="build render_harness-exact_motion1, which draws moving edges as at rest, as a phone's wallpaper does (UI-205)")
    ap.add_argument("--templates", type=int, choices=(0, 1), default=None,
                    help="build render_harness-templates0, an image that expands every repeat of a shapes group (0), "
                         "the oracle lumilang/test_template_break.py holds the template runs to")
    ap.add_argument("--trace", action="store_true",
                    help="build render_harness-trace, whose --probe also counts the keys the renderer reads")
    ap.add_argument("--no-pixel-meter", action="store_true",
                    help="build render_harness-nometer, the engine without the pixel meter, as a board image has it (MEA-8)")
    ap.add_argument("--label-check", action="store_true", help="build render_harness-labels, whose --label-check names each text's contrast and covered ink (DES-4)")
    ap.add_argument("--minimal", action="store_true",
                    help="build render_harness-minimal, the engine with every optional part out (LUMILANG_MINIMAL, MEA-22)")
    a = ap.parse_args()
    sys.exit(main(a.depth, a.sanitize, fill=a.fill, shadow=a.shadow, cache=a.cache, trace=a.trace, meter=not a.no_pixel_meter,
                  epaper=a.epaper, records=a.records, templates=a.templates, label_check=a.label_check,
                  overscroll=a.overscroll, exact_motion=a.exact_motion, minimal=a.minimal))
