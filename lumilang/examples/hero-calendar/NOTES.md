# hero-calendar

The next day with events of a calendar beside the weather, for 1-bit e-paper, landscape: one card answers what comes
next and how far off that is; fourteen days, the four days after it and the weather sit around it.

## What this demonstrates

- **One document for two boards.** It is written for 400x300 and a `when: wide` patch on the nodes that differ makes it
  800x480: the countdown, the 14-day ribbon and the "Danach" label exist only on the wide board, the words take a larger
  face, the picture grows. Nothing is a second document.
- **Ink and paper swap by one flag.** `h_soon` is 1 when the event is today or tomorrow; every class of the card has an
  inverted twin and a condition on that flag picks it, so the card turns black with white pictures and words without a
  second tree.
- **Pictures are `shapes` groups gated by a code.** Bin, bundle, box, sack and calendar leaf are polygons, boxes and
  lines in percent of a square, never a bitmap or an icon font; a group is hidden unless its code is current, and the
  card draws the same codes at three sizes and in both inks.
- **The picture follows from the title by a table the screen is given.** A keyword of an event's title picks one of the
  drawings, so the document and its state know no kind of event.
- **Big figures and HEUTE/MORGEN are drawn strokes.** The `display` face is digits only and 62 px, so the countdown's
  digits, which come from the state as tens and units, and the two words are polygons laid out from a stroke table.
- **Repeats read arrays.** The ribbon is one `repeat` of fourteen days, the list one of four rows, both reading flat
  arrays of the state; a row with nothing in it is hidden by its `on` flag and the screen does not move.
- **Missing data is shown as missing.** An unknown weather is a cloud with a question mark; a calendar with nothing in
  it says so.
- **It moves nothing.** No animation, no clock: the glass changes when the day, an event or the weather does.

## What it costs

47.1 KB minified (UTF-8 JSON, no spaces), 6.3 KB gzipped, 127 live widgets at 800x480 and 62 at 400x300.
Measured on the host (64-bit LVGL, not a board): 42.2 KB of the LVGL pool in use at 800x480 and 21.4 KB at 400x300, the
engine's charge 85.9 KB of the 96 KB pool. Over the examples' size on purpose. The art is most of it: the card draws its
pictures for one and for two events, the list draws them again smaller, and the weather has a group per condition.
It binds 302 properties, past the 256 a state change updates in place, so every change rebuilds the screen, which is fine
for a screen that changes once a day.

## Look at

At 800x480 a large card at the left with the picture, "in", the days in tall figures, the weekday, date and title, the
fourteen days along its foot; at the right the calendar's name, the weather card and the next four days with events. On
a day with an event tomorrow the card is solid black with MORGEN across its top. At 400x300 the same words in the
panel's own faces, no ribbon.
