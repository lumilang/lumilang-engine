# watch_braid - one watch, three dials

One round face, 240 px, from one generator: hour, minute and second hands that cast shadows, a moon phase, a date window
and a battery gauge, on a dial that is one of three materials: braided wire (`watch_braid`), engraved metal
(`watch_braid-guilloche`) or satin sunray (`watch_braid-sunray`). Every dial has a kernel document and a `-c3` document
for the esp32c3, which paints no fill marks. The braided dial also has a plasma variant (`-plasma`, `-plasma-c3`) that
swaps the gauge for a cold-electric core whose filaments are the battery level.

The hands, their shadows, the moon, the date window, the battery plate, the bezel and the minute track are the same on
every dial: only the disc under them changes (`_backdrops.py` holds the two new ones, `generate.py` the braided one and
the assembly, `_watch.py` the hands, shadows and shared pieces).

## Light and shadow

The lamp is at 315 degrees (upper left). Every highlight (bezel, rehaut, the pools of light on each dial, a hand's lit
lumilang) is built from that angle, and every shadow falls away from it, along 135 degrees.

A hand casts its own soft shadow: its outline carries `shadow-x`, `shadow-y`, `shadow-blur` and `shadow-opacity`, and the
renderer draws a black shadow from that outline's shape, under it and never under the hand itself. The offset is in the
panel's frame, so a shadow does not turn with its hand. A hand that rides higher over the dial throws its shadow further:

| casts | falls (px right, down) | blur (px) | opacity |
|---|---|---:|---:|
| hour hand | 4, 4 | 4 | 74 % |
| minute hand | 6, 6 | 6 | 80 % |
| second blade | 8, 8 | 3 | 85 % |
| second counterweight | 6, 6 | 6 | 60 % |
| pivot cap | 1, 1 | 2 | 60 % |

The blade is 2 px wide, so a wide blur would spread its shadow too thin to see; the broader counterweight takes the soft
edge. The order is hour hand, minute hand, second hand, so a higher hand's shadow falls on a lower hand and never the other
way, and the hands are drawn over every complication, as on a watch, so a hand and its shadow pass over a plate.

At 10:10 the hour hand points within 10 degrees of the light line: its shadow lies along itself and only the length
beyond the tail shows. That is the geometry, not a missing shadow.

Measured from the pixels the renderer draws. A shadow's opacity at a pixel is 1 - (the pixel with the shadow) / (the same
pixel without it). Each hand was drawn alone on a flat ground at eight angles, 45 degrees apart, with and without its
shadow, and the opacity taken by distance from the hand's edge on the side away from the lamp:

| hand | densest | at | falls from 90 % to 10 % of it over | reaches | rim on the lamp's side, 1st, 2nd, 3rd px |
|---|---:|---:|---:|---:|---|
| hour | 0.50 | 2 px | 6 px | 9 px | 0.30, 0.06, 0.00 |
| minute | 0.49 | 2 px | 9 px | 13 px | 0.26, 0.04, 0.00 |
| second | 0.35 | 8 px | 5 px | 12 px | none |

The rim is the hand's own dark edge, one pixel on every side: it darkens the dial by about a quarter in the first pixel and
is gone by the third, so it is the only dark line on the lamp's side, and the shadow side has none of its own. Past each
hand's tip, along the lamp's direction, the opacity falls to nothing within 10 to 18 px; sampled every 2 px from 2 px past
the tip, no two neighbours differ by more than 0.21, so no shadow is cut off.

On the real dials, at 12:00:00, 10:10:30, 1:35:20, 4:20:40 and 7:50:10, the shadows cover 1,490 to 2,530 px of the
panel's 57,600 (2.6 to 4.4 %). Of those, 950 to 1,600 px are darkened by 30 % or more, by 1.7 to 2.4:1 in luminance on
average, on all three dials alike. Black cannot go below black, so where a dial is darkest a shadow shows least.

The shadow is drawn by the renderer's shadow code, which an image carries or leaves out. An image built without it (today the
m5dial, m5stack-tab5, waveshare-p4-7b and dis08070h) refuses all eight documents instead of drawing hands with no shadow.

## The dials

- **Braided wire.** One `box` whose fill is a `grid` at 45 degrees, blurred so the strands round, jittered so they stray,
  over a radial ramp, with soft pools of the same weave where the lamp lands. On the c3 a coarse chord grid of shapes.
