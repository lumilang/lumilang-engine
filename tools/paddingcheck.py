#!/usr/bin/env python3
"""paddingcheck - every compare or hash of an object's bytes in the engine reads a type without padding.

    python3 tools/paddingcheck.py check      exit 1 on a site SITES does not name, a named one gone, or a type not held unpadded
    python3 tools/paddingcheck.py list       every site with its file, function and length
    python3 tools/paddingcheck.py selftest   the check refuses what it is meant to

The ESP-IDF build compiles the engine with -fzero-init-padding-bits=standard (GCC 15), so an initialiser leaves padding
unset: two equal values may differ in a memcmp() or a hash that reads it. A site is a memcmp(), lumim_fnv() or
lumilang_fnv64() call whose length reads sizeof or offsetof, directly or through a macro; one in a macro's body is the
macro's. SITES names, per file and function or macro, the type each of its sites reads, in order. A type is held
unpadded when it is a scalar, is defined between LUMILANG_UNPADDED_BEGIN and _END (lumilang_internal.h: -Wpadded is an
error there; the _32BIT_ pair, for a type that holds a pointer, on a 32-bit target only), or is one of ASSERTED, whose
size a _Static_assert "... compared whole ..." holds. -Wpadded does not see a union's room past a smaller member, and an
initialiser zeroes only the first: a held type with a union, or a member of a union type, needs a _Static_assert
naming it, "the union's first member covers it". -Wpadded does not look inside a member's own type either: a struct
the engine defines and a held type holds is held itself, in a region that applies wherever its holder's does.
"""
import argparse
import re
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SOURCES = ("lumilang/engine", "lumilang/include", "lumilang/ports/esp-idf")
SKIP = ("/deps/",)
CALL = re.compile(r"\b(memcmp|lumim_fnv|lumilang_fnv64)\s*\(")
HEAD = re.compile(r"^(?!(?:typedef|struct|union|enum|return|_Static_assert)\b)[A-Za-z_][^\n;=]*\(", re.M)
NAME = re.compile(r"\b(?!__attribute__\b)([A-Za-z_]\w*)\s*\(")
DEFINE = re.compile(r"^\s*#\s*define\s+(\w+)\s+(.*)$", re.M)
TYPE_END = re.compile(r"\}\s*(\w+)\s*;")
BEGIN, END = re.compile(r"\bLUMILANG_UNPADDED_(32BIT_)?BEGIN\b"), re.compile(r"\bLUMILANG_UNPADDED_(?:32BIT_)?END\b")
AGGREGATE = re.compile(r"\btypedef\s+(?:struct|union)\b[^{;]*\{")
COVERS = "the union's first member covers it"

SCALAR = {"char", "int8_t", "uint8_t", "int16_t", "uint16_t", "int32_t", "uint32_t", "float", "double"}
# A type the engine does not define (LVGL's, luminode.h's) or that a test includes alone: its _Static_assert in the
# engine holds its size to its fields' sum.
ASSERTED = {"lv_area_t", "lv_point_precise_t", "lv_image_header_t", "luminode_t", "luminode_unknown_t", "paint_recipe_t",
            "paint_light_t"}

# "file function": the type each site in it reads, in source order.
SITES = {
    "lumibundle.c lumibundle_find_sha": ("char",),
    "lumilang.c lumilang_retheme": ("uint32_t",),
    "lumilang_image.inc image_frame_back": ("lv_image_header_t",),
    "lumilang_line_frame.inc line_edge_moved": ("lv_point_precise_t", "lv_point_precise_t"),
    "lumilang_line_frame.inc line_trend_push": ("lv_point_precise_t",),
    "lumilang_local.inc local_sig": ("double",),
    "lumilang_scene3d.inc scene_item_again": ("int16_t",),
    "lumilang_scene3d.inc scene_text_frame": ("int32_t",),
    "lumilang_scene3d.inc s3_frame_all": ("lv_area_t",),
    "lumilang_shapes.inc shapes_shadow": ("shadow_t",),
    "lumilang_shapes.inc run_pixels_equal": ("int16_t",),
    "lumilang_shapes.inc paint_differs": ("shape_paint_t",),
    "lumilang_shapes.inc shape_changed": ("area16_t", "ink_t"),
    "lumilang_shapes.inc shapes_sig": ("int32_t",),
    "lumilang_shapes.inc shape_text_update": ("area16_t",),
    "lumilang_shapes.inc run_repaint_text": ("area16_t",),
    "lumilang_shapes.inc run_in_place": ("area16_t",),
    "lumilang_shapes.inc run_repaint": ("area16_t",),
    "lumilang_shapes.inc run_dirty": ("shapes_look_t",),
    "lumilang_tree_compose.inc tree_copy_ground": ("lv_area_t",),
    "lumilang_tree_compose.inc tree_shadow_read": ("shadow_t",),
    # tree_box_differs: two spans of tree_node_t's int16_t and uint8_t fields, which the _Static_assert beside it holds together.
    "lumilang_tree_document.inc tree_keep_key": ("uint8_t", "uint32_t"),
    "lumilang_tree_document.inc tree_relayout": ("lv_area_t",),
    "lumilang_tree_document.inc tree_box_differs": ("int16_t", "int16_t", "tree_lay_t"),
    "lumilang_tree_document.inc tree_keys_differ": ("tree_paint_t",),
    "lumilang_tree_kinds.inc tree_arc_style": ("tree_arc_t",),
    # scratch_sets_same: look_set_t's `to` and `from` are look_value_t, whose first member `num` covers it (a _Static_assert).
    "lumilang_tree_looks.inc scratch_sets_same": ("look_set_t",),
    "lumilang_tree_looks.inc tlook_share_same": ("look_entry_t",),
    "lumilang_tree_paint_read.inc tree_fill_differs": ("paint_recipe_t",),
    "lumilang_tree_paint_read.inc tree_paint_store": ("tree_paint_t",),
    "lumilang_tree_refresh.inc tree_container_follow": ("lv_area_t",),
    "luminode.c luminode_same": ("luminode_t", "luminode_unknown_t"),
}


