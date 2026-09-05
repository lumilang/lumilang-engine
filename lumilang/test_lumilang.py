#!/usr/bin/env python3
"""The LumiLang contract has three copies - SPEC.md, lumilang.schema.json and
lumilang.c - and this is the test that they say the same thing where a machine
can check it.

The failure that motivated it: `wrap` sat in the schema for months, accepted
by every checker, and the renderer never read it. A document that asked for
it was valid, was sent, and laid out unwrapped, with nothing anywhere saying
so. The schema is the contract a document author reads, so a property the
schema accepts and the renderer ignores is a promise the format does not
keep - and a property the renderer reads and the schema refuses is a feature
nobody can use. Both directions are checked, against lumilang.c's own text:
what it reads through P(c, node, "...") and jget(node, "...") - lumilang.c's
own one-pass replacement for cJSON_GetObjectItem() - and the style keys
apply_style_obj() looks up. Greps rather than a parser,
because the reads are written one way in one file and the day that changes
this test fails loudly and gets fixed.

A class carries layout as well as paint (UI-19), and those two halves reach
the object by different routes: paint through apply_style_obj(), layout
through P()'s walk of the node's classes, gated on lumilang.c's own
CLASS_IDX1 table. So `$defs/style` is checked against the union of the
three - the paint keys the writer reads, that table, and `when` - and the
table is checked against `$defs/patch` as well, because the layout subset is
defined as "what a patch takes, minus four" and a key added to a patch and
not to a class is the `wrap` failure in its newest clothes.

The rest is the fixtures: every document under fixtures/ must be one the
schema accepts and lumilangcheck sends, and lumilangcheck's own new rules (each,
percent, layers) must fire on the documents they were written for.

    python3 lumilang/test_lumilang.py
"""
import json
import re
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
LUMILANG_C = ROOT / "panel" / "main" / "lumilang.c"
SCHEMA = HERE / "lumilang.schema.json"
FIXTURES = sorted((HERE / "fixtures").glob("*.lumi.json"))
MANIFEST = HERE / "manifest.example.json"

sys.path.insert(0, str(HERE))
import lumilangcheck  # noqa: E402


# lumilang.c names a key by its generated id now, not by a string, so this reads
# the id -> spelling map out of the generated header and translates. The map is
# the one lumilanggen.py wrote from the schema, which is the same schema this file
# is checking the renderer against - so a mistranslation here would be a
# generator bug and shows up in panel/test/test_luminode.py, not silently as a
# pass. @req FMT-2
IDS_H = ROOT / "panel" / "main" / "generated" / "lumilang_ids.h"


def key_names():
    """`LUMIK_SPAN` -> `span`, from the generated header's own comments."""
    out = {}
    for m in re.finditer(r'^\s*(LUMIK_[A-Z0-9_]+)\s*=\s*\d+,\s*/\* "(.*?)" \*/',
                         IDS_H.read_text(), re.M):
        out[m.group(1)] = m.group(2)
    assert out, "lumilang_ids.h no longer carries LUMIK_* = n, /* \"name\" */"
    return out


FK = key_names()


def spell(ids):
    """A set of LUMIK_* identifiers as the schema spells them."""
    return {FK[i] for i in ids if i in FK}


def renderer_node_props(src):
    out = set(re.findall(r'P\(c, node, (LUMIK_[A-Z0-9_]+)\)', src))
    out |= set(re.findall(r'lumiv_get\(node, (LUMIK_[A-Z0-9_]+)\)', src))
    # KNOWN_KINDS is the renderer's own statement of what it reads; a key in
    # it that no read backs is caught here as much as a read the table lacks.
    m = re.search(r"KNOWN_KINDS\[LUMIK__COUNT\] = \{(.*?)\};", src, re.S)
    known = set(re.findall(r'\[(LUMIK_[A-Z0-9_]+)\]', m.group(1))) if m else set()
    return spell(out), spell(known)


def renderer_style_keys(src):
    """The paint keys a class carries, as apply_style_obj() reads them."""
    m = re.search(r"static void apply_style_obj\(.*?\n\}\n", src, re.S)
    assert m, "apply_style_obj() is not in lumilang.c in the shape this reads"
    return spell(re.findall(r'patched_in\(c, st, when, (LUMIK_[A-Z0-9_]+)\)',
                            m.group(0)))


def renderer_table(src, name):
    """A designated-initialiser table over key ids in lumilang.c."""
    m = re.search(r"static const unsigned char " + name + r"\[[^\]]*\] = \{(.*?)\};",
                  src, re.S)
    assert m, f"{name} is not in lumilang.c in the shape this reads"
    body = m.group(1)
    ids = re.findall(r'\[(LUMIK_[A-Z0-9_]+)\]', body) or re.findall(r'(LUMIK_[A-Z0-9_]+)', body)
    return spell(ids)


