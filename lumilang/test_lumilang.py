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
schema accepts and lumilangcheck sends, and lumilangcheck's own rules (each,
percent, layers, style duplication, and SPEC.md section 13's four authoring
rules) must fire on the documents they were written for.

One of those tests is a different shape from the others and is the reason to
read this file: `test_doc_cost_reproduces_the_measurement` holds lumilangcheck's
pricing of a document against the four figures it was derived from - 7 cJSON
nodes and 12 string copies per grid key, 572 B/key against 574.8 measured on
QEMU, and two absolute totals from the attribution report. A guide's rule is
only worth what its number is worth, so the number has a test.

    python3 lumilang/test_lumilang.py
"""
import functools
import json
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
PANEL_MAIN = ROOT / "panel" / "main"
sys.path.insert(0, str(ROOT / "tools"))
import fetchdep  # noqa: E402
LUMILANG_C = ROOT / "panel" / "main" / "lumilang.c"
# lumilang.c is an amalgamation: it #includes panel/main/lumilang_*.inc, and most of
# what this test greps for - apply_style_obj(), the two paint tables, CLASS_IDX1
# - now sits in a part rather than in lumilang.c itself. Reading lumilang.c alone
# would leave the greps finding nothing, which here is a silent pass.
LUMILANG_SRC = ([LUMILANG_C, ROOT / "panel" / "main" / "lumilang_internal.h"]
             + sorted((ROOT / "panel" / "main").glob("lumilang_*.inc")))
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


def known_kinds_body(src):
    """The text inside KNOWN_KINDS[LUMIK__COUNT] = { ... }."""
    m = re.search(r"KNOWN_KINDS\[LUMIK__COUNT\] = \{(.*?)\};", src, re.S)
    assert m, "KNOWN_KINDS table not found in the shape this reads"
    return m.group(1)


def renderer_node_props(src):
    out = set(re.findall(r'P\(c, node, (LUMIK_[A-Z0-9_]+)\)', src))
    out |= set(re.findall(r'lumiv_get\(node, (LUMIK_[A-Z0-9_]+)\)', src))
    # KNOWN_KINDS is the renderer's own statement of what it reads; a key in
    # it that no read backs is caught here as much as a read the table lacks.
    known = set(re.findall(r'\[(LUMIK_[A-Z0-9_]+)\]', known_kinds_body(src)))
    return spell(out), spell(known)


# The K_* bit values panel/main/lumilang_action.inc's KNOWN_KINDS uses.
# K_VALUE is that file's own derived combination, not a bit of its own.
K_BITS = {"K_BOX": 1, "K_SPACER": 2, "K_LABEL": 4, "K_BUTTON": 8, "K_ARC": 16,
          "K_BAR": 32, "K_SLIDER": 64, "K_TOGGLE": 128, "K_SCALE": 256,
          "K_LINE": 512, "K_POLYGON": 1024, "K_REPEAT": 2048, "K_ANY": 0xFFFF}
K_BITS["K_VALUE"] = K_BITS["K_ARC"] | K_BITS["K_BAR"] | K_BITS["K_SLIDER"] | K_BITS["K_TOGGLE"]

NODE_BRANCH_KIND = {
    "node_box": "K_BOX", "node_row": "K_BOX", "node_col": "K_BOX",
    "node_spacer": "K_SPACER", "node_label": "K_LABEL",
    "node_button": "K_BUTTON", "node_arc": "K_ARC", "node_bar": "K_BAR",
    "node_slider": "K_SLIDER", "node_toggle": "K_TOGGLE",
    "node_scale": "K_SCALE", "node_line": "K_LINE", "node_polygon": "K_POLYGON",
}


@functools.lru_cache(maxsize=1)
def lumilang_src_and_schema():
    """The renderer's own text and the parsed schema's `$defs` - cached,
    since test_schema_matches_renderer and test_node_kind_gating both
    read the same several thousand lines and parse the same schema."""
    src = "\n".join(p.read_text() for p in LUMILANG_SRC)
    schema = json.loads(SCHEMA.read_text())
    return src, schema["$defs"]


def node_variants(defs):
    """The selected subtype reference from each readable t-dispatch arm."""
    return [arm["then"] for arm in defs["node"]["allOf"]]


def node_property_union(defs):
    """Every property any node kind may carry."""
    out = set()
    for branch in node_variants(defs):
        out |= set(defs[branch["$ref"].rsplit("/", 1)[-1]]["properties"])
    return out


def known_kinds_masks(src):
    """LUMIK_* -> the KNOWN_KINDS bitmask it was written with."""
    out = {}
    for fk, expr in re.findall(r'\[(LUMIK_[A-Z0-9_]+)\]\s*=\s*([^,]+)', known_kinds_body(src)):
        bits = 0
        for term in expr.split("|"):
            term = term.strip()
            assert term in K_BITS, f"KNOWN_KINDS names '{term}', which this test does not know"
            bits |= K_BITS[term]
        out[fk] = bits
    return out


def test_node_kind_gating(fail):
    """Each node_* branch's own declared properties against what
    KNOWN_KINDS says that kind may read, both directions."""
    src, defs = lumilang_src_and_schema()
    masks = known_kinds_masks(src)
    # cols is row-only (build()'s own flow == FLOW_ROW check); narrower
    # than KNOWN_KINDS' box/row/col grouping, deliberately.
    NARROWER = {("node_box", "cols"), ("node_col", "cols")}
    for branch, kind_name in NODE_BRANCH_KIND.items():
        bit = K_BITS[kind_name]
        declared = set(defs[branch]["properties"])
        for fk, mask in masks.items():
            name = FK.get(fk)
            if not name:
                continue
            allowed = bool(mask & bit)
            has = name in declared
            if allowed and not has and (branch, name) not in NARROWER:
                fail(f"KNOWN_KINDS allows '{name}' on a {kind_name}-kind node "
                     f"but lumilang.schema.json's {branch} does not declare it")
            elif has and not allowed:
                fail(f"lumilang.schema.json's {branch} declares '{name}' but "
                     f"KNOWN_KINDS does not allow it for this kind")


def renderer_style_keys(src):
    """The paint keys a class carries, as the whole paint path reads them.

    Follows the `apply_*(c, o, st, when)` calls out of apply_style_obj()
    rather than reading that one function, because UI-26 put the arc keys in
    apply_arc_style() behind a single lv_obj_check_type() guard. Naming the
    functions here instead would make this check quietly narrower every time
    the path is split again, which is the failure it exists to catch.
    """
    keys, todo, seen = set(), ["apply_style_obj"], set()
    while todo:
        name = todo.pop()
        if name in seen:
            continue
        seen.add(name)
        m = re.search(r"static void " + name + r"\(.*?\n\}\n", src, re.S)
        assert m, f"{name}() is not in lumilang.c in the shape this reads"
        keys |= set(re.findall(r'patched_in\(c, st, when, (LUMIK_[A-Z0-9_]+)\)',
                               m.group(0)))
        todo += re.findall(r"\b(apply_\w+)\(c, o, st, when\)", m.group(0))
    return spell(keys)


def renderer_table(src, name):
    """A designated-initialiser table over key ids in lumilang.c."""
    m = re.search(r"static const unsigned char " + name + r"\[[^\]]*\] = \{(.*?)\};",
                  src, re.S)
    assert m, f"{name} is not in lumilang.c in the shape this reads"
    body = m.group(1)
    ids = re.findall(r'\[(LUMIK_[A-Z0-9_]+)\]', body) or re.findall(r'(LUMIK_[A-Z0-9_]+)', body)
    return spell(ids)


def test_schema_matches_renderer(fail):
    src, defs = lumilang_src_and_schema()
    node = node_property_union(defs)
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
    # Three kinds of class key: what becomes an lv_style_t, what the layout
    # reads, and what only the build context carries (STYLE_CTX_ID).
    carried = paint | layout | renderer_table(src, "STYLE_CTX_ID") | {"when"}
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
    # stderr too: lumilangcheck's "could not check" goes there, on purpose, and a
    # failure message that shows an empty stdout says nothing about why. Joined
    # rather than concatenated, so a stdout that does not end in a newline
    # cannot run into the first line of stderr.
    return r.returncode, "\n".join(s.strip("\n") for s in (r.stdout, r.stderr) if s)


def test_route_rules(fail):
    """@req UI-37 - the checker refuses what the renderer could not route:
    unknown ids, targets outside the connector's parent or inside an `each`,
    a connector without an id or listed after its target; `points` beside
    `route` is information, not a refusal."""
    def doc(children, **top):
        return dict({"lumilang": 1, "id": "r", "root": {"t": "row", "children": children}}, **top)
    def run(d):
        problems = []
        lumilangcheck.check_route(d, problems)
        return problems
    link = {"t": "line", "id": "ab", "route": {"from": "a.e", "to": "b.w"}}
    a, b = {"t": "box", "id": "a"}, {"t": "box", "id": "b"}
    if run(doc([link, a, b])):
        fail("a connector before its two targets is refused: %r" % run(doc([link, a, b])))
    def refused(children, why, **top):
        p = run(doc(children, **top))
        if not any(k == "route" for k, _ in p):
            fail(f"not refused: {why}")
    refused([link, a], "an end naming no id")
    refused([a, link, b], "a target listed before its connector")
    refused([dict(link, id=None) and {"t": "line", "route": link["route"]}, a, b], "a connector without an id")
    refused([{"t": "line", "id": "aa", "route": {"from": "a", "to": "a"}}, a], "a route to itself")
    refused([link, a, {"t": "col", "id": "items", "each": {"$": "xs", "max": 4},
                       "children": [b]}], "a target inside an each")
    refused([{"t": "col", "children": [link, a]}, b], "a target outside the connector's parent")
    refused([{"t": "box", "id": "nb", "route": {"from": "a", "to": "b"}}, a, b], "a route on a box")
    p = run(doc([dict(link, points=[[0, 0], [100, 100]]), a, b]))
    if any(k == "route" for k, _ in p) or not any(k == "info" and "wins" in m for k, m in p):
        fail("points beside route must be information (points wins), not a refusal")
    many = [dict(link, id=f"l{i}") for i in range(9)] + [a, b]
    refused(many, "nine routes on one screen")


def test_motion_feedback(fail):
    """@req UI-35 - a still render's losses are information for everyone, and a
    finding only when the document states the goal."""
    flow = {"t": "line", "id": "p", "w": "fill", "h": 10,
            "points": [[0, 5], [100, 5]],
            "motion": {"kind": "flow", "value": {"$": "watts", "min": 0, "max": 5000}}}
    label = {"t": "label", "text": {"$": "watts"}}
    def run(doc, strict=False):
        problems = []
        lumilangcheck.check_motion(doc, None, problems, strict=strict)
        return problems
    base = {"lumilang": 1, "id": "m", "root": {"t": "col", "children": [flow]}}
    p = run(base)
    if not any(k == "info" and "only thing on screen that reads $watts" in m for k, m in p):
        fail("a flow carrying $watts alone is not summarised as information")
    if any(k == "motion" for k, _ in p):
        fail("without the goal, a flow alone must not be a finding")
    p = run(dict(base, still=True))
    if not any(k == "motion" for k, _ in p):
        fail("with the goal, a flow that is the only reader of $watts must be a finding")
    p = run({"lumilang": 1, "id": "m", "still": True, "root": {"t": "col", "children": [flow, label]}})
    if any(k == "motion" for k, _ in p):
        fail("a label reading the same key satisfies the goal")
    if run(dict(base), strict=True) == run(dict(base)):
        fail("--still must grade like the document goal")


def test_manifest_motion_kinds_follow_the_model(fail):
    """@req UI-35 - a device advertises the kinds its class draws, no more."""
    import motion
    man = json.loads(MANIFEST.read_text())
    want = motion.ambient_kinds(man.get("display", "colour"))
    if not set(man.get("motion_kinds", [])) <= set(want):
        fail(f"manifest.example.json advertises motion_kinds {man.get('motion_kinds')}, not all of which "
             f"the model draws on a {man.get('display', 'colour')} class")


def test_fixtures_are_sendable(fail):
    if not FIXTURES:
        fail("no fixtures under lumilang/fixtures/")
    try:
        import jsonschema  # noqa: F401
        have_schema = True
    except ImportError:
        have_schema = False
        print("test_lumilang: jsonschema not installed; lumilangcheck cannot check "
              "a document at all here, so what is asserted below is that it "
              "SAYS so (exit 2) rather than refusing the fixtures")
    for f in FIXTURES:
        state = f.with_name(f.name.replace(".lumi.json", ".state.json"))
        rc, out = lumilangcheck_run(f, state if state.exists() else None)
        if have_schema and rc != 0:
            fail(f"{f.name}: lumilangcheck refused it:\n{out}")
        # Without the module, the only honest answer is "could not check", and
        # it has to be that one: exit 1 would read as a fault in the fixture
        # and exit 0 would be a green nothing produced. This used to look for
        # the absence of a FAIL line, which passed for free once lumilangcheck
        # started returning before printing any.
        if not have_schema and rc != 2:
            fail(f"{f.name}: with no jsonschema lumilangcheck must exit 2 "
                 f"(could not check), not {rc}:\n{out}")


def problems(fn, doc, *args):
    out = []
    fn(doc, *args, out) if args else fn(doc, out)
    return out


def _chain(depth):
    """A lumilang document whose root nests `depth` levels of plain `box`
    children below it. Each level costs exactly two JSON levels - a
    `children` array, then the child object - the arithmetic CAP-4 derives
    from luminode.c's conv(); `depth=0` is a bare root with no children."""
    node = {"t": "box"}
    for _ in range(depth):
        node = {"t": "box", "children": [node]}
    return {"lumilang": 1, "id": "t", "root": node}


