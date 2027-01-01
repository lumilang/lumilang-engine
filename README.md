<p align="center">
  <a href="https://lumilang.ai">
    <picture>
      <source media="(prefers-color-scheme: dark)" srcset="https://raw.githubusercontent.com/lumilang/.github/main/profile/images/logo-dark.svg">
      <img src="https://raw.githubusercontent.com/lumilang/.github/main/profile/images/logo-light.svg" width="320" alt="LumiLang">
    </picture>
  </a>
</p>

<h1 align="center">LumiLang engine</h1>

<p align="center">One small file describes a screen. This engine draws it, down to a microcontroller like the ESP32.</p>

<p align="center"><a href="https://lumilang.ai">lumilang.ai</a> · <a href="https://lumilang.ai/docs/">Docs</a> · <strong>Engine</strong> · <a href="https://github.com/lumilang/lumilang-tools">Tools</a> · <a href="https://github.com/lumilang/lumilang-interfaces">Interfaces</a> · <a href="https://github.com/lumilang/lumilang-firmware">Firmware</a> · <a href="https://github.com/lumilang/lumilang-homeassistant">Home Assistant</a></p>

<p align="center">
  <a href="https://lumilang.ai/gallery/#thermostat"><img src="https://raw.githubusercontent.com/lumilang/.github/main/profile/images/screens/thermostat.webp" width="32%" alt="A round thermostat: 19.0 degrees in the room, set to 22.5"></a>
  <a href="https://lumilang.ai/gallery/#espresso"><img src="https://raw.githubusercontent.com/lumilang/.github/main/profile/images/screens/espresso.webp" width="32%" alt="An espresso machine cut open, its boiler at 93 degrees"></a>
  <a href="https://lumilang.ai/gallery/#printer"><img src="https://raw.githubusercontent.com/lumilang/.github/main/profile/images/screens/printer.webp" width="32%" alt="A 3D printer with an orange planter half printed, 1:28 left"></a>
</p>

<p align="center"><sub>Real renders by the LumiLang engine. Tap one to try it in your browser.</sub></p>

> LumiLang is growing fast, and your feedback shapes it: [tell us](https://github.com/lumilang/lumilang-engine/issues) what works and what you would like next.
> The language and the engine may still change between versions.

## What it is

A LumiLang document (`.lumi.json`) says **what** a screen shows, not where its pixels go. Sizes are in millimetres, so one
document draws on a round dial, a square wall panel or a black-and-white e-paper, and each device lays it out for its own
glass. This repository holds the language and the renderer, written in C. LumiLang's own renderer; [LVGL](https://lvgl.io) still draws some parts.

| In here | What you find |
|---|---|
| [`lumilang/SPEC.md`](lumilang/SPEC.md) | The language. |
| [`DESIGN.md`](lumilang/DESIGN.md) · [`TOUCH.md`](lumilang/TOUCH.md) · [`THEME.md`](lumilang/THEME.md) · [`INTERACTION.md`](lumilang/INTERACTION.md) | How screens look and behave. |
| [`lumilang/RECIPES.md`](lumilang/RECIPES.md) | How to build common things. |
| [`lumilang/examples/`](lumilang/examples/INDEX.md) | Example screens, each written by its own generator. |
| `lumilang/engine/`, `lumilang/include/` | The renderer. |
| `lumilang/ports/esp-idf/lumilang/`, `host/` | The ESP-IDF component, and the same engine built on Linux. |
| [`examples/esp-idf/hello/`](examples/esp-idf/hello/README.md) | The engine in your own ESP32 program, also without a board. |
| `lumilang/render_harness/` | A command line renderer: document in, PNG out. |
| [`web/`](web/README.md) | The renderer in a web page: many screens in one engine, as an npm package that is not published yet. |
| `requirements.yml`, `requirements/` | What the engine promises, traced to code by `@req` markers. |

## Quick start

Draw an example. You need Git and [Docker](https://docs.docker.com/get-docker/); the first build takes a few minutes.

```sh
git clone --recurse-submodules https://github.com/lumilang/lumilang-engine.git && cd lumilang-engine
docker build -t lumilang .
docker run --rm -u "$(id -u):$(id -g)" -v "$PWD:/work" lumilang render \
  lumilang/examples/thermostat/thermostat.lumi.json -o thermostat.png \
  --state lumilang/examples/thermostat/thermostat.state.json --size 480x480
```

`thermostat.png` shows a dial set to 21.5 degrees; `--state` gives the design its values. For your own design, run the
same command in its folder with its name, or `check` it: [AGENTS.md](AGENTS.md) has every command, the tests and the ESP32 build.

<details>
<summary><strong>Without Docker, on Linux</strong></summary>

You need Python 3.11 or newer and a C compiler. In the clone:

```sh
python3 lumilang/render_harness/build.py
lumilang/render_harness/build/render_harness \
  --doc lumilang/examples/thermostat/thermostat.lumi.json \
  --state lumilang/examples/thermostat/thermostat.state.json \
  --size 480x480 --out thermostat.png
```

</details>

No build at all: touch live screens and read the language on [lumilang.ai](https://lumilang.ai). With an ESP32 display
board, [lumilang.ai/install](https://lumilang.ai/install/) puts LumiLang on it from Chrome or Edge on a computer. Writing your own
ESP32 firmware? [One small program](examples/esp-idf/hello/README.md) shows the engine in it, with or without a board.

<details>
<summary><strong>Running the tests</strong></summary>

```sh
python3 tools/ci_tests.py run alone               # the tests that need no Node packages
git submodule update --init                       # lumilang-tools and lumilang-interfaces
npm ci --prefix lumilang-tools && npm ci          # the checker and the formatter, for the other tests
python3 tools/ci_tests.py run 1/1                 # the others; needs Node 22
```

</details>

## The LumiLang family

**A document** says what a screen shows. The **tools** check it, the **engine** draws it, the **firmware** puts it on a
board, and a server such as **Home Assistant** sends it there together with the values it shows.

| Repository | Its part |
|---|---|
| **lumilang-engine** (you are here) | The LumiLang language, and the engine that draws it. |
| [lumilang-tools](https://github.com/lumilang/lumilang-tools) | Checks and formats a document before a panel gets it. |
| [lumilang-firmware](https://github.com/lumilang/lumilang-firmware) | Turns an ESP32 board with a display into a panel. |
| [lumilang-homeassistant](https://github.com/lumilang/lumilang-homeassistant) | Puts your Home Assistant devices on panels. |
| [lumilang-interfaces](https://github.com/lumilang/lumilang-interfaces) | What the repositories agree on: requirements, ids, test vectors. |
| [.github](https://github.com/lumilang/.github) | Shared workflows, the contributor agreement, the organisation page. |

## Contributing and licence

Pull requests are welcome, see [CONTRIBUTING.md](https://github.com/lumilang/.github/blob/main/CONTRIBUTING.md). Report a security problem as [SECURITY.md](https://github.com/lumilang/.github/blob/main/SECURITY.md) says.

AGPL-3.0-only, see [LICENSE](LICENSE). [NOTICE](NOTICE) lists the third-party fonts and icons. The licence does not grant the LumiLang name or logo.
