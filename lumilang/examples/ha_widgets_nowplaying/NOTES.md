# ha_widgets_nowplaying

A Home Assistant wall panel's media card: the album art, the title and
artist, the progress through the track, previous, play and next, and the
volume.

## What this demonstrates

- **A fill from two keys.** The progress is a box whose width is
  `pos * 100 / dur * 1%`: the server sends the position and the length,
  the panel works out the share.
- **Parts that are already components.** The key row is the one the media
  card on another page uses, and the volume row the same mute key and
  slider; each reports with this card's own id, `tv.play_pause`, `tv.set`.
- **Album art as a bound image.** The art is an `image` bound to `art`,
  the key the server fills with its link; here an inline sample, cropped to
  the column by `fit: cover`. On a compact panel it gives way, and the rest
  scrolls.

## What it costs

Measured directly: 19,250 B live / 24,239 B at its peak of this document's
own memory, plus 21,528 B used / 22,392 B at its high-water mark of LVGL's
shared pool.

## Look at

At 800x480: the frame at the left, "Blue in Green" over its progress at a
third, pause lit. Tap it and it turns to play; drag the volume and its fill
follows.
