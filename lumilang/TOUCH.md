# Designing for a panel somebody touches

A design guide for LumiLang documents, and for the widgets a plugin puts on
screen. It is about the properties a *finger* imposes, which are not the
properties a mouse imposes, and most of the entries here exist because
something in this tree got one of them wrong first.

The rules are stated as numbers where a number is checkable, because "make it
big enough to tap" is not a thing CI can fail on and `>= 44 px` is.

Panel geometry is 320x240 on the bench (`board.h`), and the boards this
project owns are 320x240 and 480x320. Every number below is in device pixels
at those sizes. A panel with a very different density would need them
restated, which is `SRV-6`'s problem and not solved here.

---

## 1. A touch target is at least 7 mm, measured on the glass

**Sizes here are physical, not pixels.** A fingertip is about 8-10 mm across
and does not care what the panel's resolution is, so every target size in this
guide is stated in millimetres and converted per panel:

    px = mm x dpi / 25.4          dpi = sqrt(w_px^2 + h_px^2) / diagonal_inch

**and it rounds up**, because these are minima. 7 mm at 165 dpi is 45.47 px;
rounding to nearest gives 45 px, which is 6.93 mm — a document that asked for
the floor coming out under it, on a board this project owns. `lumilang.c` and
`uicheck.py` both round up, both allow a twentieth of a pixel of tolerance so
that 46.02 stays 46, and `test_uicheck.py` asserts the result against the
table below. They agree on purpose; they used to agree by coincidence, on the
wrong number.

| | Physical | Why |
|---|---|---|
| **Floor** | **7 mm** | Below this the miss rate climbs sharply, and misses land on the neighbour. |
| **Comfortable** | **9 mm** | What a frequently-hit control should be. |
| **Destructive or primary** | **10 mm**, with 3 mm clear | Worth the space. |

This replaces the pixel floor an earlier draft of this guide carried, and the
reason is worth keeping, because the pixel version was not merely imprecise -
it was wrong in a way that only showed up on some panels:

| Panel | dpi | 7 mm is | A flat 44 px would be |
|---|---|---|---|
| 320x240 @ 2.4" | 167 | 46 px | 6.7 mm — about right |
| 480x320 @ 3.5" | 165 | 46 px | 6.8 mm — about right |
| 800x480 @ 7" | 133 | 37 px | 8.4 mm — generous |
| 240x240 round @ 1.28" | 265 | 73 px | **4.2 mm — unusable** |
| 466x466 round @ 1.43" | 461 | **127 px** | **2.4 mm — unusable** |

A flat pixel floor is a floor calibrated to whichever panel the author had.
It happened to be roughly right for the three rectangular boards this project
owns, and it permitted a 2.4 mm button on a high-density round panel — which
is a quarter of a fingertip and cannot be hit deliberately.

The corollary is a real product constraint, not a layout detail: **a 1.43"
round panel fits about 3.7 minimum-size targets across, and fewer inside its
inscribed square.** That panel holds three or four controls. Designing six onto
it is not a tight layout; it is a panel nobody can use.

**A label is not a target.** If tapping the text next to a switch should work,
the switch and its label go inside one tappable row. Half the "unresponsive"
reports on any touch UI are people tapping the word.

**Spend the budget where the taps are.** Within one screen the controls hit
constantly get 9 mm and the rare ones may sit at 7. A keypad's digits earn
more than its "home" button does.

### In a grid, the cell is the target

A grid's cell size is `(content box - gaps) / cols`, so the column count and
the panel width decide the target and no property in the child does. Four
columns in the 244 px a 320x240 panel gives a document, with 2 mm gaps, is a
59 px cell — 9.0 mm, comfortably over the floor. Eight columns in the same
place is 24 px, which is 3.6 mm and half a target, and nothing in the document
says so: the keys simply come out small.

So the count is the thing to check against this rule, and the arithmetic is
worth doing before the render: **`cols` is at most `usable_mm / 7` on the
narrowest panel the document claims** (§14). `uicheck` catches the result at
whatever geometry it is run at, which is the backstop and not the design.

## 2. Touch surfaces must not overlap, and structure must be transparent

Two tappable things must not share a pixel. If they do, which one fires is
decided by z-order, which is decided by document order, which nobody writing
the document is thinking about.

The subtler half, and the one that actually bit:

> **A container that does not act must not be clickable.**

A `row` used only to put an icon beside a label inside a button is *structure*.
It has no action. But it sits in front of the button, so a hit test that finds
the topmost clickable object finds the row, and the button never fires. The
symptom is the worst kind: the button highlights — because the press still
reaches it — and then nothing happens. That reads as a broken event handler and
sends you looking in the plugin, which is the one place the fault is not.

`lumilang.c` now removes `LV_OBJ_FLAG_CLICKABLE` from every container and puts it
back only for nodes carrying an `on` handler. Layout is invisible to input.

## 3. Leave a gap between adjacent targets

