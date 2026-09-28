# ha_widgets_lock

A Home Assistant wall panel's lock card: a face green while locked and red
while not, the state under it, and lock, unlock and open keys.

## What this demonstrates

- **A colour picked by state.** The face's class is one condition with both
  arms, `locked == 1` choosing `safe` and otherwise `open`, and its glyph is
  one of two, each hidden by the other's condition.
- **Keys that answer on the panel.** Lock and Unlock set `locked` to what
  they ask for and report it, so the face turns before the server confirms;
  Open, which changes nothing the card shows, only reports.

## What it costs

Measured directly: 6,638 B live / 10,561 B at its peak of this document's own memory,
plus 15,360 B used / 17,472 B at its high-water mark of LVGL's shared pool.

## Look at

At 800x480: the green face over "Locked" and the three keys. Tap Unlock and
the face turns red with an open padlock.
