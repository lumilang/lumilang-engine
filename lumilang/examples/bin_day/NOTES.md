# bin_day

Which bins go out tonight, on a 7.5-inch 1-bit e-paper panel by the door, in English (`bin_day.lumi.json`) and
German (`bin_day-de.lumi.json`). The upper part is a street: the evening before a collection it is night and the bins
to put out stand at the kerb under a lamp; on the morning itself they stand there by daylight; on any other day the
next ones wait by a fence. On the left what goes out, as large as it fits, and the weekday; below, the week from today
as seven tiles with each day's bins. All dates and collections are made up.

## What this demonstrates

- **Words as drawings.** The 1-bit theme's large faces carry digits only, so the bin names, weekdays and headings
  are `path` outlines of a font set at the size they are drawn and hinted to whole pixels. Every word exists once
  and is shown by a condition on the state; the small text (dates, the stamp) stays live labels.
- **Engraving in two inks.** Shading on the bins, the sky and the pavement is rows of strokes: a `repeat` of `line`
  children whose box moves with `i`, so a shaded face of forty strokes is one node. The lamp's light is a stippled
  glow; no pixel is grey.
- **One drawing per bin kind, placed by six bindings.** Each kind's drawing is gated and moved by one number: hidden,
  alone in the middle, or left or right of a pair. Two bins tonight need no second copy of either drawing.
- **Night and day from one key.** `night` turns the upper part black and every word on it white through a class
  chosen by the value; the same drawings serve both.
- **The week moves under its names.** The weekday names sit on their tile by an expression on the first day's
  weekday, so seven names serve every start; the tiles read their dates, bins and holidays from arrays.
- **One control.** `Done` appears only on the evening before a collection and reports `waste.done`; the server
  answers with `done`, and the heading says the bin is outside.

## What it costs

About 92 KB of JSON minified and 22 KB gzipped per language; 194 paths, 48 stroke rows and 50 repeats. The words
are a third of it. The text pool, which a document may fill to 64 KB, holds about 58 KB, so there is room for little
more drawing in the same document.

## Look at

At 800x480 from two metres: the bin's name in white on black reads first, then the weekday, then the drawing. The
evening states (`bin_day.state.json`, `-two`) show the lamp-lit kerb and `Done`; `-morning` the same bins by
daylight; `-day` the next collection by the fence; `-done` the heading after the tap.
