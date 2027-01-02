#!/usr/bin/env python3
# @req UI-11
# @req UI-14
"""
Every codepoint a document draws must exist in the face its role resolves to,
and every generated face draws its ten digits at one advance.

The render checks prove determinism and grade tree dumps. A dump records that a
label exists, carries font role `label`, and has text U+F015. It cannot record
that hearth_label_14 has no glyph at 0xF015, so LVGL drew a hollow box. Tofu is
byte-identical between runs, so it passes uicheck and it passes the determinism
check, and it reached a person's board as "the icons are just rectangles".

This closes that gap, and it needs neither a board nor a render. Both halves are
in the tree and both are exact:

  * the faces      lumilang/engine/theme/*.c are lv_font_conv output, and their
                   `lv_font_fmt_txt_cmap_t` tables say precisely which
                   codepoints they carry. Parsed, not assumed - the generator
                   line at the top of the file is a comment and comments drift.
  * the documents   lumilang documents (and the state an example commits beside
                   one), the OS screens' documents built as C string
                   literals in panel/main, and every plugin manifest's `icon`.

...joined by the renderer's own role table, read out of lumilang.c's font_role_table() so
this cannot drift from what the panel actually does.

    python3 lumilang/glyphcheck.py            # every document in the tree
    python3 lumilang/glyphcheck.py --list     # what each face carries
"""

import json
import os
import re
import sys
from pathlib import Path

ROOT = Path(__file__).absolute().parent.parent
PANEL_MAIN = ROOT / "panel" / "main"
ENGINE = ROOT / "lumilang" / "engine"
THEME = ENGINE / "theme"
PLUGINS = ROOT / "plugin" / "plugins"


class Refused(Exception):
    """The check could not be performed. Never a pass."""


# ---------------------------------------------------------------- the faces

# lv_font_conv writes one of four cmap forms. TINY means the glyph ids run
# consecutively from glyph_id_start; FULL carries an offset list. For the
# codepoints the pairs behave identically: FORMAT0 is a contiguous run from
# range_start, SPARSE is range_start plus each entry of unicode_list. Advances
# are read through TINY's glyph ids only.
_CMAP_ENTRY = re.compile(
    r"\.range_start\s*=\s*(\d+)\s*,\s*"
    r"\.range_length\s*=\s*(\d+)\s*,\s*"
    r"\.glyph_id_start\s*=\s*(\d+)\s*,\s*"
    r"\.unicode_list\s*=\s*(NULL|[A-Za-z_][A-Za-z0-9_]*)\s*,\s*"
    r"\.glyph_id_ofs_list\s*=\s*(?:NULL|[A-Za-z_][A-Za-z0-9_]*)\s*,\s*"
    r"\.list_length\s*=\s*(\d+)\s*,\s*"
    r"\.type\s*=\s*LV_FONT_FMT_TXT_CMAP_(\w+)",
    re.S,
)

_UNI_LIST = re.compile(
    r"(?:static\s+)?const\s+uint16_t\s+([A-Za-z_][A-Za-z0-9_]*)\s*\[\s*\]\s*=\s*\{(.*?)\}\s*;",
    re.S,
)

# `const lv_font_t hearth_label_14 = {` - the name the linker and font_role_table() use.
_FONT_SYM = re.compile(r"\b(?:const\s+)?lv_font_t\s+([A-Za-z_][A-Za-z0-9_]*)\s*=\s*\{")


def strip_c_comments(src):
    """Comments only. String literals are preserved intact, because the
    documents this file also has to read live inside them."""
    out = []
    i, n = 0, len(src)
    while i < n:
        c = src[i]
        if c == '"':
            j = i + 1
            while j < n:
                if src[j] == "\\":
                    j += 2
                    continue
                if src[j] == '"':
                    break
                j += 1
            out.append(src[i:j + 1])
            i = j + 1
        elif c == "'":
            j = i + 1
            while j < n:
                if src[j] == "\\":
                    j += 2
                    continue
                if src[j] == "'":
                    break
                j += 1
            out.append(src[i:j + 1])
            i = j + 1
        elif src.startswith("/*", i):
            j = src.find("*/", i + 2)
            j = n if j < 0 else j + 2
            out.append("\n" * src.count("\n", i, j) or " " * (j - i))
            i = j
        elif src.startswith("//", i):
            j = src.find("\n", i)
            i = n if j < 0 else j
        else:
            out.append(c)
            i += 1
    return "".join(out)


