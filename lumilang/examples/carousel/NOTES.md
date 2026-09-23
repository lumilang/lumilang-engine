# carousel

A wall panel's room picker: five rooms, one full-width card per swipe.

## What this demonstrates

- **A snap carousel is a container property plus a sizing choice, not a
  new node kind.** `"snap": "child"` on a horizontally-scrolling row, and
  each card sized to the full width of the row it scrolls in.
- **A scrolling axis has no bound to divide**, so cards are sized as a
  percentage of the content box rather than with `grow`/`fill`, which only
  make sense where the parent's size is fixed.
- **Five full-width cards asking for five times the row's own width is
  correct here**, not an overflow bug — sizing children larger than the
  viewport is the whole point of a scrolling, snapping row.
- Tapping a card emits an action naming that room, the same shape any
  tappable element in LumiLang uses.

## Look at

"Rooms" over one full-width card: Living Room's name and "72°F · 3 lights
on" centred on it. The other four rooms exist in the document, one swipe
away, and are deliberately not in the frame.
