#!/usr/bin/env python3
"""The CLI every lumilang/examples/<name>/generate.py shares, and the knobs' touch.

A generator supplies its document and, where it has one, its state; this
supplies the two modes check_examples.py drives: write the committed file,
or regenerate in memory, diff, and put the result through lumilangcheck.js
(the one check_examples.py serves when LUMILANGCHECK_SOCKET names it, else a new node).
Comparing text built in memory rather than round-tripping a temp file is
what makes --check give the same answer on any machine.
"""
import argparse
import json
import os
import socket
import subprocess
import sys
from pathlib import Path

from check_examples import _class_uses, _refs

# Hazard: a module imported beside a test resolves through the lumilang link, so the firmware root is found by walking up.
ROOT = next((p for p in Path(__file__).resolve().parents if (p / "plugin" / "host").is_dir()), Path(__file__).resolve().parents[2])
# FMT-5: lumilangcheck resolves a document's `use` against lumilang/lib/, once it exists.
# Which keys each node kind reads (FMT-24), the table lumilangcheck's kind-key holds a document to.
sys.path.insert(0, str(ROOT / "tools"))
import lumilanggen  # noqa: E402
KIND_KEYS = json.loads(lumilanggen.KIND_KEYS.read_text())
LIBS = ["--lib", str(ROOT / "lumilang" / "lib")] if (ROOT / "lumilang" / "lib").is_dir() else []



def knob_drag(key, lo, hi, step, travel="30mm"):
    """A knob is turned by a vertical drag, up raising the value: `travel` of finger sweeps lo..hi, never jumping (#1377)."""
    return {"mode": "relative", "slop": "2mm", "zone": {"pad": "2mm"},
            "y": {"set": key, "min": lo, "max": hi, "step": step, "direction": "to-top", "travel": travel}}


def _text(obj):
    # ensure_ascii=False so a degree sign stays one: no committed example
    # carries a \u escape, and espresso's state would grow one otherwise.
    return json.dumps(obj, indent=2, ensure_ascii=False) + "\n"


def _doc_text(obj):
    """The document as lumilang-format lays it out (WEB-14): one formatter, not a second in Python."""
    fmt = ["node", str(ROOT / "node_modules" / ".bin" / "lumilang-format"), "--stdin", "json"]
    try:
        return subprocess.check_output(fmt, input=json.dumps(obj, ensure_ascii=False), text=True)
    except subprocess.CalledProcessError as e:
        sys.exit(f"lumilang-format refused the document (exit {e.returncode})")


def _plan(here, build_doc, state, sequence, extra, docs):
    """Every file this generator writes, the documents among them, and every
    state file lumilangcheck.js should later be asked to accept each against.

    `extra` is `{filename: obj}` for any further committed file that wants
    the same write-or-diff treatment as the state/sequence below - a second
    scenario's state file (`heatpump/`'s defrost), or `clock-face/`'s
    several further times, neither the one `render.sh` draws. A name ending
    `.state.json` also gets the refusal-gate check below - a demonstrative
    reading nobody renders still cannot silently rot. `docs` is
    `{suffix: build}` for a further screen, <name>-<suffix>.lumi.json.
    """
    builds = [(here / f"{here.name}.lumi.json", build_doc)]
    builds += [(here / f"{here.name}-{suffix}.lumi.json", b) for suffix, b in (docs or {}).items()]
    want = [(path, _doc_text(b())) for path, b in builds]
    state_path = here / f"{here.name}.state.json"
    if state is not None:
        want.append((state_path, _text(state)))
    # A sequence is the same state as the readings that led to it. An example
    # whose point is history renders from this, not from one frozen reading.
    if sequence is not None:
        want.append((here / f"{here.name}.sequence.json", _text(sequence)))
    variants = [state_path] if state is not None else []
    for name, obj in (extra or {}).items():
        p = here / name
        want.append((p, _text(obj)))
        if name.endswith(".state.json"):
            variants.append(p)
    return [path for path, _ in builds], want, variants