_ADV_W = re.compile(r"\.adv_w\s*=\s*(\d+)")


def _cmap_offsets(path, rl, ulist, llen, kind, lists):
    """One cmap entry's codepoints, as offsets from its range_start."""
    if kind.startswith("FORMAT0"):
        return range(rl)
    if not kind.startswith("SPARSE"):
        raise Refused(f"{path.name}: unknown cmap type {kind}")
    if ulist == "NULL":
        raise Refused(f"{path.name}: a SPARSE cmap with no unicode_list")
    got = lists.get(ulist)
    if got is None:
        raise Refused(f"{path.name}: cmap names {ulist}, which is not in the file")
    if len(got) != llen:
        raise Refused(f"{path.name}: {ulist} has {len(got)} entries, "
                      f"cmap says list_length {llen}")
    return got


def codepoint_lists(src):
    """{name: codepoints} of every uint16_t unicode list in a comment-free lv_font_conv source."""
    found = {}
    for name, body in _UNI_LIST.findall(src):
        found[name] = [int(value, 0) for value in (item.strip() for item in body.replace("\n", " ").split(",")) if value]
    return found


def parse_font(path):
    """(symbol, {codepoint: advance or None}, line_height) from one lv_font_conv .c file."""
    src = strip_c_comments(path.read_text(errors="replace"))

    lists = codepoint_lists(src)
    for entry in _CMAP_ENTRY.findall(src):
        if entry[3] != "NULL" and entry[3] not in lists:   # icons_fill_24.c names icons_regular_24.c's list
            for sibling in sorted(path.parent.glob("icons_*.c")):
                lists.update(codepoint_lists(strip_c_comments(sibling.read_text(errors="replace"))))

    adv = [int(a) for a in _ADV_W.findall(src)]
    cps = {}
    seen = 0
    for rs, rl, gid, ulist, llen, kind in _CMAP_ENTRY.findall(src):
        seen += 1
        rs, rl, gid, llen = int(rs), int(rl), int(gid), int(llen)
        tiny = kind.endswith("TINY")
        for k, off in enumerate(_cmap_offsets(path, rl, ulist, llen, kind, lists)):
            cps[rs + off] = adv[gid + k] if tiny and gid + k < len(adv) else None
    if not seen:
        raise Refused(f"{path.name}: no lv_font_fmt_txt_cmap_t entries - "
                      f"this parser no longer understands lv_font_conv's output")

    syms = _FONT_SYM.findall(src)
    if not syms:
        raise Refused(f"{path.name}: no lv_font_t definition found")
    # The file guards LVGL 8 and 9 forms of the same symbol; they are one font.
    sym = syms[0]
    if any(s != sym for s in syms):
        raise Refused(f"{path.name}: more than one lv_font_t: {sorted(set(syms))}")

    m = re.search(r"\.line_height\s*=\s*(\d+)", src)
    return sym, cps, int(m.group(1)) if m else 0


def load_faces(wanted):
    """Every face this build compiles, by its linker symbol.

    lumilang/engine/sources.cmake is the list, because that is what decides what is
    in the image; a .c in theme/ that nobody compiles is not a face you can draw
    with, and one compiled from elsewhere still is.
    """
    cml = (ENGINE / "sources.cmake").read_text()
    names = re.findall(r'"(theme/[A-Za-z0-9_]+\.c)"', cml)
    faces = {}
    for rel in names:
        p = ENGINE / rel
        if not p.exists():
            raise Refused(f"sources.cmake compiles {rel}, which is not in the tree")
        try:
            sym, cps, lh = parse_font(p)
        except Refused:
            continue                      # theme/lumilang_theme.c is not a face
        faces[sym] = {"cps": cps, "line_height": lh, "path": p, "generated": True}

    # The built-in faces are compiled by LVGL itself when sdkconfig asks for
    # them, so they are as real as the generated ones and a fallback may name
    # them. Same parser: they are lv_font_conv output too. Only the ones the
    # chain actually names are read - sdkconfig enables four sizes, the chain
    # uses one, and parsing the other three is most of this check's runtime.
    enabled = set()
    for name in ("sdkconfig.defaults", "sdkconfig.qemu"):
        cfg = ROOT / "panel" / name
        if cfg.exists():
            enabled.update("lv_font_montserrat_" + n for n in
                           re.findall(r"^CONFIG_LV_FONT_MONTSERRAT_(\d+)=y",
                                      cfg.read_text(), re.M))
    for sym in sorted(wanted):
        if sym in faces or not sym.startswith("lv_font_"):
            continue
        if sym not in enabled:
            raise Refused("the fallback chain names " + sym + ", which no "
                          "sdkconfig enables - the image would not link")
        fp = lvgl_font_path(sym + ".c")
        if fp is None:
            raise Refused(sym + " is named by the fallback chain and its source "
                          "is not reachable, so this check cannot say what it carries")
        s2, cps, lh = parse_font(fp)
        faces[s2] = {"cps": cps, "line_height": lh, "path": fp, "generated": False}
    return faces


