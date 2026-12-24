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
what it reads through P(c, node, LUMIK_...) or lumiv_get(node, LUMIK_...) and the style keys
the records' read of a node takes off its classes. Greps rather than a parser,
because the reads are written one way in one file and the day that changes
this test fails loudly and gets fixed.

A class carries layout as well as paint (UI-19), and those two halves reach
a record by different routes: paint through the records' node read, layout
through P()'s walk of the node's classes, gated on lumilang.c's own
CLASS_IDX1 table. So `$defs/style` is checked against the union of the
three - the paint keys the records read, that table, and `when` - and the
table is checked against `$defs/patch` as well, because the layout subset is
defined as "what a patch takes, minus four" and a key added to a patch and
not to a class is the `wrap` failure in its newest clothes.

lumilangcheck.js's own rules are held by test_lumilangcheck.mjs, a CI step of its own;
what stays here is where the checker meets the renderer's text or luminode.c.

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

HERE = Path(__file__).absolute().parent
ROOT = HERE.parent
PANEL_MAIN = ROOT / "host"   # the compiled icons, as the panel firmware links them (host/images)
ENGINE = ROOT / "lumilang" / "engine"
sys.path.insert(0, str(ROOT / "tools"))
import fetchdep  # noqa: E402
from kindkeys import PENDING  # noqa: E402   keys lumilangcheck accepts that the firmware reads once their pull request lands
import lumilanggen  # noqa: E402
LUMILANG_C = ROOT / "lumilang" / "engine" / "lumilang.c"
# lumilang.c is an amalgamation: it #includes lumilang/engine/lumilang_*.inc, and most of
# what this test greps for - the records' node read, the two paint tables, CLASS_IDX1
# - now sits in a part rather than in lumilang.c itself. Reading lumilang.c alone
# would leave the greps finding nothing, which here is a silent pass.
TABLES_H = ROOT / "lumilang" / "engine" / "generated" / "lumilang_tables.h"
LUMILANG_SRC = ([LUMILANG_C, ROOT / "lumilang" / "engine" / "lumilang_internal.h", TABLES_H]
             + sorted(ENGINE.glob("lumilang_*.inc")))
SCHEMA = ROOT / "lumilang-tools/packages/lumilangcheck" / "lumilang.schema.json"
FIXTURES = sorted((HERE / "fixtures").glob("*.lumi.json"))
MANIFEST = HERE / "manifest.example.json"

sys.path.insert(0, str(HERE))
import libdoc  # noqa: E402


# Style keys the checker's schema takes ahead of the renderer. Drop each as lumilang.c reads it.
STYLE_PENDING = set()
# Node properties and style keys lumilanglib lowers before a document reaches the panel (lumilang-tools lower.js): a `scale`
# and a `line`'s `ticks` and `needle` become std library instances, so the renderer never reads them. @req UI-31
LOWERED = {"scale-mode", "scale-labels", "scale-ticks", "scale-major-every", "from", "to", "ticks", "needle"}
STYLE_LOWERED = {"scale-color", "scale-width", "scale-tick-length"}

def node(*args):
    """Runs node in lumilang/ and returns (exit status, stdout+stderr)."""
    r = subprocess.run(["node", "--no-warnings", *args], cwd=HERE, capture_output=True, text=True)
    return r.returncode, "\n".join(x.strip("\n") for x in (r.stdout, r.stderr) if x)


@functools.lru_cache(maxsize=None)
def lumilangcheck_value(expr):
    """A JSON value computed from lumilangcheck.js's exports, as `fc`."""
    rc, out = node("--input-type=module", "-e",
                   f'import * as fc from "@lumilang/check"; console.log(JSON.stringify({expr}));')
    assert rc == 0, f"@lumilang/check did not load: {out}"
    return json.loads(out)


# lumilang.c names a key by its generated id now, not by a string, so this reads
# the id -> spelling map out of the generated header and translates. The map is
# the one lumilanggen.py wrote from the schema, which is the same schema this file
# is checking the renderer against - so a mistranslation here would be a
# generator bug and shows up in host/test/test_luminode.py, not silently as a
# pass. @req FMT-2
IDS_H = ROOT / "lumilang" / "engine" / "generated" / "lumilang_ids.h"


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
    out = set(re.findall(r'P\(\w+, node, (LUMIK_[A-Z0-9_]+)\)', src))
    out |= set(re.findall(r'lumiv_get\(node, (LUMIK_[A-Z0-9_]+)\)', src))
    # The records' tree_key() reads a layout key and padding off the node (through P()), any other key off the classes.
    reader = re.search(r"static lumiv_t tree_key\(.*?\n\}\n", src, re.S)
    assert reader and all(shape in reader.group(0) for shape in ("class_key_index(key) >= 0) return P(", "key == LUMIK_PADDING ? P(")), \
        "tree_key() no longer reads a layout key and padding off the node in the shape read here"
    off_node = renderer_table(src, "CLASS_IDX1") | {"padding"}
    # tree_length() takes the value an unstated key stands for as a fourth argument.
    keyed = spell(re.findall(r'(?:tree_key|tree_length)\(\w+, node, (LUMIK_[A-Z0-9_]+)(?:, [^,()]+)?\)', src)) & off_node
    # KNOWN_KINDS is the renderer's own statement of what it reads; a key in
    # it that no read backs is caught here as much as a read the table lacks.
    known = set(re.findall(r'\[(LUMIK_[A-Z0-9_]+)\]', known_kinds_body(src)))
    return spell(out) | keyed, spell(known)


