# button-compare

The native `button` beside a button composed from a `row` and a `label`,
in four rows: at rest, pressed, checked and disabled.

## What this demonstrates

- **A button is a composition.** The composed one is a `row` with
  `on.tap` and a label inside. Its class carries `while` looks: a
  `pressed`, a `checked` and a `disabled` entry, each only colours. While
  one holds, it wins over every base value; with two on, the later in the
  list wins on what it names, so disabled beats checked, which beats pressed.
- **Press motion comes for free.** A tap target with a `pressed` look
  shows it on the first frame and eases back over 120 ms when released.
  On e-paper it snaps both ways.
- **`checked` belongs to the server.** Both Checked buttons take `checked`
  from state. A tap does not flip it: it sends the verb with the value it
  asks for, and the next state sets it. The native button keeps its own
  looks, so its checked and disabled colours are its own.
- **The label inherits.** The composed label has no colour, so it takes
  the row's `color`, pressed or checked included.

## What it costs

Measured directly: 5,032 B live / 6,416 B at its peak of this document's
own memory, plus 19,552 B used / 20,248 B at its own high-water mark of
LVGL's shared pool.

LVGL pool per button, each measured as ten in a column against none (a
64-bit host build; a 32-bit panel's figures are somewhat smaller):

| | per button |
|---|---|
| native `button` with text | 990 B |
| composed, pressed look only | 902 B |
| composed, pressed + checked + disabled looks | 1,038 B |
| composed, no state look | 822 B |

A state look costs its node one style selector, about 45 to 80 B.

## Look at

Two identical columns at rest. In the Pressed row both are one step
lighter. In Checked, the composed button is filled with the accent and
the native one with its own checked colour. In Disabled, the composed
fill fades to 40 % and its label greys.
