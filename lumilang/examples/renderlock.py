#!/usr/bin/env python3
"""renderlock - every committed example PNG is what this tree's renderer draws from this tree's documents.

    python3 lumilang/examples/renderlock.py check             compare renders.lock with the tree: no build, no render
    python3 lumilang/examples/renderlock.py check --render    also render every example to a scratch directory and
                                                           compare each PNG with the committed one (render_harness built)
    python3 lumilang/examples/renderlock.py update [name...]  build render_harness, render, rewrite those examples' lines

renders.lock holds, per example, a digest of its documents, states, renders.conf and committed PNGs, and
nothing of the renderer: a renderer PR rewrites only the lines of examples whose pixels it moved, and a
blank line between entries lets two PRs changing different examples merge. `check --render` runs in
os-e2e, which every renderer change starts, and proves the renderer side.
@req CI-25
"""
import hashlib
import os
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
LOCK = HERE / "renders.lock"
SKIP = (".png", ".md", ".py", ".mjs")
LFS = b"version https://git-lfs.github.com/spec/v1\n"
HEADER = ("# renderlock.py update writes this; renderlock.py check compares it in CI. Do not edit.\n"
          "# The blank lines let two PRs that change different examples merge.")


def git(*args):
    return subprocess.run(["git", "-C", str(ROOT), *args], check=True, capture_output=True, text=True).stdout


def sha(data):
    """sha256 of content, read from its LFS pointer when `data` is one."""
    if data is None:
        return "missing"
    if data.startswith(LFS):
        return next((x[11:] for x in data.decode().splitlines() if x.startswith("oid sha256:")), "bad pointer")
    return hashlib.sha256(data).hexdigest()


def content(p):
    return sha(p.read_bytes() if p.is_file() else None)


def committed(path):
    """The index's copy of `path`: os-e2e's espresso step rewrites its PNGs in the working tree meanwhile."""
    r = subprocess.run(["git", "-C", str(ROOT), "cat-file", "blob", f":{path}"], capture_output=True)
    return sha(r.stdout if r.returncode == 0 else None)


def examples():
    return sorted(p.parent.name for p in HERE.glob("*/renders.conf"))


def example_inputs(name):
    d = f"lumilang/examples/{name}/"
    files = git("ls-files", "--cached", "--others", "--exclude-standard", "--", d).splitlines()
    return sorted(f for f in files if "/" not in f[len(d):] and not f.endswith(SKIP))


def outputs(name):
    """The PNGs render.sh writes for `name`, from its renders.conf, relative to an examples directory."""
    rows = (HERE / name / "renders.conf").read_text().splitlines()
    sfx = [(r.split() + ["", "", "", ""])[3] for r in rows if r.strip() and not r.lstrip().startswith("#")]
    return [f"{name}/{name}{s}.png" for s in sfx]


def example_digest(name):
    parts = [f"{p} {content(ROOT / p)}" for p in example_inputs(name)]
    parts += [f"{p} {content(HERE / p)}" for p in outputs(name)]
    return hashlib.sha256("\n".join(parts).encode()).hexdigest()


def read_lock():
    lines = LOCK.read_text().splitlines() if LOCK.exists() else []
    return dict(x.split(None, 1) for x in lines if x.strip() and not x.startswith("#"))


def render(names, out=None):
    env = dict(os.environ, **({"OUT": str(out)} if out else {}))
    r = subprocess.run(["sh", str(HERE / "render.sh"), *names], capture_output=True, text=True, env=env)
    if r.returncode:
        sys.exit(f"{r.stdout}{r.stderr}renderlock: render.sh failed ({r.returncode})")


def redrawn():
    """Committed PNGs a fresh render does not reproduce byte for byte."""
    with tempfile.TemporaryDirectory() as out:
        render([], out)
        return [p for n in examples() for p in outputs(n)
                if content(Path(out) / p) != committed(f"lumilang/examples/{p}")]


def problems(locked, with_render):
    tracked = set(git("ls-files", "--", "lumilang/examples/").splitlines())
    out = [f"lumilang/examples/{p} is in renders.conf but not committed"
           for n in examples() for p in outputs(n) if f"lumilang/examples/{p}" not in tracked]
    for what, names in (
            ("renders.lock line(s) name no example with a renders.conf", sorted(set(locked) - set(examples()))),
            ("example(s) changed since their renders.lock line",
             [n for n in examples() if locked.get(n) != example_digest(n)]),
            ("committed PNG(s) differ from what this tree's renderer draws", redrawn() if with_render else [])):
        if names:
            out.append(f"{len(names)} {what}: {' '.join(names[:20])}{' ...' if len(names) > 20 else ''}")
    return out


def check(with_render):
    if not LOCK.exists():
        print(f"renderlock: {LOCK.relative_to(ROOT)} is missing - run: python3 lumilang/examples/renderlock.py update")
        return 1
    locked = read_lock()
    found = problems(locked, with_render)
    for line in found:
        print(f"renderlock: {line}")
    if found:
        print("renderlock: re-render in a lab with `python3 lumilang/examples/renderlock.py update <name...>`"
              " and commit the PNGs with renders.lock")
        return 1
    how = "and this tree's renderer draws them" if with_render else "(the renderer: `check --render`)"
    print(f"renderlock: {len(locked)} examples' PNGs match their documents {how}")
    return 0


def update(names):
    subprocess.run([sys.executable, str(ROOT / "lumilang/render_harness/build.py")], check=True)
    render(names)
    locked = read_lock()
    locked.update({n: example_digest(n) for n in names or examples()})
    entries = [f"{n} {locked[n]}" for n in examples() if n in locked]
    LOCK.write_text(HEADER + "\n\n" + "\n\n".join(entries) + "\n")
    print(f"renderlock: {len(names or examples())} example(s) rendered and locked")
    return 0


if __name__ == "__main__":
    cmd, args = (sys.argv[1], sys.argv[2:]) if len(sys.argv) > 1 else ("", [])
    if cmd == "check" and args in ([], ["--render"]):
        sys.exit(check(bool(args)))
    if cmd == "update" and not any(a.startswith("-") for a in args):
        sys.exit(update(args))
    print(__doc__)
    sys.exit(0 if cmd in ("-h", "--help") else 2)