# The K_* bits generated/lumilang_tables.h's KNOWN_KINDS is written with.
K_BITS = {k: int(v, 16) for k, v in re.findall(r"^\s+(K_[A-Z]+) = (0x[0-9a-f]+),", TABLES_H.read_text(), re.M)}
K_BITS["K_ANY"] = 0xFFFF

NODE_BRANCH_KIND = {f"node_{kind}": "K_" + lumilanggen.KIND_GROUP.get(kind, kind).upper() for kind in (
    "box", "row", "col", "spacer", "label", "button", "arc", "bar", "slider", "toggle", "scale", "line", "polygon")}


@functools.lru_cache(maxsize=1)
def lumilang_src_and_schema():
    """The renderer's own text and the parsed schema's `$defs` - cached,
    since test_schema_matches_renderer and test_node_kind_gating both
    read the same several thousand lines and parse the same schema."""
    src = "\n".join(p.read_text() for p in LUMILANG_SRC)
    schema = json.loads(SCHEMA.read_text())
    return src, schema["$defs"]


def node_variants(defs):
    """The selected subtype reference from each readable type-dispatch arm."""
    return [arm["then"] for arm in defs["node"]["allOf"]]


def node_property_union(defs):
    """Every property any node kind may carry."""
    out = set()
    for branch in node_variants(defs):
        out |= set(defs[branch["$ref"].rsplit("/", 1)[-1]]["properties"])
    return out


def shape_child_property_union(defs):
    """Every property a shapes group's child may carry (`shape_*`): the renderer reads those as nodes too."""
    out = set()
    for name, definition in defs.items():
        if name.startswith("shape_") and isinstance(definition, dict):
            out |= set(definition.get("properties", {}))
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
    """Each node_* branch's own declared properties, less those kind-keys.json finds the kind never reads (FMT-24),
    against what KNOWN_KINDS says that kind may read, both directions."""
    src, defs = lumilang_src_and_schema()
    masks = known_kinds_masks(src)
    table = json.loads(lumilanggen.KIND_KEYS.read_text())
    # cols is row-only (build()'s own flow == FLOW_ROW check); narrower
    # than KNOWN_KINDS' row/col grouping, deliberately.
    NARROWER = {("node_col", "columns")}
    for branch, kind_name in NODE_BRANCH_KIND.items():
        bit = K_BITS[kind_name]
        kind = branch[len("node_"):]
        declared = lumilanggen.used_on_node(table, kind, defs[branch]["properties"])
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


RECORDS_READ = ("tree_read", "tree_reread")   # a node read at a build, and read again at a patch
FUNCTION_DEFINITION = re.compile(r"^[A-Za-z_][\w *]*?\b(\w+)\([^;{}]*\)[^;{}\n]*\n\{\n(.*?)\n\}\n", re.S | re.M)
ONE_LINE_DEFINITION = re.compile(r"^[A-Za-z_][\w *]*?\b(\w+)\([^;{}\n]*\) \{ (.*) \}$", re.M)
CONSTANT_TABLE = re.compile(r"^static const [\w ]+?\b(\w+)\[[^\]]*\] = \{([^;]*?)\};", re.M)
# A key read off a class: the last class stating it, a class under its `when`, or the class itself.
CLASS_READS = re.compile("|".join((
    r"(?:class_paint_key|tree_key|tree_length)\(\w+, [^,()]+(?:\([^()]*\))?, (LUMIK_[A-Z0-9_]+)(?:, [^,()]+)?\)",
    r"patched_in\(\w+, (?!node\b)\w+, \w+, (LUMIK_[A-Z0-9_]+)\)",
    r"patched\(\w+, (?!node\b)[^,()]+(?:\([^()]*\))?, (LUMIK_[A-Z0-9_]+)\)",
    # @req UI-66 - a class's `while` is read off the class alone, by the looks, not the paint read.
    r"lumiv_get\((?:cls_node|class_by_name)\([^()]*\), (LUMIK_[A-Z0-9_]+)\)")))


