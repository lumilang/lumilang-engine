# parking_hud

A garage parking aid as a wireframe docking scope: frames of a tunnel rush
past, a port grows at the vanishing point and brackets close on it. When they
meet, the port lights up as a green NICE sign; too far in it turns into a red
STOP, and beyond that into BACK.

## What this demonstrates

- **One state key drives the whole picture.** `d` is the distance to the mark
  in centimetres: above 0 still to go, below 0 past it. Blue far away, yellow
  from 50, green from 5, NICE from 0, STOP from -5 and BACK from -10. The
  state files beside the document hold one reading in each zone: 150 (`far`),
  30 (`slow`), 5 (`near`), 0 (the default), -5 (`stop`) and -10 (`back`).
- **Praise before the alarm.** The right place is a zone of its own with its
  own word, so a driver sees that the car stands well, not only that it has
  gone too far.
- **A zone is an eased 0 or 1.** A colour is
  `mix(mix(blue, yellow, slow), green, near)`, and `slow` and `near` are
  `binding` entries with an `ease`: the picture crosses from one colour to the
  next instead of jumping. The geometry eases with `"ease": "follow"`.
- **A group just shown does not ease.** The signs' group is awake from 5 cm
  before the mark, with its shapes hidden, so NICE can bloom when `d` reaches 0.
- **One document for every panel shape.** Each group's `binding` reads the
  group's own size as `w` and `h`. A wide glass has the scope in the middle and
  the words beside it; any other glass has large figures above the scope.
- **Perspective from one expression.** A thing D cm ahead is drawn at scale
  60 / (D + 60), so the tunnel moves with the car.
- **Frames and floor marks from `repeat`.** Eight tunnel frames, six chevrons
  and five cross bars are one shape each; the instance number places it in
  depth and hides it once it is behind the viewer.
- **Phosphor from three strokes.** A trace is the same line drawn three times:
  a wide translucent stroke, a narrower one and a thin bright core. One light
  (`fill-glow`) lies behind the port.
- **One thing on a clock.** Only in BACK do three chevrons run in sequence on
  `g.uptime`, in a small group of their own.

## What it costs

Measured in the renderer built for a 64-bit host, on an 800x480 panel: the
heap holds 59,737 B for this document at 0 cm and 74,015 B at 5 cm, where the
tunnel and the waiting sign are both alive (77,143 B at its peak while
building). A panel's 32-bit pointers need less. The price is the layout: every
point is an expression of the glass's size. It needs no pattern, shadow or
ramp, and only BACK runs on a clock.

## Look at

A near-black glass: "000" with its last figure bright green and "CM" beside
it at the left, a solid green octagon ringed in white with NICE struck across
it in the middle, "BAY 1", "NICE" and "PARK" at the right, and no tunnel.
