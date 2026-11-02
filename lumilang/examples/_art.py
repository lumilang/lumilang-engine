#!/usr/bin/env python3
"""What the artist-styled examples share: the readings they are drawn against.

Each house draws two views of one home, switched by a local `view` key (0
energy, 1 heat pump), and every one is held to the same five readings, so
the designs differ only in how they are painted. The excavator has its own.

    house(gen_file, build, ground)      _common.main with the house's five states
    excavator(gen_file, build, ground)  _common.main with the excavator's poses and alarm
    legible(doc, ground)                text no theme can flip, on a plate it reads on
"""
import json
import re
import sys
from pathlib import Path

from _common import main
from _house import tidy

sys.path.append(str(Path(__file__).resolve().parents[1]))
from theme import apca, unhex  # noqa: E402  lumilang/theme.py: the model lumilang-lsp's grading mirrors

ENERGY = {
    "typical": {"pv_kw": 4.2, "inv_kw": 3.9, "bat_pct": 64, "bat_kw": 1.2, "bat_dir": 1,
                "grid_kw": 0.3, "grid_dir": -1, "home_kw": 2.4,
                "ev_present": 1, "ev_plugged": 1, "ev_kw": 3.7, "ev_soc": 58},
    # every figure at its widest: no sun, battery and grid at full rate, a car charging at 11 kW
    "worst": {"pv_kw": 0.0, "inv_kw": 19.8, "bat_pct": 100, "bat_kw": 10.0, "bat_dir": -1,
              "grid_kw": 22.4, "grid_dir": 1, "home_kw": 32.4,
              "ev_present": 1, "ev_plugged": 1, "ev_kw": 11.0, "ev_soc": 87},
    "absent": {"ev_present": 0, "ev_plugged": 0, "ev_kw": 0.0, "ev_soc": 0},
}
HEAT = {
    "typical": {"hp_on": 1, "hp_kw": 2.3, "z1_t": 20.8, "z1_sp": 21.0, "z2_t": 19.5, "z2_sp": 20.0,
                "dhw_t": 48, "z1_on": 1, "z2_on": 0, "dhw_on": 0},
    "worst": {"hp_on": 1, "hp_kw": 18.8, "z1_t": 38.8, "z1_sp": 22.5, "z2_t": 8.8, "z2_sp": 22.5,
              "dhw_t": 78, "z1_on": 1, "z2_on": 1, "dhw_on": 1},
}
HOUSE = {**ENERGY["typical"], **HEAT["typical"], "view": 0}


def _named(gen_file, build, ground):
    """The document under its example's name, whatever id its painter gave it, its text legible and its
    one-node classes inlined."""
    name = Path(gen_file).resolve().parent.name
    return name, lambda: tidy(legible({**build(), "id": name}, ground or {}))


def house(gen_file, build, ground=None, more=None, local=None):
    """`more`, {suffix: keys}: further readings over the typical one; `local`: keys the panel itself
    writes, at their opening value in every reading (turntable_house's yaw)."""
    name, doc = _named(gen_file, build, ground)
    typical = {**HOUSE, **(local or {})}
    extra = {f"{name}-worst.state.json": {**typical, **ENERGY["worst"]},
             f"{name}-absent.state.json": {**typical, **ENERGY["absent"]},
             f"{name}-heat.state.json": {**typical, "view": 1},
             f"{name}-heat-worst.state.json": {**typical, **HEAT["worst"], "view": 1},
             **{f"{name}-{k}.state.json": {**typical, **v} for k, v in (more or {}).items()}}
    return main(gen_file, doc, typical, extra=extra)




DIG = {"status_text": "All systems normal", "eng_oil_bar": 4.1, "coolant_c": 88, "eng_rpm": 1850,
       "p1_bar": 286, "p2_bar": 254, "pilot_bar": 38, "hyd_oil_c": 64, "boom_bar": 212,
       "arm_bar": 178, "bucket_bar": 236, "fuel_pct": 64, "def_pct": 48, "batt_v": 27.8,
       "hours": 4812, "boom_deg": 28, "arm_deg": 82, "bucket_deg": 95}
POSES = {"high": (55, 40, 120), "reach": (10, 148, 5), "transport": (14, 30, 128)}  # boom, arm, bucket


