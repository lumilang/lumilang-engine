# turntable_house_v2

turntable_house written down to cost less. It has the same house, the same drag, the same two tabs and the same readings. In every state it draws identically to `turntable_house`, apart from the anti-aliasing seams that its shadows no longer have.

## What this demonstrates

A generator can decide most of what the panel would otherwise decide on every frame. Every plane turntable_house splits its painter order on, and every wall's facing, is axis-aligned. So the turn falls into four quarters, and inside a quarter neither the order nor any wall's facing changes. The document has one `shapes` group per quarter, hidden by the same two tests that turntable_house's groups read. Each group holds only the faces that quarter can see, already back to front. A face whose shade step cannot change inside its quarter carries that step as a plain class. A `hidden` expression stays only on a face whose facing can change inside its quarter: the slanted roof and car glasshouse, and a wall at the one yaw where it turns edge-on. A pick stays only on a shade step that a quarter actually crosses.

The rest follows the same idea:

- **Shadows are one polygon each.** A box's shadow is the hull of its foot and of its foot moved away from the light. Which corners make that hull changes four times a turn, so each shadow is four polygons, one per range of the turn, each shown only in its range. turntable_house draws five polygons per box (the moved foot and the four sides between it and the foot), and every one of them is redrawn on every drag step.
- **The flows are one line, not three.** turntable_house draws each flow three times, one line per weight, and hides two of them. Here a single line picks its weight from the reading with a class (`w0`, `w1`, `w2`).
- **The tank is drawn by the group.** Its four boxes are shapes in the quarter's group (a shape box takes the same gradient and radius), not four widgets.
- **Hot classes come first.** The panel finds a class by walking the class table, so the shade and quiet classes that the shapes read on every step are put at the top of the table.
- **A tab's flows and readings keep their own groups.** When a group is hidden, nothing inside it is built. When a single shape is hidden, it is still built, along with its points.

## What it costs

Measured in the energy view with the car charging, on a 480x320 panel: 188,401 B live / 190,301 B at its peak of this document's own memory once parsed, plus 20,252 B used / 21,404 B at its high-water mark of LVGL's shared pool, for 56 widgets. The table compares that with turntable_house measured in the same way at the same time. Instructions are x86-64 instruction counts on the host. Heap and pool are the wasm32 build, which uses the board's 4-byte pointers. A "step" is the state change plus the frame it draws.

| | turntable_house | turntable_house_v2 | change |
|---|---|---|---|
| open (parse, build, first frame) | 167.9 M | 150.4 M | −10.4 % |
| one drag step (yaw 0 to 1) | 24.5 M | 19.7 M | −19.6 % |
| a step that flips a face (yaw 5 to 6) | 25.8 M | 20.6 M | −19.9 % |
| a step into the next quarter (yaw 57 to 58) | 112.1 M | 93.3 M | −16.7 % |
| switching tab | 111.4 M | 93.0 M | −16.4 % |
| a reading that moves no shape (`pv_kw`) | 6.1 M | 4.9 M | −19.4 % |
| heap at its peak | 207,584 B | 190,301 B | −8.3 % |
| of which outside the parsed document | 109,209 B | 93,102 B | −14.7 % |
| LVGL's pool at its high-water mark | 24,408 B | 21,404 B | −12.3 % |
| widgets | 66 | 56 | −10 |
| document text | 451,614 B | 466,937 B | +3.4 % |

Crossing into the next quarter and switching tab still build the screen again, as they do for turntable_house. The text grows because a face that two quarters can see is written in both of them. Minified, it is 229,622 B against 227,182 B (+1.1 %).

## What each change is worth

Each change below was switched off on its own, with everything else kept. The rows are ranked by what switching it off costs. These figures were measured on the document with its expressions written without spaces.

| change | open | drag step | heap peak |
|---|---|---|---|
| visibility decided per quarter | −15.0 M | −0.32 M | −22,714 B |
| box shadows as hulls | −2.4 M | −3.51 M | +1,113 B |
| one flow line, its weight a pick | −4.6 M | +0.07 M | −16,592 B |
| shade steps decided per quarter | −4.5 M | −0.15 M | −4,881 B |
| class table, hot classes first | −4.1 M | −0.30 M | 0 |
| a tab's flows in their own groups | −2.3 M | +0.04 M | −2,668 B |
| the tank drawn by the group | −1.2 M | −0.30 M | 0 (5 widgets and 1,416 B of pool fewer) |
| the house's shadow as a hull | −0.7 M | −0.51 M | −580 B |

The quarter groups are not a saving on their own. They are only the place where those decisions can be made: with everything else switched off, the document costs more than turntable_house (heap +39 KB, open +29 M).

Tried and not kept, measured:

- **Polar points for shapes on the ground**, `{"radius": r, "angle": {"expr": "g - yaw"}}` in a box with the camera's tilt as its aspect. This saves 11.8 KB of heap and 11 M instructions at open. But the box is laid out in whole pixels, so ground corners move by a pixel: 10,460 pixels differ across the ten renders.
- **One group per quarter and tab**, which takes the tab out of every quiet look. It saves 0.67 M per drag step but adds 26 KB of heap and 104 KB of text.
- **Both tabs' readings in one group**, each line hidden by the tab. This adds 1.7 KB of heap and 0.16 M per step, because a hidden shape is still built.
- **`repeat` for the garage door's ribs and the heat pump's grille.** Their step is not a whole number of pixels, so the copies land one pixel away from where the written-out lines did.
- **Dropping turntable_house's disc pieces that a later piece covers.** No piece is covered at every board size, so none can be dropped.

## Rules this suggests

- Decide on the generator what cannot change. If a condition reads only a key that the panel itself writes, evaluate it over the key's whole range. If it always holds, or never holds, inside a range, write the answer and not the condition.
- Hide many shapes with one condition on their group. A hidden group is not built at all, while a hidden shape is still built, along with its points.
- A conditional class costs more on every re-read than a `hidden` does. Put a pick only where the look really changes.
- Draw a union of same-coloured polygons as one polygon. Every polygon is filled row by row and stroked edge by edge.
- Put the classes the shapes use most first in the class table.
- An object that is only a few boxes belongs in its `shapes` group, not in widgets.

## Look at

The renders here match turntable_house's beside it, except that each shadow is one even shade where turntable_house's has faint seams between the pieces it is drawn from. Without that change, 130 of 131 states drawn for the comparison match pixel for pixel. The 131 states are every 10° of the turn in both tabs, the yaws on either side of each quarter's edge, every reading's extremes and three board sizes. The one exception is the exact yaw where turntable_house draws the left-hand objects in the order of the next quarter: there 7 pixels differ.