def lvgl_font_path(name):
    """LVGL's own font sources, wherever this environment keeps them."""
    roots = []
    if os.environ.get("LVGL_DIR"):
        roots.append(Path(os.environ["LVGL_DIR"]))
    roots += [ROOT / "panel" / "managed_components", Path("/opt/tinylab/lvgl")]
    for r in roots:
        if not r.exists():
            continue
        p = r / "src" / "font" / name
        if p.exists():
            return p
        hit = next(iter(sorted(r.rglob(f"src/font/{name}"))), None)
        if hit:
            return hit
    return None


# ------------------------------------------------------- the renderer's roles

_ROLE_CASE = re.compile(r'case\s+LUMIVV_([A-Z_]+)\s*:')


def load_roles():
    """role -> face symbol, read out of the renderer's font_role_table().

    Reversing this by hand into a table here is the mistake that makes a check
    pass while the panel draws something else, so it is read from the function
    that decides it. The default arm is a role too - documents that name no font
    get it - and it is recorded under the empty name.
    """
    # lumilang.c is an amalgamation, so the whole unit is read. This check fails
    # CLOSED when it cannot find the function.
    src = strip_c_comments("\n".join(
        p.read_text() for p in [ENGINE / "lumilang.c"]
        + sorted(ENGINE.glob("lumilang_*.inc"))))
    match = re.search(r"static\s+const\s+lv_font_t\s*\*font_role_table\(int\s+word\)\s*\{(.*?)\n\}",
                  src, re.S)
    if not match:
        raise Refused("lumilang.c: font_role_table() is not where this check expects it; "
                      "the role table cannot be read and nothing can be graded")
    roles, pending = {}, []
    for line in match.group(1).splitlines():
        pending += [n.lower() for n in _ROLE_CASE.findall(line)]
        ret = re.search(r"return\s+&([A-Za-z_][A-Za-z0-9_]*)\s*;", line)
        if not ret:
            continue
        for n in pending or ([""] if "default" in line else []):
            roles[n] = ret.group(1)
        pending = []
    if "" not in roles:
        raise Refused("lumilang.c: font_role_table() has no default arm this check can find")
    return roles


def chain_rows():
    """LUMILANG_FALLBACK(role, base, behind), as written in lumilang_fonts.c."""
    src_path = THEME / "lumilang_fonts.c"
    if not src_path.exists():
        raise Refused("lumilang/engine/theme/lumilang_fonts.c is missing: the fallback "
                      "chain cannot be read, and without it this check would "
                      "grade every role against a face LVGL may not stop at")
    src = strip_c_comments(src_path.read_text())
    rows = re.findall(r"LUMILANG_FALLBACK\(\s*([A-Za-z0-9_]+)\s*,\s*"
                      r"([A-Za-z0-9_]+)\s*,\s*([A-Za-z0-9_]+)\s*\)", src)
    rows = [row for row in rows if row[0] != "role"]      # the #define itself
    if not rows:
        raise Refused("lumilang_fonts.c states no LUMILANG_FALLBACK rows")
    return rows


def chain_symbols():
    """The faces the chain names, so load_faces() reads those and no others."""
    return {n for row in chain_rows() for n in row[1:]}


