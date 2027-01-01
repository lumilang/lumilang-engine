# Using this repository from the command line

For agents and people who want commands to follow. You need Git and Docker, x86-64 or arm64. Run every command in the
repository's folder. A design is a `.lumi.json` file; the screen is what a panel shows of it.

## Draw and check a design

`git clone --recurse-submodules` brings all it needs. In a clone without `lumilang-tools/`'s files, first run
`git submodule update --init`; the build stops and says so otherwise.

```sh
docker build -t lumilang .
docker run --rm lumilang help
docker run --rm -v "$PWD:/work" lumilang check lumilang/examples/thermostat/thermostat.lumi.json
docker run --rm -u "$(id -u):$(id -g)" -v "$PWD:/work" lumilang render lumilang/examples/thermostat/thermostat.lumi.json -o thermostat.png --state lumilang/examples/thermostat/thermostat.state.json --size 480x480
```

| Command | Prints on success | Problems go to |
|---|---|---|
| `check` | last line `accepted — safe to send to this device` | standard output, each a line `[ FAIL ] rule where: what. fix` |
| `render` | `wrote thermostat.png` | standard error |

`docker run` ends with the command's status: 0 good, 1 the design is refused, 2 wrong usage or a file that cannot be read
or written, which a line on standard error explains.

Your own design works the same in any folder. This one has a title, a value from the state file and a button:

```sh
mkdir -p my-design && cd my-design
cat > garden.lumi.json <<'END'
{
  "lumilang": 1,
  "id": "garden",
  "root": {
    "type": "col", "width": "fill", "height": "fill", "padding": "4mm", "gap": "3mm", "align": "center", "justify": "center",
    "children": [
      { "type": "label", "text": "Garden" },
      { "type": "label", "text": "{fixed(temp, 1)} °C", "reserve": "88.8 °C" },
      { "type": "button", "id": "warmer", "text": "Warmer", "width": "30mm", "height": "10mm",
        "background-color": "surface-2", "border-radius": "3mm", "on": { "tap": { "emit": "garden.warmer" } } }
    ]
  }
}
END
echo '{ "temp": 18.5 }' > garden.state.json
docker run --rm -v "$PWD:/work" lumilang check garden.lumi.json --state garden.state.json
docker run --rm -u "$(id -u):$(id -g)" -v "$PWD:/work" lumilang render garden.lumi.json -o garden.png --state garden.state.json --size 480x320
docker run --rm -u "$(id -u):$(id -g)" -v "$PWD:/work" lumilang render garden.lumi.json -o garden-round.png --state garden.state.json --size 240x240 --shape round
```

- `check` first: it refuses a misspelt node type, while `render` draws a placeholder for it, warns and ends with 0.
- Paths start at the mounted folder, `/work` in the container; a file above it is not seen. The state file is never guessed.
- `-u` makes the picture yours. `check` writes nothing and needs none, except with `--fix`, which changes the design's file. With rootless Docker or Podman use `-u 0`: there, root in
  the container is you.
- Look at the PNG. Any `--size` works, `--shape round` is a panel with round glass, and `lumilang help` lists the other options.
- Neither command uses the network.
- The language is [lumilang/SPEC.md](lumilang/SPEC.md), the colour and font names are in [lumilang/THEME.md](lumilang/THEME.md),
  working designs in [lumilang/examples/](lumilang/examples/INDEX.md).

## Change the engine and test it

The drawing code is C in `lumilang/engine/`; [its map and rules](lumilang/engine/CLAUDE.md) say which file does what. The `dev`
image holds the compiler and the tests. Your folder, mounted at `/lumilang`, is built in place: after an edit, repeat the
second command, which compiles only what changed, and the third. The image is built once.

```sh
docker build --target dev -t lumilang-dev .
docker run --rm -u "$(id -u):$(id -g)" -v "$PWD:/lumilang" lumilang-dev python3 lumilang/render_harness/build.py
docker run --rm -u "$(id -u):$(id -g)" -v "$PWD:/lumilang" lumilang-dev lumilang render lumilang/examples/thermostat/thermostat.lumi.json -o thermostat.png --state lumilang/examples/thermostat/thermostat.state.json --size 480x480
docker run --rm -u "$(id -u):$(id -g)" -v "$PWD:/lumilang" lumilang-dev python3 tools/ci_tests.py run alone
```

`build.py` ends with `render_harness: 37 objects, N compiled`, N being 0 when nothing changed, and stops at a compiler error with
status 1. The last command runs the quick tests, about two minutes: `PASS` or `FAIL` and the command for each, a failed one's output
below it, status 1 when one failed. The slow ones take about a quarter of an hour and
need the Node packages in your folder. One of them, `espresso/test_corner.py`, reads a picture kept in Git LFS and says so when it
is missing: with git-lfs installed, `git lfs pull --include=lumilang/examples/espresso/espresso-480.png` fetches it.

```
docker run --rm -u "$(id -u):$(id -g)" -v "$PWD:/lumilang" lumilang-dev sh -c 'npm ci --prefix lumilang-tools && npm ci && python3 tools/ci_tests.py run 1/1'
```

## Compile the engine for an ESP32

[examples/esp-idf/hello](examples/esp-idf/hello/README.md) is a whole program for an ESP32 with the engine in it. This repository is an
ESP-IDF component: a project names it in its `idf_component.yml`, and LVGL comes from Espressif's registry, unchanged.

To see only what the engine costs, this compiles its sources for the esp32c3 and the esp32s3 with Espressif's image, a download of 4 GB,
and ends with JSON: `code` and `static` RAM in bytes per chip.

```sh
docker run --rm -u "$(id -u):$(id -g)" -e HOME=/tmp -v "$PWD:/lumilang" -w /lumilang espressif/idf:v6.1@sha256:81893c71bb5e570088901f21def8684c25cd2a9020281bd01b843a7655edb18c python3 tools/enginegate.py size
```

The component the panel firmware builds, `lumilang/ports/esp-idf/lumilang`, and the smallest program with it, `lumilang/minimal`, take
build files and a smaller LVGL from [lumilang-firmware](https://github.com/lumilang/lumilang-firmware), so they build only in a clone of that
repository made with `--recurse-submodules`: there, the same `docker run` with
`python3 tools/lumilangmin.py measure --chip esp32c3 --arm shipped --link-only` links the program and prints its flash.

## Use it in ESPHome

[examples/esphome](examples/esphome/guition-4848s040.yaml) is a whole ESPHome program with a LumiLang screen, and
`examples/esphome/qemu` the same one for Espressif's emulator. The component is `esphome/components/lumilang`; it compiles the engine
of its own checkout, so the `ref:` in the YAML is the one version. [esphome/FLASH.md](esphome/FLASH.md) says what a program can
leave out. After a change, with `pip install esphome`:

```sh
python3 tools/esphome_check.py             # reads the three programs' YAML and writes their C++, seconds
python3 tools/esphome_check.py --compile   # compiles them too, and prints their flash
```
