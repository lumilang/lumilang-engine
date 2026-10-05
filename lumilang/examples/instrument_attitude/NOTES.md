# instrument_attitude

An attitude indicator for levelling a caravan, or for a boat's heel: sky and
ground split by a horizon that pitch moves and roll turns, a pitch ladder
every 5 degrees, a roll scale with its pointer, a fixed aircraft symbol, and
what to lift or lower beside it. The `chocked` state is the same caravan
with a chock under one wheel; `heel` is a yacht heeling 18 degrees.

## What this demonstrates

- **One group draws the whole dial.** Sky, ground, horizon, ladder, roll
  scale, pointer and symbol are one `shapes` widget.
- **Two keys move it.** `pitch` slides the ground, horizon and ladder down
  the dial; `roll` turns them about its centre with `rotate`. Both ease, so
  a new reading sweeps there.
- **A circular window from four masks.** The ground is a large rectangle;
  four corner polygons in the page colour, each a corner and a 13-point
  quarter arc, cover everything outside the dial. They are drawn after the
  moving parts and before the bezel and scale.
- **Round in any box.** Points are in units of the box's shorter side, so
  the dial is a circle on every panel.
- **Upright text beside it.** The readings and the levelling advice are
  ordinary labels next to the dial, so nothing has to turn text.

## What it costs

24.2 KB of memory live, 25.9 KB at its peak, plus 9.0 KB of LVGL's pool
(9.7 KB high-water). It draws nothing between readings. A new roll reading
eases over about nine frames, each about 3.7 million instructions at
480x320 and 6.2 million at 800x480, because the whole dial turns.

## Look at

A round blue-over-brown dial with the horizon a little below the yellow
aircraft symbol and lower on the right, ladder rungs above and below it,
and "+2.4°", "-3.1°" and the two lift instructions beside it.
