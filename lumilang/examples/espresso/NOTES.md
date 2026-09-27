# espresso

An espresso machine's whole screen: every motion role at once, and the
first example here that adapts across panel sizes and shapes. Six panels
from one document — a 36mm-tall bench strip, a 240mm-wide dashboard, and a
23mm round dial all included.

## What this demonstrates

- **A bound value sweeps because it is a bound value.** The boiler `arc`
  and the pressure `needle` carry no motion property at all — binding a
  number is what makes it ease toward a new reading.
- **`transition` names a property, not a time.** The brewing pill takes a
  second style class while a shot pulls; `{"transition": {"prop": "bg"}}`
  says its colour should ease rather than jump. How fast is a device-side
  setting, not something the document states.
- **A `route` finds its own path; `motion: {kind: "flow"}` moves dots
  along it at a bound rate; `hidden` takes it off the glass.** One line —
  the pour — does all three, naming only the two elements it connects.
- **A `polygon` is a genuine liquid-fill gauge.** The tank mixes two
  literal corners with a `repeat`-generated wave along the top; `fill_color`
  fills the shape independently of the outline's `stroke_color`; `clip: true`
  on the container masks the fill to its own rounded corners. See
  `tank-fill/` for this mechanism on its own.
- **A `poc_trend` is history the device keeps**, not the document: `{"poc_trend":
  {"value": ..., "count": 16}}` names the newest reading, and the panel
  keeps the rest.
- **A gradient states two colour stops, not a whole ramp.** `{"gradient_to":
  "heat", "gradient_direction": "to_right"}` grades only the *filled* part of a bar — the
  track stays flat. Two stops on one axis is everything this LVGL build
  can draw; a mono panel refuses the gradient outright rather than
  drawing something misleading, and says so in the render report.

## Designing one document for six panels

- **Anything that can be relative, is.** A `width`/`height` of `"fill"` or a
  percentage recomputes from the box it lands in; a document that pins
  everything to a fixed millimetre size is wrong at every panel but one.
- **What truly can't be relative — a `line` carrying `ticks` or `needle` —
  is stated in millimetres and varied per size class instead.** That's the
  only place this document sizes anything by panel class.
- **A smaller panel shows less, chosen deliberately** — `when` patches
  `hidden` on captions, the phase pill, the dose bar — rather than
  cramming the same layout smaller or shipping a second document.
- **Siblings of one container agree on width for free; two containers that
  each divide their own width don't.** Two side-by-side cards belong under
  one `row`, not as two same-width columns computed separately — the
  latter drifts apart as soon as the panel's width changes.
- **A route needs a parent that is an ancestor of both its endpoints,
  listed before them** — usually the document root, since a route often
  spans the whole screen.

## Facts worth knowing before you bind a value

- **A reading and the value it's bound to are different state keys.**
  LumiLang has no built-in number formatting, so the server sends both a raw
  number (for a needle or bar to sweep to) and a formatted string (for a
  label to show) — moving one without the other leaves them out of sync.
- **A bound magnitude resolves to a whole number.** A needle bound
  0-12 can only ever point at a whole unit — binding decibars (0-120)
  instead of bars buys back the missing resolution. Choose units by the
  precision you want on the glass, not just by what's natural to read.
- **A control reflects state through its own visibility, not a bound
  label.** The Brew/Stop control is two buttons, each with a bound
  `hidden`, rather than one button whose text comes from state — so the
  word on the glass and the action it performs can never disagree.

## What it costs

Measured directly: 22,929 B live / 29,397 B at its peak of this document's
own memory, plus 21,312 B used / 31,120 B at its own high-water mark of
LVGL's shared pool — against the 36-47 KB a real board has free. That's the price of carrying every
motion role and all six panel adaptations in one document, not a defect.

## Look at

Mid-pour: the boiler arc and pressure needle mid-sweep, water flowing
from tank to cup, the tank drawn down, a shot trend with history, and the
lit brewing pill. On a compact panel the phase pill and dose bar drop for
room; on a wide panel the same reading spreads out. The trend is built
from sixteen real readings applied one at a time, so it shows a shot that
actually happened rather than a straight line.
