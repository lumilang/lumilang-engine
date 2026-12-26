# Every control reaches its ends: the interaction invariants and how CI holds them

`UI-129`. A finger must be able to set every value a control declares, on every
board a document can reach, and a tap must land where it is aimed. `TOUCH.md`
says what a finger needs; this file turns that into statements a test can fail,
says which tier proves each, and specifies the corpus-wide check that derives its
cases from each document's own parameters, so a new example is covered without a
new test.

Why it exists: on 2026-10-25 the climate knob in `ha_concepts` stalled at 25.5 of
16-28 when the finger circled just outside its ring. `UI-68`'s tests passed,
because they drove synthetic paths on a test knob; nothing drove the knob a user
touches, at the size a board gives it.

## 1. The controls

Counts are instances in `lumilang/examples` (143 documents on 2026-10-25) after
`use` is inlined and components are written out.

| Kind | Engine | Spec | Instances | Tested today by |
|---|---|---|---|---|
| `drag.x`/`drag.y` absolute | `lumilang_drag.inc` `drag_value_at` (272), `lumilang_drag_math.h` `drag_coordinates` (302) | SPEC §6 Drag, UI-57 | x 13, y 4 | `test_drag_gesture.mjs` on a hand-made 200 px slider |
| `drag.x`/`drag.y` relative, `travel` | `drag_relative`, `drag_written` | UI-57 | x 7, y 23; 26 with `travel` | same |
| `drag.angle` knob, the default | `drag_axis_read` reads it as a relative `y` part | UI-68 | 13 | `test_drag_path.py` strokes from five starts on two sizes |
| `drag.angle` with `gesture: circle`, absolute, limited sweep | `drag_angle_step`, `drag_land` | UI-57, UI-68 | 7 | `test_lumilang_drag.c` synthetic paths |
| the same, relative / full turn / `cyclic` | same | UI-57 | 2 / 1 / 1 | same |
| `release` spring, fling, restore; `start: press`; `threshold` | `drag_release` (699), `drag_sweep_off` | UI-91 | 4, 1, 2; 6; 1 | `test_drag_gesture.mjs` |
| native `slider` | `lumilang_slider.inc` `slider_value_under` (75) | UI-124 | 1 | none for its ends |
| native `arc` | `lumilang_arc.inc` `arc_turn_in` | UI-26, UI-124 | 1 interactive of 9 | none for its ends |
| `toggle` | `lumilang_toggle.inc` `toggle_event` (132) | UI-124 | 4 | `keys-lab` scenario |
| tap (`on.tap`, `button`) | `lumilang_action.inc` `on_tap` (65) | SPEC §7 | 232 nodes in 67 docs; 33 buttons | `test_touch_press.mjs`, `test_tap_zone.mjs` |
| hold, repeat | `on_hold` (103) | SPEC §7 | 3, 2 | `test_touch_press.mjs` |
| shaped target, polygon press | `lumilang_hit.inc` `apply_hit` (164), `lumilang_zone_math.h` | UI-88, UI-64 | 14 `hit` in 4 docs | `test_hit_shape.mjs`, `test_polygon_touch.mjs` |
| input: text, number, pin, password, select, segmented, multiselect | `lumilang_input.inc` | UI-106..112 | 9 in 3 docs | `test_lumilang_input.c`, `test_lumilang_input.py` |
| scroll, carousel, `on.swipe` | LVGL scroll, `lumilang_action.inc` swipe (368) | TOUCH §20-21, UI-53 | 6 scrollers | `test_scroll_keep.mjs`, `stroke-precedence.yml` |
| keys: focus, edit mode | `lumilang_focus.inc` `act_on` (489), `edit_key` (432) | SPEC §12 Keys, UI-100 | every stop | `test_focus_mono.py` |

## 2. The invariants

Each is one assertion the check makes per control, per board, per condition.
"Exactly" means equal to 6 significant digits, SPEC's equality for numbers.

**Drag, linear absolute**

- **D1 Ends.** A stroke from either end to the other commits exactly `max`
  (`min`), slow (2 px a sample) and fast (half the track a sample), ending on the
  far end or overshooting it by 5 mm (clamped to the glass).
- **D2 The end pixel.** A stroke that stops on the track's last drawn pixel,
  and a tap on it, commits the extreme. The track is the drawn range, not one
  pixel short of it.