def records_class_keys(src):
    """The keys a class carries, as the records' read of a node takes them.

    Follows every call (and the function tables a loop reads) out of
    tree_read() and tree_reread() rather than naming the readers, because the
    reads sit in many parts: an arc's, a fill's, a shadow's, a tint's. Naming
    the functions here instead would make this check quietly narrower every
    time the path is split again, which is the failure it exists to catch.
    """
    bodies = {}
    for name, body in ONE_LINE_DEFINITION.findall(src) + FUNCTION_DEFINITION.findall(src):
        bodies[name] = bodies.get(name, "") + body
    tables = dict(CONSTANT_TABLE.findall(src))
    assert all(name in bodies for name in RECORDS_READ), f"{RECORDS_READ} are not in lumilang.c in the shape read here"
    keys, todo, seen = set(), list(RECORDS_READ), set()
    while todo:
        name = todo.pop()
        if name in seen:
            continue
        seen.add(name)
        if name in tables:
            todo += [called for called in re.findall(r"\w+", tables[name]) if called in bodies]
            continue
        keys |= {key for match in CLASS_READS.findall(bodies[name]) for key in match if key}
        todo += [called for called in re.findall(r"\b(\w+)\(", bodies[name]) if called in bodies]
        todo += [table for table in re.findall(r"\w+", bodies[name]) if table in tables]
    return spell(keys)


def renderer_table(src, name):
    """A designated-initialiser table over key ids in lumilang.c."""
    m = re.search(r"static const unsigned char " + name + r"\[[^\]]*\] = \{(.*?)\};",
                  src, re.S)
    assert m, f"{name} is not in lumilang.c in the shape this reads"
    body = m.group(1)
    ids = re.findall(r'\[(LUMIK_[A-Z0-9_]+)\]', body) or re.findall(r'(LUMIK_[A-Z0-9_]+)', body)
    return spell(ids)


def check_lowered(node, reads, fail):
    """The keys lumilanglib lowers: the schema takes them and the renderer never reads them, both ways."""
    for key in sorted(LOWERED & reads):
        fail(f"lumilang.c reads '{key}' now: drop it from lumilang/test_lumilang.py LOWERED")
    for key in sorted(LOWERED - node):
        fail(f"'{key}' in lumilang/test_lumilang.py LOWERED is no node property the schema takes: drop it")


def test_schema_matches_renderer(fail):
    src, defs = lumilang_src_and_schema()
    node = node_property_union(defs)
    patch = set(defs["patch"]["properties"])
    style = set(defs["style"]["properties"])

    reads, known = renderer_node_props(src)
    for key in sorted(node - reads - set(PENDING) - LOWERED):
        fail(f"schema accepts node property '{key}' and lumilang.c never reads it "
             f"- the `wrap` failure again")
    check_lowered(node, reads, fail)
    for key in sorted(set(PENDING) & reads):
        fail(f"lumilang.c reads '{key}' now: drop it from tools/kindkeys.py PENDING")
    for key in sorted(set(PENDING) - node):
        fail(f"'{key}' in tools/kindkeys.py PENDING is no node property the schema takes: drop it")
    for key in sorted(reads - node - shape_child_property_union(defs)):
        fail(f"lumilang.c reads node property '{key}' and the schema refuses it: "
             f"a feature nobody can use")
    for key in sorted(node - known - LOWERED):
        fail(f"'{key}' is in the schema and not in lumilang.c's KNOWN_KINDS, so a "
             f"document using it is counted as ignored_props")
    for key in sorted(patch - node):
        fail(f"patch property '{key}' is not a node property")

    # A class carries paint, the layout subset of a `when` patch, and its own
    # `when`. @req UI-19
    layout = renderer_table(src, "CLASS_IDX1")
    declared = renderer_table(src, "STYLE_PAINT_ID") | renderer_table(src, "STYLE_CTX_ID")
    # Three kinds of class key: what a record paints, what the layout reads,
    # and what only the build context carries (STYLE_CTX_ID).
    paint = records_class_keys(src) - layout - {"when"}
    carried = paint | layout | {"when"}
    for key in sorted(style - carried - STYLE_PENDING - STYLE_LOWERED):
        fail(f"schema accepts style key '{key}' and lumilang.c never reads it")
    for k in sorted(carried - style):
        fail(f"lumilang.c reads style key '{k}' and the schema refuses it")
    for k in sorted(paint ^ declared):
        fail(f"style key '{k}' is in exactly one of STYLE_PAINT_ID/STYLE_CTX_ID and the "
             f"records' node read - count_ignored_styles() and the records have "
             f"to agree about what a class carries")
    # The layout subset is defined as what a `when` patch takes minus five, so
    # a key added to a patch and to no class is a promise half-kept.
    for k in sorted(layout ^ (patch - {"type", "class", "hidden", "padding", "at"})):
        fail(f"'{k}' is in exactly one of $defs/patch (minus type/class/hidden/padding/at) "
             f"and lumilang.c's CLASS_IDX1")
    # A `when` inside a class takes the class's keys minus `when` and `while`.
    sp = set(defs["style_patch"]["properties"])
    for k in sorted(sp ^ (style - {"when", "while"})):
        fail(f"'{k}' is in exactly one of $defs/style_patch and $defs/style "
             f"minus `when` and `while`")

    # The manifest example is what a real device would say, and the checker
    # grades documents against it: a style key or feature the renderer has
    # and the manifest does not advertise is refused by lumilangcheck for every
    # document, which is how a feature ships and stays unusable.
    man = json.loads(MANIFEST.read_text())
    for k in sorted(carried - {"when"} - set(man["style_keys"])):
        fail(f"manifest.example.json does not advertise style key '{k}'")
    for name in lumilangcheck_value("Object.keys(fc.FEATURES)"):
        if name not in man["features"]:
            fail(f"manifest.example.json does not advertise feature '{name}'")


