# Designing for a panel somebody touches

Design rules for LumiLang documents and plugin widgets: what a *finger* imposes,
as opposed to a mouse. Most entries exist because this tree got them wrong
first. Rules are numbers where a number is checkable — CI cannot fail on "big
enough to tap"; it can on a millimetre.

Every size is physical (mm), converted per panel (rules 1, 12). The bench is
320x240 (`board.h`); the boards this project owns are 320x240 and 480x320.
Composing onto a different board is `SRV-6`.

---

## 1. A touch area is at least 6.5 mm, measured on the glass

A fingertip is 8-10 mm regardless of resolution, so every target is stated in
millimetres and converted per panel:

    px = mm x dpi / 25.4          dpi = sqrt(w_px^2 + h_px^2) / diagonal_inch

A **hit area** is where a press lands, not the drawing: the target's box grown
by its `zone.pad`, or its `hit` shape. The standard, one for every panel size:

- **Size (S1).** Every hit area is at least **6.5 mm** on its short side; for a
  shaped target, the widest disc that fits inside. The drawing may be smaller:
  the engine grows the box (the auto pad). A `polygon` or shaped node is not grown.
- **Spacing (S2).** Hit areas do not overlap and stay at least **0.2 mm** apart
  (rule 3). Overlap is on purpose only: a tap node drawn over a drag node (rule 2).
- **A press (S3).** Inside one hit area, that target's. Inside two, the nearest
  centre's. In no hit area, nobody's (rule 3).
- **Frequent and primary controls (S4):** 9 mm advised.
- **Destructive actions (S5):** a confirmation or undo step, or at least 9 mm
  with 3 mm to any other hit area; never beside the screen's most used control.
  The format cannot mark them yet, so a reviewer checks this, not a tool.
- **Sliders, arcs, knobs, drags (S6):** at least 6.5 mm across the track, an arc's
  ring at least 6.5 mm thick; along the track the length is the track's. Where a
  value must be exact and a step is under about 1.5 mm, add +/- steps.
- **Round screens (S7):** a hit area lies wholly on the glass disc.
- **Edges (S8):** a pad may reach a rectangular panel's edge, and only what is
  on the glass counts; the gesture strips (rule 21) stay.
- **Exemptions (S9):** rule 17's `note`, never for a destructive target.

**Rounded up**, because these are minima: 6.5 mm at 167 dpi is 42.7 px, so 43.
`lumilang.c` and `uicheck.py` both round up with a twentieth of a pixel of
tolerance (46.02 stays 46); `test_uicheck.py` asserts it.

`uicheck` and lumilang-tools' checker read the numbers from its `touch.json`.
`uicheck` does not check an arc ring's thickness, and S4 and S5 are a reviewer's.

| Panel | dpi | 6.5 mm is | 7 mm is | A flat 44 px would be |
|---|---|---|---|---|
| 320x240 @ 2.4" | 167 | 43 px | 46 px | 6.7 mm — about right |
| 480x320 @ 3.5" | 165 | 43 px | 46 px | 6.8 mm — about right |
| 800x480 @ 7" | 133 | 34 px | 37 px | 8.4 mm — generous |
| 240x240 round @ 1.28" | 188 | 49 px | 52 px | **5.9 mm — too small** |
| 466x466 round @ 1.43" | 326 | **84 px** | **90 px** | **3.4 mm — unusable** |

Product corollary: **a 1.43" round panel fits about 6 minimum targets
across, 4.3 inside its inscribed square** — four controls, not eight.

**A label is not a target.** Switch and label go inside one tappable row.
Half of all "unresponsive" reports are people tapping the word.

**Spend the budget where the taps are.** Constantly-hit controls get 9 mm;
rare ones may sit at the floor.

### A shaped target is the widest disc it holds

A node's `hit` (SPEC.md §7, `UI-88`) replaces its box as the touch area, and
rule 1 follows the area: the floor is the diameter of the widest disc that fits
inside it, which for a rectangle is its short side. A finger lands as a disc, so
that is the question; a star's arm that a fingertip cannot fit in adds touchable
area and no target, and a U of two thin arms is two thin targets however wide
its box. Rule 2 counts the shared area of the shapes, and rule 3 the distance
between them, so a key can sit in a U's notch if it clears both arms by 0.2 mm.
`uicheck` measures to a pixel on the glass.

### A polygon target is the shape, and grows only when told to

