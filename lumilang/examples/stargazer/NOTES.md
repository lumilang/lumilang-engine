# stargazer

Tonight's sky on a bedside round panel: time to sunrise, cloud cover in words, and the moon's illumination.

## What this demonstrates

A field of 121 candidate stars, placed, sized and classed by their own hash so none of the three correlate into a
lattice; cloud cover hides a star once its hash clears the cloud percentage, so the field thins as cloud cover
rises - at 80 % cloud, roughly one star in five is left, the same reading a glance at a real sky would give. The
seed is the day of year, so every panel in the house shows the same sky tonight, a rebuild shows the same sky, and
tomorrow is a different one.

## What it costs

Measured on a 240 px round panel: the field's own document costs 2,556 B of a renderer's pool and 4,120 B of live
memory (4,892 B at its peak). The whole screen's first build costs 10.03 M instructions on an ESP32-S3 (roughly 4
frames at 30 fps) and 10.87 M on an ESP32-C3 (roughly 4 frames); a cloud cover change alone costs 11-16 M since
every star's visibility is re-evaluated.

## Look at

A dark round panel of white and dim dots, thinning or filling as cloud cover changes; "4:12 to sunrise" in large
type at the centre, an arc tracing the night's progress around the rim, and a cloud word and a moon percentage
below.
