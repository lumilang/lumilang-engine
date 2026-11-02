# room_iso

A living room drawn as a cut-away isometric corner, and the room's controls
at the same time: the pendant, the floor lamp, the TV and the blind in the
picture are what a finger touches, and what a server's state moves.

## What this demonstrates

- **A projection in the generator, not in the document.** Every point is a
  world coordinate (floor 10 x 10, walls 7 high) put through one 2:1
  isometric projection and written as a position of the scene box. Faces are
  painted by the way they point: the floor `surface-3`, the two walls
  `surface-1` and `surface-2`, the walls' cut tops `outline`, each polygon
  edged in `outline` so a 1-bit panel, where every surface is paper, still
  draws the room as lines.
- **One widget for the whole drawing.** Slab, walls, rug, sofa, window,
  TV, lamps and the light they cast are the children of one `shapes` node.
  A small part draws in a frame of its own (its bounding box), because a
  coordinate is a whole percent of the box it is given in.
- **The picture is bound, not redrawn.** The blind's lower edge is two
  points whose height reads `drop`, a `binding` of `blind.position` with an
  `ease`: a server's new position slides the blind, a finger moves it
  directly. The pendant's pool on the floor and the wash on both walls are
  translucent discs sized by `ceiling.level` and hidden while the light is
  off; a lampshade is `light` while on, and so is the TV's screen `accent`
  while it plays.
- **Targets over the picture.** Transparent boxes, each at least 7 mm and
  2 mm clear of the next, sit over the parts: a tap on the pendant, lamp or
  TV reports the toggle with the value asked for. The bead on the pendant's
  cord is a relative drag on `ceiling.level`: pull it up to brighten, and
  the pool and wash grow as the finger moves. The blind is a relative drag
  as tall as the window: the edge moves as far as the finger does, whatever
  the slant of the wall, and a hold toggles it.
- **Isometric drags are upright.** A blind rises and falls along the wall's
  vertical, and vertical stays vertical in this projection, so a `y` part is
  the whole gesture.
- **Five panels, one drawing.** A box has no aspect ratio of its own, so the
  scene's width and height are a share of the root per size class, keeping
  the drawing's proportions on each panel. The readouts beside it and the
  cord's grip drop on a compact panel; a round one keeps the room and one
  target, the ceiling light, since a 1.28" disc fits no second 7 mm target
  2 mm clear of it.

## What it costs

Measured on a 64-bit host in the night state: 40,500 B of heap is this
document's own (41,124 B at peak), and 20,080 B of LVGL's shared pool is
used (21,248 B at its high-water mark), for 31 widgets on a 3.5" or wide
panel, 8 on a compact one and 5 on a round one. At rest it costs 0.16% of a
160 MHz core; while the blind moves every frame, under a finger or a
server's feed, 33%: the polygons behind the window are filled again with it.

## Look at

Night: the pendant and the floor lamp lit, their pools on the rug and the
floor, a warm wash on both walls, the TV playing and the blind drawn down
over a dark window. Drag the blind up and the evening sky shows; turn
`sun.up` on and it is blue.
