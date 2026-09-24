# bar-progress

A firmware download screen: a version string, a bar tracking bytes
downloaded, and the percentage written out below it — the plainest
possible bound value, no motion words at all.

## What this demonstrates

Every number on the screen is a bound value, not a literal: the bar's
fill and the percentage text move together as the underlying byte count
updates, the way a real download reports progress rather than jumping
straight to a finished state.

## What it costs

Measured directly: 2,738 B live / 4,422 B at its peak of this document's
own memory, plus 11,064 B used / 11,984 B at its own high-water mark of
LVGL's shared pool.

## Look at

"Download" over "v0.1.3", a bar at 62% against "1.0 / 1.6 MB", and "62%"
written underneath. The index card on the docs site shows the bar
climbing rather than frozen at one reading.
