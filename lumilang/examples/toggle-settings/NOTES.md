# toggle-settings

A settings card: four settings, each a title, a line under it and a
`toggle` at the end of its row. Wi-Fi and Night mode are on, Bluetooth is
off, and Auto update is on but disabled.

## What this demonstrates

A `toggle`'s `value` is its checked state, bound like any other value. A tap
does not flip it: the toggle reports its `change` with the value it asks
for, and the knob slides across only when the state that comes back says
so. `disabled` greys the whole control and keeps it from asking.

## What it costs

Measured directly: 4,569 B live / 6,107 B at its peak of this document's
own memory, plus 15,336 B used / 16,032 B at its own high-water mark of
LVGL's shared pool.

## Look at

"Settings" over a card of four rows. Wi-Fi and Night mode show the accent
track with the knob at the right end, Bluetooth a quiet track with the knob
at the left, and Auto update a washed-out accent track: on, and not
offered.
