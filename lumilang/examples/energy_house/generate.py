#!/usr/bin/env python3
"""Generate energy_house.lumi.json - a home's solar, battery and grid as a
cut-away house: PV on the roof, inverter and battery under it, the house's
own draw, the grid outside the wall, and a link between each pair whose dots
run the way the power does. A round panel gets the same four readings as a
cross round one junction.

State is what Home Assistant delivers: signed power in kW (battery positive
while it charges, grid positive while it imports), state of charge in
percent, the sun's elevation in degrees. Nothing is formatted or split by a
server; the links read the sign themselves.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import _house as h  # noqa: E402
from _common import main  # noqa: E402

PV, INV, BAT, LOAD, GRID = (17, 29), (17, 55), (17, 85), (52, 55), (86, 55)   # stage positions
KW = (-9.9, 9.9)    # the widest reading a signed power reserves
NIGHT = {"expr": "sun_elevation <= 0"}
DAY = {"expr": "sun_elevation > 0"}
# The battery is the one control: a tap asks the server to charge it from the grid, or to stop.
CHARGE = {"checked": {"$": "grid_charge"}, "on": {"tap": "battery.grid_charge"},
          "style": {"border_radius": "1mm", "border_width": 0,
                    "while": [{"state": "checked", "background_color": "accent_container"},
                              {"state": "pressed", "background_color": "surface_3"}]}}


def sky(at):
    """The sun while it is up, the moon while it is not."""
    return [h.tile(h.sun(), at, cls="h_sky", hidden=NIGHT), h.tile(h.moon(), at, cls="h_sky", hidden=DAY)]


def grid_words(at=None):
    """Which way the grid runs, in a word: the reading keeps its sign."""
    crisp = {"color": "fg"}   # a word alone carries the direction on a one-frame panel
    return [h.word("import", at=at, style=crisp, hidden={"expr": "grid_power <= 0"}),
            h.word("export", at=at, style=crisp, hidden={"expr": "grid_power >= 0"})]


def rect_stage():
    links = [
        h.link("pv_link", PV, INV, "pv_power", "warn"),
        h.link("battery_link", INV, BAT, "battery_power", "ok"),
        h.link("inverter_link", INV, LOAD, "pv_power - battery_power", "accent"),
        h.link("grid_link", GRID, LOAD, "grid_power", "cool"),
    ]
    stations = [
        h.station(INV, h.inverter()),
        h.station(BAT, h.battery("battery_soc"), id_="battery", **CHARGE,
                  right=[h.reading("battery_soc", "%", 0, 100, step=1),
                         h.reading("battery_power", "kW", *KW, when={"compact": {"hidden": True}})]),
        h.station(LOAD, h.plug(), below=h.reading("load_power", "kW", 0, 9.9)),
        h.station(GRID, h.pylon(), below=h.reading("grid_power", "kW", *KW)),
    ]
    attic = h.reading("pv_power", "kW", 0, 9.9, at=[30, 30], hidden={"expr": "pv_power <= 0"})
    return h.stage([h.house("pv_power"), *links, *sky([8, 11]), *stations, attic, *grid_words([86, 81])],
                   padding="1mm")


def round_stage():
    """A round panel drops the house and the inverter: four arms meet at one junction."""
    hub, top, left, right, low = (50, 50), (50, 24), (30, 50), (72, 50), (50, 76)
    arm = lambda id_, a, b, p, ink: h.link(id_, a, b, p, ink, steps=(0, 2.5))  # noqa: E731
    arms = [arm("pv_arm", top, hub, "pv_power", "warn"), arm("battery_arm", hub, left, "battery_power", "ok"),
            arm("grid_arm", right, hub, "grid_power", "cool"), arm("load_arm", hub, low, "load_power", "accent")]
    return h.stage([
        *arms,
        h.rect(list(hub), "1.2mm", "1.2mm", background_color="fg", border_radius="1mm"),
        h.beside((50, 14), *sky((0, 0)), h.reading("pv_power", "kW", 0, 9.9)),
        h.beside((50, 87), h.tile(h.plug(), cls="h_sky"), h.reading("load_power", "kW", 0, 9.9)),
        h.tile(h.battery("battery_soc"), (19, 47), "battery_r", cls="h_key_r", **CHARGE),
        h.reading("battery_soc", "%", 0, 100, step=1, at=[23, 68]),
        h.tile(h.pylon(), (82, 46), cls="h_sky"),
        h.reading("grid_power", "kW", *KW, at=[77, 66]),
    ], on_round=True)


def build_doc():
    return h.document("energy_house", rect_stage(), round_stage())


def state(**over):
    base = {"pv_power": 0, "battery_power": 0, "battery_soc": 50, "grid_power": 0,
            "load_power": 0, "sun_elevation": 35, "grid_charge": 0}
    return {**base, **over}


# A sunny noon: PV runs the house, charges the battery and exports the rest.
NOON = state(pv_power=4.6, battery_power=1.8, battery_soc=72, grid_power=-1.4, load_power=1.4)
CASES = {   # energy_house-<case>.state.json
    "night": state(battery_power=-0.6, battery_soc=41, load_power=0.6, sun_elevation=-24),
    "import": state(pv_power=0.3, battery_soc=8, grid_power=3.1, load_power=3.4, sun_elevation=6),
    # Asked to charge from the grid: the inverter link turns round and feeds the battery.
    "charge": state(pv_power=0.3, battery_power=2.0, battery_soc=8, grid_power=5.1, load_power=3.4,
                    sun_elevation=6, grid_charge=1),
    "idle": state(battery_soc=100, sun_elevation=-40)}

EXTRA = {f"energy_house-{case}.state.json": reading for case, reading in CASES.items()}

if __name__ == "__main__":
    sys.exit(main(__file__, build_doc, NOON, extra=EXTRA))
