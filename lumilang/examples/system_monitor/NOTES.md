# system_monitor

The panel's own health on one screen, the way a task manager shows a
computer's: free internal memory with its lowest point and largest free
block, free PSRAM, the last half minute of internal memory as a trend, and
the chip's temperature.

## What this demonstrates

Every figure is a global the panel's firmware feeds (`g.sys.heap`,
`g.sys.heap_min`, `g.sys.block`, `g.sys.psram`, `g.sys.temp`), declared in
`globals` with the value shown where a panel has no such figure, and read
like any state key: in text, in a `bar`'s value and in a `poc-trend`. The
panel reads them once a second, and only while a document on the glass
declares one; a screen that declares none pays nothing for them.

A panel without PSRAM leaves `g.sys.psram` at its default 0, which the
screen writes as "none"; a panel whose firmware reads no chip sensor
leaves `g.sys.temp` at -40, the sensor's floor, which it writes as "no
sensor". The temperature is the chip's own die, not the room's, so the
screen calls it "Chip".

## What it costs

At 480x480, at the target's 32-bit sizes: 4,570 B of heap is this
document's own (5,325 B at its peak while building), and 196 B of LVGL's
shared pool is used (868 B high-water); at 320x240, 4,570 B of heap is this
document's own (5,325 B at its peak while building), and 196 B of LVGL's
shared pool is used (848 B high-water).

## Look at

"System" with "Chip no sensor" beside it, a "Free memory" card with
"Internal 139 KB" over a bar about four tenths full, "Lowest 96 KB",
"Largest block 64 KB" and "PSRAM none" over an empty bar, and an
"Internal, 30 s" card with a flat trace four tenths up: the declared
defaults, since nothing feeds this render. On a panel the internal figures
and the trace move each second.