- **D3 Stops hold.** Past an end, a finger that runs on, leaves the track
  sideways or leaves the node keeps that end; the value moves again only once the
  finger comes back across what it overran.
- **D4 Step admits the ends.** `min` and `max` are both snapped values: `(max -
  min) / step` is whole, or `lumilangcheck` refuses the part.
- **D5 Direction and symmetry.** The value is monotonic in the finger's
  position, grows the way `direction` says, and the min side behaves as the max
  side does: every scenario run in both directions gives mirrored results.
- **D6 What is shown is what is sent.** `on.drag-end` reports the snapped value
  a bound label read in the last frame before the lift, and the last `on.drag`.
- **D7 The ends are on the glass.** Both ends of the track, and the finger's
  path to them, lie inside the touchable glass: the screen, the disc of a round
  panel, the visible part of every clipping ancestor, and outside system chrome
  in every `nav` mode (TOUCH §21-22). A track whose end is off the glass cannot
  reach it except by overshoot that the glass does not allow.

**Drag, relative**

- **R1 Finite reach.** From either end, strokes of the part's `travel` reach
  the other end; one stroke suffices when it starts at the control's far edge and
  the travel fits on the glass in that direction. The count of strokes from the
  centre is reported.
- **R2 Overrun.** As D3.

**Drag, knob** (an angle part with no `gesture: circle`)

- **V1 Up raises, down lowers.** A straight stroke from the centre, the left,
  the right, the top and the bottom of the knob, slow and fast, with 3 px of
  sideways waver, never steps back, whatever `direction` says, and goes on past
  the knob's edge.
- **V2 One travel.** The same stroke moves the same share of the range from
  every start and on every size: all of it in `travel`, 40 mm by default. Strokes
  add up, as R1 counts them.
- **V3 A press moves nothing**, and a first movement mostly to the side moves no
  value and leaves the press to a scroller.
- **V4 One gesture.** A mode, a ring, a dead zone or an angle range the drag
  states changes nothing in V1 to V3.

**Drag, circled angle (and native arc)**

- **A1 Both ways round.** On a limited sweep, clockwise from `min-angle` to
  past `max-angle` commits the clockwise end exactly, counter-clockwise the
  other, slow (3° a sample) and fast (45° a sample).
- **A2 Wherever the finger circles.** A1 holds with the finger at the middle of
  the ring, at its edge and out to 3 radii: the angle alone counts, and the
  finger's height never does (UI-68).
- **A3 The gap holds the end it was left from.** A finger that goes on past an
  end into the gap, up to and past the gap's midpoint, keeps that end; the value
  never jumps to the other end across the gap, in either direction.
- **A4 Exact ends.** A turn that stops on the end angle commits the extreme,
  not a float residue of it (a continuous part reported `5.00679e-06` for 0).
- **A5 Dead zone.** Entering the centre holds the value; leaving it re-anchors
  with no jump larger than one step (relative) or onto the finger (absolute).
- **A6 Relative and cyclic.** A relative arc slider reaches each end within 1.3 times
  its travel of turning; a cyclic part wraps once per travel and never stops.

**Taps**

- **T1 Size.** Every tappable is at least 6 mm across its widest inscribed disc
  at the board's dpi, and one under 7 mm keeps a 7 mm square centred on it clear of
  every other target's hit area, or it carries a `note` (TOUCH §1, `uicheck` TOUCH-1, TOUCH-1/room).
- **T2 Separation.** No two tappables share a pixel unless the press goes to
  the documented one, and 2 mm separate their edges (3 mm beside destructive),
  TOUCH §2-3.
- **T3 Aimed taps land.** A tap at a target's centre, and at each point 1 mm
  inside its edge, fires that target's action once and no neighbour's.
- **T4 Feedback.** On a colour panel the target's pixels change in the first
  frame after the press (TOUCH §6); a 1-bit panel is exempt (UI-101).
- **T5 Tap versus stroke.** A press that moves under 2 mm taps; past it no tap
  fires, on a scroller, a drag or neither (TOUCH §23, `test_touch_arbitration.mjs`,
  `test_lumilang_press.py`).