def blank(text):
    """`text` with comments and string and character literals as spaces, newlines kept, so positions survive."""
    def spaces(match):
        return re.sub(r"[^\n]", " ", match.group(0))
    return re.sub(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'', spaces, text, flags=re.S)


def sources(root):
    return sorted(path for source in SOURCES for path in (root / source).rglob("*")
                  if path.suffix in (".c", ".h", ".inc") and path.is_file() and not any(skip in str(path) for skip in SKIP))


def arguments(text, open_at):
    """The top-level arguments of the call whose `(` is at `open_at`."""
    depth, start, found = 0, open_at + 1, []
    for at in range(open_at, len(text)):
        if text[at] in "([{":
            depth += 1
        elif text[at] in ")]}":
            depth -= 1
            if depth == 0:
                found.append(text[start:at].strip())
                return found
        elif text[at] == "," and depth == 1:
            found.append(text[start:at].strip())
            start = at + 1
    return found


def sized_macros(texts):
    """The macros whose body reads sizeof or offsetof, directly or through another such macro."""
    bodies = {name: body for text in texts for name, body in DEFINE.findall(text)}
    sized = {name for name, body in bodies.items() if re.search(r"\b(sizeof|offsetof)\b", body)}
    while True:
        more = {name for name, body in bodies.items() if name not in sized and any(re.search(rf"\b{macro}\b", body) for macro in sized)}
        if not more:
            return sized
        sized |= more


def macro_at(text, at):
    """The macro whose #define, continuation lines included, holds offset `at`; None outside one."""
    start = text.rfind("\n", 0, at) + 1
    while True:
        found = re.match(r"\s*#\s*define\s+(\w+)", text[start:])
        if found:
            return found.group(1)
        if start == 0 or not text[:start - 1].endswith("\\"):
            return None
        start = text.rfind("\n", 0, start - 1) + 1


def find_sites(root):
    """[(key, line, length)] of every site, key "file function" or "file MACRO"."""
    texts = {path: blank(path.read_text(errors="replace")) for path in sources(root)}
    sized = sized_macros(texts.values())
    reads = re.compile(r"\b(sizeof|offsetof" + "".join(f"|{m}" for m in sorted(sized)) + r")\b")
    found = []
    for path, text in texts.items():
        heads = [(m.start(), NAME.search(m.group(0)).group(1)) for m in HEAD.finditer(text) if NAME.search(m.group(0))]
        for call in CALL.finditer(text):
            args = arguments(text, call.end() - 1)
            if len(args) < 3 or not reads.search(args[-1]):
                continue
            function = macro_at(text, call.start()) or next((name for at, name in reversed(heads) if at < call.start()), "?")
            found.append((f"{path.name} {function}", text.count("\n", 0, call.start()) + 1, args[-1]))
    return found


def aggregates(text):
    """The names of the struct and union typedefs in `text`, nested braces skipped."""
    names = set()
    for found in AGGREGATE.finditer(text):
        depth = 0
        for at in range(found.end() - 1, len(text)):
            depth += {"{": 1, "}": -1}.get(text[at], 0)
            if depth == 0:
                names.update(re.findall(r"^\s*(\w+)\s*;", text[at + 1:at + 200])[:1])
                break
    return names


