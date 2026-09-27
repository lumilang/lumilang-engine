# ha_widgets_camera

A Home Assistant wall panel's camera view: the picture full screen under a
back key, with the time it was taken.

## What this demonstrates

- **A card that is one target.** The whole frame is the tap: it reports
  `porch.refresh`, and the server answers with a newer picture.
- **Holding a picture's place.** The frame is a bordered box with a glyph,
  the size the picture will be, until the format draws images.

## What it costs

Measured directly: 3,872 B live / 6,484 B at its peak of this document's
own memory, plus 11,896 B used / 13,096 B at its high-water mark of LVGL's
shared pool.

## Look at

At 800x480: the frame filling the card, the camera glyph in its middle and
12:04:31 near its foot.
