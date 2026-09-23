# clock-face

A classical dial: twelve evenly-spaced tick marks (`components.py`'s
`dial()`, UI-32) and three hands (`hand()`, UI-30), all bound to real
state (`h12m`/`mm_n`/`sec_n`) so a reader can set the time and see it
reflected.

## What this demonstrates

- **`ticks`, not a connected polyline** - `line_draw_t.paired` is why
  `ticks` must not join consecutive marks the way `points` does.
- **A shared anchor with no new mechanism** - the dial and all three hands
  are direct children of one `box` (SPEC.md's overlay container), sharing
  one pivot: their own box's centre.
- **The first worked example of a `when` breakpoint (SPEC.md section 4).**
  The dial is sized in millimetres (a relative `w`/`h` draws nothing on a
  `line` node's `ticks`/`needle`), patched by two classes: `round` shrinks
  it to 15mm, clearing TOUCH.md rule 13's ~16mm inscribed-square budget on
  the smallest round panel; `wide` doubles it to 60mm. Every style's
  `line_w` is patched the same two ways, since a stroke width is a
  constant, not a percentage of the box.
- **The seconds hand is longest, thinnest, its own colour** - it reaches
  past the dial's own tick band, the same choice
  `plugin/plugins/clock-faces/recede.lumi.json` makes.
- **Three real times, not one frozen angle.** `clock-face.state.json`
  (10:48:54, the committed picture) plus two further readings
  (`clock-face-noon.state.json`, `clock-face-quarter-past-three.state.json`)
  are all written by `generate.py` and all checked through `lumilangcheck.py`
  by `generate.py --check`.
- **The live-ticking docs page** - `docs/src/acts.js`'s `readClock()`
  drives the example page from the real wall clock, once a second.

## Cost

`lumilangcheck` reports 3,456 B of widget pool and 13,012 B of internal DRAM
retained while this screen is up (27-35% of the 36-47 KB a real board has
free) - inside `lumilang/BUDGET.md`'s per-document figures.

## Look at

    python3 generate.py            # (re)writes clock-face.lumi.json + 3 state files
    python3 generate.py --check    # CI's shape: diff + lumilangcheck (every state), write nothing
    sh ../render.sh clock-face     # the three PNGs

`clock-face.png` (200x200, base) shows a twelve-mark dial at 10:48:54 -
hour hand short and thick, minute hand longer and thinner, second hand
longest, thinnest and in the accent colour. `-800` (800x480, `wide`) is
the same reading on a bigger, thicker-stroked dial; `-round` (240x240,
`round`) on a smaller one - both centred, no clipping.
