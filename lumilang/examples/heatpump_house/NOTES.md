# heatpump_house

A heat pump drawn in the house that `energy_house` draws: two rooms with
their radiators and the hot-water cylinder stand on the floor, the outdoor
unit outside the wall, and a flow and a return pipe run under the floor.

## What this demonstrates

- **The same house, another plant.** The roof, walls and ground are the
  shared house pictogram, drawn in a box three quarters of the stage's
  height, so the floor lands on a whole stage unit and the pipes below meet
  it. A round panel draws one room over the unit and the cylinder instead.
- **A pictogram is one widget, and it says its state.** Radiator, cylinder
  and outdoor unit are each one `shapes` group in a millimetre box. A
  condition picks the radiator's ink while its room calls for heat; the
  cylinder's warm layer is a rectangle whose height and position are an
  expression over the water temperature, solid while it charges; the fan
  turns off `g.uptime` in twelfths of a turn while the unit runs, and frost
  lies over it while it defrosts.
- **A pipe carries its dots.** Each pipe is one `shapes` group: the line
  and a few dots placed along it by an expression of `g.uptime` and the bound
  flow rate, so they hop a fifth of their spacing at a time and the group
  repaints a few times a second, not every frame. Which loop runs is a
  product of two keys - the pump and what the unit is doing - and the idle
  loop is hidden over a resting track drawn under both.
- **Numbers stand in for words.** A condition compares numbers, so the
  unit's action and the mode come as small integers and one label per name
  is shown for its value. In a defrost the water keeps its direction and
  the pipes swap colours: the outlet reads cooler than the inlet.
- **Three ways to act.** A relative drag anywhere in a room moves its
  target by the finger's travel and reports once on release; a tap on the
  cylinder toggles the boost and reports it; a tap on the key steps the
  mode.

## What it costs

Measured directly: 45,790 B live / 46,302 B at its peak of this document's
own memory once parsed, plus 35,656 B used / 36,856 B at its own high-water
mark of LVGL's shared pool. While the pump runs the hopping dots and the
turning fan cost 5.9% of a 160 MHz core, and 0.4% at rest with the unit
idle, where nothing moves: counted instructions on a desktop build at one
per cycle, an estimate rather than a timing.

## Look at

Heating: both radiators warm, dots running out along the upper pipe and
back along the lower, the cylinder's layer faint. Hot water: the radiators
plain, the dots on the cylinder's loop, its layer solid, "Boost" over it.
Defrost: frost on the unit, the pipes' colours swapped, the outlet under
the inlet. Idle: every pipe a grey track, nothing moving.
