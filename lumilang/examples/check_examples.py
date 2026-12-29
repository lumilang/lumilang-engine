#!/usr/bin/env python3
"""Run every lumilang/examples/<capability>/generate.py or generate.mjs --check in one command.

    python3 lumilang/examples/check_examples.py [--all | --changed REF]
    python3 lumilang/examples/check_examples.py --names [--all | --changed REF]

Default: the examples in representative.json. --changed REF adds those changed since REF, with the examples built from them, and takes
all of them when something every example reads moved (REF empty or unreadable: all); a shared
generator helper (_*.py) does not count, the scheduled run's --all covers it. --names prints
the chosen example names (CI-12); doclist.py prints the documents a lumilangcheck loop covers.
One lumilangcheck_server.mjs serves every Python generator's lumilangcheck (LUMILANGCHECK_SOCKET).

Also refuses when INDEX.md's listing drifts from the directories holding a
generate.py or generate.mjs (INDEX.md is the discovery doc, so there is no --list mode), and
when a document declares a class that should be an inline `style` (UI-52).
"""
import argparse
import contextlib
import json
import os
import re
import subprocess
import sys
import tempfile
import time
from pathlib import Path

HERE = Path(__file__).absolute().parent
# Hazard: a module imported beside a test resolves through the lumilang link, so the firmware root is found by walking up.
ROOT = next((p for p in Path(__file__).resolve().parents if (p / "plugin" / "host").is_dir()), Path(__file__).resolve().parents[2])
INDEX = HERE / "INDEX.md"

# One line per example, `- `name/` — summary`. Anything else in INDEX.md
# (headings, prose) is not a listing and is not read here.
INDEX_LINE = re.compile(r"^- `([a-z][a-z0-9_-]*)/`\s")


def generator(d):
    """The command that regenerates `d`: its generate.mjs (@lumilang/scenes) or its generate.py, else None."""
    if (d / "generate.mjs").exists():
        return ["node", "--no-warnings", str(d / "generate.mjs")]
    return [sys.executable, str(d / "generate.py")] if (d / "generate.py").exists() else None


def example_dirs():
    return sorted(d for d in HERE.iterdir() if d.is_dir() and generator(d))


def indexed_names():
    if not INDEX.exists():
        return set()
    return {m.group(1) for line in INDEX.read_text().splitlines()
            if (m := INDEX_LINE.match(line))}


def _refs(s, cond=False):
    """(name, conditional) for every class a node's `class` names."""
    if isinstance(s, str):
        if "{" in s:   # a value: the names it can pick are its quoted texts; a text with a value in it, `s{n}`, a ramp (UI-104)
            texts = re.findall(r"'((?:[^'\\]|\\.)*)'", s) if s.startswith("{") else [s]
            return [(name.replace("\\'", "'").split("{")[0], True) for name in texts if name]
        return [(s, cond)]
    if isinstance(s, list):
        return [r for x in s for r in _refs(x, cond)]
    if isinstance(s, dict):
        return [r for k in ("then", "else") if k in s for r in _refs(s[k], True)]
    return []


def _nodes(v):
    if isinstance(v, dict):
        if "type" in v:
            yield v
        for k, x in v.items():
            if k not in ("when", "style", "class"):
                yield from _nodes(x)
    elif isinstance(v, list):
        for x in v:
            yield from _nodes(x)


def _keys(body):
    return {k for k in body if k != "when"} | {
        k for patch in (body.get("when") or {}).values() for k in patch}


def _class_uses(trees):
    """{class: [nodes naming it plainly]}, and the classes named under a condition or a `when`."""
    uses, named = {}, set()
    for n in _nodes(trees):
        for name, cond in _refs(n.get("class")):
            if cond:
                named.add(name)
            else:
                uses.setdefault(name, []).append(n)
        for patch in (n.get("when") or {}).values():
            named.update(name for name, _ in _refs(patch.get("class")))
    return uses, named


