# lumilang/fuzz — fuzzing the renderer

Nine libFuzzer targets drive the real `lumilang.c` on the real host LVGL at 480x480, under ASan and UBSan
(CI-32, CI-33, CI-35). Run them in a lab, never on the orchestrator pod.

| target | input |
|---|---|
| `doc` | a document and, after a NUL, the state it loads with: parsed, laid out, drawn; mutated as a document (`lumilang_mutation.c`) |
| `state` | a document, then state patches, NUL-separated; mutated as a document and patches over its names |
| `seq` | a document, its state, then a script, a step a part (below); mutated as a document, a state and a script |
| `image` | a flags byte, a box size, an LVGL binary image (inline or delivered to a link slot) |
| `scene3d` | a 3D document, loaded and dragged once |
| `expr` | an expression, compiled and evaluated |
| `perf` | a document, kept when it raises a counter below, per input byte, past every earlier input |
| `estimate` | a document, kept when real cost over budget_check()'s estimate rises; one over it aborts |
| `patchperf` | a document, its state and a patch of one top-level key, NUL-separated; one that does more work than it changes aborts (below) |

## Running one

```bash
apt-get install -y clang llvm g++-multilib        # once per lab; estimate is built 32-bit
python3 lumilang/fuzz/fuzz_lumilang.py --build          # all nine, objects kept in lumilang/fuzz/build/
python3 lumilang/fuzz/fuzz_lumilang.py doc --time 600 --keep-going --artifacts /tmp/art
python3 lumilang/fuzz/triage.py doc /tmp/art         # minimised, one directory per unique stack
```

`--jobs 2` forks two workers; `--corpus-dir DIR` keeps what a run learns; `--merge DIR [MORE...]` cuts a kept
corpus, with others merged in, down. `fuzz_lumilang.py --help` has the rest. `doc`, `state` and `seq` link
`lumilang_mutation.c`, which mutates most inputs as LumiLang (nodes, values past the schema's ranges, expressions,
components, patches typed by how the document reads each name, script steps) and leaves a fifth to libFuzzer;
`doc-bytes`, `state-bytes` and `seq-bytes` are the same targets without it. `measure.py TARGET --seconds 1200` runs one campaign
from the seeds and reports speed, how far inputs got and lumilang/engine's llvm-cov coverage
(`.github/workflows/lumilang-fuzz-measure.yml` on the pool; research/lumilang-fuzz-ast-2026-10/BASELINE.md the first).
The dictionary `lumilang.dict` is not committed: every run writes it from the schema and SPEC.md (`mkdict.py`; CI-42).

## Scripts (`seq`, CI-35)

