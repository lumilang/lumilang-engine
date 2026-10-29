# shadows

Nine tiles, each one node that casts its own shadow or glow. The shadow is drawn from the node's shape by a few
class keys and no stack of offset copies at falling opacity.

## What this demonstrates

- **A shadow is keys on the node.** `shadow_x` and `shadow_y` set where it falls, `shadow_blur` how soft its edge is (CSS's
  blur radius: it fades from full to nothing over twice the value, centred on the edge), `shadow_spread` how far its shape
  grows past the node's, `shadow_color` and `shadow_opacity` its ink. With none of them stated the node draws as it always
  did, and costs nothing.
- **A glow is a shadow with no offset.** The lamp's colour is its shadow's colour, with a spread and a wide blur. Nothing sits
  under the lamp's own pixels: the shadow is never drawn beneath the node that casts it, so a translucent node over its shadow
  shows the page, as in CSS.
- **It follows the node's shape.** A box casts its rounded rectangle (the disc and the pill are the same node with a larger
  `border_radius`), a two-point `line` and a `needle` cast the capsule their stroke draws, and a `polygon` in a `shapes` group
  casts its convex hull. A button's shadow is its box's; its caption casts none.
- **Blur 0 is a hard edge.** The offset tile prints a flat offset shadow, an edge one pixel wide.
- **The same pixels any way it is drawn.** Every pixel depends on the keys and its place in the shape, so the shadow is the
  same whole or in strips, and when a label or a neighbour repaints over it.
- **Fewer inks on an e-paper panel.** A two-ink display draws a shadow as the ink where its alpha passes a 4x4 ordered
  matrix, as it draws a ramp.

## What it costs

Measured on QEMU esp32c3 (20 nodes on a 240 px round panel): 1,872 B of live memory and 5,416 B of LVGL's pool, 512 B and
136 B more than the same page with no shadow keys. A full first draw costs 2.23 M instructions on esp32c3 and 1.73 M on
esp32s3, 0.89 and 0.69 frame at 2.5 M instructions a frame, against 1.19 M and 1.00 M with the shadows removed: the nine
shadows add 1.04 M and 0.73 M. A node that states a shadow keeps one event record and no widget of its own.
A shadow costs the pixels it covers, so a larger blur or a wider offset costs more, and a shadowed node that moves repaints
the old and the new reach; inside a `cache` surface the shadow is drawn once with the rest.

## Look at

A grid of three columns and three rows on a pale page. The card, disc and pill lift off it with soft shadows that fall
to the lower right; the lamp on its dark tile has a warm halo all round and none under it; the hard tile's shadow is a
crisp offset block; the line, needle and hand each trail a soft shadow of their own outline.
