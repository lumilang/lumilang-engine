#!/usr/bin/env python3
"""hero-calendar on the two 1-bit e-paper boards with the keyed board's system bar: nothing clipped, the words true.

    python3 lumilang/examples/hero-calendar/test_hero.py     # needs python3 lumilang/render_harness/build.py

Every scenario, TRMNL OG 800x480 @125 dpi and NM-EPD-420 400x300 @119 dpi, hearth-light mono, `--nav buttons` (a board
with keys gets the bar, which takes 38-40 px; render_harness draws none). Each visible label lies inside every
ancestor's box and 4 px inside the screen above the bar (its text at the face's measured advance); no label is cut by an
ellipsis or overlaps another; the scenario's own words are there and no wording of another; every pixel is black or white.
Smallest text and ink share are printed. @req UI-117
"""
import datetime
import importlib.util
import json
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).absolute().parent
ROOT = HERE.parents[2]
sys.path.insert(0, str(HERE.parent))
from _common import example_module  # noqa: E402

# weather-epaper's test holds the geometry helpers both e-paper examples are graded with
_location = importlib.util.spec_from_file_location("weather_epaper_test", HERE.parent / "weather-epaper" / "test_weather.py")
weather_test = importlib.util.module_from_spec(_location)
_location.loader.exec_module(weather_test)
box, inside, apart, read_png = weather_test.box, weather_test.inside, weather_test.apart, weather_test.read_png

MARGIN = 4
FONT_PIXELS = {"caption": 12, "label": 14, "body": 17, "title": 22, "numeral": 44, "display": 62}
# measured advance of one character in each face, px (monospace, rounded up)
ADVANCE = {"caption": 6.0, "label": 8.0, "body": 9.6, "title": 11.0, "numeral": 16.0, "display": 37.0}
BOARDS = (("800x480", 125), ("400x300", 119))
WRAPPING = ("h_name", "h_name_b")   # labels that wrap in a box: drawn as wide as the box
FAILURES = []

# what each scenario must show, (text, boards); the first scenario is the committed default state
BOTH = ("800x480", "400x300")
WIDE = ("800x480",)
EXPECT = {
    "normal": [("Mi", ("400x300",)), ("Mittwoch", WIDE), ("21.10.", BOTH), ("Grünabfälle", BOTH), ("Tagen", BOTH), ("2", ("400x300",)),
               ("Restmüll", BOTH), ("Do 22.10.", BOTH), ("in 3 Tagen", WIDE), ("Zahnarzt", BOTH), ("So 25.10.", BOTH),
               ("Regen", BOTH), ("11°", BOTH), ("99 %  16 km/h", BOTH), ("Haushalt", WIDE), ("Mo 19.10.", WIDE)],
    "tomorrow": [("21.10.", BOTH), ("Grünabfälle", BOTH), ("Do 22.10.", BOTH), ("in 2 Tagen", WIDE)],
    "today": [("21.10.", BOTH), ("Grünabfälle", BOTH), ("Do 22.10.", BOTH), ("Morgen", WIDE)],
    "unknown": [("Zahnarzt", BOTH), ("25.10.", BOTH), ("Sonntag", WIDE)],
    "twoday": [("11.11.", BOTH), ("Grünabfälle / Karton und Altpapier", BOTH), ("Fr 13.11.", BOTH), ("in 3 Tagen", WIDE)],
    "far": [("15.12.", BOTH), ("12", ("400x300",)), ("Dienstag", WIDE), ("Do 24.12.", BOTH), ("in 21 Tagen", WIDE)],
    "quiet": [("Keine Termine in den nächsten 14 Tagen", BOTH), ("Elternabend", BOTH), ("Di 22.12.", BOTH), ("in 19 Tagen", WIDE)],
    "empty": [("Keine Termine in den nächsten 14 Tagen", BOTH), ("Nichts weiter in 60 Tagen", BOTH)],
    "long": [("Elektro-Kleingeräte-Sammlung am Werkhof", BOTH), ("Kleingeräte-Sammlung", BOTH)],
    "longword": [("Elektrokleingerätesammlung", BOTH)],
    "crowd": [("Restmüll / Zahnarzt / Elternabend / 2 weitere", BOTH), ("Nichts weiter in 60 Tagen", BOTH)],
    "running": [("Klassenfahrt", BOTH), ("6.11.", BOTH), ("Sa 7.11.", BOTH), ("Morgen", WIDE)],
    "nowx": [("--", BOTH), ("Unbekannt", BOTH), ("Wetter fehlt", BOTH)],
    "offline": [("Kalender nicht erreichbar", BOTH), ("Regen", BOTH)],
    "partly": [("Wolkig", BOTH), ("14°", BOTH)],
}
ABSENT = {"normal": ["Wetter fehlt", "Nichts weiter in 60 Tagen", "Keine Termine in den nächsten 14 Tagen"],
          "offline": ["Nichts weiter in 60 Tagen", "Keine Termine in den nächsten 14 Tagen"]}


