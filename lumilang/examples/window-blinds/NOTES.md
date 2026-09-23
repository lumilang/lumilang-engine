# window-blinds

A motorised venetian blind: a drop, a tilt, and the buttons that drive it.
`espresso/` is the example to read for `when` itself. Nine slats from one
`repeat` template (UI-47), each an expr-bound `h` (UI-41) computing its own
height on the device.

## What this demonstrates

- **Nine slats, one `repeat` template.** `generate.py`'s `slats()` is a
  single `{"t": "box", "repeat": {"count": 9}, "h": {"expr": ...}}` -
  `repeat` expands it to nine sibling nodes at build time, each with its
  own `i` (0..8) bound into its `h`-expr. No document-author-time Python
  loop, no per-slat state key.
- **A slat computes its own height, continuously.** Two bound scalars,
  `edge0`/`pitch`, are pushed every frame; `blind_state.py`'s docstring has
  the formula. A fully-collected slat is `GATHER` (4px) tall, never zero.
- **A slat is visibly a slat.** Nine same-colour, no-gap boxes would paint
  as one flat rectangle; `slat`'s own `border`/`border_w` turns that into
  nine seams, the same pattern `tank-fill/`'s `outline` style uses.
- **The buttons emit; something else owns the state.** `on.tap` sends
  `blind.open`/`.stop`/`.close`, the slider's `on.change` sends the tilt
  (PLG-92). The docs site has no plugin, so its own page is the motor
  (`docs/src/acts.js`).
- **The window is a fixed height, not `grow: 1`.** `blind_state.WINDOW_H`
  is baked into every slat's `h`-expr at generate time, so nothing in this
  document can resize the glass box per panel class. No `round` size class
  either - a fixed-pixel window does not scale with a round panel's
  density the way the surrounding millimetre chrome does.

## uicheck

0 errors that are this document's own, at all three rectangular geometries
it supports (320x240, 480x320, 800x480) - the standing `TOUCH-14` manifest
artifact aside (`heatpump/NOTES.md` documents it) - graded through
`harness.py render calculator --doc ... --dump` at each panel's own real
density.

## Look at

    python3 generate.py            # writes window-blinds.lumi.json + .state.json
    python3 generate.py --check    # CI's shape: diff + lumilangcheck, write nothing
    sh ../render.sh window-blinds  # the four PNGs
    python3 sweep.py --harness ../../render_harness/build/render_harness

`window-blinds.png` is 320x240, pos 20% (drop 80%), tilt 10deg, motor
idle - nine bordered slats gathered mostly toward the top, a header
showing the tilt and position readouts, three buttons and a tilt slider
below. `-480` and `-800` are the same reading on the other rectangular
panels.
