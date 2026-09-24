# energy-flow

Three sources feeding a house: the worked example for routed, flowing
connections. Every link is a `line` whose points the device computes.

## What this demonstrates

- **A connector names elements, not coordinates.** Each link states which
  two elements it connects; the router reads their real positions and
  re-routes automatically whenever the panel's size changes.
- **Ports on the same side spread out, not stack.** All three links arrive
  at the house from different sources; the router spaces them along that
  edge in the order their far ends sit.
- **Speed and density come from a bound magnitude, not a stated duration
  or particle count.** A link's flow speed follows the wattage it's bound
  to directly — the document never states a time.
- **A link carries the colour of what's on the end of it** — solar,
  grid, battery — from the same small set of theme tokens the rest of the
  document uses, not a hex literal.
- **Zero is a resting state, not an empty one.** A link bound to zero
  draws as a still, unanimated track — a dashboard is idle most of the
  time, and that should look calm rather than broken.
- **A reading and the value driving it are different state keys** — one
  is the string a person reads, the other is the number the animation's
  speed comes from. LumiLang has no built-in number formatting.

## What it costs

Measured directly: 9,522 B live / 10,706 B at its peak of this
document's own memory, plus 14,944 B used / 15,936 B at its own
high-water mark of LVGL's shared pool.

## Look at

Three source cards — Solar 2.4kW, Grid 0.9kW, Battery idle — feeding a
"House 3.3kW" card below, connected by routed lines with moving particles
on the active links and a still line on the idle one.