def check_table_fallback(path, want):
    """The panel draws a generated table itself, so the table must name the fallback its chain row states."""
    table = strip_c_comments(path.read_text(errors="replace")).replace("LUMILANG_SYMBOLS", "&symbols_14").replace("LUMILANG_LETTERS", "&hearth_title_22").replace("&lumilang_", "&hearth_")   # lumilang_symbols.h
    named = re.findall(r"\.fallback\s*=\s*&?([A-Za-z_][A-Za-z0-9_]*)\s*,", table)
    if named != [want]:
        raise Refused(f"{path.name}: lv_font_t.fallback is {named or 'missing'}, lumilang_fonts.c's chain says {want}: "
                      f"write `.fallback = &{want},` after lv_font_conv")
    # A table names an LVGL face only behind LVGL's switch for it and the engine's (lumilang_parts.h), so an image whose
    # LVGL lacks the face compiles and one whose faces never reach it does not link it (UI-208).
    switch = want.replace("lv_font_", "LV_FONT_", 1).upper()
    engine_switch = want.replace("lv_font_", "LUMILANG_FACE_", 1).upper()
    if want.startswith("lv_font_") and not re.search(rf"#if\b.*&&\s*{switch}\s*&&\s*{engine_switch}\b", table):
        raise Refused(f"{path.name}: .fallback = &{want} needs `&& {switch} && {engine_switch}` on its #if line, or "
                      f"lumilang/minimal (MEA-22) links {want} where no face reaches it, or does not compile")


def load_fallbacks(faces):
    """The face a role names -> the concrete faces LVGL will search, in order.

    lv_font_t.fallback is resolved recursively (lv_font.c walks `f = f->fallback`
    until a face has the glyph), so what a role can actually draw is the union
    along its chain. The chain is one table - LUMILANG_FALLBACK(role, base,
    behind) in lumilang/engine/theme/lumilang_fonts.c - and this reads that table rather
    than restating it, because a check that carries its own copy of the thing it
    is checking is a check that can agree with itself while the panel disagrees.
    """
    rows = chain_rows()

    base = {role: table for role, table, _ in rows}
    behind = {role: fallback for role, _, fallback in rows}
    for role, table, fallback in rows:
        if table not in faces:
            raise Refused(f"lumilang_fonts.c: {role} wraps {table}, which this build does "
                          f"not compile")
        if fallback not in faces and fallback not in base:
            raise Refused(f"lumilang_fonts.c: {role} falls back to {fallback}, which is neither "
                          f"a compiled face nor another wrapper - on the panel that "
                          f"is a font pointer into nothing")
        if faces[table].get("generated"):
            check_table_fallback(faces[table]["path"], base.get(fallback, fallback))

    chains = {}
    for w in base:
        chain, seen, cur = [], set(), w
        while cur:
            if cur in seen:
                raise Refused(f"the fallback chain from {w} is a cycle through "
                              f"{cur}; lv_font_get_glyph_dsc walks it until it "
                              f"runs out, and it never would")
            seen.add(cur)
            if cur in base:
                chain.append(base[cur])
                cur = behind[cur]
            else:
                chain.append(cur)
                cur = None
        chains[w] = chain
    # A face named directly by a role, with no wrapper, is its own chain.
    for sym in faces:
        chains.setdefault(sym, [sym])
    return chains


# ------------------------------------------------------------- the documents

# A node's font comes from a *style*, never from the node (apply_style_obj in
# lumilang.c reads "font" off the style object), and LVGL inherits text_font from
# the parent. So the role a string is drawn in is the nearest `font` at or above
# it, and the ground is `body` (the records' tree font). A conditional `class` may take either
# branch at runtime, so both count: a glyph that is only in one branch's face is
# a box the moment the state flips.
def _load(p):
    return json.loads(p.read_text()), p.relative_to(ROOT)


def _fonts(st, base, patched):
    """A style's own font into `base`, each screen-class `when` patch's into `patched`."""
    st = st if isinstance(st, dict) else {}
    base.update(f for f in [st.get("font")] if isinstance(f, str))
    when = st.get("when") if isinstance(st.get("when"), dict) else {}
    patched.update(v["font"] for v in when.values()
                   if isinstance(v, dict) and isinstance(v.get("font"), str))


def _style_fonts(styles, ref, base, patched):
    if isinstance(ref, str):
        _fonts(styles.get(ref), base, patched)
    elif isinstance(ref, list):
        for r in ref:
            _style_fonts(styles, r, base, patched)
    elif isinstance(ref, dict) and "$" in ref:
        for branch in ("then", "else"):
            if branch in ref:
                _style_fonts(styles, ref[branch], base, patched)