def _nest(n):
    """`n` JSON levels total, `[[[...0]]]` - nested arrays around one
    scalar leaf, the shape panel/test/test_luminode.c's own `limits()`
    (`[[[...]]]`, an empty innermost array) already uses to prove
    LUMINODE_MAX_DEPTH against the real luminode_parse(), with a real leaf value
    at the bottom instead so json_depth()'s leaf case is exercised too, not
    only its list-recursion case. Its true depth is exactly `n`: conv()
    (luminode.c) increments once per value entered - an array or the leaf
    alike - and there is nothing else in the document, so json_depth()
    against it can be checked for EXACT equality below, not just which
    side of a limit it lands on. `_chain()` above cannot do this: each
    lumilang node costs two JSON levels, so a chain only ever lands on every
    other integer, and a systematic off-by-one in json_depth() can hide on
    whichever integers a chain happens to land on. Every integer is
    reachable here."""
    v = 0
    for _ in range(n - 1):
        v = [v]
    return v


def build_depth_probe(tmp):
    """Compile panel/main/luminode_depth_probe.c around the real luminode.c, the
    same shape lumilang_theme_probe.c already uses to hold lumilang/theme.py to
    panel/main/theme/'s derivation (lumilang/CLAUDE.md, UI-11). Only luminode.c and
    the generated key/value tables link - no cJSON - so this is a tinylab
    check like test_theme.py's build, not test_luminode.py's (which needs
    cJSON and runs only where os-e2e fetches it)."""
    exe = Path(tmp) / "luminode_depth_probe"
    cc = shutil.which("cc") or shutil.which("gcc") or "cc"
    generated = PANEL_MAIN / "generated"
    cmd = [cc, "-std=c99", "-O1", "-Wall", "-Wextra", "-Werror",
           "-I", str(PANEL_MAIN), "-I", str(generated),
           "-I", str(fetchdep.source_dir(PANEL_MAIN / "deps" / "jsmn.json")),
           str(PANEL_MAIN / "luminode.c"),
           str(generated / "lumilang_words.c"),
           str(generated / "lumilang_value.c"),
           str(PANEL_MAIN / "luminode_depth_probe.c"),
           "-o", str(exe)]
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode:
        raise AssertionError("panel/main/luminode.c does not compile on host:\n" + r.stderr)
    return exe


