# The tree dump

What a laid-out screen looks like once it leaves the thing that laid it out.

There are two producers and there will be more. The emulator already prints
one, a line at a time, between `@@TREE_BEGIN` and `@@TREE_END`; the host
harness produces one next to its PNG. This file is what they have to agree on,
because everything downstream — `lumilang/uicheck.py` today, whatever asserts on a
screen tomorrow — is a pure function of this and nothing else. No renderer, no
emulator, no board: that is the whole reason it is worth writing the format
down instead of parsing whatever the console happened to print.

The division is deliberate. **The producer lays out and reports; the consumer
judges.** A checker that had to render could only ever run where a renderer
runs, which on this project has meant QEMU, a build, and a minute. A checker
that reads a dump runs on a laptop in milliseconds against a fixture somebody
typed by hand, which is how the tests in `test_uicheck.py` exist at all.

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

`panel` is not optional and it is the field today's console stream has no way
of carrying. Every rule in `TOUCH.md` is stated in millimetres, and
millimetres cannot be checked against pixels without the density — a 7 mm
target is 46 px on the bench and 127 px on the 1.43" round panel, which is the
whole argument of rule 1. A dump without `dpi` gets graded against 150, the
same default `lumilang.c` states when nothing told it otherwise, and it should be
assumed wrong.

`nav` and `bar` say which navigation mode the panel was in (`gesture`,
`buttons`, `edge`; `TOUCH.md` rule 18) and how many pixels the system bar
took off the bottom of every document — `53` for the 8 mm bar at 167 dpi,
`0` in the other modes. The checker subtracts `bar` from the viewport before
it decides what is clipped or below the fold, because a document that was
laid out into 267 px must not be graded as if it had 320. Missing means
`gesture` and `0`.

`manifest` is optional and carries the plugin's own claims — whether it is an
app, whether it is the home app, what shape it was drawn for. Those are the
inputs to rules 14 and 18, which are about the plugin rather than the pixels.
Carrying it here means one file describes one whole case.

## A widget

| field | today | what it is |
|---|---|---|
| `name` | yes | the document's `id`, and the `from` in an `@@FEV` line |
| `type` | yes | `button`, `label`, `slider`, `obj`, … |
| `depth` | yes | nesting level; with line order this is the tree |
| `x` `y` `w` `h` | yes | `lv_obj_get_coords`, **before** any ancestor clips it |
| `cx` `cy` | yes | centre, convenience for `espsim click` |
| `text` | yes | own label text, or the first label child's |
| `hidden` | yes | `LV_OBJ_FLAG_HIDDEN` |
| **`clickable`** | **no** | `LV_OBJ_FLAG_CLICKABLE` |
| **`emit`** | **no** | the verb the node emits on tap, `""` for none |
| **`emit_change`** | **no** | the verb it emits on value change |
| **`enabled`** | **no** | not `LV_STATE_DISABLED` |
| **`scroll`** | **no** | `""`, `"x"`, `"y"` or `"xy"` — which way this node moves |
| **`scrollbar`** | **no** | whether it draws one |
| **`gesture`** | **yes** | `"exclude"` where the node claimed a system gesture strip back, `""` otherwise |
| `note` | no | the document's stated exemption, if it carries one |
| `emit_hold` | yes | the verb the node emits on a long press, `""` for none |
| `snap` | yes | `"child"` where a scrolling node settles on a child boundary, `""` otherwise |
| `layer` | yes | the document layer (`SPEC.md` §11) the node belongs to, `""` on the base document |
| `cols` | yes | on a container laid out as a grid (`SPEC.md` §3): how many columns it has, `0` on everything else |
| `span` | yes | how many of its parent's columns this node's cell covers, `0` where the parent is not a grid |
| **`virt`** | **no** | on a container: `"scroll"` or `"page"` where its children are built for the viewport rather than for the list, with `items`, `real_first`, `real_n`, `view_first`, `view_n`, `margin`, `offset` and `offset_max` beside it. See “A virtualised container” |
| **`item`** | **no** | on a realised item's root: which logical item it is showing, never the slot it was built in |
| **`state`** | **no** | the LVGL states this node is in — `"pressed"`, `"focused"`, `"checked"`. Absent means none |

