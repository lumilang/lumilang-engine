# stone

Five stone surfaces, each lit from one stated direction, each carrying an application made of that stone: the controls are
cut into it or raised from it, and every edge and shadow follows the light the wall is lit by. A scene board on cleft slate,
kitchen timers on terrazzo, a hotel bathroom control on veined marble, a house number and bell on a granite plate, and a
sundial set into a limestone floor. The wall recipes are in `lumilang/examples/_stone.py`, the recesses, keys and lettering in
`lumilang/examples/_stone_ui.py`, and `generate.py` builds the documents.

## What it is drawn from

Stone shows its surface by the way light leaves it, so the recipes draw the light first and the stone second.

- **Raking light makes relief.** A face lit from a low angle shows every lip as a bright edge on the side that
  faces the light and a dark strip on the other; overhead light flattens the same stone. Each recipe takes a
  `Light(bearing, height)`, and every lip, pit and cast shadow is computed from it: a relief of `r` mm casts a
  shadow `r / tan(height)` long, away from the light, so all of them agree.
- **Cleft slate** is split along planes, not cut: flat slabs with straight, slightly tilted edges and a tone that differs from
  slab to slab. **Limestone flags** are laid in courses of unequal length with joints that do not line up, each pitted at random.
- **Terrazzo** is chips of two sizes set in a dark binder and ground flat, so the chips are flat with a glossy sheen
  and the only shadows are short ones from the brass dividers. **Marble** is pale, with a few long veins that
  branch and thin out, and cracks whose two lips take the light on opposite sides.
- **A recess** is read by the shadow inside the cut: the wall facing the light is dark because the stone above it
  blocks the light, and the wall facing away takes a thin bright lip. **A raised key** is the opposite: a lit
  edge on the side the light reaches, a dark edge on the other, and a shadow cast away from the light. Press it and it
  sinks flush, so the shadow goes and the two edges swap.
- **Lettering** cut into stone is read by the same shadow, a hair of it along the edge that faces the light,
  and often filled with brass; it is not white type laid on a card.

## What it demonstrates

- **One light, stated once, drives every shadow.** A recipe takes a `Light` and a `Panel` (the glass in mm, because a
  strip is placed in percent and a millimetre needs the size), and returns the wall and its classes. The application's `Kit`
  takes the same `Light`.
- **Controls that belong to the material.** `Kit.well` and `Kit.basin` are recesses with a floor darker than the stone, opaque
  except on slate and the plaque (78 and 85 %, so a crack or a fleck shows faintly), so next to no stone runs under a reading;
  `Kit.slab` and `Kit.pebble` are raised keys; `Kit.engraved` is lettering with its cut wall. A key that is on is pushed in,
  with a brass bar under its letters.
- **A shadow that stays beside its object.** A key stands 0.25 mm above the stone, so its shadow is 0.3 to 0.5 mm (2 to 3 pixels
  at 150 dpi) from it, with a fainter halo a little wider round the whole key: softer, not longer. A recess is 0.6 mm deep, with its
  shadow a darker core and a fainter, wider fall-off behind it. Nothing floats away from its object.