def test_looks_agree(fail):
    """@req UI-66 - what a look may move is one list: the schema's, motion.json's and lumilang_look.inc's LOOK_KEY."""
    src, defs = lumilang_src_and_schema()
    looks = spell(re.findall(r"\[LP_\w+\]\s*=\s*(LUMIK_[A-Z0-9_]+),", src))
    motion = json.loads((SCHEMA.parent / "motion.json").read_text())["while"]["props"]
    for entry in defs["while_entry"]["oneOf"]:
        for k in sorted(set(motion) ^ (set(entry["properties"]) & (looks | set(motion)))):
            fail(f"look property '{k}' is in exactly one of a while entry's keys and motion.json while.props")
    for k in sorted(set(motion) ^ looks):
        fail(f"look property '{k}' is in exactly one of motion.json while.props and lumilang_look.inc's LOOK_KEY")
    states = set(defs["while_entry"]["oneOf"][0]["properties"]["state"]["enum"])
    for k in sorted(states ^ set(json.loads(MANIFEST.read_text()).get("states", []))):
        fail(f"state '{k}' is in exactly one of a while entry's `state` and manifest.example.json's states")


def test_images_agree(fail):
    """@req UI-60 - the panel's compiled icons and the renderer's formats are the manifest's, and `fit` is the schema's."""
    src = (ENGINE / "lumilang_image.inc").read_text()
    formats_src = (ENGINE / "lumilang_image_bin.inc").read_text()
    icons = (PANEL_MAIN / "images" / "icons_compiled.c").read_text()
    images, formats = (json.loads(MANIFEST.read_text()).get(k) for k in ("images", "image_formats"))
    have = {}
    for name, var in re.findall(r'\{ "(\w+)", &(\w+) \}', icons):
        f = dict(re.findall(r"\.(w|h|cf) = (?:LV_COLOR_FORMAT_)?(\w+),", (PANEL_MAIN / "images" / f"{var}.c").read_text()))
        have[name] = {"w": int(f["w"]), "h": int(f["h"]), "cf": f["cf"]}
    sys.path.insert(0, str(PANEL_MAIN / "images"))
    import mdigen   # LUMILANG_MDI_ENTRIES @req UI-63
    have.update({f"mdi:{n}": {"w": mdigen.PX, "h": mdigen.PX, "cf": "A8"} for n in mdigen.names()})
    if have != images:
        fail(f"images/icons_compiled.c's icons {have} are not manifest.example.json's images {images}")
    taken = re.findall(r"\{ LV_COLOR_FORMAT_(\w+), \d+ \}", formats_src)
    if sorted(taken) != sorted(formats or []):
        fail(f"lumilang_image_bin.inc's IMAGE_CF takes {taken}, manifest.example.json's image_formats says {formats}")
    fits = {"contain"} | {fit.lower() for fit in re.findall(r"word == LUMIVV_(\w+) \?", src)}
    enum = set(json.loads(SCHEMA.read_text())["$defs"]["node_image"]["properties"]["fit"]["enum"])
    if fits != enum:
        fail(f"image_fit_of() reads {sorted(fits)}, $defs/node_image's fit is {sorted(enum)}")


