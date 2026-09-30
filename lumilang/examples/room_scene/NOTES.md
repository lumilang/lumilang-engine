# room_scene

A living room drawn as the control for it: a ceiling light over a coffee
table, a window with a blind, a floor lamp and a wall-mounted TV. Tap the
pendant, the lamp or the TV to switch it; drag the blind's edge down or up
on the glass, hold the glass to open or close it fully; drag up or down in
the light under the pendant to dim it.

## What this demonstrates

- **A scene, not an image.** The room is two `shapes` widgets: one draws
  the ceiling, floor, furniture, the fixtures and the light they throw, the
  other the window and its blind. Every part is a box, polygon or line
  painted with theme tokens and placed in percent of the panel, so it
  follows the theme, draws at any size and holds no picture in memory.
- **The drawing is the state.** A lit fixture's shade and bulb switch
  class with its entity; the pendant's halo gains a ring for each third of
  its brightness and its pool on the table widens with it; the blind's
  fabric, seams and rail are expressions of its position, eased, so a
  position sent from elsewhere glides the blind there. The TV shows a
  picture while playing and a play mark while not; the window shows sun or
  moon.
- **Controls over the drawing.** Each target is a transparent box over
  what it operates, its press shown as a soft highlight, at least 7 mm on
  every panel and 2 mm clear of the next. Taps report a shared verb from
  the entity's own id (`light.toggle` from `ceiling` or `lamp`); a drag
  reports its key once on release (`cover.set` from `blind.position`).
- **The blind follows the finger.** The glass is a relative drag exactly
  as tall as the rail's travel, so the drawn edge moves as far as the
  finger does. A relative drag's short press moves nothing, which leaves
  the hold free to toggle the blind on its own.
- **Fewer targets, not smaller ones.** A compact panel drops the TV and
  the dimmer; a round one keeps the blind and the ceiling light as targets
  and draws the lamp from its state alone. Every drawn fixture sits inside
  the circle a round panel leaves, so a disc crops only wall and floor.
- **E-paper.** On a grey panel the halos are faint steps of grey. On a
  1-bit panel they sink into the wall's dither and a lit shade is solid
  where an unlit one is dithered, so on and off still read apart.

## What it costs

Measured on a 64-bit host with the lit evening state: 23,005 B of heap is
this document's own (23,413 B at peak), and 13,168 B of LVGL's shared pool
is used (15,456 B at its high-water mark), for 11 widgets on a wide panel
and 6 on a round one. At rest nothing redraws; dragging the blind redraws
the window and the daylight it lets onto the floor.

## Look at

An evening room: the pendant and the lamp lit with soft halos, the blind
drawn with the moon faint behind it, the TV playing. By day the blind is
mostly up, the sun in the glass and its light on the floor below.
