# DESIGN.md - from brief to glass: the process behind a screen that is more than a layout

A layout answers "what goes where". A design also answers what is behind it, what it feels like under a finger, and what it looks like in every state. `TOUCH.md` owns the numbers, `THEME.md` the tokens, `SPEC.md` the format; this file owns the order of the decisions and how they are recorded (DES-2). The MCP guide carries the same steps for authors outside this tree (topic `design-process`).

## The seven steps

Each step ends in one line of the `_design` note. Blank answers are allowed; unanswered ones are not.

| # | Decide | Look at | Check with |
|---|---|---|---|
| 1 | Intent: who, how far, touch or keys, colour or mono, wall or desk, wet hands | `boards/*.yml`, `TOUCH.md` 13 | - |
| 2 | Hierarchy: one focal reading, one primary action; per board, what it keeps and drops | `TOUCH.md` 14, 15 | the render, read against the brief line by line |
| 3 | Backdrop: `none` with a reason, or a named recipe with its cost and board fit | table below | `lumilangcompare` (cost); the render (banding, contrast) |
| 4 | Surfaces and depth: one language (tonal tiles, frosted planes, crafted bezel) in tokens | `THEME.md` | `uicheck` UI-11 pairs |
| 5 | Interaction: targets in mm, pressed, disabled and focused looks, end stops, drag feedback | `TOUCH.md` 1, 3, 6, 7 | `uicheck`; `render_harness --press ID`, `--key`; `interact` |
| 6 | Legibility: contrast over the backdrop, text inside the rim on a round board, number and unit | `TOUCH.md` 13, 22 | `uicheck` (targets only on a round board); the picture |
| 7 | Verify every board in the brief, press every control, read the picture | `TOUCH.md` 16 | `lumilang/uicheck.py`, `espsim shot` |

## Backdrop choices

| Choice | When | Cost |
|---|---|---|
| `none` (flat `bg`) | e-paper, a board with no draw-once cache (240 round, c3 class), text-heavy screens, RAM tight | free |
| ramp (`gradient-to`) | colour; two close colours, it bands at 4 to 27 px | one box |
| halo (stacked translucent discs, tinted by state) | colour with PSRAM; a dial, a clock, a hero reading | about 100 B; cached |
| dots, hatch | texture without translucency; hatch survives on mono | 2 to 10 KB |
| frosted cards over a halo | glass direction (lumen, lantern) | per card |

The recipe library (glass, guilloche, cotes, perforation, vignette) is planned as `lumilang/examples/_surfaces.py`; until it lands, the guide's topic `backdrops` has the buildable ones. Put a backdrop in one `cache: true` box with its own opaque ground and everything that moves outside it. A backdrop's cost is paid again by whatever invalidates the whole screen.

## The decision record

A root `_design` member (a note, FMT-6: dropped before any check, zero bytes on the wire, no schema change):

```json
"_design": {"backdrop": "none", "why": "e-paper: translucency collapses", "press": "...", "end_stops": "..."}
```

`backdrop` is `none` or a recipe name; `none` carries a `why`. Other members are free. DES-3 makes `review` read it.

## Brief template

Hand this to an agent or fill it in with a user. Unanswered lines are the agent's to decide and to state.

```
Screen:        <what it is for, in one sentence; who looks, from how far>
Boards:        <ids from TOUCH.md 13; round, mono, key-only ones named>
Data:          <state keys with type and range; verbs it may emit; never invented>
Mood:          <two or three words: calm, instrument, playful, lit-from-within>
Language:      <tonal tiles | frosted glass | crafted dial | your choice>
Backdrop:      <none (why) | recipe | agent decides and says why>
Controls:      <each: what it does, repeat on hold?, disabled when?, end stops>
States to see: <idle, active, done, error, minimum, maximum, longest text>
Per board:     <what each board keeps and drops; "agent decides" is allowed>
Hand-over:     <the document, the state, the pictures, what is approximated or impossible>
```

## Individuality

Two briefs with the same data should not give the same screen. Levers, all in tokens so any theme direction (hearth, enamel, lumen, lantern, instrument, signal) re-skins them: the shape language (square tiles, capsules, round platters), where colour lives (the ring, the primary action, the ground), which reading is huge, the backdrop recipe, how state shows (a halo that brightens, a corner radius that squares off, a flood on done). `examples/ha_concepts/` has the enamel and lumen families side by side; `examples/room_glass/` is the frosted-over-glow direction.

## What the tools see today

Checked: target size and gap, pressed look on a tap target, text contrast by token, truncated and overlapping text, budget. Not checked: text past the rim of a round board, contrast over a backdrop, a drag that moves nothing visible, a stepper with no end stop, an empty bar, the missing backdrop decision (DES-3).
