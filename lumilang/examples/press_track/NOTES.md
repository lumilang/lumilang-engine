# press_track

Four ways a finger held on the glass writes the panel's own state from the
moment it lands until it lifts: a day's history scrubbed, a slider with a
value bubble, a colour strip, and a key held to peek. A second page,
`press_track-release`, lets go on its own: a joystick and a fader spring
back, a slide confirms past a point, and a dial flings.

## What this demonstrates

- **The value follows the press, not only the drag.** `drag.start: press`
  writes the parts in the frame the finger lands, a finger that stays still
  included, and on every move after. A start across a one-axis drag still
  goes to the page scroll, which takes the value back.
- **A flag for the touch itself.** `drag.pressed` names a key that is 1
  while the finger is down: the history card's header turns into the hour's
  reading, the slider's bubble shows. A drag with `pressed` and no parts is
  a peek: hold the Tomorrow card and its details show; the page still
  scrolls under it.
- **What the release leaves.** The history graph's `release: restore` puts
  the hour back and sends nothing: the scrub is the panel's alone. The
  slider and the colour strip keep the default, `keep`: the value stays and
  `on.drag_end` reports it once.
- **Shown in place.** Everything a finger writes appears through a `while`
  look (`opacity`, `background_color`), repainted in place. A `hidden`, or a
  class picked by state outside a `shapes` group, would rebuild the screen,
  which the panel does not do under a finger. The 24 bars are one `shapes`
  group that reads no key a finger writes, so a scrub never redraws them; a
  column behind them marks the hour, and every look a finger drives snaps
  (`duration: 0`) rather than fading frame after frame.

- **A spring back.** `release: spring` sweeps the value to a part's `rest`
  over its `ease` once the finger lifts, and sends nothing: the joystick
  springs both parts to 0, the Nudge fader to its zero.
- **A threshold.** The slide's `threshold: 90` fires `on.threshold` once a
  gesture as the thumb passes 90: its `set` flips `unlocked` and its `emit`
  reports it. `past` lights the track while the thumb is past.
- **A fling.** `release: fling` carries the dial on with the finger's speed,
  slowing, onto the nearest station; `on.drag_end` reports where it lands. A
  touch stops it where it is.

## What it costs

Measured directly: 15,199 B live / 18,315 B at its peak of this document's
own memory, plus 25,524 B used / 26,460 B at its high-water mark of LVGL's
shared pool. A finger's hour repaints in place: about a sixteenth of the
instructions the screen's build takes. The second page: 4,510 B live /
7,626 B at its peak, plus 13,924 B used / 15,912 B at the pool's high-water
mark; a finger's keys repaint it in place too.

## Look at

At 480x320: Humidity with its reading now above a day of bars, then Volume,
Colour and Tomorrow. Held: the header reads "14:00 · 45 %" over a cursor on
the 14th bar, the bubble shows 65 above the thumb, the strip's ring sits on
its third colour and Tomorrow shows "14° / 6°". The second page held: the
knob up and right of centre, the Nudge fill right of zero, "Unlocked" over a
lit track with the thumb at its end, and the dial's dot at 210.

## The cockpit page

`press_track-flight` is a small flight display: an attitude indicator with
sky and ground, a pitch ladder and a roll scale, an airspeed tape, an
altimeter tape and a heading tape.

- **The dial is the stick.** A press anywhere on the attitude indicator
  writes `roll` from the finger's x and `pitch` from its y, from touch-down
  (`start: press`): left of centre banks left, below it pulls the nose up.
  The dial reads the two keys directly. On release, `release: spring` with
  `rest: 0` sweeps the aircraft back to level over 700 ms.
- **The same keys, let go differently.** The Snap pad below writes the same
  two keys relatively, its 20 mm of travel the whole range, with `release:
  restore`: the aircraft jumps back to the attitude the press found instead
  of sweeping there. Its dot shows the stick wherever either control moved it.
- **A bug that stays.** A drag along the heading tape moves the magenta bug
  by the finger's own distance (`mode: relative`, a `travel` matching the
  tape's fixed 36 mm width) and keeps it: `release: keep`, with no `on`, so
  nothing is sent.
- **Every instrument reads the stick.** The trend bars on the speed and
  altitude tapes are `pitch` too: nose up, the speed trend runs down and the
  altitude trend up.
- **Nothing rebuilds under the finger.** The dial is one `shapes` group with
  no `hidden`: a rung pitched past the dial is covered by its corner masks.
  The flags (`stick_dn`, `snap_dn`) colour through `while` looks.

What it costs: 34.0 KB live / 39.3 KB at its peak, plus 20.2 KB used /
21.0 KB at the high-water mark of LVGL's pool. A step of the stick at
480x320 applies in place in about 42 thousand instructions and repaints in
about 5.6 million, because the whole dial turns; a step of the heading bug
repaints in about 0.2 million.

Look at, held: the horizon banked 25 degrees with the ground low on the
right, "P 8 R 25" and an accent "Stick" over it, the speed trend bar below
112 and the altitude one above 2450, the Snap dot right of and below centre,
and the bug at 30 with "BUG 300".
