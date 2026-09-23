# tank-fill

`components.tank()` (UI-43, issue #774) on its own: a closed polygon - two
literal bottom corners plus one `each`-generated wave along the top -
rippling every frame off `tick`. Bare, not `espresso/`'s card, the role
`line-gauge/` plays for a bar-over-axis composite.

## What this demonstrates

- **Mixed literal and generated points, closing into a real polygon.**
  `points` is `[[0, 100], {"each": {...}}, [100, 100]]` - two authored
  corners, one `each` block for the wave, closed last-to-first.
- **One compiled expression per axis, not one per point.** `each.x`/
  `each.y` each compile once and run `count` times; `y` reads both `tick`
  and the live `tank_l` state key, so the whole line runs one continuous
  per-frame animation.
- **Fill and stroke are genuinely decoupled** - the `wave` style sets
  `water` for both meniscus (`line_color`) and body (`fill_color`) as
  separate properties.

## POC

`lumilang/CLAUDE.md`'s FMT-3: `tank()`, `each` on `points`, `fill_color` and
box-aware unit suffixes have exactly one real caller each besides this
document - `espresso/`'s Water card. A second, independently motivated
caller is what would remove this note.

## Look at

    python3 generate.py            # (re)writes tank-fill.lumi.json
    python3 generate.py --check    # CI's shape: diff + lumilangcheck, write nothing
    sh ../render.sh tank-fill      # writes tank-fill.png

`tank-fill.png`: a bordered square tank outline, filled to 55% with a
rippled water surface.
