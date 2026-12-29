# lumilang-engine

The LumiLang renderer in the browser. Many screens on one page, drawn by one engine: the first screen starts it, a further screen
costs only its design.

This package is private until its owner publishes it; install it from the packed file: `npm install ./lumilang-engine-0.1.0.tgz`.
No dependencies. ESM only.

## Five lines

```html
<script type="module" src="./node_modules/lumilang-engine/element-define.js"></script>
<lumilang-screen src="thermostat.lumi.json" state='{"temp": 21}' width="480" height="320"></lumilang-screen>
<script>
  document.querySelector("lumilang-screen").addEventListener("lumilang-action", (e) => console.log(e.detail.verb));
</script>
```

With a bundler (Vite, webpack 5, Parcel) write `import "lumilang-engine/element"`; it finds `render.wasm` and emits it beside your script.
The same without the element:

```js
import { createEngine } from "lumilang-engine";
const screen = createEngine().open({ canvas });                       // any number of screens, one engine
await screen.show({ document, state: { temp: 21 }, size: "480x320" }); // resolves at its first picture
screen.patch({ temp: 22 });  screen.touch(100, 60, "down");  screen.on("action", ({ verb }) => {});  screen.close();
```

Examples, in the engine repository under `web/examples` (not in the package), built and run in a real browser by CI, each from the packed file: `plain`, `vite-ts` (Vite and TypeScript),
`react-vite` (React 19 and Vite: several live screens, one shared engine, switching designs). No wrapper packages: React 19 sets
the element's properties (`state={{...}}`) and listens to its events (`onlumilang-action`) itself; `lumilang-engine/react` is types only.

## The element `<lumilang-screen>`

Every input is an attribute and a property; every output is an event.

| Attribute and property | Default | Meaning |
|---|---|---|
| `src` | none | URL of a design, fetched like an `<img>` (CORS applies); changed or removed, the fetch is dropped |
| `document` (property only) | none | the design as text, an object or `Uint8Array`; wins over `src` |
| `state` | none | the values the design reads: JSON text as an attribute, an object as a property. Setting replaces them; `el.patch(values)` merges |
| `theme` | `hearth-dark` | a theme name, or `name/display` for a display class (`hearth-light/mono`, 1-bit e-paper) |
| `width`, `height` | the element's CSS box | panel pixels. With both and no CSS size the element keeps their proportion |
| `dpi` | `96` | pixels per inch of the panel |
| `shape` | `rect` | `rect` or `round` |
| `engine` | `shared` | `shared`: a place in the page's engine; `own`: an instance of its own (for a design you do not trust, see Limits) |
| `loading` | `visible` | when it starts: `eager`, `visible` (within 200 px of the window), `idle` |
| `status` (read only, reflected) | `empty` | `empty`, `loading`, `ready`, `error`, `unsupported`, for CSS: `lumilang-screen[status=loading]` |

Properties and methods besides: `ready` (a promise: `{ms}` at the first picture), `screen` (the `Screen` below), `error`, `patch(values)`,
`touch(x, y, "down" | "move" | "up")` (pointer events are wired already), `refresh()`. Slots: `placeholder` (shown until the first picture),
`fallback` (shown when `status` is `unsupported`). The canvas is `part="canvas"`.

| Event (bubbles, composed) | `detail` |
|---|---|
| `lumilang-ready` | `{ms}`: the first picture was drawn |
| `lumilang-action` | `{verb, from?, value?}`: what the design emits on a tap, a hold or a drag; `sys.*` verbs are not passed on |
| `lumilang-frame` | `{ms, first}`: only costs something once a listener exists |
| `lumilang-error` | `{code, message}`; `code` is `load` (design not fetched), `design` (the renderer refused it: the message is its reason), `engine` (module not loaded), `crash` (this design trapped the renderer), `unsupported` (no WebAssembly, or the page policy forbids it) |

A refused design leaves the picture that was there. A screen removed from the page gives its place back; the next screen takes it.
Importing the package on a server (Node) touches no browser object.

## Engine options (`createEngine(options)`), none needed

| Option | Default | Meaning |
|---|---|---|
| `maxScreens` | `200` | screens one instance takes before the next screen opens a second instance |
| `start` | `"first"` | `"first"`: the module is fetched at the first screen; `"now"`: at `createEngine` |
| `density` | `2` | device pixels per panel pixel: `2` draws with `render.wasm`, `1` with `render-1x.wasm` |
| `theme` | `"hearth-dark"` | for a screen that names none |
| `wasm` | beside the script | where the module lies: URL, `Response`, bytes, `WebAssembly.Module`, or a promise of any |