def run_depth_probe(exe, doc):
    r = subprocess.run([str(exe)], input=json.dumps(doc),
                       capture_output=True, text=True)
    assert r.returncode == 0, f"luminode_depth_probe crashed: {r.stderr}"
    return r.stdout.strip()


def test_depth_rule(fail):
    """CAP-4 - lumilangcheck must refuse a document the device's own parser
    (luminode_parse, panel/main/luminode.c) would refuse, reading LUMINODE_MAX_DEPTH
    from luminode.h rather than a second, independently-maintained number, and
    counting depth the way conv() actually does - not a hand-derived
    "N nodes = M JSON levels" formula asserted in a comment and never run
    against the real parser. A formula that is wrong from the start, with
    json_depth() written to agree with it, would pass a check that only
    compares the two against each other, so the exact boundary below comes
    from a document whose true depth is exact BY CONSTRUCTION (`_nest()`)
    and, independently, from panel/main/luminode.c itself, compiled fresh via
    luminode_depth_probe.c - the same two-implementation shape lumilang_theme_probe.c
    already uses (lumilang/CLAUDE.md, UI-11). json_depth() is checked against
    both, not against another copy of the same assumption."""
    # Read LUMINODE_MAX_DEPTH out of luminode.h the same way key_names() above
    # reads lumilang_ids.h, independently of lumilangcheck's own reader - so this
    # fails if lumilangcheck.luminode_max_depth() is ever a frozen copy rather
    # than a live read of the file.
    text = (ROOT / "panel" / "main" / "luminode.h").read_text()
    m = re.search(r'#define\s+LUMINODE_MAX_DEPTH\s+(\d+)', text)
    assert m, "luminode.h no longer defines LUMINODE_MAX_DEPTH the way this test reads"
    limit = int(m.group(1))
    checked = lumilangcheck.luminode_max_depth()
    if checked != limit:
        fail(f"lumilangcheck reads LUMINODE_MAX_DEPTH as {checked}, luminode.h actually "
             f"defines it as {limit} - the checker's bound and the device's "
             f"have drifted apart")

    # Exact arithmetic, at single-integer granularity: json_depth() must
    # measure a document whose true depth is `limit` (by construction) as
    # exactly `limit`, and one level deeper as exactly `limit + 1` - not
    # merely "on the right side of the limit", which a systematic
    # off-by-one could still satisfy by luck (proven below).
    at, past = _nest(limit), _nest(limit + 1)
    at_depth, past_depth = lumilangcheck.json_depth(at), lumilangcheck.json_depth(past)
    if at_depth != limit:
        fail(f"json_depth() measures a {limit}-deep nested array at "
             f"{at_depth}, not exactly {limit} - its true depth is exact by "
             f"construction, so this is json_depth()'s own arithmetic wrong")
    if past_depth != limit + 1:
        fail(f"json_depth() measures a {limit + 1}-deep nested array at "
             f"{past_depth}, not exactly {limit + 1}")

    # And independently, against the real parser: the same two documents,
    # run through luminode_parse() itself.
    with tempfile.TemporaryDirectory() as tmp:
        exe = build_depth_probe(tmp)
        r_at = run_depth_probe(exe, at)
        if r_at != "ok":
            fail(f"the real parser (luminode_parse) refused a document at "
                 f"exactly LUMINODE_MAX_DEPTH ({limit}): {r_at!r}")
        r_past = run_depth_probe(exe, past)
        if "LUMINODE_MAX_DEPTH" not in r_past:
            fail(f"the real parser (luminode_parse) accepted a document one "
                 f"level past LUMINODE_MAX_DEPTH ({limit}): {r_past!r}")

    # check_depth() itself, functionally: refuses a realistic over-limit
    # lumilang document (concentric children nesting, the shape
    # research/neon-watchface.md's repro is built from) naming its actual
    # depth and the device's limit; does not refuse an obviously shallow one.
    # Precision is not the point here - the arithmetic is already proven
    # exact above - so `deep` is built far past any real per-node cost.
    if problems(lumilangcheck.check_depth, _chain(1)):
        fail("a one-level lumilang document must not be refused for depth")
    deep = _chain(limit)
    deep_depth = lumilangcheck.json_depth(deep)
    p = problems(lumilangcheck.check_depth, deep)
    if not any(str(deep_depth) in msg and str(limit) in msg for _, msg in p):
        fail(f"a lumilang document nested well past LUMINODE_MAX_DEPTH must be "
             f"refused naming both its own depth ({deep_depth}) and the "
             f"device's limit ({limit}); got {p}")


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


