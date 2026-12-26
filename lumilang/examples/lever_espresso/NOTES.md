# lever_espresso

A lever espresso machine in morning light, cut open where that tells something: the tank with a mark for each cup, the
boiler with its heating coil, the piston in the group, the cup. Everything is touched where it is.

## What this demonstrates

- **A real lever.** The red grip follows the finger down its arc, and the piston in the group follows the grip. Half way
  down the panel reports `shot.start`; lifting the finger reports `shot.stop`. The longer the pull is held, the more
  coffee: the document has no button and no timer.
- **The cup is the choice.** Drag another cup down and the one below goes up as much; let go early and both go home. A
  tap does the same. `cup` is the cup under the spout, `p0` to `p2` are how far a finger has brought each one.
- **A shot built from four numbers.** `sec`, `gram`, `flow` and `bar` drive the dark beads after about 5 s, the first
  drops at 6 s, the cone and the stream, whose colour runs from near black to honey in 39 classes named by the second.
  `shot` 2 lets the crema settle to a fifth in two seconds. The cup's sides are one expression, so every layer fits it.
- **Facts in the things themselves.** Beans in the jar, water at a cup's mark, lime on the coil as descaling comes
  nearer, a coil that glows while it heats, a needle in the green at 9 bar.
- **A clock you set by its dial.** Drag the dial up and the red hand runs on, down and it runs back, five minutes a step;
  tap the time to switch it off or on.

## What the server answers

- `shot.start` with `shot` 1 and the four numbers, a few times a second. `shot.stop` with `shot` 2 at once, and `pull` 0
  after it: the panel holds the lever where the finger left it for about 3 s (a drag's pending value), then it rises.
- `cup.set` (from `p0`..`p2` at 100, or `cup` after a tap) with `cup`, `aim` and the same `p` at 100, then that `p` at 0
  after about 0.7 s. Reports from `aside` are to be ignored: that key only keeps a pull that starts sideways.
- `steam.set`, `wake.set` (minutes after midnight, up to noon), `timer.set` and `power.set` (a tap on the boiler) with
  the same value.
- A pull must have a limit in the machine: if the connection goes while the finger is down, no `shot.stop` arrives.

## What it costs

On a 64-bit host 132,756 B of heap at rest and 143,777 B in the middle of a shot, with 2,184 B of LVGL's pool. At rest
nothing redraws.

## Look at

At rest a cream machine on pistachio tiles, the lever up, three white cups with a red line. In the shot the lever is
down, a honey-coloured cone hangs under the group, and the coffee in the cup shades from black to crema.
