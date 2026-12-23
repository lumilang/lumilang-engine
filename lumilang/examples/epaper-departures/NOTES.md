# epaper-departures

The next trams and buses from the stop by the house, for a 7.5-inch 1-bit e-paper at 800x480 by the front door: when to leave in large figures, the line drawn as a map with the next tram on it, and four departures. Made-up data.

## What this demonstrates

- **The door's question first.** `leave` (minutes) is drawn in large figures from baked outlines in a reversed block; at 0 the block says "Leave now". Everything else is the table a stop would show.
- **A map that carries a value.** `tram_at` places the next tram along the drawn line, in stops from the first one (1.4 is between the second and the third); a negative value hides it.
- **Two kinds of line in one ink.** `kind1` to `kind4` pick a square block for a tram and a block with cut corners for a bus.
- **What changes each minute sits together.** The panel refreshes one rectangle around every changed pixel, so the stamp sits in the block beside the leaving time and not at the foot: from 07:41 to 07:44, 3,535 pixels change and the rectangle covers 55 % of the glass, where a stamp at the foot made it 70 %. Place values that change together close to each other.
- **Still by design.** Nothing moves: on this glass a value snaps, and only the pixels that changed refresh.

## What it costs

20,905 bytes minified, 3,937 gzipped, 49 nodes. The LVGL pool peaks at 2,768 bytes on the host; heap on the panel not measured.

## Look at

Rush hour: the block says "Leave in 3 min", the tram sits between Rope Walk and Linden Sq., and the minutes are the largest figures in each row, right-aligned.