def test_icons_agree(fail):
    """@req UI-85 - SPEC names every `icons` key and every `icon_store` field the checker reads; a manifest's icon_store is optional."""
    spec = (HERE / "SPEC.md").read_text()
    flat = " ".join(spec.split())
    fields = re.search(r"ICON_STORE_KEYS = (\[.*?\]);", (SCHEMA.parent / "icons.js").read_text()).group(1)
    props = json.loads(SCHEMA.read_text())["$defs"]["icons"]["properties"]
    for table, keys in (("icon_store", json.loads(fields)), ("`icons`", props)):
        for k in keys:
            if f"| `{k}` |" not in spec:
                fail(f"SPEC.md's {table} table lacks '{k}'")
    if "icons" not in json.loads(SCHEMA.read_text())["properties"] or "`icon_store` is optional until the panel emits it" not in flat:
        fail("the schema's `icons` or SPEC's 'icon_store is optional until the panel emits it' is missing")
    if "icon_store" in json.loads(MANIFEST.read_text()):
        fail("manifest.example.json carries icon_store before the panel emits it")


def test_manifest_motion_kinds_follow_the_model(fail):
    """@req UI-35 - a device advertises the kinds its class draws, no more."""
    import motion
    man = json.loads(MANIFEST.read_text())
    want = motion.ambient_kinds(man.get("display", "colour"))
    if not set(man.get("motion_kinds", [])) <= set(want):
        fail(f"manifest.example.json advertises motion_kinds {man.get('motion_kinds')}, not all of which "
             f"the model draws on a {man.get('display', 'colour')} class")


def _nest(n):
    """`n` JSON levels total, `[[[...0]]]` - nested arrays around one
    scalar leaf, the shape host/test/test_luminode.c's own `limits()`
    (`[[[...]]]`, an empty innermost array) already uses to prove
    LUMINODE_MAX_DEPTH against the real luminode_parse(), with a real leaf value
    at the bottom instead so json_depth()'s leaf case is exercised too, not
    only its list-recursion case. Its true depth is exactly `n`: conv()
    (luminode.c) increments once per value entered - an array or the leaf
    alike - and there is nothing else in the document, so json_depth()
    against it can be checked for EXACT equality, at every integer."""
    v = 0
    for _ in range(n - 1):
        v = [v]
    return v


def lwjson_tree():
    """LwJSON's src directory at deps/lwjson.json's pin, patched (REG-7): include/ and lwjson/lwjson_stream.c."""
    return fetchdep.source_dir(ENGINE / "deps" / "lwjson.json") / "lwjson" / "src"


def build_depth_probe(tmp):
    """Compile lumilang/engine/luminode_depth_probe.c around the real luminode.c, the
    same shape lumilang_theme_probe.c already uses to hold lumilang/theme.py to
    lumilang/engine/theme/'s derivation (lumilang/CLAUDE.md, UI-11). Only luminode.c and
    the generated key/value tables link - no cJSON - so this is a tinylab
    check like test_theme.py's build, not test_luminode.py's (which needs
    cJSON and runs only where os-e2e fetches it)."""
    exe = Path(tmp) / "luminode_depth_probe"
    cc = shutil.which("cc") or shutil.which("gcc") or "cc"
    generated = ENGINE / "generated"
    lwjson = lwjson_tree()
    cmd = [cc, "-std=c99", "-O1", "-Wall", "-Wextra", "-Werror",
           "-I", str(ENGINE), "-I", str(generated), "-I", str(ROOT / "lumilang" / "include"),
           "-I", str(ROOT / "host" / "shim"), "-I", str(lwjson / "include"),
           str(ENGINE / "luminode.c"), str(lwjson / "lwjson" / "lwjson_stream.c"),
           str(generated / "lumilang_words.c"),
           str(generated / "lumilang_value.c"),
           str(ENGINE / "luminode_depth_probe.c"),
           str(ROOT / "lumilang" / "ports" / "host" / "lumilang_port_host.c"),
           "-o", str(exe)]
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode:
        raise AssertionError("lumilang/engine/luminode.c does not compile on host:\n" + r.stderr)
    return exe


def run_depth_probe(exe, doc):
    r = subprocess.run([str(exe)], input=json.dumps(doc),
                       capture_output=True, text=True)
    assert r.returncode == 0, f"luminode_depth_probe crashed: {r.stderr}"
    return r.stdout.strip()


