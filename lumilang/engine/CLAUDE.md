# lumilang/engine — the lumilang renderer's files

Each line: what the file owns; after "not", what it must not. A file that
carries several scopes is written as it is, one line per scope, marked
`mixed: split pending` — a record, not an endorsement. Paths are relative to
this directory. Order is `lumilang.c`'s include order.
`python3 tools/treecheck.py check` fails on an unlisted file, an entry
whose file is gone, a file with no header comment, or an order that has
drifted from `lumilang.c`'s includes. Change a file's scope, add or remove one:
edit its entry in the same commit.

## How the parts relate

- `lumilang.c` is one translation unit: the `.inc` parts are `#include`d in
  roughly dependency order (a use before its definition has a forward declaration, see Layers),
  `lumilang.c`'s own entry points come after them and `lumilang_scene3d.inc` last.
- A document goes `luminode` (parse) → `lumilang_scope` (components)
  → `lumilang_build` (widgets) → the patch pass in `lumilang.c` (state to widgets);
  `lumilang_look`, `lumilang_trigger`, `lumilang_motion`, `lumilang_drag` animate what it built;
  `lumilang_local`, `lumilang_set` and `lumilang_zone` are what a press writes and reaches; `lumilang_global` is what the host feeds.
- `LUMILANG_RECORDS` (`lumilang.h`, default 1) is the records-only build (UI-157): a document drawn whole from LumiLang's node
  records (`lumilang_tree*.inc`) or refused, logged and counted (`@@RECORDS`), never built from objects. `lumilang.c` refuses 0:
  the object build is retired (DEC-294). The `#if LUMILANG_RECORDS` arms left in shared parts go with their deletion steps
  (`tools/lv-obj-deletions.tsv`).
- `theme/` and `generated/` are separate translation units, pure C that a
  host probe can call; the amalgamation reaches them through headers only.
- lwjson is fetched (`deps/lwjson.json`, REG-7), never committed, and compiled once per build (`ports/esp-idf/lwjson`, `harness.lwjson_source()`); in the engine only `luminode.c` calls it.
- Callers outside this list: `plug_view.c`, `plug_doc.c`, `ctrl_channel.c`, `sim_control.c`.
- Maths (FMT-30, #4055): no 64-bit integer or double maths in the engine. Per frame, node, pixel, band or drag
  sample is 32-bit integer or fixed point; single float only outside those paths. `tools/mathhelpers.py` holds
  the helper calls left to `tools/math-helpers.json`, which only shrinks, and fails on any int64 helper (`__*di3`)
  in `lumilang.c` or one in LumiLang's other objects that the list's `int64_objects` does not name.
  `mathhelpers.py int64` runs the int64 rule alone, as a CI step with its own exit status.
- Hardware drawing (CAP-13, DEC-338): a draw kind a board's unit can take (PPA, 2D-DMA, PXP, VGLite, DMA2D, Dave2D, PIE, Helium, NEON) is never swapped for a CPU-only path without a hardware route kept or added in the same change; a PR that changes a draw path has an `hw-route:` line per kind; size work (`-Os`, profile flags) never touches these paths, nor two-unit drawing or RGB888.
- Kernel flash (2026-11-18): a paint kernel shrinks by deduplicating inlined copies, moving once-per-draw setup out of line and merging variants, each step stating its slowdown; never by a per-chip or per-tier compile switch, since every chip runs the same kernel code. The per-processor rasteriser for hardware above is the one exception.
- Size (2026-12-19): an engine or LVGL size change is judged first on the minimal image's `minimal_flash` per chip (lumilang-firmware CI's
  size report, base → head; `lumilang/minimal`, MEA-22), then on the shipped images' LumiLang + LVGL code; a full-image figure alone
  is not enough. Shrink the minimal image first: a new optional part (`lumilang_parts.h`, UI-208) beats a trim only the full image sees.
  Size work focuses on the engine and the LVGL it needs; the panel firmware is not the product, so its size is held by its
  gate, not hunted.
- Icons (2026-11-24): the built-in icons draw from the bundle's bitmaps; drawing them from path records held masks in RAM and broke documents on esp32-2424s012. The path language exists so a document can ship its own icons (any MDI icon as a vector path): a document without them costs what it cost before, one with them pays a bounded cost, with no per-tree store that grows with the icon count.

## Layers

A part calls its own layer and the ones above this table's rows (lower numbers). A call to a higher number is
upward and needs a forward declaration; `python3 tools/partgraph.py check` holds the upward calls and every
forward declaration of a part's static function to `tools/partgraph-baseline.txt`, which only shrinks (CI-31).
`partgraph.py layers|show` prints the map and the upward calls. A new part is added to a row here in its commit.
A lower part reaches the patch pass in `lumilang.c` through `s_patch_hooks` (`lumilang_internal.h`), a const table `lumilang.c` fills; `partgraph.py` does not see a call through it.

