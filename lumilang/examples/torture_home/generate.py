#!/usr/bin/env python3
"""Generate torture_home.lumi.json - a whole Home Assistant setup as one document, built to find the limits.

Seven pages, each one or more existing examples read from their committed
documents: an overview of `ha` library cards, energy beside a fuse box,
the turntable house, the audio mixer, flight controls, the weather and a
twelve-strip Sonos desk. A header menu `set`s the local key `page`, and every
page but the one it names is hidden, so only that page is built (#1445).

Every imported document becomes a component used once (UI-58): the instance's
id scopes its ids, state keys, emits and drag keys (`t.yaw`), so two
examples' `living` or `fader` never meet; its classes are renamed
`<instance>_<class>` and its components `<instance>_<component>`, and a
`/key` its components read becomes `/<instance>.key`. State merges under the
same prefixes. Instance ids are one or two letters: a name in an `expr` is at
most 15 bytes scoped.
"""
import json
import re
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).absolute().parent
EXAMPLES = HERE.parent
ROOT = EXAMPLES.parent.parent
sys.path.insert(0, str(EXAMPLES))
from _common import main  # noqa: E402
from check_examples import _refs  # noqa: E402
import _values as fv  # noqa: E402


def _read(name, suffix):
    return json.loads((EXAMPLES / name / f"{name}{suffix}").read_text())


def _inline(doc):
    """A document's `use` written out, as the server sends it (FMT-5)."""
    if "use" not in doc:
        return doc
    with tempfile.NamedTemporaryFile("w", suffix=".lumi.json") as written:
        json.dump(doc, written)
        written.flush()
        return json.loads(subprocess.check_output(
            ["node", str(ROOT / "node_modules" / ".bin" / "lumilanglib"), "resolve", written.name,
             "--lib", str(ROOT / "lumilang" / "lib")], text=True))


# a `/` in operand position followed by a name is a global key, not a division
GLOBAL = re.compile(r"(^|[(+\-*/%,?:<>=!&|]\s*|^\s*)/([A-Za-z_])")


def _globals(value, instance):
    """`/key` -> `/<instance>.key` in every string and dict key: the source's globals are now its instance's keys."""
    if isinstance(value, dict):
        return {(f"/{instance}.{key[1:]}" if key.startswith("/") else key): _globals(item, instance)
                for key, item in value.items()}
    if isinstance(value, list):
        return [_globals(item, instance) for item in value]
    if isinstance(value, str) and "/" in value and not value.startswith("mdi:"):
        return GLOBAL.sub(lambda match: f"{match.group(1)}/{instance}.{match.group(2)}", value)
    return value


def _rename_class(reference, names):
    if isinstance(reference, str):
        return names.get(reference, reference)
    if isinstance(reference, list):
        return [_rename_class(item, names) for item in reference]
    if isinstance(reference, dict):
        return {key: (_rename_class(value, names) if key in ("then", "else") else value)
                for key, value in reference.items()}
    return reference


def _rename_entry(key, item, classes, types):
    if key == "class":
        return _rename_class(item, classes)
    if key == "type" and isinstance(item, str) and item in types:
        return types[item]
    if key == "expr" and isinstance(item, str):
        # no space after a comma: a parameter written into a deeper scope's expr grows past 200 bytes
        return COMMA.sub(",", item)
    return _rename(item, classes, types)


def _rename(value, classes, types):
    """Class references, component types and `expr` text rewritten; a component's own classes shadow `classes`."""
    if isinstance(value, list):
        return [_rename(item, classes, types) for item in value]
    if not isinstance(value, dict):
        return value
    if "root" in value and "type" not in value and value.get("classes"):
        classes = {name: renamed for name, renamed in classes.items() if name not in value["classes"]}
    return {key: _rename_entry(key, item, classes, types) for key, item in value.items()}


COMMA = re.compile(r",\s+")


