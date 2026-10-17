# weather-epaper

A full-screen weather panel for 1-bit e-paper, landscape: the condition as a
large picture, the temperature, the condition in words, the place, five days
and the next 24 hours as a temperature line over rain bars.

## What this demonstrates

- **One code picks the picture.** `cond` (1 sunny ... 14 exceptional) is the
  only key the art reads. Each part (sun, moon, the cloud every falling weather
  shares, rain...) is a `shapes` group hidden unless its code is current, so
  its shapes are static records. Fourteen conditions are one document.
- **The art is boxes and polygons in percent of a square group**, never a
  bitmap, so it is drawn on the pixel grid at any density and stays crisp
  in two inks. A cloud, the warning triangle and the bolt are one polygon each,
  paper inside and an inked stroke at the edge by their class; rays, rain
  strokes and snowflake arms are one quadrilateral turned or moved into place
  by a `repeat`.
- **Five small pictures, one repeat.** The forecast strip is a `repeat` of five
  cells reading the `codes` array, each holding the same gated groups as the
  hero (a `shapes` group may sit inside a repeat, UI-59).
- **A third ink without a second document.** The sun, the bolt and the
  moon's rim are painted `light`, which is black on a 1-bit panel and yellow
  on a glass with a yellow ink; everything else is `fg` and `bg`.
- **A chart from arrays, in two halves.** The next 24 hours are two `shapes`
  groups of twelve (a repeat holds sixteen), each reading `pos`, `jump`,
  `has`, `rain` and `wet` by hour; a level segment and a join per hour make a
  stepped line, an ink bar and a paper bar inside it make an outline. The rain scale is two state keys: a text naming
  the full-scale amount, and the bar height of 1 mm/h that places a dotted reference line, hidden where a storm's scale would
  crowd it onto the baseline. Ticks are
  labels three columns wide centred on their hour, so two digits fit; one box holds both halves, so the
  second half's hours are not moved by the first's padding.
- **No table of words.** `translate` on the `word` binding, no `names` on the
  days, and a `title` part on the chart make the integration fill them from
  Home Assistant's language; the document is language-neutral.
- **One screen, two views.** The days and the chart share a slot on the regular
  panel; `view` is local state flipped by a tap or the act key.
- **It moves nothing.** No animation, no clock: the glass changes when the
  weather does.

## What it costs

21.8 KB minified, 3.1 KB gzipped, 518 objects against 1,071 before the art became repeats. Over the examples' budget on purpose; the breach
is recorded in the issue named in the pull request. The art is still most of
it: the hero and each strip cell draw the same fourteen pictures, and the
day chart exists twice (regular and wide), because a node cannot move between
the two layouts.

## Look at

At 400x300 the picture left of the temperature, the word under it, and five
columns of day, picture, high and low, with clear paper round them. At 800x480 the same, the
picture larger and the forecast wider; the type is the panel's own size.