def _repeat_doc(count):
    return {"lumilang": 1, "id": "t", "root": {"t": "col", "children": [
        {"t": "repeat", "count": count, "children": [
            {"t": "box", "id": "slat", "w": 10, "h": {"expr": "i * 10"}}]}]}}


def ease_verdict(kinds):
    """The one word fixtures/ease_cases.json expects, from the problem kinds a
    checker returned - test_lumilangcheck_js.mjs reduces them the same way."""
    for k in ("schema", "ease", "warn"):
        if k in kinds:
            return k
    return "ok"


def test_ease_rule(fail):
    """Where `ease` may sit, what it warns about, and the slot cap.
    @req UI-49
    """
    for case in json.loads((HERE / "fixtures" / "ease_cases.json").read_text()):
        found = []
        lumilangcheck.check_schema(case["doc"], found)
        if not found:
            lumilangcheck.check_ease(case["doc"], found)
        got = ease_verdict({k for k, _ in found})
        if got != case["expect"]:
            fail(f"ease case '{case['name']}': expected {case['expect']}, got {got}: {found}")


def test_repeat_refusals(fail):
    """A `repeat` node's refusals - cap, malformed `count`, nesting and a
    root (`test_repeat_budget` covers the accounting). @req UI-51"""
    ok = _repeat_doc(3)
    if problems(lumilangcheck.check_schema, ok):
        fail(f"a repeat.count of 3 is well within the cap and must not be "
            f"refused: {problems(lumilangcheck.check_schema, ok)}")
    if problems(lumilangcheck.check_repeat, ok):
        fail("a single, unnested repeat must not be refused")

    over_cap = _repeat_doc(17)
    if not any(k == "schema" for k, _ in problems(lumilangcheck.check_schema, over_cap)):
        fail("a repeat's count over the schema's own cap (16) must be refused")

    malformed = _repeat_doc("three")
    if not any(k == "schema" for k, _ in problems(lumilangcheck.check_schema, malformed)):
        fail("a non-integer repeat count must be refused")

    inner = {"t": "repeat", "count": 2, "children": [{"t": "box", "w": 10, "h": 5}]}
    nested = {"lumilang": 1, "id": "t", "root": {"t": "col", "children": [
        {"t": "repeat", "count": 2, "children": [{"t": "col", "children": [inner]}]}]}}
    if not any("nested" in m for _, m in problems(lumilangcheck.check_repeat, nested)):
        fail("a `repeat` inside another `repeat` must be refused by name")
    root = {"lumilang": 1, "id": "t", "root": inner}
    if not any("no parent" in m for _, m in problems(lumilangcheck.check_repeat, root)):
        fail("a `repeat` as the root must be refused by name")

    # A `repeat` inside an `each` container's own row template: distinct
    # from repeat-in-repeat above, and its own real bug before this check
    # existed - instance_id_of() (lumilang_build.inc) has no way to compose an
    # each row's own scope_idx with a nested repeat's own i, so every
    # instance in the row would collide on the same id.
    nested_in_each = {"lumilang": 1, "id": "t", "root": {
        "t": "col", "each": {"$": "rows"}, "children": [
            {"t": "row", "children": [inner]}]}}
    if not any("nested" in m for _, m in problems(lumilangcheck.check_repeat, nested_in_each)):
        fail("a `repeat` inside an `each` container's row template must be refused by name")


def test_repeat_budget(fail):
    """A repeat's CAP-1/CAP-3 accounting at its real `count`, and the
    h-expr i/total carve-out. @req UI-51"""
    ok = _repeat_doc(3)

    # CAP-1: the repeat is no widget; its children count `count` times:
    # col(1) + box(1) * 3 = 4.
    n = lumilangcheck.count_nodes(ok["root"])
    if n != 4:
        fail(f"repeat budget counts template x count: expected 4, got {n}")

    # CAP-3: fastpath_verdict()'s own `patchable` count must scale the same
    # way - the renderer really does record one lumip_entry_t per instance
    # (resolve_h(), panel/main/lumilang_build.inc).
    _, patchable, _ = lumilangcheck.fastpath_verdict(ok)
    if patchable != 3:
        fail(f"repeat's bound `h` costs one LUMILANG_FAST_ENTRIES slot PER "
            f"instance: expected 3, got {patchable}")

    # h-expr's i/total: refused outside a repeat, legal under one.
    outside = {"lumilang": 1, "id": "t", "root": {"t": "col", "children": [
        {"t": "box", "id": "b", "w": 10, "h": {"expr": "i"}}]}}
    if not any(k == "schema" for k, _ in problems(lumilangcheck.check_h_expr, outside)):
        fail("an h-expr referencing `i` outside any repeat must be refused")
    if problems(lumilangcheck.check_h_expr, ok):
        fail(f"an h-expr referencing `i` under a repeat must not be refused: "
             f"{problems(lumilangcheck.check_h_expr, ok)}")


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


