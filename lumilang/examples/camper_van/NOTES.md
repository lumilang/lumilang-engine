# camper_van

A camper van by a lake, cut open: how level it stands, how long its water, power and gas last, and the things you
can move in it.

## What this demonstrates

One angle turns everything fastened to the van: each outline is a polygon in the same box, rotated about the rear
axle, so parts never shift against each other. What is liquid or hangs reads the same angle the other way: a tank's
surface is two points moved apart by its tangent, so it stays level in a leaning tank. The wedge is a relative drag
that writes centimetres; the server answers with the measured tilt, and the lamp, the coffee and the tanks swing out
from that answer, not from the finger.

The lake, hills and ground stand still, so they are one `cache` box: a drag copies them and draws only the van. Night
is a dark outline over the van with the room left out, and the lamp takes a second one off the room. Without a
connection the side of the van rolls down over the numbers, because nobody can see in.

## What it costs

At 800x480: 141,097 B of live memory after the build and 768,000 B of PSRAM for the kept picture of the land. On a
computer, one frame of pushing the wedge takes 6.8 M instructions at the median and 10.1 M at worst, at night 9.6 M
and 13.7 M.

## Look at

A red and yellow van leaning forward, "7 cm too low at the front", with level water in tilted tanks. Pushed level, the
lake's line runs straight behind it and through the kitchen window.
