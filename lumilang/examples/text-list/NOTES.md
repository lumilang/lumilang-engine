# text-list

A dishwasher's start time on a lane, and what is known beside it: a count, a count with a unit and two
decimals at a stated precision. Every line is one label whose `text` is a list of parts.

## What this demonstrates

The finger writes `start` in minutes; `[{"expr": "floor(start / 60)", "digits": 2}, ":", {"expr": "wrap(start, 60)",
"digits": 2}]` reads `07:45` from it on every move, with no string from the server and no hidden digit labels. `home`
and `people` read `2 of 4 home`; `step` fixes the decimals of `1.20 kWh` and `21.5 °C` at every value. Each label
holds its width with `reserve`, so the lane and the lines under it stay where they are as the digits change.
`plugin/host/scenarios/text-list-drag.yml` drags the knob and reads the time back.

## What it costs

Each list is the 12 B patch entry a bound label has, its text, and 20 B charged to the pool for each expression part
and 64 B for each key part, at most 129 B (CAP-1); only a list with an expression keeps its compiled expression on
the heap: about 215 B for an hh:mm label of two expressions, about 5 B for a key-only list [meas, QEMU c3, 24 labels].
24 hh:mm labels build in 0.9 frame (1.9x 24 plain bound labels) and patch at 1.2x; one hh:mm label is 1.1x. A frame is 2.5 M instructions (assumed).

## Look at

"2 of 4 home" over a large "07:45", the knob a third of the way along its lane, and three centred lines beneath.