def test_schema_matches_renderer(fail):
    src = LUMILANG_C.read_text()
    schema = json.loads(SCHEMA.read_text())
    defs = schema["$defs"]
    node = set(defs["node"]["properties"])
    patch = set(defs["patch"]["properties"])
    style = set(defs["style"]["properties"])

    reads, known = renderer_node_props(src)
    for k in sorted(node - reads):
        fail(f"schema accepts node property '{k}' and lumilang.c never reads it "
             f"- the `wrap` failure again")
    for k in sorted(reads - node):
        fail(f"lumilang.c reads node property '{k}' and the schema refuses it: "
             f"a feature nobody can use")
    for k in sorted(node - known):
        fail(f"'{k}' is in the schema and not in lumilang.c's KNOWN_KINDS, so a "
             f"document using it is counted as ignored_props")
    for k in sorted(patch - node):
        fail(f"patch property '{k}' is not a node property")

    # A class carries paint, the layout subset of a `when` patch, and its own
    # `when`. @req UI-19
    paint = renderer_style_keys(src)
    layout = renderer_table(src, "CLASS_IDX1")
    declared = renderer_table(src, "STYLE_PAINT_ID")
    carried = paint | layout | {"when"}
    for k in sorted(style - carried):
        fail(f"schema accepts style key '{k}' and lumilang.c never reads it")
    for k in sorted(carried - style):
        fail(f"lumilang.c reads style key '{k}' and the schema refuses it")
    for k in sorted(paint ^ declared):
        fail(f"style key '{k}' is in one of lumilang.c's two paint lists and not "
             f"the other - count_ignored_styles() and apply_style_obj() have "
             f"to agree about what a class carries")
    # The layout subset is defined as what a `when` patch takes minus four, so
    # a key added to a patch and to no class is a promise half-kept.
    for k in sorted(layout ^ (patch - {"t", "s", "hidden", "pad"})):
        fail(f"'{k}' is in exactly one of $defs/patch (minus t/s/hidden/pad) "
             f"and lumilang.c's CLASS_IDX1")
    # A `when` inside a class takes the class's keys minus `when` itself.
    sp = set(defs["style_patch"]["properties"])
    for k in sorted(sp ^ (style - {"when"})):
        fail(f"'{k}' is in exactly one of $defs/style_patch and $defs/style "
             f"minus `when`")

    # The manifest example is what a real device would say, and the checker
    # grades documents against it: a style key or feature the renderer has
    # and the manifest does not advertise is refused by lumilangcheck for every
    # document, which is how a feature ships and stays unusable.
    man = json.loads(MANIFEST.read_text())
    for k in sorted(carried - {"when"} - set(man["style_keys"])):
        fail(f"manifest.example.json does not advertise style key '{k}'")
    for name in lumilangcheck.FEATURES:
        if name not in man["features"]:
            fail(f"manifest.example.json does not advertise feature '{name}'")


def lumilangcheck_run(doc, state=None):
    args = [sys.executable, str(HERE / "lumilangcheck.py"), str(doc),
            "--manifest", str(MANIFEST)]
    if state:
        args += ["--state", str(state)]
    r = subprocess.run(args, capture_output=True, text=True)
    return r.returncode, r.stdout


def test_fixtures_are_sendable(fail):
    if not FIXTURES:
        fail("no fixtures under lumilang/fixtures/")
    try:
        import jsonschema  # noqa: F401
        have_schema = True
    except ImportError:
        have_schema = False
        print("test_lumilang: jsonschema not installed; fixtures are checked "
              "by lumilangcheck's other rules only")
    for f in FIXTURES:
        state = f.with_name(f.name.replace(".lumi.json", ".state.json"))
        rc, out = lumilangcheck_run(f, state if state.exists() else None)
        if have_schema and rc != 0:
            fail(f"{f.name}: lumilangcheck refused it:\n{out}")
        if not have_schema and any(" FAIL " in l and "jsonschema" not in l
                                   for l in out.splitlines()):
            fail(f"{f.name}: lumilangcheck refused it:\n{out}")


def problems(fn, doc, *args):
    out = []
    fn(doc, *args, out) if args else fn(doc, out)
    return out


