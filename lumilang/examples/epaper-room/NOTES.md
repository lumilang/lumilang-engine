# epaper-room

The sign on the study door, for a 4.2-inch 1-bit e-paper at 400x300: whether the room is taken, until when in figures that read across the hall, what is on now and next, and a key that books it. Made-up data.

## What this demonstrates

- **One band says it all.** `busy` 1 inverts the band and shows the do-not-disturb sign; 0 draws it as an outline with a cup. The figures switch ink with the band through a class expression.
- **Figures set close.** `until_h` and `until_m` are drawn from baked outlines with a colon of two squares, tighter than the text face's own figures.
- **One key, one act.** The band is the stop the board's keys reach; act tells the server to book half an hour, or to end the booking.
- **Still by design.** Nothing moves: on this glass a value snaps, and only the pixels that changed refresh.

## What it costs

23,800 bytes minified, 2,911 gzipped, 14 nodes. The LVGL pool peaks at 2,840 bytes on the host; heap on the panel not measured.

## Look at

Taken: a black band with "In a call until 11:30" and the do-not-disturb disc; free: an outlined band with "Free until 13:00" and a steaming cup.
