# FMT-21 — A standard component library holds LumiLang's reusable parts once, and a system swaps in its own flavour without editing the document

## need

Design recipes are copied between documents: the round cookbook's
(reports/lumilang-design/round-cookbook-2026-10-22/cookbook.md) bezel went into five faces, the offset shadows
into five and the ring drag into seven, and each copy is a place an AI author errs (the mistakes census,
reports/lumilang-ai-challenge/agent-mistakes-census-2026-10-22.md: size and layout 24 %, vocabulary 18 %,
repeat limits 5 % of refusals). The owner decided on 2026-10-22 that a standard component library is
pluggable, so each system can build its own flavour. FMT-5's library mechanism carries it: `std` is a
second library beside `ha`, resolved inline on the server (DEC-94), so the panel gains no flash or RAM and
the wire carries what a document reaches. A flavour is, in order of preference, the theme's colours
(UI-11), a look the library ships, or another library that exports the same contract.

## accepts

- `lumilang/lib/std` holds the bezel, offset-copy shadow, domed button and stepped soft shadow recipes as components with params and an `example`, and `lumilanglib build` publishes it as `std@2`
- `lumilang/examples/std-instrument/` is cookbook face I1 written on `std`: it renders identically to the copied version at 240 and 466 round, and its source is stated before and after in bytes
- libcheck refuses a library that declares itself a flavour of `std@2` and differs from it in an exported name, a param, a default's type, a key read or a verb emitted; swapping a document's `use` target between the two changes nothing else in the document
- libcheck refuses a `std` component that carries a `script`, an action on a watched change (FMT-16), a hex colour (`lib-colour`) or a debug or test part
- `tools/imagebudget.py check` shows no growth from adding `std`; lumilang-deploy, the MCP server and the editor resolve it, and the pull request states the inlined bytes per example
- the MCP server's component search lists every `std` component with its params and a rendered example
- an aibench round-face run with `std` available reports, by the census's method, at most half the 2026-10-22 refusals per document in repeat limits and in size and layout

## note

Flavour names describe a system or a style, never another product. Recipes that need a smooth ring segment
(the hatched band, zone bands) join after that primitive exists (display-fleet#3111). Harder to undo: the
`std` name and its exported names, once a store item or an HA lock records them. Decision DEC-204.
