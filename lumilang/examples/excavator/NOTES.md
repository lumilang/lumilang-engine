# excavator

A crawler excavator's working screen: the machine from the side in a cut of earth, the reach and the depth of the
bucket's teeth measured on the drawing, and beside it the load in the bucket against what the machine may lift at
that reach. A finger turns the boom, the arm or the bucket about its pin; the figures and the load's limit answer as
it moves.

## What this demonstrates

- **A linkage drawn from three angles.** `boom_deg`, `arm_deg` and `bucket_deg` are the only pose in state. Each
  part is a `path` in a square box of its own, placed by `at` and turned by `rotate`, both written over the angles;
  a pin or a cylinder end is a sum of `cos` and `sin` terms along the chain. Nothing is baked: a new value, from the
  server or a finger, poses the whole machine.
- **One ease moves the whole arm.** The scene's `binding` eases the three angles (900 ms, ease-in-out) and every
  shape reads the eased names, so a pose the server sends, or the transport tap, sweeps the arm round its pins
  instead of sliding its parts. A finger's drag lands at once; an ease never runs behind the finger.
- **A cylinder keeps its barrel.** Its chrome rod runs from the base to the pin it pushes; the barrel is a line of
  fixed length in a box centred on the base, turned by `atan2` towards that pin, so the rod shows more as the joint
  opens.
- **A part turns under the finger about its own pin.** Each part's drag node is a box three scenes wide, centred
  on the pin, with a relative `angle` drag whose gesture range equals the value range: the part turns as far as the
  finger turns round the pin. The box's own `hit` is a corner off the glass; an 8 mm grip riding the part takes the
  press. The angle is reported once on release (`boom.set`, `arm.set`, `bucket.set`).
- **The limit is a place, not only a number.** The rated load at a reach is 24 t·m over the reach, at most 6 t. A
  dashed line stands at the reach where the rated load equals the load in the bucket; the bar beside the scene
  fills to its mark at that reach. Past it the bar turns red, and the sign above it turns into a red plate with
  stripes, a warning triangle and the word, so the warning does not rest on colour alone.
- **The machine from above slews.** A turn of a finger on the small top view turns the upper structure
  (`slew.set`); the tracks stay.

## State it reads

| key | unit | meaning |
|---|---|---|
| `boom_deg` | ° | the boom, foot pin to arm pin, above horizontal, -30 to 50 |
| `arm_deg` | ° | the angle at the arm pin between boom and arm, 35 to 160 (180 would be straight on) |
| `bucket_deg` | ° | the bucket's curl against the arm, 0 to 150 |
| `slew_deg` | ° | the upper structure's turn, -180 to 180, positive to the right |
| `load_t` | t | the weighed load in the bucket |
| `fuel_pct` | % | below 10 warns |
| `hyd_oil_c` | °C | above 95 warns |
| `hours` | h | the hour meter |
| `part` | | the part whose grip was tapped last, 1 to 3; its ring shows it |

The tap on "Transport position" sets the pose (5, 36, 145) and slew 0 and reports `pose.transport` with each.

The state files hold four poses: digging (-16, 112, 92), boom high (46, 58, 118), full reach (0, 156, 40) and
transport, and one with a load past the limit at full reach and hot hydraulic oil.

## Boards

Drawn for 800x480 (the scene left, cut close round the machine, the readings right; the deepest and highest poses leave the glass a little) and, as `excavator-square`, for 480x480 (the scene over a
band of the load, the slew and the transport key, without fuel, oil and hours). `-de` is each in German. On the
square panel the highest poses leave the top of the glass. Folded for transport, the three grips come within a few
millimetres of each other; a press drags only the part whose grip is nearest.

## What it costs

Measured on the host at 800x480: 35,713 B of this document's own memory after the build, 44,679 B at its peak while
building, and 1,064 B of LVGL's pool, for 54 widgets. A drag redraws the part, the measures and the ground under them each frame, so the boom is one fill and the earth's layers are boxes: a curve or a shading strip as wide as the scene costs about 0.4 to 0.6 M instructions every such frame.

## Look at

Digging: the bucket curled in the cut 2.36 m deep and 4.72 m out, the load 3.6 t of 5.1 t, a quiet sign. The warning
case: the arm stretched out past the dashed limit, a red striped plate reading "Overload", a red bar past its mark
and the oil temperature red at 98 °C.