def _drift(want):
    """True (and printed), the first committed file that would change."""
    for path, text in want:
        if not path.exists() or path.read_text() != text:
            print(f"DRIFT: {path.relative_to(ROOT)} is not what generate.py "
                  f"writes - re-run it without --check and commit the diff")
            return True
    return False


def _lumilangcheck(doc, state_file=None):
    args = [*LIBS, str(doc), "--manifest", str(ROOT / "lumilang" / "manifest.example.json")]
    if state_file is not None:
        args += ["--state", str(state_file)]
    if os.environ.get("LUMILANGCHECK_SOCKET"):
        return _served(os.environ["LUMILANGCHECK_SOCKET"], args)
    # --no-warnings: the JSON module imports print an ExperimentalWarning ahead of a real DRIFT message.
    cmd = ["node", "--no-warnings", str(ROOT / "node_modules" / ".bin" / "lumilangcheck"), *args]
    return subprocess.run(cmd, capture_output=True, text=True)


def _served(sock, args):
    """lumilangcheck `args` through check_examples.py's lumilangcheck_server.mjs, as subprocess.run returns it."""
    with socket.socket(socket.AF_UNIX) as s:
        s.connect(sock)
        s.sendall(json.dumps({"argv": args}).encode())
        s.shutdown(socket.SHUT_WR)
        reply = json.loads(b"".join(iter(lambda: s.recv(65536), b"")))
    return subprocess.CompletedProcess(args, reply["code"], reply["stdout"], reply["stderr"])


def _over_budget(here, docs):
    """`{stem: (doc, state)}` kept past the device's budget on purpose, written to over_budget/ like
    the example's own files; returns (files, [(doc, state)] to hold to a refusal)."""
    want, held = [], []
    for stem, (doc, state) in (docs or {}).items():
        d = here / "over_budget" / f"{stem}.lumi.json"
        s = d.with_name(f"{stem}.state.json")
        want += [(d, _doc_text(doc)), (s, _text(state))]
        held.append((d, s))
    return want, held


def _fits(held):
    """True (and printed), the first over_budget/ document refused for more than its budget, or not at all:
    one that starts to fit leaves over_budget/, one that breaks another way is a bug."""
    for doc, state in held:
        r = _lumilangcheck(doc, state)
        fails = [ln for ln in r.stdout.splitlines() if ln.startswith("[ FAIL ]")]
        if r.returncode == 1 and fails and all(ln.split()[3] == "budget" for ln in fails):
            continue
        print(r.stdout, end="")
        print(f"DRIFT: {doc.relative_to(ROOT)} should be refused on its budget alone "
              f"(over_budget/ holds documents past it on purpose)")
        return True
    return False


def _refused(doc, variants):
    """True (and printed), the first state lumilangcheck.js refuses `doc` with.

    Matching the committed bytes is not enough on its own: an example also
    has to survive the refusal gate a real document meets - the canonical
    state and every extra one, since a demonstrative reading lumilangcheck
    never sees is a claim nobody has checked."""
    for state_file in variants or [None]:
        r = _lumilangcheck(doc, state_file)
        if r.returncode != 0:
            print(r.stdout, end="")
            print(r.stderr, end="", file=sys.stderr)
            suffix = f" with {state_file.name}" if state_file else ""
            print(f"DRIFT: lumilangcheck.js refuses {doc.name}{suffix}")
            return True
    return False


def _inline(classes, name, node):
    """Writes class `name` into `node`'s own `style`; false when a later class
    of the node states one of its keys, which a `style` would then beat."""
    ref = node["class"]
    refs = ref if isinstance(ref, list) else [ref]
    after = [r for r, _ in _refs(refs[refs.index(name) + 1:])]
    if any(set(classes[name]) & set(classes.get(r, {})) for r in after):
        return False
    node["style"] = {**classes[name], **node.get("style", {})}
    keep = [r for r in refs if r != name]
    node.pop("class")
    if keep:
        node["class"] = keep[0] if len(keep) == 1 else keep
    return True


