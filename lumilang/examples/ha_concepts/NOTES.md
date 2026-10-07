# ha_concepts

Home Assistant widgets drawn as concepts native to two design languages rather than one tile re-skinned twice.
Material (the `enamel` theme direction): the tile is the control, tonal fills instead of shadows, a large value
over a small label, and shape as state. Glass (`lumen`): tall capsules whose fill is the value, round toggles on
one platter, artwork bleeding into the glass, big numerals, and light that follows state. Each concept is its own
document, drawn in several states side by side at its cell size on a 3.5-inch grid of 2 columns and 3 fixed rows
(one cell is 33.4 x 13.4 mm). Four more documents compose a home page for each look at 480x320 and 800x480. This
example's own document is the Material home at 480x320.

| Document | Concept | Keys it draws from |
|---|---|---|
| `ha_concepts` | Material home, 480x320: level tile, dial, chips | `ml.*`, `md.*`, `ms.*` |
| `ha_concepts-material-home-800` | Material home, 800x480: player, level, dial, glance, chips, energy, blind | `mp.*`, `ml.*`, `md.*`, `mw.*`, `ms.*`, `me.*`, `mc.*` |
| `ha_concepts-glass-home-480` | Glass home, 480x320: capsule, numerals, toggle cluster | `gl.*`, `gc.*`, `gk.*` |
| `ha_concepts-glass-home-800` | Glass home, 800x480: Now Playing, twin capsules, stack, cluster, numerals, blind | `gp.*`, `gl.*`, `gs.*`, `gk.*`, `gc.*`, `gv.*` |
| `ha_concepts-material-light-level` | The tile is the dimmer | `lva.*` to `lvc.*` |
| `ha_concepts-material-light-tone` | Level beside a white group and colour chips | `lta.*`, `ltb.*` |
| `ha_concepts-material-climate-dial` | A large dial with a morphing thumb | `dla.*`, `dlb.*` |
| `ha_concepts-material-media` | Expressive player with a play FAB | `pla.*` to `plc.*` |
| `ha_concepts-material-cover` | The fabric is the value | `sha.*` to `shd.*` |
| `ha_concepts-material-scenes` | Chips and a FAB | `cha.*`, `chb.*` |
| `ha_concepts-material-energy` | One big number and a split bar | `ena.*` |
| `ha_concepts-material-weather` | A glance | `wxa.*` |
| `ha_concepts-glass-light-capsule` | A tall capsule on a platter that takes the lamp's tone | `cpa.*` to `cpc.*` |
| `ha_concepts-glass-light-twin` | Twin capsules: brightness and white | `twa.*` to `twc.*` |
| `ha_concepts-glass-cluster` | Round toggles on one platter | `cla.*`, `clb.*` |
| `ha_concepts-glass-climate` | Big numerals, dragged up and down | `nma.*`, `nmb.*` |
| `ha_concepts-glass-nowplaying` | Now Playing, the artwork bleeding into the glass | `npa.*`, `npb.*` |
| `ha_concepts-glass-cover` | A capsule the fabric hangs in | `hca.*`, `hcb.*` |
| `ha_concepts-glass-scenes` | The platter lights with the active scene | `sca.*`, `scb.*` |
| `ha_concepts-glass-energy` | Numerals and three rings | `rga.*` |
| `ha_concepts-glass-stack` | A smart stack of weather and clock cards | `sta.*` |

## What this demonstrates

- **The tile is the control.** A level tile, a blind and a capsule are each one `box` carrying a vertical `drag`.
  The fill is a `polygon` inside that box with `clip` on, so the box's rounded corners cut it. A whole-tile drag
  is `relative`, so a tap on the icon inside it still switches the light. While a finger holds it, the drag's
  `pressed` key drives a `while` look: a corner radius changes, a thumb turns into a circle, the glass warms.
- **Shape as state.** Corner radius is a `while` look. A Material tile is squarer when off, softer when on and
  squeezed while held. A FAB is round while paused and squares off while playing. A picked chip goes pill-shaped.
- **Light follows state without thinning the glass.** A lit Glass platter keeps its frosted fill. A tone layer
  between the platter and its content fades in, so text on the platter stays legible over a bright glow.
