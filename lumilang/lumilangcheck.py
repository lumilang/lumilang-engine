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


def roots(doc):
    """The root and every layer's root, with the path each is reported under.

    Layers were added after every check here was written against `root`
    alone, and the first document with a sheet passed the budget by the size
    of its sheet. Anything that walks a document walks this."""
    yield "root", doc["root"]
    for i, layer in enumerate(doc.get("layers", [])):
        yield f"layers/{i}/root", layer["root"]


def walk_doc(doc):
    for path, root in roots(doc):
        yield from walk(root, path)


def bindings_of(node):
    """Every {"$": key} anywhere in this node's own properties - a bound
    value, a conditional style, an `each` source, an emit chosen from the
    state."""
    for k, v in node.items():
        if k == "s":
            for cond in style_conditions(node):
                yield "s", cond["$"]
            continue
        if isinstance(v, dict) and "$" in v:
            yield k, v["$"]
        if k == "on" and isinstance(v, dict):
            for trig, act in v.items():
                if isinstance(act, dict) and isinstance(act.get("emit"), dict):
                    yield f"on.{trig}", act["emit"]["$"]


def style_refs(node):
    """Every style name an `s` can end up applying: a name, a list, a
    condition's branches, and any of those nested in any of the others."""
    out = []
    def flat(s):
        if isinstance(s, str):
            out.append(s)
        elif isinstance(s, list):
            for x in s:
                flat(x)
        elif isinstance(s, dict):
            for k in ("then", "else"):
                if k in s:
                    flat(s[k])
    flat(node.get("s"))
    return out


def style_conditions(node):
    """The conditions inside an `s`, for the binding check."""
    out = []
    def find(s):
        if isinstance(s, list):
            for x in s:
                find(x)
        elif isinstance(s, dict):
            out.append(s)
            for k in ("then", "else"):
                find(s.get(k))
    find(node.get("s"))
    return out


# What a document uses that a renderer can decline to have. The names are
# the manifest's `features` list; a manifest without one is taken to have
# them all, which is what a manifest written before this list meant.
FEATURES = {
    "wrap":     lambda n: "wrap" in n,
    "snap":     lambda n: "snap" in n,
    "overflow": lambda n: any(k in n for k in ("overflow", "lines", "text_align")),
    "each":     lambda n: "each" in n,
    "style_if": lambda n: bool(style_conditions(n)),
    "hold":     lambda n: "hold" in n.get("on", {}),
    "mm":       lambda n: any(isinstance(v, str) and v.endswith("mm") for v in n.values()),
    "transition": lambda n: "transition" in n,
}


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

    features = man.get("features")
    if features is None:
        problems.append(("info", "manifest declares no features — assuming all"))
    else:
        features = set(features)
    if doc.get("layers") and features is not None and "layers" not in features:
        problems.append(("capability", "device has no layers; the document's overlays would not render"))
    max_layers = man.get("max_layers")
    if max_layers and len(doc.get("layers", [])) > max_layers:
        problems.append(("capability", f"{len(doc['layers'])} layers exceeds the device's {max_layers}"))

    for path, n in walk_doc(doc):
        if n["t"] not in types:
            problems.append(("capability", f"{path}: device cannot render type '{n['t']}'"))
        for ref in style_refs(n):
            if ref not in styles:
                problems.append(("capability", f"{path}: style '{ref}' is not defined"))
        for _trigger, act in n.get("on", {}).items():
            for verb in act:
                if verb not in actions:
                    problems.append(("capability", f"{path}: device has no action '{verb}'"))
        for cls in n.get("when", {}):
            if cls not in classes:
                problems.append(("info", f"{path}: class '{cls}' does not apply to this device"))
        if features is not None:
            for name, uses in FEATURES.items():
                if uses(n) and name not in features:
                    problems.append(("capability", f"{path}: device has no '{name}'"))
        if "each" in n and n["each"].get("max", 16) > man.get("each_max", 64):
            problems.append(("capability", f"{path}: each.max {n['each']['max']} exceeds the device's {man.get('each_max', 64)}"))
        if "motion" in n:
            # SPEC 9: ambient motion is declared by kind, and the device
            # says which kinds it draws (`motion_kinds`). None exist yet, so
            # a declared kind is reported and the document is not refused:
            # the renderer counts it (motion_declared) and draws nothing,
            # which a screenshot at any tick will show.
            kind = n["motion"].get("kind", "?")
            kinds = man.get("motion_kinds", [])
            if kind not in kinds:
                problems.append(("info", f"{path}: motion '{kind}' is declared; this device draws no such kind (it renders still)"))


# --- budget -----------------------------------------------------------------

def count_nodes(node):
    """Widgets this node will become. A template under `each` is built once
    per item up to `max` (16 when the document does not say), and that is
    what the pool sees; the checker has to count the same way or a list of
    rooms passes with 20 nodes and exhausts the pool with 200.

    A `button` or an `arc` that carries `text` is two widgets and not one: the
    renderer centres a label inside it (lumilang.c, build()), counts it in its own
    report, and the pool pays for it. Counting it as one was a 67% under-count
    on the screen that most needs the arithmetic - the calculator's keypad is
    24 document nodes and 40 widgets - which is a budget check that passes the
    document that exhausts the pool. @req CAP-1
    """
    own = 1
    if node.get("t") in ("button", "arc") and "text" in node:
        own += 1
    kids = node.get("children", [])
    if "each" in node and kids:
        return own + node["each"].get("max", 16) * count_nodes(kids[0])
    return own + sum(count_nodes(k) for k in kids)


