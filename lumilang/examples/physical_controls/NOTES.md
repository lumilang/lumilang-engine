# physical_controls

Hardware drawn on glass: a red push dome, an amber jewel lamp, a chrome
bat-handle toggle, a black rocker, a toggle under a red flip guard, a grey
key, a chicken-head selector, a black knob with an aluminium cap and a slide
fader, then a pressure gauge, a compass, a VU meter and a seven-segment
readout - thirteen components. `-amp` builds an amplifier front panel from
them; `-instruments` shows the four instruments alone.

## What this demonstrates

- **Materials are colours, the faceplate is the theme.** Black plastic,
  turned aluminium, ivory meter faces and the amber lamp are hex literals
  (SPEC "Colour": a colour that is not a role), so a knob stays a black knob
  in light and dark mode; the faceplate, its printing and the knob scales
  are tokens and follow the theme. The cost: night mode does not turn the
  materials amber.
- **One light, upper left.** Every ramp is lighter at the top, every part
  casts a soft black shadow down and right, and a recess (the inner bezel
  ring, a sunk rocker half) runs the other way. Amber is the one accent: the
  lit lamp and the readout.
- **Printing is graded against what it is printed on.** A key's cap and a
  gauge's root are widgets carrying the face colour, not only drawings, so
  `uicheck` grades the legend against the cap rather than the tile behind
  it; the key plastic's darker end still holds the ink at Lc 75.
- **A press sinks the cap without a transform.** Each push control carries
  two drawings; a `while pressed` opacity look hides the raised one and
  shows the pressed one, smaller and lower with its ramp reversed, so a
  crescent of the dark well shows above it. The control's own box darkens
  behind it while the finger is down.
- **A part costs one widget.** Bezels, shadows, compass ticks, segments and
  needles are children of `shapes` groups; every needle is a three-point
  polygon turned by an expression. A polygon's own `opacity` is not drawn,
  so every glare is a solid colour.
- **Instruments take a value, not a key.** `value` is a number or a binding
  the instance passes (`{"$": "vol.v"}`), so the amplifier's readout shows
  the volume knob's own value with no round trip.
- **Round things stay round.** Each states both width and height per size
  class: there is no aspect ratio to state instead.
- **The VU pivot sits under the glass.** It is on the face's bottom edge,
  under the black lip, and the scale's radius is 0.8 x the face's height, so
  the arc clears the top by a fifth of the face at every size.

## What it costs

Measured directly, wasm32, at 480x320: the sheet holds 24,395 B of the
document's own memory (26,099 B at its peak) and uses 22,924 B of LVGL's
pool (24,280 B high-water); with the instruments row that appears on wide
glass, 36,441 B (38,159 B peak) and 32,396 B of pool. The amplifier: 22,612 B
(23,308 B peak), 29,276 B of pool (32,024 B at 800x480), 81 widgets. A
compass card's 36 turning ticks are about 6 KB of that. The knob has no
knurl: 32 turning lines cost 5.5 KB a knob, and a polygon stops at 16 points.

## Look at

The amplifier: two ivory VU meters in black housings either side of a
three-digit amber readout showing 62.0, a chicken-head input selector on CD,
a large black volume knob with an aluminium cap and two tone knobs, then a
lit amber power lamp, the chrome mute toggle down, the black loudness rocker
on, and two grey keys. Every part is lit from the upper left and casts down
and to the right; in dark mode the same parts sit on a dark faceplate.
