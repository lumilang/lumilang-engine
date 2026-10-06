# instrument_radar

A sweep radar scope: a beam turning once every four seconds with a fading
trail behind it, range rings, the sensor's field of view, and up to eight
targets that flare as the beam passes and dim until it comes round again.
The default state is a presence radar on a living-room wall tracking three
people; the `flights` state is the same document fed with aircraft around
the house, 40 km all round.

## What this demonstrates

- **One group draws the whole scope.** Rings, spokes, the trail, the beam
  and the targets are one `shapes` widget, so the scope costs the widget
  pool one object.
- **Round in any box.** Every point is written in units of the box's
  shorter side (`min(vh,vw)`) around its centre, so the scope stays a
  circle on a wide, a portrait and a round panel.
- **The clock turns the beam.** The beam's and each trail wedge's `rotate`
  read `g.uptime`; the group then redraws every frame with no state traffic.
- **A target's flare is a class pick.** Each target compares its own
  bearing with the beam's and picks a hot, warm or dim fill.
- **Targets arrive as bearing and range.** Each is one slot of the
  `tgt_brg` and `tgt_rng` arrays; a negative range is an empty slot. The
  ranges ease, so a person walking closer slides rather than jumps.
- **The fade is blended over the scope.** The trail is twelve thin wedges
  of the beam's green at 70, 45, 25 and 12 % `opacity`, drawn over the rings
  and spokes and under the targets.
- **What does not move is drawn once.** The field of view, rings, spokes,
  rim and marks read no `g.uptime` and sit below the trail, so the group's
  `"cache": true` keeps them in a PSRAM copy and each frame draws only the
  trail, beam and targets over it.

## What it costs

37.1 KB of memory live, 38.8 KB at its peak, plus 9.1 KB of LVGL's pool (10.7 KB at its high-water
mark), and the cached layer's 2 bytes a pixel of the scope in PSRAM. Every
frame redraws the area the beam and trail sweep: about 2.2 million x86
instructions a frame at 480x320 and 3.3 million at 800x480.

## Look at

A green scope with three rings and six spokes, the top third lit as the
sensor's field of view, three diamonds in it, and the beam pointing down
and to the right with a stepped trail fanning back towards three o'clock.
