#!/usr/bin/env python3
"""The malformed-input classes a panel must refuse or hold, never crash on, written as regress/M-*.doc.json. @req SEC-7

    python3 lumilang/fuzz/malformed.py            write them (and their states) into lumilang/fuzz/regress/
    python3 lumilang/fuzz/malformed.py --check    fail when a written case differs from what this writes

Bytes no JSON writer makes are the point: invalid, overlong, surrogate and truncated UTF-8, lone escapes and control
bytes, a BOM, NaN and Infinity, a cut or doubled document, numbers past every range, JSON past LUMINODE_MAX_DEPTH,
LUMINODE_MAX_NODES and LUMINODE_MAX_POOL, expressions past lumilangcheck's 200 characters and the compiler's LUMIEXPR_MAX_INSTR,
LUMIEXPR_MAX_NAMES and LUMIEXPR_MAX_DEPTH, `repeat` counts past LUMILANG_REPEAT_MAX_COUNT and of every wrong type, an `each`
past each_max, and states that are not JSON or nest too deep; and valid documents at the edge of a board's budget
whose draw needs more pool than the build. test_regress.py draws each on every board in
boards/*.yml; a case passes when it is refused or drawn, with no sanitizer report, assert or hang.
"""
import argparse
import json
import sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).absolute().parents[2] / "tools"))
from lumilangvalues import calc, read  # noqa: E402

OUT = Path(__file__).absolute().parent / "regress"
BOX = b'{"lumilang":1,"id":"t","root":{"type":"box","width":"fill","height":"fill","children":['


def doc(children):
    return {"lumilang": 1, "id": "t", "root": {"type": "box", "width": "fill", "height": "fill", "children": children}}


def text(raw):
    """A label whose text is `raw`, written between the quotes as it is."""
    return BOX + b'{"type":"label","text":"' + raw + b'"}]}}'


def numbers(literal):
    """Every numeric property a box, repeat, arc, scale, polygon and line read, set to `literal`."""
    return (BOX + b'{"type":"box","width":%s,"height":%s,"padding":%s,"gap":%s,"border-radius":%s,"border-width":%s,'
            b'"at":[%s,%s]},{"type":"repeat","count":%s,"children":[{"type":"label","text":"r"}]},'
            b'{"type":"arc","width":"20mm","height":"20mm","value":%s,"min":%s,"max":%s,'
            b'"style":{"from":%s,"to":%s,"arc-width":%s}},'
            b'{"type":"scale","width":"20mm","height":"20mm","min":%s,"max":%s,"scale-ticks":%s,"scale-major-every":%s},'
            b'{"type":"shapes","width":"30mm","height":"30mm","children":'
            b'[{"type":"polygon","points":[[0,0],[%s,%s],[100,0]],"rotate":%s}]},'
            b'{"type":"line","width":"20mm","height":"5mm","points":[[0,0],[%s,%s]]}]}}') % ((literal,) * 24)


def expression(source):
    """`source` in a brace as written: calc() would tidy away the spaces, the cut and the letters the case is about."""
    return json.dumps(doc([{"type": "box", "height": "10mm", "width": "{%s}" % source}]), ensure_ascii=False).encode()


def repeat(count):
    return BOX + b'{"type":"repeat","count":%s,"children":[{"type":"box","width":"5mm","height":"5mm"}]}]}}' % count


def bound(*children):
    return json.dumps(doc(list(children))).encode()


