# pages

Four existing examples as the pages of one document: a few Home Assistant
controls under a header bar (page 1), the mixer (page 2), the living room
(page 4) and the clock (page 5). There is no page 3: the request named pages
1, 2, 4 and 5 and nothing for 3, so nothing was invented. This variant picks
the page with a local key; the `pages_*` examples beside it show the same four
pages reached other ways, and the table below says what each costs.

## What this demonstrates

- **A page is shown by a key the panel owns.** Each page is a column with
  `"hidden": {"expr": "page != 2"}`; a dot's tap is `{"set": {"page": 2}}`,
  written on the panel with no round trip, and the dot's `checked` is
  `page == 2`, so the dots always say where you are and every dot is a 7 mm
  target. A server can also send `page` to open one.
- **A hidden page is not built.** Only the page `page` names has widgets; the
  others are document only. Switching rebuilds the screen with the new page,
  and a value change on a page you cannot see moves nothing.
- **The pages are the examples, not copies.** Each page is that example's
  own document, merged with its classes and state keys; the clock is
  clock-face's dial as a component whose only inputs are the three hand
  bindings, the one place a time source plugs in.

## What it costs

Measured on a 32-bit build of the renderer with the panel's 96 KB LVGL pool:
widgets built, the document's own heap (live after the build / peak during
it) and the pool (used / high-water). "Budget" is what the panel charges a
document before building it. Instructions are counted on a desktop build of
the same code: a count, not a time; at one per cycle 10 M is about 40 ms at
240 MHz and 60 ms at 160 MHz, an estimate. 480x320 and 320x240 measure the
same to within a few hundred bytes.

| | built | heap | pool | budget | build | switch page | change on a hidden page | at rest, per s |
|---|--:|--:|--:|--:|--:|--:|--:|--:|
| page 1 alone | 61 | 9.7 / 10.1 KB | 15.7 / 15.9 KB | 34.9 KB | 14.7 M | | | 0.14 M |
| page 2 alone | 34 | 7.1 / 7.6 KB | 9.8 / 10.1 KB | 20.0 KB | 8.3 M | | | 53 M (meter moving) |
| page 4 alone | 17 | 16.5 / 17.0 KB | 5.2 / 5.4 KB | 8.1 KB | 9.2 M | | | 0.14 M |
| page 5 alone | 6 | 2.2 / 3.1 KB | 1.6 / 1.8 KB | 4.9 KB | 1.4 M | | | 0.12 M |
| **pages** (local key) | 69 | 25.0 / 25.6 KB | 17.8 / 18.0 KB | 70.9 KB | 22.6 M | 9.6 M, rebuilt | 0.39 M, nothing built | 0.14 M |
| pages_carousel | 143 | 40.4 / 40.8 KB | 38.3 / 38.8 KB | 76.8 KB | 41.5 M | 0.07 M, a scroll | 36.4 M, every page rebuilt | 1.35 M |
| pages_scroll, pages_snap | 143 | 40.4 / 40.8 KB | 38.3 / 38.8 KB | 76.8 KB | 41.5 M | 0.07 M, a scroll | 36.4 M | 1.35 M |
| pages_overview, pages_drill | 15 | 21.0 / 23.3 KB | 4.3 / 4.5 KB | 82.8 KB | 10.5 M | 8.8 M, rebuilt | 0.36 M | 0.14 M |
| pages_sheet (page 2, sheet down) | 46 | 25.1 / 25.7 KB | 13.0 / 13.4 KB | 83.5 KB | 17.1 M | sheet up: 13.6 M | 10.9 M, rebuilt | 55 M |
| pages_sonos (page 2) | 154 charged | 34,286 / 35,256 B | 26,012 B high-water | 70,818 B | | | | |

The document is 28-30 KB of JSON and its state 0.5-0.9 KB, for every variant.

**Read across:** the local key builds one page, so its pool is the largest
page plus the dots (17.8 KB against the carousel's 38.3 KB); the carousel
builds every page, so it scrolls between them for almost nothing but pays
for all of them all the time. Every built page also costs on every update:
page 1's header chips are pictures picked from a list, which the panel
cannot patch, so while page 1 is built any value change rebuilds the whole
screen - always, in the carousel. And the carousel's off-screen meter keeps
computing (1.35 M against 0.14 M at rest).

**Every board charges the same budget**, because the 96 KB pool is the same on every board. Pages on one key (`hidden: {"expr": "page != N"}`) are charged the dearest page, not their sum (#1445): the local-key document 38.2 KB (69.7 KB before) for a screen that uses 17.8 KB. `pages_sonos/`, sonos_mixer as page 2, was charged 117.2 KB against 91.0 KB and refused everywhere; it is now charged 70.8 KB and its page 2 peaks at 26,012 B of pool over boot and 35,256 B of document heap (wasm32, 480x320). With no `page` in the state every page shows; each one past the first is checked against the pool before it is built, and refused (F111) with the previous screen back when it does not fit.

On a board without PSRAM, emulated, the internal heap free after each
document stayed above 114 KB for the one-page variants and 98 KB for the
carousel, with a low of 69 KB while a refused document was read beside the
carousel; the emulator has no radio, so a board with Wi-Fi up has less.

## Which to use

The local key: it builds one page, its dots are live and tappable, and a
change on another page costs nothing. A carousel follows the finger, which
the key cannot (a page appears, it does not slide in), so keep it for a
short strip of light cards. The trade-offs, and what panels elsewhere do, are
in [the page navigation research](https://github.com/OWNER/display-fleet/blob/main/research/page-navigation.md).

## Look at

Page 1: the header bar with its chips and bell over Kitchen (lit), Hall and
Movie night, the dimmer at 64 %, and four dots with the first lit. The page
renders show the mixer, the living room and the clock with their own dot lit.
