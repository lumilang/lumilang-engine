# carousel

A wall panel's room picker: five real rooms, one full-width card per swipe.

`"snap": "child"` (SPEC.md §3: "`"snap": "child"` aligns the child nearest
the container's start to it when the finger lifts, immediately") had no real
caller before this document - only `lumilang/fixtures/each.lumi.json` and
`each_paged.lumi.json` set it, and both do it on an `each`-bound list that
scrolls *vertically*. This is the property's first worked example, and a
different shape from either fixture: a small, literal, hand-authored set of
cards (no `each`) scrolling *horizontally* - `"scroll": "x"` on the `rooms`
row, each card `w: "100%"` of the row's own content box, so a swipe never
leaves a card half-shown. Tapping a card emits `room.<id>`, the same
`on.tap`/`emit` shape `each.lumi.json`'s row buttons already use.

## What this demonstrates

- **A snap carousel is a container property plus a sizing choice, not a new
  node kind.** `"snap": "child"` on `rooms`, and `w: "100%"` on `card` (SPEC.md
  §3's "Percent is of the content box") - one card is exactly the container's
  own width, so the boundary a swipe settles on is always a whole room, never
  a sliver of the next one.
- **`check_percent()`'s overflow warning is exactly what this document wants,
  and it stays quiet.** Five 100%-wide siblings ask for 500% of the row's
  width plus gaps - `lumilangcheck.py`'s own comment on that check names the
  reason it does not fire here: "the row may be meant to scroll." `rooms`
  carries `scroll`, so the check skips it by name.
- **`grow`/`fill` never gets a look in.** A scrolling main axis has no bound
  to divide, which is why the room cards are sized in percent of the content
  box rather than `fill` - `fill` on a scrolling row's children would share
  the *viewport* width among all of them (one fifth of a card each), not give
  each one the viewport.
- **Real content, not lorem**: the same `rooms` concept
  `lumilang/fixtures/each.lumi.json` already names, sized for the whole-home
  panel this format targets - a name, a temperature, and what is on.

## Cost

18 nodes (5 cards x 3 - the card, its name, its status - plus the header and
the two wrapper containers), 10,368 B of widget pool, 13,020 B of internal
DRAM retained while the screen is up (132 JSON values, 204 string copies, and
3,836 B of text kept verbatim for DEV-9) - 27-35% of the 36-47 KB this board
has free `[qemu esp32c3, lumilangcheck.py]`. The first draft wrote `w`, `h`,
`align`, `justify` and `gap` on all five cards individually;
`lumilangcheck.py`'s own advice ("written on all 5 nodes ... moving it into
'card' costs nothing and saves 20 value(s)") folded them into the `card`
style instead, which is what the committed document does - a smaller
document was the *correct* one here, not a trade against something else.

## What the grade said

`uicheck` graded a real widget-tree dump pulled off a booted QEMU firmware
(below), against the generic `manifest.example.json` that carries no
`designed_for`: 0 errors that are this document's to fix, 1 piece of advice.

- `TOUCH-14` - "the manifest declares no designed_for" - pre-existing and not
  this document's own gap, the same finding `clock-face/NOTES.md` already
  records against the same generic manifest.
- `TOUCH-20` (advice) - "4 target(s) are below the fold of this scrolling
  view — reachable, not visible: kitchen, bedroom, office, garage." This is
  the design working as intended, not a defect: a one-card-per-swipe carousel
  puts four of five rooms off-screen by construction, and `uicheck` calling
  them *reachable* rather than *clipped* is the distinction TOUCH.md rule 16
  exists to draw (a `scroll`-ing ancestor's overflow, not a fixed one's).

An early check against the live firmware's `muted`-on-`surface` card text
came back **wrongly** flagged `UI-11` (APCA Lc 62.1, under the generic
75-point label floor) - the wrapper this document's own render feeds `espsim
tree`'s dump lacked the `theme`/`mode`/`display`/`seed` fields
`lumilang/TREEDUMP.md` names, so `check_contrast` had no way to recognise
`muted`/`surface` as a pair the theme model states its own, lower floor for,
and graded it at the generic WCAG one instead. Filled in (`hearth`, `dark`,
`colour`, the compiled default seed), the same dump grades clean - a gap in
this verification's own harness, not in the document, and not otherwise
worth a document change.

## Real QEMU render: does it settle?

Every other worked example's runtime evidence in this directory comes from
`plugin/host/harness.py`'s host-compiled tier - real `lumilang.c`, real LVGL,
no QEMU. `"snap": "child"` had never been driven by an actual drag before
this, so the check that matters here is the one QEMU can do and the host
tier cannot: a finger, a release, and whether the view lands on a card
boundary rather than wherever the finger let go.

`panel/main/sim_control.c`'s `LUMILANG <doc>` bench verb (behind `PANEL_SIM`,
the console-UART route a real board has no equivalent of) pushed this
document straight into a booted `esp32-lab` QEMU firmware with no plugin in
front of it. `espsim tree` before any touch:

    living x=14   kitchen x=314   bedroom x=614   office x=914   garage x=1214

Card pitch 300 px, `rooms`' own viewport 292 px wide at x=14 - only `living`
is inside it, the other four are `TOUCH-20`'s "reachable, not visible."

**A 210 px drag** (`espsim drag 250 140 40 140`, comfortably past the 2 mm /
~12 px scroll-vs-tap threshold `lumilang_layout.inc` sets, and well short of the
300 px pitch) settled at:

    living x=-286   kitchen x=14   bedroom x=314   office x=614   garage x=914

Every card moved by exactly 300 px - one whole pitch, no more - landing
`kitchen` precisely on the container's start (`x=14`, the same x `living`
started at). Not a drag-proportional stop: the container's own scroll offset
after a 210 px pull is a 300 px move.

**A 60 px drag in the same direction** (`espsim drag 200 140 140 140`, again
past the tap threshold, well under half the 292 px card width) landed back
on the exact same position - `kitchen` still at `x=14`, nothing moved. A
plain scrolling container (no `snap`) would have stopped wherever the finger
released, roughly 60 px short of where it started; `LV_OBJ_FLAG_SCROLL_ONE`
plus `lv_obj_set_scroll_snap_x(..., LV_SCROLL_SNAP_START)`
(`lumilang_layout.inc`'s `apply_scroll()`) is what pulled it back to the nearest
child boundary instead - the mechanism `"snap": "child"` names, seen doing
its one job on a real emulated touchscreen for the first time.

## Look at

```
python3 generate.py            # (re)writes carousel.lumi.json
python3 generate.py --check    # CI's shape: diff + lumilangcheck, write nothing
sh ../render.sh carousel       # writes carousel.png
```

`carousel.png`: "Rooms" over one full-width card, Living Room's name and
"72°F · 3 lights on" centred on it - the other four rooms exist in the
document and are one swipe away, and are not in the frame, which is the
point.
