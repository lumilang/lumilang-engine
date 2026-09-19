# energy-flow

Three sources feeding a house: the worked example for `route` (UI-37) and
`flow` (UI-36), which is the screen both were built for. Every link between
two boxes is a `line` whose points the device computes, and the only motion
word in the file is `flow`.

## What this demonstrates

- **A connector names elements, not coordinates.** Each link is
  `{"route": {"from": "solar.s", "to": "house.n"}}` - an id and a compass
  port. No `points`, no width that had to be guessed to make a line reach.
  The same file is rendered here at 320x240 and at 480x320 and the links
  are correct at both, because the router reads the anchors' rectangles
  live and re-routes when they move.
- **`route_gap` is set once and inherited.** It is on the root's class
  (`sheet`), not on the three links, and it is kept between *painted*
  edges: the three strokes are deliberately 0.8, 1.2 and 1.8 mm, and the
  flow dots are wider than any of them, so equal centre spacing would not
  have looked equal.
- **Ports are spread, not stacked.** All three links arrive at `house.n`.
  The router spaces them along that side in the order their far ends sit,
  which is why they do not cross each other on the way in.
- **Speed is a magnitude, not a duration.** `motion: {"kind": "flow",
  "value": {"$": "solar_w", "min": 0, "max": 4000}}`. The loop is 2400 ms
  at `min` and 600 ms at `max` because `lumilang/motion.json` says so; this
  document never states a time.
- **The e-paper render is the same document.** `energy-flow-grey.png` has
  no dots and is drawn once: a class that does not animate draws no ambient
  kind, and the wattages are all still readable, which is the property the
  `still` goal grades.

`sh ../render.sh energy-flow` draws it at every size and class in
`renders.conf`; `energy-flow.png` is the committed one.

## What it costs

`lumilangcheck` accepts it against `lumilang/manifest.example.json`. The routing
itself allocates nothing per frame: the router's input and output share one
heap block made by the first route on the screen, and it is freed with the
screen.