Each step is one NUL-separated part: `{...}` a patch, `values {...}` global values, `shared {...}` a message with
`~o`/`~n` through `lumilang_stamp_admit()`, `echo` the panel's last emit sent back with its stamp, `time MS`,
`tap T`, `hold T MS`, `drag T DX DY MOVES`, `key ROLE` (`NEXT`, `ACT`, `BACK`, ...), `turn N`, `type TEXT` (the
open keyboard's keys), `back`, `keyback`, `swipe DIR`, `reload`, `unload`. A target `T` is a node id, `#N` the n-th
touchable widget, or `@X,Y` in thousandths of the screen, so a script keeps its aim when the document changes. The
screen is drawn once a step, and an input stops after 300 frames or 2.5 s. A broken rule aborts as `lumilang-seq:
RULE`, which triage signs by the rule: `emit-without-gesture` (an event or a `set` before any finger or key),
`tap-flood` (over 16 events or 64 keys from one tap), `hold-flood` (over 53 acting reads in one hold, the repeat
cap being 50), `patch-unbounded` (over 200,000 state reads and points for one patch), `layout-unsettled` (over four
shape and `at` boxes a widget, plus 256, in one frame), `depth-unbounded` (a built document past LUMILANG_MAX_DEPTH),
`shared-echoed` (a shared message or an echo that emits or sets, until a drag's fling may still land).
`FUZZ_LUMILANG_LOG=1` prints each step and its time.

## What a render costs (MEA-8)

`cost_probe.c` counts one render, the same numbers on every run of an input in a fresh process (after a fixed
warm-up document, the device's unload and a blank screen); in one long fuzzing process an engine buffer kept at
an earlier input's size moves pool and work by about 1 %, so rankings and findings are re-measured a process each.
`render_harness --counters` prints the same line, without work units or peak.

| counter | counts |
|---|---|
| `invalidated_pixels`, `drawn_pixels`, `frame_pixels_max`, `frames` | area LVGL was asked to redraw (outside a refresh, overlaps counted each), area flushed, the largest frame, frames that drew |
| `work_units` | code edges executed, engine and LVGL: `perf`'s build compiles both with `-fsanitize-coverage=trace-pc` and renames each object's hook to `cost_probe_edge()` (libFuzzer owns the original); a clang count, not comparable with any other build or with instructions |
| `pool_built`, `pool_peak` | the pool's free bytes' drop once drawn, and the most taken meanwhile, against the screen before; the fuzz allocator charges a block its TLSF size without its header (2-4 % under the host's real TLSF). `estimate` is built 32-bit (`-m32`): its figures came within 1-3 % of an esp32s3's under QEMU on four documents, where a 64-bit host's run 27-38 % over |
| `pool_estimate`, `nodes_estimate`, `nodes` | budget_check()'s charge (every page when all fit) and widgets counted, and widgets built |
| `layouts` ... `scope_compiles` | the engine's own counters, `lumilang/include/lumilang_debug.h` |
| `raster_pixels`, `raster_calls`, `raster_kernel_pixels`, `screen_pixels` | the pixel meter's total since `cost_probe_begin` (below): pixels rasterised, the calls that wrote them, the kernel's share of them, the display's W x H; 0 in a build without the meter |

`perf` and `estimate` feed libFuzzer through its extra counters: each counter has a row of bytes, one a step of
2^(1/8) (`perf`, count per byte) or 2^(1/32) (`estimate`, real over estimated), and every step up to the input's
is set, so an input is new exactly when it sets a new maximum. `estimate` aborts on a document the engine admitted
whose pool, peak (beyond the 2 KB draw reserve) or widgets exceed the estimate; triage keeps it only if lumilangcheck
accepts it on the 4848S040 (`4848s040.manifest.json`).

```bash
python3 lumilang/fuzz/fuzz_lumilang.py perf --rank DIR                    # every input's counts, a process each
python3 lumilang/fuzz/triage.py perf DIR --out OUT                      # worst per counter, minimised: OUT/perf.md
FUZZ_LUMILANG_COUNTERS=1 FUZZ_LUMILANG_HOT=1 lumilang/fuzz/build/fuzz_perf -runs=1 case   # one input, its hottest functions
```

## What a draw rasterises (the pixel meter, MEA-8)

The area a refresh flushes is screen coverage: a scene that paints its layers five times flushes one screenful. The meter counts
what was rasterised (blended or written) by kind and in calls, with the area flushed beside it, so overdraw shows. It is compiled
in by `LUMILANG_PIXEL_METER`, default 0: the host, render-harness and wasm builds set it (`plugin/host/harness.py`, `tools/wasmsim/wasmsim.py`;
`LUMILANG_PIXEL_METER=0` in the environment builds the host without it), a board image never does and is byte-identical to one built
before it. An add per LVGL blend call (`plugin/host/patches/lvgl/0020`, a host-tier patch a board build never applies), polygon fill, kernel node, shadow or span, never per pixel.

| read it | as |
|---|---|
| `lumilang_pixel_meter()`, `lumilang_debug.h` | `lumilang_pixel_meter_t`: `first` (the first draw since the screen was built), `last` (a patch's redraw, or the last animation frame) and `total`, each with `px[]` and `calls[]` per kind, `raster_px`, `raster_calls`, `flushed_px`; 472 B, little-endian, `version` 1 |
| `lumilang_pixel_meter_json()` | the same as the JSON below, for a caller to forward as it is: `render_harness --counters` prints it as `@@PIXEL_METER`, `host_render --phases` as `pixel_meter` (and `pixel_meter_patch`, a patch's first redraw), render.wasm exports `lumilang_pixel_meter_text()`, retromeasure's probe prints it after the draw (`pixel_meter`) and at the end (`pixel_meter_end`, whose `last` is then a patch's redraw) |
| `rendercost.py run --tiers pixels` | the first draw and a patch's redraw, flat: the keys below |

A draw is `{"raster_px", "raster_calls", "flat", "flat_calls", "blend", ..., "other", "other_calls", "flushed_px", "overdraw", "vs_flushed",
"kernel_share", "est_instr", "est_frames"}`; the struct adds `v`, `screen_px`, `draws`, `first`, `last`, `total`. **overdraw** is
`raster_px / screen_px`: 1.0 writes every pixel once, 4.9 writes the screen's worth almost five times. **vs_flushed** is `raster_px /
flushed_px`, the same against the area one redraw sent (a patch). **kernel_share** is the kernel's pixels over `raster_px`. Ratios are
decimals of three places.

| kind | pixels | a call is |
|---|---|---|
| `flat` | an opaque rect LVGL blends whole: exact | one blend |
| `blend` | a rect blended with alpha or a gradient: exact | one blend |
| `masked` | a blend through a mask (a rounded corner, an arc, a line): its bounding area, an **upper bound**: a 100x50 box of radius 12 reports 2,400 masked of its 5,000, the corner rows' full width, about 120 of them not written | one blend |
| `kernel` | LumiLang's per-pixel kernels, a fill's ramp, grain, marks and glow, a shadow: exact, a pixel of alpha 0 included; about 400 instructions each | one node painted or shadowed |
| `poly` | the spans LumiLang's rasteriser writes for a shape, line or 3D face: exact | one polygon or stroke filled |
| `image` | an image or icon blended, a `cache` group's surface blitted | one blend |
| `text` | a glyph's box: an upper bound, mostly empty | one blend |
| `other` | a layer composited (an opacity group), any blend no kind names | one blend |

Calls matter because each costs a set-up whatever its area: many tiny rects and a few big layers are told apart by `raster_calls`
and `<kind>_calls`, not by pixels. A `cache` group counts twice, its draw into the cached layer (the kinds it holds) and its blit
(`image`): both are raster work, and a board without PSRAM caches nothing. Not counted: a layer buffer's clear, a cache's copy of what
lies under a moving look, anything drawn outside a refresh.

**est_instr and est_frames** are [I], guidance and never a gate: the C3 instructions of a draw's counts at the prices below, and that over 2.5 M, a
C3 frame at 30 fps. Fitted by `tools/pixel_meter_fit.py` to host callgrind of the first draw of 368 documents (the examples, the patbench patterns, the stress
documents and 135 backdrop scenes) against the meter's counts of the same runs, two thirds of them fitting and a third held out; prices in
`tools/pixel-meter-prices.json`. A host instruction is carried to a chip by the QEMU rows on record (9 documents on the C3, 10 on the S3): 1.30 C3
instructions per host instruction (p10 1.06, p90 1.51), 0.92 on the S3 (0.87 to 0.95), where the S3's vector blends differ from the C3's plain ones; the
prices below are the C3's.

| count | C3 instructions |
|---|---|
| a kernel pixel (ramp, grain, marks, glow, shadow) | 206 |
| a poly pixel (a span of a shape or line) | 30 |
| an image pixel | 19, a mix of about 1 for a plain blit and about 105 for a scaled or rotated one |
| a flat, blend, masked, text or other pixel | 0: not told from zero, their cost is in the call |
| an LVGL blend call, any of those kinds | 3,660 |
| a polygon or stroke filled | 5,400 |
| a kernel node | 0: not told from its pixels |
| a refresh (layout, the tree walked once a band) | 1.11 M, 0.45 frame, fitted at 480x320 and 6 to 8 bands |

How good, on the documents held out of the fit, the instructions of a first draw against the estimate: median error 18 %, 90th percentile 70 %, worst 179 %
(host): a quarter of the documents within 10 %, two thirds within 25 %, one in six off by over 40 %, one in eleven by over 70 %. By what a draw is made of: kernel pixels median 11 %, worst 25 %; poly
median 19 %, worst 66 %; LVGL blends median 22 %, worst 69 %; images median 75 %, worst 179 % (it under-prices a transformed image by half). On the QEMU
documents, the host prices carried by the ratio of the other documents: C3 median 22 %, worst 55 %; S3 median 18 %, worst 50 %. The counts and the refresh
explain 78 % of the instructions of all the first draws (71 % the counts, 7 % the refresh), 22 % is not in the model: `lv_draw_sw_transform`, scaled and
rotated images at about 81 host instructions a pixel, is 14.5 % of all of them and over 5 % of 42 documents (the counts explain 81 % of the other 326, and
23 % of those 42); text (`lv_draw_label` 3.3 %), borders, masks and LVGL's own style and event work are the rest. Leave those 42 out and the held-out
median is 17 %, the 90th percentile 38 %. The worst, +179 %, is a flat 240 round page: its refresh is cheaper than the fitted one. Per document the counts alone explain 70 % at the median, 23 % at the 10th percentile. The frames after a draw are not estimated: the same
prices miss them by 100 % at the median, an animation's evaluation and a patch's work being no pixel the meter counts. Not covered at all: the build of
a document, a patch, the flush, and any part of a frame that is not a draw.

**What that makes the meter:** a measure of overdraw, one aspect of cost, and a good guide for reducing overdraw in a scene made of kernel nodes and
shapes, where it is right within a quarter; it is not an estimate of a draw's total cost, which it gets right within 20 % half the time and wrong by
more than 70 % one time in ten. Its price per count is a mean over the corpus, so a change inside one kind (fewer polygons) is better predicted than a
change between kinds. The known answer, the ridges backdrop before and after its optimisation, drawn at the three boards: callgrind counts the first
draw 29.9, 29.2 and 31.8 % cheaper (the recorded wasm whole-render figure is 31.8, 31.4 and 33.1 %), the estimate 25.8, 26.1 and 25.9 %, 3 to 6 points
short, while the overdraw rises from 4.9 to 5.4 (flat boxes took the place of dear kernel and poly pixels), so a count of pixels alone would have called it worse; on a C3 the draw is 3.2, 5.9 and 2.6 frames cheaper at 320x240, 480x320 and the 240 round, the estimate says 2.3, 4.5 and 1.7.

What a caller reading `@@PIXEL_METER` can hand an LLM unchanged, two lines: `overdraw 4.9x: 375k px rasterised for a 77k px screen, 19 % of them kernel px
(206 C3 instructions each, a flat px none)` and `est_instr 22.1 M, 8.8 frames of a C3, 250 calls: a guide, 18 % off at the median and over 70 % off one time in ten`.

Cost of the meter, callgrind Ir of `render_harness` built with it and without, a draw alone (`lv_display_refr_timer`): ridges 0.23 %,
the 1,817-call `contours` 1.09 %, a thermostat 0.70 %, a text list 0.17 % (whole process 0.08, 0.40, -0.03, -0.17 %); host x86-64, not
the wasm meter. A board image built from this tree with the meter off equals main's: esp32c3 and esp32s3 text, data and bss, bin size
and every allocated section byte (2026-11-05, ESP-IDF 6.1, the ship set `flashcost.py` builds). With the engine and LVGL both counting, not
enabled on any board, an image would grow by 2,192 B of flash (bin) and 632 B of static RAM on the c3, 2,304 B and 672 B on the s3, no heap.

Not done: attribution of `raster_px` to the three dearest nodes. It needs the node known where a blend lands (a lookup per draw task, or a
node id kept in every task) and bytes per node, which this meter does not spend. A kind for transformed images (`lv_draw_sw_transform`: 14.5 %
of the corpus's first-draw instructions, 81 a pixel against 1 for a plain blit) would take the image row from 75 % off to a few tens; it costs a
count in LVGL's image path and a kind in the struct, so the owner's flash go if a board is to report it. A per-example overdraw limit is the next
gate: `perf` holds one for work units. `python3 tools/pixel_meter_fit.py gen DIR && collect ... && fit --write && chips --write` redoes the prices.

## What one patch costs past what it changes (`patchperf`, CI-33)

`patch_cost.inc` measures a patch as the 2026-10-22 over-work survey did, on the host and counted, never timed: the
widgets it built (every `lv_obj_class_create_obj`, through `-Wl,--wrap`) against those whose class, box or label text
are new; the pixels flushed against those that changed, summed over the frames until four in a row draw nothing (at
most 60), the excess of as many idle frames after it taken off; and its work units. A patch of 250,000 work units or
more is patched again, without frames, beside 0, 16, 32 and 48 unrelated labels. A finding aborts as
`lumilang-patchperf: SIGNATURE`, one signature per root cause:

| signature | when |
|---|---|
| `screen-rebuilt:layer`, `:keys`, `:unseen:WHY`, `:value:WHY` | the screen was built again, 4 widgets or more past those changed: a layer moved, the key set changed, no widget changed, or another value; WHY is the engine's reason the patch fell back (`route`, `ease`, `verb`, `text`, `cond`, ...) |
| `built-past-change:HANDLER:same-tree`, `:tree-moved` | the same inside the screen: HANDLER is the patch handler under `lumilang_patch()` the first widget hangs from (`gate_flip`, `list_patch`); a class pick keeps the widget count, a visibility or repeat change moves it; a `gate_flip` that moves it adds the engine's WHY (`shown`, `pick`, `hide-unparkable`, `inner-hidden`, ...) |
| `invalidated-past-change:CALLER<ENGINE>` | nothing built, 10 % of the screen or more invalidated past what changed and over 16 times it; the stack that asked for the most pixels, named as `tools/invalscan.py` names it |
| `super-linear:COUNTER` | the second and third 16 labels each add over twice the first's work, and a quarter of the patch's own; COUNTER grew most so |

The bounds come from the survey's 7,066 steps: 4 widgets is met by 88 % of its class picks that rebuild (#3100) and
by every layer rebuild (#3099); 16 times flags the shapes (#1797), list (#373) and clock-hand (#3104) causes and keeps
the repaints it called proportionate under. WHY comes from `lumilang.c` built with `-DLUMILANG_PATCH_WHY`, which only the
fuzz build defines, so one known cause does not hide another that ends in the same rebuild. `patchperf.known` lists
the signatures already filed, each with its issue:
those pass, logged to `FUZZ_LUMILANG_KNOWN_LOG` (the nightly summary counts them). `FUZZ_LUMILANG_COUNTERS=1` prints an
input's `@@PATCHPERF` line; `FUZZ_LUMILANG_PATCHPERF_ONLY=SIGNATURE` stops on that one alone (triage minimises with it;
a name no finding has measures without stopping), and an abort lists the frames it was signed by.

## Every night

`.github/workflows/lumilang-fuzz.yml` runs at 02:17 UTC on the fuzz pool (`k8s/ci-runners/fuzz-runner.yml`),
two targets at a time, 25 minutes each (a dispatch may name `targets`). The corpus lives on each runner's volume at
`/runner/fuzz-corpus/lumilang_<target>` and is uploaded after each run as `lumilang-fuzz-corpus-<target>`; the next run,
on either runner, merges the newest one in before it starts. A finding is minimised, deduplicated by stack and filed as an issue
labelled `fuzz` carrying `fuzz-signature: <sig>`; a stack already filed is not filed again. A new one turns
the run red. When GitHub stays unreachable, the run fails naming the signatures it could not file and uploads them
as `lumilang-fuzz-unfiled-<run>`; `python3 lumilang/fuzz/triage.py file DIR` on that download files them. An estimate finding is deduplicated by its counter and the widget kinds of the minimised document
and labelled `fuzz` and `perf`; `perf`'s worst cases, deduplicated by counter and hottest engine function, go
to the run's summary and artifact, not to issues.

After `doc` and `state`, `differential.py run` judges their corpus with lumilangcheck and the sanitised renderer
(`render_harness-san --verdict --pool`) on the ESP32-4848S040C and the ESP32-2424S012 C3, classes each
disagreement, minimises its input and files a new class as an issue labelled `fuzz` and `differential` (CI-34).
A difference the design explains (`expected_reason()`: a counted guard, or lumilangcheck stricter than the panel) is
reported in the run's `differential.json` and log and never filed.

## Reproducing a nightly finding

The issue holds the minimised input (the `lumilang-fuzz-<target>-<run>` artifact too). Save it as `case`, then:

```bash
python3 lumilang/fuzz/fuzz_lumilang.py <target> --repro case               # the sanitizer report again
FUZZ_LUMILANG_LOG=1 python3 lumilang/fuzz/fuzz_lumilang.py <target> --repro case   # with the engine's warnings
python3 research/lumilang-hardening-2026-10/s3confirm.py doc:case       # on an esp32s3 with PSRAM, in QEMU
```

## Keeping a finding found

Add the minimised document to `regress/` as `NAME.doc.json` (a `NAME.state.json` beside it is applied, a
`NAME.args` holds more render_harness arguments: keys, taps), or a seq input as `NAME.seq`, and, while the finding is
open, `"NAME": "<finding id>"` to `regress.json`. `.seq` cases run through the seq target built by the host's cc
without libFuzzer (`fuzz_lumilang.py seq --replay FILE`), its objects in `$FUZZ_LUMILANG_BUILD`. `python3 lumilang/fuzz/test_regress.py`
runs on every pull request; when a fix makes such a case pass, the test fails until its line goes.
`ubsan.supp` holds UB that is filed but too common to stop every input; each line names its finding.

A worst case goes in `worst/` as `NAME.doc.json` with the counters it bounds in `worst.json`;
`python3 lumilang/fuzz/test_worst.py --write` sets each bound 10 % over its count. `test_worst.py` runs on every pull
request and fails a case over a bound; raise one in the change that explains why.

A differential class is kept with `differential.py keep DIR SIG NAME --issue N` (DIR the run's `differential/doc`
artifact): `differential/NAME.doc.json` and its line in `differential.json`, which `test_differential.py` judges on
every pull request. A fix that makes the two agree deletes the line's `issue`.