def check(ok, message):
    if not ok:
        FAILURES.append(message)
        print("FAIL  " + message)
    return ok


def state_file(scenario):
    return HERE / ("hero-calendar.state.json" if scenario == "normal" else f"hero-calendar-{scenario}.state.json")


def parent_indexes(nodes):
    """Each node's parent (None for a root) from the dump's depth-first order and depths."""
    latest, parents = {}, []
    for index, node in enumerate(nodes):
        parents.append(latest.get(node["depth"] - 1))
        latest[node["depth"]] = index
    return parents


def geometry_flags(scenario, size, dpi):
    """The flags both renderers take: the document and state drawn, the panel's size and density, the theme."""
    return ["--doc", str(HERE / "hero-calendar.lumi.json"), "--state", str(state_file(scenario)), "--size", size, "--dpi", str(dpi),
            "--theme", "hearth-light"]


def render(folder, scenario, size, dpi):
    prefix = Path(folder) / scenario
    harness = [sys.executable, str(ROOT / "plugin/host/harness.py"), "render", "calculator"]
    subprocess.run(harness + geometry_flags(scenario, size, dpi) + ["--display", "mono", "--nav", "buttons", "--dump", str(prefix), "--png", str(prefix)],
                   check=True, capture_output=True)
    dump = json.loads(Path(f"{prefix}-{size}.json").read_text())
    return dump["panel"], dump["widgets"], parent_indexes(dump["widgets"])


def flat(scenario, size, dpi, bar):
    """The screen above the bar as render_harness draws it for the 1-bit glass (the bar's icons are the firmware's)."""
    width, height = size.split("x")
    with tempfile.TemporaryDirectory() as folder:
        png = Path(folder) / "frame.png"
        subprocess.run([str(ROOT / "lumilang/render_harness/build/render_harness")] + geometry_flags(scenario, f"{width}x{int(height) - bar}", dpi)
                       + ["--color", "i1", "--theme-display", "mono", "--tick", "3000", "--out", str(png)], check=True, capture_output=True)
        return read_png(png)[2]


def drawn_box(node):
    """A one-line label's drawn box: its text at the face's advance, no wider than the box."""
    width = node["w"] if node["name"] in WRAPPING else min(node["w"], round(ADVANCE[node["font"]] * len(node["text"])))
    return node["x"], node["y"], node["x"] + width, node["y"] + node["h"]


def check_labels(tag, panel, nodes, parents, labels):
    screen = (0, 0, panel["w"], panel["h"] - panel["bar"])
    for index in labels:
        node = nodes[index]
        name = f"{tag}: \"{node['text']}\""
        check(not node["text"].endswith("..."), f"{name} is cut by an ellipsis")
        ink = drawn_box(node)
        check(inside(ink, screen, MARGIN), f"{name} within {MARGIN} px of the screen's edge or the bar, {ink}")
        ancestor = parents[index]
        while ancestor is not None:
            check(inside(ink, box(nodes[ancestor])), f"{name} outside its ancestor {nodes[ancestor]['name'] or nodes[ancestor]['type']} {box(nodes[ancestor])}")
            ancestor = parents[ancestor]
    for position, index in enumerate(labels):
        for other in labels[position + 1:]:
            check(apart(drawn_box(nodes[index]), drawn_box(nodes[other])), f"{tag}: \"{nodes[index]['text']}\" overlaps \"{nodes[other]['text']}\"")


