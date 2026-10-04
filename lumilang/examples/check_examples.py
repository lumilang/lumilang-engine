#!/usr/bin/env python3
"""Run every lumilang/examples/<capability>/generate.py or generate.mjs --check in one command.

    python3 lumilang/examples/check_examples.py

Also refuses when INDEX.md's listing drifts from the directories holding a
generate.py or generate.mjs (INDEX.md is the discovery doc, so there is no --list mode), and
when a document declares a class that should be an inline `style` (UI-52).
"""
import argparse
import json
import re
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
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
        if name in named or len(users) > 1:
            continue
        if not users:
            out.append(f"{where}class '{name}' is referenced by no node - delete it")
            continue
        refs = [r for r, _ in _refs(users[0]["class"])]
        later = set().union(*(_keys(styles.get(r, {})) for r in refs[refs.index(name) + 1:]))
        if not _keys(body) & later:
            out.append(f"{where}class '{name}' is used by one node - make it that node's `style`")
    return out


def chosen(dirs, only):
    """`dirs` narrowed to the names in `only`; a name that is no example is an error, never an empty pass."""
    unknown = set(only or ()) - {d.name for d in dirs}
    if unknown:
        sys.exit(f"--only names no example: {sorted(unknown)}")
    return [d for d in dirs if not only or d.name in only]


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--only", action="append", metavar="NAME", help="regenerate only these examples (repeatable); every other check still runs")
    only = ap.parse_args().only
    dirs = example_dirs()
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

    run = chosen(dirs, only)
    for d in run:
        for doc in sorted(d.glob("*.lumi.json")):
            for msg in stray_classes(json.loads(doc.read_text())):
                print(f"STYLE: {d.name}/{doc.name}: {msg}")
                ok = False
        started = time.monotonic()
        print(f"START {d.name}", flush=True)
        r = subprocess.run(
            [*generator(d), "--check"],
            capture_output=True, text=True,
        )
        status = "ok" if r.returncode == 0 else "FAIL"
        print(f"{status}  {d.name} ({time.monotonic() - started:.1f}s)",
              flush=True)
        if r.returncode != 0:
            for line in (r.stdout + r.stderr).splitlines():
                print(f"      {line}")
            ok = False

    print(f"lumilang/examples: {len(run)} example(s), "
          f"{'all pass' if ok else 'failures above'}")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