A `polygon` with a press (SPEC.md §7, `UI-88`) is touchable where it is drawn, and rule 1
measures the widest disc that fits in that area, pad included. It has no automatic
pad: a slanted window or door is as big as it is drawn, and a pad of 1 to 2 mm
(`zone.pad`, `drag.zone.pad` on a drag) is the stated way to make it easier to hit
without overlapping its neighbours. `uicheck` warns, rather than fails, below the floor and
names the pad; rules 2 and 3 count the shared area and the distance between the real areas.

### In a grid, the cell is the target

Cell size is `(content box - gaps) / cols`; column count and panel width
decide the target. Four columns in the 244 px a 320x240 panel gives a
document, with 2 mm gaps, is a 59 px cell — 9.0 mm. Eight is 24 px — 3.6 mm —
and nothing in the document says so. So **`columns` is at most `usable_mm / 6.7`
on the narrowest panel the document claims** (§14); `uicheck` is the
backstop, not the design.

## 2. Touch surfaces must not overlap, and structure must be transparent

Two hit areas do not overlap (rule 1, S2). Where they do, the press goes to
the node whose centre is nearest (a tie to the one drawn later) and a tap-only node
drawn over a `drag` node hands a press that moves to the drag (`UI-57`, SPEC §7):
well defined, so `uicheck` says it as advice, not an error. A `drag` node drawn
over a tap node is still an error: the tap cannot be reached in the overlap. The half that actually bit:

> **A container that does not act must not be clickable.**

A `row` that only puts an icon beside a label inside a button has no action
but sits in front of the button, so a topmost-clickable hit test finds the row
and the button never fires. Symptom: the button highlights and nothing
happens — reads as a broken handler, sends you into the plugin, the one place
the fault is not. `lumilang.c` removes `LV_OBJ_FLAG_CLICKABLE` from every
container and restores it only on nodes carrying `on`. Layout is invisible to
input. Nor does a target hold another: a card with a hold around its keys lit
under every press between them. A scrolling container takes presses only to
scroll, so it is no node's `pressed` control. `lumilang/lib/ha/README.md`'s
Touch is this rule for a library.

## 3. Leave a gap between adjacent targets

At least **0.2 mm** between two hit areas, so they never meet. A press in the
gap goes to neither. The distance is between hit areas, not drawn boxes: a 4 mm
icon is grown to 6.5 mm and needs 1.45 mm of drawn gap to its neighbour.

## 4. Put nothing important where the finger is

The hand covers what it touches and a good deal below. Feedback goes
**above** or **around** the target; a value that changes while dragging goes
at the far end of the panel from the control; a confirmation under the point
of contact is invisible by construction.

## 5. There is no hover, no cursor, and no right-click

No tooltips, hover-reveal or second button: what is not visible before the
touch is not visible. A focus ring exists only where keys do: a board with
keys or an encoder draws one on the focused node, and a touch hides it
(`SPEC.md` §12 Keys). Long-press and double-tap are
undiscoverable — a *shortcut*, never the only route. The system gestures
(rule 21) are shortcuts under this rule and discharge nothing: back does not
excuse rule 18's drawn way out (`buttons`/`edge` mode; gesture-only in
`gesture` mode), and the settings sheet still carries a visible close.

## 6. Feedback within 100 ms, or the tap is repeated

No acknowledgement within a tenth of a second reads as a miss, and the second
tap lands on whatever the first navigated to. Paid for twice here:

- Direct rendering exists in `board_qemu.c` because partial rendering cost
  189 ms a frame (`LAB-9`).
- `sim_control.c` holds a synthesised tap for 150 ms and the bench UI loop
  runs at 10 ms: a tap must outlive **two** input reads to register as
  press-then-release. At a 100 ms loop the release was missed and `espsim
  click` hung waiting for `@@TAPEND`.

Acknowledge the press first, do the slow thing after — `plugin-manager` shows
"asking the store..." before the socket opens.

A 1-bit e-paper panel cannot meet the 100 ms: a partial refresh is 0.3-0.5 s.
There the key's own click is the acknowledgement, nothing is drawn on the
press, and the result lands in one refresh (`UI-101`).

## 7. Say what happened, where they are looking

A state that changed off-screen, in a corner, or only in a log did not
change. A toggle shows its state.

## 8. Separate the destructive from the ordinary

"Forget this network" does not sit next to "connect". Distance is the cheap
defence; a confirmation step costs every correct user a tap and is for
actions that cannot be undone.