def walk_doc(doc, on_text, on_state_role):
    """Every literal string a document draws, with the roles it may be drawn in.

    `on_text(text, roles, where)` for a literal; `on_state_role(key, roles)` for
    text bound to the state, whose value this check cannot see but whose faces
    it can still name.
    """
    styles = doc.get("classes") if isinstance(doc.get("classes"), dict) else {}

    def rec(node, roles, path):
        if not isinstance(node, dict):
            return
        here, here_when, own, own_when = set(), set(), set(), set()
        if "class" in node:
            _style_fonts(styles, node["class"], here, here_when)
        _fonts(node.get("style"), own, own_when)
        # The inline style applies after every class and their patches, so its font beats theirs (UI-52).
        roles = own | own_when if own else (here or roles) | here_when | own_when

        for key in ("text", "label", "title", "reserve"):
            v = node.get(key)
            where = f"{path}.{key}"
            if isinstance(v, str):
                on_text(v, roles, where)
            elif isinstance(v, dict) and "$" in v:
                on_state_role(v["$"], roles)

        kids = node.get("children")
        if isinstance(kids, list):
            for i, k in enumerate(kids):
                rec(k, roles, f"{path}.children[{i}]")

    # The document's ground is `body`, and every node inherits it
    # until a style says otherwise.
    rec(doc.get("root"), {"body"}, "root")


# ------------------------------------- OS screens, built as C string literals

_SYMBOL_DEF = re.compile(r'#define\s+(LV_SYMBOL_[A-Z0-9_]+)\s+"((?:[^"\\]|\\.)*)"')
_LOCAL_DEF = re.compile(r'^\s*#define\s+([A-Z][A-Z0-9_]*)\s+"((?:[^"\\]|\\.)*)"\s*$', re.M)


def c_unescape(s):
    """C string escapes, including the \\xNN bytes LVGL writes its symbols as.
    The result is bytes-then-UTF-8, because "\\xEF\\x80\\x95" is one codepoint
    and decoding it byte by byte would make it three."""
    out = bytearray()
    i, n = 0, len(s)
    while i < n:
        if s[i] != "\\":
            out.extend(s[i].encode())
            i += 1
            continue
        c = s[i + 1]
        if c == "x":
            j = i + 2
            while j < n and j < i + 4 and s[j] in "0123456789abcdefABCDEF":
                j += 1
            out.append(int(s[i + 2:j], 16))
            i = j
        elif c in "01234567":
            j = i + 1
            while j < n and j < i + 4 and s[j] in "01234567":
                j += 1
            out.append(int(s[i + 1:j], 8))
            i = j
        else:
            out.extend({"n": b"\n", "t": b"\t", "r": b"\r", "0": b"\0",
                        "\\": b"\\", '"': b'"', "'": b"'"}.get(c, c.encode()))
            i += 2
    return out.decode("utf-8", errors="replace")


def load_symbols():
    """LV_SYMBOL_* -> the text it expands to, from LVGL's own header."""
    p = lvgl_font_path("../font/lv_symbol_def.h")
    if p is None or not p.exists():
        for r in ([Path(os.environ["LVGL_DIR"])] if os.environ.get("LVGL_DIR") else []) + \
                 [ROOT / "panel" / "managed_components", Path("/opt/tinylab/lvgl")]:
            hit = next(iter(sorted(r.rglob("lv_symbol_def.h"))), None) if r.exists() else None
            if hit:
                p = hit
                break
    if p is None or not p.exists():
        raise Refused("lv_symbol_def.h is not reachable, so LV_SYMBOL_* in the OS "
                      "screens cannot be resolved and this check would be blind to them")
    return {n: c_unescape(v) for n, v in _SYMBOL_DEF.findall(p.read_text())}


_LITERAL = re.compile(r'"((?:[^"\\]|\\.)*)"')
_FMT = re.compile(r"%[-+ #0]*[0-9.*]*(?:hh|h|ll|l|j|z|t|L)?([diouxXeEfgGaAcspn%])")


def c_runs(src, macros):
    """Maximal runs of adjacent string literals, in source order, with macros
    expanded. A run is one C string constant however many lines it was typed
    across, which is how every document in panel/main is written."""
    runs = []
    tokens = re.finditer(r'"(?:[^"\\]|\\.)*"|[A-Za-z_][A-Za-z0-9_]*|\S', src)
    cur, start = None, 0
    for t in tokens:
        text = t.group(0)
        if text.startswith('"'):
            piece = c_unescape(text[1:-1])
        elif text in macros:
            piece = macros[text]
        else:
            if cur is not None:
                runs.append((start, cur))
                cur = None
            continue
        if cur is None:
            cur, start = piece, src.count("\n", 0, t.start()) + 1
        else:
            cur += piece
    if cur is not None:
        runs.append((start, cur))
    return runs


