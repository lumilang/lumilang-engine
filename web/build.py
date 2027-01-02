#!/usr/bin/env python3
# @req WEB-140
"""build - the browser package: the renderer as wasm32 modules, built from this repository alone, and the folder that `npm pack` takes.

    python3 web/build.py [OUT]            build every module, then assemble OUT (default web/build/package)
    python3 web/build.py --modules-only   the modules in web/build/modules, no folder
    python3 web/build.py --no-list        without the graphics-chip module (render-list.wasm and its painter)
    python3 web/build.py --check          build twice, each from nothing, and fail unless the files agree byte for byte

Three modules come out, all the same renderer (lumilang/engine, LVGL at host/deps/lvgl.json, the theme) behind one driver,
web/driver/host_render.c, whose live-frame protocol web/js/contexts.js and wasi.js speak:

    render.wasm       the density-2 module: every screen of two or three device pixels a CSS pixel, drawn on the processor
    render-1x.wasm    the same at density 1, for a page that draws every screen at one pixel a pixel
    render-list.wasm  the density-2 module at 32-bit colour that keeps each frame's draws as a list a WebGL2 painter draws (CAP-15)

The build is wasmsim's, moved here; what it reads of a host build (LVGL, its configuration and patches, LwJSON, the theme's
faces, the sources' list) is host/harness.py's, imported, never a second list. The wasi-sdk is pinned by $WASI_SDK
(default /opt/wasi-sdk/sdk) and its version is written to SOURCE.json. Nothing is cached: an object is made each run, so
a module is a function of the sources and the compiler alone, which --check holds.

Reproducibility: every path a __FILE__ or a debug line could carry is mapped (-ffile-prefix-map), a module is refused
when it still holds a build directory, objects are linked in a fixed order, the archive of LVGL is not used, the
timestamps of nothing go into any file (the tar `npm pack` makes is not this script's), and the strip and the custom
section are deterministic. No wasm file holds a date, a user or a host name.
"""
import argparse
import concurrent.futures
import hashlib
import importlib.util
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
spec = importlib.util.spec_from_file_location("host_harness", ROOT / "host" / "harness.py")
harness = importlib.util.module_from_spec(spec)
sys.modules["host_harness"] = harness
spec.loader.exec_module(harness)

HOST = harness.HOST
ENGINE = harness.ENGINE
LVGL = harness.LVGL_DEP.require()


def wasi_sdk():
    """$WASI_SDK, else /opt/wasi-sdk/sdk (a lab's), else the release web/deps/wasi-sdk.json pins, fetched once into tools/fetchdep.py's cache."""
    if os.environ.get("WASI_SDK"):
        return Path(os.environ["WASI_SDK"])
    if (Path("/opt/wasi-sdk/sdk") / "bin" / "clang").exists():
        return Path("/opt/wasi-sdk/sdk")
    try:
        fetched = harness.fetchdep.source_dir(HERE / "deps" / "wasi-sdk.json")
        # the release unpacks into one folder of its own (wasi-sdk-34.0-x86_64-linux/)
        return next((one for one in [fetched, *sorted(fetched.iterdir())] if (one / "bin" / "clang").exists()), fetched)
    except harness.fetchdep.FetchError as error:
        raise SystemExit(f"no wasi-sdk: set WASI_SDK, or fetch the pin: python3 tools/fetchdep.py web/deps/wasi-sdk.json\n  {error}")


WASI = wasi_sdk()
CC = str(WASI / "bin" / "clang")
STRIP = str(WASI / "bin" / "llvm-strip")
JOBS = harness.JOBS
OPT = os.environ.get("WASM_OPT", "-Os")
BUILD = HERE / "build"
WARN = ["-Wall", "-Wextra", "-Wno-unused-parameter"]
VERSION = (HERE / "VERSION").read_text().strip()


class Refused(Exception):
    pass


WARNED = []   # (source, the compiler's warnings): printed under --verbose, counted always


# What a wasm runtime of the browsers' reads, and the WAMR the checks used to run: no reference types and no overlong
# call_indirect encoding, so the module is the one the engine's own runner can load too. Nothing here narrows a browser.
WASM_FEATURES = ["-mno-reference-types", "-mno-call-indirect-overlong"]
SOURCE_FLAGS = ["-D__WASMSIM__=1", "-DLUMILANG_WEB=1", "-DLUMILANG_TRANSPARENT_GROUND=1", "-ffunction-sections", "-fdata-sections"]