def check_scenario(folder, scenario, size, dpi):
    tag = f"{scenario} {size}"
    panel, nodes, parents = render(folder, scenario, size, dpi)
    bar_top = panel["h"] - panel["bar"]
    labels = [index for index, node in enumerate(nodes) if node["type"] == "label" and node["text"] and not node["hidden"] and node["y"] < bar_top]
    texts = [nodes[index]["text"] for index in labels]
    check_labels(tag, panel, nodes, parents, labels)
    for text, boards in EXPECT.get(scenario, []):
        if size in boards:
            check(text in texts, f"{tag}: \"{text}\" is not on the screen")
    for text in ABSENT.get(scenario, []):
        check(text not in texts, f"{tag}: \"{text}\" must not be on the screen")
    frame = flat(scenario, size, dpi, panel["bar"])
    check(all(value in (0, 255) for row in frame for value in row), f"{tag}: every pixel black or white")
    black = sum(row.count(0) for row in frame) / 3   # three bytes a pixel
    smallest = min(FONT_PIXELS[nodes[index]["font"]] for index in labels)
    print(f"{tag}: {len(labels)} labels, ink {100 * black / (panel['w'] * bar_top):.0f}% of the screen, "
          f"smallest text {smallest} px = {smallest / dpi * 25.4:.1f} mm em")


def check_state_keys():
    """state_for answers every day of a season, with a weather reading, an unknown one and none, with the same keys."""
    generate = example_module("hero-calendar")
    keys = set(json.loads(state_file("normal").read_text()))
    readings = (None, generate.RAIN, {**generate.RAIN, "condition": "hail"}, {"condition": "sunny", "temperature": 9.6, "humidity": None})
    for offset in range(150):
        today = datetime.date(2026, 9, 1) + datetime.timedelta(offset)
        for weather, events in [(weather, events) for weather in readings for events in (generate.EVENTS, [], None)]:
            state = generate.state_for(today, events, weather, generate.ICONS, generate.CALENDAR)
            check(set(state) == keys and len(keys) == 26, f"{today}: state_for gives the committed {len(keys)} keys")
            check(all(len(state[key]) == generate.HORIZON for key in ("d_wd", "d_num", "d_mark"))
                  and all(len(state[key]) == generate.LIST_ROWS for key in state if key.startswith("l_")), f"{today}: the strip's days and the list's rows")


def check_scenarios_file():
    """The scenarios file holds each scenario's input and exactly the state file the example renders."""
    held = json.loads((HERE / "hero-calendar.scenarios.json").read_text())
    for scenario, entry in held["scenarios"].items():
        check(entry["state"] == json.loads(state_file(scenario).read_text()), f"{scenario}: scenarios.json holds the state file's state")


def check_weather_words():
    """Every condition's word fits the weather card's line on 800x480 (ten characters in its face) without a cut."""
    generate = example_module("hero-calendar")
    for code, word in generate.CONDITION_WORD.items():
        check(len(word) <= 10, f"weather word {code} {word!r} is longer than ten characters")