## 9. The panel is mounted, not held

A phone puts primary actions at the bottom for the thumb. A wall panel is
touched with an index finger from in front, every part equally reachable, but
may be **above eye level** — the bottom edge is hardest to see and easiest to
smear. **Nothing critical in the last 10 px.** It never rotates; what a
layout must survive is a different board (`SRV-6`).

## 10. Assume a wet, gloved, or dirty finger

Rules 1 and 3 get firmer, and gestures needing sustained contact are suspect:
a drag that breaks halfway is a tap somewhere unintended.

## 11. Determinism, because a screenshot is a test oracle

No free-running animation, no self-redrawing timer: two screenshots of the
same state are identical, which is what makes `espsim shot` an assertion.
Drive live data from an explicit update.

## 12. Where the density comes from

Resolution alone gives no dpi — 240x240 is a 1.28" round display or a 2.4"
square one, a factor of two in what a finger needs. Three sources, by trust:

1. **The board file.** `boards/*.yml` carries the physical size under
   `panel:` — `width_mm`/`height_mm` where the active area is published,
   `diagonal_mm` where only the diagonal is (`dlc35010r.yml` says 88.9). A
   round panel's size is its diameter: `esp32-2424s012.yml`'s 32.4 mm disc is
   188 dpi, where 1.28" read as a diagonal gives 265, 1.41 times too many. `tools/boardgen.py` generates it, the probe's
   handover carries it, `panel_config_t` receives it. `HW-11`.
2. **The flasher.** The bring-up page sends a measured configuration over the
   console after flashing (`WEB-3`); size rides in it as `wmm`, `hmm`, `dmm`,
   which is where a board not in `boards/` gets its number.
3. **A default, stated as one.** A panel told nothing assumes **150 dpi** and
   says so in its report.

**Shape travels the same route.** `panel.shape` is `rect` or `round`, is the
only thing that activates the `round` size class, and cannot be derived — a
round 240x240 framebuffer is identical to a square one's. Unstated is `rect`,
announced rather than assumed. A document asks for millimetres; the device
owns the conversion.

## 13. The panels we design for

Designing "for any screen" produces a layout tuned for none. A document works
on all of these and is *looked at* on the starred ones.

| | Geometry | Diagonal | dpi | 6.5 mm | Shape | Where it comes from |
|---|---|---|---|---|---|---|
| **★ Bench** | 320x240 | 2.4" | 167 | 43 px | rect | The QEMU machine (`board.h`). Every emulator assertion is at this size. |
| **★ Small panel** | 320x240 | 2.4" | 167 | 43 px | rect | Elecrow CrowPanel 2.4" (`dis03024h`) turned to landscape. Its published glass, 36.72x48.96 mm, is 166 dpi; the panel stores the 61 mm diagonal. Cheapest board, tightest budget. |
| **★ Mid panel** | 480x320 | 3.5" | 165 | 43 px | rect | Elecrow CrowPanel 3.5" (`dlc35010r`) — a board this project owns. |
| Large panel | 800x480 | 7.0" | 133 | 34 px | rect | Elecrow CrowPanel 7.0" (`dis08070h`); its 153.84x85.63 mm glass is 132 dpi across, 142 down. |
| Square panel | 480x480 | 4.0" | 170 | 44 px | rect | Guition ESP32-4848S040 (`esp32-4848s040c`; dpi from its `boards/esp32-4848s040c.yml`). The `regular` square. |
| **★ Small round** | 240x240 | 1.28" | 188 | **49 px** | round | GC9A01 1.28", a 32.4 mm disc (`esp32-2424s012`, `m5dial`). About 3 targets across its inscribed square. |
| Large round | 466x466 | 1.43" | 326 | **84 px** | round | AMOLED, a 36.3 mm disc. Densest panel here. |

The starred rows are rule 16's check set, chosen to be maximally different.
The round panels are the *densest* and *physically smallest* — the largest
pixel targets and the least room for them.

### Round is not a small rectangle

- **The usable area is the inscribed square**, about 70% of the diameter —
  170x170 on a 240 px round panel. That is the budget, not 240x240.
- **A hit area lies wholly on the disc** (rule 1, S7).
- The system keyboard is the one surface that uses the whole disc: each key row is as wide as the circle is there
  (SPEC 7, Text entry), because the square's keys are too small to hit.
