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
# @req FMT-2
# @req CAP-1
# @req LIC-1
# The document this accepts or refuses is LumiLang, versioned by its own `lumilang`
# field and specified in SPEC.md, and the schema it is held against is this
# project's own. Nothing here parses or emits an LVGL XML Specification
# document.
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
    "grid":     lambda n: "cols" in n or "span" in n,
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

    def style_body(name, body, where):
        for k, v in body.items():
            if k == "when":
                # A class carries its own breakpoints (UI-19, SPEC section 5),
                # and every key inside one is as much a claim on the device as
                # the same key outside it. The patch's class name is checked
                # against `classes` the way a node's `when` already is.
                for cls, patch in v.items():
                    if cls not in classes:
                        problems.append(("info", f"style '{name}': class '{cls}' "
                                                 f"does not apply to this device"))
                    if isinstance(patch, dict):
                        style_body(name, patch, f"{where} when {cls}")
                continue
            if k not in style_keys:
                problems.append(("capability", f"style '{name}'{where}: device has no style key '{k}'"))
            if k == "font" and v not in fonts:
                problems.append(("capability", f"style '{name}'{where}: device has no font role '{v}'"))
            if k in ("bg", "color", "border") and isinstance(v, str) \
                    and not v.startswith("#") and v not in tokens:
                problems.append(("capability", f"style '{name}'{where}: unknown colour token '{v}'"))

    for name, style in styles.items():
        style_body(name, style, "")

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
            # Read through the classes the node names: a document whose `cols`
            # or millimetres arrive from a class asks the device for `grid` and
            # `mm` exactly as much as one that writes them on the node, and a
            # feature check that could not see them would pass a document the
            # device cannot draw. @req UI-19
            eff = _patched(doc, n, None)
            for name, uses in FEATURES.items():
                if uses(eff) and name not in features:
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

#: The realised window, mirroring panel/main/lumilang.c's virt_window(). Fourteen
#: items span a viewport (the size-class ladder's top boundary, CLASS_WIDE_MM
#: over the 7 mm touch floor), one more for the straddle, and `margin` either
#: side. lumilang.c both charges this and refuses to realise past it, so the two
#: agree by construction there; the constants are restated here because this
#: file cannot read them, exactly as the 16 below already is.
VIRT_VIEW_LINES = 14


def each_window(node):
    """How many copies of the template `node`'s `each` is charged.

    The renderer virtualises every `each`: it builds what the viewport spans
    plus `margin` either side, never `max`, so charging `max` refused a list
    at exactly the length a literal one was refused at. panel/main/lumilang.c's
    cost_walk() charges min(max, window) and its virt_resync() will not
    realise more than that window, so the panel cannot spend more pool than
    it was charged for. This has to arrive at the same number, or the checker
    refuses a document the panel would draw. @req UI-15 @req CAP-1

    A wrapping container keeps the `max` charge: its window is
    items-per-line x lines and items-per-line is a second unknown. `wrap` is
    a patchable property, so a `wrap: true` in any `when` branch counts - the
    safe direction, since it only ever makes the node dearer. `wrap: false`
    does not: lumilang.c resolves this with cJSON_IsTrue(), and a document that
    says it does not wrap must not be charged `max` for saying so.
    """
    each = node["each"]
    max_items = each.get("max", 16)
    if node.get("wrap") is True or any(
            patch.get("wrap") is True for patch in node.get("when", {}).values()):
        return max_items
    margin = each.get("margin", 0 if each.get("overflow") == "page" else 1)
    return min(max_items, VIRT_VIEW_LINES + 1 + 2 * max(margin, 0))


