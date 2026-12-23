# kitchen_garden

A kitchen garden at seven on an early summer morning, wide, 800x480. Four rows lie across the glass. The plants say how
dry the ground is: they stand when it is moist and hang when it is dry. Pull the water along a row with a finger and the
plants it has passed stand up.

## What this demonstrates

- **A drag that a whole picture follows.** One key, `tomatoes_to`, is the water's end in the furrow, which stays under
  the finger. The same key, eased over 1.2 seconds in the row's group, is how far the soil is dark and which plants
  stand. So the water is at once, the soil a moment later and the plants last, and nothing waits for a server.
- **Forty leaves from one number.** A row is one `repeat` of five plants. All parts of a plant share one `at`, its foot,
  and each is moved from there by its `anchor`; each leaf is a path whose `rotate` runs from hanging to standing.
- **Short bands instead of long ones.** Soil, wet soil and water are six straight pieces a row, so a pull repaints
  the piece the water's end is in, not the row.
- **The thing itself is the control.** The rain cloud is pulled over the garden and today's watering waits; the
  greenhouse roof is pulled up; a touch on the names slides out when each row had water and when it gets some.

## What the server says and hears

Moisture is a sensor a row (`beans`, `tomatoes`, `berries`, `lettuce`, percent), `barrel` the barrel's level in litres.
A pull reports `bed.water` with the share of a row's water (0 to 100): open the row's valve for that amount, in Home
Assistant `valve.open_valve` and later `valve.close_valve`. While the valve is open the server keeps `<row>_to` and sets
`<row>_run` to 1; `<row>_wet` is how far the row was watered today; when the valve closes it sets `<row>_run` to 2 for a
second, the water drains, then both to 0. `round.wait` 1 holds back today's watering (`automation.turn_off` or an
`input_boolean`), `roof.set` is `cover.set_cover_position`. Rain, frost and temperatures are read only.

## What it costs

Measured on a 64-bit host at 800x480: 148.5 KB of the document's own heap. At rest the picture stands still but for a
drop at a dry row's tap and the drifting cloud. A pull along a whole row in 1.6 seconds costs 7.5 to 8.9 million host
instructions a frame in the median and 11.2 million in the worst.

## Look at

The tomatoes hang over pale soil and their figure is red; the other three rows stand on dark soil. A pull along the row
darkens it and the plants stand up one after the other behind the water.
