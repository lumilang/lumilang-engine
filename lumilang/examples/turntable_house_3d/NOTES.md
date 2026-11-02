# turntable_house_3d

turntable_house written as a 3D scene the panel projects itself (UI-104). It has the same house, drag, tabs, readings and palette as turntable_house_v2, and draws within a pixel of it along edges.

## What this demonstrates

One `shapes` group with a `camera` holds the house as world geometry: cuboids (`cuboid`, the car's cabin tapered), the gable walls as a profile extruded along the ridge (`extrusion`), the roof as a `prism`, and windows, doors, panels, wheels and risers as `face`/`polyline` decals on a face of their solid (`on-face`). The camera's `angle` reads `yaw`, which the drag writes. On each step the panel turns every corner with integer arithmetic, culls back faces, shades each face along its ramp by its normal against the light, sorts the solids back to front by a plane between them, else their centroids, and fills the faces with the one-pass rasteriser and its seam rule. Each solid's shadow is the hull of its corners moved along the light (`cast`). The tank stays turntable_house's four gradient boxes, each placed at a projected world point.

turntable_house ships a sin/cos expression for every corner, and turntable_house_v2 one group for each quarter of the turn. Neither is needed here, and a drag step re-reads no class or `hidden`: the scene keeps which state keys each item read, and a step only moves `yaw`.

## What it costs

Measured against turntable_house_v2 at 480x320 (`research/shapes3d-poc/bench/h3dbench.py`, esp32s3 QEMU, quad PSRAM): the document is a fifth of v2's (-81 %), the wasm32 heap about a quarter (-72 %), and a drag step's median 3.87 M instructions against 8.06 M (worst 7.74 against 26.87 M), with no step that rebuilds the screen. The engine costs an esp32s3 about 19 KB of flash.

## Look at

The renders beside turntable_house_v2's. They differ only where an edge's corner rounds to the other pixel, and on the tank's outlines.
