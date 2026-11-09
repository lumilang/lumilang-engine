# vector-path

A `shapes` group of `path` children: one Material Design outline at three
sizes, a ring whose hole comes from its winding beside one whose hole comes
from `even-odd`, and a star of cubics with a heart on it.

## What this demonstrates

- **A path is an outline, not a bitmap.** `d` holds absolute `M`, `L`, `C`
  and `Z` commands on the plane `view` names (here the 24-unit grid icons are
  drawn on); the box's `width` and `height` stretch that plane, so one `d`
  draws at 6, 12 and 20 mm with no second copy and no blur. The panel cuts
  each curve at the size it draws, within 1/16 px, and fills by covered
  area as a polygon is.
- **Holes come from the fill rule.** The left ring's inner contour runs the
  other way, so `non-zero` (the default) leaves it empty. The right ring's
  two contours run the same way; `even-odd` makes the inner one a hole
  anyway.
- **Paint is the class's.** `fill-color` fills, `opacity` fades: the star
  and the right ring share `warm` at 70 %.

## What it costs

Measured on the host harness at 480x320: the screen builds 3 nodes and uses
1,648 B of LVGL's shared pool (2,069 B at its peak). The seven paths keep
727 B of their own (16 B a path, 4 B a point, 1 B a command) beside their
`d` text in the document; a screen with paths keeps one edge buffer, 52 B
an edge, sized to the most edges one draw cut.

## Look at

Three houses of the same shape growing to the right, each with its door
cut out; a ring with a clear hole, then a translucent ring with a smaller
hole; a translucent four-point star with a solid heart on it. Every edge is
smooth at every size.