def unpadded_types(root):
    """(held, asserted, uncovered): the types defined inside an unpadded region, the ASSERTED types a "compared whole"
    _Static_assert of their size holds, and the problems of held types: a union no "covers it" _Static_assert names,
    or a member struct the engine defines that is not held wherever its holder is."""
    held, held_everywhere, asserted, bodies, covered, union_types, defined = set(), set(), set(), {}, set(), set(), set()
    for path in sources(root):
        raw = path.read_text(errors="replace")
        text = blank(raw)
        defined.update(aggregates(text))
        union_types.update(re.findall(r"typedef\s+union\s*\{[^}]*\}\s*(\w+)\s*;", text))
        for found in re.finditer(r"_Static_assert\s*\(([^;]*);", raw):
            if COVERS in found.group(1):
                covered.update(re.findall(r"\w+", found.group(1)))
        for name in ASSERTED:
            if re.search(rf"_Static_assert\s*\(\s*sizeof\s*\(\s*{name}\s*\)\s*==[^;]*compared whole", raw):
                asserted.add(name)
        lines = [line for line in text.splitlines() if not re.match(r"\s*#\s*define\b", line)]
        inside, everywhere, body = False, False, []
        for line in lines:
            begin = BEGIN.search(line)
            if begin:
                inside, everywhere, body = True, not begin.group(1), []
            elif END.search(line):
                inside = False
            elif inside:
                body.append(line)
                for name in TYPE_END.findall(line) + re.findall(r"\bstruct\s+(\w+)\s*\{", line):
                    held.add(name)
                    if everywhere:
                        held_everywhere.add(name)
                    bodies[name] = "\n".join(body)
                if TYPE_END.search(line):
                    body = []
    uncovered = set()
    for name, body in bodies.items():
        unions = ([name] if re.search(r"\bunion\b", body) else []) + [kind for kind in union_types if re.search(rf"\b{kind}\b", body)]
        uncovered.update(f"{name} ({union}): a union no _Static_assert \"{COVERS}\" names; an initialiser may leave its bytes unset"
                         for union in unions if union not in covered)
        region = held_everywhere if name in held_everywhere else held
        for member in set(re.findall(r"\b(\w+)\s+[A-Za-z_]", body)) & defined - union_types - {name}:   # by value, not a pointer
            if member not in region and member not in asserted:
                uncovered.add(f"{name} ({member}): a member type held nowhere or on fewer targets than its holder; "
                              "-Wpadded does not look inside it")
    return held, asserted, uncovered


def problems(root):
    found = find_sites(root)
    held, asserted, uncovered = unpadded_types(root)
    by_key = {}
    for key, line, length in found:
        by_key.setdefault(key, []).append((line, length))
    out = []
    for key, sites in sorted(by_key.items()):
        types = SITES.get(key)
        where = ", ".join(f"line {line}" for line, _ in sites)
        if types is None:
            out.append(f"{key} ({where}): compares or hashes an object's bytes; name the type it reads in SITES")
        elif len(types) != len(sites):
            out.append(f"{key} ({where}): {len(sites)} sites, SITES names {len(types)}")
    for key, types in sorted(SITES.items()):
        if key not in by_key:
            out.append(f"{key}: in SITES, but no such site is left; drop the line")
        for name in types:
            if name not in SCALAR and name not in held and name not in asserted:
                why = "has no \"compared whole\" _Static_assert of its size" if name in ASSERTED else "is defined outside LUMILANG_UNPADDED_BEGIN .. _END"
                out.append(f"{key}: {name} {why}, so padding may sit in the bytes it compares")
    out.extend(sorted(uncovered))
    return out


def check(_args):
    found = problems(ROOT)
    for line in found:
        print(f"paddingcheck: {line}")
    print(f"paddingcheck: {'FAIL' if found else 'ok'}, {len(SITES)} functions")
    return 1 if found else 0


def list_sites(_args):
    for key, line, length in find_sites(ROOT):
        print(f"{key}:{line}\t{length}")
    return 0


