# animations

Nine cards, one per way a look moves. Tap each one: every card but Press
and Change sets its own state key on the panel, so it answers at once;
Change's count belongs to the server, which this page plays.

## What this demonstrates

- **Press.** A class's `pressed` look fills the key; the icon's own entry
  scales it with `duration: 0`, so it snaps down while the fill eases back
  on release.
- **Switch.** The pill's `checked` look fades it to the accent while the
  knob slides on an eased `at` - a look and a bound position moving together.
- **Layers.** Three entries in list order: an odd count fills, three and up
  outlines, and a press repeated last dims over both. A later entry wins only
  on the properties it names.
- **Pulse and Spin.** `repeat: -1` plays for as long as the key holds: the
  bell's fill goes there and back, the fan turns a quarter (0 to 90 in 250 ms;
  a four-bladed fan looks the same each time) one way with `alternate: false`. Turn the bell
  off and it runs back from where it is; the fan has no way back, so it goes on
  and slows to rest at the end of its cycle, within 250 ms, never reversing.
- **Hold.** `repeat: 3` plays three passes, then holds the green; the tap
  that drops it runs the look back, timed by the entry that is leaving.
- **Change.** A tap carries a one-shot beside its emit: each key flashes
  once. The count watches `cnt` with `on.change`: green when the server moves
  it up, red down. Two directions need two nodes, one inside the other.
- **Timing.** One entry, two properties, each with its own timing: the bulb
  snaps larger while its tint fades.
- **Pick.** A `text` and a `src` picked by a condition fade out, swap at the
  midpoint and fade back in - one object each, never two at once.
- **Every board.** The grid scrolls: two columns on a small panel, three
  from the mid panel up, one inside a round face, where Change's keys stack.

## Reduced motion

Switch the display to e-paper. The same document snaps every look: a held
look to its end, the counted Hold to where its passes end, Pulse and Spin to
the look beneath, and a one-shot is not drawn. Nothing in the document says
so; the display class does.

## What it costs

Measured directly: 8,790 B live / 9,282 B at its peak of this document's
own memory, plus 18,016 B used / 19,608 B at its high-water mark of LVGL's
shared pool, at 480x320. A held look is a style value and costs nothing once
it is on; only the loops and a one-shot mid-play are redrawn every frame.

## Past a limit, on purpose

The Change card's two keys scale to 92% on a tap. A key is `width: fill`, so
on a 320 px panel each is about 150 x 47 px, and the scale draws it through
an off-screen copy of about 38 KB, past the 24 KB motion.json allows one
layer: lumilangcheck warns. It is kept to show a one-shot `scale`; where the
pool is short, the panel plays the tap unscaled.

## Look at

The colour render shows every card on its `on` side: switch on, Layers at 3
(filled and outlined), the bell tinted, Held green, the bulb lit and large.
The 250 ms render catches the bell mid-pulse and the fan mid-turn; on grey
the bell and fan are at rest and the rest is held.