def test_depth_rule(fail):
    """CAP-4 - lumilangcheck.js's LUMINODE_MAX_DEPTH is luminode.h's (and its LUMILANG_MAX_DEPTH
    lumilang.h's, DEV-21), and a document
    exactly that deep is one the real luminode_parse() accepts and one level
    more one it refuses; test_lumilangcheck.mjs holds jsonDepth() to the same
    two documents."""
    text = (ROOT / "lumilang" / "include" / "luminode.h").read_text()
    m = re.search(r'#define\s+LUMINODE_MAX_DEPTH\s+(\d+)', text)
    assert m, "luminode.h no longer defines LUMINODE_MAX_DEPTH the way this test reads"
    limit = int(m.group(1))
    checked = lumilangcheck_value("fc.LUMINODE_MAX_DEPTH")
    if checked != limit:
        fail(f"lumilangcheck.js says LUMINODE_MAX_DEPTH is {checked}, luminode.h {limit}")
    widgets = int(re.search(r'#define\s+LUMILANG_MAX_DEPTH\s+(\d+)', (ROOT / "lumilang" / "include" / "lumilang.h").read_text())[1])
    if lumilangcheck_value("fc.LUMILANG_MAX_DEPTH") != widgets:   # DEV-21: the widget depth F108 refuses past
        fail(f"lumilangcheck.js says LUMILANG_MAX_DEPTH is {lumilangcheck_value('fc.LUMILANG_MAX_DEPTH')}, lumilang.h {widgets}")
    with tempfile.TemporaryDirectory() as tmp:
        exe = build_depth_probe(tmp)
        r_at = run_depth_probe(exe, _nest(limit))
        if r_at != "ok":
            fail(f"the real parser (luminode_parse) refused a document at "
                 f"exactly LUMINODE_MAX_DEPTH ({limit}): {r_at!r}")
        r_past = run_depth_probe(exe, _nest(limit + 1))
        if "LUMINODE_MAX_DEPTH" not in r_past:
            fail(f"the real parser (luminode_parse) accepted a document one "
                 f"level past LUMINODE_MAX_DEPTH ({limit}): {r_past!r}")


def test_lwjson_layout_takes_no_option(fail):
    """LwJSON's stream parser is compiled once and included by every reader (REG-7's patch): its structures name no
    LWJSON_CFG option, so a reader that defines one still agrees with the copy it links."""
    header = (lwjson_tree() / "include" / "lwjson" / "lwjson.h").read_text()
    start = header.index("Stream parsing stack object")
    layout = header[start:header.index("} lwjson_stream_parser_t;", start)]
    if "LWJSON_CFG" in layout:
        fail("lwjson.h's stream structures size a field by an LWJSON_CFG option; deps/lwjson-runtime-sizes.patch gives sizes at init")


def lumilangcheck_holds_define(fail, define, export):
    """lumilangcheck.js's `export` is the renderer's `#define`."""
    m = re.search(rf'#define\s+{define}\s+(\d+)', "\n".join(p.read_text() for p in LUMILANG_SRC))
    assert m, f"the renderer no longer defines {define} the way this test reads"
    checked = lumilangcheck_value(f"fc.{export}")
    if checked != int(m.group(1)):
        fail(f"lumilangcheck.js says {export} is {checked}, the renderer {m.group(1)}")


# Asks lumilang_value_id about every key and lumilang_key_id about every word it is given: the answer's own spelling, or `-`
# for free text and for a word that is no key (those lines start with `@`).
WORD_PROBE = r"""
#include <stdio.h>
#include <string.h>
#include "lumilang_ids.h"

int main(void)
{
    char word[64];
    while (scanf("%63s", word) == 1) {
        int own = lumilang_key_id(word, strlen(word));
        printf("@ %s %s\n", word, own == LUMIK_UNKNOWN ? "-" : lumilang_key_name(own));
        for (int key = LUMIK_UNKNOWN + 1; key < LUMIK__COUNT; key++) {
            int value = lumilang_value_id(key, word, strlen(word));
            printf("%s %s %s\n", lumilang_key_name(key), word, value == LUMIVV_FREE ? "-" : lumilang_value_name(value));
        }
    }
    return 0;
}
"""


