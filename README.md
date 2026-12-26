<p align="center">
  <a href="https://lumilang.ai">
    <picture>
      <source media="(prefers-color-scheme: dark)" srcset="https://raw.githubusercontent.com/lumilang/.github/main/profile/images/logo-dark.svg">
      <img src="https://raw.githubusercontent.com/lumilang/.github/main/profile/images/logo-light.svg" width="320" alt="LumiLang">
    </picture>
  </a>
</p>

<h1 align="center">LumiLang engine</h1>

<p align="center">LumiLang describes a screen in one small file, and this engine draws it on microcontrollers like the ESP32.</p>

<p align="center"><a href="https://lumilang.ai">lumilang.ai</a> · <a href="https://lumilang.ai/docs/">Docs</a> · <strong>Engine</strong> · <a href="https://github.com/lumilang/lumilang-tools">Tools</a> · <a href="https://github.com/lumilang/lumilang-interfaces">Interfaces</a> · <a href="https://github.com/lumilang/lumilang-homeassistant">Home Assistant</a></p>

<p align="center">
  <a href="https://lumilang.ai/gallery/#thermostat"><img src="https://raw.githubusercontent.com/lumilang/.github/main/profile/images/screens/thermostat.webp" width="32%" alt="A round thermostat: 19.0 degrees in the room, set to 22.5"></a>
  <a href="https://lumilang.ai/gallery/#espresso"><img src="https://raw.githubusercontent.com/lumilang/.github/main/profile/images/screens/espresso.webp" width="32%" alt="An espresso machine cut open, its boiler at 93 degrees"></a>
  <a href="https://lumilang.ai/gallery/#printer"><img src="https://raw.githubusercontent.com/lumilang/.github/main/profile/images/screens/printer.webp" width="32%" alt="A 3D printer with an orange planter half printed, 1:28 left"></a>
</p>

<p align="center">Tap a picture to try that screen in your browser.</p>

> LumiLang is an early preview. The language and the engine may still change.

## What this repository is

A LumiLang document (`.lumi.json`) says what a screen shows, not where its pixels go. Sizes are in millimetres, so
the same document draws on a round watch face, a square wall panel or a black-and-white e-paper, and each device lays
it out for its own glass. This repository holds the language and the engine that draws it:

- `lumilang/SPEC.md` is the language. `TOUCH.md`, `THEME.md`, `INTERACTION.md` and `DESIGN.md` beside it say how
  screens behave and look.
- `lumilang/engine/` and `lumilang/include/` are the renderer, written in C on top of LVGL.
  `lumilang/ports/esp-idf/lumilang/` is the ESP-IDF component (`REQUIRES lumilang`); `host/` builds the same engine
  and LVGL on Linux.
- `lumilang/examples/` holds the example screens, each written by its `generate.py`; `INDEX.md` lists them.
- `lumilang/render_harness/` is a command line renderer: document in, PNG out.
- `requirements/` and `requirements.yml` say what the engine promises, traced to code by `@req` markers.

You can touch live screens and read the language's documentation at [lumilang.ai](https://lumilang.ai).

Have an ESP32 board with a screen? [Install LumiLang on it from your browser](https://lumilang.ai/install/): plug it
into your computer by USB, nothing to download (Chrome or Edge on a computer).

## Quick start

Draw an example on Linux. You need Python 3.11 or newer, a C compiler and Git. The first command fetches LVGL at its
pin (`host/deps/lvgl.json`) and builds the renderer, which takes about a minute.

```sh
git clone https://github.com/lumilang/lumilang-engine.git && cd lumilang-engine
python3 lumilang/render_harness/build.py
lumilang/render_harness/build/render_harness \
  --doc lumilang/examples/thermostat/thermostat.lumi.json \
  --state lumilang/examples/thermostat/thermostat.state.json \
  --size 480x480 --out thermostat.png
```

`thermostat.png` shows a dial set to 21.5 degrees. `--state` gives the document its values, here the set
temperature. Try `--size 240x240 --shape round`, or another directory under `lumilang/examples/`.

## Tests

```sh
python3 tools/ci_tests.py run alone               # the tests that need no Node packages
git submodule update --init                       # lumilang-tools and lumilang-interfaces
npm ci --prefix lumilang-tools && npm ci          # the checker and the formatter, for the other tests
python3 tools/ci_tests.py run 1/1                 # every test; needs Node 22
```

`.github/workflows/ci.yml` runs the same steps. A pull request from a fork runs on GitHub's own runners.

## How the repositories fit together

A document says what a screen shows. The tools check it, the engine draws it, and a server such as the Home
Assistant integration sends it to a panel together with the values it shows.

| Repository | What it holds |
|---|---|
| [lumilang-engine](https://github.com/lumilang/lumilang-engine) | The LumiLang language and the engine that draws it. |
| [lumilang-tools](https://github.com/lumilang/lumilang-tools) | The document checker, the formatter and the editor support. |
| [lumilang-interfaces](https://github.com/lumilang/lumilang-interfaces) | The contracts the repositories share: requirements, ids and test vectors. |
| [lumilang-homeassistant](https://github.com/lumilang/lumilang-homeassistant) | LumiLang for Home Assistant: your devices on LumiLang screens. |
| [.github](https://github.com/lumilang/.github) | Shared workflows, the contributor agreement and the organisation profile. |

The engine, the tools and the Home Assistant integration each hold lumilang-interfaces as a submodule; the engine
also holds lumilang-tools. The [organisation page](https://github.com/lumilang)
says what is not public yet.

## Contributing

Pull requests are welcome. Each author signs the contributor licence agreement once; the CLA check on the pull request
links it. See [CONTRIBUTING.md](https://github.com/lumilang/.github/blob/main/CONTRIBUTING.md). Report a security
problem as [SECURITY.md](https://github.com/lumilang/.github/blob/main/SECURITY.md) says.

## Licence

AGPL-3.0-only, see [LICENSE](LICENSE). [NOTICE](NOTICE) lists the third-party fonts and icons and their licences. The
licence does not grant the LumiLang name or logo.