def excavator(gen_file, build, ground=None):
    name, doc = _named(gen_file, build, ground)
    extra = {f"{name}-{p}.state.json": {**DIG, "boom_deg": b, "arm_deg": a, "bucket_deg": k}
             for p, (b, a, k) in POSES.items()}
    extra[f"{name}-warn.state.json"] = {**DIG, "status_text": "ALARM: engine oil pressure low · 1 warning",
                                        "eng_oil_bar": 0.8, "hyd_oil_c": 88}
    return main(gen_file, doc, DIG, extra=extra)


# ---------------------------------------------------------------- legible text
# lumilang-lsp grades text against the nearest plain background behind it, in every theme and mode. An artist's
# fixed palette meets theme tokens there, so text a theme could flip is pinned: its colour and its chip become
# the hex they render as in the default theme, and text over the painting gets a plate of the paint behind it
# (GROUND, sampled from the renders). Each colour is then moved toward black or white until it reads.

_TOKENS = Path(__file__).resolve().parents[2] / "lumilang-tools" / "packages" / "lumilang-lsp" / "tokens.js"
_TOK = json.loads(_TOKENS.read_text().split("export default", 1)[1].strip().rstrip(";"))
_DEFAULT = _TOK["themes"][_TOK["default"]["direction"]][_TOK["default"]["mode"]]
_HEX = re.compile(r"^#[0-9a-fA-F]{6}$")
_MODES = ("dark", "light", "night")
_READS = 61   # a fixed pair's floor is 60; one over it survives rounding


def _hex(v):
    return v.lower() if _HEX.match(v) else _DEFAULT[v]


def _apca(txt, bg):
    return apca(unhex(txt), unhex(bg))


def _floor(txt, bg, mode):
    table = _TOK["floors"]["night" if mode == "night" else "colour"]
    if f"{txt}/{bg}" in table:
        return table[f"{txt}/{bg}"][0]
    own = [f[0] for p, f in table.items() if p.startswith(f"{txt}/")]
    return min(own) if own else (table.get("*") or table["on-accent/accent"])[0]


def _low(txt, bg):
    """True when a pair falls under its floor in any theme and mode, as lumilang-lsp grades it."""
    for themes in _TOK["themes"].values():
        for mode in _MODES:
            a = txt.lower() if _HEX.match(txt) else themes[mode].get(txt)
            b = bg.lower() if _HEX.match(bg) else themes[mode].get(bg)
            if a and b and abs(_apca(a, b)) < _floor(txt, bg, mode):
                return True
    return False


def _plain(c):
    return [c] if isinstance(c, str) else [x for x in c if isinstance(x, str)] if isinstance(c, list) else []


def _conds(c):
    return [x for x in (c if isinstance(c, list) else [c]) if isinstance(x, dict)]


def _styled(classes, node, key):
    own = node.get(key, (node.get("style") or {}).get(key))
    if isinstance(own, str):
        return own
    found = None
    for r in _plain(node.get("class")):
        if isinstance((classes.get(r) or {}).get(key), str):
            found = classes[r][key]
    return found


def _branch(classes, node, key):
    """The class names a node's conditions pick between that set `key`."""
    return [n for c in _conds(node.get("class")) for n in (c.get("then"), c.get("else"))
            if isinstance(n, str) and isinstance((classes.get(n) or {}).get(key), str)]


def _walk(node, path=(), parents=()):
    yield node, path, parents
    for i, ch in enumerate(node.get("children") or []):
        yield from _walk(ch, path + (i,), parents + (node,))


def _flagged(doc):
    classes = doc.get("classes") or {}
    for node, path, parents in _walk(doc["root"]):
        if "text" not in node:
            continue
        own, colour = _styled(classes, node, "background-color"), _styled(classes, node, "color")
        if node.get("type") == "button" and not (own and colour):
            continue
        behind = own or next((ground for ground in (_styled(classes, parent, "background-color") for parent in reversed(parents)) if ground), None)
        if _low(colour or "fg", behind or "bg"):
            yield node, path, parents


def _reads(colour, grounds):
    return min(abs(_apca(colour, g)) for g in grounds) >= _READS


