#!/usr/bin/env python3
# @req FMT-8
# @req FMT-9
"""The panel's firmware is held to the theme contract it publishes (#1440).

lumilang-tools/packages/lumilangcheck/theme-contract.json says which theme tokens a
document may name on this panel, their type and default. This checks that the
firmware provides exactly those: theme.json's token list, the reference theme's
derived defaults, the font faces and their ladder, the tokens the renderer
paints by itself (lumilang_token("...") literals and token_by_id(LUMIVV_...) ids), every literal in panel/ and plugin/, and
manifest.example.json. `write` regenerates SPEC.md's token table from it.

    python3 lumilang/theme_contract.py check
    python3 lumilang/theme_contract.py write
"""

from pathlib import Path
import json
import re
import sys

import theme as T

# Hazard: a module imported beside a test resolves through the lumilang link, so the firmware root is found by walking up.
ROOT = next((p for p in Path(T.__file__).resolve().parents if (p / "plugin" / "host").is_dir()), Path(T.__file__).resolve().parents[1])
CONTRACT = ROOT / "lumilang-tools" / "packages" / "lumilangcheck" / "theme-contract.json"
SPEC = ROOT / "lumilang" / "SPEC.md"
MAIN = ROOT / "lumilang" / "engine"
BEGIN, END = "<!-- theme-contract:begin -->", "<!-- theme-contract:end -->"
# A literal that is no token draws `fg`; this list may only shrink. Each names its fix.
NOT_TOKENS = {}
LITERAL = re.compile(r'lumilang_token\("([^"]*)"\)')
TOKEN_FUNCTION = re.compile(r"static int \w*token\w*\(.*?\n}\n", re.S)   # key_token(): a function that answers a token id


def token_ids(text):
    """The tokens a renderer part names by vocabulary id: every LUMIVV_ in a token_by_id(...) call and in a function returning one."""
    spans = []
    for call in re.finditer(r"token_by_id\(", text):
        depth, end = 1, call.end()
        while depth:
            depth += (text[end] == "(") - (text[end] == ")")
            end += 1
        spans.append(text[call.end():end])
    spans += [function.group(0) for function in TOKEN_FUNCTION.finditer(text)]
    return {word.lower().replace("_", "-") for span in spans for word in re.findall(r"LUMIVV_([A-Z0-9_]+)", span)}


def of_type(c, t):
    return [k for k, v in c["tokens"].items() if v["type"] == t]


def table(c):
    rows = ["| token | type | kind | default | |", "|---|---|---|---|---|"]
    for k, v in c["tokens"].items():
        dflt = v.get("default") or f'{v["default_px"]} px'
        notes = ", ".join(n for n in ("text", "firmware") if v.get(n))
        rows.append(f"| `{k}` | {v['type']} | {v['kind']} | `{dflt}` | {notes} |")
    head = f"_{c['name']} v{c['version']}, generated from theme-contract.json by `python3 lumilang/theme_contract.py write`._"
    return "\n".join([BEGIN, head, "", *rows, END])


def spec_with(c):
    s = SPEC.read_text()
    a, b = s.index(BEGIN), s.index(END) + len(END)
    return s[:a] + table(c) + s[b:]


def colour_problems(c):
    colours = of_type(c, "color")
    if colours != T.DATA["tokens"]:
        yield f"theme.json's tokens {T.DATA['tokens']} are not the contract's colours {colours}"
    d = T.DATA["default"]
    derived = {k: T.hexs(v) for k, v in T.derive(d["direction"], "", d["mode"], d["display"])[0].items()}
    for k in colours:
        if derived.get(k) != c["tokens"][k]["default"]:
            yield f"'{k}': the contract's default {c['tokens'][k]['default']} is not the derived {derived.get(k)}"


