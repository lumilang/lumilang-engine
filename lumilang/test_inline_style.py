#!/usr/bin/env python3
# @req UI-52 @req FMT-25
"""A node's inline `style` is a nameless class applied after its `class` classes.

    python3 lumilang/test_inline_style.py [--keep DIR]

SAME: each document draws the framebuffer of its twin that names the same
body as a class `x` appended to `class`, and of its twin with the paint written
on the node (`lumilangcheck --fix`, then `--emit`; FMT-25), in colour and mono. DIFFERENT: dropping
the inline style changes the frame, so SAME cannot pass on a renderer that
ignores `style`. lumilangcheck accepts every document and refuses an inline key
a class would be refused. Needs `python3 lumilang/render_harness/build.py`.
"""
import argparse
import copy
import hashlib
import json
import subprocess
import sys
import shutil
import tempfile
from pathlib import Path

HERE = Path(__file__).absolute().parent
sys.path.insert(0, str(HERE))
import panelformat  # noqa: E402
BIN = HERE / "render_harness" / "build" / "render_harness"
LUMILANGCHECK = ["node", "--no-warnings", str(HERE.parent / "node_modules" / ".bin" / "lumilangcheck"), "SRC",
              "--manifest", str(HERE / "manifest.example.json")]
LUMILANGCHECK_BIN = LUMILANGCHECK[:3]
EVERY = ["round", "compact", "regular", "wide", "portrait", "landscape"]
INLINE = {"background-color": "surface-3", "border-radius": "2mm", "border-color": "accent", "border-width": 2,
          "width": "30mm", "when": {c: {"height": "9mm"} for c in EVERY}}
FAILS = []


def fail(msg):
    FAILS.append(msg)
    print(f"FAIL  {msg}")


def doc(inline, styles=True):
    """A card with an inline style, one beaten by its node, one whose `when`
    swaps `class`; `inline=False` moves each body into a named class instead."""
    nodes = [
        {"type": "box", "class": "card", "height": "8mm", "style": INLINE},
        {"type": "box", "class": "card", "width": "20mm", "height": "8mm",
         "style": {"width": "40mm", "background-color": "accent"}},
        {"type": "box", "class": "card", "width": "20mm", "height": "8mm",
         "when": {c: {"class": "alt"} for c in EVERY},
         "style": {"background-color": "danger", "padding": 0}},
    ]
    d = {"lumilang": 1, "id": "inline_style",
         "classes": {"card": {"background-color": "surface-2", "border-radius": "1mm", "padding": "1mm"},
                    "alt": {"background-color": "ok", "border-radius": 0}},
         "root": {"type": "col", "width": "fill", "height": "fill", "gap": "2mm",
                  "padding": "2mm", "children": nodes}}
    if inline is None:
        for n in nodes:
            del n["style"]
    elif not inline:
        for i, n in enumerate(nodes):
            name = f"x{i}"
            d["classes"][name] = n.pop("style")
            n["class"] = [n["class"], name]
            for p in n.get("when", {}).values():
                p["class"] = [p["class"], name]
    if not styles:
        d = {"lumilang": 1, "id": "inline_bare",
             "root": {"type": "box", "width": "fill", "height": "fill",
                      **({"style": INLINE} if inline else {"class": "x"})}}
        if not inline:
            d["classes"] = {"x": INLINE}
    return d


def run(tmp, name, document, argv):
    src = tmp / f"{name}.lumi.json"
    src.write_text(json.dumps(document))
    return subprocess.run([a if a != "SRC" else str(src) for a in argv],
                          capture_output=True, text=True)


def render(tmp, name, document, display):
    png = tmp / f"{name}-{display}.png"
    r = run(tmp, name, document, [str(BIN), "--doc", "SRC", "--size", "320x240",
                                  "--dpi", "150", "--display", display,
                                  "--out", str(png)])
    if r.returncode or not png.exists():
        fail(f"{name}: render_harness refused it: {r.stderr.strip()}")
        return None
    return hashlib.sha256(png.read_bytes()).hexdigest()


def on_the_node(directory, name, document):
    """`document` migrated by `lumilangcheck --fix`: (the file's text, what `--emit` prints of it)."""
    src = directory / f"{name}.lumi.json"
    src.write_text(json.dumps(document))
    subprocess.run([*LUMILANGCHECK_BIN, str(src), "--fix"], capture_output=True, text=True)
    migrated = src.read_text()
    emitted = subprocess.run([*LUMILANGCHECK_BIN, str(src), "--emit"], capture_output=True, text=True, check=True).stdout
    return json.loads(migrated), json.loads(emitted)