- **Edges cost more than centres.** Text near the rim clips on the curve
  first; a corner target may be half absent.

`when: { "round": ... }` says this; `round` sorts before the size classes so
a later class can still adjust within it.

## 14. A plugin states what it was designed for

Every app plugin declares the shape it was drawn for:

```json
"designed_for": { "shape": "rect", "class": "compact", "min": [320, 240] }
```

- `shape` — `rect`, `round`, or `any` for a document that genuinely does not
  care (a single centred readout usually does not).
- `class` — the size class the layout was composed against.
- `min` — the smallest geometry it was actually looked at on.

Not a gate: the home screen and the store can say *"designed for a
rectangular panel; this one is round"*, and a complaint from outside the
declared range is a different bug from one inside it.

### A rectangular app must still run on a round panel

**Declaring `rect` does not lock a plugin out of a round display** — that
panel would have almost no plugins. The fallback **scales the document into
the inscribed square**; targets shrink with it — a 44 px key in a 320-wide
layout scaled into 170 px is about 23 px, **under rule 1's floor**, knowingly,
because not running is worse. Never a design method: a plugin that expects
round panels declares `round` or `any` and lays out for the inscribed square
at full size.

## 15. Size classes are the media query — use them

Any node may carry `when` (`SPEC.md` §4); the device patches properties for
the classes it is in:

```json
{ "type": "button", "id": "k7", "height": 40, "text": "7",
  "when": {
    "regular": { "height": 44 },
    "wide":    { "height": 48 }
  } }
```

- **The base value is the smallest panel.** A 600 px base renders unusably on
  the panel that cannot patch it.
- **Patch properties, never structure.** A size, a gap, a `hidden`, `row` to
  `col` — never add or remove children.
- **Classes are additive and later wins** — `round`, `compact`, `regular`,
  `wide`, then orientation. A 240x240 round panel is `round` *and* `compact`.
- **The boundaries are millimetres**: `compact` is a short side under 42 mm
  (fewer than six 7 mm squares across), `regular` runs to 100 mm, `wide` is a
  long side past it. As pixel counts the boundary sat above *both* rectangular
  boards here, so every `regular` patch was dead — the Samsung remote left
  98 px of empty panel below 7 mm rows at 480x320 when it asked for 9 mm ones.
- **Reach for flow first.** `fill`, `hug` and `spacer` handle most
  differences; `when` is for arrangements that genuinely differ.
- **If the arrangement is a fact about the app, state it.** A wrapping row's
  count is `usable width / key width`, so the same keypad was three across at
  320x240, six at 480x320, four at neither board this project owns. `columns` on
  a `row` (`SPEC.md` §3) states the count once and `when` varies it
  (`"columns": 4` compact, `"columns": 8` wide) — checkable against a screenshot.
  A key width that no longer fits **wraps**, which nothing here can see; a
  cell too small **shrinks**, a rule 1 finding. Prefer the mistake a checker
  can catch.

## 16. Render it at more than one size before believing it

`fill` does not make a layout responsive; looking at it at more than one size
does — the starred rows in rule 13. The emulator retargets by changing
`BOARD_LCD_H_RES` / `BOARD_LCD_V_RES` in `board.h` and rebuilding (QEMU's
framebuffer goes to 800x600). Check at least:

| | Why |
|---|---|
| **320x240** | the bench, and the small board. The tightest budget. |
| **480x320** | the other board this project owns. |
| **800x480** | wide. Catches layouts that stretch into a stripe of controls with an ocean of background. |

Look for: nothing clipped at an edge (the calculator's bottom key row once
fell off a 240 px panel and the screenshot looked plausible); no target under
its class floor; no text truncated mid-word; nothing stretched until it stops
reading as one control. The tree says where things are, not whether they are
legible.

## 17. Exemptions, when the trade is real

A rule that can never be broken gets worked around silently. A document may
sit under the floor when the alternative is genuinely worse — but it says so:

```json
{ "type": "button", "id": "kdot", "height": "5mm",
  "note": "under the floor: the fifth key row does not fit and dropping the decimal point costs more than 1 mm does" }
```

One JSON string on one line; the height is a physical distance. `note` is a
schema property under `additionalProperties: false`, so `notes` or `reason`
is rejected, not ignored; `lumilang_dump.c` puts it on the widget's `@@W` line
so the reason reaches a checker. An exemption nothing can read is a comment.

