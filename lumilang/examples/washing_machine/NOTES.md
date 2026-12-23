# washing machine

The panel on a washing machine itself: 480 x 320, 480 x 480 and 800 x 480. `washing_machine-de` is the same screen in German.

## What this demonstrates

- **One press for the usual wash.** The last programme is chosen when the panel wakes, and Start stands where Pause,
  Continue and Switch off stand later. Duration and finish time stay beside it on every page of a setting.
- **A programme brings its limits.** Its tile writes the warmest wash, the fastest spin and the options it allows. Each choice
  compares itself with those keys through `disabled`, and says "Not for Wool" where its unit stood.
- **One level deep.** `page` hides the six tiles and shows six choices in the same places. A choice returns to the tiles.
- **Figures as outlines.** A digit is ten `path`s of which one is shown, sized from the group's own `w` and `h`, so the
  same time fills a flat panel and a square one.
- **A slide against children.** The key follows the finger with `release` set to `spring`, and only its `threshold` unlocks:
  a tap or half a slide changes nothing, and the door lock and the time stay readable.
- **Room is used, not stretched.** `wide` puts the twelve programmes beside the settings, so the header is no button there.
- **A fault is a to-do list.** One component draws all three. What happened, the steps in order, and one key that goes on where the wash stopped.

## State

`mode` 0 standby, 1 choosing, 2 waiting for its start, 3 running, 4 paused, 5 finished. `stage` 1 prewash, 2 wash, 3 rinse,
4 spin, with `part` as its percent. `fault` 1 no water, 2 door open, 3 unbalanced. `door` 0 closed, 1 open, 2 locked. `dur` and
`rem` are minutes, `fin` a minute of the day. `tmax` is 0 where the programme sets the temperature and -1 where it does not
wash, `allows` 1 extra rinse, 2 prewash, 3 both, and `save` the minutes Quick takes off. Settings has a showroom demo whose twelve keys stand in for the machine, so every state can be seen without water.

## What it costs

On a 64-bit host the loaded screen holds 99 KB of memory at each of the three sizes, whatever it shows, because the hidden
views are built too. At 800 x 480 it builds with 120 KB free and not with 115 KB. LVGL's pool holds 2.1 KB.

## Look at

Wool leaves 60 and 90 degrees dark with the reason under them. While it runs, the time left is the largest thing on the
glass, one bar per stage fills, and "Add laundry" gives way to "Door is locked" once it rinses.