def defmt(s):
    """printf conversions stand in for text this check cannot see. A %s is a
    runtime string and is graded where it is written, not here."""
    return _FMT.sub(lambda m: "%" if m.group(1) == "%" else
                    ("0" if m.group(1) in "diouxX" else "X"), s)


def c_documents(path, macros):
    """The lumilang documents a panel source builds, reconstructed.

    They are string constants - `static const char DOC[] = "{\\"lumilang\\":1..."`
    or a run of snprintf format strings appended in order - so concatenating the
    runs from the one that opens `{"lumilang":` until the braces balance gives back
    the document the renderer will parse. Returns (line, doc) pairs and the runs
    that were not part of any document.
    """
    src = strip_c_comments(path.read_text(errors="replace"))
    runs = c_runs(src, macros)
    docs, loose = [], []
    buf, line, depth, open_ = None, 0, 0, False
    for ln, text in runs:
        if buf is None and not text.lstrip().startswith('{"lumilang"'):
            loose.append((ln, text))
            continue
        if buf is None:
            buf, line, depth, open_ = "", ln, 0, False
        buf += defmt(text)
        for ch in defmt(text):
            if ch == "{":
                depth += 1
                open_ = True
            elif ch == "}":
                depth -= 1
        if open_ and depth <= 0:
            try:
                docs.append((line, json.loads(buf)))
            except json.JSONDecodeError as e:
                raise Refused(f"{path.name}:{line}: this check reconstructed the "
                              f"document from its string literals and could not parse "
                              f"the result ({e}). It cannot grade what it cannot read, "
                              f"so it refuses rather than passing.") from e
            buf = None
    if buf is not None:
        raise Refused(f"{path.name}:{line}: a document literal that never closes")
    return docs, loose


# --------------------------------------------------------------- the check

def os_screen_sources():
    """Every panel source that puts text on the glass.

    Discovered, not listed. A hand-kept list is a list that a new screen is not
    added to, and the failure mode of forgetting is silent - which is the exact
    shape of the bug this file exists to catch. Anything under panel/main or lumilang/engine that
    builds a lumilang document, or that carries a string literal with a codepoint
    outside ASCII in it, is text somebody will see.
    """
    out = []
    # .inc as well as .c: lumilang.c is an amalgamation and the literals its
    # renderer draws - LV_SYMBOL_*, the em dash in "unknown node type" - are in
    # the lumilang_*.inc parts it #includes. On `*.c` alone the count silently fell
    # from 617 codepoints to 579 the day that split landed.
    for p in sorted(list(PANEL_MAIN.glob("*.c")) + list(PANEL_MAIN.glob("*.inc"))
                    + list(ENGINE.glob("*.c")) + list(ENGINE.glob("*.inc"))):
        src = strip_c_comments(p.read_text(errors="replace"))
        if '{\\"lumilang\\"' in src or "LV_SYMBOL_" in src or \
           any(ord(c) > 0x7F for c in "".join(_LITERAL.findall(src))):
            out.append(p)
    if not out:
        raise Refused("no panel source appears to draw any text, which cannot be "
                      "true - this check has lost sight of the OS screens")
    return out


# A screen that picks its faces itself: its runtime strings are graded against the face it
# means them for. font_test.c's comparison line shows the candidate's coverage (UI-96); the
# boxes the other options draw there are what it compares.
OWN_FACE = {"panel/main/font_test.c": "mono_d_body_18"}