def test_value_words(fail):
    """FMT-4 - lumilang_value_id answers every (key, word) pair as the schema's vocabularies state it: the word when the
    key's vocabulary holds it, free text when not; lumilang_key_id finds every key word. A word keeps its vocabularies as an
    index into the table's distinct masks, so a wrong index would resolve a word under keys that do not admit it."""
    keys, values, _, _, key_vocabulary, _, word_masks, _ = lumilanggen.collect(json.loads(SCHEMA.read_text()))
    words = sorted(set(keys) | set(values))
    with tempfile.TemporaryDirectory() as directory:
        source, probe = Path(directory) / "word_probe.c", Path(directory) / "word_probe"
        source.write_text(WORD_PROBE)
        compiler = shutil.which("cc") or shutil.which("gcc") or "cc"
        built = subprocess.run([compiler, "-std=c99", "-Wall", "-Wextra", "-Werror", "-I", str(ENGINE / "generated"), str(source),
                                str(ENGINE / "generated" / "lumilang_words.c"), "-o", str(probe)], capture_output=True, text=True)
        assert built.returncode == 0, "lumilang_words.c does not compile on host:\n" + built.stderr
        ran = subprocess.run([str(probe)], input="\n".join(words), capture_output=True, text=True, check=True, timeout=60)
    answered = {(key, word): spelling for key, word, spelling in map(str.split, ran.stdout.splitlines())}
    expected = {(key, word): word if key_vocabulary[key] and (word_masks.get(word, 0) >> key_vocabulary[key]) & 1 else "-"
                for key in keys for word in words}
    expected.update({("@", word): word if word in keys else "-" for word in words})
    if answered != expected:
        wrong = sorted(pair for pair in expected if answered.get(pair) != expected[pair])
        fail(f"the word table disagrees with the schema on {len(wrong)} of {len(expected)} (key, word) answers, "
             f"first {wrong[:3]}")
    if not any(spelling != "-" for spelling in expected.values()):
        fail("no (key, word) pair resolves as a value: this test reads nothing")


def test_ease_slots(fail):
    """UI-49 - lumilangcheck.js refuses past the renderer's own LUMILANG_EASE_SLOTS."""
    lumilangcheck_holds_define(fail, "LUMILANG_EASE_SLOTS", "EASE_SLOTS")


def test_shapes_max(fail):
    """UI-59 - lumilangcheck.js refuses a shapes group past the renderer's own LUMILANG_SHAPES_MAX."""
    lumilangcheck_holds_define(fail, "LUMILANG_SHAPES_MAX", "SHAPES_MAX")


def test_set_keys_max(fail):
    """FMT-16 - lumilangcheck.js refuses a `set` past the keys the renderer writes in one action."""
    lumilangcheck_holds_define(fail, "LUMILANG_SET_KEYS", "SET_KEYS_MAX")


def test_repeat_count_max(fail):
    """UI-51 - lumilangcheck.js, the schema and the renderer agree on the most copies a `repeat` builds."""
    lumilangcheck_holds_define(fail, "LUMILANG_REPEAT_MAX_COUNT", "REPEAT_COUNT_MAX")
    count = json.loads(SCHEMA.read_text())["$defs"]["node_repeat"]["properties"]["count"]
    renderer = int(re.search(r"#define\s+LUMILANG_REPEAT_MAX_COUNT\s+(\d+)", (ENGINE / "lumilang_internal.h").read_text())[1])
    if (count["minimum"], count["maximum"]) != (0, renderer):
        fail(f"the schema's repeat count is {count['minimum']} to {count['maximum']}, the renderer's 0 to {renderer}")


def test_look_faces(fail):
    """UI-66 - the glyph sizes lumilangcheck costs a turn by are the panel's faces."""
    fonts = ROOT / "lumilang" / "include" / "lumilang_fonts.h"
    faces = {role: int(px) for role, px in re.findall(r"#define lumilang_([a-z_]+)_(\d+) ", fonts.read_text())}
    font_px = json.loads((SCHEMA.parent / "motion.json").read_text())["while"]["font_px"]
    if faces != font_px:
        fail(f"motion.json while.font_px {font_px} is not the panel's faces {faces} (lumilang_fonts.h)")


def test_log_numbers(fail):
    """DEV-15: every renderer log goes through LUMILOG(), numbered once, and decodes."""
    r = subprocess.run([sys.executable, str(ROOT / "tools" / "lumilanglog.py"), "check"],
                       capture_output=True, text=True)
    if r.returncode:
        fail(f"tools/lumilanglog.py check:\n{r.stdout}{r.stderr}")


def _nodes(node):
    """A document's nodes; a `shapes` group's children are shapes (`$defs/shape`), which the group draws itself."""
    yield node
    for child in [] if node.get("type") == "shapes" else node.get("children", []):
        yield from _nodes(child)


def document_nodes(doc):
    yield from _nodes(doc["root"])
    for layer in doc.get("layers", []):
        yield from _nodes(layer["root"])


