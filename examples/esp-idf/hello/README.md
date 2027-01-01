# A LumiLang screen in your own ESP32 program

<img src="pictures/hello.png" width="200" alt="Hello from esp32, 7 seconds since it started, and a button Tap me"> &nbsp; <img src="pictures/mine.png" width="200" alt="A dial with 197 KB free and a button Taps: 1">

One program, two designs. The left one is built in. The right one was sent while the program ran: no build, no flashing.
That is what LumiLang is for: screens that change after the firmware is finished, by you or by the people who use your device.
A fixed screen that nobody will change can be written in [LVGL](https://lvgl.io) directly.

## 1. See a screen

You need Git and [Docker](https://docs.docker.com/get-docker/), no board. Espressif's image is a download of about 4 GB, once.

```sh
git clone --depth 1 https://github.com/lumilang/lumilang-engine.git
cp -r lumilang-engine/examples/esp-idf/hello . && cd hello
docker run --rm -u "$(id -u):$(id -g)" -e HOME=/tmp -v "$PWD:/project" -w /project espressif/idf:v6.1.1 ./picture.py
```

This builds the program, runs it in Espressif's emulator, puts a finger on the button and saves the screen
as `hello.png`.

**On a board:** the program is wired for the ESP32-2432S028R, the "Cheap Yellow Display" (2.8 inch, ILI9341, resistive touch). With
[ESP-IDF 6.1](https://docs.espressif.com/projects/esp-idf/en/stable/esp32/get-started/) installed: `idf.py -p /dev/ttyUSB0 flash monitor`.

## 2. Change it without building

`mine.lumi.json` is another design for the same program. Edit it, or write your own, then send it:

```sh
./send.py /dev/ttyUSB0 mine.lumi.json          # to a board, over the USB cable; close the monitor first
```

Without a board, the command of step 1 with `./picture.py mine.lumi.json` at its end sends it to the emulator and saves `mine.png`.

The board keeps the design over a restart. When a design is refused, the program goes back to the built-in one and you see why.
A design may have up to 8,191 bytes.
On a used board, settings storage that is full or in a newer format is erased at the first start: the old settings are lost.

The program publishes four values by name, and a design shows any of them: `{seconds}`, `{free_kb}`, `{taps}`, `{chip}`.
Put fonts and colours into `classes`, as both designs do; written on a part itself they are ignored. Fonts: `caption`, `label`, `body`,
`title`, and for digits alone `numeral` and `display`. Colours: `fg`, `muted`, `accent`, `surface-2`, `ok`, `warn`, `danger`
([all](../../../lumilang/THEME.md)). This screen is 42 mm wide and 56 mm high; what does not fit is cut off.
[SPEC.md](../../../lumilang/SPEC.md) is the whole language, and [AGENTS.md](../../../AGENTS.md#draw-and-check-a-design) shows how to check and draw
a design before you send it.

## 3. Use it in your own project

1. Add the engine to `main/idf_component.yml`; copy the `lumilang` lines from [this one](main/idf_component.yml). LVGL comes with it, unchanged.
2. Copy the settings from [sdkconfig.defaults](sdkconfig.defaults). The task that draws needs a 16 KB stack.
3. Start your display as an LVGL display, then do what [main.c](main/main.c) does: `lumilang_load()` a design,
   `lumilang_patch("{\"room\":21.5}", &report)` when a value changes, `lumilang_on_event()` for taps, `lumilang_input()` for the finger.

[receive.c](main/receive.c) is the place for your product's own way to take a design: a web page, an app, MQTT. This one reads the serial cable
and trusts whoever holds it. Your display goes where [display_cyd.c](main/display_cyd.c) is.

To run your project in the emulator too, take `picture.py`, `send.py`, `main/display_qemu.c` and the `QEMU` lines of
[main/CMakeLists.txt](main/CMakeLists.txt). The emulator's finger comes down every five seconds at one fixed place, set in `display_qemu.c`.

## What it needs

Measured with ESP-IDF 6.1.1 and LVGL 9.6.1; free RAM in the emulator, with the second design on the screen.

| Chip | Whole program in flash | Free RAM |
|---|---|---|
| ESP32 | 963 KB for the board | 197 KB |
| ESP32-C3 | 960 KB for the emulator | 222 KB |
| ESP32-S3 | 914 KB for the emulator | 283 KB |

On the ESP32, 498 KB of the flash is LumiLang with its fonts and icons and 270 KB is LVGL. On the board, 19 KB less RAM is free: the display's buffer.

- Tested in the emulator on these three chips. The wiring for the board comes from published board files; it has not run on the board yet.
- The same board is also sold with an ST7789 display chip, which needs another driver in `display_cyd.c`.
- LumiLang draws the whole display: LVGL widgets of your own do not appear beside a design.
- LVGL must keep its own memory pool (`CONFIG_LV_USE_BUILTIN_MALLOC`, its default); the build stops and says so otherwise.

## Licence

The engine and this example are licensed under AGPL-3.0-only: see [LICENSE](../../../LICENSE). [NOTICE](../../../NOTICE) lists the fonts and icons.
In short: who gets a device with this program in it may ask for the program's whole source code, under the same licence.
