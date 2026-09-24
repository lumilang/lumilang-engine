# window-blinds

A motorised venetian blind: a drop, a tilt, and the buttons that drive it.

## What this demonstrates

- **Many identical nodes from one template.** Three slats come from a
  single repeated node — each one computes its own height on the device,
  not from a document-author-time loop or three separate state keys.
- **A slat computes its own height continuously**, from two bound values
  (the rail's drop position and its tilt angle) pushed every frame — a
  fully-closed slat still has a sliver of height, never zero.
- **A slat is visibly a slat.** Same-colour, no-gap boxes would paint
  as one flat rectangle; a thin border on each one turns that into
  distinct seams.
- **A control emits an action; something else owns what happens next.**
  The buttons and the tilt slider each send one message when used — they
  don't carry the blind's own state themselves.
- **The window itself is a fixed size**, not one that grows with the
  panel — every slat's height is computed against that one fixed number,
  so the glass stays a believable window at any panel size.

## What it costs

Measured directly: 7,748 B live / 12,476 B at its peak of this
document's own memory, plus 17,208 B used / 27,528 B at its own
high-water mark of LVGL's shared pool.

## Look at

Three bordered slats, mostly gathered toward the top, over a header
showing the tilt and position readouts, with three buttons and a tilt
slider below.
