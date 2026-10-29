# rain

A precipitation now-cast on a wall panel: a rate in mm/h, the last hour, wind, and a twelve-bar outlook for the
next two hours.

## What this demonstrates

A field of 121 candidate streaks, each shown only while its own hash, scaled to 8 mm/h, clears the current rate:
the number of streaks on screen rises and falls with the rate itself, so the field is the reading, not a chart
drawn beside one. Every streak leans by the same amount, from one bound wind direction and speed - a uniform
gesture, not per-streak noise. The streaks are seeded by the radar frame's own number, so every panel showing the
same frame draws the same rain, and the next frame moves it.

## What it costs

Measured on 1024x600: the field's own document costs 14,568 B of a renderer's pool and 7,022 B of live memory
(7,635 B at its peak) over a flat page's few hundred bytes. The whole screen's first build - the field, the sky and
every reading - costs 51.96 M instructions on an ESP32-S3 (roughly 21 frames at 30 fps) and 54.87 M on an ESP32-C3
(roughly 22 frames); a rate or wind change alone costs under 7 M either way.

## Look at

A night sky of teal streaks over a warm dark ground, thickest where the rain is heaviest and leaning together with
the wind; "3.2 mm/h" in large type, the last hour and the compass bearing beside it, and twelve bars climbing
toward "now" for the two-hour outlook.