def check_rules():
    """What the screen does with a calendar: the keyword table, the horizons, an event over several days; no kind is known to the code."""
    generate = example_module("hero-calendar")
    day = datetime.date(2026, 10, 17)
    title = "Karton und Altpapier"
    check(generate.picture_of(title, {"karton": "box", "Papier": "bundle"}) == generate.BOX, "the first keyword of the table that the title holds wins, in any case")
    check(generate.picture_of(title, {"Papier": "bundle", "Karton": "box"}) == generate.BUNDLE, "and the table's order decides")
    check(generate.picture_of(title, {}) == generate.NEUTRAL and generate.picture_of("Zahnarzt", generate.ICONS) == generate.NEUTRAL, "no keyword, the neutral picture")
    try:
        generate.state_for(day, [], None, {"x": "bin-bag"}, "A")
        check(False, "a picture the document does not draw is refused")
    except ValueError:
        pass
    event = {"title": "Probe", "start": str(day + datetime.timedelta(generate.HORIZON - 1))}
    check(generate.state_for(day, [event], None, {}, "A")["h_state"] == 1, "an event on the strip's last day is the hero")
    state = generate.state_for(day, [{**event, "start": str(day + datetime.timedelta(generate.HORIZON))}], None, {}, "A")
    check(state["h_state"] == 0 and state["l_top"][0] == "Probe", "one a day later is not: the quiet card, and the list holds it")
    last = {**event, "start": str(day + datetime.timedelta(generate.LOOKAHEAD))}
    check(generate.state_for(day, [last], None, {}, "A")["l_top"][0] == "Probe", f"the list reaches {generate.LOOKAHEAD} days")
    check("Probe" not in generate.state_for(day, [{**last, "start": str(day + datetime.timedelta(generate.LOOKAHEAD + 1))}], None, {}, "A")["l_top"], "and no further")
    running = generate.state_for(day, [{"title": "Fahrt", "start": str(day - datetime.timedelta(1)), "days": 3}], None, {}, "A")
    check(running["h_state"] == 3 and running["l_due"][0] == "Morgen", "an event begun yesterday that runs three days is today's and tomorrow's")
    check(generate.state_for(day, [{"title": "Vorbei", "start": str(day - datetime.timedelta(1))}], None, {}, "A")["h_state"] == 0, "a past event is not shown")
    offline = generate.state_for(day, None, None, {}, "A")
    check(offline["h_state"] == 4 and offline["h_name"] == "Kalender nicht erreichbar" and offline["l_on"] == [0] * generate.LIST_ROWS
          and offline["d_mark"] == [0] * generate.HORIZON, "a calendar that cannot be read says so and shows no event")
    forever = generate.state_for(day, [{"title": "Dauer", "start": "2000-01-01", "days": 10**9}], None, {}, "A")
    check(forever["h_state"] == 3 and forever["d_mark"] == [1] * generate.HORIZON, "an event of a billion days is on every day of the screen, and read at once")
    crowd = generate.state_for(day, [{"title": name, "start": str(day)} for name in "ABCDE"], None, {}, "A")
    check(crowd["h_name"] == "A / B / C / 2 weitere" and crowd["h_cnt"] == 2, "five events on one day: three named, two pictures")


def verdict(size, dpi, state):
    """The renderer's result for the document in the board's 96 KB pool with `state` (None: no state), as render_harness says it."""
    flags = ["--doc", str(HERE / "hero-calendar.lumi.json"), "--size", size, "--dpi", str(dpi), "--theme", "hearth-light",
             "--theme-display", "mono", "--color", "i1", "--pool", "98304", "--verdict", "--out", "/dev/null"]
    run = subprocess.run([str(ROOT / "lumilang/render_harness/build/render_harness")] + flags + (["--state", str(state)] if state else []),
                         capture_output=True, text=True)
    result = json.loads(next(line for line in run.stderr.splitlines() if line.startswith("@@VERDICT ")).split(" ", 1)[1])["result"]
    check((run.returncode == 0) == (result == "ESP_OK"), f"{size}: the harness exits non-zero exactly when it refuses ({result}, exit {run.returncode})")
    return result


def check_state_required():
    """Without its state every page shows and the pool cannot hold the card: the panel must have the state before it builds. @req PWR-6"""
    other = HERE.parent / "weather-epaper" / "weather-epaper.state.json"
    for size, dpi in BOARDS[:1]:
        check(verdict(size, dpi, state_file("normal")) == "ESP_OK", f"{size}: the document builds in the 96 KB pool with its own state")
        check(verdict(size, dpi, None) == "ESP_ERR_NO_MEM", f"{size}: and is refused with no state")
        check(verdict(size, dpi, other) == "ESP_ERR_NO_MEM", f"{size}: and with the weather screen's")


def main():
    check_state_keys()
    check_scenarios_file()
    check_rules()
    check_weather_words()
    check_state_required()
    scenarios = sorted(EXPECT)
    for scenario in scenarios:
        check(state_file(scenario).exists(), f"{scenario}: {state_file(scenario).name} is committed")
    with tempfile.TemporaryDirectory() as folder:
        for scenario in scenarios:
            for size, dpi in BOARDS:
                check_scenario(folder, scenario, size, dpi)
    print(f"{len(scenarios)} scenarios x {len(BOARDS)} boards, {len(FAILURES)} failure(s)")
    return 1 if FAILURES else 0


if __name__ == "__main__":
    sys.exit(main())
