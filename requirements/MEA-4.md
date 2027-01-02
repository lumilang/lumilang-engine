# MEA-4 — Replacing, refusing or clearing a document returns the memory it took

## need

A panel that swaps documents for weeks must hold the same bytes after the hundredth swap as after the
second. Issue #1379 saw a cleared retained document leave heap_int at 36.3 KB and LVGL `lv_used` at 28.7 KB
against 11.9 KB at boot. The renderer and LVGL were not at fault: a retained-document clear reached
lumilang-remote as a dropped message, because esp-mqtt hands an empty payload over as NULL data and mqtt-link
passed that NULL on, where NULL means dropped.

## accepts

- `render_harness --cycle N` loads three examples, a document the panel refuses as too big and one cut off mid-text, then deletes the screen, N times: after cycle 100 LVGL's pool is within 128 B and the C heap exactly where cycle 2 left it, at every step (`lumilang/test_reload.py`)
- every example and fixture, through its states, lists resized, theme, dpi, turn, taps, drags, keys, overlay, layer and a teardown with them up, ends each cycle with LumiLang's counted heap, LVGL's pool, timers and animations level by cycle 5, and three of them run clean under LeakSanitizer; a 24 B leak in `lumilang_patch` fails it (`lumilang/test_reload.py`)
- without external RAM a screen under a layer gives up its records (`lumilang_screen_rest()`); when the layer closes, 262 examples show the picture they had, with scroll, controls, typed text and a state that came meanwhile, but for five that move by their own clock (`lumilang/test_screen_rest.py`)
- with no room to build it again the last picture stays, it is tried for 10 s, then the glass says why (`lumilang/test_screen_rest.py`)
- an ESP32-P4 image leaves this out (`LUMILANG_SCREEN_RESTS=0`): every such board has external RAM
- a cleared retained document, delivered as esp-mqtt delivers it (NULL data), brings the placeholder back and frees the tree (`plugin/plugins/lumilang-remote/test_lumilang_remote.c`)
- on the glass, heap_int, `lv_used` and `lv_frag_pct` (`HEALTH`) after 50 replace and clear cycles read as after the first: NOT YET MEASURED on an esp32s3, which is why this is a gap
