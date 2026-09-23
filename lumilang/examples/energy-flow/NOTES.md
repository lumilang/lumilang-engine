# energy-flow

Three sources feeding a house: the worked example for `route` (UI-37) and
`flow` (UI-36). Every link is a `line` whose points the device computes;
the only motion word in the file is `flow`.

## What this demonstrates

- **A connector names elements, not coordinates.** Each link is
  `{"route": {"from": "solar.s", "to": "house.n"}}` - no `points`, no
  guessed width. The router reads the anchors' rectangles live and
  re-routes when they move; the same file draws correctly at 320x240 and
  480x320.
- **`route_gap` is set once, on the root's class, and kept between painted
  edges** - the three strokes are 0.5/0.7/0.4mm and a flow's particle is
  twice its own stroke wide, so equal centre spacing would not have looked
  equal.
- **Ports are spread, not stacked** - all three links arrive at `house.n`;
  the router spaces them along that side in the order their far ends sit.
- **Speed and density are a magnitude, not a duration or count.**
  `motion: {"kind": "flow", "value": {"$": "solar_w", "min": 0, "max": 4000}}`
  - `lumilang/motion.json` derives the loop time and particle count from the
  bound value; this document never states a time.
- **A link carries the colour of what is on the end of it** - solar
  (`warn`), grid (`cool`), battery (`ok`): three theme tokens, no hex.
- **Zero is the resting state, on purpose** - `batt_w` is 0 in `STATE`, so
  the battery link draws as a still track with no animation; a dashboard
  is idle most of the time.
- **The label and the flow read different keys** - `solar_txt` is the
  string a person reads, `solar_w` is the number the magnitude comes from;
  LumiLang has no number formatting.
- **`energy-flow-grey.png` grades legibility, not motion** - a display-class
  post-process over the finished colour pixels; particles never animate on
  e-paper (`lumilang/test_motion.py` checks this at the model, since no tool
  here renders a display class).

## Look at

    python3 generate.py            # (re)writes energy-flow.lumi.json
    python3 generate.py --check    # CI's shape: diff + lumilangcheck, write nothing
    sh ../render.sh energy-flow    # every size/class in renders.conf

`energy-flow.png`: three source cards (Solar 2.4kW, Grid 0.9kW, Battery
idle) feeding a "House 3.3kW" card below, connected by routed lines with
moving particles on the active links.
