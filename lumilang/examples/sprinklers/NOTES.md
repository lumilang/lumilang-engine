# sprinklers

A garden seen from above: a lawn, two planted beds, a terrace by the house,
and a mains supply that runs through a manifold of three zone valves to six
sprinklers - two rotors, two pop-up sprays and two drip lines. A tap turns a
sprinkler or a valve on or off on the panel itself; nothing waits for a server.

## What this demonstrates

- **Every valve and sprinkler is its own state key**, named as the entity a
  home-automation system would give it: `valve.rotors`, `valve.sprays`,
  `valve.drip`, and `switch.rotor_w` through `switch.drip_e`. A tap `set`s the
  key on the panel and reports what it wrote.
- **A sprinkler runs only while its zone's valve is open**, as in a real
  system, where a head has no water of its own. Switching a head on opens its
  zone's valve; switching off the last head of a zone closes it; closing a
  valve stops every head in the zone, which keep their switch and start again
  when it reopens. A switched-on head behind a shut valve shows a water-coloured
  ring and no spray. One zone holds one kind of head: rotors and sprays put
  down water at different rates.
- **Motion only where water moves.** An open valve's pipe carries flow dots;
  a running head's dots run along the edge of what it waters - a rotor's arc,
  a spray's circle, a drip line through its bed. A shut valve's pipe is a
  still line, and with every valve shut nothing on the screen moves.
- **The garden is drawn once.** Lawn, beds, trees, terrace and every wet
  patch are one shapes group the panel keeps as a copy; a flow dot repaints
  from that copy, and a toggle redraws it once.
- **The plan is one box, and everything in it is placed in percent of it**,
  so the picture, the pipes and the targets stay in register at any size.
  The sprinklers sit where six 7.5 mm discs keep 2 mm apart on every board,
  a 32 mm round face and a 2.4" panel under its navigation bar included; a
  head's touch area is its disc. Where the manifold column does not fit
  (compact and round panels), its valves show as symbols on their pipes and
  the heads open and close them.

## What it costs

Measured at 480x320 with three heads running: 17.7 KB of the document's own
memory live, 17.9 KB at its peak while building, and a 201 KB copy of the
garden in PSRAM; LVGL's pool holds 19.7 KB, 20.5 KB at its high-water mark. On an emulated ESP32-S3 with
PSRAM, an idle frame with three heads running is 3.7 M instructions, and a toggle 4.8 M plus 6.9 M for the frame
that draws it; with every valve shut, no frame is drawn at all.

## Look at

Two rotors' fans, the centre spray's circle and the left bed's head ringed
but dry behind its shut valve; dots run along the rotors' and sprays' pipes
and down the manifold to their open valves, and the drip pipe lies still.