def selftest(_args):
    good = {
        "lumilang/engine/lumilang_internal.h": "#define LUMILANG_UNPADDED_BEGIN x\n#define LUMILANG_UNPADDED_END y\n",
        "lumilang/engine/part.inc": ("LUMILANG_UNPADDED_BEGIN\ntypedef struct { int16_t x, y; } pair_t;\nLUMILANG_UNPADDED_END\n"
                                     "typedef struct { char c; int32_t n; } loose_t;\n"
                                     "#define PAIR_BYTES sizeof(pair_t)\n"
                                     "static bool same(const pair_t *a, const pair_t *b)\n{\n"
                                     "    return !memcmp(a, b, PAIR_BYTES) && !memcmp(\"ab\", \"ab\", 2);\n}\n"),
    }
    cases = [
        ("a listed site of an unpadded type", {}, {"part.inc same": ("pair_t",)}, []),
        ("a site SITES does not name", {}, {}, ["name the type"]),
        ("a type outside the region", {}, {"part.inc same": ("loose_t",)}, ["outside"]),
        ("a site gone", {}, {"part.inc same": ("pair_t",), "part.inc gone": ("char",)}, ["no such site"]),
        ("a second site in the function", {"lumilang/engine/part.inc": good["lumilang/engine/part.inc"].replace(
            "&& !memcmp(\"ab\"", "&& !memcmp(a, b, sizeof *a) && !memcmp(\"ab\"")}, {"part.inc same": ("pair_t",)}, ["2 sites"]),
        ("a comment that reads like a site", {"lumilang/engine/note.inc": "/* memcmp(a, b, sizeof a) */\n"},
         {"part.inc same": ("pair_t",)}, []),
        ("a site in a macro", {"lumilang/engine/macro.inc": "#define SAME(a, b) \\\n    (!memcmp((a), (b), sizeof *(a)))\n"},
         {"part.inc same": ("pair_t",)}, ["macro.inc SAME"]),
        ("a held union no assert covers", {"lumilang/engine/union.inc": "LUMILANG_UNPADDED_BEGIN\n"
                                           "typedef struct { union { uint8_t c; int32_t n; }; } mixed_t;\nLUMILANG_UNPADDED_END\n"},
         {"part.inc same": ("pair_t",)}, ["mixed_t (mixed_t)"]),
        ("a held union an assert covers", {"lumilang/engine/union.inc": "LUMILANG_UNPADDED_32BIT_BEGIN\n"
                                           "typedef struct { union { int32_t n; uint8_t c; }; } mixed_t;\nLUMILANG_UNPADDED_32BIT_END\n"
                                           "_Static_assert(sizeof(mixed_t) == 4, \"the union's first member covers it\");\n"},
         {"part.inc same": ("pair_t",)}, []),
        ("a held type's member struct held nowhere", {"lumilang/engine/member.inc": "typedef struct { int16_t a; } inner_t;\n"
                                                    "LUMILANG_UNPADDED_BEGIN\ntypedef struct { inner_t in; int16_t b; inner_t *at; } outer_t;\nLUMILANG_UNPADDED_END\n"},
         {"part.inc same": ("pair_t",)}, ["outer_t (inner_t)"]),
        ("a pointer to a struct held nowhere", {"lumilang/engine/member.inc": "typedef struct { int16_t a; } inner_t;\n"
                                                "LUMILANG_UNPADDED_BEGIN\ntypedef struct { inner_t *at; } outer_t;\nLUMILANG_UNPADDED_END\n"},
         {"part.inc same": ("pair_t",)}, []),
        ("a member struct held on 32-bit targets only", {"lumilang/engine/member.inc": "LUMILANG_UNPADDED_32BIT_BEGIN\n"
                                                         "typedef struct { int16_t a; } inner_t;\nLUMILANG_UNPADDED_32BIT_END\n"
                                                         "LUMILANG_UNPADDED_BEGIN\ntypedef struct { inner_t in; int16_t b; } outer_t;\nLUMILANG_UNPADDED_END\n"},
         {"part.inc same": ("pair_t",)}, ["outer_t (inner_t)"]),
        ("a held member struct", {"lumilang/engine/member.inc": "LUMILANG_UNPADDED_BEGIN\ntypedef struct { int16_t a; } inner_t;\n"
                                  "typedef struct { inner_t in; int16_t b; } outer_t;\nLUMILANG_UNPADDED_END\n"},
         {"part.inc same": ("pair_t",)}, []),
        ("an asserted type held by another assert", {"lumilang/engine/size.inc": "_Static_assert(sizeof(lv_area_t) == 16, \"compact\");\n"},
         {"part.inc same": ("pair_t", "lv_area_t")}, ["compared whole"]),
    ]
    global SITES
    saved, failed = SITES, 0
    try:
        for name, extra, sites, expect in cases:
            with tempfile.TemporaryDirectory() as scratch:
                root = Path(scratch)
                for relative, text in {**good, **extra}.items():
                    (root / relative).parent.mkdir(parents=True, exist_ok=True)
                    (root / relative).write_text(text)
                SITES = sites
                got = problems(root)
            ok = all(any(wanted in line for line in got) for wanted in expect) and (bool(got) == bool(expect))
            failed += not ok
            print(f"{'ok  ' if ok else 'FAIL'} {name}: {got or 'clean'}")
    finally:
        SITES = saved
    return 1 if failed else 0


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = parser.add_subparsers(dest="command", required=True)
    sub.add_parser("check").set_defaults(run=check)
    sub.add_parser("list").set_defaults(run=list_sites)
    sub.add_parser("selftest").set_defaults(run=selftest)
    args = parser.parse_args()
    return args.run(args)


if __name__ == "__main__":
    sys.exit(main())