### Why a grid says so

`cols` and `span` are the two fields here that a consumer could not derive from
any coordinate. A four-column grid and a row that happens to wrap four across
produce the same rectangles, and `lumilang.c` deliberately falls back to the flow
when a document asks for more grid rows than it will lay out — so without these
two fields that fallback is invisible, and a document that said `cols: 4`, got a
flow, and looked right on the geometry somebody checked would pass every check
in this tree. That is the exact shape of failure this format exists to prevent.

Both are read back out of the layout engine rather than off the document, so
they report what was laid out and not what was asked for. `lumilang/test_layout.py`
carries them in its projection for the same reason.

### The top layer

The walk covers `lv_layer_top()` after the active screen, as a nameless
root at depth 0 whose children at depth 1 are **holders**, and the holder's
name says what its subtree is:

- `sys_*` — system chrome: the navigation bar or the edge pill (`sys_nav`),
  with its targets `nav_back`, `nav_home`, `nav_settings`, or `nav_edge`
  emitting `sys.home` on tap and `sys.nav.expand` on hold. A checker treats an
  app target under one of these as covered (`TOUCH-22`), and never asks the
  chrome for a way out — it *is* the way out.
- `<layer id>` — a document layer, with `<id>.scrim` (clickable, so a press
  outside the sheet stops there) and `<id>.sheet` (clickable, so a press on
  its padding stays in the sheet) beneath it. An app target under a scrim is
  *blocked while the layer is up*, reported as advice, not an error.
- anything else — the settings sheet, the gesture overlay.

### The three that matter, and why

**`clickable`.** Every geometry check is gated on it, and without it a dump
describes a screen with no touch targets. A screen with no touch targets
passes every rule there is — a green run meaning *unreadable*, which is worse
than a red one, because it is indistinguishable from *fine*. `uicheck.py`
therefore refuses a dump that carries no `clickable` on any widget rather than
reporting all-clear, but that is a guard against a mistake and not a substitute
for the field.

**`emit`.** It separates a *target* from a *blocker*, and that distinction is
the difference between a checker somebody keeps and one somebody deletes. LVGL
leaves the screen object clickable; it is 320x240 and an ancestor of
everything. Grading it as a touch target — which is what happens when
"clickable" is all you have — puts a reachability failure, a misfire and a
nested-target warning on every screen in the fleet, all of them about one
object nobody presses on purpose. With `emit` the screen is a blocker: it takes
part in hit resolution, so falling through to it is a *miss*, and it is not
measured against a millimetre floor it was never meant to meet.

It is also what makes the exit rule mechanical. Rule 18 asks whether a screen
has a visible way out; with the verbs in the dump that is "does some target
emit `home`", and without them it is prose.

**`scroll`.** It is the one fact no geometry carries, and without it a
checker has to give the wrong verdict on every scrolling view. A widget
outside the box of a container that cannot scroll is *clipped* — content the
panel will never show, which is an error and has been one since the
calculator's bottom key row fell off a 240 px panel. A widget outside the box
of a container that can scroll is *below the fold*: reachable, one drag away,
a different finding with a different fix. The two are indistinguishable in the
coordinates, so the producer says which, and `scrollbar` comes with it because
a scrolling view that shows no sign of scrolling is its own failure
(`TOUCH.md` rule 20) and `lumilang.c` is not the only thing that builds a screen —
`launcher.c` writes its view in C and could make one without a hint.

A dump that predates these fields says nothing, and nothing is the right
answer for it: every container in it was pinned, so every check computes what
it computed before they existed.

**`panel.dpi`.** See above. Without it every millimetre in `TOUCH.md` is a
guess, and the guess is wrong by a factor of three between the panels this
project already owns.

