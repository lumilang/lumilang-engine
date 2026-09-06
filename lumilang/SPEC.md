# LumiLang — a panel description format

**Version 1 (draft).** Media type `application/vnd.display-fleet.lumilang+json`.

A LumiLang document describes *what a panel shows*, not where its pixels go. The
device owns layout; the server owns intent. That is what lets one document
render correctly on a 240×240 round watch face and an 800×480 dashboard, and
it is the whole reason this format exists rather than LVGL's.

Three things shaped every decision here:

1. **It has to be responsive**, because the fleet is not one panel size.
2. **It has to be validatable before it is sent**, because we have measured
   three separate silent-failure modes in this stack already — a parser that
   accepts nonsense and reports success, a widget pool that truncates without
   error, and an ACL that denies without saying so. Nothing else may join them.
3. **It has to survive a frozen device.** Firmware cannot be reflashed, so an
   old device meeting a new document must degrade *visibly and reportably*,
   never silently.

It is deliberately not the LVGL XML Specification, whose licence forbids
distributing tools that read or write it. LumiLang maps onto LVGL's MIT-licensed
C API instead, and could map onto something else entirely.

---

## 1. Document

```json
{
  "lumilang": 1,
  "id": "home",
  "styles": { "card": { "bg": "surface2", "radius": "1.5mm", "pad": "1mm" } },
  "root": { "t": "col", "children": [] }
}
```

| Field | | |
|---|---|---|
| `lumilang` | required | Format version. A device rejects a major version it does not know. |
| `id` | required | Document name. Stable; used for caching, navigation and reporting. |
| `styles` | optional | Named property bundles, defined once and referenced by nodes. |
| `root` | required | The node tree. |

Documents are self-contained. A device can cache one and render it with no
server present, which is what `DEV-6` requires.

## 2. Nodes

Every node is `{"t": <type>, ...}`. Interactive or bound nodes also carry an
`id`, unique within the document.

```json
{ "t": "button", "id": "plus", "on": { "tap": { "emit": "setpoint.up" } } }
```

Core types in v1:

| Type | Renders as |
|---|---|
| `box` | A container. No layout of its own. |
| `row`, `col` | Flex containers. The only way to arrange children. |
| `spacer` | Consumes free space. `{"t":"spacer"}` is how you push things apart. |
| `label` | Text. |
| `button` | Tappable. Children are its content. |
| `arc` | A value display, and the one leaf that hosts children: they are centred on it, which is what makes concentric rings (§5). |
| `bar`, `slider` | Value displays; `slider` is also an input. |
| `toggle` | Boolean input. |

A device declares the types it understands in its capability manifest. The
server must not send a type the device did not declare — and if one arrives
anyway, the device renders a visible placeholder and names it in its report.
Unknown *properties* are ignored and listed. Neither is ever silent.

**Text.** A `label` is one line, cut with an ellipsis, unless it says
otherwise:

| Property | Values | Meaning |
|---|---|---|
| `overflow` | `ellipsis` (default), `clip`, `wrap` | What happens past the box |
| `lines` | 1..16, default 1 | Lines the label may take; more than one wraps |
| `text_align` | `start` (default), `center`, `end` | Where the text sits in its box |

`overflow: wrap` with `lines: 3` is a three-line description that ends in an
ellipsis on its last line; `lines` alone is enough to turn wrapping on. The
label's box is capped at `lines` line-heights plus its own padding, so a
bound string that grows never pushes its siblings off the panel — the failure
this exists for was a track title that did.

A `button` carries `text` too, and it centres. Anything richer is children.
An `arc` carries both: `text` centres in the ring, and children — typically
more arcs — are centred on it as concentric rings (§5).

## 3. Layout — how responsiveness actually works

**There are no coordinates in LumiLang.** Not `x`, not `y`. A node's position is
a consequence of its place in the tree and its sizing, and that is what makes
one document work at several sizes.

Sizing, on either axis:

| `w` / `h` | Meaning |
|---|---|
| `"fill"` | Take the available space, sharing it with siblings that also fill |
| `"hug"` | Exactly as large as the content needs |
| `"7mm"` | Fixed, in millimetres of glass — the preferred fixed unit |
| *number* | Fixed, in device pixels — the escape hatch |
| `"50%"` | A share of the parent's content box |

**Millimetres are the unit for anything a finger meets or an eye measures.**
A touch target is a property of the hand, not of the framebuffer: 44 px is
6.7 mm on the 2.4" board this project owns and 2.4 mm on a 1.43" round panel
(`TOUCH.md` rule 1). So `w`, `h`, `min_*`, `max_*`, `pad`, `gap` and the
style keys `radius` and `border_w` all accept `"Nmm"`, converted with the
panel's declared density and rounded *up* — a 7 mm floor that rounded down
would be a 6.9 mm floor. Pixels remain for the things that are genuinely
pixels: a 1 px rule, a bar 10 px tall, a value read off a screenshot. The
rounding is one function in `lumilang.c` and one in `uicheck.py`, and a test
keeps them agreeing.

| Say | Not | Because |
|---|---|---|
| `"h": "7mm"` | `"h": 46` | 46 is 7 mm on one panel only |
| `"gap": "2mm"` | `"gap": 13` | the gap is what keeps a mis-aim from firing the neighbour |
| `"pad": "1mm"` | `"pad": 6` | inset is spacing, and spacing is physical |
| `"h": 1` | `"h": "0.15mm"` | a hairline is a pixel |

**Which axis you are on changes what a value means, and the axes swap when a
size class flips a row into a column.** Two rules make one document survive
that — both learned by rendering this document at two sizes and looking at it:

