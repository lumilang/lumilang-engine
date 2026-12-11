#!/usr/bin/env python3
"""renderlock - every committed example PNG was redrawn when its example last changed.

    python3 lumilang/examples/renderlock.py check             compare renders.lock with the tree: no build, no render
    python3 lumilang/examples/renderlock.py update [name...]  build render_harness, render, rewrite those examples' lines

renders.lock holds, per example, a digest of its documents, states, renders.conf and committed PNGs, and
nothing of the renderer; a blank line between entries lets two PRs changing different examples merge.
Renderer drift is not gated: `update` (or render.sh) refreshes the PNGs by hand.
@req CI-25
"""
import hashlib
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).absolute().parent
ROOT = HERE.resolve().parent.parent   # the engine repository, which tracks the examples, also through the lumilang link
LOCK = HERE / "renders.lock"
SKIP = (".png", ".md", ".py", ".mjs", ".bench.json")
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
    return [f"{name}/{name}{'' if s == '-' else s}.png" for s in sfx]   # `-`: no suffix


def example_digest(name):
    parts = [f"{p} {content(ROOT / p)}" for p in example_inputs(name)]
    parts += [f"{p} {content(HERE / p)}" for p in outputs(name)]
    return hashlib.sha256("\n".join(parts).encode()).hexdigest()


def read_lock():
    lines = LOCK.read_text().splitlines() if LOCK.exists() else []
    return dict(x.split(None, 1) for x in lines if x.strip() and not x.startswith("#"))


def render(names):
    r = subprocess.run(["sh", str(HERE / "render.sh"), *names], capture_output=True, text=True)
    if r.returncode:
        sys.exit(f"{r.stdout}{r.stderr}renderlock: render.sh failed ({r.returncode})")


def problems(locked):
    tracked = set(git("ls-files", "--", "lumilang/examples/").splitlines())
    named = {f"lumilang/examples/{p}" for n in examples() for p in outputs(n)}
    out = [f"{p} is in renders.conf but not committed" for p in sorted(named - tracked)]
    out += [f"{p} is committed but no renders.conf row draws it" for p in sorted(tracked - named)
            if p.endswith(".png")]
    for what, names in (
            ("renders.lock line(s) name no example with a renders.conf", sorted(set(locked) - set(examples()))),
            ("example(s) changed since their renders.lock line",
             [n for n in examples() if locked.get(n) != example_digest(n)])):
        if names:
            out.append(f"{len(names)} {what}: {' '.join(names[:20])}{' ...' if len(names) > 20 else ''}")
    return out


def check():
    if not LOCK.exists():
        print(f"renderlock: {LOCK.relative_to(ROOT)} is missing - run: python3 lumilang/examples/renderlock.py update")
        return 1
    locked = read_lock()
    found = problems(locked)
    for line in found:
        print(f"renderlock: {line}")
    if found:
        print("renderlock: re-render in a lab with `python3 lumilang/examples/renderlock.py update <name...>`"
              " and commit the PNGs with renders.lock; delete a PNG no row draws")
        return 1
    print(f"renderlock: {len(locked)} examples' PNGs match their documents")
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
    if cmd == "check" and not args:
        sys.exit(check())
    if cmd == "update" and not any(a.startswith("-") for a in args):
        sys.exit(update(args))
    print(__doc__)
    sys.exit(0 if cmd in ("-h", "--help") else 2)