Legitimate when **the function would otherwise not fit** — not for decoration
or to save work. Would a person holding the panel make the same trade (dense
keypad: yes; destructive action: no)? Never shrink the target hit most, never
a destructive one. `round` panels have a standing exemption from the
rectangular grid: the corner is not there.

The system keyboard (`SPEC.md` §7, Text entry) is that trade made once for every
document: ten letters across from 6 mm a key, since the row people type on beats a
bigger key they must learn, and a multi-tap pad below that. Each key under 7 mm says so
in its dump line, and a press in a gap goes to the nearer key.

## 18. The way out belongs to the system, and an app never draws it

No window chrome, no hardware home button; an app with no way back needs a
power cycle. When every app drew its own way out the fleet had three "home"
buttons in three corners. Wrong owner.

**The way out is the operating system's, on every screen; an app does not
draw one.** A document must not emit `home`, `exit` or `quit` — `uicheck`
fails it, `lumilangcheck` refuses it against the manifest. `back` and `close`
stay the app's, as does `nav` between its own documents (`SPEC.md` §12).

Three modes, chosen in the settings sheet (`nav`), never by an app:

- **`gesture`** — rule 21's strips: left or right back, bottom home, top
  settings. Invisible (rule 5), so not the whole answer; the default because
  it costs no glass.
- **`buttons`** — an opaque bottom bar with back, home and settings, each a
  7 mm target, every document inset by its 8 mm. Refused on a round panel and
  turned into `edge`: a bar across a chord leaves a crescent.
- **`edge`** — one pill on the bottom edge, 12 x 7 mm, drawn smaller than it
  is hit. Tap goes home; hold expands the full bar for one choice or 4 s.
  Nothing is inset, so the pill covers the bottom centre — rule 22.

Home is not suppressible: `plug_back_consumed` lets an app say it handled a
back itself; a document may take the home *swipe* (`SPEC.md` §7 `on.swipe`),
and the settings sheet's Home then stays one pull-down away. Nothing turns
the pull-down off.

### What still lifts

The home app needs no back; a modal that resolves itself ("yes"/"cancel")
needs no way out, since the system's works over every layer (`SPEC.md` §11);
a single-app set is a kiosk whose settings sheet still reaches its
configuration. None lifts the prohibition: even an exempt app does not draw
`home`.

## 19. This guide is meant to be enforceable

The checks live in `lumilang/uicheck.py`, not `lumilangcheck.js`: the document
checker validates *before* layout, and every rule here is about pixels that
exist only after it. `uicheck` reads a **tree dump** (`lumilang/TREEDUMP.md`) —
a pure function of the dump, milliseconds on a host, the same checks for the
emulator's `@@W` stream and a host harness (`UI-2`).

**A plugin that violates these is a plugin to fix, not a rule to relax**; the
pre-guide plugins that fail are the backlog. **An exemption must be
machine-visible**: a checker passes a node with a stated `note` and fails one
that is simply small. A rule nobody can measure is advice.

## 20. A view that scrolls says so, and never hides the way out

LumiLang containers are pinned; `"scroll": "y"` is the only way anything moves
under a finger. Off by default: a pinned layout is one a screenshot describes
completely, and a mis-aimed tap misses visibly.

**Scroll only for genuine overflow.** A wall panel is used by feel; *muscle
memory is the feature*. Fixed layout, then a size-class patch, then a named
second page; scrolling is what is left.

**It has to look like one.** A scrollbar or a partly visible next row must be
on the glass — no hover, wheel or end bounce (rule 5) — or the ninth item does
not exist. `lumilang.c` draws the scrollbar in millimetres in its own lane;
`uicheck.py` fails a scrolling view that hides content and shows neither cue.

**The way out is never below the fold.** Rule 18's control stays outside the
scrolling node, in a header or footer that does not move. `check_exit` fails a
screen whose only exit verb is below a fold; a `note` does not excuse it.

**Below the fold is a third state, not "clipped".** `uicheck.py` reports
`TOUCH-16` for content the panel will never show and `TOUCH-20` for content
one drag away; only whether an ancestor scrolls distinguishes them, which is
why the tree dump carries `scroll`.

**A drag is 2 mm of travel.** Below it the stroke is a tap; above it the tap is
cancelled, and the list moves where there is one: where nothing scrolls the
stroke is no tap, so a try to scroll never fires what it began on. A `toggle`
is flicked: it turns however far the finger slid, unless something scrolled.
LVGL's own threshold is a fixed 10 device pixels: 1.5 mm on the bench, **0.78
mm on the 1.43" round panel**, where a press's tremor swallows the tap. 2 mm
is above a gloved finger's wobble (rule 10), below the 4 mm an edge gesture
needs, under a third of the floor.