- **On the main axis, `fill` means *share the space with your siblings*** —
  flex-grow, not 100%. Read as 100%, the first child consumes the whole row
  and pushes its siblings off the panel.
- **On the cross axis, containers stretch and leaves hug.** Structure spans
  its parent; a label is the size of its text. Defaulting everything to hug
  collapses a column into a thin strip.

`min_w` / `min_h` / `max_w` / `max_h` bound the result, in millimetres or
pixels. A floor is how a document says "share the space, but never come out
smaller than a finger" — `{"h": "fill", "min_h": "7mm"}` — which neither
`fill` nor a fixed size can express on its own. See `TOUCH.md` rule 1.

**Percent is of the content box, and gaps are added after it.** Two `50%`
children with any `gap` are wider than their row, and the second one is cut
off at the edge — nothing in the flow says so. Shares are therefore written
as `fill` (with `grow` for unequal ones), which divides what is left *after*
the gaps; percent is for a part that must stay a part, a `30%` caption
beside a `fill` slider. `lumilangcheck` warns when siblings' percentages plus a
gap exceed the box.

**Wrapping.** `"wrap": true` on a `row` or `col` lets children that do not
fit start a new line (flex wrap) instead of being cut off. Without it a row
is one line, always, and what does not fit is not shown. Wrapping is for
things whose count varies — chips, a keypad that is three-wide on a compact
panel and five-wide on a wide one — and not for text, which has `lines`.

**Grids: `"cols": 4` on a `row`, when the count is the point.** Wrapping
computes the column count from the glass, and for a keypad that is the wrong
answer. The calculator is the worked example: one document, `wrap: true` and a
key width in millimetres, came out three across in six rows at 320x240 and
167 dpi — `7 8 9` / `/ 4 5` / `6 * 1`, which is not a calculator — six on the
first line at 480x320, and four across only at the one geometry somebody
checked. Two fixes moved the millimetres and each was right on one panel.
**A calculator keypad being four columns is semantic**, a fact about the
calculator and not about the panel, and `cols` is how a document says it.

```json
{ "t": "row", "id": "keys", "w": "fill", "h": "fill", "cols": 4, "gap": "2mm",
  "children": [ { "t": "button", "text": "7", "on": {"tap": {"emit": "d.7"}} },
                "..." ] }
```

Note what is *not* in that: no width, no height, no millimetre, no `when`. The
columns divide the content box evenly after the `gap` is taken out — the same
arithmetic `fill` does on a row, and the one `%` cannot do (see the percent
rule above: four `25%` children with any gap overflow their row).

- **`cols` is honoured on a `row` and nowhere else.** `row` already means
  "children advance along x", so `cols: 4` adds only where the line breaks and
  the reading carries over from `wrap` unchanged. On a `col` it would have to
  mean a second fill order — down a column and then across — and a language
  with two of those is one where a reader has to work out which of them a
  given node is in. The symmetric property for a column would be `rows`, and
  it is deliberately not here: nothing has asked for it, and `wrap` on a `col`
  still does down-then-across.
- **`cols` and `wrap` on the same node is refused**, by `lumilangcheck` and again
  in the report. `cols` *is* the wrap point; a node carrying both states it
  twice and differently, and in practice it is a line somebody forgot to
  delete while migrating.
- **`cols` is patchable in `when`,** which is the point of having it there:
  four on a compact panel and eight on a wide one is one document, and the
  count is *stated* in both rather than inferred in either.

**Inside a grid, `fill` means "fill your cell", and that is the one place the
"containers stretch, leaves hug" rule above does not hold.** Every child is
stretched to its cell unless it states a size on that axis; a child that
states one keeps it and is placed inside the cell, centred by default, with
`justify` placing it horizontally and `align` vertically — the axes those two
words already mean on a row. `justify: "between"` is refused: the columns are
already even, so there is nothing left to distribute.

The default is stretch rather than hug because the cell *is* the layout. A
grid whose children all hugged would look like the ragged wrapping row the
author was escaping, and would put the size back in every child — which is
sixteen `when` blocks on a keypad, which is where this started.

**Row heights follow `h`, and there is nothing new to write.** A grid whose
height is definite — `fill`, a percentage, millimetres, pixels, or the stretch
a container gets on its parent's cross axis — has **equal rows** dividing that
height after the gaps, so a keypad that fills its panel has equal keys and no
dead strip under the last one. A grid that **hugs** has rows as tall as their
tallest child and is the sum of them.

**A scrolling grid takes content rows whatever its `h` says**, and that is the
one place the rule is not simply `h`. A scrolling container's height is its
viewport and not its content, so equal rows would divide the viewport, fit it
exactly, and leave nothing to scroll to — `scroll` on a grid would be a
property that did nothing. Content rows are what make it mean something: the
children state a row height, the rows are that tall, and what does not fit is
one drag away. It is also the only way a keypad keeps 7 mm rows on a panel too
short for four of them, which the bench at 320x240 under a button bar is.

A grid never grows a row to rescue a cell whose content is too tall. With equal
rows the row cannot grow and the content is clipped, which is what every pinned
container does with content that does not fit; with content rows the row grows,
the grid grows with it, and whichever ancestor has a definite height clips that.

**Inside a grid, `min_w` / `min_h` on a stretched child do nothing.** The cell
is applied by setting the child's rectangle outright, so a floor written on the
child is overwritten by it. That is a real loss and it is stated rather than
worked around: a floor belongs on the grid, or the child states a size on that
axis and keeps it, or — the usual answer — the count is what gives way and
`when` states a smaller one. It also means a grid's failure mode when the panel
runs out is a cell that **shrinks**, which `uicheck` sees as a rule 1 finding at
the geometry where it happens; a wrapping row's failure mode is a line that
**re-wraps**, which nothing in this tree can see. Prefer the mistake a checker
can catch.

