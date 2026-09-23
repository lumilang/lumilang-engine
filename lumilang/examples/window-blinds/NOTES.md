# window-blinds

A motorised venetian blind: a drop, a tilt, and the buttons that drive it.

## What this demonstrates

- **Many identical nodes from one template.** Nine slats come from a
  single repeated node — each one computes its own height on the device,
  not from a document-author-time loop or nine separate state keys.
- **A slat computes its own height continuously**, from two bound values
  (the rail's drop position and its tilt angle) pushed every frame — a
  fully-closed slat still has a sliver of height, never zero.
- **A slat is visibly a slat.** Nine same-colour, no-gap boxes would paint
  as one flat rectangle; a thin border on each one turns that into nine
  distinct seams.
- **A control emits an action; something else owns what happens next.**
  The buttons and the tilt slider each send one message when used — they
  don't carry the blind's own state themselves.
- **The window itself is a fixed size**, not one that grows with the
  panel — every slat's height is computed against that one fixed number,
  so the glass stays a believable window at any panel size.

## Look at

Nine bordered slats, mostly gathered toward the top, over a header
showing the tilt and position readouts, with three buttons and a tilt
slider below.
