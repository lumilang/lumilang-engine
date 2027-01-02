# A smaller LumiLang for ESPHome

Write nothing and a program can draw every LumiLang design, also one sent to it later. That is the right choice for most
boards. When the flash is short, leave out what your designs do not use.

LumiLang in ESPHome has not run on a real board yet: the programs here are built, and tried in Espressif's emulator.

A design given with `lumilang.load`, or sent by Home Assistant, is kept over a restart once it has run for a minute. Over
ESPHome's own connection a design can be at most 32 KB; a longer message does not arrive.

A screen that keeps restarting the device is set aside: after three restarts in a row it is not drawn any more, the design
of your YAML is shown and the log says so. Ten minutes of running start the count again, and so does pulling the plug.

## The largest and the smallest

One program for an ESP32-S3 board with a 480x480 display: WiFi, the Home Assistant connection, updates over the air, LVGL,
LumiLang and one design.

These programs have no API encryption and no OTA password. With both, as the board example has them, a program is about
42 KB larger.

| The program | Flash | Compared with the one before |
|---|---|---|
| The largest: nothing left out | 1,359 KB | |
| `parts: {include: []}`: all nine parts left out, every font and icon stays | 1,210 KB | 148 KB less |
| The smallest: no icons either, and text of size 12 alone | 1,131 KB | 79 KB less |
| The same program without LumiLang and LVGL | 791 KB | |

An example with the two designs of [examples/esphome](../examples/esphome): 1,353 KB with everything, and 1,187 KB when it
keeps only what they use (`parts: {include: [dials]}` and `icons: none`). Both draw the same two screens. What you leave out hardly changes the RAM.

## What you can leave out

Three keys under `lumilang:`. A key you do not write keeps all of it. The comment is what leaving that one thing out saves.

```yaml
lumilang:
  fonts:
    text: [12, 14, 17, 22]
    numbers: [44, 62]
  icons: [outline, filled]
  parts:
    exclude:
      - 3d          # 28 KB  a shapes group with a camera
      - lines       # 62 KB  line and polygon, alone or in a group; scales
      - shapes      # 63 KB  a shapes group: many shapes as one picture
      - input       # 13 KB  text fields and the keyboard
      - dials       # 8 KB  arc
      - scrolling   # 9 KB  scroll, and lists
      - dragging    # 9 KB  drag, and bind on a slider or arc
      - images      # 7 KB  image
      - animations  # 7 KB  ease, and looks that repeat
```

Remove a size or an icon set from its list to leave it out:

| Left out | Saves |
|---|---|
| text size 14 | 9 KB |
| text size 17 | 12 KB |
| text size 22 | 17 KB |
| number size 44 | 5 KB |
| number size 62 | 10 KB |
| outline icons | 13 KB |
| filled icons | 14 KB |

- `3d` needs `shapes` and `lines`. Leaving one of them out takes `3d` with it, and its number already counts that. All
  three together save 86 KB.
- To say what stays instead, write `include:` in place of `exclude:`. `include: []` leaves out all nine. Use one of the two keys.
- Size 12 always stays.
- Buttons, text, sliders, bars, switches, grids, colour ramps, shadows, pages and expressions always stay.
- The build names what it left out and what none of your designs uses, each with its saving.

The savings are whole programs for the ESP32-S3 above, compared with one that has everything. On another chip they differ
a little.

## What then no longer works

A design in the YAML that needs something you left out stops the build. The message names the design, the part and the line
to change:

```
The design `other` needs a dial (arc), which this program leaves out: take `dials` out of `exclude`
under lumilang: parts: (https://lumilang.ai/docs/keys/#node-arc).
```

A design sent to the device later is refused. The screen keeps the design before it, and `id(screen).error()`, `on_error`
and the log say why. The rest of each message is the line to change and a link, as above.

| Left out | This no longer draws | The message starts |
|---|---|---|
| [`3d`](../lumilang/SPEC.md#a-group-with-a-camera-is-a-3d-scene-ui-104) | a `shapes` group with a `camera` | This design needs a 3D scene ... (where `shapes` or `lines` is out too, that one is named first) |
| [`lines`](https://lumilang.ai/docs/shapes/#scales-lines-and-polygons) | `{"type": "line", ...}` | This design needs lines, polygons or paths ... |
| [`shapes`](https://lumilang.ai/docs/shapes/#the-shapes-group) | `{"type": "shapes", ...}`; a group of plain boxes still draws | This design needs a group of shapes that are not all plain boxes ... |
| [`input`](https://lumilang.ai/docs/interaction/#text-input) | `{"type": "input", ...}` | This design needs a text field with its keyboard ... |
| [`dials`](https://lumilang.ai/docs/keys/#node-arc) | `{"type": "arc", ...}` | This design needs a dial (arc) ... |
| [`scrolling`](https://lumilang.ai/docs/layout/#scrolling) | `"scroll": "y"` | This design needs scrolling ... |
| [`dragging`](https://lumilang.ai/docs/interaction/#drag) | `"drag": {...}` | This design needs something a finger drags ... |
| [`images`](https://lumilang.ai/docs/shapes/#images-and-icons) | `{"type": "image", ...}` | This design needs an image ... |
| [`animations`](https://lumilang.ai/docs/animation/) | `"ease": {...}`; `"repeat"` in a look | This design needs a movement (ease or repeat) ... |
| `icons: none` | `"font": "icon"` | This design needs an icon ... |

A text size you left out is not refused: the next smaller size draws the text. Without 62, a number of that size is drawn
at 44; without both number sizes, at 22. One icon set stands in for the other. With `icons: none`, a design with an icon is
refused.

## RAM: LVGL's pool

What is on the screen lives in one pool of memory, which LVGL takes at the start. Whether your YAML has `psram:` decides
where it is, with nothing to write:

| The program | The pool | Static RAM, ESP32 | Static RAM, ESP32-S3 |
|---|---|---|---|
| with `psram:` | 64 KB in PSRAM; 20 KB of internal RAM if the PSRAM does not start | 40 KB | 127 KB |
| without `psram:` | 20 KB of internal RAM | 61 KB | 138 KB |

- The static RAM figures are what ESPHome prints at the end of a build, in units of 1,000 bytes, for two small programs on
  each chip. With LVGL's own default of 64 KB in internal RAM they were 66 KB higher with `psram:` and 45 KB higher without.
- The example designs draw completely in 20 KB on a 480x480 screen (tried in Espressif's emulator, not on a board).
- A pool too small for a design does not stop the device. The design is refused, `id(screen).error()` says
  `ESP_ERR_NO_MEM`, `on_error` runs and the log names what was needed and what was free. The screen keeps what it showed
  before: at the start that is nothing.
- For another size, set it yourself; it stays as you write it:

```yaml
esp32:
  framework:
    type: esp-idf
    sdkconfig_options:
      CONFIG_LV_MEM_SIZE: "32768"   # bytes
```

## A 3D scene

A `shapes` group with a `camera` is a 3D scene. Sizes are in units of your own, x to the east, y to the north, z up:

```json
{ "type": "shapes", "width": "100%", "height": "100%",
  "camera": { "angle": 30, "pitch": 30, "scale": [6, 8], "at": [50, 60] },
  "children": [
    { "type": "cuboid", "position": [0, 0, 0], "size": [8, 6, 4], "style": { "background-color": "accent" } } ] }
```

Everything a scene can hold is in [the format's description](../lumilang/SPEC.md#a-group-with-a-camera-is-a-3d-scene-ui-104).
