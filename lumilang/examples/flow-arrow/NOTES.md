# flow-arrow — a `line` node's own arrowhead (UI-35)

Demonstrates `cap`: a directional flow ("Solar" -> "Battery") built from a
`line` stating `points` and `cap.end`, drawn as a real filled arrowhead
rather than a literal `->` in a label's text - the honesty gap the
2026-09-17 RV-power dashboard POC hit, since LumiLang had no way to draw
direction before this requirement.

`cap.end: 40` is 40% of half the line's own box's shorter side (`h: 6mm`
here, so the arrowhead is a real, visible fraction of the segment's own
height) - the same percentage-of-shorter-side unit `needle.length` and
`ticks.inner`/`outer` already use, so a document author reaches for one
convention across every `line` shape.

What this does not demonstrate: a multi-hop flow diagram (several arrows
converging on one node) - one arrow, one direction, is the primitive;
composing several into a real power-flow layout is follow-on work once a
real screen needs it, tracked separately.
