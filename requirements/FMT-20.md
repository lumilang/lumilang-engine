# FMT-20 — LumiLang examples and the documents an AI learns LumiLang from follow LumiLang's best practice, held by a ratchet

## need

An AI writes LumiLang the way the documents it reads are written. The 2026-10-21 AI challenge
copied a control strip six times and hid five, and shipped a clipped row; a corpus with the
same faults teaches them. Best practice is cited, not invented: TOUCH.md, BUDGET.md, SPEC.md,
the guide's design, efficient and common-mistakes topics, and FMT-16's reaction rule once
lumilangcheck carries it. The corpus: lumilang/examples/ (documents, NOTES.md, EXPECTATION.md,
renders, and the docs site built from them; generator outputs, not generators), the store's
plugin documents (plugin/plugins/), and lumilang-mcp's guide examples (one-shots, idioms, room
generators). No llms-style dump exists yet; one is built from this corpus.

## accepts

- `lumilang/examples/practicecheck.py check` (CI validate) fails on any lumilangcheck warning or error in the corpus, and on three or more structurally equal widget subtrees of six or more nodes (`copied-subtree`: a component's work)
- existing findings sit in `lumilang/examples/practice-baseline.json`, dated, each with an issue; a count above it, below it, or for a gone document fails; `shrink` only lowers; a raise is a hand edit in a PR that names its issue, approved by the lumilang owner in review
- no example is shrunk or deleted to pass (DEC-78); a budget breach stays recorded (#2998)
- `practicecheck.py selftest` plants each defect and sees it caught
- lumilang-mcp's guide examples pass the same rules in its CI (display-fleet-private#105)
- clipping, overflow and targets under 7 mm after layout are graded by uicheck over every example (#3000)

## note

Not machine-judged, a reviewer judges from the committed renders: one focal point, one accent,
at most three font roles, hex only for art (guide topic design). lumilang-tools holds no corpus of
its own: its lumilang-scenes generators' outputs are examples here.