- **T6 Toggle, hold, repeat.** A tap flips a toggle once and it shows its state;
  a hold fires once after its time and never on a tap; a repeat stops at the
  lift.
- **T7 Choices.** Every option of a select, segmented field or carousel is
  reachable: by a tap, or by swiping both ways from every page.

**Keys** (boards with keys or an encoder, `m5dial`)

- **K1 Every stop is reachable** by next/previous, and a screen has at most 8
  stops on one key, 12 on two or three (TOUCH checklist).
- **K2 Edit mode reaches both ends.** Act on a slider, arc or drag node enters
  edit mode; next/previous step by `step`, else a twentieth of the range, and
  reach `min` and `max` exactly; act commits once; back restores (SPEC §12).
- **K3 The ring is visible** on the focused node.

## 3. Where each is proved

| Tier | Proves | Cost |
|---|---|---|
| C unit, `host/test/test_lumilang_drag.c`; `test_lumilangcheck.mjs` | D2, A2-A5 on the math alone, each found defect as a fixed case; D4 as a refusal | ms |
| host renderer, `lumilang/test_drag_path.py` | V1-V4 as finger paths through the pointer | seconds |
| render.wasm corpus check (section 4) | D1-D3, D5-D7, R1-R2, V1-V4, A1-A6, T3-T7, K1-K3 on every document, board and condition | minutes; the PR gate |
| `uicheck` over the same run's `@@W` dumps | T1, T2, D7's geometry | seconds |
| QEMU (`espsim`, full lab) | one control per kind on the bench reaches both ends through the target's input path and arithmetic (soft-float, Q16 once #3311 lands) | one proof set per engine change |
| Glass | the touch controller's edge dead band (does it report the last pixels?), sampling rate, a real finger's wobble on 1.28" round and resistive panels | owner test per board class |

The emulator does not show contrast, flicker, tearing or colour order, and no
host tier sees a touch controller that never reports the outermost pixels; D2
and D7 assume it does until glass says otherwise.

## 4. The corpus check

`panel/test/test_interaction.mjs` (render.wasm through `touch_panel.mjs`, which
gains `shape`, `theme` and `nav` parameters):

1. **Documents.** Every `lumilang/examples/*/*.lumi.json` and plugin document,
   `use` inlined by `lumilanglib`, components written out by `lumilangexpand.expand(...).doc`
   (not its wrapper), its own `<name>.state.json` else `<dir>.state.json`.
2. **Controls.** Every node with a `drag` part, a native `slider` or `arc`
   with `on.change`, and every tappable, taken from the written-out tree and
   matched to its `@@W` row by id (`drag: true` marks a drag node). Strokes start
   inside the control's real touch area: its `hit` shape or `zone` (`uihit.py`,
   `hitshape.js`), not its box, which on `excavator` is larger than the screen.