- **Artwork that bleeds.** The art is drawn 1:1, sharp. Behind it lies a 64x26 `RGB565A8` picture of the same
  colours, stretched across the platter, its alpha falling to nothing at every edge, under a part-opaque scrim.
  The server bakes that picture with the art.
- **Big numerals that fit.** The Glass setpoint is `display` text, one step smaller on a `wide` panel through a
  class `when`, so the degree sign still fits a 7-inch cell.
- **One state, one theme message per look.** Every concept's keys carry their own prefix, so one state file serves
  all 21 documents. Send `ha_concepts-enamel-dark.theme.json` (or `-light`) before a Material document, and
  `ha_concepts-lumen-dark.theme.json` (or `-light`) before a Glass one. Without the theme message, the panel draws
  them in its own colours.

## What it costs

Measured on a 64-bit host. Instructions are for a state change and the 30 frames after it. A drag step is the
dragged key moved by one step, which is what a finger writes locally. The Home Assistant integration's own
Material and Glass tiles switch at 2.1 M and 2.7 M. Several concepts here cost more, and they are kept as
designed:

| | document | invalidated px | instructions |
|---|---|---|---|
| Material level tile switched off | `ha_concepts` | 58,436 | 3.85 M |
| Material level, one drag step | `ha_concepts` | 30,597 | 1.90 M |
| Material dial, one drag step | `ha_concepts` | 7,436 | 1.90 M |
| Material chip picked | `ha_concepts` | 66,612 | **5.90 M** |
| Glass capsule light switched off | `ha_concepts-glass-home-480` | 397,110 | **18.4 M** |
| Glass capsule, one drag step | `ha_concepts-glass-home-480` | 10,920 | 2.60 M |
| Glass cluster disc switched on | `ha_concepts-glass-home-480` | 21,701 | 3.34 M |
| Glass numerals, one drag step | `ha_concepts-glass-home-480` | 7,332 | 1.49 M |
| Glass volume over the art bleed, one drag step | `ha_concepts-glass-home-800` | 3,441 | 2.69 M |
| Material volume, one drag step | `ha_concepts-material-home-800` | 3,984 | 1.60 M |

The Glass switch is the most expensive. Its tone layer fades in over 300 ms across the whole platter, over the
cached glow wall; the renderer copies what lies under the tone layer once, so each frame blends the tone layer and
what lies over it (26.6 M before that copy). The Material chip's radius
morph runs 200 ms. A look with no duration would cost one frame. Opening a home costs 16.8 M (Material, 480x320),
53.4 M (Glass, 480x320), 48.5 M (Material, 800x480) and 154 M (Glass, 800x480: the glow wall, the art and its
bleed). LVGL's pool after drawing, used (high-water), 64-bit host: 26.4 KB (29.1 KB) and 30.5 KB (34.7 KB) at
480x320; 53.6 KB (57.2 KB) and 53.8 KB (60.5 KB) at 800x480. The Glass 800x480 home is 72 KB of document, most
of it the 128 px art inline; a server sends real art as a link.

## Limits met, and what was done instead

- A box's ordinary children are not cut at its rounded corners, only its polygons and lines are, so fills and slats
  are polygons.
- A polygon's `opacity` is drawn only inside a `shapes` group, which is not clipped, so the level fill is solid and
  the reading sits on a tonal tag.
- A picture that is scaled loses its corner radius, so the art is drawn at its own size.
- `border_radius` rounds all four corners. A connected button group keeps a 2 mm gap and rounded inner corners.
- A lamp's own RGB colour cannot be named: a document names theme tokens. The colour chips are `light`, `heat` and
  `cool`.
- A stretched picture is not smoothed, so the art bleed is sent at about an eighth of the platter's pixels and
  pre-blurred.

## Look at

Material: a dark teal home whose ceiling tile is filled amber to 72 % with its reading on a tag, a heat dial at
21.5 and three scene chips beside a round power FAB. Glass: frosted platters over a blue glow, an amber capsule
on a warm-tinted platter, big 21.5 numerals, and a row of round toggles, two of them lit. In each concept
document, compare the columns: off, on, held.
