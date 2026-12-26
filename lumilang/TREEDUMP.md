# The tree dump

What a laid-out screen looks like once it leaves the thing that laid it out.

Two producers today: the emulator prints one a line at a time between
`@@TREE_BEGIN` and `@@TREE_END`; the host harness writes one beside its PNG.
Everything downstream — `lumilang/uicheck.py` today, whatever asserts on a
screen tomorrow — is a pure function of this: no renderer, no emulator, no
board. **The producer lays out and reports; the consumer judges.** A checker
that reads a dump runs on a laptop in milliseconds against a hand-typed
fixture, which is how `test_uicheck.py` exists at all.

## The document

```json
{
  "panel":  { "w": 320, "h": 240, "dpi": 167,
              "shape": "rect", "classes": ["compact"], "safe": 26,
              "nav": "buttons", "bar": 53 },
  "doc":      "calculator",
  "manifest": { "kind": "app", "designed_for": {...} },
  "widgets":  [ { ... }, { ... } ]
}
```

`panel` is not optional. Every `TOUCH.md` rule is in millimetres, and a 7 mm
target is 46 px on the bench and 90 px on the 1.43" round panel (rule 1). A
dump without `dpi` is graded against 150 — `lumilang.c`'s own default — and
should be assumed wrong.

`nav` and `bar`: the navigation mode (`gesture`, `buttons`, `edge`;
`TOUCH.md` rule 18) and the pixels the system bar took off the bottom — `53`
for the 8 mm bar at 167 dpi, `0` in the other modes. The checker subtracts
`bar` from the viewport before deciding what is clipped or below the fold (a
document laid out into 267 px must not be graded as 320). Missing means
`gesture` and `0`.

`manifest` is optional: the plugin's own claims (app, home app, designed
shape), the inputs to rules 14 and 18. One file describes one whole case.

## A widget

