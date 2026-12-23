# evening_lamp

A living room at dusk with one lamp in it. Pull the lamp down and it gets brighter; push it up and it goes out. The room
is dark until you do.

## What this demonstrates

- **One value, one room.** `level`, 0 to 100, is the height of the lamp and its brightness. The light on the wall and the
  floor, every face of the sofa, the moonlight that gives way, the view that sinks into the night and the lamp's reflection
  in the pane are expressions of it. The server sends one number.
- **The shadow is the object.** A side table, a jug and two branches are one outline. The shadow on the wall is the same
  outline drawn larger; it climbs as the lamp comes down.
- **A class picked by number.** `"{'near{round(l*25)}'}"` names one of 26 classes, so a colour follows the level through
  chosen steps: ember, amber, cream. The steps are RGB565 colours chosen for hue, so a dimming brown does not flicker.
- **Soft light at full opacity.** A `fill-glow` box is dithered only at `opacity` 100. The dimming is therefore in its
  colour, not in its opacity; three lights inside each other keep each one's steps small.
- **A tap and a drag on one lamp.** A tap turns it off, or on at 70. A pull moves it with the finger and shows the number above the shade
  until the finger lifts. After a tap, or when the server sends a value, light and lamp travel there in about half a second.
- **A lamp that does not answer.** `online` 0 darkens the room, greys the pull and shows `note`, the server's own words.

## Two compositions

`evening_lamp` is drawn for wide panels (800x480, 1024x600, 1280x720), `evening_lamp-square` for 480x480: an armchair cut
by the edge, the globe on the other side, the shadow over it. There is none for a round panel.

## What it costs

A full redraw at 800x480 is about 86 M host instructions and one at 480x480 about 62 M (counted in the WebAssembly renderer
and scaled by 0.565, its calibration), nearly all of it the large soft lights. Pulling the lamp averages 36 M and 27 M a
frame, because the colours change every fourth level. At rest nothing is drawn. In the same 32-bit
renderer the documents keep 54 KB and 50 KB of heap and 1.4 KB of the LVGL pool.

## Look at

At 0 the window, the moon on the floor and the pull are all you see. At 100 the wall runs from cream through rust to plum,
the sofa is green, and something stands on the wall behind the jug.
