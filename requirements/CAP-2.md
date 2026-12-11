# CAP-2 — The parsed document is a claim on memory that CAP-1 does not count

## need

CAP-1 bounds the widgets, charged against the LVGL pool, a static array. The
parsed document is not in it: the budget check runs after the parse has
already spent its bytes on the ESP heap, a different arena, and the document
stays resident while its widgets are up, since the widgets alias its strings.
Nothing charges it.

The cost is real, measured and unmodelled: `samsung_tv_keys` (666 JSON values)
holds tens of kilobytes of heap while on the glass, the same order as the
whole free internal RAM a real S3 link of the composed set leaves. This entry
records that and is deliberately not a decision. Fewer values in the document
(UI-19), a transient parse into an arena, and a ceiling that counts heap as
well as pool are all on the table.

## accepts

- the retained heap a real shipped document holds is measured on the device tier, not projected from a host
- a document is refused before it is parsed, or the parse is bounded, or the ceiling counts both arenas - one of the three, chosen
- CI holds LumiLang's heap at each board's room, so a document the board cannot hold is the renderer's own refusal for memory, recorded per board in `lumilang/examples/boards.json`: the room is the board's PSRAM less `LUMINODE_HEAP_RESERVE`, else its image class's `document_heap` in `plugin/targets.json` with its tier and source (`lumilang/examples/check_boards.py`, `tools/fleetboards.py`)
- the count a checker makes before sending and the count the device makes agree about heap the way they already agree about widgets

## note

Decisions: 2026-11-16 the ceiling that counts both arenas is the one chosen. CI holds the heap
now; lumilangcheck's own heap charge is #4231, the heap a panel announces #4232, and the esp32c3 room is
inferred from QEMU without Wi-Fi until a board figure exists (#4233).
