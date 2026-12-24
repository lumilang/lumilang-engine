# lumilang-engine

## Merges are gated by the decision score

Why: the owner decided on 2026-12-24 that the decision score guards the engine against slow code, as the flash cap guards
it against growth.
- A pull request whose engine gate report moves Ir, heap, static RAM or code merges only with a `Total:` of 0 pt or more
  and a verdict of Yes for its head; a hard line or dust verdict states its Total (dust: 0 pt).
- An agent that did not build it writes the PR's `trade` comment with skill `trade-decision` (`.claude/skills/`); the
  reconciled `Total:` counts (§0, §9). A negative Total or a No goes to the owner.
- `lumilang-merge` refuses a merge without it. The skill's `comment_once.py`, `complexcheck.py` and `copycheck.py` live in
  lumilang-firmware's `tools/`.