def check_budget(doc, man, problems):
    nodes = sum(count_nodes(r) for _, r in roots(doc))
    # A layer costs its holder, scrim and sheet before its first node.
    nodes += 3 * len(doc.get("layers", []))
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
    scoped = set()      # paths under an `each`, where `.field` is an item's
    for path, n in walk_doc(doc):
        inside = any(path.startswith(s + "/") for s in scoped)
        if "each" in n:
            scoped.add(path)
            if len(n.get("children", [])) != 1:
                problems.append(("schema", f"{path}: an each container has exactly one child, the template"))
            key = n["each"]["$"]
            used.add(key)
            if state is not None:
                if key not in declared:
                    problems.append(("binding", f"{path}: each binds undeclared state '{key}'"))
                elif not isinstance(state[key], list):
                    problems.append(("binding", f"{path}: each over '{key}', which is not an array in the state"))
        for prop, key in bindings_of(n):
            if key.startswith("."):
                if not inside:
                    problems.append(("binding", f"{path}: '{prop}' reads item field '{key}' outside an each"))
                continue
            used.add(key)
            if state is not None and key not in declared:
                problems.append(("binding", f"{path}: '{prop}' binds undeclared state '{key}'"))
    for i, layer in enumerate(doc.get("layers", [])):
        for prop, key in bindings_of({k: v for k, v in layer.items() if k != "root"}):
            used.add(key)
            if state is not None and key not in declared:
                problems.append(("binding", f"layers/{i}: '{prop}' binds undeclared state '{key}'"))
    if state is not None:
        for unused in sorted(declared - used):
            problems.append(("info", f"state '{unused}' is declared but never bound"))


# --- ids --------------------------------------------------------------------

def check_ids(doc, problems):
    seen = {}
    for i, layer in enumerate(doc.get("layers", [])):
        seen[layer["id"]] = f"layers/{i}"
    for path, n in walk_doc(doc):
        if "id" not in n:
            if n.get("on"):
                problems.append(("schema", f"{path}: interactive node has no id — "
                                           f"its events cannot be attributed"))
            continue
        if n["id"] in seen:
            problems.append(("schema", f"{path}: id '{n['id']}' already used at {seen[n['id']]}"))
        seen[n["id"]] = path


# --- layout -----------------------------------------------------------------

def _pct(v):
    return int(v[:-1]) if isinstance(v, str) and v.endswith("%") else None


def check_percent(doc, problems):
    # @req UI-7
    """Siblings sized in percent, plus the gaps between them, over 100.

    A percentage is of the parent's content box and a gap is added between
    siblings after that, so two 50% children with any gap at all are wider
    than their row: the second is pushed off the edge, exactly as a 320 px
    row with two 160 px keys and a 13 px gap is. Nothing in the flow says so
    - LVGL lays out what it is given - and the failure is a key with its
    right edge cut off, in a screenshot, if somebody looks. The fix is the
    rule SPEC.md section 3 gives: shares are `fill` (flex grow), which
    divides what is left *after* the gaps; percent is for a part that must
    stay a part - a 30% label beside a `fill` slider.

    A warning rather than a refusal: the row may be meant to scroll, or the
    overflow may be one pixel a person accepted. It is loud because the
    alternative was silent."""
    for path, n in walk_doc(doc):
        kids = n.get("children", [])
        if n.get("t") not in ("row", "col") or len(kids) < 2 or n.get("scroll"):
            continue
        axis = "w" if n["t"] == "row" else "h"
        shares = [_pct(k.get(axis)) for k in kids]
        if any(s is None for s in shares):
            continue
        total = sum(shares)
        gap = n.get("gap", 0)
        if total > 100 or (total == 100 and gap):
            problems.append(("warn", f"{path}: children ask for {total}% of the {axis} "
                                     f"plus gap {gap!r} between them - the last one "
                                     f"overflows; use `fill` for shares"))


# --- layers -----------------------------------------------------------------

def check_layers(doc, problems):
    # @req UI-8
    """What a layer promises about its own dismissal, checked against what
    it contains. `dismiss: button` with no button is a sheet nothing on the
    glass can close; `tap-outside` with no `on.dismiss` is a scrim that eats
    the tap and tells nobody. Both are the one thing a modal must never be:
    a dead end with the app behind it (TOUCH.md rule 18)."""
    for i, layer in enumerate(doc.get("layers", [])):
        where = f"layers/{i}"
        dismiss = layer.get("dismiss", "tap-outside")
        has_tap = any("tap" in n.get("on", {}) for _, n in walk(layer["root"]))
        if dismiss == "button" and not has_tap:
            problems.append(("layer", f"{where}: dismiss is 'button' and nothing inside emits on tap"))
        if dismiss == "tap-outside" and "dismiss" not in layer.get("on", {}):
            problems.append(("layer", f"{where}: dismiss is 'tap-outside' and there is no on.dismiss to emit"))
        if not isinstance(layer.get("hidden"), dict):
            problems.append(("info", f"{where}: 'hidden' is not bound, so this layer is always "
                                     f"{'hidden' if layer.get('hidden') else 'shown'}"))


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
    check_layers(doc, problems)
    check_percent(doc, problems)
    check_bindings(doc, load(a.state) if a.state else None, problems)
    if a.manifest:
        man = load(a.manifest)
        check_capability(doc, man, problems)
        check_budget(doc, man, problems)
    else:
        problems.append(("info", "no manifest given — capability and budget unchecked"))

    return report(problems)


def report(problems):
    fatal = [p for p in problems if p[0] not in ("info", "warn")]
    for kind, msg in problems:
        mark = "  ok  " if kind == "info" else " WARN " if kind == "warn" else " FAIL "
        print(f"[{mark}] {kind:<11} {msg}")
    print()
    if fatal:
        print(f"refused — {len(fatal)} problem(s); this document is not safe to send")
        return 1
    print("accepted — safe to send to this device")
    return 0


if __name__ == "__main__":
    sys.exit(main())