**`panel.safe`.** The width of the system gesture strips in device pixels
(`TOUCH.md` rule 21), which is also the inset the renderer applies to every
document's root. Without it a checker cannot see the strips at all, and the
one conflict the gestures genuinely create — a slider whose end is inside a
back strip — is invisible to everything except a person who happens to try it.
Absent or `0` means a panel with no system gestures, which is every dump
written before they existed; `check_gesture_strips` says nothing about those
rather than failing all of them.

Both fields are emitted by `sim_control.c` today, along with `clickable`, so
the emulator is now a producer these checks can actually read.

`enabled` and `note` are smaller. A disabled control is visible and not
operable, and without the flag it reads as a reachability failure; the default
is `true`, so a producer that never disables anything can leave it out. `note`
is `TOUCH.md` rule 17's stated exemption, and a consumer that does not get it
can still read the document — carrying it just means the dump is sufficient on
its own.

## A virtualised container

A container bound to a list with `each` does not build the list. It builds what
its viewport shows plus a margin either side, and rebinds those objects as the
viewport moves — so the widget count is proportional to the viewport and not to
the length of the list, which is the whole of `UI-15`.

That breaks this document's oldest assumption. Every consumer above reads the
dump as *the screen*, and on a virtualised screen the widgets are **a window**:
three rows out of forty, and the other thirty-seven have no nodes at all. A
checker that graded that window and reported green would be reporting on six
per cent of the list.

So the dump carries three things rather than one, and they answer three
different questions:

| in the dump | answers |
|---|---|
| the **realised window** — ordinary `@@W` lines | where the items that exist are, right now |
| the **item template** — a `@@TEMPLATE` block | what an item *is*, independent of where it is |
| the **counts** on the container | how much list there is that the window is not |

The alternative — dumping the whole logical list with a `realised` flag on each
node — was considered and rejected. It means laying out N items in order to
report them, which is most of the cost being removed.

### On the container

Nine fields, all of them absent or zero on every node that is not a virtualised
container, which is every node in every dump written before this existed.

| field | what it is |
|---|---|
| `virt` | `"scroll"` or `"page"` — what the viewport does. `""` or absent: an ordinary container, and everything below is ignored |
| `items` | **N**, the logical item count after `each.max`. Without it a reader cannot tell a short list from a long one scrolled to the top. **Always emitted, `0` included**: absent and zero are different facts and a consumer must not read them as one |
| `real_first`, `real_n` | the realised window: items `[real_first, real_first + real_n)`. Two scalars rather than a pair, because every off-by-one this format could have is an argument about whether a range's end is inclusive |
| `view_first`, `view_n` | what the viewport actually shows. **Not** derivable from the window and the margin — at offset 0 there is no margin above — and the two ends are exactly what gets graded |
| `margin` | items realised either side of the viewport, ahead of being needed |
| `offset`, `offset_max` | where the viewport is and how far it goes: device pixels for `scroll`, a page index for `page` |

