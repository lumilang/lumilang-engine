# garden

A garden drawn as the control for its irrigation: three raised beds are
three valves, the sky is the weather, and a lamp stands on the lawn. Tap a
bed to open or close its valve; tap the lamp to switch it.

## What this demonstrates

- **Scenery that carries state.** The sky is four flat bands, blue by day
  and a dark ladder by night, with the sun, or the moon and stars. One more
  cloud shows for each quarter of the cloud cover, and the sun's rays
  shorten as it grows. While the rain sensor reports rain, the clouds turn
  grey, the sun goes and rain falls from them. Each bed's soil is coloured
  by its moisture (dark when wet, brown when damp, tan when dry), and when
  it is dry its plants droop and fade.
- **Flat, two-tone, cheap.** Hills, a picket fence, a lawn whose light and
  dark greens meet in a sawtooth, a tree and the corner of the house are
  boxes, polygons and lines inside a few `shapes` widgets. Every row of
  pickets, stars, cloud puffs, beds and plants is one `repeat`, placed by
  `at` expressions of `i`; the three beds' plants are one repeat of fifteen,
  each reading its own bed's state through `floor(i / 5)`. Night darkens
  each part through a class that follows daylight, and one translucent box
  over the lawn.
- **Motion in steps.** A sprinkler throws an arc of drops while its valve
  is open, and rain falls, each moved once per beat (200 or 250 ms) through
  one named value `floor(g.uptime / beat)` that is zero while nothing runs, so
  a garden with every valve shut and no rain does not redraw.
- **Controls over the drawing.** Each bed and the lamp is a transparent
  target over its drawing, at least 7 mm on every panel. A tap reports
  `valve.toggle` from the bed's id (`z1`..`z3`) or `light.toggle` from
  `lamp`, asking for the opposite of what the state says.
- **Fewer targets on a disc.** A round panel draws the beds closer
  together and keeps the outer two as targets; the middle bed is drawn from
  its state alone, and the lamp goes.

## What it costs

Measured on a 64-bit host with the night state: 20,179 B of heap is this
document's own (20,603 B at peak), and 20,280 B of LVGL's shared pool is
used (21,856 B at its high-water mark), for 26 widgets on a wide panel and
10 on a round one. At rest nothing redraws; one open valve costs about 3%
of the board's CPU, two about 4%, and rain about 5 to 6%.

Every polygon and line holds its own points, so the fence is boxes and the
lawn's sawtooth is one polygon: seven three-point teeth, or sixteen
five-point pickets, cost several kilobytes more.

## Look at

A spring morning: one cloud, the sun rising over the hills, the roses'
sprinkler spraying over wet soil, and the vegetable bed dry, its plants
drooping. At night the window and the lamp are lit, stars are out and the
hills are dark silhouettes; the lamp's pool lies on the lawn behind the
vegetable bed, and rain falls below the clouds, never across them.