def cases():
    """{name: (document bytes, state bytes or None)}."""
    found = {
        # Strings: luminode refuses each at parse (SEC-7), whatever the board.
        "utf8-ff": text(b"ok \xff ok"),
        "utf8-overlong": text(b"\xc0\xaf\xe0\x80\xaf"),
        "utf8-surrogate": text(b"\xed\xa0\x80"),
        "utf8-past-10ffff": text(b"\xf4\x90\x80\x80"),
        "utf8-cut-at-quote": text(b"abc\xf0\x9f"),
        "utf8-lone-continuation": text(b"\x80\x80\x80"),
        "utf8-in-key": b'{"lumilang":1,"id":"t","root":{"type":"box","\xff\xfe":1}}',
        "utf8-in-id": b'{"lumilang":1,"id":"t\xc3","root":{"type":"box"}}',
        "escape-lone-high": text(b"\\ud800"),
        "escape-lone-low": text(b"\\udc00x"),
        "escape-nul": text(b"a\\u0000b"),
        "escape-cut": text(b"\\u12"),
        "control-byte": text(b"a\x01b"),
        # Documents that are not one JSON object.
        "bom": b"\xef\xbb\xbf" + bound(),
        "cut": bound({"type": "label", "text": "x" * 50})[:60],
        "trailing-bytes": bound() + b"}}]]garbage",
        "two-documents": bound() * 2,
        "empty": b"",
        "null": b"null",
        "array-root": b"[1,2,3]",
        "root-a-string": b'{"lumilang":1,"id":"t","root":"box"}',
        "lumilang-2": json.dumps({**doc([]), "lumilang": 2}).encode(),
        "nan-literal": b'{"lumilang":1,"id":"t","root":{"type":"box","width":NaN}}',
        "infinity-literal": b'{"lumilang":1,"id":"t","root":{"type":"box","width":Infinity}}',
        # Expressions past lumilangcheck's 200 characters and the compiler's bounds.
        "expr-201": expression("1" + "+0" * 100),
        "expr-4k-spaces": expression(" " * 4000 + "1"),
        "expr-16k": expression("+".join(["1"] * 8000)),
        "expr-parens-2000": expression("(" * 2000 + "1" + ")" * 2000),
        "expr-unterminated": expression("((1+"),
        "expr-garbage": expression("$$ ?? :: @@ ## 1..2 1e999e9 0x"),
        "expr-names-64": expression("+".join(f"k{index}" for index in range(64))),
        "expr-name-500": expression("a" * 500 + " + 1"),
        "expr-unicode-names": expression("é + ü"),
        "expr-zero-divisors": expression("1 / 0 + 1 % 0 + -1 % 0 + 0 / 0"),
        "expr-ternary-300": expression("1 ? " * 300 + "1" + " : 0" * 300),
        # Sizes past the parser's and the renderer's bounds.
        "json-depth-33": b'{"lumilang":1,"id":"t","root":{"type":"box","x":' + b"[" * 33 + b"]" * 33 + b"}}",
        "json-depth-500": b'{"lumilang":1,"id":"t","root":{"type":"box","x":' + b'{"a":' * 500 + b"1" + b"}" * 500 + b"}}",
        "nodes-70k": b'{"lumilang":1,"id":"t","root":{"type":"box","x":[' + b",".join([b"0"] * 70000) + b"]}}",
        "string-70k": text(b"A" * 70000),
        "key-70k": b'{"lumilang":1,"id":"t","root":{"type":"box","' + b"k" * 70000 + b'":1}}',
        "id-5000": json.dumps({**doc([]), "id": "x" * 5000}).encode(),
        "children-an-object": b'{"lumilang":1,"id":"t","root":{"type":"box","children":{"type":"box"}}}',
        "children-400": bound(*[{"type": "box", "width": "1mm", "height": "1mm"}] * 400),
        "classes-500": json.dumps({**doc([{"type": "box", "class": [f"c{index}" for index in range(500)]}]),
                                   "classes": {f"c{index}": {"padding": index} for index in range(500)}}).encode(),
        "when-500": bound({"type": "box", "style": {"width": "5mm",
                                                    "when": {f"k{index}": {"width": f"{index % 9}mm"} for index in range(500)}}}),
        "duplicate-keys-1000": (b'{"lumilang":1,"id":"t","root":{"type":"box",'
                                + b",".join(b'"width":"%dmm"' % index for index in range(1000)) + b"}}"),
    }
    found = {name: (document, None) for name, document in found.items()}
    for name, literal in (("1e999", b"1e999"), ("-1e999", b"-1e999"), ("1e-999", b"1e-999"), ("200-digits", b"1" + b"0" * 200),
                    ("int-max-plus-1", b"2147483648"), ("int-min-minus-1", b"-2147483649"), ("u32-max-plus-1", b"4294967296"),
                    ("2e19", b"20000000000000000000"), ("minus-zero", b"-0.0")):
        found[f"number-{name}"] = (numbers(literal), None)
    for name, literal in (("256", b"256"), ("1e9", b"1000000000"), ("-1", b"-1"), ("1.5", b"1.5"), ("string", b'"16"'),
                    ("null", b"null"), ("true", b"true"), ("array", b"[16]"), ("object", b"{}")):
        found[f"repeat-count-{name}"] = (repeat(literal), None)
    each = bound({"type": "repeat", "each": {"$": "items"}, "children": [{"type": "label", "text": read(".n")}]})
    found["repeat-each-1000"] = (each, json.dumps({"items": [{"n": index} for index in range(1000)]}).encode())
    reads = bound({"type": "label", "text": read("a")})
    found["state-depth-40"] = (reads, b'{"a":' + b"[" * 40 + b"]" * 40 + b"}")
    found["state-utf8"] = (reads, b'{"a":"\xff\xfe"}')
    found["state-1e308"] = (bound({"type": "label", "text": read("a")},
                              {"type": "box", "width": read("a"), "height": calc("a * a")}), b'{"a":1e308}')
    # Valid documents lumilangcheck accepts at the edge of a board's budget, whose round boxes' draw outgrew the fixed
    # pool reserve and halted the board in LV_ASSERT_MALLOC (#3358): one circle or sixteen at 90% of the board's short
    # side, and N small boxes.
    for board, side, rings, boxes in (("m5stack-tab5", 56, 1, 200), ("m5stack-tab5", 56, 16, 150), ("esp32-4848s040c", 64, 1, 198),
                              ("esp32-4848s040c", 64, 16, 165), ("esp32-2424s012", 28, 16, 75), ("dis03024h", 32, 1, 51),
                              ("dis03024h", 32, 16, 36)):
        found[f"draw-masks-{board}-{rings}x{side}mm-{boxes}"] = (json.dumps(circles(side, rings, boxes)).encode(), None)
    return {f"M-{name}": case for name, case in found.items()}