At least **2 mm** between two tappable edges, and **3 mm** if one of them is
destructive.

Contact patches are wider than the point the driver reports. Two 44 px buttons
flush against each other behave like one 88 px button with an ambiguous middle.
The gap is not decoration; it is the error margin.

## 4. Put nothing important where the finger is

The hand covers the thing it touches and a good deal below it. So:

- Feedback for a tap belongs **above** or **around** the target, not inside it.
- A value that changes as you drag (a slider's number) goes at the far end of
  the panel from the control, not next to the thumb.
- Transient confirmations under the point of contact are invisible by
  construction. Nobody sees the toast that appeared under their thumb.

## 5. There is no hover, no cursor, and no right-click

The whole hover vocabulary is unavailable: tooltips, hover-reveal, "click the
row to select, hover for actions". If a control's meaning is not visible
before the touch, it is not visible.

There is also no keyboard focus ring to lean on and no second button. Any
action reachable only by long-press or double-tap is, in practice,
undiscoverable — so it may be a *shortcut*, never the only route.

This now has a concrete case to be measured against. The panel provides system
gestures (rule 21): swipe in from an edge for back, up for home, down for
settings. Every one of them is a shortcut under this rule, and none of them
discharges anything. Back does not excuse an app from drawing its own way out
(rule 18 — the system's way out is drawn in `buttons` and `edge` mode, and
the gesture alone only in `gesture` mode); the settings sheet the top edge opens still carries a visible
control that closes it. A person who has never been told about the gestures
must be able to use the panel, because most people will be that person.

## 6. Feedback within 100 ms, or the tap is repeated

A person who gets no acknowledgement in about a tenth of a second concludes the
tap missed and taps again. On a panel that then processes both, the second tap
lands on whatever the first one navigated to.

This project has already paid for this one twice:

- Direct rendering exists in `board_qemu.c` because partial rendering cost
  189 ms a frame (`LAB-9`) — five frames a second, and every tap felt dropped.
- `sim_control.c` holds a synthesised tap for 150 ms and the UI loop runs at
  10 ms on the bench, because a tap has to outlive **two** input reads to
  register as press-then-release. At a 100 ms loop the release was missed and
  `espsim click` hung waiting for a `@@TAPEND` that never came.

So: acknowledge the press immediately and visibly, do the slow thing after. A
plugin that fetches something on tap should change the screen *first* — see
`plugin-manager`, which shows "asking the store..." before the socket opens.

## 7. Say what happened, where they are looking

After a tap, the change must be visible without hunting. A state that changed
off-screen, or in a corner, or only in a log, did not change as far as the
person is concerned. A toggle shows its state; it does not merely accept a
change.

## 8. Separate the destructive from the ordinary

Do not put "forget this network" next to "connect". Mis-taps are routine, and
the cost of the two neighbours is wildly different.

Distance is the cheap defence and is usually enough. A confirmation step is the
expensive one — it costs every correct user a tap to protect against a rare
wrong one, so it is for actions that genuinely cannot be undone.

## 9. The panel is mounted, not held

This is where a wall panel and a phone part company, and copying phone layouts
gets it wrong.

A phone puts primary actions at the **bottom**, because a thumb reaches there.
A panel on a wall is touched with an index finger from directly in front,
every part of it equally reachable — but it may be **above eye level**, which
makes the bottom edge the part that is hardest to see and easiest to smear.
Nothing critical in the last 10 px.

It also does not rotate. A panel has one orientation for its whole life, so
layouts do not need to survive rotation — but they *do* need to survive being
composed onto a different board, which is `SRV-6` and is the real variability
here.

## 10. Assume a wet, gloved, or dirty finger

A mounted panel in a workshop or kitchen gets touched with whatever is on the
hand at the time. That degrades precision further and makes rules 1 and 3
firmer rather than softer. It is also an argument against gestures needing
sustained contact: a drag that breaks halfway becomes a tap somewhere
unintended.

## 11. Determinism, because a screenshot is a test oracle

Not a finger property, but it belongs with these because it constrains the same
documents. No free-running animation, no timer that redraws on its own: two
screenshots of the same state must be identical, which is what makes
`espsim shot` usable as an assertion. Drive live data from an explicit update.

## 12. Where the density comes from

A panel cannot convert millimetres without knowing its own dpi, and it cannot
derive dpi from resolution alone — 240x240 is a 1.28" round display or a
2.4" square one, and those differ by a factor of two in what a finger needs.
The physical size has to be told to it. There are three sources and they are
ordered by how much they can be trusted:

1. **The board file.** `boards/*.yml` carries the panel's physical size under
   `panel:` — `width_mm` and `height_mm` where the active area of the glass is
   published, and `diagonal_mm` where only the diagonal is, which is the case
   for all three panels here (`dlc35010r.yml` says 88.9, the 3.5 inches in its
   own product name). With that and the resolution, dpi falls out.
   `tools/boardgen.py` generates it, the probe's handover carries it, and
   `panel_config_t` receives it. This is the good case. `HW-11`.
2. **The flasher.** The bring-up page already sends a measured configuration
   over the console after flashing (`WEB-3`), and the board's physical size
   belongs in that payload alongside the pin map. It is the same handover and
   it is where a board not in `boards/` gets its number: `wmm`, `hmm`, `dmm`.
3. **A default, stated as one.** A panel that was told nothing assumes
   **150 dpi** — mid-range for the rectangular boards here — and says so in
   its report. A default that is silent is a measurement nobody can question.

**Shape travels the same route and for the same reason.** `panel.shape` is
`rect` or `round`, it is the only thing that activates the `round` size class,
and it is the one property here that cannot be derived even in principle: the
framebuffer of a 240x240 round panel is identical to a square one's. A board
that says nothing is `rect`, announced rather than assumed — the wrong answer
puts widgets in corners the glass does not have.

Density is a property of the board, not of the document, so it belongs in
`panel_config_t` next to the geometry the probe measured, and travels the same
route. A document asks for millimetres; the device owns the conversion. That is
the same division as size classes: the panel computes its own class and the
document declares what it wants per class.

## 13. The panels we design for

Designing "for any screen" produces a layout tuned for none of them. These are
the form factors this project actually targets; a document is expected to work
on all of them and to be *looked at* on the starred ones.

| | Geometry | Diagonal | dpi | 7 mm | Shape | Where it comes from |
|---|---|---|---|---|---|---|
| **★ Bench** | 320x240 | 2.4" | 167 | 46 px | rect | The QEMU machine (`board.h`). Every emulator assertion is at this size. |
| **★ Small panel** | 320x240 | 2.4" | 167 | 46 px | rect | The 2.4" family (`esp32_2432s024`). Cheapest board, tightest budget. |
| **★ Mid panel** | 480x320 | 3.5" | 165 | 46 px | rect | Elecrow CrowPanel 3.5" (`dlc35010r`) — a board this project owns. |
| Large panel | 800x480 | 7.0" | 133 | 37 px | rect | Elecrow 7" (`esp32_8048s070c`). |
| **★ Small round** | 240x240 | 1.28" | 265 | **73 px** | round | GC9A01 1.28". Only ~3 targets across. |
| Large round | 466x466 | 1.43" | 461 | **127 px** | round | AMOLED. Densest panel here by a factor of three. |

The three starred rows are the check set for rule 16. Note what the dpi
column does to the round panels: they are the *densest* and the *physically
smallest*, so they need the largest pixel targets and have the least room for
them. That is the pair of facts a pixel-based guide hides. They are chosen to be
maximally different rather than representative: the tightest rectangle, a
larger rectangle where flow has room to go wrong, and a round panel where the
corners are not there at all.

### Round is not a small rectangle

On a round panel the corners do not exist, and a layout that fills a bounding
box puts controls in pixels the glass does not have. Two consequences:

- **The usable area is the inscribed square**, about 70% of the diameter —
  170x170 on a 240 px round panel. That is the budget, not 240x240.
- **Edges cost more than centres.** Text near the rim clips on the curve
  before it clips on the bounding box, and a target at a corner may be half
  absent. Put the important things toward the middle.

`when: { "round": ... }` is how a document says this, and `round` sorts before
the size classes so a later class can still adjust within it.

## 14. A plugin states what it was designed for

A document laid out for a wide rectangle can be *rendered* on a small round
panel. Whether it is any good there is a different question, and the honest
thing is for the plugin to answer it rather than for the panel to discover it.

So every app plugin declares the shape it was drawn for:

```json
"designed_for": { "shape": "rect", "class": "compact", "min": [320, 240] }
```

- `shape` — `rect`, `round`, or `any` for a document that genuinely does not
  care (a single centred readout usually does not).
- `class` — the size class the layout was composed against.
- `min` — the smallest geometry it was actually looked at on.

This is not a gate. It is what lets a home screen and the store say *"designed
for a rectangular panel; this one is round"* instead of presenting every
plugin as equally at home everywhere, and it is what makes a bug report
legible: a layout complaint from a panel outside a plugin's declared range is
a different bug from one inside it.

### A rectangular app must still run on a round panel

**Declaring `rect` does not lock a plugin out of a round display.** A panel
that refuses every plugin not drawn for it is a panel with almost no plugins,
and that is a worse outcome than an imperfect layout.

The fallback is to **scale the document into the inscribed square** and render
it there. What that costs is real and should be said plainly:

- Targets shrink by the same factor. A 44 px key inside a 320-wide layout
  scaled into a 170 px square is about 23 px — **under the floor in rule 1**,
  and this is a case where the floor is knowingly broken.
- That is acceptable *because the alternative is not running at all*, and
  because the person on a round panel running a plugin drawn for a rectangle
  can see that is what is happening.
- It is not acceptable as a design method. Scaling is a fallback for plugins
  somebody else wrote, never a substitute for a `when: {"round": ...}` patch
  in a plugin that could have carried one.

A plugin that expects to be used on round panels declares `shape: "round"` or
`"any"` and lays itself out for the inscribed square, at full target size. A
plugin that declares `rect` still runs, scaled, and both the store and the
home screen may say so.

## 15. Size classes are the media query — use them

LumiLang has the mechanism already (`SPEC.md` §4): any node may carry `when`, and
the device patches properties for the classes it is in. That is where a
target's size belongs when one number does not serve every panel.

```json
{ "t": "button", "id": "k7", "h": 40, "text": "7",
  "when": {
    "regular": { "h": 44 },
    "wide":    { "h": 48 }
  } }
```

Rules for using it well:

- **The base value is the smallest panel.** Write the compact case as the
  literal property and let `when` grow it. A document whose base is a 600 px
  layout renders unusably on the panel that cannot patch it.
- **Patch properties, never structure.** `when` may change a size, a gap, a
  `hidden`, or flip a `row` to a `col`. It may not add or remove children:
  the tree stays one tree, which is what keeps a document reviewable and
  validation mechanical.
- **Classes are additive and later wins** — `round` then `compact` then
  `regular` then `wide`, then orientation. A 240x240 round panel is `round`
  *and* `compact`.
- **The boundaries are millimetres**: `compact` is a short side under 42 mm —
  fewer than six 7 mm targets across — `regular` runs to 100 mm, and `wide` is
  a long side past it. This is rule 1's argument applied to the media query:
  as pixel counts, the boundary sat above *both* rectangular boards here, so
  the 2.4" bench panel and the 3.5" board were the same class and every
  `regular` patch anybody wrote was dead on the only larger panel in the
  building. The Samsung remote is what made it visible — it asks for 9 mm rows
  when there is room, and left 98 px of empty panel below 7 mm ones at
  480x320.
- **Reach for flow first.** Most differences are handled by `fill`, `hug` and
  `spacer`. `when` is for the cases where the arrangement genuinely differs,
  not for hand-placing a layout per panel — that is coordinates with extra
  steps, and LumiLang does not have coordinates on purpose.
- **If the arrangement is a fact about the app, state it rather than tune a
  width until it falls out.** A keypad that must read as a calculator is four
  columns on every panel; a wrapping row's column count is `usable width / key
  width`, so the same document was three across at 320x240 and 167 dpi, six
  across at 480x320, and four across at neither of the boards this project
  owns. Two attempts to fix it in millimetres each fixed one geometry. `cols`
  on a `row` (`SPEC.md` §3) says the count once and it holds at every geometry
  and every density, and `when` varies the *count* — `"cols": 4` compact,
  `"cols": 8` wide — which is a claim a reviewer can check against a
  screenshot. A millimetre tuned until the wrapping came out right is not.

  The failure mode changes with it, and that is half the argument. A key width
  that no longer fits **wraps**, which nothing in this guide can see: the
  document is still four keys and the panel is still a panel. A cell that is
  too small **shrinks**, which is a rule 1 finding at the geometry where it
  happens. Prefer the mistake a checker can catch.

## 16. Render it at more than one size before believing it

A layout is not responsive because it uses `fill`. It is responsive when
somebody has looked at it at more than one size — the starred rows in rule 12.

The emulator retargets by changing `BOARD_LCD_H_RES` / `BOARD_LCD_V_RES` in
`board.h` and rebuilding — QEMU's framebuffer goes up to 800x600 — so this is
a rebuild, not a hardware order. Check at least:

| | Why |
|---|---|
| **320x240** | the bench, and the small board. The tightest budget. |
| **480x320** | the other board this project owns. |
| **800x480** | wide. Catches layouts that stretch into a stripe of controls with an ocean of background. |

What to look for, because "it did not crash" is not the bar:

- Nothing clipped at an edge — the failure this guide's own calculator had
  first, where the bottom key row fell off a 240 px panel and the screenshot
  looked plausible.
- No target under its class floor.
- Text not truncated mid-word into meaninglessness.
- Nothing stretched so wide it stops reading as one control.

Screenshot each size and *look at it*. The widget tree tells you where things
are, not whether they are legible.

## 17. Exemptions, when the trade is real

A rule that can never be broken gets worked around silently, which is worse
than one broken in the open. So a document may sit under the floor when the
alternative is genuinely worse — but it says so:

```json
{ "t": "button", "id": "kdot", "h": "5mm",
  "note": "under the 7 mm floor: the fifth key row does not fit at 7 and dropping the decimal point costs more than 2 mm does" }
```

It is one JSON string on one line, and the height is a physical distance —
this example was neither, and both were the sort of wrong that only shows up
when somebody tries it. `note` is a schema property with
`additionalProperties: false` around it, so a node that carries one is valid
and a node that carries `notes` or `reason` is rejected rather than silently
ignored; `lumilang_dump.c` puts it on the widget's `@@W` line, so the reason
reaches a checker rather than stopping at the document. An exemption nothing
can read is a comment.

An exemption is legitimate when **the function would otherwise not fit**, and
it is not legitimate to make room for decoration, or because a comfortable
layout was more work. Two tests worth applying:

- Would a person, holding this panel, make the same trade? (Usually yes for a
  dense keypad. Usually no for a destructive action.)
- Is the exempted control a rare one? Never shrink the target somebody hits
  most, and never shrink a destructive one — those get *more* room, not less.

`round` panels get a standing exemption from the rectangular grid entirely:
a corner of a round display is not there, so a layout that fills one is
describing pixels that do not exist.

## 18. The way out belongs to the system, and an app never draws it

An app that owns the whole screen and offers no way back is a panel that needs
a power cycle. There is no window chrome here and no home button in hardware.
The earlier form of this rule made every app draw its own way out, and the
fleet then had three different "home" buttons in three different corners,
each one a decision a plugin author had to get right and each one a place a
person had to learn anew. That was the wrong owner.

So: **the way out of an app is the operating system's, on every screen, and
an app does not draw one.** A document must not emit `home`, `exit` or
`quit`; `uicheck` fails one that does, and `lumilangcheck` refuses it against
the manifest. What an app may draw is the way *within* itself — `back` and
`close` stay the app's, because only the app knows what a step back means in
it — and `nav` between its own documents (`SPEC.md` §12).

The system provides the way out in one of three modes, chosen in the
settings sheet (`nav`), never by an app:

- **`gesture`** — the edge strips of rule 21. Left or right goes back, the
  bottom goes home, the top opens settings. Invisible, which rule 5 does not
  forgive, and so not the whole answer on its own: it is the default because
  it costs no glass, and the drawn modes exist for the person in front of a
  wall panel for the first time.
- **`buttons`** — an opaque bar across the bottom with back, home and
  settings, each a 7 mm target, and every document inset by its 8 mm so
  nothing an app draws sits under it. Refused on a round panel and turned
  into `edge`: a bar across a circle's chord leaves a crescent that is
  neither content nor bar.
- **`edge`** — one pill hugging the bottom edge, 12 x 7 mm, drawn smaller
  than it is hit. Tap goes home; hold expands the full bar for one choice or
  4 s. Nothing is inset, so the pill covers what a document put at the
  bottom centre, and rule 22 says what that costs.

Home is not suppressible. The runtime exposes `plug_back_consumed` so an app
can say it handled a back itself — a nested view, a dialog — and exposes
nothing that turns home off, because an app that could switch it off could
trap somebody, and this whole rule exists for that person.

### What still lifts

- **The home app** does not need a back: there is nothing to return to.
- **A modal that resolves itself** — "yes" and "cancel" — does not need a
  way out of its own; both buttons already leave it, and the system's way out
  works over every layer (`SPEC.md` §11).
- **A single-app set** is a kiosk by construction, and the settings sheet is
  still the way to its configuration.

None of these lifts the prohibition: even an exempt app does not draw `home`.

## 19. This guide is meant to be enforceable

The numbers here are numbers so that something other than a reviewer can check
them. This paragraph used to say they were written to be added to
`lumilang/lumilangcheck.py` — a minimum height per size class, an overlap test, a gap
test, a clickable-container test — and that was the wrong address, which is
most of why none of them arrived. `lumilangcheck.py` validates a document *before*
anything is laid out, and every rule in that list is about pixels that do not
exist until something has laid it out.

They live in `lumilang/uicheck.py` instead, which reads a **tree dump** — the
screen as the thing that laid it out reports it, described in
`lumilang/TREEDUMP.md`. That keeps every check a pure function of the dump, so
they run on a host in milliseconds against fixtures written by hand, and the
same checks serve the emulator's `@@W` stream and a host harness alike. The
document checker still owns everything that is true before layout; this owns
everything that is only true after it (`UI-2`).

Two consequences worth stating now, before that exists:

- **A plugin that violates these is a plugin to fix, not a rule to relax.**
  The tree already contains plugins written before this guide, and they are
  expected to fail it. That is the backlog, not a reason to lower the floor.
- **An exemption must be machine-visible.** That is what the `note` field
  above is for: a checker can pass a node that carries a stated reason and
  fail one that is simply small. A rule nobody can measure is advice, and
  advice does not survive a deadline.

## 20. A view that scrolls says so, and never hides the way out

LumiLang containers are pinned. A node opts out with `"scroll": "y"`, and that is
the only way anything on a panel moves under a finger. The default is off
because a layout that cannot slide is one a screenshot describes completely,
and because a mis-aimed tap on a pinned panel misses visibly instead of
quietly dragging something.

**Scroll only for overflow that is genuinely overflow.** A wall panel is used
by feel and often in the dark, and *muscle memory is the feature*: a control
in the same place every time can be hit without looking, and a list that has
to be read first cannot. Paging and scrolling are not interchangeable — a page
is a fixed layout you learn, a scroll is a position you have to check. Reach
for a fixed layout, then for a size-class patch, then for a second page with a
name; scrolling is what is left when the content genuinely does not fit and
cannot be split into pages that mean anything.

Where it does fit, the rules are these.

**It has to look like one.** Either a scrollbar or a partly visible next row
must be on the glass. There is no hover to reveal a scrollbar (rule 5), no
wheel, and no momentum bounce at the end of the travel — so a person with no
visible cue does not experiment, they conclude the ninth item does not exist.
`lumilang.c` draws a scrollbar in millimetres and reserves its lane rather than
drawing over the content; `uicheck.py` fails a scrolling view that hides
content and shows neither cue. This is an error, not advice: a hidden half of
a screen is indistinguishable from a screen that does not have it.

**The way out is never below the fold.** Rule 18 says every app screen carries
a *visible* control that leaves it, and a control you have to go looking for is
not visible — it is a long-press with extra steps. Keep the exit outside the
scrolling node, in a header or a footer that does not move. `check_exit` fails
a screen whose only exit verb is below a fold, and that is deliberately not
excusable by a `note`.

**Below the fold is a third state, and it is not "clipped".** Before scrolling
existed a target was on the glass or it was cut off, and cut off meant gone
forever. Now the same geometry can mean "further down". `uicheck.py` reports
them separately — `TOUCH-16` for content the panel will never show, `TOUCH-20`
for content one drag away — and the only thing that distinguishes them is
whether an ancestor scrolls, which is why the tree dump carries `scroll`.

**A drag is 2 mm of travel.** Below that the stroke is a tap, above it the
list moves and the tap is cancelled — LVGL sends no click once a scroll has
started. LVGL's own threshold is a fixed 10 device pixels, which is 1.5 mm on
the bench and **0.55 mm on the 1.43" round panel**, where the tremor of a
deliberate press is enough to swallow the tap and leave a button looking dead.
So it is stated in millimetres like everything else here, and 2 mm is chosen
against both neighbours: above the wobble of a wet or gloved finger (rule 10),
below the 4 mm a system edge gesture needs to claim a stroke, and under a
third of the 7 mm floor so that a row does not need half its own height of
travel before anything moves.

**The floor and the fold interact, and the fold wins.** A row straddling the
fold is a sliver, and a contact aimed at the middle of a sliver reaches its
neighbour. That is a real mis-tap and it is *not* a fault in the document:
how much of a row is showing depends on where the list is scrolled. The
checker says so and does not gate on it. What follows for a designer is
simple: on a small panel, prefer fewer, larger rows in a scrolling view over
many small ones, because every fold manufactures one sub-floor target and
more rows mean more folds.

**No momentum, no rubber band.** Both are off. A view that keeps moving after
the finger has left has no settled state, and rule 11 and `SPEC.md` §9 require
that a document plus a state produce identical pixels — the screenshot oracle
that every assertion in this tree depends on. Some panels here are resistive
too, where a flick is a scrape and the glide after it reads as a fault. The
lists this format describes are a screenful or two; nobody needs to throw one.

**The bottom edge belongs to the system, not to the document.** A vertical
scroll that begins at the very bottom of the screen is ambiguous with a swipe
up from the edge, which is how a panel gets Home. The rule is that **movement
beginning inside the bottom 4 mm never scrolls**: that strip is offered to the
gesture layer, a press that does not move is still a tap on whatever is under
it, and a stroke that starts 4 mm higher scrolls normally. The reasoning is
one-sided on purpose — Home has exactly one place to start from and scrolling
has a whole screen of them, so the scarce resource wins. The alternative,
where whichever recogniser claims first takes the stroke, would make the
system's only way home depend on whether the app happened to put a list at the
bottom of the screen, and a guarantee that a document can revoke is not one.

**On a round panel this is worse, not the same.** The fold is a chord rather
than a line, so the partly visible row is partly visible *and* trimmed at both
ends, and the panel that has least room for content is the one where scrolling
is most tempting. There is no inscribed-square constraint in the renderer yet
(rule 13 describes the intent; nothing enforces it), so a scrolling view on a
round panel is currently the least trustworthy thing in this guide.

---

## 21. The system gesture strips are a motion filter, not a touch surface

The panel reserves a **4 mm strip along each edge**. Swiping inward from the
left or right is back, up from the bottom is home, down from the top opens
device settings. They are recognised in the core, before any widget is offered
the pointer, so no app can capture them and no set can be composed without
them.

That is a strip of glass overlapping whatever an app has drawn there, which
reads at first as a direct contradiction of rule 2. It is not, and the reason
is the single property the whole design rests on:

> **A press inside a strip goes to the app. Only a drag is taken.**

The stroke is claimed only once the finger has travelled **4 mm inward,
perpendicular to the edge, within 300 ms of the press**, and mostly inward
rather than along. Until that moment the app owns the pointer and nothing has
been intercepted — a button on the very rim of the panel receives every tap
aimed at it, exactly as it did before gestures existed. Nothing is in front of
it; the recogniser *observes* the pointer rather than sitting in the hit path.
When a stroke is claimed, the widget under the finger is sent
`LV_EVENT_PRESS_LOST` rather than a click, so it un-highlights and the app sees
what actually happened.

So rule 2 holds: there are no two touch surfaces sharing a pixel, because a
strip is not a touch surface.

### What it does cost

One thing, and it is real: **a control whose whole interaction is a drag**. A
slider or an arc with part of itself inside a strip loses the drag it exists
for, and only when grabbed by that part — it works from the middle and does
nothing from the end, which is the most confusing way for a control to fail.

Three things answer that, in order of preference:

1. **The safe area, which costs the author nothing.** The renderer insets every
   document's root by the strip width. A document written before any of this
   existed keeps its content out of the strips without its author having heard
   of them. A document that genuinely wants the whole panel — a sheet drawn
   over an app, not an app — says `"bleed": true`.
2. **Move the control.** Almost always the right answer.
3. **Claim the rectangle back**, on a node whose drag really does need the
   edge:

   ```json
   { "t": "slider", "id": "balance", "w": "fill", "gesture": "exclude" }
   ```

   **Bounded to the left and right edges.** The bottom and the top carry home
   and settings; those are how a person leaves an app that has gone wrong, and
   an app able to switch them off could trap somebody in front of a wall panel.
   The runtime ignores an exclusion there, and `uicheck.py` fails a document
   that claims one — not because anything unsafe happens, but because a claim
   the runtime silently drops is how an author comes to believe something that
   is not so. Back is claimable only because a second back gesture inside
   1.5 s reaches the runtime whatever the app said.

### The numbers

| | Physical | At 167 dpi | Why |
|---|---|---|---|
| Strip width | **4 mm** | 26 px | Deliberately under the 7 mm floor in rule 1, which it is allowed to be because it is not a target. Wide enough that a finger arriving from off the glass lands in it; narrow enough to be a minority of any control at the edge. Capped at an eighth of the short axis so a dense little panel is not mostly strip. |
| Claim | **4 mm inward, within 300 ms** | 26 px | The finger has left the strip before anything is taken. The time window is what separates a swipe in from the bezel from somebody dragging a control that happens to start there. |
| Commit | **12 mm** | 79 px | Far enough to be unambiguous, near enough not to need a second hand. |
| Floor | **6 mm** | 39 px | Nothing commits below this, however fast. A twitch against the bezel must not navigate. |
| Fling | past the floor at **30 mm/s** | 197 px/s | A thrown finger commits short; a placed one does not. |

They are millimetres for the reason rule 1 is: 26 px is 4 mm on the bench and
1.4 mm on a 1.43" round panel, and only one of those is a strip a finger can
find. On a **round** panel the strips are 90° sectors of the annulus outside
the inscribed square — space rule 13 already says no document can use — so
there they cost nothing at all.

Every number above is a threshold in `panel/main/gesture.c`, which has no LVGL
in it, and every one of them is asserted in `panel/test/test_gesture.c` on a
host in a millisecond. They are starting values chosen with reasons, not
measurements; changing one is an edit to a test as well as to the code.

## 22. System chrome covers, and a document is graded under it

In `buttons` mode the bar takes 8 mm off the bottom of every document, and
the renderer applies that inset itself: the document is laid out into the
space that is left, which for a keypad that filled the panel at 320x240 in
`gesture` mode may be a bottom row cut to nothing. In `edge` mode nothing is
inset, and the pill sits on top of whatever the document put at the bottom
centre — the `=` of a calculator, the "clear" beside it.

Neither is a bug in the chrome. The chrome is the same on every panel and
every app, and that sameness is its value (rule 18). It is the document's
job to be checked in every mode, and `uicheck` does so from the `@@PANEL`
line's `nav` and `bar`: a target whose centre a `sys_*` widget takes is an
error (`TOUCH-22`, the finger goes to the chrome), one only partly under it
is advice, and what the bar pushed below the fold is the ordinary clipping
finding. A document that only passes in `gesture` mode is not finished.

The chrome is drawn from the same tokens and rules as any document, as a
LumiLang document itself under the top-layer holder `sys_nav`, so it is graded
by the same checker — its own targets are 7 mm and its own gaps are 2 mm,
and a change to it that breaks that fails the same test.

## 23. Four layers can claim a stroke, and a claim is never partial

Rules 20, 21 and the wake rule each describe one claimant. This is what they
are together, because the interesting failures are all at the boundaries
between them and none of them is visible in any one rule.

Four things can take a stroke, and they are strictly ordered:

| | Layer | Claims when | Enforced in |
|---|---|---|---|
| 1 | **Wake** | the panel was off when the finger landed | `panel/main/gesture.c` (`wake_t`), wired in `panel_gesture.c`'s read callback |
| 2 | **System gesture** | the press was in an edge strip and travelled 4 mm inward within 300 ms | `panel/main/gesture.c` (`gest_t`), same read callback |
| 3 | **Scroll** | the press was on a view that can scroll and travelled 2 mm | LVGL, with the threshold set by `lumilang.c` |
| 4 | **Tap** | the finger lifted and nothing above took it | `lumilang.c`, on `LV_EVENT_CLICKED` |

> **A layer that claims a stroke cancels every layer below it, and a claim is
> never partial.**

"Never partial" is the whole sentence. A stroke is not half-claimed: whatever
takes it takes the press, every sample of the movement, and the lift. The
three classic bugs are all a partial claim —

- swallow a waking **press** and let the **release** through, and a button
  fires on lift from a panel that was asleep;
- swallow press and release but feed the movement to the recogniser anyway,
  and a sideways brush past a sleeping panel navigates;
- scroll a list and *also* deliver the tap it started on, and every drag
  presses something.

Each layer cancels the one below it by a different mechanism, and it is worth
knowing which, because they fail differently:

1. **Wake** rewrites the sample to a release before anything sees it. LVGL is
   never told a press happened, so no widget is pressed, no scroll starts and
   the gesture recogniser is not fed — which is why nothing downstream is left
   holding half a stroke.
2. **A system gesture** takes the pointer with `lv_indev_wait_release()`.
   LVGL's own primitive: the widget under the finger gets
   `LV_EVENT_PRESS_LOST` instead of a click, and every further press sample is
   dropped until the finger lifts.
3. **A scroll** is LVGL's, and this is the one that rests on a single line.
   The renderer binds a document's `tap` to `LV_EVENT_CLICKED`, and LVGL does
   not send `CLICKED` when it has turned the press into a scroll. Bind
   `LV_EVENT_RELEASED` instead — a one-word change that looks harmless — and
   every scroll fires whatever it started on, silently and on every screen.
   That is why `plugin/host/scenarios/stroke-precedence.yml` exists and why
   this rule is written down: the behaviour is correct by construction, and
   correct-by-construction is exactly what nothing fails when it changes.

### Where the order and the numbers disagree

Layer 2 claims at 4 mm and layer 3 at 2 mm, so on the numbers alone the scroll
reaches its threshold first and a list at the bottom of the screen would eat
the way home. Two thresholds cannot be ordered out of that; the strip has to
belong to one recogniser. It belongs to the gesture layer: **a stroke that
begins inside the bottom strip never scrolls** (rule 20's last paragraph),
which `panel_gesture.c` enforces by taking `LV_OBJ_FLAG_SCROLLABLE` off every
scrolling view for the length of that one stroke — on the screen **and on the
top layer**, where the settings sheet and the navigation bar live. That second
half was missing until the stack was written down here and each boundary was
given a test, and it was invisible for the best possible reason: no document
in the tree scrolled at all, so there was nothing to pin.

The scroll threshold is 2 mm and not LVGL's own. LVGL decides a drag from a
tap at a fixed **10 device pixels**, which is 1.5 mm on the bench panel,
1.9 mm on the 7", 1.0 mm on the 1.28" round one and **0.55 mm** on a 466x466
AMOLED — a finger's own tremor. `lumilang.c` states it in millimetres like
everything else here (`SCROLL_LIMIT_MM`, applied with
`lv_indev_set_scroll_limit()`), because a threshold in pixels is a different
distance on every panel we ship.

And the opposite failure is worth as much attention as the first one. A press
that wobbles a pixel or two **must still be a tap**. A threshold set too low
gives a panel where half the presses do nothing, and nobody reports that as a
bug — they stop using it.

## Checklist

- [ ] Every tappable node is at least 7 mm on the glass, target not glyph
- [ ] Frequently-hit controls are 9 mm; destructive ones 10 mm with 3 mm clear
- [ ] Anything under the floor carries a stated reason
- [ ] Rendered and looked at on 320x240, 480x320 and a 240x240 round panel
- [ ] The manifest declares `designed_for`, and the layout matches the claim
- [ ] `when` patches properties only, and the base case is the smallest panel
- [ ] No two tappable nodes overlap
- [ ] Containers that do not act are not clickable
- [ ] At least 2 mm between adjacent targets; 3 mm near destructive ones
- [ ] Feedback is outside the contact area
- [ ] Nothing depends on hover, long-press or double-tap alone
- [ ] Something visible changes within 100 ms of every tap
- [ ] Destructive actions are not adjacent to common ones
- [ ] Nothing critical in the bottom 10 px
- [ ] The document renders identically twice for the same state
- [ ] Nothing is clipped at any edge, at any tested size
- [ ] No node emits `home`, `exit` or `quit` — the way out is the system's
- [ ] Checked in every `nav` mode a device can be in; nothing needed sits under
      the bar or the pill, or its cover is stated
- [ ] Anything a finger meets is sized in millimetres, not pixels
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
