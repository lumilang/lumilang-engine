# espresso

An espresso machine's screen: the motion model's own worked example
(UI-35). A boiler climbing to temperature, a pressure needle, water moving
to the cup while a shot pulls, a pill that changes colour with the phase,
and a button.

**The whole document contains two motion words and no duration.** The two
are the `flow` on the pour and the `transition` on the pill. Everything
else that moves does so because of what it is.

## What this demonstrates

- **A bound value sweeps because it is a bound value.** The boiler `arc`
  and the pressure `needle` carry no motion property at all. The `value`
  role in `lumilang/motion.json` gives them 300 ms ease-out on a panel that
  animates and 0 ms on a reflective one, and the one animation bridge in
  `lumilang.c` retargets them from wherever they visibly are.
- **`transition` names a property, not a time.** The pill takes a second
  class while brewing (`"s": ["pill", {"$": "brewing", "eq": 1, "then":
  "pill_on"}]`) and `{"transition": {"prop": "bg"}}` says the colour should
  ease rather than jump. How fast is the `state` role's business.
- **The pour is a route and a flow together.** `{"route": {"from":
  "water.e", "to": "shot.w"}}` gives it its points on any panel, `flow`
  makes the dots travel at the rate the pump reports, and
  `"hidden": {"$": "brewing", "eq": 0}` takes it off the screen when no
  shot is pulling - one line doing three things, none of them a coordinate
  or a duration.
- **The same file on e-paper.** `espresso-grey.png` is drawn once and
  holds: the arc is at 93 degrees rather than sweeping to it, the pour has
  no dots, and every number is readable. Nothing in the document had to
  know which panel it landed on.

`sh ../render.sh espresso` draws it at every size and class in
`renders.conf`; `espresso.png` is the committed one.

This screen is designed for a 480-class panel or a square one; at 320x240
there is not room for two dials, a bar and a button, and the document says
nothing about panels - `designed_for` in a plugin's manifest is where that
belongs.

## What it costs

`lumilangcheck` accepts it and warns that it retains 21 KB of internal DRAM
while it is up (44-58% of what an esp32c3 has free) - a dense screen with a
lot of bound text. That is a real number to weigh before shipping something
this busy, and it is the checker's job to say so rather than this
directory's to hide.
