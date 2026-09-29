# audio_mixer

A four-channel mixing desk on a 7" 800x480 panel: each channel has a gain
knob, an EQ knob, a fader and an LED meter; a master section; and a cross
fader along the bottom blending channels 1-2 (A) against 3-4 (B).

## What this demonstrates

- **A component is written once and used as a node.** `channel_strip` is
  defined under `components` and used four times as
  `{"type": "channel_strip", "id": "ch1", "label": "CH 1", …}`. It is itself
  built from `knob`, `fader` and `vu_meter` components, so a strip's gain
  knob is `ch1.gain` and its fader `ch1.fader`.
- **Every key inside an instance is its own.** The fader in `ch1` writes
  `ch1.fader.v` and reports `ch1.fader.v.set` on release; the one in `ch2`
  writes `ch2.fader.v`. Nothing in the definition names a channel.
- **Parameters with defaults.** `knob` takes `label` and a range `lo`/`hi`
  defaulting to -12..+12. `label` has no default, so a strip must give one.
- **A knob drawn like a physical one.** Each knob is a fixed scale and one
  `shapes` widget over a polar drag: its `binding` turns the value into
  `turn`, the degrees the knob stands at, and every moving part reads it
  through `rotate`. An eight-toothed star `polygon` is the knurled skirt;
  a round cap and an accent pointer sit on it. The scale is one `ticks`
  line that never moves: eleven marks over the 300-degree travel. The drag
  is `relative`, so a finger covering a 12 mm knob turns it by the angle
  travelled; its middle (`zone.ring.inner` 3.5 mm) holds the value and
  `zone.pad` grabs 2 mm round it.
- **A parameter may be an expression.** The cross fader writes `xf`; each
  strip receives it as `xfade`, `-0.8 * max(xf, 0)` for A and `0.8 *
  min(xf, 0)` for B, `xf` running -50 to 50, and its meter adds it to the
  fader's level; the master meter shows the louder group through the same
  fade. Move the cross fader towards B and channels 1 and 2 go dark.
- **Reaching out of an instance.** The master fader is an instance with
  id `master`, so its value is `master.v`; every strip's meter reads it as
  the global `/master.v`.
- **A smaller panel drops the knobs.** Each knob instance carries
  `when: {compact: {hidden: true}}`, placing its root, so on a 320x240
  panel the strips keep their faders and meters.
- **One replaceable meter.** How the LED meter draws lives in `vu_meter`
  alone: one `shapes` widget whose `binding` computes the level once a
  frame, its ten cells each lit while `level > i` and dimmed to a quarter
  otherwise. Changing it changes all five meters.

## What it costs

Measured (lvglcmp, one build, x86-64): 42,171 B of heap is this
document's own, about 18.5 KB of it the parsed document and the rest the
shapes groups, lines and expressions built from it, plus 48,672 B used /
49,640 B at peak of LVGL's shared pool. The docs page runs the same code as
wasm32, whose struct sizes match the esp32s3's: 38.3 KB heap, 29.9 KB pool.
The same desk with each meter as ten widgets used 67,912 B of the pool. A
component is written out once per instance, so each of the eight knobs
costs what one does: about 2.5 KB of heap at target width (its document
nodes 0.9 KB, star points 0.4 KB, scale 0.3 KB, group 0.3 KB, pointer
0.2 KB, expressions 0.2 KB) and 0.8 KB of pool. Turning is vertex
arithmetic; no LVGL layer or pixel buffer is involved. A second star
(sixteen teeth) cost another 8.6 KB, and a bolder min/centre/max line
3 KB of heap and 3.2 KB of pool. Five meters redraw every frame; a knob
redraws only while it turns.

## Look at

Four strips and a master, each meter lit to its fader: channel 3, at +4 dB,
reaching yellow; channel 4, at -12 dB, low in green. Each knob's pointer
and knurling stand at its value: channel 1's gain a little right of the top
mark, channel 3's EQ left of it. The cross fader sits in the middle, so
both groups play. Drag it to B and the meters of channels 1 and 2 fall dark
while 3 and 4 play on.