def test_grow_axis_rule(fail):
    """The 2026-09-17 RV-power POC's own bug, reproduced: a row with no `w`,
    nested in another row, containing a `col grow:1` that rendered at zero
    width - `grow` divided a width the inner row never had."""
    doc = {"lumilang": 1, "id": "t", "root": {
        "t": "row", "w": "fill",
        "children": [{"t": "row", "children": [{"t": "col", "grow": 1}]}]}}
    p = problems(lumilangcheck.check_grow_axis, doc)
    if not any(k == "warn" for k, _ in p):
        fail("a same-orientation row with no w, whose child states grow, must warn")

    doc["root"]["children"][0]["w"] = "fill"
    if problems(lumilangcheck.check_grow_axis, doc):
        fail("a row stating its own w is definite and must not warn")

    doc["root"]["children"][0] = {"t": "row", "grow": 1,
                                   "children": [{"t": "col", "grow": 1}]}
    if problems(lumilangcheck.check_grow_axis, doc):
        fail("a row that itself grows within a same-orientation parent is "
             "definite once that parent is, and must not warn")

    doc["root"]["children"][0] = {"t": "col", "children": [{"t": "label", "grow": 1}]}
    if problems(lumilangcheck.check_grow_axis, doc):
        fail("a col with no h, cross-stretched by an opposite-orientation "
             "row parent, must not warn")

    doc["root"] = {"t": "box",
                   "children": [{"t": "col", "children": [{"t": "label", "grow": 1}]}]}
    if problems(lumilangcheck.check_grow_axis, doc):
        fail("a col with no h inside a box, which sizes every child to "
             "itself, must not warn")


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


def test_style_dup_rule(fail):
    """The rule that keeps a document using the classes it declares.

    Three findings and a threshold, and the threshold is the part worth a
    test: a bundle small enough that hoisting it would make the document
    *bigger* must not be reported, because an optimiser without that guard
    made six of nine shipped documents bigger
    (`~/research/lumilang-style-classes.md`).
    """
    def tiles(n, pad_on_node, style_pad=False):
        st = {"bg": "surface"}
        if style_pad:
            st["pad"] = "1mm"
        kids = [{"t": "button", "s": "tile", "text": str(i)} for i in range(n)]
        if pad_on_node:
            for k in kids:
                k["pad"] = "1mm"
        return {"lumilang": 1, "id": "t", "styles": {"tile": st},
                "root": {"t": "row", "children": kids}}

    p = problems(lumilangcheck.check_style_dup, tiles(3, True))
    if not any("costs nothing" in m for _, m in p):
        fail("three nodes that all name one class and all restate the same "
             "property are a free hoist and must be reported")
    if problems(lumilangcheck.check_style_dup, tiles(3, False, style_pad=True)):
        fail("the same document with the property in the class is the answer "
             "the rule asks for and must be silent")
    p = problems(lumilangcheck.check_style_dup, tiles(3, True, style_pad=True))
    if not any("decides nothing" in m for _, m in p):
        fail("a node property its own class already sets to the same value is "
             "dead and must be reported as dead, not as a hoist")

    # Not every node that references the class carries it: hoisting would
    # change the three that do not, so the free rule must not fire.
    doc = tiles(3, True)
    doc["root"]["children"].append({"t": "button", "s": "tile", "text": "x"})
    if any("costs nothing" in m for _, m in problems(lumilangcheck.check_style_dup, doc)):
        fail("hoisting into a class some of whose nodes do not want the "
             "property would change those nodes and must not be recommended")

    # PAINT_KEYS is the half of a class that becomes an lv_style_t, and the
    # pool arithmetic is wrong if it drifts from what the renderer writes.
    # SPEC.md section 5 quotes the break-even; this is the file that keeps
    # that quotation true.
    if lumilangcheck.PAINT_KEYS != renderer_style_keys(
            "\n".join(p.read_text() for p in LUMILANG_SRC)):
        fail("lumilangcheck.PAINT_KEYS is not the set the renderer's paint path "
             "writes, so its LVGL pool arithmetic is about a class the "
             "renderer does not build")
    if not lumilangcheck.PAINT_KEYS <= lumilangcheck.class_keys():
        fail("a paint key a class may not carry is not a paint key")
    # The published break-even: 14 uses at p=2, 2 at p=8, never at p=1, and
    # zero either way for a class that paints nothing.
    for p_, want in ((1, None), (2, 14), (8, 2)):
        got = next((n for n in range(2, 200) if lumilangcheck.pool_delta(p_, n) > 0), None)
        if got != want:
            fail(f"a {p_}-property shared class should pay from "
                 f"{want or 'never'}, and pool_delta says {got or 'never'}")
        if lumilangcheck._break_even(p_) != (want or "no number of"):
            fail(f"_break_even({p_}) disagrees with pool_delta()")
    if lumilangcheck.pool_delta(0, 27) != 0:
        fail("a class that paints nothing is never attached and costs the pool "
             "nothing - which is the whole reason hoisting layout has no "
             "counterweight")

    # The threshold. A one-value bundle on nodes that share no class costs
    # more to hoist than to repeat, at any count.
    doc = {"lumilang": 1, "id": "t", "styles": {},
           "root": {"t": "row", "children":
                    [{"t": "box", "pad": "1mm"} for _ in range(20)]}}
    if problems(lumilangcheck.check_style_dup, doc):
        fail("a one-value bundle costs 2 values to declare and up to 2 a node "
             "to reference; twenty copies of it is still the smaller document")
    # Six values on two nodes is the other side of the same guard.
    big = {"bg": "surface", "color": "fg", "radius": 8,
           "pad": 4, "font": "md", "opa": 200}
    doc = {"lumilang": 1, "id": "t", "styles": {},
           "root": {"t": "row", "children":
                    [dict(t="box", **big) for _ in range(2)]}}
    if not any("named style" in m for _, m in problems(lumilangcheck.check_style_dup, doc)):
        fail("a six-value bundle on two nodes pays to hoist and must be reported")
    # ...and it is reported *with* the pool term, which at p=6/n=2 is against
    # it. Reported and not gated: the document term is worth about 58 bytes of
    # heap a value and the pool term 3 bytes, and the check must say both
    # rather than silently pick the smaller one.
    msgs = [m for _, m in problems(lumilangcheck.check_style_dup, doc)]
    if not any("*worse* in the LVGL pool" in m and "breaks even at 3" in m
               for m in msgs):
        fail("a six-property class on two nodes is 3 B worse in the pool and "
             "breaks even at three uses; the finding must carry that and still "
             "be made")


