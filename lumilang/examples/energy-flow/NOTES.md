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
  edges: the three strokes are deliberately 0.5, 0.7 and 0.4 mm, and a
  flow's particle is twice its own stroke wide, so equal centre spacing
  would not have looked equal.
- **Ports are spread, not stacked.** All three links arrive at `house.n`.
  The router spaces them along that side in the order their far ends sit,
  which is why they do not cross each other on the way in.
- **Speed and density are a magnitude, not a duration or a count.**
  `motion: {"kind": "flow", "value": {"$": "solar_w", "min": 0, "max":
  4000}}`. The loop is 6000 ms at `min` and 1000 ms at `max`, and `count`
  is the number of particles at the top of the range, not a fixed number of
  them, because `lumilang/motion.json` says so; this document never states a
  time.
- **A link carries the colour of what is on the end of it.** Solar is
  `warn`, the grid is `cool`, the battery is `ok` - three theme tokens, no
  hex anywhere, and the same three colours survive the grey render as three
  distinguishable lightnesses.
- **Zero is the resting state, and it is in the state file on purpose.**
  `batt_w` is 0, so the battery link is drawn as a still track with nothing
  on it and no animation running - a dashboard is idle most of the time,
  and a link that animates at zero says energy is moving when none is.
- **The label and the flow read different keys.** `solar_txt` is the
  formatted string a person reads; `solar_w` is the number the magnitude
  comes from. LumiLang has no number formatting - the server owns the screen,
  so the server owns the units.
- **The e-paper render is the same document**, and it grades legibility, not
  motion. `energy-flow-grey.png` shows the wattages still readable once the
  colour is gone, which is the property the `still` goal is about. It does
  **not** show what an e-paper panel does with the flow: `render_harness
  --display grey` is a post-process over the finished colour pixels (see
  that file's DISPLAY-CLASS POST-PROCESS note), so the document is always
  drawn under the `colour` class and the particles are in this PNG. On glass
  that cannot animate there are none - `LUMILANG_CLASS_ANIMATES` is colour
  only, `lumilang_motion_draws()` answers no, and `apply_flow()` returns before
  it starts anything. That is checked in `lumilang/test_motion.py`, at the
  model, because no tool in this repo renders a display class.

`sh ../render.sh energy-flow` draws it at every size and class in
`renders.conf`; `energy-flow.png` is the committed one.

## What it costs

`lumilangcheck` accepts it against `lumilang/manifest.example.json`. The routing
itself allocates nothing per frame: the router's input and output share one
heap block made by the first route on the screen, and it is freed with the
screen.
