#!/usr/bin/env python3
# @req WEB-140
"""The browser package: built twice for the same bytes, and what it holds is what it says.

    python3 web/test/test_package.py [--no-list]

Builds the package twice from nothing (web/build.py --check) and reads the first: its files and their hashes in
SOURCE.json, package.json (private, the version of web/VERSION), every module's imports and exports and its table of
per-context statics, that no module or file holds a build directory, that each module draws a picture, and that the
chip's own build (the engine's source list) names nothing of web/. Needs the wasi-sdk (web/build.py says where it looks).
"""
import hashlib
import importlib.util
import json
import re
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
WEB = HERE.parent
ROOT = WEB.parent
spec = importlib.util.spec_from_file_location("web_build", WEB / "build.py")
build = importlib.util.module_from_spec(spec)
sys.modules["web_build"] = build
spec.loader.exec_module(build)

MODULES = ("render.wasm", "render-1x.wasm", "render-list.wasm")
EXPECTED = {"LICENSE", "LICENSE-Apache-2.0", "NOTICE", "SOURCE.json", "package.json", *build.JS_NAMES, "frame_list_painter.js",
            "frame_list.vert.glsl", "frame_list.frag.glsl", *MODULES}

INSPECT = """
import { readFileSync } from "node:fs";
const bytes = readFileSync(process.argv[1]);
const module = await WebAssembly.compile(bytes);
const sections = WebAssembly.Module.customSections(module, "lumilang.contexts");
console.log(JSON.stringify({
  imports: [...new Set(WebAssembly.Module.imports(module).map((i) => i.module))],
  exports: WebAssembly.Module.exports(module).map((e) => e.name),
  contexts: sections.length ? JSON.parse(new TextDecoder().decode(sections[0])) : null,
}));
"""


def inspect(path):
    out = subprocess.run(["node", "--no-warnings", "--input-type=module", "-e", INSPECT, str(path)], capture_output=True, text=True, check=True)
    return json.loads(out.stdout)


def notice_names_every_font():
    """NOTICE's table names each font file the modules hold (web/driver/hidpi/fonts), by its brace patterns."""
    import fnmatch, re
    def expand(pattern):
        match = re.search(r"\{([^{}]*)\}", pattern)
        if not match:
            return [pattern]
        return [item for choice in match.group(1).split(",") for item in expand(pattern[:match.start()] + choice + pattern[match.end():])]
    patterns = [one for cell in (ROOT / "NOTICE").read_text().splitlines() if cell.startswith("|")
                for part in cell.split("|")[1:-1] for piece in part.split(", ") if "web/driver/hidpi/fonts/" in piece for one in expand(piece.strip())]
    missing = [path.name for path in sorted((ROOT / "web" / "driver" / "hidpi" / "fonts").glob("*.c"))
               if not any(fnmatch.fnmatch(f"web/driver/hidpi/fonts/{path.name}", pattern) for pattern in patterns)]
    assert not missing, f"NOTICE does not name {missing}"


def a_link_of_unnamed_material_is_refused():
    """web/build.py's guard, on constructed link maps: what NOTICE names passes, what it does not is refused by name."""
    named = "| TLSF | web/build/package/render*.wasm |\n| LVGL | web/build/package/render*.wasm |\n| Montserrat | web/build/package/render*.wasm |"
    known = "/b/lvgl2x/001_lv_tlsf.o:(x)\n/b/lvgl2x/002_lv_font_montserrat_14.o:(x)\n/b/lvgl2x/003_lv_font_fmt_txt.o:(x)\n/b/lvgl2x/004_lv_font.o:(x)\n"
    with tempfile.TemporaryDirectory() as scratch:
        linkmap = Path(scratch) / "m.map"
        linkmap.write_text(known)
        build.refuse_unnamed_material(linkmap, named)
        for line, word, notice in ((known, "TLSF", named.replace("| TLSF", "| gone")), (known + "/s/libc.a(x.o):(x)", "wasi-libc", named), (known + "/s/libc++.a(x.o):(x)", "libc++.a", named),
                                   (known + "/s/libwasi-emulated-mman.a(x.o):(x)", "libwasi-emulated-mman.a", named), (known + "/b/lvgl2x/005_lv_font_unscii_8.o:(x)", "lv_font_unscii_8", named),
                                   (known + "/b/lvgl2x/006_lodepng.o:(x)", "lodepng", named)):
            linkmap.write_text(line)
            try:
                build.refuse_unnamed_material(linkmap, notice)
            except build.Refused as error:
                assert word in str(error), error
            else:
                raise AssertionError(f"{word} was linked without a NOTICE row and not refused")


