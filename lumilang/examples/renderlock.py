#!/usr/bin/env python3
"""renderlock - every committed example PNG was drawn by the renderer and documents in this tree.

    python3 lumilang/examples/renderlock.py check     compare renders.lock with the tree: no build, no render
    python3 lumilang/examples/renderlock.py update    build render_harness, regenerate with render.sh, rewrite renders.lock

renders.lock records the renderer's inputs (the repo files its objects' -MMD lists name, plus the pins
and scripts that shape a render) and, per example, a digest of those inputs with the example's own
documents, states and renders.conf. `check` re-hashes them as git blobs; any moved input names the
examples whose committed PNGs are stale, and a renders.conf row with no tracked PNG is refused too.
@req CI-25
"""
import hashlib
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
LOCK = HERE / "renders.lock"
# Inputs no -MMD list names: pins of the fetched LVGL/lwjson/MDI trees, the scripts, and (`path:PREFIX`,
# only lines starting PREFIX) the sdkconfig LVGL is configured from; a whole-file pin there stales every PNG.
FIXED = ("lumilang/examples/render.sh", "lumilang/render_harness/build.py", "plugin/host/harness.py",
         "panel/main/idf_component.yml", "panel/main/deps", "panel/main/patches",
         "panel/sdkconfig.defaults:CONFIG_LV_", "tools/fetchdep.py", "lumilang/lib", "lumilang-tools")
DEPS = ("lumilang/render_harness/build/obj", "plugin/host/build/lvgl")
SKIP = (".png", ".md", ".py", ".mjs")


def git(*args):
    return subprocess.run(["git", "-C", str(ROOT), *args], check=True, capture_output=True, text=True).stdout


def _filtered(spec):
    """`path:PREFIX`: a hash of only the lines of path that start with PREFIX."""
    path, prefix = spec.split(":", 1)
    f = ROOT / path
    lines = [x for x in f.read_text().splitlines() if x.startswith(prefix)] if f.is_file() else ["missing"]
    return hashlib.sha256("\n".join(lines).encode()).hexdigest()


def _oid(path):
    p = ROOT / path
    if not p.is_file():
        return "missing"
    data = p.read_bytes()
    return hashlib.sha1(b"blob %d\0" % len(data) + data).hexdigest()


def blobs(paths):
    """{path: oid} for every file under `paths`, hashed from the working tree; a gitlink is its commit."""
    out = {spec: _filtered(spec) for spec in paths if ":" in spec}
    paths = [p for p in paths if ":" not in p]
    if not paths:
        return out
    for line in git("ls-files", "-s", "--cached", "--", *paths).splitlines():
        meta, path = line.split("\t", 1)
        if meta.startswith("160000 "):
            out[path] = meta.split()[1]
    for path in git("ls-files", "--cached", "--others", "--exclude-standard", "--", *paths).splitlines():
        out.setdefault(path, _oid(path))
    for path in paths:
        if not any(k == path or k.startswith(path.rstrip("/") + "/") for k in out):
            out[path] = "missing"
    return out


def digest(*parts):
    return hashlib.sha256("\n".join(parts).encode()).hexdigest()


def examples():
    return sorted(p.parent.name for p in HERE.glob("*/renders.conf"))


def example_inputs(name):
    d = f"lumilang/examples/{name}/"
    files = git("ls-files", "--cached", "--others", "--exclude-standard", "--", d).splitlines()
    return sorted(f for f in files if "/" not in f[len(d):] and not f.endswith(SKIP))


def example_digest(renderer, name):
    b = blobs(example_inputs(name))
    return digest(renderer, *(f"{p} {b[p]}" for p in sorted(b)))


def renderer_digest(inputs):
    b = blobs(inputs)
    return digest(*(f"{p} {b[p]}" for p in sorted(b)))


def outputs(name):
    """The PNGs render.sh writes for `name`, from its renders.conf."""
    rows = (HERE / name / "renders.conf").read_text().splitlines()
    sfx = [(r.split() + ["", "", "", ""])[3] for r in rows if r.strip() and not r.lstrip().startswith("#")]
    return [f"lumilang/examples/{name}/{name}{s}.png" for s in sfx]


def read_lock():
    inputs, locked = [], {}
    for line in LOCK.read_text().splitlines():
        if line.startswith("#") or not line.strip():
            continue
        key, val = line.split(None, 1)
        if key == "input":
            inputs.append(val)
        else:
            locked[key] = val
    return inputs, locked


def check():
    if not LOCK.exists():
        print(f"renderlock: {LOCK.relative_to(ROOT)} is missing - run: python3 lumilang/examples/renderlock.py update")
        return 1
    inputs, locked = read_lock()
    renderer = renderer_digest(inputs)
    tracked = set(git("ls-files", "--", "lumilang/examples/").splitlines())
    stale = [n for n in examples() if locked.get(n) != example_digest(renderer, n)]
    gone = sorted(set(locked) - set(examples()) - {"renderer"})
    untracked = [p for n in examples() for p in outputs(n) if p not in tracked]
    for p in untracked:
        print(f"renderlock: {p} is in renders.conf but not committed")
    if gone:
        print(f"renderlock: renders.lock names examples with no renders.conf: {' '.join(gone)}")
    if stale:
        why = "the renderer's inputs moved" if locked.get("renderer") != renderer else "their documents moved"
        print(f"renderlock: {len(stale)} example(s) have PNGs older than the tree ({why}): {' '.join(stale[:20])}"
              f"{' ...' if len(stale) > 20 else ''}")
    if stale or gone or untracked:
        print("renderlock: regenerate them in a lab with lumilang/examples/render.sh; `renderlock.py update` runs it"
              " for every example and rewrites renders.lock - commit both")
        return 1
    print(f"renderlock: {len(locked) - 1} examples' PNGs match the renderer and documents in this tree")
    return 0


def deps():
    """Tracked repo files the renderer's objects were compiled from, read from their -MMD lists."""
    paths = set()
    for d in DEPS:
        found = list((ROOT / d).glob("*.d"))
        if not found:
            sys.exit(f"renderlock: no -MMD lists under {d}: the build did not run")
        for f in found:
            for tok in f.read_text().replace("\\\n", " ").split():
                if tok.endswith(":"):
                    continue
                p = (ROOT / d / tok).resolve() if not tok.startswith("/") else Path(tok).resolve()
                if p.is_relative_to(ROOT):
                    paths.add(str(p.relative_to(ROOT)))
    tracked = set(git("ls-files", "--", *sorted(paths)).splitlines())
    return sorted(tracked)


def update():
    subprocess.run([sys.executable, str(ROOT / "lumilang/render_harness/build.py")], check=True)
    subprocess.run(["sh", str(HERE / "render.sh")], check=True, stdout=subprocess.DEVNULL)
    inputs = sorted(set(deps()) | set(FIXED))
    renderer = renderer_digest(inputs)
    lines = ["# renderlock.py update writes this; renderlock.py check compares it in CI. Do not edit.",
             f"renderer {renderer}"] + [f"input {p}" for p in inputs]
    lines += [f"{n} {example_digest(renderer, n)}" for n in examples()]
    LOCK.write_text("\n".join(lines) + "\n")
    print(f"renderlock: {len(examples())} examples rendered, {len(inputs)} renderer inputs locked")
    return 0


if __name__ == "__main__":
    cmd = sys.argv[1] if len(sys.argv) > 1 else ""
    if cmd not in ("check", "update"):
        sys.exit(__doc__)
    sys.exit(check() if cmd == "check" else update())
