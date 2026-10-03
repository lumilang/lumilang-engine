# gaudi_house

A home's energy and its heat pump as one house in Gaudí's Barcelona, at
dusk: two screens of the same drawing. The energy screen lights the solar
roof, the inverter, the battery, the car and the grid; the heat pump screen
lights the heat pump, the two heating zones and the hot-water tank, and
leaves the other devices standing as silhouettes. A header with two tabs and
one large reading sits over both.

## What this demonstrates

- **A free palette drawn as shapes.** Every colour is a hex value in a class;
  no theme token is used. The house is about 200 polygons and lines in ten
  `shapes` widgets, so the scene costs the pool ten widgets, not two hundred.
  A plaque that carries a reading is that reading's own box instead, a
  rounded rectangle with a tile-coloured rim, so its text sits on a ground
  the widget paints.
- **One canvas, two panels.** Each shape is a full-size child of its group,
  its points in percent of a 480 x 268 design canvas. On a wide panel the
  scene box is 760 px wide, the same aspect, so the ellipses stay round.
- **The motifs are the devices.**

  | Device | Drawn as |
  |---|---|
  | Solar array | the right half of Casa Batlló's dragon-back roof: thirteen indigo scale tiles |
  | Roof | green, pink and blue scales, a spine of round vertebrae, the turret with its four-armed cross, and Casa Milà's mushroom chimneys |
  | Home | the facade: oval bone-framed windows with mask balconies, bone columns, trencadís fragments, and the reading on a cream plaque |
  | Inverter, battery, wallbox, car | inside a catenary-style garage arch ringed with trencadís; the battery's fill follows its charge |
  | Grid | a leaning bone column with a mushroom crown, as in Park Güell |
  | Heat pump | a Park Güell gatehouse with a mushroom roof and a rosette fan |
  | Hot-water tank | a copper tank in the ground-floor loggia |
  | Flows | vines with leaves and arrowheads |

- **A vine says how much and which way.** Each flow is a dark under-stroke
  and a coloured stroke. Their classes step the width at 2 and 6 kW, so a
  flow is thin, medium or thick. Each end carries three arrowheads, one per
  width, and each is shown only in its own band. A flow under 0.05 kW is
  hidden. The battery and grid vines have a head at both ends, and a
  direction key picks which one shows.
- **Either is a sum, both is a product.** Expressions have no `||`. A
  `hidden` that should hold when either of two things is true adds two
  0/1 terms: `(ev_kw < 0.05) + (ev_plugged < 1)` is non-zero when either
  one is. One that needs both multiplies them: `ev_present * ev_plugged < 1`
  hides the cable unless a car is there and plugged in.

## State

Both documents read the same state; each ignores the other's keys.

| Key | Unit | Meaning |
|---|---|---|
| `pv_kw` | kW | solar power |
| `inv_kw` | kW | inverter output |
| `bat_pct` | % | battery charge, also the height of its fill |
| `bat_kw` | kW | battery power, as a magnitude |
| `bat_dir` | +1 / -1 | +1 charging (the vine points into the battery), -1 discharging |
| `grid_kw` | kW | grid power, as a magnitude |
| `grid_dir` | +1 / -1 | +1 importing (red), -1 exporting (green); the header's words and colour follow it |
| `home_kw` | kW | the house's own draw |
| `ev_present`, `ev_plugged` | 0 / 1 | whether a car is in the garage, and whether it is plugged in |
| `ev_kw` | kW | charging power |
| `ev_soc` | % | the car's charge |
| `hp_on` | 0 / 1 | the heat pump is running |
| `hp_kw` | kW | the heat pump's power |
| `z1_t`, `z2_t` | °C | each zone's temperature, in the header |
| `z1_sp`, `z2_sp` | °C | each zone's setpoint, on its plaque |
| `dhw_t` | °C | the hot-water temperature |
| `z1_on`, `z2_on`, `dhw_on` | 0 / 1 | which circuits the heat pump is serving: a vine runs to each, and a zone's windows glow |

The car has four states, read from three keys:

| State | Keys | Drawn |
|---|---|---|
| No car | `ev_present` 0 | an empty bay and "No car" |
| Parked | `ev_present` 1, `ev_plugged` 0 | the car, its charge and "not plugged" |
| Plugged in | `ev_plugged` 1, `ev_kw` under 0.05 | the cable to the wallbox and "plugged in" |
| Charging | `ev_plugged` 1, `ev_kw` 0.05 or more | the cable, the power, "charging", and a vine up the arch to the wallbox |

## Palette

| Role | Colours |
|---|---|
| Sky, a ramp | `#0f2a4a` to `#2a6a8c`; header `#0b1c30`; tabs `#1d3a58`, the open one `#7fe3d8` |
| Stone and bone | `#efdfbd`, `#dcc597`, `#f4ead6`, outlined in `#8c6a42`; plaques `#fff8e8` with ink `#2a1a10` |
| Trencadís | turquoise `#2ec4b6`, ochre `#e3a32e`, cobalt `#2f5fc4`, coral `#f0715c`, sea green `#3fa37a`, white `#fbf6ea`, rose `#e98fa6` |
| Roof and solar | `#2b6f6a`; solar scales `#1c2b6e` lined `#6f8fe0` |
| Ground and garage | terracotta `#8a3a22`; interior `#2a1f33` |
| Flows | solar `#ffd23f`, battery `#5ff0d8`, home `#ffb36b`, car `#8fc4ff`, heating `#ff8a3d`, hot water `#ff5e8a`, under a dark vine `#132018`; leaves `#7fcf5a` |
| Grid | export `#7fe89c`; import `#ff6f61` as a vine, `#ffc6bf` as text |
| Silhouettes | `#4b6680` on the sky, `#4a3f58` in the garage, `#5b6c7c` on the roof, `#cdbb98` in the loggia |

The readings in the garage sit on its dark interior, which a `shapes` group
paints rather than the labels' own boxes; each such label carries a `note`
naming the ground it is read on.

## The tabs

A tap on a tab emits `screen.energy` or `screen.heatpump`, and the server
answers by sending the other document, so the panel holds one screen at a
time. A single document could hold both views and switch them on the panel
with no round trip: a tab's `set` writes a `view` key and each view's
`hidden` reads it. That costs holding both views parsed at once, whichever
is showing: more than either figure below, less the house they share.

## What it costs

Measured on a 32-bit build of the renderer, at 480x320:

| | Energy | Heat pump |
|---|---|---|
| Widgets | 60 | 52 |
| Polygons and lines | 224, 120 of them trencadís tiles | 180, 110 of them tiles |
| Document text, minified | 52,360 B | 40,364 B |
| The document's own memory, live / peak | 48,189 B / 48,345 B | 36,227 B / 36,299 B |
| LVGL pool, used / high-water | 22,032 B / 23,500 B | 19,816 B / 21,920 B |

The pool is well inside a panel's. The document's own memory is not: it is
held in the panel's internal RAM for as long as the screen is up, and the
panel keeps 23 KB of internal RAM back from any document, so the energy
screen needs about 72 KB free when it arrives. That is about as much
internal RAM as a running panel has to give, beside its network and display.
An example may exceed a board's limits; this one is drawn to be looked at.

What the memory goes on, energy screen: the flows are 34 shapes but about
14.4 KB, because every arrowhead and vine carries its own conditions; each
trencadís tile is about 100 B, so the 120 tiles are about 12 KB. A
panel-ready variant would draw one arrowhead size per end (6.2 KB less), lay
each band of tiles as one strip polygon rather than a polygon per tile
(7.0 KB less for the ground, the header band and the arch; 35.0 KB with
both), and drop the silhouettes of the devices a screen is not about.

## Look at

On the energy screen, solar runs as a yellow vine from the roof tiles into
the inverter, the battery fills to its charge, and the header reads green
while exporting. In the worst case every vine is thick and red runs from the
grid column under the house. On the heat pump screen the windows of a heated
zone glow, and orange vines climb from the gatehouse to each zone.