def stray_classes(doc):
    """@req UI-52 - classes nothing uses, or one node uses and `style` could hold; a component's own too."""
    comps = doc.get("components") or {}
    trees = [doc.get("root"), doc.get("layers"), [c.get("root") for c in comps.values()]]
    out = _strays(doc.get("classes") or {}, trees, "")
    for cname, c in comps.items():
        out += _strays(c.get("classes") or {}, [c.get("root")], f"component {cname}: ")
    return out


def _strays(styles, trees, where):
    uses, named = _class_uses(trees)
    out = []
    for name, body in styles.items():
        users = uses.get(name, [])
        ramp = name.rstrip("0123456789")   # a 3D scene's shade ramp: `wall` names `wall0`, `wall1`, ... (UI-104)
        if name in named or len(users) > 1 or (ramp != name and (ramp in uses or ramp in named)):
            continue
        if not users:
            out.append(f"{where}class '{name}' is referenced by no node - delete it")
            continue
        refs = [r for r, _ in _refs(users[0]["class"])]
        later = set().union(*(_keys(styles.get(r, {})) for r in refs[refs.index(name) + 1:]))
        if not _keys(body) & later:
            out.append(f"{where}class '{name}' is used by one node - make it that node's `style`")
    return out


# Paths every example's check reads: a change to one is a change to all of them. Outside lumilang/examples/ these are
# all an --all run opened (traced 2026-10-05, Python and node); ci_classes holds every lumilang/ module a generator imports here.
# "lumilang-tools" is the submodule pointer: lumilangcheck's rules move with it, and a sample let main go red.
SHARED = ("lumilang-tools", "package.json", "package-lock.json", "lumilang/lib/", "lumilang/manifest.example.json",
          "lumilang/state.example.json", "lumilang/theme.json", "lumilang/theme.py", "lumilang/components.py", "lumilang/panelformat.py")


def moved(ref):
    """Paths changed since ref, or None when that cannot be known - the caller then takes everything."""
    if not ref:
        return None
    r = subprocess.run(["git", "diff", "--name-only", ref, "HEAD"], capture_output=True, text=True)
    return r.stdout.split() if r.returncode == 0 else None


def shared_moved(paths):
    """True when a path under SHARED moved; a note beside the code is not read by a check."""
    return any(f.startswith(SHARED) and not f.endswith(".md") for f in paths)


# Read by this check alone; a change to one runs the representative set. practicecheck.py's own take its whole corpus.
PRACTICE_FILES = ("lumilang/examples/practicecheck.py", "lumilang/examples/practice_findings.mjs",
                  "lumilang/examples/practice-baseline.json")
CHECK_FILES = ("lumilang/examples/representative.json", "lumilang/examples/doclist.py", "lumilang/examples/check_docs.py",
               "lumilang/examples/check_examples.py", "lumilang/examples/lumilangcheck_server.mjs", *PRACTICE_FILES)
# Read by one check that picks its own examples from them. renderlock.py check compares every lock line with the tree,
# so a lock line moves only with its example's directory, which brings the example. check_boards.py adds the examples
# whose boards.json keys moved, and takes every example when its own file moved.
OWN_SCOPE_FILES = ("lumilang/examples/renders.lock", "lumilang/examples/renderlock.py", "lumilang/examples/boards.json",
                   "lumilang/examples/check_boards.py")


def everything_moved(paths):
    """True when a changed path is read by every example's check, not by one example alone: SHARED, or a file at
    the top of lumilang/examples/. A shared generator helper (lumilang/examples/_*.py) is not: the scheduled run takes
    every example (CI-12). Nor is lumilang code no example check reads (a pixel test's helper, lumilang-lsp's fixtures),
    nor a file whose one check picks its own examples (OWN_SCOPE_FILES)."""
    def narrow(f):
        name = f.rsplit("/", 1)[-1]
        return (f.count("/") > 2 or name.startswith(("_", "test_")) or f.endswith(".md")
                or f in CHECK_FILES or f in OWN_SCOPE_FILES)
    return shared_moved(paths) or any(f.startswith("lumilang/examples/") and not narrow(f) for f in paths)


BUILT_FROM = re.compile(r'\b(?:imported|example_module)\(\s*"([^"]+)"')


