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
- **A frame for the art.** The album art is an empty bordered frame with a
  glyph, holding the picture's place until the format draws images. On a
  compact panel it gives way, and the rest scrolls.

## What it costs

Measured directly: 12,192 B live / 16,872 B at its peak of this document's
own memory, plus 21,960 B used / 23,368 B at its high-water mark of LVGL's
shared pool.

## Look at

At 800x480: the frame at the left, "Blue in Green" over its progress at a
third, pause lit. Tap it and it turns to play; drag the volume and its fill
follows.
