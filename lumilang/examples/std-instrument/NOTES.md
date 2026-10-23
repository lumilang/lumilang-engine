# std-instrument

A machined thermostat for a round panel: a steel bezel with a knurled edge
and a sunburst dial, applied batons, an orange lance on the setpoint, and a
domed centre button that switches between heating and eco. The bezel,
batons, lance and dome are parts of the standard library `std`; the rest of
the face is written out.

## What this demonstrates

- **A library part takes its colours as parameters.** `std`'s parts draw in
  theme colours unless told otherwise; this face passes its own steel greys,
  so it looks as the face did before it used the library.
- **A part fills the box it is placed in.** Each one is placed at the full
  face, centred; the dome draws its button in the middle 38 % of that box,
  and the soft shadow falls around a disc 80 % wide.
- **A bound value passes in as a parameter.** The lance's `needle` carries
  `{"$": "sp"}`, read in the document's own scope, so the lance follows the
  same setpoint the drag ring writes.
- **Recipes become one instance each.** The face's own document is 5.2 KB
  where the hand-copied face was 9.5 KB. The library is written into it
  before the panel sees it, so what the panel receives is larger: 7.3 KB
  against the copy's 5.6 KB, without spaces.

## What it costs

On the 240 round panel: 26 widgets, 8.3 KB of memory live, 8.9 KB at its
peak, and 19.0 KB of LVGL's pool (20.8 KB high-water). Three of those widgets
are the parts' own containers, about 0.8 KB of pool and 2.1 KB of peak memory
more than the hand-copied face.

## Look at

A steel ring with fine dark knurling around a dark dial with a faint
sunburst, white batons with a shadow below and to the right, the orange
lance pointing just past 21, and "HEATING 21.5 NOW 19.8°" on the dome.
