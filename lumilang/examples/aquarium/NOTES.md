# aquarium

The panel is the front glass of a planted tank. Every reading stands beside its thing, and the fish show how the tank is.

## What this demonstrates

- **Fish that swim without a script.** A point swims round the tank and passes through three eases, each following the
  one before. The difference between the last two is the speed, and the speed turns each fish, tilts it and beats its tail.
- **One place, five fish.** Every fish has its own offset from that point, so a touch turns all of them at once, and a
  cold tank only makes the offsets smaller.
- **A call that fades.** Two more eases remember a touch for some seconds, so the fish stay a while and then drift off.
- **What stands still is drawn once.** Plants, wood, sand and filter lie in one cached box; the light passes over them.
- **A day in small steps.** The light's colour has 210 looks between dawn and moonlight, and each reads as one step of the panel's colour.
- **Food with a limit.** The ring at the surface gives food at a pull; `full` puts a lid on it, and the pull then says why.

## Values

`temp`, `oxy`, `ph`, `level` and `days` are readings. `want`, `sun` (the hour) and `pump` are set by touch and reported
as `heat.set`, `light.set` and `pump.set`. A pull at the ring reports `feed.give`; the server answers with `feeding` 1,
then 0 with a new `fed`. A tap on a filter that is due reports `filter.washed`. `online` 0 dims the tank and hides the readings.

## What it costs

Host instructions a refresh at 800x480: 1.91 M on average at rest with the fish swimming, 3.44 M at most. Dragging
the light through dusk takes 7.13 M on average and 9.57 M at most. The document takes about 122 KB; the cached picture adds 768,000 B of PSRAM.

## Look at

Five orange fish between slanted light and driftwood, over sand.
