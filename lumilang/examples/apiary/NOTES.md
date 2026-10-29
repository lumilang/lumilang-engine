# apiary

A hive monitor for a shed panel: weight and its change today, brood temperature on a ring, humidity, days since
the last inspection, and a frame of honeycomb.

## What this demonstrates

A frame of 180 hexagons, every one drawn; which of two fills each gets is its own hash against the stores reading,
weighted so capped cells arch heavier near the top of the frame. The fraction of capped cells across the whole
frame IS the stores percentage - there is no separate bar or number telling the same story twice - and the arch
reads as where a real frame of comb fills first. The seed is the hive's own id, so one hive keeps its frame across
every rebuild and a second hive gets its own.

## What it costs

Measured on 480x320: the frame's own document costs 4,644 B of a renderer's pool and 4,232 B of live memory
(5,852 B at its peak). The whole screen's first build costs 7.19 M instructions on an ESP32-S3 (roughly 3 frames at
30 fps) and 7.58 M on an ESP32-C3 (roughly 3 frames); a stores change alone costs 6.49 M on the C3 (roughly 3
frames) since every hexagon's fill is re-evaluated.

## Look at

An amber and dark honeycomb, heavier with capped cells toward the top and thinning down; "42.6 kg" with "+0.8 kg
today", a small ring reading the brood temperature as "healthy", and "62 % capped stores" matching the frame beside
it.
