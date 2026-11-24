# shipped-icons

Five Material Design icons the panel does not carry (`bike`, `garage-variant`, `cactus`, `washing-machine`,
`solar-panel`) as `path` children of a `shapes` group, at 14 mm and again at 6 mm.

## What this demonstrates

- **A document ships its own icons.** The firmware carries a small fixed set of `mdi:` bitmaps; any other
  Material Design icon travels in the document as one vector path, so the panel stores no icon it was not asked
  to draw. Each path is the icon's outline on the 24-unit `view`; the box's size stretches it, so one `d` serves
  both sizes with no second copy and no blur.
- **How an author gets an icon.** `lumilang-icons shape <name> --size 6 --class icon` (lumilang-tools,
  `packages/lumilang-icons`; `npm run build -w packages/lumilang-icons` fetches the pinned `@mdi/js`) writes the
  shapes node of any of the 7,447 names in Material Design Icons 7.4.47; the generator holds the five `d` strings it wrote.
- **Paint is the class's.** `ink` fills in `accent`.

## What it costs

Measured on the host harness: a path icon is about 510 B of document (a `d` of 137 to 767 B), 364 B of heap
while the screen lives and about 215,000 instructions to build and draw once at 24 px, averaged over these five;
the group keeps one edge buffer (52 B an edge) shared by every path. Twenty such icons build on
esp32-2424s012's 105,924 B of LumiLang heap. A document without path icons costs what it did.

## Look at

Two rows of the same five icons, large above and small below, filled `accent` on the dark ground; the bike
keeps its two wheel rings and the washing machine its round window.
