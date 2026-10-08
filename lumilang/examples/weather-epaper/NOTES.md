# weather-epaper

A full-screen weather panel for 1-bit e-paper, landscape: the condition as a
large picture, the temperature, the condition in words, the place, five days
and the next 24 hours as a temperature line over rain bars.

## What this demonstrates

- **One code picks the picture.** `cond` (1 sunny ... 14 exceptional) is the
  only key the art reads; every part of every picture is a `shapes` child
  hidden unless its code is current. Fourteen conditions are one document.
- **The art is boxes and polygons in percent of a square group**, never a
  bitmap, so it is drawn on the pixel grid at any density and stays crisp
  in two inks. Clouds are an inked silhouette with the paper silhouette over
  it; rain, rays and snowflakes are thin quadrilaterals.
- **Five small pictures, one group.** The forecast strip is one `shapes`
  group whose `repeat` of five reads the `codes` array; each picture sits in
  a fifth of the group by an `at` of `i`.
- **A third ink without a second document.** The sun, the bolt and the
  moon's rim are painted `light`, which is black on a 1-bit panel and yellow
  on a glass with a yellow ink; everything else is `fg` and `bg`.
- **A chart from arrays, in two halves.** The next 24 hours are two `shapes`
  groups of twelve (a repeat holds sixteen), each reading `pos`, `jump`,
  `has`, `rain` and `wet` by hour; a level segment and a join per hour make a
  stepped line, an ink bar and a paper bar inside it make an outline. Ticks are
  labels three columns wide centred on their hour, so two digits fit.
- **No table of words.** `translate` on the `word` binding, no `names` on the
  days, and a `title` part on the chart make the integration fill them from
  Home Assistant's language; the document is language-neutral.
- **One screen, two views.** The days and the chart share a slot on the regular
  panel; `view` is local state flipped by a tap or the act key.
- **It moves nothing.** No animation, no clock: the glass changes when the
  weather does.

## What it costs

About 2,800 values in the document (roughly 22 KB of its own memory at 8 B a
value); the pool was 20,728 B used / 22,576 B at its high-water mark before the
day chart, not re-measured. Over the examples' budget on purpose; the breach
is recorded in the issue named in the pull request.
The art is most of it: 197 shapes, the strip's repeated five times at draw.

## Look at

At 400x300 the picture left of the temperature, the word under it, a rule,
and five columns of day, picture, high and low. At 800x480 the same, the
picture larger and the forecast wider; the type is the panel's own size.