def _class_names(value, shadowed=frozenset()):
    """Every class name `value`'s nodes and `when` patches name, past components that define it themselves."""
    found = set()
    if isinstance(value, list):
        for item in value:
            found |= _class_names(item, shadowed)
    elif isinstance(value, dict):
        if "root" in value and "type" not in value:
            shadowed = shadowed | set(value.get("classes") or {})
        for key, item in value.items():
            if key == "class":
                found |= {name for name, _conditional in _refs(item)} - shadowed
            else:
                found |= _class_names(item, shadowed)
    return found


class Doc:
    """The document as it grows: classes, components and state, every name checked for a collision."""

    def __init__(self):
        self.classes, self.components, self.state = {}, {}, {}

    def _put(self, into, name, body, what):
        if name in into and into[name] != body:
            raise SystemExit(f"torture_home: {what} '{name}' collides with a different one")
        into[name] = body

    def _place_classes(self, raw, trees, instance):
        """Each class of `raw` into the one tree that uses it, or global as `<instance>_<class>`; returns the renamed."""
        users = {}
        for tree, body in trees.items():
            for used in _class_names(body["root"], frozenset(body.get("classes") or {})):
                users.setdefault(used, set()).add(tree)
        shared = {}
        for style, body in raw.get("classes", {}).items():
            if style[-1:].isdigit() and style[:-1] in users:   # a 3D ramp's step: a node names the ramp, the panel its steps
                self._put(self.classes, style, body, "class")
                continue
            owners = users.get(style, set())
            if len(owners) == 1:
                owner = trees[next(iter(owners))]
                owner["classes"] = {**owner.get("classes", {}), style: body}
            elif owners:
                shared[style] = f"{instance}_{style}"
                self._put(self.classes, shared[style], body, "class")
        return shared

    def imported(self, name, instance, pick=None, state=None, patch=None, **place):
        """Example `name` as component `pg_<instance>`, used once as `instance` and placed by `place`.

        `pick(root)` takes a part of its tree. A class one of its trees uses alone moves into that
        component's own `classes`; one several use stays global as `<instance>_<class>`. What a
        `use` wrote in (the `ha` library's `tile`, its classes) is shared by every page, unrenamed.
        """
        raw = _read(name, ".lumi.json")
        source = _inline(raw)
        own_components = list(raw.get("components", {}))
        types = {component: f"{instance}_{component}" for component in own_components}
        root = source["root"] if pick is None else pick(source["root"])
        root = root if patch is None else patch(root)
        # short: the panel stores a component's own class as `<component>.<class>`, at most 32 bytes
        page_name = f"pg_{instance}"
        trees = {page_name: {"root": {key: value for key, value in root.items() if key != "id"}}}
        trees.update({component: _globals(source["components"][component], instance)
                      for component in own_components})
        shared = self._place_classes(raw, trees, instance)
        for style, body in source.get("classes", {}).items():
            if style not in raw.get("classes", {}):
                self._put(self.classes, style, body, "class")
        for component, body in source.get("components", {}).items():
            if component not in own_components:
                self._put(self.components, component, _rename(body, {}, {}), "component")
        for tree, body in trees.items():
            self._put(self.components, types.get(tree, tree), _rename(body, shared, types), "component")
        for key, value in (state if state is not None else _read(name, ".state.json")).items():
            self._put(self.state, f"{instance}.{key}", value, "state key")
        return {"type": page_name, "id": instance, "width": "fill", "height": "fill", **place}


def _find(wanted):
    """A pick: the first node `wanted(node)` holds for, wrapped in a column."""
    def pick(value):
        if isinstance(value, dict) and wanted(value):
            return value
        items = value.values() if isinstance(value, dict) else value if isinstance(value, list) else []
        for item in items:
            if (found := pick(item)) is not None:
                return found
        return None

    def take(root):
        got = pick(root)
        if got is None:
            raise SystemExit("torture_home: a picked part is not in its example any more")
        # a component's root is a container, never another instance
        return {"type": "col", "width": "fill", "height": "hug", "children": [got]}
    return take


