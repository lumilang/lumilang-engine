# web/ - the renderer in the browser, and the package it is shipped as

One build of the LumiLang renderer as WebAssembly, made from this repository alone, and the folder `npm pack` takes.
The package stays `"private": true` until its owner publishes it; nothing here publishes anything.

    python3 web/build.py            build the modules and the folder web/build/package
    python3 web/build.py --check    build twice from nothing and fail unless every file has the same bytes
    python3 web/test/test_package.py        the folder's contents, in CI (tools/ci_tests.py PACKAGE)
    python3 web/test/test_same_pixels.py --against DIR   every document, through these modules and another build's
    python3 web/copies.py TREE      a tree that keeps its own copy of these files (a second implementation)

| Folder | What it is |
|---|---|
| `driver/` | `host_render.c`, the program the modules are built from, with the live-frame protocol `js/contexts.js` speaks; the 2x faces (`hidpi/`); `web_stubs.c`, what the web build has no runtime behind |
| `view/` | the little of the panel's view layer the driver draws through (documents read piece by piece, a view onto the glass, the theme a server sets) and `plug_doc_types.h`, its document types |
| `js/` | `wasi.js` (the WASI calls the modules import) and `contexts.js` (many documents in one instance) |
| `deps/` | the pinned wasi-sdk |
| `test/` | the node runner and the tests |

Built with `-DLUMILANG_WEB=1`: no navigation bar (a panel's own), no plugin runtime and no screen bundle. Everything else is the
renderer the panel firmware's simulator builds; `test/test_same_pixels.py` holds the two equal.

The panel firmware kept copies of this driver, the faces, the view layer and both scripts until the second step of the move; `copies.py`
is the check that finds one that remains.
