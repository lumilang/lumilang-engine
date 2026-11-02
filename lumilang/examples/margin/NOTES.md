# margin

A small card where a few nodes want more room than the `gap` their parent gives every child.

## What this demonstrates

- **`margin` is room outside one child.** It adds to the parent's `gap` on that side; the title's `margin-bottom` opens it from the status line and nothing else moves.
- **`margin` takes all four sides, a named side one.** The card's `margin` keeps it off the screen edge; the labels and the status dot name one side each.
- **A growing child takes no margin along its axis.** On grows, so the room between the buttons is Off's `margin-left`.
- **A margin is not a target.** The 2 mm between On and Off is empty: a press there lands on neither button, and it counts as room between them.

## Look at

The card stands 2 mm off the screen edge, and On and Off stand 2 mm apart in a row whose `gap` is 0.