def _mix(colour, end, t):
    return "#%02x%02x%02x" % tuple(round(v + (end - v) * t) for v in (int(colour[i:i + 2], 16) for i in (1, 3, 5)))


def _fit(colour, grounds):
    """`colour`, or the nearest mix of it toward black or white that reads on every ground; None if none does."""
    for step in range(51):
        for end in (0, 255):
            mix = _mix(colour, end, step / 50)
            if _reads(mix, grounds):
                return mix
    return None


def _chain(parents):
    """The plates a reading sits in: row/col/box ancestors up to the first that holds a drawing."""
    def drawn(n):
        return n.get("type") in ("shapes", "polygon", "line") or any(drawn(c) for c in n.get("children") or [])
    out = []
    for p in reversed(parents):
        if p.get("type") not in ("row", "col", "box") or drawn(p):
            break
        out.append(p)
    return out


def _same(a, b):
    return {k: v for k, v in a.items() if k not in ("then", "else")} == {k: v for k, v in b.items() if k not in ("then", "else")}


def _grounds(classes, plate):
    """Where the plate's background lives, as (dict, key) holders pinned to hex, and per condition its two branches."""
    key = "background-color"
    holders, branches = [], []
    for where in (plate, plate.get("style") or {}):
        if isinstance(where.get(key), str):
            where[key] = _hex(where[key]); holders.append((where, key))
    for name in _plain(plate.get("class")):
        if isinstance((classes.get(name) or {}).get(key), str):
            classes[name][key] = _hex(classes[name][key]); holders.append((classes[name], key))
    for c in _conds(plate.get("class")):
        pair = {}
        for arm in ("then", "else"):
            name = c.get(arm)
            if isinstance(name, str) and isinstance((classes.get(name) or {}).get(key), str):
                classes[name][key] = _hex(classes[name][key]); pair[arm] = (classes[name], key)
        if pair:
            branches.append((c, pair))
    return holders, branches


def _settle(colour, holders):
    """A text colour that reads on every ground, moving the grounds (plates, never paint) when the text alone cannot."""
    grounds = [h[k] for h, k in holders]
    fit = _fit(colour, grounds)
    if fit:
        return fit
    rgb = [int(colour[i:i + 2], 16) for i in (1, 3, 5)]
    end = 0 if sum(rgb) < 384 else 255
    text = _mix(colour, end, 1 if end == 0 else 0.9)
    for h, k in holders:
        for step in range(51):
            g = _mix(h[k], 255 - end, step / 50)
            if _reads(text, [g]):
                h[k] = g
                break
    return _fit(text, [h[k] for h, k in holders]) or text


def _list(c):
    return c if isinstance(c, list) else [] if c is None else [c]


def _cond_of(c):
    return {k: v for k, v in c.items() if k not in ("then", "else")}


def _colour_conds(classes, node):
    return [c for c in _conds(node.get("class")) if any(
        isinstance((classes.get(c.get(a)) or {}).get("color"), str) for a in ("then", "else"))]


def _paint(classes, plate, paint):
    """Lay the sampled paint on a plate: one colour, or two a condition picks between as the art's own does."""
    if not isinstance(paint, dict):
        plate.setdefault("style", {})["background-color"] = paint
        return
    arms = {}
    for arm in ("then", "else"):
        arms[arm] = f"lcg_{paint[arm][1:]}"
        classes[arms[arm]] = {"background-color": paint[arm]}
    plate["class"] = [*_plain(plate.get("class")), arms["else"], {**_cond_of(paint), **arms}]


def _plate(doc, classes, ground, paths, node, path, parents):
    """The box whose background the text is read against, given a sampled one when it stands on the painting."""
    def has(p):
        return _styled(classes, p, "background-color") or _branch(classes, p, "background-color")
    under = [node, *_chain(parents)]
    plate = next((p for p in under if has(p)), None)
    if plate is None:
        plate = next((p for p in under if paths[id(p)] in ground), None)
        if plate is None:
            raise ValueError(f"{doc['id']}: text at {'.'.join(map(str, path))} has no plate and no GROUND entry")
        _paint(classes, plate, ground[paths[id(plate)]])
    holders, branches = _grounds(classes, plate)
    if branches and not holders:   # a plate only a condition colours: name its else for the grader
        h, k = branches[-1][1].get("else") or branches[-1][1]["then"]
        classes[f"lcb_{h[k][1:]}"] = {"background-color": h[k]}
        plate["class"] = [f"lcb_{h[k][1:]}", *_list(plate["class"])]
    return holders, branches