- **A press you can see.** A key's bevel, shadow and face are widgets inside the tappable box, so they take its press: the
  shadow goes, the lit and dark edges swap and the face darkens. (A shape does not see its ancestor's press, a widget does.)
- **Hierarchy.** One reading is the hero in the largest type, cut into a recess and, where the contrast allows, in brass
  (`light`); the rest are small and in the quiet tone. Brass is for numerals only: on a dark floor it is below the contrast a label needs.
- **The same seed gives the same stone** on every panel and every start. Flags, pits, chips and specks are a
  `repeat` of boxes whose positions come from the seeded `rand()`, so the document stores no pixels; the few
  irregular shapes (a slate slab, a vein, a terrazzo chip) are written out by the generator from the same seed.
- **Light that follows state.** The `daylight` floor's ground is one of three baked tonal ramps picked by a `class` from
  `sun_az`, the value Home Assistant's sun entity reports, so the side of the room the sun is on stands a step lighter and the
  cache repaints only when the ground changes. The sundial's bead reads `sun_az` and `sun_el`: its bearing round the dial and its
  height in from the rim. Nothing else on the floor moves, so the floor stays plain stone.
- **An e-paper twin of each.** `ink=True` keeps the structure and drops what two inks cannot show: the soft light
  pool, the translucent shade and every grey go; a recess is paper in an ink edge thickest on the shadowed side, a key is paper
  in an outline with a hard shadow, and a pushed-in key has a heavier frame. The twins are documents and are checked, not rendered.

## The applications

| Stone | Application | Light | Hero | Controls (touch target, mm) |
| --- | --- | --- | --- | --- |
| `slate` | six-scene board, 480x320 | upper right, 35 degrees | the chosen scene's name in a recess | six keys 20 x 11.5, 3 apart; the chosen one pushed in |
| `terrazzo` | three kitchen timers, 800x480 | from above, 70 degrees | the time left, in a recess above its brass divider | start or pause key 36 x 14 under it |
| `marble` | hotel bathroom control, 480x480, light theme | upper left, 60 degrees | the set point in a round basin with a heat-coloured arc | two pebbles 12 across, 22 apart |
| `plaque` | house number and bell, 480x320 | upper left, 40 degrees | the number, cut deep | bell pebble 16 across |
| `daylight` | sundial in the floor, 480x320 | the window in the top edge | the bearing, with the bead on the dial | none (reading only) |

## The recipes

| Recipe | Wall for | Parameters |
| --- | --- | --- |
| `slate` | the scene board | `columns`, `rows`, `relief_millimetres`, `gap_millimetres`, `tilt`, `cleft_lines` |
| `terrazzo` | the timers | `small`, `large`, `dividers`, `gloss`, `palette` |
| `marble` | the bathroom | `veins`, `branches`, `cracks`, `clouds` |
| `plaque` | the door plate | `bevel_millimetres`, `specks` |
| `daylight` | the floor | `rows`, `blocks`, `dimples`, `azimuth`, `rotated` |

Every recipe also takes `seed`, `mode` (`dark` or `light`: a document cannot ask the theme which it is, so shade is
`bg` on a dark theme and `fg` on a light one), `rung` (how far up the theme's surface ladder the stone sits) and `ink`.
Colours are theme tokens only. `Kit(light, mode, ink, floor, face)` takes the rank of the recess floor and of the key face in
the tonal ladder, and `radius`, `depth` (0.6 mm), `lift` (0.25 mm) and `floor_opacity`.

## What it costs

First draw of the whole screen, then the cost of a state change; 1 frame is 2.5 M instructions. The c3 has no
cache, so the stone under a label that changes is drawn again; the s3 numbers are with PSRAM, where the wall is drawn once into a
cache of width x height x 2 bytes. A plain ramp ground of the same size is 7.8 frames on a 480x320 c3 and 19.3 on an 800x480 one.

| Stone | Document | c3 first draw | s3 first draw | State change c3 / s3 | c3 heap | PSRAM cache |
| --- | --- | --- | --- | --- | --- | --- |
| slate | 22.6 KB | 58.1 M, 23.2 frames | 46.7 M, 18.7 | 35.3 M, 14.1 / 11.0 M, 4.4 (scene) | 18.7 KB | 307 KB |
| terrazzo | 13.1 KB | 66.5 M, 26.6 | 58.5 M, 23.4 | 7.9 M, 3.2 / 1.1 M, 0.4 (a timer) | 12.1 KB | 768 KB |
| marble | 20.6 KB | 128.2 M, 51.3 | 112.4 M, 44.9 | 10.4 M, 4.1 / 1.5 M, 0.6 (set point) | 13.3 KB | 461 KB |
| plaque | 7.5 KB | 26.0 M, 10.4 | 22.5 M, 9.0 | none (binds no state) | 8.0 KB | 307 KB |
| daylight | 8.0 KB | 31.3 M, 12.5 | 23.9 M, 9.5 | 2.6 M, 1.0 / 1.0 M, 0.4 (the sun) | 12.1 KB | 307 KB |

Against the bare wall the application adds 1 to 4 frames to the first draw on a c3 and 5 to 10 KB of heap, a key being about ten widgets
(a shadow and its halo, two bevels, its face, the same again pushed in, a bar and its lettering). The scene change on slate is dear on
a c3 (14 frames, 4 on an s3) because its six keys are two repeats of one key, whose pushed-in look is an expression on the repeat's
index; six keys written out with a plain condition each changed a scene in 4 frames on a c3, but six copies of one key are what the
documents' best-practice check refuses. Marble is bound by drawing time (51 frames to draw once, so on a c3 it wants a screen that
rarely changes). Terrazzo is the cheapest large stone: 12 KB of heap for 800x480. The e-paper twins are lighter (no pool, no
translucent layers) and were not costed.

## Touch and fit

The wells take the width their parent leaves and the keys are fixed in millimetres, so each document lays out on the 3.5 inch
480x320 (165 dpi, 74 x 49 mm), the 7 inch 800x480 (133 dpi) and the 4 inch 480x480 (170 dpi) as well as at the 150 dpi the
renders are drawn at. The keys are 20 x 11.5 mm (scenes, 3 mm apart), 36 x 14 mm (timers), 12 mm across (the two marble pebbles,
22 mm apart) and 16 mm across (the bell); the smallest is 11.5 mm, above the 10 mm a primary control gets, and a key's touch box is
its whole box, shadow margin included. The ground behind a label measures 5.9:1 or better against its text; most are 7 to 12.
The documents are refused on the 240 px boards, where their widgets are over the budget.

## Look at

`stone-*.png` are the colour renders at 150 dpi, one a document: the dark theme, and the light one for the marble. The contact sheet in
`research/stone-2026-10/` shows them with a true 1-bit twin of each.

- **Shadows agree.** In `slate` every key stands lit on its top and right with a close shadow down and to the left, and every
  recess is dark along its top and right edges. In `plaque` and `marble` it mirrors: shadows fall down and to the right. In
  `terrazzo` the light is overhead, so a key's shadow is short and straight down.
- **A pushed key.** In `slate` the scene that is on is pushed in, with its bevel turned over, no shadow and a brass bar under its
  letters; press any other key and it does the same while the finger is down. The `terrazzo` timer that is running is the same.
- **The sundial.** The bead is where the sun is, at its bearing round the dial and its height in from the rim, with south up and the
  window side at the top of the dial. The limestone is plain: there is no patch of window light on it.
- **Where it stops.** The `marble` veins are thin because a stroke is a polygon of a few points, and read more as hairline cracks
  than as soft veining. `terrazzo` chips are flat polygons: they have no thickness to light. The recesses are rectangles with square
  corners, a mason's cut, and read as dark panels set in the stone more than as hollows; the engraved echo of the lettering is a
  hair of shade at this size. There is no keypad or clock face: at about ten widgets a key they are more than a c3 has free.
