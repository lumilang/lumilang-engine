#!/usr/bin/env python3
"""
lumilangcheck — refuse a bad panel document before a device ever sees it.

Ten checks, and each catches something the others cannot:

  schema      is it a well-formed LumiLang document?
  depth       does it nest deeper than the device's own parser allows?
  capability  can *this* device render every part of it?
  budget      will it fit in the device's widget pool?
  bindings    does every binding have a declared state key?
  style dup   is a style bundle written per node where a class would do?
  doc cost    what will it retain of the device's internal DRAM?
  fast path   does a state change patch the values, or rebuild the tree?
  each shape  is this list written the expensive way round?
  font roles  does it draw letters in a face that has none?

The last four are the authoring rules of SPEC.md section 13, in the form a
machine can hold a document to. They warn rather than refuse: an inefficient
document is still a correct one, and a check that refuses over efficiency is
a check somebody routes around. What they will not do is stay quiet, because
the whole difficulty with all four is that the screen looks right either way.

The third one exists because the pool exhausts silently: past its limit LVGL
stops creating widgets, and the screen comes back faster and emptier with no
error anywhere. Arithmetic here is cheaper than a mystery in the field.

    lumilangcheck <doc.json> [--manifest m.json] [--state s.json]

Exit status: 0 the document is safe to send, 1 it is refused, **2 the question
could not be asked** — today that means `jsonschema` is not installed, so the
schema check could not run and nothing downstream could be trusted either. 2 is
deliberately not 1 and deliberately not 0: it is not a verdict on the document,
and this check will not report green for a document it never validated. Same
distinction, and the same status, as tools/idfcheck.py and tools/prgate.py.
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

sys.path.insert(0, str(Path(__file__).resolve().parent))
import motion  # noqa: E402  the motion model, UI-35
from route import MAX_ROUTES  # noqa: E402

HERE = Path(__file__).resolve().parent
LUMINODE_H = HERE.parent / "panel" / "main" / "luminode.h"

# "I could not check" is not "I checked and it is broken". The status this
# exits with when the schema check cannot run at all.
CANNOT_CHECK = 2


def load(p):
    return json.loads(Path(p).read_text())


# --- the one dependency -----------------------------------------------------
#
# `jsonschema` is not optional here and never was: the schema check is the one
# every other check assumes has already passed, so without it this program has
# nothing to say about a document. What it used to do was append a *problem* to
# the list and refuse — producing, on any host without the module, a red
# indistinguishable in shape from a document fault:
#
#     [ FAIL ] schema      jsonschema not installed — structural check skipped
#     refused — 1 problem(s); this document is not safe to send
#
# 10 of 47 runs on 2026-09-05/06 ended exactly there (21%), and each one cost
# an agent the same investigation before concluding `main` failed identically
# (~/research/verification-overhead.md §3). A gate that cannot say anything, and
# says it in the shape of a failure, spends attention every single time.
#
# The dependency is not un-declared — it is declared in three places, and one
# of them simply did not take effect on the host that ran this. So the fix is
# not another declaration; it is for the failure to say which of the three to
# look at, and to exit a status that does not read as "your document is bad".
#
# What it must NOT do is pass. A check that degrades to green is worse than one
# that fails: it is a green nobody re-derives.
NO_JSONSCHEMA = """\
lumilangcheck: jsonschema is not installed, so the structural check cannot run.

This is the environment, not the document — nothing here is a verdict on the
tree. The schema check is what every other check here assumes has already
passed, so none of them ran either.

    pip install 'jsonschema>=4,<5'

The dependency is already declared in three places, and one of them did not
take effect on this host:

    .github/ci-requirements.txt        what CI installs, pinned to a major
    k8s/esp32-lab/lab-template.yml     a full lab, into the IDF venv
    k8s/esp32-lab/tiny-template.yml    a tinylab, into its own pylib/

Both lab templates print a line at start-up when that install fails, so the
lab's own start-up log will say whether this was it.

Exit status 2, not 1: this is "I could not check", not "I checked and it is
broken", and lumilangcheck will not report green for a document it never
validated."""


def jsonschema_or_none():
    """The module, or None — asked as its own question so that "this check
    could not run" never has to travel through the problem list, which is for
    things that are wrong with a document."""
    try:
        import jsonschema
    except ImportError:
        return None
    return jsonschema


# --- schema -----------------------------------------------------------------

def _union_causes(e):
    """The sub-errors worth reporting for a tagged-union failure on `$defs/node`:
    the one branch whose own `t` matched, or one synthesized enum message
    when none did, de-duplicated either way."""
    if not e.context:
        return [e]
    import jsonschema
    groups = {}
    for c in e.context:
        idx = c.schema_path[0] if c.schema_path else None
        groups.setdefault(idx, []).append(c)
    matched = [g for g in groups.values() if not any(x.validator == "const" for x in g)]
    if len(matched) == 1:
        pool = matched[0]
    elif not matched:
        # No branch's own `t` matched: one enum error, not twelve.
        consts = [c for g in groups.values() for c in g if c.validator == "const"]
        wants = sorted(c.validator_value for c in consts)
        got = consts[0].instance
        pool = [jsonschema.exceptions.ValidationError(
            f"{got!r} is not one of {wants!r}")]
    else:
        pool = e.context
    seen, out = set(), []
    for c in pool:
        if c.message not in seen:
            seen.add(c.message)
            out.append(c)
    return out


def check_schema(doc, problems):
    # No ImportError branch here, deliberately. main() has already refused with
    # NO_JSONSCHEMA before any document was read, so this one was unreachable
    # from the CLI - and a second, quieter answer would keep the old
    # document-shaped failure alive for any other caller, which is the exact
    # thing this change removes. Without the module a direct call raises
    # ImportError, which is the truth about what happened.
    import jsonschema
    schema = load(HERE / "lumilang.schema.json")
    validator = jsonschema.Draft202012Validator(schema)
    for e in sorted(validator.iter_errors(doc), key=lambda e: list(e.path)):
        where = "/".join(str(x) for x in e.path) or "(root)"
        for sub in _union_causes(e):
            sub_where = where
            if sub is not e and sub.path:
                sub_where = "/".join(str(x) for x in list(e.path) + list(sub.path))
            # jsonschema quotes the offending value in full; a 70-element array
            # makes the real complaint unreadable.
            msg = sub.message if len(sub.message) < 160 else sub.message[:120] + " …" + sub.message[-30:]
            problems.append(("schema", f"{sub_where}: {msg}"))


# --- depth --------------------------------------------------------------

def luminode_max_depth():
    """LUMINODE_MAX_DEPTH, read from the one place the device's own limit is
    defined - not a second, independently-maintained number here. Before
    this, lumilangcheck said "accepted" for a document the device then refused
    with "nested deeper than LUMINODE_MAX_DEPTH" (luminode.c) - confirmed for real
    against research/neon-watchface.md §2e, a twelve-marker classical clock
    face.

    @req CAP-4
    """
    m = re.search(r'#define\s+LUMINODE_MAX_DEPTH\s+(\d+)', LUMINODE_H.read_text())
    assert m, f"{LUMINODE_H} no longer defines LUMINODE_MAX_DEPTH the way this reads"
    return int(m.group(1))


def json_depth(value):
    """The deepest luminode_parse's conv() would recurse parsing `value` as a
    whole document on its own. conv() (luminode.c) is called once, on the
    document object itself, and increments `depth` on entering *every*
    value it converts - not just an object or array, a string/number/bool/
    null leaf counts too - so the deepest point in a document is one more
    than the deepest point among everything one level in. An object
    MEMBER'S KEY costs nothing: luminode.c's conv() reads a key straight off
    the jsmn token instead of recursing into it, so only values are walked
    here, matching that exactly.

    Deliberately not "count lumilang nodes and multiply by a derived per-node
    cost" - the schema nests JSON under `children`, `layers[].root`, `s`'s
    `then`/`else` chains and `each` templates all at once, and a multiplier
    tuned to one of those would silently stop matching the device the day
    a document leans on another. Walking the actual JSON structure, the one
    luminode_parse itself walks, cannot drift from it.

    Also deliberately not `_leaves()` (further down this file): `_leaves()`
    drops an empty `{}`/`[]` from its output entirely, so a document whose
    deepest point is an empty container with no leaf value anywhere under it
    reads as shallower than it is - conv() still recurses into and charges
    depth for that container even though it has nothing further to walk.
    Every real node carries a required `t`, so the two agree on every
    document the schema accepts; they can disagree on one that has not
    reached check_schema() yet, which check_depth() must not assume."""
    if isinstance(value, dict):
        return 1 + max((json_depth(v) for v in value.values()), default=0)
    if isinstance(value, list):
        return 1 + max((json_depth(v) for v in value), default=0)
    return 1


def check_depth(doc, problems):
    limit = luminode_max_depth()
    depth = json_depth(doc)
    if depth > limit:
        problems.append(("depth",
                         f"document nests {depth} JSON levels deep, over the "
                         f"device's LUMINODE_MAX_DEPTH of {limit} — the panel "
                         f"refuses this outright with 'nested deeper than "
                         f"LUMINODE_MAX_DEPTH'"))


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


# --- repeat (UI-51) -----------------------------------------------------

def node_repeat_count(node):
    """A `repeat` node's literal `count` (UI-51), or None for any other node -
    the one predicate every repeat-aware walk shares. A malformed `count` is
    check_schema()'s problem."""
    if node.get("t") != "repeat":
        return None
    c = node.get("count")
    return c if isinstance(c, int) and not isinstance(c, bool) and c >= 0 else None


def laid_out(kids):
    """The siblings a parent lays out: a `repeat` node is its children,
    `count` times over (UI-51)."""
    out = []
    for k in kids:
        c = node_repeat_count(k)
        out += laid_out(k.get("children", [])) * c if c is not None else [k]
    return out


def walk_repeat_aware(node, path="root", in_repeat=False):
    """Like `walk()`, plus whether `node` sits under a `repeat` node, whose
    `i`/`total` reach every level of its subtree (UI-51)."""
    yield path, node, in_repeat
    child_in_repeat = in_repeat or node_repeat_count(node) is not None
    for i, child in enumerate(node.get("children", [])):
        yield from walk_repeat_aware(child, f"{path}/{i}", child_in_repeat)


def walk_doc_repeat_aware(doc):
    for path, root in roots(doc):
        yield from walk_repeat_aware(root, path, False)


def walk_repeat_mult(node, path="root", mult=1):
    """Like `walk()`, plus how many device-side copies of `node`'s own
    properties exist: 1 outside any `repeat`, its `count` under one (they do
    not nest). fastpath_verdict() (CAP-3) counts patch entries by it."""
    c = node_repeat_count(node)
    own_mult = mult * c if c is not None else mult
    yield path, node, own_mult
    for i, child in enumerate(node.get("children", [])):
        yield from walk_repeat_mult(child, f"{path}/{i}", own_mult)


def walk_doc_repeat_mult(doc):
    for path, root in roots(doc):
        yield from walk_repeat_mult(root, path, 1)


def walk_placed(doc):
    """(path, node, parent, in_repeat, in_each) for every node: `parent` is
    the node that lays it out - through any `repeat` - and the flags say
    whether it sits under a repeat or an `each` row. @req UI-51"""
    def walk(node, path, parent, in_repeat, in_each):
        yield path, node, parent, in_repeat, in_each
        is_repeat = node_repeat_count(node) is not None
        for i, child in enumerate(node.get("children", [])):
            yield from walk(child, f"{path}/{i}", parent if is_repeat else node,
                            in_repeat or is_repeat, in_each or isinstance(node.get("each"), dict))

    for path, root in roots(doc):
        yield from walk(root, path, None, False, False)


def check_repeat(doc, problems):
    """What `$defs/node_repeat` cannot say: a repeat has a parent to expand
    into (never a root), and does not nest - in another repeat, or in an
    `each` row, which is realised outside the build recursion
    (lumilang_virt.inc) where no `i` composes with the row's index. @req UI-51"""
    for path, node, parent, in_repeat, in_each in walk_placed(doc):
        if node_repeat_count(node) is None:
            continue
        if parent is None:
            problems.append(("schema", f"{path}: a repeat has no parent to expand into"))
        elif in_repeat or in_each:
            where = "another repeat" if in_repeat else "an each container's row template"
            problems.append(("schema", f"{path}: a repeat nested inside {where} is refused"))


def _when_bindings(node):
    """A `when` patch may carry a bound `s` (schema `$defs/patch`), live at
    any size whose classes select the patch - so a scan that stops at the
    node's own properties reports a real binding as absent. `when` does not
    nest inside a patch, so one level is all. Split out so its own loop and
    checks are not also bindings_of()'s CCN."""
    for cls, patch in (node.get("when") or {}).items():
        if isinstance(patch, dict):
            for prop, key in bindings_of({k: v for k, v in patch.items()
                                          if k != "when"}):
                yield f"when.{cls}.{prop}", key


def _prop_bindings(k, v):
    """One property's own bindings: a `$` key, or - only ever possible on
    `h` (UI-41, schema-scoped) - an `expr` arm's own named-binding
    references, one entry per name."""
    if not isinstance(v, dict):
        return
    if "$" in v:
        yield k, v["$"]
    elif isinstance(v.get("expr"), str):
        for name in _expr_names(v["expr"]):
            yield k, name


