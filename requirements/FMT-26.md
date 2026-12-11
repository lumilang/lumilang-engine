# FMT-26 — A language change states what models write and read at the first try, and a benchmark result can reopen it

## need

Models write most LumiLang documents, so a form that is clean on paper and missed by a model costs every document.
A language change is judged by what models with no LumiLang knowledge write and read correctly, measured on demand,
and any design decision can be reopened by a benchmark result. An exception wrong for a physical reason, px
against mm for example, is decided by a person. Tracked in #3815, part of epic #3709.

## accepts

- a benchmark in `benchmarks/oneshot` runs on demand and states its cost before it runs
- a language scorecard is kept per version: per concept, what models write unprompted, with key names and with the guide
- a challenge names a decision, runs the arm with and without it and publishes the verdict