**Spanning: `"span": 2` on a child**, for the `0` or the `=` that is two keys
wide. Without it the first keypad that wants one goes back to nested rows and
the grid has bought nothing.

```json
{ "t": "button", "id": "k0", "text": "0", "span": 2 }
```

Columns only. There is no row span, and that is a decision rather than an
omission: a column span consumes cells in reading order and can never leave a
hole a later child should have filled, whereas a row span makes a child occupy
cells that later children must walk around — a placement cursor with
backtracking, whose failure mode is a key laid out somewhere nobody can see it
was laid out.

The placement rule is one sentence: **a child whose span does not fit what is
left of the line starts the next line, and the tail of the line it left stays
empty.** That is the only hole the rule can produce, it is deterministic, and
`lumilangcheck` warns when a document produces one, because it is nearly always a
span somebody did not mean.

Two things a grid does not change. A `%` size on a grid child is a share of the
**grid's** content box and not of the cell — a cell is not an object for a
percentage to resolve against — so `fill` is what a document means there, and
`lumilangcheck` warns on the other. And a grid on a round panel lays out into its
container's box like everything else, so the inscribed-square inset belongs on
the grid or an ancestor exactly as it does for a row (`TOUCH.md` rule 13); a
grid that fills a round panel's bounding box puts its corner cells in pixels
the glass does not have.

Two bounds, both stated in `lumilang.c` and re-stated in `lumilangcheck.py`, and both
derived from `TOUCH.md` rule 1 rather than chosen: **at most 12 columns**,
because a thirteenth on the widest panel this project targets is 4.6 mm before
any gap against a 7 mm floor; and **at most 16 rows**, because sixteen rows on
the shortest panel are 11 px each against a 46 px target. A document past
either is refused by the checker, and a renderer that meets one anyway falls
back to the flow and says so in the report and in the tree dump.

**Nothing scrolls unless it says so.** A container is pinned: what is laid out
is what is on the glass, and content that does not fit is content that is not
shown. `"scroll": "y"` (or `"x"`, or `"xy"`) on a `row`, `col` or `box` opts
that one node into moving under a finger.

```json
{ "t": "col", "id": "keys", "h": "fill", "scroll": "y", "children": [ ... ] }
```

The default is off and stays off, because a predictable layout is worth more
than the convenience: a screenshot of a pinned screen is a fact about it, and
a panel where any container might slide is one where a mis-aimed tap moves
something instead of missing visibly. A scrolling node needs an `id` — that is
how its position survives a re-render, and losing it on every refresh is what
makes a scrolling list unusable on a panel that republishes on a timer.

What the device guarantees for a scrolling node, none of it optional: a
visible scrollbar sized in millimetres, no momentum and no elastic overscroll
(§9 requires that a document and a state produce identical pixels, and a view
still moving after the finger has gone has no such state), no chaining to a
parent, and a drag-versus-tap threshold of 2 mm rather than LVGL's fixed 10
pixels. `TOUCH.md` rule 20 is the design side of the same decisions.

**Snapping.** `"snap": "child"` on a scrolling container makes a drag settle
on a child boundary: whichever child is nearest the container's start when
the finger lifts is aligned to it, immediately, with no momentum to carry it
past. A page of keys never rests half-shown. The dump reports `snap` per
widget so a checker can tell a paged list from a free one.

`grow` weights how multiple `fill` siblings divide space (default `1`).
`gap` spaces children; `pad` insets them. Alignment is `align` (cross axis) and
`justify` (main axis), both taking `start` / `center` / `end` / `between`.

**`align` aligns the whole block, not only the items in it.** A flex container
lays its children out in *tracks* - one track when it does not wrap, one per
line when it does - and the cross axis has two questions: where each item sits
within its track, and where the track sits within the container. `align`
answers both, which is CSS's `align-items` and `align-content` moving together.
`"align": "center"` on a `col` whose children are narrower than it therefore
centres them on the panel, and on a wrapping `row` it centres the block of
lines in the container's height as well as centring each child in its line.
The consequence of one property answering two questions is that a document
cannot ask for centred items inside a start-pinned block; if you need that,
put the block in a `box` of its own. A container that says nothing about
`align` keeps the default: items centred in their track, the track at the
start.

```json
{ "t": "row", "gap": "1mm", "pad": "2mm", "align": "center",
  "children": [
    { "t": "label", "text": "Temperature", "w": "hug" },
    { "t": "spacer" },
    { "t": "label", "id": "temp", "text": { "$": "temp_txt" } }
  ] }
```

That row is correct at any width, which is the point.

## 4. Size classes

Flowing handles most differences. It does not handle a round 240×240 needing a
genuinely different arrangement from a wide dashboard. For that, any node may
carry `when` — a patch applied if the device is in that class.

```json
{ "t": "row", "gap": "2mm",
  "when": {
    "compact": { "t": "col", "gap": "0.5mm" },
    "round":   { "hidden": true }
  } }
```

The device computes its own class from its geometry and declares the result in
its manifest, so the server always knows which patches will apply:

| Class | When |
|---|---|
| `round` | The panel is not rectangular |
| `compact` | The short side is under 42 mm — fewer than six 7 mm targets |
| `regular` | The short side is 42–100 mm |
| `wide` | The long side is over 100 mm |
| `portrait`, `landscape` | Orientation |