def count_nodes(node):
    """Widgets this node will become. A template under `each` is built once
    per item of the realised window (each_window() above), and that is what
    the pool sees; the checker has to count the same way or a list of rooms
    passes here and is refused by the panel.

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
        return own + each_window(node) * count_nodes(kids[0])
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
    for path, raw in walk_doc(doc):
        kids = raw.get("children", [])
        # Read through the classes the node names (UI-19): a row whose `gap`
        # or whose children's `w` come from a class overflows the same way one
        # that writes them out does.
        n = _patched(doc, raw, None)
        if n.get("t") not in ("row", "col") or len(kids) < 2 or n.get("scroll"):
            continue
        # A grid's children are not siblings sharing one line, so this
        # arithmetic says nothing about them. check_grid() has the percent
        # rule that does apply there.
        if "cols" in n:
            continue
        axis = "w" if n["t"] == "row" else "h"
        shares = [_pct(_patched(doc, k, None).get(axis)) for k in kids]
        if any(s is None for s in shares):
            continue
        total = sum(shares)
        gap = n.get("gap", 0)
        if total > 100 or (total == 100 and gap):
            problems.append(("warn", f"{path}: children ask for {total}% of the {axis} "
                                     f"plus gap {gap!r} between them - the last one "
                                     f"overflows; use `fill` for shares"))


# --- grid -------------------------------------------------------------------

# Both bounds are `panel/main/lumilang.c`'s, and they are here as well because a
# document that exceeds them has to be refused before it reaches a panel: the
# renderer's answer is to fall back to a flow, which is safe but is not what
# the document asked for. lumilang/test_lumilang.py holds the two copies equal.
GRID_MAX_COLS = 12
GRID_MAX_ROWS = 16

CLASSES = ("round", "compact", "regular", "wide", "portrait", "landscape")


# The layout keys a style class may carry - `$defs/patch` minus `t`, `s`,
# `hidden` and `pad`. lumilang/test_lumilang.py holds this, lumilang.c's
# CLASS_LAYOUT_KEYS and the schema equal in all directions. @req UI-19
CLASS_LAYOUT_KEYS = frozenset((
    "w", "h", "min_w", "min_h", "max_w", "max_h", "grow", "span",
    "gap", "align", "justify", "wrap", "cols",
    "lines", "text_align", "overflow", "scroll", "snap",
))


def _class_bodies(doc, node, cls=None):
    """The style classes a node names, in application order.

    `style_refs` flattens both branches of a conditional reference, because a
    checker does not have the state and a finding that depends on it would not
    be a finding. So a node whose class is chosen by a condition is read here
    as if every branch applied, later branch winning - the same pessimism the
    node budget already uses for `each`.

    `cls` picks WHICH `s` to read. A `when` patch may swap the whole class
    list (`when: {compact: {s: "narrow"}}`), and the renderer resolves `s`
    through patched() like any other key - so a checker that always read the
    node's own `s` would grade a compact panel against the classes a wide one
    applies, and pass a document whose swapped-in class carries a `cols` or a
    `w` it never looked at. lumilang.c's cost_cols() walks the patched `s` for
    the same reason on the charging side. @req UI-19"""
    styles = doc.get("styles", {})
    patch = node.get("when", {}).get(cls) if cls else None
    src = patch if isinstance(patch, dict) and "s" in patch else node
    return [styles[r] for r in style_refs(src) if isinstance(styles.get(r), dict)]


def _all_class_bodies(doc, node):
    """Every class this node could name under any size class - its own `s` and
    each one a `when` patch swaps in. Used to decide which size classes are
    worth reading a container a second time for."""
    out = list(_class_bodies(doc, node))
    for cls in CLASSES:
        for body in _class_bodies(doc, node, cls):
            if body not in out:
                out.append(body)
    return out


def _patched(doc, node, cls):
    """A node as one size class leaves it, over the classes it names.

    SPEC.md section 5's four levels, lowest first: each class's own layout
    keys then that class's `when` patch, class by class in `s` order so a
    later class wins; then the node's own properties; then the node's `when`
    patch. Only the eighteen keys a class may carry come from a class, which
    is why `t` here is always the node's own.

    Classes are additive and a later one wins (SPEC.md section 4), so the true
    set of effective nodes is a lattice. This checks the base and each class
    alone, which is what documents actually write - a `cols` in one class at a
    time - and is the difference between catching `when: {compact: {cols: 2}}`
    against a `span: 4` child and catching nothing at all."""
    out = {}
    for body in _class_bodies(doc, node, cls):
        out.update({k: v for k, v in body.items() if k in CLASS_LAYOUT_KEYS})
        patch = body.get("when", {}).get(cls) if cls else None
        if isinstance(patch, dict):
            out.update({k: v for k, v in patch.items() if k in CLASS_LAYOUT_KEYS})
    out.update(node)
    patch = node.get("when", {}).get(cls) if cls else None
    if isinstance(patch, dict):
        out.update(patch)
    return out


def _grid_rows(doc, node, cls, cols):
    """Rows the children need, counted the way lumilang.c places them: a child
    whose span does not fit what is left of the line starts the next line."""
    row = col = 0
    kids = node.get("children", [])
    n = node["each"].get("max", 16) if "each" in node and kids else None
    seq = [kids[0]] * n if n is not None else kids
    for k in seq:
        span = min(max(int(_patched(doc, k, cls).get("span", 1)), 1), cols)
        if col + span > cols:
            row += 1
            col = 0
        col += span
        if col >= cols:
            col = 0
            row += 1
    return max(row + (1 if col else 0), 1)


def _grid_findings(doc, n, cls, path):
    """Everything wrong with one container read as one size class leaves it.

    Returned as (kind, text) without the class in the text, so the caller can
    tell a finding that is true of the base document from one that only a
    patch creates - which is the difference between saying a thing once and
    saying it seven times."""
    out = []
    kids = n.get("children", [])
    e = _patched(doc, n, cls)
    cols = e.get("cols")

    if cols is None:
        if any("span" in _patched(doc, k, cls) for k in kids):
            out.append(("grid", f"{path}: a child says `span` and this container "
                                f"has no `cols` — only a grid has cells to span"))
        return out

    if e.get("t") != "row":
        out.append(("grid", f"{path}: `cols` on a `{e.get('t')}`. It is honoured "
                            f"on a `row` and nowhere else — on a `col` it would "
                            f"have to mean a second fill order (SPEC.md "
                            f"section 3)"))
        return out
    if e.get("wrap"):
        out.append(("grid", f"{path}: `wrap` beside `cols`. `cols` IS the wrap "
                            f"point; delete the `wrap`"))
    if e.get("justify") == "between":
        out.append(("grid", f"{path}: `justify: between` on a grid — its columns "
                            f"are already even, so there is nothing to "
                            f"distribute"))

    for i, k in enumerate(kids):
        span = _patched(doc, k, cls).get("span")
        if span is not None and span > cols:
            out.append(("grid", f"{path}/{i}: `span` {span} in a grid {cols} "
                                f"columns wide"))

    rows = _grid_rows(doc, e, cls, cols)
    if rows > GRID_MAX_ROWS:
        out.append(("grid", f"{path}: {len(kids)} children in {cols} columns is "
                            f"{rows} rows and {GRID_MAX_ROWS} is the bound — "
                            f"sixteen rows on the shortest panel in TOUCH.md "
                            f"section 13 are 11 px each against a 46 px target. "
                            f"The renderer falls back to a flow, which is not "
                            f"what this document asked for"))

    # A span that does not fit the rest of its line leaves the tail of that
    # line empty. Deterministic and stated in SPEC.md section 3, and nearly
    # always a span somebody did not mean - so it is said, and said as a
    # warning because a document may want exactly that.
    col = 0
    for i, k in enumerate(kids):
        span = min(max(int(_patched(doc, k, cls).get("span", 1)), 1), cols)
        if col + span > cols:
            out.append(("warn", f"{path}/{i}: a `span` of {span} does not fit "
                                f"the {cols - col} column(s) left on its line, "
                                f"so it starts the next one and leaves them "
                                f"empty"))
            col = 0
        col = (col + span) % cols

    # `%` on a grid child is a share of the grid's content box and not of the
    # cell: LVGL resolves a percentage against the parent object, and a cell is
    # not an object. Almost nobody means that, and `fill` is the cell.
    for i, k in enumerate(kids):
        for axis in ("w", "h"):
            if _pct(_patched(doc, k, cls).get(axis)) is not None:
                out.append(("warn", f"{path}/{i}: `{axis}` in percent inside a "
                                    f"grid is a share of the whole grid, not of "
                                    f"the cell — `fill` is the cell"))
    return out


def check_grid(doc, problems):
    # @req UI-16
    """`cols` and `span`, against the shape the renderer will actually build.

    The column count is the whole reason the property exists, so every check
    here is about the count staying the count. A `cols` on a `col` is not a
    grid at all; a `span` with no `cols` over it is a child with a shape in
    mind and a plain row underneath; a `wrap` beside a `cols` states the wrap
    point twice and differently, and is a line somebody forgot to delete while
    migrating off `wrap`.

    Checked once on the base document and then again as each size class leaves
    it, because `when` is where a column count is *meant* to vary and is
    therefore where a `cols: 2` meets the `span: 4` that was fine at eight. A
    class is only looked at when something in this container is actually
    patched for it, and a finding already true of the base is not repeated —
    otherwise one mistake is seven lines of output and the one that is a real
    patch failure is the hardest of them to spot."""
    for path, n in walk_doc(doc):
        base = _grid_findings(doc, n, None, path)
        problems.extend(base)
        seen = {text for _, text in base}
        # A size class is worth a second reading of this container when
        # anything it reads is patched for it - on the node, on a child, or
        # inside a class either of them names (UI-19).
        whens = [n.get("when", {})] + [k.get("when", {}) for k in n.get("children", [])]
        for node in [n] + n.get("children", []):
            whens += [b.get("when", {}) for b in _all_class_bodies(doc, node)]
            # A `when` that swaps `s` is itself a reason to read this
            # container again for that size class, even when neither the node
            # nor the class it swaps in carries a `when` of its own.
            whens += [{c: patch for c, patch in node.get("when", {}).items()
                       if isinstance(patch, dict) and "s" in patch}]
        patched = {c for c in CLASSES if any(c in w for w in whens)}
        for cls in CLASSES:
            if cls not in patched:
                continue
            for kind, text in _grid_findings(doc, n, cls, path):
                if text in seen:
                    continue
                seen.add(text)
                problems.append((kind, f"on `{cls}`, {text}"))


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
    check_grid(doc, problems)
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
