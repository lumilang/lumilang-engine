# web/ - the renderer in the browser, and the package it is shipped as

One build of the LumiLang renderer as WebAssembly, made from this repository alone, and the folder `npm pack` takes.
The package stays `"private": true` until its owner publishes it; nothing here publishes anything.

    python3 web/build.py            build the modules and the folder web/build/package
    python3 web/build.py --check    build twice from nothing and fail unless every file has the same bytes
    python3 web/test/test_package.py        the folder's contents, in CI (tools/ci_tests.py PACKAGE)
    python3 web/test/test_same_pixels.py --against DIR   every document, through these modules and another build's
    node web/test/test_engine.mjs web/build/package                    the interface in node, against the built folder
    node web/test/browser/test_examples.mjs web/build/package           the examples, packed and installed, in headless Chromium (tools/ci_tests.py EXAMPLES)
    node web/test/browser/measure.mjs web/build/package --runs 7        the figures in js/README.md "What it costs"
    python3 web/copies.py TREE      a tree that keeps its own copy of these files (a second implementation)

| Folder | What it is |
|---|---|
| `driver/` | `host_render.c`, the program the modules are built from, with the live-frame protocol `js/contexts.js` speaks; the 2x faces (`hidpi/`); `web_stubs.c`, what the web build has no runtime behind |
| `view/` | the little of the panel's view layer the driver draws through (documents read piece by piece, a view onto the glass, the theme a server sets) and `plug_doc_types.h`, its document types |
| `js/` | what the package ships beside the modules: `wasi.js` (the WASI calls the modules import), `contexts.js` (many documents in one instance), `args.js` (a frame's command line), `engine.js` (`createEngine`: the pool of instances, the screens in them and their frame loop), `places.js` (where a screen takes a finger, and whether a stroke is the screen's or the page's), `touch.js` (the pointers of the element, by that rule), `element.js` (`<lumilang-screen>`), `worker-engine.js` and `worker.js` (the same engine in a worker, loaded only by a page that imports it), `element-define.js`, `index.js` and `react.js` (the entries; only the last imports React, an optional peer), the `.d.ts` files and `README.md`, the package's own README (WEB-141) |
| `examples/` | plain HTML, Vite with TypeScript, React with Vite and React rendered on a server, and the designs they draw; not in the package, installed from its `.tgz` by the test |
| `deps/` | the pinned wasi-sdk |
| `test/` | the node runner and the tests; `test/test_engine.mjs` (the interface in plain node), `test/browser/test_examples.mjs` (the examples in headless Chromium), `test/browser/test_touch.mjs` (a finger on a screen in a page that scrolls), `test/browser/test_worker.mjs` (the worker's pictures against the page engine's) and `test/browser/measure.mjs` (the figures the package README states) |

Built with `-DLUMILANG_WEB=1`: no navigation bar (a panel's own), no plugin runtime and no screen bundle. Everything else is the
renderer another simulator build draws; `test/test_same_pixels.py` holds the two equal when given that build.

Other trees that once kept copies of this driver, the faces, the view layer and both scripts take the package instead; `copies.py`
is the check that finds a copy that remains.
