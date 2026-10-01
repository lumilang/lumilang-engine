# hit_shapes

A star and a U that take a press where they are drawn, not where their boxes are.

## What this demonstrates

- **`hit` replaces the box as the touch area.** It lists convex pieces: the star is
  a pentagon and five triangles, the U is three rectangles. A press anywhere in
  their union is the node's own, so a tap in the notch of the U, or between two
  arms of the star, reaches whatever is behind the box instead.
- **The pieces are one area.** A press that starts in one piece and ends in
  another is one tap; a drag that crosses the seam between them is one drag.
- **The drawing and the area are separate.** The polygon inside each box is only
  paint, the same outline the pieces were cut from. Pieces may be drawn as
  coarsely or as finely as the shape needs: up to 8 pieces of up to 8 points, and
  circles and ellipses are pieces of their own.
- **The shape must still be a finger's size.** A target is graded by the widest
  disc it holds, so the star's thin arms add nothing: its pentagon is what makes
  it a 7 mm target.

## What it costs

A shaped node is charged 48 B plus 36 B a piece from the LVGL pool: 156 B for the U, 264 B for the star.

## Look at

A lit star and a dim U. Tap the U's base or an arm: it lights. Tap inside its
notch: nothing happens.