def bindings_of(node):
    """Every {"$": key} anywhere in this node's own properties - a bound
    value, a conditional style, an `each` source, an emit chosen from the
    state - plus, since UI-41, an `h` property's own `expr`-arm names
    (`_prop_bindings()`)."""
    for k, v in node.items():
        if k == "s":
            for cond in style_conditions(node):
                yield "s", cond["$"]
            continue
        yield from _prop_bindings(k, v)
        if k == "on" and isinstance(v, dict):
            for trig, act in v.items():
                if isinstance(act, dict) and isinstance(act.get("emit"), dict):
                    yield f"on.{trig}", act["emit"]["$"]
    yield from _when_bindings(node)
    trend = node.get("trend")
    if isinstance(trend, dict) and isinstance(trend.get("value"), dict):
        yield "trend.value", trend["value"]["$"]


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


#: Every identifier token in an expression string - shared by `_expr_names()`
#: below and `_check_h_expr()` (UI-41), which needs `tick` itself and so
#: cannot use `_expr_names()`'s own exclusion of it. The negative lookbehind
#: is load-bearing: without it, the `mm`/`%` unit suffix on a literal like
#: `10mm` reads as its own bare identifier - a state key that was never
#: written, adjacency to a digit being exactly what lumilang_expr.inc's own
#: number-then-suffix tokenizer already keys the identical distinction on.
_EXPR_IDENT_RE = r"(?<![0-9.])[A-Za-z_][A-Za-z0-9_]*"

#: Every identifier `{"expr":...}` binds a MEANING other than a named
#: state key - `i`/`total`/`tick` (lumilang_expr.h) and its own function
#: names (`_EXPR_FUNCS`, defined below) - so `_expr_names()` can tell
#: "this identifier is a binding" from "this identifier is the language"
#: with the identical exclusion list `panel/main/lumilang_expr.inc`'s own
#: `lumiexpr_parse_ident()` uses. @req UI-43
_EXPR_NON_BINDING = {"i", "total", "tick"}


def _expr_names(src):
    """Every named binding an expression string references - regex, not a
    full parse (good enough for bound_keys()'s own "what does this
    document read" accounting, the identical shape a `{"$":...}` binding
    already gets from `_keys_read()` below)."""
    return {m for m in re.findall(_EXPR_IDENT_RE, src)
           if m not in _EXPR_NON_BINDING and m not in _EXPR_FUNCS}


def _keys_read(v, out):
    """Every state key a value reads, into `out`. `{"expr":...}` (UI-43)
    reads a name the identical way a `{"$":...}` binding does - missing
    this once already cost `motion`'s own three documents a false
    "declared but never bound" (this function's own history)."""
    if isinstance(v, dict):
        k = v.get("$")
        if isinstance(k, str) and k and not k.startswith("."):
            out.add(k)
        e = v.get("expr")
        if isinstance(e, str):
            out |= _expr_names(e)
        for x in v.values():
            _keys_read(x, out)
    elif isinstance(v, list):
        for x in v:
            _keys_read(x, out)


def _motion_walk(doc, man, problems):
    """Every node's motion words: the summary lines, the cap, and what moves
    against what the still nodes read."""
    still_keys, moving = set(), []
    display = man.get("display", "colour") if man else "colour"
    drawn = (man or {}).get("motion_kinds", motion.ambient_kinds(display))
    for path, n in walk(doc["root"]):
        kind = n["motion"].get("kind", "none") if isinstance(n.get("motion"), dict) else "none"
        ambient = kind not in ("none", "reveal")
        if ambient and (not motion.animates(display) or kind not in drawn):
            problems.append(("info", f"{path}: motion '{kind}' is not drawn on this device's {display} class (it renders still)"))
        if ambient:
            keys = set()
            _keys_read(n.get("motion"), keys)
            moving.append((path, kind, keys))
        else:
            for k, v in n.items():
                if k not in ("motion", "children", "on"):
                    _keys_read(v, still_keys)
        ms = n["transition"].get("ms") if isinstance(n.get("transition"), dict) else None
        if isinstance(ms, int) and ms > motion.CAP_MS:
            problems.append(("capability", f"{path}: transition.ms {ms} is past the model's {motion.CAP_MS} ms cap (UI-35)"))
    return still_keys, moving


def _route_end(spec):
    """'house.n' -> ('house', 'n'); 'house' -> ('house', None)."""
    if len(spec) > 2 and spec[-2] == "." and spec[-1] in "nesw":
        return spec[:-2], spec[-1]
    return spec, None


def _route_index(path, parent):
    """Which child of `parent` the node at `path` sits under."""
    return int(path[len(parent) + 1:].split("/")[0])


def _route_node_refused(path, n, problems):
    """Is this node a connector at all? A `route` belongs to a `line`; beside
    `points` it is information (points wins); a connector needs an id, because
    routes are ordered by it. True when there is nothing further to check."""
    if n.get("t") != "line":
        problems.append(("route", f"{path}: `route` is a line's, not a {n.get('t')}'s"))
        return True
    if "points" in n:
        problems.append(("info", f"{path}: `points` beside `route` wins; the route is not drawn"))
        return True
    if "id" not in n:
        problems.append(("route", f"{path}: a routed line needs an id - routes are ordered by it"))
    return False


def _check_route_end(path, parent, k, target, ids, virtual, problems):
    """One end of one route: it names an element, that element is inside the
    connector's own parent, it is not virtualised, and it is listed after the
    connector (which paints under it)."""
    at = ids.get(target)
    if at is None:
        problems.append(("route", f"{path}: route {k} '{target}' names no id in this document"))
    elif not at.startswith(parent + "/"):
        problems.append(("route", f"{path}: route {k} '{target}' ({at}) is outside the "
                                  f"connector's parent {parent} - a connector is a child of "
                                  f"the two elements' common ancestor"))
    elif any(at == v or at.startswith(v + "/") for v in virtual):
        problems.append(("route", f"{path}: route {k} '{target}' is inside an `each` - a "
                                  f"virtualised item has no stable element to anchor"))
    elif _route_index(at, parent) < _route_index(path, parent):
        problems.append(("route", f"{path}: '{target}' is listed before its connector, so the "
                                  f"line paints over it; list the connector first"))


def check_route(doc, problems):
    """SPEC 5, `route`: both ends name an id that exists, sits inside the
    connector's own parent and is not virtualised; the connector has an id
    (routes are ordered by it) and is listed before its targets (it paints
    under them); `points` beside `route` wins. @req UI-37"""
    ids, virtual, routes = {}, set(), []
    for path, n in walk_doc(doc):
        if "id" in n:
            ids[n["id"]] = path
        if "each" in n:
            virtual.add(path)
    for path, n in walk_doc(doc):
        if "route" not in n:
            continue
        routes.append(path)
        parent = path.rsplit("/", 1)[0]
        if _route_node_refused(path, n, problems):
            continue
        ends = [_route_end(n["route"][k])[0] for k in ("from", "to")]
        if ends[0] == ends[1]:
            problems.append(("route", f"{path}: a route from '{ends[0]}' to itself"))
        for k, target in zip(("from", "to"), ends, strict=True):
            _check_route_end(path, parent, k, target, ids, virtual, problems)
        if any(path == v or path.startswith(v + "/") for v in virtual):
            problems.append(("route", f"{path}: a connector inside an `each` is built per item"))
    if len(routes) > MAX_ROUTES:
        problems.append(("route", f"{len(routes)} routes on one screen; the renderer routes "
                                  f"{MAX_ROUTES} (lumilang/route.json)"))