**The fold wins over the floor.** A row straddling the fold is a sliver whose
tap reaches the neighbour; that depends on scroll position, so the checker
reports and does not gate. Prefer fewer, larger rows: every fold manufactures
one sub-floor target.

**No momentum, no rubber band, unless the view asks.** A view still moving
after the finger lifts has no settled state (rule 11, `SPEC.md` §9), and on a
resistive panel a flick is a scrape. `on.pull` (pull to refresh) and `"overscroll": "bounce"` opt one list
into both, for a capacitive panel where it is the expected feel; it settles
within 400 ms of the lift, and the default `clamp` keeps today's list.

**The bottom edge belongs to the system.** A scroll starting at the very
bottom is ambiguous with the swipe up that means Home, so **movement beginning
inside the bottom 4 mm never scrolls**: a press that does not move is still a
tap, a stroke starting 4 mm higher scrolls normally. Home has one place to
start from; a guarantee a document can revoke is not one.

**On a round panel this is worse.** The fold is a chord, so the visible row is
trimmed at both ends too, and nothing in the renderer enforces the inscribed
square yet (rule 13 states the intent). A scrolling view on a round panel is
the least trustworthy thing in this guide.

---

## 21. The system gesture strips are a motion filter, not a touch surface

The panel reserves a **4 mm strip along each edge**: inward from left or
right is back, up from the bottom is home, down from the top opens settings.
Recognised in the core before any widget sees the pointer, so no app can
capture them. Not a contradiction of rule 2, on one property:

> **A press inside a strip goes to the app. Only a drag is taken.**

The stroke is claimed only once the finger has travelled **4 mm inward,
perpendicular to the edge, within 300 ms of the press**. Until then the app
owns the pointer — a button on the very rim receives every tap; the recogniser
*observes* rather than sitting in the hit path. On a claim the widget under
the finger gets `LV_EVENT_PRESS_LOST` instead of a click.

A document may take a committed left, right or up stroke (`SPEC.md` §7
`on.swipe`): its `emit`, or a local `set` that pages with no round trip,
replaces back or home, on the same claim and the same numbers. Only an edge
stroke is offered; one that starts inside the screen stays a scroll or a
press (rule 23).

### What it does cost

**A control whose whole interaction is a drag**: a slider or arc partly in a
strip works from the middle and is dead from the end. No document is inset
for the strips - a document draws to the full panel, always - so there are
two answers, in order:

1. **Move the control.** Almost always right.
2. **Claim the rectangle back**, on a node whose drag really needs the edge:

   ```json
   { "type": "slider", "id": "balance", "width": "fill", "touch-action": "none" }
   ```

   **Never the top.** Left, right and bottom may be claimed, over the node's
   own rectangle: back has a second back gesture inside 1.5 s that reaches
   the runtime whatever the app said, and home stays one pull-down and a tap
   away in the settings sheet. The top carries settings, the escape that is
   always there, so the runtime ignores a claim on it and `uicheck.py` fails a
   document that makes one — a claim silently dropped breeds a false belief.
   A `drag` node claims its rectangle without saying so (UI-57).

### The numbers

| | Physical | At 167 dpi | Why |
|---|---|---|---|
| Strip width | **4 mm** | 26 px | Deliberately under the floor in rule 1, which it is allowed to be because it is not a target. Wide enough that a finger arriving from off the glass lands in it; narrow enough to be a minority of any control at the edge. Capped at an eighth of the short axis so a dense little panel is not mostly strip. |
| Claim | **4 mm inward, within 300 ms** | 26 px | The finger has left the strip before anything is taken. The time window is what separates a swipe in from the bezel from somebody dragging a control that happens to start there. |
| Commit | **12 mm** | 79 px | Far enough to be unambiguous, near enough not to need a second hand. |
| Floor | **6 mm** | 39 px | Nothing commits below this, however fast. A twitch against the bezel must not navigate. |
| Fling | past the floor at **30 mm/s** | 197 px/s | A thrown finger commits short; a placed one does not. |

Millimetres for rule 1's reason: 26 px is 4 mm on the bench and 1.4 mm on a
1.43" round panel. On a **round** panel the strips are 90° sectors of the
annulus outside the inscribed square — space rule 13 already denies documents
— so there they cost nothing.

