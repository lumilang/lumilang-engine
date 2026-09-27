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
- **Parameters with defaults.** `knob` takes `label`, a range `lo`/`hi`
  defaulting to -12..+12 and a `mode` feeding its `arc_mode`: the EQ knob
  passes `symmetrical`, so it lights from the middle. `label` has no default, so
  a strip must give one.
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

Measured directly: 32,710 B live / 32,730 B at its peak of this document's
own memory, 22,588 B of it the parsed document, plus 46,688 B used /
47,808 B at its own high-water mark of LVGL's shared pool. The same desk
with each meter as ten widgets used 67,912 B of the pool. Written out per
instance, the document takes 1,185 values (12,040 B on the panel) where the
text with its components takes 396 (4,396 B). Five meters redraw every
frame.

## Look at

Four strips and a master, each meter lit to its fader: channel 3, at +4 dB,
reaching yellow; channel 4, at -12 dB, low in green. The cross fader sits in
the middle, so both groups play. Drag it to B and the meters of channels 1
and 2 fall dark while 3 and 4 play on.