def test_each_rules(fail):
    doc = {"lumilang": 1, "id": "t", "root": {
        "t": "col", "each": {"$": "rooms", "max": 4},
        "children": [{"t": "label", "text": {"$": ".name"}},
                     {"t": "label", "text": "second"}]}}
    p = problems(lumilangcheck.check_bindings, doc, {"rooms": [{"name": "a"}]})
    if not any("exactly one child" in m for _, m in p):
        fail("an each container with two children is not a template")
    doc["root"]["children"].pop()
    p = problems(lumilangcheck.check_bindings, doc, {"rooms": 3})
    if not any("not an array" in m for _, m in p):
        fail("each over a state key that is not a list must be refused")
    stray = {"lumilang": 1, "id": "t", "root": {"t": "label", "text": {"$": ".name"}}}
    p = problems(lumilangcheck.check_bindings, stray, {})
    if not any("outside an each" in m for _, m in p):
        fail("a `.field` binding outside an each reads nothing and must say so")
    n = lumilangcheck.count_nodes(doc["root"])
    if n != 1 + 4:
        fail(f"budget counts template x max: expected 5, got {n}")


def test_percent_rule(fail):
    doc = {"lumilang": 1, "id": "t", "root": {
        "t": "row", "gap": 8,
        "children": [{"t": "box", "w": "50%"}, {"t": "box", "w": "50%"}]}}
    p = problems(lumilangcheck.check_percent, doc)
    if not any(k == "warn" for k, _ in p):
        fail("50% + 50% with a gap overflows the content box and must warn")
    doc["root"]["gap"] = 0
    if problems(lumilangcheck.check_percent, doc):
        fail("50% + 50% with no gap is exactly the box and is fine")
    doc["root"]["children"] = [{"t": "box", "w": "fill"}, {"t": "box", "w": "fill"}]
    doc["root"]["gap"] = 8
    if problems(lumilangcheck.check_percent, doc):
        fail("fill + fill is the recommended form and must not warn")


def test_class_rules(fail):
    """The grid rules must read a node through the classes it names, including
    a class a `when` patch swaps in. @req UI-19

    The renderer resolves `s` through patched() like any other key, so a
    document whose compact panel picks a different class is a different
    document at that size - and a checker that only ever read the node's own
    `s` would grade it against the classes a wide panel applies and pass a
    grid it never looked at."""
    doc = {"lumilang": 1, "id": "t",
           "styles": {"gridded": {"cols": 2}},
           "root": {"t": "row", "s": "gridded",
                    "children": [{"t": "box", "span": 4}, {"t": "box"}]}}
    # The exact finding, not merely "some grid finding": a container the
    # checker fails to see as a grid at all reports the *other* rule - "a
    # child says `span` and this container has no `cols`" - which would let
    # this test pass while the class was being ignored.
    def overflows(d):
        return any("columns wide" in m for k, m in problems(lumilangcheck.check_grid, d)
                   if k == "grid")

    if not overflows(doc):
        fail("a `span` of 4 in a grid two columns wide, with the `cols` "
             "carried by the class the node names, must be caught")

    # The same grid, reached only under `compact`, where the node's own `s`
    # names a class that carries no `cols` at all.
    doc["styles"] = {"plain": {"pad": 2}, "gridded": {"cols": 2}}
    doc["root"]["s"] = "plain"
    doc["root"]["when"] = {"compact": {"s": "gridded"}}
    if not overflows(doc):
        fail("a `when` patch that swaps in a class carrying `cols` makes this "
             "a grid on a compact panel, and the `span` overflows it there")

    # And a document that says none of it stays quiet.
    doc["root"]["children"] = [{"t": "box"}, {"t": "box"}]
    if problems(lumilangcheck.check_grid, doc):
        fail("two plain children of a two-column grid is not a finding")


def test_layer_rules(fail):
    doc = {"lumilang": 1, "id": "t", "root": {"t": "col"},
           "layers": [{"id": "ask", "anchor": "center", "dismiss": "button",
                       "root": {"t": "col", "children": [{"t": "label", "text": "?"}]}}]}
    p = problems(lumilangcheck.check_layers, doc)
    if not any("dismiss" in m and k != "info" for k, m in p):
        fail("dismiss: button with no tap inside the sheet is a modal with no way out")
    doc["layers"][0]["root"]["children"].append(
        {"t": "button", "text": "ok", "on": {"tap": {"emit": "ask.ok"}}})
    if any(k not in ("info", "warn") for k, _ in problems(lumilangcheck.check_layers, doc)):
        fail("a button in the sheet is the way out; the layer is fine")
    doc["layers"][0]["dismiss"] = "tap-outside"
    p = problems(lumilangcheck.check_layers, doc)
    if not any("on.dismiss" in m or "dismiss" in m for k, m in p if k != "info"):
        fail("tap-outside with no on.dismiss verb: the tap would reach nothing")


def main():
    bad = []

    def fail(msg):
        bad.append(msg)

    for t in (test_schema_matches_renderer, test_fixtures_are_sendable,
              test_each_rules, test_percent_rule, test_class_rules,
              test_layer_rules):
        t(fail)
    print(f"lumilang: {len(FIXTURES)} fixture(s), 6 test(s)")
    for m in bad:
        print("\nFAIL " + m)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