**The boundaries are millimetres, not pixels,** for the same reason
`TOUCH.md` rule 1's floor is: a pixel boundary is calibrated to whichever
panel the author had. Stated in pixels, `compact` covered both rectangular
boards this project owns — a 2.4" panel and a 3.5" one, 33% apart on the axis
the class measures — so a `when: {"regular": ...}` patch was dead on every
panel here except the 7". It also called the 1.43" round AMOLED `regular`,
a panel with room for three and a half targets. Both are fixed by measuring
the glass instead of the framebuffer.

Classes are additive — a 240×240 round panel is `round` **and** `compact`.
Patches apply in the order listed above, so a later class wins.

The structure stays a single tree. Only properties vary. That keeps the
document reviewable and keeps validation mechanical.

## 5. Styles and tokens

Styles are named bundles, defined once:

```json
"styles": { "card": { "bg": "surface2", "radius": "1.5mm", "pad": "1mm" } }
```

referenced as `"s": "card"` or `"s": ["card", "raised"]`, later wins.

A style reference may be **conditional on state**, in the same comparison
form a `hidden` binding uses (§6):

```json
"s": ["row", { "$": "on", "eq": 1, "then": "lit", "else": "dim" }]
```

`then` and `else` are style references themselves — a name, a list, or
another condition — and either may be omitted. This is how a room's row
lights up when its state says so, without a second node and a pair of
`hidden` bindings that flip between them. The condition is evaluated at
render; a state update re-evaluates it.

### A class carries shape as well as look

A style entry may carry, besides the paint keys, the **layout subset** of a
`when` patch (§4):

```
w  h  min_w  min_h  max_w  max_h  grow  span
gap  align  justify  wrap  cols
lines  text_align  overflow  scroll  snap
```

and its own `when`, so a class can carry its own breakpoints:

```json
"styles": {
  "key": { "bg": "surface", "color": "fg", "font": "md",
           "w": "14mm", "h": "7mm", "min_w": "7mm", "min_h": "7mm",
           "when": { "regular": { "w": "12mm" }, "wide": { "w": "18mm" } } }
}
```

A `when` inside a class takes the same keys the class itself takes, minus
`when`: paint may vary by size class as well as shape.

Four keys a `when` patch admits are **not** admitted in a class, each for a
different reason:

| | why not |
|---|---|
| `t` | what a node *is* is the document's structure, not its appearance. The widget budget (§8) counts the structure without resolving classes, so a class that could change `t` would make a document's cost unknowable from the document. |
| `hidden` | the same: whether a node exists at all. |
| `s` | a class referencing a class is a graph, and this is a list. |
| `pad` | already a style key. |

Nothing about the reference changes. `"s"` still takes a name, a list or a
condition on state; a `when` patch may still swap a class with `s`; a
document that uses none of this is unaffected, and a class that carries
layout is referenced exactly like one that does not.

### Which value wins

A property may now be written in four places. One rule decides, and it is
stated here rather than discovered from a renderer, because a cascade read
out of an implementation is a cascade that differs between implementations.

1. the node's own `when` patch, for the most specific active size class
2. the node's own property
3. the `when` patch of a class the node references, for the most specific
   active size class
4. that class's own property

Levels 3 and 4 are read **per class, from the last name in the `s` list to
the first**: each class answers with its patch if it has one and with its own
value otherwise, and the first class that answers is the answer.

Three consequences, and the reason for each:

**A node beats every class it references.** A class is what several nodes
have in common; the property written on the node is the one thing that node
said for itself, and a shared bundle overriding it would make a class
something a document could not opt out of one key at a time.

**A later class beats an earlier one, whether or not either wrote its value
inside a `when`.** `"s": ["card", "raised"]` already means *raised wins*, and
documents rely on it for paint. A `when` is a refinement of the declaration
it sits in, not a claim on the declarations beside it — so an earlier class's
breakpoint does not outrank a later class's plain value. The alternative
reading, where every class's patch outranks every class's base, would mean
that appending a class to an `s` list stopped being enough to override it,
and that which of two classes won depended on whether the loser happened to
write its value under a breakpoint. That is a rule nobody can hold in their
head while writing a document. CSS reached the same answer for the same
reason: a media query does not change specificity.

**Size classes stay additive, and a later one still wins** (§4), at every one
of the four levels. Within one declaration — the node, or one class — the
most specific active class's patch is the one read.

### An arc is styled by a class, like everything else

An arc is a ring drawn in two halves — the part its `value` has swept and the
part it has not — and until UI-26 a document could reach neither. Seven keys
do, and they are class keys because paint is:

| key | means |
|---|---|
| `arc_color` | the **lit** stroke, the part `value` has swept. Default `accent`. |
| `arc_bg` | the **unlit** stroke, the rest of the sweep. Default `surface3`. Not the same thing as `bg`, which fills the widget's box *behind* the ring. |
| `arc_w` | the weight of both strokes, pixels or millimetres. Default is the device's. |
| `arc_from`, `arc_to` | where the sweep starts and ends, in degrees clockwise from three o'clock. Default 135 and 45 — the 270° gauge with the gap at the bottom. |
| `arc_knob` | whether the dot at the leading end is drawn. Default `true`. |
| `arc_mode` | `normal` (default), `reverse`, `symmetrical`. |

**`arc_from` equal to `arc_to` is the full circle**, starting there. That
spelling exists because a ring is the commonest shape and the one v1 could not
draw at all: two angles cannot otherwise say "all of it", and a separate
boolean would be a fourth way to write an angle. `arc_to` below `arc_from`
wraps past 360, so `315`/`45` is the 90° across the top. Writing one of the
pair and not the other leaves the other end at the device's default;
`lumilangcheck` warns, because that is the one way left to get a sweep nobody
asked for.