def _doc_grid(keys):
    """The lvglcmp harness's own grid document, regenerated here.

    It is the document every per-key constant in
    ~/research/reports/lumilang-heap-attribution.md was measured on, which is
    what makes it the oracle for `doc_cost`: the counts are properties of the
    document and were measured identically on both tiers, so a pure-Python
    census has to reproduce them exactly or it is not modelling the parser.
    Kept in step with panel/test/lvglcmp/arm_lumilang.c's doc_grid().
    """
    s = ('{"lumilang":1,"id":"cmp_grid",'
         '"styles":{"read":{"font":"xl","color":"fg"},'
         '"key":{"bg":"surface2","radius":"0.9mm","font":"lg","color":"fg"}},'
         '"root":{"t":"col","w":"fill","h":"fill","pad":"1mm","gap":"1mm",'
         '"children":['
         '{"t":"label","id":"cmp_read","text":{"$":"readout"},"s":"read",'
         '"w":"fill","text_align":"end"},'
         '{"t":"row","id":"cmp_keys","w":"fill","h":"fill","wrap":true,'
         '"gap":"1mm","children":[')
    s += ",".join('{"t":"button","id":"cmp_k%d","s":"key","w":"14mm",'
                  '"h":"9mm","text":"%d"}' % (i, i % 10) for i in range(keys))
    return s + "]}]}}"


def test_doc_cost_reproduces_the_measurement(fail):
    """SPEC.md section 13 rule 1, held to the measurement it quotes.

    Four independent figures, none of them derived from each other:

      7.00 cJSON nodes and 12.00 string copies per grid key - counted by
      `heaptrace` on QEMU (107 and 177 allocations at grid/10, 247 and 417 at
      grid/30) and by an LD_PRELOAD hook on host, agreeing exactly because
      they are properties of the document rather than of the machine.

      572.0 bytes per key against 574.8 measured by esp_get_free_heap_size()
      over N = 10..60 on a non-tracing image - 0.5%.

      16,684 B on grid/24 and 37,276 B on grid/60, against the same two
      figures in lumilang-heap-attribution.md section 4.

    If this test fails, either the pricing model drifted or the harness's
    document did, and section 13's headline number is no longer the one
    lumilangcheck prints.
    """
    state = '{"readout":"1234"}'
    a = lumilangcheck.doc_cost(_doc_grid(10), state)
    b = lumilangcheck.doc_cost(_doc_grid(30), state)
    dv, ds, db = (b[1] - a[1]) / 20, (b[2] - a[2]) / 20, (b[0] - a[0]) / 20
    if (dv, ds) != (7.0, 12.0):
        fail(f"a grid key is 7 cJSON nodes and 12 string copies on both tiers; "
             f"doc_cost says {dv} and {ds}")
    if abs(db - 574.8) / 574.8 > 0.01:
        fail(f"574.8 B per key measured on QEMU; doc_cost says {db}")
    for n, want in ((24, 16_684), (60, 37_276)):
        got = lumilangcheck.doc_cost(_doc_grid(n), state)[0]
        if got != want:
            fail(f"grid/{n}: the attribution report measures {want:,} B "
                 f"retained; doc_cost says {got:,}")


def test_fastpath_rule(fail):
    """SPEC.md section 13 rule 3: the four constructs that take a document off
    the state fast path are the four `lumip_off()` call sites in lumilang.c that are
    document properties, and this holds the check to them."""
    base = {"lumilang": 1, "id": "t", "root": {"t": "col", "children": [
        {"t": "label", "id": "v", "text": {"$": "now"}}]}}
    blockers, patchable, conds = lumilangcheck.fastpath_verdict(base)
    if blockers or patchable != 1 or conds:
        fail(f"a bound label is the patchable case: {blockers} {patchable} {conds}")

    each = json.loads(json.dumps(base))
    each["root"]["each"] = {"$": "rows", "max": 8}
    if not any("each" in b for b in lumilangcheck.fastpath_verdict(each)[0]):
        fail("an `each` is fallback 4: every state change rebuilds")

    layers = json.loads(json.dumps(base))
    layers["layers"] = [{"id": "s", "root": {"t": "col"}}]
    if not any("layers" in b for b in lumilangcheck.fastpath_verdict(layers)[0]):
        fail("a `layers` array is fallback 5")

    emit = json.loads(json.dumps(base))
    emit["root"]["children"][0]["on"] = {"tap": {"emit": {"$": "verb"}}}
    if not any("emit" in b for b in lumilangcheck.fastpath_verdict(emit)[0]):
        fail("a verb bound out of the state is fallback 6")
    emit["root"]["children"][0]["on"] = {"tap": {"emit": "fixed.verb"}}
    if lumilangcheck.fastpath_verdict(emit)[0]:
        fail("a literal verb is not a fallback - the callback owns its own string")

    wide = {"lumilang": 1, "id": "t", "root": {"t": "col", "children": [
        {"t": "label", "text": {"$": f"k{i}"}} for i in range(33)]}}
    if not any("32" in b for b in lumilangcheck.fastpath_verdict(wide)[0]):
        fail(f"{lumilangcheck.FAST_ENTRIES} bound properties is the table's size; "
             f"past it the build stops recording rather than patch half a screen")

    cond = json.loads(json.dumps(base))
    cond["root"]["children"][0]["hidden"] = {"$": "off", "eq": 1}
    bl, _, cs = lumilangcheck.fastpath_verdict(cond)
    if bl or len(cs) != 1:
        fail("a bound `hidden` costs the rebuild only on the render it flips, "
             "so it is a condition and not a blocker")


