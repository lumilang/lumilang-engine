# parking_hud

A garage parking aid as a phosphor docking scope: frames of a tunnel rush
past, a port grows at the vanishing point, and brackets close on it until
they lock.

## What this demonstrates

- **One state key drives the whole picture.** `d` is the distance to the stop
  line in centimetres: above 0 still to go, below 0 past the line. Above 100
  the screen says keep coming, from 100 down to 15 slow down, from 15 down to
  -15 stop, and below -15 back up. The state files beside the document hold
  one reading in each zone: 240 (`go`), 62 (`slow`), 4 (the default) and -28
  (`back`).
- **Perspective from one expression.** A thing D cm ahead is drawn at scale
  60 / (D + 60). Each `shapes` group binds a few names computed from `d`,
  eased with `"ease": "follow"`, and every point is an expression of them,
  so the tunnel moves with the car.
- **Frames and floor marks from `repeat`.** Eight tunnel frames, six
  chevrons and five cross bars are one shape each; the instance number
  places it in depth, hides it once it is behind the viewer and picks a
  dimmer class the further away it is.
- **Round on any panel.** Points are in units of the glass's shorter side
  (`min(vh, vw)`), so the port stays an octagon.
- **Phosphor without a blur.** A trace is the same line drawn two or three
  times: a wide translucent stroke, a narrower one and a thin bright core.
- **A group per zone.** Tunnel, port, lock and over-travel are separate
  groups hidden by zone, so on the mark the tunnel is not drawn at all.
- **One thing on a clock.** Past the line the outline flashes and three
  chevrons run in sequence on `g.uptime`, in a small group of their own.
- **Scan lines on large panels only.** 116 one-pixel rules from one
  `repeat`, shown by `when.wide`.

## What it costs

Measured in the renderer built for 32 bits, on an 800x480 panel in the stop
state: 18,554 B of this document's own memory once parsed (21,036 B at its
peak while building), plus 6,548 B of LVGL's shared pool once drawn (7,644 B
at its high-water mark; 3,460 B of that is in use before any document loads).
It needs no pattern and no shadow, so a panel whose firmware is built without
them draws it all the same. Only the over-travel alarm runs on a clock.

## Look at

A near-black glass with a thin rim: a solid red octagon ringed in white with
STOP struck across it in the middle, "RANGE", a drawn 4 after two dim
zeros and "CM" at the left, "BAY 1 ON MARK" at the right, faint scan lines
over all of it, and no tunnel.