- **Guilloche.** The kernel's engraved rings out to the rim in one node and a ray-turned medallion in another, over a
  ramp, with a pool of light at 315 degrees. On the c3 the rings are 11 flat ring records and the rays 60 lines, drawn
  over the same ramps: coarser, and more records, so dearer (see the cost table).
- **Satin sunray.** A mid-grey ground, a fine grain, and soft rays out of the middle cut by the kernel's `spokes` in the
  same node, with a gloss pool at 315 degrees. On the c3, wedges of light fanning from the middle toward the lamp.

The braid is a coarse mesh; guilloche is the finest texture the kernel makes (concentric engraving, moire at the middle) and satin sunray the smoothest that still has structure.

Where text sits. The date, the weekday and the battery reading are on solid plates, so no texture lies under a reading on
any dial; the hands are drawn over the plates, so a hand that crosses one covers the lettering under it. The nameplate is
in the wall, under the hands, and a hand at 12 covers it; it is lettering, not a reading.

## What the glass shows

Drawn bottom to top: the wall (bezel, rehaut, dial, ticks); the moon and the nameplate; the battery gauge with its needle (or
the plasma core); the date window and its divider; the battery reading's plate; the hour, the minute and the second hand,
each with its shadow; the pivot cap. Everything above passes over everything below, so no complication is split by a hand.

- Hour, minute and second hands. The hour and minute have a rim and two faces, the one facing the lamp lit (`cos(angle -
  45)` picks it); the second has a blade and a counterweight.
- Complications, all bound to panel state:
  - weekday and date window (`g.time.*`), 68 px wide so `WED` fits;
  - a moon phase computed on the panel from the Julian day number of year, month and day (no server, no table):
    `age = wrap(serial - 730536.26, 29.530588)`, drawn as a lit half and a terminator;
  - a battery gauge: a needle on a 240 degree arc, `g.batt.level`, ok / warn / danger classes and the reading on its own
    plate; hidden when `g.batt.present` is 0.
- Until `g.time.valid` is 1 the hands and the calendar are hidden: the dial is still, not a wrong time.

## Where the time comes from

The panel feeds `g.time.hour/minute/second/year/month/day/weekday/valid`. It is real only once the clock has synced
(network time or a set clock); before that `valid` is 0 and nothing here guesses. The committed documents declare a
still 10:10:30, Monday 26 October, battery 72 %, which a panel that feeds its own values overrides.

## The plasma variant

A deliberately cold-electric core in the gauge's place on the braided dial: a bright centre, twelve kinked filaments, a cyan
glow, in a dark glass port with its own lamp on the rim. It is the one cold thing on a warm metal face, and it is the
battery: the level sets how many filaments burn (a hidden test per filament), how far they reach, and the core's size. Below
the warn band the colour turns amber and the number beside it with it, and then it reads as an ember rather than electricity.

Flicker is one seed, `rand(seed + k)` per filament, and how often the seed moves is the price:

| seed moves | document | note |
|---|---|---|
| on a battery change | `still` | no cost between changes |
| every second | `watch_braid-plasma-c3` | shipped on the c3 and on a board without PSRAM |
| 8 times a second | `watch_braid-plasma` | shipped on the s3 with PSRAM |
| 4 or 30 times a second | in the generator, not shipped | the slow and live settings |

## Cost

Instructions retired in an instruction-counted emulation of each chip, one frame = 2.5 M instructions (30 fps goal, c3 at
160 MHz, conservative). Each cell is millions of instructions = frames. Heap and pool are bytes after the build.