class Check:
    def __init__(self):
        # The chain is read first, because it says which of LVGL's own faces are
        # worth parsing at all.
        self.faces = load_faces(chain_symbols())
        self.roles = load_roles()
        self.chains = load_fallbacks(self.faces)
        self.symbols = load_symbols()
        self.bad = []
        self.checked = 0
        # Coverage, not findings: how many OS sources os_screens() actually
        # opened. The codepoint total below is what silently fell 617 -> 579
        # when os_screen_sources() could not see a .inc, and nothing printed
        # said how many files that total came from - so the drop looked like
        # the screens having less text in them. Derived from the same list
        # that is iterated, so it cannot describe a different scan.
        self.os_sources = 0

        for role, face in self.roles.items():
            if face not in self.chains:
                raise Refused(f"font_role_table() returns &{face} for role "
                              f"'{role or '(default)'}', which is neither a compiled "
                              f"face nor a wrapper lumilang_fonts.c gives a chain")

    def face_for(self, role):
        return self.roles.get(role, self.roles[""])

    def reach(self, role):
        """Every codepoint that role can draw, following lv_font_t.fallback."""
        face = self.face_for(role)
        cps = set()
        for f in self.chains[face]:
            cps |= set(self.faces[f]["cps"])
        return cps

    def text(self, s, roles, where, what):
        """One string, and every role it may be drawn in."""
        if not s:
            return
        for role in sorted(roles):
            reachable = self.reach(role)
            face = self.face_for(role)
            for ch in s:
                cp = ord(ch)
                self.checked += 1
                if cp in (0x0A, 0x0D, 0x09):
                    continue
                if cp not in reachable:
                    chain = " -> ".join(self.chains[face])
                    self.bad.append(
                        f"{what}\n"
                        f"      {where}\n"
                        f"      U+{cp:04X} {describe(cp, self.symbols)}\n"
                        f"      role '{role or 'body'}' resolves to {face}"
                        + (f" (fallback {chain})" if len(self.chains[face]) > 1 else "")
                        + f", which has no glyph there.\n"
                        f"      LVGL draws a {self.faces[self.chains[face][0]]['line_height'] // 2} px "
                        f"hollow box (LV_USE_FONT_PLACEHOLDER).")

    def in_face(self, s, face, where, what):
        """One string, drawn in one named face and nothing behind it."""
        for ch in s:
            self.checked += 1
            if ord(ch) not in (0x0A, 0x0D, 0x09) and ord(ch) not in self.faces[face]["cps"]:
                self.bad.append(f"{what}\n      {where}\n      U+{ord(ch):04X} {describe(ord(ch), self.symbols)}\n"
                                f"      {face} has no glyph there; LVGL draws a hollow box.")

    def tabular(self, face):
        """A face whose ten digits do not share one advance: a changing number moves its row. @req UI-11"""
        adv = {self.faces[face]["cps"].get(0x30 + d) for d in range(10)}
        if len(adv) != 1 or None in adv:
            self.bad.append(f"  {self.faces[face]['path'].name}: digits 0-9 advance "
                            f"{sorted(a for a in adv if a is not None)} (1/16 px); a face's digits "
                            f"must be tabular (pyftfeatfreeze -f tnum before lv_font_conv)")

    # -- the three kinds of document ------------------------------------

    def lumilang_documents(self):
        docs = sorted(ROOT.glob("lumilang/*.lumi.json")) + \
               sorted(ROOT.glob("lumilang/examples/*/*.lumi.json")) + \
               sorted(PLUGINS.glob("*/*.lumi.json"))
        for p in docs:
            doc, rel = _load(p)
            bound = {}
            walk_doc(doc,
                     lambda t, r, w, rel=rel: self.text(
                         t, r, f"{rel}  {w}", f"  {rel}"),
                     lambda k, r, bound=bound: bound.setdefault(k, set()).update(r))
            self.committed_state(p, bound)

    def committed_state(self, doc_path, bound):
        """The readings committed beside a document: its renders draw them."""
        stem = doc_path.name[:-len(".lumi.json")]
        files = sorted(doc_path.parent.glob(f"{stem}*.state.json")) + \
            sorted(doc_path.parent.glob(f"{stem}.sequence.json"))
        for p in files:
            data, rel = _load(p)
            for reading in data if isinstance(data, list) else [data]:
                for k, v in (reading.items() if isinstance(reading, dict) else ()):
                    if isinstance(v, str) and k in bound:
                        self.text(v, bound[k], f'{rel}  "{k}"', f"  {rel}")

    def os_screens(self):
        srcs = os_screen_sources()
        self.os_sources = len(srcs)
        for p in srcs:
            macros = dict(self.symbols)
            macros.update({n: c_unescape(v) for n, v
                           in _LOCAL_DEF.findall(strip_c_comments(p.read_text()))})
            docs, loose = c_documents(p, macros)
            rel = p.relative_to(ROOT)
            # Roles that runtime text can land in: every role a state-bound text
            # node may be drawn in. A literal built at runtime and written into
            # the state is drawn in one of these, and this check cannot tell
            # which, so it must hold for all of them.
            sinks = set()
            for line, doc in docs:
                walk_doc(doc,
                         lambda t, r, w, l=line, rel=rel: self.text(
                             t, r, f"{rel}:{l}  {w}", f"  {rel} (OS screen)"),
                         lambda k, r, sinks=sinks: sinks.update(r))
            # Text the screen builds at runtime - an SSID row, a status line -
            # and hands to the state or straight to a label.
            for ln, text in loose:
                if all(ord(c) < 0x80 for c in text):
                    continue
                if str(rel) in OWN_FACE:
                    self.in_face(text, OWN_FACE[str(rel)], f"{rel}:{ln}  text {text!r}", f"  {rel} (runtime string)")
                    continue
                self.text(text, sinks or {"body"}, f"{rel}:{ln}  text {text!r}",
                          f"  {rel} (runtime string)")

    def manifest_icons(self):
        role = launcher_icon_role()
        for p in sorted(PLUGINS.glob("*/plugin.json")):
            m = json.loads(p.read_text())
            icon = m.get("icon")
            if not icon:
                continue
            rel = p.relative_to(ROOT)
            self.text(icon, {role}, f'{rel}  "icon"', f"  {rel}")


