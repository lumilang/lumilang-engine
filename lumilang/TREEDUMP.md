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