Every number is a threshold in `panel/main/gesture.c` (no LVGL in it),
asserted in `panel/test/test_gesture.c` on a host in a millisecond. Starting
values chosen with reasons, not measurements; changing one edits the test too.

## 22. System chrome covers, and a document is graded under it

`buttons` mode takes 8 mm off the bottom and the renderer applies the inset
itself — a keypad that filled 320x240 in `gesture` mode may lose its bottom
row. `edge` mode insets nothing and the pill sits on the bottom centre — a
calculator's `=`. Neither is a bug in the chrome; its sameness is its value
(rule 18). `uicheck` grades from the `@@PANEL` line's `nav` and `bar`: a
target whose centre a `sys_*` widget takes is an error (`TOUCH-22`), one
partly under it is advice, what the bar pushed below the fold is ordinary
clipping. A document that only passes in `gesture` mode is not finished. The
chrome is itself a LumiLang document in the system layer `sys_nav`,
graded by the same checker.

## 23. Four layers can claim a stroke, and a claim is never partial

| | Layer | Claims when | Enforced in |
|---|---|---|---|
| 1 | **Wake** | the panel was off when the finger landed | `panel/main/gesture.c` (`wake_t`), wired in `panel_gesture.c`'s read callback |
| 2 | **System gesture** | the press was in an edge strip and travelled 4 mm inward within 300 ms | `panel/main/gesture.c` (`gest_t`), same read callback |
| 3 | **Scroll** | the press was on a view that can scroll and travelled 2 mm | LVGL, with the threshold set by `lumilang.c` |
| 4 | **Tap** | the finger lifted within 2 mm of where it landed, never having been further, and nothing above took it | `lumilang_tree_input.inc`, at the lift |

> **A layer that claims a stroke cancels every layer below it, and a claim is
> never partial.**

Whatever takes a stroke takes the press, every movement sample and the lift.
The three classic bugs are partial claims: swallow a waking **press** and let
the **release** through (a button fires from a sleeping panel); swallow both
but feed movement to the recogniser (a brush past a sleeping panel navigates);
scroll a list *and* deliver the tap it started on.

Each layer cancels the one below differently:

1. **Wake** rewrites the sample to a release before anything sees it; LVGL is
   never told a press happened.
2. **A system gesture** takes the pointer with `lv_indev_wait_release()`:
   `LV_EVENT_PRESS_LOST` to the widget, further press samples dropped until
   the lift.
3. **A scroll** takes the press at 2 mm, and a stroke that long is no tap even
   where nothing scrolls (`tree_past_tap()`). Without that line a try to scroll
   fires whatever it started on, silently. Hence `plugin/host/scenarios/stroke-precedence.yml`: correct
   by construction is exactly what nothing fails when it changes.

### A drag sits between the scroll and the tap

| The finger, from the press | On a drag | On a tap inside or over a drag |
|---|---|---|
| lifts under the slop (2 mm) | an `x`/`y` drag sets where it landed; others move nothing | the tap fires; the drag moves nothing |
| passes the slop along a drag's axis | the drag takes the press to the lift: no scroll, no tap | the same |
| passes it across a 1-D drag's axis first (a knob's axis is up and down) | the page scroll takes it, else nobody; nothing written | the same; the tap never fires |
| drifts across the axis after the drag took it | still the drag's | still the drag's |

Enforced in `lumilang/engine/lumilang_drag.inc` (the claim takes the scroll chain off the pressed node until the lift);
`panel/test/test_touch_arbitration.mjs` drives every row on `lumilang/examples/touch_arbitration`.

### Where the order and the numbers disagree

Layer 2 claims at 4 mm and layer 3 at 2 mm, so on the numbers a list at the
bottom of the screen would eat the way home. The strip belongs to the gesture
layer: **a stroke that begins inside the bottom strip never scrolls** (rule
20). `panel_gesture.c` takes `LV_OBJ_FLAG_SCROLLABLE` off every scrolling
view for that stroke — on the screen **and on the top layer**, where the
settings sheet and navigation bar live; that half was missing until each
boundary got a test, because no document in the tree scrolled.

