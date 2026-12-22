# ha_controls

A living room as Home Assistant draws it: tile cards for two lights, the
blinds, a fan, a television and two scenes, with the lights and the blinds
moved by a slider.

## What this demonstrates

- **A slider is a rounded track, a fill and a handle.** The track takes the
  drag from the first touch and writes the level; the fill, the handle and
  the number under the name read the same key. The fill's length is eased, so
  a tap glides to the new level while a finger is still followed at once.
- **The card follows the light.** A warm layer under the card and the
  coloured copy of its icon fade through four steps of the level; at 0 the
  grey icon is what remains.
- **Off keeps the way back.** A tap on a light's name writes 0 and stores
  the level beside it; the next tap brings that level back.
- **A scene is a tap that writes several keys.** Movie night closes the
  blinds, turns the ceiling light off and leaves the floor lamp at 20 %; every
  card moves there by itself.
- **Day and night change in place.** One key, `dark`: text and flat grounds pick
  a class by it, a card's own dark colours are a look in `while`.
- **Lengths are in pixels here,** because the text is: the cards keep their
  proportions on every density. A compact or tall panel scrolls one column, a
  wide one shows three with two readings more.
- **The round panel has a document of its own,** `ha_controls-round`, with the
  same keys and events. Everything lies at an angle and a radius: one band
  along the rim holds the slider's arc above and five round buttons below, and
  the middle shows the device the arc belongs to. A tap on a light or the
  blinds gives it the arc (`ring`, a key only the panel uses), a tap in the
  middle switches it, and a thin arc in a button shows the level of a device
  that is not chosen.
- **The arc ends where the buttons begin.** On 36 mm of glass a finger needs
  9 mm: the band and the middle are each that deep and each button that wide,
  which leaves the arc 158 degrees. The drag stops at its ends, so a finger
  that goes on through the buttons never jumps from full to empty.
- **The lit part is 79 slices of 2 degrees,** each a path in a box of its own,
  so a finger redraws only the slices it passes. The `arc` widget draws the
  same picture but redraws the whole band at every step.

## What it costs

At 480x480: 36,393 B live and 45,929 B at the peak of the build, this
document's own memory. A finger on a slider redraws the strip between the old
and the new end of the fill and the number under the name: 1.15 million
instructions for the median step of a drag and 2.70 million for the worst, on
a desktop processor.

The round one at 466x466: 97,898 B after the build. A finger going round the
band takes 2.27 million instructions for the median step and 7.64 million for
the worst; the tap that changes the device takes 15.74 million once, the one that turns a light off 15.17 million.

## Look at

The ceiling light at 72 %: an amber fill with a white handle, a cream card,
a lit icon; beside it the floor lamp all grey. In the dark set the cards
are near black and the lit ones brown.