| # | layer | parts |
|---|---|---|
| 0 | base | `lumilang_display.inc` `lumilang_pixel_meter.inc` `lumilang_theme.inc` `lumilang_line_geom.inc` `lumilang_image_bin.inc` `lumilang_claim.inc` `lumilang_stamp.inc` |
| 1 | value | `lumilang_value.inc` `lumilang_value_number.inc` `lumilang_value_use.inc` `lumilang_scope.inc` `lumilang_document.inc` `lumilang_prop.inc` `lumilang_layout.inc` `lumilang_local.inc` `lumilang_global.inc` |
| 2 | raster | `lumilang_flow.inc` `lumilang_route.inc` `lumilang_dial.inc` `lumilang_line_expr.inc` `lumilang_poly_raster.inc` `lumilang_paint.inc` `lumilang_path.inc` `lumilang_native.inc` `lumilang_arc.inc` `lumilang_cache.inc` `lumilang_line_frame.inc` `lumilang_line_draw.inc` `lumilang_shadow.inc` `lumilang_bar.inc` `lumilang_icons.inc` `lumilang_slider.inc` `lumilang_text.inc` `lumilang_toggle.inc` `lumilang_image_object.inc` |
| 3 | look | `lumilang_style.inc` `lumilang_motion.inc` `lumilang_trigger.inc` `lumilang_look.inc` |
| 4 | input | `lumilang_report.inc` `lumilang_set.inc` `lumilang_action.inc` `lumilang_hit.inc` `lumilang_tree_input_seam.inc` `lumilang_drag.inc` |
| 5 | build | `lumilang_input.inc` `lumilang_build.inc` `lumilang_shapes.inc` `lumilang_scene3d.inc` `lumilang_image.inc` `lumilang_virt.inc` `lumilang_text_value.inc` `lumilang_focus.inc` `lumilang_budget.inc` `lumilang_tree.inc` `lumilang_tree_values.inc` `lumilang_tree_island_cover.inc` `lumilang_tree_read.inc` `lumilang_tree_layout_read.inc` `lumilang_tree_paint_read.inc` `lumilang_tree_build.inc` `lumilang_tree_layout.inc` `lumilang_tree_refresh.inc` `lumilang_tree_kinds.inc` `lumilang_tree_paint.inc` `lumilang_tree_repeat.inc` `lumilang_tree_shapes.inc` `lumilang_tree_toggle.inc` `lumilang_tree_field.inc` `lumilang_tree_input_value.inc` `lumilang_tree_looks.inc` `lumilang_tree_compose.inc` `lumilang_tree_values_bound.inc` `lumilang_tree_route.inc` `lumilang_tree_input_zone.inc` `lumilang_tree_input_drag.inc` `lumilang_tree_input_scroll.inc` `lumilang_tree_input.inc` `lumilang_tree_focus.inc` `lumilang_tree_island.inc` `lumilang_tree_dump.inc` `lumilang_tree_document.inc` `lumilang_screen.inc` |
| 6 | entry | `lumilang.c` `lumilang_python.inc` |

## Files

- `lumilang.c` — mixed: split pending
  - document parse, adoption, given state
  - screen build/replace and sheet slots: the `lumilang_render*` entry points; the held document released when its screen's tree goes
  - the frame hook: once per LVGL refresh, the fresh gates, shapes, caches, routes and line repaints in order (`line_frame_*`)
  - the patch pass: a state change walked into widgets (`patch_*`, `fast_patch`), what a local write and an eased frame patch (`s_patch_hooks`), and the host's feed patched in (`lumilang_values_apply`)
  - the python capability's ready answer (`lumilang_python_ready`) and the capability list
  - retheme (`recolour_*`)
  - test-only `lumilang_*_debug` counters
