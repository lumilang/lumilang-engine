"""The pages_* examples: four existing examples as the pages of one document.

Page 1 is a few `ha` library controls under its header bar, page 2 is
mixer (pages_sonos puts sonos_mixer there), page 4 living_room and page 5 clock-face, each read from its own
committed document so a change there reaches every variant. The brief
numbered the pages 1, 2, 4, 5 and named no page 3, so there is none. Every
variant shows the same four pages; only the way between them differs.
"""
import json
import subprocess
import tempfile
from pathlib import Path
from _values import calc, read  # noqa: E402

HERE = Path(__file__).absolute().parent
# Hazard: a module imported beside a test resolves through the lumilang link, so the firmware root is found by walking up.
ROOT = next((p for p in Path(__file__).resolve().parents if (p / "plugin" / "host").is_dir()), Path(__file__).resolve().parents[2])

# The clock's one input: the instance's three bindings. The globals work (g.time.*) replaces
# these and nothing else. One seconds-of-day parameter cannot drive the hands: a needle's
# `value` takes a `$` binding, not an `expr`.
TIME = {"hour": {"$": "h12m", "min": 0, "max": 720}, "minute": {"$": "mm_n", "min": 0, "max": 60},
        "second": {"$": "sec_n", "min": 0, "max": 60}}

PAGES = [(1, "Controls"), (2, "Mixer"), (4, "Living room"), (5, "Clock")]

CLASSES = {
    # drawn 2.5 mm and grown to a 7 mm grab; 5 mm apart keeps the grabs apart
    "dot": {"width": "2.5mm", "height": "2.5mm", "border-radius": "1.25mm",
            "background-color": "outline",
            "while": [{"state": "checked", "background-color": "accent"},
                      {"state": "pressed", "background-color": "fg"}]},
    "dots": {"width": "fill", "height": "6mm", "gap": "5mm", "align": "center",
             "justify": "center"},
    "pg_key": {"background-color": "surface-2", "border-radius": "1.5mm", "padding": "1.5mm",
               "gap": "1mm", "align": "center", "color": "fg",
               "while": [{"state": "pressed", "background-color": "surface-3"}]},
}


def _read(name, suffix):
    return json.loads((HERE / name / f"{name}{suffix}").read_text())


def _inline(doc):
    """A document's `use` written out, as the server sends it (FMT-5)."""
    with tempfile.NamedTemporaryFile("w", suffix=".lumi.json") as f:
        json.dump(doc, f)
        f.flush()
        return json.loads(subprocess.check_output(
            ["node", str(ROOT / "node_modules" / ".bin" / "lumilanglib"), "resolve", f.name,
             "--lib", str(ROOT / "lumilang" / "lib")], text=True))


def controls_doc():
    """Page 1: the ha library's header bar over two light tiles, a scene and a dimmer; a 2.4" shows the tiles."""
    return {
        "lumilang": 1, "id": "pages_controls", "use": {"ha": "ha@4"},
        "root": {
            "type": "col", "width": "fill", "height": "fill", "padding": "1.5mm", "gap": "1.5mm",
            "children": [
                # a 2.4" fits two rows of tiles and nothing else: four rows overlapped there
                {"type": "ha.header_bar", "id": "top", "name": "Home", "when": {"compact": {"hidden": True}}},
                {"type": "row", "id": "tiles", "width": "fill", "height": "fill", "columns": 3,
                 "gap": "1.5mm",
                 "children": [
                     {"type": "ha.tile", "id": "kitchen", "name": "Kitchen",
                      "icon": "mdi:lightbulb", "tone": "heat"},
                     {"type": "ha.tile", "id": "hall", "name": "Hall",
                      "icon": "mdi:lightbulb", "tone": "heat"},
                     {"type": "ha.tile_run", "id": "movie", "name": "Movie night",
                      "icon": "mdi:palette"}],
                 "when": {"compact": {"columns": 2}, "round": {"columns": 1}}},
                {"type": "ha.ctl_slider", "id": "dim", "name": "Dimmer",
                 "icon": "mdi:lightbulb", "tone": "heat", "when": {"compact": {"hidden": True}}}]}}




def controls_state():
    """ha_widgets_header's chips, and the four controls' own keys."""
    header = _read("ha_widgets_header", ".state.json")
    return {"kitchen.on": 1, "hall.on": 0, "dim.v": 64, "movie.state": "Scene",
            "top.glyphs": header["top.glyphs"], "top.texts": header["top.texts"]}

HANDS = {"h12m": "hour", "mm_n": "minute", "sec_n": "second"}


def clock_doc():
    """Page 5: clock-face's dial as a component whose only input is the time."""
    root = _read("clock-face", ".lumi.json")["root"]
    for node in root["children"][0]["children"]:
        needle = node.get("needle")
        if needle:
            needle["value"] = {"param": HANDS[needle["value"]["$"]]}
    return {"lumilang": 1, "id": "pages_clock",
            "components": {"clock": {"params": dict.fromkeys(TIME), "root": root}},
            "root": {"type": "clock", "id": "ck", **TIME, "width": "fill", "height": "fill"}}