def font_problems(c):
    fonts = of_type(c, "font")
    faces = {name.replace("_", "-"): px for name, px in re.findall(r"#define lumilang_([a-z_]+)_(\d+) ", (MAIN.parent / "include" / "lumilang_fonts.h").read_text())}
    if sorted(faces) != sorted(fonts):
        yield f"lumilang_fonts.h's faces {sorted(faces)} are not the contract's fonts {sorted(fonts)}"
    for k in set(fonts) & set(faces):
        if int(faces[k]) != c["tokens"][k]["default_px"]:
            yield f"'{k}': lumilang_fonts.h draws {faces[k]} px, the contract says {c['tokens'][k]['default_px']}"
    ladder = re.search(r"ROLE_LADDER_V\[\] = \{([^}]*)\}", (MAIN / "lumilang_theme.inc").read_text()).group(1)
    rungs = [word.lower().replace("_", "-") for word in re.findall(r"LUMIVV_([A-Z_]+)", ladder)]
    if rungs != sorted((k for k in fonts if "ladder" in c["tokens"][k]), key=lambda k: c["tokens"][k]["ladder"]):
        yield f"lumilang_theme.inc's ROLE_LADDER_V {rungs} is not the contract's ladder"


def renderer_tokens():
    """The tokens the renderer paints by itself: lumilang_token("...") literals and token_by_id(LUMIVV_...) ids."""
    texts = [part.read_text() for part in [MAIN / "lumilang.c", *MAIN.glob("lumilang_*.inc")]]
    return {name for text in texts for name in LITERAL.findall(text) + sorted(token_ids(text))}


def literal_problems(c):
    renderer = renderer_tokens()
    painted = {k for k in of_type(c, "color") if c["tokens"][k].get("firmware")}
    if renderer != painted:
        yield f"the renderer paints {sorted(renderer)} itself, the contract marks {sorted(painted)} `firmware`"
    seen = set()
    sources = [*ROOT.joinpath("panel").rglob("*.c"), *ROOT.joinpath("panel").rglob("*.inc"), *ROOT.joinpath("plugin").rglob("*.c")]
    for f in sorted(p for p in sources if not {"test", "generated"} & set(p.parts)):
        stray = [n for n in LITERAL.findall(f.read_text(errors="replace")) if n not in c["tokens"] and n[:1] != "#"]
        seen.update(stray)
        yield from (f"{f.relative_to(ROOT)}: lumilang_token(\"{n}\") is no token of {c['name']}" for n in stray if n not in NOT_TOKENS)
    for gone in sorted(set(NOT_TOKENS) - seen):
        yield f"'{gone}' is fixed: drop it from NOT_TOKENS"


def problems(c):
    h = (MAIN.parent / "include" / "lumilang_theme.h").read_text()
    said = re.search(r'LUMILANG_THEME_CONTRACT "([^"]*)"', h), re.search(r"LUMILANG_THEME_CONTRACT_VERSION (\d+)", h)
    if not all(said) or (said[0][1], int(said[1][1])) != (c["name"], c["version"]):
        yield f"lumilang_theme.h's LUMILANG_THEME_CONTRACT/_VERSION are not {c['name']} v{c['version']}"
    yield from colour_problems(c)
    yield from font_problems(c)
    yield from literal_problems(c)
    man = json.loads((ROOT / "lumilang" / "manifest.example.json").read_text())
    if man.get("tokens") != of_type(c, "color") or man.get("fonts") != of_type(c, "font"):
        yield "manifest.example.json's tokens and fonts are not the contract's"
    if SPEC.read_text() != spec_with(c):
        yield "SPEC.md's token table is stale: python3 lumilang/theme_contract.py write"


def write(c):
    SPEC.write_text(spec_with(c))
    return 0


def check(c):
    bad = [f"FAIL {p}" for p in problems(c)]
    status, verdict = (1, "FAIL") if bad else (0, "ok")
    print("\n".join([*bad, f"theme_contract: {verdict} ({c['name']} v{c['version']}, {len(c['tokens'])} tokens)"]))
    return status


COMMANDS = {"check": check, "write": write}
if __name__ == "__main__":
    run = COMMANDS.get((sys.argv[1:] or [""])[0])
    raise SystemExit(run(json.loads(CONTRACT.read_text())) if run else __doc__.strip())
