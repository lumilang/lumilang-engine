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
  "styles": { "card": { "bg": "surface", "radius": 10, "pad": 8 } },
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
| `arc`, `bar`, `slider` | Value displays; `slider` is also an input. |
| `toggle` | Boolean input. |

A device declares the types it understands in its capability manifest. The
server must not send a type the device did not declare — and if one arrives
anyway, the device renders a visible placeholder and names it in its report.
Unknown *properties* are ignored and listed. Neither is ever silent.

## 3. Layout — how responsiveness actually works

**There are no coordinates in LumiLang.** Not `x`, not `y`. A node's position is
a consequence of its place in the tree and its sizing, and that is what makes
one document work at several sizes.

Sizing, on either axis:

| `w` / `h` | Meaning |
|---|---|
| `"fill"` | Take the available space, sharing it with siblings that also fill |
| `"hug"` | Exactly as large as the content needs |
| *number* | Fixed, in device pixels |
| `"50%"` | A share of the parent |

**Which axis you are on changes what a value means, and the axes swap when a
size class flips a row into a column.** Two rules make one document survive
that — both learned by rendering this document at two sizes and looking at it:

- **On the main axis, `fill` means *share the space with your siblings*** —
  flex-grow, not 100%. Read as 100%, the first child consumes the whole row
  and pushes its siblings off the panel.
- **On the cross axis, containers stretch and leaves hug.** Structure spans
  its parent; a label is the size of its text. Defaulting everything to hug
  collapses a column into a thin strip.

`min_w` / `min_h` / `max_w` / `max_h` bound the result, in device pixels.
A floor is how a document says "share the space, but never come out smaller
than a finger" — `{"h": "fill", "min_h": 44}` — which neither `fill` nor a
fixed size can express on its own. See `TOUCH.md` rule 1.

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

`grow` weights how multiple `fill` siblings divide space (default `1`).
`gap` spaces children; `pad` insets them. Alignment is `align` (cross axis) and
`justify` (main axis), both taking `start` / `center` / `end` / `between`.

```json
{ "t": "row", "gap": 8, "pad": 12, "align": "center",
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
{ "t": "row", "gap": 12,
  "when": {
    "compact": { "t": "col", "gap": 4 },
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
"styles": { "card": { "bg": "surface", "radius": 10, "pad": 8 } }
```

referenced as `"s": "card"` or `"s": ["card", "raised"]`, later wins.

Colours are either a hex literal (`"#4fa3ff"`) or a **theme token**
(`bg`, `surface`, `fg`, `muted`, `accent`, `warn`, `danger`) resolved by the
device. Tokens are preferred: they keep a fleet visually coherent and let a
device theme itself for its own panel.

Text with no style takes the `fg` token and the `md` role. A document should
not have to say the obvious thing on every label.

Fonts are **roles**, never pixel sizes: `xs`, `sm`, `md`, `lg`, `xl`. A device
maps roles to the faces it actually has. Asking for a size the device does not
carry is a whole class of bug the format simply does not permit.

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

Actions are a closed vocabulary the firmware declares. A document cannot ship
behaviour; it selects from what the device already knows how to do. That is a
security property as much as a design one — a wrong or hostile server can
rearrange a panel but cannot make it do anything new.

## 8. Validation

Validation happens in four places, and each catches something the others cannot.

**1 · Schema.** `lumilang.schema.json` is JSON Schema. Structural, mechanical,
runs anywhere, and is the same artefact the tests use.

**2 · Capability.** Every type, style key, font role, colour token and action
in the document must appear in the target device's manifest. This is the check
that keeps a frozen fleet working: a document that a device cannot fully render
is refused *before it is sent*, not discovered afterwards.

**3 · Budget.** Nodes cost memory — measured at roughly 800 bytes of LVGL pool
per widget, with the pool exhausting silently. The manifest carries
`max_nodes`; the validator counts and refuses. `CAP-1`, closed by arithmetic.

**4 · Post-render.** The device replies with what it actually built:

```json
{ "t": "built", "id": "home", "nodes": 14,
  "ids": ["temp", "plus", "minus"],
  "unknown_types": [], "ignored_props": [] }
```

The server compares against what it sent. `DEV-5`, generalised: "rendered" is
only true when both ends agree on what exists.

## 9. Determinism

A document plus a size class must produce identical pixels every time. No
implicit animation, no time-dependent defaults, no iteration order that depends
on hashing. This is what makes screenshot comparison usable as a test oracle
(`LAB-5`), and it is a requirement on the renderer as much as the format.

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