```json
"styles": {
  "halo": { "arc_color": "accent", "arc_bg": "accent_container",
            "arc_w": "1.5mm", "arc_from": 270, "arc_to": 270,
            "arc_knob": false }
}
```

That class is a lit tube on a warm track — one widget where a document
previously stacked five bordered `col`s to fake a ring.

**An arc may carry children, and they are centred on it.** An arc's content
box is a disc, so concentric is the only placement that means anything, and it
is what makes hours, minutes and seconds three rings on one dial:

```json
{ "t": "arc", "s": "hours", "value": 7,
  "children": [ { "t": "arc", "s": "minutes", "w": "80%", "h": "80%" } ] }
```

An arc is *not* a container for that: it does not stretch on the cross axis,
it does not scroll, and `each` stays a container's. It hosts children and
centres them, and that is all.

### What a class costs

A class is a saving in the **document**, not on the glass. The renderer writes
a class's paint onto each node that references it, exactly as it did when a
class carried paint alone, and a class's `w` reaches a node through the same
call the node's own `w` would have used. What a document stops paying for is
the repetition: the geometry block written once instead of once per node, in a
parsed document the renderer keeps resident for as long as its widgets are up.

So hoisting a repeated block into a class does not change what the screen
costs in the widget pool, and it is not meant to. It changes what the document
costs, and that is the number to measure — on a document that has actually
been hoisted, against the same document flat.

Paint reaches a widget through `s` or not at all: **no node property is a
colour, a font, a border or a radius.** So how many classes to split a look
into is a cost question and not a format one; the arithmetic is in
`BUDGET.md`, "When a property belongs in a class".

### Colour: a token is a name, not a colour

A colour in a document is a **token** — a name out of a closed set of sixteen —
or, rarely, a hex literal.

```
bg  surface1  surface2  surface3  outline  muted  fg
accent  on_accent  accent_container  on_accent_container
ok  warn  danger  heat  cool
```

The first seven are the neutrals. `bg` is the page; `surface1`, `surface2` and
`surface3` are cards on it, each a measurably lighter (or darker) tint than the
last; `outline` is a hairline; `muted` is secondary text and `fg` is text.
Depth is that ladder and nothing else — a card is a tint, not a border and not
a shadow. The accent four are a family: the accent, what goes legibly on it,
a quieter container of it, and what goes on that. The last five are fixed
meanings, and they are fixed on purpose: `warn` is not seedable, because a
person who chose a green theme did not choose a green warning.

Five more names are **aliases** for tokens that already exist, for a document
that would rather say what a thing means than which colour it wants:
`state_on` (`accent`), `state_off` (`muted`), `state_unavailable` (`outline`),
`state_heating` (`heat`), `state_cooling` (`cool`). `surface` is an alias for
`surface1`, kept because it is the name every document written before the
ladder uses.

**The device decides what a token is, and it derives rather than looks up.**
One seed colour — one thing a person picked, or the dominant hue of a room
photograph — becomes all sixteen, in OKLCH, gamut mapped into sRGB by shrinking
chroma and never lightness. The derivation is
`panel/main/theme/lumilang_theme.c` on the device and `lumilang/theme.py` on a host,
and `lumilang/test_theme.py` holds the two to the same bytes.

**The derivation happens ON the panel's lattice, not into it and then onto
it.** What the panel can show *is* the token: a colour that only exists at 24
bits is not a colour anybody sees, so the ideal OKLCH value is an intermediate
and never the answer. Each token is placed by evaluating its floors on the
**representable** value and walking its lightness — the coordinate every floor
is stated in — until the representable value satisfies them, against partners
that are already lattice points themselves. `surface3` is the nearest
representable colour a full ladder step from the *snapped* `surface2`;
`on_accent` is the nearest representable near-black or near-white that reaches
its floor on the *snapped* `accent`, because that pair is what a person
actually looks at. The floors and the ladder therefore hold by construction
rather than by inspection, and no source constant has to be hand-tuned until a
snap happens to land clear of one.

The walk is a fixed count of fixed steps, nearest first, positive before
negative on a tie: no tolerance, no convergence test and no optimiser, because
the two implementations have to take the same path and land on the same byte
on two compilers. **A floor no representable colour can reach is refused, and
the refusal names the token, the constraint, the floor and the display class.**
Returning the closest miss is not an option — a near miss nobody is told about
is how a hand-made table starts.

Three **modes**: `dark`, `light` and `night`. Dark and light follow the seed;
night is amber for every seed and every house style, because a seed that made
the room blue at noon must not make it blue at three in the morning. Every
token exists in every mode. A document that needs a mode-specific colour is
a document that has misunderstood this: mode is a table swap, and it happens
underneath.

Four **display classes**, which are a property of the panel and not a
preference: `colour` (any 565 screen), `grey` (4-bit e-paper), `mono` (1-bit
e-paper, and the high-contrast accessibility theme on an LCD) and `palette`
(colour e-paper, where the inks are fixed and few). The same document is
correct in all four, which is the point, but the model does not pretend: a
reflective panel has no night mode — there is nothing emitting to turn down —
and a 1-bit panel has no surface ladder, so on those the renderer draws a
hairline where it would otherwise have drawn a tint.

Every derived set is checked before it is used, on the snapped values: APCA
`Lc` and a WCAG 2 ratio for eighteen text pairs, and the surface ladder for a
step big enough to survive the panel's own quantisation. `lumilang/uicheck.py`
runs the same check on a real screen, where it can also see whether the
*document* named a readable pair — four tokens exist to be read (`fg`, `muted`,
`on_accent`, `on_accent_container`) and the other twelve are marks. A label
coloured `accent` looks fine in dark mode and is unreadable at night, and that
is a finding rather than a matter of taste.