def check_motion(doc, man, problems, strict=False):
    """SPEC 9 / UI-35, the feedback layer. Always: an informational summary of
    what a still render loses - an ambient kind is not drawn on a grey, mono or
    palette class, on a screenshot, or under a reduced-motion preference. With
    the document's `still` goal or --still: a finding for any state key that
    reaches the screen only through an ambient kind. `none` is always fine."""
    strict = strict or bool(doc.get("still"))
    still_keys, moving = _motion_walk(doc, man, problems)
    for path, kind, keys in moving:
        lost = sorted(keys - still_keys)
        if not lost:
            continue
        msg = (f"{path}: motion '{kind}' is the only thing on screen that reads "
               f"{', '.join('$' + k for k in lost)} - with nothing moving, that value is lost")
        if strict:
            problems.append(("motion", msg))
        else:
            problems.append(("info", msg + ' (informational; set "still": true or pass --still to hold the document to it)'))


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

    A `line`, whatever its `points` count, is the other direction of the same
    arithmetic: still exactly one widget, because the renderer draws every
    segment inside one lv_obj's own LV_EVENT_DRAW_MAIN handler rather than
    creating an object per segment - the same "a closed-form widget's cost is
    the widget, not what it draws" property check_arc() already prices for a
    sweep angle. A 60-segment tick ring is one node here and one widget on the
    device, not sixty of either. @req UI-29
    """
    kids = node.get("children", [])
    c = node_repeat_count(node)
    if c is not None:       # no widget of its own: its children, `count` times (UI-51)
        return c * sum(count_nodes(k) for k in kids)
    own = 1
    if node.get("t") in ("button", "arc") and "text" in node:
        own += 1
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


# --- expression complexity ---------------------------------------------------

#: Mirrors panel/main/lumilang_expr.inc's LUMIEXPR_MAX_INSTR - restated here because
#: this file cannot read that one, exactly as VIRT_VIEW_LINES above already
#: is for each_window(). The 20-node clamp+ternary+trig+mod worked example
#: (test_lumilang_expr.c's fixture_parity()) this evaluator exists to let an
#: author write is well under it; 64 leaves room for a repeat.binding
#: expression chaining several named terms (UI-51) too.
EXPR_MAX_NODES = 64

#: Mirrors panel/main/lumilang_expr.h's LUMIEXPR_MAX_NAMES/LUMIEXPR_NAME_LEN, for the
#: identical reason EXPR_MAX_NODES above restates LUMIEXPR_MAX_INSTR - a
#: distinct-name or name-length refusal is otherwise invisible to this
#: checker, reaching a device only to freeze that one coordinate at 0
#: (lumiexpr_eval()'s own "never fails" contract), a document author's silent
#: skipped-check failure mode this checker exists to catch before it ships.
#: @req UI-43
EXPR_MAX_NAMES = 8
EXPR_NAME_LEN = 16

#: Every function this grammar admits, and its exact arity - restated from
#: panel/main/lumilang_expr.inc's LUMIEXPR_FUNCS table for the same reason as the
#: cap above.
_EXPR_FUNCS = {
    "cos": 1, "sin": 1, "min": 2, "max": 2, "clamp": 3,
    "floor": 1, "ceil": 1, "round": 1, "abs": 1, "pow": 2, "rand": 1,
}


class ExprError(ValueError):
    """An expression lumilang_expr.inc's own lumiexpr_compile() would also refuse
    to compile - malformed syntax, an unknown function, a wrong argument
    count, or an unknown unit suffix. Never raised for a well-formed
    expression over the node cap; that is EXPR_MAX_NODES's job, not this
    one's, the same split budget/syntax problems get everywhere else in this
    file."""


# ASCII-only, matching lumiexpr_is_digit()/lumiexpr_is_alpha() (lumilang_expr.inc)
# exactly - str.isdigit()/isalpha() accept Unicode digits and letters this
# schema's own identifiers and numbers never do, which would let this
# checker admit a source the C compiler refuses.
def _is_ascii_digit(c):
    return "0" <= c <= "9"


def _is_ascii_alpha(c):
    return ("a" <= c <= "z") or ("A" <= c <= "Z") or c == "_"


def _is_ascii_alnum(c):
    return _is_ascii_digit(c) or _is_ascii_alpha(c)


class _ExprParser:
    """A counting-only mirror of lumilang_expr.inc's recursive-descent compiler:
    same grammar, same precedence chain (ternary -> equality -> relational ->
    additive -> multiplicative -> unary -> primary), same adjacency rule for
    a unit suffix (`50%` is one literal, `50 % 3` is `50` mod `3`) - but it
    only counts, one node per literal, variable reference, operator and
    function application, because that count IS the compiled instruction
    count on the C side: postfix emits exactly one instruction per AST node,
    nothing more. It does not evaluate anything or resolve a named binding -
    counting needs neither.
    """

    def __init__(self, src):
        self.s = src
        self.n = len(src)
        self.i = 0
        self.count = 0
        self.names = set()   # distinct named bindings seen so far, @req UI-43

    def _skip_ws(self):
        while self.i < self.n and self.s[self.i] in " \t\r\n":
            self.i += 1

    def _peek(self):
        self._skip_ws()
        return self.s[self.i] if self.i < self.n else ""

    def _node(self):
        self.count += 1

    def _number(self):
        start = self.i
        while self.i < self.n and _is_ascii_digit(self.s[self.i]):
            self.i += 1
        if self.i < self.n and self.s[self.i] == ".":
            self.i += 1
            if not (self.i < self.n and _is_ascii_digit(self.s[self.i])):
                raise ExprError("a '.' with no digit after it")
            while self.i < self.n and _is_ascii_digit(self.s[self.i]):
                self.i += 1
        # Adjacency, not _peek(): no whitespace skip between the digits and a
        # unit suffix, so "50 % 3" is mod and "50%" is one percent literal -
        # lumiexpr_parse_number()'s (lumilang_expr.inc) own rule, restated.
        if self.s[self.i:self.i + 2] == "mm":
            self.i += 2
        elif self.i < self.n and self.s[self.i] == "%":
            self.i += 1
        elif self.i < self.n and _is_ascii_alpha(self.s[self.i]):
            raise ExprError(f"unknown unit suffix at position {start} - "
                            f"this schema only has \"mm\" and \"%\", no \"px\"")
        self._node()

    def _ident(self):
        start = self.i
        while self.i < self.n and _is_ascii_alnum(self.s[self.i]):
            self.i += 1
        name = self.s[start:self.i]
        if self._peek() == "(":
            if name not in _EXPR_FUNCS:
                raise ExprError(f"unknown function '{name}'")
            self.i += 1
            nargs = 0
            if self._peek() != ")":
                while True:
                    self._ternary()
                    nargs += 1
                    if self._peek() == ",":
                        self.i += 1
                        continue
                    break
            if self._peek() != ")":
                raise ExprError(f"unbalanced '(' in a call to '{name}'")
            self.i += 1
            if nargs != _EXPR_FUNCS[name]:
                raise ExprError(f"'{name}' takes {_EXPR_FUNCS[name]} "
                                f"argument(s), got {nargs}")
            self._node()
            return
        # `i`/`total`/`tick` bind by rule, never a distinct named binding -
        # lumilang_expr.inc's own lumiexpr_parse_ident() carves out the identical
        # three names before falling through to lumiexpr_intern_name(). @req UI-43
        if name not in ("i", "total", "tick"):
            if len(name) > EXPR_NAME_LEN - 1:
                raise ExprError(f"named binding '{name}' is longer than "
                                f"{EXPR_NAME_LEN - 1} characters")
            self.names.add(name)
            if len(self.names) > EXPR_MAX_NAMES:
                raise ExprError(f"expression references more than "
                                f"{EXPR_MAX_NAMES} distinct named bindings")
        self._node()   # `i`, `total`, `tick`, or a named binding - one node either way

    def _primary(self):
        c = self._peek()
        if c == "(":
            self.i += 1
            self._ternary()
            if self._peek() != ")":
                raise ExprError("unbalanced '('")
            self.i += 1
            return
        if _is_ascii_digit(c):
            self._number()
            return
        if _is_ascii_alpha(c):
            self._ident()
            return
        raise ExprError(f"unexpected character {c!r}" if c else "unexpected end of expression")

    def _unary(self):
        c = self._peek()
        if c == "-":
            self.i += 1
            self._unary()
            self._node()
            return
        if c == "+":
            self.i += 1
            self._unary()
            return
        self._primary()

    def _mul(self):
        self._unary()
        while self._peek() in ("*", "/", "%"):
            self.i += 1
            self._unary()
            self._node()

    def _add(self):
        self._mul()
        while self._peek() in ("+", "-"):
            self.i += 1
            self._mul()
            self._node()

    def _rel(self):
        self._add()
        while True:
            self._skip_ws()
            two = self.s[self.i:self.i + 2]
            if two in ("<=", ">="):
                self.i += 2
            elif self._peek() in ("<", ">"):
                self.i += 1
            else:
                break
            self._add()
            self._node()

    def _eq(self):
        self._rel()
        while True:
            self._skip_ws()
            two = self.s[self.i:self.i + 2]
            if two in ("==", "!="):
                self.i += 2
            else:
                break
            self._rel()
            self._node()

    def _ternary(self):
        self._eq()
        if self._peek() == "?":
            self.i += 1
            self._ternary()
            if self._peek() != ":":
                raise ExprError("ternary is missing its ':'")
            self.i += 1
            self._ternary()
            self._node()

    def parse(self):
        if self._peek() == "":
            raise ExprError("expression is empty")
        self._ternary()
        if self._peek() != "":
            raise ExprError("trailing input after a complete expression")
        return self.count


def expr_node_count(src):
    """Count an expression string's AST nodes the identical way
    panel/main/lumilang_expr.inc's compiler does - one per literal, variable
    reference, operator and function application - so a document that
    exceeds EXPR_MAX_NODES can be refused here, at author time, before it
    ever reaches a device, the same shape count_nodes() (above) already has
    for an over-budget `each`. Raises ExprError on anything lumilang_expr.inc's
    own lumiexpr_compile() would also refuse to compile.

    Parity with the C side is a checked fact, not an assumption:
    panel/test/test_lumilang_expr.c's fixture_parity() counts the same fixture
    strings on the real compiler and pins the identical numbers.
    """
    return _ExprParser(src).parse()


def _check_counted_expr(src, where, problems, counter):
    """One expression string, checked against `counter`'s own node count -
    the shared body `check_expr()`/`check_points_expr()` below both are,
    differing only in which counting function decides `n` (a global-`%`
    node count, or a points-expr one that has already desugared a unit
    suffix). Appends to `problems` the way every other check_* function in
    this file does."""
    try:
        n = counter(src)
    except ExprError as e:
        problems.append(("expr", f"{where}: {e}"))
        return
    if n > EXPR_MAX_NODES:
        problems.append(("budget", f"{where}: expression has {n} nodes, "
                                   f"exceeds the cap of {EXPR_MAX_NODES}"))


def check_expr(src, where, problems):
    """Not called from anywhere in this file yet - no lumilang.schema.json
    property carries a GLOBAL-`%` expression string today (@req UI-42's
    own note: deliberately not yet) - kept here, tested, so the day one
    does, wiring it in is a one-line call to this function rather than a
    second counting implementation."""
    _check_counted_expr(src, where, problems, expr_node_count)


# --- points-expr: the box-aware unit suffixes (UI-43) -----------------------

#: The five reserved identifiers a points-expr literal/name may resolve to
#: (panel/main/lumilang_style.inc's own pt_expr_name_reserved()/
#: pt_expr_name_is_progress() - restated, since that file cannot read this
#: one). All five are ordinary LUMIEXPR_MAX_NAMES-budget named bindings to
#: points_expr_node_count() below, `progress` (UI-44) included, even
#: though its own trigger (lumilang_style.inc) is tick-equivalent rather than
#: geometry. @req UI-43 @req UI-44
RESERVED_EXPR_NAMES = frozenset(("vw", "vh", "mm", "pct", "progress"))


def _desugar_number(src, i, n):
    """One numeral at `src[i:]`, plus an adjacent `mm`/`vw`/`vh`/`%` suffix
    if one immediately follows (no whitespace - `_ExprParser._number()`'s
    own adjacency rule). Returns (next `i`, replacement text) - the
    replacement is `(N*ident)` when a suffix matched, else the numeral
    unchanged. @req UI-43"""
    nstart = i
    while i < n and _is_ascii_digit(src[i]):
        i += 1
    if i < n and src[i] == ".":
        i += 1
        while i < n and _is_ascii_digit(src[i]):
            i += 1
    nend = i
    ident = None
    if src[i:i + 2] == "mm":
        ident, i = "mm", i + 2
    elif src[i:i + 2] == "vw":
        ident, i = "vw", i + 2
    elif src[i:i + 2] == "vh":
        ident, i = "vh", i + 2
    elif i < n and src[i] == "%":
        ident, i = "pct", i + 1
    text = f"({src[nstart:nend]}*{ident})" if ident else src[nstart:nend]
    return i, text


def _points_expr_desugar(src):
    """Mirrors points_expr_desugar() (panel/main/lumilang_style.inc) exactly:
    a numeral immediately followed by `%`/`mm`/`vw`/`vh` is rewritten to an
    explicit `(N*pct)`/etc multiplication (`_desugar_number()`); every
    identifier run (a function name, `tick`, a real state key) passes
    through untouched, never suffix-checked, so a key merely containing
    "mm"/"vw" is never touched. An unrecognised suffix (`5cm`) is left
    as-is, reaching `_ExprParser`'s own "unknown suffix" refusal unchanged.
    @req UI-43"""
    chunks = []
    pos, slen = 0, len(src)
    while pos < slen:
        ch = src[pos]
        if _is_ascii_alpha(ch):
            start = pos
            while pos < slen and _is_ascii_alnum(src[pos]):
                pos += 1
            chunks.append(src[start:pos])
        elif _is_ascii_digit(ch):
            pos, text = _desugar_number(src, pos, slen)
            chunks.append(text)
        else:
            chunks.append(ch)
            pos += 1
    return "".join(chunks)


def points_expr_node_count(src):
    """expr_node_count(), applied to a points-expr string AFTER its own
    unit-suffix desugaring - `vw`/`vh`/`mm`/`pct` then count as ordinary
    named bindings the same way a real state key does, exactly matching
    lumilang_build.inc's own line_pt_coord_expr(), which desugars before
    lumiexpr_compile() too. A bare check_expr() call on the AUTHORED string
    would undercount a unit-literal by 2 nodes (the name lookup and the
    multiply `points_expr_desugar()` introduces) and would refuse `vw`/`vh`
    outright, as an unknown suffix - this schema's global `%`/`mm` grammar
    (UI-42) has no notion of either. @req UI-43"""
    return expr_node_count(_points_expr_desugar(src))


def points_expr_names(src):
    """Every distinct named binding a points-expr string references, after
    the identical desugaring `points_expr_node_count()` above applies -
    `progress` (UI-44) reads as an ordinary name here exactly like
    `vw`/`vh`/`mm`/`pct` already do (lumilang_expr.inc has no opcode for any
    of them; all five are plain LUMIEXPR_OP_VAR_NAMED lookups). Raises
    ExprError the same way `expr_node_count()` does - a caller checking a
    string `check_points_expr()` has not already validated must catch it;
    `_check_each_progress_period()` below never does, since it only runs
    after `check_points_expr()` has proven the string parses."""
    p = _ExprParser(_points_expr_desugar(src))
    p.parse()
    return p.names


def check_points_expr(src, where, problems):
    """`check_expr()`, but counted through `points_expr_node_count()` -
    see `_check_counted_expr()`'s own docstring for why the two counters
    must not be interchanged. @req UI-43"""
    _check_counted_expr(src, where, problems, points_expr_node_count)


# --- bindings ---------------------------------------------------------------

def bound_keys(doc):
    """Every top-level state key this document reads, at any depth.

    A `$` is a binding wherever it appears - the schema gives it no other
    meaning - so the total scan _keys_read() already does IS the definition,
    with no per-property list to keep in step. check_bindings() below needs
    each key's path in order to report on it; plugin/host/harness.py needs
    only the set, to refuse a state that no binding reads (#709). A walk
    built out of bindings_of() missed every key read from inside `motion`,
    which is three of this tree's own documents.
    """
    keys = set()
    _keys_read(doc, keys)
    return keys


def _check_reserved_name_collisions(state, problems):
    """A declared state key named `vw`/`vh`/`mm`/`pct` is unreachable from
    any points-expr: the reserved geometry identifier always wins that
    lookup (pt_expr_lookup(), lumilang_style.inc), the same "always bound"
    precedence `i`/`total`/`tick` already have. `warn`, not fatal: a
    document with no points-expr at all (bar-progress's own `pct`) is not
    actually broken, only trapped if one is added later - surfaced rather
    than silently shadowed, per requirements/UI-43.md's own "refuse, or at
    minimum warn." Returns `declared`, for check_bindings()'s own later use.
    @req UI-43"""
    declared = set(state or {})
    for name in sorted(declared & RESERVED_EXPR_NAMES):
        problems.append(("warn", f"state '{name}' collides with a "
                                 f"reserved points-expr identifier "
                                 f"({', '.join(sorted(RESERVED_EXPR_NAMES))}) "
                                 f"- a points-expr can never read it by "
                                 f"that name"))
    return declared


def _repeat_binding_names(path, node, declared, state, problems):
    """A `repeat.binding` dict's own entries, checked once here (each `$`
    target must be a real declared array, one element per instance) rather
    than once per place the name gets used. Returns `{name: array or None}`;
    `check_bindings()`'s own docstring has the rest. @req UI-51"""
    b = node.get("binding") if node.get("t") == "repeat" else None
    if not isinstance(b, dict):
        return {}
    arrays = {}
    for name, entry in b.items():
        key = entry.get("$") if isinstance(entry, dict) else None
        arr = state.get(key) if state is not None and isinstance(key, str) else None
        arrays[name] = arr if isinstance(arr, list) else None
        if state is None or not isinstance(key, str):
            continue
        if key not in declared:
            problems.append(("binding", f"{path}: repeat.binding.{name} binds undeclared state '{key}'"))
        elif not isinstance(arr, list):
            problems.append(("binding", f"{path}: repeat.binding.{name} over '{key}', which is not an array in the state"))
        elif isinstance(node.get("count"), int) and len(arr) < node["count"]:
            problems.append(("binding", f"{path}: repeat.binding.{name} over '{key}' has {len(arr)} element(s) "
                                        f"for count {node['count']} - instance {len(arr)} reads nothing"))
    return arrays


def _walk_names(node, path, repeat_names, declared, state, problems):
    active = {**repeat_names, **_repeat_binding_names(path, node, declared, state, problems)}
    yield path, node, active
    for i, child in enumerate(node.get("children", [])):
        yield from _walk_names(child, f"{path}/{i}", active, declared, state, problems)


def _check_each(path, n, declared, state, problems):
    """An each container's own shape and its `$` target - split out of
    check_bindings() so that function's own CCN stays flat as repeat.binding
    grows what it tracks."""
    if len(n.get("children", [])) != 1:
        problems.append(("schema", f"{path}: an each container has exactly one child, the template"))
    key = n["each"]["$"]
    if state is not None:
        if key not in declared:
            problems.append(("binding", f"{path}: each binds undeclared state '{key}'"))
        elif not isinstance(state[key], list):
            problems.append(("binding", f"{path}: each over '{key}', which is not an array in the state"))


def _node_expr_names(v):
    """Every name an `expr` anywhere in one node's own properties reads."""
    out = set()
    if isinstance(v, dict):
        if isinstance(v.get("expr"), str):
            out |= _expr_names(v["expr"])
        for k, x in v.items():
            if k != "children":
                out |= _node_expr_names(x)
    elif isinstance(v, list):
        for x in v:
            out |= _node_expr_names(x)
    return out


def _check_expr_numbers(path, n, repeat_names, problems):
    """An expression reads a binding entry as a number; a non-number element
    resolves to nothing on the device. @req UI-51"""
    for name in sorted(_node_expr_names(n)):
        arr = repeat_names.get(name)
        if arr and any(isinstance(x, bool) or not isinstance(x, (int, float)) for x in arr):
            problems.append(("binding", f"{path}: an expression reads repeat.binding.{name}, "
                                        f"whose array holds non-numbers"))


def _check_node_bindings(path, n, inside, repeat_names, declared, state, problems):
    """Every `$`-bound property on one node - the other half of the split
    above, for the same reason."""
    _check_expr_numbers(path, n, repeat_names, problems)
    for prop, key in bindings_of(n):
        if key.startswith("."):
            if not inside:
                problems.append(("binding", f"{path}: '{prop}' reads item field '{key}' outside an each"))
            continue
        if key in repeat_names:
            continue
        if state is not None and key not in declared:
            problems.append(("binding", f"{path}: '{prop}' binds undeclared state '{key}'"))


def check_bindings(doc, state, problems):
    """A repeat's `binding` names (UI-51) are in scope for every `$` and
    expression in its subtree, resolved per instance by bound() and
    ctx_expr_lookup() - not state keys, so tracked apart from `declared`, as
    an `each` item's `.` is."""
    declared = _check_reserved_name_collisions(state, problems)
    scoped = set()      # paths under an `each`, where `.field` is an item's

    for root_path, root in roots(doc):
        for path, n, repeat_names in _walk_names(root, root_path, {}, declared, state, problems):
            inside = any(path.startswith(s + "/") for s in scoped)
            if "each" in n:
                scoped.add(path)
                _check_each(path, n, declared, state, problems)
            _check_node_bindings(path, n, inside, repeat_names, declared, state, problems)
    for i, layer in enumerate(doc.get("layers", [])):
        for prop, key in bindings_of({k: v for k, v in layer.items() if k != "root"}):
            if state is not None and key not in declared:
                problems.append(("binding", f"layers/{i}: '{prop}' binds undeclared state '{key}'"))
    if state is not None:
        for unused in sorted(declared - bound_keys(doc)):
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
        kids = laid_out(raw.get("children", []))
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


def check_grow_axis(doc, problems):
    # @req UI-7
    """A container whose own child states `grow` needs a definite size of
    its own on its main axis - `grow`/`fill` divides a container's ALREADY
    KNOWN free space, and never gives the container itself one.

    A `row`/`col` gets that size from one of three places: it states its own
    `w`/`h` (`fill`, a percent, or a length); it is itself a `grow`-ing child
    of a same-orientation parent (whose own size this check does not chase
    further - one level, the same pragmatism check_percent already applies);
    or it is the cross-axis-stretched child of an opposite-orientation
    parent (SPEC.md's "containers stretch, leaves hug"), or of a `box`
    (which sizes every child to itself, UI-32's dial/hand precedent) -
    unless it overrides that with its own `w`/`h: "hug"`. Failing all three,
    it hugs its own content on its own axis by default, and any child inside
    it asking for `grow` divides a share of a width or height that is itself
    near zero - the exact shape that silently collapsed a nested `col` in
    the 2026-09-17 RV-power POC (a `row` with no `w`, nested in another
    `row`, containing a `col grow:1` that rendered at zero width).

    A warning rather than a refusal, matching check_percent: a document
    that meant to hug there and never uses the collapsed child is not
    actually broken. It is loud because the alternative - a widget with no
    pixels, silent everywhere a tree dump or a determinism check would
    have looked - was silent."""
    for path, raw in walk_doc(doc):
        kids = laid_out(raw.get("children", []))
        for i, kid in enumerate(kids):
            k = _patched(doc, kid, None)
            kt = k.get("t")
            if kt not in ("row", "col") or "cols" in k:
                continue
            grandkids = laid_out(kid.get("children", []))
            if not any(_patched(doc, gk, None).get("grow") is not None for gk in grandkids):
                continue
            axis = "w" if kt == "row" else "h"
            size = k.get(axis)
            if size not in (None, "hug"):
                continue                                    # states its own axis
            pt = _patched(doc, raw, None).get("t")
            if pt == kt and k.get("grow") is not None:
                continue                                    # itself grows within raw
            if pt == "box" or (pt in ("row", "col") and pt != kt):
                continue                                    # cross-stretched by its parent
            problems.append(("warn", f"{path}/{i}: a child states `grow` but this {kt} "
                                     f"states no {axis} of its own and nothing sizes it - "
                                     f"`grow` divides space this {kt} does not have; "
                                     f"give it `{axis}: \"fill\"` (or a length/percent)"))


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
    kids = laid_out(node.get("children", []))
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
    kids = laid_out(n.get("children", []))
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
        whens = [n.get("when", {})] + [k.get("when", {}) for k in laid_out(n.get("children", []))]
        for node in [n] + laid_out(n.get("children", [])):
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



# --- inline style duplication ------------------------------------------------

def class_keys():
    """The keys a named style may carry — read out of the schema, not listed.

    `$defs/style` is the one statement of what a class can hold, and
    `lumilang/test_lumilang.py` already holds it equal to the manifest's
    `style_keys` and to the list `lumilang.c` writes. Reading it here means this
    check widens the day the schema does: if a class comes to carry layout,
    the geometry a grid restates on every one of its cells starts being
    reported by this rule with no edit here.
    """
    return set(load(HERE / "lumilang.schema.json")["$defs"]["style"]["properties"])


# The subset of a class that becomes an `lv_style_t`, and the arithmetic of
# what that costs. Both are here because the two halves of a hoist are paid in
# different arenas and only one of them is the parsed document.
#
# `write_style_props()` (`apply_style_obj()` on `main`) writes these eight and
# nothing else, and `lumilang/test_lumilang.py` holds this set equal to what it reads
# out of lumilang.c. Every other key a class may carry reaches the object through
# `lv_obj_set_width()` and friends, into its *local* style - so a class of pure
# layout paints nothing, is not attached at all, and costs the pool zero.
#
# That day has arrived: UI-19 (#194) widened `$defs/style` past these eight to
# the layout subset of a `when` patch plus `when` itself, so a class can now be
# entirely layout. What it did NOT bring is the shared-style renderer the
# arithmetic below prices - a class's paint is still written onto each node
# that references it - so on `main` today every class's pool term is zero, not
# only a layout-only one's. The model is kept because the sharing question is
# open, not because it describes what runs.
#
# The seven `arc_*` keys join it because `apply_style_obj()` writes them and
# `lumilang/test_lumilang.py` holds this set equal to what that function writes -
# but four of them (`arc_color`, `arc_bg`, `arc_w`, `arc_knob`) are style
# properties on an LVGL PART and three (`arc_from`, `arc_to`, `arc_mode`) are
# widget fields that no `lv_style_t` would ever carry. So for an arc class the
# model above over-states the saving by up to three properties. It is left
# stated rather than special-cased because the renderer it prices does not
# exist: every class's pool term on `main` is zero. @req UI-26
#
# `line_color`/`line_w`/`fill_color` join it the same way: `apply_line_style()`
# (lumilang_style.inc) writes them onto LV_PART_MAIN, both genuine
# `lv_style_t` properties, so unlike the arc row above neither over-states
# the model here. @req UI-29 @req UI-43
PAINT_KEYS = frozenset(("bg", "bg_to", "bg_axis", "border", "border_w",
                        "color", "font", "opa", "pad", "radius",
                        "arc_color", "arc_bg", "arc_w", "arc_from",
                        "arc_to", "arc_knob", "arc_mode",
                        "scale_color", "scale_w", "scale_tick_len",
                        "line_color", "line_w", "fill_color"))

# LVGL 9.4 on a 32-bit target: a style-list entry on an object is 12 bytes, a
# style descriptor 12, one property 5. The model - including the 8-byte part of
# the per-object saving that sharing does not recover - is the architecture
# thread's RAM-first re-evaluation of PR #158, measured rather than derived, and
# is reproduced here rather than re-derived. Its published break-even is
# k = (12 + 5(p+1)) / (5p - 8) uses: 14 at p=2, 2 at p=8, never at p=1.
LV_ENTRY, LV_DESC, LV_PROP, LV_UNRECOVERED = 12, 12, 5, 8


def pool_delta(p, n):
    """Bytes of LVGL pool a shared class of `p` paint properties on `n` nodes
    saves under a renderer that materialises classes as shared styles.
    Negative means sharing costs more than it saves. Zero at p=0, because a
    class that paints nothing is never attached."""
    if p == 0:
        return 0
    return n * (LV_PROP * p - LV_UNRECOVERED) - LV_DESC - LV_PROP * (p + 1)


def _break_even(p):
    """The smallest `n` at which sharing a `p`-property class pays, or "no" -
    read off `pool_delta` itself so the two can never disagree."""
    if LV_PROP * p <= LV_UNRECOVERED:
        return "no number of"
    return (LV_DESC + LV_PROP * (p + 1)) // (LV_PROP * p - LV_UNRECOVERED) + 1


def _n_values(x):
    """JSON values inside a bundle, counted the way a parser allocates them."""
    if isinstance(x, dict):
        return sum(1 + _n_values(v) for v in x.values())
    if isinstance(x, list):
        return sum(1 + _n_values(v) for v in x)
    return 0


def _plain_refs(node):
    """This node's classes, in the order the renderer applies them, or None if
    the answer depends on the state.

    `apply_style_ref()` walks a list in order and a later style overwrites an
    earlier one, so the last class carrying a key is the one that lands. A
    condition (`{"$": "on", "then": …}`) chooses at render time, and this
    check will not tell an author to move a property under a branch that may
    not be taken.
    """
    s = node.get("s")
    if s is None:
        return []
    if isinstance(s, str):
        return [s]
    if isinstance(s, list) and all(isinstance(x, str) for x in s):
        return list(s)
    return None


def _effective(styles, refs, key):
    """What the node's classes leave `key` at: the last one that carries it."""
    out = KeyError
    for r in refs:
        st = styles.get(r)
        if isinstance(st, dict) and key in st:
            out = st[key]
    return out


def check_style_dup(doc, problems):
    # @req UI-8
    """A style property written out per node, where a class would carry it.

    LumiLang has had named styles since it was written and the shipped documents
    do use them — the schema is why: no node property is a colour, a font, a
    border or a radius, so paint can only reach a widget through `s`. What a
    node *can* still restate inline is every key in both `$defs/node` and
    `$defs/style`, and a document that restates one on twenty nodes pays for
    twenty copies of it in the parsed document for as long as the screen is
    up. That is the drift this catches, and the reason it is here rather than
    in a person's head is that it is invisible: the screen is correct either
    way.

    Three findings, weakest last:

    **Dead** — the node's own classes already set that key to that value, so
    the inline copy decides nothing. Reported however few nodes carry it,
    because deleting it cannot change a pixel.

    **Free** — every node that references class X writes the same bundle
    inline, so the bundle can move into X: no new name, no new reference, and
    the render is identical. Two nodes is enough, there being nothing to
    weigh.

    **Pays** — the bundle repeats on nodes that do not share a class, so
    hoisting means declaring one (V+1 values) and referencing it (up to 2
    values a node, because a node that already names a class needs
    `["old","new"]`). Worth it when `n·V > (V+1) + 2n`.

    **The threshold is that guard and not a node count**, because a count is
    wrong in both directions. A one-value bundle on twenty nodes does not pay
    to hoist, and `~/research/lumilang-style-classes.md` measured what ignoring
    that costs: an optimiser without this guard made six of nine shipped
    documents *bigger*. A thirteen-value block on two nodes pays at once. In
    node counts the guard is n≥2 from six values up, n≥3 at four or five,
    n≥5 at three, and never at two or fewer.

    ### The other break-even, and why it is reported and not enforced

    A class could be paid for twice, in two arenas. The guard above is the
    parsed document, in the general heap, and it is the only one that bites on
    the renderer `main` actually has: UI-19 (#194) landed class-carried shape
    *without* the shared style, so a class's paint is written onto each node
    that references it and no class costs the pool anything. The other arena
    is the LVGL pool as it would be under a renderer that materialises a class
    as one shared `lv_style_t` (PR #158), where sharing only pays from
    `k = (12 + 5(p+1)) / (5p - 8)` uses, where `p` is the class's *paint*
    properties - **14 uses at p=2, 2 at p=8, and never at p=1**.
    `pool_delta()` is that model. In one line: **hoist fat classes on
    repeated nodes; leave thin ones inline.**

    This check reports that number and does not gate on it. That it prices a
    renderer nobody runs today is now the first and simplest reason; the other
    three held before UI-19 chose otherwise and would hold again if the
    sharing question is reopened, which is why the model is kept rather than
    deleted:

    1. **Where the two guards disagree, the document term is 20-60x the
       larger.** Over p=1..8 and n=2..19 they differ in exactly three places.
       At p=4/n=3 and p=6/n=2 this rule fires while sharing costs 1 and 3
       bytes of pool - against a JSON value worth about 58 bytes of retained
       ESP heap (40 bytes requested, x1.461 for TLSF rounding,
       `~/research/json-ram-preprocessor.md`). At p=2/n≥14 sharing gains 1
       to 11 bytes of pool while the document grows by 3 values, about 174
       bytes of heap - and this rule is right to stay silent. Gating on the
       pool term would trade tens of bytes of DRAM for single bytes of a
       static slab, which inverts the priority the whole exercise has.

    2. **The migration the widened schema unlocks has p=0.** A class of pure
       layout paints nothing and is never attached, so its pool term is
       identically zero - and the 367 values of repeated geometry in the
       shipped corpus (`~/research/lumilang-doc-styles.md`), 269 of them in
       `samsung_tv_keys`, are exactly that. The break-even bears on paint
       classes; it does not bear on the hoist it would most often be quoted
       against.

    3. **The pool term is mostly not an authoring decision.** A renderer that
       shares classes shares the ones a document already names, hoisted or
       not - which is why the clock document comes out 104 bytes worse on
       #158 with no document changed, its classes being thin and lightly
       reused. No authoring check can prevent that, because paint has no
       route to a node except a class. If those bytes are worth having, the
       fix is in the renderer - decline to materialise a shared style below
       `k` uses and paint per node instead - not in a rule an author reads.

    The *free* finding is safe under both models and needs no guard at all:
    the class is already declared and already attached, so moving a property
    into it adds one shared property and removes `n` local ones, saving
    5(n-1) bytes of pool as well as (n-1) values of document.

    Warn, never fail. A bundle that repeats can be the honest way to write a
    screen, and a check that refuses a document over an authoring preference
    is a check somebody routes around.
    """
    keys = class_keys()
    styles = doc.get("styles", {})
    inline = []          # (path, node, bundle, refs)
    refcount = {}        # class name -> how many nodes reference it at all
    for path, n in walk_doc(doc):
        for r in style_refs(n):
            refcount[r] = refcount.get(r, 0) + 1
        bundle = {k: n[k] for k in sorted(keys) if k in n}
        if bundle:
            inline.append((path, bundle, _plain_refs(n)))

    # 1. dead — the classes already say it, identically. Grouped, because one
    # line per node turns a fixture with a dozen cells into a dozen findings
    # that are all the same finding.
    live, dead = [], {}
    for path, bundle, refs in inline:
        rest = dict(bundle)
        if refs:
            for k, v in bundle.items():
                if _effective(styles, refs, k) == v:
                    dead.setdefault((" ".join(refs), k, json.dumps(v)), []).append(path)
                    rest.pop(k)
        if rest:
            live.append((path, rest, refs))
    for (cls, k, v), paths in sorted(dead.items()):
        where = ", ".join(paths[:4]) + (f", … ({len(paths)} nodes)" if len(paths) > 4 else "")
        problems.append(("warn", f"`{k}: {v}` is already what '{cls}' applies, so "
                                 f"the copy on {len(paths)} node(s) that reference "
                                 f"it decides nothing: {where}"))

    groups = {}
    for path, bundle, refs in live:
        groups.setdefault(json.dumps(bundle, sort_keys=True), []).append((path, refs))

    for frozen, members in sorted(groups.items()):
        if len(members) < 2:
            continue
        bundle = json.loads(frozen)
        v, n = _n_values(bundle), len(members)
        written = ", ".join(f"{k}: {json.dumps(val)}" for k, val in bundle.items())
        where = ", ".join(p for p, _ in members[:4])
        if n > 4:
            where += f", … ({n} nodes)"

        # 2. free — one class, shared by these nodes and by nothing else.
        sole = {refs[0] for _, refs in members if refs is not None and len(refs) == 1}
        if len(sole) == 1:
            cls = sole.pop()
            if all(refs == [cls] for _, refs in members) and refcount.get(cls) == n:
                paint = sum(1 for k in bundle if k in PAINT_KEYS)
                pool = LV_PROP * paint * (n - 1)
                problems.append(("warn", f"{{{written}}} is written on all {n} nodes "
                                         f"that reference '{cls}' and on no others — "
                                         f"moving it into '{cls}' costs nothing and "
                                         f"saves {(n - 1) * v} value(s)"
                                         f"{f', and {pool} B of LVGL pool where classes are shared' if pool else ''}"
                                         f": {where}"))
                continue

        # 3. pays — a new class would still be smaller than the copies.
        if n * v > (v + 1) + 2 * n:
            paint = sum(1 for k in bundle if k in PAINT_KEYS)
            pool = pool_delta(paint, n)
            # Reported, not gated - the docstring argues why. A negative here
            # has never exceeded 3 bytes against a document saving worth tens.
            note = ("" if pool == 0 else
                    f", and {pool} B of LVGL pool where classes are shared" if pool > 0 else
                    f" — though a {paint}-property class on {n} nodes is {-pool} B "
                    f"*worse* in the LVGL pool where classes are shared, which "
                    f"breaks even at {_break_even(paint)} use(s)")
            problems.append(("warn", f"{{{written}}} is written on {n} nodes — one "
                                     f"named style would carry it and save about "
                                     f"{n * v - (v + 1) - 2 * n} value(s) of parsed "
                                     f"document{note}: {where}"))


# --- what a document costs the device ----------------------------------------
#
# Every constant in this block was measured, and each names the tier it came
# from. They are here rather than in a comment because three separate rules in
# SPEC.md section 13 are arithmetic over them, and a rule whose number lives
# only in prose is a rule that drifts - which is exactly what happened to the
# "58,942 bytes of Montserrat" claim that three documents repeated after the
# linker had already reclaimed it.

#: ESP-IDF's TLSF with poisoning disabled charges this for a request of `n`.
#: `[qemu esp32c3, model confirmed to 0.5% against a measured 574.8 B/key]`
#: ~/research/reports/lumilang-heap-attribution.md section 2.
def tlsf_block(n):
    return max((n + 3) & ~3, 12) + 4


#: sizeof(cJSON) on a 32-bit target. 40 on esp32c3, 64 on x86-64, and the
#: allocation counts either side are identical - 7 nodes and 12 strings per
#: grid key on both tiers - so only the price moves.
#: `[qemu esp32c3, measured: heaptrace avg 40 over 107 and 247 allocations]`
CJSON_NODE_BYTES = 40

#: What a byte of document costs in ESP internal DRAM, end to end. Four
#: documents from 434 to 3,213 bytes, `esp_get_free_heap_size()` on an
#: ordinary non-tracing image: 7.81, 8.10, 8.02.
#: `[qemu esp32c3, measured]` ~/research/reports/lumilang-vs-raw-lvgl.md section 6.
DRAM_PER_DOC_BYTE = 8.0

#: Free internal DRAM on the board this fleet ships, with Wi-Fi up. The
#: denominator of every share this check prints.
#: `[esp32s3, measured]` ~/research/reports/perf-ram-solutions.md.
BOARD_FREE_DRAM = (36 * 1024, 47 * 1024)


def doc_cost(doc_text, state_text=None):
    """What this document will retain in the device's internal DRAM, priced
    at the target's own allocator.

    Three lines and there is no fourth: across every screen measured - four
    grid sizes, a list, a clock, with the screen up and after 60
    build/teardown cycles - the live allocation set attributed by call site
    contains exactly `cJSON_New_Item`, `parse_string` and `dup_txt`
    (~/research/reports/lumilang-heap-attribution.md section 1). So this is a
    census of the document, not a model of the renderer:

      nodes    one cJSON struct per JSON value, the container included
      strings  parse_string() copies EVERY object key and EVERY string value
               into its own allocation. A shipped document's strings average
               five characters and cannot be given less than a 16-byte block,
               which is why 47.7% of grid/60's characters cost 37.6% of its
               whole retained heap.
      text     dup_txt() keeps the document and the state verbatim, for DEV-9

    The state is priced with the document because on a list it is the larger
    half: 102 of `list/50`'s 137 retained cJSON nodes belong to the state
    array, not to the document `[host, allocation-site attribution]`.

    Returns (bytes of ESP internal DRAM, JSON values, string copies).
    """
    def price(text):
        v = json.loads(text)
        nodes = _count_values(v)
        strings = _count_strings(v)
        b = nodes * tlsf_block(CJSON_NODE_BYTES)
        b += sum(tlsf_block(n + 2) for n in strings)
        b += tlsf_block(len(text) + 1)
        return b, nodes, len(strings)

    b, nodes, strings = price(doc_text)
    if state_text is not None:
        sb, sn, ss = price(state_text)
        b, nodes, strings = b + sb, nodes + sn, strings + ss
    return b, nodes, strings


def _count_values(x):
    """cJSON items this value parses into: one per JSON value, the container
    itself included. A grid key - an object with six members - is 7, which is
    the constant both tiers measured."""
    if isinstance(x, dict):
        return 1 + sum(_count_values(v) for v in x.values())
    if isinstance(x, list):
        return 1 + sum(_count_values(v) for v in x)
    return 1


def _count_strings(x):
    """The length of every string parse_string() copies: every object key and
    every string value. Twelve per grid key, measured on both tiers."""
    out = []
    if isinstance(x, dict):
        for k, v in x.items():
            out.append(len(k))
            out += _count_strings(v)
    elif isinstance(x, list):
        for v in x:
            out += _count_strings(v)
    elif isinstance(x, str):
        out.append(len(x))
    return out


def check_doc_cost(doc, problems, doc_text, state_text=None, man=None):
    # @req CAP-1
    """The document's own size, priced in the resource that actually binds.

    **The headline authoring fact is that a byte of document costs about
    eight bytes of internal DRAM on the target**, measured at 7.81, 8.10 and
    8.02 across four documents `[qemu esp32c3]`, and internal DRAM is what
    this board has 36-47 KB of. Flash is 46% free; the LVGL pool has its own
    ceiling and its own check. This is the one that runs out.

    So this reports two numbers a person cannot get from looking at the file:
    what the document will retain, and what share of the board that is. It
    refuses only against a manifest that carries `doc_dram_bytes` - a device
    saying what it is willing to lend a document - because a ceiling this
    check invented for itself would be a preference, and the rule in this
    repository is that a check either has a device's number behind it or it
    warns.

    Why the arithmetic is not just `8 x len`: the multiplier is an average
    over documents of ordinary shape, and the shape moves it. A document that
    is mostly long text values is cheaper per byte than one that is mostly
    short keys, because the cost is `44 x values + 16 x strings + the text
    itself` and a 4-character key costs the same 16-byte block as a
    9-character one. Counting the values is what makes the rule actionable:
    **deleting one JSON value returns about 60 bytes of internal DRAM;
    deleting one byte of whitespace returns one.**
    """
    b, nodes, strings = doc_cost(doc_text, state_text)
    lo, hi = BOARD_FREE_DRAM
    share = f"{100.0 * b / hi:.0f}-{100.0 * b / lo:.0f}% of the 36-47 KB this board has free"
    ceiling = (man or {}).get("doc_dram_bytes")
    # The ratio is printed rather than used, because it is the part of the
    # headline that DEPENDS ON THE SHAPE: 8.0 is what a densely-valued
    # document costs, and a document with long text values or generous
    # indentation lands under it while costing exactly the same per value.
    text_b = len(doc_text) + len(state_text or "")
    ratio = b / text_b
    verbatim = (f"{text_b:,} B of text kept verbatim for DEV-9"
                if state_text is None else
                f"{text_b:,} B of document and state text kept verbatim for DEV-9")
    detail = (f"{b:,} B of internal DRAM retained while this screen is up "
              f"({nodes:,} JSON values at 44 B, {strings:,} string copies, and "
              f"{verbatim}) - {share}, "
              f"and {ratio:.1f} B per byte sent against the "
              f"{DRAM_PER_DOC_BYTE:.1f} measured on documents of ordinary "
              f"density [qemu esp32c3]")
    if ceiling and b > ceiling:
        problems.append(("budget", f"{detail}. The device lends a document "
                                   f"{ceiling:,} B."))
    elif b > (lo // 2):
        problems.append(("warn", detail + ". Half the free internal DRAM is a "
                                          "lot for one screen, and the renderer "
                                          "holds it until the next render."))
    else:
        problems.append(("info", detail))


# --- the state-change path ---------------------------------------------------

#: The renderer records at most this many bound properties per build; past it
#: the whole build stops being patchable rather than recording a prefix of
#: itself. `LUMILANG_FAST_ENTRIES` in panel/main/lumilang.c.
FAST_ENTRIES = 32

#: What a state change costs when it patches and when it rebuilds, on the
#: shipped keypad's order of magnitude (grid/24, 51 widgets).
#: `[host, real LVGL 9.4.0, callgrind, -Os]` ~/research/reports/bench-suite.md.
PATCH_IR, REBUILD_IR = 30_218, 7_332_335


def _bound(v):
    """A binding that reads the state, as `state_binding()` in lumilang.c asks
    it: an object with a `$` whose key does not start with `.`. A `.field`
    reads an `each` item, and an `each` takes the document off this path
    anyway. Also true of `h`'s own `expr` arm (UI-41, `h_binding()` in
    lumilang_prop.inc) - the only property this can ever appear on, per the
    schema scoping bound_size alone."""
    if isinstance(v, dict) and isinstance(v.get("$"), str):
        return not v["$"].startswith(".")
    return isinstance(v, dict) and isinstance(v.get("expr"), str)


def _constant_expr(v):
    """An `expr` naming no state (`i`/`total` and arithmetic): a shape's
    `rotate` of this kind is computed once, at build, and records nothing."""
    return isinstance(v.get("expr"), str) and not _expr_names(v["expr"])


def fastpath_verdict(doc):
    """Whether a state-only change to this document patches the widgets that
    moved or rebuilds the whole tree, decided from the document alone.

    This mirrors `lumip_off()`'s call sites in `panel/main/lumilang.c` - there are
    five and four of them are document properties, so four fifths of the
    answer is knowable before anything is sent. Returns
    (blockers, patchable, conditions):

      blockers    reasons every state change on this document rebuilds
      patchable   bound properties the build would record, against 32
      conditions  bindings that are structural: a bound `hidden` and a
                  conditional style. These do not stop the fast path; each
                  one forces a full rebuild on the render where it FLIPS,
                  and costs nothing on the renders where it does not.

    The fifth `lumip_off()` is a bound `text` that resolves to empty - no label
    was built, so a later state with a string in it is a widget appearing and
    there is nothing to patch. That one depends on the state, not the
    document, and is named in SPEC.md section 13 rather than counted here.

    `mult` (`walk_doc_repeat_mult()`) is how many lumip_entry_t slots one bound
    property on `n` costs: under a `repeat` node it records once per
    instance (UI-51).
    """
    blockers, patchable, conditions, condition_weight = [], 0, [], 0
    if doc.get("layers"):
        blockers.append("it has `layers` — a layer's widgets live on "
                        "lv_layer_top() and are torn down by layers_clear(), "
                        "so the recorded table cannot promise they are still there")
    for path, n, mult in walk_doc_repeat_mult(doc):
        if "each" in n:
            blockers.append(f"{path} is an `each` — its items are realised and "
                            f"recycled by virt_resync() long after the build "
                            f"returned, so no recorded pointer into one stays valid")
        for trig, act in (n.get("on") or {}).items():
            if isinstance(act, dict) and _bound(act.get("emit")):
                blockers.append(f"{path}: `on.{trig}.emit` is bound out of the "
                                f"state — the tap callback holds a pointer INTO "
                                f"the state, and a patch adopts a new one")
        for k in ("text", "value", "disabled", "h", "rotate"):
            if _bound(n.get(k)) and not (k == "rotate" and _constant_expr(n[k])):
                patchable += mult
        if _bound(n.get("hidden")):
            conditions.append(f"{path}: a bound `hidden`")
            condition_weight += mult
        for cond in style_conditions(n):
            conditions.append(f"{path}: a conditional style on `{cond['$']}`")
            condition_weight += mult
    patchable += condition_weight
    if patchable > FAST_ENTRIES:
        blockers.append(f"{patchable} bound properties, and the renderer records "
                        f"{FAST_ENTRIES} — past that it stops recording rather "
                        f"than record a prefix and patch half a screen")
    return blockers, patchable, conditions


def check_fastpath(doc, problems):
    # @req DEV-3
    """Does a state change on this document move values, or rebuild the tree?

    **This is the most actionable rule in the format and it is decidable from
    the document.** Since #184 a state-only change on a document the renderer
    can record re-resolves the bindings it wrote down and calls only the
    setters whose values moved: **30,218 instructions on a 51-widget screen,
    against 7,332,335 for the full rebuild the same change used to cost**
    `[host, real LVGL 9.4.0, callgrind]` - 244x, and 2.60x a hand-written
    `lv_label_set_text()`. It also moves the LVGL pool by exactly zero bytes
    where a rebuild moves it by 56-80.

    A document does not get that automatically. Four constructs take it off
    the path for every render, whatever the state does, and every one of them
    is visible in the file: an `each`, a `layers` array, a verb bound out of
    the state, and more than 32 bound properties. A fifth thing - a
    conditional flipping - costs the rebuild only on the render where it
    changes, which is why conditions are counted separately here and not
    reported as a fault.

    None of this is a reason to refuse a document. A list is a list and a
    modal is a modal; the point of saying it is that an author who did not
    need one now knows what it costs. Warn and inform, never fail.
    """
    blockers, patchable, conditions = fastpath_verdict(doc)
    if blockers:
        problems.append(("warn", f"every state change on this document rebuilds "
                                 f"the whole tree ({REBUILD_IR:,} Ir on a "
                                 f"51-widget screen against {PATCH_IR:,} for a "
                                 f"patched render [host, real LVGL, callgrind]): "
                                 + "; ".join(blockers)))
        return
    problems.append(("info", f"a value-only state change patches: {patchable} "
                             f"bound propert(ies) recorded of {FAST_ENTRIES} "
                             f"({PATCH_IR:,} Ir against {REBUILD_IR:,} for a "
                             f"rebuild, 51-widget screen [host])"))
    if conditions:
        problems.append(("info", f"{len(conditions)} of those {patchable} are "
                                 f"structural, so the render where one flips "
                                 f"pays the full rebuild: "
                                 + "; ".join(conditions[:4])
                                 + (" …" if len(conditions) > 4 else "")))


# --- a list: `each`, or the rows written out ---------------------------------

#: Where virtualisation starts paying, measured by sweeping the same list
#: written both ways at every N from 1 to 35.
#: `[host, real LVGL 9.4.0, callgrind + lv_mem_monitor() + massif]`
#: ~/research/lumilang-virt-redesign.md section 2.2.
EACH_POOL_CROSSOVER = 6      # below this, `each` costs pool rather than saving it
EACH_IR_CROSSOVER = 5        # below this, `each` costs instructions too
EACH_HEAP_CROSSOVER = 2      # above this, `each` saves general heap
EACH_BELOW_POOL_B = 2_424    # at N=4: the never-shown template row, resident
EACH_BELOW_IR = 629_694      # at N=4, per render


def _shape(node):
    """A node's structure with its leaf values thrown away: the type, the set
    of properties it carries, and its children's shapes. Two siblings with
    the same shape differ only in what they say, which is what an `each`
    template plus a state array is."""
    kids = node.get("children") or []
    return (node.get("t"),
            tuple(sorted(k for k in node if k not in ("children", "id"))),
            tuple(_shape(k) for k in kids))


def check_each_shape(doc, problems, state=None):
    # @req UI-15
    """A list written the expensive way round, in either direction.

    The two forms of a list were swept against each other at every N from 1
    to 35, real LVGL, the same rows on the glass either way. The crossovers
    are clean and there are three of them, in three different arenas:

      LVGL pool         N = 6   below it, `each` COSTS pool
      instructions      N = 5   below it, `each` costs a render
      general heap      N = 2   above it, `each` saves, and by a lot

    Below the pool crossover an `each` pays **+2,424 B of LVGL pool and
    +629,694 Ir at N = 4** for `virt_measure()`'s hidden, never-shown copy of
    the row, which is resident for the life of the screen. Above it the pool
    saving is -912 B at N = 6 and -49,072 B at N = 35, and it is flat in N
    from N = 4 up, which is the whole point of virtualisation.

    So: **six rows or more, write an `each`; five or fewer, write the rows
    out.** Both directions are reported here because both are real mistakes
    and neither is visible in the rendered screen.

    The one case where the rule inverts, and it is stated in SPEC.md section
    13 rather than checked here because no document says whether it will
    happen: **a short list the user scrolls end to end.** A virtualised
    scroll step costs +3,262,287 Ir over the literal form at N = 10, so one
    traversal of a ten-row list spends the whole first-render saving after
    1.6 of its 6 steps. A check cannot know whether a list is scrolled.
    """
    for path, n in walk_doc(doc):
        if "each" not in n:
            continue
        each = n["each"]
        known = None
        if state is not None:
            arr = state.get(each.get("$"))
            if isinstance(arr, list):
                known = len(arr)
        cap = each.get("max", 16)
        rows = min(known, cap) if known is not None else cap
        how = "the state has" if known is not None else "`max` caps this list at"
        if rows < EACH_POOL_CROSSOVER:
            problems.append(("warn",
                f"{path}: {how} {rows} row(s), below the pool crossover of "
                f"{EACH_POOL_CROSSOVER} and the instruction crossover of "
                f"{EACH_IR_CROSSOVER}. An `each` here costs "
                f"+{EACH_BELOW_POOL_B:,} B of LVGL pool at N=4 — one hidden "
                f"template row nobody sees, resident for the life of the screen "
                f"— and +{EACH_BELOW_IR:,} Ir a render [host, real LVGL]. It "
                f"buys back general heap, which is on its side above "
                f"N={EACH_HEAP_CROSSOVER}: the two four-row fixtures in "
                f"lumilang/fixtures/ measure +1,920 B of pool against −5,441 B of "
                f"heap, on byte-identical framebuffers. So below six rows an "
                f"`each` mostly MOVES internal DRAM between arenas."))
            problems.append(("warn",
                f"{path}: and what settles it is neither arena but the state "
                f"fast path — an `each` is fallback 4, so this whole document "
                f"rebuilds on every state change. That is what a short fixed "
                f"list gives up for two kilobytes of arena. If its "
                f"length varies, keep the `each`: a literal list cannot express "
                f"a changing length, and a changing length rebuilds either way."))

    for path, n in walk_doc(doc):
        kids = n.get("children") or []
        if "each" in n or len(kids) < EACH_POOL_CROSSOVER:
            continue
        for run in _identical_runs(kids):
            first, last = run[0], run[-1]
            rows = [kids[i] for i in run]
            per_row = _structure_cost(rows)
            saved = per_row * (len(run) - 1)
            pool = ("" if n.get("wrap") or "cols" in n else
                    " The LVGL pool follows only where the container realises a "
                    "window rather than a wrapped page — there, the same sweep "
                    "puts virtualisation 912 B ahead at N=6 and 49,072 B at N=35 "
                    "[host, real LVGL].")
            problems.append(("warn",
                f"{path}/{first}..{last}: {len(run)} siblings with identical "
                f"structure, written out. Written once as an `each` template "
                f"over a state array, the {len(run) - 1} repeats of the row's "
                f"*structure* stop being parsed: {saved:,} B of internal DRAM "
                f"here, at this target's allocator. What the rows SAY is charged "
                f"either way — on `list/50` 102 of 137 retained cJSON nodes are "
                f"the state array, not the document [host] — so this figure is "
                f"the structure and not the content.{pool}"))


def _identical_runs(kids):
    """Consecutive siblings sharing a shape, as index lists, longest first
    wins because a run is reported once."""
    runs, cur, cur_shape = [], [], None
    for i, k in enumerate(kids):
        s = _shape(k)
        if cur and s == cur_shape:
            cur.append(i)
        else:
            if len(cur) >= EACH_POOL_CROSSOVER:
                runs.append(cur)
            cur, cur_shape = [i], s
    if len(cur) >= EACH_POOL_CROSSOVER:
        runs.append(cur)
    return runs


def _leaves(node, path=()):
    """Every leaf value in a node, keyed by its position, so two siblings of
    the same shape can be compared position by position."""
    out = {}
    def walk_v(v, p):
        if isinstance(v, dict):
            for k in sorted(v):
                walk_v(v[k], p + (k,))
        elif isinstance(v, list):
            for i, x in enumerate(v):
                walk_v(x, p + (i,))
        else:
            out[p] = v
    walk_v(node, path)
    return out


def _structure_cost(rows):
    """What one repeat of these rows' shared *structure* costs in internal
    DRAM: everything the rows have in common, priced at the target's
    allocator, with the leaves that differ between them taken back out.

    The leaves that differ are the row's content. They have to be expressed
    somewhere - as a state array if the rows became an `each` - so charging
    them to the literal form would be claiming a saving that does not exist.
    What an `each` actually removes is the row's *skeleton*, repeated N-1
    times: its object nodes, its property names and every value the rows
    agree on.
    """
    whole = _count_values(rows[0]) * tlsf_block(CJSON_NODE_BYTES) \
        + sum(tlsf_block(n + 2) for n in _count_strings(rows[0]))
    per = [_leaves(r) for r in rows]
    differing = [p for p in per[0] if any(q.get(p) != per[0][p] for q in per[1:])]
    for p in differing:
        v = per[0][p]
        whole -= tlsf_block(CJSON_NODE_BYTES)
        if isinstance(v, str):
            whole -= tlsf_block(len(v) + 2)
    return max(whole, 0)


# --- font roles ---------------------------------------------------------------

#: The two digit-only faces and what they carry. Read off the faces' own cmap
#: tables. `[esp32s3 link, measured]` ~/research/reports/flash-font-audit.md.
DIGIT_ONLY_ROLES = {"display": ("hearth_display_62", 10_091),
                    "numeral": ("hearth_numeral_44", 5_407)}
DIGIT_GLYPHS = set("0123456789:.,-–°%+ ")

#: The two faces no path in the shipped image reaches. `icon` and `icon_fill`
#: are absent from lumilang.c's ROLE_LADDER, so scaled_role() can never produce
#: them: the only way in is a document naming one.
ICON_ROLES = {"icon": "icons_regular_24", "icon_fill": "icons_fill_24"}
ICON_FLASH_B = 27_565


def check_font_roles(doc, problems):
    # @req UI-11
    """Two font roles that draw almost nothing, and two that nothing reaches.

    `display` and `numeral` are **20 glyphs each** - `0-9 : . , - en-dash
    degree % +` and a space - and nothing else `[esp32s3, read off the faces'
    cmap tables]`. A document that puts a letter in one of them does not fail:
    every letter falls through to `montserrat_14`, so it renders **at 14 px
    inside a 62 px line**. That is a rendering fault the schema cannot see,
    because the role is valid and the text is a string.

    `icon` and `icon_fill` are the other half. They are the only two roles
    absent from `ROLE_LADDER`, so `scaled_role()` can never produce them and
    a document naming one is the only path that reaches
    `icons_regular_24` + `icons_fill_24` - **27,565 B of flash**. They carry
    70 Phosphor Private-Use-Area codepoints (0xE012-0xECD6) and **the Phosphor
    name table is not in this repository**, so nobody can author against them
    except by raw codepoint. Saying so is the point: this is reported, never
    refused, because flash is 46% free and narrowing the published document
    contract on size grounds is not a check's decision to make.

    What is deliberately NOT checked here is the scale ladder. `xl` resolves
    to `title` today, to `numeral` at a device text scale of 1.118 and to
    `display` at 1.5625, so a heading of letters at `xl` is one device setting
    away from the same 14-px fallback. That depends on the device's
    preference and not on the document, so it is a rule in SPEC.md section 13
    and cannot be a finding here.
    """
    styles = doc.get("styles", {}) or {}
    roles = {}
    for name, st in styles.items():
        if isinstance(st, dict) and isinstance(st.get("font"), str):
            roles[name] = st["font"]
    named = set()
    for path, n in walk_doc(doc):
        refs = [r for r in style_refs(n) if r in roles]
        if not refs:
            continue
        role = roles[refs[-1]]
        named.add(role)
        if role in DIGIT_ONLY_ROLES and isinstance(n.get("text"), str):
            bad = sorted(set(n["text"]) - DIGIT_GLYPHS)
            if bad:
                face, size = DIGIT_ONLY_ROLES[role]
                problems.append(("warn",
                    f"{path}: `{''.join(bad)}` in text drawn at role '{role}'. "
                    f"{face} carries 20 glyphs — digits and punctuation — and "
                    f"nothing else, so every one of those characters falls back "
                    f"to montserrat_14 and renders at 14 px inside the role's "
                    f"own line [esp32s3, from the face's cmap]"))
    for role in sorted(named & set(ICON_ROLES)):
        problems.append(("info",
            f"role '{role}' is named, so {ICON_ROLES[role]} is linked. The two "
            f"icon faces are {ICON_FLASH_B:,} B of flash that nothing else in "
            f"the image reaches — they are absent from ROLE_LADDER, so a "
            f"document naming them is the only path in — and their 70 glyphs are "
            f"Phosphor PUA codepoints whose name table is not in this repository "
            f"[esp32s3 link]"))


# --- layers -----------------------------------------------------------------

# --- arcs --------------------------------------------------------------------

ARC_KEYS = ("arc_color", "arc_bg", "arc_w", "arc_from", "arc_to",
            "arc_knob", "arc_mode")


def check_arc(doc, problems):
    """The two ways an arc class can be written and mean nothing.

    An arc's sweep is a PAIR. `arc_from` alone leaves the other end wherever
    the device's default put it - 45 degrees, the bottom of LVGL's gauge - so
    a class that says "start at the top" and nothing else draws 315 degrees of
    ring and looks like the renderer ignored it. Naming it here is the whole
    reason this check exists: the equal-angle spelling means the full circle,
    so a stated pair can never be the blank widget, and the ONLY way left to
    get a sweep nobody asked for is to state one half of one.

    The second is cheaper to say: arc keys on a class no arc references paint
    nothing. Reported as info, not a fault - a class is shared and a document
    may reasonably keep one for arcs alone.  @req UI-26 @req FMT-2
    """
    arc_classes = _classes_of(doc, "arc")
    for name, body in doc.get("styles", {}).items():
        _check_arc_sweep(name, body, problems)
        if any(k in body for k in ARC_KEYS) and name not in arc_classes:
            problems.append(("info", f"style '{name}' carries arc keys and no "
                                     f"arc references it"))


def _node_style_names(n):
    """Every class name ONE node references, through its own `s` and
    through the `s` of any of its `when` patches - the per-node half of
    `_classes_of()`'s own walk across every node of a kind, and what
    `_line_style_has()` needs for a single node."""
    names = set(_style_names(n.get("s")))
    for patch in (n.get("when") or {}).values():
        if isinstance(patch, dict):
            names |= set(_style_names(patch.get("s")))
    return names


def _classes_of(doc, *kinds):
    """Every class name a node of one of `kinds` references, through its own
    `s` and through the `s` of any of its `when` patches."""
    names = set()
    for _, n in walk_doc(doc):
        if n.get("t") not in kinds:
            continue
        names |= _node_style_names(n)
    return names


def _check_arc_sweep(name, body, problems):
    """Half a sweep written alone, in the class body or in any `when` patch."""
    blocks = [("", body)]
    for cond, patch in (body.get("when") or {}).items():
        if isinstance(patch, dict):
            blocks.append((f" when {cond}", patch))
    for where, block in blocks:
        has_from, has_to = "arc_from" in block, "arc_to" in block
        if has_from == has_to:
            continue
        one = "arc_from" if has_from else "arc_to"
        other = "arc_to" if has_from else "arc_from"
        problems.append(("warn", f"style '{name}'{where}: `{one}` "
                         f"without `{other}` leaves the other end of "
                         f"the sweep at the device default, which is "
                         f"LVGL's 135-to-45 gauge. Write both; equal "
                         f"values are the full circle"))


def _style_names(ref, depth=0):
    """Every class name an `s` reference can resolve to, both branches of a
    condition included - the same reading lumilang.c's cost walk takes."""
    if depth > 8:
        return
    if isinstance(ref, str):
        yield ref
    elif isinstance(ref, list):
        for r in ref:
            yield from _style_names(r, depth + 1)
    elif isinstance(ref, dict):
        for k in ("then", "else"):
            yield from _style_names(ref.get(k), depth + 1)


# --- lines --------------------------------------------------------------

LINE_KEYS = ("line_color", "line_w", "fill_color")

#: The node kinds that draw `points` (UI-50).
SHAPES = ("line", "polygon")


_LINE_SHAPES = ("points", "needle", "ticks")


def _check_line_shapes(doc, problems):
    """A line stating more than one of `points`/`needle`/`ticks` is not a
    schema error - the schema does not (and, per SPEC.md's own node-vs-style
    split, should not) forbid two node properties from coexisting - but
    lumilang_build.inc silently prefers `points` over `needle` over `ticks`
    (build()'s own dispatch order, panel/main/lumilang_build.inc), so a
    document author who meant to override one with another gets neither
    warning nor the effect they asked for. @req UI-30 @req UI-32"""
    for path, n in walk_doc(doc):
        if n.get("t") != "line":
            continue
        stated = [k for k in _LINE_SHAPES if k in n]
        if len(stated) > 1:
            winner, *losers = stated
            if len(stated) == 2:
                named = f"both `{stated[0]}` and `{stated[1]}`"
            else:
                named = ", ".join(f"`{k}`" for k in stated[:-1]) + \
                    f" and `{stated[-1]}`"
            verb = "is" if len(losers) == 1 else "are"
            losers_named = " and ".join(f"`{k}`" for k in losers)
            problems.append(("warn", f"{path}: a line carries {named} - "
                                     f"`{winner}` wins, {losers_named} "
                                     f"{verb} silently unused"))


def _check_line_style_refs(doc, problems):
    """A `line`'s style keys on a class no line references paint nothing -
    the second half of check_arc()'s reasoning, without the sweep-pair
    problem: `points` is a node property, so there is no "one end written
    alone" case to warn about here. @req UI-29 @req FMT-2"""
    line_classes = set()
    for _, n in walk_doc(doc):
        if n.get("t") not in SHAPES:
            continue
        line_classes |= set(_style_names(n.get("s")))
        for patch in (n.get("when") or {}).values():
            if isinstance(patch, dict):
                line_classes |= set(_style_names(patch.get("s")))
    for name, body in doc.get("styles", {}).items():
        if any(k in body for k in LINE_KEYS) and name not in line_classes:
            problems.append(("info", f"style '{name}' carries line keys and "
                                     f"no line references it"))


GRAD_KEYS = ("bg_to", "bg_axis")


def check_grad(doc, problems):
    """The two ways a fill gradient can be written and mean nothing.

    `bg_axis` alone names an axis for a ramp that has no far stop, so nothing
    is drawn and the key reads as ignored - the same fault shape `arc_from`
    alone has, and reported the same way.

    `bg_to` on a class no `bar` or `slider` uses, and with no `bg` beside it,
    is the second: everywhere except those two the near stop IS `bg`, so a far
    stop with nothing to run from leaves the fill transparent rather than
    ramped. On a `bar` or `slider` the near stop is the fill's own colour and
    there is nothing to warn about. @req UI-40
    """
    fill_classes = _classes_of(doc, "bar", "slider")
    for name, body in doc.get("styles", {}).items():
        if "bg_axis" in body and "bg_to" not in body:
            problems.append(("warn", f"style '{name}' sets `bg_axis` and no "
                                     f"`bg_to`: an axis with no far stop is "
                                     f"not a gradient and nothing is drawn"))
        if "bg_to" in body and "bg" not in body and name not in fill_classes:
            problems.append(("warn", f"style '{name}' sets `bg_to` and no "
                                     f"`bg`: outside a `bar` or `slider` the "
                                     f"near stop is `bg`, so this ramp has "
                                     f"only one end"))


#: Restated - lumilang_style.inc's own LUMILANG_POINTS_MAX_EXPANDED cannot be read
#: from here. The expanded point count (literal entries plus every
#: `each.count`), not the schema's own `points.maxItems` (16, a loose outer
#: bound on the array of literal/each ITEMS) - a cross-item sum the schema
#: cannot express. @req UI-43
LUMILANG_POINTS_MAX_EXPANDED = 16


def _position_coords(item):
    """A position item's coordinates by name - `[x, y]`, `{x, y}` or
    `{radius, angle}` - or {} for anything else. @req UI-50"""
    if isinstance(item, list):
        return dict(zip(("x", "y"), item))
    if isinstance(item, dict) and "each" not in item:
        return {k: item[k] for k in ("x", "y", "radius", "angle") if k in item}
    return {}


def _line_pt_item_count(item):
    """Mirrors line_pt_item_count() (lumilang_build.inc): 1 for a position,
    an `each` block's own `count` (defaulting to 1 if malformed -
    lumilangcheck's own schema check already refuses that document, this just
    keeps the sum from raising). @req UI-43 @req UI-50"""
    if _position_coords(item):
        return 1
    if isinstance(item, dict) and isinstance(item.get("each"), dict):
        count = item["each"].get("count", 1)
        return count if isinstance(count, int) and count >= 1 else 1
    return 0


def _line_style_has(doc, n, key):
    """True: some style class `n` (or one of its `when` patches) resolves
    to sets `key` - the cross-reference `_check_line_style_refs()` already
    walks in the other direction, reused here for the `fill_color`-with-
    no-`points` warning below, since `fill_color` is a style property
    (`fill_color`'s own schema description), not a node one the way
    `poc_fill` used to be."""
    styles = doc.get("styles", {})
    names = _node_style_names(n)
    return any(isinstance(styles.get(nm), dict) and key in styles[nm] for nm in names)


def _check_points_item_expr(path, i, item, problems):
    """Every points-expr string one array ITEM carries - a literal point's
    own `{"expr":...}` or an `each` block's `x`/`y` - checked through
    `check_points_expr()`, not the generic `check_expr()`: a `%`/`mm`/`vw`/
    `vh` unit suffix here costs real compiled nodes a bare node-count would
    undercount. @req UI-43"""
    coords = _position_coords(item)
    for j, coord in coords.items():
        if isinstance(coord, dict) and "expr" in coord:
            check_points_expr(coord["expr"], f"{path}.points[{i}].{j}", problems)
    if not coords and isinstance(item, dict) and isinstance(item.get("each"), dict):
        for axis in ("x", "y"):
            coord = item["each"].get(axis)
            if isinstance(coord, dict) and "expr" in coord:
                check_points_expr(coord["expr"], f"{path}.points[{i}].each.{axis}", problems)


def _check_each_progress_period(path, i, each, problems):
    """`progress` (UI-44) resolves via a caller-supplied `period` on this
    SAME `each` block, not a global one - referencing it with no `period`
    stated does not fail to compile (it is an ordinary named binding as
    far as lumilang_expr.inc is concerned) but renders silently frozen at
    `progress=0` (pt_expr_lookup()'s own "never crashes" contract,
    lumilang_style.inc) - exactly the class of author-time mistake this
    checker exists to catch before a device ever sees it. Runs only after
    `check_points_expr()` has already proven the string parses (a
    malformed expr is that function's own problem to report, not this
    one's to re-diagnose - `ExprError` here is swallowed, not re-raised).
    @req UI-44"""
    period = each.get("period")
    for axis in ("x", "y"):
        coord = each.get(axis)
        if not (isinstance(coord, dict) and isinstance(coord.get("expr"), str)):
            continue
        try:
            names = points_expr_names(coord["expr"])
        except ExprError:
            continue
        if "progress" in names and not period:
            problems.append(("schema", f"{path}.points[{i}].each.{axis}: "
                                       f"references 'progress' but this "
                                       f"'each' block states no 'period' - "
                                       f"renders frozen at progress=0"))


def _check_line_points_expr(doc, problems):
    """Every shape's `points`: each item's expressions, a `progress` with no
    `period` in its own `each`, and the expanded total (a cross-item sum the
    schema cannot see) against 2 for a line, 3 for a polygon, and
    LUMILANG_POINTS_MAX_EXPANDED. `fill_color` on a line warns: it never fills.
    @req UI-43 @req UI-50"""
    for path, n in walk_doc(doc):
        if n.get("t") not in SHAPES:
            continue
        pts = n.get("points")
        if not isinstance(pts, list):
            continue
        total = 0
        for i, item in enumerate(pts):
            total += _line_pt_item_count(item)
            _check_points_item_expr(path, i, item, problems)
            if isinstance(item, dict) and isinstance(item.get("each"), dict):
                _check_each_progress_period(path, i, item["each"], problems)
        least = 3 if n["t"] == "polygon" else 2
        if total < least:
            problems.append(("schema", f"{path}: points expands to {total} "
                                       f"vertex(es) - a {n['t']} needs at least {least}"))
        if total > LUMILANG_POINTS_MAX_EXPANDED:
            problems.append(("budget",
                             f"{path}: points expands to {total} vertices, "
                             f"exceeds the cap of {LUMILANG_POINTS_MAX_EXPANDED}"))
        if n["t"] == "line" and _line_style_has(doc, n, "fill_color"):
            problems.append(("warn", f"{path}: `fill_color` resolves on this "
                                     f"line, which is an open stroke and never "
                                     f"fills - a closed, filled shape is a "
                                     f"`polygon` (UI-50)"))


def _check_shape_size(doc, problems):
    """A shape's box may be any size but `hug`: it has no content. @req UI-50"""
    for path, n in walk_doc(doc):
        if n.get("t") in SHAPES:
            for axis in ("w", "h"):
                if n.get(axis) == "hug":
                    problems.append(("schema", f"{path}: a {n['t']} has no content to hug - "
                                               f"`{axis}` is pixels, millimetres, `fill` or a percentage"))


def check_line(doc, problems):
    """A `line` node's own checks: which shape wins when a document states
    more than one, whether a class's line keys reach a line at all, and
    whether a `points` array (literal, `each`, or an expression-valued
    coordinate) is well formed. Split into one function per check -
    @req UI-29 @req UI-30 @req UI-32 @req UI-43 @req UI-50"""
    _check_shape_size(doc, problems)
    _check_line_shapes(doc, problems)
    _check_line_style_refs(doc, problems)
    _check_line_points_expr(doc, problems)


#: RESERVED_EXPR_NAMES plus `tick`/`i`/`total`: all three resolve inside
#: lumilang_expr.inc from the arguments lumiexpr_eval() itself takes
#: (LUMIEXPR_OP_VAR_I/_TOTAL/_TICK), never through the lookup callback the
#: `min`-fallback depends on - `h`'s bound_expr_value() (lumilang_internal.h)
#: calls lumiexpr_eval() with all three fixed at 0, so referencing one renders
#: a wrong, fixed value forever with no fallback ever engaging, the same
#: silent-freeze class as the geometry/clock names. @req UI-41
H_EXPR_REFUSED_NAMES = RESERVED_EXPR_NAMES | {"tick", "i", "total"}


def _check_h_expr(path, h, problems, in_repeat=False, prop="h"):
    """A bound `h`'s or a shape's `rotate`'s `{"expr": ...}` arm (UI-41,
    UI-50): `check_expr()`'s cap, name budget and syntax, plus
    H_EXPR_REFUSED_NAMES - names with no trigger on a patch-only property.
    `_EXPR_IDENT_RE`, not `_expr_names()`, so `tick` is seen.

    `in_repeat` (UI-51) drops `i`/`total` out of the refused set: under a
    `repeat` node they are real, per-instance bindings."""
    check_expr(h["expr"], path, problems)
    refused = H_EXPR_REFUSED_NAMES - {"i", "total"} if in_repeat else H_EXPR_REFUSED_NAMES
    found = set(re.findall(_EXPR_IDENT_RE, h["expr"]))
    for name in sorted(found & refused):
        problems.append(("schema", f"{path}: bound '{prop}' expression references "
                                   f"'{name}', which has no per-frame or "
                                   f"resize trigger there - it would render "
                                   f"frozen between state changes"))


def check_h_expr(doc, problems):
    """Every node's bound `h` and `rotate`, when it is the `expr` arm -
    `_check_h_expr()`. @req UI-41 @req UI-50 @req UI-51"""
    for path, n, in_repeat in walk_doc_repeat_aware(doc):
        for prop in ("h", "rotate"):
            v = n.get(prop)
            if isinstance(v, dict) and isinstance(v.get("expr"), str):
                _check_h_expr(path, v, problems, in_repeat, prop)


# --- at (UI-51) --------------------------------------------------------------

def _hugs(node, parent, axis):
    """Does this side size to the node's content: stated `hug`, or unstated
    where the renderer's default is content (a row's main axis, a col's, a box's)."""
    if axis in node:
        return node[axis] == "hug"
    kind = parent.get("t") if parent else None
    return {"row": axis == "w", "col": axis == "h", "box": True}.get(kind, False)


def _check_at_one(path, n, parent, in_repeat, problems):
    """One node's `at`, given the box it sits in."""
    if parent is None or parent.get("t") != "box":
        where = parent.get("t") if parent else "no parent"
        problems.append(("schema", f"{path}: `at` places a widget inside a box, and this one sits in {where}"))
        return
    allowed = {"i", "total"} if in_repeat else set()
    for axis, coord in _position_coords(n["at"]).items():
        if not (isinstance(coord, dict) and isinstance(coord.get("expr"), str)):
            continue
        check_expr(coord["expr"], f"{path}.at.{axis}", problems)
        for name in sorted(set(re.findall(_EXPR_IDENT_RE, coord["expr"])) - set(_EXPR_FUNCS) - allowed):
            problems.append(("schema", f"{path}: `at.{axis}` reads '{name}' - `at` is evaluated once, "
                                       f"at build, from `i`/`total` and arithmetic"))


def check_at(doc, problems):
    """`at` sits on a widget in a box (never a row or col), and its
    expressions read only a repeat's `i`/`total`. An `at` child takes no
    space, so a box that hugs and holds nothing else collapses. @req UI-51"""
    seen, kids = {}, {}
    for path, node, parent, in_repeat, _ in walk_placed(doc):
        seen[id(node)] = (path, node, parent)
        if "at" in node:
            _check_at_one(path, node, parent, in_repeat, problems)
        if parent is not None and node_repeat_count(node) is None:
            kids.setdefault(id(parent), []).append("at" in node)
    for key, flags in kids.items():
        path, box, parent = seen[key]
        if box.get("t") == "box" and all(flags) and (_hugs(box, parent, "w") or _hugs(box, parent, "h")):
            problems.append(("warn", f"{path}: this box hugs and holds only `at` children, which take "
                                     f"no space - it is as small as its padding and they all sit at its centre"))


# --- ease (UI-49) ------------------------------------------------------------

#: panel/main/lumilang_prop.inc's LUMILANG_EASE_SLOTS: past it a binding snaps.
EASE_SLOTS = 16


def _eased(v, keys, parent, mult, out):
    """Every binding carrying `ease` under `v`: (keys, the dict holding it,
    how many slots it takes). A `repeat` multiplies what is under it."""
    if isinstance(v, dict) and "ease" in v and ("$" in v or "expr" in v):
        out.append((keys, parent, mult))
        return
    if isinstance(v, dict):
        children, parent = list(v.items()), v
        mult *= (node_repeat_count(v) or 1) if "t" in v else 1
    else:
        children = list(enumerate(v)) if isinstance(v, list) else []
    for k, x in children:
        _eased(x, keys + [k], parent, mult, out)


def _ease_slots(keys, parent, mult):
    """Slots this eased binding takes, or None where nothing can sweep it."""
    key = keys[-1]
    if keys[-2:-1] == ["binding"] or key in ("h", "rotate"):
        return mult
    if key == "value" and ("t" in parent or keys[-2:-1] == ["needle"]):
        return 1
    return None


def check_ease(doc, problems):
    """A binding's own `ease` sits on a scalar something sweeps; an eased `h`
    relayouts every frame; past the renderer's slots it snaps.
    @req UI-49
    """
    found, slots = [], 0
    for path, root in roots(doc):
        _eased(root, [path], {}, 1, found)
    for keys, parent, mult in found:
        where = "/".join(str(k) for k in keys)
        n = _ease_slots(keys, parent, mult)
        if n is None:
            problems.append(("ease", f"{where}: `ease` on `{keys[-1]}` - only a `value`, "
                                     f"an `h`, a `rotate` or a repeat's `binding` entry sweeps (UI-49)"))
            continue
        slots += n
        if keys[-1] == "h":
            problems.append(("warn", f"{where}: an eased `h` relayouts its parent on every "
                                     f"frame of the sweep; ease a `value` or a line's points "
                                     f"where the design allows (UI-49)"))
    if slots > EASE_SLOTS:
        problems.append(("warn", f"{slots} eased binding slots, and the renderer eases "
                                 f"{EASE_SLOTS} - the rest snap (UI-49)"))
    elif slots:
        problems.append(("info", f"{slots} eased binding slot(s) of {EASE_SLOTS}"))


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
    ap.add_argument("--still", action="store_true",
                    help="hold the document to the `still` goal without editing it")
    ap.add_argument("--state", help="JSON object of declared state keys and defaults")
    a = ap.parse_args()

    # Before the document is even read: whether this program can answer at all
    # is a different question from whether the document is any good, and it is
    # asked first so the answer cannot be mistaken for the other one.
    if jsonschema_or_none() is None:
        print(NO_JSONSCHEMA, file=sys.stderr)
        return CANNOT_CHECK

    doc_text = Path(a.document).read_text()
    state_text = Path(a.state).read_text() if a.state else None
    doc = json.loads(doc_text)
    problems = []

    check_schema(doc, problems)
    if any(kind == "schema" for kind, _ in problems):
        report(problems)
        return 1     # everything downstream assumes a well-formed document

    check_depth(doc, problems)
    check_ids(doc, problems)
    check_arc(doc, problems)
    check_line(doc, problems)
    check_h_expr(doc, problems)
    check_ease(doc, problems)
    check_repeat(doc, problems)
    check_at(doc, problems)
    check_grad(doc, problems)
    check_route(doc, problems)
    check_layers(doc, problems)
    check_percent(doc, problems)
    check_grow_axis(doc, problems)
    check_grid(doc, problems)
    check_style_dup(doc, problems)
    state = json.loads(state_text) if state_text is not None else None
    check_each_shape(doc, problems, state)
    check_font_roles(doc, problems)
    check_fastpath(doc, problems)
    check_bindings(doc, state, problems)
    man = load(a.manifest) if a.manifest else None
    check_motion(doc, man, problems, strict=a.still)
    if man:
        check_capability(doc, man, problems)
        check_budget(doc, man, problems)
    else:
        problems.append(("info", "no manifest given — capability and budget unchecked"))
    check_doc_cost(doc, problems, doc_text, state_text, man)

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
