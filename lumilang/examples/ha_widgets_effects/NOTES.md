# ha_widgets_effects

A light's effects page: a row for its effect, its palette and its preset,
and sliders for speed and intensity. A row opens a picker over the page.

## What this demonstrates

- **A layer shown by a key the page sets.** The picker is a layer whose
  `hidden` reads `pick.open`. A row's tap sets `/pick.open` and
  `/pick.list`, keys outside its own instance, and reports them; the layer
  appears in the same frame.
- **A component inside a layer.** The picker is one instance, `pick`: its
  rows are `pick.n0`, `pick.n1` and on, each checked while `pick.sel` is its
  number. A tap sets and reports the choice; the check key sets
  `pick.open` back to 0, and so does a tap outside, through `on.dismiss`.
- **Names the server sends.** Each row's text is its own key, so the
  server fills the list it was asked for when the picker opens.

## What it costs

Measured directly: 16,892 B live / 23,051 B at its peak of this document's
own memory, plus 20,824 B used / 21,960 B at its high-water mark of LVGL's
shared pool.

## Look at

At 800x480 the page is drawn with the picker closed. Tap Effect and the
picker covers the page with Rainbow checked; tap Blink and it lights; tap
the check and the picker goes.