CLASSES = {
    "h_title": {"font": "title", "color": "fg"},
    # a menu key: lit while its page shows
    "mkey": {"height": "8mm", "padding": "1.5mm", "border-radius": "1.5mm", "background-color": "surface-2",
             "align": "center", "justify": "center", "color": "fg",
             "while": [{"state": "checked", "background-color": "accent", "color": "bg"},
                       {"state": "pressed", "background-color": "surface-3"}]}
}

# The menu key reads and writes the document's own `/page` from inside its scope. The value is an `expr`: a
# `{"param": "n"}` there writes the wrong key on the panel (render.wasm b55c171: key `k3`, value 1).
MENU_KEY = {"params": {"label": None, "n": None}, "root": {
    "type": "row", "class": "mkey", "checked": fv.calc("/page == n"),
    "on": {"tap": {"set": {"/page": fv.calc("n")}}},
    "children": [{"type": "label", "text": {"param": "label"}}]}}

# A breaker is on while its own `on` and the document's `/main` both are; a tap flips its own.
LIT = "on + /main == 2"
BREAKER = {"params": {"label": None, "amps": "16 A"}, "root": {
    "type": "row", "on": {"tap": {"set": {"on": fv.calc("1 - on")}, "emit": "toggle"}},
    "style": {"width": "fill", "height": "11mm", "padding": "1mm", "gap": "1mm", "border-radius": "1mm",
              "background-color": "surface-2", "align": "center",
              "while": [{"state": "pressed", "background-color": "surface-3"}]},
    "children": [
        {"type": "box", "checked": fv.calc(LIT),
         "style": {"width": "4mm", "height": "8mm", "border-radius": "0.8mm", "background-color": "danger",
                   "while": [{"state": "checked", "background-color": "ok"}]}},
        {"type": "col", "width": "fill", "gap": 0, "children": [
            {"type": "label", "text": {"param": "label"}, "width": "fill"},
            {"type": "label", "width": "fill", "style": {"font": "caption", "color": "muted"},
             "text": fv.pick(fv.calc(LIT), {"param": "amps"}, "off")}]}]}}

FUSES = [("Kitchen", "16 A"), ("Oven", "32 A"), ("Hob", "32 A"), ("Dishwasher", "16 A"),
         ("Washer", "16 A"), ("Dryer", "16 A"), ("Living", "16 A"), ("Bedrooms", "10 A"),
         ("Bath", "16 A"), ("Office", "16 A"), ("Garage", "16 A"), ("Garden", "10 A"),
         ("Heat pump", "20 A"), ("Wallbox", "32 A")]
FUSES_OFF = {7, 12}

PAGES = ["Home", "Energy", "House", "Mixer", "Flight", "Weather"]


def _page(number, *children):
    """A page is built only while `page` names it: a hidden node builds nothing, and pages on one key cost the dearest."""
    return {"type": "col", "id": f"pg{number}", "width": "fill", "height": "fill", "gap": "1mm",
            "hidden": fv.calc(f"page != {number}"), "children": list(children)}


def _fusebox():
    keys = [{"type": "breaker", "id": f"b{number}", "label": name, "amps": rating}
            for number, (name, rating) in enumerate(FUSES, 1)]
    return {"type": "col", "width": "34%",
            "style": {"background-color": "surface-1", "border-radius": "2mm", "padding": "1.5mm", "gap": "1mm"}, "height": "fill", "children": [
        {"type": "row", "width": "fill", "align": "center", "children": [
            {"type": "label", "text": "Fuse box", "class": "h_title", "width": "fill"},
            {"type": "row", "id": "rcd", "class": "mkey", "checked": fv.calc("main == 1"),
             "on": {"tap": {"set": {"main": fv.calc("1 - main")}, "emit": "main.toggle"}},
             "children": [{"type": "label", "text": fv.pick(fv.calc("main == 1"), "RCD on", "RCD tripped")}]}]},
        {"type": "row", "width": "fill", "height": "fill", "columns": 2, "gap": "1mm", "scroll": "y",
         "children": keys}]}