def build_roots(build):
    """{directory a module build reads: the name a __FILE__ in the module gives it}."""
    return {ROOT: ".", LVGL: "lvgl", WASI: "wasi-sdk", build: "build"}


def path_flags(build):
    """No build directory in the module: a __FILE__ of another length moves the statics after it."""
    return [f"-ffile-prefix-map={directory}={name}" for directory, name in sorted(build_roots(build).items(), key=lambda item: len(str(item[0])))]


def refuse_build_directories(module, build):
    held = module.read_bytes()
    found = sorted(str(directory) for directory in build_roots(build) if f"{directory}/".encode() in held)
    if found:
        module.unlink()
        raise Refused(f"{module.name} holds the build directory {', '.join(found)}: a module must not depend on where it was built")


def lv_flags(config):
    return [f"-I{LVGL}", f"-I{LVGL / 'src'}", f"-I{LVGL.parent}", f"-include{config}", *harness.LV_ASSERT_FLAGS,
            *harness.PIXEL_METER_FLAGS, "-DLUMILANG_LV_NO_OBJECTS=1", "-DLUMILANG_LV_NO_UNREAD=1"]


def run(command):
    result = subprocess.run(command, capture_output=True, text=True)
    return result


def compile_all(units, flags, outdir, label):
    """units: (source, object name, extra flags). Objects in `units` order, every one compiled now."""
    outdir.mkdir(parents=True, exist_ok=True)
    errors = []

    def one(unit):
        source, name, extra = unit
        obj = outdir / (name + ".o")
        r = run([CC, "-c", str(source), "-o", str(obj)] + flags + extra)
        if r.returncode != 0:
            errors.append((source, r.stderr.strip()))
        elif r.stderr.strip():
            WARNED.append((source, r.stderr.strip()))
        return obj

    with concurrent.futures.ThreadPoolExecutor(max_workers=JOBS) as pool:
        objects = list(pool.map(one, units))
    if errors:
        source, message = errors[0]
        raise Refused(f"{label}: {harness.rel(source)} did not compile for wasm32\n{message}"
                      + (f"\n  ({len(errors) - 1} more failed)" if len(errors) > 1 else ""))
    return objects


def lvgl_objects(build, config, tag):
    units = [(path, f"{index:03d}_{path.stem}", extra) for index, (path, _, extra) in enumerate(harness.lvgl_units(LVGL))]
    flags = [OPT, "-std=gnu17", "-w", "--target=wasm32-wasip1"] + SOURCE_FLAGS + WASM_FEATURES + path_flags(build) + lv_flags(config)
    return compile_all(units, flags, build / f"lvgl{tag}", "lvgl")


def app_sources(extra):
    """The files a module links besides LVGL: the engine, its theme, the driver and the little of the panel's view layer the driver draws through."""
    engine = [ENGINE / name for name in ("lumilang.c", "lumilang_dump.c", "luminode.c", "luminode_merge.c",
                                         "generated/lumilang_words.c", "generated/lumilang_value.c", "lumibundle.c")]
    return (engine + [harness.PORT_HOST_SRC, harness.lwjson_source()]
            + [HERE / "view" / name for name in ("plug_doc.c", "plug_view.c", "theme_choice.c")]
            + harness.theme_sources() + extra
            + [HERE / "driver" / "host_render.c", HERE / "driver" / "web_stubs.c", HOST / "render" / "png_write.c",
               ROOT / "lumilang" / "render_harness" / "shim.c", HOST / "cmp_heap.c"])


def app_includes():
    return [HOST / "shim", HERE / "driver", HERE / "view", HOST / "render", HOST, *harness.ENGINE_INCS, harness.lwjson_dir(), harness.mdi_dir()]


# Every allocation the module makes goes through cmp_heap.c, so the heap figure a render reports is counted as lvglcmp counts it. @req CAP-6
HEAP_WRAP = ["-Wl,--wrap=malloc,--wrap=calloc,--wrap=realloc,--wrap=free,--wrap=strdup"]

# WEB-23 - what a context of the module owns: every writable static of the app's objects, swapped by the host with
# lumilang_ctx_select(). The theme, PNG and heap accounting are one per instance, and so are host_render.c's g_* and the three below.
CTX_SHARED_OBJS = {"png_write", "cmp_heap"}
CTX_SHARED_SYMS = {"s_res_line", "s_heap_at_mark", "s_software_dispatch"}   # the last: LVGL's one software unit calls the frame list in every context
MAP_STATIC = re.compile(r"^\s+([0-9a-f]+)\s+[0-9a-f]+\s+([0-9a-f]+)\s+\S*/app[^/]*/(?:\d+_)?(\w+)\.o:\(\.(?:data|bss)\.(\S+)\)$")


