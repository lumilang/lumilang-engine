# aurora

Northern lights over a ridge: a curtain of 48 soft lights in one `shapes` group, a ridge polygon, and a two-line
forecast over the ridge.

## What this demonstrates

- **A light is a box.** A `box` in a `shapes` group whose class states `fill-glow` 100 draws a soft light instead of
  a flat box: the ellipse inscribed in the box, in its `background-color` at its `opacity`, dithered so it shows no
  steps. Below 100 the rest of the opacity fills the whole box with a hard edge, so a light states 100.
- **`fill-glow-at` places the brightest point.** It is a percentage of the box's height from its top; at 82 the
  light is brightest near its foot and fades upward, so a tall thin box is a ray standing on the curtain's lower edge.
- **A curtain is one `repeat`.** 48 rays, each its own width and height from `rand()`, their feet on a slow sine
  wave, two opacities picked by a conditional class for depth. The group keeps the whole run as one record.
- **A light is only light.** It draws no border, corner, ramp or shadow; on a two-ink panel it is a stipple of the
  ink, never a grey.

## What it costs

Measured at 320x240: 5 widgets, 1,984 B of LVGL's pool once built on a 64-bit host, 2,310 B charged on a 32-bit
board. The curtain adds 4.5 M host instructions to the first draw (about 1.7 frames on an esp32c3 at 2.5 M
instructions a frame); it does not move, so a later frame redraws only what changes over it.

## Look at

Green rays across the upper two thirds, brightest along a wavy lower edge and fading upward with no visible steps;
none is cut by the screen's edge. A dark ridge runs along the bottom, and "Aurora tonight" with "Kp 6, best after
22:00" sits on it, left-aligned.
