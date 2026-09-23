# heatpump

A heat pump's screen, built to adapt across four very different panels: a
small rectangular strip, a wide dashboard, and a round face.

## What this demonstrates

- **One tree, two whole branches, chosen by device shape.** A card-based
  dashboard layout and a concentric-ring round layout sit as siblings
  under the root; exactly one is shown, hidden by whether the panel is
  round.
- **One state key colours four different things through a single, shared,
  nested condition.** The headline, the round gauge's lit arc, and the
  flow/return readings all read the same mode key through one reusable
  condition, rather than four separate colour rules that could drift
  apart.
- **A round face built from two overlaid, full-size children of one
  container.** A centred gauge sits underneath, a centred text stack sits
  on top of it, in that order — later in the list is what paints on top.

## Real gotchas worth knowing

- **A relatively-sized shape needs an ancestor that actually lays things
  out.** A plain container does no layout of its own — a shape sized as a
  percentage or `fill` inside one has nothing to resolve against, and
  needs a row or column ancestor instead.
- **A row or column whose children are all containers can end up not
  sized to its own content**, reporting a zero cross-axis size even
  though its children are positioned correctly. Stating that container's
  own size explicitly (rather than leaving it to hug its children) is the
  reliable fix.
- **Two size classes can both apply to the same panel at once** — a wide
  panel is also "regular," so a rule meant to hide something below the
  widest class needs its own explicit statement for the wide case, rather
  than assuming the classes exclude each other.

## What it costs

This document carries a full rectangular dashboard *and* a full round
face in one tree — both branches exist structurally even though only one
ever shows on the glass. It retains about 95 KB of internal DRAM while
its screen is up, well over what a real board has free: an honest
worst-case figure for "one tree, two completely different layouts," not
a target to shrink toward.

## Look at

A card-based dashboard: a status card, flow/return bars with numeric
readings, a weather-response curve, an efficiency figure, and heating
controls — regular and wide panels only. On a round panel, none of that:
instead, a centred ring gauge with a target notch, layered under a
centred readout of the current mode, temperatures, and a boost control.
