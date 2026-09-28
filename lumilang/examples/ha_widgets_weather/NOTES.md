# ha_widgets_weather

A Home Assistant wall panel's weather: the forecast tile, the weather now
beside four days (or above them on a small panel), and the weather card,
the next hours and a row per day.

## What this demonstrates

- **Columns and rows from the server's arrays.** A day column is one node
  in a `repeat` of four whose `binding` names the arrays `days`, `glyphs`
  and `ranges`; the card's hours and days are the same over their own
  arrays. The server sends lists, and the document says once what an entry
  looks like.
- **Today on a pill.** The first column's class is conditional on `i == 0`.
- **Ranges on one scale.** Each day's bar is placed by an `at` and sized by
  a `width` expression over two numeric arrays, `lo` and `hi`, against the
  week's `lo_week` and `hi_week`: a cold day sits left of a warm one.
- **Side or stacked.** The tile is a row; on a compact panel a `when`
  patch turns it into a column, the days under the weather now.

## What it costs

Measured directly: 16,216 B live / 22,165 B at its peak of this document's
own memory, plus 53,320 B used / 54,640 B at its high-water mark of LVGL's
shared pool.

## Look at

At 800x480: the tile at the left with Today on its pill, the card at the
right with Wednesday's bar furthest right, the warmest day.
