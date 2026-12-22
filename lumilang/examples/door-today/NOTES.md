# door-today

The day at the front door, for a 7.5-inch 1-bit e-paper at 800x480: the sky over the street drawn as an engraving,
the temperature in large figures, what to take along, today's appointments and the next four days. Made-up data.

## What this demonstrates

- **Two inks are enough for a picture.** The sky is a run of one-pixel rules, close at the top and opening towards the
  roofs; a clear sky opens faster. Clouds are discs in ink with paper discs inside them, a rain cloud is all ink with a
  paper rim. Nothing needs a grey, so the glass shows exactly what was drawn.
- **One code picks the weather.** `cond` (1 sun, 2 sun and clouds, 3 clouds, 4 rain) shows and hides parts of one
  picture; `code1` to `code4` do the same for the small pictures of the next days.
- **Large figures are paths.** The temperature is drawn from baked outlines of a free typeface (`numerals.json`), each
  place holding ten figures of which nine are hidden, so `temp` from -99 to 99 needs no font of that size.
- **A day is a key.** A tap on a day under "Next days" sets `pick` and tells the server (`door.day`), which sends that
  day's weather and plans (`door-today.days.json` holds them for the example); a press inverts the day, a bar marks the day shown, and a second
  tap brings today back.
- **Still by design.** Nothing moves by itself: a change of state redraws only what changed, which an e-paper refreshes
  in a fraction of a second.

## What it costs

63,025 bytes minified, 15,028 gzipped, 154 nodes (the English document). Heap on the panel not measured.

## Look at

Rain: two dark clouds over the roofs and slanted rain between them. Sun: an open ruled sky with a sun. The figure of the
temperature is the largest thing on the screen and reads from across a hall.