def ctx_table(mapfile, shared_objs):
    """The blocks, [address, bytes], of each run of per-context statics, from the link map."""
    runs = []
    for line in mapfile.read_text().splitlines():
        m = MAP_STATIC.match(line)
        if not m or m[3] in shared_objs:
            continue
        name = m[4].rsplit(".", 1)[-1]
        if name in CTX_SHARED_SYMS or name.startswith("g_"):
            continue
        runs.append((int(m[1], 16), int(m[2], 16)))
    blocks = []
    for address, size in sorted(runs):
        if blocks and address == blocks[-1][0] + blocks[-1][1]:
            blocks[-1][1] += size
        else:
            blocks.append([address, size])
    if not blocks:
        raise Refused(f"no per-context statics in {mapfile.name}: has the map's format changed?")
    return blocks


# Third-party material a link can bring in: the objects of a map that show it, and the word its NOTICE row starts with. The licences are
# read off here because the package distributes the compiled code; LVGL's own libs/ carry other licences each, so any of them is refused.
LVGL_OWN = {"lv_bin_decoder"}   # of src/libs, LVGL's own
MATERIAL = ((r"/lvgl[^/]*/\d+_", "LVGL"), (r"/app[^/]*/lwjson\w*\.o", "lwJSON"), (r"/lvgl[^/]*/\d+_lv_tlsf\.o", "TLSF"), (r"/lvgl[^/]*/\d+_lv_font_montserrat", "Montserrat"),
            (r"/app[^/]*/icons_compiled\.o:\(\.rodata\.mdi", "Material Design Icons"), (r"/libc\.a\(", "wasi-libc"), (r"/libc\.a\(", "cloudlibc"))
KNOWN_ARCHIVES = {"libc.a", "libm.a", "libclang_rt.builtins.a"}


def refuse_unnamed_material(mapfile, notice=None):
    """A module that links third-party code or faces without a row of NOTICE that names the package's modules is not built. @req WEB-141"""
    linked = mapfile.read_text()
    rows = [line for line in (notice or (ROOT / "NOTICE").read_text()).splitlines() if line.startswith("| ") and "web/build/package/render*.wasm" in line]
    missing = [word for pattern, word in MATERIAL if re.search(pattern, linked) and not any(row.startswith(f"| {word}") for row in rows)]
    libs = {source.stem for source, _, _ in harness.lvgl_units(LVGL) if "/src/libs/" in str(source)}
    missing += sorted({name for name in re.findall(r"/lvgl[^/]*/\d+_(\w+)\.o:", linked) if name in libs - LVGL_OWN})
    missing += sorted({name for name in re.findall(r"/lvgl[^/]*/\d+_(lv_font_\w+)\.o:", linked) if name not in ("lv_font_fmt_txt",) and "montserrat" not in name})   # another bundled face
    missing += sorted(set(re.findall(r"/(lib[\w.+-]+\.a)[(:]", linked)) - KNOWN_ARCHIVES)
    if missing:
        raise Refused(f"{mapfile.name}: NOTICE names no web/build/package/render*.wasm row for {', '.join(missing)}")


# The three modules: (file in the package, density 2?, frame list?).
MODULES = (("render.wasm", True, False), ("render-1x.wasm", False, False), ("render-list.wasm", True, True))


def module_parts(density, frame_list):
    """(LVGL configuration, tag, extra sources, extra flags) of a variant: the density adds the 2x faces, the list the 32-bit colour build and its sources."""
    config = harness.ref_lv_config("2x") if density else HOST / "lv_target_config.h"
    sources, flags, tag = [], [], "1x"
    if density:
        sources, flags, tag = sorted((HERE / "driver" / "hidpi" / "fonts").glob("*_2x.c")), ["-DLUMILANG_DENSITY=1"], "2x"
    if frame_list:
        config = harness.ref_lv_config("android-2x" if density else "android")
        sources = sources + [ENGINE / "lumilang_frame_list.c", ENGINE / "lumilang_frame_mesh.c", ROOT / "lumilang" / "frame_list" / "webgl" / "frame_list_wasm.c"]
        flags, tag = flags + ["-DLUMILANG_FRAME_LIST=1", "-DLUMILANG_FULL_COLOUR=1"], tag + "-list"
    return config, tag, sources, flags


