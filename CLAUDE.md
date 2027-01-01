# lumilang-engine

## Merges are gated by the decision score

Why: the owner decided on 2026-12-24 that the decision score guards the engine against slow code, as the flash cap guards
it against growth.
- A pull request whose engine gate report moves Ir, heap, static RAM or code merges only with a `Total:` of 0 pt or more
  and a verdict of Yes for its head; a hard line or dust verdict states its Total (dust: 0 pt).
- An agent that did not build it writes the PR's `trade` comment with the maintainers' skill `trade-decision`; the
  reconciled `Total:` counts (§0, §9). A negative Total or a No goes to the owner.
- `lumilang-merge` refuses a merge without it. The skill's `comment_once.py`, `complexcheck.py` and `copycheck.py` live in
  lumilang-firmware's `tools/`.

## main merges through GitHub's merge queue

- A workflow that holds a required check also runs on `merge_group`; without it every queued pull request waits 60 minutes and is dropped.

## Changes work in both directions

A panel, a home, a website and an app each carry an engine of their own age. A design made for the last release still draws, and
what is new is added beside the old: `lumilang-interfaces` `contracts/README.md` has the rule. A change of what a design may hold, or
of how one looks, raises `LUMILANG_VERSION` and `web/VERSION` (`tools/test_version.py` keeps them equal). `LUMILANG_FORMAT` rises
only for a change that an older engine cannot survive; talk about it first.

## Adding or changing an engine option

An option is a key or value that a document may write. It is defined in one place and restated in many, so walk this list
for every new or changed option (2026-12-26). A path without a repository is in this one; the others are in the `lumilang`
organisation. "None" means that nothing fails when the place is missed. A change reaches the next repository by moving its
submodule or pin, in this order: interfaces, tools, engine, firmware, then website and MCP.

- The requirement is in `lumilang-interfaces` `requirements/` (shared) or `requirements/` here, written by hand first; `lumilang-interfaces` `tools/reqtrace.py check` holds the `@req` markers, and none holds the text.
- The word list is `lumilang-tools` `packages/lumilangcheck/names.json`, edited by hand, and its order gives the firmware ids; `tools/lumilanggen.py --check` holds it equal to the schema.
- The allowed values, defaults and descriptions are in `lumilang-tools` `packages/lumilangcheck/lumilang.schema.json`, edited by hand; `lumilanggen.py --check` holds the words, and none holds the descriptions.
- Which node kinds read a node or style key is `lumilang-tools` `packages/lumilangcheck/kind-keys.json`, written by `tools/kindkeys.py write`; `tools/kindkeys.py check` fails when it differs from what the renderer does. Keys inside a part such as `drag` are not in it.
- The word tables in `lumilang/engine/generated/` come from `python3 tools/lumilanggen.py` after the submodule moves; `lumilanggen.py --check` catches a stale one.
- The behaviour is in `lumilang/engine/` (file map in `lumilang/engine/CLAUDE.md`), written by hand, with optional parts in `lumilang_parts.h`; `tools/enginegate.py` gates its cost; `lumilang/test_lumilang.py` fails on a node or style key the renderer never reads, and none does for a key inside a part such as `drag`.
- The tree dump is described in `lumilang/TREEDUMP.md` and `lumilang/include/lumilang_dump.h`, edited by hand; none. `lumilang-android` `android/native/android_widget.c` reads the dump.
- The format specification is `lumilang/SPEC.md`, edited by hand; none for most tables.
- The interaction invariants are in `lumilang/INTERACTION.md`, edited by hand; `lumilang-firmware-next` `panel/test/test_interaction.mjs` checks them once the firmware pins the engine.
- The touch design rules are in `lumilang/TOUCH.md`, edited by hand; none.
- Examples are `lumilang/examples/*/generate.py`, which regenerate the documents; `lumilang/examples/check_examples.py` and `check_docs.py` catch stale or refused ones, and `lumilang-firmware-next` `tools/keywordcheck.py check`, which only the firmware's CI runs, catches a word without an example and a test.
- The checker's rules and messages are in `lumilang-tools` `packages/lumilangcheck/lumilangcheck.js` (wrong spellings in `lumilangwords.js`, style in `MESSAGES.md`), tested by `lumilang/test_lumilangcheck.mjs` here; none demands a rule for a new option.
- The language server takes completion and key descriptions from the schema, but `lumilang-tools` `packages/lumilang-lsp/hover.js` restates some behaviour by hand; the drag hovers are tested only by `lumilang-firmware-next` `tools/lumilang-lsp/test_lsp.mjs`.
- The MCP guide for AI authors is written by hand in `private-mcp` `guide/src/`, `guide/card.md` and `guide/core.md`, and `npm run guide` generates `guide/topics/`; `npm test` fails at the next re-vendor when a new word has no guide example.
- The MCP's copy of the schema, checker, language server and `SPEC.md` is `private-mcp` `vendor/lumilang/`, made by `scripts/revendor.sh`; none for staleness, and the script still reads the archived `lumilang-firmware`.
- The website's docs are `lumilang-web` `src/docs/en/` and `src/docs/de/`, edited by hand, and a key in a reference table needs its meaning in both languages in `src/docs/meanings.json`; `node scripts/docs-check.mjs` writes `src/docs/checked.json`, its `--check` fails on a stale one or a missing meaning, and none checks the prose.
- The website's AI writer is instructed by `lumilang-web` `service/frozen/writer.md`, edited by hand with its hash in `service/frozen/SOURCE.json`; the hash is checked, the content is not.
- The website restates drag behaviour in `lumilang-web` `src/lib/claim.js` and `src/lib/gesture.js`, edited by hand; `scripts/test-touch.mjs` covers the strokes it drives.
- The website's checker is pinned by the `lumilang-web` submodule `vendor/lumilang-tools`, and its renderer `vendor/lumilang/` is built by `scripts/build-renderer.sh` from a firmware checkout at a named engine commit; none for staleness.
- The publish server's checker is pinned in `private-server` `upstream.json`, moved by `scripts/bump-upstream.sh`, which still reads the archived `lumilang-firmware`; none, and an old checker refuses a new key.
- The Home Assistant integration copies the checker, renderer and libraries at the commit in `lumilang-homeassistant` `deps/lumilang.json`, which still names the archived `lumilang-firmware`; none. Its AI prompt (`custom_components/lumilang/ai.py`) takes MCP guide topics and restates the document's basics by hand, so edit it when those change.
- `lumilang-android` pins the engine and the archived `lumilang-firmware` as submodules; none for staleness.
- Agent instructions are `lumilang/CLAUDE.md` here and `lumilang-firmware-next` `.claude/agents/`, edited by hand; none. They point to `SPEC.md` and the schema, so edit them only for a new rule, not for a new option.
