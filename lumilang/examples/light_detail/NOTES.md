# light_detail

A ceiling light whose controls show only while it is on: the brightness
track writes `lvl` under the finger, an "Off" badge shows at 0 and a detail
panel (colour temperature, three scenes, the power the server reports) at 1
and above, each by its own `hidden`.

## What this demonstrates

- **A drag that crosses a `hidden` threshold.** Taking the light to 0 and
  back flips both subtrees while the finger is down (UI-57); each flip
  touches only its own subtree (#1639).
- **A subtree hidden again is kept.** Once built, the detail panel stays
  built while hidden and shows again without a build (#1769), so dragging
  across 0 and back costs a patch, not a panel build.
- **The badge is still lazy.** Hidden at open, it is built the first time
  the light reaches 0, and kept from then on.

## What it costs

The motivating case of #1769: whole drag steps under QEMU `-icount`, before
and after, are in that PR.