| field | today | what it is |
|---|---|---|
| `name` | yes | the document's `id`, and the `from` in an `@@FEV` line |
| `type` | yes | `button`, `label`, `slider`, `obj`, … |
| `depth` | yes | nesting level; with line order this is the tree |
| `x` `y` `w` `h` | yes | `lv_obj_get_coords`, **before** any ancestor clips it, and where the node is *now*: a scrolled node's `x` `y` already include its ancestors' scroll |
| `cx` `cy` | yes | centre, convenience for `espsim click` |
| `text` | yes | own label text, or the first label child's |
| `hidden` | yes | `LV_OBJ_FLAG_HIDDEN`: a subtree its own `hidden` hid again is kept, so it is listed hidden (#1769) |
| **`clickable`** | **no** | `LV_OBJ_FLAG_CLICKABLE` |
| **`emit`** | **no** | the verb the node emits on tap, `""` for none |
| **`emit_change`** | **no** | the verb it emits on value change |
| **`enabled`** | **no** | not `LV_STATE_DISABLED` |
| **`scroll`** | **no** | `""`, `"x"`, `"y"` or `"xy"` — which way this node moves |
| **`scrollbar`** | **no** | whether it draws one |
| **`gesture`** | **yes** | `"exclude"` where the node claimed a system gesture strip back, `""` otherwise |
| `note` | no | the document's stated exemption, if it carries one |
| `emit_hold` | yes | the verb the node emits on a long press, `""` for none |
| `drag` | yes | `true` on a node carrying a `drag` (UI-57), absent otherwise: a target whose action is the finger's |
| **`scroll_x` `scroll_y`** | **no** | on a node whose `scroll` names the axis: how far it is scrolled (`lv_obj_get_scroll_x/y`), `0` at the start. Absent on a node that does not scroll |
| **`scroll_x_max` `scroll_y_max`** | **no** | the position at the far end (`scroll + lv_obj_get_scroll_right/bottom`): `scroll_y == scroll_y_max` is scrolled to the end, `0` a scrolling axis with nowhere to go. Overscroll reads past it for a moment |
| **`settled`** | **no** | on a scrolling node: `false` while a finger, momentum or a scroll animation still moves it (`lv_obj_is_scrolling`), so a reader waits for `true` before it trusts a position |
| `snap` | yes | `"child"` where a scrolling node settles on a child boundary, `""` otherwise |
| `layer` | yes | the document layer (`SPEC.md` §11) the node belongs to, `""` on the base document |
| `cols` | yes | on a container laid out as a grid (`SPEC.md` §3): how many columns it has, `0` on everything else |
| `span` | yes | how many of its parent's columns this node's cell covers, `0` where the parent is not a grid |
| **`virt`** | **no** | on a container: `"scroll"` or `"page"` where its children are built for the viewport rather than for the list, with `items`, `real_first`, `real_n`, `view_first`, `view_n`, `margin`, `offset` and `offset_max` beside it. See “A virtualised container” |
| **`item`** | **no** | on a realised item's root: which logical item it is showing, never the slot it was built in |
| **`state`** | **no** | the LVGL states this node is in — `"pressed"`, `"focused"`, `"checked"`, `"dragging"` (UI-57). Absent means none |
| `fg` `bg` | yes | what this node's text is drawn in, and what it is drawn ON — the nearest ancestor that actually paints, resolved by the producer because the dump carries no opacity to walk |
| `bg2` | yes | the ground at the far end of this node's own extent, where the ground is a two-stop ramp (`gradient-to`, `SPEC.md` §5). Equal to `bg` on a flat ground, and absent — so equal — in every dump written before gradients. `uicheck` grades text against the worse of the two, and against neither when the ramp crosses the text's own luminance |
| `font` | yes | which of the six type roles the node's text is in, reported rather than inferred: a contrast floor is stated per role and no rectangle carries a font size |

### Why a grid says so

`cols` and `span` cannot be derived from any coordinate: a four-column grid
and a row that wraps four across produce the same rectangles, and `lumilang.c`
falls back to the flow when a document asks for more grid rows than it will
lay out — without these fields that fallback passes every check. Both are
read out of the layout engine, not the document: what was laid out, not what
was asked. `lumilang/test_layout.py` carries them in its projection for the same
reason.

### The top layer

The walk covers `lv_layer_top()` after the active screen, as a nameless root
at depth 0 whose depth-1 children are **holders**, named by what the subtree
is:

- `sys_*` — system chrome: the navigation bar or the edge pill (`sys_nav`),
  with targets `nav_back`, `nav_home`, `nav_settings`, or `nav_edge` emitting
  `sys.home` on tap and `sys.nav.expand` on hold. An app target under one is
  covered (`TOUCH-22`); a checker never asks the chrome for a way out — it
  *is* the way out.
- `<layer id>` — a document layer, with `<id>.scrim` and `<id>.sheet` (both
  clickable) beneath it. An app target under a scrim is *blocked while the
  layer is up* — advice, not an error.
- anything else — the settings sheet, the gesture overlay.

### The three that matter, and why

- **`clickable`.** Every geometry check is gated on it; a dump with no touch
  targets passes every rule, a green run meaning *unreadable*. `uicheck.py`
  refuses a dump with no `clickable` on any widget — a guard, not a
  substitute for the field.
- **`emit`.** Separates a *target* from a *blocker*. LVGL leaves the screen
  object clickable, 320x240 and an ancestor of everything; graded as a target
  it puts a reachability failure, a misfire and a nested-target warning on
  every screen. With `emit` it is a blocker: part of hit resolution (falling
  through to it is a *miss*), never measured against a millimetre floor. It
  also makes rule 18 mechanical: "does some target emit `home`".
- **`scroll`.** The one fact no geometry carries. Outside a container that
  cannot scroll a widget is *clipped* (an error since the calculator's bottom
  key row fell off a 240 px panel); outside one that can, it is *below the
  fold*, a different fix. `scrollbar` comes with it: a scrolling view with no
  sign of it is its own failure (`TOUCH.md` rule 20), and `launcher.c` writes
  its view in C and could make one without a hint. A dump predating these
  fields says nothing, correctly: every container in it was pinned.
  `scroll_x`, `scroll_y`, their `_max` and `settled` say where it is now: what
  a reader scrolls by to bring a widget under the finger. They are not
  `offset`/`offset_max`, which only a virtualised container carries and which
  count pages for `"page"`; on a `"scroll"` one `offset` is the same position
  (`lumilang_virt.inc` reads `lv_obj_get_scroll_x/y`), its range the list's own.

**`hit`** (absent for a plain rectangle). A shaped node's pieces in the box's own
units, 1/100 % of its width and height (`UI-88`): `[{"poly": [x, y, ...]},
{"circle": [cx, cy, r]}, {"ellipse": [cx, cy, rx, ry]}]`, a circle's `r` of the
shorter side, polys wound with positive area. `uicheck` resolves a press by it
with the panel's own integer test, and grades size, overlap and gap by the
shape, not the box; `grab` is the box, since a shaped node takes no pad.

**`pad`, `knob`** (a target). The px its hit area reaches past its box on every side, and the
further px a slider's knob adds above and below; absent is 0. `uicheck` grades the box grown by them.

**`outline`** (a polygon target only). Its laid-out vertices, flat `x, y` px of its
own box, with `pad` round them (`UI-88`). `uicheck` resolves a press by the even-odd
rule on the outline and grades the area it, and its pad, make; `grab` is still the box.

**`panel.dpi`.** Without it every millimetre is a guess, wrong by a factor of
three between panels this project owns. **`panel.safe`**: the system gesture
strips' width in device pixels (`TOUCH.md` rule 21), also the inset the
renderer applies to every root; without it a slider ending inside a back
strip is invisible to everything but a finger. Absent or `0` means no system
gestures (every older dump), and `check_gesture_strips` says nothing about
those. `sim_control.c` emits both, with `clickable`.

`enabled` (default `true`): a disabled control is visible and not operable,
and without the flag reads as a reachability failure. `note` is `TOUCH.md`
rule 17's stated exemption, carried so the dump is sufficient on its own.

## A virtualised container

A container bound to a list with `each` builds what its viewport shows plus a
margin either side and rebinds as the viewport moves, so the widget count is
proportional to the viewport and not the list (`UI-15`). The widgets are then
**a window** — three rows out of forty, the other thirty-seven with no nodes —
and a checker grading that window green reports on six per cent of the list.
So the dump carries three things:

| in the dump | answers |
|---|---|
| the **realised window** — ordinary `@@W` lines | where the items that exist are, right now |
| the **item template** — a `@@TEMPLATE` block | what an item *is*, independent of where it is |
| the **counts** on the container | how much list there is that the window is not |

Dumping the whole logical list with a `realised` flag was rejected: it lays
out N items to report them, which is most of the cost being removed.

### On the container

Nine fields, absent or zero on every node that is not a virtualised
container — every node in every dump written before this existed.

| field | what it is |
|---|---|
| `virt` | `"scroll"` or `"page"` — what the viewport does. `""` or absent: an ordinary container, and everything below is ignored |
| `items` | **N**, the logical item count after `each.max`. Without it a reader cannot tell a short list from a long one scrolled to the top. **Always emitted, `0` included**: absent and zero are different facts and a consumer must not read them as one |
| `real_first`, `real_n` | the realised window: items `[real_first, real_first + real_n)`. Two scalars rather than a pair, because every off-by-one this format could have is an argument about whether a range's end is inclusive |
| `view_first`, `view_n` | what the viewport actually shows. **Not** derivable from the window and the margin — at offset 0 there is no margin above — and the two ends are exactly what gets graded |
| `margin` | items realised either side of the viewport, ahead of being needed |
| `offset`, `offset_max` | where the viewport is and how far it goes: device pixels for `scroll`, a page index for `page` |

**Realisation is about what the viewport shows, not how it moves.** A paged
container realises the current page only; the e-paper variant (#41) is this
code with a viewport that jumps. `virt` only changes what `offset` counts
in; a consumer that branches on it to decide *what is realised* is wrong.

### On a realised item

The item's root carries `item`: **the logical index**, never the slot it was
built in. A recycled object changes `item` and `name` with it (`<id>_<n>` for
logical `n`), so an `@@FEV` always names a list position. Every node carries
`state` (`"pressed"`, `"focused"`, `"checked"`, `"dragging"`; absent means none) for
recycling's failure mode — a row scrolling back still looking pressed, a
focus ring left on whatever took the object — visible in no coordinate.

### The item template

```json
"templates": [
  { "of": "rooms", "item": 0, "widgets": [ ... ] }
]
```

A pre-order walk like `widgets`, of one item laid out **at its own origin**
(root at `0,0`, coordinates relative to it). So it is byte-identical at every
scroll offset — a free determinism check: a template that differs between
two offsets has something position-dependent leaked into it — and it cannot
be graded against a position it does not have. `of` names the container.
`item` is **always 0**, a fixed, stated choice: bindings differ per item (a
`lit` row and a `dim` row are one template), and a template that changed
with the offset would not be one.

### An empty list has no template, and says so with `items: 0`

`items` is `0` on a container bound to an empty array, and there is **no
`@@TEMPLATE` block**: there is no item 0 to bind from, and a template bound
to nothing would be graded as a captionless, verbless row against a screen
behaving perfectly. `lumilang.c`'s `virt_measure()` builds one only when the
array is non-empty. Nothing goes ungraded: per-item rules are skipped on
realised copies *because* the template answers them, and with no items there
are no copies.

**The consumer's obligation is the other half.** Absent `items` is a producer
that did not disclose — a fault; `items: 0` is a disclosed empty list. `offset`
has always been read this way (absent is a fault, `0` is a position).
`lumilang/uicheck.py`'s `check_virtualised` is the reference consumer and tests
for the field, not for a positive count. The panel's Wi-Fi picker meets this
in practice: `wifi_list` is an `each` over the scan results, empty at boot.

### How `uicheck` grades it: template plus extremes

**The item template is graded once, and the realised window at each end of
the travel.**

- **Per-item rules** — touch target size, contrast, verb presence, text that
  does not fit — are properties of the template, answered once against the
  template block: forty copies would establish the same thing forty times,
  and on a virtualised screen there are not forty. `uicheck.TEMPLATE` is
  that list; its four rules skip any widget inside a virtualised container.
- **Position-dependent rules** — clipping, the safe inset, anything under
  the navbar or off a round panel's glass — are answered on the realised
  window at `offset` 0 and at `offset_max`. The motivating case is a key at
  the *end* of the list under the bottom bar: at offset 0 it has no nodes.

```bash
python3 lumilang/uicheck.py --extremes rooms-at-0.json rooms-at-max.json
```

grades the template once, grades each window, and refuses a run given only
one end — one offset reported green is a window graded, the exact regression
this would otherwise introduce. `uicheck.run()` on a single dump still runs
the template pass; `run_extremes` is what says the other end is missing.

### A worked example

Forty rooms in a 312x141 list on a 320x240 panel at 167 dpi, `buttons` mode,
scrolled to the end. Rows 46 px (7 mm) with a 14 px (2 mm) gap: content
2386 px, `offset_max` 2245. Elided: `cx`/`cy`, the unchanged fields, the
system bar's own subtree.

```json
{
  "panel": { "w": 320, "h": 240, "dpi": 167, "shape": "rect",
             "classes": ["compact", "landscape"], "nav": "buttons", "bar": 53 },
  "doc": "virt_rooms",
  "widgets": [
    { "name": "scr",   "type": "obj",   "depth": 0, "x": 0, "y": 0,
      "w": 320, "h": 240, "clickable": true, "emit": "" },
    { "name": "title", "type": "label", "depth": 1, "x": 4, "y": 4,
      "w": 312, "h": 22, "text": "Rooms" },

    { "name": "rooms", "type": "obj",   "depth": 1, "x": 4, "y": 32,
      "w": 312, "h": 141, "scroll": "y", "scrollbar": true,
      "virt": "scroll", "items": 40,
      "real_first": 36, "real_n": 4,
      "view_first": 37, "view_n": 3,
      "margin": 1, "offset": 2245, "offset_max": 2245 },

    { "name": "room_36", "type": "button", "depth": 2, "x": 8, "y": -53,
      "w": 304, "h": 46, "clickable": true, "emit": "room.36",
      "item": 36, "state": [] },
    { "name": "room_36_name", "type": "label", "depth": 3, "x": 14, "y": -42,
      "w": 200, "h": 24, "text": "Cellar" },

    { "name": "room_39", "type": "button", "depth": 2, "x": 8, "y": 127,
      "w": 304, "h": 46, "clickable": true, "emit": "room.39",
      "item": 39, "state": [] },
    { "name": "room_39_name", "type": "label", "depth": 3, "x": 14, "y": 138,
      "w": 200, "h": 24, "text": "Loft" }
  ],
  "templates": [
    { "of": "rooms", "item": 0, "widgets": [
      { "name": "room",      "type": "button", "depth": 0, "x": 0, "y": 0,
        "w": 304, "h": 46, "clickable": true, "emit": "room.<n>" },
      { "name": "room_name", "type": "label",  "depth": 1, "x": 6, "y": 11,
        "w": 200, "h": 24, "text": "Kitchen" },
      { "name": "room_temp", "type": "label",  "depth": 1, "x": 240, "y": 11,
        "w": 58,  "h": 24, "text": "21.5" }
    ] }
  ]
}
```

`items: 40` and `real_n: 4`: a list of forty with four objects in it.
`room_36` at `y: -53` is above its container — realised for the margin, *not*
clipped, because of `scroll: "y"`. `room_39` ends at 173, 18 px (2 mm, the
separation floor) clear of the bar's first button — why the container is
141 px and not the 155 px that would reach the bar. The template is graded
once, for all forty.

Fixtures: `lumilang/test_trees/virt_rooms_top.json` is the same screen at
offset 0; `virt_under_bar_top.json` / `virt_under_bar_end.json` are the same
document without the bar inset, a `TOUCH-22` error naming `room_3` at one end
and `room_39` at the other.

### In the console stream

```
@@TREE_BEGIN
@@W {"name":"rooms","type":"obj","depth":1,...,"virt":"scroll","items":40,...}
@@W {"name":"room_39",...,"item":39,"state":[]}
@@TEMPLATE {"of":"rooms","item":0}
@@TW {"name":"room","type":"button","depth":0,"x":0,"y":0,"w":304,"h":46,...}
@@TW {"name":"room_name","type":"label","depth":1,...}
@@TREE_END
```

`@@TW` rather than `@@W` on purpose: a consumer that matches `@@W ` — every
consumer written before this — reads the realised window and skips the
template blocks instead of folding template nodes into the top-left corner.

## Ordering is part of the format

`widgets` is a **pre-order walk**, and children appear in **z-order, earliest
first**: later siblings draw on top and win a press. Neither is visible in the
schema — `depth` plus line order is how a consumer recovers the tree, and
reverse sibling order is how `resolve()` picks between overlapping targets.
A producer that sorted or emitted breadth-first would break every consumer
silently. Hence written down.

A dump has two planes, the screen and the top layer, and no object rows: each
plane's own row (`depth` 0, no `"record"`) comes first, then the rows of the
records drawn on it in draw order, each carrying `"record":true`. The screen
plane's row has the theme's ground, text colour and body font and takes a press
no record takes; the top plane's paints nothing, takes no press and lets its
rows pass its box. A layer that is up and the keyboard (`sys_kb`,
`sys_kb.sheet`, the keys) are rows of the top plane. A list realised as it scrolls keeps no item-0 instance there: the
dump builds item 0 as a tree of its own, lays it out at its own origin in the
list's content box, writes its `@@TEMPLATE` block and drops it; a template row
no record paints under carries the ground the list's items are drawn on.

## Keeping the hit model honest

`uicheck.resolve()` is a **model** of `lv_indev_search_obj`: descend, try
children last-to-first, fall back to the object itself only if clickable, let
a subtree with nothing clickable decline the press. It is the one place in the
checker that can be wrong without any test noticing, because every fixture is
scored by the same model.

It needs a conformance run against the real thing: on a device or in the
emulator, take a dump, `TAP` a spread of coordinates (every target's centre
and corners, a grid over the background), and compare each `@@FEV` against
what `resolve()` predicted — silence included: a coordinate the model
resolves to nothing must produce no `@@FEV`. The run is the same for every
plugin and belongs with the renderer. Until it exists the model is an
assumption stated in the open, the honest form of an untested path (`CI-3`).

## The console stream

This document, serialised a line at a time:

```
@@TREE_BEGIN
@@W {"name":"k7","type":"button","depth":2, ... ,"clickable":true,"emit":"d.7","scroll":"","scrollbar":false}
@@TREE_END
```

The stream carries an `@@PANEL` line with the block above, and the walk
covers the display's **top layer** as well as the active screen (the settings
sheet and the gesture overlay live there). Two more lines travel with a dump:
`@@NAV {"mode":"edge","bar":0}`, the runtime's statement of the navigation
mode it applied, and `@@TICK {"ms":1000,"seed":1}`, the host harness saying
at which LVGL tick and seed the picture was taken (`SPEC.md` §9) —
screenshots compared against each other must share a tick.

`uicheck.load_at_stream()` reads it, given a panel description from
elsewhere, because the console had no place to put one. That is the only
difference between the two producers, and why `panel` is a separate object
rather than fields on every widget.

## Routes

After the `@@W` lines the host renderer prints one `@@ROUTE` line (UI-37),
kept as the document's `"routes"`:

```json
"routes": { "routes": 3, "short": [ { "id": "house", "side": "n", "routes": 3, "shortfall_px": 9 } ] }
```

`routes` is how many lines were routed on this screen; `short` lists the
sides that ran out of room for the connectors meeting on them (spread evenly
and touching there). The emulator's `@@W` stream does not carry it; a dump
without it reads as `{"routes": 0, "short": []}`.