- `../include/lumilang.h` — the public surface of the renderer and nothing internal; not a declaration only `lumilang.c` needs.
- `lumilang_internal.h` — types shared by the parts (`lumiv_t`, `ctx_t`, patch-entry and scope types, a shapes group's named values, `LUMILOG`) and the checked allocator they all use (`lumilang_malloc`); not public API.
- `lumilang_parts.h` — the parts a build may leave out (UI-208): `LUMILANG_SHAPES`, `LUMILANG_GROUP_BOXES` (a group of boxes drawn as boxes without shapes), `LUMILANG_LINES` and `LUMILANG_SHAPE_TEXT` (which follow shapes unless stated), `LUMILANG_ROUTES`, `LUMILANG_FLOWS`, `LUMILANG_PATHS` and `LUMILANG_SCENE3D` (which follow lines; the scene with its parts `LUMILANG_SCENE_TEXT`, `_SHADOWS`, `_LEADS`, `_PRESS`, `_TURN`, which follow it), `LUMILANG_CONTROLS` with `LUMILANG_SLIDER`, `LUMILANG_BAR`, `LUMILANG_ARC` and `LUMILANG_TOGGLE` (which follow it unless stated), `LUMILANG_TEXT_INPUT` (with `LUMILANG_INPUT_SELECT`, `_MULTISELECT`, `_SEGMENTED`, `_NUMBER` and `_PATTERNS`), `LUMILANG_FILL_KEYS` (a class's fill keys; without them a `gradient-to` ramp alone) with `LUMILANG_FILL_RADIAL`, `LUMILANG_FILL_GRAIN` and `LUMILANG_FILL_GLOW` (which follow it unless stated), `LUMILANG_IMAGES` (with `LUMILANG_IMAGE_PICTURES`, its `LUMILANG_IMAGE_FORMATS`, and `LUMILANG_IMAGE_TRANSFORM` inside it), `LUMILANG_DRAG` with `LUMILANG_DRAG_POLAR`, `LUMILANG_DRAG_FLING`, `LUMILANG_DRAG_SPRING`, `LUMILANG_DRAG_THRESHOLD` and `LUMILANG_DRAG_EASE` (which follow it unless stated), `LUMILANG_TIMED`, `LUMILANG_EASE`, `LUMILANG_FACES` (the default of a switch per face, `LUMILANG_FACE_<ROLE>_<PX>`; `LUMILANG_FACE_MONTSERRAT_14` follows display and numeral), `LUMILANG_THEME_DERIVE`, `LUMILANG_SCROLL`, `LUMILANG_LISTS` (which needs scroll), `LUMILANG_LOOK_SCALE`, `LUMILANG_DIRECT_DISPLAY`, `LUMILANG_GRID`, `LUMILANG_DOC_LAYERS`, `LUMILANG_SHEETS`, `LUMILANG_COMPONENTS`, `LUMILANG_MATH`, `LUMILANG_COLOR_VALUES`, `LUMILANG_GLOBALS`, `LUMILANG_FOCUS`, each 1 by default, and `LUMILANG_MINIMAL`, which turns off every one a build does not name (`lumilang/minimal`, MEA-22); a part's guard is one line at the head of the functions the rest of the engine enters it by, a part met where no record refuses it is named in `s_part_left_out` and refused by `tree_parts_kept()`, and a kind left out is numbered past a record's kind (`KIND_LEFT_OUT`, `lumilang_tree.inc`), but for a group of boxes alone, which with `GROUPS_AS_BOXES` is a box record (`tree_node_kind()`); not `LUMILANG_FILL`, `LUMILANG_SHADOW`, `LUMILANG_CACHE` or `LUMILANG_EPAPER`, which their own parts define.
- `generated/lumilang_tables.h` — generated key/class tables; not edited by hand (`tools/lumilanggen.py`).
- `lumilang_display.inc` — the display's shape, dpi and density, a millimetre in pixels (`mm_milli_px`), the range a size is held to and the counters of what was held (`s_guard`), and the surface the engine draws on (`surface_*`: the display, its size, a dirty area), the one place outside refresh and input that names LVGL's display or screen; not a length read from a node (`lumilang_layout.inc`).
- `lumilang_pixel_meter.inc` — the pixel meter: the one-line counters the drawing parts call (nothing unless LUMILANG_PIXEL_METER), the first, last and total draw it files at each refresh, and the JSON of them (`lumilang/fuzz/README.md`); not what is drawn.
- `lumilang_theme.inc` — mixed: split pending
  - colour token, font role, display scale
  - per-device seed and its random source
  - straggler: touch-down probe
- `lumilang_value.inc` — the value language (FMT-29), its one evaluator: a value string or bare expression compiled to one program (keys interned, refcounted, their table in LVGL's pool), run on a float32 stack with a typed result, its templates, texts and functions, and the keys one evaluation has read (`s_xr`); and `value_run()`, the one switch every program runs through; not where a value goes.
- `lumilang_value_number.inc` — the evaluator's float32 arithmetic in integers from the float's bits: a decimal read and written exactly, holding at +-3.4e38, square root, log2, 2^x, atan2 and sine, rand's hash, mm and percent; included by `lumilang_value.inc` after its opcode enum; under PANEL_PYTHON it ends in `lumilang_python_number()`, the one entry `python_math.c` (`math`) calls (PLG-176); not parsing.
- `lumilang_document.inc` — the documents held: the screen's with its state and scopes, the one being built, a sheet's, and `parsed_t`; the scope table's and the fragment's types and whether the screen shows the held document's tree (`s_screen_tracked`); the live-state reads over them and the document fingerprint; not building or patching one.
- `lumilang_claim.inc` — a press that became a drag: the claim, its release one timer pass late, and `press_answer`, which a tap or hold asks before it answers.
- `lumilang_stamp.inc` — the stamp rule for a document's `shared` keys (PRO-7): the clock, one record per key, `lumilang_stamp_admit` / `lumilang_stamp_emit`; not the local store, which it tells when to give way.
- `lumilang_global.inc` — keys the host feeds (`s_global`), read where a document declares them in `globals`; not the patch a moved one triggers (`lumilang_values_apply`, in `lumilang.c`) and not a key a document writes.
- `lumilang_local.inc` — keys the device wrote itself (`s_local`), read before the server's state; not the `set` action or a gesture.
- `lumilang_scope.inc` — the document's one compile table (every node, instance and line point reads a text's one compile; what only a build read is freed at its end, `lumis_trim`); component scopes: building an instance from its definition and reading a name or a value through its scope (`value_read`, the lookup its keys resolve by, what a repeat's instances read alike and so read once (`value_hoist_t`), the room escaped texts are decoded into, the class a name picks); not their table's types (`lumilang_document.inc`) or a widget.
- `lumilang_value_use.inc` — a value where it goes once read: a number slot, a flag, a text, a name (class, colour, icon), a pick's texts and a parameter's typed value; not the language or the lookup (`lumilang_scope.inc`).
- `lumilang_prop.inc` — mixed: split pending
  - property lookup: size-class cascade, `P()`, `bound()`, `truthy()`
  - the table a state change is patched from (`fp_*`)
  - animation runner and curve choice (`anim_run`, `anim_path_of`)
  - the ease slots: their store, find and track
- `lumilang_layout.inc` — mixed: split pending
  - lengths, the default for a side a document leaves unstated, flex, grid tracks and cells, scroll limit
  - the grid a bound value and its range keep (`bound_range_of`, `bound_value_reading`, 2^-shift of a unit)
- `lumilang_line_geom.inc` — a `line`'s state, points, box and projection, and the dirty-area list shapes, ink and lines share (`areas_add()`, two policies); not point expressions or painting.
- `lumilang_line_expr.inc` — a `line`'s point expressions: name classes, lookup, apply; not the pool or their units (`lumilang_value.inc` compiles them).
- `lumilang_dial.inc` — a loop's wrap (a sweep on a closed loop); a scale, ticks and a needle are the std library's documents; not an arc or painting a line.
- `lumilang_paint_math.h` — a fill's pixel as a function of its place in the box, in 32-bit integers, LVGL-free; not where the pixel goes. A radial ramp's colours are made once a draw for the roots its clip reaches (the draw's own scratch) and a horizontal ramp's four rows once a draw; both give the pixels of the plain rows, which `lumilang/test_paint_kernel.c` holds them to.
- `lumilang_flow.inc` — `flow` particles along a line; not the line's own stroke.
- `lumilang_route.inc` — glue between routed lines and `theme/lumilang_route.c`: the lines registered by id, their ends asked of the tree (`s_route_hooks`), the router run when their boxes moved, its points taken back; not the router itself.
- `lumilang_mix_math.h` — a 32-bit layer's mix (`LUMILANG_FULL_COLOUR`, the Android build alone): one colour or a row of RGB565 colours into B G R A pixels at one opacity or each pixel's coverage, the one-pixel specification and its vector rows, which `lumilang/test_pixel_mix.py` holds equal, LVGL-free; not which pixels a span or a fill's row holds.
- `lumilang_poly_raster.inc` — a polygon's one-pass fill by covered area, and a plain box's fill without an LVGL task, straight into the layer's buffer; not which edges it shares.
- `lumilang_frame_list.c` — under `LUMILANG_FRAME_LIST` (host ports with 32-bit colour alone; `sources.cmake` lists none of the frame files): a frame's draws kept as one ordered list a graphics chip draws, and what the list cannot hold drawn by the CPU as a piece in its place; not drawing the list (`lumilang/frame_list/`).
- `lumilang_frame_mesh.c` — under `LUMILANG_FRAME_LIST`: paths and concave polygons cut into the triangles the frame list holds; not keeping the list.
- `lumilang_frame_hooks.h` — under `LUMILANG_FRAME_LIST`: what the engine's drawing hands the frame list instead of rasterising it; not the list itself.
- `lumilang_frame_mesh.h` — under `LUMILANG_FRAME_LIST`: the mesh cutter's interface; not the cut.
- `lumilang_paint.inc` — a node's own fill: the keys a class states for it, its draw before the node's border and children, and what retheme and the dump read of it; not the pixel arithmetic (`lumilang_paint_math.h`) or a polygon's fill. `LUMILANG_FILL` 0/1/2 leaves the whole fill, the conic ramp and patterns out of an image (stubs at 0).
- `lumilang_path.inc` — a shapes group's `path`: its `d` read once per node into packed commands and points, cut into edges at the drawn size and filled by covered area by its fill rule; not where it sits in the group (`lumilang_shapes.inc`).
- `lumilang_native.inc` — the base an object kind is made from (no kind is made any more): the kind record its class heads, one event route, one value interface; a value's map to a range in 64 bits; and the toggle's ease; not a kind's own drawing or input.
- `lumilang_arc.inc` — an `arc`'s ring with no object (`arc_shape_t`): its value, track, sweep, knob and drawing, and the finger turning it; not its record (`lumilang_tree_kinds.inc`), a key's step (`lumilang_focus.inc`) or an eased value (`lumilang_motion.inc`).
- `lumilang_shadow_math.h` — a shadow's alpha as a function of its place and the shape's distance, in 32-bit integers, LVGL-free; not where the pixel goes.
- `lumilang_cache.inc` — `cache`: a record's surface copied once into PSRAM and blitted, the copies shapes groups keep, and the kept masks of scaled pictures; not drawing a node or which records a copy holds (`lumilang_tree_compose.inc`). An image with no external RAM builds the part out (`LUMILANG_CACHE` 0, set by `ports/esp-idf/lumilang/CMakeLists.txt` where `CONFIG_SPIRAM` is unset): its surfaces draw directly.
- `lumilang_line_frame.inc` — a `line`'s layout, the repaint it marks, settle, trend push and free; not pixels or the frame hook (`lumilang.c`).
- `lumilang_line_draw.inc` — a `line`'s fill and stroke pixels, clipping, draw callback and the style that sets them; not layout or repaint marking.
- `lumilang_shadow.inc` — a node's soft shadow or glow outside its box: the keys a class states, its draw beneath the node's own pixels (a box's, a line's capsule, an outline's hull), the room it asks for and its repaint; not the arithmetic (`lumilang_shadow_math.h`). `LUMILANG_SHADOW` 0 leaves it out.
- `lumilang_image_bin.inc` — an LVGL binary image: its header, the formats taken, the bytes a header promises; not a node or a store.
- `lumilang_bar.inc` — a `bar` record's fill: the part of its track its value fills, clipped as lv_bar drew it; not an eased value (`lumilang_motion.inc`) or a class's gradient (`lumilang_style.inc`).
- `lumilang_icons.inc` — the icon store a name is asked of (none until the firmware sets one), lumilang's own RAM store, reclaim on the UI task; not the `image` node.
- `lumilang_slider.inc` — a `slider` record's knob and the value a finger asks for; not a bound slider's finger (`lumilang_drag.inc`), a key's step (`lumilang_focus.inc`) or an eased value (`lumilang_motion.inc`).
- `lumilang_text.inc` — what a record's text needs beside its layout: "..." placed and cut, a run's place on its track, a label drawn clipped, a kept copy; not a text's size or box (`lumilang_tree_layout.inc`).
- `lumilang_toggle.inc` — a `toggle` record's knob, at rest or sliding; not what a tap reports (`lumilang_tree_values.inc`) or its draw (`lumilang_tree_toggle.inc`).
- `lumilang_image_object.inc` — a picture's fit, place, turn and scale as lv_image had them, which image records are drawn by, and the setters a look still calls on an object; not where a picture comes from (`lumilang_image.inc`).
- `lumilang_motion.inc` — eased bindings and animated values (the ease slots' sweeps), and the patch table's animations stopped and its table fitted; not looks.
- `lumilang_style.inc` — mixed: split pending
  - what a style class paints onto a widget, and the value a node's classes leave for one paint key (`class_paint_key`), read where a text has no widget
  - style-refresh batching a build runs inside
- `lumilang_report.inc` — the report of an event to the host: its listener (`lumilang_on_event`), whether the document it came from shipped with the host, and the one function every verb and value goes through; not what makes an event (`lumilang_action.inc`, `lumilang_set.inc`, `lumilang_drag.inc`).
- `lumilang_set.inc` — the `set` action a tap fires and the `emit` that reports it; not a drag.
- `lumilang_action.inc` — mixed: split pending
  - the LVGL callbacks a verb becomes; emit and value callbacks; swipes
  - the names arena ids, notes and verbs are copied into
- `lumilang_hit.inc` — a node's `hit` shape: the pieces compiled once into the words a record's grab holds; not a grab pad (a shaped node takes none) or which record a press lands on (`lumilang_tree_input_zone.inc`).
- `lumilang_drag.inc` — the drag gesture and `bind`, a control's one-part drag: press, move, release, its ease and readout; not a grab area or local storage.
- `lumilang_trigger.inc` — mixed: split pending
  - fade-through of picked content (`pick`, swap)
  - the clock every look runs on and `lumilang_look.inc`'s build hooks
- `lumilang_look.inc` — `while` looks layered in list order and `on` motions, with a built-in button's and slider's looks as the kind entries below them (`LOOK_KIND_SETS`, the rows; the tree resolves them once); not a style class or the drag gesture.
- `lumilang_input.inc` — a text field (`input`) and the system keyboard it opens: the field's text, mask and caret, which field the keys type into, the keyboard's draw, press and key roles, submit; not the layouts or UTF-8 edits (`lumilang_keyboard_math.h`).
- `lumilang_virt.inc` — what is built after the screen: a list's viewport and the knobs on its `each` that size it, and a gate (a subtree its own condition builds or removes); not a static `each`.
- `lumilang_text_value.inc` — the text a bound value shows: a string, a number at its binding's `step` (a dragged value snapped), a text list joined, and a label's bound text; not the label or text object (`lumilang_text.inc`) or a node's size.
- `lumilang_build.inc` — mixed: split pending
  - one widget per node: children, `each`, `repeat`
  - size, `at` and cell placement
  - `line` construction
  - label and text construction
  - transitions, reveal, ambient motion and press motion
- `lumilang_shapes.inc` — a `shapes` group drawing its children itself, each shape a 16-byte record, its paint one of the group's looks, its points pairs the group keeps; not a `line`.
- `lumilang_image.inc` — the `image` node: blocks, inline images, icons by name, link slots, tint, and the fade-through of a patched `src`; not where an icon's bytes live.
- `lumilang_screen.inc` — mixed: split pending
  - size classes a resolution resolves to; what survives a screen replacement
  - screen chrome settings: safe and bar inset, nav mode, last report
- `lumilang_focus.inc` — the keypad's focus: stops (in the records-only build objects and records, one list), tree order, sheet and group confinement, scroll into view, slider edit mode, a key role's move; not the ring's paint (`lumilang_style.inc`) or the keys' scheme (`keyscheme.c`).
- `lumilang_budget.inc` — the pool room a load must find before it starts, the record limit, and what a page is; not costing a document (none is, the heap's headroom refuses it), not building.
- `lumilang_tree.inc` — the records-only build (`LUMILANG_RECORDS` 1; nothing of it is compiled at 0): a document drawn from LumiLang's own records with no lv_obj per node; here the constants, the record, the tree's state, what its sections share and the sections below in order; not the object path.
- `lumilang_tree_values.inc` — records: the forms of `on` and `when` the cover takes, a tap's or a hold's `set` written and its verb reported as the objects report it, a record's id and verbs as a dump row and a report spell them; included twice (the cover's helpers ahead of the cover, the rest after the looks); not the press that fires it (`lumilang_tree_input.inc`).
- `lumilang_tree_island_cover.inc` — records: the kinds (`TREE_KIND`), the reasons a build is refused for, counted by name (`tree_reason_once`, `@@RECORDS`), and the walk before a build that names and counts the keys no record reads (SPEC section 10) and finds whether a class paints a box under a picture, a line or a polygon; not building records. `LUMILANG_IGNORED_COUNT` 0 (a chip image) leaves out naming and counting the keys a node does not read.
- `lumilang_tree_read.inc` — records: what a state change may move on a record (text, paint, slider value, states, hidden), and the classes a value picks, read again where the pick moves; not building it.
- `lumilang_tree_layout_read.inc` — records: what layout reads off a node beyond its sizes (`at`, a written percent's hundredths), in a block beside the records that state one; not their boxes.
- `lumilang_tree_paint_read.inc` — records: what paint reads off a node's classes beyond its colours (a border's colour, LVGL's two-stop ramp, the paint kernel's fill, `background-opacity`), through the object path's own class readers, in a block beside the records that state one; not drawing it.
- `lumilang_tree_build.inc` — records: a node read into one record (the kind table, picture, bounds, sizes, spacing) and a subtree's records added to a tree that grows, a node hidden as the build comes to it left unread until it first shows; not their boxes.
- `lumilang_tree_layout.inc` — records: every record's box (text and content sizes, tracks, wrap, grow, alignment); not paint.
- `lumilang_tree_refresh.inc` — records: a record screen's invalid areas and their join, the display's frame (LVGL's refresh timer runs LumiLang's callback; `lumilang_refresh_now()` runs it at once), the band loop, the flush and the heartbeat timer; included twice (the areas before paint, the loop after the looks); not what a band draws.
- `lumilang_tree_kinds.inc` — records: a shapes group hosted by a record with no object, built, patched, moved and freed from the tree; not the group's own code, which is `lumilang_shapes.inc`'s.
- `lumilang_tree_paint.inc` — records: a record and its subtree drawn into a layer, a look's recolour and grow applied; not when it is drawn.
- `lumilang_tree_repeat.inc` — records: a `repeat` outside a shapes group as one `TK_REPEAT` record over its template subtree, built once, its instances measured, placed, drawn, pressed and focused by index (lane C of the repeat plan; until C1 the five calls the layout, paint, hit test and focus stops make are stubs that answer false); included twice (the seams ahead of the layout, the code after the paint); not the template's own records' reads, which are the build's.
- `lumilang_tree_shapes.inc` — records: a `line` or a `polygon` the layout places, drawn from a record by the object path's own line code (one line_draw_t with no object), which asks the record for its box; a `repeat` under a record, its children added once per instance through the object path's own walk and read later in their instance; an `arc` record's ring drawn by `lumilang_arc.inc`'s own code; not the line or arc code itself.
- `lumilang_tree_toggle.inc` — records: a `toggle` record drawn as `lumilang_toggle.inc` draws its object, its knob placed by that part's own function, turned by a tap, a key's act or a state change, its knob's slide and its track's ease on LVGL's animation clock; not what a press is (`lumilang_tree_input.inc`) or what a turn reports (`lumilang_tree_values.inc`).
- `lumilang_tree_field.inc` — records: an `input` record drawn by `lumilang_input.inc`'s own pieces (what it shows, a mask, a chevron, segments, the caret), its field block kept beside it, a tap or a key's act opening the keyboard, the report at enter; the keyboard drawn over the tree and pressed before any record while it is up; not the keyboard's model, keys or edits (`lumilang_input.inc`).
- `lumilang_tree_input_value.inc` — records: a control under a finger: a slider record with a `value` followed along its track and an arc record with a change turned, each by its object's own arithmetic (`lumilang_slider.inc`, `lumilang_arc.inc`), the scroller above it held still; not which record a press lands on (`lumilang_tree_input_zone.inc`), a bound control's finger (`lumilang_tree_input_drag.inc`) or what a change reports (`lumilang_tree_values.inc`).
- `lumilang_tree_looks.inc` — records: what a state or a condition changes about a record's paint, and the move between two looks; included twice (the types ahead of the tree's state, the code after the layout and the area parts); not the object path's styles.
- `lumilang_tree_compose.inc` — records: what the object path draws through a kept bitmap: a `cache` record's subtree as a surface of `lumilang_cache.inc`, kept in the tree's list of copies, what its copy is drawn over and which repaints make it stale, a `clip` record's cut of its lines, a record's shadow; included twice (the table of what the parts before it ask of it ahead of them, the rest after the values); not the store, its budget or its fill, which are `lumilang_cache.inc`'s.
- `lumilang_tree_values_bound.inc` — records: the keys a record reads again on a state change (`src`, `tint`, `width`, `height`): one table row per key with the reader the build and the patch share, and the patch that says what moved; not the object path's bindings, which are `lumilang_prop.inc`'s.
- `lumilang_tree_route.inc` — records: what `lumilang_route.inc`'s glue asks for a routed line: its ends found among the records by id and kept as 1 + their index, an end's box and id, the line's box, its repaint; not the router or its glue.
- `lumilang_tree_input_seam.inc` — records: the table of what the drag gesture asks a record screen (its area, its press point, its states), which `lumilang.c` fills; not their code.
- `lumilang_tree_input_zone.inc` — records: which record a press lands on: hit shapes, pads, nested targets, a drag's grab area, the nearest centre among them and a tap's press handed to the drag under it, and whether one claimed its gesture strip back or scrolls sideways (`tree_gather`'s one walk, which lumilang.c's `lumilang_claims_at` reads); not what the press then does.
- `lumilang_tree_input_drag.inc` — records: a record hosted on the one drag gesture (`lumilang_drag.inc`): its press, its states, its end; not the gesture's arithmetic.
- `lumilang_tree_input_scroll.inc` — records: a scroller under a moving press: which one and when, one page per press, the sweep after the lift, an `overscroll: bounce` scroller's elastic end and coast, a col's scrollbar, a bar's opacity while scrolled; not the offset's layout.
- `lumilang_tree_input.inc` — records: the one object's press events turned into a record's tap, hold, drag (a bound slider's too) and scroll; not what a press sets (`lumilang_set.inc`).
- `lumilang_tree_focus.inc` — records: which records are keypad stops, their tree order, box and id for `lumilang_focus.inc`'s one list, the focused record's states and ring, a key's act and a slider record's edit mode; included twice (the focused record before paint, the stops after input); not the key roles.
- `lumilang_tree_island.inc` — records: the trees alive at one time and the one entered, and the screen's tree the surface shows, dropped by the entry part; not what a tree draws. No record island under a host object is built.
- `lumilang_tree_dump.inc` — records: the records a plane draws as rows of a dump, each plane's own row and the digest of the keys the document wrote; not writing a row (`lumilang_dump.c`).
- `lumilang_tree_document.inc` — records: a document's tree built whole or refused (`tree_whole`), its unread parts held to the build's checks by a trial and read when they first show (`tree_show`), laid out again, patched and freed; the views a new tree keeps (`tree_scroll_keep`, HA-2); its layers that are up as records beside its root (a scrim, a sheet, the layer's root), held at a patch and dismissed by Back; not one record.
- `lumilang_scene3d.inc` — a `shapes` group with a `camera`: its 3D items projected, culled, shaded, sorted, drawn and pressed on the panel, and the scene limits; not a 2D shape.
- `lumilang_python.inc` — a document's `script` (PLG-102, only under PANEL_PYTHON): its start, stop, frame timer and the state it reads and writes; not the interpreter (`plugin/caps/cap_python`).
- `lumilang_drag_math.h` — a drag's arithmetic, LVGL-free, its polar read in integers from the pixel offsets; not gesture state or a grab area.
- `lumilang_zone_math.h` — a grab area's geometry and the grab floor, LVGL-free; not which record a press lands on (`lumilang_tree_input_zone.inc`) or a drag's value.
- `lumilang_keyboard_math.h` — the keyboard's model, LVGL-free: layouts per language, pages, key geometry, multi-tap, the UTF-8 edits a key makes; not drawing or pressing.
- `lumilang_hit_math.h` — a hit shape's integer arithmetic (convexity, point in a union), LVGL-free; not the document's syntax.
- `lumilang_math.h` — the sine table and trig, a drag's roots, log2 and exp2 in Q16 fixed point, a document's decimal as a double, a packed line point's percent of a box in integers, a drag's angle from pixel offsets, lroundf inline, fmodf, roundf and a turn's steps from the float's bits; LVGL-free, one copy for every caller; not a memo or the theme's colour maths.
- `../include/lumilang_imath.h` — integer maths (square root, a scaled or 255-share quotient in 32 bits) for units that take no float; nothing with floating point.
- `../include/lumilang_icons.h` — the icon store a firmware sets: get, streamed put, release, hint, reclaim; not an icon.
- `lumilang_dump.c` — the screen's and the top plane's rows as one JSON line per row; not rendering or a row's reads.
- `../include/lumilang_dump.h` — the dump's interface; not record reads of its own.
- `lumilang_caps.h` — generated capability list (`tools/lumilangcaps.py`); not edited by hand.
- `lumilang_msgs.h` — generated log-message table (`tools/lumilanglog.py`); not edited by hand.
- `../include/luminode.h` — the flat node array, string pool and stream-parser API; not rendering.
- `../include/lumilang_json.h` — `lumilang_json_escape()`, defined in `luminode.c` and part of `lumilang.h`; not a writer of whole documents.
- `luminode.c` — lwjson's stream to node array, with the limits lwjson lacks (SEC-7), and a parsed member replayed into that builder; the one JSON escape for text written into a document (`lumilang_json.h`); not the renderer's meaning of a node.
- `luminode_merge.c` — a document written back as JSON, and two merged by replaying their members; not parsing, linked only where `plug_doc.c` is.
- `luminode_depth_probe.c` — a host test main over the parser's depth counter; not shipped.
- `generated/lumilang_ids.h` — generated key and value ids (`tools/lumilanggen.py`); not edited by hand.
- `generated/lumilang_value.c` — generated value lookup; not edited by hand.
- `generated/lumilang_words.c` — generated word tables; not edited by hand.
- `../include/lumilang_theme.h` — the token model's interface and its reason; not LVGL.
- `theme/lumilang_theme.c` — token to colour derivation for a display class; not fonts or motion.
- `theme/lumilang_theme_data.h` — generated numbers behind the tokens (`lumilang/theme.py header`); not edited by hand.
- `theme/lumilang_theme_probe.c` — host test main over `lumilang_theme.c`; not shipped.
- `../include/lumilang_fonts.h` — the faces this build carries and the six roles; not glyph data.
- `theme/lumilang_fonts.c` — generated face tables each with a fallback; not role choice.
- `theme/lumilang_glyph.c` — a packed face's glyph, unpacked per draw; `theme/fontpack.py` packs lv_font_conv's faces and writes `theme/lumilang_glyph_tables.h`.
- `theme/symbols_14.c` — LVGL's symbols without Montserrat's letters, behind every text face (`theme/lumilang_symbols.h`).
- `theme/fontcut.py` — copies of the faces with the letters a build names (`CONFIG_LUMILANG_LETTERS`).
- `theme/lumilang_motion.h` — the motion model: timing and curve by role and class, no LVGL; not an animation.
- `theme/lumilang_motion.c` — motion derivation over the data table; not LVGL animation.
- `theme/lumilang_motion_data.h` — generated numbers behind motion (`lumilang/motion.py header`); not edited by hand.
- `theme/lumilang_motion_probe.c` — host test main over `lumilang_motion.c`; not shipped.
- `theme/lumilang_route.h` — the connector router's interface, rectangles in and polylines out; not LVGL.
- `theme/lumilang_route.c` — the router, twinned with `lumilang/route.py`; not the glue that reads anchors.
- `theme/lumilang_route_data.h` — generated numbers behind the router (`lumilang/route.py header`); not edited by hand.
- `theme/lumilang_route_probe.c` — host test main over `lumilang_route.c`; not shipped.