`show({document, state, theme, size, shape, dpi, clock, engine})` takes `size` as `"WxH"` panel pixels (default `"480x320"`); `clock: true` feeds
`g.time.*` from the page's clock once a minute. `engine.info()` says what the engine holds: screens, instances and each instance's memory in bytes.
The page's own engine is `pageEngine()`; `setEngine(createEngine({...}))` before the first screen replaces it, so the element can use your options.

## What it costs (measured)

Measured by `web/test/browser/measure.mjs` [host: a 16-CPU lab server, headless Chrome for Testing 161.0.8219.4 through playwright, the package served from
loopback, so no download time]. Each figure is the median of 7 runs with the range in brackets; every run is a fresh browser and a fresh page. The design is the
counter of `web/examples/designs` at 240x160 panel pixels, density 2 (a 480x320 canvas), the package as built from branch `npm-package`. These are
levels on that machine, not comparisons with another build; on a phone they are larger.

| Quantity | Of what | Measured |
|---|---|---|
| First screen, from adding the element to its picture | module fetched, compiled, instance made, first frame | 54 ms (52 to 57) |
| Second screen, same measure | added to the engine that is running | 9.7 ms (5.1 to 12.6) |
| The renderer's own time for a first frame (`lumilang-ready` `ms`) | the first screen of a page | 12.7 ms (12.3 to 14.8) |
| Same | each of eight screens added at once to one engine, 56 frames | 1.0 ms median (0.7 to 17.8; the large one is the page's first frame) |
| Eight screens added at once, until all are drawn | one shared engine | 71 ms (66 to 87) |
| Same | `engine="own"`: eight instances | 81 ms (79 to 93) |
| Wasm linear memory after the eight are drawn (sum of `memory.buffer.byteLength`, `engine.info()`) | one shared engine | 2.13 MiB in 1 instance |
| Same | eight own instances | 16.50 MiB in 8 instances (8 times 2.06 MiB) |
| JavaScript heap the eight add (CDP `JSHeapUsedSize`, after minus before) | shared / own | 0.78 MiB (0.31 to 0.78) / 0.76 MiB (0.75 to 0.77) |
| A refused design added among eight shared, until the other eight are drawn again | the others start again in a new instance | 32 ms (30 to 34) |

Eight screens in one engine take 14.37 MiB less wasm memory than eight instances (87 % of the 16.50 MiB) and are drawn 10 ms (12 % of 81 ms) sooner at
the median. The heap the page's own objects need does not differ. What the browser keeps for each canvas is not in these figures.

What a page downloads, each file compressed by itself (node zlib; gzip level 9, brotli quality 11): `render.wasm` 1,961,347 B raw, 646,302 B gzip,
526,414 B brotli; the seven scripts of the element and the interface 69,733 B raw, 23,468 B gzip, 20,361 B brotli; `render-1x.wasm` (only with `density: 1`)
1,248,860 B raw, 499,870 B gzip, 413,383 B brotli. The packed file (`npm pack`, which gzips) is 1,874,308 B.


## Limits

- The main thread draws. There is no worker yet; a screen's frame blocks the page for the time it takes to draw it (the figures above).
- The processor draws every pixel. The graphics chip's drawing (`render-list.wasm`, `lumilang-engine/chip`) ships in the package, but the element and the
  engine do not use it.
- A design the renderer refuses ends the shared instance: its other screens start again from their designs in a new one, and the refused design gets an
  instance of its own (figures above). A page of screens whose designs people type sees this on every refusal.
- A design's icon provider is not fetched, and one design cannot be laid over another (`grow`): the website's own host still does both.
- A screen asked for before the module is there is drawn when it is; a press before the first picture is dropped, not queued.
- Density 2 draws four device pixels per panel pixel: a 480x320 screen holds a 960x640 canvas.
- Needs `'wasm-unsafe-eval'` in a page's `script-src`; the element's style is a constructed stylesheet, so `style-src` needs no `'unsafe-inline'`.
  Loaded from another origin the package's files need CORS.
- Preparing a screen ahead of its being shown is not built; the place for it is marked in `engine.js` ("FIRST-SWITCH").
- Licence: AGPL-3.0-only. What that means for a page that serves these files to its visitors is a question for the package's owner; nothing here decides it.
