# sundial_house

A house you turn with a finger, and the day turns with it. The light stays where it is; the house, its tree and its hours go
round in it, so the shadow is the hand of a sundial. Let go and the day runs back to now, a little past it, and settles.

## What this demonstrates

- **One value, everything follows.** The drag writes `look`, -12 to 12 hours from `now`. The camera's angle, the length of
  the shadow, the air, every wall, the lamps, the energy and the clock are expressions of `now + look`.
- **No face changes its colour by a visible step.** A flat face can only have one of a panel's 65,536 colours, and on a grey
  a single step of red or blue is already seen. So the eight colours of each surface are not the obvious ones: they were
  searched, near the obvious ones, until every step in a turn of half a degree a frame was at most 3 (CIEDE2000; above 5 is
  plainly visible). Greys lean to violet or blue on purpose: the grid is finest there.
- **The levels of a ramp are hours.** Every shade ramp states its seven levels as `hour of the day - hour now`, so one name
  drives them all, and a wall the camera sees for half the day spends all its colours on that half.
- **A lamp comes up as the dusk falls.** Each room is a ramp of its own from the sky in the pane to amber, and its light grows
  out from the wall along the ground.
- **The sun's answer is on the roof.** Twelve panels fill with gold, one after another: as many twelfths as the sun covers of
  the house's use. The figure says how many kilowatts that leaves, and two words whose they are: to spare, from grid.
- **Air in 142 steps.** Two dithered three-colour ramps meet in the haze. A ramp's end colours are cut to 16 bits before the
  dither, so they are chosen on that grid too. The steps stand by the dozen in boxes that hide them all, which spares a turn
  most of their expressions; a dozen is one instance of a `dozen` component, its colours and hours as params.
- **The figures are always read.** Ink by day and cream by night, darkest and whitest where the air passes the middle, and
  there the sky is made even from top to bottom: at least 4.5:1 at every hour.
- **The stone asks to be moved.** Every six seconds it slides a little ahead along the dial and back.
- **A tree is an outline,** and so is its shadow: seen by a camera without perspective, a round thing looks the same from every side.

- **Things answer where they stand.** An invisible box over each thing (`touch`) sets `f`, the thing open. The whole world is one
  box whose `at` eases, so the house glides up or down and the figure comes in from the edge where room was made. A press on a
  thing that moves is handed to the turn under it.
- **What was is full, what is expected is an edge.** An hour ahead the gold of the panels is only its frame, and a word stands
  over the hour. The suns over the roof are solid up to now and pale after it.
- **Charge with the sun.** The word is a drag that lets go at once: its snap to the step carries `go` from 0 to 1 in two seconds,
  and `far * go` hours are added to every hour in the picture. It is the only sweep a panel runs into a 3D scene by itself.
- **Ten figures, not forty.** Where a figure seldom changes, a `repeat` of its places shares one set of outlines. The hour and the
  balance change with every step of a turn, so there each place has its own.

## What a touch does

| thing | shows | reports | Home Assistant |
|---|---|---|---|
| roof | kilowatts, the day's or tomorrow's kilowatt hours, a sun an hour | `house.roof` | sensor: power, energy, forecast |
| battery | per cent, full at / until | `house.battery` | sensor: battery |
| car | per cent, full at | `house.car` | sensor: battery |
| "charge now" | light round the car | `car.charge_now` | select.select_option, switch.turn_on |
| "with the sun" | the day runs to the hour | `car.charge_with_sun` | select.select_option |
| chimney, - and + | the wanted warmth, what it is now | `heating.target` | climate.set_temperature |
| "turn off" / "turn on" | smoke stops / rises | `heating.set` | climate.set_hvac_mode |
| a window | its lamp changes; the room's warmth; an open window and the rain | `house.living`, `.kitchen`, `.bedroom` | light.turn_on / turn_off; sensor, binary_sensor, weather |
| door | locked or open | `house.door` | lock, binary_sensor |
| hold / touch its sign | open / locked | `door.unlock` / `door.lock` | lock.unlock / lock.lock |

## State

`now` is the hour (14.17 is 14:10). `sun` and `use` are the kilowatts now; `s8`..`s18` and `u0`..`u21` are the day's curves, read only
away from now; `sun_next` is tomorrow's share of today's sun. `b0`..`b18` is the battery's course every six hours. `living_c`,
`living_d` and the other rooms' are when a lamp comes on and goes; `living_on` is its switch now. `car` is what the car has at
`car_from`, `car_rate` per cent an hour come in until `car_full` or `car_goal`; `car_mode` is 0, 1 now, 2 with the sun; `far` is how many
hours ahead the sun will be charging. Hours past 24 are tomorrow. `linked` 0: the house does not answer; nothing old is shown.

The panel itself writes `look`, `go`, `f`, `above`, `below`. **The server closes a layer**: ten seconds after the last report it sends `f` with
that thing's number, then 0. In a 3D scene nothing eases, so to bring a day that stands at `go` 1 home by itself the server
sends it in small steps; a finger brings it home with a spring.

## Two compositions, two languages

`sundial_house` is drawn for 800x480, `-square` for 480x480; `-de` and `-square-de` are the same in German. A language is a document of its own
because a document's texts may hold 65,535 bytes and one language's words are 15,000 of them: about 2,000 bytes are left in English, 700 in
German. There is none for a round panel.

## What it costs

Host instructions in callgrind, `-Os`, in the panel's 40-line bands, without the harness's copy to a picture; one step is 8 px of finger at
800x480 (15 minutes of the day) and 5 px at 480x480:

| | 800x480 | 480x480 |
|---|---:|---:|
| a step of the turn, mean of 24 from each of four hours (17:18, 05:00, 09:00, 12:00) | 10,963,232 | 9,571,080 |
| 32 ms at rest at 14:10, mean of 40 | 1,179,423 | 1,225,389 |

Document heap after the build, 64-bit host: 333,206 B at 800x480. It needs a panel with PSRAM. No frame has been timed on a panel.

## Look at

At 19:30 touch the car, then "with the sun". Turn slowly from the afternoon into the night, 16:30 to 21:00. Touch the roof at 14:10.