`virt` is one field with two values on purpose. **Realisation is about what the
viewport shows, not about how the viewport moves.** A paged container realises
the current page and nothing else, for the same reason and with the same
benefit as a scroller realising its window; the e-paper variant (#41) is this
code with a viewport that jumps instead of sliding, not a second mechanism.
A consumer that branches on `virt` to decide *what is realised* has got it
wrong; the only thing `virt` changes is what `offset` counts in.

### On a realised item

The root of each realised item carries `item`: **the logical index**, never the
slot it was built in. A recycled object changes item and its `name` changes
with it — ids are `<id>_<n>` for the logical `n` — so an `@@FEV` always names a
list position and never an object that has since moved.

Every node carries `state`: the LVGL states it is in, from `"pressed"`,
`"focused"`, `"checked"`. Absent means none, which is what every older dump
means. It is here for one reason, and it is the failure mode of recycling: a
row that scrolls out and comes back still looking pressed, or a focus ring left
on whatever took the object next. Neither is visible in any coordinate.

### The item template

```json
"templates": [
  { "of": "rooms", "item": 0, "widgets": [ ... ] }
]
```

A pre-order walk like `widgets`, of one item laid out on its own — **at its own
origin**, so the template root is at `0,0` and every coordinate under it is
relative to that. Two consequences, both wanted. It is byte-identical at every
scroll offset, which makes it a determinism check that costs nothing: if the
template block differs between two offsets of one screen, something
position-dependent has leaked into it. And it cannot be graded against a
position it does not have, which is the point — see below.

`of` names the container. `item` says which logical item was bound to produce
it, and it is **always 0**: a fixed, stated choice rather than whichever item
happened to be at hand, because the template's bindings differ per item — a
`lit` row and a `dim` row are one template with different styles — and a
template that changed with the scroll offset would not be one.

### An empty list has no template, and says so with `items: 0`

`items` is `0` on a container bound to an array with nothing in it, and there
is **no `@@TEMPLATE` block for it**. This is not a producer falling short; it
is the only honest thing it can emit, and it follows from `item` being always
0: a list with no items has no item 0, so there is no binding to lay a
template out from. A template built with nothing bound would carry whatever
`{"$": ".label"}` and `{"$": ".verb"}` resolve to when there is no item —
nothing — and a consumer grading it would report a row with no caption and no
verb against a screen that is behaving perfectly. `lumilang.c`'s `virt_measure()`
builds one only when the bound array is non-empty, for exactly this reason.

Nor is anything left ungraded by the absence. The per-item rules are skipped
on realised copies *because* the template answers them; with no items there
are no realised copies, so there is nothing the skip hid.

**The consumer's obligation is the other half of this.** A dump with no
`items` field is a producer that did not disclose, and that is a fault. A dump
with `items: 0` is a producer that disclosed an empty list, and that is not.
Reading "absent" and "zero" as one value fails every empty list with the
complaint that it did not say how many items it has — which it did. `offset`
has always been read this way (absent is a fault, `0` is a position); `items`
is read the same way. `lumilang/uicheck.py`'s `check_virtualised` is the
reference consumer, and it tests for the field, not for a positive count.

The panel's own Wi-Fi picker is where this is met in practice: `wifi_list` is
an `each` over the scan results, and before the first scan answers — which is
the state the screen boots into — that array is empty.

### How `uicheck` grades it: template plus extremes

This is the question the issue said to settle before writing the renderer, and
it is settled: **the item template is graded once, and the realised window is
graded at each end of the travel.**

- The **per-item rules** — touch target size, contrast, verb presence, text
  that does not fit — are properties of the template. They are answered once,
  against the template block, and *not* against each realised copy: grading
  forty copies of one template establishes the same thing forty times, and on a
  virtualised screen there are not forty copies to grade. `uicheck.TEMPLATE`
  is that list, and the four rules in it skip any widget inside a virtualised
  container.

- The **position-dependent rules** — clipping, the safe inset, whether anything
  sits under the navbar, whether anything is off the glass of a round panel —
  are answered on the realised window, at `offset` 0 and at `offset_max`.
  Those are the two places an item can be somewhere it should not be, and the
  case that motivated the whole split is a key at the *end* of the list under
  the bottom bar: invisible at offset 0, because at offset 0 that key has no
  nodes, and invisible to any amount of template grading.

Three cheap checks, and between them they cover what grading all N would.
The command is

```bash
python3 lumilang/uicheck.py --extremes rooms-at-0.json rooms-at-max.json
```

which grades the template once, grades each window, and refuses a run that was
given only one end — a caller who grades one offset and reports green has
graded a window, which is exactly the regression this would otherwise
introduce. `uicheck.run()` on a single dump still runs the template pass, so a
one-dump run is never silently missing the per-item rules; it is missing the
other end, and `run_extremes` is what says so.

### A worked example

Forty rooms in a 312x141 list on a 320x240 panel at 167 dpi, in `buttons`
navigation mode, scrolled to the end. Rows are 46 px (7 mm) with a 14 px (2 mm)
gap, so the content is 2386 px and `offset_max` is 2245. Elided for length:
`cx`/`cy`, the unchanged fields, and the system bar's own subtree.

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

Read it in the order the checks do. `items: 40` and `real_n: 4` say this is a
list of forty with four objects in it — the figure the issue exists to produce.
`room_36` is at `y: -53`, above the top of its container: realised because the
margin asked for it, one drag from the glass, and *not* clipped, which is what
`scroll: "y"` on the container is for. `room_39` ends at 173, which is 18 px
clear of the bar's first button — 2 mm, the separation floor, and the reason
the container is 141 px and not the 155 px that would reach the bar's edge.
And the template is graded once, for all forty.

Both fixtures are committed: `lumilang/test_trees/virt_rooms_top.json` is the same
screen at offset 0, and `virt_under_bar_top.json` / `virt_under_bar_end.json`
are the same document with the container not inset by the bar, which is a
`TOUCH-22` error naming `room_3` at one end and `room_39` at the other.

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

`@@TW` rather than `@@W` on purpose: a consumer that matches `@@W ` — which is
every consumer written before this — reads the realised window and skips the
template blocks, rather than folding template nodes into the screen at
coordinates that would put them in the top-left corner.

## Ordering is part of the format

`widgets` is a **pre-order walk**, and children appear in **z-order, earliest
first**. Later siblings draw on top, so later siblings win a press.

Both facts are load-bearing and neither is visible in the schema. `depth` plus
line order is the only way a consumer recovers the tree, and reverse sibling
order is how `resolve()` decides which of two overlapping targets takes a tap.
`sim_control.c`'s `dump_obj` already does exactly this, by recursing over
`lv_obj_get_child(obj, i)` in order — but it does it by accident of how the
walk was written, and a producer that sorted its output, or emitted breadth
first, would break every consumer silently and in a way no test would catch.
Hence: written down.

## Keeping the hit model honest

`uicheck.resolve()` is a **model** of `lv_indev_search_obj`: descend, try
children last-to-first, fall back to the object itself only if it is clickable,
and let a subtree with nothing clickable in it decline the press rather than
consume it. It is deliberately small, and it is the one place in the checker
that can be wrong without any test noticing, because every test fixture is
scored by the same model that would be wrong.

So it needs a conformance run against the real thing, and this is the shape of
it: on a device or in the emulator, take a dump, pick a spread of coordinates —
every target's centre, every target's corners, a grid over the background —
`TAP` each one, and compare the `@@FEV` that comes back against what
`resolve()` predicted. Silence is a prediction too: a coordinate the model
resolves to nothing must produce no `@@FEV`.

That run is the only part of this capability that needs hardware or an
emulator, it is the same for every plugin, and it belongs with the renderer
rather than with any one plugin's checks. Until it exists, the model is an
assumption stated in the open — which is the honest form of an untested path
and the one `CI-3` asks for.

## The console stream

The emulator's format is this document, serialised a line at a time:

```
@@TREE_BEGIN
@@W {"name":"k7","type":"button","depth":2, ... ,"clickable":true,"emit":"d.7","scroll":"","scrollbar":false}
@@TREE_END
```

The stream now carries an `@@PANEL` line with the block above, and the walk
covers the display's **top layer** as well as the active screen — the settings
sheet and the gesture overlay live there, and a dump that stopped at the active
screen would describe a panel that is not the one in front of anybody.

Two more lines travel with a dump. `@@NAV {"mode":"edge","bar":0}` is the
runtime's own statement of the navigation mode it applied, and `@@TICK
{"ms":1000,"seed":1}` is the host harness saying at which LVGL tick the
picture was taken and with which seed (`SPEC.md` §9) — a screenshot that is
compared against another must have been taken at the same tick.

`uicheck.load_at_stream()` reads it, given a panel description from elsewhere,
because the console had no place to put one. That is the only difference
between the two producers, and it is the reason `panel` is a separate object in
the document rather than fields on every widget.