A hex literal (`"#4fa3ff"`) still works, for the one thing that genuinely is a
colour rather than a role — a brand mark, the mount around a photograph. It is
also the only way a document can look wrong at night, so `lumilangcheck.py` warns
on it.

### Type: six roles, and the device owns the sizes

Fonts are **roles**, never pixel sizes:

```
caption   label   body   title   numeral   display        (+ icon, icon_fill)
```

`caption` is a line under a tile, `label` sits on a control, `body` is text,
`title` heads a screen, `numeral` is the reading in a dial and `display` is the
time on an idle clock. A device maps roles to the faces it has, at sizes it
derives from its own physical size class — asking for a size the device does
not carry is a whole class of bug the format simply does not permit, and
asking for a *pixel* size is how one document ends up correct on one panel.

`xs`, `sm`, `md`, `lg` and `xl` are the names documents used before the roles
existed and still resolve, onto `caption`, `label`, `body`, `title` and
`title`. They are aliases, not a second ladder. One consequence is worth
stating: sizes now come from the size class, so `xl` on a compact panel is
22 px where it used to be a hard-coded 28.

Digits are **tabular** in every face — every digit the same width. Proportional
digits are why a stock clock twitches once a minute, and it is not a detail a
document can fix.

Text with no style takes the `fg` token and the `body` role. A document should
not have to say the obvious thing on every label.

A person's preference for larger text is a device setting, not a document
property: `lumilang_set_scale()` steps every role up or down the ladder (1.25
per step, so 1.25 reads `body` as `title`, 0.8 as `label`), and the document
does not know. Millimetre sizes are not scaled — a 7 mm target is a fact about
the finger, and a preference for bigger text is not a preference for a bigger
thumb. A label whose box is sized in pixels to fit `body` will not fit
`title`; size boxes in lines (`lines`) and floors (`min_h`), not in pixels.

## 6. State binding

Layout changes rarely; values change constantly. They travel separately, and a
value update is a few bytes rather than a document.

Any value property may be a **binding** instead of a literal:

```json
{ "t": "label",  "text":  { "$": "temp_txt" } }
{ "t": "arc",    "value": { "$": "setpoint", "min": 5, "max": 30 } }
{ "t": "box",    "hidden": { "$": "heating", "eq": 0 } }
```

`{"$": "key"}` binds to a state key. Comparison forms — `eq`, `ne`, `gt`, `lt`
— produce a boolean, for `hidden` and `disabled`.

State keys are declared by the server with a type and a default. **A restored
document with no fresh state shows declared defaults, never a stale reading and
never a placeholder** — the failure `DEV-7` exists to fix.

### Lists

A container may be built once per item of a state array:

```json
{ "t": "col", "id": "rooms", "scroll": "y", "snap": "child",
  "each": { "$": "rooms", "max": 8 },
  "children": [
    { "t": "button", "s": ["row", { "$": ".on", "eq": 1, "then": "lit", "else": "dim" }],
      "text": { "$": ".name" }, "on": { "tap": { "emit": { "$": ".verb" } } } }
  ] }
```

The one child is the **template**. Inside it, a binding whose key begins with
`.` reads the current item (`.name`), and a plain key still reads the state.
`emit` may be bound this way, so a list of rooms emits `room.kitchen` rather
than one verb for every row. `max` (default 16, at most the device's
`each_max`) caps the rows built: items past it are dropped, counted in the
report as `truncated`, and logged — never silently. A list whose
length changes is a state update, not a new document: the container is
rebuilt with the new count and everything else stays put.

#### The container builds the viewport, not the list

An `each` container is **virtualised**: the renderer instantiates the items
inside the viewport plus `margin` either side, and rebinds those objects as the
viewport moves. A document that says "repeat this row for each item" is already
declaring what it wants; taking it literally is what made a list of forty rooms
cost forty rooms' worth of pool for the six that were on the glass.

Three properties, and they are the requirement rather than the implementation:

- **The widget count is proportional to the viewport, not to N.** That is what
  makes a scrolling remote, a launcher with thirty apps and a scan with a
  hundred hosts possible on the same 128 KB.
- **Identity does not travel.** A recycled object is reset to the template
  before it is rebound — pressed, focused, checked, all of it. A key that
  scrolls out and comes back must not still look pressed, and a row must not
  hand its focus to whatever occupies its object next. `id`s are `<id>_<n>` for
  the item's **logical** index, so a recycled object changes name with the item
  it shows and an `@@FEV` always names a list position.
- **It is deterministic.** See §9: the viewport's offset is render state.

**When to reach for an `each` at all is a cost question and not a format one:
`BUDGET.md` rule 4**, which has three measured crossovers rather than one.

`overflow` on the `each` says what the viewport *does* when the list does not
fit — `scroll` slides, `page` jumps — and an author does not normally write it,
because it is defaulted from the display class. On an LCD a collection is a
scroller; on e-paper every scroll is a full refresh, so the same collection
paginates. The precedent is `nav`, where a round panel refuses `buttons` and
falls back to `edge`, logged rather than silent. `#41` owns that policy; this
is the property it sets.

What it does **not** change is what gets realised. A paged container realises
the current page and nothing else, for the same reason and with the same
benefit as a scroller realising its window — the rule is about what the
viewport shows, not about how the viewport moves. There is one mechanism, and
`overflow` picks what `offset` counts in.