def main():
    notice_names_every_font()
    a_link_of_unnamed_material_is_refused()
    listed = "--no-list" not in sys.argv
    files = build.check(listed)
    expected = EXPECTED if listed else {name for name in EXPECTED if name != "render-list.wasm" and not name.startswith("frame_list")}
    assert set(files) == expected, f"files {sorted(set(files) ^ expected)}"

    source = json.loads(files["SOURCE.json"])
    for name, data in files.items():
        if name != "SOURCE.json":
            assert source["sha256"][name] == hashlib.sha256(data).hexdigest(), f"SOURCE.json: {name} has other bytes"
    assert set(source["sha256"]) == expected - {"SOURCE.json"}, "SOURCE.json names other files"
    assert source["version"] == (WEB / "VERSION").read_text().strip() and len(source["engine"]) == 40

    package = json.loads(files["package.json"])
    assert package["private"] is True, "the package is private until the owner publishes"
    assert package["type"] == "module" and package["version"] == source["version"] and package["license"] == "AGPL-3.0-only"
    assert "dependencies" not in package and package["peerDependenciesMeta"] == {name: {"optional": True} for name in package["peerDependencies"]}, "no dependencies, and no peer an install must have"
    assert [name for name, data in files.items() if name.endswith(".js") and re.search(rb"from \"(?![./])", data)] == ["react.js"], "only react.js imports another package"
    for target in package["exports"].values():
        for path in (target.values() if isinstance(target, dict) else [target]):
            assert path.lstrip("./") in files, f"exports names {path}, which the package lacks"
    assert re.search(r'export const version = "%s";' % re.escape(source["version"]), files["engine.js"].decode()), "engine.js says another version than web/VERSION"
    assert package["sideEffects"] == ["./element-define.js", "./worker.js"] and "define" not in files["index.js"].decode().replace("defineLumilangScreen", ""), "only element-define.js and the worker's own file have an effect"

    with tempfile.TemporaryDirectory() as scratch:
        scratch = Path(scratch)
        for name in [m for m in MODULES if m in files]:
            (scratch / name).write_bytes(files[name])
            facts = inspect(scratch / name)
            assert facts["imports"] == ["wasi_snapshot_preview1"], f"{name} imports {facts['imports']}"
            for needed in ("lumilang_frame", "lumilang_ctx_select", "lumilang_ctx_redraw", "lumilang_fb", "memory", "__wasm_call_ctors"):
                assert needed in facts["exports"], f"{name} does not export {needed}"
            assert facts["contexts"] and all(len(block) == 2 for block in facts["contexts"]), f"{name} has no per-context table"
            for held in (str(ROOT), str(scratch), "/tmp/lumilang-web", str(build.WASI)):
                assert held.encode() not in files[name], f"{name} holds the path {held}"

        document = next(path for path in sorted((ROOT / "lumilang" / "fixtures").glob("*.lumi.json")) if '"use"' not in path.read_text())
        for name, args in (("render.wasm", ["--density", "2"]), ("render-1x.wasm", [])):
            ran = subprocess.run(["node", "--no-warnings", str(HERE / "wasmrun.mjs"), "--", str(scratch / name), "--size", "320x240", "--shape", "rect",
                                  "--scale", "1", "--tick", "1000", "--seed", "1", "--nav", "gesture", "--doc", str(document), "--png", str(scratch / "p"), *args],
                                 capture_output=True, text=True)
            assert ran.returncode == 0 and '"ok":true' in ran.stdout, f"{name} did not draw a document: {ran.stdout[:200]} {ran.stderr[:300]}"
            assert [p for p in scratch.glob("p-*.png") if p.read_bytes()[:8] == b"\x89PNG\r\n\x1a\n"], f"{name} wrote no picture"
            for p in scratch.glob("p-*.png"):
                p.unlink()

    with tempfile.TemporaryDirectory() as scratch:   # no bar of the panel's: a request for one is refused, not drawn without
        (Path(scratch) / "render.wasm").write_bytes(files["render.wasm"])
        ran = subprocess.run(["node", "--no-warnings", str(HERE / "wasmrun.mjs"), "--", str(Path(scratch) / "render.wasm"), "--nav", "buttons", "--doc", str(document)],
                             capture_output=True, text=True)
        assert ran.returncode == 3 and "no navigation bar" in ran.stderr, f"--nav buttons: exit {ran.returncode}: {ran.stderr[:200]}"

    # The chip's build is the engine's source list: nothing of web/ is in it, so no file a chip links changed and none was added.
    for listing in [ROOT / "lumilang" / "engine" / "sources.cmake", *ROOT.glob("lumilang/**/CMakeLists.txt"), *ROOT.glob("lumilang/**/*.cmake")]:
        assert not re.search(r"\bweb/", listing.read_text()), f"{listing.relative_to(ROOT)} names a file of web/"
    print(f"ok: test_package, {len(files)} files, {sum(map(len, files.values())):,} B")


main()
