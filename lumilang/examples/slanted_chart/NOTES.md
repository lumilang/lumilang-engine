# slanted_chart

A day of energy use as 24 bars standing on a tilted floor, seen from above and to one side. The panel projects, shades and sorts the scene; a bar's height reads a state key, and a tap on a bar or on the floor under it selects the hour.

## What this demonstrates

- **One group, one camera.** A `shapes` group with a `camera` (`angle` 30, `pitch` 38, `scale` and `at` fitted to the chart) holds the plate (a back wall, a side wall, 24 floor tiles, four gridlines) and the bars in world units: x along the hours, z up at 2.4 units a kW. The camera is orthographic, so the pitch slants the floor and every bar keeps its size however far it stands.
- **A bar is three faces.** A solid's size is read once, so a bar that moves with state is a front, a side and a top `face` whose upper corners are `{"expr": "kw19 * 2.4"}`. A new `kw19` re-reads those corners; the scene is then projected and sorted again and the bar's old and new area repainted.
- **The light does the shading.** Each face takes its colour from the class ramp `bar0`..`bar4` by its normal against the camera's `light`: the top is lightest, the left side next, the front darkest. The selected hour is a condition on `sel` that swaps the ramp to `hot`.
- **A press lands on what shows.** 24 transparent boxes, one per hour and each only as large as that hour's part of the chart, name the hour's floor tile, front, side and top in `hit_items`; a press counts only where one of those is drawn, and sets `sel`. The tile is named too, so a tap beside a thin bar still selects it. An hour is about 7 px across on the 240 round (1 mm at that panel's density) and 12 to 15 px on the 480 panels, so a finger lands within a few hours of its aim on the small one.
- **Labels follow the projection.** The kW numbers, every sixth hour and the selected hour and value are 2D `label` records in a second group, placed at the camera's own projection of their points. They hold while the camera stays fixed; a camera that turns would leave them behind.
- **Order.** The walls and tiles come first, the gridlines (polylines, drawn in document order) next, then the 72 bar faces; a run longer than 32 items is sorted in overlapping windows, and the bars, side by side along x, come out right.
- **Backdrop.** The page colour of the theme and nothing else: the plate's walls and floor are `surface` tones, so a light theme gives a light plate. The bar ramps are art and stay blue and amber on both.
- **24 bars past a repeat's 16.** A camera group takes no `repeat`, so the generator writes the 24 bars out (32.6 KB as sent). `slanted_chart-repeat.lumi.json` draws the same chart from this one view with no camera: the floor and walls as polygons and the bars as two repeats of 12 reading the arrays `kw_evening` and `kw_morning`, each corner an expression of the bar's index and value. It has no light, no sorting and no press.
- **Shape of the page.** A camera's `scale` is a share of the group's width and height, so a group of another aspect stretches the chart. The page keeps the chart near 1.3:1: on a wide board two spacers hold it in the middle, and a round board fills the width.

## What it costs

Measured on the esp32c3 bench image under QEMU `-icount`, 480x320, against the repeat document of the same chart (millions of instructions; a frame is taken as 2.5 M):

| | camera group | repeat, no camera |
|---|---:|---:|
| document as sent | 32,553 B | 9,044 B |
| build | 21.9 M (8.7 frames) | 11.8 M (4.7) |
| first draw | 3.5 M (1.4) | 3.0 M (1.2) |
| one bar's value changes | 3.8 M (1.5) | 1.9 M (0.7) |
| a tap selects an hour | 3.7 M (1.5) | 3.4 M (1.4) |
| all 24 bars change | 5.4 M (2.1) | 3.9 M (1.6) |
| LumiLang heap after the build | 55,908 B | 33,484 B |
| LVGL pool after the build | 10,784 B | 1,568 B |

On the wasm32 host build the camera group's LumiLang heap is 54,169 B live and 60,110 B at its peak; a board with less free heap than the scene needs draws none of it. Each hour costs about 2.1 KB of heap and 0.8 M instructions to build: four 3D items, two tag labels and a press box (one LVGL object).

## Look at

A dark page with a lit plate and 24 blue bars rising along a diagonal, the evening peak at 19:00 in amber with "19:00" and "3.7" over it, and the kW scale up the left wall. `-none` selects nothing, `-weekend` moves the bars and the selection, and `-light` is the same scene on the light theme.