**A document may not encode a page count or a grid size.** It declares the
items; the container fills the space it has. A 3x3 grid of keys is wrong on a
480x320 panel and wrong again on a seven-inch one, and the only thing the
document actually knows is that it has twenty-seven keys and they are all
equal. `wrap` and millimetre sizes already do the rest: a wrapped row of 7 mm
keys puts as many on a line as the glass allows, at every geometry, with no
page count anywhere. `fixtures/each_paged.lumi.json` is that shape.

`margin` is how many items either side of the viewport are built ahead of being
shown, so that a row exists before it is needed rather than being built during
the frame that reveals it — which is the moment the panel can least afford it.
One row for a scroller. Zero for a pager, because a page turn is a full refresh
the panel is already paying for and there is no frame to protect.

The budget (§8) counts the template once per `max`, because that is what the
pool sees. **That arithmetic is what virtualisation retires**, and it has not
been retired yet: until the renderer builds windows rather than lists, `max` is
still what gets built, so `lumilangcheck` still counts it. Over-counting refuses
documents that would fit; under-counting accepts documents that would exhaust
the pool silently, which is the failure `CAP-1` exists to prevent. So the
conservative count stays until the thing it is conservative about is true.
`UI-15` in the register carries which half has landed.

## 7. Actions

```json
{ "t": "button", "id": "plus", "on": { "tap": { "emit": "setpoint.up" } } }
```

| Action | Effect | Round trip? |
|---|---|---|
| `emit` | Report to the server, with a name it chose | Yes |
| `nav` | Load another cached document | **No** |
| `set` | Write a local state key | **No** |

Navigation and local state resolve on the device, so screen changes never wait
on the network. Only actions with real side effects cost a round trip.

What the renderer does with each today, so that a document is not written
against a promise: `emit` is delivered to the plugin as written, and may be
bound (`{"$": ".verb"}`) inside a list. `nav` is delivered to the runtime as
the verb `nav.<target>`, which is what pushes the app's navigation stack
(§12). `set` is accepted by the schema and **not implemented**: a node
carrying it is counted in `ignored_props` and logged, and `lumilangcheck`
refuses it against a manifest that does not list `set` among its actions.
A tap on a node may also carry `hold` — `"on": {"hold": {"emit": ...}}` —
delivered on a long press; a node with only `hold` is still a target.

Actions are a closed vocabulary the firmware declares. A document cannot ship
behaviour; it selects from what the device already knows how to do. That is a
security property as much as a design one — a wrong or hostile server can
rearrange a panel but cannot make it do anything new.

## 8. Validation

Validation happens in five places, and each catches something the others cannot.

**1 · Schema.** `lumilang.schema.json` is JSON Schema. Structural, mechanical,
runs anywhere, and is the same artefact the tests use.

**2 · Capability.** Every type, style key, font role, colour token and action
in the document must appear in the target device's manifest. This is the check
that keeps a frozen fleet working: a document that a device cannot fully render
is refused *before it is sent*, not discovered afterwards.

**3 · Budget.** Nodes cost memory — measured at roughly 800 bytes of LVGL pool
per widget, with the pool exhausting silently. The manifest carries
`max_nodes`; the validator counts and refuses. `CAP-1`, closed by arithmetic.

**4 · Cost.** The three checks above ask whether a document is *correct*.
This one asks what it will *spend*: the parsed document, its string copies and
the text the renderer retains, priced at the target's own allocator, against
the manifest's optional `doc_dram_bytes` — what the device is willing to lend
one document of its internal DRAM. Absent that key it reports the figure and
refuses nothing, because a ceiling a validator invented for itself would be a
preference. **`BUDGET.md` is the authoring guide these rules come from**, and
every rule there that a machine can decide is one of `lumilangcheck`'s.

**5 · Post-render.** The device replies with what it actually built:

```json
{ "t": "built", "id": "home", "nodes": 14,
  "ids": ["temp", "plus", "minus"],
  "unknown_types": [], "ignored_props": [] }
```

The server compares against what it sent. `DEV-5`, generalised: "rendered" is
only true when both ends agree on what exists.

## 9. Determinism and motion

A document, a state and a size class must produce identical pixels **at a
given tick**. The input to that rule is everything §6 can read: the state
values, and with them every state-dependent binding — a conditional style, a
bound `hidden`, a list's length — so two renders with the same state agree and
two with different state are allowed not to.

A virtualised container (§6) adds one input, because which items have nodes at
all depends on where the container is scrolled. So **the viewport's offset is
render state**: settable from the harness, reported in the tree dump as
`offset` beside `offset_max`, and part of what `render --tick N --seed S` fixes.
A virtualised list whose contents depend on where it happens to be scrolled is
a test that passes differently on Tuesdays. The item template is dumped at its
own origin and from a fixed item, so it is byte-identical at every offset —
which is a check as much as a convenience, and `uicheck --extremes` makes it
one. No time-dependent defaults, no
iteration order that depends on hashing, no randomness the renderer did not
get from a seed. This is what makes screenshot comparison usable as a test
oracle (`LAB-5`), and it is a requirement on the renderer as much as the
format.

Determinism comes from the tick, not from forbidding motion. Motion is
**declared, classed, and halted at a tick for a test**:

| Class | Property | Settles? | Rendered today |
|---|---|---|---|
| transition | `"transition": {"prop": "bg", "ms": 180}` | yes — finite, then still | yes, as an LVGL style transition on `bg`, `color`, `opa`, `border` |
| ambient | `"motion": {"kind": "rain", ...}` | never | no kind yet: declared, counted (`motion_declared`), drawn still |

