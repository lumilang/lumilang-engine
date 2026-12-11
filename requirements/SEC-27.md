# SEC-27 — A screen document cannot make the engine write past a block or read and build without end

## need

A screen document decides how much the engine reads and builds: repeat counts multiply, and component params name other params. The panel has to survive any document, checked or not, so the engine bounds both where it reads them.

## accepts

- a `shapes` group's shapes are counted without wrapping: past 1024, whatever its repeat counts multiply to, the group draws nothing (F102) and nothing is written past a block; a repeat holding no shape is not walked, and a repeat nested too deep is logged once a build (F112), however often it is met
- a component param that reads itself ends: one value reads params at most 8 deep and 512 times, the rest as nothing (F230)
- a `{"param"}` chain past 8 links, or params that write more than 262,144 values out, refuse the document
- each holds for a document no checker has seen (`panel/test/test_lumilang_guard.py` under ASan and UBSan)
