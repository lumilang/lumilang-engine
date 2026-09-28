# ha_widgets_camera

A Home Assistant wall panel's camera view: the picture full screen under a
back key, with the time it was taken.

## What this demonstrates

- **A card that is one target.** The whole frame is the tap: it reports
  `porch.refresh`, and the server answers with a newer picture.
- **A picture bound like a camera link.** The picture is an `image` whose
  `src` is `{"$": "cam"}`. On a panel that key holds the short-lived `https`
  link the server rotates, fetched and revalidated by ETag; in this gallery
  it holds a small inline RGB565 sample, and `fit: cover` fills the card.

## What it costs

Measured directly: 12,250 B live / 14,997 B at its peak of this document's
own memory, plus 12,208 B used / 13,352 B at its high-water mark of LVGL's
shared pool.

## Look at

At 800x480: the sample porch, sky over a lawn and a door, filling the card,
12:04:31 near its foot.