def _kinds(node, in_group=False):
    """(node, its kind as KIND_KEYS names it) for `node` and every node under it; a 3D item, an instance or any
    node the table does not name is a kind that reads every key."""
    kind = node.get("type")
    yield node, f"shapes/{kind}" if in_group and kind else kind
    for child in node.get("children") or []:
        if "camera" in node:
            yield from ((item, f"camera/{item.get('type')}") for item, _ in _kinds(child))
        else:
            yield from _kinds(child, in_group or kind == "shapes")


def _reads(kind, key):
    """Whether a `kind` reads `key` from a class; a kind the table does not name reads every key."""
    return kind not in KIND_KEYS["reads"] or lumilanggen.table_uses(KIND_KEYS, kind, "class", key)


def _trim(doc):
    """Drops from each class the keys no node naming it reads (FMT-24), so one palette class may hold a box's
    `background-color` and a group polygon's `fill-color`."""
    users = {}
    for node, kind in _kinds(doc["root"]):
        named = [node.get("class"), *[patch.get("class") for patch in (node.get("when") or {}).values()]]
        for name, _ in (use for each in named for use in _refs(each)):
            users.setdefault(name, set()).add(kind)
    for name, kinds in users.items():
        if name in doc["classes"]:   # a copy: a generator may share one class body between documents
            doc["classes"][name] = {key: value for key, value in doc["classes"][name].items()
                                    if key == "when" or any(_reads(kind, key) for kind in kinds)}


def tidy(doc):
    """Drops the classes nothing names and the keys no node naming a class reads, and writes a class one node
    names plainly into that node's `style` (UI-52), so a generator may name classes freely."""
    _trim(doc)
    classes = doc["classes"]
    uses, held = _class_uses([doc["root"], doc.get("layers"), [c.get("root") for c in (doc.get("components") or {}).values()]])
    ramp = lambda name: name.rstrip("0123456789") != name and name.rstrip("0123456789") in held   # `s{n}` names s0, s1, ... (UI-104)
    for name in [n for n in classes if n not in held and not ramp(n) and len(uses.get(n, [])) < 2]:
        if all(_inline(classes, name, node) for node in uses.get(name, [])):
            del classes[name]
    return doc


def main(gen_file, build_doc, state=None, sequence=None, argv=None, extra=None, docs=None, over_budget=None):
    """`gen_file` is the caller's __file__; the directory it sits in names
    the document (<dir>.lumi.json) and the state file beside it.
    `over_budget` is `{stem: (doc, state)}`: documents past the device's
    budget on purpose, held to a refusal on the budget alone."""
    here = Path(gen_file).absolute().parent
    ap = argparse.ArgumentParser(description=f"generate {here.name}.lumi.json")
    ap.add_argument("--check", action="store_true",
                    help="diff against the committed file and validate it "
                         "through lumilangcheck.js; write nothing")
    args = ap.parse_args(argv)

    paths, want, variants = _plan(here, build_doc, state, sequence, extra, docs)
    over, held = _over_budget(here, over_budget)
    want += over

    if not args.check:
        for path, text in want:
            path.parent.mkdir(exist_ok=True)
            path.write_text(text)
            print(f"wrote {path.relative_to(ROOT)}")
        return 0

    if _drift(want) or any(_refused(doc, variants) for doc in paths) or _fits(held):
        return 1

    for doc in paths:
        print(f"{doc.relative_to(ROOT)}: matches, and lumilangcheck accepts it")
    return 0


def example_module(name):
    """Another example's generate.py, loaded as a module, so examples share a helper instead of a copy."""
    import importlib.util
    location = importlib.util.spec_from_file_location(name.replace("-", "_") + "_generate",
                                                      Path(__file__).absolute().parent / name / "generate.py")
    module = importlib.util.module_from_spec(location)
    location.loader.exec_module(module)
    return module
