# LumiLang — a panel description format

**Version 1 (draft).** Media type `application/vnd.display-fleet.lumilang+json`.

A LumiLang document describes *what a panel shows*, not where its pixels go:
the device owns layout, the server owns intent, so one document renders on a
240×240 round watch face and an 800×480 dashboard. Four constraints:

1. **Responsive** — the fleet is not one panel size.
2. **Validatable before it is sent** — this stack has already produced three
   silent failures (a parser accepting nonsense, a widget pool truncating
   without error, an ACL denying silently). Nothing else may join them.
3. **Survives a frozen device** — firmware cannot be reflashed; an old device
   meeting a new document degrades *visibly and reportably*, never silently.
4. **Intuitive to an LLM** — a model with no LumiLang knowledge should write a
   working document at the first try, so a language change is judged by what
   models write and read correctly, not only by what is cleaner on paper
   (FMT-26, #3815, epic #3709). <!-- @req FMT-26 -->

Not the LVGL XML Specification (its licence forbids distributing tools that
read or write it); LumiLang maps onto LVGL's MIT-licensed C API and could map
onto something else.

---

## 1. Document

```json
{
  "lumilang": 1,
  "id": "home",
  "classes": { "card": { "background-color": "surface-2", "border-radius": "1.5mm", "padding": "1mm" } },
  "root": { "type": "col", "children": [] }
}
```

| Field | | |
|---|---|---|
| `lumilang` | required | Format version. A device rejects a major version it does not know. |
| `id` | required | Document name. Stable; used for caching, navigation and reporting. |
| `classes` | optional | Named property bundles, defined once and referenced by nodes. |
| `components` | optional | Named node trees, defined once and used as nodes (§6, Components). |
| `icons` | optional | Where an icon name resolves from: `provider`, `pushed` (§5, Icons come from somewhere). |
| `root` | required | The node tree. |
| `on` | optional | Document-level actions: `swipe` (§7). |
| `script` | optional | MicroPython the panel runs beside the document, on a panel that announces `python` (§7, `PLG-102`). |

Documents are self-contained: a device caches one and renders it with no
server present (`DEV-6`).

## 2. Nodes

Every node is `{"type": <type>, ...}`. Interactive or bound nodes also carry an
`id`, unique within the document.

```json
{ "type": "button", "id": "plus", "on": { "tap": { "emit": "setpoint.up" } } }
```

Core types in v1:

| Type | Renders as |
|---|---|
| `box` | A container. No layout of its own. |
| `row`, `col` | Flex containers. The only way to arrange children. |
| `spacer` | A `box` that defaults to growing, with no children: `{"type":"spacer"}` pushes what follows to the far end (§3). |
| `label` | Text. |
| `button` | Tappable. Children are its content. |
| `arc` | A value display, and the one leaf that hosts children: they are centred on it, which is what makes concentric rings (§5). |
| `bar`, `slider` | Value displays; `slider` is also an input (§6 Bind). |
| `toggle` | Boolean input. |
| `scale` | A tick ring or graduated bar, written as one `shapes` group of repeats however many ticks; a hand is a separate `line.needle` beside it (§5). |
| `line` | An open stroke through its own `points` (§5). A primitive, not a canvas: a document states vertices relative to its own box, never a device pixel, and composes it into a higher-level shape — a gauge's ticks, a chart's gridlines — rather than drawing one bare. `lumilang/components.py` is where that composition lives. |
| `polygon` | A closed, filled shape through its own `points` (§5), the last point joined back to the first; its outline strokes only when a class states one. |
| `image` | A picture in the panel's own pixel format, blitted as it is, or a placeholder naming `alt` while it is not there (§5). |
| `repeat` | Draws nothing: its children are built `count` times in its place (§6). |
| `shapes` | One widget that draws its `box`, `polygon`, `line`, `label` and `repeat` children itself, or with a `camera` a 3D scene; none of them is a widget (§5). |
| `input` | A single line of text the panel's own keyboard types into: text, password or PIN (§7, Text entry). |

A device declares the types it understands in its capability manifest; the
server must not send an undeclared one. One that arrives anyway renders a
visible placeholder and is named in the report; unknown *properties* are
ignored and listed. Neither is ever silent.

**Text.** A `label` is one line, cut with an ellipsis, unless it says
otherwise:

| Property | Values | Meaning |
|---|---|---|
| `text-overflow` | `ellipsis` (default), `clip`, `wrap` | What happens past the box |
| `max-lines` | 1..16, default 1 | Lines the label may take; more than one wraps |
| `text-align` | `start` (default), `center`, `end` | Where the text sits in its box |
| `reserve` | text, up to 32 characters | The box is at least as wide as this text, e.g. `"-88.8 °C"` |

`max-lines` alone turns wrapping on; the box is capped at `max-lines` line-heights
plus padding, so a bound string that grows never pushes siblings off the
panel (a track title did). A `button` carries `text` too, centred; anything
richer is children. An `arc` carries both: `text` centres in the ring,
children are concentric rings (§5).

A number keeps its place as it changes. Its binding's `step` fixes its
decimals (`0.5`: 20 reads `20.0`; with none, a number prints its shortest
form), and a binding with `min` and `max` reserves the wider of the two, as
`reserve` does for any text. Digits are tabular (§5), so neither the label's
alignment nor its siblings move; a value past the reserve widens the box
rather than losing a digit. @req UI-7

```json
{ "type": "label", "text-align": "end", "text": { "$": "sp", "min": 16, "max": 30, "step": 0.5 } }
```

## 3. Layout — how responsiveness actually works

**There are no coordinates in LumiLang** — no `x`, no `y`. Position follows
from tree place and sizing; `at` inside a `box` is the one placed exception.
The rules, each explained below:

1. `row` and `col` arrange children, `columns` turns a row into a grid, `wrap` lets it break; `box` stacks them or places them by `at`.
2. A size is a length, `fill`, `hug` or a percent. With none, a container stretches across its parent's flow and everything else hugs.
3. `fill` shares what is left along the flow; `grow` weights the shares. Neither gives a parent a size it does not have.
4. Nothing shrinks. What does not fit runs past the box and is cut off, unless it scrolls, wraps or fills.
5. `gap` spaces all children, `padding` insets them, `margin` spaces one child, `spacer` pushes.
6. `width` and `height` are the whole box: padding and border sit inside them, margin outside.

### Units

| Key | Takes | Unit |
|---|---|---|
| `width`, `height` | `"7mm"`, a number, `"50%"`, `"fill"`, `"hug"` | millimetres of glass, device pixels, percent to two decimals |
| `min-*`, `max-*`, `gap`, `padding`, `margin`, `margin-*` | `"7mm"` or a number, 0 or more | never `%`, `fill` or `hug` |
| `at`, `points` | numbers 0–100, two decimals | percent of the box, never px (§5, Coordinates) |
| `grow` | whole number 0–16 | a weight |
| `columns`, `span` | whole number, 1–12 | columns |

**Millimetres for anything a finger meets or an eye measures.** 44 px is
6.7 mm on the 2.4" board and 2.4 mm on the 1.43" round panel (`TOUCH.md`
rule 1). `"Nmm"` is converted with the panel's declared density and rounded
*up* (a 7 mm square rounded down is 6.9 mm), by one function in `lumilang.c` and
one in `uicheck.py`, held equal by a test; `border-radius` and `border-width`
take it too. Pixels are for genuine pixels: a 1 px rule, a 10 px bar.

| Say | Not | Because |
|---|---|---|
| `"height": "7mm"` | `"height": 46` | 46 is 7 mm on one panel only |
| `"gap": "2mm"` | `"gap": 13` | the gap is what keeps a mis-aim from firing the neighbour |
| `"padding": "1mm"` | `"padding": 6` | inset is spacing, and spacing is physical |
| `"height": 1` | `"height": "0.15mm"` | a hairline is a pixel |

### Pick a container

| Node | Puts children | Use it for |
|---|---|---|
| `row`, `col` | one after another, across or down | almost everything |
| `row` with `"columns": n` | in n equal columns, left to right, then down | a keypad, a tile sheet: the count is the point |
| `row` or `col` with `"wrap": true` | on a new line when the next does not fit | things whose count varies: chips, tags |
| `box` | all at the top-left of its content box, or by `at` | layers, a scene, one child over another |

`button` is a `box` for this purpose: its children stack at its top-left, so
put one `row` inside it. A `repeat` draws nothing; its children join the
parent's flow. A `hidden` node takes no space, no `gap` and no grid cell.

Wrapping is not for text, which has `max-lines`. `gap` applies across lines too.

**Grids: `"columns": 4` on a `row`, when the count is the point.** Wrapping
takes the column count from the glass, which for a keypad is wrong: the
calculator with `wrap: true` and mm key widths came out three across at
320x240 / 167 dpi and six across at 480x320. Four columns is a fact about the
calculator; `columns` states it, with no width, height, millimetre or `when`.

```json
{ "type": "row", "id": "keys", "width": "fill", "height": "30mm", "columns": 4, "gap": "2mm",
  "children": [ { "type": "button", "id": "k7", "text": "7" }, { "type": "button", "id": "k8", "text": "8" },
                { "type": "button", "id": "k9", "text": "9" }, { "type": "button", "id": "kd", "text": "/" },
                { "type": "button", "id": "k0", "text": "0", "span": 2 }, { "type": "button", "id": "ke", "text": "=", "span": 2 } ] }
```

- **Columns divide the content box evenly after the `gap`** — the arithmetic
  `fill` does and `%` cannot.
- **`columns` is honoured on a `row` only.** `rows` is deliberately absent;
  `wrap` on a `col` still does down-then-across.
- **`columns` and `wrap` on one node is refused** by `lumilangcheck` and in the
  report: `columns` *is* the wrap point.
- **`columns` is patchable in `when`**: four on compact, eight on wide.
- **A child fills its cell** unless it states a size on that axis; one that
  does sits in the cell, centred, `justify` horizontal and `align` vertical.
  `justify: "space-between"` is refused (the columns are already even).
- **Row heights follow `height`.** A definite height (`fill`, `%`, mm, px, or
  cross-axis stretch) gives **equal rows** after the gaps; a hugging grid has
  rows as tall as their tallest child. So has a grid stretched by a parent
  that hugs: its height is its content's. **A scrolling grid takes content rows
  whatever its `height` says**: equal rows would leave nothing to scroll to.
  A row never grows to rescue a too-tall cell: equal rows clip; content rows
  grow and the nearest definite-height ancestor clips.
- **`min-width` / `min-height` on a stretched child do nothing**: the cell
  sets the rectangle outright. State a size on the child, or a smaller count
  in `when`. A grid fails by a cell that **shrinks**, which `uicheck` reports
  as a rule 1 finding; a wrapping row fails by **re-wrapping**, which nothing
  can see. Prefer the mistake a checker can catch.
- **`"span": 2` on a child**, columns only. **A child whose span does not fit
  what is left of the line starts the next line, and the tail it left stays
  empty** (`lumilangcheck` warns). An unsized `spacer` is an empty cell.
- A `%` size on a grid child is of the **grid's** content box, not the cell —
  write `fill`; `lumilangcheck` warns. On a round panel the inscribed-square
  inset belongs on the grid or an ancestor, as for a row (`TOUCH.md` rule 13).
- **At most 12 columns** (a thirteenth on the widest target panel is 4.6 mm
  before any gap against a 6.5 mm floor) and **at most 16 rows** (sixteen on
  the shortest panel are 11 px against a 46 px target), in `lumilang.c` and
  `lumilangcheck.js`, from `TOUCH.md` rule 1. The checker refuses past either; a
  renderer meeting one falls back to the flow and says so in the report and
  the tree dump.

### Size a node

The **main axis** is the way the parent flows: across a `row`, down a `col`.
The **cross axis** is the other one. **Axes swap when a size class flips a
row into a column**, which is why these words are about the flow and not
about width or height.

| `width` / `height` | Along the main axis | Across it | In a `box`, or as root |
|---|---|---|---|
| none | hugs (an unsized `spacer` grows) | a container stretches, anything else hugs | hugs |
| `"fill"` | takes a share of what is left (`grow`, default 1) | stretches | the whole content box |
| `"hug"` | exactly its content | exactly its content, never stretches | exactly its content |
| `"7mm"`, `46` | that length | that length | that length |
| `"50%"` | a share of the parent's content box: above 0, at most 100, up to two decimals (`"1.5%"`), rounded to a pixel | the same | the same |

A grid cell has its own rule, above. The root's parent is the screen, so a
root without `"width": "fill", "height": "fill"` hugs, and a child that
stretches across it takes its own content, as below; a layer's root alike.

```json
{ "type": "row", "id": "shares", "width": "fill", "height": "7mm", "gap": "1mm", "children": [
  { "type": "box", "id": "fixed", "width": "9mm" },
  { "type": "box", "id": "one", "width": "fill" },
  { "type": "box", "id": "three", "width": "fill", "grow": 3 } ] }
```

- **Main axis: `fill` shares with siblings** (flex-grow, not 100% — read as
  100%, the first child pushes its siblings off the panel). What is shared
  is the content box less fixed children, gaps and margins. `grow` above 0 on
  any node does the same and **replaces a stated size along the main axis**;
  `"grow": 0` on a `fill` hugs. On the cross axis, or in a `box`, `grow` does nothing.
- **Cross axis: containers stretch, leaves hug** (hug everywhere collapses a
  column into a thin strip). A stretch stops at the node's own margin. Into a
  parent that hugs that axis, a stretch takes its siblings' size and never
  less than its own content, as CSS's `stretch` does: never zero, never cut
  to a narrower sibling. A parent with a stated length does not hug, `grow`
  or not, and a `max-width`, a scroll or a bound `%` at 100% stretches the
  same way, built or patched.
- **`min-width` / `min-height` / `max-width` / `max-height` bound the result**,
  a length or a whole percent of the parent's content box, and a share they cut goes to the siblings; `min` wins over `max`.
  `{"height": "fill", "min-height": "7mm"}` is "share the space, never
  smaller than a finger", which neither `fill` nor a fixed size says alone
  (`TOUCH.md` rule 1).
- **Some nodes have nothing to hug.** An empty container, and a `bar`,
  `slider`, `arc` or `scale` with no `width` are 0 wide; give them a size. A
  `bar` and a `slider` default to 14 px high, a `toggle` to 52 by 28 px, a
  `line` and a `polygon` to 24 px square, an `input` to 40 by 9 mm.

**`grow`/`fill` divides a container's own size; it never gives the container
one.** A row or column that states no `width`/`height` hugs its own main axis,
same-orientation nesting included: a `row` with no `width` inside another
`row` is not stretched (stretch is the cross-axis default) and any `fill`
child in it gets a share of nothing. State the *container's* own axis (`fill`,
a percent or a length) first. `lumilangcheck` warns when a container's `grow`-ing
child can only ever get a share of nothing (UI-7).

**Percent is of the content box; gaps are added after it.** Two `50%`
children plus any `gap` overflow the row and the second is cut off silently.
Write shares as `fill` (`grow` for unequal ones); percent is for a part that
must stay a part — a `30%` caption beside a `fill` slider. Thirds written as
`33.33%` round per child, so they may land a pixel over. `lumilangcheck` warns
when siblings' percentages plus a gap exceed the box.

**Nothing shrinks.** A `label` with no size keeps its whole text and pushes
its siblings out of the row; with `"width": "fill"` it takes what is left and
ends in an ellipsis. Text that must not move a neighbour takes `fill` or a
length, a bound number its `reserve`.

### Put space between things

| To | Write | On | Takes |
|---|---|---|---|
| space every neighbour evenly | `gap` | the parent `row`, `col` or grid | one length, both axes |
| inset all children from the edge | `padding` | the parent | one length, all sides |
| give one child more room on one side | `margin`, `margin-left` ... | the child, in a `row`, `col` or grid | one length; a named side beats `margin` |
| push what follows to the far end | `{"type": "spacer"}` | a child of a `row` or `col` | no size: it grows |
| keep a fixed hole, or an empty grid cell | a sized `spacer` | a child | any size |

```json
{ "type": "row", "id": "spacing", "width": "fill", "height": "12mm", "padding": "2mm", "gap": "1mm", "align": "center", "children": [
  { "type": "button", "id": "back", "text": "<", "width": "9mm", "height": "7mm" },
  { "type": "label", "id": "name", "text": "Kitchen", "margin-left": "3mm" },
  { "type": "spacer", "id": "push" },
  { "type": "toggle", "id": "power", "value": 1 } ] }
```

![The row above at 320x240, 167 dpi: padding green, gaps purple, margin orange, spacer blue.](layout-spacing.png)

- **A `gap` not written is not 0.** A `row`, `col` or grid without one takes
  the panel's default, 8 px on the bench; write `"gap": 0` to touch. `padding`
  defaults to 0.
- **`margin` adds to `gap` on that side and does not replace a `spacer`.** It
  is room beside one box and never collapses: a child's `margin-right`, the
  `gap` and the next child's `margin-left` add up. It counts in a hugging
  parent's size and at the end of a scroll, and it is kept at the parent's
  edge, inside the `padding`.
- **Only a row, col or grid keeps a margin**; in a `box`, a `button`, an `arc`
  or on the root `lumilangcheck` refuses it and the panel ignores it. **Along
  the main axis of a child that grows it is refused** the same way, since the
  share leaves no room: put it on a neighbour. Across the flow it is kept.
- A margin takes no press and the touch-gap check counts it as room between
  targets; a target under 6.5 mm still has its 6.5 mm grab area, which may reach
  into it (`TOUCH.md`). It does not turn with the axes (`when` patches it),
  and a list measures its items with it (§6). A class or `style` may carry it.
- **`spacer` is a `box` that defaults to growing.** With no size along its
  flow it takes a share (always `grow` 1, and `max-width` or `max-height`
  caps it); with a size there it does not grow and keeps its margin along the
  flow. Its other axis is 1 px unless stated. It holds no children and never
  scrolls. Two unsized spacers centre what is between them.
- There is one `padding` for all sides. For one side, use a child's `margin`.

### Align children

`justify` works along the main axis and takes `start` (default), `center`,
`end` and `space-between`. `align` works across it and takes `start`, `center`
and `end`. Both are written on the parent. A `box` places its children by `at`
and takes neither, nor `gap` or `wrap` (FMT-24); `text-align` moves text inside
a label's own box, so a label that hugs has none to move in.

**`align` aligns the whole block, not only the items in it** — CSS
`align-items` and `align-content` moving together. `"align": "center"` on a
`col` centres narrow children on the panel; on a wrapping `row` it also
centres the block of lines in the height. A document cannot ask for centred
items in a start-pinned block; put the block in its own `box`.

**With no `align`, items are centred in their track and the track is at the
start.** The track is as thick as its thickest child, stretched ones included.
In a `col` of leaves, the narrow ones centre against the widest and the block
sits at the left; in a `row` of definite height, children sit at the top.
Write `"align": "center"` for the middle of the parent, `"align": "start"` for
a flush edge. `align` cannot move a child that stretches: a `row` in a `col`
is as wide as the `col`, so right-align its contents with its own `justify`.

```json
{ "type": "row", "id": "reading", "width": "fill", "height": "9mm", "gap": "1mm", "padding": "1mm", "align": "center",
  "children": [
    { "type": "label", "id": "what", "text": "Temperature" },
    { "type": "spacer", "id": "between" },
    { "type": "label", "id": "temp", "text": "{temp_txt}" }
  ] }
```

That row is correct at any width. Space is only distributed when there is
some: past the end of the box, `center` overflows both ways and `end` and
`space-between` start at the start edge; beside a `fill` child `justify` has
nothing to move; `space-between` with one child is `start`.

### Place by position: `at`

Children of a `row`, `col` or grid flow by order, and `margin` adds room
between a child and its neighbour or the parent's edge. In a `box`, `at` puts
the child's centre at that point of the box's content, in percent: `[x, y]`
counts from the box's top-left corner, `{radius, angle}` from its centre,
where radius 50 is the edge and angle is degrees from three o'clock,
clockwise. An `at` child is out of flow, takes no space and is clipped to its
box, and its size is as in a `box` above, so a `box` that holds only `at`
children needs its own size; `at` is refused on a child of a `row`, `col` or `button`. A bare number is 0 to 100,
never pixels, never a string; one outside it (a radius outside 0 to 50) is
refused by `lumilangcheck`, and a panel that is sent one holds it at the edge.
The forms, `expr` and state: §5, Coordinates.

| Where | A child sits | Origin and unit |
|---|---|---|
| `row`, `col`, grid | by order; `margin` adds room beside it | lengths |
| `box`, `at: [x, y]` | its centre at the point | the box's top-left corner; 0 to 100 of the content |
| `box`, `at: {radius, angle}` | its centre at the point | the box's centre; radius 0 to 50, 50 the edge; degrees from three o'clock, clockwise |
| `shapes` group, a child's `at` | its centre at the point, default `[50, 50]` | as in a `box`, of the group |
| `line`, `polygon`, `points` | each vertex at its point | as `at`, of the shape's own box |
| `layers`, `anchor` | the sheet at that place on the display | `top`, `bottom`, `center`, `fill`; no coordinates |

```json
{ "type": "box", "id": "scene", "width": "fill", "height": "30mm", "children": [
  { "type": "label", "id": "room", "text": "Attic", "at": [50, 12] },
  { "type": "button", "id": "lamp", "text": "o", "width": "9mm", "height": "9mm", "at": [25, 60] } ] }
```

### Scroll

**Nothing scrolls unless it says so.** A container is pinned. `"scroll": "y"`
(or `"x"`, `"both"`) on a `row`, `col` or `box` opts that node in; it needs an
`id` so its position survives a re-render.

```json
{ "type": "col", "id": "rooms", "width": "fill", "height": "22mm", "gap": "1mm", "scroll": "y", "children": [
  { "type": "row", "id": "r1", "height": "9mm" }, { "type": "row", "id": "r2", "height": "9mm" },
  { "type": "row", "id": "r3", "height": "9mm" } ] }
```

- **The viewport needs a size on the scrolled axis.** A node that hugs there
  grows to its content, is cut off by its parent and never scrolls.
- **The scrollbar's lane is 2.5 mm**, added to the right padding for `y` and
  the bottom for `x`, whether or not the content overflows.
- Children keep their sizes; a `fill` child shares the viewport, not the
  content. A trailing margin counts towards the end of the scroll.
- The content runs as far as the children and their margins on each axis the
  node scrolls; `both` scrolls each, a drag moving the one it leans along. An
  `at` child stays where it is placed, adds no room and is no snap page.

Guaranteed for a scrolling node: a visible scrollbar sized in mm, by default no
momentum and no elastic overscroll (§9: a view still moving after the finger
has gone has no state to render from; **`"overscroll": "bounce"`** opts in:
past an end the content follows a quarter of the finger's travel and returns
on the lift, and a flick coasts; `"clamp"` is the default; a `scroll-snap`
node ignores it; an image built without the option clamps every node),
no chaining to a parent, and a drag-versus-tap
threshold of 2 mm rather than LVGL's fixed 10 pixels. `TOUCH.md` rule 20 is
the design side. **`"scroll-snap": "child"`** aligns the child nearest the
container's start to it when the finger lifts, immediately; one swipe moves at
most one page, however fast; the dump reports `scroll-snap` per widget.