def test_node_union_is_disjoint(fail):
    """The type-dispatch validates one closed subtype per literal tag."""
    _, defs = lumilang_src_and_schema()
    node = defs["node"]
    arms = node.get("allOf")
    if not arms or "anyOf" in node:
        fail("$defs/node must use the type-dispatch allOf")
        return
    kinds = []
    for arm, branch in zip(arms, node_variants(defs)):
        tag = arm.get("if", {}).get("properties", {}).get("type", {}).get("const")
        required = arm.get("if", {}).get("required")
        name = branch["$ref"].rsplit("/", 1)[-1]
        variant = defs[name]
        if required != ["type"] or tag != variant["properties"]["type"].get("const"):
            fail(f"{name} is not dispatched by its own required literal type")
            return
        kinds.append(tag)
    if len(kinds) != len(set(kinds)):
        fail(f"node variants share a type discriminator: {kinds}")
        return
    if node.get("properties", {}).get("type", {}).get("enum") != kinds:
        fail(f"node's closed type enum differs from variants {kinds}")
        return

    corpus = FIXTURES + sorted((HERE / "examples").glob("*/*.lumi.json"))
    with tempfile.TemporaryDirectory() as scratch:
        for path, resolved in zip(corpus, libdoc.resolved_paths(corpus, scratch)):
            doc = json.loads(resolved.read_text())
            unknown = [n.get("type") for n in document_nodes(doc)
                       if n.get("type") not in kinds and n.get("type") not in doc.get("components", {})]
            if unknown:
                fail(f"{path.relative_to(ROOT)} has node kinds outside dispatch: "
                     f"{unknown}")


def test_missing_library_refused(fail):
    """@req FMT-5 - an example naming a library lumilang/lib/ does not hold fails check_examples."""
    import contextlib
    import io
    import tempfile
    sys.path.insert(0, str(HERE / "examples"))
    import _common
    lost = {"lumilang": 1, "id": "lost", "use": {"x": "nowhere@1"}, "root": {"type": "label", "text": "only the library is missing"}}
    with tempfile.NamedTemporaryFile("w", suffix=".lumi.json") as f:
        json.dump(lost, f)
        f.flush()
        with contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(io.StringIO()):
            refused = _common._refused(Path(f.name), [])
    if not refused:
        fail("an example whose `use` names a library nobody holds passed lumilangcheck")


def test_document_not_an_object_refused(fail):
    """@req FMT-5 - a document that is no JSON object is refused by name, not with a TypeError, by every libdoc reader."""
    readers = {"resolved_text": libdoc.resolved_text,
               "resolved_path": lambda path: libdoc.resolved_path(path, path.parent),
               "resolved_paths": lambda path: libdoc.resolved_paths([path], path.parent)}
    with tempfile.TemporaryDirectory() as scratch:
        bare = Path(scratch) / "bare.doc.json"
        for text in ("null", "[]", '["use"]', "5", '"use"', "true"):
            bare.write_text(text)
            for name, read in readers.items():
                try:
                    read(bare)
                except SystemExit as refusal:
                    if "bare.doc.json" not in str(refusal) or "JSON object" not in str(refusal):
                        fail(f"libdoc.{name} refused {text} without naming the file and the rule: {refusal}")
                except Exception as error:
                    fail(f"libdoc.{name} raised {type(error).__name__} on the document {text}")
                else:
                    fail(f"libdoc.{name} accepted the document {text}")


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
    x/y or radius/angle) beside `repeat`; a coordinate is a number or expr."""
    _, defs = lumilang_src_and_schema()
    for kind in ("node_line", "node_polygon"):
        if defs[kind]["properties"]["points"] != {"$ref": "#/$defs/points"}:
            fail(f"{kind}.points is not the shared $defs/points")
    items = defs["points"]["items"].get("anyOf", [])
    if not items or items[0] != {"$ref": "#/$defs/position"}:
        fail("points items must be the shared $defs/position beside `repeat`")
        return
    position = defs["position"].get("anyOf", [])
    if [b.get("type") for b in position] != ["array", "object"]:
        fail("position alternatives are not array/object")
        return
    forms = [b.get("required") for b in position[1].get("oneOf", [])]
    if forms != [["x", "y"], ["radius", "angle"]]:
        fail(f"a position object is not exactly {{x, y}} or {{radius, angle}}: {forms}")
    coordinate_branches = defs["coord"].get("anyOf")
    if [b.get("type") for b in coordinate_branches or []] != ["number", "object"]:
        fail("line coordinate alternatives are not number/object")


def main():
    bad = []

    def fail(msg):
        bad.append(msg)

    tests = (test_schema_matches_renderer, test_node_kind_gating,
             test_node_union_is_disjoint, test_style_ref_union_is_disjoint,
             test_line_point_unions_are_disjoint, test_images_agree, test_icons_agree, test_looks_agree,
             test_manifest_motion_kinds_follow_the_model, test_depth_rule, test_lwjson_layout_takes_no_option, test_value_words,
             test_ease_slots, test_shapes_max, test_set_keys_max, test_repeat_count_max, test_log_numbers,
             test_missing_library_refused, test_document_not_an_object_refused)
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