def circles(side, rings, boxes):
    """`rings` round boxes inside one another in a `side` mm shapes group, and `boxes` 2 mm boxes beside it."""
    rings = [{"type": "box", "width": f"{100 - index * 3}%", "height": f"{100 - index * 3}%",
              "style": {"border-radius": 256, "background-color": "#808080", "border-width": 2}} for index in range(rings)]
    return {"lumilang": 1, "id": "t", "root": {"type": "row", "width": "fill", "height": "fill", "children": [
        {"type": "shapes", "width": f"{side}mm", "height": f"{side}mm", "children": rings},
        {"type": "row", "wrap": True, "width": "fill", "children": [{"type": "box", "width": "2mm", "height": "2mm"}] * boxes}]}}


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--check", action="store_true", help="fail when a case differs from what this writes, or an M-* file is no case")
    check = parser.parse_args().check
    wrong = []
    written = set()
    for name, (document, state) in cases().items():
        for path, data in ((OUT / f"{name}.doc.json", document), (OUT / f"{name}.state.json", state)):
            if data is None:
                continue
            written.add(path.name)
            if check:
                if not path.exists() or path.read_bytes() != data:
                    wrong.append(path.name)
            else:
                path.write_bytes(data)
    stray = sorted(path.name for path in OUT.glob("M-*.json") if path.name not in written)
    if wrong or stray:
        print("malformed: not what this writes - run python3 lumilang/fuzz/malformed.py: " + ", ".join(wrong)
              + "".join(f"\nmalformed: {name} is no case of this file: remove it" for name in stray))
        return 1
    print(f"malformed: {len(cases())} cases {'match' if check else 'written'} in {OUT.relative_to(OUT.parents[2])}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