**Pull to refresh (`UI-207`).** A scrolling node that does not snap may state
`"on": {"pull": <action>}`: it bounces as `overscroll: bounce` does, a drag
towards its start takes it even when its content fits, from a button in it too (past the 2 mm
slop the press is the list's: the button stops looking pressed and never taps), and a lift with the
content more than 5 mm past its start (an eighth of the view if that is less;
about 20 mm of finger) runs the action once, as a tap's: its `set` written, its
`emit` reported. Short of that, or while the node's flag **`refreshing`** is
true, the lift runs nothing, so a pull during the server's refresh never
stacks. The document draws its own spinner from the key the `set` wrote, and the
server clears it when the refresh ends. An image built without the scroll option
never pulls. `lumilang/examples/button-events/` shows it on a list of buttons.

**`"cache": true`** on a `box`, `row`, `col` or `shapes` group asks the panel to
draw it and its subtree once into a copy in PSRAM and blit that copy, so a still
backdrop under a scrolling list costs a copy, not a redraw. A change inside it
redraws the copy once the change rests; a `shapes` group reading `g.uptime` keeps
the shapes under its first moving one. Best effort: the copy is RGB565, 2 bytes
a pixel of the surface, taken only above a 1 MB PSRAM reserve and over an
opaque surface or one plain colour; otherwise the surface draws directly and
the panel logs why once (F114, F115). Pixels are the same either way. @req UI-94

### Layout resolution order

How one axis of a child resolves, in order:

1. Classes and `when` apply (§5). `hidden` leaves the flow; so does `at`.
2. A child that grows along the main axis waits for step 5.
3. A length is itself; `hug` measures the content; a `%` is its share of the
   parent's content box, or waits for step 6 if the parent hugs.
4. No size: stretch to the parent less the child's margin, the cell in a grid,
   else the content. `min-*` and `max-*` then bound the result.
5. A parent with a size divides what is left among the children that grow. A
   parent that hugs is measured from its children, gaps, margins and padding,
   and children that grow get nothing.
6. Shares of a parent that hugs resolve, below.
7. `justify` and `align` place the line. What runs past the box is cut off.

A `%` asks for a share of its parent; a parent that hugs asks its children.
When both happen on one axis the parent is resolved first: it is measured
without its `%` children (they and their gaps count as nothing), that size is
fixed, and then each `%` child takes its share of it. Nothing flows back, so
a layout can never ask for itself; a patch that resizes anything in such a
parent (a text that grows, at any depth) resolves it again the same way. Two `"50%"` boxes alone in a hugging
`col` are 0 px high; beside a 100 px sibling they are 50 px each (and
overflow the col, which stays 100 px). A parent hugs an axis whenever its size there is its content's: a `min-*` or `max-*` only bounds the size it is measured at. A grid stretches nothing, so in a grid that hugs a `100%` is a share like any `%`, whatever its `span`. A bound `%` (`"{60%}"`) is
such a share too, at every value a patch gives it, built before its name had one or not (its `min` until then). A `col` or `row` that `align`s `center` or `end` and is stretched by its parent takes a `100%` child across it as a share too (sized from the start, then set back): placed by the
size it had a pass ago, a centred pair settles taller than the sibling that stretches it and an end-aligned one grows without end. In a wrapping row or col
that hugs, a `%` child - `"fill"` across its lines among them - is its own
content instead: its lines are what the parent is measured by. A wrapping row stretched across a parent that hugs is as
tall as all its lines; none is cut. lumilangcheck warns on a `%` child of a hugging
parent; the panel resolves it this way and counts it (`SEC-22`).

## 4. Size classes

For a round 240×240 that needs a genuinely different arrangement from a wide
dashboard, any node may carry `when` — a patch applied if the device is in
that class.

```json
{ "type": "row", "gap": "2mm",
  "when": {
    "compact": { "type": "col", "gap": "0.5mm" },
    "round":   { "hidden": true }
  } }
```

The device computes its class from its geometry and declares it in its
announce (`display.classes`, `DEV-25`), so the server knows which patches apply:

| Class | When |
|---|---|
| `round` | The panel is not rectangular |
| `compact` | The short side is under 42 mm — fewer than six 7 mm squares |
| `regular` | The short side is 42–100 mm |
| `wide` | The long side is over 100 mm |
| `portrait`, `landscape` | Orientation |

**Boundaries are millimetres, not pixels.** In pixels, `compact` covered both
rectangular boards here (2.4" and 3.5", 33% apart on the measured axis), so a
`regular` patch was dead on everything but the 7", and the 1.43" round
AMOLED — room for three and a half targets — was `regular`.

Classes are additive (a 240×240 round panel is `round` **and** `compact`);
patches apply in the order listed, later wins. The structure stays one tree;
only properties vary, which keeps review and validation mechanical.

## 5. Styles and tokens

```json
"classes": { "card": { "background-color": "surface-2", "border-radius": "1.5mm", "padding": "1mm" } }
```

referenced as `"class": "card"` or `"class": ["card", "raised"]`, later wins.

A reference may be **conditional on state**, in the comparison form a
`hidden` binding uses (§6):

```json
"class": ["row", "{on == 1 ? 'lit' : 'dim'}"]
```

The value names the class. Evaluated at render; a state update re-evaluates.
`i` and `total` read the enclosing `repeat`: `"{level > i ? 'lit' : 'dim'}"`.

A node may carry one **nameless class** of its own, `style`, taking exactly a
class's keys, its own `when` included:

```json
{ "type": "box", "class": "card", "style": { "background-color": "surface-3", "border-radius": "2mm" } }
```

It applies after every class the node's `class` names, including one a `when` patch swaps in,
so it beats them; a `when` patch cannot set `style` itself. @req UI-52

**Keys are kebab-case, and paint may be written on the node.** Every word the language defines is kebab-case, keys
(`background-color`, `text-align`, `margin-left`, `scale-mode`) and closed values alike (`surface-2`, `on-accent`,
`space-between`, `to-right`, `ease-in-out`, `tap-outside`); the panel reads exactly that. Names the author chooses (state
keys, parameters, classes, components, ids) and free text are never renamed. `lumilangcheck --fix` corrects snake_case and
camelCase. `lumilangcheck` reads a key no kind takes itself (`background-color`, `color`, `border-radius`, `font`, `arc-color` ...)
written on a node, or in one of its `when` patches, as that node's `style`, and `lumilangcheck --emit` prints the document
that way; the panel itself reads only `style`. A key a kind takes itself (`width`, `gap`, `padding`, `text-align`, `tint` on
an image, `from` on a scale) is written on the node as always, and `from` and `to` on an arc are paint. Said on the node
and in its `style` both, a key is refused. @req FMT-25

**A colour may be computed.** Every paint colour of a class or a `style` (`background-color`, `gradient-via`, `gradient-to`,
`border-color`, `color`, `fill-color`, `stroke-color`, `arc-color` ...) takes a value (§6), and what wears the class is painted
again when the value moves: a box, a text, a control, a shape, a label in a group, a scene's face and its shadow.

```json
"sky":  { "background-color": "{ramp(hour, 4, #081021, 6, #e8a05a, 12, #6fb4e8)}" },
"wall": { "fill-color": "{mix(#fff0df, #23375b, night)}" }
```

A group's class may read the group's `binding` names; a component's own class reads the component's parameters, each instance
its own. A colour a `while` look moves to, and a scene's `camera.ramps`, stay fixed colours. @req FMT-29

### A class carries shape as well as look

Besides paint, a style entry may carry the **layout subset** of a `when`
patch (§4):

```
width  height  min-width  min-height  max-width  max-height  grow  span
gap  align  justify  wrap  columns
max-lines  text-align  text-overflow  reserve  scroll  scroll-snap
```

and its own `when`, so a class carries its own breakpoints:

```json
"classes": {
  "key": { "background-color": "surface-1", "color": "fg", "font": "body",
           "width": "14mm", "height": "7mm", "min-width": "7mm", "min-height": "7mm",
           "when": { "regular": { "width": "12mm" }, "wide": { "width": "18mm" } } }
}
```

A `when` inside a class takes the class's keys minus `when`; paint may vary
by size class too. Five `when`-patch keys are **not** admitted in a class:

| | why not |
|---|---|
| `type` | what a node *is* is the document's structure, not its appearance. The widget budget (§8) counts the structure without resolving classes, so a class that could change `type` would make a document's cost unknowable from the document. |
| `hidden` | the same: whether a node exists at all. |
| `class` | a class referencing a class is a graph, and this is a list. |
| `at` | a node's own place in its box. |
| `padding`, `margin` and its sides | already style keys. |

The reference is unchanged: `"class"` takes a name, a list or a condition; a
`when` patch may still swap a class with `class`.

### Which value wins

A property may be written in four places. Stated here rather than read out
of a renderer, because a cascade read out of one differs between them.

1. the node's own `when` patch, for the most specific active size class
2. the node's own property
3. the `when` patch of a class the node references, for the most specific
   active size class
4. that class's own property

Levels 3 and 4 are read **per class, from the last name in the `class` list to
the first**, a node's `style` counting as a name after the last: each class
answers with its patch if it has one, else its own value; the first class that
answers is the answer.

- **A node beats every class it references** — otherwise a class could not
  be opted out of one key at a time.
- **A later class beats an earlier one, `when` or not.** `["card",
  "raised"]` already means *raised wins*; a `when` refines the declaration it
  sits in, not the ones beside it. The alternative — every patch outranking
  every base — would make appending a class insufficient to override, and the
  winner depend on whether the loser wrote under a breakpoint. CSS reached the
  same answer: a media query does not change specificity.
- **Size classes stay additive, later wins** (§4), at all four levels; within
  one declaration the most specific active class's patch is read.

### An arc is styled by a class, like everything else

An arc is a ring in two halves — swept by `value` and not — and until UI-26
a document could reach neither. Seven class keys (paint is class):

| key | means |
|---|---|
| `arc-color` | the **lit** stroke, the part `value` has swept. Default `accent`. |
| `track-color` | the **unlit** stroke, the rest of the sweep. Default `surface-3`. Not the same thing as `background-color`, which fills the widget's box *behind* the ring. |
| `arc-width` | the weight of both strokes, pixels or millimetres. Default is the device's. |
| `from`, `to` | where the sweep starts and ends, in degrees clockwise from three o'clock. Default 135 and 45 — the 270° gauge with the gap at the bottom. |
| `arc-knob` | whether the dot at the leading end is drawn. Default `true`. |
| `arc-mode` | `normal` (default), `reverse`, `symmetrical`. |

**`from` equal to `to` is the full circle**, starting there (two
angles cannot otherwise say "all of it"). `to` below `from` wraps
past 360, so `315`/`45` is the 90° across the top. Writing one of the pair
leaves the other at the device default; `lumilangcheck` warns.

```json
"classes": {
  "halo": { "arc-color": "accent", "track-color": "accent-container",
            "arc-width": "1.5mm", "from": 270, "to": 270,
            "arc-knob": false }
}
```

**An arc may carry children, centred on it** — its content box is a disc, so
concentric is the only placement that means anything:

```json
{ "type": "arc", "class": "hours", "value": 7,
  "children": [ { "type": "arc", "class": "minutes", "width": "80%", "height": "80%" } ] }
```

An arc is *not* a container: no cross-axis stretch, no scroll, and `each`
stays a container's.

The device draws an arc itself, one widget however it is styled: each stroke is a ring sector with round ends, and a finger on the ring turns it as a `drag` angle part with `gesture: circle` does.

### A scale is a group of repeats written from its parameters

A `scale` draws a tick ring or a graduated bar as one object holding one
`shapes` group (above) it writes for itself from its parameters, its box
and its look: its minor ticks one `repeat`, its major ticks another, its
numbers a third, so a 6-tick and a 121-tick scale cost the same one object
and the same few records. It is written again when its box or its look moves.
A dial's tick is round at its free end, as a `shapes` repeat of lines draws
one, starts inside its ring and meets the ring's outer edge on the ring's
own centre and angle; a bar's ticks and line are square-ended. Its numbers
sit where LVGL's `lv_scale` put them, and the device no longer links
`lv_scale`. `scale` carries no needle of its own: a hand is a separate
`line.needle` node (below) composed beside it, sharing the scale's own box
centre, the same primitive every other hand in the format uses. @req UI-31

The panel reads none of `scale`, `ticks` and `needle`: a sender writes them out
as `std` instances before it sends the document, as it inlines a `use`
(`lumilanglib resolve`). Sent as written, a `scale` is an unknown type's
placeholder, `ticks` and `needle` draw nothing, and the render report counts each.

| property | means |
|---|---|
| `scale-mode` | `round-inner`, `round-outer` (a dial), or `horizontal-top`, `horizontal-bottom`, `vertical-left`, `vertical-right` (a graduated bar). Default `round-inner`. |
| `scale-labels` | draw an auto-numbered label at every major tick. The default is `true`; a round dial usually wants `false`, a linear gauge usually wants the default left alone. |
| `min`, `max` | the range every tick is measured against, and the numbers' own: any numbers, written with the fewest decimals (at most four) that write each major number exactly, else with two figures to the step between them (`0..1` in six ticks reads 0.0 0.2 ... 1.0, `0..100` in six reads 0 20 ... 100). Default 0, 100. |
| `scale-ticks` | total tick count. Default 6. |
| `scale-major-every` | every Nth tick draws major. `scale-ticks: 61, scale-major-every: 5` is a clock's hour-and-5-minute marks in one pair. Default 1. |
| `from`, `to` | where a round scale's ticks start and end, degrees clockwise from three o'clock, as on an arc: equal is the full circle. Read on `round-inner`/`round-outer` only. Default 270 for both (a full dial starting at twelve o'clock). |

```json
{ "type": "scale", "class": "dial",
  "scale-mode": "round-inner", "min": 0, "max": 60,
  "scale-ticks": 61, "scale-major-every": 5 }
```

The ring and every tick share one paint class key each — `scale-color`,
`scale-width`, `scale-tick-length` — because a scale has no lit/unlit split the way
an arc's swept value does.

### Coordinates

A position inside a box is written one of two ways. They are
interchangeable wherever a position is taken and mix freely in one list
(`UI-50`):

| form | origin | units | 0 and direction |
|---|---|---|---|
| `[x, y]` or `{"x": x, "y": y}` | the box's top-left corner | 0–100 of the box's width and height | x right, y down |
| `{"radius": r, "angle": a}` | the centre of the box | `r` in the same 0–100 units, 50 reaching the edge; `a` in degrees | 0° at three o'clock, clockwise — where a scale's `from` and a `needle` put it |

So `{"radius": 40, "angle": 90}` is `[50, 90]`. The box is the one the
position is given in — a shape's `points` use the shape's own, a widget's
`at` its parent box — and a box that is not square stretches both forms
with it: a polar ring there is an ellipse. A coordinate may be a decimal,
`[13.5, 40.25]`, two places at most (`lumilangcheck` refuses a third): the panel
keeps 1/640 of a percent and rounds to a pixel only when it lays the box out,
so `13.5` draws apart from `13` and `14`. Any coordinate may be
a value string; a constant one (`"{45.52}"`) draws as `45.52` but is compiled as a value, so write the number.
In `at` a number is already percent of the box, so a `%` or `mm` on one in an `expr` (`i * 30%`) is refused
by `lumilangcheck`; a panel that is sent one anyway reads that coordinate as 0, counts it and logs it. A `points`
expression takes both units.

`at`, on any widget inside a `box`, puts the widget's centre at a position
of that box's content, always upright (`UI-51`). The box may take any size;
`at` on a child of a row, col or button is refused. An `at` child is out of flow: it
never changes its box's size, so a box that hugs and holds only `at`
children is as small as its padding and they all sit at its centre,
clipped to it like any box's children (`lumilangcheck` warns). A coordinate
that comes out outside its range, written or computed, is held at the edge:
the child's centre sits on the box's edge and half of it shows; `lumilangcheck`
refuses a written one. A coordinate may read state, as a `$` key or an `expr` over state keys and a `repeat`'s
`i`/`total`, each with its own `ease` (§9); a state change places the
widget again without a rebuild (`UI-55`):

```json
{ "type": "box", "width": "60%", "height": "80%", "children": [
  { "type": "repeat", "count": 12, "children": [
    { "type": "label", "text": "·", "at": { "radius": 45, "angle": "{i*30 + spin}" } } ] } ] }
```

`rotate`, on a `line`, a `polygon` or a `path`, turns every point clockwise about the
centre of the shape's box, in degrees: a number, computed once at build; a
`$` binding; or an `expr` under a bound `height`'s rules (§6, `i`/`total` under
a `repeat`). Either binding may carry its own `ease` (§9). The turn is in
pixels, so a turned shape keeps its proportions in any box, and a corner
turned past the box still draws.

### A line's shape is the node's, its stroke is the class's

`line` follows arc's own split: **the shape is a node property, the paint is
a class's.** `points` is a node's own vertices, because — unlike an arc's
`from`/`to`, which several nodes commonly share as one reusable
gauge look — a line's shape is normally unique to that line (one tick mark,
one gridline segment) and gains nothing from being named in a shared class.
Two class keys carry the stroke, the same shape `arc-width`/`arc-color` do:

| key | means |
|---|---|
| `stroke-color` | the stroke's colour. Default `outline`. |
| `stroke-width` | the stroke weight, pixels or millimetres. Default 2px. |
| `fill-color` | a polygon's fill. Default `outline`. A line never fills, and `lumilangcheck` warns when this reaches one. |
| `route-gap` | the clearance between connectors painted side by side (ports on one side, lanes in one channel), edge to edge; set on the container that hosts the routes and inherited by everything inside it. Default 1 mm. |

A class's `opacity` (0-100), and an ancestor's, fades everything a line or
polygon paints: stroke, fill, ticks, needle and `flow` dots. A polyline's
segments blend one by one, so where two meet their round caps overlap and
that spot blends twice; a translucent polyline reads best with few, long segments.

```json
{ "type": "line", "class": "tick", "width": "2mm", "height": "6mm",
  "points": [[50, 0], [50, 100]] }
```

