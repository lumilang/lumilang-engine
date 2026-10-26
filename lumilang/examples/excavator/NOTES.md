# excavator

A crawler excavator's diagnostic screen: the machine from the side, each
pressure and temperature on a tag at the point it is measured, a status bar
over it and a footer of fuel, DEF, battery and hours. A grip on the boom,
the arm and the bucket turns that part about its pivot by finger.

## What this demonstrates

- **A linkage posed from state.** The boom, the arm and the bucket are each
  one polygon in a box of its own: `at` carries the box's centre round the
  chain and `rotate` turns it, as expressions of three joint angles. A pin
  or a cylinder end is a point written as `cos` and `sin` terms over
  `boom_deg`, `boom_deg+arm_deg` and `boom_deg+arm_deg-bucket_deg`. The
  generator works the chain out once; the panel only evaluates it. A
  cylinder's barrel keeps its length and points at the pin it pushes, and
  its chrome rod runs from the barrel's base to that pin, so a cylinder
  extends as its joint opens.
- **A part turns about its own pivot under the finger.** Each joint's drag
  node is a square box wider than the panel, centred on the joint's pivot by
  the same chain expressions, with a polar `angle` drag whose gesture range
  equals the value range: the part turns exactly as far as the finger turns
  round the pivot, so the point grabbed stays under the finger, at any
  distance and with no jump. The box's `hit` is a corner triangle that is
  always off the glass, so the box itself takes no press; a 7 mm grip riding
  the part does, and its press reaches the box's drag. The angle is written
  on the panel as the finger moves and reported once on release
  (`boom.set`, `arm.set`, `bucket.set`).
- **A reading is coloured by its own thresholds.** Each tag is a class list:
  the base look, an amber look while the warning expression holds, a red one
  while the alarm expression holds, later entries winning. The status bar
  lists every warning and every alarm the same way, so it turns amber or red
  with no key of its own; only its words come from the sender.
- **Value first.** A tag is the number, its unit beside it, the name under
  it; a leader runs from the tag's centre to a dot on the part, and the
  opaque tag hides its own end of the line. The three cylinder leaders end
  at the cylinder's base and follow it as the arm moves.
- **Shapes are grouped by what moves.** The undercarriage and body, the cab,
  the moving equipment and the leaders are four `shapes` groups; a look one
  shape uses is that shape's `style`, a look several share is a class.

## State it reads

| key | unit | warning (amber) | alarm (red) |
|---|---|---|---|
| `eng_rpm` | rpm | above 2150 | |
| `eng_oil_bar` | bar | below 2 while `eng_rpm` is above 1400 | below 1 |
| `coolant_c` | °C | above 102 | above 105 |
| `hyd_oil_c` | °C | above 85 | above 95 |
| `p1_bar`, `p2_bar` | bar | above 340 | above 360 |
| `pilot_bar` | bar | below 30 or above 45 | below 25 |
| `boom_bar`, `arm_bar`, `bucket_bar` | bar | above 340 | |
| `fuel_pct` | % | below 15 | below 5 |
| `def_pct` | % | below 10 | below 3 |
| `batt_v` | V (24 V system) | below 24 or above 29.5 | below 22 |
| `hours` | h | | |
| `status_text` | text | | |

The pose:

| key | range | meaning |
|---|---|---|
| `boom_deg` | -10 to 60 | the boom, foot pin to tip pin, above horizontal |
| `arm_deg` | 30 to 150 | the angle at the boom tip between boom and arm; 180 would be straight on |
| `bucket_deg` | 0 to 130 | the bucket's curl against the arm, larger is more curled |

The state files hold four poses: digging (28, 82, 95), boom high and arm
folded (55, 40, 120), full reach (10, 148, 5) and transport (14, 30, 128).

## Boards

Drawn for the 3:2 rectangles, 480x320 and 800x480. A grip's place is
clamped into the scene, 3.5 mm in from each edge, so the bucket's grip stays
whole when the bucket digs at the floor or reaches to the panel's edge; a
clamped grip leaves its part's outline but still turns it. On 320x240 and the
round panels the drawing is smaller in millimetres and the grips crowd.

## Limits worth knowing

- **The status words are the sender's.** The bar's colour follows the
  readings; its text is `status_text` as sent, one line, and about 40
  characters fit at 480x320 before it ends in an ellipsis.
- **Folded, the grips crowd.** In the boom-high, full-reach and transport
  poses the parts sit closer than 9 mm, so their 7 mm grips come within
  2 mm of each other; each grip says so in a `note` rather than shrinking.
- **The drawing is in percent of the scene box,** drawn for 480x320. On
  800x480 the box is a little wider for its height, so the machine stretches
  slightly sideways.
- **An "or" is written as a sum here.** `(pilot_bar < 30) + (pilot_bar > 45) > 0`
  says what `pilot_bar < 30 || pilot_bar > 45` says in one operator, and an
  "and" is a product or `&&`. A condition is at most 200 characters and reads at most 8 keys,
  so the status bar's "any warning" is several conditions, each a sum of a
  few readings, all applying the same class.

## What it costs

Measured directly: 26,198 B live / 26,782 B at its peak of this document's
own memory, plus 23,168 B used / 24,112 B at its high-water mark of LVGL's
shared pool on 480x320 (24,444 B on 800x480), for 84 widgets.

## Look at

Digging: the bucket curled into the pile, every tag dark with white
numbers, a green "All systems normal", a thin ring on each moving part.
The warning case: a red bar, the engine oil tag red at 0.8 bar and the
hydraulic oil tag amber at 88 °C. The
other poses move the boom, arm, bucket, cylinders and the cylinder leaders
together; the body and its tags stay put.