The host harness owns the LVGL clock: `render --tick N` produces the picture
at exactly N ms with every transition advanced deterministically to that
point, and `--seed S` fixes the renderer's PRNG (`lumilang_rand()`), the only
randomness an ambient kind may draw on. The default tick is *settled* — past
the end of any transition (`ms` is capped at 1000) — and that is what
`uicheck` grades: a target still easing into place is not yet where a finger
will find it. A device declares the ambient kinds it draws in its manifest
(`motion_kinds`); a document that names one the device lacks renders still
and is reported, not refused.

Effects that are not motion — gradients, shadows, blur — are not spec rules
either way: they are per-board display-class decisions, budgeted by the
device and verified from a screenshot at a tick (`TOUCH.md`, and the design
language's own notes).

## 10. Forward compatibility

The device is the part that cannot be changed. Therefore:

- Unknown node type → visible placeholder, named in `unknown_types`.
- Unknown property → ignored, named in `ignored_props`.
- Unknown style key → ignored, named.
- Unknown major `lumilang` version → whole document refused, with a reason.

Every one of these degrades **loudly**. A newer server talking to an older
device produces a panel that is visibly incomplete and a report that says
exactly what was dropped — which is the difference between a bug you find in
testing and one you find in the field.

## 11. Layers

A document may carry overlays — a confirmation, a bottom sheet of options —
without coordinates, as **layers**:

```json
"layers": [
  { "id": "sheet", "anchor": "bottom", "dismiss": "tap-outside",
    "hidden": { "$": "sheet_open", "eq": 0 },
    "on": { "dismiss": { "emit": "sheet.close" } },
    "root": { "t": "col", "children": [ ... ] } },
  { "id": "confirm", "anchor": "center", "dismiss": "button",
    "hidden": { "$": "asking", "eq": 0 },
    "root": { "t": "col", "children": [ ..., { "t": "button", "text": "Delete",
              "on": { "tap": { "emit": "confirm.yes" } } } ] } }
]
```

| Field | Values | Meaning |
|---|---|---|
| `anchor` | `top`, `bottom`, `center`, `fill` | Where the sheet sits; it spans the width at top and bottom, takes 80% centred, or everything |
| `dismiss` | `tap-outside`, `button`, `none` | How it goes away: a tap on the scrim emits `on.dismiss`; a button inside the sheet; or only a state change |
| `hidden` | binding | Whether it is up — a state key, so showing it is a state update |

A layer is built on the display's top layer, the way the settings sheet is,
over a **scrim** that is clickable: a layer is modal, a press outside the
sheet stops at the scrim whether or not the scrim does anything with it, and
the app underneath is untouched. Layers stack in document order (at most
`max_layers`, 4), later on top. The sheet itself is clickable too, so a press
on its padding stays in the sheet rather than dismissing it through the scrim.
`dismiss: none` is for a state the app must resolve — a pairing code — and it
still does not trap anybody: the system gestures (§12) work over every layer,
and a modal cannot stop `back` or `home` from reaching the runtime.

The tree dump names the parts — `<id>` for the holder, `<id>.scrim`,
`<id>.sheet` — so `uicheck` hit-tests overlays like anything else: an app
target under a scrim is reported as *blocked while the layer is up*, which is
what a modal is for, not a fault. `lumilangcheck` insists on the way out:
`button` needs a tap inside the sheet, `tap-outside` needs an `on.dismiss`.

## 12. Navigation and the system chrome

**The way out of an app belongs to the system, and an app never draws it.**
A document must not emit `home`, `exit` or `quit`; `uicheck` fails one that
does (`TOUCH.md` rule 18). `back` and `close` remain the app's — they move
within it. The launcher is the home document. `nav` moves within an app's own
documents and pushes its navigation stack (depth 8, `PLUG_NAV_MAX`); a system
back pops within the app first and leaves the app when the stack is empty; a
system home pops everything and stops the app (what it declared under
`cap_keep` persists); system settings opens over whatever is showing. The
runtime exposes `plug_back_consumed` so an app can answer a back it handled
itself, and exposes **no** way to suppress home: an app that could switch it
off could trap somebody.

How the system's three verbs reach a finger is a device setting, `nav`, in
the settings sheet and stored with the other device preferences:

| Mode | What is drawn | Inset on every document |
|---|---|---|
| `gesture` (default) | nothing; the edge strips of `TOUCH.md` rule 19 | the strips' safe area only |
| `buttons` | an opaque bar across the bottom: back, home, settings, each 7 mm | the bar's height, 8 mm |
| `edge` | one pill hugging the bottom edge, 12 x 7 mm, centred | none |

The bar and the pill are themselves a LumiLang document, rendered by the
runtime onto the top layer under a holder named `sys_nav`, using tokens only.
A tap on the pill goes home; a hold on it (`on.hold`) expands the full bar
transiently, which retracts after a choice or 4 s. Gestures keep working in
every mode. In `edge` mode nothing is inset — a full-width inset for a 12 mm
tab would waste the bottom of every screen — so the pill covers whatever a
document put at the bottom centre, and `uicheck` reports an app target under
it as covered (`TOUCH-22`, an error when the centre is gone). A document is
checked in every mode a device can be in, and one that only fits in `gesture`
mode is a finding. On a round panel `buttons` is refused and becomes `edge`:
a bar across a circle's chord leaves a crescent below it that is neither
content nor bar, and the pill at the bottom of the circle is the natural
shape. The tree dump's `@@PANEL` line carries `nav` and `bar` so a checker
grades clipping and the fold against the viewport a document actually got.

## 13. Authoring for the budget

Moved to `BUDGET.md`, whole: what a document *costs*, rule by rule, with the
measurement behind each and which of them `lumilangcheck` decides. Everything
above this line is what a document *means*.