def png_hash(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def tooling_draws_panel_format(scratch, migrated, styled):
    """The example tooling moves paint on a node into `style` before drawing (FMT-25): `render.sh` and panelformat give the styled twin's pixels."""
    src = scratch / "kebab.lumi.json"
    src.write_text(json.dumps(migrated))
    drawn = panelformat.emitted(src)
    if drawn == src:
        fail("panelformat leaves paint on a node as written")
        return
    twin = scratch / "styled.lumi.json"
    twin.write_text(json.dumps(styled))
    args = ["--size", "320x240", "--dpi", "150", "--shape", "rect", "--display", "colour", "--tick", "0"]
    want = scratch / "want.png"
    subprocess.run([str(BIN), "--doc", str(twin), *args, "--out", str(want)], check=True, capture_output=True)
    root = scratch / "tree"   # render.sh finds the examples, the harness and the checker from its own place
    (root / "lumilang" / "examples" / "kebab").mkdir(parents=True)
    shutil.copy(HERE / "examples" / "render.sh", root / "lumilang" / "examples" / "render.sh")
    shutil.copy(src, root / "lumilang" / "examples" / "kebab" / "kebab.lumi.json")
    (root / "lumilang" / "examples" / "kebab" / "renders.conf").write_text("320x240 colour 0\n")
    (root / "lumilang" / "render_harness").symlink_to(HERE / "render_harness")
    (root / "lumilang" / "panelformat.py").symlink_to(HERE / "panelformat.py")
    (root / "lumilang" / "libdoc.py").symlink_to(HERE / "libdoc.py")
    (root / "node_modules").symlink_to(HERE.parent / "node_modules")
    (root / "lumilang-tools").symlink_to(HERE.parent / "lumilang-tools")   # panelformat reads the checker's schema beside it
    done = subprocess.run(["sh", str(root / "lumilang" / "examples" / "render.sh"), "kebab"], capture_output=True, text=True)
    got = root / "lumilang" / "examples" / "kebab" / "kebab.png"
    if done.returncode or not got.exists():
        fail(f"render.sh did not draw paint on a node: {done.stderr.strip()}")
    elif png_hash(got) != png_hash(want):
        fail("render.sh draws paint on a node other than its styled twin")
    direct = scratch / "direct.png"
    subprocess.run([str(BIN), "--doc", str(src), *args, "--out", str(direct)], check=True, capture_output=True)
    if png_hash(direct) == png_hash(want):
        fail("the renderer reads paint on a node itself: the tooling's move proves nothing")


def sendable(tmp, name, document, want=0):
    r = run(tmp, name, document, LUMILANGCHECK)
    if r.returncode != want:
        fail(f"{name}: lumilangcheck exit {r.returncode}, wanted {want}:\n{r.stdout}")


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--keep", metavar="DIR", help="leave the PNGs in DIR")
    args = ap.parse_args()
    if not BIN.exists():
        print(f"test_inline_style: {BIN} is not built - run "
              "python3 lumilang/render_harness/build.py")
        return 1
    tmp = Path(args.keep or tempfile.mkdtemp())
    tmp.mkdir(parents=True, exist_ok=True)
    pairs = [("styled", doc(True), doc(False), doc(None)),
             ("bare", doc(True, False), doc(False, False),
              {"lumilang": 1, "id": "inline_none",
               "root": {"type": "box", "width": "fill", "height": "fill"}})]
    for name, inline, named, without in pairs:
        sendable(tmp, f"{name}-inline", inline)
        for display in ("colour", "mono"):
            a = render(tmp, f"{name}-inline", inline, display)
            b = render(tmp, f"{name}-named", named, display)
            c = render(tmp, f"{name}-without", without, display)
            if a != b:
                fail(f"{name} {display}: inline style draws other than its named twin")
            if a == c:
                fail(f"{name} {display}: inline style changes nothing")
        migrated, emitted = on_the_node(tmp, f"{name}-node", inline)
        text = json.dumps(migrated)
        if "background-color" not in text or "background_color" in text:
            fail(f"{name}: --fix does not write the keys in kebab-case")
        sendable(tmp, f"{name}-kebab", migrated)
        for display in ("colour", "mono"):
            if render(tmp, f"{name}-inline", inline, display) != render(tmp, f"{name}-emitted", emitted, display):
                fail(f"{name} {display}: paint written on the node draws other than its style")
            if "style" in migrated["root"] or render(tmp, f"{name}-inline", inline, display) == render(tmp, f"{name}-direct", migrated, display):
                fail(f"{name} {display}: the panel reads paint on a node without the checker's move")
    migrated, _ = on_the_node(tmp, "tooling", pairs[0][1])
    tooling_draws_panel_format(tmp, migrated, pairs[0][1])
    bad = copy.deepcopy(doc(True))
    bad["root"]["children"][0]["style"] = {"background-color": "surface-3", "type": "row"}
    sendable(tmp, "refused", bad, want=1)
    print(f"test_inline_style: {len(FAILS)} failure(s)" if FAILS else "test_inline_style: ok")
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