def pages(mixer="mixer"):
    """[(number, title, inlined document, state)] in page order."""
    return [
        (1, PAGES[0][1], _inline(controls_doc()), controls_state()),
        (2, PAGES[1][1], _read(mixer, ".lumi.json"), _read(mixer, ".state.json")),
        (4, PAGES[2][1], _read("living_room", ".lumi.json"), _read("living_room", ".state.json")),
        (5, PAGES[3][1], clock_doc(), _read("clock-face", ".state.json")),
    ]


def _ids(v, out):
    if isinstance(v, dict):
        if isinstance(v.get("id"), str) and "type" in v:
            out.append(v["id"])
        for x in v.values():
            _ids(x, out)
    elif isinstance(v, list):
        for x in v:
            _ids(x, out)
    return out


def _merge_into(acc, part, what, number):
    for k, v in part.items():
        if k in acc and acc[k] != v:
            raise SystemExit(f"_pages.py: page {number}'s {what} '{k}' collides with an earlier page's")
        acc[k] = v


def _nodes(v):
    if isinstance(v, dict):
        if "type" in v:
            yield v
        for x in v.values():
            yield from _nodes(x)
    elif isinstance(v, list):
        for x in v:
            yield from _nodes(x)


def _tidy(doc):
    """Only the classes a variant uses, and one used once as that node's `style` (UI-52)."""
    for name in CLASSES:
        users = [n for n in _nodes([doc["root"], doc.get("layers")]) if n.get("class") == name]
        body = doc["classes"].pop(name)
        if len(users) == 1:
            users[0].pop("class")
            users[0]["style"] = body
        elif users:
            doc["classes"][name] = body


def document(variant_id, layout, state=None, layers=None, mixer="mixer"):
    """Every page in one document. `layout(roots)` gets [(number, title, root)] and returns the root."""
    cls, comps, st, glb, roots = dict(CLASSES), {}, {}, {}, []
    for number, title, doc, page_state in pages(mixer):
        _merge_into(glb, doc.get("globals", {}), "global", number)
        _merge_into(cls, doc.get("classes", {}), "class", number)
        _merge_into(comps, doc.get("components", {}), "component", number)
        _merge_into(st, page_state, "state key", number)
        for k in ("layers", "on", "icons"):
            if k in doc:
                raise SystemExit(f"_pages.py: page {number} carries `{k}`, which document() does not place")
        roots.append((number, title, doc["root"]))
    st.update(state or {})
    out = {"lumilang": 1, "id": variant_id, **({"globals": glb} if glb else {}), "classes": cls, "components": comps,
           "root": layout(roots)}
    if layers:
        out["layers"] = layers
    _tidy(out)
    seen = _ids(out["root"], [])
    dup = sorted({i for i in seen if seen.count(i) > 1})
    if dup:
        raise SystemExit(f"_pages.py: ids {dup} appear on more than one page")
    return out, st


def alone(number, mixer="mixer"):
    """One page as a document of its own, inlined: what the page costs by itself."""
    for n, _title, doc, st in pages(mixer):
        if n == number:
            return dict(doc, id=f"pages_p{n}"), st
    raise KeyError(number)


def dots(current=None, key=None):
    """One dot a page: lit for `current`, or tappable and lit by the local `key`."""
    out = []
    for number, _title in PAGES:
        d = {"type": "box", "class": "dot"}
        if key:
            d.update(id=f"dot{number}", checked=calc(f"{key} == {number}"),
                     on={"tap": {"set": {key: number}}})
        elif number == current:
            d["checked"] = True
        out.append(d)
    return {"type": "row", "class": "dots", "children": out}


def page(number, root, **extra):
    return {"type": "col", "id": f"p{number}", "width": "fill", "height": "fill",
            **extra, "children": [root]}


def shown_by(key, number):
    """A page built only while `key` names it: a hidden node builds nothing."""
    return {"hidden": calc(f"{key} != {number}")}


def _bar(*children):
    return {"type": "row", "width": "fill", "height": "8mm", "gap": "2mm", "align": "center",
            "children": list(children)}


def _back(number):
    return {"type": "row", "id": f"back{number}", "class": "pg_key", "height": "7mm",
            "on": {"tap": {"set": {"page": 0}}},
            "children": [{"type": "label", "text": "< Pages"}]}


def tabs(roots):
    """A local key picks the page; the dots set it."""
    return {"type": "col", "width": "fill", "height": "fill", "children": [
        {"type": "box", "id": "pages", "width": "fill", "height": "fill",
         "children": [page(n, r, **shown_by("page", n)) for n, _t, r in roots]},
        dots(key="page")]}