def build_module(build, name, density, frame_list):
    config, tag, sources, more_flags = module_parts(density, frame_list)
    objects = lvgl_objects(build, config, tag)
    flags = ([OPT, "-std=gnu17"] + WARN + ["--target=wasm32-wasip1"] + SOURCE_FLAGS + WASM_FEATURES + path_flags(build)
             + [f"-I{p}" for p in app_includes()] + lv_flags(config) + more_flags)
    units = [(source, source.stem, []) for source in dict.fromkeys(app_sources(sources))]
    app = compile_all(units, flags, build / f"app-{tag}", "app")
    out = build / "modules" / f"unstripped-{name}"
    out.parent.mkdir(parents=True, exist_ok=True)
    mapfile = build / f"{name}.map"
    link = [CC, "--target=wasm32-wasip1", OPT, "-o", str(out)] + WASM_FEATURES + [str(o) for o in app + objects] \
        + ["-lm", "-Wl,--gc-sections", "-Wl,--export=__wasm_call_ctors", f"-Wl,-Map={mapfile}"] + HEAP_WRAP
    linked = run(link)
    if linked.returncode != 0:
        raise Refused(f"{name}: wasm link failed\n{linked.stderr.strip()}")
    refuse_build_directories(out, build)
    refuse_unnamed_material(mapfile)
    return out, ctx_table(mapfile, CTX_SHARED_OBJS | {t.stem for t in harness.theme_sources()})


def with_contexts(module, blocks):
    """MODULE's bytes with the table as the custom section contexts.js reads (written after stripping, which drops custom sections). WEB-23"""
    def leb(n):
        out = bytearray()
        while n > 0x7f:
            out.append(n & 0x7f | 0x80)
            n >>= 7
        return bytes(out) + bytes([n])
    name = b"lumilang.contexts"
    body = leb(len(name)) + name + json.dumps(blocks, separators=(",", ":")).encode()
    return module + b"\0" + leb(len(body)) + body


def build_modules(build, listed=True):
    """{file name: bytes} of the published modules, stripped, each with its context table."""
    shutil.rmtree(build, ignore_errors=True)
    build.mkdir(parents=True)
    made = {}
    for name, density, frame_list in MODULES:
        if frame_list and not listed:
            continue
        unstripped, blocks = build_module(build, name, density, frame_list)
        stripped = build / "modules" / name
        stripped_run = run([STRIP, "-o", str(stripped), str(unstripped)])
        if stripped_run.returncode != 0:
            raise Refused(f"llvm-strip failed on {name}\n{stripped_run.stderr.strip()}")
        made[name] = with_contexts(stripped.read_bytes(), blocks)
        stripped.write_bytes(made[name])
        print(f"{name}: {len(made[name]):,} B", flush=True)
    return made


def git(*words):
    return subprocess.run(["git", "-C", str(ROOT), *words], capture_output=True, text=True).stdout.strip()


def toolchain():
    """The compiler's own account of itself, from the wasi-sdk's VERSION file (its first line is the release) and `clang --version`."""
    version = run([CC, "--version"]).stdout.splitlines()[0]
    lines = (WASI / "VERSION").read_text().splitlines() if (WASI / "VERSION").exists() else []
    parts = dict(line.split(": ", 1) for line in lines[1:] if ": " in line)
    return {"compiler": version, "wasi-sdk": lines[0] if lines else None, **parts}


def package_json(listed):
    """package.json as the build writes it: private until the owner publishes, the version from web/VERSION. @req WEB-140 @req WEB-141"""
    exports = {".": {"types": "./index.d.ts", "default": "./index.js"},
               "./element": {"types": "./element.d.ts", "default": "./element-define.js"},
               "./worker": {"types": "./worker-engine.d.ts", "default": "./worker-engine.js"}, "./worker.js": "./worker.js",   # loaded only by a page that imports it
               "./react": {"types": "./react.d.ts", "default": "./react.js"},   # the only file that imports React, an optional peer
               "./wasi.js": "./wasi.js", "./contexts.js": "./contexts.js", "./places.js": "./places.js", "./render.wasm": "./render.wasm", "./render-1x.wasm": "./render-1x.wasm",
               "./package.json": "./package.json"}
    if listed:
        exports.update({"./render-list.wasm": "./render-list.wasm", "./chip": "./frame_list_painter.js"})
    return {"name": "lumilang-engine", "version": VERSION, "private": True, "type": "module", "license": "AGPL-3.0-only",
            "description": "The LumiLang renderer as WebAssembly with its browser host: one engine, many screens, as an element and a small JavaScript interface.",
            "sideEffects": ["./element-define.js", "./worker.js"], "types": "./index.d.ts", "exports": exports, "files": ["*"],
            "peerDependencies": {"react": ">=18"}, "peerDependenciesMeta": {"react": {"optional": True}}}


