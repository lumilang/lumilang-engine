# DES-1 — A scene ingredient animates by stepping at 150 ms or slower, and a document that reads `tick` every frame is refused

## need

On 2026-09-30 the owner decided that animation steps every 150 ms or slower, never per frame. Today's cost, read from the branches: energy_house's four flow links cost 6.5 % of a 160 MHz core stepping at 150 ms and would cost 20.1 % reading `tick` every frame; room_iso costs 0.16 % at rest and 33 % while its blind moves every frame, because the polygons behind the window are filled again with it. None of those figures is in `benchmarks/`: they are "What it costs" snapshots in the branches' NOTES.md, without MEASURING.md's premise fields. No check refuses a per-frame expression; BUDGET rule 3 says "Not checked." The outcome: a number a card can carry, and a refusal a model hits before a board does.

## accepts

- a scene ingredient's animation reads `tick` only inside `floor(tick / N)` with N at least 150, and the scene flow refuses a document that reads it any other way, naming the node
- each animated ingredient has a `rate.py` scenario, and its idle and animating share of a 160 MHz core is recorded in `benchmarks/scene-step-rate.yml` with the premise (board, size, dpi, state) per MEA-1; this entry's `costs:` are then that record's figures and `measured_in:` names it
- a card (UI-86) states the figure with the measurement's command, not a promise
- the number is on trial: a sighting on the five TOUCH §13 boards records, as `glass:` evidence, whether the step reads as motion or as stutter, and the entry's outcome is set from it

## note

The `costs:` figures are NOTES snapshots from the unmerged `energy-house` and `room-iso` branches, not `benchmarks/` records: no premise fields, no negative control, no doubt block. They are named for what they are so the budget is not a wish; the second accepts line turns them into a record. `kind: budget` asks for "the measurement it came from", and `benchmarks/scene-step-rate.yml` does not exist yet, one reason this entry is `open`. Hypothesis, unobserved (a design claim, so not in the `hypothesis:` field until REG-12's `experiment:` exists): a 150 ms step reads as motion on the glass at every board size and costs about a fifth of a per-frame read. Measure: `benchmarks/scene-step-rate.yml` and a five-board sighting; until the third scene example lands on main. Why a new prefix: a design rule constrains documents anyone writes, like UI-1 and `lumilang/TOUCH.md`, and `reqtrace impact` could not list the ingredients held to one. Evidence: `research/scene-cookbooks/report.md`.

