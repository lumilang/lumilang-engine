# stove

A range seen from above at midday: a pot, a pan and a saucepan on four hobs, an oven beside a laid table. Each is a
kitchen timer.

## What this demonstrates

- **The lid is the timer.** A lid is a fan of blades, one a minute. What it covers is the time left, what it bares is
  the food: straws of spaghetti sink and curl, meatballs brown, bread colours. All of it is read from the same number.
- **A catch you can see.** `round(v) + 4 * pow(v - round(v), 3)` clings to each minute and jumps between two; lid,
  tab and figure go through it, so a dragging finger feels thirty teeth.
- **Three gestures on one pot.** The rim is a knob, dragged up and down (`drag.angle`), the middle and the handle slide
  the pot to another hob (an `x` drag of four steps), a tap does what is due: calm it, turn the meatballs, else pause it.
- **One minute for everything.** The plate's rim is a clock face with a stripe a dish, from its start to its end. A tap
  on the plate moves every end to the same minute; what must wait goes off the heat until its own start.
- **A done dish is a face.** The nought opens as a mouth, two bubbles are its eyes, and the food comes over the rim.
  Froth, arms and hopping meatballs are `repeat`s that read `g.uptime`, in a group hidden while nothing is done.
- **Still and moving parts are apart.** The food, the lid and what boils over are groups of their own, so a turning lid
  draws its last blade and not the pot.

The server keeps the time: it sends the minutes left, starts each dish and says when one is done. Moving a pot tells
it where the pot stands; it heats nothing.

## What it costs

146,291 B live for the document once built and 168,389 B with all four dishes boiling over at once, plus 8,508 B of
LVGL's pool, measured on a 32-bit host build at 800x480 before the shadows and the ears were redrawn. That took
605 B off at rest and 985 B with all four boiling, on a 64-bit host build.

## Look at

A blade ends under its tab at the minute the knob shows; the stripes on the plate end at the black line, or short of it.