def test_each_crossover_rule(fail):
    """SPEC.md section 13 rule 4, both directions, and the threshold in each.

    The pair of fixtures this rule is measured on is
    fixtures/short_each.lumi.json and fixtures/short_literal.lumi.json, and
    they are scenarios in panel/test/lvglcmp/scenarios.json - so the rule is a
    run, not a citation. This test is the cheap half: that the check fires on
    the documents it was written for and stays quiet on the ones it was not.
    """
    def each_doc(mx):
        return {"lumilang": 1, "id": "t", "root": {"t": "col", "children": [
            {"t": "col", "id": "rows", "each": {"$": "rows", "max": mx},
             "children": [{"t": "label", "text": {"$": ".name"}}]}]}}

    p = problems(lumilangcheck.check_each_shape, each_doc(4))
    if not any("below the pool crossover" in m for _, m in p):
        fail("an `each` capped below six rows is the case rule 4 warns about")
    if problems(lumilangcheck.check_each_shape, each_doc(20)):
        fail("an `each` over twenty rows is what virtualisation is for")
    p = []
    lumilangcheck.check_each_shape(each_doc(20), p, {"rows": [{"name": "a"}] * 3})
    if not any("the state has 3" in m for _, m in p):
        fail("the state, when given, is what says how many rows there are - "
             "a generous `max` over a three-item array is still three rows")

    def literal(n):
        return {"lumilang": 1, "id": "t", "root": {"t": "col", "children": [
            {"t": "row", "id": f"r{i}", "children": [
                {"t": "label", "id": f"n{i}", "text": f"row {i}"}]}
            for i in range(n)]}}

    if problems(lumilangcheck.check_each_shape, literal(5)):
        fail("five rows written out is the recommended form below the crossover")
    p = problems(lumilangcheck.check_each_shape, literal(6))
    if not any("identical structure" in m for _, m in p):
        fail("six identical siblings is where an `each` starts paying")
    if not any(" B of internal DRAM here" in m for _, m in p):
        fail("the literal-list finding is priced per document, not quoted - a "
             "citation cannot say what THIS document would save")

    mixed = literal(6)
    mixed["root"]["children"][3]["children"].append({"t": "label", "text": "x"})
    if problems(lumilangcheck.check_each_shape, mixed):
        fail("rows that differ in structure are not one template and must not "
             "be reported as one")


def test_font_role_rule(fail):
    """SPEC.md section 13 rule 7: the digit-only faces, and the two roles
    nothing else in the image reaches."""
    doc = {"lumilang": 1, "id": "t",
           "styles": {"big": {"font": "display"}, "ic": {"font": "icon"}},
           "root": {"t": "col", "children": [
               {"t": "label", "s": "big", "text": "21.5"}]}}
    if problems(lumilangcheck.check_font_roles, doc):
        fail("digits and a decimal point are exactly what `display` carries")
    doc["root"]["children"][0]["text"] = "Kitchen 21.5"
    p = problems(lumilangcheck.check_font_roles, doc)
    if not any("montserrat_14" in m for _, m in p):
        fail("letters at `display` fall back to a 14 px face inside a 62 px "
             "line, which is a rendering fault the schema cannot see")
    doc["root"]["children"][0]["text"] = {"$": "reading"}
    if problems(lumilangcheck.check_font_roles, doc):
        fail("a bound text is the server's, not the document's - the check "
             "cannot know what will arrive and must not guess")
    doc["root"]["children"].append({"t": "label", "s": "ic", "text": "x"})
    p = problems(lumilangcheck.check_font_roles, doc)
    if not any("27,565" in m for _, m in p):
        fail("naming `icon` is the only path to the two icon faces and the "
             "flash they cost should be said")


def test_line_points_and_needle_together(fail):
    """UI-30 - `points` silently wins over `needle` in lumilang_build.inc if a
    document states both; lumilangcheck must say so rather than leave the
    author to notice the needle never moved."""
    doc = {"lumilang": 1, "id": "t", "root": {
        "t": "line", "id": "ln", "w": 100, "h": 100,
        "points": [[0, 0], [100, 100]],
        "needle": {"value": 50, "length": 100, "from": 0, "to": 360}}}
    p = problems(lumilangcheck.check_line, doc)
    if not any("both" in m and k == "warn" for k, m in p):
        fail("a line stating both `points` and `needle` must warn - "
             "`needle` is silently unused otherwise")
    doc["root"].pop("needle")
    if problems(lumilangcheck.check_line, doc):
        fail("a line stating only `points` must not warn")


def test_line_all_three_shapes_together(fail):
    """UI-32 - `ticks` joins `points`/`needle` as a third alternative a line
    can state; lumilangcheck must name all three when a document states more
    than one, not just the first pair it happens to check."""
    doc = {"lumilang": 1, "id": "t", "root": {
        "t": "line", "id": "ln", "w": 100, "h": 100,
        "points": [[0, 0], [100, 100]],
        "needle": {"value": 50, "length": 100, "from": 0, "to": 360},
        "ticks": {"count": 4, "inner": 20, "outer": 80}}}
    p = problems(lumilangcheck.check_line, doc)
    if not any("ticks" in m and "needle" in m and k == "warn" for k, m in p):
        fail("a line stating `points`, `needle` and `ticks` together must "
             "warn about all three, not silently drop `ticks` from the "
             "message")



def _nodes(node):
    yield node
    for child in node.get("children", []):
        yield from _nodes(child)


def document_nodes(doc):
    yield from _nodes(doc["root"])
    for layer in doc.get("layers", []):
        yield from _nodes(layer["root"])


