#!/usr/bin/env python3
"""
lumilangcheck — refuse a bad panel document before a device ever sees it.

Four checks, and each catches something the others cannot:

  schema      is it a well-formed LumiLang document?
  capability  can *this* device render every part of it?
  budget      will it fit in the device's widget pool?
  bindings    does every binding have a declared state key?

The third one exists because the pool exhausts silently: past its limit LVGL
stops creating widgets, and the screen comes back faster and emptier with no
error anywhere. Arithmetic here is cheaper than a mystery in the field.

    lumilangcheck <doc.json> [--manifest m.json] [--state s.json]
"""
# @req FMT-1
# @req CAP-1
import argparse
import json
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent


def load(p):
    return json.loads(Path(p).read_text())


# --- schema -----------------------------------------------------------------

def check_schema(doc, problems):
    try:
        import jsonschema
    except ImportError:
        problems.append(("schema", "jsonschema not installed — structural check skipped"))
        return
    schema = load(HERE / "lumilang.schema.json")
    validator = jsonschema.Draft202012Validator(schema)
    for e in sorted(validator.iter_errors(doc), key=lambda e: list(e.path)):
        where = "/".join(str(x) for x in e.path) or "(root)"
        # jsonschema quotes the offending value in full; a 70-element array
        # makes the real complaint unreadable.
        msg = e.message if len(e.message) < 160 else e.message[:120] + " …" + e.message[-30:]
        problems.append(("schema", f"{where}: {msg}"))


# --- walk -------------------------------------------------------------------

def walk(node, path="root"):
    yield path, node
    for i, child in enumerate(node.get("children", [])):
        yield from walk(child, f"{path}/{i}")


def bindings_of(node):
    """Every {"$": key} anywhere in this node's own properties."""
    for k, v in node.items():
        if isinstance(v, dict) and "$" in v:
            yield k, v["$"]


# --- capability -------------------------------------------------------------

def check_capability(doc, man, problems):
    types = set(man.get("types", []))
    actions = set(man.get("actions", []))
    fonts = set(man.get("fonts", []))
    tokens = set(man.get("tokens", []))
    style_keys = set(man.get("style_keys", []))
    classes = set(man.get("classes", []))
    styles = doc.get("styles", {})

    for name, style in styles.items():
        for k, v in style.items():
            if k not in style_keys:
                problems.append(("capability", f"style '{name}': device has no style key '{k}'"))
            if k == "font" and v not in fonts:
                problems.append(("capability", f"style '{name}': device has no font role '{v}'"))
            if k in ("bg", "color", "border") and isinstance(v, str) \
                    and not v.startswith("#") and v not in tokens:
                problems.append(("capability", f"style '{name}': unknown colour token '{v}'"))

    for path, n in walk(doc["root"]):
        if n["t"] not in types:
            problems.append(("capability", f"{path}: device cannot render type '{n['t']}'"))
        for ref in ([n["s"]] if isinstance(n.get("s"), str) else n.get("s", [])):
            if ref not in styles:
                problems.append(("capability", f"{path}: style '{ref}' is not defined"))
        for _trigger, act in n.get("on", {}).items():
            for verb in act:
                if verb not in actions:
                    problems.append(("capability", f"{path}: device has no action '{verb}'"))
        for cls in n.get("when", {}):
            if cls not in classes:
                problems.append(("info", f"{path}: class '{cls}' does not apply to this device"))


# --- budget -----------------------------------------------------------------

def check_budget(doc, man, problems):
    nodes = sum(1 for _ in walk(doc["root"]))
    limit = man.get("max_nodes")
    if limit and nodes > limit:
        problems.append(("budget",
                         f"{nodes} nodes exceeds the device's limit of {limit} — "
                         f"the pool would exhaust silently"))
    per = man.get("pool_bytes_per_node")
    if per:
        problems.append(("info", f"{nodes} nodes ≈ {nodes * per:,} bytes of widget pool"))


# --- bindings ---------------------------------------------------------------

def check_bindings(doc, state, problems):
    declared = set(state or {})
    used = set()
    for path, n in walk(doc["root"]):
        for prop, key in bindings_of(n):
            used.add(key)
            if state is not None and key not in declared:
                problems.append(("binding", f"{path}: '{prop}' binds undeclared state '{key}'"))
    if state is not None:
        for unused in sorted(declared - used):
            problems.append(("info", f"state '{unused}' is declared but never bound"))


# --- ids --------------------------------------------------------------------

def check_ids(doc, problems):
    seen = {}
    for path, n in walk(doc["root"]):
        if "id" not in n:
            if n.get("on"):
                problems.append(("schema", f"{path}: interactive node has no id — "
                                           f"its events cannot be attributed"))
            continue
        if n["id"] in seen:
            problems.append(("schema", f"{path}: id '{n['id']}' already used at {seen[n['id']]}"))
        seen[n["id"]] = path


def main():
    ap = argparse.ArgumentParser(prog="lumilangcheck", description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("document")
    ap.add_argument("--manifest", help="the target device's capability manifest")
    ap.add_argument("--state", help="JSON object of declared state keys and defaults")
    a = ap.parse_args()

    doc = load(a.document)
    problems = []

    check_schema(doc, problems)
    if any(kind == "schema" for kind, _ in problems):
        report(problems)
        return 1     # everything downstream assumes a well-formed document

    check_ids(doc, problems)
    check_bindings(doc, load(a.state) if a.state else None, problems)
    if a.manifest:
        man = load(a.manifest)
        check_capability(doc, man, problems)
        check_budget(doc, man, problems)
    else:
        problems.append(("info", "no manifest given — capability and budget unchecked"))

    return report(problems)


def report(problems):
    fatal = [p for p in problems if p[0] != "info"]
    for kind, msg in problems:
        mark = "  ok  " if kind == "info" else " FAIL "
        print(f"[{mark}] {kind:<11} {msg}")
    print()
    if fatal:
        print(f"refused — {len(fatal)} problem(s); this document is not safe to send")
        return 1
    print("accepted — safe to send to this device")
    return 0


if __name__ == "__main__":
    sys.exit(main())