def carousel(roots):
    """Full-width pages in a row that scrolls sideways and snaps; each page carries its own dots."""
    return {"type": "row", "id": "pages", "width": "fill", "height": "fill",
            "scroll": "x", "scroll-snap": "child",
            "children": [dict(page(n, r), width="100%", children=[r, dots(current=n)])
                         for n, _t, r in roots]}


def vertical(snap):
    def layout(roots):
        out = {"type": "col", "id": "pages", "width": "fill", "height": "fill", "scroll": "y",
               "children": [dict(page(n, r), height="100%", children=[r, dots(current=n)])
                            for n, _t, r in roots]}
        if snap:
            out["scroll-snap"] = "child"
        return out
    return layout


def _picker(kind, roots):
    if kind == "grid":
        keys = [{"type": "col", "id": f"open{n}", "class": "pg_key", "height": "fill",
                 "justify": "center",
                 "on": {"tap": {"set": {"page": n}}},
                 "children": [{"type": "label", "text": str(n), "style": {"font": "title"}},
                              {"type": "label", "text": t}]} for n, t, _r in roots]
        return {"type": "row", "width": "fill", "height": "fill", "columns": 2, "gap": "2mm",
                "children": keys, "when": {"round": {"columns": 1}}}
    rows = [{"type": "row", "id": f"open{n}", "class": "pg_key", "width": "fill", "height": "9mm",
             "on": {"tap": {"set": {"page": n}}},
             "children": [{"type": "label", "text": t, "width": "fill"},
                          {"type": "label", "text": ">"}]} for n, t, _r in roots]
    return {"type": "col", "id": "list", "width": "fill", "height": "fill", "gap": "1.5mm",
            "scroll": "y", "children": rows}


def opener(kind):
    """Page 0 picks a page (a grid of keys, or a list of rows); every page has a way back."""
    def layout(roots):
        home = {"type": "col", "id": "p0", "width": "fill", "height": "fill", "padding": "2mm",
                "gap": "2mm", **shown_by("page", 0), "children": [_picker(kind, roots)]}
        return {"type": "box", "id": "pages", "width": "fill", "height": "fill", "children": [home] + [
            {"type": "col", "id": f"p{n}", "width": "fill", "height": "fill", **shown_by("page", n),
             "children": [_bar(_back(n), {"type": "label", "text": t}), r]}
            for n, t, r in roots]}
    return layout


SHEET = {
    "id": "more", "anchor": "bottom", "dismiss": "button",
    "hidden": read("more", eq=0),
    "root": {"type": "col", "width": "fill", "gap": "1mm", "padding": "2mm",
             "style": {"background-color": "surface-2", "border-radius": "2mm"}, "children": [
        {"type": "row", "width": "fill", "align": "center", "children": [
            {"type": "label", "text": "Every channel", "width": "fill", "style": {"font": "title"}},
            {"type": "row", "id": "close", "class": "pg_key", "height": "7mm",
             "on": {"tap": {"set": {"more": 0}}}, "children": [{"type": "label", "text": "Close"}]}]},
        # a list builds the rows in view, not all twelve
        {"type": "col", "id": "spk", "width": "fill", "height": "30mm", "scroll": "y",
         "each": {"$": "speakers", "limit": 12},
         "children": [{"type": "label", "width": "fill", "height": "7mm",
                       "text": read(".line")}]}]},
}


def sheet(roots):
    """tabs, and a key beside the dots that raises a sheet with what the mixer page has no room for."""
    out = tabs(roots)
    more = {"type": "row", "id": "more_key", "class": "pg_key", "height": "6mm",
            "on": {"tap": {"set": {"more": 1}}}, "children": [{"type": "label", "text": "More"}]}
    out["children"][1] = {"type": "row", "width": "fill", "children": [
        {"type": "spacer"}, dots(key="page"), more]}
    return out


def speakers():
    s = _read("sonos_mixer", ".state.json")
    return [{"line": f"CH {k}  {s[f's{k}.name']} · {s[f's{k}.vol.v']} %"} for k in range(1, 13)]


VARIANTS = {
    "pages": (tabs, {"page": 1}),
    "pages_carousel": (carousel, {}),
    "pages_scroll": (vertical(False), {}),
    "pages_snap": (vertical(True), {}),
    "pages_overview": (opener("grid"), {"page": 0}),
    "pages_drill": (opener("list"), {"page": 0}),
    "pages_sheet": (sheet, {"page": 2, "more": 0}),
    "pages_sonos": (tabs, {"page": 2}),
}


def variant(name):
    layout, extra = VARIANTS[name]
    layers = [SHEET] if layout is sheet else None
    mixer = "sonos_mixer" if name == "pages_sonos" else "mixer"
    doc, st = document(name, layout, state=extra, layers=layers, mixer=mixer)
    if layers:
        st["speakers"] = speakers()
    return doc, st