| document, chip | first draw | second tick | minute tick | level change | warning | heap | pool |
|---|---:|---:|---:|---:|---:|---:|---:|
| braided c3 document, esp32c3 | 23.53 = 9.4 | 5.88 = 2.4 | 19.46 = 7.8 | 2.36 = 0.9 | 2.53 = 1.0 | 18,552 | 4,588 |
| guilloche c3 document, esp32c3 | 31.16 = 12.5 | 8.02 = 3.2 | 26.09 = 10.4 | 4.02 = 1.6 | 4.25 = 1.7 | 21,008 | 4,288 |
| sunray c3 document, esp32c3 | 23.55 = 9.4 | 5.89 = 2.4 | 18.78 = 7.5 | 2.19 = 0.9 | 2.34 = 0.9 | 16,580 | 3,992 |
| braided kernel, esp32s3 PSRAM cache | 33.13 = 13.3 | 1.37 = 0.5 | 3.25 = 1.3 | 0.39 = 0.2 | 0.40 = 0.2 | 16,588 | 5,680 |
| guilloche kernel, esp32s3 PSRAM cache | 29.54 = 11.8 | 1.37 = 0.5 | 3.25 = 1.3 | 0.39 = 0.2 | 0.40 = 0.2 | 16,580 | 4,332 |
| sunray kernel, esp32s3 PSRAM cache | 28.86 = 11.5 | 1.37 = 0.5 | 3.25 = 1.3 | 0.39 = 0.2 | 0.40 = 0.2 | 15,804 | 4,000 |
| braided kernel, esp32s3 no PSRAM | 35.59 = 14.2 | 6.78 = 2.7 | 27.68 = 11.1 | 2.12 = 0.8 | 2.37 = 0.9 | 16,580 | 5,680 |
| guilloche kernel, esp32s3 no PSRAM | 32.28 = 12.9 | 6.79 = 2.7 | 24.26 = 9.7 | 2.17 = 0.9 | 2.49 = 1.0 | 16,540 | 4,300 |
| sunray kernel, esp32s3 no PSRAM | 31.21 = 12.5 | 6.55 = 2.6 | 22.47 = 9.0 | 2.23 = 0.9 | 2.49 = 1.0 | 15,828 | 3,992 |
| braided c3 document, esp32s3 no PSRAM | 21.63 = 8.7 | 5.70 = 2.3 | 18.51 = 7.4 | 2.17 = 0.9 | 2.33 = 0.9 | 18,472 | 4,564 |
| sunray c3 document, esp32s3 no PSRAM | 21.44 = 8.6 | 5.51 = 2.2 | 17.39 = 7.0 | 1.96 = 0.8 | 2.11 = 0.8 | 16,572 | 3,988 |
| guilloche c3 document, esp32s3 no PSRAM | 28.15 = 11.3 | 7.48 = 3.0 | 24.13 = 9.7 | 3.50 = 1.4 | 3.71 = 1.5 | 20,924 | 4,260 |
| plasma-c3 (seed each second), esp32c3 | 25.09 = 10.0 | 8.47 = 3.4 | 22.66 = 9.1 | 4.18 = 1.7 | 4.50 = 1.8 | 26,700 | 4,852 |
| plasma (measured with the seed each second), esp32s3 PSRAM | 34.47 = 13.8 | 3.12 = 1.2 | 5.37 = 2.1 | 1.91 = 0.8 | 1.65 = 0.7 | 24,604 | 5,952 |
| plasma-c3 (seed each second), esp32s3 no PSRAM | 23.06 = 9.2 | 7.92 = 3.2 | 21.32 = 8.5 | 3.78 = 1.5 | 4.07 = 1.6 | 26,612 | 4,832 |

What fits an esp32c3 at one tick a second. The braided and sunray c3 documents spend 5.9 M (2.4 frames each) on the second
tick: 7.8 % of the 75 M instructions the chip retires in a second at the 30 fps budget, with room for the panel's own work;
the guilloche c3 document spends 8.0 M (3.2 frames, 11 %) because its written-out rings and rays sit under the hands. Once a
minute the minute hand moves and the tick costs 7.5 to 10.4 frames, a hitch the eye will not see at one tick a second. The
first draw is 9.4 to 12.5 frames. The plasma adds 8.1 KB of heap, which the c3 has little of.

The shadows are most of that tick. The braided c3 document spends 3.78 M (1.5 frames) on a second tick with no hand shadow
and 5.88 M (2.4) with them, because a tick repaints what the hand and its shadow cross (4,064 pixels flushed, against 6,300);
the minute tick is 13.99 M (5.6) against 19.46 M (7.8), the first draw 22.44 M against 23.53 M, and the shadows hold 212 B
more heap and 104 B more pool. With the dial cached (the s3 with PSRAM) the second tick is 0.57 M without them and 1.37 M
with (0.2 and 0.5 frames).

