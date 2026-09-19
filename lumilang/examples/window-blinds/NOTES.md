# window-blinds

A motorised venetian blind: a drop, a tilt, and the buttons that drive it.
`espresso/` is the example to read for `when` itself; this is what the same
mechanism looks like when the *graphics* have to adapt too, and when the
screen is a control rather than a readout.

## What this demonstrates

- **Seven `when` blocks, five decisions** (TOUCH.md 15): the sheet's
  padding on a round panel and on a 7" one; the room name off and the header
  centred where the chord is shortest; targets stepping 7 → 8 → 10 mm; the
  tilt slider off on every *compact* panel, which has room for the drop and
  three targets and not a fourth control; and `stage` turning from a `col`
  into a `row` at `wide`, so a dashboard puts the window beside its
  controls, while on a disc the controls narrow to 85% because the chord
  they sit on is the shortest line on the screen. Base values are the
  smallest panel's, and no patch adds or removes a child.
- **A slat is a share, not a size.** Seven `grow: 1` cells divide the
  window exactly, whatever it resolves to, and the class the tilt picks says
  how much of its own cell a slat face covers — 100%, 60%, 28%. What it does
  not cover is the daylight. One number does both halves of the effect, at
  240×240 and at 800×480 alike.
- **A slat that has gone up keeps its place.** Retracted slats take `up`
  (`opa: 0`) rather than `hidden`, so the cells below keep their place
  instead of the rest respacing over the whole window.
- **No motion word at all.** Every move is a conditional class flipping,
  which `lumilang/motion.json`'s `state` role already eases. `h` is not paint,
  so the thickness steps where the colour eases.
- **The buttons emit; something else owns the state.** `on.tap` sends
  `blind.open`/`.stop`/`.close` and the slider's `on.change` sends the tilt
  (PLG-92). The docs site has no plugin, so its page is the motor: a button
  sets `drive` and the page advances `pos` at 12 %/s to a limit or a stop.

## What it costs

32 nodes, 18,432 B of widget pool, 33,012 B of internal DRAM — 69-90% of
what an esp32c3 has free. Seven slats is a budget, not a drawing decision:
each carries three bound properties, 23 of the document's 26 are
structural, and the renderer records 32 before it stops patching and
rebuilds the whole tree on every motor step.

LumiLang has no primitive for N live-varying bands, so that is what a slat
stack costs built out of `box` nodes — two apiece, a cell and a face. The
figures are `lumilangcheck`'s, on this document, at this size.

## What the grade said

`uicheck` returns 0 errors and 0 advice at all four geometries. It did not
at first, and every finding was a thing reasoning had got wrong: the tilt
`slider` was 2.4 mm tall, LVGL's own default, and near enough `stop` that
one contact reached both — hence the `tall` class the slider takes too; two
buttons had a corner off the glass, which is what a full-width row at the
bottom of a circle does — hence 85% and 5 mm of padding there; and the
bottom slat hung out of the window on three panels of four — hence cells
that `grow` rather than take a share, seven of any whole per cent leaving a
remainder and `justify: between` rounding the gaps it spends it on up.

## On e-paper

`window-blinds-grey.png` is `--display grey`, a dither over finished colour
pixels, not the panel deriving its own tokens. `render_harness` unsets
`LUMILANG_THEME_DISPLAY` on purpose (its `main()` says why), so the theme half
is checked with `lumilang/theme.py`: on `grey` the glass is `#aaaaaa` against
`#555555` slats, on `mono` white against black.

## Look at

```
python3 generate.py            # writes window-blinds.lumi.json + .state.json
python3 generate.py --check    # CI's shape: diff + lumilangcheck, write nothing
sh ../render.sh window-blinds  # the five PNGs
```

`window-blinds.png` is 320×240, four slats down and half turned, motor
idle; `-480`, `-800` and `-round` are the same file on the other panels.