def with_built_from(names, dirs):
    """`names` and every example whose generate.py builds on one of them (torture_home holds weather-epaper)."""
    parts = {d.name: set(BUILT_FROM.findall((d / "generate.py").read_text())) for d in dirs if (d / "generate.py").exists()}
    names = set(names)
    while more := {name for name, of in parts.items() if of & names} - names:
        names |= more
    return names


def chosen(a, dirs):
    """The example directories this run covers."""
    if a.all:
        return dirs
    want = set(json.loads((HERE / "representative.json").read_text())["examples"])
    if a.changed is not None:
        paths = moved(a.changed)
        if paths is None or everything_moved(paths):
            return dirs
        want |= with_built_from({f.split("/")[2] for f in paths if f.startswith("lumilang/examples/") and f.count("/") > 2}, dirs)
    return [d for d in dirs if d.name in want]


@contextlib.contextmanager
def lumilangcheck_server():
    """The environment every generator runs in: LUMILANGCHECK_SOCKET names one lumilangcheck for the whole run."""
    with tempfile.TemporaryDirectory() as tmp:
        sock = os.path.join(tmp, "lumilangcheck.sock")
        # stdin is a pipe so the server exits with this process, however it ends.
        with subprocess.Popen(["node", "--no-warnings", str(HERE / "lumilangcheck_server.mjs"), sock],
                              stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True) as p:
            try:
                if p.stdout.readline().strip() != "ready":
                    sys.exit("lumilang/examples: lumilangcheck_server.mjs did not start")
                yield dict(os.environ, LUMILANGCHECK_SOCKET=sock)
            finally:
                p.kill()


def scope_parser(doc):
    """The --all / --changed choice this and doclist.py share."""
    ap = argparse.ArgumentParser(description=doc.splitlines()[0])
    ap.add_argument("--all", action="store_true", help="every example, not the representative ones")
    ap.add_argument("--changed", metavar="REF", help="the representative ones plus those changed since REF")
    return ap


def main():
    ap = scope_parser(__doc__)
    ap.add_argument("--names", action="store_true", help="print the chosen example names and stop")
    a = ap.parse_args()
    dirs = example_dirs()
    run = chosen(a, dirs)
    if a.names:
        print("\n".join(d.name for d in run))
        return 0
    names = {d.name for d in dirs}
    indexed = indexed_names()

    ok = True
    for missing in sorted(names - indexed):
        print(f"DRIFT: lumilang/examples/{missing}/ has no listing in "
              f"INDEX.md")
        ok = False
    for stale in sorted(indexed - names):
        print(f"DRIFT: INDEX.md lists '{stale}/' and there is no "
              f"lumilang/examples/{stale}/generate.py or generate.mjs")
        ok = False

    if not dirs:
        # A hard failure, not "nothing to check": an empty corpus (the
        # directory tree not checked out, or every example accidentally
        # removed) must not read as green.
        print("lumilang/examples: no example directories found")
        return 1

    with lumilangcheck_server() as env:
        ok = check_each(run, env) and ok

    print(f"lumilang/examples: {len(run)} of {len(dirs)} example(s), "
          f"{'all pass' if ok else 'failures above'}")
    return 0 if ok else 1


def check_each(run, env):
    """True when every example in `run` regenerates unchanged and its documents pass; failures printed."""
    ok = True
    for d in run:
        for doc in sorted(d.glob("*.lumi.json")):
            for msg in stray_classes(json.loads(doc.read_text())):
                print(f"STYLE: {d.name}/{doc.name}: {msg}")
                ok = False
        started = time.monotonic()
        print(f"START {d.name}", flush=True)
        r = subprocess.run([*generator(d), "--check"], capture_output=True, text=True, env=env)
        status = "ok" if r.returncode == 0 else "FAIL"
        print(f"{status}  {d.name} ({time.monotonic() - started:.1f}s)",
              flush=True)
        if r.returncode != 0:
            for line in (r.stdout + r.stderr).splitlines():
                print(f"      {line}")
            ok = False
    return ok


if __name__ == "__main__":
    sys.exit(main())