JS_NAMES = ("README.md", "wasi.js", "contexts.js", "args.js", "engine.js", "places.js", "touch.js", "worker.js", "worker-engine.js", "element.js", "element-define.js", "index.js", "react.js",
            "index.d.ts", "worker-engine.d.ts", "element.d.ts", "react.d.ts")
JS = tuple((name, HERE / "js" / name) for name in JS_NAMES)
CHIP = (("frame_list_painter.js", ROOT / "lumilang" / "frame_list" / "webgl" / "frame_list_painter.js"),
        ("frame_list.vert.glsl", ROOT / "lumilang" / "frame_list" / "shaders" / "frame_list.vert.glsl"),
        ("frame_list.frag.glsl", ROOT / "lumilang" / "frame_list" / "shaders" / "frame_list.frag.glsl"))


def assemble(out, modules, listed=True):
    """The package folder: modules, the host's JavaScript, the chip's files, the licences, package.json and SOURCE.json."""
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    files = dict(modules)
    for name, path in JS + (CHIP if listed else ()):
        files[name] = path.read_bytes()
    files["LICENSE"] = (ROOT / "LICENSE").read_bytes()
    files["NOTICE"] = (ROOT / "NOTICE").read_bytes()
    files["LICENSE-Apache-2.0"] = (ROOT / "licenses" / "Apache-2.0.txt").read_bytes()   # host/shim/esp_err.h is compiled into the modules (NOTICE)
    files["package.json"] = (json.dumps(package_json(listed), indent=2) + "\n").encode()
    hashed = {name: hashlib.sha256(data).hexdigest() for name, data in sorted(files.items())}
    source = {"version": VERSION, "engine": git("rev-parse", "HEAD"), "lvgl": json.loads((HOST / "deps" / "lvgl.json").read_text())["commit"],
              "toolchain": toolchain(), "command": "python3 web/build.py", "sha256": hashed}
    files["SOURCE.json"] = (json.dumps(source, indent=1, sort_keys=True) + "\n").encode()
    for name, data in sorted(files.items()):
        (out / name).write_bytes(data)
    return files


def check(listed):
    """Two builds from nothing, in two directories with different names, and every file the same: the reproducibility the package claims.
    Returns the first build's files, {name: bytes}."""
    with tempfile.TemporaryDirectory(prefix="lumilang-web-a-") as first, tempfile.TemporaryDirectory(prefix="lumilang-web-bb-") as second:
        one = assemble(Path(first) / "package", build_modules(Path(first) / "build", listed), listed)
        two = assemble(Path(second) / "package", build_modules(Path(second) / "build", listed), listed)
    differ = sorted(name for name in one.keys() | two.keys() if one.get(name) != two.get(name))
    for name in sorted(one):
        print(f"{'DIFFERS' if name in differ else 'same   '} {name}  {hashlib.sha256(one[name]).hexdigest()[:16]}  {len(one[name]):,} B")
    if differ:
        raise Refused(f"two builds differ in {', '.join(differ)}")
    print(f"reproducible: {len(one)} files, two builds, the same bytes")
    return one


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("out", nargs="?", default=str(BUILD / "package"))
    parser.add_argument("--no-list", action="store_true", help="without the graphics-chip module and its painter")
    parser.add_argument("--modules-only", action="store_true")
    parser.add_argument("--check", action="store_true", help="build twice from nothing and compare every file")
    parser.add_argument("--verbose", action="store_true", help="print the compiler's warnings (the engine's own, which the host build prints too)")
    args = parser.parse_args()
    try:
        if args.check:
            check(not args.no_list)
            return 0
        modules = build_modules(BUILD / "work", not args.no_list)
        if args.verbose:
            for source, text in WARNED:
                print(f"{harness.rel(source)}:\n{text}", file=sys.stderr)
        print(f"{len({source for source, _ in WARNED})} sources compiled with warnings (--verbose prints them)")
        if args.modules_only:
            return 0
        files = assemble(Path(args.out).resolve(), modules, not args.no_list)
        print(f"package: {args.out}, {len(files)} files, {sum(map(len, files.values())):,} B")
    except (Refused, harness.Refused) as error:
        print(f"refused: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