def _inherit(classes, node, parents):
    """Text with no colour of its own shows its parent's - one level only, a plain box between resets it to fg."""
    if _styled(classes, node, "color") or _branch(classes, node, "color") or not parents:
        return
    donor = parents[-1]
    base = _styled(classes, donor, "color")
    conds = _colour_conds(classes, donor)
    if not conds:
        if base:
            node.setdefault("style", {})["color"] = base
        return
    def colour_only(name):   # the donor's class may paint a chip too; the text takes its colour alone
        hexed = _hex(classes[name]["color"] if name else base or "fg")
        classes[f"lci_{hexed[1:]}"] = {"color": hexed}
        return f"lci_{hexed[1:]}"
    node["class"] = [*_plain(node.get("class")), *[
        {**_cond_of(c), "then": colour_only(c.get("then") if isinstance((classes.get(c.get("then")) or {}).get("color"), str) else None),
         "else": colour_only(c.get("else") if isinstance((classes.get(c.get("else")) or {}).get("color"), str) else None)}
        for c in conds]]


def _fit_conds(classes, node, texts, holders, branches):
    """Text a condition colours: each arm fitted to the plate arm it shows on, its else named for the grader."""
    every = holders + [h for _, pair in branches for h in pair.values()]
    for c in texts:
        match = next((pair for pc, pair in branches if _same(pc, c)), None)
        for arm in ("then", "else"):
            name = c.get(arm)
            if isinstance(name, str) and isinstance((classes.get(name) or {}).get("color"), str):
                on = [match[arm]] if match and arm in match else holders if match and holders else every
                classes[name]["color"] = _settle(_hex(classes[name]["color"]), on)
    base = classes[texts[-1].get("else") or texts[-1]["then"]]["color"]
    classes[f"lc_{base[1:]}"] = {"color": base}
    node["class"] = [f"lc_{base[1:]}", *_list(node["class"])]


def _mirror(classes, node, holders, branches):
    """One colour on a plate a condition swaps: the text follows the same condition, each arm fitted to its own."""
    colour = _hex(_styled(classes, node, "color") or "fg")
    cond, pair = branches[-1]
    arms = {}
    for arm in ("then", "else"):
        fit = _settle(colour, [pair[arm]] if arm in pair else holders or list(pair.values()))
        arms[arm] = f"lc_{fit[1:]}"
        classes[arms[arm]] = {"color": fit}
    node["class"] = [*_plain(node.get("class")), arms["else"], {**_cond_of(cond), **arms}]
    (node.get("style") or {}).pop("color", None)
    node.pop("color", None)


def _pin(doc, ground):
    classes = doc.setdefault("classes", {})
    paths = {id(n): ".".join(map(str, p)) for n, p, _ in _walk(doc["root"])}
    for node, path, parents in list(_flagged(doc)):
        holders, branches = _plate(doc, classes, ground, paths, node, path, parents)
        _inherit(classes, node, parents)
        texts = _colour_conds(classes, node)
        if texts and not _styled(classes, node, "color"):
            _fit_conds(classes, node, texts, holders, branches)
        elif branches and not _conds(node.get("class")):
            _mirror(classes, node, holders, branches)
        else:
            every = holders + [h for _, pair in branches for h in pair.values()]
            node.setdefault("style", {})["color"] = _settle(_hex(_styled(classes, node, "color") or "fg"), every)


def legible(doc, ground):
    """Pin every flagged text's colour and the plate behind it to hex that reads; `ground` maps a dotted
    child path to the paint a plate there stands for, or to a condition picking between two paints."""
    for _ in range(4):
        if not any(True for _ in _flagged(doc)):
            return doc
        _pin(doc, ground)
    left = [".".join(map(str, p)) for _, p, _ in _flagged(doc)]
    raise ValueError(f"{doc['id']}: text still under its floor at {', '.join(left)}")


SHAPES_MAX = 1024   # shapes a group holds (SPEC §5); the painters' builders chunk at this, not the old 32