The scroll threshold is 2 mm, not LVGL's fixed **10 device pixels** — 1.5 mm
on the bench, 1.9 mm on the 7", 1.35 mm on the 1.28" round, **0.78 mm** on a
466x466 AMOLED. `lumilang.c` states it in millimetres (`SCROLL_LIMIT_MILLI`, via
`lv_indev_set_scroll_limit()`). The opposite failure matters as much: a press
that wobbles a pixel or two **must still be a tap**; too low a threshold gives
a panel where half the presses do nothing, and nobody reports that.

## 24. A slider track in a still surface is a row of taps, 3.5 mm apart

A surface that gets a press and no drag (an Android home-screen widget) cannot move a slider, an arc or a pad, so the
runtime lays a tap area at each position along them, 3.5 mm apart: floor(length / 3.5 mm) + 1
from 0 % to 100 %, both ends included. The owner decided this on 2026-12-03, and it is below rule 1 on purpose: a
person chooses among many steps, one of which is under the finger, and a step is never the only target. The document
stays a plain `slider`, `arc` or `drag` node and writes no steps (`android/README.md`, DEV-66).

## 25. A slider jumps to a tap, unless a jump can hurt

A linear (`x`/`y`) `drag` has two modes (`SPEC.md` §6 Drag). `absolute`, the default, puts the value where the finger
lands: a tap on the track sets it, and once a finger passes the slop (at once with `start: press`) the value follows it,
wherever on the track it started. `relative` moves the value only by the finger's travel: a tap moves nothing and
grabbing never jumps. A knob (`angle` alone) always moves by travel and reads no `mode`; a tappable node inside or over
a drag takes its own tap. Take `absolute` for a track whose value is
quick to set and harmless to set at once (the level of a light, a channel's gain on a desk before it is live, a
progress position). Take `relative` where a sudden jump can hurt or break something, because a finger that lands
by mistake, a wet glass or a child's hand then moves nothing:

- **volume** that goes to speakers or ears at once (a live master, a headphone level);
- **heat** (a heater's, a nozzle's or a bed's target, a thermostat's set point);
- **motors and moving parts** (blinds, awnings, hatches, jacks, an arm, a pump, a fan, a feed speed).

All sliders of one kind of control (every volume, every heat target, every light level) take the same mode across a
design: one UX concept takes one mode for one kind of control, because a person who learnt on one screen that a tap
sets the level taps on the next one too. Where both modes
appear on one screen, the document's `_doc` says why each control has its mode.

## Checklist

- [ ] Every hit area is at least 6.5 mm on the glass
- [ ] Frequently-hit controls are 9 mm; a destructive one confirms, or is 9 mm with 3 mm to any other
- [ ] Anything under the floor carries a stated reason
- [ ] Rendered and looked at on 320x240, 480x320 and a 240x240 round panel
- [ ] The manifest declares `designed_for`, and the layout matches the claim
- [ ] `when` patches properties only, and the base case is the smallest panel
- [ ] No two hit areas overlap
- [ ] Containers that do not act are not clickable
- [ ] At least 0.2 mm between hit areas; on a round panel every one on the disc
- [ ] Feedback is outside the contact area
- [ ] Nothing depends on hover, long-press or double-tap alone
- [ ] On a keyed board every action has a key route (stops, `SPEC.md` §12 Keys); a screen has at most 8 stops on one key, 12 on two or three
- [ ] Something visible changes within 100 ms of every tap
- [ ] Destructive actions are not adjacent to common ones
- [ ] Nothing critical in the bottom 10 px
- [ ] The document renders identically twice for the same state
- [ ] Nothing is clipped at any edge, at any tested size
- [ ] No node emits `home`, `exit` or `quit` — the way out is the system's
- [ ] Checked in every `nav` mode a device can be in; nothing needed sits under
      the bar or the pill, or its cover is stated
- [ ] Anything a finger meets is sized in millimetres, not pixels
- [ ] A slider is absolute unless a jump can hurt (volume, heat, motors), and one kind of control takes one mode across the screens
- [ ] Nothing scrolls that did not ask to, and what does has an `id`
- [ ] Every scrolling view shows a scrollbar or a partly visible next row
- [ ] The way out is outside the scrolling node, never below the fold
- [ ] Scrolling is for overflow, not a substitute for a layout worth learning
- [ ] Nothing draggable sits in a system gesture strip, or it claims the strip
      back — and only the left or right one
- [ ] A stroke that scrolls does not also fire what it started on, and one that
      moves less than 2 mm still does
- [ ] Every layer that can claim a stroke claims all of it — the press, the
      movement and the lift