The s3 with PSRAM caches the dial, so a tick repaints only the hands, their shadows and the live complications: 0.5 frames
for the second tick on every dial, the dial only mattering for the first draw. Without PSRAM there is no cache
and every tick repaints what the hands cross: the kernel documents then cost 2.6 to 2.7 frames a second and 9.0 to 11.1 on
the minute. The c3 documents cost less on the braided and sunray dials (2.3 and 2.2 frames a second, 7.4 and 7.0 on the
minute), so a board of that kind takes those; on the guilloche the kernel is as cheap (2.7 frames against 3.0, 9.7 against 9.7).

One flicker step is the plasma's share of a second tick (the plasma document's tick less the plain document's on the same
chip): 2.59 M = 1.04 frames on the c3, 1.75 M = 0.70 frames on the s3 with the cache, 2.22 M = 0.89 frames on the s3 without
it. At 75 M a second of budget that is, by arithmetic from the step:

| steps a second | esp32c3 | s3 with cache | s3 no cache |
|---:|---:|---:|---:|
| 1 | 3.5 % | 2.3 % | 3.0 % |
| 4 | 14 % | 9.3 % | 12 % |
| 8 | 28 % | 19 % | 24 % |
| 30 | 104 %, cannot hold | 70 % | 89 % |

So: esp32c3 and any board without PSRAM ship the 1 per second plasma document (a step is already about a frame there); the
s3 with PSRAM ships 8 per second. The dial's cache is a 240 x 240 rgb565 bitmap, 115 KB of PSRAM when it is on (computed,
not measured); the c3 and the no-PSRAM s3 hold none.

## What the renders prove

Each document is drawn at its declared defaults: a still 10:10:30 on Monday 26 October, battery 72 %, no alert. Other times,
levels and the warning state were drawn for review by overriding the defaults and are not committed.

- `watch_braid.png`, `-guilloche.png`, `-sunray.png`: the host renderer's draw of each dial's kernel document. The c3 and
  plasma documents draw the same hands and complications and have no image of their own. The s3 cannot show a frame in the
  emulator, so its images are the host's.
- The braided c3 document ran on the real c3 firmware in the emulator: it laid out and drew, and with no battery the gauge
  plate showed empty (the hidden test works).

Measured from the pixels, with no hand over the lettering and the same on every dial because every reading is on a plate:
date 16.6:1 (Lc 98), battery reading 14.3:1 (Lc 88), weekday and nameplate lettering 9.4:1 (Lc 63), the amber 15 % reading
9.7:1 (Lc 65). The hands are topmost: at 10:15:30 the minute hand crosses the date window and the second hand the gauge and
its reading plate, and every hand pixel there is the hand's own colour (404 over the date window, 102 over the gauge dial,
30 over the battery plate), while all 2,989 plate pixels outside the hands' reach are what a face with no hands draws. At
12:00:00 no hand reaches a plate; at 10:10:30 the second hand crosses the gauge and the battery plate and the minute hand's
tip the date window's corner; at 3:45:15 the hour hand crosses the date window; the nameplate is covered only by a hand at 12.
The bezel is brightest at 315 degrees (mean 197) and weakest at 45 to 90 degrees (78 to 89).

What an emulator cannot show: contrast on the real glass, flicker, tearing, colour order, and how a 565 panel bands the
halo and the sunray's gloss (it does, in the renders, as steps).

## Weaknesses

- The braided dial reads as fine wire mesh or a grille from a distance; there is no real over-under alternation.
- The guilloche's rings are low contrast at 240 px and its middle shows moire; the c3's coarse version is plainer.
- The satin sunray is the plainest of the three: a grey dial with rays. Its c3 version has visible steps in the fan.
- The light theme inverts the highlights; these dials are dark-first.
- The hands cover what they cross: the moon at 3:45, the gauge needle at 6:30, and at 10:15 the lettering of the date
  window.
- The second blade is 2 px wide, so its shadow is a thin line, at most 0.35 dense.
- Near the pivot the minute hand's shadow falls on the hour hand's tail and darkens it to a grey wedge; at 10:10 it sits to
  the lower right of the cap.
- At 15 % the plasma turns amber and reads as an ember, not as electricity.
- The moon is a computed approximation (mean synodic month), good to about a day.

## Swapping in a shared metal

Each dial is a list of nodes in its own function and the wall takes whichever it is given, so a shared brushed or woven
metal surface would replace `weave_kernel`, `weave_chords` or a function in `_backdrops.py`; the hands, shadows and
complications depend only on the dial's radius and the light angle (`LIGHT`).