def test_node_union_is_disjoint(fail):
    """The t-dispatch validates one closed subtype per literal tag."""
    _, defs = lumilang_src_and_schema()
    node = defs["node"]
    arms = node.get("allOf")
    if not arms or "anyOf" in node:
        fail("$defs/node must use the t-dispatch allOf")
        return
    kinds = []
    for arm, branch in zip(arms, node_variants(defs)):
        tag = arm.get("if", {}).get("properties", {}).get("t", {}).get("const")
        required = arm.get("if", {}).get("required")
        name = branch["$ref"].rsplit("/", 1)[-1]
        variant = defs[name]
        if required != ["t"] or tag != variant["properties"]["t"].get("const"):
            fail(f"{name} is not dispatched by its own required literal t")
            return
        kinds.append(tag)
    if len(kinds) != len(set(kinds)):
        fail(f"node variants share a t discriminator: {kinds}")
        return
    if node.get("properties", {}).get("t", {}).get("enum") != kinds:
        fail(f"node's closed t enum differs from variants {kinds}")
        return

    corpus = FIXTURES + sorted((HERE / "examples").glob("*/*.lumi.json"))
    for path in corpus:
        doc = json.loads(path.read_text())
        if problems(lumilangcheck.check_schema, doc):
            fail(f"{path.relative_to(ROOT)} is refused by the node dispatch")
            continue
        unknown = [n.get("t") for n in document_nodes(doc)
                   if n.get("t") not in kinds]
        if unknown:
            fail(f"{path.relative_to(ROOT)} has node kinds outside dispatch: "
                 f"{unknown}")

    malformed = json.loads(FIXTURES[0].read_text())
    malformed["root"]["t"] = "not-a-lumilang-node"
    if not any(k == "schema" for k, _ in
               problems(lumilangcheck.check_schema, malformed)):
        fail("an unknown node t must still be refused by the node dispatch")


def test_style_ref_union_is_disjoint(fail):
    """A style reference's JSON type selects one recursive anyOf arm."""
    _, defs = lumilang_src_and_schema()
    style = defs["style_ref"]
    branches = style.get("anyOf")
    if not branches or "oneOf" in style:
        fail("style_ref must use its disjoint anyOf union")
        return
    refs = [branches[0].get("$ref"), branches[2].get("$ref")]
    types = [defs["name"].get("type"), branches[1].get("type"),
             defs["style_if"].get("type")]
    if (refs != ["#/$defs/name", "#/$defs/style_if"] or
            types != ["string", "array", "object"]):
        fail(f"style_ref alternatives are not string/array/object: {types}")
        return
    items = branches[1].get("items", {})
    item_branches = items.get("anyOf")
    item_refs = ([b.get("$ref") for b in item_branches]
                 if item_branches else [])
    if not item_branches or "oneOf" in items:
        fail("style_ref list items must use their disjoint anyOf union")
    elif item_refs != ["#/$defs/name", "#/$defs/style_if"]:
        fail("style_ref item alternatives are not name/style_if")


def test_line_point_unions_are_disjoint(fail):
    """Both shapes take one points type: a shared position (array or object,
    x/y or radius/angle) beside `each`; a coordinate is integer or expr."""
    _, defs = lumilang_src_and_schema()
    for kind in ("node_line", "node_polygon"):
        if defs[kind]["properties"]["points"] != {"$ref": "#/$defs/points"}:
            fail(f"{kind}.points is not the shared $defs/points")
    items = defs["points"]["items"].get("anyOf", [])
    if not items or items[0] != {"$ref": "#/$defs/position"}:
        fail("points items must be the shared $defs/position beside `each`")
        return
    position = defs["position"].get("anyOf", [])
    if [b.get("type") for b in position] != ["array", "object"]:
        fail("position alternatives are not array/object")
        return
    forms = [b.get("required") for b in position[1].get("oneOf", [])]
    if forms != [["x", "y"], ["radius", "angle"]]:
        fail(f"a position object is not exactly {{x, y}} or {{radius, angle}}: {forms}")
    coordinate_branches = defs["coord"].get("anyOf")
    if [b.get("type") for b in coordinate_branches or []] != ["integer", "object"]:
        fail("line coordinate alternatives are not integer/object")


def shape_verdict(kinds):
    """The one word fixtures/geometry_cases.json expects - test_lumilangcheck_js.mjs
    reduces the same way."""
    return next((k for k in ("schema", "budget", "ease", "warn") if k in kinds), "ok")


def test_shape_rule(fail):
    """Polygon, polar points, `rotate`, the repeat node and `at`, both
    checkers on one set of cases. @req UI-50 @req UI-51"""
    checks = (lumilangcheck.check_line, lumilangcheck.check_h_expr, lumilangcheck.check_ease,
              lumilangcheck.check_repeat, lumilangcheck.check_at)
    for case in json.loads((HERE / "fixtures" / "geometry_cases.json").read_text()):
        found = []
        lumilangcheck.check_schema(case["doc"], found)
        if not found:
            for check in checks:
                check(case["doc"], found)
        got = shape_verdict({k for k, _ in found})
        if got != case["expect"]:
            fail(f"shape case '{case['name']}': expected {case['expect']}, got {got}: {found}")


def test_binding_rule(fail):
    """What the renderer cannot resolve, both checkers on one set of cases;
    test_lumilangcheck_js.mjs reads the same file. @req UI-51"""
    for case in json.loads((HERE / "fixtures" / "binding_cases.json").read_text()):
        found = []
        lumilangcheck.check_bindings(case["doc"], case["state"], found)
        got = "binding" if any(k == "binding" for k, _ in found) else "ok"
        if got != case["expect"]:
            fail(f"binding case '{case['name']}': expected {case['expect']}, got {got}: {found}")


def main():
    bad = []

    def fail(msg):
        bad.append(msg)

    tests = (test_schema_matches_renderer, test_node_kind_gating,
             test_node_union_is_disjoint, test_style_ref_union_is_disjoint,
             test_line_point_unions_are_disjoint, test_motion_feedback,
    test_manifest_motion_kinds_follow_the_model,
    test_fixtures_are_sendable,
             test_depth_rule,
             test_each_rules, test_repeat_refusals, test_repeat_budget, test_percent_rule, test_grow_axis_rule, test_class_rules,
             test_layer_rules, test_style_dup_rule,
             test_doc_cost_reproduces_the_measurement,
             test_fastpath_rule, test_each_crossover_rule, test_font_role_rule,
             test_line_points_and_needle_together,
             test_line_all_three_shapes_together, test_ease_rule, test_shape_rule,
             test_binding_rule)
    for t in tests:
        t(fail)
    # Counted, not written down: this line has been wrong once already, and a
    # test list is exactly the thing a branch adds to without reading the
    # print below it.
    print(f"lumilang: {len(FIXTURES)} fixture(s), {len(tests)} test(s)")
    for m in bad:
        print("\nFAIL " + m)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