**`points` is 2 to 256 positions (Coordinates, above) of the shape's own
box as laid out** once every `repeat` block is expanded — never a device pixel,
so a document still never states where on the *panel* anything is (§3's "no
coordinates" rule holds for a shape's own box exactly as it holds for
everything else's position). A line and a polygon are leaves: they host no
children, so their box takes pixels, millimetres, `fill` or a percentage but
never `hug`. Points, like `needle` and `ticks`, are placed once the box is
laid out and again whenever its size changes. A `repeat` block's `count` is a literal, so a
shape's point count is known before a panel sees it: `lumilangcheck` refuses one past 256, and a panel sent one
anyway draws none of it and logs F239 (its id, its count and 256), never a cut outline.

A `polygon` takes the same `points`, at least three, joins the last back to
the first and fills; it strokes that closed outline only when its class
states `stroke-color` or `stroke-width`:

```json
{ "type": "polygon", "class": "petal", "width": "100%", "height": "100%",
  "points": [{ "radius": 26, "angle": -9.5 }, { "radius": 40, "angle": -10.7 },
             { "radius": 40, "angle": 10.7 }, { "radius": 26, "angle": 9.5 }],
  "rotate": 22.5 }
```

**How a polygon draws, and what it costs animating.** A polygon fills in
one pass, each pixel by the share of it the shape covers, so its edges are
soft at any slant and any number of points. Two polygons of one `shapes`
group that share an edge (the same two points) show no seam along it: the
earlier fills the edge hard and the later blends over it. Inside a box that
clips its children to a rounded corner the same fill is cut by the corner.
A stroke is drawn the same way, as its round-capped outline. A moving polygon redraws what lies around its points.
Sixteen petals eased to a reading every 240 ms (`panel/test/lvglcmp/rate.py`,
host instructions at the board's 33 ms cadence as a share of 160 MHz):
`sunburst`'s 4-point petals from the disc's rim 38.0%, `sunburst-tri`'s
triangles from the centre 54.0%; both 0.15% at rest. The cost follows the
area a shape covers, not its number of points. The docs site's polygons page
(`?page=polygons`) has the guidance.

### A group draws many shapes as one widget

A `shapes` node is one widget. It draws its children itself, in document
order: rectangles, polygons, lines and texts that take no touch and join no layout.
A later child paints over an earlier one, as a box's children do, so a scene
is built back to front: wall and floor, what lies on the floor, then a
translucent overlay (light, shadow, a reflection) on that surface, then what
stands on it, then the foreground. An overlay that cannot sit there is
clipped or split.
A meter's cells cost the pool one object rather than one each (`UI-59`):

```json
{ "type": "shapes", "width": "3mm", "height": "100%",
  "binding": { "level": { "expr": "clamp(floor(fader / 3) + 13, 0, 14)", "ease": "follow" } },
  "children": [ { "type": "repeat", "count": 14, "children": [
    { "type": "box", "class": ["cell", "{level > i ? 'lit' : 'dim'}"],
      "at": { "x": 50, "y": "{100 - (i + 0.5) * 100 / 14}" } } ] } ] }
```

| | |
|---|---|
| Children | `box`, a filled rectangle painted by its class (background, gradient, border, radius, `opacity`), or a light (below); `polygon` and `line` with `points` and `rotate`, filled and stroked at their class's `opacity`; `path`, a filled vector outline that takes `rotate` too (below); `label`, a line of text (below); `repeat` of these, and of repeats one level deep (below). |
| Path | `d` is absolute `M`, `L`, `C` and `Z` commands (pairs after an `M` are lines), its numbers the format's decimals (no exponent, at most nine decimals); `view` `[x, y, width, height]` is the part of `d`'s plane its box shows, default `[0, 0, 100, 100]`, each side stretched to the box's; several contours fill by `fill-rule`, `non-zero` (the default: a hole runs the other way) or `even-odd`, in the class's `fill-color` at its `opacity`, by covered area as a polygon is. The panel cuts each curve at the size it draws, within 1/16 px. At most 255 commands; a malformed `d`, a point over four views from its view or a view of no size draws nothing and is logged (F191). `rotate` turns it as a polygon (Coordinates, above), every curve before it is cut; a path is cut at its box, a turned one at its turned box's bounds. No stroke, no shadow. `lumilang-icons shape <name>` writes an icon as one. |
| Box | `at`, the child's centre in the group (default `[50, 50]`), and `width`/`height` in pixels, millimetres, `%` of the group or `fill`, also from a class, default 100%. Any of them may be a binding. |
| Paint | Only through `class` and `style`, conditions included; `hidden` hides a child. |
| Light | A `box` whose class states `fill-glow` (1-100) draws the node glow's soft light instead of a flat box: at `fill-glow` 100 the ellipse inscribed in its box (below 100 the rest of the opacity fills the whole box, its edge a hard line, so a light states 100), in its `background-color` at its fill opacity (`opacity` over the colour), densest at `fill-glow-at`, dithered, a stipple on two inks. It draws no ramp, border, corner, shadow or hairline (lumilangcheck warns); moved or resized, it repaints whole. The fill's own kernel draws it, so it needs `fill_ramp`, which every board image has, and lumilangcheck refuses it on a panel without. A record keeps it (`fill-glow` in its free byte, `fill-glow-at` in its bits), so each light of a run is one record. A run of 40-60 thin lights is an aurora curtain; one light behind a round control is its glow. A shapes child is never its own cache surface. Cost: about 70 host instructions a pixel of its box over the flat box, every pixel of the box (callgrind, -Os native renderer: a 140 px light 1.38 M, a 20 x 140 px ray at 50 % 0.19 M; an aurora curtain of 56 at 320x240 6.3 M, 2.3 C3 frames at 0.92 x host) (UI-134). |
| Label | A `label` child is one line of text: `text` a string or a value string, its box the text's size, centred on `at`; font, `color` and `opacity` from its class. It takes no size, alignment or overflow, and costs a 16-byte record and its text, not a widget; each instance of a `repeat` is its own record. |
| `binding` | Named values computed once per update and read by name in every expression inside, a `$` or an `expr`, each with its own `ease`. A repeat's own `binding` name wins. An entry may read the group's size as `w` and `h` (px), read again when the group is resized: `"r": "{floor(min(w, h) / 2)}"` is the radius of a dial the group fills. |
| `g.uptime` | Any expression inside may read it, a component parameter's too; the group then updates every frame. |
| Size | At most 1024 shapes once every repeat, nested ones included, is expanded; a shape's storage is sized to the document, not to a fixed table. The schema's `children` cap is the same 1024, and lumilangcheck's count (repeats expanded) is the verdict past it; the device, which draws none of it, logs F102. A group also takes at most 255 repeat entries, one per repeat or, with `as`, one per outer instance of each inner repeat or run of shapes; past them both refuse it alike (F113). |
| Refused | An `id` on a child outside a camera group, `on` or `drag` on a child, controls, rows, a nested group, a group inside an `each`, a repeat three deep (F112: not drawn), a repeat holding one without `as` or with a `binding`, an `ease` under one, and a class on a child that states `while`, `padding` or a layout key other than `width`/`height`. |
| In a repeat | A group may sit inside a `repeat` of boxes (one group per copy, built only while shown), reading that repeat's `binding` names in its own shapes: a `hidden` of `code != 3` hides the group. A repeat or `binding` of the group itself cannot read the outer repeat's names (lumilangcheck refuses it). |

A state change, an ease frame or a frame of `g.uptime` re-reads what moves. A
child whose box or paint changed repaints its old and new area, joined into
at most four areas per group per update: LVGL keeps 32 invalid areas and
redraws the whole screen past them, so a meter never tips it there.

A repeat in a group may name its index with `as`, read in an expression by
that name and its count as `<as>_total`. Inside `points`, `i` and `total` are
the point's own index and count (`UI-43`), so `as` is how a point reads its
instance. These 12 ticks draw what 12 lines written out with `k` = 0..11 draw:

```json
{ "type": "repeat", "count": 12, "as": "k", "children": [
  { "type": "line", "class": "tick", "points": [
    ["{50 + 40 * cos(k * 30)}", "{50 + 40 * sin(k * 30)}"],
    ["{50 + 48 * cos(k * 30)}", "{50 + 48 * sin(k * 30)}"] ] } ] }
```

A repeat in a group may hold repeats, one level deep, which makes a grid. The
outer repeat names its index with `as`; inside, `i` and `total` are the inner
repeat's, which takes no `as`, so its points cannot read the inner index
(#3315). Each level counts 0 to 255:

```json
{ "type": "repeat", "count": 16, "as": "row", "children": [
  { "type": "repeat", "count": 16, "children": [
    { "type": "box", "width": "6%", "height": "6%", "class": "{(row + i) % 2 ? 'lit' : 'dim'}",
      "at": { "x": "{(i + 0.5) * 100 / total}", "y": "{(row + 0.5) * 100 / row_total}" } } ] } ] }
```

`as` is a name no rule binds and no `binding` holds; inside the repeat it
hides a state key of that name. A repeat holding repeats takes no `binding`, and
nothing under it eases: an ease slot is keyed by the inner index alone. A
nested grid holds less heap than flat repeats (32x32 cells: 35,082 B against
39,527), but every state change that re-reads its cells evaluates both
indexes' expressions again (patch +14.8% Ir against +4.2% flat, each against
the grid written out), and lumilangcheck notes that.

### A group with a camera is a 3D scene (`UI-104`)

A `shapes` group with a `camera` holds a scene in world units that the panel
projects, culls, shades and sorts itself, so a document states a house once
and the panel turns it (feature `scene3d`). At `angle` 0, x runs to the right,
y toward the viewer and z up: the back of a room has the smaller y. A point
(x, y, z) lands, in percent of the group from its top-left, at

```
across = at[0] + scale[0] * (x * cos(angle) + y * sin(angle))
down   = at[1] + scale[1] * ((y * cos(angle) - x * sin(angle)) * sin(pitch) - z * cos(pitch))
```

```json
{ "type": "shapes", "width": "100%", "height": "100%",
  "camera": { "angle": "{yaw + 30}", "pitch": 30, "scale": [3, 4], "at": [50, 60],
              "light": [-0.3, 0.55, 0.78], "levels": [0.3, 0.6], "shadow": 0.5 },
  "children": [
    { "type": "cuboid", "id": "walls", "class": "wall", "position": [0, 0, 0], "size": [8, 6, 4], "children": [
      { "type": "face", "class": "door", "on-face": 1, "points": [[-1, 3, 0], [1, 3, 0], [1, 3, 2], [-1, 3, 2]] } ] },
    { "type": "prism", "class": "roof", "position": [0, 0, 0], "size": [8, 6, 4, 6, 0.5] } ] }
```

| | |
|---|---|
| Camera | `angle` (degrees about z: 0 looks straight from the front, 20 to 35 shows the front and the left side), `pitch` (degrees above the ground, 0 to 90, default 30), `scale` (% of the group's width and height one unit spans, 0 to 1000; a group that is not square takes `[s, s * width / height]`), `at` (where the origin lands, % of the group, -1000 to 1000; a bound one outside these is held at the edge and counted), `position` (the whole scene moved by [x, y, z] units: a floor raised); `light` toward the light in the camera's frame (right, toward the viewer, up), `levels` a ramp's thresholds, `ramps` a ramp's own (an entry past -3..3 is held there), `shadow` a cast shadow's length per unit of height; each number a number or a binding, and a new one but the angle lays the scene out once. Orthographic. |
| Solids | `cuboid` [width, depth, height, top width, top depth] at `position`, its bottom centre; `prism`, a gable roof along x [length, depth, eave, ridge, overhang], eave and ridge as heights above its `position`; `extrusion`, a `points` profile of (y, z) pairs along x [length]. Axis-aligned. `open` leaves faces undrawn (a cuboid's 0 back -y, 1 front +y, 2 left -x, 3 right +x, 4 top; its inner sides are never drawn, so an opened cuboid shows what lies behind it, not its inside); `cast` draws only the solid's shadow. A solid's back faces are not drawn; cuboids that meet draw as one solid (a side lying wholly against others is not drawn, an edge they cover in a T is filled hard), and a decal covering its whole face replaces it. |
| Faces and polylines | `face` and `polyline` through world `points`, each coordinate a number or a binding. As a solid's child with `on-face`, drawn just after that face and only while it shows. A polyline may carry `motion: {kind: flow}` (§9), and a `lead`: a line on from its last point to a screen point, % of the group, the one on the side that point projects to ([left, right]), that side written to its `side.set` key (1 left) for a label to read. |
| Boxes | A `box` with `position` is centred on that projected world point (a coordinate may be a binding) at its own pixel size; its child boxes draw right after it, each at its own `position`. |
| Labels | A solid's child `label` with `on-face` and `lie` lies flat in that side (`UI-136`). An upright label in a scene is not drawn: put it after the group, over the scene, its `at` the point the formula above gives. |
| Shade | A class `wall` with classes `wall0`..`wall7` is a ramp: each face blends between them by its normal against the light. Any other class paints flat. |
| Order | Top-level solids, faces and boxes draw back to front by a plane between their world boxes, else by a face's own plane when the other lies wholly on one side, else by centroid depth, and never a pair that two planes put each on the viewer's side (they cannot overlap); a run past 32 is ordered in windows, its items deeper than a window placed against all of it (after every item a plane says each must follow, the ones it must precede moved after it, with every item between that must follow one of them, unless such an item must precede it); two faces in one axis-aligned plane, and polylines and shadows, in document order; children in document order after their parent. |
| Press | A node with `hit-items` (an id or a list) takes a press only where a named solid, face or box (or a face on it) is what shows. |
| Limits | 4096 items, 32,768 corners and 18,432 faces; 16 ramps; 16 points a face; past a limit the panel draws none of the scene (F117) or draws the extra ramps flat (F118), and lumilangcheck refuses the document. |

A turn re-reads the camera alone; a state change re-reads only the items whose
keys moved, and each changed item repaints its old and new area. One group per
floor, each with `hidden` and a bound `position`, shows or raises a floor.

A scene takes expressions as a 2D group does: every number and flag of its camera and children, entry by entry in an
array, and the group's `binding` names (`w` and `h` the group's size; a scene runs no `ease`). `g.uptime` is read again,
every frame, only by what reads it. `type`, `id`, `side`, `lie`, `children` and `motion`'s `kind` and `count` are fixed,
and `motion`'s `value`, the flow value, takes only a state key.
A solid placed by an expression keeps its sides as written: they merge with no neighbour and no decal replaces a face.

### A trend is a line whose points are a value's own recent history

```json
{ "type": "line", "class": "trace", "width": "fill", "grow": 1,
  "trend": { "value": {"$": "shot_ml"}, "count": 16, "min": 0, "max": 60 } }
```

The document names **one** ordinary scalar - the newest reading - and the
device keeps the rest: `count` samples, oldest at the left edge and newest
at the right, `min`..`max` mapped onto the box's full height. A state change
appends one sample and drops the oldest. There is no array binding in this
format and this is the reason there does not need to be one.

A trend never eases. SPEC 9's `history` role is a step, on every display
class: a trace that slid between its old and new shape would be showing a
reading that never happened. A repeated value is still a sample - a flat
stretch means nothing changed, which is information. A reading that is
missing or no number holds the last one.

`count` is 2 to 32, 16 where it is left out; `min` and `max` are 0 and 100
where they are left out, and a reading past them is drawn at the edge. The
history lives with the line: after a restart, or when the document is loaded
again, the trace starts flat at the value of that moment, or in the middle of
the range while there is none.

The property was called `poc-trend`. A panel still reads that name and
lumilangcheck names the new one (section 10); a panel that reads `trend`
announces it in `caps`.

It is the only line shape that states no geometry at all: the points are
recomputed from the box on every paint, never cached.

### A route is a line whose points come from the layout

```json
{ "type": "line", "id": "solar_house", "class": "link",
  "route": { "from": "solar.s", "to": "house.n", "shape": "orthogonal" } }
```

A connector names two elements by `id` and the device routes it - on every
display size, and again whenever an anchor moves, because the anchors'
rectangles are read live before each refresh and the router runs only when
their fingerprint changed. The document states no coordinate: §3's rule
holds for a connector exactly as for a line's own `points`.

The model is adopted, not invented: Graphviz compass ports, ELK's
orthogonal routing and edge spacing, dagre's port ordering, draw.io's
orthogonal edge style, d3-shape's link curve.

- `from`/`to` are an `id`, optionally with a Graphviz compass port -
  `house.n`, `n e s w`. A panel reads only those letters: the tools rewrite
  `top`, `right`, `bottom` and `left` to `n`, `e`, `s` and `w` (`lumilangcheck`
  refuses the words and names the letter), unless the whole end is a node's id.
  Without a port the router picks the side pair with
  the shortest straight distance; ties break in `n e s w` order.
- `shape` is `curve` (default: a cubic leaving each side perpendicular to
  it, at most 16 segments), `orthogonal` (at most two bends; routes whose middle
  segment shares a channel get parallel lanes), or `straight`.
- Several routes meeting one side are spread along it, ordered by where
  their far ends are so they never cross each other at the port; the
  spacing keeps `route-gap` between painted edges, so a thicker stroke - or
  a `flow`'s dots - keeps the same daylight. A side too short for its
  connectors distributes them evenly, touching, and the renderer says so
  (`@@ROUTE` in a dump, `uicheck` grades it).
- The connector is a child of the two elements' nearest common ancestor,
  **listed before them** (it paints under them), and fills that container
  outside its flow - it never takes a cell. `lumilangcheck` refuses an end that
  names no id, a target outside the connector's parent or inside an `each`,
  a connector without an id (routes are ordered by it), and one listed after
  its target; `points` beside `route` wins.
- Routes never move elements and never path-find around unrelated ones;
  crossings are counted by `lumilang/route.py`, never promised away. The router
  is `lumilang/route.py` and `lumilang/engine/theme/lumilang_route.c`, held to one
  output by `lumilang/test_route.py`; the numbers are `lumilang-tools/packages/lumilangcheck/route.json`.

`motion: {"kind": "flow"}` composes unchanged: the dots follow the routed
path.

### A needle is a bound value, not written points

A gauge needle or a clock hand states `needle` instead of `points` — the
far end is *computed* from a value, the same shape LVGL's own
`lv_scale_set_line_needle_value()` computes: a pivot at the node's own box
centre, a `length` (in the radius units of a position: 50 reaches the edge of the box's shorter side), and the value
mapped onto `from`..`to` (degrees clockwise from three o'clock, arc's own
convention).

```json
{ "type": "line", "width": 100, "height": 100,
  "needle": { "value": { "$": "heading", "min": 0, "max": 359 },
              "length": 40, "from": 0, "to": 360 } }
```

`value` is the same binding shape arc's/bar's own `value` already is
(a number, or a `$` reference with its `min` and `max`); a bound needle **sweeps
continuously** between values (retarget, never a second concurrent sweep on the
same line). A `line` states `points`, `needle` or `ticks` — never more than
one; `lumilangcheck` refuses a document that states more.

### A dial is a ring of computed segments

`ticks` is a `line`'s third shape: a ring of `count` **independent** radial
segments — unlike `points`, which is one connected polyline, consecutive
marks are never joined into a zigzag — evenly spaced across `from`..`to`
(arc's own wraparound convention: equal values are the full circle
starting there) and each drawn `inner` to `outer` (radius units, 50 at the edge of the
box's shorter side, `needle`'s own `length` convention).

```json
{ "type": "line", "id": "dial", "width": 200, "height": 200,
  "ticks": { "count": 12, "from": 270, "to": 270, "inner": 35, "outer": 46 } }
```

A dial and its hand share one pivot with no anchor mechanism of their
own: both are sized to the same `box` (§2's "no layout of its own"
container - it does not flow its children the way a `row`/`col` does), so
each one's own centre — always its own resolved box's centre — is already
the same point.

```json
{ "type": "line", "id": "hand", "width": 200, "height": 200,
  "needle": { "value": { "$": "second", "min": 0, "max": 59 },
              "length": 27.5, "from": 270, "to": 270 } }
```

`lumilang/components.py`'s `dial()`/`hand()` build both of these; UI-32's
`lumilang/examples/clock-face/` is the worked example.

### A fill may run between two colours

`background-color` fills a box with one colour. `gradient-to` gives it a second, and the fill
becomes a ramp between them:

```json
"classes": { "shot": { "gradient-to": "heat", "gradient-direction": "to-right" } }
```

| key | means |
|---|---|
| `gradient-to` | the **far** stop. The near stop is the fill's own colour: `background-color` on a box, and the device's `accent` on a `bar` or `slider`, where the fill that carries the value is the indicator rather than the box behind it. |
| `gradient-direction` | `to-right` across the fill (the default) or `to-bottom` down it. |

Two stops and one axis is what this key states (a longer or non-linear ramp is stated with the keys below). LumiLang's own
paint kernel draws it, undithered; the panel's LVGL carries no gradient drawer (`LUMILANG_LV_NO_GRADIENT`). An image built
with `PANEL_FILL` 0 has no kernel, and draws it flat in the near colour, named in the report.

`gradient-direction` without `gradient-to` names an axis for a ramp with no far end, and
`gradient-to` without `background-color` on anything but a `bar` or `slider` is a ramp with one
end; `lumilangcheck` warns about both.

**A 1-bit class collapses it, and says so.** `mono` has no value between its
two inks, so the fill is drawn flat and the drop is named in the report, the
way section 10 names every other one. `grey` and `palette` keep the ramp:
both have levels to spend, and the ordered dither that spends them is the
display class's own.

**Text over a ramp is graded against the ramp.** `uicheck` reads the ground at
both ends of each node's own extent, not at one end, and reports the worse —
and separately reports a ramp that passes *through* the text's own luminance,
where the contrast reaches zero however well the two ends grade.

### A fill may be painted from its place

A node whose class states any key below paints its own box in LumiLang's kernel instead of LVGL's gradient, so a glow, a
sweep, grain, brushed metal or a ring pattern is **one node**, not one node per line. Every pixel is a function of its
place in the node's box and of these keys alone: the same document draws the same pixels whole, in bands, redrawn over a
changed label or on another panel of the same colour depth. A node that states none of them draws as before. On a `bar` or
`slider` such a class paints the box behind the value: its `gradient-to` ramps that box, and the value fill stays flat in `accent`.

| key | means |
|---|---|
| `background-color`, `gradient-to` | the near and far stop, as for a two-stop ramp. With neither far stop nor mark the fill is flat. |
| `gradient-shape` | `linear` (the default, along `gradient-direction`), `radial` (out from the centre, `gradient-to` at the nearer side) or `conic` (one turn clockwise from twelve o'clock). |
| `gradient-via`, `gradient-via-at` | a middle stop at 1-99 % (default 50). |
| `fill-dither` | `false` leaves the 16-bit bands; otherwise a ramp is dithered with a 4x4 ordered matrix. |
| `fill-grain` (0-20), `fill-seed` (0-255) | luminance noise of that many percent, from a hash of the pixel's place and the seed. |
| `fill-pattern` | marks over the fill, in `fill-color` (default `outline`): `lines`, `grid` (lines and the set 90 degrees on), `streaks` (each row, or column at 90 degrees, takes an intensity from a hash of its place: brushed metal), `rings` and `spokes` about the centre, `dots`, `dither` (a halftone). |
| `fill-level` (1-99), `fill-alpha` (1-100) | how much of the fill the marks cover (a line's width, a dot's area, a halftone's density, a streak's depth), and how opaque they are. |
| `fill-pitch` (2-64 px or mm), `fill-angle` (0, 45, 90, 135), `fill-jitter` (0-100 %), `fill-count` (2-128) | the marks' spacing, direction, stray from their even place, and how many rays `spokes` draws. |
| `fill-glow` (0-100, default 0) | a radial soft light: this percentage of the fill's own opacity fades out from the box's centre to its `reach` (half the shorter side) along `(1 - q)^2`, q the squared distance over the reach's square in 1/4096, so it has no cone point and no rim, and it is mixed with the 4x4 ordered dither at the panel pixel, so it has no rings; the box's own edge is never a hard line. On two inks it is the ink where its alpha passes the matrix, a stipple, and it takes no hairline. Independent of `gradient-shape` - a flat fill glows as a soft disc, a ramp glows through its own colours - and of the fill tier: it needs no mark and runs where `fill_ramp` does (an esp32c3's `PANEL_FILL 1`, not only `PANEL_FILL 2`). A glow covers none of its box, so as its own `cache` surface it lies over the one plain colour under it, and over anything else it is drawn directly and named. |
| `fill-blur` (0-100, default 0) | softens `fill-pattern`'s own edge: this percentage of a mark's own period is a linear fade straddling each edge instead of a hard step, for `lines`, `grid`, `rings` and `spokes` (one shared edge function); `streaks` has no edge to soften and `dots`/`dither` keep theirs. Needs `fill-pattern`, so it needs `PANEL_FILL 2` as every pattern does - nothing on an esp32c3. The cheap stand-in for a real per-pixel blur: a procedural kernel with no neighbour-pixel access cannot afford one (`research/arc-glow-options.md` priced a real blur at 10-20x budget and rejected it). |

The fill lies under the node's border and children and takes its `border-radius` and `background-opacity`. Its colours
follow the theme. **A 1-bit panel** has two inks: a ramp is an ordered dither of `background-color` and `gradient-to`,
grain speckles the other ink, a mark is the ink where its alpha passes the matrix, and the middle stop is dropped, named
in the report. `uicheck` grades text over a fill against its near and far stop, not against the marks. **Cost** is per pixel drawn, whatever the number of marks: a ramp, `dither` or a mark is a few dozen
instructions a pixel and `radial`, `conic`, `rings` and `spokes` a few dozen more. A flat fill (one stop, no grain, no
mark) skips the colour kernel and writes its stop. `fill-glow` forces every pixel of the box through the blended path
rather than the flat fast copy a `background-opacity`-free box otherwise takes; on a flat fill it costs about 80 host
instructions a box pixel (callgrind, the -Os native renderer: a 140 px box 1.48 M, where the cone it replaced took 4.09 M)
and a full-board glow 80 at 320x240 6.5 M against 16.8 M. Before the soft-light kernel a 240x240 round box's full
`fill-glow` over a flat colour measured 12.11 M c3 / 10.64 M s3 retired instructions (`-icount`, 4.84 / 4.26 frames at
2.5 M/frame) against 0.34 M / 0.25 M (0.14 / 0.10 frame) flat; not yet measured on QEMU since. A
static `fill-glow` or `fill-blur` costs this once a draw, like any other fill; it is not bindable to state (no `fill-*`
key is, DEC-234) and adds nothing to a steady frame unless something else animates over it. `fill-blur` reuses the
same per-pixel mark loop (no new sweep): +14 % over the same pattern's own cost without it (12.00 M vs 10.48 M s3);
zero cost and zero effect on an esp32c3, which never builds `fill-pattern` at all (`PANEL_FILL 1`). Under a `cache`
surface it is drawn once;
elsewhere it is drawn again for each area LVGL repaints, which is the pixels that changed over it, not the node. A node
that states a fill costs 2 events and 28 bytes more than a plain box. It does not reach a `bar`'s or `slider`'s
indicator, a polygon's fill or a `shapes` group's children, which keep their own.

**What an image draws.** An image is built with `PANEL_FILL` 0 (no fill), 1 (ramps: `linear`, `radial`, `gradient-via`,
`fill-dither`, `fill-grain`) or 2 (also `conic` and every `fill-pattern`); an esp32c3 builds 1, every other chip 2. The
announce's `caps` say so, as `fill_ramp` and `fill-pattern`, and lumilangcheck refuses a class that wants more than the panel's
`features` list. An image that is handed one anyway leaves the kind out, draws the ramp it can, and counts it in the report.
A build at 1 without the fill keys (`LUMILANG_FILL_KEYS` 0, UI-208) draws a plain `gradient-to` ramp alone, announces no
`fill_ramp`, and refuses a class stating a key above as `part:fill-keys`.

### A node may cast a soft shadow or glow

A node whose class states any `shadow-*` key casts a shadow outside its box, drawn by LumiLang's kernel from the node's own
shape and under what the node paints. It is one node, not a stack of offset copies at falling opacity, and every pixel is a
function of its place and of these keys alone: the same pixels whole, in strips, redrawn over, or on another panel of the
same colour depth. A node that states none draws as before and costs nothing.

| key | means |
|---|---|
| `shadow-x`, `shadow-y` (-64 to 64 px, default 0) | how far right and down the shadow falls; negative is left and up. |
| `shadow-blur` (0 to 64 px or mm, default 0) | CSS's blur radius: the alpha falls from full to nothing over twice this, centred on the shadow's edge. 0 is an edge a pixel wide. |
| `shadow-spread` (-32 to 32 px, default 0) | how far the shadow's shape grows past the node's; negative shrinks it. |
| `shadow-color` (default black) | a token follows the theme. |
| `shadow-opacity` (0 to 100 %, default 40 once any `shadow-*` key is stated) | the alpha where the shadow is densest; 0 draws none. |

**A glow is a shadow with no offset**: its own colour, a `shadow-spread` and a wide `shadow-blur`.

**The shape is the node's.** A `box`, `button` or `row` casts its rounded rectangle (`border-radius`, held to half the shorter
side, so a radius of half is a disc or a pill); a `line` of two points and a `needle` cast the capsule their stroke draws; a
`polygon` casts the convex hull of its points (a concave outline's shadow is its hull's, said once). Shapes in a `shapes`
group cast from the group's classes, at most six different shadows to a group, the rest named and not drawn. A `line` of more
than two points, a `polygon` of more than 16 and `ticks` cast none, and lumilangcheck refuses them; a label's, arc's, image's or scale's shadow is its box's,
not its glyphs' or outline's. A box or capsule whose shadow would pass 11000 px a side, and an outline on a node past
4096 px, cast none, said once (F231). The shadow is never drawn under the node's own pixels, so a translucent node over its own
shadow shows the page, as in CSS, and it is clipped to the node's parent like every child: leave the room in the parent.

**Blur is not promised beyond this.** `shadow-blur` softens the shadow's own edge. There is no `blur`, `filter` or
`backdrop_filter`: nothing in LVGL's software renderer reads back what is drawn behind a node, so a frosted pane or a blurred
child is refused and the schema's message names the key that does the nearest thing. A blur larger than half the shape's
smaller side draws a lighter, creased middle, where the distance field's medial axis shows. Inside a node, `fill-glow` and
`fill-blur` soften its own fill and marks. On RGB565 the steps between two levels are one 565 level wide: the widest equal
band of a shadow over a light page is 2 px at blur 10 and 10 px at blur 64.

**Cost** is per pixel the shadow covers outside the node's box, a few dozen to a couple of hundred instructions each, so the
area the offset, spread and blur reach is what counts. Measured on QEMU `-icount` (a frame is 2.5 M instructions), a 20 mm
card (118 px, `shadow-blur` 10, `shadow-y` 6) on a 240 round board adds 0.45 M (0.18 frame, +94 %) to its first draw on
esp32c3 and 0.29 M (0.12 frame, +77 %) on esp32s3, against 0.76 M and 0.53 M for three stacked copies; dragged, a step costs
0.76 M c3 / 0.56 M s3 (0.30 / 0.22 frame) against 0.22 M / 0.20 M bare, because the repaint grows with the reach (24,624 px
flushed for 4,716 changed). A 40 px lamp's glow adds 0.43 M c3 / 0.26 M s3 to its first draw, 0.58 M / 0.40 M a drag step.
A hand's shadow on the watch_braid face costs +12 % per second tick over seven stacked polygons on c3 and +19 % on s3 (6.07
against 5.42 M, 1.34 against 1.12 M): the extra is the repainted area, not the kernel. A static shadow costs this once a
draw; it is not bindable to state (no shadow key is, DEC-234), though a state-picked `class` swaps one. Under a `cache`
surface a shadowed node inside is drawn into the copy once; a surface that casts one itself paints past its box, is drawn
directly and says so once. A node that states a shadow costs 28 to 56 bytes of pool and 52 to 60 of heap more than a plain
box, one event and no widget (three stacked copies: 804 B of pool, 252 B of heap, three widgets).

**What an image draws.** `PANEL_SHADOW` 1 builds the shadow, 0 leaves its code and tables out of the image. An image class
whose app slot would keep under 128 KiB free with it (`esp32s3-4mb`, `esp32s3-4mb-quad`) builds 0, the rest 1;
the shell's `PANEL_SHADOW` overrides either. An image with shadows lists `shadow` in its announce's `caps`. One without
refuses a whole document that states any `shadow-*` key, and lumilangcheck refuses it first against the panel's `features`;
nothing is dropped quietly. A 1-bit panel has two inks: a shadow is the ink where its alpha passes a 4x4 ordered matrix.

### An image is pixels the panel already speaks

```json
{ "type": "image", "src": "play", "alt": "Play", "tint": "accent", "width": 24, "height": 24 }
```

| key | means |
|---|---|
| `src` | an icon name (§5, Icons come from somewhere): a built-in the manifest's `images` names, an icon the document's `icons` pushes or its provider serves; `{"data": "<base64>"}`, one LVGL binary image inline; an `http(s)://` link, an image the server serves (a camera, an entity picture, album art), which the panel fetches and revalidates by ETag, keeping the last frame while the link rotates, unless `pause` holds (PLG-95); or a binding (`"{art}"`) to any of these, so a state swaps the picture without re-sending the document. Required. |
| `alt` | what the picture shows, in words; the placeholder draws it and the log names it. Required. |
| `fit` | `contain` (the default: all of it, letterboxed), `cover` (all of the box, cropped), `fill` (stretched) or `none` (its own size, centred). A picture larger than its box is cut at it. |
| `object-position` | which part of the picture the box keeps under `contain`, `cover` and `none`, as CSS `object-position`: one or two of `left`, `center`, `right`, `top`, `bottom` and percentages (`x y`; one alone centres the other axis). Default `50% 50%`; `0%` puts the picture's left or top edge on the box's, `100%` its right or bottom edge. May be a value string (`"{panx}% 50%"`). `fill` ignores it. |
| `tint` | a colour for an `A8` image, which is a mask; `fg` when unstated. Any other format is refused a `tint`. It is paint, as `color` is a label's: a class and a `while` look (`checked`, `pressed`, ...) may set it, and the node's own beats its classes'. On the node it may be a binding (`"{t0.tint}"`) or a condition (`"{on == 1 ? 'light' : 'muted'}"`), repainted in place when the state changes (UI-60). |
| `radius` | rounds the corners, clipping the picture, as `border-radius` rounds a box. |
| `age` | the name of a state key the panel writes the picture's age to, for a picture that comes by a link: whole seconds since the link last brought a frame or an "unchanged" answer, -1 before the first. An image with an `age` keeps loading while it is hidden. See below (PLG-95). |
| `pause` | a flag, `true` or an expression (`"{away == 1}"`): while it holds, the panel stops loading the picture and keeps the last one as long as the link stays the same. Unstated, a picture loads. See below (PLG-95). |

The panel decodes nothing: a server converts to the size and format the
manifest's `image_formats` lists (`RGB565`, `RGB565A8`, `A8`, `I1`, `I2`, `I4`,
uncompressed) and the panel checks the header against the bytes; the rows of
`RGB565` and `RGB565A8` are an even number of bytes apart. Inline data
is refused, and the placeholder drawn, when its header disagrees with its
length or stride, when its width or height is more than twice the panel's, when
its format is not in `image_formats`, or when holding it would leave less than
`LUMINODE_HEAP_RESERVE` free where it is held - PSRAM where the board has it, else
internal RAM (§8); the rest of the document stays
up. The decoded copy lives as long as the widget; an inline image is the
document's own bytes plus that copy, so it suits icons, not photographs.

**Panning.** A bound `object-position` moves the picture under its box: the box alone is redrawn and the picture is not
fetched or decoded again. It pans as far as the picture overhangs, so a link picture must arrive larger than the box
(scaled to cover it, not cut to it); it takes width x height x 2 bytes in `RGB565`. `radius` rounds the corners of the
picture, not of the box it is cut at: a picture larger than its box shows square corners, or one rounded corner where the
two meet, and a `clip` on a box around it does not round them. A `drag` on a box around the image writes the keys under a
finger, `to-left` and `to-top` so the picture follows it:

```json
{ "type": "box", "width": 240, "height": 140,
  "drag": { "x": { "set": "panx", "min": 0, "max": 100, "direction": "to-left", "travel": 240 },
            "y": { "set": "pany", "min": 0, "max": 100, "direction": "to-top", "travel": 140 },
            "mode": "relative" },
  "children": [ { "type": "image", "src": "{camera}", "alt": "Camera", "fit": "none",
                  "width": "fill", "height": "fill", "object-position": "{panx}% {pany}%" } ] }
```

**The box never moves.** A side the node does not state takes the picture's
own size when the source is there as the node is built, and 48 px when it is
not; either way the box is fixed then. A picture that is absent, not yet
delivered or refused draws a `surface-2` box of that size with `alt` in it and
is counted in the report's `image_placeholders`; its arrival swaps the pixels
in and moves no sibling. A `sha256:` source is not delivered (PLG-95) and draws the placeholder.

**A camera that stops answering** (PLG-95). `age` names a state key, and the panel keeps the picture's age in it, so any
node can say or do something about an old picture. This one goes away when nothing has come for 30 seconds, and comes
back with the next picture:

```json
{ "type": "image", "src": "{cam}", "alt": "Front door", "age": "cam_age", "hidden": "{cam_age > 30}", "width": 160, "height": 120 }
```

| the image | without `age` | with `age` | `pause` true |
|---|---|---|---|
| shown | loads and is drawn | loads and is drawn, the age counts | keeps the last picture while the link stays the same, asks for none (but see `pause` below), the age counts on |
| hidden, shown before on this screen | goes on loading, not drawn | loads at its own size, not drawn, the age counts | asks for none, the age counts on |
| hidden since the screen was built | asked for at no useful size until it shows | loads at its own size, not drawn, the age counts | asks for none, the age stays |
| in a box, page or layer that has not been shown yet | not loaded | not loaded, the key is not written | not loaded |

- **-1: nothing has come yet.** -1 is below every limit, so `{cam_age > 30}` alone never fires for a camera that was
  dead from the start: its image shows the placeholder with `alt`. Test for it where that matters:
  `"{cam_age < 0 ? 'Waiting for the camera' : cam_age > 30 ? 'No picture for {cam_age} s' : ''}"`.
- **The key is the panel's own**, local as a drag's `set` key is: no event reports it, it is scoped inside a component
  (`cam_age` of instance `v1` is `v1.cam_age`), and `lumilangcheck` takes at most 15 characters. The state need not declare
  it; it reads as absent until the panel's first pass after the build, a frame at most; where the server sends the same key, the panel's value stands. An image in a layer the host puts over the screen writes none
  and loads as one without an `age`. The value snaps where it is read, without `ease`.
- **One key an image.** Two images that write one key share it, and it holds the age of the picture that came last,
  whichever of them it was. `lumilangcheck` warns.
- **The age is that of the last answer.** It counts on while the link rotates, while `src` names no link (the
  placeholder shows then) and while the panel is offline, and is 0 again with the next answer. A theme change, which
  builds the screen again, keeps it; another document starts at -1. A link that changes while `pause` holds sets it to
  -1, for the picture is gone too; without a pause it stays the age of the old picture, which is still shown, until the
  new link answers. An image that goes with what held it leaves -1.
- **The size asked for** is the box as last laid out. An image that has not been shown yet is asked for at the px it
  states, and on a side it does not state in px at the size of what holds it; it is asked for again if its box differs
  once shown. A picture the panel has no memory for is refused as ever, hidden or not: the last one stays and the age
  goes on counting. A frame that comes while the image is hidden redraws nothing.
- **`pause` wins over `age`.** A fetch under way when it turns true may still bring its picture. A paused
  image that shows no picture while its `age` is 0 or more asks for one and then stops: a theme change builds the
  screen again and drops every fetched picture. One without an `age` shows the placeholder until `pause` ends.
- **`pause` keeps the last picture only while the link stays the same.** The panel cannot tell a renewed link to the same
  camera from a link to another one, and an old picture must not stand for a new source. So when the link changes while
  the image is paused, or is paused before a changed link has answered, the placeholder shows until `pause` has ended and
  a new picture has loaded, and the `age` is -1 until then. A server that renews its links, as Home Assistant does about
  every minute, therefore loses a paused picture at the next renewal. An image that is not paused keeps the old picture
  until the new one is there. One gap is left: a fetch of the old link that ends just after the change counts as an
  answer, so a pause that begins before the next fetch keeps that picture.
- An `src` that names no link shows the placeholder, paused or not. An image that hides by its own age and states
  `"pause": true` never comes back; `lumilangcheck` warns.
- An image that states neither costs no timer. A build without these fields ignores them: nothing writes the key.

An `A8` icon follows the theme: `tint` is a token, so a theme change redraws
it in the new colour from the same bytes.

Material Design Icons are named as Home Assistant names them,
`mdi:<name>` (`mdi:lock-open-variant`), 24 px `A8`, so an integration passes an
entity's icon through and colours it with `tint`. `mdi:` is only a name space:
a name the manifest's `images` lists is a built-in, any other resolves as
below (UI-63).

The built-in set is small and fixed, drawn from bitmaps in the firmware. Any other icon, of Material Design's
7,000 and more, is shipped by the document as a vector path: a `path` child of a `shapes` group on `view`
`[0, 0, 24, 24]`, its `d` the icon's outline in the record format of the Path row above, which `lumilang-icons shape
<name>` writes (UI-168). It draws at the size of its box from the record on every draw and nothing is kept per icon;
the group keeps one edge buffer for all of them. One shipped icon costs, on the host harness at 24 px, averaged over
five icons: about 510 B of document, 364 B of heap while the screen lives and about 215,000 instructions to build
and draw once; a document that ships none costs nothing more than before.

#### Icons come from somewhere

An `A8` image no larger than the manifest's `icon_store.max_icon` is an icon;
anything else is a picture (an `http(s)://` link, or inline `data`). A document
that names icons may say where they come from, once:

```json
"icons": { "provider": "https://icons.example/mdi/", "pushed": { "play": { "data": "<base64 A8 LVGL binary>" } } }
```

| key | means |
|---|---|
| `provider` | a URL prefix ending in `/`; the panel requests `<provider><name>.a8`, one `A8` LVGL binary image. One per document. |
| `pushed` | icons sent with the document, by name; the device holds them while the document lives. Each `data` is decoded as it arrives, straight into the store: the base64 text is not kept, and the 12-byte header that opens it gives the size, so the store is asked for exactly that many bytes. |

A name resolves pushed, then the device's icon store (the built-ins its
manifest's `images` lists are in it), then the provider, then the placeholder
(`alt`, UI-60). A document with neither a provider nor a pushed
entry for a name the manifest does not list has an unresolved name, which
lumilangcheck refuses. A device whose manifest has no `icon_store` ignores the
block. The manifest's `icon_store` says what the device can promise:

| field | means |
|---|---|
| `bytes` | icon bytes the store holds, headers included, pushed and fetched together |
| `pinned_bytes` | of those, what one document's pushed icons may take, decoded size, counted once per distinct content |
| `max_icon` | `{"w", "h"}`, the largest icon; a larger image is a picture |
| `format` | the icon format, `A8` |
| `persistent` | whether fetched icons outlive a reboot; pushed ones never do |

These are capacity, not a promise about which provider icons stay resident: a
page's icons that do not fit are fetched again on navigation. `icon_store` is
optional until the panel emits it. lumilangcheck refuses a pinned set over
`pinned_bytes`, a page's icons plus the pinned over `bytes` and an icon over
`max_icon` or not `A8`; it warns when the whole document's icons do not fit
(they refetch on navigation), and otherwise reports the figures. `--icons
index.json`, a list of `{name, w, h}`, gives a provider's sizes; without it a
provider icon counts as 24x24. An `each` or bound `src` gives a lower bound,
and a bound name is not counted.

### Looks: `while`

A class, a node's `style` or the node itself may carry `while`: a list of
looks, each held while its condition is true. An interaction state is one
condition - the way CSS has `:active`, `:checked`, `:disabled` and `:focus` -
and state data is another:

```json
"classes": { "key": { "background-color": "surface-2", "color": "fg", "border-radius": "1mm",
  "while": [ { "state": "checked",  "background-color": "accent", "color": "on-accent" },
             { "state": "pressed",  "scale": { "to": 92, "duration": 0 }, "background-color": "surface-3" },
             { "state": "disabled", "background-opacity": 40, "color": "muted" } ] } }
```

| | |
|---|---|
| Condition | Exactly one: `{"state": ...}` - `pressed` (a finger holds the node's control: itself, or its nearest tappable ancestor; a scrolling container, clickable only to scroll, is no node's control), `checked`, `disabled` (the node's `disabled` is true), `focused` (keypad or encoder focus, §12 Keys; never on a touch-only panel), `edited` (a text field while its keyboard is up, §7 Text entry; a slider in key edit mode, §12 Keys), `dragging` (a finger moves the drag node it sits in, §6 Drag), each LVGL's own state - or a value string (`"{open == 1}"`, `"{pressed && on}"`), read as a flag. |
| Look | **Paint and layout-free properties**: `background-color`, `background-opacity`, `color`, `tint`, `border-color`, `border-radius`, `opacity`, `arc-color`, `track-color`, `rotate`, `scale` (motion.json `while.props`). A size, padding, gap or border width would reflow the siblings under a finger and is refused. An entry holds at least one. `rotate` and `scale` pivot on the node's centre, and an image keeps its `fit`: `scale: 90` is 90% of the fitted picture, still centred in its box. |
| Layering | Every entry whose condition holds applies, in list order - a class's entries first, in `class` order, then the node's own: a later entry overrides an earlier one only on the properties it names. No kind of condition ranks above another; the author orders them. So in the example a disabled key is muted even while pressed, and a pressed one dims its checked fill. |
| Where | A class's top level, a `style`, or a node - never inside `when`. |
| Children | A look is the node's own, except `dragging`, which every node inside the drag shares, so a thumb styles itself. A `label` with no `color` of its own inherits its row's, so a composed button puts its colours on the row. |

How a look moves in and out is §9. `background-opacity` (0–100, default 100)
is also a plain class key: it fades the fill alone, and a later class's
`background-color` or a look's keeps it. Whole-node `opacity` draws no layer.
`scale` or `rotate` on a node that is neither an image nor a shape draws the
node through a transform layer, which LVGL allocates whole from its pool
whenever the node is drawn, held or moving - a tile's is 40-100 KB - so
`lumilangcheck` warns on it, and past the display class's `layer_max_bytes`
(motion.json) says it may not fit. The panel draws a node whose layer does not
fit beside the page untransformed, and logs it once. A
node with `on.tap` or `on.hold` and no `{"state": "pressed"}` look is warned
too: nothing would acknowledge the press (`TOUCH.md` §6). The native `button`,
`toggle` and `slider` draw their own and are exempt. `lumilangcheck` warns on two
entries of one list on the same condition, and `lumilang-format` writes them as
one where that keeps the same looks. @req UI-54 @req UI-66

### What a class costs

A class saves in the **document**, not on the glass: the renderer writes a
class's paint onto each referencing node through the same calls the node's
own properties would use. Hoisting into a class does not change widget-pool
cost; it changes document cost, and that is the number to measure — a hoisted
document against the same one flat.

Paint reaches a widget through `class` or not at all: **no node property is a
colour, font, border or radius.** How many classes to split a look into is a
cost question: `BUDGET.md`, "When a property belongs in a class".

### Colour: a token is a name the firmware's theme contract provides

A colour in a document is a **theme token**, or rarely a hex literal. LumiLang
defines no palette (FMT-8): the firmware's **theme contract** says which tokens
exist, their type and default, versioned and additive within `"lumilang": 1`
(FMT-9). This panel's is `lumilang-tools/packages/lumilangcheck/theme-contract.json`,
whose names are the schema's enums; `lumilangcheck --theme-contract` checks
against another firmware's. How this panel derives them is its reference
theme, Hearth: `THEME.md`, a guide, not the format.

<!-- theme-contract:begin -->
_display-fleet-panel v4, generated from theme-contract.json by `python3 lumilang/theme_contract.py write`._

| token | type | kind | default | |
|---|---|---|---|---|
| `bg` | color | neutral | `#181008` | firmware |
| `surface-1` | color | neutral | `#292421` |  |
| `surface-2` | color | neutral | `#393029` | firmware |
| `surface-3` | color | neutral | `#524942` | firmware |
| `outline` | color | neutral | `#63554a` | firmware |
| `muted` | color | neutral | `#ceb2a5` | text, firmware |
| `fg` | color | neutral | `#f7efef` | text, firmware |
| `accent` | color | accent | `#ffa66b` | firmware |
| `on-accent` | color | accent | `#100800` | text, firmware |
| `accent-container` | color | accent | `#633c21` |  |
| `on-accent-container` | color | accent | `#ffd7bd` | text |
| `ok` | color | condition | `#6bcb84` |  |
| `warn` | color | condition | `#ffba42` |  |
| `danger` | color | condition | `#f76d63` | firmware |
| `heat` | color | condition | `#ff965a` |  |
| `cool` | color | condition | `#52baef` |  |
| `water` | color | subject | `#08a6ad` |  |
| `grass` | color | subject | `#84a200` |  |
| `light` | color | subject | `#efb221` |  |
| `shade` | color | subject | `#ad8ae7` |  |
| `caption` | font | role | `12 px` |  |
| `label` | font | role | `14 px` |  |
| `body` | font | role | `17 px` | firmware |
| `title` | font | role | `22 px` |  |
| `numeral` | font | role | `44 px` |  |
| `display` | font | role | `62 px` |  |
| `icon` | font | icon | `24 px` |  |
| `icon-fill` | font | icon | `24 px` |  |
<!-- theme-contract:end -->

A `text` token is read, the rest are marks; `firmware` ones the renderer
paints itself, so a contract keeps them.

A hex literal (`"#4fa3ff"`) is for a colour that is not a role — a brand
mark, a photo mount. It is the only way a document can look wrong at night.

### A server sets the theme, live

A server that owns the panel's look publishes one retained message on
`dn/lumilang/theme` (lumilang-remote). Every key is optional:

```json
{ "seed": "#03a9f4", "mode": "dark", "colors": { "bg": "#111111", "muted": "#9b9b9b", "shade": "#926bc7" },
  "sun": { "rise": "06:12", "set": "17:48" } }
```

`seed` replaces the panel's own, `mode` is `dark`, `light` or `night`, and
`colors` gives a token the contract marks `settable` a `#rrggbb`. The panel derives from the seed in its own
direction, then takes each given colour as that token's ideal: snapped to the
display class (a grey onto the lattice's neutral axis, G6 = round(R5·63/31)),
its lightness walked until the pairs `theme.json` grades hold, as a derived
token's is. A given surface keeps the server's elevation: no ladder floor. At
`night`, and on any display class but colour, the colours are ignored. An e-paper
panel stays `light`: it ignores a `dark` or `night` mode (UI-97). The
screen redraws in place and at once, no widget built and no layout run, unless two tokens
that shared a colour now differ or the screen draws a hex literal; then the
retained document is built again. A cleared retain restores the panel's own
theme. `sun` is today's sunrise and sunset in the panel's local time, read only while the person
chose the sun on the panel's own settings, where they also pick its look and Light, Dark or a schedule
(UI-194): a mode picked there holds over the server's, the server's `colors` then apply only while the
panel shows the mode the server named, and `ignored` names that mode while it does not.
The panel answers on `up/lumilang/theme`, retained:

```json
{ "theme": "hearth-dark", "contract": { "name": "display-fleet-panel", "version": 2 },
  "walked": { "muted": ["#9b9b9b", "#b5b6b5"] },
  "refused": { "cool": "not #rrggbb" }, "rebuilt": false }
```

`contract` is the theme contract the panel implements (FMT-9); `walked` names each given colour the floors moved, from what to what;
`refused` each key it could not take; `ignored` appears when the colours were, or names the mode
an e-paper panel refused.
A theme no representable colour satisfies answers `{"theme", "error"}` and
changes nothing; a message that is not JSON is refused on `up/lumilang/report`,
as a document is. `lumilang/theme.py`'s `derive(..., given=)` lands on the same
bytes (UI-61).

### Type: font tokens, and the device owns the sizes

Fonts are **font tokens** of the contract, never pixel sizes: `caption` under
a tile, `label` on a control, `body` text, `title` heads a screen, `numeral`
the reading in a dial, `display` the time on an idle clock, sized by the
device from its physical size class.

Digits are **tabular** in every face (proportional digits are why a stock
clock twitches once a minute). Text with no style takes `fg` and `body`.

Larger text is a device setting: `lumilang_set_scale()` steps every role up or
down the ladder (1.25 per step, so 1.25 reads `body` as `title`, 0.8 as
`label`). Millimetre sizes are not scaled — a bigger-text preference is not a
bigger thumb. Size boxes in `max-lines` and `min-height`, not pixels: a box sized in
pixels to fit `body` will not fit `title`.

## 6. State binding

Layout changes rarely, values constantly; they travel separately, and a value
update is a few bytes. Any value property may be a **value string** (`FMT-29`): text outside braces, one expression
inside each brace.

```json
{ "type": "label", "text": "Temp {fixed(temp, 1)} °C" }
{ "type": "box",   "hidden": "{heating == 0}" }
{ "type": "box",   "class": ["chip", "{open == 1 ? 'chip_open' : ''}"] }
{ "type": "arc",   "value": { "$": "setpoint", "min": 5, "max": 30 } }
```

A range may run high to low (`min` above `max`). The value maps linearly, `min` at the start of the sweep.

**The language.** Only a document is read so: state, a patch, a theme and globals never are. Outside a brace is text, where
`\{`, `\}` and `\\` are the letters. Inside a brace is one expression:

- a number (`12`, `0.5`), a unit after a number: `mm`, `%` (of the box), `px`, `deg`;
- a name: a state key (`temp`, `g.time.hour`), `/key` the document's own key inside a component, `.key` a field of the
  `each` item, a component's parameter, a repeat's `binding` name, `i` and `total` (a repeat's index and count, so no state
  key may be called that), `g.uptime` (milliseconds since boot) and, in a `shapes` group's `binding`, a child's `at`
  and `points`, `w` and `h`: the group's laid-out width and height in pixels;
- a colour `#rrggbb`, six digits, which is the number 0xRRGGBB;
- a quoted text `'...'`, itself a template (`'{n}px'`), nested at most four deep;
- the operators, loosest first: `c ? a : b`, `||`, `&&`, `== !=`, `< > <= >=`, `+ -`, `* / %` (a `%` after an operand is
  the remainder, after a number the unit), and the unary `-` and `!`;
- the functions `cos sin tan asin acos floor ceil round abs sqrt sign log10 rand min max pow atan2 hypot wrap clamp map`,
  `fixed(x, d)` (d decimals, a half rounded up), `pad(x, n)` (the whole part zero-filled to n digits, a wider number never
  cut), `mix(a, b, t)` and `ramp(x, at, colour, ...)` for colours (below), and `has(key)`: whether the state holds `key`.
  `has` takes a bare name only: `has(level)`; `has('level')` and `has(level + 1)` are refused, by the panel as by the fleet API.

**Colours.** `mix(a, b, t)` is the colour `t` of the way from `a` to `b`, `t` held in 0 to 1; `ramp(x, at, colour, at, colour, ...)`
is the colour at `x` on one to 23 stops in rising order, mixed between two and held past the ends. Both mix each of red, green
and blue in 255 steps, as a look's ease does. A colour is `#rrggbb`, a token or a hex colour in quotes (`'accent'`), or a key
holding any of them; an absent key is black. The result is a number, so `mix(ramp(...), 'fg', t)` nests.

**Kinds.** A brace that is the whole string keeps its kind, so `"{level}"` is a number; a template is text. A number shows its
shortest decimal, up to four places, unless `fixed()` says how many. Arithmetic is IEEE single precision (float32), the
same bits on every panel and host: a 24-bit mantissa, so every whole number up to 16,777,216 is exact and a larger one
or a fraction is its nearest float; every operator rounds once; a result past ±3.4e38 is held there, counted in
`lumilang_guard().numbers_held` and logged (F170), never infinity or NaN. A division or a remainder by zero is 0. `g.uptime`
wraps at 15,120,000 ms (4 h 12 min), so every millisecond stays exact: a period that divides it (30,000, 1,440 or 7,000
ms do) runs on across the wrap, any other jumps once a wrap, and lumilangcheck warns (`uptime-period`). In a size, a bare
number is whole pixels, rounded half away from zero; `mm` rounds to the nearest thousandth of a millimetre, then to
pixels at the board's dpi, up past a slack of 1/20 px so a stated floor is never under it; `%` is held in hundredths and
taken of the parent's content box in integers. A key the state does not hold reads as nothing: 0 in arithmetic and in
a compare with a number, false in `has()`, nothing in a template (`"a{gone}b{gone + 1}c"` reads `ab1c`). A text in
arithmetic, or a text where a number is read, reads 0, is counted in `lumilang_guard().kinds_refused` and logged (F187,
UI-142). A flag holds for a number but 0 and a text but `''`.

**Bounds, none silent.** A value is at most 255 bytes, reads at most 8 names and writes at most 12 texts; a template writes at
most 160 bytes and a label's line holds what fits; a cut is on a whole character and logged (F166). A value that does not
compile shows as written and is logged (F190); both at the 1st, 2nd and 4th. `lumilang/value_corpus.json` holds what each value reads, its keys and
its refusals; the panel's host test and the fleet API read the same cases.

**Where a value goes.** A `text` shows the result; a flag (`hidden`, `disabled`, `checked`) holds when it is true; a size, an
`at` coordinate and `rotate` take a number; a `class` the class it names (`''` none); a `tint` a colour token; an image's
`src` an icon name. A label whose value picks between written texts (`{on ? 'ON' : 'OFF'}`) fades between them on a
patch (UI-66); a reading snaps to its new value.

**References.** A `$` reference stays only where a control writes back or a list reads an array: `value`, `checked`, `src`,
`each`, `emit`, a watched `on.change`, and the entries of a `binding`; and a `$` or an `expr` object carrying `min`, `max` or
`ease` keeps its range or its sweep until the bindings plan replaces it. These places are one table in the panel's parser
(`VALUE_REFERENCES`, `lumilang/engine/luminode.c`), and the list only shrinks. Any other `$`, an `expr` object, a compare
(`eq` ... `le`) or a pick (`then`/`else`) refuses the document with one message naming its line (`old_value_form`);
`tools/valuemigrate.py` writes the value string for one, and `valuemigrate.py check --repo` holds this repository to it in
CI. A panel announces `inline_values` (§8), and a sender does not send a value string to one that does not.

**Range and reading.** The `value` of an `arc`, a `bar`, a `slider` and a `flow` may also be worked out of state or a parameter:
a value string (`"{abs(grid)}"`, on 0..100), or `{"expr": "abs(grid)", "min": 0, "max": 2000}` with its own range.

An `arc`, `bar`, `slider`, `needle`, `flow` and `trend` keep a bound value and its `min`/`max` as
whole steps of 2^-n of the document's unit, so `{"$": "v", "min": 0, "max": 1}` draws 0.5 as half of the range and a
reading of 21.5 on 10..30 stands at 21.5. The numbers are rounded once to a step; n is the finest the range allows, at most 16: the
range keeps under 2^18 steps and its ends under 2^29, so 0..1 has 65,536 steps, 0..100 has 204,800 (n = 11), 0..100000 has
200,000 (n = 1) and a range of 131,072 units or more has whole units. A reading or an end past 2^29 steps is held there and
counted in `lumilang_guard().sizes_clamped`. A bar's or slider's fill is a whole number of pixels, floor(width x fraction), and
an arc's sweep and a needle's angle a whole number of degrees, truncated as lv_arc and lv_scale do. A bar's or slider's `padding`
insets the fill on every side, floor((width - 2 x padding) x fraction) long, and a slider's knob, as thick as the box, travels
over the inset; the track stays the whole box, and a press in the padding reads `min` or `max`. The fractions are for drawing only:
a finger or a key moves an `arc` or `slider` with a bound `value` in steps and a change reports the nearest whole number, so such an `arc` or `slider`
over a range with fractional ends, or one unit wide, is counted in `sizes_clamped` and logged (F176) at the 1st, 2nd and
4th. A `toggle` is on for any whole number but 0 (a fraction reads off), and a `scale` prints whole numbers. A `min` or `max`
that is no number reads as 0 or 100 and is counted and logged (F175).

**A text with values in it** (UI-132) reads again only when a key it reads moved, as any bound label does, so a drag that
writes the key updates it under the finger, in a `repeat`, a `shapes` group and a `row` or `col` of plain texts alike. Give
the label `reserve`, its widest line, when something sits beside it and its width must not move.

**`checked`** is a flag like `disabled` on any node but `toggle` (whose `value`
is its checked): while true, a `{"state": "checked"}` look shows (§5).
The server owns it. A tap does not flip it; it reports the node's verb with
`value` set to the requested `!checked`, and the state that follows sets it,
patched in place:

```json
{ "type": "row", "id": "lamp", "class": "chip", "checked": { "$": "lamp_on" },
  "on": { "tap": "lamp.set" }, "children": [ { "type": "label", "text": "Lamp" } ] }
```

The pressed look acknowledges the tap inside 100 ms; an absolute value keeps a
repeated tap idempotent, and an offline panel never shows a state that did not
happen. The manifest feature is `checked`. @req UI-56

State keys are declared by the server with a type and a default. **A restored
document with no fresh state shows declared defaults, never a stale reading
and never a placeholder** (`DEV-7`).

**A value is read as the kind its place takes.** A `width`, `height`, flag (`hidden`, `disabled`, `checked`), bound `value`, `rotate`,
`at` coordinate and every name in an `expr` take a number (a flag is off at 0); an image's `src` takes a name or a picture. A string is
never a number, nor is a boolean, a null, a list or an object, and `lumilangcheck` refuses a declared value of another kind. A panel sent one
anyway reads that place's default (a size its `min`, a flag off, a bar its minimum, a rotation or coordinate 0, an image its
placeholder), counts it in `lumilang_guard().kinds_refused` and logs it at the 1st, 2nd, 4th. A key the state does not hold is no such
value: it keeps the default quietly, as state arrives in pieces. @req UI-142

### Geometry

`width` and `height` of a `box`, `row` or `col` may also be a binding, in
pixels rather than `$defs/size`'s fill/hug/pct/mm vocabulary:

```json
{ "type": "box", "height": "{slat0_h}" }
```

A state change re-sets it without rebuilding the tree, the same fast path as
`text`/`value`/`disabled` (`UI-41`). Margin stays literal or
class-conditional only.

Either may also be a computed **expression** in place of a bare state
key. Its units read as CSS `calc()` does: a bare number is pixels, `mm` is
millimetres and `%` is of the parent's content box, so the size follows
that box when it resizes; `%` inside a function is refused (`UI-55`):

```json
{ "type": "box", "height": "{slat0_h * 2}" }
{ "type": "box", "height": "fill", "width": "{vol * 1%}" }
```

The value language above (`+ - * / %`, comparisons, `!`, `&&`, `||`, `? :`,
`min`/`max`/`clamp`/`floor`/`ceil`/`round`/`abs`/`pow`, `cos`/`sin`/`tan`/`atan2`/`asin`/`acos`
in degrees, `hypot`/`sqrt`/`sign`/`wrap`/`map`/`log10`) re-evaluates it
whenever a name it reads changes. Out of its domain a function gives a
stated number, never NaN or infinity: `sqrt`/`log10` of 0 or less,
`asin`/`acos` outside [-1, 1], `tan` where `cos` is 0 and
`atan2(0, 0)` are 0, and so is a `pow` whose result is not a real number
(`pow(-8, 1/3)`, `pow(0, -1)`; `pow(-2, 2)` is 4). An expression computes
in float32 as **Kinds** says: a literal or state value rounds once to its nearest float, every operator rounds once,
and a number past ±3.4e38 (`pow(10, 400)`, a huge state value or literal) is held there, counted and logged. Whole
numbers up to 16,777,216 stay exact, `g.uptime` and counters included; a fraction is its nearest float, so `g.uptime *
0.36` drifts by a float's rounding where `g.uptime / 1000 * 360` does not, and a `set` value is written to 4
decimals. `atan2(y, x)` is the angle `cos`/`sin` take, in (-180, 180]. The
trig is a panel's fast form, not libm's: `sin`/`cos` within 6e-5 of the
exact value, `tan` within 2e-4 relative, `atan2`/`asin`/`acos` within 4e-3 degrees, `sqrt` correctly rounded,
`hypot` within 2.5e-7 relative, `log10` within 2e-6 and `pow` within 3e-6 relative (`host/test/test_lumilang_expr.c`). `wrap(x, n)` is `x` mod `n` in [0, `n`), 0 when `n` is 0 or
less. `map(x, a, b, c, d)` moves `x` linearly from [`a`, `b`] to [`c`, `d`]
unclamped (wrap it in `clamp`), and is `c` when `a` equals `b`. A bare word
inside the expression is the same state-key binding the `$` form makes,
usable in arithmetic; the reserved pair `i`/`total` is refused everywhere
except under a `repeat` node — see below. An expression nests at most 8 deep (a
parenthesis, a function's argument or a ternary's middle each add one, and
in `points` so does each `mm`/`%`/`vw`/`vh` literal, read as `(n*unit)`) and
compiles to at most 255 program bytes; deeper or larger is refused.

`a || b` is `a` unless `a` is 0, and then `b`; `a && b` is `a` when `a` is 0, and otherwise `b`. A comparison is 1
or 0, so between comparisons they are or and and. Both sides always evaluate, which cannot matter: an expression is
pure. A key reads its declared default until the server sends one, so `level || 50` shows 50 while `level` is
declared 0, and a real reading of 0 takes the fallback too: keep it with a second key saying a reading exists.
State has no null, only that default, so there is no `??`. A key read without a declaration is refused by lumilangcheck
given the state; a panel sent such a document anyway gives the whole binding its own `min`, as without `||`.
Precedence is JavaScript's: `||` is below `&&`, which is below `==` and `!=`, then `<` `>` `<=` `>=`, `+ -` and
`* / %`; `? :` is below all of them, and `a || b || c` is the first of the three that is not 0. There is no `|`, `&`
or `??`: lumilangcheck says what to write instead. A string never takes part in an `expr`.

### Drag

A `box`, `row` or `col` may follow a finger (`UI-57`). Each part maps the
finger's position in the node to a value and writes it to the device's own
state as the finger moves, with no round trip; the visuals are ordinary
bindings of that key:

```json
{ "type": "box", "id": "vol", "width": "fill", "height": "7mm",
  "drag": { "x": { "set": "vol", "min": 0, "max": 100, "step": 1 } },
  "on": { "drag-end": "vol.set" }, "children": [
  { "type": "box", "height": "fill", "width": "{vol * 1%}" },
  { "type": "box", "width": "5mm", "height": "5mm", "at": { "x": "{vol}", "y": 50 } } ] }
```

| key | on | meaning |
|---|---|---|
| `x`, `y` / `angle`, `radius` | `drag` | the parts: one or both of a pair, never both pairs. Linear parts read the travel across the content box; polar ones the angle round its centre and the distance from it, in the Coordinates' units. An `angle` alone is a knob, moved by the finger's height unless its `gesture` is `circle` |
| `gesture` | `angle` | how a finger moves the value from press to release: `vertical`, a knob dragged up to raise and down to lower, or `circle`, an arc slider whose point follows the finger round the arc (below) |
| `set` | part | the state key it writes, the same local state the `set` action writes |
| `min`, `max`, `step` | part | the value range; `step` snaps on release, the live value is continuous |
| `direction` | part | where the value grows: `to-right`/`to-left`, `to-bottom`/`to-top`, `clockwise`/`counter-clockwise`, `outward`/`inward`; the first is the default |
| `min-angle`, `max-angle` | `angle` | `circle` only: the gesture range, travelled clockwise; omitted, a full turn. A finger that goes on into the gap stays at the end |
| `cyclic` | part | the value runs from max back to min instead of stopping |
| `ease` | part | the release snap sweeps with it; never during the drag |
| `mode` | `drag` | `absolute` (the value jumps to the finger) or `relative` (it moves by the travel, never jumping: the whole gesture range is `max - min`, a circled `angle` part's 270 degrees unless `min-angle`/`max-angle` state its own). A knob always moves by the travel and reads no `mode`. Which to take: `TOUCH.md` §25 (relative where a sudden jump can hurt: volume, heat, motors; one mode for one kind of control across a design) |
| `travel` | `x`, `y`, `radius`, a knob's `angle` | a length above 0, not an expression, `relative` only but on a knob: the finger distance that moves the value from min to max, whatever the node's size; the finger keeps the drag past the node's edge |
| `slop` | `drag` | a length: until the finger has travelled this far no value moves, and a release is a tap; past it a relative part counts the whole travel from the press. A drag with one linear part whose first travel runs along the other axis gives the press to the parent scroll |
| `zone.pad` | `drag` | a length the grab area grows by beyond the drawn box, on every side; hit test only, nothing moves; the same as a tappable node's `zone.pad` (§7) |
| `zone.ring.inner`, `.outer` | `drag` | lengths, polar only: the centre dead zone's radius and the ring's outer edge. Inside `inner` the value holds, and leaving it re-anchors the angle - a relative part moves only by the turn after it, an absolute one reads the finger afresh |
| `min-radius`, `max-radius` | `drag` | `inner` and `outer` in the Coordinates' units (50 reaches the shorter side's edge), never beside `zone.ring` |
| `start` | `drag` | `slop` or `press`: when the parts start writing (below); a knob moves once the finger has passed the slop, whatever it says, and with `slop: 0` at its first move, to any side |
| `pressed` | `drag` | a state key that is 1 while the finger is down; with no parts, the drag is this flag alone |
| `release` | `drag` | `keep`, `restore`, `clear`, `spring` or `fling`: what the parts' keys do once the finger lifts (below) |
| `rest` | part | `spring` only: the value the part springs back to; default the one it had before the press |
| `threshold` | part | a value inside the range: passing it fires `on.threshold` (below); one part a drag |
| `past` | `drag` | a state key that is 1 while the threshold part is past its threshold |

A document that says nothing gets these; each key overrides its default,
and 0 turns a length off:

| key | default |
|---|---|
| `gesture` | `vertical` on an `angle` part, `circle` on an arc's `bind` (§6 Bind) and on an `angle` beside a `radius` |
| `mode` | `absolute` |
| `slop` | `2mm` |
| axis handoff | on for a drag with one linear part and for a knob, as for a `y` part; off for `x`+`y` and polar |
| `zone.pad` | enough to make the box's shorter side 6.5 mm (`TOUCH.md`), else 0 |
| `zone.ring.inner` | max(`3mm`, 25% of the outer radius) |
| `zone.ring.outer` | the box's edge |
| `travel` | the node's own length; a knob's is `40mm` on every size |
| `start` | `slop` |
| `release` | `keep` |

`on.drag` reports while dragging, at most every 250 ms and only when the
snapped value moved; `on.drag-end` reports the snapped absolute value on
release, at the point the finger lifted, the one the server acts on; `on.drag-cancel` reports the value
restored when the drag is taken away (a scroll, a system gesture, a
rebuild). Each report's `from` is the part's `set` key and its value the
document's own number. While the finger moves, a label bound to the key
reads the value a release would report, snapped to `step`, and positions
bound to it move smoothly. A server value for a key the finger holds is kept
back until release. After it the local value is pending: it stays until the
server's value equals it, so answers on the way (a cover travelling, a light's
transition, an older answer to a quicker tap) do not move it. Once the
server's value for the key has changed since the last local write and about
3 s have passed since that write, the server's value shows, with no further
message needed. A number equals to 6 significant digits (a cover's `80` is a
drag's `80.0`), a string byte for byte, a boolean by its truth; a string is
never a number. A key the server never changes (one it does not send, or a
default it keeps) keeps the local value. A value that reaches an end stays there while the finger runs on, and
moves again only once the finger comes back across what it overran; a
cyclic part has no end. The node is in the `dragging` interaction state
while the finger moves it. A reflective or 1-bit panel computes the value
and writes it once, on release. A press released below the slop is a tap. On a
tappable node inside or over the drag it fires that node and moves nothing; on an
absolute `x`/`y` drag it sets the value where it landed and `on.drag-end`
reports it; on a knob, an angle, radius or relative drag nothing moves or is
reported. Past the slop the drag keeps the press to the lift, a later
travel across its axis included, and no tap under it fires (`TOUCH.md` §23). A drag inside a drag, a list,
a repeat or a layer is refused; so are `on.tap` and `on.change` beside
one.

**Tracking a press.** `start: press` makes the parts write from the moment
the finger lands, a finger that stays still included, in that frame and on
every move until it lifts; the slop then decides only whether a 1-D drag's
first travel goes to the page scroll, which takes the value back. `pressed`
names a key the device sets to 1 from touch-down until the finger lifts or
the gesture is taken away, then back to what it was; a drag with `pressed`
and no parts is a peek, which reports nothing and, once the finger passes
`slop`, keeps the press, so the page does not scroll under it. `release` says
what the parts' keys hold afterwards: `keep` the drag's own snapped value and
`on.drag-end` report; `restore` the value the press replaced (an earlier
drag's pending one, else none); `clear` none, so the server's value or the
declared default shows. `restore` and `clear` are the panel's alone: no
`on.drag*` beside them, and nothing is reported. `on.hold` beside `start:
press` is refused: the press is the drag's as it lands. A grey or 1-bit panel
writes the touch-down value once and puts it back on release. A `while` look
(`opacity`) on what a finger writes repaints in place. A `hidden`, or a class
picked by it, builds or removes only the subtree it decides, in place as the
finger moves (#1639), when a node at or above it has a size of its own and
does not hold the dragged node; otherwise the change waits for the release
and `lumilangcheck` warns. A subtree its own `hidden` hides again stays built, hidden,
and shows again without a build, unless something in it animates (#1769) or it is a page. The live value is continuous, so a condition on it
reads `floor()` or `<`, not `==`. A history scrub:

```json
{ "type": "box", "id": "graph", "width": "fill", "height": "fill",
  "drag": { "x": { "set": "hr", "min": 0, "max": 23, "step": 1 },
            "start": "press", "pressed": "scrub", "release": "restore" } }
```

A label `while` `"{scrub == 1}"` shows the reading under the finger,
read with `round(hr)`; a slider's value bubble is `pressed` on an ordinary
`keep` drag, a hue strip or an x+y pad `start: press` alone.

**Hold to act** (a talk button, a momentary switch). There is no press or
release event; a key says that a finger is there. A `box`, `row` or `col`
with `drag: {"pressed": "talking"}` and no parts holds `talking` at 1 from
touch-down while the finger is down, slid off the node included, and puts it
back when the finger lifts. It goes back earlier, with the finger still down,
when the node's page is left, another document replaces this one or the
screen is built again. Nothing is reported for it. A look reads it, and a
`script` or a Python app follows it:

```json
{ "type": "col", "id": "talk", "width": "fill", "height": "14mm", "align": "center", "justify": "center",
  "style": { "background-color": "surface-2", "while": [ { "state": "{talking == 1}", "background-color": "accent", "duration": 0 } ] },
  "drag": { "pressed": "talking" },
  "children": [ { "type": "label", "text": "Hold to talk" } ] }
```

```python
import lumilang

talking = False

def follow():
    global talking
    held = lumilang.get("talking") == 1
    if held != talking:
        talking = held
        lumilang.emit("talk.start" if held else "talk.stop")

lumilang.every(50, follow)
```

Act on the key's value, as above: a press shorter than the interval can go
unseen, but an ended one is never read as held. A script stops when another
document replaces its own and says nothing then, so what receives `talk.start`
also needs a time limit. A server never hears the key, and a drag sends no
event when its node is removed, so without a script a release is not reliably
reported. @req UI-196

**Springs, thresholds and flings.** `release: spring` sweeps each part from
where the finger left it to its `rest` over the part's `ease` (the value role's
300 ms ease-out when it has none), on the panel, reporting nothing; with no
`rest` it goes back to the value the press found, and then the server's value
shows again. A joystick is an `x`+`y` drag springing both to `rest: 0`, a
momentary fader one part springing to its zero. A part's `threshold` fires
`on.threshold` - an `emit`, or a `set` and an `emit` reporting what it wrote -
once a gesture, the first time the value passes it from the side the press
began on; `past` is 1 while it is past, a look for a slide-to-confirm, which
is a relative `spring` slider with a threshold near its end (relative, so a tap at
the end confirms nothing). `release: fling` carries
the value on with the finger's speed over its last 100 ms, capped at 2.5
ranges a second, under friction: the speed decays as e^(-t/325 ms), so the
value comes to rest `speed x 325 ms` further on. That rest, snapped to `step`,
is chosen when the finger lifts, and the decay is rescaled to land on it, so
every frame moves less than the last and nothing stops abruptly; an end stop is
eased into the same way (a `cyclic` part runs round). A finger that stopped
before lifting stays where it lifted. `on.drag-end` reports
where it lands, once; a touch stops it where it stands, snapped, and reports
that. A panel that draws no motion springs and lands at once. @req UI-91

**Knobs and arc sliders.** An `angle` part is one of two controls, and a stroke
keeps its one gesture from press to release:

```json
{ "type": "box", "id": "gain", "width": "12mm", "height": "12mm",
  "drag": { "angle": { "set": "gain", "min": 0, "max": 60 } }, "on": { "drag-end": "gain.set" } }
{ "type": "box", "id": "sp", "width": "40mm", "height": "40mm",
  "drag": { "angle": { "set": "sp", "min": 16, "max": 30, "gesture": "circle", "min-angle": 135, "max-angle": 45 } },
  "on": { "drag-end": "sp.set" } }
```

- A **knob** (`vertical`, the default) is dragged up to raise its value and down
  to lower it, whatever `direction` says, from anywhere on it and on past its
  edge. A press moves nothing: the value moves by the finger's height, `travel`
  (40 mm) for the whole range on a knob of any size. It is a relative `y` part in
  every other way: a first movement mostly to the side gives the press to the
  scroll. It reads no `mode`, `min-angle`, `max-angle`, ring or dead zone.
- An **arc slider** (`circle`) has a point on its arc, and the point follows the
  finger's angle round the centre. The finger's height never counts, however far
  from the ring it goes. A hand-built arc slider says `circle`; an `arc` with
  `bind` or `on.change` circles by itself, and a `bind` that says `vertical` makes
  it a knob.

An `angle` beside a `radius` part always circles; lumilangcheck refuses
`vertical` there, and `travel` on a circled part. @req UI-68

### Repeat

A `repeat` node draws nothing: its `children` are built `count` times in
its place, as siblings in its parent (`UI-51`):

```json
{ "type": "repeat", "count": 9, "children": [ { "type": "box", "height": "{...}" } ] }
```

`count` is 0 to 255, a literal integer so a document's node budget stays
countable without evaluating anything. Building one instance binds `i`
(0-indexed) and `total` (`== count`) into every expression anywhere in the
repeat's subtree, a tap's `set` included (§7). `binding` names arrays of the state, of any type and one
element per instance; each name reads this instance's element, in an
expression as `value` below reads `levels[i]`, and in any `$` - a `text`,
an `emit`, a `hidden` - as that element itself:

```json
{ "type": "repeat", "count": 16,
  "binding": { "value": { "$": "levels", "ease": "follow" } }, "children": [ ... ] }
{ "type": "repeat", "count": 8,
  "binding": { "name": { "$": "apps" }, "verb": { "$": "verbs" } }, "children": [
  { "type": "button", "id": "app", "text": "{name}", "on": { "tap": { "emit": { "$": "verb" } } } } ] }
```

A name read by an expression needs numbers in its array; a checker refuses a
string there, and an array shorter than `count`. `lumilang/examples/watch-launcher/`
is the worked example for strings and verbs.

Two children give `count` pairs, in order. Outside a `shapes` group a repeat
does not nest, in itself or inside an `each` container's row: it generates one
flat run of siblings; a group nests one level, a grid. A repeat is never a
root. A templated `id` becomes `<id>_<i>`.

`lumilang/examples/window-blinds/` is the worked example — nine slats stacked
in a `box` so a lower slat can overlap the one above it; each instance is a
column, a spacer down to its own top edge, then the slat:

```json
{ "type": "repeat", "count": 9, "children": [ { "type": "col", "height": "fill", "gap": 0, "children": [
  { "type": "box", "height": "{max(max(0, i*4+(max(edge0+9*pitch, 10)-100)*26/90), edge0+i*pitch)}" },
  { "type": "box", "id": "slat",
    "height": "{max(edge0+9*pitch, 10) - round(max(max(0, i*4+(max(edge0+9*pitch, 10)-100)*26/90), edge0+i*pitch))}" } ] } ] }
```

`edge0` and `pitch` are two ordinary bound scalars, pushed once and shared
by every instance (`edge0+9*pitch` is the rail); `i` alone picks out which
slat's own edge the expressions compute for it. Nine slats cost two state
pushes on a value change, not nine.

### Lists

A container may be built once per item of a state array:

```json
{ "type": "col", "id": "rooms", "scroll": "y", "scroll-snap": "child",
  "each": { "$": "rooms", "limit": 8 },
  "children": [
    { "type": "button", "class": ["row", "{.on == 1 ? 'lit' : 'dim'}"],
      "text": "{.name}", "on": { "tap": { "emit": { "$": ".verb" } } } }
  ] }
```

The one child is the **template**. A binding key beginning with `.` reads the
current item; a plain key reads the state. `emit` may be bound, so a list of
rooms emits `room.kitchen` rather than one verb per row. A list holds every item
unless `limit` (0, the default: none) or the device's `each_max` (none where
unstated) caps it; items past a cap are dropped, counted as `truncated` in the
report, and logged. A length change is a state update, not a new document.

What bounds a list that states no `limit` is the panel: a state holds at most
32 KiB (`LUMILANG_STATE_MAX_BYTES`), a screen at most 32,767 records and as many
as the heap takes (a build that does not fit is refused whole and the screen
kept), and a list scrolls at most 32,767 px of content (the rest is logged and
out of reach). A firmware build may set its own cap with
`LUMILANG_EACH_LIMIT_MAX` (0, the default: none).

A scrolling container keeps its place across a new document or a state
update by the item it showed: the node's `id`, else, in an `each`, the
item's `key` (else `id`) member in state, else its position in the tree -
which holds only when items are added after it, so a scrolling container
or `each` without an `id` is a lumilangcheck warning (`HA-2`).

#### The container builds the viewport, not the list

An `each` container that scrolls along the line its items form (a `col` with
`scroll: y`, a `row` with `scroll: x`, a wrapping `row` with `scroll: y`) is
**virtualised**: the renderer builds the items in the
viewport plus `overscan` either side and rebinds those objects as the viewport
moves. Any other `each` (a grid, a plain or wrapping row, a col that hugs or
does not scroll) builds its items in place, laid out as the same template
written out as children would be, and builds at most the window below (17
items at the default `overscan`, a wrapping list every item up to its `limit`); further
items are counted as `truncated` and logged with the list's `id`.
Three properties, and they are the requirement (`TREEDUMP.md`, "A
virtualised container", is the dump side):

- **Widget count is proportional to the viewport, not N** — a scrolling
  remote, a thirty-app launcher and a hundred-host scan on the same 96 KB.
- **Identity does not travel.** A recycled object is reset to the template
  (pressed, focused, checked) before rebinding. `id`s are `<id>_<n>` for the
  **logical** index, so an `@@FEV` always names a list position.
- **Deterministic.** §9: the viewport's offset is render state.

**When to reach for an `each` is a cost question: `BUDGET.md` rule 4.**

`overflow` on the `each` — `scroll` slides, `page` jumps — is defaulted from
the display class (an LCD scrolls, e-paper paginates; `#41` owns the policy)
and does not change what is realised: a paged container realises the current
page only, and `overflow` picks what `offset` counts in. `overscan` is items
built ahead either side: one for a scroller, zero for a pager. **A document
may not encode a page count or a grid size** — it knows it has twenty-seven
equal keys, and `wrap` plus mm sizes do the rest at every geometry;
`fixtures/each_paged.lumi.json` is that shape.

The checker's budget (§8) counts the template once per row the list builds: a
scrolling list's window, a wrapping list's `limit` where it states one
(`CAP-1`).

### Bind

A `slider` or `arc` takes `bind` in place of `value`: it shows one key and a finger writes that key on the panel.
`bind` is a binding of `$`, `min`, `max` and `step`, with the range in the key's own units:

```json
{ "type": "slider", "bind": { "$": "sp", "min": 16, "max": 30, "step": 0.5 } }
{ "type": "bar", "value": { "$": "sp", "min": 16, "max": 30 } }
```

`bind` is a one-part drag with no `drag` object: `x` on a slider at least as wide as tall, else `y` running upwards,
and `angle` over an arc's track, circled unless its `gesture` is `vertical` (then a knob, its `travel` a knob's), all as Drag says for the press, the slop, a tap, the release and a server value. So a
finger writes the key each move, every node reading the key follows in that frame, a fractional `step` works, a release
lands on the step, and a press anywhere on a slider's track counts. `bind` reaches nothing outside the panel: nothing is
reported, and `on.tap` or `on.change` beside it is refused. A key edit (§12) writes the key on the commit, on the step.
`bind` beside `value` or `drag`, on any other kind, in a list, a repeat or a layer, or with a range not running forwards
is refused; the panel ignores it, counts it and logs F188 or F65. A repeated control is a component instance. A panel
built before `bind` ignores the key, so a bound slider there shows its range's start and writes nothing.

### Components

A component is a node tree defined once and used as a node, any number of
times (`UI-58`). The instance is a node whose `type` is the component's
name:

```json
"components": { "channel_strip": {
  "params": { "label": null, "range": 100 },
  "root": { "type": "col", "children": [
    { "type": "label", "text": { "param": "label" } },
    { "type": "box", "id": "fader", "height": "fill",
      "drag": { "y": { "set": "gain", "max": { "param": "range" }, "direction": "to-top" } },
      "on": { "drag-end": "gain.set" },
      "children": [ { "type": "box", "height": "{gain / range * 100%}" } ] } ] } } },
"root": { "type": "row", "children": [
  { "type": "channel_strip", "id": "ch1", "label": "CH 1", "grow": 1 },
  { "type": "channel_strip", "id": "ch2", "label": "CH 2", "grow": 1 } ] }
```

- **`params`** declares every parameter with its default; `null` makes it
  required. `{"param": "label"}` stands for its value anywhere in the body,
  and a bare parameter name in an `expr` reads it. A parameter's value is
  read in the *instance's* scope, so `"master": "{master}"` passes a
  global key in. A value the place it fills does not take (a string for a
  `width`, a number for a `text`, anything but a number, a state key or an
  `expr` where an expression reads it) is refused, naming the instance and the parameter.
- **An instance** needs an `id`. `width`, `height`, `min-*`, `max-*`, `grow`,
  `span`, `at`, `hidden` and `when` place its root; every other key is a
  parameter. A component is not named like a core type.
- **Every name reaching state or the server is scoped `<id>.`**: inside
  `ch1`, a `$`, a name in an `expr`, a drag part's or `set` action's key and
  a repeat's or `each`'s array are `ch1.gain`; an `emit` (and the string
  short form) is `ch1.gain.set`, so a drag report's `from` is `ch1.gain`.
  Not scoped: `i`/`total`/`g.uptime`, a repeat's `binding` names, an `each`
  item's `.key`, a `nav` target. **`/gain` is the global key**, in any of
  those places (`gain * /master`); outside a component it is refused.
- **Ids are scoped the same way**: the root takes the instance's id (`ch1`),
  an inner id becomes `ch1.fader`; a definition's root states none. An
  expression reads a name of at most 63 bytes as written (the instance prefix
  is not counted; a value with a longer one is not compiled, and a label shows
  it as written). Keys the panel writes are shorter: a `set`, a drag or an
  `age` holds at most 31 bytes scoped; a global, a drag key or an `age`
  `lumilangcheck` accepts and a key reported by an `emit` beside a `set` at
  most 15. Keep instance ids short.
- **A component owns its classes**: it may declare `classes`, seen by its
  body only, which reads them before the document's; two components may each
  define `cell`, told apart as `<component>.cell` once written out. A style
  a component owns, used outside it, is an error naming the owner; a
  document style used in one component only is a warning to move it there.
  A class is paint, never state: a per-instance look is a parameter into
  `class` or `style`, and a document restyles a component from outside only
  that way, or by patching a library's exported class through `use`. A
  shared component that uses a style outside itself is refused by the store
  (a rule; no gate is built).
- **Components nest**: prefixes join (`ch1.eq.lo`), at most 8 deep, never
  recursively. A document's widgets nest at most 14 deep, an instance counting
  a level and its definition's root another. Written out, with every instance
  replaced by its definition, it nests at most 32 JSON levels. A deeper
  document is refused whole, and the screen that is up stays up.
- **A param never reads itself.** One value reads params at most 8 deep and
  512 times, the rest as nothing (F230); a `{"param"}` that passes through
  more than 8 others, or params that write more than 262,144 values out,
  refuse the document.
- **A repeat of an instance** is unrolled: copy *i* has id `<id>_<i>`, and
  `i`/`total` are numbers in its parameters (a body sees only its own
  repeats). Such a repeat takes no `binding`; an instance is never an `each`
  template, which would undo the virtualisation.

The renderer never sees a component: the parsed tree is written out once
per instance, through the parser and its limits, before it is costed or
built, so the budget, the report, the dump and every id are the expanded
document's. An instance costs what the same nodes written out cost, less
the constant values (`points`, `style`, ...) it holds alike with an earlier
one, which are held once.

### Global state

A **global** is a key the panel's firmware feeds, not the server. A document
reads only the globals it declares at top level, each with the default it
shows where the firmware provides none:

```json
{ "lumilang": 1, "id": "clock", "globals": { "g.time.hour": 12, "g.time.valid": 0 },
  "root": { "type": "label", "text": "{g.time.hour}",
            "hidden": "{g.time.valid == 0}" } }
```

It is read as a state key is (`$`, `eq`, `expr`, `while`), in any component,
never scoped by an instance. It is read-only: a `set` or a drag naming one is
refused by lumilangcheck and dropped on the device; a state key of a global's
name is ignored (a warning). LumiLang itself knows no global's meaning: the
firmware feeds what the document on the glass declares and nothing else, so a
document with no `globals` costs nothing, and a key nothing reads moves
nothing. A moved global is one patch pass over the parts that read it, as a
state change is.

The keys form a published contract between firmware and documents, kept in
lumilang-tools `globals.json` (shape: `contract.schema.json`; `version` and
`changelog`): within `"lumilang": 1` a key is only added, never repurposed or
removed. A firmware that lacks a key shows the declared default and logs it
once. The keys are listed in the appendix, "Global keys". @req UI-89

**`g.uptime`** is the one global no document declares: the panel's uptime in
ms, a uint32 that wraps to 0 after 2^32 ms (about 49.7 days), so reduce it
with `%` before any periodic maths. An expression reading it updates every
frame; the evaluator reads the clock, never the state store. `tick` is its
deprecated alias, and lumilangcheck warns on it.

### Shared state

A **shared** key is a state key more than one party writes: a finger on the glass, the server, an editor open on the
same document. A document lists up to four in a top-level `shared` array (additive; `"lumilang": 1` stays). For a listed
key a change carries an **origin** and a **stamp**, and the newest wins:

```json
{ "lumilang": 1, "id": "pages", "shared": ["page"], "root": { "type": "col", "children": [
  { "type": "label", "text": "{page}" },
  { "type": "button", "text": "next", "on": { "tap": { "set": { "page": 2 }, "emit": "page.next" } } } ] } }
```

- A tap that `set`s a shared key makes its `emit` carry `"o":"p","n":<counter>`. The counter is a Lamport clock
  (uint16, compared modulo 2^16): the panel's passes every stamp it receives.
- `dn/lumilang/patch` and `dn/lumilang/state` carry `~o`, `~n` (a message's own stamp) and, in a state, `~s`, each shared key's
  stamp as `{"page":"h41"}`. `~` begins no state key. A message naming a shared key older than the panel's record is
  dropped whole, so a late echo, a repeat or a reordered copy changes nothing; a newer one replaces the local value even
  when the server's value for the key did not change. A shared key never gives way to a server value merely changing.
  A tie goes editor, panel, mcp, ha.
- A message naming no shared key, and one without a stamp, behave as before (an unstamped one that names a shared key
  counts as the newest). A new document starts every record over.
- Applying a remote change sends nothing. The panel announces capability `state_stamp`; a server stamps only for a
  panel that does. A key not listed behaves as the local-key rule says (section 7, `set`). @req PRO-7

### Named sources

Several publishers feed one screen, each on its own retained topic `dn/lumilang/state/<name>` (lumilang-remote). The payload
is a JSON object; it replaces that name's values and no other's, and a document reads them as `{<name>.<key>}`, for
example `{cluster.load}`. That is a state key with a dot, so a component instance `cluster` reading `load` reads it
too. An empty retained message removes the source. The plain state, a patch and a new document keep every source, a
source that arrives before the document applies when it is built, and where a source and the state name the same key
the source wins. A change patches the screen as a state patch does.

`<name>` is lower-case letters, digits and `_`, starting with a letter, at most 16, and not `g`. A panel keeps at most
8 sources of at most 2,048 bytes each, and a key with its name and dot is under 64 bytes. A message past these changes
nothing and is reported on `up/lumilang/report` as `{"t":"refused","what":"state/<name>","why":...}` (`name`,
`too_large`, `too_many`, `parse`, `no_memory`); an empty name or one of 20 bytes or more is only
logged on the panel. A source the broker no longer holds after a reconnect goes.

The plain state and the sources together are held to one state's size, 32,768 bytes of parsed tree, and the screen
keeps updating whoever passes it:

- A source message that does not fit beside the rest is refused (`too_large`); that source keeps what it had, and the
  others are not affected. A refused source still counts among the 8.
- The plain state comes first. When it grows (by a state or a patch) past the sources, those that no longer fit are not
  shown, each reported once (`left_out`); their values are kept and return once they fit. A shown source keeps its place
  over a left-out one.
- A plain state or patch over the size by itself is refused (`what` `state` or `patch`, `why` `too_large`); the last
  state that fitted stays, and later patches apply to it. A state so close to the size that the panel's own `sys_link`
  does not fit is shown without it.

A refusal is also logged on the panel. @req PLG-151

A broker account is limited to one source by granting it that topic alone, in mosquitto's ACL file:

```
user cluster-publisher
topic write disp/<id>/dn/lumilang/state/cluster
```

## 7. Actions

```json
{ "type": "button", "id": "plus", "on": { "tap": { "emit": "setpoint.up" } } }
```

| Action | Effect | Round trip? |
|---|---|---|
| `emit` | Report to the server, with a name it chose | Yes |
| `nav` | Load another cached document | **No** |
| `set` | Write a local state key | **No** |

Navigation and local state resolve on the device; only real side effects
cost a round trip.

Today: `emit` is delivered to the plugin as written, and may be bound
(`"{.verb}"`) in a list. `nav` reaches the runtime as the verb
`nav.<target>`, which pushes the app's navigation stack (§12). A string in
place of the action is `emit` written short: `"on": {"tap": "setpoint.up"}`. `set`
writes each key to the device's own state: bound nodes redraw at once,
and the value is pending as a released drag's is (§6, Drag): it holds until
the server's value equals it, or until the server's value has changed and
about 3 s have passed since the write (`UI-57`). A value
is a literal or an expression over state: `{"set": {"sp": "{clamp(sp + 0.5, 16, 30)}"}}`.
Inside a `repeat` it also reads the tapped instance's `i`, `total` and `binding` names, so alike keys are written once:
`{"type": "repeat", "count": 3, "children": [{"type": "box", "id": "bin", "on": {"tap": {"set": {"bin": "{i}"}}}}]}`
(`UI-51`).
Every expression of one action reads the state from before the action, and
then all its keys are written together (`FMT-16`), so key order means nothing:
`{"a": "{b}", "b": "{a}"}` swaps them. One action writes at
most 16 keys; a key past them is dropped and logged. A drag reserves its keys
when it is pressed, so it never waits on memory as it moves, and a document's
script may add 64 keys: past them, or with no memory left, `lumilang.set` raises
MemoryError. `set` and `emit` may share one action. The emit's verb is
the one built, and once every key is written the emit reports each number the
set wrote, `from` its key, as `on.drag-end` does. Every number is reported,
scratch keys included, so a value the server needs belongs in a key of its own.
`hold` — `"on": {"hold": {"emit": ...}}` — is delivered on a long press; a
node with only `hold` is still a target. `drag`, `drag-end` and
`drag-cancel` are a drag node's own (§6, Drag).

`repeat` (`UI-108`) is a stepper's run: while a `button` is held past a long
press, its action again every 200 ms (600 ms on e-paper), at most 50 times a
hold - the cap that bites is logged. It needs an `on.tap` beside it (a short
press steps once) and refuses `on.hold` (the hold would end the press); the
release after a run is not a tap. The rate is the device's, never the
document's, so a held key cannot flood the server.

```json
{ "type": "button", "id": "up", "text": "+",
  "on": { "tap":    { "set": { "t": "{clamp(t + 0.5, 5, 30)}" } },
          "repeat": { "set": { "t": "{clamp(t + 0.5, 5, 30)}" } } } }
```

A node with `on.tap` or `on.hold` takes a press a finger's width round it
(`UI-64`): `"zone": {"pad": "2mm"}` grows its grab area that far beyond the
drawn box on every side, past its parent's box too; by default a node drawn
under 6.5 mm grows to 6.5 mm (`TOUCH.md`), and `pad: 0` keeps it to its box. It
is hit test only: nothing moves or draws differently. A press on a node's
drawn box (or hit shape, §7) is that node's; one in grab areas only goes to the node whose
centre is nearest, so a keypad's gap between rows belongs to the key the
finger was closer to. A drag says it in `drag.zone`.

**Overlapping touch areas (`UI-57`).** A press is one gesture's and one node's,
decided when the finger goes down, among the nodes whose drawn area holds the
point:

1. The topmost one sets the kind: a tap-only node (`tap`, `hold`, `set`) or a
   node with `drag`. Among the nodes of that kind the one whose box centre is
   nearest owns the press (a shaped node's centre is its box's); a node that
   holds another candidate loses to the inner one, and a tie goes to the one
   drawn later. Grab pads only count when no drawn area holds the point.
2. A tap-only owner with a drag node's drawn area under the point hands the
   press over when the finger moves past that node's `slop` (at least 2 mm,
   so a tap's tremor stays a tap): the drag node, nearest centre among those
   under the point, receives the drag **from the press point**, so a relative
   drag counts the whole travel since the press and an absolute one lands on
   the finger, no jump. The owner then stops looking pressed and reports no
   `tap` and no `hold`. A press that does not move, or is held first, stays
   with the owner; a drag node that gives the press up (a 1-D slider the finger
   left across its axis) leaves the owner a press that no longer taps, as does a
   tap-only owner's press with no drag node under it. A drag node drawn over a tap
   node keeps every press, and a drag node that holds the tap node is its
   container's drag, as before. A press that begins where no node takes a
   press (tap, hold, drag or scroll) belongs to nobody: sliding onto a list or
   a control later starts nothing.

### A press, from touch-down to lift (`UI-197`)

There is no press or release event. A finger on a node with `on.tap` or `on.hold` runs the actions the node
states, in this order:

| when | what happens |
|---|---|
| the finger lands | the node takes the `pressed` state (§5, Looks); nothing is reported |
| 400 ms later, the finger still down | `hold`, once; it ends the press, so the lift reports nothing |
| 500 ms later, then every 200 ms (e-paper: 600 ms, then every 600 ms) | a `button`'s `repeat`, at most 50 steps; after a step the lift reports nothing |
| the finger lifts | `tap`, if it moved less than 2 mm, no `hold` fired and no run stepped, however long it stayed; `pressed` ends |

- Only a `button` runs `repeat`: a `box`, `row` or `col` that states one just taps at the lift.
- The press stays with the node it landed on. A finger that moves 2 mm or more, or a drag's longer `slop`,
  cancels the `tap` and nothing else, whether or not anything scrolls: the node stays `pressed`, `hold` still
  fires, a run goes on and a `toggle` still turns, as a switch is flicked. A finger that slides onto a node does nothing there.
- A press is taken away, and delivers nothing more, when a scroll takes it (the finger moves along an
  axis that a container round the node can still scroll), a drag under the node takes it (above), the
  node's page is left, the node turns `disabled`, another document replaces this one, a theme builds the
  screen again, or the panel reads the stroke as a swipe of its own.
- Of these actions only `tap` marks a release (a drag has `drag-end` and `drag-cancel`, §6). A `hold`, a
  run and a press taken away send nothing as they end, with or without a `script`. A `pressed` key sends
  nothing either, so only a `script` or a Python app can report its release: **Hold to act** (§6, Drag).

`lumilang/examples/button-events/` shows a tap, a hold, a run and a held key, each on the panel. A keypad's
keys follow §12 instead.

### An action starts only from an input (`FMT-16`)

LumiLang describes a screen and answers a person; it never computes on its own. Loops, state and writes never
meet in one reaction: what one input (a finger, a server message), one clock frame or one watcher starts,
with anything its writes start.

- **Only an input runs an action.** `set`, `emit` and `nav` sit on `tap`, `hold`, `repeat`, `submit`, `pull`,
  `swipe`, `dismiss`, a drag's own events, `threshold`, and a control's own `on.change`. A clock
  (`g.uptime`, a repeating look, an `ease`) and a watched `on.change` (a `$`) move paint only; an
  action beside a watched change is refused.
- **Every iteration is capped before it runs.** A `repeat` count is a literal 0-255, an `each` the items of its state array,
  components never recurse, and a held `repeat` runs at the device's rate, at most 50 steps, while the
  finger stays down.

Logic that needs more, such as an action when a time or a value is reached or a countdown that rings,
belongs in the document's `script` (`PLG-102`) or a Python app (`PLG-103`).

A script runs only when something calls it, so a script at rest costs the panel nothing (`PLG-182`).
`lumilang.on(verb, fn)` calls `fn()` when a tap's emit fires. `lumilang.every(ms, fn)` calls `fn()` each time `ms` has
passed, at most 8 timers; the panel sleeps until the earliest is due, and a period under 33 ms is raised to 33 ms
and logged. `lumilang.on_frame(fn)` calls `fn(ms)` once before each frame the panel draws, `ms` being the time since the
frame before (0 the first time). It is one handler: a second call replaces it and `lumilang.on_frame(None)` removes it.
It runs at the rate the screen really draws, never while nothing is drawn or the screen is hidden. Registering it
draws one frame, and a frame whose handler changes a key draws the next, so an animation runs while it moves and
stops when it stops changing anything. After a pause `ms` is long: a step that integrates it should cap it. Only a
document's script has `on_frame`; a Python app has the rest.

```python
import lumilang

x = 0

def step(ms):
    global x
    if x < 100:
        x = min(100, x + ms * 0.05)   # 50 units a second, at any frame rate
        lumilang.set(x=x)

lumilang.on_frame(step)
```

### A touch area may be a shape (`UI-88`)

A touch area is the node's box unless the node says `hit`. A star is touchable
everywhere inside it and nowhere between its arms; a U is a U, not its
bounding rectangle. `hit` is one piece, or an array of pieces whose union is
the area. Every piece is convex; a concave outline is the generator's to cut
up, and `lumilangcheck` refuses one with the instruction to:

```json
{ "type": "box", "id": "u", "width": "20mm", "height": "20mm",
  "on": { "tap": "u.tap" },
  "hit": [ { "shape": "poly", "points": [[0, 0], [25, 0], [25, 50], [0, 50]] },
           { "shape": "poly", "points": [[0, 50], [100, 50], [100, 100], [0, 100]] },
           { "shape": "poly", "points": [[75, 0], [100, 0], [100, 50], [75, 50]] } ] }
```

| piece | fields |
|---|---|
| `poly` | `points`: 3 to 8 `[x, y]`, convex, wound either way, collinear points allowed |
| `circle` | `at`: `[x, y]`; `radius`: a number, percent of the box's *shorter* side, so it is round in any box |
| `ellipse` | `at`: `[x, y]`; `radius`: `[rx, ry]`, percent of the box's width and height |

- **Coordinates** are the same percent of the node's own box as a shape's
  `points` (Coordinates, §5): `[0, 0]` the top-left corner, `[100, 100]` the
  bottom-right. They are plain numbers, to two decimals, from -100 to 200: no
  expression, unit or polar form, and nothing binds, so the area is built once.
  The box clips what lies outside it.
- **Inclusive, whole.** A pixel counts by its centre and an edge is inside, so
  two pieces that share an edge leave no dead pixel on it; overlapping pieces
  are fine. A node without `hit` is unchanged, and `hit` adds nothing to what
  is drawn.
- **One area, one node.** The pieces are not targets: press ownership, tap,
  hold and drag all belong to the node. A stroke that crosses a seam, or
  starts in one piece and ends in another, is one gesture. Leaving the union
  is leaving the box: a tap or hold is lost as it is for a rectangle, and a
  drag keeps the finger as it does for one. A clickable child is still the
  child's, wherever it lies in the box.
- **Caps, each refused by name.** At most 8 pieces and 8 points to a `poly`.
  `lumilangcheck` names the cap and the piece; the panel logs `F102` with a
  code (what, and which piece) and the node keeps its box. A piece that is not
  convex, crosses itself or has no area is `lumilangcheck`'s alone to refuse: the
  panel trusts a checked document, and a bad ring only misshapes its own area.
- **Needs a press** (`on.tap`, `on.hold`, `set` or `drag`), and takes no `zone`:
  the shape is the whole grab area, so a thin one is drawn larger, not padded.
  Not a `when` patch's to carry.
- **Size** is the widest disc the area holds, measured on the glass against the
  floor (`TOUCH.md` rule 1): a rectangle's short side, a circle's
  diameter. A star's thin arm adds nothing, its body counts. Overlap
  (`TOUCH.md` rule 2) is shared area and the gap (rule 3) the distance between
  shapes, not between boxes.
- **Cost.** The LVGL pool is charged 48 B plus 36 B a piece (the most one can take; a quadrilateral takes 18 B);
  a hit test is a few integer multiplications a piece and no allocation.

### A polygon with a press is touchable where it is drawn (`UI-88`)

A `polygon` with `on.tap`, `on.hold`, `set` or a `drag` takes a press exactly where it is
drawn: inside its outline by the even-odd rule, so a star or a U (any ring, concave or
crossing itself, as it fills) is touchable everywhere inside it and nowhere in a notch. It is
the way to make a slanted window or door of an isometric scene tappable or draggable: give
the window polygon the `on` or `drag`, not a box over it.

```json
{ "type": "polygon", "id": "window", "width": 63, "height": 83,
  "points": [[100, 0], [1, 44], [1, 99], [100, 56]],
  "drag": { "y": { "set": "blind", "min": 0, "max": 100, "step": 5 }, "zone": { "pad": "1.5mm" } },
  "on": { "drag-end": "blind.set" } }
```

- **The outline is the laid-out points,** rotated, eased or bound as they are drawn, so the
  area follows them with no rebuild. A node that also states `hit` takes that instead.
- **No default pad.** `zone: {"pad": "1.5mm"}` (`drag.zone.pad` on a drag) inflates the
  outline: a point inside it, or within the pad of an edge, takes the press, past the
  polygon's box and its parent's too. `pad: 0`, or no `zone`, is the exact outline. A box or
  button keeps its 6.5 mm default; a polygon does not, because its drawn size says nothing about
  its box. `uicheck` warns when the widest disc the area (pad included) holds is under 6.5 mm,
  and names `zone.pad`.
- **Overlap.** A press on a polygon's own outline is its own, even inside another target's
  pad. A press in the pads of two targets goes to the one whose box centre is nearer, as for
  boxes. Pads do not move the press: the finger stays where it is, and only the choice of
  node changes.
- **Gestures.** The node owns the press, as a box does: tap, hold and drag are one gesture
  whether it starts in the outline or in the pad, and a drag keeps the finger once it has it.
  The drag reads its value over the polygon's box. A polygon is a leaf, so it has no
  children to claim a press.

**Swipes** belong to the document, not a node. `"on": {"swipe": {"left":
{"emit": "page.next"}, "right": ..., "up": ...}}` names a system edge swipe
by the finger's travel (in from the left edge is `right`, from the right edge
`left`, up from the bottom `up`) and delivers its action instead of system
back or home: a literal `emit`, a `set`, or both. A `set` is a tap's (above):
written on the panel once per committed stroke, no round trip, and an `emit`
beside it reports each number it wrote, `from` its key - `{"set": {"page":
"{page >= 2 ? 0 : page + 1}"}, "emit": "page.show"}`. A panel
announcing no `swipe_set` cap ignores the `set` and sends only the `emit`,
so a server gates on the cap. A direction left out keeps its system meaning. There is
no `down`: the pull-down is the panel's settings. Only edge strokes the
system recogniser claims are forwarded; a stroke inside the screen stays a
scroll. The manifest feature is `swipe`; the tree dump's `@@PANEL` line
carries the claimed map as `swipe`.

### Text entry (`UI-106`)

An `input` is one line of text. A tap opens the panel's keyboard over the screen; enter
submits and closes it, a tap on the dimmed rest of the screen, its close key or system back
closes it and keeps what was typed, unsent. The field takes the `edited` state while its
keyboard is up (§5 Looks).

```json
{ "type": "input", "id": "ssid", "placeholder": "Network name", "value": { "$": "ssid" },
  "max-length": 32, "on": { "submit": "wifi.ssid" } }
```

| Property | Values | Meaning |
|---|---|---|
| `id` | required | Typing survives a rebuild of the same document; a key board focuses it by it |
| `kind` | `text` (default), `password`, `pin`, `number`, `select`, `segmented`, `multiselect` | `password` and `pin` draw a bullet a character and are reported as secret; a `password` shows as typed on the keyboard's top line only, until a tap on that line hides it; `pin` types from a number pad and is text, so `0420` keeps its zero; `number` and the choice kinds are below |
| `value` | text up to 64, or a `$` key | Shown until someone types; a server change shows again after enter. Refused on a `password` |
| `placeholder` | text up to 48 | Shown, muted, while the field is empty |
| `max-length` | 1..64, default 32 | Characters it holds; a key past it does nothing and the keyboard's count says so |
| `min-length` | 0..64, default 0 | Characters enter needs; short of it, enter does nothing and the count turns `danger` |
| `on.submit` | action | An `emit` reports the verb with `value` the text, a JSON string; `nav` navigates; a `set` of literals writes locally. `set` with `emit` is refused |
| `pattern` | `email`, `digits`, `hostname`, `hexadecimal` | A `text` field's shape, checked before enter (`UI-112`): short of it, enter does nothing and the keyboard's top line shows the shape (`name@host.tld`, `0-9`, `a-z 0-9 . -`, `0-9 a-f`) in `danger`. A closed set, not a regular expression |
| `min`, `max` | numbers, default 0 and 100 | A `number` field's range: enter outside it does nothing and the keyboard shows the range in `danger` |
| `decimals` | 0..3, default 0 | A `number` field's places after the point |
| `options` | 2..12 values, or `{value, label}` | A choice field's options (`segmented`: at most 5); a value up to 32 characters, a label up to 24 |

**A number field** (`UI-107`) types on the number pad: digits, delete, a wide 0 and enter, a
point key only where `decimals` is above 0 and a sign key only where `min` is below 0. It
takes one point and no more places than `decimals`. Its `value` is a number, shown with
`decimals` places. Enter reports the number itself - the same emit a slider makes, `value`
a JSON number - when it lies in `min`..`max`, and nothing otherwise. The point is `.` in
every language.

**A choice field** (`UI-109`) holds one of its `options`' values and shows that option's
label (its value when it has none). A `select` opens a list on the keyboard's sheet, one
key per option - one column up to four, two up to eight, three up to twelve - with the
chosen one lit; a pick reports the value as text, like enter on a text field, and closes
the list. A `segmented` field draws every option side by side in itself, the chosen one
filled with the accent (outlined on e-paper); a tap on a segment, or act on a key board
(the next option), reports at once and opens nothing. A server value that is none of the
options shows nothing chosen and is logged; more than 12 options are cut and logged.

A `multiselect` (`UI-110`) holds any of its options: its value is the ticked values joined
by commas, in the options' order (an option value with a comma is refused), and the field
shows their labels joined by ", ". Its list ticks and unticks an option per tap, lit while
ticked, and ends in an OK key that reports the joined values as text - none ticked is an
answer too. Ticked values that would pass 256 bytes are refused and logged.

**The keyboard is the device's.** Its language is a device setting (`en` QWERTY, `de`
QWERTZ, `fr` AZERTY, `it`, `es`), never a document's; each has its accented letters on a
page of their own, and all of them are in the faces every panel carries. Where ten keys
across leave at least 6 mm a key, the keyboard has the familiar rows (letters, accents,
symbols; shift for one capital, held for all, lit while on, the keys showing the case they will type; delete, held to clear); narrower, it is a
phone's multi-tap pad, four keys across, whose taps within a second step through `abc2`
and the language's letters. A PIN gets the number pad on every panel. The keys sit at the
bottom, above a navigation bar, 7 to 10 mm tall. Its top line shows the field's text, a close key and the count.
On a round panel the keyboard takes the whole glass: the close key in a cap at the top, the text line under it, four
rows each as wide as the circle is there, and the count under them, so no key or label leaves the circle.

**Limits, said.** The field holds at most 64 characters; a server value is cut at
`max-length` and cleaned of control characters, each logged. A document holds at most 8
fields. The text is never part of a verb, a state key or an expression. A password's or
PIN's text is reported once, with `secret`, is printed nowhere (`@@FEV` gives its length),
draws as bullets in the field and in every dump, and is wiped from the panel after enter and when its
field goes. The manifest type is `input`, the feature `text_input`, the state `edited`.

Actions are a closed vocabulary the firmware declares: a document selects
behaviour, it cannot ship it. A hostile server can rearrange a panel but not
make it do anything new.

## 8. Validation

Five places, each catching what the others cannot.

**1 · Schema.** `lumilang.schema.json`, JSON Schema: structural, runs anywhere,
the artefact the tests use. `$defs/node` is a closed shape per `type` (a
`oneOf` of twelve, one per node kind above) rather than one bag of
every property any kind takes, so a `box` naming `needle` is refused here
rather than only reported as ignored after the document was sent.

**2 · Capability.** Every type, style key, interaction state, font role,
colour token, action, built-in image and image format must appear in the target's manifest. A document a device cannot fully render
is refused *before it is sent*.

**3 · Budget.** Each kind of widget costs its own bytes of LVGL pool. The
manifest carries `max_nodes` and `pool_bytes`; the validator counts widgets
and bytes as the panel does and refuses either over. `max_nodes` is the
records' own ceiling, 32,767 on every board (a widget is a record in the
panel's heap, not in the pool). A widget costs a 32-bit
board less than a 64-bit build of the renderer, so the table is the board's
unless the manifest says `pointer_bytes: 8`. A parent that holds a page (a child
hidden by `"{KEY != N}"`, with no `when`) has at most 128 children: the validator
refuses a document with a parent over that. The panel itself costs no document
before building it: a load allocates until one allocation would cut into the
memory the panel keeps free for itself, and is then refused whole (F110, with
the bytes asked and the bytes free), everything it took freed and the screen
before it kept. `CAP-1`. The document's *text* has no length limit on
the panel - it is parsed as it arrives and never held (`CAP-6`); its parsed
tree does: at most 65,534 values and 64 KiB of distinct strings, and it is
refused, whole, when its next piece would leave the panel less internal RAM
than a TLS handshake needs.

**4 · Cost.** Not checked before sending: `BUDGET.md` is the authoring guide
for what a document spends, and says which of its rules `lumilangcheck` holds.

**5 · Post-render.** The device replies with what it built:

```json
{ "type": "built", "id": "home", "nodes": 14,
  "ids": ["temp", "plus", "minus"],
  "unknown_types": [], "ignored_props": [], "image_placeholders": [] }
```

The server compares against what it sent. `DEV-5`, generalised: "rendered"
is true when both ends agree on what exists.

## 9. Determinism and motion

A document, a state and a size class produce identical pixels **at a given
tick**. The input is everything §6 can read: state values and every
state-dependent binding (conditional style, bound `hidden`, list length).

A virtualised container (§6) adds one input — which items have nodes depends
on the scroll position — so **the viewport's offset is render state**:
settable from the harness, reported in the tree dump as `offset` beside
`offset_max`, fixed by `render --tick N --seed S`. The item template is
dumped at its own origin from a fixed item, so it is byte-identical at every
offset; `uicheck --extremes` checks that. No time-dependent defaults, no
hash-dependent iteration order, no randomness not from the seed. This is what
makes screenshot comparison a test oracle (`LAB-5`), a requirement on the
renderer as much as the format.

Motion is **declared, classed, halted at a tick for a test — and timed by
a model, not by the document** (UI-35, `lumilang-tools/packages/lumilangcheck/motion.json`; the sibling of
§5's colour model, with the same two readers and the same test holding them
to one answer). A document says what a node *is*, and the change's **role**
follows from that; the one place it may name a curve or a duration is a
binding's own `ease`, below:

| Role | What moved | `colour` | grey / mono / palette |
|---|---|---|---|
| `value` | a bound arc or needle value | 300 ms ease-out | snap |
| `follow` | that value, once retargets arrive at a steady period (a seconds ring) | one period, linear, capped 1 s | snap |
| `state` | a conditional style flipping `background-color`, `color`, `opacity`, `border-color` | 180 ms ease-out | snap |
| `press_down` / `press_up` | the pressed state of a `button`, and of any node with `on.tap`/`on.hold` and a `pressed` look (`TOUCH.md` §6: acknowledged inside 100 ms) | 0 / 120 ms | snap |
| `reveal` | an element's first appearance: opacity in, element *i* among its siblings starting 40 ms × *i* later, everything in by 600 ms | 300 ms ease-out | drawn settled |
| `history` | a trend's newest sample | step | step |
| ambient (`flow`) | particles along a `line`, one loop 6 s → 1 s and one particle → `count` as the bound magnitude rises; a magnitude of zero is a still track | drawn | not drawn |

A reflective or 1-bit panel snaps every role and draws no ambient kind: one
refresh there holds the panel for seconds, so a sweep is not slow, it is
impossible. The device advertises the kinds its class draws (`motion_kinds`);
a document naming a kind the device lacks renders still and is reported, a
kind on a class that draws none is refused by `lumilangcheck`.

Three author-facing words remain. `"transition-property": "background-color"` keeps the
finite class — a paint property eases to its new value and is then settled.
`transition-property` is any property LVGL repaints without a layout pass: `background-color`,
`background-opacity`, `color`, `opacity`, `border-color`, `border-radius`, `stroke-color`, `stroke-width` (`lumilang-tools/packages/lumilangcheck/motion.json`);
`width`, `height`, `padding`, `gap` and `border-width` relayout every frame and are not
transitionable, `arc-color`/`arc-width` live on the indicator part and are not
either. A `pressed` look is timed by its own `while` entry, not by
`transition-property`; a built-in `button`'s pressed, checked and disabled looks and a built-in `slider`'s grown press look are entries of that same list, beneath the node's own, on the same roles. `transition-duration` (ms) overrides the `state` role, capped at 1000;
without it the role's duration holds. A value the device writes itself (a
drag, a `set`) lands in the frame it is written, past any role: the finger
is the motion. A drag lands past an `ease` too; a tap's `set` is timed by
an `ease` it moves, so a switch's eased knob slides. `"motion": {"kind": "none"}` opts one node out of the value role;
`"motion": {"kind": "reveal"}` asks for the element's entrance.

A binding may **ease** its own value (`UI-49`):

```json
{ "type": "bar", "value": { "$": "level", "ease": { "timing-function": "bounce", "duration": 600 } } }
{ "type": "repeat", "count": 16, "binding": { "value": { "$": "levels", "ease": "follow" } }, "children": [] }
```

`ease` sits on a `value`, a `width`, a `height`, an `at` coordinate or a `rotate` (either arm) or a repeat's
`binding` entry; every expression and `points` coordinate reading that
entry's name reads the eased value. `timing-function` is one of `linear`, `ease-in`, `ease-out`,
`ease-in-out`, `overshoot`, `bounce`, `step-end` (default `ease-out`), `duration` is
0-2000 ms (default 300), and `"follow"` sweeps for one update interval (the
`follow` role). Without `ease` a bar, a slider, a size, a position, a `rotate` or a name snaps; an
arc or a needle keeps its role, which `ease` overrides. A reflective or
1-bit panel snaps regardless. A value arriving mid-sweep sweeps on from
where it is. The device keeps one animation per eased binding (per `repeat`
instance), however many widgets read it. An eased `width` or `height` relayouts its parent
on every frame, so `lumilangcheck` warns rather than refuses.

A look (§5, `while`) **moves in and out** (`UI-66`). When the set of entries
that hold changes, each property whose resolved look changed moves from where
it is drawn to its new look, timed by the entry arriving on top - or, when an
entry stops holding, by the one leaving - and an entry that stops holding
moves its properties back to what lies beneath it: the entry below that names
them, else the node's own look. A look is patched in place, never built again -
except on a screen that is built again on every state change anyway: one with
an `each` list (§6, Lists) or `layers` (§11). There each look is
carried across the build by its node instance - no restart, no jump - and
`lumilangcheck` reports the screen whose looks on state keys cost a build per
change. An `each` item's and a sheet's looks are drawn with the item or sheet.

```json
{ "type": "box", "while": [{"state": "{armed}", "background-color": "danger", "duration": 300}, {"state": "{triggered}", "opacity": 40, "repeat": -1, "duration": 600}, {"state": "pressed", "scale": {"to": 92, "duration": 0}, "background-color": "surface-3", "duration": [80, 300], "min": 80}] }
{ "type": "image", "src": "fan", "alt": "Fan",
  "while": [ {"state": "{fan.on}", "rotate": {"from": 0, "to": 90}, "duration": 250, "timing-function": "linear", "repeat": -1, "alternate": false} ] }
{ "type": "box", "on": { "tap": { "emit": "b.go", "scale": 92, "duration": 120 } } }
{ "type": "row", "on": { "change": { "$": "page", "direction": "up", "background-color": "accent" } } }
```

An entry's timing is `duration` (ms, 0 to 2000, `ease`'s own cap, motion.json's `ease_cap_ms`; 0 snaps) and
`timing-function`, the `state` role's when it names none - a `pressed` look's
`press_down` in and `press_up` out. `duration` may be `[in, out]`, timing the
way in and the way back apart (a plain number times both). `min` (ms, 0 to 1000) keeps a
`state`, `$` or `expr` entry on at least that long once it matched, or until
its way in has played if that is longer, so a 30 ms tap plays the whole press;
the condition back inside it simply keeps it on, and a class that does not
animate keeps nothing. lumilangcheck refuses a time outside its range; a document that skipped lumilangcheck is held at the nearest end, counted in
`lumilang_guard().sizes_clamped` and logged, and a time that is no number (an `expr`, a binding) reads as the default the same way. A property may carry its own:
`{"to": v, "from"?: v, "duration"?: ms, "timing-function"?: c}`, so a scale
can snap while a colour fades. An entry with `repeat` plays passes instead of
holding: an integer 1-100 plays that many, then holds where its last pass
ended; `-1` plays for as long as its condition holds. `alternate` steers the
passes: true there and back (each repeat one round trip), false from `from`
to `to` and again from `from` - true by default for `-1`, false for a count.
A pass runs from `from`, by default the look beneath, to `to`. A condition that
drops mid-pass runs back to the start of that pass over the time it had run
(with `[in, out]`, that share of `out`); a one-way loop (`repeat: -1`,
`alternate: false`) has no way back, so it goes on the same way instead, slowing
(`ease-out`) to `to` over the time its pass had left, and the look ends there (the node
then shows the look beneath, on any property): it rests within one pass, and a pass is whatever the author writes - a fan is
`rotate` 0 to 90 over 250 ms, which a four-bladed fan shows as a turn and
finishes within a quarter turn; 0 to 360 finishes the whole turn; an icon that
is not four-fold shows the step from 90 to its rest angle (`UI-67`).
One that holds again mid-way goes on forward from where it is, its count kept -
no restart, no jump. @req UI-67 The phase is counted from the tick the condition turned
true and kept per node instance across a rebuild of the same document, so a
rebuild neither restarts a loop nor jumps a look.

A `tap` or `hold` action, or an `on.change`, may carry a **one-shot motion**
beside its action: look properties and their timing, played from the node's
current look to `to` and back (one round trip; `repeat` counts round trips,
and `-1` is refused - nothing would stop it). A trigger mid-play does not
restart it. An `on.change` with `$` or `expr` watches a state key instead of
the control's own value: a motion only, no action, played when the server
changes the key (never for a document's first state), `direction` `up` or
`down` comparing the new number with the old.

`translate_*` are not a look (a parent layout per frame). A display class
that does not animate snaps every look: a held look to its `to`, a counted
entry to where its passes end, a loop to the look beneath; a one-shot is not
drawn - which the still rule already makes enough. There is **no fixed
count**: a held look is a style value and costs nothing once it is on, and a
property is on the heartbeat only while it moves. What bounds a screen is the
motion that can run at once - repeating entries and watched changes - which
`lumilangcheck` estimates from motion.json `while.cost` (one layer per node,
sized by its box; an image turns and scales by its own transform, a polygon or
line turns through its points, `benchmarks/icon-spin-rotation.yml`) and warns
past the display class's `while.budget`. A glyph turning past 32 px goes soft
and is warned.

**Content a condition picks fades through.** A label's `text` or an image's
`src` may be a pick, written as a conditional `tint` is:
`"{on ? 'On' : 'Off'}"`. When the pick flips, the one
object fades out through its own part opacity, takes the other content at
the midpoint and fades back in, over the `state` role - no second object, no
layer, never two contents at once. An image whose bound `src` names another
built-in, in place of a built-in, does the same (a link, inline data or a placeholder cuts: each holds memory or a slot). A reading - text formatted from a bound value, a
clock, anything the device writes itself - snaps: it is at its new value on
the first frame. There is no default digit roll.

Three layers, kept apart. **Runtime**: every document runs on every display
class and degrades deterministically; nothing about that depends on the
author. **Authoring**: the whole vocabulary is open to everyone; no kind is
discouraged because some panel cannot draw it, and a document never declares
which displays it runs on — that is decided when it lands, like everything
else about the glass. **Feedback**: `lumilangcheck` always says, as information,
what a still render loses; a document that states the goal `"still": true`
(or a check run with `--still`) is held to it: every state key an ambient
kind carries must also reach a still element, because motion may reinforce
a value but never be its only carrier.

The host harness owns the LVGL clock: `render --tick N` is the picture at
exactly N ms with every motion advanced to that point; `--seed S` fixes the
renderer's PRNG (`lumilang_rand()`), the only randomness an ambient kind may
draw on. The default tick is *settled* — past any transition — and that is
what `uicheck` grades.

Whether a gradient, a shadow or a blur is *worth drawing* is not a spec rule:
it is a per-board display-class decision, budgeted by the device and verified
from a screenshot at a tick (`TOUCH.md`, and the design language's own notes).
What the format can express is a separate question, and section 5's `gradient-to`
answers it for a two-stop fill: a document may ask, every class decides what
it draws, and `mono` says what it dropped. A shadow is askable (`shadow-*`,
section 5); a blur of what lies behind a node remains unaskable — `GAPS.md`.

## 10. Forward compatibility

The device cannot be changed. Therefore:

- Unknown node type → visible placeholder, named in `unknown_types`.
- Unknown property → ignored, named in `ignored_props`.
- Unknown style key → ignored, named.
- Unknown major `lumilang` version → whole document refused, with a reason.

Every one degrades **loudly**: a newer server on an older device gives a
visibly incomplete panel and a report naming exactly what was dropped.

A member whose key begins with `_` is a note (`"_doc": "why this is 62%"`): ignored in every object, never reported, and dropped by a sender before it costs a byte (`FMT-6`).

Names are not aliased across versions: a device needs firmware from the same commit as the documents it is sent (`FMT-4`). The one exception is `poc-trend`, the old name of a line's `trend`: Home Assistant and a panel are updated apart, so a panel reads both until the oldest supported version of each knows `trend`, and not before 2027-07-01.

## 11. Layers

Overlays — a confirmation, a bottom sheet — without coordinates:

```json
"layers": [
  { "id": "sheet", "anchor": "bottom", "dismiss": "tap-outside",
    "hidden": "{sheet_open == 0}",
    "on": { "dismiss": { "emit": "sheet.close" } },
    "root": { "type": "col", "class": "card", "children": [ ... ] } },
  { "id": "confirm", "anchor": "center", "dismiss": "button",
    "hidden": "{asking == 0}",
    "root": { "type": "col", "class": "card", "children": [ ..., { "type": "button", "text": "Delete",
              "on": { "tap": { "emit": "confirm.yes" } } } ] } }
]
```

| Field | Values | Meaning |
|---|---|---|
| `anchor` | `top`, `bottom`, `center`, `fill` | Where the sheet sits; it spans the width at top and bottom, takes 80% centred, or everything |
| `dismiss` | `tap-outside`, `button`, `none` | How it goes away: a tap on the scrim runs `on.dismiss` (its `set` written, its verb emitted, as a tap's are); a button inside the sheet; or only a state change |
| `hidden` | binding | Whether it is up — a state key, so showing it is a state update |

A layer is built on the display's top layer over a clickable **scrim** (`bg` at 60 %): it is
modal, a press outside the sheet stops at the scrim, and the app beneath is
untouched. Layers stack in document order (at most `max_layers`, 4), later on
top. The sheet is clickable too, so a press on its padding stays in the
sheet. The sheet paints nothing: the `root` carries the layer's fill, radius
and edge, so a root with no `background-color` sits straight on the scrim, and one
painted `bg` is the scrim's own colour: use a surface (`surface-2`). Give every layer a
control in it that closes it, whatever else dismisses it (`lumilang/test_layer_dismiss.py`).
`dismiss: none` is for a state the app must resolve — a pairing code — and
traps nobody: the system gestures (§12) work over every layer, and a
modal cannot stop `back` or `home`.

**Back on a layer** (`UI-111`): system back - the gesture on a touch panel,
the key on a key board - dismisses the topmost layer shown when its
`dismiss` is `tap-outside`, exactly as a tap on its scrim would: `on.dismiss`
is reported and the state hides it. A `button` or `none` layer is not back's
to close; back goes on to the app, as it always could. An open keyboard
(§7, Text entry) closes before any of this.

The tree dump names `<id>`, `<id>.scrim` and `<id>.sheet`, so `uicheck`
hit-tests overlays like anything else; an app target under a scrim is
*blocked while the layer is up*, not a fault. `lumilangcheck` insists on the way
out: `button` needs a tap inside the sheet, `tap-outside` needs an
`on.dismiss`.

## 12. Navigation and the system chrome

**The way out of an app belongs to the system; an app never draws it.** A
document must not emit `home`, `exit` or `quit`; `uicheck` fails one that
does (`TOUCH.md` rule 18). `back` and `close` stay the app's. The launcher is
the home document. `nav` moves within an app's documents and pushes its stack
(depth 8, `PLUG_NAV_MAX`); system back pops within the app first and leaves
it when the stack is empty; system home pops everything and stops the app
(`cap_keep` state persists); system settings opens over whatever is showing.
The runtime exposes `plug_back_consumed` so an app can answer a back it
handled. A document may claim the back and home *swipes* (`on.swipe`, §7),
and a node its rectangle of the side and bottom strips (`touch-action`, or
being a drag), never the pull-down, so the settings sheet carries a Home
control: home is always one pull-down and one tap away.

How the three verbs reach a finger is a device setting, `nav`, in the
settings sheet:

| Mode | What is drawn | Inset on every document |
|---|---|---|
| `gesture` (default) | nothing; the edge strips of `TOUCH.md` rule 21 | none - a document draws under them; a node may claim one back with `"touch-action": "none"` |
| `buttons` | an opaque bar across the bottom: back, home, settings, each 7 mm | the bar's height, 8 mm |
| `edge` | one pill hugging the bottom edge, 12 x 7 mm, centred | none |

The bar and the pill are one LumiLang document in the runtime's layer
`sys_nav`, shown by its state, tokens only. A tap on the pill goes
home; a hold (`on.hold`) expands the full bar transiently, retracting after a
choice or 4 s. Gestures work in every mode. In `edge` mode nothing is inset
(a full-width inset for a 12 mm tab would waste the bottom of every screen),
so the pill covers whatever sits at the bottom centre and `uicheck` reports
an app target under it as covered (`TOUCH-22`, an error when the centre is
gone). A document is checked in every mode a device can be in; one that only
fits `touch-action` is a finding. On a round panel `buttons` becomes `edge` (a bar
across a chord leaves a crescent that is neither content nor bar). The dump's
`@@PANEL` line carries `nav` and `bar` so a checker grades clipping and the
fold against the viewport the document actually got.

**Keys (`HW-33`, `UI-100`, `UI-101`).** A board with keys or an encoder declares
them with roles (`boards/README.md`); documents do not change. Built today: the
key table below; a
`button`, `on.tap`, `on.hold`, `set`, a `slider`, `arc` or `toggle` with an
`on.change`, a `slider` or `arc` with a `bind`, or a `drag` of one part, is a stop, in tree order (screen, then sheets, then the nav bar),
wrapping (spatial moves do not wrap); a built document focuses its first stop, or
the node with the focused `id` when the same document or sheet is built again;
the focused node takes the `focused` state (§5 Looks) and scrolls into view; the
top shown sheet confines focus (the bar stays reachable) and gives it back to its
opener; act on a `slider`, `arc` or `drag` node is edit mode; the nav bar is one group and a
keypad board forces `buttons`. Not yet built: scroller and carousel stops, a
virtualised list realising its next row, `on.hold` alone as an act, `focus_order`, `focus_group`, `autofocus` and `focusable` (the schema),
the ring (UI-101).

A key is a **short** (under 600 ms, acts on release) or a **hold** (acts once at
600 ms; the release does nothing). No double press, chord, repeat or second hold
tier; two keys down never combine; a key on an off panel only wakes it.

| Roles declared | Short | Hold |
|---|---|---|
| `scan` (1 key) | next | act |
| `step`, `act` | step: next; act: act | step: previous; act: back |
| `prev`, `next`, `act` | previous, next, act | prev/next: 5 stops, no wrap; act: back |
| + `back` | + back | + back: home |
| `up down left right act` | move spatially (Android's weighting; no wrap), act | act: back, unless a `back` key |
| encoder (a knob) | rotate: the value or the focus (below); press: act | press: back |
| `system` (touch board, 1 key) | back | home; no ring |

A **stop** is a node with `on.tap`, `on.hold` or `set`, a `slider`, a `drag`
node, a `toggle`, an `input` (act opens its keyboard, whose keys the ring then walks: the
direction keys spatially, next and previous through every key, act types the key, back
closes it), or a scroller or carousel with no stop inside (its stop pages
it). Not a stop: `disabled`, hidden, `"focusable": false`, under a scrim. Act
performs `on.tap`, or the `on.hold` of a node that has only that. `focus_order`
(number >= 1) sorts a stop before every stop without one, the HTML `tabindex`
rule; `autofocus` picks the first focus; `focus_group` makes a container one
stop that act enters and back leaves (one level; a one-key board's group ends
in a leave stop). Focus scrolls its scroller by whole rows, a virtualised list
realises the next row, the top shown layer confines focus and gives it back to
its opener, and the nav bar of a keyed board (`buttons`, `edge` on a round
panel) is one group, last.

**Edit mode.** Act on a slider or drag node doubles its ring and sets the state
`edited`; next/previous (or rotation) step by `step`, else a twentieth of the
range (on a range at least two wide, whole numbers, at least one); act commits, once; back restores the entry value; going idle cancels. A
one-key board steps up and wraps, a hold commits. On a board with
a knob a `drag` of one part (`x`, `y` or `angle`, its `release` `keep` or `fling`) and a `bind` move as under a
finger: the key is written at each step, and a commit reports `on.drag-end`; a drag of two parts or a `radius` is no
stop. On a board with keys alone no `drag` is a stop yet, and a bound control steps by the twentieth, its key written at the commit.

**A knob.** When a screen or a sheet hands focus to a slider, an arc or a drag node, its first stop, a
turn changes that value at once, with no press before it: a screen with one ring needs nothing
more to work by finger and by knob. The value is reported once the knob has rested 600 ms, as a
finger's release reports it, and the next turn goes on from there. A state from the host before the rest leaves the turned
value, one after it is no person's change. A finger, a sheet that takes the focus and a screen built again end the turn, its value reported. While a turn would change it, before the first click too and
after a finger, the control wears the edit ring and the state `edited`. A press lets go of it, and turning then moves the
focus; another control is taken by a press on it. A control that is the only stop is always
turned. A hold is back, and keeps what was turned.

**Back** is, in order: leave edit mode, leave a group, dismiss a dismissible
layer, pop the app's stack, leave the app; at the launcher nothing (an e-paper
panel draws nothing).

**The ring** is 0.6 mm of `fg` inside the box (at least 2 px), 1.2 mm in edit
mode. A 1-bit panel puts a `bg` band as wide as the ring inside it on a node whose
fill is not paper, draws no pressed state and no hold cue, keeps the ring until a
key moves it, and draws one refresh per key burst. A colour panel grows the ring over a hold
(300 to 600 ms), hides it on a touch or after 10 s, and the next key shows it
and does nothing else.

## 13. Authoring for the budget

Moved to `BUDGET.md`, whole: what a document *costs*, rule by rule, with the
measurement behind each and which of them `lumilangcheck` decides; the docs'
`?page=efficient` budgets a whole screen. Everything above this line is what
a document *means*.

## Appendix: Global keys

Generated from lumilang-tools `globals.json`; edit that, then `python3
tools/globalsdoc.py write`. The time keys come from the panel's own clock in
the zone Home Assistant gives it (`HA-40`). The battery keys come from the
board's own measurement of its cell, taken once per wake before the first
frame on e-paper; a board that measures none feeds `g.batt.present` 0 and
the other keys show their declared defaults (`UI-125`). On the Android app every screen reads the phone's own battery and clock (`APP-35`). The system keys are
the panel's own figures, read once a second and only while the document on
the glass declares one: free internal RAM, its lowest since boot, its largest
free block, free PSRAM, the chip's die temperature (label it "chip", not
the room) and the cores' load; a board or image without a figure leaves its
key at the declared default (`UI-164`).
`g.screen.locked` (contract version 5) is fed by the Android app only, 1
while the phone's lock screen shows the panel and 0 otherwise, so a document
declares 0 and keeps clear of the system's clock when it reads 1 (`APP-12`).
`g.screen.pages`, `g.screen.scroll`, `g.screen.page` and `g.screen.way` are fed by the Android app's wallpaper only: the
launcher's page count, its offset 0..1, the nearest page and the sign of the last page change; 1, 0, 0 and 0 where no
launcher reports (`APP-27`, android/README.md).

<!-- globals table: generated by tools/globalsdoc.py from lumilang-tools globals.json -->
Contract version 5.

| key | type | range | unit | cadence | hysteresis | when unknown | since | stability | notes |
|---|---|---|---|---|---|---|---|---|---|
| `g.time.year` | integer | 2020..2099 | year | minute | none | cleared | 1 | stable | local year |
| `g.time.month` | integer | 1..12 | month | minute | none | cleared | 1 | stable | 1 is January |
| `g.time.day` | integer | 1..31 | day of month | minute | none | cleared | 1 | stable | local day of the month |
| `g.time.weekday` | integer | 0..6 | day of week | minute | none | cleared | 1 | stable | 0 Sunday .. 6 Saturday, as struct tm tm_wday and JavaScript getDay() |
| `g.time.hour` | integer | 0..23 | hour | minute | none | cleared | 1 | stable | local, 24-hour; steps at a DST transition |
| `g.time.minute` | integer | 0..59 | minute | minute | none | cleared | 1 | stable | fed at each minute boundary |
| `g.time.second` | integer | 0..59 | second | second | none | cleared | 1 | experimental | costs a 1 s timer and a patch pass a second, only while a document on the glass declares it |
| `g.time.valid` | integer | 0..1 | flag | minute | none | 0 | 1 | stable | 1 once the clock is synced; 0 before, so a document hides its clock rather than show a wrong one |
| `g.uptime` | integer | 0..4294967295 | ms | frame | none | never | 2 | stable | uptime since boot, a uint32 that wraps to 0 after 2^32 ms (about 49.7 days): reduce it with % before periodic maths; `tick` is its deprecated alias |
| `g.batt.present` | integer | 0..1 | flag | on change | 0 after two failed reads in a row | 0 | 3 | experimental | 1 while the board measures a cell; 0 on a board with no sense line, so a document hides its indicator |
| `g.batt.level` | integer | 0..100 | % | on change, at most once a minute on an LCD; once per wake, before the first frame, on e-paper | a step moves once the reading passes its boundary by 2 points, 3 on e-paper | cleared | 3 | experimental | in steps of 1 while g.batt.est is 0, of 5 otherwise, of 10 on e-paper |
| `g.batt.state` | integer | 0..4 | enum | on change | fed once the readings agree for 10 s | 0 | 3 | experimental | 0 unknown, 1 on battery, 2 charging, 3 full on external power, 4 external power with charge unknown; a board that cannot read charging feeds only 0 or 1 |
| `g.batt.alert` | integer | 0..2 | enum | on change | leaving low or critical takes 3 points above its threshold | 0 | 3 | experimental | 0 none, 1 low (at or below the panel's saver threshold, 20 % preset), 2 critical (8 %); the warning is the document's to show |
| `g.batt.est` | integer | 0..2 | enum | on change | none | 1 | 3 | experimental | how g.batt.level is known: 0 measured (gauge or calibrated counter), 1 estimated from the voltage, 2 learning (counter not calibrated yet; the level is the voltage estimate) |
| `g.sys.heap` | integer | 0..2147483647 | B | second | none | cleared | 4 | experimental | internal RAM free now, the heap DMA and the stacks draw on |
| `g.sys.heap_min` | integer | 0..2147483647 | B | second | none | cleared | 4 | experimental | the lowest internal RAM free since boot: how close the panel came to running out |
| `g.sys.psram` | integer | 0..2147483647 | B | second | none | cleared | 4 | experimental | PSRAM free now; cleared on a board without PSRAM, so a document hides its bar |
| `g.sys.block` | integer | 0..2147483647 | B | second | none | cleared | 4 | experimental | the largest free block of internal RAM: the biggest single allocation that can succeed now; reading it walks the heap with interrupts masked |
| `g.sys.temp` | integer | -40..125 | °C | second | none | cleared | 4 | experimental | the chip's own die temperature in whole degrees, not the room's: label it chip; fed only by an image built with its chip sensor (esp32c3, esp32s3, esp32p4), which no shipped image is: cleared otherwise; the sensor runs only while declared |
| `g.sys.cpu` | integer | 0..100 | % | second | none | cleared | 4 | experimental | the cores' load over the last second, from their idle tasks' run time, averaged over the cores; fed by an image built with run-time statistics, as every shipped image is: cleared otherwise |
| `g.screen.locked` | integer | 0..1 | flag | on change | none | cleared | 5 | experimental | 1 while the phone's lock screen shows the panel, so a document keeps clear of the system's clock; fed by the Android app only: a panel board shows the declared default, so declare 0 |
| `g.screen.pages` | integer | 1..16 | pages | on change | none | cleared | 5 | experimental | the launcher's page count, round(1 / xOffsetStep) + 1 from the offset step it reports; fed by the Android wallpaper only, so declare 1 |
| `g.screen.scroll` | number | 0..1 | fraction | frame, at most every 16 ms while the launcher moves | none | cleared | 5 | experimental | the launcher's xOffset as sent, for a parallax that follows the finger; fed by the Android wallpaper only, so declare 0 |
| `g.screen.page` | integer | 0..15 | page | on change | moves 0.15 of a page past halfway, once nearest for 250 ms | cleared | 5 | experimental | the nearest page, 0 to pages - 1; fed by the Android wallpaper only, so declare 0 |
| `g.screen.way` | integer | -1..1 | sign | on change | none | cleared | 5 | experimental | the sign of the last page change, kept at rest; fed by the Android wallpaper only, so declare 0 |
<!-- end globals table -->
