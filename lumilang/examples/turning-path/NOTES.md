# turning-path

A dial whose needle is a `path` turned by `rotate`, beside a gear `path`
with a hole, turned the same way.

## What this demonstrates

- **A path turns as a polygon does.** `rotate` turns it clockwise, in
  degrees, about the centre of its box; it is a number, a `$` binding or an
  `expr`, and either binding eases. The needle reads `speed`
  (`speed * 2.4 - 120`), the gear `spin`.
- **Curves stay curves.** Every point of `d` is turned before the panel cuts
  the curves, so the needle's rounded tail and the gear's round hole stay
  smooth at any angle, and `even-odd` still cuts the hole.
- **Only what moved repaints.** A turned path's drawn area is its turned
  box's bounds, so a turn repaints the old and the new bounds and nothing
  else in the group.

## What it costs

Measured at 480x320: LumiLang heap after the build 3,076 B [wasm32], LVGL pool
24 B. A turned path that reads no state is a
28 B record, as an unturned one is, beside its four corners; a `repeat` of
64 turned paths is one template whose copies keep their turns in its table:
1,399 B against 1,339 B unturned [wasm32, 480x480].

## Look at

`turning-path.png` (480x320) and `turning-path-small.png` (320x240).