def launcher_icon_role():
    """The role the launcher draws a manifest's icon in.

    Read from launcher.c rather than assumed, because the whole point of the
    `icon` field is that somebody decided which face it is drawn in, and this
    check has to grade it against that decision and not against the one it
    would have made.
    """
    p = PLUGINS / "launcher" / "launcher.c"
    src = strip_c_comments(p.read_text())
    runs = c_runs(src, {})
    for _, text in runs:
        m = re.search(r'"icon"\s*:\s*\{[^}]*"font"\s*:\s*"([a-z_]+)"', defmt(text))
        if m:
            return m.group(1)
    raise Refused("launcher.c: cannot see which font role the app icon is drawn in")


def describe(cp, symbols):
    for name, val in symbols.items():
        if val == chr(cp):
            return f"({name})"
    if 0xF000 <= cp <= 0xF8FF:
        return "(a Font Awesome codepoint in the private use area)"
    if 0x20 <= cp < 0x7F:
        return f"'{chr(cp)}'"
    return ""


def main(argv):
    if "-h" in argv or "--help" in argv:
        print(__doc__.strip())
        return 0
    try:
        c = Check()
    except Refused as e:
        print(f"glyphcheck: {e}", file=sys.stderr)
        return 2

    if "--list" in argv:
        for role in sorted(c.roles):
            face = c.roles[role]
            chain = " -> ".join(c.chains[face])
            print(f"  {role or '(default)':10} {chain:52} "
                  f"{len(c.reach(role)):5d} codepoints")
        return 0

    # A check that cannot fail is a check that has stopped running, and this one
    # would report success just as cheerfully with a parser that returned every
    # codepoint. So it grades a codepoint it knows is in no face first, and
    # refuses if that came back clean. @req UI-14
    probe = Check.__new__(Check)
    probe.__dict__.update(c.__dict__)
    probe.bad, probe.checked = [], 0
    probe.text("\uE0FF", {"body"}, "selftest", "selftest")
    probe.faces = {**c.faces, "uneven": {**c.faces["hearth_body_17"], "cps": {0x30 + digit: 100 + digit for digit in range(10)}}}
    probe.tabular("uneven")
    if len(probe.bad) != 2:
        print("glyphcheck: the self-test codepoint U+E0FF was reported as present "
              "in hearth_body_17, or digits of ten widths as tabular, "
              "and neither is so. This check is not checking anything and its pass "
              "means nothing.", file=sys.stderr)
        return 2

    try:
        for face in sorted(f for f, v in c.faces.items() if v["generated"] and 0x30 in v["cps"]):
            c.tabular(face)
        c.lumilang_documents()
        c.os_screens()
        c.manifest_icons()
    except Refused as e:
        print(f"glyphcheck: {e}", file=sys.stderr)
        return 2

    if c.bad:
        print(f"glyphcheck: {len(c.bad)} finding(s): a glyph no face can draw, or digits not tabular.\n")
        for b in c.bad:
            print(b + "\n")
        print("A missing glyph is not a blank. LVGL draws a hollow rectangle, and a\n"
              "rectangle is byte-identical between runs and has the node type, the\n"
              "coordinates and the colours the tree dump grades - which is why the\n"
              "render checks pass while the panel shows boxes.")
        return 1

    print(f"glyphcheck: {c.checked} codepoint(s) across every document, "
          f"OS screen and manifest icon - all present in the face their role "
          f"resolves to.\n"
          f"            {c.os_sources} OS source(s) read (panel/main *.c and "
          f"*.inc; lumilang.c is an amalgamation).")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
