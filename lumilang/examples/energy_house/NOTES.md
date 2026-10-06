# energy_house

A home's solar, battery and grid drawn as a cut-away house: PV on the roof,
the inverter and battery under it, the house's own draw, and the grid
outside the wall.

## What this demonstrates

- **A schematic is a stage and positions on it.** One `box` fills the
  panel; everything in it is placed by `at`, in percent of that box, so the
  same drawing stretches from a small panel to a wide one.
- **A pictogram is one widget.** Each is a `shapes` group in a millimetre
  box: its lines and rectangles are drawn by the group, so it keeps its
  proportions while the stage around it stretches.
- **A link reads the sign.** Each link is one `shapes` group with a named
  value `p`, an expression over state. Its dots are placed from a second
  named value that steps with `g.uptime`, run one way while `p` is positive and
  the other while it is negative, and their count is the magnitude. A chevron turned by the same sign says the
  direction in a single frame.
- **State is the readings as they come.** Signed power in kW, state of
  charge in percent and the sun's elevation in degrees. The link from the
  inverter to the house is `pv_power - battery_power`, computed on the
  panel.
- **A fill level is an expression.** The battery's fill is a rectangle
  whose height and position are computed from the state of charge, and
  whose colour a condition picks.

## What it costs

Measured directly: 33,934 B live / 34,494 B at its peak of this document's
own memory once parsed, plus 24,488 B used / 25,368 B at its own high-water
mark of LVGL's shared pool. At noon, with all four links running, the dots
cost 6.6% of a 160 MHz core, and 0.6% with every power at zero, where
nothing moves: counted instructions on a desktop build at one per cycle, an
estimate rather than a timing. The dots step every 150 ms; read from `g.uptime`
on every frame the same links cost 20.1% running and 3.0% at rest.

## Look at

A round panel draws the same readings as four arms round one junction.
By day the sun is up, the PV bar is lit and dots run down from the roof,
into the battery and out through the wall to the grid. At night the moon
replaces the sun, the roof is dim and the battery alone feeds the house.