def _short_master(root):
    """audio_mixer's master meter without its cross-fade terms: scoped one level deeper, its parameter written into
    the meter's expression is 202 bytes, past the 200 an expression may be."""
    _find(lambda node: node.get("id") == "mix")(root)["children"][0]["db"] = fv.calc("master.v + max(max(ch1.fader.v, ch2.fader.v), max(ch3.fader.v, ch4.fader.v))")
    return root


def _overview(document, full):
    """Every ha_widgets_* card the overview can hold (`full`), or what fits the pool beside the other pages."""
    tiles = document.imported("ha_widgets", "ow", width="46%" if full else "60%")
    climate = document.imported("ha_widgets_climate", "oc")
    if not full:
        return _page(1, {"type": "row", "width": "fill", "height": "fill", "gap": "1mm", "children": [tiles, climate]})
    # this page leaves the card a third of its width: the set point comes before its keys, in a size that fits, and they wrap
    dial = _find(lambda node: node.get("class") == "panel" and "plus" in {child.get("id") for child in node["children"]})(
        document.components["climate_card"])["children"][0]
    minus, figure, plus = dial["children"]
    figure["children"][0]["style"] = {"font": "title"}
    dial.pop("when")
    for key in (minus, plus):
        key.update(width="8mm", height="8mm")   # a row that wraps would stretch a key without a height
    dial.update(wrap=True, children=[figure, minus, plus])
    header_state = {key: value for key, value in _read("ha_widgets_header", ".state.json").items()
                    if key.startswith("top.")}
    return _page(
        1,
        document.imported("ha_widgets_header", "oh", pick=_find(lambda node: node.get("id") == "top"),
                          height="hug", state=header_state),
        {"type": "row", "width": "fill", "height": "fill", "gap": "1mm", "children": [
            tiles,
            {"type": "col", "width": "fill", "height": "fill", "gap": "1mm", "children": [
                climate, document.imported("ha_widgets_light", "ol")]},
            {"type": "col", "width": "fill", "height": "fill", "gap": "1mm", "children": [
                document.imported("ha_widgets_media", "om"), document.imported("ha_widgets_readings", "or")]}]})


def build(full=False):
    """The document and its state; `full` puts every ha_widgets_* card on the overview, past the pool."""
    document = Doc()
    pages = [
        _overview(document, full),
        _page(2, {"type": "row", "width": "fill", "height": "fill", "gap": "1mm", "children": [
            document.imported("energy_house", "e"), _fusebox()]}),
        _page(3, document.imported("turntable_house", "t")),
        _page(4, document.imported("audio_mixer", "m", patch=_short_master)),
        _page(5, document.imported("flight_controls", "f")),
        _page(6, document.imported("weather-epaper", "w")),
    ]
    for number, _fuse in enumerate(FUSES, 1):
        document.state[f"b{number}.on"] = 0 if number in FUSES_OFF else 1
    document.state.update(page=1, main=1)
    # lumilangcheck scopes a repeat's `as` index inside a component (`w.k`) and asks for it; the panel reads the index
    document.state["w.k"] = 0

    header = {"type": "row", "width": "fill", "height": "hug", "gap": "1mm", "align": "center", "children": [
        {"type": "label", "text": "Torture home", "class": "h_title", "width": "fill"},
        *({"type": "menu_key", "id": f"k{number}", "label": title, "n": number}
          for number, title in enumerate(PAGES, 1))]}
    doc = {"lumilang": 1, "id": "torture_home" + ("_full" if full else ""),
           "classes": {**CLASSES, **document.classes},
           "components": {"menu_key": MENU_KEY, "breaker": BREAKER, **document.components},
           "root": {"type": "col", "width": "fill", "height": "fill", "padding": "1mm", "gap": "1mm",
                    "children": [header, {"type": "box", "id": "pages", "width": "fill", "height": "fill",
                                          "children": pages}]}}
    return doc, document.state


DOC, STATE = build()
EXTRA = {f"torture_home-p{number}.state.json": {**STATE, "page": number} for number in range(2, len(PAGES) + 1)}

if __name__ == "__main__":
    sys.exit(main(__file__, lambda: DOC, STATE, extra=EXTRA))
