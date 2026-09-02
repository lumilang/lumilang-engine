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
what it reads through P(c, node, "...") and cJSON_GetObjectItem(node, "..."),
and the style keys apply_style_obj() looks up. Greps rather than a parser,
because the reads are written one way in one file and the day that changes
this test fails loudly and gets fixed.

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


def renderer_node_props(src):
    out = set(re.findall(r'P\(c, node, "([a-z_]+)"\)', src))
    out |= set(re.findall(r'cJSON_GetObjectItem\(node, "([a-z_]+)"\)', src))
    # KNOWN_PROPS is the renderer's own statement of what it reads; a key in
    # it that no read backs is caught here as much as a read the table lacks.
    m = re.search(r"KNOWN_PROPS\[\] = \{(.*?)\};", src, re.S)
    known = set(re.findall(r'\{"([a-z_]+)",', m.group(1))) if m else set()
    return out, known


def renderer_style_keys(src):
    m = re.search(r"static void apply_style_obj\(.*?\n\}\n", src, re.S)
    return set(re.findall(r'cJSON_GetObjectItem\(st, "([a-z_]+)"\)', m.group(0)))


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
        fail(f"'{k}' is in the schema and not in lumilang.c's KNOWN_PROPS, so a "
             f"document using it is counted as ignored_props")
    for k in sorted(patch - node):
        fail(f"patch property '{k}' is not a node property")

    keys = renderer_style_keys(src)
    for k in sorted(style - keys):
        fail(f"schema accepts style key '{k}' and apply_style_obj never reads it")
    for k in sorted(keys - style):
        fail(f"apply_style_obj reads style key '{k}' and the schema refuses it")

    # The manifest example is what a real device would say, and the checker
    # grades documents against it: a style key or feature the renderer has
    # and the manifest does not advertise is refused by lumilangcheck for every
    # document, which is how a feature ships and stays unusable.
    man = json.loads(MANIFEST.read_text())
    for k in sorted(keys - set(man["style_keys"])):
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
              test_each_rules, test_percent_rule, test_layer_rules):
        t(fail)
    print(f"lumilang: {len(FIXTURES)} fixture(s), 5 test(s)")
    for m in bad:
        print("\nFAIL " + m)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