3. **Conditions.** Every board in `tools/fleetboards.py` at its own size, dpi
   and shape, plus 320x240 at the 150 dpi default, a portrait turn of each rect
   board that can rotate (UI-18), 466x466 round at 461 dpi (denser than TOUCH §13's); each
   theme its `renders.conf` names, at density 1 and 2 (`--density`); `nav`
   gesture, buttons and edge. A 1-bit
   board judges the value written on release.
4. **Into view.** A control in a scroller is scrolled onto the glass first. One
   that cannot be brought onto it is a finding, counted, never a skip.
5. **Strokes**, derived from the part's own `min`, `max`, `step`, `direction`,
   `gesture`, `mode`, `travel`, `min-angle`, `max-angle`, `zone.ring` and the laid-out box:
   the D, R, V and A scenarios above, each run from the opposite end (reached first by
   the reverse scenario, which is itself checked). Samples are 16 ms apart; the
   finger is clamped to the screen and, on a round panel, to its disc; it is held
   300 ms before the lift so `on.drag` reports what is shown, and the release ease
   or fling is let finish.
6. **Reading the value.** A probe verb is added as `on.drag-end`/`on.drag` where
   the node has none; where it has one, its own report is read, filtered by
   `from` equal to the part's composed `set` key, since several drags in one
   document report under one verb. A `spring` part is judged on the last
   `on.drag` before the lift; `restore` and `clear` allow no `on.drag*`, so they
   are read from a node bound to the key in the `@@W` dump.
7. **Oracle.** The expected value is the snapped extreme the parameters
   declare. Nothing is compared against a recorded render. A relative part's
   allowed stroke count is its travel over the longest stroke the glass gives it,
   rounded up, plus one; a travel longer than three glass lengths
   (`turntable_house`'s 1000 mm) is reported, not failed.
8. **Cost.** The exploration (section 6) ran 4700 scenarios on 666
   control-board pairs in about 40 minutes over four processes, one fresh
   instance per scenario. The gate reuses one instance per document and board,
   reloading the state between scenarios.

A failure prints one line, everything needed to rerun it alone:

    FAIL A2 ha_concepts/ha_concepts.lumi.json#md_dial angle absolute
      board=480x320@150 rect theme=enamel-dark nav=gesture
      stroke=cw_min_to_max_just_outside_knob_1.1r reached=25.5 expected=28 (16..28 step 0.5)
      rerun: node panel/test/test_interaction.mjs --doc ha_concepts/ha_concepts.lumi.json --control md_dial --board 480x320@150 --stroke cw_min_to_max_just_outside_knob_1.1r

and the summary counts documents, controls, scenarios run, controls not on the
glass and failures; zero scenarios run is a failure (CI-14).

## 5. The ratchet

`panel/test/interaction-known.json` holds each known failure keyed
`document#control@board:invariant:stroke`, with the value reached and its issue.
The check fails when a failure is not held, when a held one no longer fails (the
entry goes, as `boards.json` does it), or when the count rises; `--write`
rewrites it and the PR names the cause (CI-10). A new or changed control that
fails blocks the PR; the count may only fall. It runs on a PR that touches
`lumilang/engine/`, `lumilang/lib/`, an example or a plugin document, on the changed
documents, and on every document when the engine or the library changed; the
whole matrix runs daily. Its step needs a row in `.github/ci-checks.yml`.

## 6. Known failures on 2026-10-25

From the exploration run on `main` 7d05287d; each cause names its issue or fix.

**Engine defects**

- **A2: a knob circled just outside its ring stalls.** 6 controls, 32
  control-board pairs. `ha_concepts#md_dial` reaches 25.5 of 28 clockwise and 17.5
  of 16 counter-clockwise at 1.1 radii, and 22.5 and 19.5 at 1.2 radii;
  `thermostat#sp` and `arc-native-vs-repeat#turn` (57 of 100 at 1.2 radii) do the
  same. This is the reported bug. It is gone since a circled part reads the angle
  alone; the check must hold both directions.
- **D2: the last pixel falls one pixel short of the end** (#3519). 12 controls,
  42 pairs; `touch_arbitration#blind` gives 1 for 0 on six boards. The native
  slider rounds the same way.
- **A4: a float residue at an end** (#3520). A continuous knob reports
  `8.9e-06` for 0.

**Gates missing**

- **D4: a step that leaves `max` unreachable is accepted** (#3521). No example
  has one.
- **D7: drag ends off the glass** (#3522). 31 controls on 87 pairs cannot reach
  an end, and 14 more on 23 pairs take no press at all, clipped by the screen, the
  round disc or an ancestor.
- **K2: a drag node is not a key stop**, so it has no edit mode, although SPEC
  §12 says it has (#1464, parked; measured with `render_harness --key`).

**Design, in the renders** (`uicheck` over every example on five boards; TOUCH
rule cited)

- `toggle-settings`: the three toggles are 52x28 px, 4.3 mm on the bench and
  under the 6 mm floor on every board; the row with the label is not the target
  (§1).
- `ha_concepts`, which the docs page opens: at 320x240 two scene chips are
  clipped to nothing, the third is 5.5 mm, and the dial's sweep ends are
  outside its card (§1, §16).
- `physical_controls-amp` at 320x240: four knobs are 1.1 mm slivers (§1, §16).
- `thermostat` on the 240 round panel: its up and down keys are 2.6 mm at the rim
  (§13).
- `mixer` on the 466 round panel: a press at `ch1`'s centre operates `eq_low`
  (§2).
- Relative setpoints need many strokes. `ha_concepts-glass-home-800#gc_num`
  (16-28 over 30 mm) needs six strokes from its centre at 480x320 (R1).

The exploration scripts are not committed; this file is their specification.
