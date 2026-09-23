# carousel

A wall panel's room picker: five rooms, one full-width card per swipe.
First real caller of `"snap": "child"` (SPEC.md §3) on a hand-authored,
horizontally-scrolling row - the two existing callers both scroll an
`each`-bound list vertically instead.

## What this demonstrates

- A snap carousel is a container property (`"snap": "child"`) plus a sizing
  choice (`w: "100%"` on each card), not a new node kind.
- Five 100%-wide siblings ask for 500% of the row's width; `lumilangcheck.py`
  does not warn, because `rooms` carries `scroll` - sizing children to the
  viewport is the point of a scrolling row, not an overflow bug.
- `grow`/`fill` cannot do this: a scrolling axis has no bound to divide, so
  cards are sized in percent of the content box instead.
- Verified on a real QEMU drag, not just a frame dump: `espsim drag 250 140
  40 140` (a 210px pull) moves the view by exactly one 300px card pitch;
  `espsim drag 200 140 140 140` (a 60px pull, under half a card width)
  snaps back to where it started.
- Tapping a card emits `room.<id>`, the same `on.tap`/`emit` shape
  `each.lumi.json`'s row buttons use.

## What the grade said

`uicheck` against the generic manifest: 0 errors this document owns (the
standing `TOUCH-14` manifest artifact aside - `heatpump/NOTES.md`
documents it), one `TOUCH-20` advice ("4 target(s) are below the fold") -
expected for a one-card-per-swipe carousel, not a defect.

## Look at

    python3 generate.py            # (re)writes carousel.lumi.json
    python3 generate.py --check    # CI's shape: diff + lumilangcheck, write nothing
    sh ../render.sh carousel       # writes carousel.png

`carousel.png`: "Rooms" over one full-width card - Living Room's name and
"72°F · 3 lights on" centred on it. The other four rooms exist in the
document, one swipe away, and are deliberately not in the frame.
