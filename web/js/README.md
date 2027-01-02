# lumilang-engine

The LumiLang renderer in the browser. Many screens on one page, drawn by one engine: the first screen starts it, a further screen
costs only its design.

This package is private until its owner publishes it; install it from the packed file: `npm install ./lumilang-engine-0.1.0.tgz`.
No dependencies. ESM only.

## Five lines

A page needs a static server (a `file://` page is refused by the browser's CORS rule for module scripts and for the `.wasm`);
`python3 -m http.server` is enough.

```html
<script type="module" src="./node_modules/lumilang-engine/element-define.js"></script>
<lumilang-screen src="counter.lumi.json" state='{"name": "Visitors", "count": 3}' width="240" height="160"></lumilang-screen>
<script>
  document.querySelector("lumilang-screen").addEventListener("lumilang-action", (e) => console.log(e.detail.verb));
</script>
```

`counter.lumi.json` is a design, a JSON file the renderer reads (the format is `lumilang/SPEC.md` in the engine repository). The package
ships none; this is a whole one, with `{name}` and `{count}` taken from `state`, and a button that says `counter.more` when it is tapped:

```json
{ "lumilang": 1, "id": "counter",
  "classes": { "key": { "background-color": "surface-1", "color": "fg", "font": "body", "border-radius": "1mm", "padding": "1mm" },
               "cap": { "font": "label", "color": "muted" } },
  "root": { "type": "col", "width": "fill", "height": "fill", "padding": "2mm", "gap": "2mm", "children": [
      { "type": "label", "text": "{name}", "class": "cap", "width": "fill" },
      { "type": "label", "id": "value", "text": "{count}", "font": "body", "width": "fill" },
      { "type": "button", "id": "plus", "width": "fill", "height": "fill", "class": "key", "text": "more",
        "on": { "tap": { "emit": "counter.more" } } } ] } }
```

With a bundler (Vite, webpack 5, Parcel) write `import "lumilang-engine/element"`; it finds `render.wasm` and emits it beside your script
(it emits `render-1x.wasm` too, which is only fetched with `density: 1`; leave it out of what you deploy if you never ask for that).
The same without the element:

```js
import { createEngine } from "lumilang-engine";
const screen = createEngine().open({ canvas });                       // any number of screens, one engine
await screen.show({ document, state: { temp: 21 }, size: "480x320" }); // resolves at its first picture
screen.patch({ temp: 22 });  screen.touch(100, 60, "down");  screen.on("action", ({ verb }) => {});  screen.close();
```

Examples, in the engine repository under `web/examples` (not in the package), built and run in a real browser by CI, each from the packed file: `plain`, `vite-ts` (Vite and TypeScript),
`react-vite` (React 19 and Vite: several live screens, one shared engine, switching designs) and `react-ssr` (React markup rendered on a server
and hydrated).

### React and TypeScript

```tsx
import { LumilangScreen } from "lumilang-engine/react";   // registers the element too
<LumilangScreen src="/thermostat.lumi.json" state={{ temp }} width={240} height={160} onAction={(e) => console.log(e.detail.verb)} />
```

A small component for React 18 and 19: the element's inputs as props, `onReady`, `onAction`, `onFrame` and `onError` with the element's events, and a `ref` to the
element. It works where a server renders the page (Next.js: put it in a client component): the screen is drawn after hydration, with its values and its listeners.
React is an optional peer dependency; only this file imports it.

The bare tag works in React 19 too, with `state={{...}}` and `onlumilang-action={...}`, but only on pages no server renders: React does not set an element's properties or
listeners while it hydrates markup, and says nothing, so the screen would show no values and hear no tap. Its JSX types come with the same import.

Importing the package on a server is safe (it touches no browser object); only drawing needs a browser.

## The element `<lumilang-screen>`

Every input is an attribute and a property; every output is an event.

| Attribute and property | Default | Meaning |
|---|---|---|
| `src` | none | URL of a design, fetched like an `<img>` (CORS applies); changed or removed, the fetch is dropped |
| `document` (property only) | none | the design as text, an object or `Uint8Array`; wins over `src` |
| `state` | none | the values the design reads: JSON text as an attribute, an object as a property. Setting replaces them; `el.patch(values)` merges |
| `theme` | `hearth-dark` | a theme name, or `name/display` for a display class (`hearth-light/mono`, 1-bit e-paper); a name the renderer does not know draws the design with the default look and reports no error |
| `width`, `height` | the element's CSS box | panel pixels. With both and no CSS size the element keeps their proportion. With neither, the element is as wide as its container and three quarters of its width high unless your CSS gives it a height; a CSS box then is the panel's size in pixels |
| `dpi` | `96` | pixels per inch of the panel |
| `shape` | `rect` | `rect` or `round`: the design lays itself out for a round glass, and the picture is the whole rectangle around it; clip it yourself (`border-radius: 50%` on the element) |
| `engine` | `shared` | `shared`: a place in the page's engine; `own`: an instance of its own (for a design you do not trust, see Limits) |
| `loading` | `visible` | when it starts: `eager`, `visible` (within 200 px of the window; until then `status` is `empty`), `idle` |
| `swipe` | on | a sideways drag turns the pages of a design that has them (`on.swipe`), as on a panel; `off`: it does not, and `el.screen.swipe("left")` still can. A carousel around the screen hears no stroke the screen uses; with `off`, it gets those sideways ones |
| `status` (read only, reflected) | `empty` | `empty`, `loading`, `ready`, `error`, `unsupported`, for CSS: `lumilang-screen[status=loading]` |

Properties and methods besides: `ready` (a promise: `{ms}` at the first picture), `screen` (the `Screen` below), `error`, `patch(values)`,
`touch(x, y, "down" | "move" | "up")` (pointer events are wired already: a finger that goes the way of a slider, a drag or a list under it moves that, any other scrolls the page), `refresh()`. Slots: `placeholder` (shown until the first picture),
`fallback` (shown when `status` is `unsupported`), `error` (shown when `status` is `error`: what a visitor sees when a design is refused or not fetched; with none, the element stays empty). The canvas is `part="canvas"`.

| Event (bubbles, composed) | `detail` |
|---|---|
| `lumilang-ready` | `{ms}`: the first picture was drawn |
| `lumilang-action` | `{verb, from?, value?, text?, length?}`: what the design emits on a tap, a hold, a drag or a typed entry (`value` a number, `text` a text field's text, `length` a secret field's length); `sys.*` verbs are not passed on |
| `lumilang-frame` | `{ms, first}`: only costs something once a listener exists |
| `lumilang-error` | `{code, message}`; `code` is `load` (design not fetched), `design` (the renderer refused it: the message is the renderer's own reason, in its words), `engine` (module not loaded), `crash` (this design trapped the renderer), `unsupported` (no WebAssembly, or the page policy forbids it) |

A refused design leaves the picture that was there (a first design that is refused leaves the element empty: use the `error` slot). A screen removed from the page gives its place back; the next screen takes it.
Importing the package on a server (Node) touches no browser object.

## Engine options (`createEngine(options)`), none needed

| Option | Default | Meaning |
|---|---|---|
| `maxScreens` | `200` | screens one instance takes before the next screen opens a second instance |
| `start` | `"first"` | `"first"`: the module is fetched at the first screen; `"now"`: at `createEngine` |
| `density` | `2` | device pixels per panel pixel: `2` draws with `render.wasm`, `1` with `render-1x.wasm`; `show({ density })` sets it for one screen |
| `theme` | `"hearth-dark"` | for a screen that names none |
| `wasm` | beside the script | where the module lies: URL, `Response`, bytes, `WebAssembly.Module`, or a promise of any |

`show({document, state, theme, size, shape, dpi, density, alpha, clock, engine, grow})` takes `size` as `"WxH"` panel pixels (default `"480x320"`); `clock: true` feeds
`g.time.*` from the page's clock once a minute, each second to a design that reads `g.time.second`; `alpha: true` draws nothing under the design, so the page shows through; `grow: true` lays the next version of a design over the one on the screen, which stays if it is refused. A screen far from the
window can give its canvas's memory back: `screen.near(false)` after `screen.visible(false)`; `near(true)` draws it again before it is seen. `engine.info()` says what the engine holds: screens, instances and each instance's memory in bytes.
The page's own engine is `pageEngine()`; `setEngine(createEngine({...}))` before the first screen replaces it, so the element can use your options.

## Drawn in a worker

A page with much to do, or large screens, can have them drawn beside its own thread, by the same engine with the same interface:

```js
import { createWorkerEngine } from "lumilang-engine/worker";
const engine = createWorkerEngine();              // options as createEngine, and `worker`: one already started from lumilang-engine/worker.js
const screen = engine.open({ canvas });

import { setEngine } from "lumilang-engine";      // or for every <lumilang-screen>, before the first one
setEngine(createWorkerEngine());
```

Only a page that imports it loads it. A browser that cannot hand a canvas to a worker gets the pixels sent instead. Where a worker may not start, each screen says `error` with the code `unsupported`.

## What it costs (measured)

Measured by `web/test/browser/measure.mjs` [host: a 16-CPU lab server, headless Chrome for Testing 161.0.8219.4 through playwright, the package served from
loopback, so no download time]. Each figure is the median of 7 runs with the range in brackets; every run is a fresh browser and a fresh page. The design is the
counter of `web/examples/designs` at 240x160 panel pixels, density 2 (a 480x320 canvas), the package as built from branch `npm-package`. These are
levels on that machine, not comparisons with another build; on a phone they are larger.

| Quantity | Of what | Measured |
|---|---|---|
| First screen, from adding the element to its picture | module fetched, compiled, instance made, first frame | 75 ms (58 to 96) |
| Second screen, same measure | added to the engine that is running | 11.0 ms (4.2 to 20.2) |
| The renderer's own time for a first frame (`lumilang-ready` `ms`) | the first screen of a page | 13.5 ms (11.6 to 31.0) |
| Same | each of eight screens added at once to one engine, 56 frames | 1.0 ms median (0.7 to 25.2; the large one is the page's first frame) |
| Eight screens added at once, until all are drawn | one shared engine | 88 ms (68 to 100) |
| Same | `engine="own"`: eight instances | 96 ms (86 to 120) |
| Wasm linear memory after the eight are drawn (sum of `memory.buffer.byteLength`, `engine.info()`) | one shared engine | 2.13 MiB in 1 instance |
| Same | eight own instances | 16.50 MiB in 8 instances (8 times 2.06 MiB) |
| JavaScript heap the eight add (CDP `JSHeapUsedSize`, after minus before) | shared / own | 0.41 MiB (0.39 to 0.45) / 0.83 MiB (0.81 to 0.85) |
| A refused design added among eight shared, until it is told so | the eight are not drawn again | 7.6 ms (6.3 to 15.6) |

Eight screens in one engine take 14.37 MiB less wasm memory than eight instances (87 % of the 16.50 MiB) and are drawn 8 ms (8 % of 96 ms) sooner at
the median, which is less than the runs differ among themselves. What the browser keeps for each canvas is not in these figures.

What a page downloads, each file compressed by itself (node zlib; gzip level 9, brotli quality 11): `render.wasm` 1,967,893 B raw, 648,805 B gzip,
527,869 B brotli; the nine scripts of the element and the interface 102,242 B raw, 34,946 B gzip, 30,470 B brotli, of which `places.js`, whose
stroke and press it is, 16,570 B, 6,221 B and 5,513 B; the two scripts only a page that draws in a worker loads 10,800 B, 3,919 B and 3,417 B; `render-1x.wasm` (only with `density: 1`)
1,255,385 B raw, 502,382 B gzip, 415,306 B brotli. The packed file (`npm pack`, which gzips) is about 1.9 MB.

## Limits

- `createEngine()` draws on the page's own thread, which waits while a frame is drawn (the figures above); `lumilang-engine/worker` draws beside it.
- A worker's screen takes its canvas for good and has no `tree()`; `places()` is what the worker sent last.
- The processor draws every pixel. The graphics chip's drawing (`render-list.wasm`, `lumilang-engine/chip`) ships in the package, but the element and the
  engine do not use it.
- A design the renderer refuses changes nothing for the other screens. A design that crashes the renderer (a screen of 20000x20000
  pixels does, by running it out of memory) ends the shared instance: the other screens start again at once from their designs and the page's newest values, so what
  only the screen held is lost: a scroll position, text typed and not sent, a value a tap wrote with `set`, a press in progress. That design then gets an instance of
  its own. `engine="own"` keeps a design you do not trust apart from the start.
- A design's icon provider is not fetched: the website's own host still does that.
- A screen asked for before the module is there is drawn when it is; a press before the first picture is dropped, not queued.
- Density 2 draws four device pixels per panel pixel: a 480x320 screen holds a 960x640 canvas.
- Needs `'wasm-unsafe-eval'` in a page's `script-src`; the element's style is a constructed stylesheet, so `style-src` needs no `'unsafe-inline'`. In a browser that has those it makes no markup from strings, so
  `require-trusted-types-for 'script'` is fine.
  Loaded from another origin the package's files need CORS.
- Preparing a screen ahead of its being shown is not built; the place for it is marked in `engine.js` ("FIRST-SWITCH").
- Typed entry, links and icons: a design's text fields report their text in `lumilang-action`; the pictures of image links and icons are not fetched (a design cannot make the page fetch anything), so they stay blank.
- Licence: AGPL-3.0-only. What that means for a page that serves these files to its visitors is a question for the package's owner; nothing here decides it.
